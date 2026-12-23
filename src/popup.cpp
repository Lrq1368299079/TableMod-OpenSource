#include "ui.h"
#include "ui_common.h"

#include <gdiplus.h>
#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <string>

namespace {

using namespace Gdiplus;

struct PopupState {
    std::wstring id;
    std::wstring title;
    std::wstring note;
    int64_t due = 0;
    Repeat repeat = Repeat::None;
    int leadMinutes = 0;
    int dpi = 96;
    int hover = 0;

    RectF hitClose;
    RectF hitDismiss;
    RectF hitSnooze;
    RectF hitComplete;
};

enum PopupHit {
    PH_NONE = 0,
    PH_CLOSE = 1,
    PH_DISMISS = 2,
    PH_SNOOZE = 3,
    PH_COMPLETE = 4
};

struct PopupLayout {
    int width = 0;
    int height = 0;
    RectF close;
    RectF title;
    RectF info1;
    RectF info2;
    RectF note;
    RectF dismiss;
    RectF snooze;
    RectF complete;
    bool hasNote = false;
};

PopupState* StateOf(HWND hwnd) {
    return reinterpret_cast<PopupState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
}

void BuildLayout(Graphics& g, const PopupState& st, PopupLayout& lo) {
    const float S = static_cast<float>(st.dpi) / 96.0f;
    auto dp = [&](float v) { return v * S; };
    lo.width = static_cast<int>(std::lround(dp(384.0f)));
    const float pad = dp(20.0f);
    const float top = dp(18.0f);
    const float contentW = dp(384.0f) - pad * 2.0f;

    lo.close = RectF(lo.width - pad - dp(30.0f), top - dp(4.0f), dp(30.0f), dp(30.0f));

    const float titleY = top + dp(36.0f);
    const float titlePx = dp(20.0f);
    float titleH = ui::MeasureWrappedHeight(g, st.title, contentW, titlePx, ui::TSBold) + dp(4.0f);
    titleH = std::clamp(titleH, dp(30.0f), dp(60.0f));
    lo.title = RectF(pad, titleY, contentW, titleH);

    const float infoY = titleY + titleH + dp(3.0f);
    lo.info1 = RectF(pad, infoY, contentW, dp(25.0f));
    lo.info2 = RectF(pad, infoY + dp(23.0f), contentW, dp(22.0f));

    float y = infoY + dp(48.0f);
    lo.hasNote = !st.note.empty();
    if (lo.hasNote) {
        const float notePad = dp(12.0f);
        const float notePx = dp(13.0f);
        float textH = ui::MeasureWrappedHeight(g, st.note, contentW - notePad * 2.0f, notePx, ui::TSRegular);
        textH = std::clamp(textH, dp(20.0f), dp(62.0f));
        lo.note = RectF(pad, y, contentW, textH + dp(22.0f));
        y += lo.note.Height + dp(10.0f);
    } else {
        y += dp(10.0f);
    }

    const float btnH = dp(40.0f);
    const float gap = dp(8.0f);
    const float bwDismiss = dp(94.0f);
    const float bwSnooze = std::max(dp(132.0f), lo.width - pad * 2.0f - bwDismiss - dp(100.0f) - gap * 2.0f);
    const float bwComplete = dp(100.0f);
    lo.dismiss = RectF(pad, y, bwDismiss, btnH);
    lo.snooze = RectF(pad + bwDismiss + gap, y, bwSnooze, btnH);
    lo.complete = RectF(lo.width - pad - bwComplete, y, bwComplete, btnH);
    y += btnH + dp(20.0f);
    lo.height = static_cast<int>(std::lround(y));
}

int HitTest(const PopupState& st, POINT pt) {
    if (ui::HitF(st.hitClose, pt)) return PH_CLOSE;
    if (ui::HitF(st.hitDismiss, pt)) return PH_DISMISS;
    if (ui::HitF(st.hitSnooze, pt)) return PH_SNOOZE;
    if (ui::HitF(st.hitComplete, pt)) return PH_COMPLETE;
    return PH_NONE;
}

void PaintPopup(HWND hwnd, HDC dc) {
    PopupState* st = StateOf(hwnd);
    if (!st) return;

    ui::PaintBuffered(hwnd, dc, [&](Graphics& g) {
        PopupLayout lo;
        BuildLayout(g, *st, lo);
        st->hitClose = lo.close;
        st->hitDismiss = lo.dismiss;
        st->hitSnooze = lo.snooze;
        st->hitComplete = lo.complete;

        const float S = static_cast<float>(st->dpi) / 96.0f;
        auto dp = [&](float v) { return v * S; };
        const float w = static_cast<float>(lo.width);
        const float h = static_cast<float>(lo.height);

        const RectF bounds(0, 0, w, h);
        ui::FillRect(g, ui::kSurface, bounds);
        ui::StrokeInsetRoundRect(g, ui::kWindowBorder, bounds, dp(18.0f), std::max(1.0f, std::round(S)));

        // 顶部：品牌标记 + 关闭按钮
        const RectF mark(dp(20.0f), dp(16.0f), dp(24.0f), dp(24.0f));
        ui::DrawAppMark(g, mark);
        ui::DrawTextAt(g, kAppName, dp(51.0f), dp(15.0f), dp(180.0f), dp(26.0f),
                       dp(13.0f), ui::TSBold, ui::kAccentDark, StringAlignmentNear, false, 255, ui::kUiFont);

        if (st->hover == PH_CLOSE) {
            ui::FillRoundRect(g, ui::kSurfaceAlt, lo.close, dp(15.0f));
        }
        ui::DrawCloseIcon(g, RectF(lo.close.X + dp(8.0f), lo.close.Y + dp(8.0f), dp(14.0f), dp(14.0f)),
                          ui::kMuted, std::max(1.5f, dp(1.8f)));

        // 标题（最多两行）
        ui::DrawText(g, st->title, lo.title, dp(20.0f), ui::TSBold, ui::kInk, StringAlignmentNear, true);

        // 目标时间与倒计时说明
        const int64_t now = model::NowSeconds();
        const std::wstring target = i18n::Tr(L"目标时间  ", L"Due  ") + model::FormatDateText(st->due, now);
        ui::DrawText(g, target, lo.info1, dp(13.5f), ui::TSBold, ui::kAccentDark);

        std::wstring detail = model::HumanCountdown(st->due, now);
        detail += L"  ·  ";
        detail += (st->leadMinutes <= 0 ? std::wstring(i18n::Tr(L"到点提醒", L"On time")) : model::LeadLabel(st->leadMinutes));
        if (st->repeat != Repeat::None) {
            detail += L"  ·  ";
            detail += model::RepeatLabel(st->repeat);
        }
        ui::DrawText(g, detail, lo.info2, dp(12.5f), ui::TSRegular, ui::kMuted);

        // 备注
        if (lo.hasNote) {
            ui::FillRoundRect(g, ui::kSurfaceAlt, lo.note, dp(12.0f));
            const RectF textRect(lo.note.X + dp(12.0f), lo.note.Y + dp(10.0f),
                                 lo.note.Width - dp(24.0f), lo.note.Height - dp(18.0f));
            ui::DrawText(g, st->note, textRect, dp(13.0f), ui::TSRegular, ui::kInkSoft,
                         StringAlignmentNear, true);
        }

        const float radius = dp(10.0f);
        // 知道了（仅关闭，不完成）
        {
            const bool hovered = st->hover == PH_DISMISS;
            if (hovered) ui::FillRoundRect(g, ui::kSurfaceAlt, lo.dismiss, radius);
            ui::StrokeRoundRect(g, ui::kBorderStrong, RectF(lo.dismiss.X + 0.5f, lo.dismiss.Y + 0.5f,
                                                           lo.dismiss.Width - 1.0f, lo.dismiss.Height - 1.0f),
                                radius, 1.0f);
            ui::DrawText(g, i18n::Tr(L"知道了", L"Dismiss"), lo.dismiss, dp(13.0f), ui::TSBold, ui::kInkSoft,
                         StringAlignmentCenter);
        }
        // 稍后 10 分钟
        {
            const bool hovered = st->hover == PH_SNOOZE;
            ui::FillRoundRect(g, hovered ? ui::kAccentSoftHover : ui::kAccentSoft, lo.snooze, radius);
            ui::DrawText(g, i18n::Tr(L"稍后 ", L"Snooze ") + std::to_wstring(model::kSnoozeMinutes) + i18n::Tr(L" 分钟", L" min"), lo.snooze,
                         dp(13.0f), ui::TSBold, ui::kAccentDark, StringAlignmentCenter);
        }
        // 完成
        {
            const bool hovered = st->hover == PH_COMPLETE;
            ui::FillRoundRect(g, hovered ? RGB(190, 78, 43) : ui::kAccent, lo.complete, radius);
            ui::DrawText(g, i18n::Tr(L"完成", L"Done"), lo.complete, dp(13.0f), ui::TSBold, ui::kSurface,
                         StringAlignmentCenter);
        }
    });
}

int PreferredHeight(PopupState& st, int width) {
    HDC screen = GetDC(nullptr);
    HDC mem = CreateCompatibleDC(screen);
    HBITMAP bmp = CreateCompatibleBitmap(screen, 8, 8);
    HGDIOBJ old = SelectObject(mem, bmp);
    int height = 0;
    {
        Graphics g(mem);
        PopupLayout lo;
        BuildLayout(g, st, lo);
        (void)width;
        height = std::max(lo.height, 80);
        st.hitClose = lo.close;
        st.hitDismiss = lo.dismiss;
        st.hitSnooze = lo.snooze;
        st.hitComplete = lo.complete;
    }
    SelectObject(mem, old);
    DeleteObject(bmp);
    DeleteDC(mem);
    ReleaseDC(nullptr, screen);
    return height;
}

void ApplyDpi(PopupState& st, int dpi) {
    st.dpi = dpi > 0 ? dpi : 96;
}

LRESULT CALLBACK PopupWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    PopupState* st = StateOf(hwnd);
    switch (msg) {
        case WM_CREATE: {
            auto* created = new PopupState();
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(created));
            return 0;
        }
        case WM_NCDESTROY: {
            PopupState* old = StateOf(hwnd);
            if (g_app && g_app->popup == hwnd) g_app->popup = nullptr;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
            delete old;
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC dc = BeginPaint(hwnd, &ps);
            if (st) PaintPopup(hwnd, dc);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_PRINTCLIENT: {
            if (st) PaintPopup(hwnd, reinterpret_cast<HDC>(wParam));
            return 0;
        }
        case WM_MOUSEMOVE: {
            if (!st) return 0;
            POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            const int hover = HitTest(*st, pt);
            if (hover != st->hover) {
                st->hover = hover;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd, 0};
            TrackMouseEvent(&tme);
            return 0;
        }
        case WM_MOUSELEAVE:
            if (st && st->hover != 0) {
                st->hover = 0;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        case WM_SETCURSOR:
            if (LOWORD(lParam) == HTCLIENT && st) {
                POINT pt{};
                GetCursorPos(&pt);
                ScreenToClient(hwnd, &pt);
                SetCursor(LoadCursorW(nullptr, HitTest(*st, pt) ? IDC_HAND : IDC_ARROW));
                return TRUE;
            }
            break;
        case WM_MOUSEACTIVATE:
            return MA_NOACTIVATE;
        case WM_LBUTTONUP: {
            if (!st) return 0;
            POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            const int hit = HitTest(*st, pt);
            if (hit == PH_DISMISS || hit == PH_CLOSE) {
                if (g_app) g_app->PopupDismiss();
            } else if (hit == PH_SNOOZE) {
                if (g_app) g_app->PopupSnooze(model::kSnoozeMinutes);
            } else if (hit == PH_COMPLETE) {
                if (g_app) g_app->PopupComplete();
            }
            return 0;
        }
        case WM_DPICHANGED: {
            if (st) {
                ApplyDpi(*st, HIWORD(wParam));
                const RECT* suggested = reinterpret_cast<const RECT*>(lParam);
                if (suggested) {
                    const int w = suggested->right - suggested->left;
                    const int h = PreferredHeight(*st, w);
                    SetWindowPos(hwnd, nullptr, suggested->left, suggested->top,
                                 std::max(w, 200), h, SWP_NOZORDER | SWP_NOACTIVATE);
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
            }
            return 0;
        }
        case WM_CLOSE:
            if (g_app) g_app->PopupDismiss();
            return 0;
        default:
            break;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

} // namespace

bool PopupRegisterClass(HINSTANCE instance) {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = PopupWndProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kPopupClass;
    wc.hbrBackground = nullptr;
    if (RegisterClassExW(&wc)) return true;
    return GetLastError() == ERROR_CLASS_ALREADY_EXISTS;
}

void PopupShowFor(const Reminder& reminder, int64_t due) {
    if (!g_app) return;
    if (!g_app->popup) {
        HWND created = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
                                       kPopupClass, L"", WS_POPUP, 0, 0, 10, 10,
                                       nullptr, nullptr, g_app->hInst, nullptr);
        if (!created) return;
        g_app->popup = created;
        ui::ApplyRoundedWindowChrome(created);
    }
    HWND hwnd = g_app->popup;
    PopupState* st = StateOf(hwnd);
    if (!st) return;

    st->id = reminder.id;
    st->title = reminder.title;
    st->note = reminder.note;
    st->due = due;
    st->repeat = reminder.repeat;
    st->leadMinutes = reminder.leadMinutes;
    st->hover = 0;

    const int dpi = (g_app->widget && IsWindowVisible(g_app->widget))
        ? static_cast<int>(GetDpiForWindow(g_app->widget))
        : static_cast<int>(GetDpiForSystem());
    ApplyDpi(*st, dpi > 0 ? dpi : 96);

    const int width = std::max(MulDiv(384, st->dpi, 96), 240);
    const int height = PreferredHeight(*st, width);

    HMONITOR monitor = nullptr;
    if (g_app->widget && IsWindowVisible(g_app->widget)) {
        monitor = MonitorFromWindow(g_app->widget, MONITOR_DEFAULTTONEAREST);
    } else {
        const POINT origin{0, 0};
        monitor = MonitorFromPoint(origin, MONITOR_DEFAULTTOPRIMARY);
    }
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    RECT work{};
    if (monitor && GetMonitorInfoW(monitor, &mi)) work = mi.rcWork;
    else SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);

    const int margin = ui::Dp(st->dpi, 22);
    int x = work.right - width - margin;
    int y = work.bottom - height - margin;
    x = std::max<int>(work.left + margin, std::min<int>(x, work.right - width - margin));
    y = std::max<int>(work.top + margin, std::min<int>(y, work.bottom - height - margin));

    SetWindowPos(hwnd, HWND_TOPMOST, x, y, width, height, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    ShowWindow(hwnd, SW_SHOWNOACTIVATE);
    InvalidateRect(hwnd, nullptr, FALSE);
}

void PopupHide() {
    if (g_app && g_app->popup && IsWindow(g_app->popup)) {
        ShowWindow(g_app->popup, SW_HIDE);
    }
}

void PopupDestroy() {
    if (g_app && g_app->popup && IsWindow(g_app->popup)) {
        DestroyWindow(g_app->popup);
    }
}

void PopupRefreshFont() {
    if (!g_app || !g_app->popup || !IsWindowVisible(g_app->popup)) return;
    const Reminder* r = g_app->activePopupValid ? g_app->Find(g_app->activePopup.id) : nullptr;
    if (r) PopupShowFor(*r, g_app->activePopup.due);
}
