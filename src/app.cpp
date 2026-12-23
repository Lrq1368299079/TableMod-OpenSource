#include "app.h"

#include "storage.h"
#include "ui.h"
#include "resource.h"

#include <gdiplus.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>

#include <algorithm>
#include <filesystem>
#include <set>
#include <string>

using model::NowMillis;
using model::NowSeconds;

App* g_app = nullptr;

namespace {

std::wstring GetExePath() {
    std::wstring buffer(32768, L'\0');
    const DWORD length = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
    buffer.resize(length);
    return buffer;
}

std::wstring FormatWindowsError(DWORD code) {
    wchar_t* text = nullptr;
    const DWORD size = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM |
                                          FORMAT_MESSAGE_IGNORE_INSERTS,
                                      nullptr, code, 0, reinterpret_cast<wchar_t*>(&text), 0, nullptr);
    std::wstring result;
    if (size && text) {
        result.assign(text, size);
        while (!result.empty() && (result.back() == L'\r' || result.back() == L'\n' || result.back() == L' ')) {
            result.pop_back();
        }
    } else {
        result = L"错误 " + std::to_wstring(code);
    }
    if (text) LocalFree(text);
    return result;
}

constexpr wchar_t kRunRegistryPath[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";

bool SetAutoStartRegistry(bool enable, std::wstring& detail) {
    detail.clear();
    HKEY key = nullptr;
    if (enable) {
        const LSTATUS open = RegCreateKeyExW(HKEY_CURRENT_USER, kRunRegistryPath, 0, nullptr, 0,
                                             KEY_WRITE, nullptr, &key, nullptr);
        if (open != ERROR_SUCCESS) {
            detail = L"无法打开开机启动设置：" + FormatWindowsError(static_cast<DWORD>(open));
            return false;
        }
        const std::wstring command = L"\"" + GetExePath() + L"\"";
        const LSTATUS set = RegSetValueExW(key, kRunValueName, 0, REG_SZ,
                                           reinterpret_cast<const BYTE*>(command.c_str()),
                                           static_cast<DWORD>((command.size() + 1) * sizeof(wchar_t)));
        RegCloseKey(key);
        if (set != ERROR_SUCCESS) {
            detail = L"无法写入开机启动设置：" + FormatWindowsError(static_cast<DWORD>(set));
            return false;
        }
        return true;
    }

    const LSTATUS open = RegOpenKeyExW(HKEY_CURRENT_USER, kRunRegistryPath, 0, KEY_SET_VALUE, &key);
    if (open == ERROR_FILE_NOT_FOUND) return true;
    if (open != ERROR_SUCCESS) {
        detail = L"无法打开开机启动设置：" + FormatWindowsError(static_cast<DWORD>(open));
        return false;
    }
    const LSTATUS del = RegDeleteValueW(key, kRunValueName);
    RegCloseKey(key);
    if (del != ERROR_SUCCESS && del != ERROR_FILE_NOT_FOUND) {
        detail = L"无法移除开机启动设置：" + FormatWindowsError(static_cast<DWORD>(del));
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
        if (r.title.empty()) r.title = L"未命名提醒";
        if (r.due <= 0) r.due = now + 3600;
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

    if (!dataDirOverride.empty()) {
        dataDir = dataDirOverride;
    } else {
        PWSTR roaming = nullptr;
        if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &roaming)) && roaming) {
            dataDir = roaming;
            CoTaskMemFree(roaming);
            dataDir += L"\\TableMod";
        } else {
            wchar_t env[MAX_PATH]{};
            if (GetEnvironmentVariableW(L"APPDATA", env, MAX_PATH) > 0) {
                dataDir = std::wstring(env) + L"\\TableMod";
            } else {
                wchar_t temp[MAX_PATH]{};
                GetTempPathW(MAX_PATH, temp);
                dataDir = std::wstring(temp) + L"TableMod";
            }
        }
    }

    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(dataDir), ec);
    if (ec) {
        error = L"无法创建数据目录：" + dataDir;
        return false;
    }
    statePath = dataDir + L"\\state.json";

    // ---- 数据加载 ----
    AppData loaded;
    std::wstring loadDetail;
    const LoadOutcome outcome = LoadData(statePath, loaded, loadDetail);
    if (outcome == LoadOutcome::Ok) {
        data = std::move(loaded);
    } else if (outcome == LoadOutcome::RecoveredBackup) {
        const bool preserved = PreserveCorruptFile(statePath);
        data = std::move(loaded);
        startupNotice = loadDetail;
        if (preserved) startupNotice += L"\n\n原数据文件已保留为 state.corrupt.json。";
    } else if (outcome == LoadOutcome::Error) {
        const bool preserved = PreserveCorruptFile(statePath);
        data = AppData{};
        startupNotice = loadDetail;
        startupNotice += preserved ? L"\n\n原数据文件已保留为 state.corrupt.json，程序已以空数据启动。"
                                   : L"\n\n程序已以空数据启动。";
    } else {
        data = AppData{};
    }
    NormalizeLoadedData(data);

    // 开机自启以注册表为准，同时修正程序被移动后的启动路径。
    data.settings.autoStart = IsAutoStartEnabled();
    if (data.settings.autoStart) {
        std::wstring ignored;
        if (!SetAutoStartRegistry(true, ignored)) {
            data.settings.autoStart = false;
        }
    }

    // ---- GDI+ 与窗口类 ----
    Gdiplus::GdiplusStartupInput input;
    if (GdiplusStartup(&gdiplusToken, &input, nullptr) != Gdiplus::Ok) {
        error = L"无法初始化图形组件。";
        return false;
    }

    WNDCLASSEXW controllerClass{};
    controllerClass.cbSize = sizeof(controllerClass);
    controllerClass.lpfnWndProc = &App::ControllerWndProc;
    controllerClass.hInstance = hInst;
    controllerClass.lpszClassName = kControllerClass;
    RegisterClassExW(&controllerClass);

    if (!WidgetRegisterClass(hInst) || !ManagerRegisterClass(hInst) ||
        !EditorRegisterClass(hInst) || !PopupRegisterClass(hInst)) {
        error = L"无法注册窗口类。";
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
        error = L"无法创建程序控制窗口。";
        Shutdown();
        return false;
    }
    msgTaskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");

    widget = WidgetCreate();
    if (!widget) {
        error = L"无法创建桌面挂件。";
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
        if (!r || r->completed || r->due != t.due) return;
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
            const std::wstring text = L"桌畔提醒无法保存数据：\n" + detail +
                                      L"\n\n请检查磁盘空间以及数据目录的写入权限。";
            MessageBoxW(manager && IsWindowVisible(manager) ? manager : nullptr, text.c_str(),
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
        if (!r.completed && r.due <= now) return true;
    }
    return false;
}

std::vector<const Reminder*> App::ActiveSorted() const {
    std::vector<const Reminder*> items;
    for (const auto& r : data.reminders) {
        if (!r.completed) items.push_back(&r);
    }
    std::sort(items.begin(), items.end(), [](const Reminder* a, const Reminder* b) {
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
        if (!r || r->completed || r->due != activePopup.due || r->lastNotifiedDue != r->due) {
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
        if (!r || r->completed || r->due != ticket.due) continue;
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
        if (r.completed || r.repeat == Repeat::None) continue;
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
        if (r.completed) continue;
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
        if (r.completed) continue;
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
    if (r->repeat != Repeat::None) {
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

    if (candidate.repeat != Repeat::None) {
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
    if (!r || r->completed || r->due != activePopup.due) {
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

bool App::IsAutoStartEnabled() const {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunRegistryPath, 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS) {
        return false;
    }
    const LSTATUS status = RegQueryValueExW(key, kRunValueName, nullptr, nullptr, nullptr, nullptr);
    RegCloseKey(key);
    return status == ERROR_SUCCESS;
}

void App::ToggleAutoStart() {
    const bool target = !IsAutoStartEnabled();
    std::wstring detail;
    if (!SetAutoStartRegistry(target, detail)) {
        const std::wstring text = L"无法修改开机自启设置。\n\n" + detail;
        MessageBoxW(manager && IsWindowVisible(manager) ? manager : nullptr, text.c_str(),
                    kAppName, MB_OK | MB_ICONWARNING);
        return;
    }
    data.settings.autoStart = target;
    SaveState();
    Tick();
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
        MessageBoxW(manager, error.c_str(), kAppName, MB_OK | MB_ICONWARNING);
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
        case CMD_EXIT:
            Exit();
            break;
        default:
            break;
    }
}

void App::ShowAppMenu(HWND owner, POINT pt) {
    if (!owner) owner = controller;
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    AppendMenuW(menu, MF_STRING, CMD_OPEN_MANAGER, L"打开提醒管理");
    AppendMenuW(menu, MF_STRING, CMD_NEW_REMINDER, L"新建提醒");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING | (data.settings.widgetVisible ? MF_CHECKED : 0),
                CMD_TOGGLE_WIDGET, L"显示桌面挂件");
    AppendMenuW(menu, MF_STRING | (data.settings.widgetTopmost ? MF_CHECKED : 0),
                CMD_TOGGLE_TOPMOST, L"挂件始终置顶");
    AppendMenuW(menu, MF_STRING | (data.settings.soundEnabled ? MF_CHECKED : 0),
                CMD_TOGGLE_SOUND, L"提醒提示音");
    AppendMenuW(menu, MF_STRING | (IsAutoStartEnabled() ? MF_CHECKED : 0),
                CMD_TOGGLE_AUTOSTART, L"开机自动启动");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, CMD_EXIT, L"退出桌畔提醒");
    SetMenuDefaultItem(menu, CMD_OPEN_MANAGER, FALSE);

    SetForegroundWindow(owner);
    const int command = TrackPopupMenuEx(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_TOPALIGN |
                                                TPM_LEFTALIGN, pt.x, pt.y, owner, nullptr);
    if (owner) PostMessageW(owner, WM_NULL, 0, 0);
    DestroyMenu(menu);
    if (command) HandleCommand(command);
    SyncWidgetZOrder();
}

void App::SyncWidgetZOrder() {
    if (!widget) return;
    const bool managerOnScreen = manager && IsWindowVisible(manager) && !IsIconic(manager);
    const bool shouldTop = data.settings.widgetTopmost && !managerOnScreen;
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
    const Reminder* next = nullptr;
    for (const Reminder* r : active) {
        if (r->due <= now) {
            ++overdue;
        } else if (!next) {
            next = r;
        }
    }

    std::wstring tip;
    if (overdue > 0) {
        tip = std::wstring(kAppName) + L" · " + std::to_wstring(overdue) + L" 条已到时间";
    } else if (next) {
        tip = std::wstring(kAppName) + L" · " + model::FormatDateText(next->due, now) + L"  " + next->title;
    } else {
        tip = std::wstring(kAppName) + L" · 暂无待提醒事项";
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
            app->OpenManager();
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
