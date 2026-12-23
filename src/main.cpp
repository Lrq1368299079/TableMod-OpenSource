#include "app.h"
#include "ui.h"
#include "ui_common.h"

#include <windows.h>
#include <objbase.h>
#include <shellapi.h>

#include <string>

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int) {
    // 清单里也声明了 PerMonitorV2；这里再次设置以兼容直接运行/特殊宿主。
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    std::wstring dataDirOverride;
    bool openManagerOnStart = false;
    bool checkAutoStartAccess = false;
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argv) {
        for (int i = 1; i < argc; ++i) {
            const std::wstring arg = argv[i];
            if (arg == L"--data-dir" && i + 1 < argc) {
                dataDirOverride = argv[++i];
            } else if (arg == L"--manager") {
                openManagerOnStart = true;
            } else if (arg == L"--check-autostart-access") {
                checkAutoStartAccess = true;
            }
        }
        LocalFree(argv);
    }

    if (checkAutoStartAccess) {
        const LSTATUS status = App{}.CheckAutoStartAccess();
        CoUninitialize();
        return static_cast<int>(status);
    }

    HANDLE instanceMutex = CreateMutexW(nullptr, TRUE, kMutexName);
    if (instanceMutex && GetLastError() == ERROR_ALREADY_EXISTS) {
        // 第二个实例：唤醒已有实例打开管理窗口，然后安静退出。
        HWND existing = FindWindowW(kControllerClass, nullptr);
        if (existing) PostMessageW(existing, WM_APP_SHOW_MANAGER, 0, 0);
        CloseHandle(instanceMutex);
        CoUninitialize();
        return 0;
    }

    App app;
    g_app = &app;
    std::wstring error;
    if (!app.Initialize(hInstance, dataDirOverride, error)) {
        ui::ShowMessage(nullptr, error.c_str(), kAppName, MB_OK | MB_ICONERROR);
        g_app = nullptr;
        if (instanceMutex) CloseHandle(instanceMutex);
        CoUninitialize();
        return 1;
    }

    if (!app.startupNotice.empty()) {
        ui::ShowMessage(nullptr, app.startupNotice.c_str(), kAppName, MB_OK | MB_ICONINFORMATION);
    }

    if (openManagerOnStart) {
        app.OpenManager();
    }

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (app.appearance && IsDialogMessageW(app.appearance, &msg)) continue;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    app.Shutdown();
    g_app = nullptr;
    if (instanceMutex) CloseHandle(instanceMutex);
    CoUninitialize();
    return static_cast<int>(msg.wParam);
}
