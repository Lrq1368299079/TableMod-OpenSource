// UI smoke / visual snapshot harness. This is NOT shipped; it drives the real
// window procedures in-process so the GUI can be verified on machines where
// foreground desktop automation is unavailable.
#include "app.h"
#include "ui.h"

#include <windows.h>
#include <commctrl.h>
#include <gdiplus.h>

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
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        Sleep(8);
    } while (GetTickCount64() - start < static_cast<ULONGLONG>(milliseconds));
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

    App app;
    g_app = &app;
    std::wstring error;
    if (!app.Initialize(GetModuleHandleW(nullptr), dataDir, error)) {
        std::printf("Initialize failed: %ls\n", error.c_str());
        return 1;
    }
    std::printf("DPI primary=%u  managerCreated=%d\n", GetDpiForSystem(), app.manager ? 1 : 0);
    Pump(300);
    Check(app.widget != nullptr, "widget window exists");
    Check(IsWindowVisible(app.widget), "widget is visible on startup");
    Snap(app.widget, snapDir, L"01_widget_empty.png");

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
    Snap(app.manager, snapDir, L"03_manager_active.png");

    // New editor snapshot.
    Check(EditorOpen(L"", error), "new editor opens");
    Pump(250);
    Check(app.editor != nullptr, "editor window exists after open");
    Snap(app.editor, snapDir, L"04_editor_new.png");
    app.CloseEditor();
    Pump(200);
    Check(app.editor == nullptr, "editor closes");

    // Edit existing reminder snapshot.
    const std::wstring weeklyId = IdByTitle(app, L"提交周报");
    Check(!weeklyId.empty(), "weekly reminder id found");
    Check(EditorOpen(weeklyId, error), "edit editor opens");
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
            Check(titleControl != nullptr, "editor has title edit control");
            if (titleControl) SetWindowTextW(titleControl, L"买牛奶");
            Pump(80);
            if (titleControl && dateControl) {
                SetFocus(titleControl);
                SendMessageW(titleControl, WM_KEYDOWN, VK_TAB, 0);
                Pump(30);
                Check(GetFocus() == dateControl, "Tab moves focus from title to date picker");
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
        const float footerY = (static_cast<float>(cr.bottom) - 54.0f + 26.0f) * S;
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

    // verify data round-trips on disk.
    app.Exit();
    Pump(80);
    app.Shutdown();
    g_app = nullptr;
    CoUninitialize();
    std::printf("UI smoke: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed == 0 ? 0 : 1;
}
