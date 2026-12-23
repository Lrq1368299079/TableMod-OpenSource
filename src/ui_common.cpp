#include "ui_common.h"
#include "app.h"
#include "resource.h"

#include <algorithm>
#include <cmath>
#include <commctrl.h>
#include <dwmapi.h>
#include <oleacc.h>
#include <vector>
#include <memory>

namespace ui {

namespace {

thread_local const std::wstring* previewFont = nullptr;

bool UsableFamily(const wchar_t* name) {
    Gdiplus::FontFamily family(name);
    return family.GetLastStatus() == Gdiplus::Ok && family.IsStyleAvailable(Gdiplus::FontStyleRegular);
}

int CALLBACK CollectChineseFont(const LOGFONTW* lf, const TEXTMETRICW*, DWORD type, LPARAM data) {
    if (!(type & TRUETYPE_FONTTYPE) || lf->lfFaceName[0] == L'@') return 1;
    auto& names = *reinterpret_cast<std::vector<std::wstring>*>(data);
    if (std::none_of(names.begin(), names.end(), [&](const auto& n) { return !_wcsicmp(n.c_str(), lf->lfFaceName); }))
        names.emplace_back(lf->lfFaceName);
    return 1;
}

int MapStyle(int style) {
    int out = Gdiplus::FontStyleRegular;
    if (style & TSBold) out |= Gdiplus::FontStyleBold;
    if (style & TSItalic) out |= Gdiplus::FontStyleItalic;
    if (style & TSStrike) out |= Gdiplus::FontStyleStrikeout;
    return out;
}

std::unique_ptr<Gdiplus::Font> DrawingFont(float px, int style, const wchar_t* fixedFont = nullptr) {
    const wchar_t* name = fixedFont ? fixedFont : CurrentUiFont();
    auto font = std::make_unique<Gdiplus::Font>(name, px, MapStyle(style), Gdiplus::UnitPixel);
    if (font->GetLastStatus() != Gdiplus::Ok)
        font = std::make_unique<Gdiplus::Font>(name, px, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    if (font->GetLastStatus() != Gdiplus::Ok)
        font = std::make_unique<Gdiplus::Font>(kUiFont, px, MapStyle(style), Gdiplus::UnitPixel);
    return font;
}

void StylePen(Gdiplus::Pen& pen) {
    pen.SetStartCap(Gdiplus::LineCapRound);
    pen.SetEndCap(Gdiplus::LineCapRound);
    pen.SetLineJoin(Gdiplus::LineJoinRound);
}

} // namespace

const std::vector<FontChoice>& AvailableFonts() {
    static const std::vector<FontChoice> options = [] {
        std::vector<FontChoice> out;
        // Common Chinese and Latin UI fonts first; add other installed Chinese families.
        const FontChoice preferred[] = {
            {kUiFont, L"微软雅黑 UI"}, {L"Microsoft YaHei", L"微软雅黑"}, {L"DengXian", L"等线"},
            {L"SimHei", L"黑体"}, {L"SimSun", L"宋体"}, {L"FangSong", L"仿宋"}, {L"KaiTi", L"楷体"},
            {L"Segoe UI", L"Segoe UI"}, {L"Arial", L"Arial"}, {L"Times New Roman", L"Times New Roman"}
        };
        for (const auto& f : preferred) if (UsableFamily(f.family.c_str())) out.push_back(f);
        std::vector<std::wstring> names;
        HDC dc = GetDC(nullptr);
        if (dc) {
            LOGFONTW query{};
            query.lfCharSet = GB2312_CHARSET;
            EnumFontFamiliesExW(dc, &query, CollectChineseFont, reinterpret_cast<LPARAM>(&names), 0);
            ReleaseDC(nullptr, dc);
        }
        std::sort(names.begin(), names.end());
        for (const auto& n : names) {
            if (!UsableFamily(n.c_str())) continue;
            if (std::none_of(out.begin(), out.end(), [&](const auto& f) {
                return !_wcsicmp(f.family.c_str(), n.c_str()) || !_wcsicmp(f.label.c_str(), n.c_str());
            })) out.push_back({n, n});
        }
        if (out.empty()) out.push_back({kUiFont, L"微软雅黑 UI"});
        return out;
    }();
    return options;
}

std::wstring ResolveFont(const std::wstring& family) {
    const auto& fonts = AvailableFonts();
    for (const auto& f : fonts) if (!_wcsicmp(f.family.c_str(), family.c_str()) || !_wcsicmp(f.label.c_str(), family.c_str())) return f.family;
    return kUiFont;
}

const wchar_t* CurrentUiFont() {
    if (previewFont) return previewFont->c_str();
    if (g_app) return g_app->data.settings.appearance.fontFamily.c_str();
    return kUiFont;
}

ScopedUiFont::ScopedUiFont(const std::wstring& family) : previous_(previewFont), family_(family) { previewFont = &family_; }
ScopedUiFont::~ScopedUiFont() { previewFont = previous_; }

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

void StrokeInsetRoundRect(Gdiplus::Graphics& g, COLORREF color, const Gdiplus::RectF& bounds,
                         float radius, float width, BYTE alpha) {
    // Center the pen inside the bounds and keep the corner arcs concentric.
    // An integer-width outline on integer bounds covers whole pixels along straight sides.
    const float inset = width * 0.5f;
    Gdiplus::RectF rect = bounds;
    rect.Inflate(-inset, -inset);
    if (rect.Width <= 0 || rect.Height <= 0) return;
    StrokeRoundRect(g, color, rect, std::max(0.0f, radius - inset), width, alpha);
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
              bool wrap, BYTE alpha, const wchar_t* fixedFont) {
    if (text.empty() || rect.Width <= 0 || rect.Height <= 0) return;
    auto font = DrawingFont(px, style, fixedFont);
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
    // GDI+ centers the font line box, whose visible YaHei glyphs sit slightly
    // above its optical center at our button sizes. Correct centered labels only.
    Gdiplus::RectF drawRect = rect;
    if (!wrap && hAlign == Gdiplus::StringAlignmentCenter) {
        drawRect.X += px * 0.035f;
        if (i18n::English()) {
            // Latin letters with descenders (e.g. Pending, English, early)
            // and punctuation have different visible heights from CJK glyphs.
            // Center the actual glyph outline vertically, not the font line box.
            Gdiplus::FontFamily family;
            Gdiplus::GraphicsPath glyphs;
            Gdiplus::RectF ink;
            if (font->GetFamily(&family) == Gdiplus::Ok &&
                glyphs.AddString(text.c_str(), static_cast<INT>(text.size()), &family,
                    font->GetStyle(), px, rect, &fmt) == Gdiplus::Ok &&
                glyphs.GetBounds(&ink) == Gdiplus::Ok && ink.Height > 0.0f) {
                const float correction = (rect.Y + rect.Height * 0.5f) - (ink.Y + ink.Height * 0.5f);
                drawRect.Y += std::clamp(correction, -px * 0.3f, px * 0.3f);
            } else {
                drawRect.Y -= px * 0.04f;
            }
        } else {
            drawRect.Y += px * 0.085f;
        }
    }
    g.DrawString(text.c_str(), static_cast<INT>(text.size()), font.get(), drawRect, &fmt, &brush);
}

void DrawTextAt(Gdiplus::Graphics& g, const std::wstring& text, float x, float y, float width, float height,
                float px, int style, COLORREF color, Gdiplus::StringAlignment hAlign,
                bool wrap, BYTE alpha, const wchar_t* fixedFont) {
    DrawText(g, text, Gdiplus::RectF(x, y, width, height), px, style, color, hAlign, wrap, alpha, fixedFont);
}

Gdiplus::SizeF MeasureText(Gdiplus::Graphics& g, const std::wstring& text, float px, int style) {
    auto font = DrawingFont(px, style);
    Gdiplus::StringFormat fmt;
    fmt.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap | Gdiplus::StringFormatFlagsMeasureTrailingSpaces);
    Gdiplus::RectF bounds;
    g.MeasureString(text.c_str(), static_cast<INT>(text.size()), font.get(),
                    Gdiplus::RectF(0, 0, 10000, 1000), &fmt, &bounds);
    return Gdiplus::SizeF(bounds.Width, bounds.Height);
}

IconLabelLayout CenterIconLabel(Gdiplus::Graphics& g, const Gdiplus::RectF& box,
                                const std::wstring& text, float px, int style,
                                float iconWidth, float iconHeight, float gap, bool trailingIcon) {
    const float textWidth = std::min(MeasureText(g, text, px, style).Width,
                                     std::max(0.0f, box.Width - iconWidth - gap));
    const float start = box.X + (box.Width - iconWidth - gap - textWidth) * 0.5f;
    const float imageX = trailingIcon ? start + textWidth + gap : start;
    const float textX = trailingIcon ? start : start + iconWidth + gap;
    return {{imageX, box.Y + (box.Height - iconHeight) * 0.5f, iconWidth, iconHeight},
            {textX, box.Y, textWidth, box.Height}};
}

float MeasureWrappedHeight(Gdiplus::Graphics& g, const std::wstring& text, float width, float px, int style) {
    auto font = DrawingFont(px, style);
    Gdiplus::StringFormat fmt;
    fmt.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
    fmt.SetFormatFlags(Gdiplus::StringFormatFlagsLineLimit);
    Gdiplus::RectF bounds;
    g.MeasureString(text.c_str(), static_cast<INT>(text.size()), font.get(),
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
    const COLORREF border = caption == kBg ? kWindowBorder : DWMWA_COLOR_DEFAULT;
    DwmSetWindowAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));
    DwmSetWindowAttribute(hwnd, DWMWA_CAPTION_COLOR, &caption, sizeof(caption));
    DwmSetWindowAttribute(hwnd, DWMWA_TEXT_COLOR, &text, sizeof(text));
    DwmSetWindowAttribute(hwnd, DWMWA_BORDER_COLOR, &border, sizeof(border));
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

// 保留原生菜单的键盘导航、屏幕边缘定位和读屏文本；统一菜单内的视觉风格。
constexpr float kMenuFontPx = 13.0f;
constexpr float kMenuRowDp = 24.0f;
constexpr float kMenuSeparatorDp = 7.0f;

struct MenuLabel {
    MSAAMENUINFO accessible{};
    wchar_t text[96]{};
    bool separator = false;
};

struct MenuAppearance {
    std::vector<MenuLabel> labels;
    float scale = 1.0f;
    bool highContrast = false;
};

LRESULT CALLBACK MenuProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR ref) {
    if ((msg == WM_MEASUREITEM || msg == WM_DRAWITEM) && wp == 0 && lp) {
        const auto& menu = *reinterpret_cast<const MenuAppearance*>(ref);
        auto* measure = msg == WM_MEASUREITEM ? reinterpret_cast<MEASUREITEMSTRUCT*>(lp) : nullptr;
        const auto* draw = msg == WM_DRAWITEM ? reinterpret_cast<DRAWITEMSTRUCT*>(lp) : nullptr;
        if ((measure ? measure->CtlType : draw->CtlType) != ODT_MENU) return DefSubclassProc(hwnd, msg, wp, lp);
        const ULONG_PTR data = measure ? measure->itemData : draw->itemData;
        for (const auto& label : menu.labels) {
            if (data != reinterpret_cast<ULONG_PTR>(&label.accessible)) continue;
            const float s = menu.scale;
            if (measure) {
                if (label.separator) {
                    measure->itemWidth = 0;
                    measure->itemHeight = static_cast<UINT>(std::ceil(kMenuSeparatorDp * s));
                } else {
                    // Measure actual glyphs (including Latin letters), not character count.
                    float width = label.accessible.cchWText * kMenuFontPx * s;
                    HDC dc = GetDC(hwnd);
                    if (dc) {
                        {
                            Gdiplus::Graphics g(dc);
                            width = MeasureText(g, label.text, kMenuFontPx * s, TSBold).Width;
                        }
                        ReleaseDC(hwnd, dc);
                    }
                    measure->itemWidth = static_cast<UINT>(std::ceil(std::max(132.0f * s, width + 34.0f * s)));
                    measure->itemHeight = static_cast<UINT>(std::ceil(kMenuRowDp * s));
                }
            } else {
                const bool selected = (draw->itemState & ODS_SELECTED) != 0;
                const bool disabled = (draw->itemState & (ODS_GRAYED | ODS_DISABLED)) != 0;
                const COLORREF bg = menu.highContrast ? GetSysColor(COLOR_MENU) : kBg;
                const COLORREF ink = menu.highContrast
                    ? GetSysColor(disabled ? COLOR_GRAYTEXT : selected ? COLOR_HIGHLIGHTTEXT : COLOR_MENUTEXT)
                    : disabled ? kMuted : selected ? kAccentDark : kInk;
                Gdiplus::Graphics g(draw->hDC);
                g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
                g.SetTextRenderingHint(Gdiplus::TextRenderingHintSystemDefault);
                const auto r = RectFOf(draw->rcItem);
                FillRect(g, bg, r);
                if (label.separator) {
                    const float y = r.Y + r.Height * 0.5f;
                    DrawLine(g, r.X + 8 * s, y, r.GetRight() - 8 * s, y,
                             menu.highContrast ? GetSysColor(COLOR_MENUTEXT) : kBorder, s);
                    return TRUE;
                }
                if (selected) {
                    if (menu.highContrast) FillRect(g, GetSysColor(COLOR_HIGHLIGHT), r);
                    else FillRoundRect(g, kAccentSoft, {r.X + 3 * s, r.Y + s, r.Width - 6 * s, r.Height - 2 * s}, 6 * s);
                }
                if (draw->itemState & ODS_CHECKED) {
                    const COLORREF check = menu.highContrast || disabled ? ink : kAccentDark;
                    DrawCheckIcon(g, {r.X + 5 * s, r.Y + (r.Height - 14 * s) / 2, 14 * s, 14 * s}, check, 1.6f * s);
                }
                DrawTextAt(g, label.text, r.X + 23 * s, r.Y, r.Width - 29 * s, r.Height,
                           kMenuFontPx * s, (draw->itemState & ODS_DEFAULT) ? TSBold : TSRegular, ink);
            }
            return TRUE;
        }
    }
    return DefSubclassProc(hwnd, msg, wp, lp);
}

} // namespace

int ShowPopupMenu(HWND owner, HMENU menu, POINT pt) {
    MenuAppearance appearance;
    appearance.labels.resize(std::max(0, GetMenuItemCount(menu)));
    appearance.scale = std::max(96u, GetDpiForWindow(owner)) / 96.0f;
    HIGHCONTRASTW contrast{sizeof(contrast)};
    appearance.highContrast = SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(contrast), &contrast, 0) &&
                              (contrast.dwFlags & HCF_HIGHCONTRASTON);
    const auto ref = reinterpret_cast<DWORD_PTR>(&appearance);
    const bool subclassed = SetWindowSubclass(owner, MenuProc, ref, ref) != FALSE;
    HBRUSH background = nullptr;
    if (subclassed) {
        // The brush must outlive the menu; release it only after DestroyMenu.
        if (!appearance.highContrast) {
            background = CreateSolidBrush(kBg);
            if (background) {
                MENUINFO info{};
                info.cbSize = sizeof(info);
                info.fMask = MIM_BACKGROUND;
                info.hbrBack = background;
                SetMenuInfo(menu, &info);
            }
        }
        for (UINT i = 0; i < appearance.labels.size(); ++i) {
            auto& entry = appearance.labels[i];
            MENUITEMINFOW item{};
            item.cbSize = sizeof(item);
            item.fMask = MIIM_FTYPE;
            if (!GetMenuItemInfoW(menu, i, TRUE, &item)) continue;
            entry.separator = (item.fType & MFT_SEPARATOR) != 0;
            const int length = GetMenuStringW(menu, i, entry.text, ARRAYSIZE(entry.text), MF_BYPOSITION);
            if (!length && !entry.separator) continue;
            entry.accessible = {MSAA_MENU_SIG, static_cast<DWORD>(length), entry.text};
            item.fMask = MIIM_FTYPE | MIIM_DATA;
            item.fType |= MFT_OWNERDRAW;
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
    if (background) DeleteObject(background);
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
            const HFONT font = CreateUiFont(Dp(GetDpiForWindow(dlg), 14));
            if (font) {
                SetPropW(dlg, L"TableMod.MessageFont", font);
                for (int id : {IDC_MESSAGE_TEXT, IDYES, IDOK}) SetControlFont(GetDlgItem(dlg, id), font);
            }
            ApplyLightTitleBar(dlg, GetSysColor(COLOR_3DFACE));
            const bool confirm = (m.flags & MB_TYPEMASK) == MB_YESNO;
            SetDlgItemTextW(dlg, IDYES, i18n::Tr(L"是(&Y)", L"&Yes"));
            SetDlgItemTextW(dlg, IDOK, confirm ? i18n::Tr(L"否(&N)", L"&No") : i18n::Tr(L"确定", L"OK"));
            if (!confirm) ShowWindow(GetDlgItem(dlg, IDYES), SW_HIDE);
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
        if (msg == WM_NCDESTROY) {
            if (HFONT font = reinterpret_cast<HFONT>(RemovePropW(dlg, L"TableMod.MessageFont"))) DeleteObject(font);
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
    if (answer == -1) return MessageBoxExW(owner, text, title, flags,
        i18n::English() ? MAKELANGID(LANG_ENGLISH, SUBLANG_ENGLISH_US) : 0);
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
    wcsncpy_s(lf.lfFaceName, CurrentUiFont(), _TRUNCATE);
    return CreateFontIndirectW(&lf);
}

void SetControlFont(HWND control, HFONT font, bool redraw) {
    SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(font), redraw ? TRUE : FALSE);
}

} // namespace ui
