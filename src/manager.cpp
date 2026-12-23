#include "ui.h"
#include "ui_common.h"

#include <gdiplus.h>
#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace {

using namespace Gdiplus;

enum ManagerHitKind : int {
    MH_NONE = 0,
    MH_NEW = 1,
    MH_TAB_ACTIVE = 2,
    MH_TAB_DONE = 3,
    MH_TOGGLE_AUTO = 4,
    MH_TOGGLE_SOUND = 5,
    MH_EMPTY_NEW = 6,
    MH_APPEARANCE = 7,
    MH_ITEM_CIRCLE = 10,
    MH_ITEM_PRIMARY = 11,
    MH_ITEM_DELETE = 12,
    MH_ITEM_BODY = 13
};

struct ManagerHit {
    int kind = MH_NONE;
    int index = -1;

    bool operator==(const ManagerHit& other) const {
        return kind == other.kind && index == other.index;
    }
    bool operator!=(const ManagerHit& other) const { return !(*this == other); }
};

struct ManagerState {
    int filter = 0; // 0 = 待处理, 1 = 已完成
    float scroll = 0.0f;
    int hoverKind = MH_NONE;
    int hoverIndex = -1;
    bool tracking = false;
};

struct ManagerLayout {
    int dpi = 96;
    float S = 1.0f;
    float W = 0.0f;
    float H = 0.0f;
    float pad = 28.0f;

    RectF newBtn;
    RectF tabActive;
    RectF tabDone;
    RectF footerAuto;
    RectF footerSound;
    RectF footerAppearance;
    RectF footerLine;
    RectF emptyBtn;
    RectF scrollTrack;

    float listTop = 0.0f;
    float viewH = 0.0f;
    float footerTop = 0.0f;
    float rowH = 0.0f;
    float gap = 0.0f;
    float totalH = 0.0f;
    float maxScroll = 0.0f;
    float emptyTop = 0.0f;
    int filter = 0;

    std::vector<const Reminder*> items;
};

ManagerState* StateOf(HWND hwnd) {
    return reinterpret_cast<ManagerState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
}

int ActiveTabWidth() { return 138; }
int DoneTabWidth() { return 122; }

ManagerLayout BuildManagerLayout(HWND hwnd, ManagerState* st) {
    ManagerLayout lo;
    RECT rc{};
    GetClientRect(hwnd, &rc);
    lo.dpi = std::max(96, static_cast<int>(GetDpiForWindow(hwnd)));
    lo.S = static_cast<float>(lo.dpi) / 96.0f;
    const float S = lo.S;
    lo.W = static_cast<float>(rc.right - rc.left);
    lo.H = static_cast<float>(rc.bottom - rc.top);
    lo.pad = 28.0f * S;
    lo.filter = st ? st->filter : 0;

    if (lo.filter == 0) lo.items = g_app->ActiveSorted();
    else lo.items = g_app->CompletedSorted();

    lo.newBtn = RectF(lo.W - lo.pad - 126.0f * S, 24.0f * S, 126.0f * S, 40.0f * S);
    lo.tabActive = RectF(lo.pad, 101.0f * S, static_cast<float>(ActiveTabWidth()) * S, 34.0f * S);
    lo.tabDone = RectF(lo.tabActive.X + lo.tabActive.Width + 8.0f * S, 101.0f * S,
                       static_cast<float>(DoneTabWidth()) * S, 34.0f * S);

    lo.listTop = 149.0f * S;
    lo.footerTop = lo.H - 54.0f * S;
    lo.viewH = std::max(0.0f, lo.footerTop - 10.0f * S - lo.listTop);
    lo.rowH = 90.0f * S;
    lo.gap = 10.0f * S;

    const size_t n = lo.items.size();
    lo.totalH = n > 0 ? static_cast<float>(n) * lo.rowH + static_cast<float>(n - 1) * lo.gap : 0.0f;
    lo.maxScroll = std::max(0.0f, lo.totalH - lo.viewH);
    if (st) {
        st->scroll = std::clamp(st->scroll, 0.0f, lo.maxScroll);
    }
    lo.scrollTrack = RectF(lo.W - lo.pad + 7.0f * S, lo.listTop, 4.0f * S, lo.viewH);

    lo.emptyTop = lo.listTop + std::max(12.0f * S, (lo.viewH - 174.0f * S) * 0.5f);
    lo.emptyBtn = RectF(lo.W * 0.5f - 64.0f * S, lo.emptyTop + 130.0f * S, 128.0f * S, 38.0f * S);

    lo.footerLine = RectF(lo.pad, lo.footerTop, lo.W - lo.pad * 2.0f, 1.0f);
    lo.footerAuto = RectF(lo.pad - 4.0f * S, lo.footerTop + 9.0f * S, 112.0f * S, 34.0f * S);
    lo.footerSound = RectF(lo.pad + 110.0f * S, lo.footerTop + 9.0f * S, 108.0f * S, 34.0f * S);
    lo.footerAppearance = RectF(lo.pad + 216.0f * S, lo.footerTop + 9.0f * S, 100.0f * S, 34.0f * S);

    return lo;
}

RectF RowRect(const ManagerLayout& lo, int index, float scroll) {
    return RectF(lo.pad, lo.listTop + static_cast<float>(index) * (lo.rowH + lo.gap) - scroll,
                 lo.W - lo.pad * 2.0f, lo.rowH);
}

void RowControls(const RectF& card, int dpi, RectF& circle, RectF& primary, RectF& del) {
    const float S = static_cast<float>(dpi) / 96.0f;
    circle = RectF(card.X + 9.0f * S, card.Y + card.Height * 0.5f - 17.0f * S, 34.0f * S, 34.0f * S);
    del = RectF(card.X + card.Width - 16.0f * S - 46.0f * S, card.Y + 50.0f * S, 46.0f * S, 26.0f * S);
    primary = RectF(del.X - 4.0f * S - 46.0f * S, del.Y, 46.0f * S, 26.0f * S);
}

ManagerHit HitManager(const ManagerLayout& lo, const ManagerState& st, POINT pt) {
    if (ui::HitF(lo.newBtn, pt)) return {MH_NEW, -1};
    if (ui::HitF(lo.tabActive, pt)) return {MH_TAB_ACTIVE, -1};
    if (ui::HitF(lo.tabDone, pt)) return {MH_TAB_DONE, -1};
    if (ui::HitF(lo.footerAuto, pt)) return {MH_TOGGLE_AUTO, -1};
    if (ui::HitF(lo.footerSound, pt)) return {MH_TOGGLE_SOUND, -1};
    if (ui::HitF(lo.footerAppearance, pt)) return {MH_APPEARANCE, -1};

    if (static_cast<float>(pt.y) < lo.listTop || static_cast<float>(pt.y) >= lo.listTop + lo.viewH) {
        return {};
    }
    if (lo.items.empty()) {
        if (lo.filter == 0 && ui::HitF(lo.emptyBtn, pt)) return {MH_EMPTY_NEW, -1};
        return {};
    }

    const float rel = static_cast<float>(pt.y) - lo.listTop + st.scroll;
    if (rel < 0.0f) return {};
    const int index = static_cast<int>(rel / (lo.rowH + lo.gap));
    if (index < 0 || index >= static_cast<int>(lo.items.size())) return {};
    const float inRow = rel - static_cast<float>(index) * (lo.rowH + lo.gap);
    if (inRow < 0.0f || inRow >= lo.rowH) return {};

    const RectF card = RowRect(lo, index, st.scroll);
    RectF circle, primary, del;
    RowControls(card, lo.dpi, circle, primary, del);
    if (ui::HitF(circle, pt)) return {MH_ITEM_CIRCLE, index};
    if (ui::HitF(primary, pt)) return {MH_ITEM_PRIMARY, index};
    if (ui::HitF(del, pt)) return {MH_ITEM_DELETE, index};
    return {MH_ITEM_BODY, index};
}

void SetHoverFromHit(HWND hwnd, ManagerState* st, const ManagerHit& hit) {
    if (!st) return;
    if (st->hoverKind != hit.kind || st->hoverIndex != hit.index) {
        st->hoverKind = hit.kind;
        st->hoverIndex = hit.index;
        InvalidateRect(hwnd, nullptr, FALSE);
    }
}

void UpdateHoverFromCursor(HWND hwnd, ManagerState* st) {
    POINT pt{};
    if (!GetCursorPos(&pt)) return;
    ScreenToClient(hwnd, &pt);
    const ManagerLayout lo = BuildManagerLayout(hwnd, st);
    SetHoverFromHit(hwnd, st, HitManager(lo, *st, pt));
}

bool IsClickableHit(const ManagerLayout& lo, const ManagerHit& hit) {
    if (hit.kind == MH_NONE) return false;
    if (hit.kind == MH_ITEM_BODY) {
        return hit.index >= 0 && hit.index < static_cast<int>(lo.items.size()) && !lo.items[hit.index]->completed;
    }
    return true;
}

std::wstring SingleLine(std::wstring text) {
    for (wchar_t& c : text) {
        if (c == L'\r' || c == L'\n' || c == L'\t') c = L' ';
    }
    return text;
}

float DrawMetaPill(Graphics& g, const std::wstring& text, float x, float y, float px, float S,
                   COLORREF color, COLORREF bg, float maxX) {
    const float textW = ui::MeasureText(g, text, px, ui::TSBold).Width;
    const float w = textW + 14.0f * S;
    if (x + w > maxX) return 0.0f;
    const RectF r(x, y, w, 20.0f * S);
    ui::FillRoundRect(g, bg, r, 10.0f * S);
    ui::DrawText(g, text, r, px, ui::TSBold, color, StringAlignmentCenter);
    return w;
}

void DrawFooterToggle(Graphics& g, const RectF& control, const wchar_t* label, float S, bool on, bool hovered) {
    const RectF sw(control.X + 6.0f * S, control.Y + (control.Height - 18.0f * S) / 2,
                   32.0f * S, 18.0f * S);
    if (hovered) {
        ui::FillRoundRect(g, ui::kSurfaceAlt, control, 10.0f * S);
    }
    ui::FillRoundRect(g, on ? ui::kAccent : RGB(205, 195, 181), sw, 9.0f * S);
    const float knobSize = 14.0f * S;
    const float knobX = on ? sw.X + sw.Width - knobSize - 2.0f * S : sw.X + 2.0f * S;
    Gdiplus::SolidBrush knob(ui::C(ui::kSurface));
    g.FillEllipse(&knob, knobX, sw.Y + 2.0f * S, knobSize, knobSize);

    const float textPx = 12.0f * S;
    const float textX = sw.GetRight() + 8.0f * S;
    const float textW = std::min(ui::MeasureText(g, label, textPx, ui::TSRegular).Width,
                                 control.GetRight() - textX);
    ui::DrawText(g, label, RectF(textX, control.Y, textW, control.Height), textPx,
                 ui::TSRegular, ui::kInkSoft, StringAlignmentCenter);
}

void PaintManager(HWND hwnd, HDC targetDc, ManagerState* st) {
    if (!st || !g_app) return;

    ui::PaintBuffered(hwnd, targetDc, [&](Graphics& g) {
        const ManagerLayout lo = BuildManagerLayout(hwnd, st);
        const float S = lo.S;
        const float W = lo.W;
        const float H = lo.H;
        const float pad = lo.pad;
        const int64_t now = g_app->Now();

        ui::FillRect(g, ui::kBg, RectF(0, 0, W, H));

        // ---------------- Header ----------------
        ui::DrawTextAt(g, i18n::Tr(L"提醒事项", L"Reminders"), pad, 21.0f * S, 430.0f * S, 40.0f * S, 26.0f * S, ui::TSBold, ui::kInk);

        const auto active = g_app->ActiveSorted();
        const auto completed = g_app->CompletedSorted();
        std::wstring subtitle;
        if (st->filter == 0) {
            if (active.empty()) {
                subtitle = i18n::Tr(L"还没有待提醒事项，点右上角新建一条吧。", L"No pending reminders. Select New to add one.");
            } else {
                size_t overdue = 0;
                size_t undated = 0;
                for (const Reminder* r : active) {
                    if (r->undated) ++undated;
                    else if (r->due <= now) ++overdue;
                }
                const size_t scheduled = active.size() - undated;
                if (scheduled > 0) subtitle = std::to_wstring(scheduled) + i18n::Tr(L" 条待提醒", scheduled == 1 ? L" reminder" : L" reminders");
                if (undated > 0) {
                    if (!subtitle.empty()) subtitle += L" · ";
                    subtitle += std::to_wstring(undated) + i18n::Tr(L" 条待办", undated == 1 ? L" to-do" : L" to-dos");
                }
                if (overdue > 0) {
                    subtitle += i18n::Tr(L" · 其中 ", L" · ") + std::to_wstring(overdue) + i18n::Tr(L" 条已到时间", L" due");
                } else if (scheduled > 0) {
                    subtitle += i18n::Tr(L" · 下一个：", L" · Next: ") + model::FormatDateText(active.front()->due, now);
                }
            }
        } else {
            subtitle = completed.empty()
                ? i18n::Tr(L"完成的事项会收纳在这里。", L"Completed items appear here.")
                : i18n::English() ? std::to_wstring(completed.size()) + L" done · Restore or delete anytime."
                                  : L"已完成 " + std::to_wstring(completed.size()) + L" 条，可随时恢复或删除。";
        }
        ui::DrawTextAt(g, subtitle, pad, 62.0f * S, W - pad * 2.0f - 142.0f * S, 22.0f * S,
                       12.5f * S, ui::TSRegular, ui::kMuted);

        // 新建按钮
        {
            const bool hovered = st->hoverKind == MH_NEW;
            ui::FillRoundRect(g, hovered ? RGB(190, 78, 43) : ui::kAccent, lo.newBtn, 20.0f * S);
            const auto group = ui::CenterIconLabel(g, lo.newBtn, i18n::Tr(L"新建提醒", L"New reminder"), 13 * S, ui::TSBold, 14 * S, 14 * S, 6 * S);
            ui::DrawPlusIcon(g, group.icon, ui::kSurface, std::max(1.6f, 1.9f * S));
            ui::DrawText(g, i18n::Tr(L"新建提醒", L"New reminder"), group.text, 13 * S, ui::TSBold, ui::kSurface, StringAlignmentCenter);
        }

        // ---------------- Tabs ----------------
        auto drawTab = [&](const RectF& r, const std::wstring& label, bool activeTab, int hoverKind) {
            const bool hovered = (st->hoverKind == hoverKind);
            if (activeTab) {
                ui::FillRoundRect(g, ui::kInk, r, 17.0f * S);
            } else if (hovered) {
                ui::FillRoundRect(g, ui::kSurfaceAlt, r, 17.0f * S);
            }
            ui::DrawText(g, label, r, 13.0f * S, activeTab ? ui::TSBold : ui::TSRegular,
                         activeTab ? ui::kSurface : (hovered ? ui::kInk : ui::kMuted), StringAlignmentCenter);
        };
        drawTab(lo.tabActive, i18n::Tr(L"待处理  ", L"Pending  ") + std::to_wstring(active.size()), st->filter == 0, MH_TAB_ACTIVE);
        drawTab(lo.tabDone, i18n::Tr(L"已完成  ", L"Done  ") + std::to_wstring(completed.size()), st->filter == 1, MH_TAB_DONE);

        // ---------------- List ----------------
        if (lo.items.empty()) {
            const float cx = W * 0.5f;
            const float iconTop = lo.emptyTop;
            const bool activeEmpty = (lo.filter == 0);
            const float circleSize = 56.0f * S;
            ui::FillRoundRect(g, activeEmpty ? ui::kAccentSoft : ui::kTealSoft,
                              RectF(cx - circleSize * 0.5f, iconTop, circleSize, circleSize), circleSize * 0.5f);
            if (activeEmpty) {
                ui::DrawClockIcon(g, RectF(cx - 13.0f * S, iconTop + 13.0f * S, 26.0f * S, 26.0f * S),
                                  ui::kAccentDark, std::max(1.8f, 2.0f * S));
            } else {
                ui::DrawCheckIcon(g, RectF(cx - 13.0f * S, iconTop + 13.0f * S, 26.0f * S, 26.0f * S),
                                  ui::kTeal, std::max(2.0f, 2.3f * S));
            }
            ui::DrawTextAt(g, activeEmpty ? i18n::Tr(L"还没有待提醒事项", L"No pending reminders") : i18n::Tr(L"还没有已完成的提醒", L"No completed reminders"),
                           cx - 200.0f * S, iconTop + 67.0f * S, 400.0f * S, 30.0f * S,
                           18.0f * S, ui::TSBold, ui::kInk, StringAlignmentCenter);
            const std::wstring emptySub = activeEmpty
                ? i18n::Tr(L"把重要的事记下来，到点我来叫你。", L"Add a reminder to stay on track.")
                : i18n::Tr(L"完成一次性的提醒后，会收纳在这里。", L"Completed one-time reminders appear here.");
            ui::DrawTextAt(g, emptySub, cx - 220.0f * S, iconTop + 99.0f * S, 440.0f * S, 22.0f * S,
                           12.5f * S, ui::TSRegular, ui::kMuted, StringAlignmentCenter);
            if (activeEmpty) {
                const bool hovered = st->hoverKind == MH_EMPTY_NEW;
                ui::FillRoundRect(g, hovered ? RGB(190, 78, 43) : ui::kAccent, lo.emptyBtn, 19.0f * S);
                ui::DrawText(g, i18n::Tr(L"新建提醒", L"New reminder"), lo.emptyBtn, 13.0f * S, ui::TSBold, ui::kSurface, StringAlignmentCenter);
            }
        } else {
            g.SetClip(RectF(0.0f, lo.listTop, W, lo.viewH));
            for (int i = 0; i < static_cast<int>(lo.items.size()); ++i) {
                const RectF card = RowRect(lo, i, st->scroll);
                if (card.Y + card.Height < lo.listTop - 1.0f) continue;
                if (card.Y > lo.listTop + lo.viewH + 1.0f) break;

                const Reminder* r = lo.items[static_cast<size_t>(i)];
                const bool isDone = r->completed;
                const bool circleHover = (st->hoverKind == MH_ITEM_CIRCLE && st->hoverIndex == i);
                const bool primaryHover = (st->hoverKind == MH_ITEM_PRIMARY && st->hoverIndex == i);
                const bool deleteHover = (st->hoverKind == MH_ITEM_DELETE && st->hoverIndex == i);
                const bool bodyHover = (st->hoverKind == MH_ITEM_BODY && st->hoverIndex == i) ||
                                       circleHover || primaryHover || deleteHover;

                ui::FillRoundRect(g, bodyHover ? ui::kSurfaceHover : ui::kSurface, card, 16.0f * S);
                ui::StrokeInsetRoundRect(g, bodyHover ? ui::kBorderStrong : ui::kBorder, card, 16.0f * S);

                RectF circle, primary, del;
                RowControls(card, lo.dpi, circle, primary, del);

                // 完成 / 恢复 圆形按钮
                if (isDone) {
                    Gdiplus::SolidBrush fill(ui::C(circleHover ? RGB(27, 94, 87) : ui::kTeal));
                    const float cs = 24.0f * S;
                    const float ccx = circle.X + circle.Width * 0.5f;
                    const float ccy = circle.Y + circle.Height * 0.5f;
                    g.FillEllipse(&fill, ccx - cs * 0.5f, ccy - cs * 0.5f, cs, cs);
                    ui::DrawCheckIcon(g, RectF(ccx - 7.0f * S, ccy - 7.0f * S, 14.0f * S, 14.0f * S),
                                      ui::kSurface, std::max(1.7f, 1.9f * S));
                } else {
                    const float cs = 24.0f * S;
                    const float ccx = circle.X + circle.Width * 0.5f;
                    const float ccy = circle.Y + circle.Height * 0.5f;
                    if (circleHover) {
                        Gdiplus::SolidBrush soft(ui::C(ui::kAccentSoft));
                        g.FillEllipse(&soft, ccx - cs * 0.5f, ccy - cs * 0.5f, cs, cs);
                    }
                    Gdiplus::Pen ring(ui::C(circleHover ? ui::kAccent : ui::kAccentDark), std::max(1.7f, 1.9f * S));
                    g.DrawEllipse(&ring, ccx - cs * 0.5f + 1.0f, ccy - cs * 0.5f + 1.0f, cs - 2.0f, cs - 2.0f);
                    if (circleHover) {
                        ui::DrawCheckIcon(g, RectF(ccx - 6.0f * S, ccy - 6.0f * S, 12.0f * S, 12.0f * S),
                                          ui::kAccentDark, std::max(1.5f, 1.7f * S));
                    }
                }

                // 文本区域
                const float textX = card.X + 52.0f * S;
                const float rightW = 140.0f * S;
                const float textW = card.Width - 52.0f * S - rightW - 12.0f * S;

                ui::DrawText(g, r->title, RectF(textX, card.Y + 8.0f * S, textW, 26.0f * S),
                             16.5f * S, ui::TSBold | (isDone ? ui::TSStrike : 0),
                             isDone ? ui::kMuted : ui::kInk);

                // 日期与标签
                const float metaY = card.Y + 34.0f * S;
                const std::wstring dateStr = r->undated ? i18n::Tr(L"未定日期", L"No date") : model::FormatFullDateTime(r->due);
                const float dateW = ui::MeasureText(g, dateStr, 12.5f * S, ui::TSBold).Width;
                const float dateDrawW = std::min(textW, dateW + 2.0f * S);
                ui::DrawText(g, dateStr, RectF(textX, metaY, dateDrawW, 23.0f * S),
                             12.5f * S, ui::TSBold, isDone || r->undated ? ui::kMuted : ui::kAccentDark);

                float px = textX + dateDrawW + 6.0f * S;
                if (!r->undated && dateW + 6.0f * S < textW) {
                    if (r->repeat != Repeat::None) {
                        const float w = DrawMetaPill(g, model::RepeatLabel(r->repeat), px, metaY + 1.0f * S,
                                                     10.5f * S, S, isDone ? ui::kMuted : ui::kTeal,
                                                     isDone ? ui::kSurfaceAlt : ui::kTealSoft, textX + textW);
                        if (w > 0.0f) px += w + 5.0f * S;
                    }
                    if (px < textX + textW) {
                        DrawMetaPill(g, model::LeadLabel(r->leadMinutes), px, metaY + 1.0f * S,
                                     10.5f * S, S, ui::kInkSoft, ui::kSurfaceAlt, textX + textW);
                    }
                }

                if (!r->note.empty()) {
                    ui::DrawText(g, SingleLine(r->note), RectF(textX, card.Y + 61.0f * S, textW, 20.0f * S),
                                 11.5f * S, ui::TSRegular, isDone ? ui::kFaint : ui::kMuted);
                }

                // 右上倒计时 / 已完成胶囊
                std::wstring chipText;
                COLORREF chipBg = ui::kAccentSoft;
                COLORREF chipFg = ui::kAccentDark;
                if (isDone) {
                    chipText = i18n::Tr(L"已完成", L"Done");
                    chipBg = ui::kTealSoft;
                    chipFg = ui::kTeal;
                } else if (r->undated) {
                    chipText = i18n::Tr(L"待办", L"To-do");
                    chipBg = ui::kSurfaceAlt;
                    chipFg = ui::kInkSoft;
                } else {
                    chipText = model::HumanCountdown(r->due, now);
                    if (r->due <= now) {
                        chipBg = ui::kDangerSoft;
                        chipFg = ui::kDanger;
                    }
                }
                const float chipTextW = ui::MeasureText(g, chipText, 11.0f * S, ui::TSBold).Width;
                const float chipW = std::min(138.0f * S, chipTextW + 22.0f * S);
                const RectF chip(card.X + card.Width - 16.0f * S - chipW, card.Y + 12.0f * S, chipW, 26.0f * S);
                ui::FillRoundRect(g, chipBg, chip, 13.0f * S);
                ui::DrawText(g, chipText, chip, 11.0f * S, ui::TSBold, chipFg, StringAlignmentCenter);

                // 行操作按钮
                auto drawTextAction = [&](const RectF& r, const std::wstring& label, bool hovered, bool danger) {
                    if (hovered) {
                        ui::FillRoundRect(g, danger ? ui::kDangerSoft : ui::kSurfaceAlt, r, 9.0f * S);
                    }
                    RectF textRect = r;
                    float labelPx = 12.0f * S;
                    if (i18n::English()) {
                        // Keep the original hit target and show the whole action
                        // (not "Rest...") within it, including with a wider font.
                        const float measured = ui::MeasureText(g, label, labelPx, ui::TSBold).Width;
                        if (measured > 0.0f) labelPx *= std::min(1.0f, (r.Width - 4.0f * S) / measured);
                    } else {
                        textRect.X += S;
                    }
                    ui::DrawText(g, label, textRect, labelPx, ui::TSBold,
                                 danger ? (hovered ? ui::kDanger : ui::kMuted) : (hovered ? ui::kAccentDark : ui::kInkSoft),
                                 StringAlignmentCenter);
                };
                drawTextAction(primary, isDone ? i18n::Tr(L"恢复", L"Restore") : i18n::Tr(L"编辑", L"Edit"), primaryHover, false);
                drawTextAction(del, i18n::Tr(L"删除", L"Delete"), deleteHover, true);
            }
            g.ResetClip();

            if (lo.maxScroll > 0.5f) {
                ui::FillRoundRect(g, ui::kBorder, lo.scrollTrack, 2.0f * S);
                const float thumbH = std::max(32.0f * S, lo.viewH * lo.viewH / std::max(1.0f, lo.totalH));
                const float thumbY = lo.listTop + (lo.viewH - thumbH) * (st->scroll / lo.maxScroll);
                ui::FillRoundRect(g, ui::kBorderStrong, RectF(lo.scrollTrack.X, thumbY, lo.scrollTrack.Width, thumbH), 2.0f * S);
            }
        }

        // ---------------- Footer ----------------
        ui::FillRect(g, ui::kBorder, lo.footerLine, 210);
        DrawFooterToggle(g, lo.footerAuto, i18n::Tr(L"开机自启", L"Startup"), S, g_app->IsAutoStartEnabled(), st->hoverKind == MH_TOGGLE_AUTO);
        DrawFooterToggle(g, lo.footerSound, i18n::Tr(L"提示音", L"Sound"), S, g_app->data.settings.soundEnabled, st->hoverKind == MH_TOGGLE_SOUND);
        {
            const RectF& r = lo.footerAppearance;
            const bool hovered = st->hoverKind == MH_APPEARANCE;
            const COLORREF ink = hovered ? ui::kAccentDark : ui::kInkSoft;
            if (hovered) ui::FillRoundRect(g, ui::kAccentSoft, r, 12.0f * S);
            const auto group = ui::CenterIconLabel(g, r, i18n::Tr(L"外观设置", L"Appearance"), 12 * S, ui::TSRegular, 14 * S, 14 * S, 6 * S);
            ui::DrawSlidersIcon(g, group.icon.X, group.icon.Y, S, ink);
            ui::DrawText(g, i18n::Tr(L"外观设置", L"Appearance"), group.text, 12 * S, ui::TSRegular, ink, StringAlignmentCenter);
        }
        if (W > 510 * S) {
            ui::DrawTextAt(g, i18n::Tr(L"本地保存 · 离线运行", L"Local · Offline"), W - pad - 150 * S, lo.footerTop + 14 * S, 150 * S, 26 * S,
                           11 * S, ui::TSRegular, ui::kMuted, StringAlignmentFar);
        }
    });
}

void ConfirmAndDelete(HWND owner, const std::wstring& id) {
    if (!g_app) return;
    const Reminder* r = g_app->Find(id);
    if (!r) return;
    std::wstring title = r->title;
    if (title.size() > 70) title = title.substr(0, 69) + L"…";
    const std::wstring text = i18n::Tr(L"确定要删除「", L"Delete “") + title + i18n::Tr(L"」吗？\n\n删除后无法恢复。", L"”?\n\nThis cannot be undone.");
    const int answer = ui::ShowMessage(owner, text.c_str(), i18n::Tr(L"删除提醒", L"Delete reminder"), MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2);
    if (answer == IDYES) {
        g_app->DeleteReminder(id);
    }
}

void HandleManagerHit(HWND hwnd, ManagerState* st, const ManagerLayout& lo, const ManagerHit& hit) {
    if (!g_app || !st) return;
    switch (hit.kind) {
        case MH_NEW:
        case MH_EMPTY_NEW:
            g_app->OpenEditor(L"");
            return;
        case MH_TAB_ACTIVE:
        case MH_TAB_DONE: {
            const int newFilter = (hit.kind == MH_TAB_DONE) ? 1 : 0;
            if (st->filter != newFilter) {
                st->filter = newFilter;
                st->scroll = 0.0f;
                st->hoverKind = MH_NONE;
                st->hoverIndex = -1;
                InvalidateRect(hwnd, nullptr, FALSE);
                UpdateHoverFromCursor(hwnd, st);
            }
            return;
        }
        case MH_TOGGLE_AUTO:
            g_app->ToggleAutoStart();
            return;
        case MH_TOGGLE_SOUND:
            g_app->ToggleSound();
            return;
        case MH_APPEARANCE:
            g_app->HandleCommand(CMD_APPEARANCE);
            return;
        default:
            break;
    }

    if (hit.index < 0 || hit.index >= static_cast<int>(lo.items.size())) return;
    const Reminder* r = lo.items[static_cast<size_t>(hit.index)];
    const std::wstring id = r->id;
    const bool isDone = r->completed;

    switch (hit.kind) {
        case MH_ITEM_CIRCLE:
            if (isDone) g_app->RestoreReminder(id);
            else g_app->CompleteReminder(id);
            break;
        case MH_ITEM_PRIMARY:
            if (isDone) g_app->RestoreReminder(id);
            else g_app->OpenEditor(id);
            break;
        case MH_ITEM_DELETE:
            ConfirmAndDelete(hwnd, id);
            break;
        case MH_ITEM_BODY:
            if (!isDone) g_app->OpenEditor(id);
            break;
        default:
            break;
    }
}

LRESULT CALLBACK ManagerWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    ManagerState* st = StateOf(hwnd);
    switch (msg) {
        case WM_CREATE: {
            auto* created = new ManagerState();
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(created));
            return 0;
        }
        case WM_NCDESTROY: {
            ManagerState* old = StateOf(hwnd);
            if (g_app && g_app->manager == hwnd) g_app->manager = nullptr;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
            delete old;
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC dc = BeginPaint(hwnd, &ps);
            PaintManager(hwnd, dc, st);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_PRINTCLIENT: {
            PaintManager(hwnd, reinterpret_cast<HDC>(wParam), st);
            return 0;
        }
        case WM_SIZE:
            if (wParam == SIZE_MINIMIZED || wParam == SIZE_RESTORED) {
                if (g_app) g_app->SyncWidgetZOrder();
            }
            if (wParam != SIZE_MINIMIZED) InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        case WM_GETMINMAXINFO: {
            auto* info = reinterpret_cast<MINMAXINFO*>(lParam);
            const int dpi = std::max(96, static_cast<int>(GetDpiForWindow(hwnd)));
            info->ptMinTrackSize.x = MulDiv(700, dpi, 96);
            info->ptMinTrackSize.y = MulDiv(480, dpi, 96);
            return 0;
        }
        case WM_MOUSEMOVE: {
            if (!st) return 0;
            POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            const ManagerLayout lo = BuildManagerLayout(hwnd, st);
            const ManagerHit hit = HitManager(lo, *st, pt);
            SetHoverFromHit(hwnd, st, hit);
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
                if (st->hoverKind != MH_NONE) {
                    st->hoverKind = MH_NONE;
                    st->hoverIndex = -1;
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
            }
            return 0;
        case WM_SETCURSOR:
            if (LOWORD(lParam) == HTCLIENT && st) {
                POINT pt{};
                GetCursorPos(&pt);
                ScreenToClient(hwnd, &pt);
                const ManagerLayout lo = BuildManagerLayout(hwnd, st);
                const ManagerHit hit = HitManager(lo, *st, pt);
                SetCursor(LoadCursorW(nullptr, IsClickableHit(lo, hit) ? IDC_HAND : IDC_ARROW));
                return TRUE;
            }
            break;
        case WM_LBUTTONDOWN: {
            if (!st) return 0;
            POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            const ManagerLayout lo = BuildManagerLayout(hwnd, st);
            const ManagerHit hit = HitManager(lo, *st, pt);
            if (hit.kind != MH_NONE) {
                HandleManagerHit(hwnd, st, lo, hit);
            }
            return 0;
        }
        case WM_MOUSEWHEEL: {
            if (!st) return 0;
            const ManagerLayout lo = BuildManagerLayout(hwnd, st);
            const int delta = GET_WHEEL_DELTA_WPARAM(wParam);
            st->scroll = std::clamp(st->scroll - static_cast<float>(delta) / 120.0f * (lo.rowH + lo.gap),
                                    0.0f, lo.maxScroll);
            BuildManagerLayout(hwnd, st); // clamp again
            InvalidateRect(hwnd, nullptr, FALSE);
            UpdateHoverFromCursor(hwnd, st);
            return 0;
        }
        case WM_KEYDOWN: {
            if (!st) break;
            const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
            if (wParam == VK_ESCAPE) {
                ManagerHide();
                return 0;
            }
            if (ctrl && wParam == 'N') {
                g_app->OpenEditor(L"");
                return 0;
            }
            const ManagerLayout lo = BuildManagerLayout(hwnd, st);
            if (wParam == VK_PRIOR || wParam == VK_NEXT || wParam == VK_HOME || wParam == VK_END) {
                if (wParam == VK_HOME) st->scroll = 0.0f;
                else if (wParam == VK_END) st->scroll = lo.maxScroll;
                else {
                    const float page = std::max(lo.rowH, lo.viewH - lo.rowH * 0.5f);
                    st->scroll += (wParam == VK_NEXT ? page : -page);
                }
                st->scroll = std::clamp(st->scroll, 0.0f, lo.maxScroll);
                InvalidateRect(hwnd, nullptr, FALSE);
                UpdateHoverFromCursor(hwnd, st);
                return 0;
            }
            break;
        }
        case WM_CLOSE:
            if (g_app && !g_app->exiting) {
                ManagerHide();
                return 0;
            }
            break;
        case WM_DPICHANGED: {
            const RECT* suggested = reinterpret_cast<const RECT*>(lParam);
            if (suggested) {
                SetWindowPos(hwnd, nullptr, suggested->left, suggested->top,
                             suggested->right - suggested->left, suggested->bottom - suggested->top,
                             SWP_NOZORDER | SWP_NOACTIVATE);
            }
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        default:
            break;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

HWND CreateManagerWindow() {
    if (!g_app) return nullptr;
    const int dpi = std::max(96, static_cast<int>(GetDpiForSystem()));
    const DWORD style = WS_OVERLAPPEDWINDOW;
    RECT rc{0, 0, MulDiv(900, dpi, 96), MulDiv(650, dpi, 96)};
    AdjustWindowRectExForDpi(&rc, style, FALSE, 0, dpi);
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;

    RECT work{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    const int margin = MulDiv(20, dpi, 96);
    w = std::min<int>(w, std::max<int>(MulDiv(400, dpi, 96), work.right - work.left - margin * 2));
    h = std::min<int>(h, std::max<int>(MulDiv(320, dpi, 96), work.bottom - work.top - margin * 2));

    const std::wstring caption = std::wstring(kAppName) + i18n::Tr(L" · 提醒管理", L" · Reminder manager");
    HWND hwnd = CreateWindowExW(0, kManagerClass, caption.c_str(), style,
                                CW_USEDEFAULT, CW_USEDEFAULT, w, h, nullptr, nullptr, g_app->hInst, nullptr);
    if (!hwnd) return nullptr;
    if (g_app->iconBig) SendMessageW(hwnd, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(g_app->iconBig));
    if (g_app->iconSmall) SendMessageW(hwnd, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(g_app->iconSmall));
    ui::ApplyLightTitleBar(hwnd);

    RECT wr{};
    GetWindowRect(hwnd, &wr);
    const int ww = wr.right - wr.left;
    const int wh = wr.bottom - wr.top;
    const int x = work.left + ((work.right - work.left) - ww) / 2;
    const int y = work.top + ((work.bottom - work.top) - wh) / 2;
    SetWindowPos(hwnd, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    return hwnd;
}

} // namespace

bool ManagerRegisterClass(HINSTANCE instance) {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW | CS_DBLCLKS;
    wc.lpfnWndProc = ManagerWndProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kManagerClass;
    wc.hbrBackground = nullptr;
    if (RegisterClassExW(&wc)) return true;
    return GetLastError() == ERROR_CLASS_ALREADY_EXISTS;
}

void ManagerShow(const std::wstring& focusId) {
    if (!g_app) return;
    if (!g_app->manager || !IsWindow(g_app->manager)) {
        HWND hwnd = CreateManagerWindow();
        if (!hwnd) return;
        g_app->manager = hwnd;
    }
    HWND hwnd = g_app->manager;
    ManagerState* st = StateOf(hwnd);
    if (st) {
        int desiredFilter = 0;
        bool haveFocus = false;
        if (!focusId.empty()) {
            const Reminder* r = g_app->Find(focusId);
            if (r) {
                desiredFilter = r->completed ? 1 : 0;
                haveFocus = true;
            }
        }
        if (!haveFocus || st->filter != desiredFilter) {
            if (st->filter != desiredFilter) {
                st->filter = desiredFilter;
                st->scroll = 0.0f;
            }
        }
        st->hoverKind = MH_NONE;
        st->hoverIndex = -1;
    }
    ui::ShowForegroundWindow(hwnd);
    g_app->SyncWidgetZOrder();
    InvalidateRect(hwnd, nullptr, FALSE);
}

void ManagerHide() {
    if (!g_app) return;
    if (g_app->editor) {
        SetForegroundWindow(g_app->editor);
        return;
    }
    if (g_app->manager && IsWindow(g_app->manager)) {
        ShowWindow(g_app->manager, SW_HIDE);
    }
    g_app->SyncWidgetZOrder();
}

void ManagerRefresh() {
    if (!g_app) return;
    if (g_app->manager && IsWindow(g_app->manager)) SetWindowTextW(g_app->manager, (std::wstring(kAppName) + i18n::Tr(L" · 提醒管理", L" · Reminder manager")).c_str());
    if (g_app->manager && IsWindow(g_app->manager) && IsWindowVisible(g_app->manager) &&
        !IsIconic(g_app->manager)) {
        ManagerState* st = StateOf(g_app->manager);
        BuildManagerLayout(g_app->manager, st);
        InvalidateRect(g_app->manager, nullptr, FALSE);
    }
}

void ManagerDestroy() {
    if (g_app && g_app->manager && IsWindow(g_app->manager)) {
        DestroyWindow(g_app->manager);
    }
}
