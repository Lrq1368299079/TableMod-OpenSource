#include "ui_common.h"
#include "resource.h"

#include <algorithm>
#include <cmath>
#include <commctrl.h>
#include <dwmapi.h>
#include <oleacc.h>
#include <vector>

namespace ui {

namespace {

int MapStyle(int style) {
    int out = Gdiplus::FontStyleRegular;
    if (style & TSBold) out |= Gdiplus::FontStyleBold;
    if (style & TSItalic) out |= Gdiplus::FontStyleItalic;
    if (style & TSStrike) out |= Gdiplus::FontStyleStrikeout;
    return out;
}

void StylePen(Gdiplus::Pen& pen) {
    pen.SetStartCap(Gdiplus::LineCapRound);
    pen.SetEndCap(Gdiplus::LineCapRound);
    pen.SetLineJoin(Gdiplus::LineJoinRound);
}

} // namespace

void AddRoundRect(Gdiplus::GraphicsPath& path, const Gdiplus::RectF& rect, float radius) {
    path.Reset();
    if (radius <= 0.01f) {
        path.AddRectangle(rect);
        return;
    }
    const float r = std::min(radius, std::min(rect.Width, rect.Height) * 0.5f);
    const float d = r * 2.0f;
    path.AddArc(rect.X, rect.Y, d, d, 180.0f, 90.0f);
    path.AddArc(rect.X + rect.Width - d, rect.Y, d, d, 270.0f, 90.0f);
    path.AddArc(rect.X + rect.Width - d, rect.Y + rect.Height - d, d, d, 0.0f, 90.0f);
    path.AddArc(rect.X, rect.Y + rect.Height - d, d, d, 90.0f, 90.0f);
    path.CloseFigure();
}

void FillRoundRect(Gdiplus::Graphics& g, Gdiplus::Brush& brush, const Gdiplus::RectF& rect, float radius) {
    Gdiplus::GraphicsPath path;
    AddRoundRect(path, rect, radius);
    g.FillPath(&brush, &path);
}

void FillRoundRect(Gdiplus::Graphics& g, COLORREF color, const Gdiplus::RectF& rect, float radius, BYTE alpha) {
    Gdiplus::SolidBrush brush(C(color, alpha));
    FillRoundRect(g, brush, rect, radius);
}

void StrokeRoundRect(Gdiplus::Graphics& g, COLORREF color, const Gdiplus::RectF& rect, float radius, float width, BYTE alpha) {
    Gdiplus::GraphicsPath path;
    AddRoundRect(path, rect, radius);
    Gdiplus::Pen pen(C(color, alpha), width);
    pen.SetLineJoin(Gdiplus::LineJoinRound);
    g.DrawPath(&pen, &path);
}

void DrawLine(Gdiplus::Graphics& g, float x1, float y1, float x2, float y2, COLORREF color, float width, BYTE alpha) {
    Gdiplus::Pen pen(C(color, alpha), width);
    StylePen(pen);
    g.DrawLine(&pen, x1, y1, x2, y2);
}

void FillRect(Gdiplus::Graphics& g, COLORREF color, const Gdiplus::RectF& rect, BYTE alpha) {
    Gdiplus::SolidBrush brush(C(color, alpha));
    g.FillRectangle(&brush, rect);
}

void DrawText(Gdiplus::Graphics& g, const std::wstring& text, const Gdiplus::RectF& rect,
              float px, int style, COLORREF color, Gdiplus::StringAlignment hAlign,
              bool wrap, BYTE alpha) {
    if (text.empty() || rect.Width <= 0 || rect.Height <= 0) return;
    Gdiplus::Font font(kUiFont, px, MapStyle(style), Gdiplus::UnitPixel);
    Gdiplus::SolidBrush brush(C(color, alpha));
    Gdiplus::StringFormat fmt;
    fmt.SetAlignment(hAlign);
    fmt.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
    fmt.SetHotkeyPrefix(Gdiplus::HotkeyPrefixNone);
    if (wrap) {
        fmt.SetLineAlignment(Gdiplus::StringAlignmentNear);
        fmt.SetFormatFlags(Gdiplus::StringFormatFlagsLineLimit);
    } else {
        fmt.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        fmt.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap | Gdiplus::StringFormatFlagsNoClip);
    }
    g.DrawString(text.c_str(), static_cast<INT>(text.size()), &font, rect, &fmt, &brush);
}

void DrawTextAt(Gdiplus::Graphics& g, const std::wstring& text, float x, float y, float width, float height,
                float px, int style, COLORREF color, Gdiplus::StringAlignment hAlign,
                bool wrap, BYTE alpha) {
    DrawText(g, text, Gdiplus::RectF(x, y, width, height), px, style, color, hAlign, wrap, alpha);
}

Gdiplus::SizeF MeasureText(Gdiplus::Graphics& g, const std::wstring& text, float px, int style) {
    Gdiplus::Font font(kUiFont, px, MapStyle(style), Gdiplus::UnitPixel);
    Gdiplus::StringFormat fmt;
    fmt.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap | Gdiplus::StringFormatFlagsMeasureTrailingSpaces);
    Gdiplus::RectF bounds;
    g.MeasureString(text.c_str(), static_cast<INT>(text.size()), &font,
                    Gdiplus::RectF(0, 0, 10000, 1000), &fmt, &bounds);
    return Gdiplus::SizeF(bounds.Width, bounds.Height);
}

float MeasureWrappedHeight(Gdiplus::Graphics& g, const std::wstring& text, float width, float px, int style) {
    Gdiplus::Font font(kUiFont, px, MapStyle(style), Gdiplus::UnitPixel);
    Gdiplus::StringFormat fmt;
    fmt.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
    fmt.SetFormatFlags(Gdiplus::StringFormatFlagsLineLimit);
    Gdiplus::RectF bounds;
    g.MeasureString(text.c_str(), static_cast<INT>(text.size()), &font,
                    Gdiplus::RectF(0, 0, width, 4000), &fmt, &bounds);
    return bounds.Height;
}

void DrawAppMark(Gdiplus::Graphics& g, const Gdiplus::RectF& r, float dpiScale) {
    (void)dpiScale;
    const float radius = r.Width * 0.30f;
    FillRoundRect(g, kAccent, r, radius);
    // 奶油色表盘和两根指针。
    const float cx = r.X + r.Width * 0.5f;
    const float cy = r.Y + r.Height * 0.5f;
    const float rad = r.Width * 0.25f;
    Gdiplus::Pen pen(C(kSurface), std::max(1.6f, r.Width * 0.075f));
    StylePen(pen);
    g.DrawEllipse(&pen, cx - rad, cy - rad, rad * 2.0f, rad * 2.0f);
    g.DrawLine(&pen, cx, cy, cx, cy - rad * 0.58f);
    g.DrawLine(&pen, cx, cy, cx + rad * 0.48f, cy + rad * 0.18f);
}

void DrawClockIcon(Gdiplus::Graphics& g, const Gdiplus::RectF& r, COLORREF color, float stroke) {
    Gdiplus::Pen pen(C(color), stroke);
    StylePen(pen);
    const float inset = stroke;
    g.DrawEllipse(&pen, r.X + inset, r.Y + inset, r.Width - inset * 2, r.Height - inset * 2);
    const float cx = r.X + r.Width * 0.5f;
    const float cy = r.Y + r.Height * 0.5f;
    g.DrawLine(&pen, cx, cy, cx, r.Y + r.Height * 0.25f);
    g.DrawLine(&pen, cx, cy, r.X + r.Width * 0.72f, cy + r.Height * 0.12f);
}

void DrawCheckIcon(Gdiplus::Graphics& g, const Gdiplus::RectF& r, COLORREF color, float stroke) {
    Gdiplus::Pen pen(C(color), stroke);
    StylePen(pen);
    Gdiplus::PointF pts[3] = {
        {r.X + r.Width * 0.18f, r.Y + r.Height * 0.54f},
        {r.X + r.Width * 0.43f, r.Y + r.Height * 0.78f},
        {r.X + r.Width * 0.83f, r.Y + r.Height * 0.26f},
    };
    g.DrawLines(&pen, pts, 3);
}

void DrawPlusIcon(Gdiplus::Graphics& g, const Gdiplus::RectF& r, COLORREF color, float stroke) {
    Gdiplus::Pen pen(C(color), stroke);
    StylePen(pen);
    g.DrawLine(&pen, r.X + r.Width * 0.5f, r.Y + r.Height * 0.20f, r.X + r.Width * 0.5f, r.Y + r.Height * 0.80f);
    g.DrawLine(&pen, r.X + r.Width * 0.20f, r.Y + r.Height * 0.5f, r.X + r.Width * 0.80f, r.Y + r.Height * 0.5f);
}

void DrawCloseIcon(Gdiplus::Graphics& g, const Gdiplus::RectF& r, COLORREF color, float stroke) {
    Gdiplus::Pen pen(C(color), stroke);
    StylePen(pen);
    g.DrawLine(&pen, r.X + r.Width * 0.26f, r.Y + r.Height * 0.26f, r.X + r.Width * 0.74f, r.Y + r.Height * 0.74f);
    g.DrawLine(&pen, r.X + r.Width * 0.74f, r.Y + r.Height * 0.26f, r.X + r.Width * 0.26f, r.Y + r.Height * 0.74f);
}

void DrawChevronDown(Gdiplus::Graphics& g, const Gdiplus::RectF& r, COLORREF color, float stroke) {
    Gdiplus::Pen pen(C(color), stroke);
    StylePen(pen);
    Gdiplus::PointF pts[3] = {
        {r.X + r.Width * 0.18f, r.Y + r.Height * 0.36f},
        {r.X + r.Width * 0.50f, r.Y + r.Height * 0.67f},
        {r.X + r.Width * 0.82f, r.Y + r.Height * 0.36f},
    };
    g.DrawLines(&pen, pts, 3);
}

void DrawArrowRight(Gdiplus::Graphics& g, const Gdiplus::RectF& r, COLORREF color, float stroke) {
    Gdiplus::Pen pen(C(color), stroke);
    StylePen(pen);
    const float cy = r.Y + r.Height * 0.5f;
    g.DrawLine(&pen, r.X + r.Width * 0.14f, cy, r.X + r.Width * 0.86f, cy);
    Gdiplus::PointF pts[3] = {
        {r.X + r.Width * 0.58f, r.Y + r.Height * 0.22f},
        {r.X + r.Width * 0.86f, cy},
        {r.X + r.Width * 0.58f, r.Y + r.Height * 0.78f},
    };
    g.DrawLines(&pen, pts, 3);
}

void DrawSlidersIcon(Gdiplus::Graphics& g, float x, float y, float scale, COLORREF color) {
    for (int i = 0; i < 3; ++i) {
        const float cy = y + (2 + i * 5) * scale;
        DrawLine(g, x, cy, x + 14 * scale, cy, color, 1.4f * scale);
        FillRoundRect(g, color, Gdiplus::RectF(x + (i == 1 ? 7 : 2) * scale, cy - 2 * scale, 4 * scale, 4 * scale), 2 * scale);
    }
}

void RoundedRegionSet(HWND hwnd, int width, int height, float radius) {
    if (width <= 0 || height <= 0) return;
    const int r = static_cast<int>(radius * 2.0f + 0.5f);
    HRGN region = r > 0 ? CreateRoundRectRgn(0, 0, width + 1, height + 1, r, r)
                        : CreateRectRgn(0, 0, width, height);
    if (region && !SetWindowRgn(hwnd, region, TRUE)) DeleteObject(region);
}

void ApplyRoundedWindowChrome(HWND hwnd) {
    DWORD corner = 2; // DWMWCP_ROUND
    DwmSetWindowAttribute(hwnd, 33, &corner, sizeof(corner));
    BOOL dark = FALSE;
    DwmSetWindowAttribute(hwnd, 20, &dark, sizeof(dark));
}

void ApplyLightTitleBar(HWND hwnd, COLORREF caption, COLORREF text) {
    BOOL dark = FALSE;
    DwmSetWindowAttribute(hwnd, 20, &dark, sizeof(dark));
    DwmSetWindowAttribute(hwnd, 35, &caption, sizeof(caption));
    DwmSetWindowAttribute(hwnd, 36, &text, sizeof(text));
    DwmSetWindowAttribute(hwnd, 34, &caption, sizeof(caption));
}

void ShowForegroundWindow(HWND hwnd) {
    ShowWindow(hwnd, IsIconic(hwnd) ? SW_RESTORE : SW_SHOW);
    // 隐藏启动时，Windows 可能用启动参数覆盖第一次 ShowWindow。
    if (!IsWindowVisible(hwnd)) {
        SetWindowPos(hwnd, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
    }
    SetForegroundWindow(hwnd);
}

namespace {

// 保留原生菜单的键盘导航和读屏文本，只接管字体、行高和绘制。
struct MenuLabel {
    MSAAMENUINFO accessible{};
    wchar_t text[96]{};
};

LRESULT CALLBACK MenuProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR ref) {
    if ((msg == WM_MEASUREITEM || msg == WM_DRAWITEM) && wp == 0 && lp) {
        const auto& labels = *reinterpret_cast<const std::vector<MenuLabel>*>(ref);
        auto* measure = msg == WM_MEASUREITEM ? reinterpret_cast<MEASUREITEMSTRUCT*>(lp) : nullptr;
        const auto* draw = msg == WM_DRAWITEM ? reinterpret_cast<DRAWITEMSTRUCT*>(lp) : nullptr;
        const ULONG_PTR data = measure ? measure->itemData : draw->itemData;
        for (const auto& label : labels) {
            if (data != reinterpret_cast<ULONG_PTR>(&label.accessible)) continue;
            const float s = GetDpiForWindow(hwnd) / 96.0f;
            if (measure) {
                measure->itemWidth = static_cast<UINT>(std::ceil((label.accessible.cchWText * 15 + 42) * s));
                measure->itemHeight = static_cast<UINT>(std::ceil(29 * s));
            } else {
                const bool selected = (draw->itemState & ODS_SELECTED) != 0;
                const COLORREF ink = GetSysColor(selected ? COLOR_HIGHLIGHTTEXT : COLOR_MENUTEXT);
                Gdiplus::Graphics g(draw->hDC);
                g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
                g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
                const auto r = RectFOf(draw->rcItem);
                FillRect(g, GetSysColor(selected ? COLOR_HIGHLIGHT : COLOR_MENU), r);
                if (draw->itemState & ODS_CHECKED) {
                    DrawCheckIcon(g, {r.X + 6 * s, r.Y + 6 * s, 17 * s, 17 * s}, ink, 1.7f * s);
                }
                DrawTextAt(g, label.text, r.X + 28 * s, r.Y, r.Width - 32 * s, r.Height,
                           15 * s, (draw->itemState & ODS_DEFAULT) ? TSBold : TSRegular, ink);
            }
            return TRUE;
        }
    }
    return DefSubclassProc(hwnd, msg, wp, lp);
}

} // namespace

int ShowPopupMenu(HWND owner, HMENU menu, POINT pt) {
    std::vector<MenuLabel> labels(std::max(0, GetMenuItemCount(menu)));
    const auto ref = reinterpret_cast<DWORD_PTR>(&labels);
    const bool subclassed = SetWindowSubclass(owner, MenuProc, ref, ref) != FALSE;
    if (subclassed) {
        for (UINT i = 0; i < labels.size(); ++i) {
            auto& entry = labels[i];
            const int length = GetMenuStringW(menu, i, entry.text, ARRAYSIZE(entry.text), MF_BYPOSITION);
            if (!length) continue; // 分隔线
            entry.accessible = {MSAA_MENU_SIG, static_cast<DWORD>(length), entry.text};
            MENUITEMINFOW item{};
            item.cbSize = sizeof(item);
            item.fMask = MIIM_FTYPE | MIIM_DATA;
            item.fType = MFT_OWNERDRAW;
            item.dwItemData = reinterpret_cast<ULONG_PTR>(&entry.accessible);
            SetMenuItemInfoW(menu, i, TRUE, &item);
        }
    }
    SetForegroundWindow(owner);
    const int command = TrackPopupMenuEx(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_TOPALIGN |
                                        TPM_LEFTALIGN, pt.x, pt.y, owner, nullptr);
    if (subclassed) RemoveWindowSubclass(owner, MenuProc, ref);
    PostMessageW(owner, WM_NULL, 0, 0);
    DestroyMenu(menu);
    return command;
}

int ShowMessage(HWND owner, const wchar_t* text, const wchar_t* title, UINT flags) {
    // 原生 MessageBox 无法为单个提示指定字体。资源对话框沿用原来的确认和取消语义。
    struct Message {
        const wchar_t* text;
        const wchar_t* title;
        UINT flags;
    } message{text, title, flags};
    auto proc = [](HWND dlg, UINT msg, WPARAM wp, LPARAM lp) -> INT_PTR {
        if (msg == WM_INITDIALOG) {
            const auto& m = *reinterpret_cast<const Message*>(lp);
            SetWindowTextW(dlg, m.title);
            ApplyLightTitleBar(dlg, GetSysColor(COLOR_3DFACE));
            const bool confirm = (m.flags & MB_TYPEMASK) == MB_YESNO;
            if (confirm) SetDlgItemTextW(dlg, IDOK, L"否(&N)");
            else ShowWindow(GetDlgItem(dlg, IDYES), SW_HIDE);
            LPCWSTR icon = IDI_INFORMATION;
            switch (m.flags & MB_ICONMASK) {
                case MB_ICONERROR: icon = IDI_ERROR; break;
                case MB_ICONWARNING: icon = IDI_WARNING; break;
                case MB_ICONQUESTION: icon = IDI_QUESTION; break;
            }
            SendDlgItemMessageW(dlg, IDC_MESSAGE_ICON, STM_SETICON,
                                reinterpret_cast<WPARAM>(LoadIconW(nullptr, icon)), 0);
            std::wstring body;
            for (const wchar_t* p = m.text; *p; ++p) {
                if (*p == L'\n' && (body.empty() || body.back() != L'\r')) body += L'\r';
                body += *p;
            }
            HWND edit = GetDlgItem(dlg, IDC_MESSAGE_TEXT);
            SetWindowTextW(edit, body.c_str());
            SCROLLINFO scroll{};
            scroll.cbSize = sizeof(scroll);
            scroll.fMask = SIF_RANGE | SIF_PAGE;
            if (GetScrollInfo(edit, SB_VERT, &scroll) && scroll.nPage > 0 &&
                scroll.nMax - scroll.nMin + 1 <= static_cast<int>(scroll.nPage)) {
                ShowScrollBar(edit, SB_VERT, FALSE);
            }
            SetWindowLongPtrW(dlg, DWLP_USER, confirm);
            SetFocus(GetDlgItem(dlg, IDOK)); // 放弃编辑或删除提醒时，默认选“否”。
            return FALSE;
        }
        if (msg == WM_COMMAND) {
            const int id = LOWORD(wp);
            if (id == IDYES || id == IDOK || id == IDCANCEL) {
                const bool confirm = GetWindowLongPtrW(dlg, DWLP_USER) != 0;
                EndDialog(dlg, confirm ? (id == IDYES ? IDYES : IDNO) : IDOK);
                return TRUE;
            }
        }
        return FALSE;
    };
    const INT_PTR answer = DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDD_MESSAGE),
                                           owner, proc, reinterpret_cast<LPARAM>(&message));
    if (answer == -1) return MessageBoxW(owner, text, title, flags);
    return static_cast<int>(answer);
}

HFONT CreateUiFont(int pixelHeight, int weight, bool italic) {
    LOGFONTW lf{};
    lf.lfHeight = -pixelHeight;
    lf.lfWeight = weight;
    lf.lfItalic = italic ? TRUE : FALSE;
    lf.lfCharSet = DEFAULT_CHARSET;
    lf.lfOutPrecision = OUT_DEFAULT_PRECIS;
    lf.lfClipPrecision = CLIP_DEFAULT_PRECIS;
    lf.lfQuality = CLEARTYPE_QUALITY;
    lf.lfPitchAndFamily = DEFAULT_PITCH | FF_SWISS;
    wcscpy_s(lf.lfFaceName, kUiFont);
    return CreateFontIndirectW(&lf);
}

void SetControlFont(HWND control, HFONT font, bool redraw) {
    SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(font), redraw ? TRUE : FALSE);
}

} // namespace ui
