#include "ui_common.h"
#include "resource.h"
#include <commctrl.h>
#include <algorithm>

namespace {
constexpr int kPrevYear = 3101, kPrev = 3102, kNext = 3103, kNextYear = 3104;
constexpr int kMonth = 3105, kToday = 3106, kWeekFirst = 3120, kDayFirst = 3200;
constexpr int kWidth = 246, kHeight = 245;

struct CalendarState {
    HWND picker;
    SYSTEMTIME selected{};
    SYSTEMTIME today{};
    int year = 0, month = 0, offset = 0, count = 0;
    int dpi = 96;
    HFONT font = nullptr;
    HBRUSH background = nullptr;
    bool highContrast = false;
    SYSTEMTIME result{};
    ~CalendarState() { if (font) DeleteObject(font); if (background) DeleteObject(background); }
};

int DaysInMonth(int year, int month) {
    constexpr int days[] = {31,28,31,30,31,30,31,31,30,31,30,31};
    return days[month - 1] + (month == 2 && (year % 4 == 0 && (year % 100 != 0 || year % 400 == 0)));
}

int DayOfWeek(int year, int month) {
    SYSTEMTIME date{};
    date.wYear = static_cast<WORD>(year);
    date.wMonth = static_cast<WORD>(month);
    date.wDay = 1;
    FILETIME ft{};
    if (SystemTimeToFileTime(&date, &ft) && FileTimeToSystemTime(&ft, &date)) return date.wDayOfWeek;
    return 0;
}

void Refresh(HWND dlg, CalendarState& st) {
    i18n::ScopedLanguage language(UiLanguage::English);
    st.offset = DayOfWeek(st.year, st.month);
    st.count = DaysInMonth(st.year, st.month);
    SetDlgItemTextW(dlg, kMonth, (model::MonthLabel(st.month) + L" " + std::to_wstring(st.year)).c_str());
    for (int i = 0; i < 42; ++i) {
        const int day = i - st.offset + 1;
        HWND button = GetDlgItem(dlg, kDayFirst + i);
        const bool valid = day >= 1 && day <= st.count;
        SetWindowTextW(button, valid ? std::to_wstring(day).c_str() : L"");
        EnableWindow(button, valid);
        ShowWindow(button, valid ? SW_SHOWNA : SW_HIDE);
        InvalidateRect(button, nullptr, TRUE);
    }
    EnableWindow(GetDlgItem(dlg, kPrev), st.year > 1601 || st.month > 1);
    EnableWindow(GetDlgItem(dlg, kNext), st.year < 9999 || st.month < 12);
    EnableWindow(GetDlgItem(dlg, kPrevYear), st.year > 1601);
    EnableWindow(GetDlgItem(dlg, kNextYear), st.year < 9999);
    InvalidateRect(dlg, nullptr, TRUE);
}

void MoveMonth(HWND dlg, CalendarState& st, int delta) {
    const int serial = std::clamp(st.year * 12 + st.month - 1 + delta, 1601 * 12, 9999 * 12 + 11);
    st.year = serial / 12;
    st.month = serial % 12 + 1;
    Refresh(dlg, st);
}

INT_PTR CALLBACK CalendarProc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp) {
    auto* st = reinterpret_cast<CalendarState*>(GetWindowLongPtrW(dlg, DWLP_USER));
    if (msg == WM_INITDIALOG) {
        i18n::ScopedLanguage language(UiLanguage::English);
        st = reinterpret_cast<CalendarState*>(lp);
        SetWindowLongPtrW(dlg, DWLP_USER, lp);
        st->dpi = GetDpiForWindow(st->picker);
        st->font = ui::CreateUiFont(ui::Dp(st->dpi, 13));
        HIGHCONTRASTW hc{sizeof(hc)};
        st->highContrast = SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(hc), &hc, 0) && (hc.dwFlags & HCF_HIGHCONTRASTON);
        st->background = CreateSolidBrush(st->highContrast ? GetSysColor(COLOR_WINDOW) : ui::kBg);
        const auto px = [&](int x) { return ui::Dp(st->dpi, x); };
        RECT box{}, frame{0, 0, px(kWidth), px(kHeight)};
        GetWindowRect(st->picker, &box);
        AdjustWindowRectExForDpi(&frame, GetWindowLongW(dlg, GWL_STYLE), FALSE, GetWindowLongW(dlg, GWL_EXSTYLE), st->dpi);
        MONITORINFO mi{sizeof(mi)};
        GetMonitorInfoW(MonitorFromRect(&box, MONITOR_DEFAULTTONEAREST), &mi);
        const int w = frame.right-frame.left, h = frame.bottom-frame.top;
        const int x = std::clamp<int>(box.left, mi.rcWork.left, std::max<int>(mi.rcWork.left, mi.rcWork.right-w));
        const int y = std::clamp<int>(box.bottom + h <= mi.rcWork.bottom ? box.bottom : box.top-h, mi.rcWork.top,
                                      std::max<int>(mi.rcWork.top, mi.rcWork.bottom-h));
        SetWindowPos(dlg, nullptr, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
        auto make = [&](int id, const wchar_t* label, int x0, int y0, int width, int height, bool button) {
            const DWORD style = WS_CHILD | WS_VISIBLE | (button ? WS_TABSTOP | BS_OWNERDRAW : SS_CENTER | SS_CENTERIMAGE);
            HWND control = CreateWindowExW(0, button ? L"BUTTON" : L"STATIC", label, style,
                px(x0), px(y0), px(width), px(height), dlg, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
                GetModuleHandleW(nullptr), nullptr);
            ui::SetControlFont(control, st->font);
        };
        make(kPrevYear, L"<<", 6, 7, 32, 29, true);
        make(kPrev, L"<", 40, 7, 27, 29, true);
        make(kMonth, L"", 69, 7, 108, 29, false);
        make(kNext, L">", 179, 7, 27, 29, true);
        make(kNextYear, L">>", 208, 7, 32, 29, true);
        for (int col = 0; col < 7; ++col)
            make(kWeekFirst + col, model::WeekdayLabel(col).c_str(), 6 + 34*col, 38, 30, 23, false);
        for (int i = 0; i < 42; ++i) make(kDayFirst+i, L"", 6+34*(i%7), 62+24*(i/7), 30, 23, true);
        make(kToday, L"Today", 8, 211, 110, 27, true);
        make(IDCANCEL, L"Cancel", 128, 211, 110, 27, true);
        Refresh(dlg, *st);
        SetFocus(GetDlgItem(dlg, kDayFirst + st->offset + st->selected.wDay - 1));
        return FALSE;
    }
    if (!st) return FALSE;
    if (msg == WM_ERASEBKGND || msg == WM_CTLCOLORDLG || msg == WM_CTLCOLORSTATIC) {
        HDC dc = reinterpret_cast<HDC>(wp);
        const COLORREF bg = st->highContrast ? GetSysColor(COLOR_WINDOW) : ui::kBg;
        if (msg == WM_ERASEBKGND) {
            RECT r{}; GetClientRect(dlg, &r);
            HBRUSH brush = CreateSolidBrush(bg); FillRect(dc, &r, brush); DeleteObject(brush);
            return TRUE;
        }
        SetBkMode(dc, OPAQUE);
        SetBkColor(dc, bg);
        SetTextColor(dc, st->highContrast ? GetSysColor(COLOR_WINDOWTEXT) : ui::kInk);
        return reinterpret_cast<INT_PTR>(st->background);
    }
    if (msg == WM_DRAWITEM) {
        const auto& item = *reinterpret_cast<DRAWITEMSTRUCT*>(lp);
        const bool day = item.CtlID >= kDayFirst && item.CtlID < kDayFirst+42;
        const bool selected = day && st->year == st->selected.wYear && st->month == st->selected.wMonth &&
            static_cast<int>(item.CtlID)-kDayFirst-st->offset+1 == st->selected.wDay;
        ui::PaintBuffered(item.hwndItem, item.hDC, [&](Gdiplus::Graphics& g) {
            const COLORREF bg = st->highContrast ? GetSysColor(COLOR_WINDOW) : ui::kBg;
            const COLORREF ink = st->highContrast ? GetSysColor(COLOR_WINDOWTEXT) : ui::kInk;
            g.Clear(ui::C(bg));
            auto rect = ui::RectFOf(item.rcItem);
            const float sc = st->dpi/96.f;
            rect.Inflate(-sc, -sc);
            const bool active = selected || (item.itemState & ODS_SELECTED);
            const COLORREF fill = st->highContrast ? GetSysColor(active ? COLOR_HIGHLIGHT : COLOR_WINDOW) :
                active ? ui::kAccent : day ? ui::kSurface : ui::kSurfaceAlt;
            ui::FillRoundRect(g, fill, rect, 5*sc);
            if (item.itemState & ODS_FOCUS) ui::StrokeInsetRoundRect(g, st->highContrast ? ink : ui::kAccentDark, rect, 5*sc, sc);
            wchar_t label[32]{};
            GetWindowTextW(item.hwndItem, label, ARRAYSIZE(label));
            const COLORREF fg = (item.itemState & ODS_DISABLED) ? GetSysColor(COLOR_GRAYTEXT) :
                active ? (st->highContrast ? GetSysColor(COLOR_HIGHLIGHTTEXT) : ui::kSurface) : ink;
            ui::DrawText(g, label, rect, 12*sc, selected ? ui::TSBold : ui::TSRegular, fg, Gdiplus::StringAlignmentCenter);
        });
        return TRUE;
    }
    if (msg == WM_COMMAND) {
        const int id = LOWORD(wp);
        if (id == IDCANCEL) { EndDialog(dlg, IDCANCEL); return TRUE; }
        if (id == kPrevYear || id == kPrev || id == kNext || id == kNextYear) {
            MoveMonth(dlg, *st, id == kPrevYear ? -12 : id == kPrev ? -1 : id == kNext ? 1 : 12);
            return TRUE;
        }
        const int date = id-kDayFirst-st->offset+1;
        if (id == kToday || (id >= kDayFirst && id < kDayFirst+42 && date >= 1 && date <= st->count)) {
            st->result = st->selected;
            st->result.wYear = static_cast<WORD>(id == kToday ? st->today.wYear : st->year);
            st->result.wMonth = static_cast<WORD>(id == kToday ? st->today.wMonth : st->month);
            st->result.wDay = static_cast<WORD>(id == kToday ? st->today.wDay : date);
            FILETIME ft{};
            if (SystemTimeToFileTime(&st->result, &ft)) FileTimeToSystemTime(&ft, &st->result);
            EndDialog(dlg, IDOK);
            return TRUE;
        }
    }
    if (msg == WM_CLOSE) { EndDialog(dlg, IDCANCEL); return TRUE; }
    return FALSE;
}
}

// Keep the existing date field and SYSTEMTIME editing intact. The English
// drop-down is app-owned so it cannot inherit a Chinese Windows calendar.
void OpenEnglishCalendar(HWND owner, HWND picker) {
    CalendarState st{picker};
    GetLocalTime(&st.today);
    if (DateTime_GetSystemtime(picker, &st.selected) != GDT_VALID) st.selected = st.today;
    st.year = st.selected.wYear;
    st.month = st.selected.wMonth;
    if (DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDD_ENGLISH_CALENDAR), owner, CalendarProc,
                       reinterpret_cast<LPARAM>(&st)) == IDOK && IsWindow(picker)) {
        DateTime_SetSystemtime(picker, GDT_VALID, &st.result);
    }
}

