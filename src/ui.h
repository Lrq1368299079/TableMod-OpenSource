#pragma once

#include "app.h"

// ---- 桌面挂件 ----
bool WidgetRegisterClass(HINSTANCE instance);
HWND WidgetCreate();
void WidgetRefresh();     // 根据数据更新尺寸/位置、Z 序、显示状态并重绘
void WidgetSavePositionFromRect(const RECT& rc);
void WidgetDestroy();

// ---- 管理窗口 ----
bool ManagerRegisterClass(HINSTANCE instance);
void ManagerShow(const std::wstring& focusId = L"");
void ManagerHide();
void ManagerRefresh();
void ManagerDestroy();

// ---- 新建 / 编辑窗口 ----
bool EditorRegisterClass(HINSTANCE instance);
bool EditorOpen(const std::wstring& editId, std::wstring& error);
void EditorClose();
void EditorDestroy();
void EditorRefreshPreview();

// ---- 提醒弹窗 ----
bool PopupRegisterClass(HINSTANCE instance);
void PopupShowFor(const Reminder& reminder, int64_t due);
void PopupHide();
void PopupDestroy();
