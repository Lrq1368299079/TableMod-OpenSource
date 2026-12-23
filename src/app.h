#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cstdint>
#include <deque>
#include <string>
#include <vector>

#include "model.h"

// 主程序与各窗口之间共享的消息、命令和全局 App 实例。
constexpr wchar_t kControllerClass[] = L"TableMod.Controller";
constexpr wchar_t kWidgetClass[] = L"TableMod.Widget";
constexpr wchar_t kManagerClass[] = L"TableMod.Manager";
constexpr wchar_t kEditorClass[] = L"TableMod.Editor";
constexpr wchar_t kPopupClass[] = L"TableMod.Popup";

constexpr wchar_t kAppName[] = L"TableMod";
constexpr wchar_t kAppVersion[] = L"1.3.0";
constexpr wchar_t kRunValueName[] = L"TableMod";
constexpr wchar_t kMutexName[] = L"Local\\TableMod.Reminder.SingleInstance";

constexpr UINT WM_APP_TRAY = WM_APP + 1;
constexpr UINT WM_APP_SHOW_MANAGER = WM_APP + 2;
constexpr UINT WM_APP_EDITOR_SAVE = WM_APP + 3;
constexpr UINT WM_APP_EDITOR_CANCEL = WM_APP + 4;
constexpr UINT WM_APP_EDITOR_CHANGED = WM_APP + 5;

constexpr UINT_PTR kSchedulerTimerId = 1;

enum AppCommand : int {
    CMD_NONE = 0,
    CMD_OPEN_MANAGER = 101,
    CMD_NEW_REMINDER,
    CMD_TOGGLE_WIDGET,
    CMD_TOGGLE_TOPMOST,
    CMD_TOGGLE_SOUND,
    CMD_TOGGLE_AUTOSTART,
    CMD_EXIT,
    CMD_OPEN_DATA_FOLDER,
    CMD_APPEARANCE
};

struct PopupTicket {
    std::wstring id;
    int64_t due = 0;
};

class App {
public:
    explicit App(HKEY registryRoot = HKEY_CURRENT_USER, const std::wstring& startupOverride = {})
        : userRegistry(registryRoot), startupDirectoryOverride(startupOverride) {}

    const HKEY userRegistry;
    const std::wstring startupDirectoryOverride;
    HINSTANCE hInst = nullptr;

    // 数据
    AppData data;
    std::wstring dataDir;
    std::wstring statePath;
    bool dataDirIsFallback = false;
    std::wstring startupNotice;
    std::wstring lastSaveError;
    bool saveErrorShown = false;

    // 系统资源句柄
    HWND controller = nullptr;
    HWND widget = nullptr;
    HWND manager = nullptr;
    HWND editor = nullptr;
    HWND appearance = nullptr;
    HWND popup = nullptr;
    HICON iconSmall = nullptr;
    HICON iconBig = nullptr;
    ULONG_PTR gdiplusToken = 0;
    UINT msgTaskbarCreated = 0;
    bool trayAdded = false;
    bool exiting = false;
    bool initialized = false;
    std::wstring lastTrayTip;

    // 提醒弹窗队列
    std::deque<PopupTicket> popupQueue;
    PopupTicket activePopup{};
    bool activePopupValid = false;

    // 生命周期
    bool Initialize(HINSTANCE instance, const std::wstring& dataDirOverride, std::wstring& error);
    void Shutdown();
    void Exit();
    bool SaveState();
    void Tick();
    void ScheduleTimer();

    // 查询
    int64_t Now() const { return model::NowSeconds(); }
    Reminder* Find(const std::wstring& id, size_t* index = nullptr);
    const Reminder* Find(const std::wstring& id, size_t* index = nullptr) const;
    std::vector<const Reminder*> ActiveSorted() const;
    std::vector<const Reminder*> CompletedSorted() const;
    int ActiveCount() const;
    bool HasOverdue() const;
    bool IsPending(const std::wstring& id, int64_t due) const;
    void CancelPending(const std::wstring& id);
    void ReconcilePopups();

    // 用户操作（都会负责保存并刷新）
    void CompleteReminder(const std::wstring& id);
    void DeleteReminder(const std::wstring& id);
    void RestoreReminder(const std::wstring& id);
    bool UpsertReminder(const std::wstring& editId, const Reminder& draft);
    void PopupDismiss();
    void PopupSnooze(int minutes);
    void PopupComplete();
    void ToggleSound();
    void ToggleAutoStart();
    void ToggleWidgetVisible();
    void ToggleWidgetTopmost();
    void SetWidgetVisible(bool visible);

    // 窗口与系统集成
    void ShowLaunchWindows(bool showManager);
    void OpenManager(const std::wstring& focusId = L"");
    void OpenEditor(const std::wstring& id);
    void CloseEditor();
    void HandleCommand(int command);
    void OpenDataFolder();
    void ShowAppMenu(HWND owner, POINT pt);
    void SyncWidgetZOrder();
    void TrayMessage(WPARAM wParam, LPARAM lParam);
    void AddTrayIcon();
    void RemoveTrayIcon();
    void UpdateTrayTip();
    bool IsAutoStartEnabled() const;
    LSTATUS CheckAutoStartAccess() const;

    // 内部辅助
    void AfterMutation();
    bool PreserveCorruptFile(const std::wstring& path);
    static LRESULT CALLBACK ControllerWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
};

extern App* g_app;
