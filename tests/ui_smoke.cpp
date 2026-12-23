// UI smoke / visual snapshot harness. This is NOT shipped; it drives the real
// window procedures in-process so the GUI can be verified on machines where
// foreground desktop automation is unavailable.
#include "app.h"
#include "resource.h"
#include "storage.h"
#include "ui.h"
#include "ui_common.h"

#include <windows.h>
#include <commctrl.h>
#include <gdiplus.h>
#include <oleacc.h>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

namespace {

int g_checks = 0;
int g_failed = 0;

void Check(bool ok, const char* what) {
    ++g_checks;
    if (!ok) {
        ++g_failed;
        std::printf("FAIL  %s\n", what);
    } else {
        std::printf("PASS  %s\n", what);
    }
}

void Pump(int milliseconds = 150) {
    const ULONGLONG start = GetTickCount64();
    MSG msg{};
    do {
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (g_app && g_app->appearance && IsDialogMessageW(g_app->appearance, &msg)) continue;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        Sleep(8);
    } while (GetTickCount64() - start < static_cast<ULONGLONG>(milliseconds));
}

void TestLaunchWindowOrder(App& app) {
    const bool originalTopmost = app.data.settings.widgetTopmost;
    app.data.settings.widgetTopmost = false;
    app.OpenManager();
    if (!app.manager || !app.widget) {
        Check(false, "launch ordering test has both windows");
        app.data.settings.widgetTopmost = originalTopmost;
        return;
    }

    auto widgetAboveManager = [&app] {
        for (HWND hwnd = GetWindow(app.manager, GW_HWNDPREV); hwnd; hwnd = GetWindow(hwnd, GW_HWNDPREV)) {
            if (hwnd == app.widget) return true;
        }
        return false;
    };
    const UINT flags = SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE;
    SetWindowPos(app.manager, HWND_TOP, 0, 0, 0, 0, flags);
    Check(!widgetAboveManager(), "normal-order manager can cover the widget before launching again");
    SendMessageW(app.controller, WM_APP_SHOW_MANAGER, 0, 0);
    Check(widgetAboveManager() && IsWindowVisible(app.manager) && IsWindowVisible(app.widget) &&
          !(GetWindowLongPtrW(app.widget, GWL_EXSTYLE) & WS_EX_TOPMOST),
          "second launch raises the widget without making it topmost or hiding the manager");

    SetWindowPos(app.manager, HWND_TOP, 0, 0, 0, 0, flags);
    EnableWindow(app.manager, FALSE);
    SendMessageW(app.controller, WM_APP_SHOW_MANAGER, 0, 0);
    Check(!widgetAboveManager(), "second launch leaves modal manager interactions in front of the widget");
    EnableWindow(app.manager, TRUE);

    app.SetWidgetVisible(false);
    SendMessageW(app.controller, WM_APP_SHOW_MANAGER, 0, 0);
    Check(!IsWindowVisible(app.widget) && !app.data.settings.widgetVisible,
          "second launch respects an intentionally hidden widget");
    app.data.settings.widgetTopmost = originalTopmost;
    ManagerDestroy();
    app.SetWidgetVisible(true);
}

int GetPngEncoderClsid(CLSID* clsid) {
    UINT count = 0;
    UINT bytes = 0;
    Gdiplus::GetImageEncodersSize(&count, &bytes);
    if (bytes == 0) return -1;
    std::vector<BYTE> buffer(bytes);
    auto* info = reinterpret_cast<Gdiplus::ImageCodecInfo*>(buffer.data());
    if (Gdiplus::GetImageEncoders(count, bytes, info) != Gdiplus::Ok) return -1;
    for (UINT i = 0; i < count; ++i) {
        if (wcscmp(info[i].MimeType, L"image/png") == 0) {
            *clsid = info[i].Clsid;
            return 0;
        }
    }
    return -1;
}

void Snap(HWND hwnd, const std::wstring& dir, const std::wstring& name) {
    if (!hwnd || !IsWindow(hwnd)) {
        std::printf("SNAP  missing window for %ls\n", name.c_str());
        ++g_failed;
        return;
    }
    RECT rc{};
    GetClientRect(hwnd, &rc);
    const int w = rc.right - rc.left;
    const int h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0) {
        ++g_failed;
        return;
    }
    HDC screen = GetDC(nullptr);
    HDC mem = CreateCompatibleDC(screen);
    HBITMAP bmp = CreateCompatibleBitmap(screen, w, h);
    HGDIOBJ old = SelectObject(mem, bmp);

    // Clear so a failed PrintWindow is obvious rather than garbage.
    PatBlt(mem, 0, 0, w, h, BLACKNESS);
    const BOOL printed = PrintWindow(hwnd, mem, 1 | 2); // PW_CLIENTONLY | PW_RENDERFULLCONTENT
    if (!printed) {
        // Fallback: ask our own WM_PRINTCLIENT.
        SendMessageW(hwnd, WM_PRINTCLIENT, reinterpret_cast<WPARAM>(mem), PRF_CLIENT | PRF_CHILDREN | PRF_ERASEBKGND);
    }

    // 两个标签曾从同一坐标开始绘制。检查两列的文字和左列标签后的空隙。
    if (g_app && hwnd == g_app->editor) {
        const int dpi = GetDpiForWindow(hwnd);
        const int extra = GetDlgItem(hwnd, 2006) ? 80 : 0;
        auto hasInk = [&](int x1, int x2) {
            for (int y = ui::Dp(dpi, 252 + extra); y < ui::Dp(dpi, 272 + extra); ++y) {
                for (int x = ui::Dp(dpi, x1); x < ui::Dp(dpi, x2); ++x) {
                    if (GetRValue(GetPixel(mem, x, y)) < 170) return true;
                }
            }
            return false;
        };
        Check(hasInk(30, 62) && (i18n::English() ? !hasInk(120, 200) : !hasInk(67, 100)) && hasInk(327, 388), "repeat and lead labels occupy separate columns");
    }

    CLSID png{};
    GetPngEncoderClsid(&png);
    const std::wstring path = dir + L"\\" + name;
    Gdiplus::Bitmap image(bmp, nullptr);
    const Gdiplus::Status saved = image.Save(path.c_str(), &png, nullptr);
    std::printf("SNAP  %ls  %dx%d  print=%d save=%d\n", name.c_str(), w, h, printed ? 1 : 0,
                static_cast<int>(saved));
    if (saved != Gdiplus::Ok) ++g_failed;

    SelectObject(mem, old);
    DeleteObject(bmp);
    DeleteDC(mem);
    ReleaseDC(nullptr, screen);
}

std::wstring IdByTitle(App& app, const wchar_t* title) {
    for (const auto& r : app.data.reminders) {
        if (r.title == title) return r.id;
    }
    return {};
}

std::wstring AddReminder(App& app, const wchar_t* title, const wchar_t* note, int64_t due,
                         Repeat repeat, int lead) {
    Reminder r;
    r.title = title;
    r.note = note;
    r.due = due;
    r.repeat = repeat;
    r.leadMinutes = lead;
    if (!app.UpsertReminder(L"", r)) return {};
    return IdByTitle(app, title);
}

void ClickClient(HWND hwnd, float x, float y) {
    const LPARAM lp = MAKELPARAM(static_cast<int>(x), static_cast<int>(y));
    SendMessageW(hwnd, WM_MOUSEMOVE, 0, lp);
    SendMessageW(hwnd, WM_LBUTTONDOWN, MK_LBUTTON, lp);
    SendMessageW(hwnd, WM_LBUTTONUP, 0, lp);
}

// Drag using screen coordinates so a moving left/top edge is accounted for.
void DragWidget(HWND hwnd, int x, int y, int dx, int dy, bool cancel = false) {
    POINT screen{x, y};
    ClientToScreen(hwnd, &screen);
    SendMessageW(hwnd, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(x, y));
    screen.x += dx;
    screen.y += dy;
    POINT target = screen;
    ScreenToClient(hwnd, &target);
    SendMessageW(hwnd, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(target.x, target.y));
    if (cancel) {
        SendMessageW(hwnd, WM_CANCELMODE, 0, 0);
    } else {
        target = screen;
        ScreenToClient(hwnd, &target);
        SendMessageW(hwnd, WM_LBUTTONUP, 0, MAKELPARAM(target.x, target.y));
    }
}

// Keep the legacy registration in a private hive. Shortcut tests also use a private folder.
struct TestRunKey {
    HKEY root = nullptr;
    HKEY key = nullptr;

    bool Create(const std::wstring& dir) {
        const auto file = std::filesystem::absolute(dir) / L"startup-test.hiv";
        auto status = RegLoadAppKeyW(file.c_str(), &root, KEY_READ | KEY_WRITE, REG_PROCESS_APPKEY, 0);
        if (status == ERROR_SUCCESS) {
            status = RegCreateKeyExW(root, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0,
                                     nullptr, 0, KEY_QUERY_VALUE | KEY_SET_VALUE, nullptr, &key, nullptr);
        }
        if (status != ERROR_SUCCESS) {
            std::printf("Test key creation returned Windows error %ld\n", status);
            return false;
        }
        return true;
    }

    bool Matches(const std::wstring& expected) const {
        wchar_t value[1024]{};
        DWORD bytes = sizeof(value);
        return RegGetValueW(key, nullptr, L"TableMod", RRF_RT_REG_SZ, nullptr, value, &bytes) == ERROR_SUCCESS &&
               expected == value;
    }

    ~TestRunKey() {
        if (key) RegCloseKey(key);
        if (root) RegCloseKey(root);
    }
};

void TestAutoStart(App& app, const TestRunKey& run) {
    const auto shortcut = std::filesystem::path(app.startupDirectoryOverride) / L"TableMod.lnk";
    RegDeleteValueW(run.key, L"TableMod");
    SendMessageW(app.controller, WM_COMMAND, CMD_TOGGLE_AUTOSTART, 0);
    Check(std::filesystem::is_regular_file(shortcut) && app.IsAutoStartEnabled() &&
          RegQueryValueExW(run.key, L"TableMod", nullptr, nullptr, nullptr, nullptr) == ERROR_FILE_NOT_FOUND,
          "startup menu creates a shortcut without writing a Run entry");
    AppData saved;
    std::wstring detail;
    Check(LoadData(app.statePath, saved, detail) == LoadOutcome::Ok && saved.settings.autoStart,
          "startup enabled state saved");
    RECT rc{};
    GetClientRect(app.manager, &rc);
    const float scale = GetDpiForWindow(app.manager) / 96.0f;
    ClickClient(app.manager, 80 * scale, rc.bottom - 28 * scale);
    Check(!app.IsAutoStartEnabled() && !std::filesystem::exists(shortcut),
          "startup manager switch removes the shortcut");
    Check(LoadData(app.statePath, saved, detail) == LoadOutcome::Ok && !saved.settings.autoStart,
          "startup disabled state saved");
    wchar_t exe[1024]{};
    GetModuleFileNameW(nullptr, exe, ARRAYSIZE(exe));
    const std::wstring command = std::wstring(L"\"") + exe + L"\"";
    Check(RegSetValueExW(run.key, L"TableMod", 0, REG_SZ, reinterpret_cast<const BYTE*>(command.c_str()),
                         static_cast<DWORD>((command.size() + 1) * sizeof(wchar_t))) == ERROR_SUCCESS &&
          app.IsAutoStartEnabled(), "startup recognizes a legacy Run entry for this executable");
    app.ToggleAutoStart();
    Check(!app.IsAutoStartEnabled() &&
          RegQueryValueExW(run.key, L"TableMod", nullptr, nullptr, nullptr, nullptr) == ERROR_FILE_NOT_FOUND,
          "disabling legacy startup removes only the current executable's Run entry");
    DWORD wrongType = 1;
    Check(RegSetValueExW(run.key, L"TableMod", 0, REG_DWORD, reinterpret_cast<const BYTE*>(&wrongType),
                         sizeof(wrongType)) == ERROR_SUCCESS && !app.IsAutoStartEnabled(),
          "startup rejects registry values of the wrong type");
    RegDeleteValueW(run.key, L"TableMod");
}

bool UsesYaHeiUI(HWND control) {
    const auto font = reinterpret_cast<HFONT>(SendMessageW(control, WM_GETFONT, 0, 0));
    LOGFONTW lf{};
    return font && GetObjectW(font, sizeof(lf), &lf) &&
           (!_wcsicmp(lf.lfFaceName, L"Microsoft YaHei UI") || !wcscmp(lf.lfFaceName, L"微软雅黑 UI"));
}

bool UsesNamedFont(HWND control, const std::wstring& name) {
    const auto font = reinterpret_cast<HFONT>(SendMessageW(control, WM_GETFONT, 0, 0));
    LOGFONTW lf{};
    return font && GetObjectW(font, sizeof(lf), &lf) && !_wcsicmp(lf.lfFaceName, name.c_str());
}

bool HasCaption(HWND hwnd, const wchar_t* title) {
    wchar_t actual[128]{};
    GetWindowTextW(hwnd, actual, ARRAYSIZE(actual));
    return !wcscmp(actual, title);
}

struct MenuProbe {
    HMENU menu = nullptr;
    int count = 0;
    bool themedBackground = false;
    bool compact = false;
    bool checksPreserved = false;
    bool tray = false;
    const std::wstring* snapshotDir = nullptr;
};

LRESULT CALLBACK InspectMenu(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR ref) {
    if (msg == WM_INITMENUPOPUP && !HIWORD(lp)) {
        auto& probe = *reinterpret_cast<MenuProbe*>(ref);
        probe.menu = reinterpret_cast<HMENU>(wp);
        MENUINFO info{};
        info.cbSize = sizeof(info);
        info.fMask = MIM_BACKGROUND;
        LOGBRUSH brush{};
        HIGHCONTRASTW contrast{sizeof(contrast)};
        const bool hc = SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(contrast), &contrast, 0) &&
                        (contrast.dwFlags & HCF_HIGHCONTRASTON);
        probe.themedBackground = hc || (GetMenuInfo(probe.menu, &info) && info.hbrBack &&
                                 GetObjectW(info.hbrBack, sizeof(brush), &brush) && brush.lbColor == ui::kBg);
        bool checked = false;
        for (int i = 0; i < GetMenuItemCount(probe.menu); ++i) {
            MENUITEMINFOW item{};
            item.cbSize = sizeof(item);
            item.fMask = MIIM_FTYPE | MIIM_DATA | MIIM_ID | MIIM_STATE;
            GetMenuItemInfoW(probe.menu, i, TRUE, &item);
            if (item.fType & MFT_SEPARATOR) continue;
            const auto* name = reinterpret_cast<const MSAAMENUINFO*>(item.dwItemData);
            if (!(item.fType & MFT_OWNERDRAW) || !name || name->dwMSAASignature != MSAA_MENU_SIG ||
                !name->cchWText || (item.wID == CMD_EXIT && wcscmp(name->pszWText, i18n::Tr(L"退出 TableMod", L"Exit TableMod")))) break;
            if (i18n::English() && std::any_of(name->pszWText, name->pszWText + name->cchWText,
                    [](wchar_t c) { return c >= 0x3400 && c <= 0x9fff; })) break;
            checked |= (item.fState & MFS_CHECKED) != 0;
            ++probe.count;
        }
        probe.checksPreserved = checked;
    }
    return DefSubclassProc(hwnd, msg, wp, lp);
}

void TestMenu(HWND owner, int x, int expected, const std::wstring* snapshotDir = nullptr, bool tray = false) {
    MenuProbe probe;
    probe.snapshotDir = snapshotDir;
    probe.tray = tray;
    SetPropW(owner, L"Test.MenuProbe", &probe);
    SetWindowSubclass(owner, InspectMenu, 88, reinterpret_cast<DWORD_PTR>(&probe));
    SetTimer(owner, 88, 200, [](HWND hwnd, UINT, UINT_PTR, DWORD) {
        auto& p = *static_cast<MenuProbe*>(GetPropW(hwnd, L"Test.MenuProbe"));
        const int dpi = GetDpiForWindow(hwnd);
        RECT first{};
        p.compact = p.menu && GetMenuItemRect(hwnd, p.menu, 0, &first) &&
                    first.bottom - first.top <= ui::Dp(dpi, 25) &&
                    first.right - first.left <= ui::Dp(dpi, 180);
        if (p.snapshotDir && p.menu && first.right > first.left) {
            POINT center{(first.left + first.right) / 2, (first.top + first.bottom) / 2};
            HWND popup = WindowFromPoint(center);
            wchar_t cls[32]{};
            if (popup && GetClassNameW(popup, cls, ARRAYSIZE(cls)) && !wcscmp(cls, L"#32768")) {
                Snap(popup, *p.snapshotDir, i18n::English() ? (p.tray ? L"39_en_tray_menu.png" : L"38_en_app_menu.png")
                                                          : (p.tray ? L"19_tray_menu.png" : L"18_app_menu.png"));
            }
        }
        EndMenu();
    });
    if (x) {
        const float s = GetDpiForWindow(owner) / 96.0f;
        ClickClient(owner, x * s, (295 + (GetDlgItem(owner, 2006) ? 80 : 0)) * s);
    } else if (tray) {
        g_app->TrayMessage(0, WM_RBUTTONUP);
    } else {
        const int dpi = GetDpiForWindow(owner);
        SendMessageW(owner, WM_RBUTTONUP, 0, MAKELPARAM(ui::Dp(dpi, 40), ui::Dp(dpi, 50)));
    }
    KillTimer(owner, 88);
    RemoveWindowSubclass(owner, InspectMenu, 88);
    RemovePropW(owner, L"Test.MenuProbe");
    Check(probe.count == expected, "menu keeps readable labels and uses custom drawing");
    Check(probe.themedBackground, "menu uses widget paper background or system high-contrast colors");
    Check(probe.compact, "menu item has compact DPI-scaled height and width");
    Check(probe.checksPreserved, "menu preserves checked item states");
}

void TestMessages(HWND owner, const std::wstring& dir) {
    SetPropW(owner, L"Test.SnapshotPath", const_cast<wchar_t*>(dir.c_str()));
    auto inspect = [](HWND hwnd, UINT, UINT_PTR id, DWORD) {
        HWND dialog = GetWindow(hwnd, GW_ENABLEDPOPUP);
        if (!dialog || dialog == hwnd) dialog = GetActiveWindow();
        if (!dialog || dialog == hwnd) return;
        KillTimer(hwnd, id);
        Check(UsesYaHeiUI(GetDlgItem(dialog, IDC_MESSAGE_TEXT)) && UsesYaHeiUI(GetDlgItem(dialog, IDOK)),
              "dialog body and buttons use Microsoft YaHei UI");
        if (id == 91) {
            Check(GetFocus() == GetDlgItem(dialog, IDOK), "confirmation defaults to the safe response");
            Snap(dialog, static_cast<const wchar_t*>(GetPropW(hwnd, L"Test.SnapshotPath")), L"17_confirm.png");
        }
        SendMessageW(dialog, WM_COMMAND, id == 92 ? IDYES : IDOK, 0);
    };
    for (UINT_PTR id : {91, 92, 93}) {
        SetTimer(owner, id, 160, inspect);
        int answer = id == 93 ? ui::ShowMessage(owner, L"请先填写提醒事项。", L"还差一步", MB_OK | MB_ICONINFORMATION)
                              : ui::ShowMessage(owner, L"放弃尚未保存的修改？", kAppName, MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2);
        Check(answer == (id == 91 ? IDNO : id == 92 ? IDYES : IDOK), "prompt preserves the requested result");
    }
    RemovePropW(owner, L"Test.SnapshotPath");
}

void TestAppearance(App& app, const std::wstring& dir) {
    const float S = GetDpiForWindow(app.manager) / 96.0f;
    RECT manager{};
    GetClientRect(app.manager, &manager);
    ClickClient(app.manager, 294 * S, manager.bottom - 28 * S);
    Pump(100);
    HWND dialog = app.appearance;
    Check(dialog && IsWindowVisible(dialog), "manager opens appearance settings");
    if (!dialog) return;
    Check(UsesYaHeiUI(GetDlgItem(dialog, IDC_AUTO_HEIGHT)) && UsesYaHeiUI(GetDlgItem(dialog, IDC_WIDGET_RADIUS)),
          "appearance controls use Microsoft YaHei UI");
    Check(HasCaption(dialog, L"外观设置 · TableMod"), "TableMod appearance title");
    SendMessageW(app.controller, WM_COMMAND, CMD_APPEARANCE, 0);
    Check(dialog == app.appearance, "menu reuses existing settings window");
    Check(IsDlgButtonChecked(dialog, IDC_AUTO_HEIGHT) == BST_CHECKED, "old default is automatic height");
    Snap(dialog, dir, L"12_appearance_default.png");

    auto click = [&](int id) { SendDlgItemMessageW(dialog, id, BM_CLICK, 0, 0); };
    auto open = [&]() {
        SendMessageW(app.controller, WM_COMMAND, CMD_APPEARANCE, 0);
        dialog = app.appearance;
        Pump(50);
    };
    auto inCorner = [&]() {
        HRGN region = CreateRectRgn(0, 0, 0, 0);
        Check(GetWindowRgn(app.widget, region) > NULLREGION, "widget has a real window region");
        const bool included = PtInRegion(region, 0, 0) != FALSE;
        DeleteObject(region);
        return included;
    };
    const int dpi = GetDpiForWindow(app.widget);
    auto hasSize = [&](int w, int h) {
        RECT rc{};
        GetClientRect(app.widget, &rc);
        return rc.right == MulDiv(w, dpi, 96) && rc.bottom == MulDiv(h, dpi, 96);
    };
    Check(hasSize(400, 476) && !inCorner(), "default widget shows four rows and rounded corners");
    Check(!GetDlgItem(dialog, IDC_WIDGET_WIDTH) && !GetDlgItem(dialog, IDC_WIDGET_HEIGHT), "width and height numeric controls removed");
    const auto dp = [&](int value) { return MulDiv(value, dpi, 96); };
    RECT original{};
    GetWindowRect(app.widget, &original);
    DragWidget(app.widget, dp(2), dp(200), -dp(60), 0);
    RECT resized{};
    GetWindowRect(app.widget, &resized);
    Check(hasSize(460, 476) && resized.right == original.right && app.data.settings.appearance.height == 0,
          "left-edge drag resizes width, anchors right and preserves automatic height");
    DragWidget(app.widget, dp(230), dp(2), 0, dp(114));
    GetWindowRect(app.widget, &resized);
    Check(hasSize(460, 362) && resized.bottom == original.bottom && app.data.settings.appearance.height == 362,
          "top-edge drag changes height with bottom anchor and selects fixed height");
    Check(IsDlgButtonChecked(dialog, IDC_AUTO_HEIGHT) == BST_UNCHECKED, "open appearance follows dragged height mode");
    DragWidget(app.widget, dp(458), dp(180), -dp(40), 0);
    RECT rightDrag{};
    GetWindowRect(app.widget, &rightDrag);
    Check(hasSize(420, 362) && rightDrag.left == resized.left, "right-edge shrink anchors the left edge");
    DragWidget(app.widget, dp(418), dp(180), dp(40), 0);
    DragWidget(app.widget, dp(230), dp(360), 0, -dp(40));
    RECT bottomDrag{};
    GetWindowRect(app.widget, &bottomDrag);
    Check(hasSize(460, 322) && bottomDrag.top == resized.top, "bottom-edge shrink anchors the top edge");
    DragWidget(app.widget, dp(230), dp(320), 0, dp(40));
    DragWidget(app.widget, dp(2), dp(180), -dp(25), 0, true);
    Check(hasSize(460, 362) && app.data.settings.appearance.width == 460, "cancelled resize restores original size and preference");
    AppData dragSaved;
    std::wstring dragError;
    Check(LoadData(app.statePath, dragSaved, dragError) == LoadOutcome::Ok && dragSaved.settings.appearance.width == 460 &&
          dragSaved.settings.appearance.height == 362, "edge drag automatically saves dimensions to disk");
    SetDlgItemInt(dialog, IDC_WIDGET_RADIUS, 40, FALSE);
    SetDlgItemInt(dialog, IDC_BG_RED, 38, FALSE);
    SetDlgItemInt(dialog, IDC_BG_GREEN, 62, FALSE);
    SetDlgItemInt(dialog, IDC_BG_BLUE, 256, FALSE);
    click(IDOK);
    Check(app.appearance == dialog && GetFocus() == GetDlgItem(dialog, IDC_BG_BLUE), "invalid RGB blocks save");
    SetDlgItemInt(dialog, IDC_BG_BLUE, 82, FALSE);
    Pump(100);
    Check(app.data.settings.appearance.radius == WidgetAppearance{}.radius && hasSize(460, 362), "color and radius preview does not mutate widget");
    Snap(dialog, dir, L"13_appearance_custom.png");
    click(IDOK);
    Pump(100);
    const WidgetAppearance custom{460, 362, 40, 38, 62, 82};
    Check(!app.appearance && app.data.settings.appearance == custom, "save commits all appearance fields");
    Check(hasSize(460, 362) && !inCorner(), "fixed size and rounded region applied");
    Snap(app.widget, dir, L"14_widget_custom.png");
    // The large rounded corner is draggable on the actual curved rim.
    DragWidget(app.widget, dp(12), dp(12), dp(20), dp(20));
    Check(hasSize(440, 342), "curved-corner resize works with a large radius");
    DragWidget(app.widget, dp(12), dp(12), -dp(20), -dp(20));
    Check(hasSize(460, 362) && app.data.settings.appearance == custom, "reverse corner drag restores fixed dimensions");
    {
        HDC screen = GetDC(nullptr);
        HDC dc = CreateCompatibleDC(screen);
        HBITMAP bmp = CreateCompatibleBitmap(screen, MulDiv(460, dpi, 96), MulDiv(362, dpi, 96));
        HGDIOBJ previous = SelectObject(dc, bmp);
        SendMessageW(app.widget, WM_PRINTCLIENT, reinterpret_cast<WPARAM>(dc), PRF_CLIENT);
        Check(GetPixel(dc, MulDiv(230, dpi, 96), MulDiv(10, dpi, 96)) == RGB(38, 62, 82),
              "widget background uses the exact RGB channels");
        SelectObject(dc, previous);
        DeleteObject(bmp);
        DeleteDC(dc);
        ReleaseDC(nullptr, screen);
    }
    AppData saved;
    std::wstring detail;
    Check(LoadData(app.statePath, saved, detail) == LoadOutcome::Ok && saved.settings.appearance == custom &&
          saved.reminders.size() == app.data.reminders.size(), "appearance saved on disk alongside reminders");
    open();
    Check(GetDlgItemInt(dialog, IDC_BG_GREEN, nullptr, FALSE) == 62 &&
          IsDlgButtonChecked(dialog, IDC_AUTO_HEIGHT) == BST_UNCHECKED, "reopen loads saved RGB and size mode");
    click(IDC_RESET_APPEARANCE);
    click(IDCANCEL);
    Check(!app.appearance && app.data.settings.appearance == custom, "cancel discards reset");
    open();
    RECT rc{};
    GetClientRect(dialog, &rc);
    const float scale = rc.right / 728.0f;
    ClickClient(dialog, 38 * scale, 166 * scale);
    ClickClient(dialog, 235 * scale, 284 * scale);
    Check(GetDlgItemInt(dialog, IDC_WIDGET_RADIUS, nullptr, FALSE) == 0 &&
          GetDlgItemInt(dialog, IDC_BG_RED, nullptr, FALSE) == 255, "sliders update corner and RGB edit fields");
    // Drag the top-left corner diagonally to the minimum; use a point that is
    // inside the rounded region (near its upper edge, not its transparent corner).
    DragWidget(app.widget, dp(38), dp(5), dp(600), dp(600));
    click(IDOK);
    app.Tick();
    Check(hasSize(320, 248) && inCorner(), "minimum fixed size and square corners survive refresh");
    Pump(100);
    Snap(app.widget, dir, L"15_widget_compact.png");
    ManagerHide();
    ClickClient(app.widget, 140 * dpi / 96.0f, 30 * dpi / 96.0f);
    Check(app.appearance && IsWindowVisible(app.appearance), "compact widget opens settings from header");
    PostMessageW(GetDlgItem(app.appearance, IDC_WIDGET_RADIUS), WM_KEYDOWN, VK_ESCAPE, 0);
    Pump(60);
    Check(!app.appearance && hasSize(320, 248), "Escape dismisses settings");
    ClickClient(app.widget, 65 * dpi / 96.0f, 220 * dpi / 96.0f);
    Check(IsWindowVisible(app.manager), "compact footer leads to manager");
    app.SetWidgetVisible(false);
    open();
    click(IDOK);
    Check(!IsWindowVisible(app.widget) && app.data.settings.appearance.height == 248,
          "saving appearance leaves hidden widget hidden");
    app.SetWidgetVisible(true);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    GetMonitorInfoW(MonitorFromWindow(app.widget, MONITOR_DEFAULTTONEAREST), &mi);
    // Left/top corner can grow toward the interior of the desktop work area.
    DragWidget(app.widget, dp(5), dp(5), -dp(2000), -dp(2000));
    GetWindowRect(app.widget, &rc);
    Check(rc.left >= mi.rcWork.left && rc.top >= mi.rcWork.top && rc.right <= mi.rcWork.right &&
          rc.bottom <= mi.rcWork.bottom && app.data.settings.appearance.width <= WidgetAppearance::maxWidth &&
          app.data.settings.appearance.width > 320 && app.data.settings.appearance.height > 248,
          "corner expansion obeys maximum dimensions and screen work area");
    Snap(app.widget, dir, L"25_widget_drag_expanded.png");
    open();
    click(IDC_AUTO_HEIGHT);
    click(IDOK);
    Check(app.data.settings.appearance.height == 0 && app.data.settings.appearance.width > 320,
          "automatic height can be restored without changing dragged width");
    open();
    click(IDC_RESET_APPEARANCE);
    SetFocus(GetDlgItem(dialog, IDC_WIDGET_RADIUS));
    PostMessageW(GetFocus(), WM_KEYDOWN, VK_RETURN, 0);
    Pump(60);
    Check(!app.appearance, "Enter saves from a numeric field");
    Check(app.data.settings.appearance == WidgetAppearance{} && hasSize(400, 476) && !inCorner(),
          "reset restores default background, radius and automatic size");
}

void TestFontAppearance(App& app, const std::wstring& dir) {
    const auto& fonts = ui::AvailableFonts();
    Check(fonts.size() >= 2, "installed font selector offers multiple usable fonts");
    Check(ui::ResolveFont(L"TableMod Nonexistent 123") == WidgetAppearance::defaultFont, "missing font falls back to default");
    if (fonts.size() < 2) return;
    size_t selected = 1;
    for (size_t i = 0; i < fonts.size(); ++i) if (fonts[i].family == L"SimSun" || fonts[i].family == L"KaiTi") { selected = i; break; }
    const auto family = fonts[selected].family;
    const auto label = fonts[selected].label;
    Check(family != app.data.settings.appearance.fontFamily, "font fixture differs from active UI font");
    Snap(app.widget, dir, L"20_font_before.png");
    AppearanceShow();
    Pump(100);
    HWND dialog = app.appearance;
    Check(GetDlgItem(dialog, IDC_UI_FONT) != nullptr, "appearance has keyboard-focusable font selector");
    MenuProbe probe;
    SetWindowSubclass(dialog, InspectMenu, 88, reinterpret_cast<DWORD_PTR>(&probe));
    SetTimer(dialog, 88, 200, [](HWND, UINT, UINT_PTR, DWORD) { EndMenu(); });
    SendDlgItemMessageW(dialog, IDC_UI_FONT, BM_CLICK, 0, 0);
    KillTimer(dialog, 88);
    RemoveWindowSubclass(dialog, InspectMenu, 88);
    Check(probe.count == static_cast<int>(fonts.size()) && probe.themedBackground && probe.checksPreserved,
          "font picker opens native themed menu with installed fonts and selected state");
    SendMessageW(dialog, WM_COMMAND, CMD_UI_FONT_FIRST + selected, 0);
    Check(HasCaption(GetDlgItem(dialog, IDC_UI_FONT), label.c_str()) && app.data.settings.appearance.fontFamily == WidgetAppearance::defaultFont,
          "choosing font updates draft and leaves saved preference unchanged");
    Pump(100);
    Snap(dialog, dir, L"21_font_preview.png");
    SendDlgItemMessageW(dialog, IDCANCEL, BM_CLICK, 0, 0);
    Check(!app.appearance && app.data.settings.appearance.fontFamily == WidgetAppearance::defaultFont, "font cancel preserves active preference");
    std::wstring error;
    Check(EditorOpen(L"", error), "editor opens before live font switch");
    HWND editor = app.editor;
    SetDlgItemTextW(editor, 2001, L"未保存测试文字");
    AppearanceShow();
    Pump(100);
    dialog = app.appearance;
    SendMessageW(dialog, WM_COMMAND, CMD_UI_FONT_FIRST + selected, 0);
    SendDlgItemMessageW(dialog, IDOK, BM_CLICK, 0, 0);
    Pump(150);
    Check(!app.appearance && app.data.settings.appearance.fontFamily == family, "save applies chosen UI font");
    Check(app.editor == editor && HasCaption(GetDlgItem(editor, 2001), L"未保存测试文字"), "live font switch preserves open editor draft");
    bool nativeFonts = true;
    for (int id : {2001, 2002, 2003, 2004, 2005, 2006}) nativeFonts &= UsesNamedFont(GetDlgItem(editor, id), family);
    Check(nativeFonts, "open editor text, date and time controls use selected font");
    Snap(editor, dir, L"22_font_editor.png");
    Snap(app.widget, dir, L"23_font_widget.png");
    Snap(app.manager, dir, L"24_font_manager.png");
    AppData saved;
    Check(LoadData(app.statePath, saved, error) == LoadOutcome::Ok && saved.settings.appearance.fontFamily == family,
          "font is persisted alongside reminders");
    AppearanceShow();
    Pump(80);
    dialog = app.appearance;
    Check(HasCaption(GetDlgItem(dialog, IDC_UI_FONT), label.c_str()) && UsesNamedFont(GetDlgItem(dialog, IDC_WIDGET_RADIUS), family),
          "reopened appearance uses saved font and selected value");
    SendDlgItemMessageW(dialog, IDC_RESET_APPEARANCE, BM_CLICK, 0, 0);
    SendDlgItemMessageW(dialog, IDOK, BM_CLICK, 0, 0);
    Check(app.data.settings.appearance.fontFamily == WidgetAppearance::defaultFont && UsesYaHeiUI(GetDlgItem(editor, 2001)),
          "reset and save restores default font throughout open editor");
    app.CloseEditor();
    Pump(100);
}

void TestLanguage(App& app, const std::wstring& dir) {
    const auto initial = app.data.settings.appearance;
    const auto beforeReminders = app.data.reminders;
    auto extent = [](HWND hwnd) {
        RECT rc{}; GetClientRect(hwnd, &rc); return SIZE{rc.right, rc.bottom};
    };
    auto sameExtent = [&](HWND hwnd, SIZE size) {
        const SIZE actual = extent(hwnd);
        return actual.cx == size.cx && actual.cy == size.cy;
    };
    const SIZE widget = extent(app.widget), manager = extent(app.manager);
    AppearanceShow();
    HWND dlg = app.appearance;
    const SIZE appearance = extent(dlg);
    Check(GetDlgItem(dlg, IDC_UI_LANGUAGE) && HasCaption(GetDlgItem(dlg, IDC_UI_LANGUAGE), L"中文"),
          "appearance language selector defaults to Chinese");
    MenuProbe langProbe;
    SetWindowSubclass(dlg, InspectMenu, 88, reinterpret_cast<DWORD_PTR>(&langProbe));
    SetTimer(dlg, 88, 180, [](HWND, UINT, UINT_PTR, DWORD) { EndMenu(); });
    SendDlgItemMessageW(dlg, IDC_UI_LANGUAGE, BM_CLICK, 0, 0);
    KillTimer(dlg, 88);
    RemoveWindowSubclass(dlg, InspectMenu, 88);
    Check(langProbe.count == 2 && langProbe.checksPreserved, "language dropdown offers two languages and marks the current one");
    SendMessageW(dlg, WM_COMMAND, CMD_LANGUAGE_EN, 0);
    Check(HasCaption(dlg, L"Appearance · TableMod") && HasCaption(GetDlgItem(dlg, IDC_UI_LANGUAGE), L"English") &&
          !i18n::English() && sameExtent(dlg, appearance), "English draft translates settings without resizing or changing active language");
    Snap(dlg, dir, L"30_en_appearance.png");
    SendDlgItemMessageW(dlg, IDCANCEL, BM_CLICK, 0, 0);
    Check(!i18n::English() && app.data.settings.language == UiLanguage::Chinese, "cancel leaves previous language active");

    std::wstring error;
    Check(EditorOpen(L"", error), "editor opens before language switch");
    HWND editor = app.editor;
    if (!editor) return;
    const SIZE editorSize = extent(editor);
    SetDlgItemTextW(editor, 2001, L"未保存 reminder");
    SetDlgItemTextW(editor, 2002, L"保留 note");
    SetDlgItemTextW(editor, 2006, L"Every Friday at 8 am remind me to attend class");
    SYSTEMTIME dateBefore{}, timeBefore{};
    DateTime_GetSystemtime(GetDlgItem(editor, 2003), &dateBefore);
    DateTime_GetSystemtime(GetDlgItem(editor, 2004), &timeBefore);
    AppearanceShow();
    dlg = app.appearance;
    SendMessageW(dlg, WM_COMMAND, CMD_LANGUAGE_EN, 0);
    SendDlgItemMessageW(dlg, IDOK, BM_CLICK, 0, 0);
    Pump(80);
    Check(i18n::English() && app.data.settings.language == UiLanguage::English && !app.appearance, "English preference applies on Save");
    Check(app.data.settings.appearance == initial && sameExtent(app.widget, widget) && sameExtent(app.manager, manager) &&
          sameExtent(editor, editorSize), "language-only change preserves window dimensions and appearance");
    Check(app.editor == editor && HasCaption(editor, L"New reminder · TableMod") &&
          HasCaption(GetDlgItem(editor, 2005), L"No date") && HasCaption(GetDlgItem(editor, 2001), L"未保存 reminder") &&
          HasCaption(GetDlgItem(editor, 2002), L"保留 note") &&
          HasCaption(GetDlgItem(editor, 2006), L"Every Friday at 8 am remind me to attend class"), "open editor updates UI without changing its draft or quick sentence");
    Check(HasCaption(app.manager, L"TableMod · Reminder manager"), "open manager title updates");
    SYSTEMTIME dateAfter{}, timeAfter{};
    DateTime_GetSystemtime(GetDlgItem(editor, 2003), &dateAfter);
    DateTime_GetSystemtime(GetDlgItem(editor, 2004), &timeAfter);
    Check(dateBefore.wYear == dateAfter.wYear && dateBefore.wMonth == dateAfter.wMonth && dateBefore.wDay == dateAfter.wDay &&
          timeBefore.wHour == timeAfter.wHour && timeBefore.wMinute == timeAfter.wMinute, "language switch retains date and time input");
    AppData saved;
    Check(LoadData(app.statePath, saved, error) == LoadOutcome::Ok && saved.settings.language == UiLanguage::English,
          "English language is saved to state");
    bool unchanged = saved.reminders.size() == beforeReminders.size();
    for (size_t i = 0; unchanged && i < beforeReminders.size(); ++i) {
        const auto& a = beforeReminders[i]; const auto& b = saved.reminders[i];
        unchanged = a.id == b.id && a.title == b.title && a.note == b.note && a.due == b.due && a.repeat == b.repeat;
    }
    Check(unchanged, "language change does not rewrite reminder content or scheduling");
    Snap(app.widget, dir, L"31_en_widget.png");
    Snap(app.manager, dir, L"32_en_manager.png");
    Snap(editor, dir, L"33_en_editor.png");
    app.data.settings.appearance.width = 320;
    WidgetRefresh(false);
    Snap(app.widget, dir, L"37_en_widget_compact.png");
    app.data.settings.appearance = initial;
    WidgetRefresh(false);
    TestMenu(editor, 105, 5);
    TestMenu(editor, 405, static_cast<int>(model::LeadOptions().size()));
    SetPropW(editor, L"Test.LanguageSnapshots", const_cast<wchar_t*>(dir.c_str()));
    SetTimer(editor, 96, 180, [](HWND hwnd, UINT, UINT_PTR id, DWORD) {
        HWND calendar = GetWindow(hwnd, GW_ENABLEDPOPUP);
        if (!calendar || calendar == hwnd || !GetDlgItem(calendar, 3105)) return;
        KillTimer(hwnd, id);
        Check(HasCaption(GetDlgItem(calendar, 3121), L"Mon") && HasCaption(GetDlgItem(calendar, 3106), L"Today"),
              "English date calendar uses English weekdays independently of OS language");
        Snap(calendar, static_cast<const wchar_t*>(GetPropW(hwnd, L"Test.LanguageSnapshots")), L"34_en_calendar.png");
        SendMessageW(calendar, WM_COMMAND, 3103, 0); // next month
        for (int i = 0; i < 42; ++i) {
            HWND day = GetDlgItem(calendar, 3200+i);
            if (day && IsWindowEnabled(day) && IsWindowVisible(day)) {
                SendMessageW(calendar, WM_COMMAND, 3200+i, 0);
                break;
            }
        }
    });
    SendMessageW(GetDlgItem(editor, 2003), WM_KEYDOWN, VK_F4, 0);
    Pump(350);
    KillTimer(editor, 96);
    RemovePropW(editor, L"Test.LanguageSnapshots");
    DateTime_GetSystemtime(GetDlgItem(editor, 2003), &dateAfter);
    Check(dateAfter.wDay == 1 && dateAfter.wMonth == dateBefore.wMonth % 12 + 1 &&
          dateAfter.wYear == dateBefore.wYear + (dateBefore.wMonth == 12), "English calendar can navigate and select a date");
    SendDlgItemMessageW(editor, 2005, BM_CLICK, 0, 0);
    Snap(editor, dir, L"35_en_editor_undated.png");
    SetFocus(GetDlgItem(editor, 2006));
    SendDlgItemMessageW(editor, 2006, WM_KEYDOWN, VK_RETURN, 0);
    Pump(100);
    SYSTEMTIME quickDate{}, quickTime{};
    Check(HasCaption(GetDlgItem(editor, 2001), L"attend class") &&
          HasCaption(GetDlgItem(editor, 2002), L"保留 note") &&
          SendDlgItemMessageW(editor, 2005, BM_GETCHECK, 0, 0) == BST_UNCHECKED &&
          DateTime_GetSystemtime(GetDlgItem(editor, 2003), &quickDate) == GDT_VALID &&
          DateTime_GetSystemtime(GetDlgItem(editor, 2004), &quickTime) == GDT_VALID &&
          quickDate.wDayOfWeek == 5 && quickTime.wHour == 8 && quickTime.wMinute == 0,
          "English quick entry via Enter fills next Friday 08:00, keeps note and enables date");
    Snap(editor, dir, L"42_en_quick_weekly.png");
    app.CloseEditor();
    TestMenu(app.widget, 0, 9, &dir);
    TestMenu(app.manager, 0, 9, &dir, true);
    SetPropW(app.manager, L"Test.LanguageSnapshots", const_cast<wchar_t*>(dir.c_str()));
    SetTimer(app.manager, 97, 180, [](HWND hwnd, UINT, UINT_PTR id, DWORD) {
        HWND dialog = GetWindow(hwnd, GW_ENABLEDPOPUP);
        if (!dialog || dialog == hwnd || !GetDlgItem(dialog, IDC_MESSAGE_TEXT)) return;
        KillTimer(hwnd, id);
        Check(HasCaption(dialog, L"Delete reminder") && HasCaption(GetDlgItem(dialog, IDYES), L"&Yes") &&
              HasCaption(GetDlgItem(dialog, IDOK), L"&No"), "English deletion confirmation translates title and buttons");
        Check(GetFocus() == GetDlgItem(dialog, IDOK), "English confirmation still defaults to No");
        Snap(dialog, static_cast<const wchar_t*>(GetPropW(hwnd, L"Test.LanguageSnapshots")), L"40_en_confirm.png");
        SendMessageW(dialog, WM_COMMAND, IDOK, 0);
    });
    const float managerScale = GetDpiForWindow(app.manager) / 96.0f;
    const SIZE managerExtent = extent(app.manager);
    ClickClient(app.manager, managerExtent.cx - 65 * managerScale, 212 * managerScale);
    KillTimer(app.manager, 97);
    RemovePropW(app.manager, L"Test.LanguageSnapshots");
    Check(app.data.reminders.size() == beforeReminders.size(), "English deletion confirmation can cancel without deleting");
    // Use a one-time test reminder so restoring it cannot advance a recurring schedule.
    const auto oneTime = std::find_if(app.data.reminders.begin(), app.data.reminders.end(), [](const Reminder& reminder) {
        return !reminder.completed && !reminder.undated && reminder.repeat == Repeat::None;
    });
    Check(oneTime != app.data.reminders.end(), "one-time fixture available for English completed page");
    if (oneTime != app.data.reminders.end()) {
        const auto id = oneTime->id;
        app.CompleteReminder(id);
        ClickClient(app.manager, 220 * managerScale, 118 * managerScale);
        Snap(app.manager, dir, L"41_en_manager_completed.png");
        app.RestoreReminder(id);
        ClickClient(app.manager, 96 * managerScale, 118 * managerScale);
    }
    if (!app.data.reminders.empty()) {
        const auto& reminder = app.data.reminders.front();
        PopupShowFor(reminder, reminder.due);
        Pump(50);
        Snap(app.popup, dir, L"36_en_popup.png");
        PopupHide();
    }
    AppearanceShow();
    dlg = app.appearance;
    Check(HasCaption(dlg, L"Appearance · TableMod") && HasCaption(GetDlgItem(dlg, IDC_UI_FONT), initial.fontFamily.c_str()),
          "English appearance uses English font label");
    SendMessageW(dlg, WM_COMMAND, CMD_LANGUAGE_ZH, 0);
    SendDlgItemMessageW(dlg, IDOK, BM_CLICK, 0, 0);
    Check(!i18n::English() && HasCaption(app.manager, L"TableMod · 提醒管理"), "switch back to Chinese updates existing windows");
}

std::wstring TestUndatedReminders(App& app, const std::wstring& snapDir) {
    std::wstring error;
    const wchar_t* title = L"整理桌面资料";
    Check(EditorOpen(L"", error) && app.editor, "new editor opens for an undated todo");
    if (!app.editor) return {};
    HWND editor = app.editor;
    HWND titleEdit = GetDlgItem(editor, 2001);
    HWND date = GetDlgItem(editor, 2003);
    HWND time = GetDlgItem(editor, 2004);
    HWND check = GetDlgItem(editor, 2005);
    Check(check && HasCaption(check, L"未定日期") && SendMessageW(check, BM_GETCHECK, 0, 0) == BST_UNCHECKED,
          "new reminder defaults to a date and offers the undated checkbox");
    Check(IsWindowEnabled(date) && IsWindowVisible(date) && IsWindowEnabled(time) && IsWindowVisible(time),
          "new date and time inputs start enabled");
    SetDlgItemTextW(editor, 2001, title);
    SetDlgItemTextW(editor, 2002, L"归档手头的资料");
    SetFocus(titleEdit);
    SendMessageW(titleEdit, WM_KEYDOWN, VK_TAB, 0);
    Check(GetFocus() == check, "Tab reaches the undated checkbox");
    SendMessageW(check, WM_KEYDOWN, VK_SPACE, 0);
    SendMessageW(check, WM_KEYUP, VK_SPACE, 0);
    Check(SendMessageW(check, BM_GETCHECK, 0, 0) == BST_CHECKED, "Space checks the undated checkbox");
    Check(!IsWindowEnabled(date) && !IsWindowVisible(date) && !IsWindowEnabled(time) && !IsWindowVisible(time),
          "checking undated disables both date and time inputs");
    SendMessageW(check, WM_KEYDOWN, VK_TAB, 0);
    Check(GetFocus() == GetDlgItem(editor, 2002), "Tab skips disabled date and time inputs");
    Snap(editor, snapDir, L"25_editor_undated.png");
    SendMessageW(editor, WM_APP_EDITOR_SAVE, 0, 0);
    Check(!app.editor, "saving a new todo does not require a deadline");
    const std::wstring id = IdByTitle(app, title);
    const Reminder* todo = app.Find(id);
    Check(todo && todo->undated && todo->due == 0 && todo->repeat == Repeat::None && todo->leadMinutes == 0 &&
          todo->note == L"归档手头的资料", "todo saves title and note without scheduling information");
    if (!todo || app.editor) {
        app.CloseEditor();
        return id;
    }

    app.Tick();
    Check(!app.HasOverdue() && !app.activePopupValid && app.popupQueue.empty() &&
          (!app.trayAdded || app.lastTrayTip.find(L"1 条待办") != std::wstring::npos),
          "an undated todo has no popup, queue entry, or overdue status");
    Snap(app.widget, snapDir, L"26_widget_undated.png");
    app.OpenManager();
    Snap(app.manager, snapDir, L"27_manager_undated.png");

    const std::wstring scheduled = AddReminder(app, L"按时交付报告", L"", app.Now() + 3600, Repeat::None, 15);
    app.Tick();
    const auto active = app.ActiveSorted();
    Check(active.size() == 2 && active.front()->id == scheduled && active.back()->id == id,
          "dated reminders sort before undated todos");
    app.DeleteReminder(scheduled);

    const float widgetScale = GetDpiForWindow(app.widget) / 96.0f;
    ClickClient(app.widget, 160 * widgetScale, 158 * widgetScale);
    Check(app.editor && SendDlgItemMessageW(app.editor, 2005, BM_GETCHECK, 0, 0) == BST_CHECKED,
          "clicking the todo card reopens its editor in undated mode");
    if (!app.editor) return id;
    SendDlgItemMessageW(app.editor, 2005, BM_CLICK, 0, 0);
    Check(IsWindowEnabled(GetDlgItem(app.editor, 2003)) && IsWindowEnabled(GetDlgItem(app.editor, 2004)),
          "unchecking undated re-enables both date and time controls");
    SendMessageW(app.editor, WM_APP_EDITOR_SAVE, 0, 0);
    Reminder* dated = app.Find(id);
    Check(dated && !dated->undated && dated->due > app.Now() && dated->leadMinutes == 15,
          "a todo can be converted into a scheduled reminder");
    if (!dated || app.editor) {
        app.CloseEditor();
        return id;
    }

    dated->due = app.Now() + 60;
    app.Tick();
    Check(app.activePopupValid && app.activePopup.id == id, "adding a date enables normal reminder scheduling");
    app.PopupSnooze(10);
    Check(dated->snoozeUntil > app.Now(), "dated reminder has a pending snooze before conversion");
    Check(EditorOpen(id, error) && app.editor, "a dated reminder can be edited back into a todo");
    if (!app.editor) return id;
    SendDlgItemMessageW(app.editor, 2005, BM_CLICK, 0, 0);
    SendMessageW(app.editor, WM_APP_EDITOR_SAVE, 0, 0);
    todo = app.Find(id);
    Check(todo && todo->undated && todo->due == 0 && todo->lastNotifiedDue == 0 &&
          todo->snoozeUntil == 0 && todo->snoozeForDue == 0 && !app.activePopupValid && app.popupQueue.empty(),
          "converting to undated clears inherited reminders and snoozes");

    const float managerScale = GetDpiForWindow(app.manager) / 96.0f;
    ClickClient(app.manager, 54 * managerScale, 194 * managerScale);
    Check(app.Find(id) && app.Find(id)->completed && app.Find(id)->undated, "manager completes an undated task");
    ClickClient(app.manager, 220 * managerScale, 118 * managerScale);
    ClickClient(app.manager, 54 * managerScale, 194 * managerScale);
    Check(app.Find(id) && !app.Find(id)->completed && !app.activePopupValid, "manager restores a task without scheduling it");
    ClickClient(app.manager, 96 * managerScale, 118 * managerScale);
    return id;
}

} // namespace

int wmain(int argc, wchar_t** argv) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (argc < 3) {
        std::printf("usage: UiSmoke <data-dir> <snapshot-dir>\n");
        return 64;
    }
    const std::wstring dataDir = argv[1];
    const std::wstring snapDir = argv[2];
    std::filesystem::create_directories(dataDir);
    std::filesystem::create_directories(snapDir);
    for (const wchar_t* name : {L"state.json", L"state.json.bak", L"state.json.tmp", L"state.corrupt.json"}) {
        DeleteFileW((dataDir + L"\\" + name).c_str());
    }

    TestRunKey run;
    if (!run.Create(dataDir)) {
        std::printf("Cannot create isolated startup test key\n");
        return 1;
    }
    constexpr wchar_t otherCopy[] = L"\"C:\\Other Folder\\TableMod.exe\"";
    Check(RegSetValueExW(run.key, L"TableMod", 0, REG_SZ, reinterpret_cast<const BYTE*>(otherCopy),
                         sizeof(otherCopy)) == ERROR_SUCCESS, "startup fixture has a different program path");
    const auto startupDir = std::filesystem::path(dataDir) / L"startup-fixture";
    std::filesystem::create_directories(startupDir);
    std::filesystem::remove(startupDir / L"TableMod.lnk");
    App app(run.root, startupDir.wstring());
    g_app = &app;
    std::wstring error;
    if (!app.Initialize(GetModuleHandleW(nullptr), dataDir, error)) {
        std::printf("Initialize failed: %ls\n", error.c_str());
        return 1;
    }
    std::printf("DPI primary=%u  managerCreated=%d\n", GetDpiForSystem(), app.manager ? 1 : 0);
    Pump(300);
    Check(app.CheckAutoStartAccess() == ERROR_SUCCESS && run.Matches(otherCopy),
          "startup access check does not change the registered command");
    Check(!app.data.settings.autoStart && !app.IsAutoStartEnabled() && run.Matches(otherCopy),
          "startup leaves another copy's registration intact");
    Check(app.widget != nullptr, "widget window exists");
    Check(IsWindowVisible(app.widget), "widget is visible on startup");
    Check(std::wstring(kAppName) == L"TableMod" && (!app.trayAdded || app.lastTrayTip.starts_with(kAppName)),
          "TableMod app and tray name");
    TestLaunchWindowOrder(app);
    TestMenu(app.widget, 0, 9, &snapDir);
    TestMenu(app.widget, 0, 9, &snapDir, true);
    Snap(app.widget, snapDir, L"01_widget_empty.png");
    {
        const float s = GetDpiForWindow(app.widget) / 96.0f;
        ClickClient(app.widget, 212 * s, 30 * s);
        Check(app.appearance != nullptr && !app.manager, "empty widget opens settings directly");
        SendMessageW(app.appearance, WM_CLOSE, 0, 0);
    }

    const int64_t now = app.Now();
    AddReminder(app, L"提交周报", L"附上本周进展和下周计划", now + 2 * 3600 + 15 * 60, Repeat::Weekly, 30);
    AddReminder(app, L"给妈妈打电话", L"", now + 5 * 3600 + 30 * 60, Repeat::Daily, 15);
    AddReminder(app, L"预约牙医复诊", L"带上医保卡和上次的检查单", now + 27 * 3600, Repeat::None, 1440);
    AddReminder(app, L"缴水电费", L"", now + 3 * 86400, Repeat::Monthly, 60);
    AddReminder(app, L"整理相册", L"", now + 6 * 86400, Repeat::None, 0);
    app.Tick();
    Pump(250);
    Check(app.ActiveCount() == 5, "five active reminders after adding");
    Check(!app.activePopupValid, "no popup is due immediately");
    Snap(app.widget, snapDir, L"02_widget_items.png");

    app.OpenManager();
    Pump(250);
    Check(app.manager && IsWindowVisible(app.manager), "manager opens");
    Check(HasCaption(app.manager, L"TableMod · 提醒管理"), "TableMod manager title");
    Snap(app.manager, snapDir, L"03_manager_active.png");
    TestAutoStart(app, run);
    TestMessages(app.manager, snapDir);
    TestAppearance(app, snapDir);
    TestFontAppearance(app, snapDir);
    TestLanguage(app, snapDir);

    // New editor snapshot.
    Check(EditorOpen(L"", error), "new editor opens");
    Pump(250);
    Check(app.editor != nullptr, "editor window exists after open");
    Check(HasCaption(app.editor, L"新建提醒 · TableMod"), "TableMod new editor title");
    for (int id : {2001, 2002, 2003, 2004}) {
        Check(UsesYaHeiUI(GetDlgItem(app.editor, id)), "editor control uses Microsoft YaHei UI");
    }
    Snap(app.editor, snapDir, L"04_editor_new.png");
    // Centered native pickers must retain their original date/time value API
    // and editable keyboard segments, including the calendar drop-down.
    {
        HWND date = GetDlgItem(app.editor, 2003), time = GetDlgItem(app.editor, 2004);
        SYSTEMTIME originalDate{}, originalTime{}, fixture{}, result{};
        const bool read = DateTime_GetSystemtime(date, &originalDate) == GDT_VALID &&
                          DateTime_GetSystemtime(time, &originalTime) == GDT_VALID;
        fixture.wYear = 2030; fixture.wMonth = 4; fixture.wDay = 5;
        fixture.wHour = 14; fixture.wMinute = 25;
        Check(read && DateTime_SetSystemtime(date, GDT_VALID, &fixture) &&
              DateTime_SetSystemtime(time, GDT_VALID, &fixture), "centered native pickers accept valid values");
        wchar_t dateText[100]{}, timeText[100]{};
        GetWindowTextW(date, dateText, ARRAYSIZE(dateText));
        GetWindowTextW(time, timeText, ARRAYSIZE(timeText));
        Check(std::wstring(dateText).ends_with(L"2030-04-05") && std::wstring(timeText).ends_with(L"14:25"),
              "centered native pickers preserve visible date/time formats");
        SetFocus(date);
        SendMessageW(date, WM_KEYDOWN, VK_UP, 0);
        SendMessageW(date, WM_KEYUP, VK_UP, 0);
        Check(DateTime_GetSystemtime(date, &result) == GDT_VALID &&
              (result.wYear != fixture.wYear || result.wMonth != fixture.wMonth || result.wDay != fixture.wDay),
              "centered date picker retains keyboard segment editing");
        SetFocus(time);
        SendMessageW(time, WM_KEYDOWN, VK_UP, 0);
        SendMessageW(time, WM_KEYUP, VK_UP, 0);
        Check(DateTime_GetSystemtime(time, &result) == GDT_VALID &&
              (result.wHour != fixture.wHour || result.wMinute != fixture.wMinute),
              "centered time picker retains keyboard segment editing");
        SetFocus(date);
        SendMessageW(date, WM_KEYDOWN, VK_F4, 0);
        Pump(150);
        Check(DateTime_GetMonthCal(date) != nullptr, "centered date picker retains calendar dropdown");
        SendMessageW(date, DTM_CLOSEMONTHCAL, 0, 0);
        HRGN frame = CreateRectRgn(0, 0, 0, 0);
        const bool themed = GetWindowRgn(date, frame) > NULLREGION;
        DeleteObject(frame);
        if (themed) {
            const float s = GetDpiForWindow(app.editor) / 96.0f;
            ClickClient(app.editor, 257 * s, 295 * s);
            Pump(100);
            Check(DateTime_GetMonthCal(date) != nullptr, "themed calendar button opens native calendar");
            SendMessageW(date, DTM_CLOSEMONTHCAL, 0, 0);
            SYSTEMTIME before{};
            DateTime_GetSystemtime(time, &before);
            ClickClient(app.editor, 415 * s, 286 * s);
            Check(DateTime_GetSystemtime(time, &result) == GDT_VALID &&
                  (result.wHour != before.wHour || result.wMinute != before.wMinute), "themed time up button adjusts selected segment");
            ClickClient(app.editor, 415 * s, 304 * s);
            Check(DateTime_GetSystemtime(time, &result) == GDT_VALID && result.wHour == before.wHour && result.wMinute == before.wMinute,
                  "themed time down button restores selected segment");
        }
        DateTime_SetSystemtime(date, GDT_VALID, &originalDate);
        DateTime_SetSystemtime(time, GDT_VALID, &originalTime);
        SetFocus(GetDlgItem(app.editor, 2001));
    }

    TestMenu(app.editor, 105, 5);
    TestMenu(app.editor, 405, static_cast<int>(model::LeadOptions().size()));
    {
        HWND editor = app.editor;
        const float s = GetDpiForWindow(editor) / 96.0f;
        const size_t before = app.data.reminders.size();
        SetDlgItemTextW(editor, 2002, L"保留备注");
        SetDlgItemTextW(editor, 2006, L"明天提醒我十点交作业");
        ClickClient(editor, 560 * s, 121 * s);
        SYSTEMTIME date{}, time{};
        model::LocalDateTime tomorrow{};
        model::LocalFromEpoch(app.Now(), tomorrow); ++tomorrow.day;
        tomorrow.hour = 10; tomorrow.minute = 0; tomorrow.second = 0;
        model::LocalFromEpoch(model::EpochFromLocal(tomorrow), tomorrow);
        Check(HasCaption(GetDlgItem(editor, 2001), L"交作业") &&
              DateTime_GetSystemtime(GetDlgItem(editor, 2003), &date) == GDT_VALID &&
              DateTime_GetSystemtime(GetDlgItem(editor, 2004), &time) == GDT_VALID &&
              date.wYear == tomorrow.year && date.wMonth == tomorrow.month && date.wDay == tomorrow.day &&
              time.wHour == 10 && time.wMinute == 0 && app.data.reminders.size() == before,
              "Chinese quick entry button fills tomorrow 10:00 without saving");
        Snap(editor, snapDir, L"43_zh_quick_tomorrow.png");
        SetDlgItemTextW(editor, 2006, L"明天25:00提醒我上课");
        SendMessageW(editor, WM_APP_EDITOR_SAVE, 0, 0);
        Check(app.editor == editor && HasCaption(GetDlgItem(editor, 2001), L"交作业") &&
              HasCaption(GetDlgItem(editor, 2002), L"保留备注") && app.data.reminders.size() == before,
              "invalid quick entry leaves fields intact and blocks accidental save");
        Snap(editor, snapDir, L"44_zh_quick_invalid.png");
        SetDlgItemTextW(editor, 2006, L"每周五早上八点提醒我上课");
        ClickClient(editor, 560 * s, 121 * s);
        Snap(editor, snapDir, L"45_zh_quick_weekly.png");
        SendMessageW(editor, WM_APP_EDITOR_SAVE, 0, 0);
        const std::wstring id = IdByTitle(app, L"上课");
        const Reminder* saved = app.Find(id);
        model::LocalDateTime dt{};
        Check(!app.editor && saved && saved->repeat == Repeat::Weekly && saved->leadMinutes == 0 &&
              saved->note == L"保留备注" && model::LocalFromEpoch(saved->due, dt) &&
              dt.weekday == 5 && dt.hour == 8 && dt.minute == 0 && app.data.reminders.size() == before + 1,
              "weekly quick entry saves anchored Friday at 08:00 with on-time lead");
        if (saved) app.DeleteReminder(id);
    }
    app.CloseEditor();
    Pump(200);
    Check(app.editor == nullptr, "editor closes");

    // Edit existing reminder snapshot.
    const std::wstring weeklyId = IdByTitle(app, L"提交周报");
    Check(!weeklyId.empty(), "weekly reminder id found");
    Check(EditorOpen(weeklyId, error), "edit editor opens");
    Check(GetDlgItem(app.editor, 2006) == nullptr, "quick entry is only present for new reminders");
    Check(HasCaption(app.editor, L"编辑提醒 · TableMod"), "TableMod edit title");
    Pump(250);
    Snap(app.editor, snapDir, L"05_editor_edit.png");
    app.CloseEditor();
    Pump(180);

    // Trigger a popup via the real scheduler path.
    const std::wstring urgentId = AddReminder(app, L"准备出发", L"带上门禁卡", now + 600, Repeat::None, 15);
    Check(!urgentId.empty(), "urgent reminder added");
    app.Tick();
    Pump(350);
    Check(app.activePopupValid, "popup becomes active after trigger");
    Check(app.popup && IsWindowVisible(app.popup), "popup window is visible");
    Snap(app.popup, snapDir, L"06_popup.png");

    // Snooze -> verify persisted state and that a second due fires again.
    {
        RECT cr{};
        GetClientRect(app.popup, &cr);
        const float S = static_cast<float>(GetDpiForWindow(app.popup)) / 96.0f;
        const float pad = 20.0f * S;
        const float dismissW = 94.0f * S;
        const float snoozeW = std::max(132.0f * S, static_cast<float>(cr.right - cr.left) - 2 * pad -
                                                         dismissW - 100.0f * S - 16.0f * S);
        const int sx = static_cast<int>(pad + dismissW + 8.0f * S + snoozeW * 0.5f);
        const int sy = static_cast<int>(static_cast<float>(cr.bottom - cr.top) - 20.0f * S - 20.0f * S);
        SendMessageW(app.popup, WM_LBUTTONUP, 0, MAKELPARAM(sx, sy));
    }
    Pump(120);
    {
        Reminder* r = app.Find(urgentId);
        Check(!app.activePopupValid, "popup cleared after snooze");
        Check(r && r->snoozeUntil >= app.Now() + 590 && r->snoozeUntil <= app.Now() + 610,
              "snoozeUntil set to +10 minutes");
        Check(r && r->snoozeForDue == r->due, "snooze tied to the occurrence");
        if (r) {
            r->snoozeUntil = app.Now() - 1; // fast-forward the snooze in the smoke test only
            app.Tick();
            Pump(300);
            Check(app.activePopupValid, "snooze fires popup again");
            Snap(app.popup, snapDir, L"07_popup_snoozed.png");
        }
    }
    {
        RECT cr{};
        GetClientRect(app.popup, &cr);
        const float S = static_cast<float>(GetDpiForWindow(app.popup)) / 96.0f;
        const int sx = static_cast<int>(static_cast<float>(cr.right) - 20.0f * S - 50.0f * S);
        const int sy = static_cast<int>(static_cast<float>(cr.bottom) - 20.0f * S - 20.0f * S);
        SendMessageW(app.popup, WM_LBUTTONUP, 0, MAKELPARAM(sx, sy));
    }
    Pump(250);
    Check(!app.activePopupValid, "popup cleared after complete");
    {
        const Reminder* r = app.Find(urgentId);
        Check(r && r->completed, "one-time reminder completed from popup");
    }
    Check(!IsWindowVisible(app.popup), "popup hidden after complete");

    // Complete another item directly and verify the completed tab via a real click.
    const std::wstring dentistId = IdByTitle(app, L"预约牙医复诊");
    app.CompleteReminder(dentistId);
    Pump(200);
    Snap(app.manager, snapDir, L"08_manager_after_complete.png");

    {
        RECT rc{};
        GetClientRect(app.manager, &rc);
        const float S = static_cast<float>(GetDpiForWindow(app.manager)) / 96.0f;
        const float doneTabX = 34.0f * S + (138.0f + 8.0f + 61.0f) * S;
        const float tabY = (101.0f + 17.0f) * S;
        ClickClient(app.manager, doneTabX, tabY);
        Pump(250);
        Snap(app.manager, snapDir, L"09_manager_completed.png");
        const float activeTabX = 28.0f * S + 69.0f * S;
        ClickClient(app.manager, activeTabX, tabY);
        Pump(200);
    }

    // Click the manager's 新建提醒 button; it must open the editor with our own hInst.
    {
        RECT rc{};
        GetClientRect(app.manager, &rc);
        const float S = static_cast<float>(GetDpiForWindow(app.manager)) / 96.0f;
        const float x = static_cast<float>(rc.right) - 28.0f * S - 63.0f * S;
        const float y = (24.0f + 20.0f) * S;
        ClickClient(app.manager, x, y);
        Pump(250);
        Check(app.editor != nullptr, "clicking 新建提醒 opens editor");
        if (app.editor) {
            HWND titleControl = GetDlgItem(app.editor, 2001);
            HWND dateControl = GetDlgItem(app.editor, 2003);
            HWND undatedControl = GetDlgItem(app.editor, 2005);
            Check(titleControl != nullptr, "editor has title edit control");
            if (titleControl) SetWindowTextW(titleControl, L"买牛奶");
            Pump(80);
            if (titleControl && dateControl && undatedControl) {
                SetFocus(titleControl);
                SendMessageW(titleControl, WM_KEYDOWN, VK_TAB, 0);
                Check(GetFocus() == undatedControl, "Tab moves focus from title to the undated checkbox");
                SendMessageW(undatedControl, WM_KEYDOWN, VK_TAB, 0);
                Pump(30);
                Check(GetFocus() == dateControl, "Tab moves focus from the unchecked checkbox to the date picker");
                SetFocus(titleControl);
                SendMessageW(titleControl, WM_KEYDOWN, VK_RETURN, 0);
            } else {
                SendMessageW(app.editor, WM_APP_EDITOR_SAVE, 0, 0);
            }
            Pump(300);
            Check(app.editor == nullptr, "editor closes after Enter in title");
            Check(!IdByTitle(app, L"买牛奶").empty(), "new reminder saved from editor controls");
            Check(app.ActiveCount() == 5, "active count after add/complete flows");
        }
    }
    Pump(200);
    Snap(app.manager, snapDir, L"10_manager_final.png");
    Snap(app.widget, snapDir, L"11_widget_final.png");

    // Footer 提示音 toggle via real hit-testing; restore the default after the check.
    {
        RECT cr{};
        GetClientRect(app.manager, &cr);
        const float S = static_cast<float>(GetDpiForWindow(app.manager)) / 96.0f;
        const float soundX = (28.0f + 110.0f + 54.0f) * S;
        const float footerY = static_cast<float>(cr.bottom) - 28.0f * S;
        const bool before = app.data.settings.soundEnabled;
        ClickClient(app.manager, soundX, footerY);
        Pump(120);
        Check(app.data.settings.soundEnabled != before, "clicking 提示音 toggles sound setting");
        ClickClient(app.manager, soundX, footerY);
        Pump(120);
        Check(app.data.settings.soundEnabled == before, "clicking 提示音 again restores sound setting");
    }

    // Verify repeat completion advances to a future occurrence.
    {
        Reminder* r = app.Find(weeklyId);
        const int64_t oldDue = r ? r->due : 0;
        app.CompleteReminder(weeklyId);
        Reminder* r2 = app.Find(weeklyId);
        Check(r2 && !r2->completed && r2->due > oldDue && r2->due > app.Now(),
              "repeating completion advances to next future occurrence");
    }

    // ---------------- Scheduler state-machine checks ----------------
    auto clearForEngine = [&]() {
        app.activePopupValid = false;
        app.activePopup = PopupTicket{};
        app.popupQueue.clear();
        PopupHide();
        app.data.reminders.clear();
    };
    auto pushReminder = [&](const wchar_t* title, int64_t due, Repeat repeat, int lead) -> std::wstring {
        Reminder r;
        r.id = model::NewId();
        r.title = title;
        r.due = due;
        r.repeat = repeat;
        r.leadMinutes = lead;
        r.createdAt = app.Now();
        r.updatedAt = r.createdAt;
        app.data.reminders.push_back(r);
        return r.id;
    };

    {
        clearForEngine();
        const int64_t now2 = app.Now();
        const std::wstring id = pushReminder(L"提前触发检查", now2 + 120, Repeat::None, 15);
        app.Tick();
        Pump(40);
        Check(app.activePopupValid && app.activePopup.id == id, "lead-time trigger shows popup");
        Reminder* r = app.Find(id);
        Check(r && r->lastNotifiedDue == r->due, "lead-time trigger marks occurrence notified");
        app.PopupDismiss();
        Pump(40);
        Check(!app.activePopupValid, "dismiss closes active popup");
        app.Tick();
        Pump(30);
        Check(!app.activePopupValid, "dismissed occurrence does not re-popup");
        r = app.Find(id);
        Check(r && !r->completed, "dismiss without complete keeps reminder active");
    }

    {
        clearForEngine();
        const int64_t now2 = app.Now();
        const std::wstring id = pushReminder(L"逾期补提醒检查", now2 - 600, Repeat::None, 15);
        app.Tick();
        Pump(40);
        Check(app.activePopupValid && app.activePopup.id == id, "overdue one-time reminder pops on next tick");
        app.PopupDismiss();
        Pump(30);
        app.Tick();
        Pump(30);
        Check(!app.activePopupValid, "dismissed overdue one-time reminder does not nag again");
    }

    {
        clearForEngine();
        const int64_t now2 = app.Now();
        const std::wstring id = pushReminder(L"重复自动推进检查", now2 - 5, Repeat::Daily, 0);
        Reminder* r = app.Find(id);
        r->lastNotifiedDue = r->due; // 已提示过，但周期已经走到过去
        app.Tick();
        Pump(40);
        Check(!app.activePopupValid, "handled past repeating occurrence is not re-notified");
        r = app.Find(id);
        Check(r && r->due > now2 && r->lastNotifiedDue == 0, "handled past repeating occurrence rolls forward");
    }

    {
        clearForEngine();
        const int64_t now2 = app.Now();
        const std::wstring id = pushReminder(L"错失补提醒检查", now2 - 120, Repeat::Daily, 0);
        app.Tick();
        Pump(40);
        Reminder* r = app.Find(id);
        Check(app.activePopupValid && r && r->due <= now2, "recent missed repeating occurrence is caught up");
        app.PopupDismiss();
        Pump(40);
        app.Tick();
        Pump(30);
        r = app.Find(id);
        Check(r && r->due > app.Now() && r->lastNotifiedDue == 0, "after dismissing missed occurrence, next cycle is scheduled");
        Check(!app.activePopupValid, "no popup for future cycle yet");
    }

    {
        clearForEngine();
        const int64_t now2 = app.Now();
        const std::wstring id = pushReminder(L"过久错失跳过检查", now2 - 2 * 86400, Repeat::Daily, 0);
        app.Tick();
        Pump(40);
        Reminder* r = app.Find(id);
        Check(!app.activePopupValid, "very old repeating occurrence is skipped instead of queued");
        Check(r && r->due > now2 && r->lastNotifiedDue == 0, "very old repeating occurrence advances to future");
    }

    {
        clearForEngine();
        const int64_t now2 = app.Now();
        const std::wstring id = pushReminder(L"重复提前完成检查", now2 + 300, Repeat::Weekly, 15);
        Reminder before = *app.Find(id);
        const int64_t expectedNext = model::NextOccurrenceAfter(before, before.due);
        app.Tick();
        Pump(40);
        Check(app.activePopupValid && app.activePopup.id == id, "repeating reminder pops in lead window");
        app.PopupComplete();
        Pump(40);
        Reminder* r = app.Find(id);
        Check(r && !r->completed, "completing repeated occurrence keeps reminder active");
        Check(r && r->due == expectedNext, "completing repeated occurrence advances exactly one cycle");
    }

    {
        clearForEngine();
        const int64_t now2 = app.Now();
        const std::wstring id = pushReminder(L"恢复检查", now2 + 300, Repeat::None, 15);
        app.CompleteReminder(id);
        Reminder* r = app.Find(id);
        Check(r && r->completed, "one-time completion marks completed");
        app.RestoreReminder(id);
        r = app.Find(id);
        Check(r && !r->completed, "restore returns reminder to active list");
        app.PopupDismiss();
        app.CompleteReminder(id);
    }

    {
        clearForEngine();
        const int64_t now2 = app.Now();
        const std::wstring id1 = pushReminder(L"弹窗队列检查一", now2 + 300, Repeat::None, 15);
        const std::wstring id2 = pushReminder(L"弹窗队列检查二", now2 + 320, Repeat::None, 15);
        app.Tick();
        Pump(50);
        Check(app.activePopupValid && app.activePopup.id == id1, "first due popup is displayed first");
        Check(app.popupQueue.size() == 1, "second due popup stays queued");
        app.PopupDismiss();
        Pump(50);
        Check(app.activePopupValid && app.activePopup.id == id2, "next queued popup appears after dismiss");
        app.PopupDismiss();
        Pump(40);
        Check(!app.activePopupValid && app.popupQueue.empty(), "popup queue drains");
        app.CompleteReminder(id1);
        app.CompleteReminder(id2);
    }

    clearForEngine();
    const std::wstring todoId = TestUndatedReminders(app, snapDir);
    // Relaunch with the todo, then remove it and check the compact empty layout.
    app.data.settings.appearance = {320, 248, 64, 23, 30, 45};
    app.data.settings.language = UiLanguage::English;
    i18n::SetLanguage(UiLanguage::English);
    app.ToggleAutoStart();
    app.Exit();
    Pump(80);
    app.Shutdown();
    App reopened(run.root, startupDir.wstring());
    g_app = &reopened;
    Check(reopened.Initialize(GetModuleHandleW(nullptr), dataDir, error), "relaunch with saved settings");
    if (reopened.widget) {
        Check(reopened.data.settings.language == UiLanguage::English && i18n::English(), "English language survives app restart");
        Check(reopened.data.settings.autoStart && reopened.IsAutoStartEnabled(), "startup enabled across relaunch");
        const Reminder* todo = reopened.Find(todoId);
        Check(todo && todo->undated && todo->due == 0 && !reopened.HasOverdue() && !reopened.activePopupValid,
              "undated todo reloads without a deadline, overdue status, or popup");
        reopened.DeleteReminder(todoId);
        reopened.ToggleAutoStart();
        Pump(80);
        const int dpi = GetDpiForWindow(reopened.widget);
        RECT rc{};
        GetClientRect(reopened.widget, &rc);
        Check(reopened.data.settings.appearance == app.data.settings.appearance &&
              rc.right == MulDiv(320, dpi, 96) && rc.bottom == MulDiv(248, dpi, 96),
              "relaunch preserves size, radius, and background even when empty");
        Snap(reopened.widget, snapDir, L"16_widget_compact_empty.png");
        ClickClient(reopened.widget, 160 * dpi / 96.0f, 204 * dpi / 96.0f);
        Pump(120);
        Check(reopened.editor && IsWindowVisible(reopened.editor), "compact empty widget opens first reminder editor");
        reopened.CloseEditor();
        Pump(80);
        reopened.Exit();
        Pump(80);
        reopened.Shutdown();
        AppData persisted;
        Check(LoadData(reopened.statePath, persisted, error) == LoadOutcome::Ok &&
              persisted.settings.appearance == app.data.settings.appearance && persisted.reminders.empty(),
              "final settings file is readable after shutdown");
    }
    g_app = nullptr;
    CoUninitialize();
    std::printf("UI smoke: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed == 0 ? 0 : 1;
}
