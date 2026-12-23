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

constexpr int kWidgetWidthDip = 400;
constexpr int kMaxVisibleItems = 4;

enum WidgetHit : int {
    WH_NONE = 0,
    WH_PIN = 1,
    WH_NEW = 2,
    WH_MANAGE = 3,
    WH_EMPTY_NEW = 4,
    WH_ITEM_BASE = 100
};

struct WidgetState {
    int hover = 0;
    int pressed = 0;
    bool tracking = false;
    bool dragPending = false;
    bool dragging = false;
    POINT dragStartScreen{};
    RECT dragStartWindow{};
};

struct WidgetLayout {
    int dpi = 96;
    float S = 1.0f;
    float width = 0;
    float height = 0;
    int visibleCount = 0;
    bool empty = true;

    RectF mark;
    RectF pinBtn;
    RectF newBtn;
    RectF sectionLabel;
    RectF sectionRight;
    RectF listTop;
    RectF emptyCard;
    RectF emptyBtn;
    RectF items[kMaxVisibleItems];
    RectF footerLine;
    RectF manageBtn;
    float listTopY = 0;
};

WidgetState* StateOf(HWND hwnd) {
    return reinterpret_cast<WidgetState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
}

int PreferredHeightDip(int activeCount, int* visibleCountOut = nullptr) {
    const int visible = std::min(std::max(activeCount, 0), kMaxVisibleItems);
    if (visibleCountOut) *visibleCountOut = visible;
    if (visible == 0) return 308;
    const float listTop = 126.0f;
    const float bottom = listTop + visible * 68.0f + (visible - 1) * 8.0f;
    return static_cast<int>(std::ceil(bottom + 54.0f));
}

WidgetLayout BuildLayout(int dpi, int clientW, int clientH) {
    WidgetLayout lo;
    lo.dpi = dpi;
    lo.S = static_cast<float>(dpi) / 96.0f;
    const float S = lo.S;
    lo.width = static_cast<float>(clientW);
    lo.height = static_cast<float>(clientH);
    const int active = g_app ? static_cast<int>(g_app->ActiveSorted().size()) : 0;
    lo.visibleCount = std::min(active, kMaxVisibleItems);
    lo.empty = (lo.visibleCount == 0);

    const float pad = 18.0f * S;
    const float top = 16.0f * S;

    lo.mark = RectF(pad, top + 1.0f * S, 28.0f * S, 28.0f * S);
    lo.newBtn = RectF(lo.width - pad - 78.0f * S, top - 1.0f * S, 78.0f * S, 30.0f * S);
    lo.pinBtn = RectF(lo.newBtn.X - 8.0f * S - 50.0f * S, top - 1.0f * S, 50.0f * S, 30.0f * S);

    lo.sectionLabel = RectF(pad, 101.0f * S, 200.0f * S, 20.0f * S);
    lo.sectionRight = RectF(lo.width - pad - 170.0f * S, 101.0f * S, 170.0f * S, 20.0f * S);
    lo.listTopY = 126.0f * S;
    lo.listTop = RectF(pad, lo.listTopY, lo.width - pad * 2.0f, 0.0f);

    if (lo.empty) {
        lo.emptyCard = RectF(pad, lo.listTopY, lo.width - pad * 2.0f, 164.0f * S);
        lo.emptyBtn = RectF(lo.width * 0.5f - 74.0f * S, lo.emptyCard.Y + 114.0f * S, 148.0f * S, 34.0f * S);
    } else {
        const float itemH = 68.0f * S;
        const float gap = 8.0f * S;
        for (int i = 0; i < lo.visibleCount; ++i) {
            lo.items[i] = RectF(pad, lo.listTopY + i * (itemH + gap), lo.width - pad * 2.0f, itemH);
        }
        const float bottom = lo.listTopY + lo.visibleCount * itemH + (lo.visibleCount - 1) * gap;
        const float footerLineY = bottom + 10.0f * S;
        lo.footerLine = RectF(pad, footerLineY, lo.width - pad * 2.0f, 1.0f);
        lo.manageBtn = RectF(pad - 6.0f * S, footerLineY + 3.0f * S, 104.0f * S, 27.0f * S);
    }
    return lo;
}

int HitWidget(const WidgetLayout& lo, POINT pt) {
    if (ui::HitF(lo.pinBtn, pt)) return WH_PIN;
    if (ui::HitF(lo.newBtn, pt)) return WH_NEW;
    if (lo.empty) {
        if (ui::HitF(lo.emptyBtn, pt)) return WH_EMPTY_NEW;
        return WH_NONE;
    }
    for (int i = 0; i < lo.visibleCount; ++i) {
        if (ui::HitF(lo.items[i], pt)) return WH_ITEM_BASE + i;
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

void PaintWidget(HWND hwnd, HDC targetDc, WidgetState* st) {
    if (!st || !g_app) return;

    ui::PaintBuffered(hwnd, targetDc, [&](Graphics& g) {
        RECT client{};
        GetClientRect(hwnd, &client);
        WidgetLayout lo = BuildLayout(static_cast<int>(GetDpiForWindow(hwnd)), client.right, client.bottom);
        const float S = lo.S;
        const float W = lo.width;
        const float H = lo.height;
        const float pad = 18.0f * S;
        const int64_t now = g_app->Now();

        ui::FillRect(g, ui::kBg, RectF(0, 0, W, H));
        ui::StrokeRoundRect(g, ui::kBorder, RectF(0.5f, 0.5f, W - 1.0f, H - 1.0f), 18.0f * S);

        // ---------------- Header ----------------
        ui::DrawAppMark(g, lo.mark);
        ui::DrawTextAt(g, kAppName, lo.mark.X + 37.0f * S, lo.mark.Y - 1.0f * S, 150.0f * S, 30.0f * S,
                       14.5f * S, ui::TSBold, ui::kInk);

        // 置顶开关
        {
            const bool on = g_app->data.settings.widgetTopmost;
            const bool hovered = st->hover == WH_PIN;
            const RectF r = lo.pinBtn;
            if (on) {
                ui::FillRoundRect(g, hovered ? ui::kAccentSoftHover : ui::kAccentSoft, r, 15.0f * S);
            } else if (hovered) {
                ui::FillRoundRect(g, ui::kSurfaceAlt, r, 15.0f * S);
            } else {
                ui::StrokeRoundRect(g, ui::kBorderStrong, RectF(r.X + 0.5f, r.Y + 0.5f, r.Width - 1, r.Height - 1), 15.0f * S, 1.0f);
            }
            ui::DrawText(g, L"置顶", r, 11.5f * S, ui::TSBold, on ? ui::kAccentDark : ui::kMuted, StringAlignmentCenter);
        }
        // 新建按钮
        {
            const bool hovered = st->hover == WH_NEW;
            const RectF r = lo.newBtn;
            ui::FillRoundRect(g, hovered ? RGB(190, 78, 43) : ui::kAccent, r, 15.0f * S);
            ui::DrawPlusIcon(g, RectF(r.X + 12.0f * S, r.Y + 8.5f * S, 13.0f * S, 13.0f * S), ui::kSurface, std::max(1.6f, 1.8f * S));
            ui::DrawTextAt(g, L"新建", r.X + 29.0f * S, r.Y, 44.0f * S, r.Height, 12.5f * S, ui::TSBold, ui::kSurface);
        }

        // 当前时间与日期
        ui::DrawTextAt(g, model::FormatClock(now), pad - 1.0f * S, 51.0f * S, 104.0f * S, 39.0f * S,
                       29.0f * S, ui::TSBold, ui::kInk);
        {
            model::LocalDateTime d{};
            model::LocalFromEpoch(now, d);
            const std::wstring dateText = std::to_wstring(d.month) + L"月" + std::to_wstring(d.day) +
                                          L"日 · " + model::WeekdayLabel(d.weekday);
            // 将“周六”显示成更自然的“星期六”。
            std::wstring pretty = dateText;
            const size_t pos = pretty.find(L"周");
            if (pos != std::wstring::npos) {
                const std::wstring wd = model::WeekdayLabel(d.weekday);
                pretty = std::to_wstring(d.month) + L"月" + std::to_wstring(d.day) + L"日 · 星期" + wd.substr(1);
            }
            ui::DrawTextAt(g, pretty, pad + 100.0f * S, 54.0f * S, 200.0f * S, 34.0f * S,
                           13.0f * S, ui::TSRegular, ui::kMuted);
        }

        const auto active = g_app->ActiveSorted();
        int overdueCount = 0;
        for (const Reminder* r : active) {
            if (r->due <= now) ++overdueCount;
        }

        // ---------------- Section header ----------------
        ui::DrawTextAt(g, L"接下来的提醒", lo.sectionLabel.X, lo.sectionLabel.Y, lo.sectionLabel.Width, lo.sectionLabel.Height,
                       12.5f * S, ui::TSBold, ui::kInkSoft);
        if (!lo.empty) {
            const std::wstring right = overdueCount > 0
                ? std::to_wstring(overdueCount) + L" 条已逾期"
                : std::to_wstring(active.size()) + L" 条待提醒";
            ui::DrawTextAt(g, right, lo.sectionRight.X, lo.sectionRight.Y, lo.sectionRight.Width, lo.sectionRight.Height,
                           11.5f * S, ui::TSRegular, overdueCount > 0 ? ui::kDanger : ui::kMuted, StringAlignmentFar);
        }

        // ---------------- Empty state ----------------
        if (lo.empty) {
            ui::FillRoundRect(g, ui::kSurface, lo.emptyCard, 16.0f * S);
            ui::StrokeRoundRect(g, ui::kBorder, RectF(lo.emptyCard.X + 0.5f, lo.emptyCard.Y + 0.5f, lo.emptyCard.Width - 1.0f, lo.emptyCard.Height - 1.0f), 16.0f * S, 1.0f);

            const float circleSize = 40.0f * S;
            const float cx = W * 0.5f - circleSize * 0.5f;
            const float cy = lo.emptyCard.Y + 16.0f * S;
            ui::FillRoundRect(g, ui::kAccentSoft, RectF(cx, cy, circleSize, circleSize), 20.0f * S);
            ui::DrawClockIcon(g, RectF(cx + 10.0f * S, cy + 10.0f * S, 20.0f * S, 20.0f * S), ui::kAccentDark, std::max(1.6f, 1.8f * S));

            ui::DrawTextAt(g, L"还没有提醒", lo.emptyCard.X, lo.emptyCard.Y + 64.0f * S, lo.emptyCard.Width, 22.0f * S,
                           15.0f * S, ui::TSBold, ui::kInk, StringAlignmentCenter);
            ui::DrawTextAt(g, L"记下一件要紧事，到点我来叫你。", lo.emptyCard.X, lo.emptyCard.Y + 87.0f * S, lo.emptyCard.Width, 19.0f * S,
                           12.0f * S, ui::TSRegular, ui::kMuted, StringAlignmentCenter);

            const bool hovered = st->hover == WH_EMPTY_NEW;
            ui::FillRoundRect(g, hovered ? RGB(190, 78, 43) : ui::kAccent, lo.emptyBtn, 17.0f * S);
            ui::DrawText(g, L"新建第一条提醒", lo.emptyBtn, 12.5f * S, ui::TSBold, ui::kSurface, StringAlignmentCenter);
            return;
        }

        // ---------------- Reminder cards ----------------
        for (int i = 0; i < lo.visibleCount; ++i) {
            const Reminder* r = active[static_cast<size_t>(i)];
            const RectF card = lo.items[i];
            const bool hovered = st->hover == WH_ITEM_BASE + i;
            const bool overdue = r->due <= now;

            ui::FillRoundRect(g, hovered ? ui::kSurfaceHover : ui::kSurface, card, 15.0f * S);
            ui::StrokeRoundRect(g, hovered ? ui::kBorderStrong : ui::kBorder,
                                RectF(card.X + 0.5f, card.Y + 0.5f, card.Width - 1.0f, card.Height - 1.0f),
                                15.0f * S, 1.0f);

            // 左侧小圆点：逾期用红色，普通用强调色
            Gdiplus::SolidBrush dot(ui::C(overdue ? ui::kDanger : ui::kAccent));
            g.FillEllipse(&dot, card.X + 14.0f * S, card.Y + 19.0f * S, 6.0f * S, 6.0f * S);

            const float textX = card.X + 27.0f * S;
            const float rightW = 128.0f * S;
            const float textW = card.Width - 27.0f * S - rightW - 12.0f * S;

            ui::DrawText(g, r->title, RectF(textX, card.Y + 8.0f * S, textW, 25.0f * S),
                         15.0f * S, ui::TSBold, ui::kInk);

            // 目标日期 / 时间 + 重复周期
            const std::wstring dateStr = model::FormatDateText(r->due, now);
            const SizeF dateSize = ui::MeasureText(g, dateStr, 12.0f * S, ui::TSBold);
            const RectF dateRect(textX, card.Y + 36.0f * S, textW, 22.0f * S);
            ui::DrawText(g, dateStr, dateRect, 12.0f * S, ui::TSBold, overdue ? ui::kDanger : ui::kAccentDark);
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
        ui::FillRect(g, ui::kBorder, lo.footerLine, 190);
        {
            const bool hovered = st->hover == WH_MANAGE;
            if (hovered) ui::FillRoundRect(g, ui::kSurfaceAlt, lo.manageBtn, 9.0f * S);
            ui::DrawTextAt(g, L"管理全部", lo.manageBtn.X + 8.0f * S, lo.manageBtn.Y, 72.0f * S, lo.manageBtn.Height,
                           12.0f * S, ui::TSBold, hovered ? ui::kAccentDark : ui::kInkSoft);
            ui::DrawArrowRight(g, RectF(lo.manageBtn.X + 76.0f * S, lo.manageBtn.Y + 6.0f * S, 17.0f * S, 15.0f * S),
                               hovered ? ui::kAccentDark : ui::kInkSoft, std::max(1.4f, 1.6f * S));
        }
        {
            const std::wstring countText = active.size() > static_cast<size_t>(kMaxVisibleItems)
                ? L"共 " + std::to_wstring(active.size()) + L" 条 · 显示最近 4 条"
                : L"共 " + std::to_wstring(active.size()) + L" 条";
            ui::DrawTextAt(g, countText, W - pad - 240.0f * S, lo.manageBtn.Y, 240.0f * S, lo.manageBtn.Height,
                           11.0f * S, ui::TSRegular, ui::kMuted, StringAlignmentFar);
        }
    });
}

void HandleWidgetClick(HWND hwnd, int hit) {
    if (!g_app) return;
    if (hit == WH_PIN) {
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
                const bool wasDragging = st->dragging;
                st->pressed = 0;
                st->dragPending = false;
                st->dragging = false;
                if (wasDragging) SaveDraggedPosition(hwnd);
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        case WM_RBUTTONUP: {
            if (!g_app) return 0;
            POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            ClientToScreen(hwnd, &pt);
            g_app->ShowAppMenu(hwnd, pt);
            return 0;
        }
        case WM_SETCURSOR:
            if (LOWORD(lParam) == HTCLIENT && st) {
                if (st->dragging) {
                    SetCursor(LoadCursorW(nullptr, IDC_SIZEALL));
                    return TRUE;
                }
                if (st->dragPending) {
                    SetCursor(LoadCursorW(nullptr, IDC_ARROW));
                    return TRUE;
                }
                const bool hand = st->hover != WH_NONE;
                SetCursor(LoadCursorW(nullptr, hand ? IDC_HAND : IDC_ARROW));
                return TRUE;
            }
            break;
        case WM_DPICHANGED: {
            const RECT* suggested = reinterpret_cast<const RECT*>(lParam);
            if (suggested) {
                SetWindowPos(hwnd, nullptr, suggested->left, suggested->top,
                             suggested->right - suggested->left, suggested->bottom - suggested->top,
                             SWP_NOZORDER | SWP_NOACTIVATE);
            }
            if (st) {
                st->hover = WH_NONE;
                st->pressed = 0;
                st->dragPending = false;
                st->dragging = false;
            }
            InvalidateRect(hwnd, nullptr, FALSE);
            if (g_app) WidgetRefresh();
            return 0;
        }
        default:
            break;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

} // namespace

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
    const int dpi = GetDpiForSystem();
    const int w = MulDiv(kWidgetWidthDip, dpi, 96);
    const int h = MulDiv(400, dpi, 96);
    return CreateWindowExW(WS_EX_TOOLWINDOW, kWidgetClass, L"", WS_POPUP,
                           10, 10, w, h, nullptr, nullptr, g_app->hInst, nullptr);
}

void WidgetRefresh() {
    if (!g_app || !g_app->widget || !IsWindow(g_app->widget)) return;
    HWND hwnd = g_app->widget;
    const int dpi = std::max(96, static_cast<int>(GetDpiForWindow(hwnd)));
    const int activeCount = g_app->ActiveCount();
    int visibleCount = 0;
    const int heightDip = PreferredHeightDip(activeCount, &visibleCount);
    const int width = MulDiv(kWidgetWidthDip, dpi, 96);
    const int height = MulDiv(heightDip, dpi, 96);

    RECT old{};
    GetWindowRect(hwnd, &old);
    auto& settings = g_app->data.settings;
    const bool oldValid = old.right > old.left && old.bottom > old.top;
    const bool alreadyAtSaved = settings.widgetPosSet && oldValid && old.left == settings.widgetX &&
                                old.top == settings.widgetY;

    int x = 0, y = 0;
    bool geometryChanged = false;
    if (!settings.widgetPosSet) {
        RECT work{};
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
        const int margin = MulDiv(24, dpi, 96);
        x = work.right - width - margin;
        y = work.bottom - height - margin;
        geometryChanged = true;
    } else if (alreadyAtSaved && oldValid) {
        x = settings.widgetX;
        y = settings.widgetY;
        MONITORINFO mi{};
        GetMonitorWorkForRect(old, mi);
        const RECT& work = mi.rcWork;
        const int oldH = old.bottom - old.top;
        if (oldH != height) {
            // 靠近屏幕底部时保持底边位置，否则保持顶边位置，避免内容变多时整体跳出屏幕。
            const bool anchorBottom = (work.bottom - old.bottom) <= (old.top - work.top);
            y = anchorBottom ? old.bottom - height : old.top;
            geometryChanged = true;
        }
        const int maxX = std::max<int>(work.left, work.right - width);
        const int maxY = std::max<int>(work.top, work.bottom - height);
        const int cx = std::clamp<int>(x, work.left, maxX);
        const int cy = std::clamp<int>(y, work.top, maxY);
        if (cx != x || cy != y) geometryChanged = true;
        x = cx;
        y = cy;
    } else {
        x = settings.widgetX;
        y = settings.widgetY;
        RECT candidate{x, y, x + width, y + height};
        MONITORINFO mi{};
        GetMonitorWorkForRect(candidate, mi);
        // 如果保存的位置在屏幕外（例如显示器被拔掉），放回主显示器右下角。
        RECT virtualScreen{GetSystemMetrics(SM_XVIRTUALSCREEN), GetSystemMetrics(SM_YVIRTUALSCREEN),
                           GetSystemMetrics(SM_XVIRTUALSCREEN) + GetSystemMetrics(SM_CXVIRTUALSCREEN),
                           GetSystemMetrics(SM_YVIRTUALSCREEN) + GetSystemMetrics(SM_CYVIRTUALSCREEN)};
        const int overlapW = std::max(0, std::min<int>(candidate.right, virtualScreen.right) -
                                            std::max<int>(candidate.left, virtualScreen.left));
        const int overlapH = std::max(0, std::min<int>(candidate.bottom, virtualScreen.bottom) -
                                            std::max<int>(candidate.top, virtualScreen.top));
        if (overlapW < MulDiv(80, dpi, 96) || overlapH < MulDiv(40, dpi, 96)) {
            RECT work{};
            SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
            const int margin = MulDiv(24, dpi, 96);
            x = work.right - width - margin;
            y = work.bottom - height - margin;
            geometryChanged = true;
        } else {
            const int maxX = std::max<int>(mi.rcWork.left, mi.rcWork.right - width);
            const int maxY = std::max<int>(mi.rcWork.top, mi.rcWork.bottom - height);
            x = std::clamp<int>(x, mi.rcWork.left, maxX);
            y = std::clamp<int>(y, mi.rcWork.top, maxY);
        }
    }

    if (old.left != x || old.top != y || old.right - old.left != width || old.bottom - old.top != height) {
        SetWindowPos(hwnd, nullptr, x, y, width, height, SWP_NOZORDER | SWP_NOACTIVATE);
        geometryChanged = true;
    }

    if (!settings.widgetPosSet || settings.widgetX != x || settings.widgetY != y) {
        settings.widgetX = x;
        settings.widgetY = y;
        settings.widgetPosSet = true;
        g_app->SaveState();
    } else if (geometryChanged) {
        g_app->SaveState();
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
