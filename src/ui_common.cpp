#include "ui_common.h"

#include <algorithm>
#include <cmath>
#include <dwmapi.h>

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
    Gdiplus::Font font(L"Microsoft YaHei UI", px, MapStyle(style), Gdiplus::UnitPixel);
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
    Gdiplus::Font font(L"Microsoft YaHei UI", px, MapStyle(style), Gdiplus::UnitPixel);
    Gdiplus::StringFormat fmt;
    fmt.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap | Gdiplus::StringFormatFlagsMeasureTrailingSpaces);
    Gdiplus::RectF bounds;
    g.MeasureString(text.c_str(), static_cast<INT>(text.size()), &font,
                    Gdiplus::RectF(0, 0, 10000, 1000), &fmt, &bounds);
    return Gdiplus::SizeF(bounds.Width, bounds.Height);
}

float MeasureWrappedHeight(Gdiplus::Graphics& g, const std::wstring& text, float width, float px, int style) {
    Gdiplus::Font font(L"Microsoft YaHei UI", px, MapStyle(style), Gdiplus::UnitPixel);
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
    // 一小块奶油色表盘与两根指针，形成“桌畔”的标记。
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

void RoundedRegionSet(HWND hwnd, int width, int height, float radius) {
    if (width <= 0 || height <= 0) return;
    const int r = static_cast<int>(radius * 2.0f + 0.5f);
    HRGN region = CreateRoundRectRgn(0, 0, width + 1, height + 1, r, r);
    if (region) SetWindowRgn(hwnd, region, TRUE); // 窗口接管 region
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
    wcscpy_s(lf.lfFaceName, L"Microsoft YaHei UI");
    return CreateFontIndirectW(&lf);
}

void SetControlFont(HWND control, HFONT font, bool redraw) {
    SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(font), redraw ? TRUE : FALSE);
}

} // namespace ui
