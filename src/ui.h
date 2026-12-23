#pragma once

#include "app.h"

namespace Gdiplus { class Graphics; class RectF; }

// ---- 桌面挂件 ----
bool WidgetRegisterClass(HINSTANCE instance);
HWND WidgetCreate();
void WidgetRefresh(bool savePosition = true);
int WidgetAutoHeight(int activeCount);
SIZE DrawWidgetPreview(Gdiplus::Graphics& g, const Gdiplus::RectF& area, const WidgetAppearance& appearance);
void AppearanceShow();
void AppearanceSyncWidgetSize();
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
void EditorRefreshFont();
void OpenEnglishCalendar(HWND owner, HWND picker);

// ---- 提醒弹窗 ----
bool PopupRegisterClass(HINSTANCE instance);
void PopupShowFor(const Reminder& reminder, int64_t due);
void PopupHide();
void PopupDestroy();
void PopupRefreshFont();
