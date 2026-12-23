#include "ui.h"
#include "ui_common.h"

#include <gdiplus.h>
#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>

namespace {

using namespace Gdiplus;

constexpr int kAutoRows = 4;
constexpr int kRowStep = 76; // 68 高的卡片和 8 间距
constexpr int kFixedHeight = 126 + 54 - 8; // 表头和页脚，最后一行无间距

enum WidgetHit : int {
    WH_NONE = 0,
    WH_PIN = 1,
    WH_NEW = 2,
    WH_MANAGE = 3,
    WH_EMPTY_NEW = 4,
    WH_APPEARANCE = 5,
    WH_ITEM_BASE = 100
};

struct WidgetState {
    int regionW = 0, regionH = 0;
    float regionRadius = -1;
    int hover = 0;
    int pressed = 0;
    bool tracking = false;
    bool dragPending = false;
    bool dragging = false;
    POINT dragStartScreen{};
    RECT dragStartWindow{};
    unsigned resizeEdges = 0;
    int resizeDpi = 96;
    RECT resizeWork{};
};

enum ResizeEdge : unsigned { RE_LEFT = 1, RE_RIGHT = 2, RE_TOP = 4, RE_BOTTOM = 8 };

struct WidgetLayout {
    int dpi = 96;
    float S = 1.0f;
    float width = 0;
    float height = 0;
    int visibleCount = 0;
    bool empty = true;

    RectF mark;
    RectF appearanceBtn;
    RectF pinBtn;
    RectF newBtn;
    RectF sectionLabel;
    RectF sectionRight;
    RectF emptyCard;
    RectF emptyBtn;
    RectF footerLine;
    RectF manageBtn;
    RectF Item(int index) const {
        return RectF(18 * S, (126 + index * kRowStep) * S, width - 36 * S, 68 * S);
    }
};

WidgetState* StateOf(HWND hwnd) {
    return reinterpret_cast<WidgetState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
}

WidgetLayout BuildLayout(int dpi, int clientW, int clientH) {
    WidgetLayout lo;
    lo.dpi = dpi;
    lo.S = static_cast<float>(dpi) / 96.0f;
    const float S = lo.S;
    lo.width = static_cast<float>(clientW);
    lo.height = static_cast<float>(clientH);
    const int active = g_app ? g_app->ActiveCount() : 0;
    const int capacity = (MulDiv(clientH, 96, dpi) - kFixedHeight) / kRowStep;
    lo.visibleCount = std::min(active, std::max(1, capacity));
    lo.empty = (lo.visibleCount == 0);

    const float pad = 18.0f * S;
    const float top = 16.0f * S;

    lo.mark = RectF(pad, top + 1.0f * S, 28.0f * S, 28.0f * S);
    const bool compactHeader = lo.width < 364 * S;
    const float newW = (compactHeader ? 68 : 78) * S;
    lo.newBtn = RectF(lo.width - pad - newW, top - 1.0f * S, newW, 30.0f * S);
    lo.pinBtn = RectF(lo.newBtn.X - 8.0f * S - 50.0f * S, top - 1.0f * S, 50.0f * S, 30.0f * S);
    const float appearanceW = (compactHeader ? 40 : 64) * S;
    lo.appearanceBtn = RectF(lo.pinBtn.X - 6 * S - appearanceW, lo.pinBtn.Y, appearanceW, lo.pinBtn.Height);

    lo.sectionLabel = RectF(pad, 101.0f * S, 200.0f * S, 20.0f * S);
    lo.sectionRight = RectF(lo.width - pad - 170.0f * S, 101.0f * S, 170.0f * S, 20.0f * S);
    if (lo.empty) {
        lo.emptyCard = RectF(pad, 126 * S, lo.width - pad * 2, lo.height - 144 * S);
        const float center = lo.emptyCard.Y + lo.emptyCard.Height / 2;
        const bool compact = lo.emptyCard.Height < 160 * S;
        lo.emptyBtn = RectF(lo.width * 0.5f - 74 * S, center + (compact ? 9 : 32) * S, 148 * S, 34 * S);
    } else {
        const float footerLineY = lo.height - 44 * S;
        lo.footerLine = RectF(pad, footerLineY, lo.width - pad * 2.0f, 1.0f);
        lo.manageBtn = RectF(pad - 6.0f * S, footerLineY + 3.0f * S, 104.0f * S, 27.0f * S);
    }
    return lo;
}

int HitWidget(const WidgetLayout& lo, POINT pt) {
    if (ui::HitF(lo.appearanceBtn, pt)) return WH_APPEARANCE;
    if (ui::HitF(lo.pinBtn, pt)) return WH_PIN;
    if (ui::HitF(lo.newBtn, pt)) return WH_NEW;
    if (lo.empty) {
        if (ui::HitF(lo.emptyBtn, pt)) return WH_EMPTY_NEW;
        return WH_NONE;
    }
    for (int i = 0; i < lo.visibleCount; ++i) {
        if (ui::HitF(lo.Item(i), pt)) return WH_ITEM_BASE + i;
    }
    if (ui::HitF(lo.manageBtn, pt)) return WH_MANAGE;
    return WH_NONE;
}

void GetMonitorWorkForRect(const RECT& rc, MONITORINFO& mi) {
    mi = {};
    mi.cbSize = sizeof(mi);
    HMONITOR mon = MonitorFromRect(&rc, MONITOR_DEFAULTTONEAREST);
    if (!mon || !GetMonitorInfoW(mon, &mi)) {
        mi.rcWork = RECT{0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
    }
}

void ClampRectToWorkArea(RECT& rc) {
    MONITORINFO mi{};
    GetMonitorWorkForRect(rc, mi);
    const int w = rc.right - rc.left;
    const int h = rc.bottom - rc.top;
    const RECT& work = mi.rcWork;
    const int maxX = std::max<int>(work.left, work.right - w);
    const int maxY = std::max<int>(work.top, work.bottom - h);
    rc.left = std::clamp<int>(rc.left, work.left, maxX);
    rc.top = std::clamp<int>(rc.top, work.top, maxY);
    rc.right = rc.left + w;
    rc.bottom = rc.top + h;
}

// Keep the frameless rounded window while offering standard edge/corner cursors.
unsigned ResizeHit(HWND hwnd, POINT pt) {
    RECT r{};
    GetClientRect(hwnd, &r);
    const int dpi = GetDpiForWindow(hwnd);
    const int edge = std::max(6, ui::Dp(dpi, 8));
    const int radius = g_app ? g_app->data.settings.appearance.radius : 18;
    const int radiusPx = ui::Dp(dpi, radius);
    const int corner = std::max(ui::Dp(dpi, 24), ui::Dp(dpi, radius + 8));
    // With a large radius the visible diagonal corner is away from the
    // rectangular border. Detect its curved rim as well.
    if (radiusPx > edge) {
        const bool nearLeft = pt.x < radiusPx, nearRight = pt.x >= r.right - radiusPx;
        const bool nearTop = pt.y < radiusPx, nearBottom = pt.y >= r.bottom - radiusPx;
        if ((nearLeft || nearRight) && (nearTop || nearBottom)) {
            const int cx = nearLeft ? radiusPx : r.right - radiusPx;
            const int cy = nearTop ? radiusPx : r.bottom - radiusPx;
            const double distance = std::hypot(static_cast<double>(pt.x - cx), static_cast<double>(pt.y - cy));
            if (distance >= radiusPx - edge && distance <= radiusPx + 2)
                return (nearLeft ? RE_LEFT : RE_RIGHT) | (nearTop ? RE_TOP : RE_BOTTOM);
        }
    }
    const bool left = pt.x < edge, right = pt.x >= r.right - edge;
    const bool top = pt.y < edge, bottom = pt.y >= r.bottom - edge;
    unsigned result = 0;
    if (left || right) {
        result |= left ? RE_LEFT : RE_RIGHT;
        if (pt.y < corner) result |= RE_TOP;
        else if (pt.y >= r.bottom - corner) result |= RE_BOTTOM;
    }
    if (top || bottom) {
        result |= top ? RE_TOP : RE_BOTTOM;
        if (pt.x < corner) result |= RE_LEFT;
        else if (pt.x >= r.right - corner) result |= RE_RIGHT;
    }
    return result;
}

void SetResizeCursor(unsigned edges) {
    const bool horizontal = (edges & (RE_LEFT | RE_RIGHT)) != 0;
    const bool vertical = (edges & (RE_TOP | RE_BOTTOM)) != 0;
    LPCWSTR cursor = horizontal && vertical
        ? (((edges & RE_LEFT) && (edges & RE_TOP)) || ((edges & RE_RIGHT) && (edges & RE_BOTTOM))
            ? IDC_SIZENWSE : IDC_SIZENESW)
        : horizontal ? IDC_SIZEWE : IDC_SIZENS;
    SetCursor(LoadCursorW(nullptr, cursor));
}

void ApplyWidgetRegion(HWND hwnd, WidgetState& st, int width, int height, int dpi) {
    const float radius = ui::Dpf(dpi, static_cast<float>(g_app->data.settings.appearance.radius));
    if (st.regionW != width || st.regionH != height || st.regionRadius != radius) {
        ui::RoundedRegionSet(hwnd, width, height, radius);
        st.regionW = width;
        st.regionH = height;
        st.regionRadius = radius;
    }
}

void ResizeWidget(HWND hwnd, WidgetState& st, POINT screen) {
    const int dx = screen.x - st.dragStartScreen.x;
    const int dy = screen.y - st.dragStartScreen.y;
    RECT r = st.dragStartWindow;
    const RECT& work = st.resizeWork;
    const int dpi = st.resizeDpi;
    // Keep the opposite edge anchored; constrain both axes to supported sizes and the work area.
    auto extent = [&](int requested, int available, int minDip, int maxDip) {
        const int high = std::max(1, std::min(available, ui::Dp(dpi, maxDip)));
        return std::clamp(requested, std::min(high, ui::Dp(dpi, minDip)), high);
    };
    const int w = r.right - r.left, h = r.bottom - r.top;
    if (st.resizeEdges & RE_LEFT)
        r.left = r.right - extent(w - dx, r.right - work.left, WidgetAppearance::minWidth, WidgetAppearance::maxWidth);
    else if (st.resizeEdges & RE_RIGHT)
        r.right = r.left + extent(w + dx, work.right - r.left, WidgetAppearance::minWidth, WidgetAppearance::maxWidth);
    if (st.resizeEdges & RE_TOP)
        r.top = r.bottom - extent(h - dy, r.bottom - work.top, WidgetAppearance::minHeight, WidgetAppearance::maxHeight);
    else if (st.resizeEdges & RE_BOTTOM)
        r.bottom = r.top + extent(h + dy, work.bottom - r.top, WidgetAppearance::minHeight, WidgetAppearance::maxHeight);
    RECT current{};
    GetWindowRect(hwnd, &current);
    if (EqualRect(&r, &current)) return;
    SetWindowPos(hwnd, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOZORDER | SWP_NOACTIVATE);
    ApplyWidgetRegion(hwnd, st, r.right - r.left, r.bottom - r.top, dpi);
    InvalidateRect(hwnd, nullptr, FALSE);
}

void FinishResize(HWND hwnd, WidgetState& st, bool cancel = false) {
    if (!st.resizeEdges || !g_app) return;
    st.resizeEdges = 0;
    if (GetCapture() == hwnd) ReleaseCapture();
    const RECT initial = st.dragStartWindow;
    if (cancel) {
        SetWindowPos(hwnd, nullptr, initial.left, initial.top, initial.right - initial.left, initial.bottom - initial.top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        ApplyWidgetRegion(hwnd, st, initial.right - initial.left, initial.bottom - initial.top, st.resizeDpi);
        WidgetRefresh(false);
        return;
    }
    RECT r{};
    GetWindowRect(hwnd, &r);
    if (EqualRect(&r, &initial)) { WidgetRefresh(false); return; }
    auto& s = g_app->data.settings;
    const Settings before = s;
    const int w = r.right - r.left, h = r.bottom - r.top;
    if (w != initial.right - initial.left)
        s.appearance.width = std::clamp(MulDiv(w, 96, st.resizeDpi), WidgetAppearance::minWidth, WidgetAppearance::maxWidth);
    // A vertical resize is an explicit fixed-height choice; horizontal-only drag keeps automatic height.
    if (h != initial.bottom - initial.top)
        s.appearance.height = std::clamp(MulDiv(h, 96, st.resizeDpi), WidgetAppearance::minHeight, WidgetAppearance::maxHeight);
    s.widgetX = r.left;
    s.widgetY = r.top;
    s.widgetPosSet = true;
    if (!g_app->SaveState()) s = before;
    WidgetRefresh(false);
    AppearanceSyncWidgetSize();
}

SIZE WidgetSizeDip(const WidgetAppearance& a, const RECT& work, int dpi) {
    const int height = a.height ? a.height : WidgetAutoHeight(g_app->ActiveCount());
    return {std::min<LONG>(a.width, (work.right - work.left) * 96 / dpi),
            std::min<LONG>(height, (work.bottom - work.top) * 96 / dpi)};
}

void DrawWidget(Graphics& g, const WidgetLayout& lo, const WidgetAppearance& a, int hover) {
    const float S = lo.S;
    const float W = lo.width;
    const float H = lo.height;
    const float pad = 18.0f * S;
    const int64_t now = g_app->Now();

    const COLORREF bg = RGB(a.red, a.green, a.blue);
    // 任意 RGB 背景下，标题和次要文字分别选用有足够对比度的前景色。
    const auto linear = [](int channel) {
        const double v = channel / 255.0;
        return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
    };
    const double luminance = 0.2126 * linear(a.red) + 0.7152 * linear(a.green) + 0.0722 * linear(a.blue);
    const bool dark = luminance < 0.18;
    const COLORREF ink = dark ? RGB(255, 255, 255) : luminance < 0.30 ? RGB(0, 0, 0) : ui::kInk;
    const COLORREF soft = luminance < 0.10 ? RGB(230, 233, 236) : luminance < 0.55 ? ink : ui::kInkSoft;
    const COLORREF muted = luminance >= 0.80 ? ui::kMuted : soft;
    const COLORREF line = luminance >= 0.80 ? ui::kBorder : soft;
    const BYTE lineAlpha = luminance >= 0.80 ? 255 : 65;
    const COLORREF overdueInk = luminance < 0.08 ? RGB(255, 171, 155) : luminance < 0.60 ? ink : ui::kDanger;

    const RectF bounds(0, 0, W, H);
    ui::FillRect(g, bg, bounds);
    const COLORREF frame = luminance >= 0.80 ? ui::kWindowBorder : soft;
    const BYTE frameAlpha = luminance >= 0.80 ? 255 : 145;
    ui::StrokeInsetRoundRect(g, frame, bounds, a.radius * S, std::max(1.0f, std::round(S)), frameAlpha);

    // ---------------- Header ----------------
    ui::DrawAppMark(g, lo.mark);
    const float brandX = lo.mark.X + 37 * S;
    ui::DrawTextAt(g, kAppName, brandX, lo.mark.Y - S, lo.appearanceBtn.X - brandX, 30 * S,
                   (lo.appearanceBtn.Width < 50 * S ? 12.5f : 14.5f) * S, ui::TSBold, ink, StringAlignmentNear, false, 255, ui::kUiFont);

    {
        RectF r = lo.appearanceBtn;
        const bool hovered = hover == WH_APPEARANCE;
        const COLORREF color = hovered ? ui::kAccentDark : soft;
        if (hovered) ui::FillRoundRect(g, ui::kSurfaceAlt, r, 15 * S);
        if (r.Width > 50 * S) {
            const auto group = ui::CenterIconLabel(g, r, i18n::Tr(L"外观", L"Style"), 11.5f * S, ui::TSBold, 14 * S, 14 * S, 5 * S);
            ui::DrawSlidersIcon(g, group.icon.X, group.icon.Y, S, color);
            r = group.text;
        }
        ui::DrawText(g, i18n::Tr(L"外观", L"Style"), r, 11.5f * S, ui::TSBold, color, StringAlignmentCenter);
    }
    // 置顶开关
    {
        const bool on = g_app->data.settings.widgetTopmost;
        const bool hovered = hover == WH_PIN;
        const RectF r = lo.pinBtn;
        if (on) {
            ui::FillRoundRect(g, hovered ? ui::kAccentSoftHover : ui::kAccentSoft, r, 15.0f * S);
        } else if (hovered) {
            ui::FillRoundRect(g, ui::kSurfaceAlt, r, 15.0f * S);
        } else {
            ui::StrokeInsetRoundRect(g, line, r, 15.0f * S, 1.0f, lineAlpha);
        }
        ui::DrawText(g, i18n::Tr(L"置顶", L"Pin"), r, 11.5f * S, ui::TSBold, on ? ui::kAccentDark : hovered ? ui::kInkSoft : soft, StringAlignmentCenter);
    }
    // 新建按钮
    {
        const bool hovered = hover == WH_NEW;
        const RectF r = lo.newBtn;
        ui::FillRoundRect(g, hovered ? RGB(190, 78, 43) : ui::kAccent, r, 15.0f * S);
        const auto group = ui::CenterIconLabel(g, r, i18n::Tr(L"新建", L"New"), 12.5f * S, ui::TSBold, 13 * S, 13 * S, 5 * S);
        ui::DrawPlusIcon(g, group.icon, ui::kSurface, std::max(1.6f, 1.8f * S));
        ui::DrawText(g, i18n::Tr(L"新建", L"New"), group.text, 12.5f * S, ui::TSBold, ui::kSurface, StringAlignmentCenter);
    }

    // 当前时间与日期
    ui::DrawTextAt(g, model::FormatClock(now), pad - 1.0f * S, 51.0f * S, 104.0f * S, 39.0f * S,
                   29.0f * S, ui::TSBold, ink);
    {
        model::LocalDateTime d{};
        model::LocalFromEpoch(now, d);
        const std::wstring dateText = std::to_wstring(d.month) + L"月" + std::to_wstring(d.day) +
                                      L"日 · " + model::WeekdayLabel(d.weekday);
        // 将“周六”显示成更自然的“星期六”。
        std::wstring pretty = dateText;
        const size_t pos = pretty.find(L"周");
        if (i18n::English()) {
            pretty = model::MonthLabel(d.month) + L" " + std::to_wstring(d.day) + L" · " + model::WeekdayLabel(d.weekday);
        } else if (pos != std::wstring::npos) {
            const std::wstring wd = model::WeekdayLabel(d.weekday);
            pretty = std::to_wstring(d.month) + L"月" + std::to_wstring(d.day) + L"日 · 星期" + wd.substr(1);
        }
        ui::DrawTextAt(g, pretty, pad + 100.0f * S, 54.0f * S, 200.0f * S, 34.0f * S,
                       13.0f * S, ui::TSRegular, muted);
    }

    const auto active = g_app->ActiveSorted();
    int overdueCount = 0;
    size_t undatedCount = 0;
    for (const Reminder* r : active) {
        if (r->undated) ++undatedCount;
        else if (r->due <= now) ++overdueCount;
    }

    // ---------------- Section header ----------------
    const bool onlyUndated = undatedCount > 0 && undatedCount == active.size();
    const wchar_t* section = onlyUndated ? i18n::Tr(L"待办事项", L"To-do") : (undatedCount > 0 ? i18n::Tr(L"提醒与待办", L"Reminders & to-do") : i18n::Tr(L"接下来的提醒", L"Upcoming"));
    ui::DrawTextAt(g, section, lo.sectionLabel.X, lo.sectionLabel.Y, lo.sectionLabel.Width, lo.sectionLabel.Height,
                   12.5f * S, ui::TSBold, soft);
    if (!lo.empty) {
        const std::wstring right = overdueCount > 0
            ? std::to_wstring(overdueCount) + i18n::Tr(L" 条已逾期", L" overdue")
            : std::to_wstring(active.size()) + (onlyUndated ? i18n::Tr(L" 条待办", active.size() == 1 ? L" to-do" : L" to-dos") : (undatedCount > 0 ? i18n::Tr(L" 条待处理", L" pending") : i18n::Tr(L" 条待提醒", active.size() == 1 ? L" reminder" : L" reminders")));
        ui::DrawTextAt(g, right, lo.sectionRight.X, lo.sectionRight.Y, lo.sectionRight.Width, lo.sectionRight.Height,
                       11.5f * S, ui::TSRegular, overdueCount > 0 ? overdueInk : muted, StringAlignmentFar);
    }

    // ---------------- Empty state ----------------
    if (lo.empty) {
        ui::FillRoundRect(g, ui::kSurface, lo.emptyCard, 16.0f * S);
        ui::StrokeInsetRoundRect(g, ui::kBorder, lo.emptyCard, 16.0f * S);

        const float buttonY = lo.emptyBtn.Y;
        if (lo.emptyCard.Height >= 160 * S) {
            const float cx = W * 0.5f - 20 * S;
            const float cy = buttonY - 98 * S;
            ui::FillRoundRect(g, ui::kAccentSoft, RectF(cx, cy, 40 * S, 40 * S), 20 * S);
            ui::DrawClockIcon(g, RectF(cx + 10 * S, cy + 10 * S, 20 * S, 20 * S), ui::kAccentDark, std::max(1.6f, 1.8f * S));
        }
        ui::DrawTextAt(g, i18n::Tr(L"还没有提醒", L"No reminders"), lo.emptyCard.X, buttonY - 50 * S, lo.emptyCard.Width, 22 * S,
                       15 * S, ui::TSBold, ui::kInk, StringAlignmentCenter);
        ui::DrawTextAt(g, i18n::Tr(L"记下一件要紧事，到点我来叫你。", L"Add a reminder to stay on track."), lo.emptyCard.X, buttonY - 27 * S, lo.emptyCard.Width, 19 * S,
                       12 * S, ui::TSRegular, ui::kMuted, StringAlignmentCenter);

        const bool hovered = hover == WH_EMPTY_NEW;
        ui::FillRoundRect(g, hovered ? RGB(190, 78, 43) : ui::kAccent, lo.emptyBtn, 17.0f * S);
        ui::DrawText(g, i18n::Tr(L"新建第一条提醒", L"Add a reminder"), lo.emptyBtn, 12.5f * S, ui::TSBold, ui::kSurface, StringAlignmentCenter);
        return;
    }

    // ---------------- Reminder cards ----------------
    for (int i = 0; i < lo.visibleCount; ++i) {
        const Reminder* r = active[static_cast<size_t>(i)];
        const RectF card = lo.Item(i);
        const bool hovered = hover == WH_ITEM_BASE + i;
        const bool overdue = !r->undated && r->due <= now;

        ui::FillRoundRect(g, hovered ? ui::kSurfaceHover : ui::kSurface, card, 15.0f * S);
        ui::StrokeInsetRoundRect(g, hovered ? ui::kBorderStrong : ui::kBorder, card, 15.0f * S);

        // 左侧小圆点：逾期用红色，普通用强调色
        Gdiplus::SolidBrush dot(ui::C(overdue ? ui::kDanger : ui::kAccent));
        g.FillEllipse(&dot, card.X + 14.0f * S, card.Y + 19.0f * S, 6.0f * S, 6.0f * S);

        const float textX = card.X + 27.0f * S;
        const float rightW = r->undated ? 0.0f : std::min(128.0f * S, card.Width * 0.38f);
        const float textW = card.Width - 27.0f * S - rightW - 12.0f * S;

        ui::DrawText(g, r->title, RectF(textX, card.Y + 8.0f * S, textW, 25.0f * S),
                     15.0f * S, ui::TSBold, ui::kInk);

        const RectF dateRect(textX, card.Y + 36.0f * S, textW, 22.0f * S);
        if (r->undated) {
            ui::DrawText(g, i18n::Tr(L"未定日期", L"No date"), dateRect, 12.0f * S, ui::TSRegular, ui::kMuted);
            continue;
        }

        // 目标日期 / 时间 + 重复周期
        std::wstring dateStr = model::FormatDateText(r->due, now);
        const float datePx = 12.0f * S;
        SizeF dateSize = ui::MeasureText(g, dateStr, datePx, ui::TSBold);
        if (dateSize.Width > textW) {
            // 窄窗口优先省去星期，跨年提醒仍显示年份。
            model::LocalDateTime dueDate{}, today{};
            model::LocalFromEpoch(r->due, dueDate);
            model::LocalFromEpoch(now, today);
            if (dueDate.year != today.year) {
                model::LocalDateTime d{};
                model::LocalFromEpoch(r->due, d);
                dateStr = std::to_wstring(d.year) + L"/" + std::to_wstring(d.month) + L"/" +
                          std::to_wstring(d.day) + L" " + model::FormatClock(r->due);
            } else {
                dateStr = model::FormatShortDateTime(r->due);
            }
            dateSize = ui::MeasureText(g, dateStr, datePx, ui::TSBold);
        }
        ui::DrawText(g, dateStr, dateRect, datePx, ui::TSBold, overdue ? ui::kDanger : ui::kAccentDark);
        if (r->repeat != Repeat::None) {
            const std::wstring meta = L" · " + model::RepeatLabel(r->repeat);
            const float metaW = ui::MeasureText(g, meta, 11.5f * S, ui::TSRegular).Width;
            if (dateSize.Width + metaW < textW) {
                ui::DrawText(g, meta, RectF(textX + dateSize.Width + 1.0f * S, card.Y + 36.0f * S, textW - dateSize.Width - 2.0f * S, 22.0f * S),
                             11.5f * S, ui::TSRegular, ui::kMuted);
            }
        }

        // 右上：倒计时胶囊
        const std::wstring countdown = model::HumanCountdown(r->due, now);
        const float cdTextW = ui::MeasureText(g, countdown, 11.0f * S, ui::TSBold).Width;
        const float chipW = std::min(rightW, cdTextW + 18.0f * S);
        const RectF chip(card.X + card.Width - 12.0f * S - chipW, card.Y + 10.0f * S, chipW, 24.0f * S);
        ui::FillRoundRect(g, overdue ? ui::kDangerSoft : ui::kAccentSoft, chip, 12.0f * S);
        ui::DrawText(g, countdown, chip, 10.5f * S, ui::TSBold, overdue ? ui::kDanger : ui::kAccentDark, StringAlignmentCenter);

        // 右下：提前提醒量
        ui::DrawTextAt(g, model::LeadLabel(r->leadMinutes),
                       card.X + card.Width - 12.0f * S - rightW, card.Y + 39.0f * S, rightW, 19.0f * S,
                       10.5f * S, ui::TSRegular, ui::kMuted, StringAlignmentFar);
    }

    // ---------------- Footer ----------------
    ui::FillRect(g, line, lo.footerLine, lineAlpha);
    {
        const bool hovered = hover == WH_MANAGE;
        if (hovered) ui::FillRoundRect(g, ui::kSurfaceAlt, lo.manageBtn, 9.0f * S);
        const auto group = ui::CenterIconLabel(g, lo.manageBtn, i18n::Tr(L"管理全部", L"Manage"), 12 * S, ui::TSBold, 17 * S, 15 * S, 7 * S, true);
        ui::DrawText(g, i18n::Tr(L"管理全部", L"Manage"), group.text, 12 * S, ui::TSBold, hovered ? ui::kAccentDark : soft, StringAlignmentCenter);
        ui::DrawArrowRight(g, group.icon, hovered ? ui::kAccentDark : soft, std::max(1.4f, 1.6f * S));
    }
    {
        const std::wstring countText = active.size() > static_cast<size_t>(lo.visibleCount)
            ? i18n::Tr(L"共 ", L"") + std::to_wstring(active.size()) + i18n::Tr(L" 条 · 显示最近 ", L" total · Showing ") + std::to_wstring(lo.visibleCount) + i18n::Tr(L" 条", L"")
            : i18n::Tr(L"共 ", L"") + std::to_wstring(active.size()) + i18n::Tr(L" 条", L"");
        ui::DrawTextAt(g, countText, lo.manageBtn.GetRight(), lo.manageBtn.Y, W - pad - lo.manageBtn.GetRight(), lo.manageBtn.Height,
                       11.0f * S, ui::TSRegular, muted, StringAlignmentFar);
    }
}

void PaintWidget(HWND hwnd, HDC targetDc, WidgetState* st) {
    if (!st || !g_app) return;
    ui::PaintBuffered(hwnd, targetDc, [&](Graphics& g) {
        RECT client{};
        GetClientRect(hwnd, &client);
        const auto lo = BuildLayout(GetDpiForWindow(hwnd), client.right, client.bottom);
        DrawWidget(g, lo, g_app->data.settings.appearance, st->hover);
    });
}

void HandleWidgetClick(HWND hwnd, int hit) {
    if (!g_app) return;
    if (hit == WH_APPEARANCE) {
        g_app->HandleCommand(CMD_APPEARANCE);
    } else if (hit == WH_PIN) {
        g_app->ToggleWidgetTopmost();
    } else if (hit == WH_NEW || hit == WH_EMPTY_NEW) {
        g_app->OpenEditor(L"");
    } else if (hit == WH_MANAGE) {
        g_app->OpenManager();
    } else if (hit >= WH_ITEM_BASE) {
        const int index = hit - WH_ITEM_BASE;
        const auto active = g_app->ActiveSorted();
        if (index >= 0 && index < static_cast<int>(active.size())) {
            g_app->OpenEditor(active[static_cast<size_t>(index)]->id);
        }
    }
}

void SaveDraggedPosition(HWND hwnd) {
    if (!g_app) return;
    RECT rc{};
    GetWindowRect(hwnd, &rc);
    ClampRectToWorkArea(rc);
    SetWindowPos(hwnd, nullptr, rc.left, rc.top, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    g_app->data.settings.widgetX = rc.left;
    g_app->data.settings.widgetY = rc.top;
    g_app->data.settings.widgetPosSet = true;
    g_app->SaveState();
}

LRESULT CALLBACK WidgetWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    WidgetState* st = StateOf(hwnd);
    switch (msg) {
        case WM_CREATE: {
            auto* created = new WidgetState();
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(created));
            return 0;
        }
        case WM_NCDESTROY: {
            WidgetState* old = StateOf(hwnd);
            if (g_app && g_app->widget == hwnd) g_app->widget = nullptr;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
            delete old;
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC dc = BeginPaint(hwnd, &ps);
            PaintWidget(hwnd, dc, st);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_PRINTCLIENT: {
            PaintWidget(hwnd, reinterpret_cast<HDC>(wParam), st);
            return 0;
        }
        case WM_MOUSEMOVE: {
            if (!st) return 0;
            POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            if (st->resizeEdges) {
                ClientToScreen(hwnd, &pt);
                ResizeWidget(hwnd, *st, pt);
                return 0;
            }
            if (st->dragging || st->dragPending) {
                POINT cur{};
                GetCursorPos(&cur);
                const int dx = cur.x - st->dragStartScreen.x;
                const int dy = cur.y - st->dragStartScreen.y;
                if (!st->dragging && (std::abs(dx) > GetSystemMetrics(SM_CXDRAG) ||
                                      std::abs(dy) > GetSystemMetrics(SM_CYDRAG))) {
                    st->dragging = true;
                    st->hover = 0;
                }
                if (st->dragging) {
                    SetWindowPos(hwnd, nullptr, st->dragStartWindow.left + dx, st->dragStartWindow.top + dy,
                                 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
                    return 0;
                }
            }

            RECT client{};
            GetClientRect(hwnd, &client);
            const WidgetLayout lo = BuildLayout(static_cast<int>(GetDpiForWindow(hwnd)), client.right, client.bottom);
            const int hover = HitWidget(lo, pt);
            if (hover != st->hover) {
                st->hover = hover;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            if (!st->tracking) {
                TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd, 0};
                TrackMouseEvent(&tme);
                st->tracking = true;
            }
            return 0;
        }
        case WM_MOUSELEAVE:
            if (st) {
                st->tracking = false;
                if (st->hover != WH_NONE) {
                    st->hover = WH_NONE;
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
            }
            return 0;
        case WM_LBUTTONDOWN: {
            if (!st) return 0;
            POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            if (g_app && (st->resizeEdges = ResizeHit(hwnd, pt))) {
                st->pressed = st->hover = WH_NONE;
                st->dragPending = st->dragging = false;
                st->dragStartScreen = pt;
                ClientToScreen(hwnd, &st->dragStartScreen);
                GetWindowRect(hwnd, &st->dragStartWindow);
                MONITORINFO mi{};
                GetMonitorWorkForRect(st->dragStartWindow, mi);
                st->resizeWork = mi.rcWork;
                st->resizeDpi = GetDpiForWindow(hwnd);
                SetCapture(hwnd);
                SetResizeCursor(st->resizeEdges);
                return 0;
            }
            RECT client{};
            GetClientRect(hwnd, &client);
            const WidgetLayout lo = BuildLayout(static_cast<int>(GetDpiForWindow(hwnd)), client.right, client.bottom);
            const int hit = HitWidget(lo, pt);
            st->pressed = hit;
            st->dragPending = (hit == WH_NONE);
            st->dragging = false;
            if (st->dragPending) {
                GetCursorPos(&st->dragStartScreen);
                GetWindowRect(hwnd, &st->dragStartWindow);
            }
            SetCapture(hwnd);
            return 0;
        }
        case WM_LBUTTONUP: {
            if (!st) return 0;
            if (st->resizeEdges) {
                POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
                ClientToScreen(hwnd, &pt);
                ResizeWidget(hwnd, *st, pt);
                FinishResize(hwnd, *st);
                return 0;
            }
            if (st->dragging) {
                const bool wasDragging = true;
                st->dragging = false;
                st->dragPending = false;
                st->pressed = 0;
                if (GetCapture() == hwnd) ReleaseCapture();
                if (wasDragging) SaveDraggedPosition(hwnd);
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            RECT client{};
            GetClientRect(hwnd, &client);
            const WidgetLayout lo = BuildLayout(static_cast<int>(GetDpiForWindow(hwnd)), client.right, client.bottom);
            const int hit = HitWidget(lo, pt);
            const int pressed = st->pressed;
            st->pressed = 0;
            st->dragPending = false;
            if (GetCapture() == hwnd) ReleaseCapture();
            if (hit != WH_NONE && hit == pressed) {
                HandleWidgetClick(hwnd, hit);
            }
            return 0;
        }
        case WM_CAPTURECHANGED:
            if (st) {
                if (st->resizeEdges) { FinishResize(hwnd, *st); return 0; }
                const bool wasDragging = st->dragging;
                st->pressed = 0;
                st->dragPending = false;
                st->dragging = false;
                if (wasDragging) SaveDraggedPosition(hwnd);
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        case WM_CANCELMODE:
            if (st && st->resizeEdges) { FinishResize(hwnd, *st, true); return 0; }
            break;
        case WM_KEYDOWN:
            if (st && st->resizeEdges && wParam == VK_ESCAPE) { FinishResize(hwnd, *st, true); return 0; }
            break;
        case WM_RBUTTONUP: {
            if (!g_app) return 0;
            POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            ClientToScreen(hwnd, &pt);
            g_app->ShowAppMenu(hwnd, pt);
            return 0;
        }
        case WM_SETCURSOR:
            if (LOWORD(lParam) == HTCLIENT && st) {
                if (st->resizeEdges) { SetResizeCursor(st->resizeEdges); return TRUE; }
                if (st->dragging) {
                    SetCursor(LoadCursorW(nullptr, IDC_SIZEALL));
                    return TRUE;
                }
                if (st->dragPending) {
                    SetCursor(LoadCursorW(nullptr, IDC_ARROW));
                    return TRUE;
                }
                POINT pt{};
                GetCursorPos(&pt);
                ScreenToClient(hwnd, &pt);
                if (const unsigned edges = ResizeHit(hwnd, pt)) { SetResizeCursor(edges); return TRUE; }
                const bool hand = st->hover != WH_NONE;
                SetCursor(LoadCursorW(nullptr, hand ? IDC_HAND : IDC_ARROW));
                return TRUE;
            }
            break;
        case WM_DISPLAYCHANGE:
        case WM_SETTINGCHANGE:
            if (g_app && g_app->initialized) WidgetRefresh();
            break;
        case WM_DPICHANGED: {
            if (st && st->resizeEdges) FinishResize(hwnd, *st, true);
            const RECT* suggested = reinterpret_cast<const RECT*>(lParam);
            if (suggested) {
                SetWindowPos(hwnd, nullptr, suggested->left, suggested->top,
                             suggested->right - suggested->left, suggested->bottom - suggested->top,
                             SWP_NOZORDER | SWP_NOACTIVATE);
            }
            if (suggested && g_app && g_app->widget == hwnd) {
                g_app->data.settings.widgetX = suggested->left;
                g_app->data.settings.widgetY = suggested->top;
                g_app->data.settings.widgetPosSet = true;
            }
            if (st) {
                st->hover = WH_NONE;
                st->pressed = 0;
                st->dragPending = false;
                st->dragging = false;
            }
            InvalidateRect(hwnd, nullptr, FALSE);
            if (g_app && g_app->widget == hwnd) {
                WidgetRefresh(false);
                g_app->SaveState();
            }
            return 0;
        }
        default:
            break;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

} // namespace

int WidgetAutoHeight(int activeCount) {
    return activeCount <= 0 ? 308 : kFixedHeight + std::min(activeCount, kAutoRows) * kRowStep;
}

SIZE DrawWidgetPreview(Graphics& g, const RectF& area, const WidgetAppearance& a) {
    RECT widget{};
    GetWindowRect(g_app->widget, &widget);
    MONITORINFO mi{};
    GetMonitorWorkForRect(widget, mi);
    const SIZE size = WidgetSizeDip(a, mi.rcWork, std::max<int>(96, GetDpiForWindow(g_app->widget)));
    const float scale = std::min({0.75f, area.Width / size.cx, area.Height / size.cy});
    const float x = area.X + (area.Width - size.cx * scale) / 2;
    const float y = area.Y + (area.Height - size.cy * scale) / 2;
    const GraphicsState saved = g.Save();
    g.TranslateTransform(x, y);
    g.ScaleTransform(scale, scale);
    const RectF bounds(0, 0, static_cast<float>(size.cx), static_cast<float>(size.cy));
    const float radius = static_cast<float>(a.radius);
    for (int i = 1; i <= 6; ++i) {
        RectF shadow = bounds;
        shadow.Offset(0, 4);
        shadow.Inflate(static_cast<float>(i), static_cast<float>(i));
        ui::FillRoundRect(g, ui::kShadow, shadow, radius + i, 6);
    }
    GraphicsPath clip;
    ui::AddRoundRect(clip, bounds, radius);
    g.SetClip(&clip);
    {
        ui::ScopedUiFont preview(a.fontFamily);
        DrawWidget(g, BuildLayout(96, size.cx, size.cy), a, WH_NONE);
    }
    g.Restore(saved);
    return size;
}

bool WidgetRegisterClass(HINSTANCE instance) {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WidgetWndProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kWidgetClass;
    wc.hbrBackground = nullptr;
    if (RegisterClassExW(&wc)) return true;
    return GetLastError() == ERROR_CLASS_ALREADY_EXISTS;
}

HWND WidgetCreate() {
    if (!g_app) return nullptr;
    const auto& s = g_app->data.settings;
    // 初次刷新时使用挂件所在显示器的 DPI。
    return CreateWindowExW(WS_EX_TOOLWINDOW, kWidgetClass, L"", WS_POPUP,
                           s.widgetPosSet ? s.widgetX : 10, s.widgetPosSet ? s.widgetY : 10,
                           1, 1, nullptr, nullptr, g_app->hInst, nullptr);
}

void WidgetRefresh(bool savePosition) {
    if (!g_app || !g_app->widget || !IsWindow(g_app->widget)) return;
    HWND hwnd = g_app->widget;
    WidgetState* st = StateOf(hwnd);
    if (!st || st->dragging || st->resizeEdges) return;
    auto& settings = g_app->data.settings;
    const auto& a = settings.appearance;
    const int dpi = std::max(96, static_cast<int>(GetDpiForWindow(hwnd)));

    // 工作区过小时只限制实际尺寸，保留偏好值，换回大屏幕后自动恢复。
    const POINT pos{settings.widgetX, settings.widgetY};
    HMONITOR monitor = settings.widgetPosSet ? MonitorFromPoint(pos, MONITOR_DEFAULTTONULL) : nullptr;
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    const bool placed = monitor && GetMonitorInfoW(monitor, &mi);
    if (!placed) SystemParametersInfoW(SPI_GETWORKAREA, 0, &mi.rcWork, 0);
    const RECT& work = mi.rcWork;
    const SIZE size = WidgetSizeDip(a, work, dpi);
    const int width = ui::Dp(dpi, size.cx);
    const int height = ui::Dp(dpi, size.cy);
    if (width <= 0 || height <= 0) return;

    RECT old{};
    GetWindowRect(hwnd, &old);
    const int margin = ui::Dp(dpi, 24);
    int x = placed ? pos.x : work.right - width - margin;
    int y = placed ? pos.y : work.bottom - height - margin;
    if (placed && st->regionW && old.left == x && old.top == y) {
        // 调整大小时保留离挂件最近的水平和垂直边距。
        if (work.right - old.right <= old.left - work.left) x = old.right - width;
        if (work.bottom - old.bottom <= old.top - work.top) y = old.bottom - height;
    }
    x = std::clamp<int>(x, work.left, work.right - width);
    y = std::clamp<int>(y, work.top, work.bottom - height);
    if (old.left != x || old.top != y || old.right - old.left != width || old.bottom - old.top != height) {
        SetWindowPos(hwnd, nullptr, x, y, width, height, SWP_NOZORDER | SWP_NOACTIVATE);
    }
    ApplyWidgetRegion(hwnd, *st, width, height, dpi);
    if (!settings.widgetPosSet || settings.widgetX != x || settings.widgetY != y) {
        settings.widgetX = x;
        settings.widgetY = y;
        settings.widgetPosSet = true;
        if (savePosition) g_app->SaveState();
    }

    const bool visible = settings.widgetVisible;
    const bool wasVisible = IsWindowVisible(hwnd) != FALSE;
    if (visible && !wasVisible) {
        ShowWindow(hwnd, SW_SHOWNOACTIVATE);
        g_app->SyncWidgetZOrder();
    } else if (!visible && wasVisible) {
        ShowWindow(hwnd, SW_HIDE);
    }
    if (visible) InvalidateRect(hwnd, nullptr, FALSE);
}

void WidgetSavePositionFromRect(const RECT& rc) {
    if (!g_app) return;
    g_app->data.settings.widgetX = rc.left;
    g_app->data.settings.widgetY = rc.top;
    g_app->data.settings.widgetPosSet = true;
    g_app->SaveState();
}

void WidgetDestroy() {
    if (g_app && g_app->widget && IsWindow(g_app->widget)) {
        DestroyWindow(g_app->widget);
    }
}
