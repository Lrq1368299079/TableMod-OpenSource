#pragma once

#include <windows.h>
#include <gdiplus.h>

#include <string>

#include "model.h"

// 共享视觉规范：暖纸色界面、陶土橙强调色、深墨色文字。
namespace ui {

inline constexpr wchar_t kUiFont[] = L"Microsoft YaHei UI";

struct FontChoice { std::wstring family, label; };
const std::vector<FontChoice>& AvailableFonts();
std::wstring ResolveFont(const std::wstring& family);
const wchar_t* CurrentUiFont();
class ScopedUiFont {
public:
    explicit ScopedUiFont(const std::wstring& family);
    ~ScopedUiFont();
    ScopedUiFont(const ScopedUiFont&) = delete;
    ScopedUiFont& operator=(const ScopedUiFont&) = delete;
private:
    const std::wstring* previous_;
    std::wstring family_;
};


constexpr COLORREF kBg = RGB(245, 241, 233);
constexpr COLORREF kSurface = RGB(255, 253, 249);
constexpr COLORREF kSurfaceAlt = RGB(239, 234, 225);
constexpr COLORREF kSurfaceHover = RGB(250, 247, 241);
constexpr COLORREF kField = RGB(255, 255, 255);
constexpr COLORREF kInk = RGB(39, 43, 46);
constexpr COLORREF kInkSoft = RGB(77, 80, 79);
constexpr COLORREF kMuted = RGB(103, 100, 93);
constexpr COLORREF kFaint = RGB(123, 114, 102);
constexpr COLORREF kAccent = RGB(204, 90, 52);
constexpr COLORREF kAccentDark = RGB(157, 67, 37);
constexpr COLORREF kAccentSoft = RGB(250, 232, 222);
constexpr COLORREF kAccentSoftHover = RGB(246, 219, 204);
constexpr COLORREF kTeal = RGB(35, 109, 101);
constexpr COLORREF kTealSoft = RGB(226, 240, 235);
constexpr COLORREF kDanger = RGB(177, 61, 56);
constexpr COLORREF kDangerSoft = RGB(251, 232, 228);
constexpr COLORREF kBorder = RGB(215, 205, 190);
constexpr COLORREF kBorderStrong = RGB(199, 187, 170);
constexpr COLORREF kWindowBorder = RGB(186, 173, 154);
constexpr COLORREF kShadow = RGB(76, 62, 47);

inline Gdiplus::Color C(COLORREF c, BYTE alpha = 255) {
    return Gdiplus::Color(alpha, GetRValue(c), GetGValue(c), GetBValue(c));
}

inline int Dp(int dpi, int value) { return MulDiv(value, dpi, 96); }
inline float Dpf(int dpi, float value) { return value * static_cast<float>(dpi) / 96.0f; }

inline Gdiplus::RectF RectFOf(const RECT& r) {
    return Gdiplus::RectF(static_cast<float>(r.left), static_cast<float>(r.top),
                          static_cast<float>(r.right - r.left), static_cast<float>(r.bottom - r.top));
}
inline bool Hit(const RECT& r, POINT pt) {
    return pt.x >= r.left && pt.x < r.right && pt.y >= r.top && pt.y < r.bottom;
}
inline bool HitF(const Gdiplus::RectF& r, POINT pt) {
    return pt.x >= r.X && pt.x < r.X + r.Width && pt.y >= r.Y && pt.y < r.Y + r.Height;
}

void AddRoundRect(Gdiplus::GraphicsPath& path, const Gdiplus::RectF& rect, float radius);
void FillRoundRect(Gdiplus::Graphics& g, Gdiplus::Brush& brush, const Gdiplus::RectF& rect, float radius);
void FillRoundRect(Gdiplus::Graphics& g, COLORREF color, const Gdiplus::RectF& rect, float radius, BYTE alpha = 255);
void StrokeRoundRect(Gdiplus::Graphics& g, COLORREF color, const Gdiplus::RectF& rect, float radius, float width = 1.0f, BYTE alpha = 255);
void StrokeInsetRoundRect(Gdiplus::Graphics& g, COLORREF color, const Gdiplus::RectF& bounds, float radius, float width = 1.0f, BYTE alpha = 255);
void DrawLine(Gdiplus::Graphics& g, float x1, float y1, float x2, float y2, COLORREF color, float width = 1.0f, BYTE alpha = 255);
void FillRect(Gdiplus::Graphics& g, COLORREF color, const Gdiplus::RectF& rect, BYTE alpha = 255);

enum TextStyleFlags {
    TSRegular = 0,
    TSBold = 1,
    TSItalic = 2,
    TSStrike = 4
};

// 绘制单行文字（默认省略号截断）。wrap=true 时按矩形宽度换行。
void DrawText(Gdiplus::Graphics& g, const std::wstring& text, const Gdiplus::RectF& rect,
              float px, int style, COLORREF color, Gdiplus::StringAlignment hAlign = Gdiplus::StringAlignmentNear,
              bool wrap = false, BYTE alpha = 255, const wchar_t* fixedFont = nullptr);
void DrawTextAt(Gdiplus::Graphics& g, const std::wstring& text, float x, float y, float width, float height,
                float px, int style, COLORREF color, Gdiplus::StringAlignment hAlign = Gdiplus::StringAlignmentNear,
                bool wrap = false, BYTE alpha = 255, const wchar_t* fixedFont = nullptr);
Gdiplus::SizeF MeasureText(Gdiplus::Graphics& g, const std::wstring& text, float px, int style);
float MeasureWrappedHeight(Gdiplus::Graphics& g, const std::wstring& text, float width, float px, int style);

// Position an icon and label as one centered group rather than aligning by fixed offsets.
struct IconLabelLayout {
    Gdiplus::RectF icon;
    Gdiplus::RectF text;
};
IconLabelLayout CenterIconLabel(Gdiplus::Graphics& g, const Gdiplus::RectF& box,
                                const std::wstring& text, float px, int style,
                                float iconWidth, float iconHeight, float gap, bool trailingIcon = false);


void DrawAppMark(Gdiplus::Graphics& g, const Gdiplus::RectF& r, float dpiScale = 1.0f);
void DrawClockIcon(Gdiplus::Graphics& g, const Gdiplus::RectF& r, COLORREF color, float stroke);
void DrawCheckIcon(Gdiplus::Graphics& g, const Gdiplus::RectF& r, COLORREF color, float stroke);
void DrawPlusIcon(Gdiplus::Graphics& g, const Gdiplus::RectF& r, COLORREF color, float stroke);
void DrawCloseIcon(Gdiplus::Graphics& g, const Gdiplus::RectF& r, COLORREF color, float stroke);
void DrawChevronDown(Gdiplus::Graphics& g, const Gdiplus::RectF& r, COLORREF color, float stroke);
void DrawArrowRight(Gdiplus::Graphics& g, const Gdiplus::RectF& r, COLORREF color, float stroke);
void DrawSlidersIcon(Gdiplus::Graphics& g, float x, float y, float scale, COLORREF color);

void RoundedRegionSet(HWND hwnd, int width, int height, float radius);
void ApplyRoundedWindowChrome(HWND hwnd);
void ApplyLightTitleBar(HWND hwnd, COLORREF caption = kBg, COLORREF text = kInk);
void ShowForegroundWindow(HWND hwnd);
// 显示临时弹出菜单，返回选中的命令并销毁菜单。
int ShowPopupMenu(HWND owner, HMENU menu, POINT pt);
int ShowMessage(HWND owner, const wchar_t* text, const wchar_t* title, UINT flags);
HFONT CreateUiFont(int pixelHeight, int weight = FW_NORMAL, bool italic = false);
void SetControlFont(HWND control, HFONT font, bool redraw = true);

// 在窗口客户区上进行双缓冲绘制；fn(Graphics&) 绘制内容。
template <typename Fn>
void PaintBuffered(HWND hwnd, HDC targetDc, Fn fn) {
    RECT rc{};
    GetClientRect(hwnd, &rc);
    const int w = rc.right - rc.left;
    const int h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0) return;

    HDC mem = CreateCompatibleDC(targetDc);
    HBITMAP bmp = CreateCompatibleBitmap(targetDc, w, h);
    HGDIOBJ oldBmp = SelectObject(mem, bmp);

    {
        Gdiplus::Graphics g(mem);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
        g.SetTextRenderingHint(Gdiplus::TextRenderingHintSystemDefault);
        g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
        fn(g);
    }

    BitBlt(targetDc, 0, 0, w, h, mem, 0, 0, SRCCOPY);
    SelectObject(mem, oldBmp);
    DeleteObject(bmp);
    DeleteDC(mem);
}

} // namespace ui
