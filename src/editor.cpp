#include "ui.h"
#include "ui_common.h"

#include <commctrl.h>
#include <gdiplus.h>
#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace {

using namespace Gdiplus;

enum EditorControlId : int {
    IDC_TITLE_EDIT = 2001,
    IDC_NOTE_EDIT = 2002,
    IDC_DATE_PICKER = 2003,
    IDC_TIME_PICKER = 2004,
    IDC_UNDATED_CHECK = 2005,
    IDC_QUICK_EDIT = 2006
};

constexpr UINT WM_EDITOR_ENGLISH_CALENDAR = WM_APP + 30;
constexpr UINT WM_EDITOR_QUICK_PARSE = WM_APP + 31;

enum EditorHover : int {
    EH_NONE = 0,
    EH_REPEAT = 1,
    EH_LEAD = 2,
    EH_SAVE = 3,
    EH_CANCEL = 4,
    EH_DATE = 5,
    EH_TIME_UP = 6,
    EH_TIME_DOWN = 7,
    EH_QUICK = 8
};

struct EditorInit {
    std::wstring id;
    Reminder value;
    bool isNew = true;
};

struct EditorState {
    std::wstring editId;
    bool isNew = true;
    int dpi = 96;
    int repeatIndex = 0; // Repeat 枚举的整数值
    int leadMinutes = 15;
    bool undated = false;
    bool filling = true;
    bool dirty = false;
    int hover = EH_NONE;
    bool tracking = false;

    HWND titleEdit = nullptr;
    HWND quickEdit = nullptr;
    HWND noteEdit = nullptr;
    HWND datePicker = nullptr;
    HWND timePicker = nullptr;
    HWND undatedCheck = nullptr;
    HFONT fontInput = nullptr;
    HFONT fontPicker = nullptr;
    HBRUSH fieldBrush = nullptr;
    HBRUSH backgroundBrush = nullptr;
    bool themedDate = false, themedTime = false;
    bool calendarOpen = false;
    bool quickAttempted = false;
    bool quickPending = false;
    bool quickComposing = false;
    model::QuickParseResult quickResult = model::QuickParseResult::Unrecognized;

    bool previewValid = false;
    std::wstring previewError;
    int64_t previewDue = 0;
    int previewRepeat = 0;
    int previewLead = 15;
};

struct EditorLayout {
    int dpi = 96;
    float S = 1.0f;
    float W = 0.0f;
    float H = 0.0f;
    float pad = 0.0f;

    RectF titleField;
    RectF quickField;
    RectF quickBtn;
    RectF undatedCheck;
    RectF dateField;
    RectF timeField;
    RectF repeatField;
    RectF leadField;
    RectF noteField;
    RectF previewBox;
    RectF saveBtn;
    RectF cancelBtn;
};

EditorState* StateOf(HWND hwnd) {
    return reinterpret_cast<EditorState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
}

EditorLayout BuildEditorLayout(HWND hwnd, const EditorState* st) {
    EditorLayout lo;
    RECT rc{};
    GetClientRect(hwnd, &rc);
    lo.dpi = std::max(96, static_cast<int>(GetDpiForWindow(hwnd)));
    lo.S = static_cast<float>(lo.dpi) / 96.0f;
    const float S = lo.S;
    lo.W = static_cast<float>(rc.right - rc.left);
    lo.H = static_cast<float>(rc.bottom - rc.top);
    lo.pad = 30.0f * S;
    const float contentW = lo.W - lo.pad * 2.0f;
    const float right = lo.W - lo.pad;
    const float extra = st && st->isNew ? 80.0f * S : 0.0f;
    if (extra) {
        lo.quickField = RectF(lo.pad, 100.0f * S, contentW - 112.0f * S, 42.0f * S);
        lo.quickBtn = RectF(lo.quickField.GetRight() + 10.0f * S, lo.quickField.Y, 102.0f * S, 42.0f * S);
    }

    lo.titleField = RectF(lo.pad, 113.0f * S + extra, contentW, 42.0f * S);

    const float dateW = 246.0f * S;
    const float timeW = 142.0f * S;
    lo.dateField = RectF(lo.pad, 194.0f * S + extra, dateW, 42.0f * S);
    lo.timeField = RectF(lo.pad + dateW + 16.0f * S, 194.0f * S + extra, timeW, 42.0f * S);
    lo.undatedCheck = RectF(lo.pad + 118.0f * S, lo.dateField.Y - 28.0f * S, 104.0f * S, 26.0f * S);

    const float halfW = (contentW - 14.0f * S) * 0.5f;
    lo.repeatField = RectF(lo.pad, 275.0f * S + extra, halfW, 42.0f * S);
    lo.leadField = RectF(lo.repeatField.X + lo.repeatField.Width + 14.0f * S, 275.0f * S + extra, halfW, 42.0f * S);

    lo.noteField = RectF(lo.pad, 356.0f * S + extra, contentW, 84.0f * S);
    lo.previewBox = RectF(lo.pad, 454.0f * S + extra, contentW, 58.0f * S);

    lo.saveBtn = RectF(right - 136.0f * S, 540.0f * S + extra, 136.0f * S, 42.0f * S);
    lo.cancelBtn = RectF(lo.saveBtn.X - 12.0f * S - 92.0f * S, 540.0f * S + extra, 92.0f * S, 42.0f * S);
    return lo;
}

void UpdateFonts(HWND hwnd, EditorState* st) {
    if (!st) return;
    const int dpi = std::max(96, static_cast<int>(GetDpiForWindow(hwnd)));
    st->dpi = dpi;
    const float S = static_cast<float>(dpi) / 96.0f;
    HFONT oldInput = st->fontInput;
    HFONT oldPicker = st->fontPicker;
    st->fontInput = ui::CreateUiFont(std::max(12, static_cast<int>(std::lround(14.5f * S))));
    st->fontPicker = ui::CreateUiFont(std::max(12, static_cast<int>(std::lround(13.5f * S))));
    if (st->titleEdit) ui::SetControlFont(st->titleEdit, st->fontInput);
    if (st->quickEdit) ui::SetControlFont(st->quickEdit, st->fontInput);
    if (st->noteEdit) ui::SetControlFont(st->noteEdit, st->fontInput);
    if (st->datePicker) {
        ui::SetControlFont(st->datePicker, st->fontPicker);
        DateTime_SetMonthCalFont(st->datePicker, st->fontPicker, TRUE);
    }
    if (st->timePicker) ui::SetControlFont(st->timePicker, st->fontPicker);
    if (st->undatedCheck) ui::SetControlFont(st->undatedCheck, st->fontPicker);
    if (oldInput) DeleteObject(oldInput);
    if (oldPicker) DeleteObject(oldPicker);
}

// Date/time pickers have no ES_CENTER style. Use a measured literal prefix in
// their supported format string, preserving the original editable date/time
// segments, drop-down calendar, spinner, and SYSTEMTIME data API.
void CenterPickerValue(HWND picker, HFONT font, const wchar_t* format, const wchar_t* sample) {
    RECT rc{};
    GetClientRect(picker, &rc);
    HDC dc = GetDC(picker);
    if (!dc || !font) {
        if (dc) ReleaseDC(picker, dc);
        DateTime_SetFormat(picker, format);
        return;
    }
    HGDIOBJ previous = SelectObject(dc, font);
    SIZE text{}, space{};
    const bool measured = GetTextExtentPoint32W(dc, sample, static_cast<int>(wcslen(sample)), &text) &&
                          GetTextExtentPoint32W(dc, L" ", 1, &space) && space.cx > 0;
    SelectObject(dc, previous);
    ReleaseDC(picker, dc);
    if (!measured) {
        DateTime_SetFormat(picker, format);
        return;
    }
    const int dpi = GetDpiForWindow(picker);
    const float left = (rc.right - rc.left - text.cx) * 0.5f - ui::Dp(dpi, 2);
    const int spaces = std::clamp(static_cast<int>(std::lround(left / space.cx)), 0, 64);
    const std::wstring centered = spaces ? L"'" + std::wstring(spaces, L' ') + L"'" + format : std::wstring(format);
    if (!DateTime_SetFormat(picker, centered.c_str())) DateTime_SetFormat(picker, format);
}

// Retain the native date/time value editor (and selection/caret), but expose
// the application's rounded frame and buttons around its inner text region.
// High-contrast mode keeps the complete native controls.
bool ThemePickerFrame(HWND picker, int dpi) {
    HIGHCONTRASTW hc{sizeof(hc)};
    if (SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(hc), &hc, 0) && (hc.dwFlags & HCF_HIGHCONTRASTON)) {
        SetWindowRgn(picker, nullptr, TRUE);
        return false;
    }
    RECT r{};
    GetClientRect(picker, &r);
    HRGN region = CreateRectRgn(ui::Dp(dpi, 5), ui::Dp(dpi, 6),
                                r.right - ui::Dp(dpi, 35), r.bottom - ui::Dp(dpi, 6));
    if (!region) return false;
    if (!SetWindowRgn(picker, region, TRUE)) { DeleteObject(region); return false; }
    return true;
}

void LayoutChildren(HWND hwnd, EditorState* st) {
    if (!st) return;
    const EditorLayout lo = BuildEditorLayout(hwnd, st);
    const float S = lo.S;
    const int titleX = static_cast<int>(lo.titleField.X + 12.0f * S);
    const int titleH = ui::Dp(lo.dpi, 20);
    const int titleY = static_cast<int>(lo.titleField.Y + (lo.titleField.Height - titleH) * 0.5f);
    const int titleW = static_cast<int>(lo.titleField.Width - 24.0f * S);
    if (st->titleEdit) SetWindowPos(st->titleEdit, nullptr, titleX, titleY, titleW, titleH, SWP_NOZORDER | SWP_NOACTIVATE);
    if (st->quickEdit) {
        const RectF& r = lo.quickField;
        SetWindowPos(st->quickEdit, nullptr, static_cast<int>(r.X + 12 * S),
                     static_cast<int>(r.Y + (r.Height - titleH) / 2),
                     static_cast<int>(r.Width - 24 * S), titleH, SWP_NOZORDER | SWP_NOACTIVATE);
    }

    if (st->noteEdit) {
        SetWindowPos(st->noteEdit, nullptr,
                     static_cast<int>(lo.noteField.X + 12.0f * S),
                     static_cast<int>(lo.noteField.Y + 10.0f * S),
                     static_cast<int>(lo.noteField.Width - 24.0f * S),
                     static_cast<int>(lo.noteField.Height - 20.0f * S),
                     SWP_NOZORDER | SWP_NOACTIVATE);
    }
    if (st->datePicker) {
        SetWindowPos(st->datePicker, nullptr,
                     static_cast<int>(lo.dateField.X), static_cast<int>(lo.dateField.Y),
                     static_cast<int>(lo.dateField.Width), static_cast<int>(lo.dateField.Height),
                     SWP_NOZORDER | SWP_NOACTIVATE);
        CenterPickerValue(st->datePicker, st->fontPicker, L"yyyy-MM-dd", L"2000-00-00");
        st->themedDate = ThemePickerFrame(st->datePicker, lo.dpi);
    }
    if (st->timePicker) {
        SetWindowPos(st->timePicker, nullptr,
                     static_cast<int>(lo.timeField.X), static_cast<int>(lo.timeField.Y),
                     static_cast<int>(lo.timeField.Width), static_cast<int>(lo.timeField.Height),
                     SWP_NOZORDER | SWP_NOACTIVATE);
        CenterPickerValue(st->timePicker, st->fontPicker, L"HH:mm", L"00:00");
        st->themedTime = ThemePickerFrame(st->timePicker, lo.dpi);
    }
    if (st->undatedCheck) {
        const RectF& r = lo.undatedCheck;
        SetWindowPos(st->undatedCheck, nullptr, static_cast<int>(r.X), static_cast<int>(r.Y),
                     static_cast<int>(r.Width), static_cast<int>(r.Height), SWP_NOZORDER | SWP_NOACTIVATE);
    }
}

void ApplyDpi(HWND hwnd, EditorState* st) {
    if (!st) return;
    UpdateFonts(hwnd, st);
    LayoutChildren(hwnd, st);
}

std::wstring ReadControlText(HWND control) {
    if (!control) return {};
    const int len = GetWindowTextLengthW(control);
    if (len <= 0) return {};
    std::wstring text(static_cast<size_t>(len) + 1, L'\0');
    const int got = GetWindowTextW(control, text.data(), len + 1);
    text.resize(got > 0 ? static_cast<size_t>(got) : 0);
    return text;
}

int64_t DefaultEditorDue(int64_t now) {
    const int64_t due = now + 3600;
    model::LocalDateTime date{};
    if (!model::LocalFromEpoch(due, date)) return due;
    date.second = 0;
    date.minute += (5 - date.minute % 5) % 5;
    return model::EpochFromLocal(date);
}

bool ReadEditorDate(const EditorState* st, int64_t& dueOut) {
    if (!st->datePicker || !st->timePicker) return false;
    SYSTEMTIME ds{}, ts{};
    if (DateTime_GetSystemtime(st->datePicker, &ds) != GDT_VALID) return false;
    if (DateTime_GetSystemtime(st->timePicker, &ts) != GDT_VALID) return false;
    model::LocalDateTime dt{};
    dt.year = ds.wYear;
    dt.month = ds.wMonth;
    dt.day = ds.wDay;
    dt.hour = ts.wHour;
    dt.minute = ts.wMinute;
    dt.second = 0;
    dueOut = model::EpochFromLocal(dt);
    return true;
}

void UpdateScheduleControls(const EditorState* st) {
    for (HWND picker : {st->datePicker, st->timePicker}) {
        EnableWindow(picker, !st->undated);
        ShowWindow(picker, st->undated ? SW_HIDE : SW_SHOWNA);
    }
}

void UpdatePreview(EditorState* st) {
    if (!st) return;
    if (st->undated) {
        st->previewValid = true;
        return;
    }
    int64_t due = 0;
    if (!ReadEditorDate(st, due)) {
        st->previewValid = false;
        st->previewError = i18n::Tr(L"请选择有效的目标日期和时间。", L"Select a valid date and time.");
        return;
    }
    Reminder temp;
    temp.due = due;
    temp.repeat = static_cast<Repeat>(st->repeatIndex);
    const int64_t now = g_app->Now();
    st->previewRepeat = st->repeatIndex;
    st->previewLead = st->leadMinutes;
    st->previewDue = due;
    st->previewError.clear();

    if (temp.repeat == Repeat::None) {
        if (due <= now) {
            st->previewValid = false;
            st->previewError = i18n::Tr(L"目标时间需要晚于当前时间，请调整后再保存。", L"Choose a future date and time.");
            return;
        }
        st->previewValid = true;
    } else {
        if (!model::NormalizeFutureDue(temp, now)) {
            st->previewValid = false;
            st->previewError = i18n::Tr(L"无法计算下一次提醒时间，请调整日期。", L"Cannot find the next reminder. Change the date.");
            return;
        }
        st->previewDue = temp.due;
        st->previewValid = true;
    }
}

void InvalidateEditor(HWND hwnd) {
    if (hwnd && IsWindow(hwnd)) InvalidateRect(hwnd, nullptr, FALSE);
}

LRESULT CALLBACK ChildKeySubclass(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam,
                                  UINT_PTR idSubclass, DWORD_PTR refData) {
    (void)idSubclass;
    HWND editor = reinterpret_cast<HWND>(refData);
    switch (msg) {
        case WM_IME_STARTCOMPOSITION:
        case WM_IME_ENDCOMPOSITION:
            if (GetDlgCtrlID(hwnd) == IDC_QUICK_EDIT) {
                if (auto* est = StateOf(editor)) est->quickComposing = msg == WM_IME_STARTCOMPOSITION;
            }
            break;
        case WM_SYSKEYDOWN:
        case WM_KEYDOWN: {
            if (i18n::English() && GetDlgCtrlID(hwnd) == IDC_DATE_PICKER &&
                ((msg == WM_KEYDOWN && wParam == VK_F4) || (msg == WM_SYSKEYDOWN && wParam == VK_DOWN))) {
                PostMessageW(editor, WM_EDITOR_ENGLISH_CALENDAR, 0, 0);
                return 0;
            }
            if (msg == WM_SYSKEYDOWN) break;
            const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
            if (wParam == VK_TAB) {
                EditorState* est = StateOf(editor);
                if (est) {
                    HWND order[] = {est->quickEdit, est->titleEdit, est->undatedCheck, est->datePicker, est->timePicker, est->noteEdit};
                    constexpr int count = sizeof(order) / sizeof(order[0]);
                    int cur = -1;
                    for (int i = 0; i < count; ++i) {
                        if (order[i] == hwnd) cur = i;
                    }
                    const int delta = (GetKeyState(VK_SHIFT) & 0x8000) ? -1 : 1;
                    for (int step = 1; step <= count; ++step) {
                        const int idx = (std::max(cur, 0) + delta * step + count) % count;
                        if (order[idx] && IsWindowEnabled(order[idx]) && IsWindowVisible(order[idx])) {
                            SetFocus(order[idx]);
                            return 0;
                        }
                    }
                }
                return 0;
            }
            if (wParam == VK_ESCAPE) {
                PostMessageW(editor, WM_APP_EDITOR_CANCEL, 0, 0);
                return 0;
            }
            if (wParam == VK_RETURN) {
                if (GetDlgCtrlID(hwnd) == IDC_QUICK_EDIT && !ctrl) {
                    if (auto* est = StateOf(editor); est && est->quickComposing) break;
                    PostMessageW(editor, WM_EDITOR_QUICK_PARSE, 0, 0);
                    return 0;
                }
                const bool isNote = (GetDlgCtrlID(hwnd) == IDC_NOTE_EDIT);
                if (!isNote || ctrl) {
                    PostMessageW(editor, WM_APP_EDITOR_SAVE, 0, 0);
                    return 0;
                }
            }
            if (ctrl && (wParam == 'S' || wParam == 's')) {
                PostMessageW(editor, WM_APP_EDITOR_SAVE, 0, 0);
                return 0;
            }
            break;
        }
        case WM_SETFOCUS:
        case WM_KILLFOCUS:
            InvalidateEditor(editor);
            break;
        default:
            break;
    }
    return DefSubclassProc(hwnd, msg, wParam, lParam);
}

void OpenRepeatMenu(HWND hwnd, EditorState* st, const EditorLayout& lo) {
    if (!st) return;
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    for (int i = 0; i < 5; ++i) {
        AppendMenuW(menu, MF_STRING | (st->repeatIndex == i ? MF_CHECKED : 0), static_cast<UINT_PTR>(i + 1), model::RepeatLabel(static_cast<Repeat>(i)).c_str());
    }
    POINT pt{static_cast<LONG>(lo.repeatField.X + 12.0f * lo.S),
             static_cast<LONG>(lo.repeatField.Y + lo.repeatField.Height - 2.0f * lo.S)};
    ClientToScreen(hwnd, &pt);
    const int cmd = ui::ShowPopupMenu(hwnd, menu, pt);
    if (cmd >= 1 && cmd <= 5 && cmd - 1 != st->repeatIndex) {
        st->repeatIndex = cmd - 1;
        st->dirty = true;
        st->hover = EH_NONE;
        UpdatePreview(st);
        InvalidateEditor(hwnd);
    }
}

void OpenLeadMenu(HWND hwnd, EditorState* st, const EditorLayout& lo) {
    if (!st) return;
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    const auto& options = model::LeadOptions();
    for (size_t i = 0; i < options.size(); ++i) {
        AppendMenuW(menu, MF_STRING | (st->leadMinutes == options[i] ? MF_CHECKED : 0),
                    static_cast<UINT_PTR>(i + 1), model::LeadOptionLabel(options[i]).c_str());
    }
    POINT pt{static_cast<LONG>(lo.leadField.X + 12.0f * lo.S),
             static_cast<LONG>(lo.leadField.Y + lo.leadField.Height - 2.0f * lo.S)};
    ClientToScreen(hwnd, &pt);
    const int cmd = ui::ShowPopupMenu(hwnd, menu, pt);
    if (cmd >= 1 && static_cast<size_t>(cmd) <= options.size()) {
        const int value = options[static_cast<size_t>(cmd - 1)];
        if (value != st->leadMinutes) {
            st->leadMinutes = value;
            st->dirty = true;
            st->hover = EH_NONE;
            UpdatePreview(st);
            InvalidateEditor(hwnd);
        }
    }
}

int EditorHit(const EditorLayout& lo, POINT pt, bool undated) {
    if (lo.quickBtn.Width > 0 && ui::HitF(lo.quickBtn, pt)) return EH_QUICK;
    if (!undated) {
        if (ui::HitF(lo.dateField, pt) && pt.x >= lo.dateField.GetRight() - 35 * lo.S) return EH_DATE;
        if (ui::HitF(lo.timeField, pt) && pt.x >= lo.timeField.GetRight() - 35 * lo.S)
            return pt.y < lo.timeField.Y + lo.timeField.Height / 2 ? EH_TIME_UP : EH_TIME_DOWN;
        if (ui::HitF(lo.repeatField, pt)) return EH_REPEAT;
        if (ui::HitF(lo.leadField, pt)) return EH_LEAD;
    }
    if (ui::HitF(lo.saveBtn, pt)) return EH_SAVE;
    if (ui::HitF(lo.cancelBtn, pt)) return EH_CANCEL;
    return EH_NONE;
}

void DrawEditorField(Graphics& g, const RectF& r, float S, bool hovered, bool focused, bool disabled = false) {
    const float radius = 10.0f * S;
    ui::FillRoundRect(g, disabled ? ui::kSurfaceAlt : ui::kField, r, radius);
    COLORREF border = focused ? ui::kAccent : (hovered ? ui::kBorderStrong : ui::kBorder);
    ui::StrokeInsetRoundRect(g, border, r, radius, focused ? 1.5f : 1.0f);
}

void PaintEditor(HWND hwnd, HDC targetDc, EditorState* st) {
    if (!st || !g_app) return;
    ui::PaintBuffered(hwnd, targetDc, [&](Graphics& g) {
        const EditorLayout lo = BuildEditorLayout(hwnd, st);
        const float S = lo.S;
        const float W = lo.W;
        const float H = lo.H;
        HWND focus = GetFocus();
        const int64_t now = g_app->Now();

        ui::FillRect(g, ui::kBg, RectF(0, 0, W, H));

        // Header
        ui::DrawTextAt(g, st->isNew ? i18n::Tr(L"新建提醒", L"New reminder") : i18n::Tr(L"编辑提醒", L"Edit reminder"), lo.pad, 19.0f * S, 430.0f * S, 35.0f * S,
                       24.0f * S, ui::TSBold, ui::kInk);
        ui::DrawTextAt(g, i18n::Tr(L"设置提醒时间，或勾选未定日期记录待办。", L"Set a reminder time, or select No date for a to-do."), lo.pad, 55.0f * S, 520.0f * S, 22.0f * S,
                       12.5f * S, ui::TSRegular, ui::kMuted);
        ui::DrawTextAt(g, i18n::Tr(L"Ctrl+Enter 保存 · Esc 取消", L"Ctrl+Enter Save · Esc Cancel"), W - lo.pad - 240.0f * S, 31.0f * S, 240.0f * S, 24.0f * S,
                       11.0f * S, ui::TSRegular, ui::kFaint, StringAlignmentFar);

        auto label = [&](const wchar_t* text, const RectF& field) {
            ui::DrawTextAt(g, text, field.X, field.Y - 23 * S, field.Width, 20 * S,
                           13.0f * S, ui::TSBold, ui::kInkSoft);
        };
        if (st->isNew) {
            label(i18n::Tr(L"一句话添加提醒", L"Quick entry"), lo.quickField);
            DrawEditorField(g, lo.quickField, S, false, focus == st->quickEdit);
            ui::FillRoundRect(g, st->hover == EH_QUICK ? ui::kAccentSoftHover : ui::kAccentSoft, lo.quickBtn, 10 * S);
            ui::StrokeInsetRoundRect(g, ui::kBorderStrong, lo.quickBtn, 10 * S);
            ui::DrawText(g, i18n::Tr(L"识别", L"Fill fields"), lo.quickBtn, 13 * S, ui::TSBold, ui::kAccentDark, StringAlignmentCenter);
            if (st->quickAttempted) {
                const wchar_t* message = L"";
                COLORREF color = ui::kMuted;
                switch (st->quickResult) {
                    case model::QuickParseResult::Ok:
                        message = i18n::Tr(L"已填入下方表单，请确认后保存。", L"Fields filled. Review them before saving.");
                        color = ui::kAccentDark; break;
                    case model::QuickParseResult::PastTime:
                        message = i18n::Tr(L"时间已经过去，请输入未来的日期和时间。", L"That time has passed. Enter a future date and time.");
                        color = ui::kDanger; break;
                    case model::QuickParseResult::InvalidTitle:
                        message = i18n::Tr(L"请填写有效的事项名称（最多100字）。", L"Enter a valid reminder title (up to 100 characters).");
                        color = ui::kDanger; break;
                    default:
                        message = i18n::Tr(L"未能识别，请检查日期、时间及事项，或清空此栏后手动填写。", L"Could not parse. Edit the sentence, or clear it to enter details manually.");
                        color = ui::kDanger; break;
                }
                ui::DrawTextAt(g, message, lo.pad, 144 * S, W - 2 * lo.pad, 22 * S, 11.5f * S, ui::TSRegular, color);
            }
        }
        label(i18n::Tr(L"提醒事项", L"Reminder"), lo.titleField);
        label(i18n::Tr(L"目标日期与时间", L"Due date/time"), lo.dateField);
        label(i18n::Tr(L"重复", L"Repeat"), lo.repeatField);
        label(i18n::Tr(L"提前提醒", L"Remind before"), lo.leadField);
        label(i18n::Tr(L"备注（可选）", L"Notes (optional)"), lo.noteField);

        // 标题输入框
        DrawEditorField(g, lo.titleField, S, false, focus == st->titleEdit);
        // 日期与时间：保留原生编辑区，外框、日历和微调按钮使用 TableMod 视觉规范。
        DrawEditorField(g, lo.dateField, S, st->hover == EH_DATE, focus == st->datePicker, st->undated);
        DrawEditorField(g, lo.timeField, S, st->hover == EH_TIME_UP || st->hover == EH_TIME_DOWN,
                        focus == st->timePicker, st->undated);
        if (st->undated) {
            for (const RectF& field : {lo.dateField, lo.timeField}) {
                ui::DrawText(g, L"—", field, 13.0f * S, ui::TSRegular, ui::kMuted, StringAlignmentCenter);
            }
        }
        if (!st->undated && st->themedDate) {
            const RectF b(lo.dateField.GetRight() - 33 * S, lo.dateField.Y + 5 * S, 28 * S, lo.dateField.Height - 10 * S);
            ui::FillRoundRect(g, st->hover == EH_DATE ? ui::kAccentSoftHover : ui::kAccentSoft, b, 7 * S);
            const float x = b.X + (b.Width - 16 * S) / 2, y = b.Y + (b.Height - 16 * S) / 2;
            ui::StrokeRoundRect(g, ui::kAccentDark, {x, y + 2 * S, 16 * S, 13 * S}, 3 * S, 1.4f * S);
            ui::DrawLine(g, x + 1 * S, y + 6 * S, x + 15 * S, y + 6 * S, ui::kAccentDark, 1.3f * S);
            ui::DrawLine(g, x + 4 * S, y, x + 4 * S, y + 4 * S, ui::kAccentDark, 1.5f * S);
            ui::DrawLine(g, x + 12 * S, y, x + 12 * S, y + 4 * S, ui::kAccentDark, 1.5f * S);
        }
        if (!st->undated && st->themedTime) {
            const RectF b(lo.timeField.GetRight() - 33 * S, lo.timeField.Y + 5 * S, 28 * S, lo.timeField.Height - 10 * S);
            ui::FillRoundRect(g, ui::kAccentSoft, b, 7 * S);
            for (int i = 0; i < 2; ++i) {
                const RectF half(b.X, b.Y + i * b.Height / 2, b.Width, b.Height / 2);
                if (st->hover == (i ? EH_TIME_DOWN : EH_TIME_UP)) ui::FillRoundRect(g, ui::kAccentSoftHover, half, 5 * S);
                const float cx = half.X + half.Width / 2, cy = half.Y + half.Height / 2;
                const float d = i ? 1.0f : -1.0f;
                ui::DrawLine(g, cx - 4 * S, cy - d * 2 * S, cx, cy + d * 2 * S, ui::kAccentDark, 1.5f * S);
                ui::DrawLine(g, cx, cy + d * 2 * S, cx + 4 * S, cy - d * 2 * S, ui::kAccentDark, 1.5f * S);
            }
            ui::DrawLine(g, b.X + 4 * S, b.Y + b.Height / 2, b.GetRight() - 4 * S, b.Y + b.Height / 2, ui::kBorderStrong, 0.8f * S);
        }

        // 重复 / 提前提醒 自绘下拉框
        auto dropdown = [&](const RectF& r, const std::wstring& value, bool hovered) {
            DrawEditorField(g, r, S, hovered, false, st->undated);
            if (st->undated) {
                ui::DrawText(g, L"—", r, 13.0f * S, ui::TSRegular, ui::kMuted, StringAlignmentCenter);
                return;
            }
            // Keep equal left/right reserves so short selections are centered in the field,
            // with an independent chevron at the right.
            ui::DrawTextAt(g, value, r.X + 35 * S, r.Y, r.Width - 70 * S, r.Height,
                           13.5f * S, ui::TSRegular, ui::kInk, StringAlignmentCenter);
            ui::DrawChevronDown(g, RectF(r.X + r.Width - 30.0f * S, r.Y + 10.0f * S, 15.0f * S, 22.0f * S),
                                hovered ? ui::kAccentDark : ui::kMuted, std::max(1.5f, 1.6f * S));
        };
        int64_t selectedDue = 0;
        ReadEditorDate(st, selectedDue);
        dropdown(lo.repeatField, model::ScheduledRepeatLabel(static_cast<Repeat>(std::clamp(st->repeatIndex, 0, 4)), selectedDue),
                 st->hover == EH_REPEAT);
        dropdown(lo.leadField, model::LeadOptionLabel(st->leadMinutes), st->hover == EH_LEAD);

        // 备注输入框
        DrawEditorField(g, lo.noteField, S, false, focus == st->noteEdit);

        // 预览卡片
        {
            const float radius = 14.0f * S;
            const COLORREF boxColor = st->previewValid ? ui::kAccentSoft : ui::kDangerSoft;
            ui::FillRoundRect(g, boxColor, lo.previewBox, radius);
            const float iconSize = 30.0f * S;
            const RectF icon(lo.previewBox.X + 14.0f * S, lo.previewBox.Y + 14.0f * S, iconSize, iconSize);
            ui::FillRoundRect(g, st->previewValid ? ui::kAccent : ui::kDanger, icon, iconSize * 0.5f);
            ui::DrawClockIcon(g, RectF(icon.X + 7.0f * S, icon.Y + 7.0f * S, 16.0f * S, 16.0f * S),
                              ui::kSurface, std::max(1.4f, 1.6f * S));

            const float tx = icon.X + iconSize + 12.0f * S;
            const float tw = lo.previewBox.X + lo.previewBox.Width - tx - 14.0f * S;
            if (st->undated) {
                ui::DrawTextAt(g, i18n::Tr(L"待办事项 · 未定日期", L"To-do · No date"), tx, lo.previewBox.Y + 8.0f * S, tw, 24.0f * S,
                               13.5f * S, ui::TSBold, ui::kAccentDark);
                ui::DrawTextAt(g, i18n::Tr(L"在桌面挂件和提醒管理中查看。此事项不会弹出提醒。", L"View in widget or manager. No pop-up for this item."),
                               tx, lo.previewBox.Y + 31.0f * S, tw, 20.0f * S, 11.5f * S, ui::TSRegular, ui::kAccentDark);
            } else if (!st->previewValid) {
                ui::DrawTextAt(g, st->previewError.empty() ? i18n::Tr(L"请检查目标时间。", L"Check the due time.") : st->previewError,
                               tx, lo.previewBox.Y + 9.0f * S, tw, 24.0f * S, 13.5f * S, ui::TSBold, ui::kDanger);
                ui::DrawTextAt(g, i18n::Tr(L"修改日期、时间或提前量后，这里会显示实际提醒时间。", L"Change date, time or lead time to preview the reminder."),
                               tx, lo.previewBox.Y + 32.0f * S, tw, 19.0f * S, 11.5f * S, ui::TSRegular, ui::kDanger);
            } else {
                const std::wstring line1 = i18n::English()
                    ? L"Due " + model::FormatFullDateTime(st->previewDue)
                    : L"将在 " + model::FormatFullDateTime(st->previewDue) +
                      (st->previewLead == 0 ? L" 准时提醒" : L" 提醒");
                ui::DrawTextAt(g, line1, tx, lo.previewBox.Y + 8.0f * S, tw, 24.0f * S,
                               13.5f * S, ui::TSBold, ui::kAccentDark);

                const int64_t trigger = st->previewDue - static_cast<int64_t>(st->previewLead) * 60;
                std::wstring line2;
                if (st->previewRepeat != 0) line2 += model::ScheduledRepeatLabel(static_cast<Repeat>(st->previewRepeat), st->previewDue) + L" · ";
                line2 += i18n::English() ? model::LeadLabel(st->previewLead)
                    : (st->previewLead == 0 ? std::wstring(L"到点") : model::LeadLabel(st->previewLead)) + L"提醒";
                line2 += L" · " + model::HumanCountdown(st->previewDue, now);
                if (now >= trigger) line2 += i18n::Tr(L" · 保存后立即提醒", L" · Alerts on save");
                ui::DrawTextAt(g, line2, tx, lo.previewBox.Y + 31.0f * S, tw, 20.0f * S,
                               11.5f * S, ui::TSRegular, ui::kAccentDark, StringAlignmentNear, false, 225);
            }
        }

        // 底部按钮
        {
            const bool hovered = st->hover == EH_CANCEL;
            if (hovered) ui::FillRoundRect(g, ui::kSurfaceAlt, lo.cancelBtn, 21.0f * S);
            ui::StrokeInsetRoundRect(g, ui::kBorderStrong, lo.cancelBtn, 21.0f * S);
            ui::DrawText(g, i18n::Tr(L"取消", L"Cancel"), lo.cancelBtn, 13.0f * S, ui::TSBold,
                         hovered ? ui::kInk : ui::kInkSoft, StringAlignmentCenter);

            const bool hoveredSave = st->hover == EH_SAVE;
            ui::FillRoundRect(g, hoveredSave ? RGB(190, 78, 43) : ui::kAccent, lo.saveBtn, 21.0f * S);
            ui::DrawText(g, i18n::Tr(L"保存提醒", L"Save reminder"), lo.saveBtn, 13.0f * S, ui::TSBold, ui::kSurface, StringAlignmentCenter);
        }
    });
}

void TryCancel(HWND hwnd, EditorState* st) {
    if (!g_app) return;
    if (st && st->dirty) {
        const int result = ui::ShowMessage(hwnd, i18n::Tr(L"放弃尚未保存的修改？", L"Discard unsaved changes?"), kAppName,
                                       MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2);
        if (result != IDYES) return;
    }
    g_app->CloseEditor();
}

void FillEditor(HWND hwnd, EditorState* st, const Reminder& value);

void ApplyQuickEntry(HWND hwnd, EditorState* st) {
    if (!st || !st->quickEdit || !g_app) return;
    Reminder draft;
    st->quickResult = model::ParseQuickReminder(ReadControlText(st->quickEdit), g_app->Now(), draft);
    st->quickAttempted = true;
    if (st->quickResult == model::QuickParseResult::Ok) {
        draft.note = ReadControlText(st->noteEdit);
        FillEditor(hwnd, st, draft);
        st->quickPending = false;
        st->dirty = true;
        SetFocus(st->titleEdit);
    } else {
        SetFocus(st->quickEdit);
    }
    InvalidateEditor(hwnd);
}

void TrySave(HWND hwnd, EditorState* st) {
    if (!g_app || !st) return;
    // An unparsed sentence must never silently save a previous draft.
    if (st->quickEdit && st->quickPending) {
        ApplyQuickEntry(hwnd, st);
        return;
    }
    const std::wstring title = model::Trim(ReadControlText(st->titleEdit));
    if (title.empty()) {
        ui::ShowMessage(hwnd, i18n::Tr(L"请先填写提醒事项。", L"Enter a reminder title first."), i18n::Tr(L"还差一步", L"Title required"), MB_OK | MB_ICONINFORMATION);
        SetFocus(st->titleEdit);
        return;
    }
    Reminder draft;
    draft.title = title;
    draft.note = model::Trim(ReadControlText(st->noteEdit));
    draft.undated = st->undated;
    if (!draft.undated) {
        if (!ReadEditorDate(st, draft.due)) {
            ui::ShowMessage(hwnd, i18n::Tr(L"请选择有效的目标日期和时间。", L"Select a valid date and time."), i18n::Tr(L"日期或时间无效", L"Invalid date or time"), MB_OK | MB_ICONINFORMATION);
            SetFocus(st->datePicker);
            return;
        }
        draft.repeat = static_cast<Repeat>(std::clamp(st->repeatIndex, 0, 4));
        draft.leadMinutes = st->leadMinutes;
        const int64_t now = g_app->Now();
        if (draft.repeat == Repeat::None) {
            if (draft.due <= now) {
                ui::ShowMessage(hwnd, i18n::Tr(L"目标时间需要晚于现在。\n请调整日期或时间。", L"The due time must be in the future.\nChange the date or time."), i18n::Tr(L"时间还没到未来", L"Invalid due time"),
                                MB_OK | MB_ICONINFORMATION);
                SetFocus(st->datePicker);
                return;
            }
        } else if (!model::NormalizeFutureDue(draft, now)) {
            ui::ShowMessage(hwnd, i18n::Tr(L"无法计算下一次提醒时间，请调整日期。", L"Cannot find the next reminder. Change the date."), i18n::Tr(L"日期无效", L"Invalid date"), MB_OK | MB_ICONINFORMATION);
            SetFocus(st->datePicker);
            return;
        }
    }

    if (!g_app->UpsertReminder(st->editId, draft)) {
        ui::ShowMessage(hwnd, i18n::Tr(L"保存失败，请检查填写内容。", L"Save failed. Check the entered details."), i18n::Tr(L"无法保存提醒", L"Cannot save reminder"), MB_OK | MB_ICONWARNING);
        return;
    }

    // 先关闭编辑窗口，再让调度器刷新/补发提醒，避免弹窗被编辑窗口遮挡。
    g_app->CloseEditor();
    g_app->AfterMutation();
}

void FillEditor(HWND hwnd, EditorState* st, const Reminder& value) {
    st->filling = true;
    if (st->titleEdit) SetWindowTextW(st->titleEdit, value.title.c_str());
    if (st->noteEdit) SetWindowTextW(st->noteEdit, value.note.c_str());

    model::LocalDateTime dt{};
    const int64_t pickerDue = value.undated ? DefaultEditorDue(g_app->Now()) : value.due;
    if (model::LocalFromEpoch(pickerDue, dt)) {
        SYSTEMTIME sys{};
        sys.wYear = static_cast<WORD>(dt.year);
        sys.wMonth = static_cast<WORD>(dt.month);
        sys.wDay = static_cast<WORD>(dt.day);
        sys.wHour = static_cast<WORD>(dt.hour);
        sys.wMinute = static_cast<WORD>(dt.minute);
        sys.wSecond = 0;
        sys.wMilliseconds = 0;
        if (st->datePicker) DateTime_SetSystemtime(st->datePicker, GDT_VALID, &sys);
        if (st->timePicker) DateTime_SetSystemtime(st->timePicker, GDT_VALID, &sys);
    }
    st->repeatIndex = static_cast<int>(value.repeat);
    st->leadMinutes = value.undated ? Reminder{}.leadMinutes : value.leadMinutes;
    st->undated = value.undated;
    SendMessageW(st->undatedCheck, BM_SETCHECK, value.undated ? BST_CHECKED : BST_UNCHECKED, 0);
    UpdateScheduleControls(st);
    st->filling = false;
    UpdatePreview(st);
    InvalidateEditor(hwnd);
}

bool CreateEditorControls(HWND hwnd, EditorState* st) {
    if (!g_app || !st) return false;
    HINSTANCE inst = g_app->hInst;
    if (st->isNew) {
        st->quickEdit = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                                        0, 0, 10, 10, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_QUICK_EDIT)),
                                        inst, nullptr);
        if (!st->quickEdit) return false;
        SendMessageW(st->quickEdit, EM_SETLIMITTEXT, 300, 0);
        SendMessageW(st->quickEdit, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(i18n::Tr(
            L"例如：明天提醒我十点交作业", L"e.g. Remind me to submit homework tomorrow at 10 am")));
        SetWindowSubclass(st->quickEdit, ChildKeySubclass, 6, reinterpret_cast<DWORD_PTR>(hwnd));
    }
    st->titleEdit = CreateWindowExW(0, L"EDIT", L"",
                                    WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                                    0, 0, 10, 10, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_TITLE_EDIT)),
                                    inst, nullptr);
    st->noteEdit = CreateWindowExW(0, L"EDIT", L"",
                                   WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN,
                                   0, 0, 10, 10, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_NOTE_EDIT)),
                                   inst, nullptr);
    st->datePicker = CreateWindowExW(0, DATETIMEPICK_CLASSW, L"",
                                     WS_CHILD | WS_VISIBLE | WS_TABSTOP | DTS_SHORTDATECENTURYFORMAT,
                                     0, 0, 10, 10, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_DATE_PICKER)),
                                     inst, nullptr);
    st->timePicker = CreateWindowExW(0, DATETIMEPICK_CLASSW, L"",
                                     WS_CHILD | WS_VISIBLE | WS_TABSTOP | DTS_TIMEFORMAT,
                                     0, 0, 10, 10, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_TIME_PICKER)),
                                     inst, nullptr);
    st->undatedCheck = CreateWindowExW(0, L"BUTTON", i18n::Tr(L"未定日期", L"No date"),
                                       WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX | BS_VCENTER,
                                       0, 0, 10, 10, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_UNDATED_CHECK)),
                                       inst, nullptr);
    if (!st->titleEdit || !st->noteEdit || !st->datePicker || !st->timePicker || !st->undatedCheck) return false;

    st->fieldBrush = CreateSolidBrush(ui::kField);
    st->backgroundBrush = CreateSolidBrush(ui::kBg);

    SendMessageW(st->titleEdit, EM_SETLIMITTEXT, 100, 0);
    SendMessageW(st->noteEdit, EM_SETLIMITTEXT, 500, 0);
    SendMessageW(st->noteEdit, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(1, 1));
    SendMessageW(st->titleEdit, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(i18n::Tr(L"例如：提交周报", L"e.g. Submit weekly report")));

    DateTime_SetFormat(st->datePicker, L"yyyy-MM-dd");
    DateTime_SetFormat(st->timePicker, L"HH:mm");

    SetWindowSubclass(st->titleEdit, ChildKeySubclass, 1, reinterpret_cast<DWORD_PTR>(hwnd));
    SetWindowSubclass(st->noteEdit, ChildKeySubclass, 2, reinterpret_cast<DWORD_PTR>(hwnd));
    SetWindowSubclass(st->datePicker, ChildKeySubclass, 3, reinterpret_cast<DWORD_PTR>(hwnd));
    SetWindowSubclass(st->timePicker, ChildKeySubclass, 4, reinterpret_cast<DWORD_PTR>(hwnd));
    SetWindowSubclass(st->undatedCheck, ChildKeySubclass, 5, reinterpret_cast<DWORD_PTR>(hwnd));
    return true;
}

LRESULT CALLBACK EditorWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    EditorState* st = StateOf(hwnd);
    switch (msg) {
        case WM_CREATE: {
            auto* init = reinterpret_cast<EditorInit*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
            if (!init) return -1;
            auto* created = new EditorState();
            created->editId = init->id;
            created->isNew = init->isNew;
            created->filling = true;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(created));
            if (!CreateEditorControls(hwnd, created)) return -1;
            ApplyDpi(hwnd, created);
            FillEditor(hwnd, created, init->value);
            created->dirty = false;
            SetTimer(hwnd, 1, 20000, nullptr);
            return 0;
        }
        case WM_NCDESTROY: {
            EditorState* old = StateOf(hwnd);
            KillTimer(hwnd, 1);
            if (g_app && g_app->editor == hwnd) {
                g_app->editor = nullptr;
                HWND owner = g_app->manager;
                if (owner && IsWindow(owner)) {
                    EnableWindow(owner, TRUE);
                    if (IsWindowVisible(owner) && !IsIconic(owner)) SetForegroundWindow(owner);
                }
            }
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
            if (old) {
                if (old->fontInput) DeleteObject(old->fontInput);
                if (old->fontPicker) DeleteObject(old->fontPicker);
                if (old->fieldBrush) DeleteObject(old->fieldBrush);
                if (old->backgroundBrush) DeleteObject(old->backgroundBrush);
                delete old;
            }
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC dc = BeginPaint(hwnd, &ps);
            PaintEditor(hwnd, dc, st);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_PRINTCLIENT: {
            PaintEditor(hwnd, reinterpret_cast<HDC>(wParam), st);
            return 0;
        }
        case WM_CTLCOLOREDIT:
        case WM_CTLCOLORBTN:
        case WM_CTLCOLORSTATIC: {
            HDC dc = reinterpret_cast<HDC>(wParam);
            SetTextColor(dc, ui::kInk);
            if (st && reinterpret_cast<HWND>(lParam) == st->undatedCheck && st->backgroundBrush) {
                SetBkColor(dc, ui::kBg);
                return reinterpret_cast<LRESULT>(st->backgroundBrush);
            }
            SetBkColor(dc, ui::kField);
            return reinterpret_cast<LRESULT>(st && st->fieldBrush ? st->fieldBrush : GetStockObject(WHITE_BRUSH));
        }
        case WM_COMMAND: {
            if (!st) break;
            const int id = LOWORD(wParam);
            const int code = HIWORD(wParam);
            if (id == IDC_UNDATED_CHECK && code == BN_CLICKED) {
                st->undated = SendMessageW(st->undatedCheck, BM_GETCHECK, 0, 0) == BST_CHECKED;
                st->dirty = true;
                st->hover = EH_NONE;
                UpdateScheduleControls(st);
                UpdatePreview(st);
                InvalidateEditor(hwnd);
            } else if (code == EN_CHANGE && (id == IDC_TITLE_EDIT || id == IDC_NOTE_EDIT)) {
                if (!st->filling) st->dirty = true;
            } else if (code == EN_CHANGE && id == IDC_QUICK_EDIT && !st->filling) {
                st->quickPending = !model::Trim(ReadControlText(st->quickEdit)).empty();
                st->quickAttempted = false;
                st->dirty = true;
                InvalidateEditor(hwnd);
            }
            return 0;
        }
        case WM_NOTIFY: {
            if (!st) break;
            auto* hdr = reinterpret_cast<NMHDR*>(lParam);
            if (hdr && hdr->hwndFrom == st->datePicker && hdr->code == DTN_DROPDOWN && i18n::English()) {
                PostMessageW(hwnd, WM_EDITOR_ENGLISH_CALENDAR, 0, 0);
                return 0;
            }
            if (hdr && hdr->code == DTN_DATETIMECHANGE) {
                if (!st->filling) {
                    st->dirty = true;
                    UpdatePreview(st);
                    InvalidateEditor(hwnd);
                }
            }
            return 0;
        }
        case WM_TIMER:
            if (wParam == 1 && st) {
                UpdatePreview(st);
                InvalidateEditor(hwnd);
            }
            return 0;
        case WM_MOUSEMOVE: {
            if (!st) return 0;
            POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            const EditorLayout lo = BuildEditorLayout(hwnd, st);
            const int hover = EditorHit(lo, pt, st->undated);
            if (hover != st->hover) {
                st->hover = hover;
                InvalidateEditor(hwnd);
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
                if (st->hover != EH_NONE) {
                    st->hover = EH_NONE;
                    InvalidateEditor(hwnd);
                }
            }
            return 0;
        case WM_SETCURSOR:
            if (LOWORD(lParam) == HTCLIENT && st) {
                POINT pt{};
                GetCursorPos(&pt);
                ScreenToClient(hwnd, &pt);
                const EditorLayout lo = BuildEditorLayout(hwnd, st);
                SetCursor(LoadCursorW(nullptr, EditorHit(lo, pt, st->undated) != EH_NONE ? IDC_HAND : IDC_ARROW));
                return TRUE;
            }
            break;
        case WM_LBUTTONDOWN: {
            if (!st) return 0;
            POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            const EditorLayout lo = BuildEditorLayout(hwnd, st);
            const int hit = EditorHit(lo, pt, st->undated);
            if (hit == EH_DATE && st->themedDate) {
                SetFocus(st->datePicker);
                SendMessageW(st->datePicker, WM_KEYDOWN, VK_F4, 0);
                SendMessageW(st->datePicker, WM_KEYUP, VK_F4, 0);
            } else if ((hit == EH_TIME_UP || hit == EH_TIME_DOWN) && st->themedTime) {
                SetFocus(st->timePicker);
                const WPARAM key = hit == EH_TIME_UP ? VK_UP : VK_DOWN;
                SendMessageW(st->timePicker, WM_KEYDOWN, key, 0);
                SendMessageW(st->timePicker, WM_KEYUP, key, 0);
            } else if (!st->undated && ui::HitF(lo.dateField, pt)) {
                SetFocus(st->datePicker);
            } else if (!st->undated && ui::HitF(lo.timeField, pt)) {
                SetFocus(st->timePicker);
            } else if (hit == EH_QUICK) {
                ApplyQuickEntry(hwnd, st);
            } else if (hit == EH_REPEAT) {
                SetFocus(hwnd);
                st->hover = EH_NONE;
                InvalidateEditor(hwnd);
                OpenRepeatMenu(hwnd, st, lo);
            } else if (hit == EH_LEAD) {
                SetFocus(hwnd);
                st->hover = EH_NONE;
                InvalidateEditor(hwnd);
                OpenLeadMenu(hwnd, st, lo);
            } else if (hit == EH_SAVE) {
                TrySave(hwnd, st);
            } else if (hit == EH_CANCEL) {
                TryCancel(hwnd, st);
            }
            return 0;
        }
        case WM_APP_EDITOR_SAVE:
            if (st) TrySave(hwnd, st);
            return 0;
        case WM_EDITOR_QUICK_PARSE:
            if (st) ApplyQuickEntry(hwnd, st);
            return 0;
        case WM_EDITOR_ENGLISH_CALENDAR:
            if (st && !st->undated && !st->calendarOpen && i18n::English()) {
                st->calendarOpen = true;
                HWND picker = st->datePicker;
                SendMessageW(picker, DTM_CLOSEMONTHCAL, 0, 0);
                OpenEnglishCalendar(hwnd, picker);
                if (IsWindow(hwnd) && StateOf(hwnd) == st) {
                    st->calendarOpen = false;
                    if (IsWindow(picker)) SetFocus(picker);
                }
            }
            return 0;
        case WM_APP_EDITOR_CANCEL:
            if (st) TryCancel(hwnd, st);
            return 0;
        case WM_KEYDOWN: {
            if (!st) break;
            const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
            if (wParam == VK_ESCAPE) {
                TryCancel(hwnd, st);
                return 0;
            }
            if (wParam == VK_TAB) {
                HWND next = (GetKeyState(VK_SHIFT) & 0x8000) ? st->noteEdit : (st->quickEdit ? st->quickEdit : st->titleEdit);
                if (next) SetFocus(next);
                return 0;
            }
            if (wParam == VK_RETURN || (ctrl && (wParam == 'S' || wParam == 's'))) {
                TrySave(hwnd, st);
                return 0;
            }
            break;
        }
        case WM_CLOSE:
            if (st) TryCancel(hwnd, st);
            return 0;
        case WM_DPICHANGED: {
            const RECT* suggested = reinterpret_cast<const RECT*>(lParam);
            if (suggested) {
                SetWindowPos(hwnd, nullptr, suggested->left, suggested->top,
                             suggested->right - suggested->left, suggested->bottom - suggested->top,
                             SWP_NOZORDER | SWP_NOACTIVATE);
            }
            ApplyDpi(hwnd, st);
            InvalidateEditor(hwnd);
            return 0;
        }
        default:
            break;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

HWND CreateEditorWindow(EditorInit& init) {
    if (!g_app) return nullptr;
    const int dpi = g_app->manager && IsWindow(g_app->manager) ? static_cast<int>(GetDpiForWindow(g_app->manager))
                                                               : static_cast<int>(GetDpiForSystem());
    const DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN;
    RECT rc{0, 0, MulDiv(640, dpi, 96), MulDiv(init.isNew ? 692 : 612, dpi, 96)};
    AdjustWindowRectExForDpi(&rc, style, FALSE, 0, dpi);
    const int w = rc.right - rc.left;
    const int h = rc.bottom - rc.top;

    const std::wstring caption = std::wstring(init.isNew ? i18n::Tr(L"新建提醒 · ", L"New reminder · ") : i18n::Tr(L"编辑提醒 · ", L"Edit reminder · ")) + kAppName;
    HWND hwnd = CreateWindowExW(0, kEditorClass, caption.c_str(),
                                style, CW_USEDEFAULT, CW_USEDEFAULT, w, h,
                                g_app->manager, nullptr, g_app->hInst, &init);
    if (!hwnd) return nullptr;

    if (g_app->iconSmall) SendMessageW(hwnd, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(g_app->iconSmall));
    if (g_app->iconBig) SendMessageW(hwnd, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(g_app->iconBig));
    ui::ApplyLightTitleBar(hwnd);

    // 居中到管理窗口（或主显示器工作区）。
    HWND owner = g_app->manager;
    RECT wr{};
    GetWindowRect(hwnd, &wr);
    const int ww = wr.right - wr.left;
    const int wh = wr.bottom - wr.top;
    RECT area{};
    if (owner && IsWindow(owner) && IsWindowVisible(owner)) {
        GetWindowRect(owner, &area);
        HMONITOR mon = MonitorFromWindow(owner, MONITOR_DEFAULTTONEAREST);
        MONITORINFO mi{};
        mi.cbSize = sizeof(mi);
        if (mon && GetMonitorInfoW(mon, &mi)) {
            area = mi.rcWork;
        }
    } else {
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &area, 0);
    }
    const int x = std::clamp<int>(area.left + ((area.right - area.left) - ww) / 2,
                                  area.left, std::max<int>(area.left, area.right - ww));
    const int y = std::clamp<int>(area.top + ((area.bottom - area.top) - wh) / 2,
                                  area.top, std::max<int>(area.top, area.bottom - wh));
    SetWindowPos(hwnd, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    return hwnd;
}

} // namespace

bool EditorRegisterClass(HINSTANCE instance) {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = EditorWndProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kEditorClass;
    wc.hbrBackground = nullptr;
    if (RegisterClassExW(&wc)) return true;
    return GetLastError() == ERROR_CLASS_ALREADY_EXISTS;
}

bool EditorOpen(const std::wstring& editId, std::wstring& error) {
    if (!g_app) return false;
    if (g_app->editor) return true;

    EditorInit init;
    init.id = editId;
    init.isNew = editId.empty();

    if (editId.empty()) {
        init.value = Reminder{};
        init.value.createdAt = g_app->Now();
        init.value.updatedAt = init.value.createdAt;
        // 默认：从现在起一小时后，向上取整到 5 分钟。
        init.value.due = DefaultEditorDue(init.value.createdAt);
    } else {
        const Reminder* existing = g_app->Find(editId);
        if (!existing) {
            error = i18n::Tr(L"没有找到要编辑的提醒，它可能已被删除。", L"Reminder not found. It may have been deleted.");
            return false;
        }
        if (existing->completed) {
            error = i18n::Tr(L"已完成的事项需要先在“已完成”中恢复，再进行编辑。", L"Restore a completed item from Done before editing.");
            return false;
        }
        init.value = *existing;
    }

    HWND hwnd = CreateEditorWindow(init);
    if (!hwnd) {
        error = i18n::Tr(L"无法创建提醒编辑窗口。", L"Could not create the reminder editor.");
        return false;
    }

    g_app->editor = hwnd;
    if (g_app->manager && IsWindow(g_app->manager)) EnableWindow(g_app->manager, FALSE);
    ShowWindow(hwnd, SW_SHOW);
    SetForegroundWindow(hwnd);
    EditorState* st = StateOf(hwnd);
    if (st && st->titleEdit) SetFocus(st->quickEdit ? st->quickEdit : st->titleEdit);
    InvalidateEditor(hwnd);
    return true;
}

void EditorClose() {
    if (g_app && g_app->editor && IsWindow(g_app->editor)) {
        DestroyWindow(g_app->editor);
    }
}

void EditorDestroy() {
    EditorClose();
}

void EditorRefreshPreview() {
    if (!g_app || !g_app->editor || !IsWindow(g_app->editor)) return;
    EditorState* st = StateOf(g_app->editor);
    if (!st) return;
    UpdatePreview(st);
    InvalidateEditor(g_app->editor);
}

void EditorRefreshFont() {
    if (!g_app || !g_app->editor || !IsWindow(g_app->editor)) return;
    EditorState* st = StateOf(g_app->editor);
    if (!st) return;
    const bool filling = st->filling;
    st->filling = true;
    ApplyDpi(g_app->editor, st);
    SetWindowTextW(g_app->editor, (std::wstring(st->isNew ? i18n::Tr(L"新建提醒 · ", L"New reminder · ") : i18n::Tr(L"编辑提醒 · ", L"Edit reminder · ")) + kAppName).c_str());
    SetWindowTextW(st->undatedCheck, i18n::Tr(L"未定日期", L"No date"));
    SendMessageW(st->titleEdit, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(i18n::Tr(L"例如：提交周报", L"e.g. Submit weekly report")));
    if (st->quickEdit) SendMessageW(st->quickEdit, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(i18n::Tr(
        L"例如：明天提醒我十点交作业", L"e.g. Remind me to submit homework tomorrow at 10 am")));
    st->filling = filling;
    UpdatePreview(st);
    InvalidateEditor(g_app->editor);
}
