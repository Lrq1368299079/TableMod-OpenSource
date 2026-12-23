#include "ui.h"
#include "ui_common.h"
#include "resource.h"

#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <string>

namespace {

using namespace Gdiplus;
using Appearance = WidgetAppearance;

constexpr int kWidth = 728, kHeight = 580;

struct Field {
    int id;
    int Appearance::*member;
    const wchar_t* name;
    int low, high;
    RectF box;
    RectF slider;
};

const Field fields[] = {
    {IDC_WIDGET_RADIUS, &Appearance::radius, L"圆角半径", 0, Appearance::maxRadius,
        {260, 148, 76, 36}, {38, 162, 196, 8}},
    {IDC_BG_RED, &Appearance::red, L"R", 0, 255, {260, 266, 76, 36}, {64, 280, 170, 8}},
    {IDC_BG_GREEN, &Appearance::green, L"G", 0, 255, {260, 314, 76, 36}, {64, 328, 170, 8}},
    {IDC_BG_BLUE, &Appearance::blue, L"B", 0, 255, {260, 362, 76, 36}, {64, 376, 170, 8}}
};

struct AppearanceState {
    Appearance draft;
    float scale = 1;
    HFONT font = nullptr;
    HBRUSH background = CreateSolidBrush(ui::kBg);
    const Field* dragging = nullptr;
    int invalid = 0;
    std::wstring error;
    bool filling = false;

    ~AppearanceState() {
        if (font) DeleteObject(font);
        if (background) DeleteObject(background);
    }
};

COLORREF Background(const Appearance& a) {
    return RGB(a.red, a.green, a.blue);
}

int CurrentHeight(const Appearance& a) {
    return a.height ? a.height : WidgetAutoHeight(g_app->ActiveCount());
}

void Layout(HWND hwnd, AppearanceState& st, const RECT* suggested = nullptr) {
    const int dpi = GetDpiForWindow(hwnd);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    HMONITOR monitor = suggested ? MonitorFromRect(suggested, MONITOR_DEFAULTTONEAREST)
                                 : MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
    GetMonitorInfoW(monitor, &mi);
    const RECT& work = mi.rcWork;
    RECT frame{};
    AdjustWindowRectExForDpi(&frame, GetWindowLongW(hwnd, GWL_STYLE), FALSE,
                            GetWindowLongW(hwnd, GWL_EXSTYLE), dpi);
    const int borderW = frame.right - frame.left, borderH = frame.bottom - frame.top;
    const int workW = work.right - work.left, workH = work.bottom - work.top;
    st.scale = std::min({dpi / 96.0f, (workW - borderW) / float(kWidth), (workH - borderH) / float(kHeight)});
    const auto px = [&](float dip) { return static_cast<int>(std::lround(dip * st.scale)); };
    const int w = px(kWidth) + borderW, h = px(kHeight) + borderH;
    const int x = suggested ? suggested->left : work.left + (workW - w) / 2;
    const int y = suggested ? suggested->top : work.top + (workH - h) / 2;
    SetWindowPos(hwnd, nullptr, std::clamp<int>(x, work.left, work.right - w),
                 std::clamp<int>(y, work.top, work.bottom - h), w, h, SWP_NOACTIVATE | SWP_NOZORDER);

    HFONT font = ui::CreateUiFont(px(14));
    auto place = [&](int id, float left, float top, float width, float height) {
        HWND control = GetDlgItem(hwnd, id);
        ui::SetControlFont(control, font);
        MoveWindow(control, px(left), px(top), px(width), px(height), TRUE);
    };
    for (const auto& f : fields) {
        const RectF& r = f.box;
        const float inset = 6.0f;
        const bool radius = f.id == IDC_WIDGET_RADIUS;
        const float unit = radius ? 22.0f : 0.0f;
        place(f.id, r.X + inset - (radius ? 2.0f : 0.0f), r.Y + r.Height / 2 - 10, r.Width - inset * 2 - unit, 21);
    }
    place(IDC_AUTO_HEIGHT, 248, 24, 88, 26);
    place(IDC_UI_FONT, 124, 414, 212, 38);
    place(IDC_RESET_APPEARANCE, 24, 514, 90, 40);
    place(IDCANCEL, 472, 514, 96, 40);
    place(IDOK, 580, 514, 120, 40);
    if (st.font) DeleteObject(st.font);
    st.font = font;
    InvalidateRect(hwnd, nullptr, FALSE);
}

void ReadFields(HWND hwnd, AppearanceState& st) {
    if (st.filling) return;
    const bool automatic = IsDlgButtonChecked(hwnd, IDC_AUTO_HEIGHT) == BST_CHECKED;
    if (automatic) st.draft.height = 0;
    else if (!st.draft.height) st.draft.height = WidgetAutoHeight(g_app->ActiveCount());
    st.invalid = 0;
    st.error.clear();
    for (const auto& f : fields) {
        wchar_t text[12]{};
        GetDlgItemTextW(hwnd, f.id, text, ARRAYSIZE(text));
        int value = 0;
        bool valid = *text != 0;
        for (wchar_t ch : std::wstring_view(text)) {
            if (ch < L'0' || ch > L'9' || value > f.high) {
                valid = false;
                break;
            }
            value = value * 10 + ch - L'0';
        }
        if (valid && value >= f.low && value <= f.high) {
            st.draft.*(f.member) = value;
        } else if (!st.invalid) {
            st.invalid = f.id;
            st.error = std::wstring(f.name) + L"应为 " + std::to_wstring(f.low) +
                       L" 到 " + std::to_wstring(f.high) + L" 之间的整数";
        }
    }
    InvalidateRect(hwnd, nullptr, FALSE);
}

void UpdateFontLabel(HWND hwnd, const AppearanceState& st) {
    std::wstring label = st.draft.fontFamily;
    for (const auto& f : ui::AvailableFonts()) if (f.family == st.draft.fontFamily) { label = f.label; break; }
    SetDlgItemTextW(hwnd, IDC_UI_FONT, label.c_str());
    InvalidateRect(GetDlgItem(hwnd, IDC_UI_FONT), nullptr, TRUE);
}

void ChooseDraftFont(HWND hwnd, AppearanceState& st, size_t index) {
    const auto& fonts = ui::AvailableFonts();
    if (index >= fonts.size()) return;
    st.draft.fontFamily = fonts[index].family;
    UpdateFontLabel(hwnd, st);
    InvalidateRect(hwnd, nullptr, FALSE);
}

void OpenFontMenu(HWND hwnd, AppearanceState& st) {
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    const auto& fonts = ui::AvailableFonts();
    for (size_t i = 0; i < fonts.size(); ++i) {
        AppendMenuW(menu, MF_STRING | (st.draft.fontFamily == fonts[i].family ? MF_CHECKED : 0),
                    static_cast<UINT_PTR>(CMD_UI_FONT_FIRST + i), fonts[i].label.c_str());
    }
    RECT box{};
    GetWindowRect(GetDlgItem(hwnd, IDC_UI_FONT), &box);
    const int command = ui::ShowPopupMenu(hwnd, menu, {box.left, box.bottom});
    if (command >= CMD_UI_FONT_FIRST) ChooseDraftFont(hwnd, st, static_cast<size_t>(command - CMD_UI_FONT_FIRST));
}

void FillFields(HWND hwnd, AppearanceState& st, const Appearance& a) {
    st.filling = true;
    st.draft = a;
    st.draft.fontFamily = ui::ResolveFont(a.fontFamily);
    UpdateFontLabel(hwnd, st);
    CheckDlgButton(hwnd, IDC_AUTO_HEIGHT, a.height ? BST_UNCHECKED : BST_CHECKED);
    for (const auto& f : fields) {
        SetDlgItemInt(hwnd, f.id, a.*(f.member), FALSE);
    }
    st.filling = false;
    ReadFields(hwnd, st);
}

void DrawSlider(Graphics& g, const Field& f, const Appearance& a, bool dragging) {
    const RectF& r = f.slider;
    const float x = r.X + r.Width * (a.*(f.member)) / f.high;
    const float y = r.Y + r.Height / 2;
    COLORREF knob = ui::kAccent;
    if (f.id == IDC_WIDGET_RADIUS) {
        ui::FillRoundRect(g, ui::kBorder, r, 4);
        if (x > r.X) ui::FillRoundRect(g, ui::kAccent, RectF(r.X, r.Y, x - r.X, r.Height), 4);
    } else {
        Appearance low = a, high = a;
        low.*(f.member) = 0;
        high.*(f.member) = 255;
        LinearGradientBrush gradient(r, ui::C(Background(low)), ui::C(Background(high)), LinearGradientModeHorizontal);
        ui::FillRoundRect(g, gradient, r, 4);
        ui::StrokeRoundRect(g, ui::kInk, r, 4, 1, 32);
        knob = Background(a);
        ui::DrawTextAt(g, f.name, 28, f.box.Y, 26, f.box.Height, 14, ui::TSBold, ui::kInkSoft);
    }
    if (dragging) ui::FillRoundRect(g, ui::kInk, RectF(x - 13, y - 13, 26, 26), 13, 24);
    ui::FillRoundRect(g, ui::kField, RectF(x - 9, y - 9, 18, 18), 9);
    ui::StrokeRoundRect(g, ui::kShadow, RectF(x - 9, y - 9, 18, 18), 9, 1, 110);
    ui::FillRoundRect(g, knob, RectF(x - 6, y - 6, 12, 12), 6);
}

void Paint(HWND hwnd, HDC dc, const AppearanceState& st) {
    ui::PaintBuffered(hwnd, dc, [&](Graphics& g) {
        g.Clear(ui::C(ui::kBg));
        g.ScaleTransform(st.scale, st.scale);
        const auto& a = st.draft;
        ui::DrawTextAt(g, L"窗口大小", 28, 22, 180, 28, 16, ui::TSBold, ui::kInk);
        ui::DrawTextAt(g, L"拖动桌面挂件边缘或角落调整大小。", 28, 57, 308, 23, 13, ui::TSRegular, ui::kInkSoft);
        ui::DrawTextAt(g, L"上下拉伸后自动切换为固定高度。", 28, 80, 308, 23, 12, ui::TSRegular, ui::kMuted);
        ui::DrawTextAt(g, L"圆角半径", 28, 116, 140, 28, 16, ui::TSBold, ui::kInk);
        ui::DrawTextAt(g, L"0 – " + std::to_wstring(a.maxRadius) + L" px", 200, 116, 136, 28,
                       12, ui::TSRegular, ui::kMuted, StringAlignmentFar);
        ui::DrawLine(g, 28, 206, 336, 206, ui::kBorder);
        ui::DrawTextAt(g, L"背景颜色", 28, 222, 110, 30, 16, ui::TSBold, ui::kInk);
        wchar_t hex[12]{};
        swprintf_s(hex, L"#%02X%02X%02X", a.red, a.green, a.blue);
        ui::FillRoundRect(g, Background(a), RectF(235, 226, 24, 22), 6);
        ui::StrokeRoundRect(g, ui::kInk, RectF(235, 226, 24, 22), 6, 1, 45);
        ui::DrawTextAt(g, hex, 264, 222, 72, 30, 13, ui::TSBold, ui::kInkSoft, StringAlignmentFar);

        for (const auto& f : fields) {
            const RectF& r = f.box;
            const bool focus = GetFocus() == GetDlgItem(hwnd, f.id);
            const COLORREF border = f.id == st.invalid ? ui::kDanger : focus ? ui::kAccent : ui::kBorder;
            ui::FillRoundRect(g, ui::kField, r, 10);
            ui::StrokeInsetRoundRect(g, border, r, 10, focus ? 1.5f : 1);
            if (f.id == IDC_WIDGET_RADIUS) {
                ui::DrawTextAt(g, L"px", r.GetRight() - 29, r.Y, 25, r.Height, 12, ui::TSRegular, ui::kMuted);
            }
            if (f.slider.Width > 0) DrawSlider(g, f, a, st.dragging == &f);
        }

        ui::DrawLine(g, 28, 406, 336, 406, ui::kBorder);
        ui::DrawTextAt(g, L"应用字体", 28, 414, 92, 38, 16, ui::TSBold, ui::kInk);
        const RectF panel(364, 24, 336, 450);
        LinearGradientBrush background(panel, ui::C(RGB(234, 231, 223)), ui::C(RGB(221, 218, 211)), 75.0f);
        ui::FillRoundRect(g, background, panel, 18);
        const SIZE size = DrawWidgetPreview(g, RectF(382, 72, 300, 380), a);
        const bool limited = size.cx != a.width || size.cy != CurrentHeight(a);
        ui::DrawTextAt(g, limited ? L"预览 · 已适配屏幕" : L"挂件预览", 382, 37, 152, 24, 13, ui::TSBold, ui::kInkSoft);
        const std::wstring dimensions = std::to_wstring(size.cx) + L" × " + std::to_wstring(size.cy) + L" px";
        ui::DrawTextAt(g, dimensions, 504, 37, 178, 24, 12, ui::TSRegular, ui::kInkSoft, StringAlignmentFar);
        ui::DrawTextAt(g, st.error, 28, 472, 650, 30, 12, ui::TSBold, ui::kDanger);
    });
}

void DrawButton(const DRAWITEMSTRUCT& item, float scale) {
    ui::PaintBuffered(item.hwndItem, item.hDC, [&](Graphics& g) {
        g.Clear(ui::C(ui::kBg));
        const bool primary = item.CtlID == IDOK;
        const bool pressed = (item.itemState & ODS_SELECTED) != 0;
        const bool focused = (item.itemState & ODS_FOCUS) != 0;
        RectF r = ui::RectFOf(item.rcItem);
        r.Inflate(-scale, -scale);
        if (item.CtlID == IDC_UI_FONT) {
            ui::FillRoundRect(g, pressed ? ui::kSurfaceHover : ui::kField, r, 10 * scale);
            ui::StrokeInsetRoundRect(g, focused ? ui::kAccent : ui::kBorder, r, 10 * scale, focused ? 1.5f * scale : scale);
            wchar_t label[96]{};
            GetWindowTextW(item.hwndItem, label, ARRAYSIZE(label));
            ui::DrawTextAt(g, label, r.X + 31 * scale, r.Y, r.Width - 62 * scale, r.Height,
                           13.5f * scale, ui::TSRegular, ui::kInk, StringAlignmentCenter);
            ui::DrawChevronDown(g, {r.GetRight() - 27 * scale, r.Y + (r.Height - 16 * scale) / 2, 16 * scale, 16 * scale},
                                ui::kAccentDark, 1.6f * scale);
            return;
        }
        if (primary || pressed) {
            ui::FillRoundRect(g, primary ? (pressed ? ui::kAccentDark : ui::kAccent) : ui::kSurfaceAlt, r, r.Height / 2);
        }
        if (focused || item.CtlID == IDCANCEL) {
            ui::StrokeInsetRoundRect(g, focused ? ui::kAccentDark : ui::kBorderStrong, r, r.Height / 2, scale);
        }
        wchar_t label[32]{};
        GetWindowTextW(item.hwndItem, label, ARRAYSIZE(label));
        ui::DrawText(g, label, r, 13.5f * scale, primary ? ui::TSBold : ui::TSRegular,
                     primary ? ui::kSurface : ui::kInkSoft, StringAlignmentCenter);
    });
}

void Slide(HWND hwnd, const Field& f, float x) {
    const float t = std::clamp((x - f.slider.X) / f.slider.Width, 0.0f, 1.0f);
    const int value = static_cast<int>(std::lround(f.high * t));
    SetDlgItemInt(hwnd, f.id, value, FALSE);
}

const Field* SliderAt(float x, float y) {
    for (const auto& f : fields) {
        if (!f.slider.Width) continue;
        RectF hit = f.slider;
        hit.Inflate(10, 10);
        if (hit.Contains(x, y)) return &f;
    }
    return nullptr;
}

void Save(HWND hwnd, AppearanceState& st) {
    ReadFields(hwnd, st);
    if (st.invalid) {
        HWND edit = GetDlgItem(hwnd, st.invalid);
        SetFocus(edit);
        SendMessageW(edit, EM_SETSEL, 0, -1);
        return;
    }
    auto& s = g_app->data.settings;
    const Settings before = s;
    s.appearance = st.draft;
    // 调整大小可能使挂件位置变动，两者一起落盘。
    WidgetRefresh(false);
    if (!g_app->SaveState()) {
        s.appearance = before.appearance;
        s.widgetX = before.widgetX;
        s.widgetY = before.widgetY;
        s.widgetPosSet = before.widgetPosSet;
        WidgetRefresh(false);
        st.error = L"保存失败，请检查数据目录是否可写。";
        InvalidateRect(hwnd, nullptr, FALSE);
        return;
    }
    EditorRefreshFont();
    ManagerRefresh();
    PopupRefreshFont();
    DestroyWindow(hwnd);
}

INT_PTR CALLBACK AppearanceProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* st = reinterpret_cast<AppearanceState*>(GetWindowLongPtrW(hwnd, DWLP_USER));
    if (msg == WM_INITDIALOG) {
        st = new AppearanceState();
        SetWindowLongPtrW(hwnd, DWLP_USER, reinterpret_cast<LONG_PTR>(st));
        SetDialogDpiChangeBehavior(hwnd, DDC_DISABLE_ALL, DDC_DISABLE_ALL);
        ui::ApplyLightTitleBar(hwnd);
        for (const auto& f : fields) SendDlgItemMessageW(hwnd, f.id, EM_SETLIMITTEXT, 5, 0);
        Layout(hwnd, *st);
        FillFields(hwnd, *st, g_app->data.settings.appearance);
        return TRUE;
    }
    if (!st) return FALSE;
    switch (msg) {
        case WM_ERASEBKGND:
            return TRUE;
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC dc = BeginPaint(hwnd, &ps);
            Paint(hwnd, dc, *st);
            EndPaint(hwnd, &ps);
            return TRUE;
        }
        case WM_PRINTCLIENT:
            Paint(hwnd, reinterpret_cast<HDC>(wp), *st);
            return TRUE;
        case WM_DRAWITEM:
            DrawButton(*reinterpret_cast<DRAWITEMSTRUCT*>(lp), st->scale);
            return TRUE;
        case WM_CTLCOLOREDIT: {
            HDC dc = reinterpret_cast<HDC>(wp);
            SetTextColor(dc, ui::kInk);
            SetBkColor(dc, ui::kField);
            return reinterpret_cast<INT_PTR>(GetStockObject(WHITE_BRUSH));
        }
        case WM_CTLCOLORSTATIC:
            SetBkColor(reinterpret_cast<HDC>(wp), ui::kBg);
            return reinterpret_cast<INT_PTR>(st->background);
        case WM_COMMAND: {
            const int id = LOWORD(wp);
            if (id >= CMD_UI_FONT_FIRST && static_cast<size_t>(id - CMD_UI_FONT_FIRST) < ui::AvailableFonts().size()) {
                ChooseDraftFont(hwnd, *st, static_cast<size_t>(id - CMD_UI_FONT_FIRST));
                return TRUE;
            }
            switch (id) {
                case IDC_UI_FONT:
                    OpenFontMenu(hwnd, *st);
                    return TRUE;
                case IDOK:
                    Save(hwnd, *st);
                    return TRUE;
                case IDCANCEL:
                    DestroyWindow(hwnd);
                    return TRUE;
                case IDC_RESET_APPEARANCE:
                    FillFields(hwnd, *st, Appearance{});
                    return TRUE;
                case IDC_AUTO_HEIGHT:
                    ReadFields(hwnd, *st);
                    return TRUE;
            }
            if (HIWORD(wp) == EN_CHANGE) ReadFields(hwnd, *st);
            if (HIWORD(wp) == EN_SETFOCUS || HIWORD(wp) == EN_KILLFOCUS)
                InvalidateRect(hwnd, nullptr, FALSE);
            return TRUE;
        }
        case WM_SETCURSOR:
            if (LOWORD(lp) == HTCLIENT && reinterpret_cast<HWND>(wp) == hwnd) {
                POINT pt{};
                GetCursorPos(&pt);
                ScreenToClient(hwnd, &pt);
                if (st->dragging || SliderAt(pt.x / st->scale, pt.y / st->scale)) {
                    SetCursor(LoadCursorW(nullptr, IDC_HAND));
                    return TRUE;
                }
            }
            break;
        case WM_LBUTTONDOWN: {
            const float x = GET_X_LPARAM(lp) / st->scale, y = GET_Y_LPARAM(lp) / st->scale;
            if (const Field* f = SliderAt(x, y)) {
                st->dragging = f;
                SetCapture(hwnd);
                Slide(hwnd, *f, x);
                return TRUE;
            }
            for (const auto& f : fields) {
                if (f.box.Contains(x, y)) {
                    SetFocus(GetDlgItem(hwnd, f.id));
                    SendDlgItemMessageW(hwnd, f.id, EM_SETSEL, 0, -1);
                    return TRUE;
                }
            }
            break;
        }
        case WM_MOUSEMOVE:
            if (st->dragging) Slide(hwnd, *st->dragging, GET_X_LPARAM(lp) / st->scale);
            break;
        case WM_LBUTTONUP:
            if (st->dragging) ReleaseCapture();
            break;
        case WM_CAPTURECHANGED:
            st->dragging = nullptr;
            InvalidateRect(hwnd, nullptr, FALSE);
            break;
        case WM_DPICHANGED:
            Layout(hwnd, *st, reinterpret_cast<RECT*>(lp));
            return TRUE;
        case WM_CLOSE:
            DestroyWindow(hwnd);
            return TRUE;
        case WM_NCDESTROY:
            SetWindowLongPtrW(hwnd, DWLP_USER, 0);
            delete st;
            g_app->appearance = nullptr;
            if (!g_app->exiting) g_app->SyncWidgetZOrder();
            break;
    }
    return FALSE;
}

} // namespace

void AppearanceSyncWidgetSize() {
    if (!g_app || !g_app->appearance) return;
    HWND hwnd = g_app->appearance;
    auto* st = reinterpret_cast<AppearanceState*>(GetWindowLongPtrW(hwnd, DWLP_USER));
    if (!st) return;
    const auto& a = g_app->data.settings.appearance;
    st->draft.width = a.width;
    st->draft.height = a.height;
    CheckDlgButton(hwnd, IDC_AUTO_HEIGHT, a.height ? BST_UNCHECKED : BST_CHECKED);
    InvalidateRect(hwnd, nullptr, FALSE);
}

void AppearanceShow() {
    HWND hwnd = g_app->appearance;
    if (!hwnd) {
        hwnd = CreateDialogW(g_app->hInst, MAKEINTRESOURCEW(IDD_APPEARANCE), nullptr, AppearanceProc);
        if (!hwnd) {
            ui::ShowMessage(nullptr, L"无法打开外观设置。", kAppName, MB_OK | MB_ICONERROR);
            return;
        }
        g_app->appearance = hwnd;
        g_app->SyncWidgetZOrder();
    }
    ui::ShowForegroundWindow(hwnd);
}
