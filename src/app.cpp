#include "app.h"

#include "storage.h"
#include "ui.h"
#include "ui_common.h"
#include "resource.h"

#include <gdiplus.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <wrl/client.h>

#include <algorithm>
#include <filesystem>
#include <iterator>
#include <set>
#include <string>
#include <utility>

using model::NowMillis;
using model::NowSeconds;

App* g_app = nullptr;

namespace {

const std::wstring& GetExePath() {
    static const std::wstring path = [] {
        std::wstring buffer(32768, L'\0');
        const DWORD length = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
        buffer.resize(length);
        return buffer;
    }();
    return path;
}

std::wstring FormatWindowsError(DWORD code) {
    wchar_t* text = nullptr;
    const DWORD size = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM |
                                          FORMAT_MESSAGE_IGNORE_INSERTS,
                                      nullptr, code, i18n::English() ? MAKELANGID(LANG_ENGLISH, SUBLANG_ENGLISH_US) : 0, reinterpret_cast<wchar_t*>(&text), 0, nullptr);
    std::wstring result;
    if (size && text) {
        result.assign(text, size);
        while (!result.empty() && (result.back() == L'\r' || result.back() == L'\n' || result.back() == L' ')) {
            result.pop_back();
        }
    } else {
        result = i18n::Tr(L"错误 ", L"Error ") + std::to_wstring(code);
    }
    if (text) LocalFree(text);
    return result;
}

constexpr wchar_t kRunRegistryPath[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";

struct AutoStartEntry {
    LSTATUS status = ERROR_SUCCESS;
    std::wstring command;

    bool IsCurrent() const {
        if (command.empty()) return false;
        const auto& exe = GetExePath();
        return _wcsicmp(command.c_str(), exe.c_str()) == 0 ||
               _wcsicmp(command.c_str(), (L"\"" + exe + L"\"").c_str()) == 0;
    }

    bool IsMissingCopy() const {
        // 只修复旧版留下的本地绝对路径，保留其他副本和带参数的自定义命令。
        if (command.size() < 6 || command.front() != L'"' || command.back() != L'"') return false;
        const auto path = command.substr(1, command.size() - 2);
        if (path[1] != L':' || path[2] != L'\\' ||
            path.find(L'"') != std::wstring::npos ||
            _wcsicmp(PathFindFileNameW(path.c_str()), L"TableMod.exe") != 0) return false;
        if (GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES) return false;
        const DWORD error = GetLastError();
        return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND;
    }
};

AutoStartEntry ReadAutoStart(HKEY userRegistry) {
    std::wstring command(MAX_PATH + 3, L'\0');
    auto read = [&]() {
        DWORD bytes = static_cast<DWORD>(command.size() * sizeof(wchar_t));
        return RegGetValueW(userRegistry, kRunRegistryPath, kRunValueName,
                            RRF_RT_REG_SZ | RRF_NOEXPAND, nullptr, command.data(), &bytes);
    };
    LSTATUS status = read();
    if (status == ERROR_MORE_DATA) {
        command.resize(32768);
        status = read();
    }
    if (status == ERROR_FILE_NOT_FOUND || status == ERROR_UNSUPPORTED_TYPE) return {};
    if (status != ERROR_SUCCESS) return {status, {}};
    command.resize(wcslen(command.c_str()));
    return {ERROR_SUCCESS, command};
}

std::wstring KnownFolderPath(REFKNOWNFOLDERID id, DWORD flags = 0) {
    PWSTR path = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(id, flags, nullptr, &path)) && path) {
        std::wstring result(path);
        CoTaskMemFree(path);
        return result;
    }
    return {};
}

std::wstring EnvironmentPath(const wchar_t* name) {
    wchar_t buffer[32768]{};
    const DWORD length = GetEnvironmentVariableW(name, buffer, static_cast<DWORD>(std::size(buffer)));
    if (length == 0 || length >= std::size(buffer)) return {};
    return std::wstring(buffer, length);
}

std::wstring ExecutableDirectory() {
    std::wstring buffer(32768, L'\0');
    const DWORD length = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
    buffer.resize(length);
    if (length == 0) return {};
    return std::filesystem::path(buffer).parent_path().wstring();
}

std::wstring TempDirectory() {
    std::wstring buffer(32768, L'\0');
    const DWORD length = GetTempPathW(static_cast<DWORD>(buffer.size()), buffer.data());
    buffer.resize(length);
    if (length == 0) return {};
    std::wstring result(buffer);
    while (result.size() > 3 && (result.back() == L'\\' || result.back() == L'/')) result.pop_back();
    return result;
}

std::wstring JoinPath(const std::wstring& base, const std::wstring& leaf) {
    return (std::filesystem::path(base) / leaf).wstring();
}

std::wstring StartupDirectory(const std::wstring& overrideDir) {
    return overrideDir.empty() ? KnownFolderPath(FOLDERID_Startup, KF_FLAG_DONT_VERIFY) : overrideDir;
}

bool HasLowIntegrity() {
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return false;

    DWORD bytes = 0;
    GetTokenInformation(token, TokenIntegrityLevel, nullptr, 0, &bytes);
    std::vector<BYTE> buffer(bytes);
    const bool read = bytes != 0 &&
                      GetTokenInformation(token, TokenIntegrityLevel, buffer.data(), bytes, &bytes);
    CloseHandle(token);
    if (!read) return false;

    const PSID sid = reinterpret_cast<const TOKEN_MANDATORY_LABEL*>(buffer.data())->Label.Sid;
    if (!IsValidSid(sid)) return false;
    const UCHAR count = *GetSidSubAuthorityCount(sid);
    return count > 0 && *GetSidSubAuthority(sid, count - 1) < SECURITY_MANDATORY_MEDIUM_RID;
}

constexpr wchar_t kStartupShortcut[] = L"TableMod.lnk";
using Microsoft::WRL::ComPtr;

struct StartupShortcut {
    HRESULT status = S_OK;
    bool exists = false;
    bool current = false;
};

StartupShortcut ReadStartupShortcut(const std::wstring& directory) {
    if (directory.empty()) return {HRESULT_FROM_WIN32(ERROR_PATH_NOT_FOUND)};
    const auto path = JoinPath(directory, kStartupShortcut);
    if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) {
        const DWORD error = GetLastError();
        if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND) return {};
        return {HRESULT_FROM_WIN32(error)};
    }

    ComPtr<IShellLinkW> link;
    HRESULT status = CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER,
                                      IID_PPV_ARGS(link.GetAddressOf()));
    ComPtr<IPersistFile> file;
    if (SUCCEEDED(status)) status = link.As(&file);
    if (SUCCEEDED(status)) status = file->Load(path.c_str(), STGM_READ);
    if (FAILED(status)) return {status, true};

    std::wstring target(32768, L'\0');
    wchar_t arguments[2]{};
    status = link->GetPath(target.data(), static_cast<int>(target.size()), nullptr, SLGP_RAWPATH);
    if (FAILED(status)) return {status, true};
    const bool current = status == S_OK && _wcsicmp(target.c_str(), GetExePath().c_str()) == 0 &&
                         SUCCEEDED(link->GetArguments(arguments, ARRAYSIZE(arguments))) && !arguments[0];
    return {S_OK, true, current};
}

HRESULT SetStartupShortcut(const std::wstring& directory, bool enable) {
    if (directory.empty()) return HRESULT_FROM_WIN32(ERROR_PATH_NOT_FOUND);
    const auto path = JoinPath(directory, kStartupShortcut);
    if (!enable) {
        if (DeleteFileW(path.c_str())) return S_OK;
        const DWORD error = GetLastError();
        return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND ? S_OK : HRESULT_FROM_WIN32(error);
    }

    std::error_code error;
    std::filesystem::create_directories(directory, error);
    if (error) return HRESULT_FROM_WIN32(error.value());

    ComPtr<IShellLinkW> link;
    HRESULT status = CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER,
                                      IID_PPV_ARGS(link.GetAddressOf()));
    if (SUCCEEDED(status)) status = link->SetPath(GetExePath().c_str());
    if (SUCCEEDED(status)) status = link->SetWorkingDirectory(ExecutableDirectory().c_str());
    if (SUCCEEDED(status)) status = link->SetDescription(kAppName);
    ComPtr<IPersistFile> file;
    if (SUCCEEDED(status)) status = link.As(&file);
    if (FAILED(status)) return status;

    // 写入临时文件，再移动到最终位置。已有同名快捷方式时，移动会失败并保留原项。
    const auto temp = path + L"." + std::to_wstring(GetCurrentProcessId()) + L"." +
                      std::to_wstring(GetTickCount64()) + L".tmp";
    status = file->Save(temp.c_str(), FALSE);
    if (SUCCEEDED(status) && !MoveFileExW(temp.c_str(), path.c_str(), 0)) {
        status = HRESULT_FROM_WIN32(GetLastError());
    }
    DeleteFileW(temp.c_str());
    return status;
}

// 不是只看文件夹是否存在：真实创建一个临时文件再删除，确认当前进程拥有写入权。
bool ProbeDirectoryWritable(const std::wstring& dir, std::wstring& detail) {
    detail.clear();
    if (dir.empty()) {
        detail = i18n::Tr(L"路径为空", L"Empty path");
        return false;
    }
    wchar_t name[96]{};
    swprintf_s(name, L".tablemod-write-test-%lu-%llu", GetCurrentProcessId(),
               static_cast<unsigned long long>(GetTickCount64()));
    const std::wstring probe = JoinPath(dir, name);
    HANDLE file = CreateFileW(probe.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                              FILE_ATTRIBUTE_TEMPORARY, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        const DWORD code = GetLastError();
        detail = i18n::Tr(L"无法写入（", L"Cannot write (") + FormatWindowsError(code) + i18n::Tr(L"）", L")");
        return false;
    }
    const char payload[] = "ok";
    DWORD written = 0;
    const BOOL wrote = WriteFile(file, payload, 2, &written, nullptr);
    CloseHandle(file);
    DeleteFileW(probe.c_str());
    if (!wrote || written != 2) {
        detail = i18n::Tr(L"写入测试文件失败", L"Could not write the test file");
        return false;
    }
    return true;
}

bool EnsureWritableDirectory(const std::wstring& dir, std::wstring& detail) {
    detail.clear();
    if (dir.empty()) {
        detail = i18n::Tr(L"路径为空", L"Empty path");
        return false;
    }
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(dir), ec);
    if (ec) {
        detail = i18n::Tr(L"无法创建目录（", L"Cannot create folder (") + FormatWindowsError(static_cast<DWORD>(ec.value())) + i18n::Tr(L"）", L")");
        return false;
    }
    const DWORD attributes = GetFileAttributesW(dir.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES || !(attributes & FILE_ATTRIBUTE_DIRECTORY)) {
        detail = i18n::Tr(L"路径已存在但不是文件夹", L"Path exists but is not a folder");
        return false;
    }
    return ProbeDirectoryWritable(dir, detail);
}

bool HasExistingState(const std::wstring& dir) {
    const std::wstring state = JoinPath(dir, L"state.json");
    const std::wstring backup = state + L".bak";
    return GetFileAttributesW(state.c_str()) != INVALID_FILE_ATTRIBUTES ||
           GetFileAttributesW(backup.c_str()) != INVALID_FILE_ATTRIBUTES;
}

struct DataDirChoice {
    bool ok = false;
    std::wstring dir;
    std::wstring detail;
    bool fallback = false;
};

// 选择数据目录：
// 1) 用户通过 --data-dir 指定的位置；2) 已存在提醒数据的目录（优先继续使用，避免
//    从受限会话切回正常会话后“数据消失”）；3) 依次尝试 Roaming、Local、exe 旁便携目录、Temp。
DataDirChoice ChooseDataDirectory(const std::wstring& overrideDir) {
    if (!overrideDir.empty()) {
        std::wstring detail;
        if (EnsureWritableDirectory(overrideDir, detail)) {
            return {true, overrideDir, {}, false};
        }
        return {false, {}, i18n::Tr(L"无法使用指定的数据目录：\n", L"Cannot use the specified data folder:\n") + overrideDir + L"\n" + detail, false};
    }

    struct Candidate {
        std::wstring dir;
        std::wstring label;
    };
    std::vector<Candidate> candidates;
    const std::wstring roaming = KnownFolderPath(FOLDERID_RoamingAppData);
    const std::wstring local = KnownFolderPath(FOLDERID_LocalAppData);
    const std::wstring exeDir = ExecutableDirectory();
    const std::wstring temp = TempDirectory();
    if (!roaming.empty()) candidates.push_back({JoinPath(roaming, L"TableMod"), L"Roaming AppData"});
    if (!local.empty()) candidates.push_back({JoinPath(local, L"TableMod"), L"Local AppData"});
    if (!exeDir.empty()) candidates.push_back({JoinPath(exeDir, L"TableModData"), i18n::Tr(L"程序目录旁的便携目录", L"Portable folder beside the app")});
    if (!temp.empty()) candidates.push_back({JoinPath(temp, L"TableMod"), i18n::Tr(L"临时目录", L"Temporary folder")});

    // 先寻找已有数据。即使它位于便携目录等后备位置，也继续沿用它，避免同一份提醒因启动环境不同而“消失”。
    std::wstring blockedExisting;
    for (size_t i = 0; i < candidates.size(); ++i) {
        if (!HasExistingState(candidates[i].dir)) continue;
        std::wstring detail;
        if (ProbeDirectoryWritable(candidates[i].dir, detail)) {
            return {true, candidates[i].dir, {}, i != 0};
        }
        if (blockedExisting.empty()) blockedExisting = candidates[i].dir + L"：" + detail;
    }
    if (!blockedExisting.empty()) {
        return {false, {},
                i18n::Tr(L"检测到已有提醒数据，但当前无法写入该数据目录：\n", L"Existing reminders were found, but the data folder is not writable:\n") + blockedExisting +
                    i18n::Tr(L"\n\n请检查该文件夹的写入权限。为避免提醒被分成多份，程序没有改用空数据目录启动。", L"\n\nCheck folder permissions. To avoid splitting your reminders, the app did not start with an empty data folder."),
                false};
    }

    // 没有已有数据时，选择第一个真正可写的目录。
    std::wstring attempts;
    for (size_t i = 0; i < candidates.size(); ++i) {
        std::wstring detail;
        if (EnsureWritableDirectory(candidates[i].dir, detail)) {
            return {true, candidates[i].dir, {}, i != 0};
        }
        attempts += L"• " + candidates[i].dir + L"：" + detail + L"\n";
    }
    if (attempts.empty()) attempts = i18n::Tr(L"没有可用的候选目录。\n", L"No candidate folders available.\n");
    return {false, {},
            i18n::Tr(L"无法创建或写入数据目录。\n\n已尝试：\n", L"Cannot create or write to a data folder.\n\nTried:\n") + attempts +
                i18n::Tr(L"\n可以检查这些文件夹的写入权限，或把程序复制到可写目录后再启动。", L"\nCheck folder permissions or copy the app to a writable folder and restart."),
            false};
}

bool SetAutoStartRegistry(HKEY userRegistry, bool enable, std::wstring& detail) {
    HKEY key = nullptr;
    LSTATUS status = RegOpenKeyExW(userRegistry, kRunRegistryPath, 0, KEY_SET_VALUE, &key);
    if (status == ERROR_FILE_NOT_FOUND) {
        if (!enable) return true;
        status = RegCreateKeyExW(userRegistry, kRunRegistryPath, 0, nullptr, 0, KEY_SET_VALUE,
                                 nullptr, &key, nullptr);
    }
    if (status == ERROR_SUCCESS) {
        if (enable) {
            const std::wstring command = L"\"" + GetExePath() + L"\"";
            status = RegSetValueExW(key, kRunValueName, 0, REG_SZ,
                                    reinterpret_cast<const BYTE*>(command.c_str()),
                                    static_cast<DWORD>((command.size() + 1) * sizeof(wchar_t)));
        } else {
            status = RegDeleteValueW(key, kRunValueName);
            if (status == ERROR_FILE_NOT_FOUND) status = ERROR_SUCCESS;
        }
        RegCloseKey(key);
    }
    if (status == ERROR_ACCESS_DENIED) {
        detail = i18n::Tr(L"Windows 拒绝访问当前用户的启动项。请检查系统权限或安全软件的启动项保护设置。", L"Windows denied access to startup settings. Check system permissions or startup protection in security software.");
        return false;
    }
    if (status != ERROR_SUCCESS) {
        detail = i18n::Tr(L"无法修改启动项：", L"Cannot change startup settings: ") + FormatWindowsError(status);
        return false;
    }
    const auto saved = ReadAutoStart(userRegistry);
    if (saved.status != ERROR_SUCCESS || saved.IsCurrent() != enable) {
        detail = i18n::Tr(L"无法确认修改结果，请在 Windows 设置的“应用 → 启动”中检查 TableMod。", L"Could not verify the change. Check TableMod in Windows Settings > Apps > Startup.");
        return false;
    }
    return true;
}

void NormalizeLoadedData(AppData& data) {
    const int64_t now = NowSeconds();
    std::set<std::wstring> seen;
    for (auto& r : data.reminders) {
        r.title = model::Trim(r.title);
        r.note = model::Trim(r.note);
        if (r.title.empty()) r.title = i18n::Tr(L"未命名提醒", L"Untitled reminder");
        if (!r.undated && r.due <= 0) r.due = now + 3600;
        if (r.leadMinutes < 0) r.leadMinutes = 15;
        if (r.leadMinutes > 525600) r.leadMinutes = 525600;
        if (r.id.empty() || seen.count(r.id)) r.id = model::NewId();
        seen.insert(r.id);
        if (r.repeat == Repeat::None && r.completed) {
            r.snoozeUntil = 0;
            r.snoozeForDue = 0;
        }
        if (r.snoozeUntil > 0 && r.snoozeForDue != r.due) {
            r.snoozeUntil = 0;
            r.snoozeForDue = 0;
        }
        if (r.completed) {
            r.snoozeUntil = 0;
            r.snoozeForDue = 0;
        }
        if (r.createdAt <= 0) r.createdAt = now;
        if (r.updatedAt <= 0) r.updatedAt = now;
    }
}

} // namespace

void App::AfterMutation() {
    Tick();
}

bool App::PreserveCorruptFile(const std::wstring& path) {
    if (path.empty()) return false;
    const std::wstring destination = dataDir + L"\\state.corrupt.json";
    if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) return false;
    return MoveFileExW(path.c_str(), destination.c_str(), MOVEFILE_REPLACE_EXISTING) != FALSE;
}

bool App::Initialize(HINSTANCE instance, const std::wstring& dataDirOverride, std::wstring& error) {
    error.clear();
    hInst = instance;
    i18n::SetLanguage(data.settings.language);

    const DataDirChoice choice = ChooseDataDirectory(dataDirOverride);
    if (!choice.ok) {
        error = choice.detail;
        return false;
    }
    dataDir = choice.dir;
    dataDirIsFallback = choice.fallback;
    statePath = dataDir + L"\\state.json";

    // ---- 数据加载 ----
    AppData loaded;
    std::wstring loadDetail;
    const LoadOutcome outcome = LoadData(statePath, loaded, loadDetail);
    if (outcome == LoadOutcome::Ok) {
        data = std::move(loaded);
        i18n::SetLanguage(data.settings.language);
    } else if (outcome == LoadOutcome::RecoveredBackup) {
        const bool preserved = PreserveCorruptFile(statePath);
        data = std::move(loaded);
        i18n::SetLanguage(data.settings.language);
        startupNotice = loadDetail;
        if (preserved) startupNotice += i18n::Tr(L"\n\n原数据文件已保留为 state.corrupt.json。", L"\n\nThe original file was saved as state.corrupt.json.");
    } else if (outcome == LoadOutcome::Error) {
        const bool preserved = PreserveCorruptFile(statePath);
        data = AppData{};
        startupNotice = loadDetail;
        startupNotice += preserved ? i18n::Tr(L"\n\n原数据文件已保留为 state.corrupt.json，程序已以空数据启动。", L"\n\nThe original file was saved as state.corrupt.json. The app started with empty data.")
                                   : i18n::Tr(L"\n\n程序已以空数据启动。", L"\n\nThe app started with empty data.");
    } else {
        data = AppData{};
    }
    i18n::SetLanguage(data.settings.language);
    NormalizeLoadedData(data);

    // 保留用户在 Windows 中的选择。只有原路径已失效时才修复已开启的自启。
    const auto entry = ReadAutoStart(userRegistry);
    const auto shortcut = ReadStartupShortcut(StartupDirectory(startupDirectoryOverride));
    if (entry.status == ERROR_SUCCESS || SUCCEEDED(shortcut.status)) {
        const bool wasEnabled = data.settings.autoStart;
        data.settings.autoStart = shortcut.current || entry.IsCurrent();
        if (!data.settings.autoStart && !shortcut.exists && wasEnabled && dataDirOverride.empty() && entry.IsMissingCopy() &&
            _wcsicmp(PathFindFileNameW(GetExePath().c_str()), L"TableMod.exe") == 0) {
            std::wstring detail;
            data.settings.autoStart = SetAutoStartRegistry(userRegistry, true, detail);
            if (!data.settings.autoStart) {
                if (!startupNotice.empty()) startupNotice += L"\n\n";
                startupNotice += detail;
            }
        }
    }

    // ---- GDI+ 与窗口类 ----
    Gdiplus::GdiplusStartupInput input;
    if (GdiplusStartup(&gdiplusToken, &input, nullptr) != Gdiplus::Ok) {
        error = i18n::Tr(L"无法初始化图形组件。", L"Could not initialize graphics.");
        return false;
    }

    data.settings.appearance.fontFamily = ui::ResolveFont(data.settings.appearance.fontFamily);

    WNDCLASSEXW controllerClass{};
    controllerClass.cbSize = sizeof(controllerClass);
    controllerClass.lpfnWndProc = &App::ControllerWndProc;
    controllerClass.hInstance = hInst;
    controllerClass.lpszClassName = kControllerClass;
    RegisterClassExW(&controllerClass);

    if (!WidgetRegisterClass(hInst) || !ManagerRegisterClass(hInst) ||
        !EditorRegisterClass(hInst) || !PopupRegisterClass(hInst)) {
        error = i18n::Tr(L"无法注册窗口类。", L"Could not register window classes.");
        return false;
    }

    iconSmall = static_cast<HICON>(LoadImageW(hInst, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON,
                                              GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON),
                                              LR_DEFAULTCOLOR));
    iconBig = static_cast<HICON>(LoadImageW(hInst, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON,
                                            GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON),
                                            LR_DEFAULTCOLOR));
    if (!iconSmall) iconSmall = LoadIconW(nullptr, IDI_APPLICATION);
    if (!iconBig) iconBig = LoadIconW(nullptr, IDI_APPLICATION);

    controller = CreateWindowExW(0, kControllerClass, L"TableMod.Controller", WS_OVERLAPPED,
                                 0, 0, 0, 0, nullptr, nullptr, hInst, nullptr);
    if (!controller) {
        error = i18n::Tr(L"无法创建程序控制窗口。", L"Could not create the controller window.");
        Shutdown();
        return false;
    }
    msgTaskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");

    widget = WidgetCreate();
    if (!widget) {
        error = i18n::Tr(L"无法创建桌面挂件。", L"Could not create the desktop widget.");
        Shutdown();
        return false;
    }

    initialized = true;
    AddTrayIcon();

    // 初次 Tick 负责：展示挂件、补发已到期提醒、计算下一次唤醒时间。
    Tick();
    return true;
}

void App::Shutdown() {
    RemoveTrayIcon();
    if (appearance) DestroyWindow(appearance);
    if (widget) WidgetDestroy();
    if (editor) EditorDestroy();
    if (manager) ManagerDestroy();
    if (popup) PopupDestroy();
    if (controller) {
        DestroyWindow(controller);
        controller = nullptr;
    }
    if (iconSmall) {
        DestroyIcon(iconSmall);
        iconSmall = nullptr;
    }
    if (iconBig) {
        DestroyIcon(iconBig);
        iconBig = nullptr;
    }
    if (gdiplusToken) {
        Gdiplus::GdiplusShutdown(gdiplusToken);
        gdiplusToken = 0;
    }
    initialized = false;
    exiting = false;
}

void App::Exit() {
    if (exiting) return;
    exiting = true;

    // 还没被用户处理的弹窗（包括排队中的）在下次启动时重新提醒。
    auto restoreUnhandled = [this](const PopupTicket& t) {
        Reminder* r = Find(t.id);
        if (!r || r->completed || r->undated || r->due != t.due) return;
        const bool snoozePending = (r->snoozeUntil > 0 && r->snoozeForDue == r->due);
        if (!snoozePending) r->lastNotifiedDue = 0;
    };
    if (activePopupValid) restoreUnhandled(activePopup);
    for (const auto& t : popupQueue) restoreUnhandled(t);
    activePopupValid = false;
    popupQueue.clear();

    SaveState();
    RemoveTrayIcon();
    if (controller) {
        HWND old = controller;
        controller = nullptr;
        DestroyWindow(old);
    }
}

bool App::SaveState() {
    if (statePath.empty()) return false;
    std::wstring detail;
    if (!SaveData(statePath, data, detail)) {
        lastSaveError = detail;
        if (!saveErrorShown && initialized && !exiting) {
            saveErrorShown = true;
            const std::wstring text = std::wstring(kAppName) + i18n::Tr(L" 无法保存数据：\n", L" could not save data:\n") + detail +
                                      i18n::Tr(L"\n\n请检查磁盘空间以及数据目录的写入权限。", L"\n\nCheck disk space and data folder permissions.");
            ui::ShowMessage(appearance ? appearance : (manager && IsWindowVisible(manager) ? manager : nullptr), text.c_str(),
                        kAppName, MB_OK | MB_ICONERROR);
        }
        return false;
    }
    lastSaveError.clear();
    return true;
}

Reminder* App::Find(const std::wstring& id, size_t* index) {
    for (size_t i = 0; i < data.reminders.size(); ++i) {
        if (data.reminders[i].id == id) {
            if (index) *index = i;
            return &data.reminders[i];
        }
    }
    return nullptr;
}

const Reminder* App::Find(const std::wstring& id, size_t* index) const {
    for (size_t i = 0; i < data.reminders.size(); ++i) {
        if (data.reminders[i].id == id) {
            if (index) *index = i;
            return &data.reminders[i];
        }
    }
    return nullptr;
}

int App::ActiveCount() const {
    int count = 0;
    for (const auto& r : data.reminders) {
        if (!r.completed) ++count;
    }
    return count;
}

bool App::HasOverdue() const {
    const int64_t now = Now();
    for (const auto& r : data.reminders) {
        if (!r.completed && !r.undated && r.due <= now) return true;
    }
    return false;
}

std::vector<const Reminder*> App::ActiveSorted() const {
    std::vector<const Reminder*> items;
    for (const auto& r : data.reminders) {
        if (!r.completed) items.push_back(&r);
    }
    std::sort(items.begin(), items.end(), [](const Reminder* a, const Reminder* b) {
        if (a->undated != b->undated) return !a->undated;
        if (a->due != b->due) return a->due < b->due;
        return a->createdAt < b->createdAt;
    });
    return items;
}

std::vector<const Reminder*> App::CompletedSorted() const {
    std::vector<const Reminder*> items;
    for (const auto& r : data.reminders) {
        if (r.completed) items.push_back(&r);
    }
    std::sort(items.begin(), items.end(), [](const Reminder* a, const Reminder* b) {
        if (a->completedAt != b->completedAt) return a->completedAt > b->completedAt;
        return a->due > b->due;
    });
    return items;
}

bool App::IsPending(const std::wstring& id, int64_t due) const {
    if (activePopupValid && activePopup.id == id && activePopup.due == due) return true;
    for (const auto& t : popupQueue) {
        if (t.id == id && t.due == due) return true;
    }
    return false;
}

void App::CancelPending(const std::wstring& id) {
    popupQueue.erase(std::remove_if(popupQueue.begin(), popupQueue.end(),
                                    [&](const PopupTicket& t) { return t.id == id; }),
                     popupQueue.end());
    if (activePopupValid && activePopup.id == id) {
        activePopupValid = false;
        activePopup = PopupTicket{};
        PopupHide();
    }
}

void App::ReconcilePopups() {
    if (activePopupValid) {
        Reminder* r = Find(activePopup.id);
        if (!r || r->completed || r->undated || r->due != activePopup.due || r->lastNotifiedDue != r->due) {
            activePopupValid = false;
            PopupHide();
        } else {
            return;
        }
    }

    while (!popupQueue.empty()) {
        PopupTicket ticket = popupQueue.front();
        popupQueue.pop_front();
        Reminder* r = Find(ticket.id);
        if (!r || r->completed || r->undated || r->due != ticket.due) continue;
        if (r->lastNotifiedDue != r->due) continue;
        activePopup = ticket;
        activePopupValid = true;
        PopupShowFor(*r, ticket.due);
        if (data.settings.soundEnabled) {
            MessageBeep(MB_ICONASTERISK);
        }
        return;
    }
    PopupHide();
}

void App::Tick() {
    if (!initialized) return;
    const int64_t now = Now();
    bool dirty = false;

    // 清理已经失效的稍后提醒标记。
    for (auto& r : data.reminders) {
        if (r.snoozeUntil > 0 && r.snoozeForDue != r.due) {
            r.snoozeUntil = 0;
            r.snoozeForDue = 0;
            dirty = true;
        }
    }

    // 1) 推进过期的重复提醒，或跳过错失过久的旧周期。
    for (auto& r : data.reminders) {
        if (r.completed || !model::IsRepeating(r)) continue;
        if (r.due > now) continue;
        const bool pending = IsPending(r.id, r.due);
        if (pending) continue;
        const bool snoozeActive = (r.snoozeUntil > 0 && r.snoozeForDue == r.due);
        const bool tooOld = (now - r.due > model::kRepeatCatchUpSeconds);
        const bool alreadyHandled = (!snoozeActive && r.lastNotifiedDue == r.due);
        if (tooOld || alreadyHandled) {
            const int64_t next = model::NextOccurrenceAfter(r, now);
            if (next > 0) {
                r.due = next;
                r.lastNotifiedDue = 0;
                r.snoozeUntil = 0;
                r.snoozeForDue = 0;
                dirty = true;
            }
        }
    }

    // 2) 找出需要弹出提醒的周期：稍后提醒到点，或到达“目标时间 - 提前量”。
    for (auto& r : data.reminders) {
        if (r.completed || r.undated) continue;
        if (IsPending(r.id, r.due)) continue;

        const bool snoozeActive = (r.snoozeUntil > 0 && r.snoozeForDue == r.due);
        if (snoozeActive) {
            if (now >= r.snoozeUntil) {
                r.snoozeUntil = 0;
                r.snoozeForDue = 0;
                r.lastNotifiedDue = r.due;
                popupQueue.push_back({r.id, r.due});
                dirty = true;
            }
            continue;
        }

        if (r.lastNotifiedDue != r.due) {
            const int64_t trigger = r.due - static_cast<int64_t>(r.leadMinutes) * 60;
            if (now >= trigger) {
                if (r.repeat != Repeat::None && r.due < now &&
                    now - r.due > model::kRepeatCatchUpSeconds) {
                    continue;
                }
                popupQueue.push_back({r.id, r.due});
                r.lastNotifiedDue = r.due;
                dirty = true;
            }
        }
    }

    if (dirty) SaveState();

    ReconcilePopups();

    if (!trayAdded) AddTrayIcon();
    if (widget) WidgetRefresh();
    if (appearance) InvalidateRect(appearance, nullptr, FALSE);
    if (manager) ManagerRefresh();
    UpdateTrayTip();
    ScheduleTimer();
}

void App::ScheduleTimer() {
    if (!controller || exiting) return;
    const int64_t nowMs = NowMillis();
    const int64_t nowSec = nowMs / 1000;
    const int64_t remainder = nowMs % 1000;

    int64_t minWait = 60000 - (nowMs % 60000);
    if (minWait <= 0 || minWait > 60000) minWait = 60000;

    auto consider = [&](int64_t targetSec) {
        int64_t delta = (targetSec - nowSec) * 1000 - remainder;
        if (delta < minWait) minWait = delta;
    };

    for (const auto& r : data.reminders) {
        if (r.completed || r.undated) continue;
        if (IsPending(r.id, r.due)) continue;
        const bool snoozeActive = (r.snoozeUntil > 0 && r.snoozeForDue == r.due);
        if (snoozeActive) {
            consider(r.snoozeUntil);
            continue;
        }
        if (r.repeat != Repeat::None) {
            if (r.lastNotifiedDue == r.due) {
                consider(r.due + 1); // 到点后推进重复周期
            } else {
                consider(r.due - static_cast<int64_t>(r.leadMinutes) * 60);
            }
        } else {
            if (r.lastNotifiedDue != r.due) {
                consider(r.due - static_cast<int64_t>(r.leadMinutes) * 60);
            }
        }
    }

    if (minWait < 30) minWait = 30;
    if (minWait > 60000) minWait = 60000;
    SetTimer(controller, kSchedulerTimerId, static_cast<UINT>(minWait), nullptr);
}

void App::CompleteReminder(const std::wstring& id) {
    Reminder* r = Find(id);
    if (!r || r->completed) return;
    CancelPending(id);
    const int64_t now = Now();
    if (model::IsRepeating(*r)) {
        const int64_t next = model::NextAfterHandling(*r, now);
        if (next > 0) {
            r->due = next;
            r->lastNotifiedDue = 0;
            r->snoozeUntil = 0;
            r->snoozeForDue = 0;
            r->updatedAt = now;
        } else {
            r->completed = true;
            r->completedAt = now;
            r->updatedAt = now;
            r->snoozeUntil = 0;
            r->snoozeForDue = 0;
        }
    } else {
        r->completed = true;
        r->completedAt = now;
        r->updatedAt = now;
        r->snoozeUntil = 0;
        r->snoozeForDue = 0;
    }
    SaveState();
    Tick();
}

void App::DeleteReminder(const std::wstring& id) {
    CancelPending(id);
    const auto it = std::remove_if(data.reminders.begin(), data.reminders.end(),
                                   [&](const Reminder& r) { return r.id == id; });
    if (it == data.reminders.end()) {
        Tick();
        return;
    }
    data.reminders.erase(it, data.reminders.end());
    SaveState();
    Tick();
}

void App::RestoreReminder(const std::wstring& id) {
    Reminder* r = Find(id);
    if (!r || !r->completed) return;
    r->completed = false;
    r->completedAt = 0;
    r->lastNotifiedDue = 0;
    r->snoozeUntil = 0;
    r->snoozeForDue = 0;
    r->updatedAt = Now();
    SaveState();
    Tick();
}

bool App::UpsertReminder(const std::wstring& editId, const Reminder& draft) {
    const int64_t now = Now();
    Reminder candidate = draft;
    candidate.title = model::Trim(candidate.title);
    candidate.note = model::Trim(candidate.note);
    if (candidate.title.empty()) return false;
    if (candidate.leadMinutes < 0) candidate.leadMinutes = 0;
    if (candidate.leadMinutes > 525600) candidate.leadMinutes = 525600;

    if (candidate.undated) {
        model::ClearSchedule(candidate);
    } else if (candidate.repeat != Repeat::None) {
        if (!model::NormalizeFutureDue(candidate, now)) return false;
    } else {
        if (candidate.due <= now) return false;
        candidate.lastNotifiedDue = 0;
        candidate.snoozeUntil = 0;
        candidate.snoozeForDue = 0;
    }

    if (editId.empty()) {
        candidate.id = model::NewId();
        candidate.completed = false;
        candidate.completedAt = 0;
        candidate.createdAt = now;
        candidate.updatedAt = now;
        data.reminders.push_back(candidate);
        SaveState();
        return true;
    }

    Reminder* existing = Find(editId);
    if (!existing) return false;
    CancelPending(editId);
    existing->title = candidate.title;
    existing->note = candidate.note;
    existing->undated = candidate.undated;
    existing->due = candidate.due;
    existing->repeat = candidate.repeat;
    existing->leadMinutes = candidate.leadMinutes;
    existing->completed = false;
    existing->completedAt = 0;
    existing->lastNotifiedDue = 0;
    existing->snoozeUntil = 0;
    existing->snoozeForDue = 0;
    existing->updatedAt = now;
    SaveState();
    return true;
}

void App::PopupDismiss() {
    if (!activePopupValid) return;
    activePopupValid = false;
    activePopup = PopupTicket{};
    PopupHide();
    Tick();
}

void App::PopupSnooze(int minutes) {
    if (!activePopupValid) return;
    Reminder* r = Find(activePopup.id);
    if (!r || r->completed || r->undated || r->due != activePopup.due) {
        activePopupValid = false;
        PopupHide();
        Tick();
        return;
    }
    const int64_t now = Now();
    r->snoozeUntil = now + static_cast<int64_t>(minutes) * 60;
    r->snoozeForDue = r->due;
    r->lastNotifiedDue = r->due;
    r->updatedAt = now;
    activePopupValid = false;
    activePopup = PopupTicket{};
    PopupHide();
    SaveState();
    Tick();
}

void App::PopupComplete() {
    if (!activePopupValid) return;
    const std::wstring id = activePopup.id;
    CompleteReminder(id); // 内部会取消当前弹窗并继续 Tick
}

void App::ToggleSound() {
    data.settings.soundEnabled = !data.settings.soundEnabled;
    SaveState();
    Tick();
}

void App::ToggleWidgetTopmost() {
    data.settings.widgetTopmost = !data.settings.widgetTopmost;
    SaveState();
    SyncWidgetZOrder();
    Tick();
}

void App::SetWidgetVisible(bool visible) {
    if (data.settings.widgetVisible == visible) return;
    data.settings.widgetVisible = visible;
    SaveState();
    Tick();
    SyncWidgetZOrder();
}

void App::ToggleWidgetVisible() {
    SetWidgetVisible(!data.settings.widgetVisible);
}

LSTATUS App::CheckAutoStartAccess() const {
    const auto directory = StartupDirectory(startupDirectoryOverride);
    if (directory.empty()) return ERROR_PATH_NOT_FOUND;
    HANDLE handle = CreateFileW(directory.c_str(), FILE_ADD_FILE | FILE_LIST_DIRECTORY,
                                FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    if (handle == INVALID_HANDLE_VALUE) return GetLastError();
    CloseHandle(handle);
    return ERROR_SUCCESS;
}

bool App::IsAutoStartEnabled() const {
    const auto entry = ReadAutoStart(userRegistry);
    const auto shortcut = ReadStartupShortcut(StartupDirectory(startupDirectoryOverride));
    if (entry.IsCurrent() || shortcut.current) return true;
    return FAILED(shortcut.status) && entry.status != ERROR_SUCCESS && data.settings.autoStart;
}

void App::ToggleAutoStart() {
    const auto directory = StartupDirectory(startupDirectoryOverride);
    const auto shortcut = ReadStartupShortcut(directory);
    const auto entry = ReadAutoStart(userRegistry);
    const bool legacy = entry.IsCurrent();
    const bool target = !shortcut.current && !legacy;
    std::wstring detail;
    HRESULT status = shortcut.status;
    if (SUCCEEDED(status) && target && shortcut.exists) {
        detail = i18n::Tr(L"启动文件夹中已有同名快捷方式。请在 Windows 的启动应用中检查 TableMod。", L"A shortcut with the same name exists. Check TableMod in Windows Startup Apps.");
    } else if (SUCCEEDED(status) && target && !entry.command.empty()) {
        detail = i18n::Tr(L"已存在其他 TableMod 自启项。请先在 Windows 的启动应用中检查该项。", L"Another TableMod startup entry exists. Check it in Windows Startup Apps.");
    } else if (SUCCEEDED(status) && (!legacy || SetAutoStartRegistry(userRegistry, false, detail))) {
        if (target || shortcut.current) status = SetStartupShortcut(directory, target);
    }
    if (FAILED(status) && detail.empty()) {
        const DWORD error = HRESULT_FACILITY(status) == FACILITY_WIN32 ? HRESULT_CODE(status) : static_cast<DWORD>(status);
        detail = i18n::Tr(L"无法修改当前用户的启动文件夹：", L"Cannot modify the current user's Startup folder: ") + FormatWindowsError(error);
    }
    if (detail.empty() && IsAutoStartEnabled() == target) {
        data.settings.autoStart = target;
        SaveState();
        Tick();
        return;
    }
    const HWND owner = manager && IsWindowVisible(manager) ? manager : nullptr;
    if (status == E_ACCESSDENIED || status == STG_E_ACCESSDENIED) {
        const wchar_t* message = HasLowIntegrity()
            ? i18n::Tr(L"此 TableMod 实例以低完整性级别运行。Windows 不允许它修改登录自启。\n\n"
                       L"是否打开 Windows 的“启动应用”设置？",
                       L"This instance runs at low integrity. Windows blocks changes to sign-in startup.\n\nOpen Windows Startup Apps?")
            : i18n::Tr(L"Windows 拒绝 TableMod 修改登录自启。\n\n"
                       L"是否打开 Windows 的“启动应用”设置？",
                       L"Windows denied changes to sign-in startup.\n\nOpen Windows Startup Apps?");
        if (ui::ShowMessage(owner, message, kAppName, MB_YESNO | MB_ICONWARNING) == IDYES) {
            const auto result = ShellExecuteW(owner, L"open", L"ms-settings:startupapps",
                                              nullptr, nullptr, SW_SHOWNORMAL);
            if (reinterpret_cast<INT_PTR>(result) <= 32) {
                ui::ShowMessage(owner, i18n::Tr(L"无法打开 Windows 设置。请在 Windows 设置中进入“应用 → 启动”。", L"Could not open Windows Settings. Go to Apps > Startup."),
                                kAppName, MB_OK | MB_ICONWARNING);
            }
        }
        return;
    }
    if (detail.empty()) detail = i18n::Tr(L"无法确认修改结果，请在 Windows 的启动应用中检查 TableMod。", L"Could not verify the change. Check TableMod in Windows Startup Apps.");
    const std::wstring text = i18n::Tr(L"无法修改开机自启设置。\n\n", L"Cannot change startup settings.\n\n") + detail;
    ui::ShowMessage(owner, text.c_str(), kAppName, MB_OK | MB_ICONWARNING);
}

void App::ShowLaunchWindows(bool showManager) {
    if (showManager) OpenManager();

    // 有编辑窗口或模态对话框时，优先保留用户当前操作的窗口。
    if (editor || appearance || (manager && !IsWindowEnabled(manager))) return;

    // 启动时把已启用的挂件带到前面，保留键盘焦点和常驻置顶设置。
    if (data.settings.widgetVisible && widget && IsWindowVisible(widget)) {
        SetWindowPos(widget, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
}

void App::OpenManager(const std::wstring& focusId) {
    if (editor) {
        SetForegroundWindow(editor);
        return;
    }
    ManagerShow(focusId);
    SyncWidgetZOrder();
}

void App::OpenEditor(const std::wstring& id) {
    if (editor) {
        SetForegroundWindow(editor);
        return;
    }
    if (id.empty()) {
        // 新建前让管理页回到“待提醒”标签，保存后立刻能看到新事项。
        ManagerShow(L"");
    } else if (!manager || !IsWindowVisible(manager) || IsIconic(manager)) {
        ManagerShow(id);
    }
    std::wstring error;
    if (!EditorOpen(id, error)) {
        ui::ShowMessage(manager, error.c_str(), kAppName, MB_OK | MB_ICONWARNING);
    }
    SyncWidgetZOrder();
}

void App::CloseEditor() {
    EditorClose();
    if (manager && IsWindowVisible(manager) && !IsIconic(manager)) {
        SetForegroundWindow(manager);
        InvalidateRect(manager, nullptr, FALSE);
    }
}

void App::HandleCommand(int command) {
    switch (command) {
        case CMD_OPEN_MANAGER:
            OpenManager();
            break;
        case CMD_NEW_REMINDER:
            if (!editor) {
                OpenManager();
                if (!editor) OpenEditor(L"");
            } else {
                SetForegroundWindow(editor);
            }
            break;
        case CMD_TOGGLE_WIDGET:
            ToggleWidgetVisible();
            break;
        case CMD_TOGGLE_TOPMOST:
            ToggleWidgetTopmost();
            break;
        case CMD_TOGGLE_SOUND:
            ToggleSound();
            break;
        case CMD_TOGGLE_AUTOSTART:
            ToggleAutoStart();
            break;
        case CMD_APPEARANCE:
            if (editor) SetForegroundWindow(editor);
            else AppearanceShow();
            break;
        case CMD_EXIT:
            Exit();
            break;
        case CMD_OPEN_DATA_FOLDER:
            OpenDataFolder();
            break;
        default:
            break;
    }
}

void App::OpenDataFolder() {
    if (dataDir.empty()) return;
    const HINSTANCE result = ShellExecuteW(nullptr, L"open", dataDir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    if (reinterpret_cast<INT_PTR>(result) <= 32) {
        const std::wstring text = i18n::Tr(L"无法打开数据文件夹：\n", L"Cannot open data folder:\n") + dataDir;
        ui::ShowMessage(manager && IsWindowVisible(manager) ? manager : nullptr, text.c_str(),
                    kAppName, MB_OK | MB_ICONWARNING);
    }
}

void App::ShowAppMenu(HWND owner, POINT pt) {
    if (!owner) owner = controller;
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    AppendMenuW(menu, MF_STRING, CMD_OPEN_MANAGER, i18n::Tr(L"打开提醒管理", L"Manager"));
    AppendMenuW(menu, MF_STRING, CMD_NEW_REMINDER, i18n::Tr(L"新建提醒", L"New reminder"));
    AppendMenuW(menu, MF_STRING, CMD_APPEARANCE, i18n::Tr(L"外观设置…", L"Appearance..."));
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING | (data.settings.widgetVisible ? MF_CHECKED : 0),
                CMD_TOGGLE_WIDGET, i18n::Tr(L"显示桌面挂件", L"Show widget"));
    AppendMenuW(menu, MF_STRING | (data.settings.widgetTopmost ? MF_CHECKED : 0),
                CMD_TOGGLE_TOPMOST, i18n::Tr(L"挂件始终置顶", L"Always on top"));
    AppendMenuW(menu, MF_STRING | (data.settings.soundEnabled ? MF_CHECKED : 0),
                CMD_TOGGLE_SOUND, i18n::Tr(L"提醒提示音", L"Sound"));
    AppendMenuW(menu, MF_STRING | (IsAutoStartEnabled() ? MF_CHECKED : 0),
                CMD_TOGGLE_AUTOSTART, i18n::Tr(L"开机自动启动", L"Auto-start"));
    AppendMenuW(menu, MF_STRING, CMD_OPEN_DATA_FOLDER, i18n::Tr(L"打开数据文件夹", L"Data folder"));
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    const std::wstring exitLabel = std::wstring(i18n::Tr(L"退出 ", L"Exit ")) + kAppName;
    AppendMenuW(menu, MF_STRING, CMD_EXIT, exitLabel.c_str());
    SetMenuDefaultItem(menu, CMD_OPEN_MANAGER, FALSE);

    const int command = ui::ShowPopupMenu(owner, menu, pt);
    if (command) HandleCommand(command);
    SyncWidgetZOrder();
}

void App::SyncWidgetZOrder() {
    if (!widget) return;
    const bool managerOnScreen = manager && IsWindowVisible(manager) && !IsIconic(manager);
    const bool shouldTop = data.settings.widgetTopmost && !managerOnScreen && !appearance;
    SetWindowPos(widget, shouldTop ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    if (!shouldTop && !managerOnScreen) {
        SetWindowPos(widget, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
    if (popup && IsWindowVisible(popup)) {
        SetWindowPos(popup, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
}

void App::AddTrayIcon() {
    if (!controller || trayAdded) return;
    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = controller;
    nid.uID = 1;
    nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    nid.uCallbackMessage = WM_APP_TRAY;
    nid.hIcon = iconSmall;
    wcscpy_s(nid.szTip, kAppName);
    if (Shell_NotifyIconW(NIM_ADD, &nid)) {
        trayAdded = true;
        lastTrayTip.clear();
        UpdateTrayTip();
    }
}

void App::RemoveTrayIcon() {
    if (!trayAdded || !controller) return;
    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = controller;
    nid.uID = 1;
    Shell_NotifyIconW(NIM_DELETE, &nid);
    trayAdded = false;
}

void App::UpdateTrayTip() {
    if (!trayAdded || !controller) return;
    const int64_t now = Now();
    const auto active = ActiveSorted();
    int overdue = 0;
    int undated = 0;
    const Reminder* next = nullptr;
    for (const Reminder* r : active) {
        if (r->undated) {
            ++undated;
        } else if (r->due <= now) {
            ++overdue;
        } else if (!next) {
            next = r;
        }
    }

    std::wstring tip;
    if (overdue > 0) {
        tip = std::wstring(kAppName) + L" · " + std::to_wstring(overdue) + i18n::Tr(L" 条已到时间", L" due");
    } else if (next) {
        tip = std::wstring(kAppName) + L" · " + model::FormatDateText(next->due, now) + L"  " + next->title;
    } else if (undated > 0) {
        tip = std::wstring(kAppName) + L" · " + std::to_wstring(undated) + i18n::Tr(L" 条待办", undated == 1 ? L" to-do" : L" to-dos");
    } else {
        tip = std::wstring(kAppName) + i18n::Tr(L" · 暂无待提醒事项", L" · No pending reminders");
    }
    if (tip.size() > 120) tip = tip.substr(0, 119) + L"…";
    if (tip == lastTrayTip) return;

    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = controller;
    nid.uID = 1;
    nid.uFlags = NIF_TIP;
    wcscpy_s(nid.szTip, tip.c_str());
    Shell_NotifyIconW(NIM_MODIFY, &nid);
    lastTrayTip = tip;
}

void App::TrayMessage(WPARAM wParam, LPARAM lParam) {
    (void)wParam;
    const UINT event = static_cast<UINT>(lParam);
    if (event == WM_LBUTTONUP || event == WM_LBUTTONDBLCLK) {
        OpenManager();
        return;
    }
    if (event == WM_RBUTTONUP || event == WM_CONTEXTMENU) {
        POINT pt{};
        GetCursorPos(&pt);
        HWND owner = controller;
        if (manager && IsWindowVisible(manager) && !IsIconic(manager)) owner = manager;
        else if (widget && IsWindowVisible(widget)) owner = widget;
        ShowAppMenu(owner, pt);
    }
}

LRESULT CALLBACK App::ControllerWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    App* app = g_app;
    if (!app) return DefWindowProcW(hwnd, msg, wParam, lParam);

    if (app->msgTaskbarCreated != 0 && msg == app->msgTaskbarCreated) {
        app->trayAdded = false;
        app->lastTrayTip.clear();
        app->AddTrayIcon();
        app->UpdateTrayTip();
        return 0;
    }

    switch (msg) {
        case WM_TIMER:
            if (wParam == kSchedulerTimerId) app->Tick();
            return 0;
        case WM_APP_TRAY:
            app->TrayMessage(wParam, lParam);
            return 0;
        case WM_APP_SHOW_MANAGER:
            app->ShowLaunchWindows(true);
            return 0;
        case WM_COMMAND:
            if (lParam == 0) app->HandleCommand(LOWORD(wParam));
            return 0;
        case WM_TIMECHANGE:
            app->Tick();
            return 0;
        case WM_POWERBROADCAST:
            if (wParam == PBT_APMRESUMEAUTOMATIC || wParam == PBT_APMRESUMESUSPEND ||
                wParam == PBT_APMRESUMECRITICAL) {
                app->Tick();
            }
            return TRUE;
        case WM_QUERYENDSESSION:
            app->SaveState();
            return TRUE;
        case WM_ENDSESSION:
            if (wParam) app->SaveState();
            return 0;
        case WM_CLOSE:
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        default:
            break;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}
