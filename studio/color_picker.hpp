#pragma once
#include "ui_theme.hpp"
#include "ui_native_language.hpp"
#include <commdlg.h>
#include <commctrl.h>
#include <windowsx.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cwctype>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace studio_ui {

struct ColorSwatch {
    uint32_t rgba; // 0xRRGGBBAA
    const wchar_t* name;
};

// Shared MoleculeStudio color palette (mirrored in BrushWorkspace.cs).
// Two prominent rows of four rounded-square swatches:
//   Row 1: Black, Blue, Purple, Red
//   Row 2: Green, Yellow, Blue-gray, Slate
inline const std::array<ColorSwatch, 8>& primaryColorSwatches() {
    static const std::array<ColorSwatch, 8> kPrimary = {{
        {0x000000FFu, L"黑色"},
        {0x2563EBFFu, L"蓝色"},
        {0x7C3AEDFFu, L"紫色"},
        {0xDC2626FFu, L"红色"},
        {0x16A34AFFu, L"绿色"},
        {0xEAB308FFu, L"黄色"},
        {0x64748BFFu, L"蓝灰"},
        {0x334155FFu, L"石板灰"}
    }};
    return kPrimary;
}

// Extended swatches (shown in expanded "更多颜色…" view):
// Preserves white and earlier MoleculeStudio presets.
inline const std::array<ColorSwatch, 8>& extendedColorSwatches() {
    static const std::array<ColorSwatch, 8> kExtended = {{
        {0xFFFFFFFFu, L"白色"},
        {0xDC1E1EFFu, L"经典红"},
        {0x0046DCFFu, L"经典蓝"},
        {0x008C46FFu, L"经典绿"},
        {0xB400B4FFu, L"经典紫"},
        {0xE68200FFu, L"橙色"},
        {0x6E6E6EFFu, L"中灰"},
        {0x0D9488FFu, L"青绿"}
    }};
    return kExtended;
}

inline COLORREF rgbaToColorRef(uint32_t rgba) {
    return RGB((rgba >> 24) & 255u, (rgba >> 16) & 255u, (rgba >> 8) & 255u);
}

inline uint32_t colorRefToRgba(COLORREF cr, uint8_t alpha = 255u) {
    return (uint32_t(GetRValue(cr)) << 24) |
           (uint32_t(GetGValue(cr)) << 16) |
           (uint32_t(GetBValue(cr)) << 8) |
           uint32_t(alpha);
}

inline Color rgbaToGdip(uint32_t rgba) {
    return Color(BYTE(rgba & 255u), BYTE((rgba >> 24) & 255u), BYTE((rgba >> 16) & 255u), BYTE((rgba >> 8) & 255u));
}

inline bool sameRgb(uint32_t a, uint32_t b) {
    return (a & 0xFFFFFF00u) == (b & 0xFFFFFF00u);
}

inline double colorLuminance(Color c) {
    auto lin = [](double v) {
        v /= 255.0;
        return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
    };
    return 0.2126 * lin(c.GetR()) + 0.7152 * lin(c.GetG()) + 0.0722 * lin(c.GetB());
}

inline std::wstring formatHexRgba(uint32_t rgba) {
    wchar_t buf[16] = {};
    swprintf(buf, 16, L"#%02X%02X%02X",
        unsigned((rgba >> 24) & 255u),
        unsigned((rgba >> 16) & 255u),
        unsigned((rgba >> 8) & 255u));
    return buf;
}

inline bool parseHexColor(const std::wstring& input, uint32_t& outRgba, uint8_t alpha = 255u) {
    std::wstring s;
    s.reserve(input.size());
    for (wchar_t ch : input) {
        if (!iswspace(ch)) s.push_back(ch);
    }
    if (!s.empty() && s.front() == L'#') s.erase(0, 1);
    if (s.size() == 3) {
        std::wstring expanded;
        expanded.reserve(6);
        for (wchar_t ch : s) { expanded.push_back(ch); expanded.push_back(ch); }
        s.swap(expanded);
    }
    if (s.size() != 6) return false;
    if (s.find_first_not_of(L"0123456789abcdefABCDEF") != std::wstring::npos) return false;
    unsigned long rgb = std::wcstoul(s.c_str(), nullptr, 16);
    outRgba = (uint32_t((rgb >> 16) & 255u) << 24) |
              (uint32_t((rgb >> 8) & 255u) << 16) |
              (uint32_t(rgb & 255u) << 8) |
              uint32_t(alpha);
    return true;
}

inline void rgbToHsv(int r, int g, int b, double& h, double& s, double& v) {
    double rf = r / 255.0, gf = g / 255.0, bf = b / 255.0;
    double mx = std::max(rf, std::max(gf, bf));
    double mn = std::min(rf, std::min(gf, bf));
    double d = mx - mn;
    v = mx;
    s = mx > 1e-9 ? d / mx : 0.0;
    if (d <= 1e-9) {
        h = 0.0;
    } else if (mx == rf) {
        h = 60.0 * std::fmod(((gf - bf) / d), 6.0);
        if (h < 0.0) h += 360.0;
    } else if (mx == gf) {
        h = 60.0 * (((bf - rf) / d) + 2.0);
    } else {
        h = 60.0 * (((rf - gf) / d) + 4.0);
    }
}

inline void hsvToRgb(double h, double s, double v, int& r, int& g, int& b) {
    h = std::fmod(h, 360.0);
    if (h < 0.0) h += 360.0;
    s = std::max(0.0, std::min(1.0, s));
    v = std::max(0.0, std::min(1.0, v));
    double c = v * s;
    double x = c * (1.0 - std::abs(std::fmod(h / 60.0, 2.0) - 1.0));
    double m = v - c;
    double rf = 0, gf = 0, bf = 0;
    if (h < 60.0) { rf = c; gf = x; bf = 0; }
    else if (h < 120.0) { rf = x; gf = c; bf = 0; }
    else if (h < 180.0) { rf = 0; gf = c; bf = x; }
    else if (h < 240.0) { rf = 0; gf = x; bf = c; }
    else if (h < 300.0) { rf = x; gf = 0; bf = c; }
    else { rf = c; gf = 0; bf = x; }
    r = std::max(0, std::min(255, int(std::lround((rf + m) * 255.0))));
    g = std::max(0, std::min(255, int(std::lround((gf + m) * 255.0))));
    b = std::max(0, std::min(255, int(std::lround((bf + m) * 255.0))));
}

struct ColorPickerTheme {
    bool dark = false;
    bool highContrast = false;
    Color surface;
    Color border;
    Color divider;
    Color text;
    Color mutedText;
    Color hoverBg;
    Color activeBg;
    Color activeBorder;
    Color accent;
    Color swatchOutline;
    Color inputBg;
    Color inputBorder;

    static ColorPickerTheme current() {
        const auto& skin = skinColors();
        HIGHCONTRASTW hc = {sizeof(hc)};
        bool highContrast = SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(hc), &hc, 0) &&
                            (hc.dwFlags & HCF_HIGHCONTRASTON);
        bool envDark = false;
        if (const char* env = std::getenv("MOLECULE_STUDIO_DARK_THEME")) envDark = env[0] == '1';
        bool dark = envDark || colorLuminance(skin.frame) < 0.35;
        if (highContrast) {
            dark = colorLuminance(fromColorRef(GetSysColor(COLOR_WINDOW))) < 0.35;
        }
        ColorPickerTheme t;
        t.dark = dark;
        t.highContrast = highContrast;
        if (dark) {
            Color bg = highContrast ? fromColorRef(GetSysColor(COLOR_WINDOW)) : Color(255, 38, 43, 52);
            Color fg = highContrast ? fromColorRef(GetSysColor(COLOR_WINDOWTEXT)) : Color(255, 232, 238, 246);
            Color accentBright = mix(skin.accent, Color(255, 255, 255, 255), 0.38);
            t.surface = bg;
            t.border = highContrast ? fg : Color(255, 66, 74, 89);
            t.divider = Color(255, 56, 63, 76);
            t.text = fg;
            t.mutedText = Color(255, 160, 171, 188);
            t.hoverBg = Color(255, 52, 59, 72);
            t.activeBg = mix(bg, accentBright, 0.28);
            t.activeBorder = mix(accentBright, t.border, 0.35);
            t.accent = accentBright;
            t.swatchOutline = Color(120, 255, 255, 255);
            t.inputBg = highContrast ? bg : Color(255, 28, 32, 40);
            t.inputBorder = t.border;
        } else {
            t.surface = Color(255, 255, 255, 255);
            t.border = highContrast ? fromColorRef(GetSysColor(COLOR_WINDOWTEXT)) : skin.border;
            t.divider = mix(skin.border, Color(255, 255, 255, 255), 0.38);
            t.text = Color(255, 32, 43, 61);
            t.mutedText = Color(255, 96, 110, 130);
            t.hoverBg = skin.hover;
            t.activeBg = skin.selected;
            t.activeBorder = mix(skin.accent, skin.selected, 0.45);
            t.accent = skin.accent;
            t.swatchOutline = Color(72, 15, 23, 42);
            t.inputBg = Color(255, 255, 255, 255);
            t.inputBorder = skin.border;
        }
        return t;
    }
};

struct ColorPickerOptions {
    HWND owner = nullptr;
    std::wstring title = L"颜色";
    uint32_t initialColor = 0x000000FFu; // 0xRRGGBBAA
    bool hasAnchorRect = false;
    RECT anchorRect = {};
    bool anchorRight = false; // true: beside anchorRect's right edge (left toolbar)
    bool hasClampRect = false;
    RECT clampRect = {};

    // Domain-specific optional actions
    bool showNoFill = false;
    bool noFillActive = false;
    std::wstring noFillLabel = L"无填充";

    bool showReset = false;
    std::wstring resetLabel = L"恢复默认颜色";

    bool showTransparency = false;
    uint8_t initialAlpha = 255u;

    std::vector<ColorSwatch> extraSwatches;
    bool startExpanded = false;
};

enum class ColorPickerAction {
    Cancelled = 0,
    ColorSelected,
    NoFill,
    AlphaChanged,
    Reset
};

struct ColorPickerResult {
    ColorPickerAction action = ColorPickerAction::Cancelled;
    uint32_t color = 0x000000FFu;
    uint8_t alpha = 255u;
    bool ok() const { return action != ColorPickerAction::Cancelled; }
};

struct ColorPopover;
struct CustomColorDialog;

// Optional test hooks (null in production) so headless checks can drive live
// Win32 popover and custom-color windows without blocking modal loops.
inline std::function<void(ColorPopover&)>& colorPopoverTestDriver() {
    static std::function<void(ColorPopover&)> fn;
    return fn;
}
inline std::function<void(CustomColorDialog&)>& customColorTestDriver() {
    static std::function<void(CustomColorDialog&)> fn;
    return fn;
}

inline void enableRoundedWindowCorners(HWND h) {
    if (!h) return;
    HMODULE dwm = GetModuleHandleW(L"dwmapi.dll");
    if (!dwm) dwm = LoadLibraryW(L"dwmapi.dll");
    if (!dwm) return;
    using SetAttrFn = HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD);
    auto fn = reinterpret_cast<SetAttrFn>(GetProcAddress(dwm, "DwmSetWindowAttribute"));
    if (!fn) return;
    const DWORD DWMWA_WINDOW_CORNER_PREFERENCE = 33;
    const DWORD DWMWCP_ROUND = 2;
    fn(h, DWMWA_WINDOW_CORNER_PREFERENCE, &DWMWCP_ROUND, sizeof(DWMWCP_ROUND));
}

inline void paintSwatchTile(Graphics& g, const RectF& cell, uint32_t rgba,
                            bool selected, bool hovered, bool focused,
                            const ColorPickerTheme& pal) {
    const float inset = 3.f;
    RectF fillRect(cell.X + inset, cell.Y + inset, cell.Width - inset * 2.f, cell.Height - inset * 2.f);
    const float fillRadius = std::min(5.5f, fillRect.Width * 0.26f);

    if (hovered && !selected && !focused) {
        GraphicsPath hp;
        roundPath(hp, cell, fillRadius + 2.f);
        SolidBrush hb(pal.hoverBg);
        g.FillPath(&hb, &hp);
        Pen hoverRing(pal.accent,1.2f);
        g.DrawPath(&hoverRing,&hp);
    }

    Color fillColor = rgbaToGdip((rgba & 0xFFFFFF00u) | 255u);
    GraphicsPath fp;
    roundPath(fp, fillRect, fillRadius);
    SolidBrush fb(fillColor);
    g.FillPath(&fb, &fp);

    // Subtle crisp outline so light/white or dark-on-dark swatches stay distinct.
    const double lum = colorLuminance(fillColor);
    if ((!pal.dark && lum > 0.65) || (pal.dark && lum < 0.08) || pal.highContrast) {
        Pen op(pal.swatchOutline, 1.f);
        g.DrawPath(&op, &fp);
    } else {
        Pen subtle(pal.dark ? Color(48, 255, 255, 255) : Color(30, 15, 23, 42), 0.9f);
        g.DrawPath(&subtle, &fp);
    }

    if (selected || focused) {
        // Crisp ring around selected/focused swatch with a small surface gap.
        RectF ringRect(cell.X + 0.8f, cell.Y + 0.8f, cell.Width - 1.6f, cell.Height - 1.6f);
        GraphicsPath rp;
        roundPath(rp, ringRect, fillRadius + 2.2f);
        Color ringColor = pal.accent;
        // Ensure ring contrasts against both the surface and the swatch itself.
        if (selected && !pal.dark && colorLuminance(fillColor) < 0.04) {
            ringColor = Color(255, 37, 99, 235);
            if (colorLuminance(pal.accent) < 0.35) ringColor = pal.accent;
        }
        Pen rpPen(ringColor, selected ? 1.85f : 1.25f);
        g.DrawPath(&rpPen, &rp);
    }
}

struct CustomColorDialog {
    ColorPickerOptions opts;
    ColorPickerResult result;
    HWND hwnd = nullptr;
    HWND hexEdit = nullptr, rEdit = nullptr, gEdit = nullptr, bEdit = nullptr;
    HWND okBtn = nullptr, cancelBtn = nullptr;
    HFONT uiFont = nullptr;
    HBRUSH editBgBrush = nullptr;
    float scale = 1.f;
    bool updatingControls = false;
    bool finished = false;

    uint32_t originalColor = 0x000000FFu;
    uint32_t currentColor = 0x000000FFu;
    double hue = 0.0, sat = 0.0, val = 0.0;
    int dragMode = 0; // 0 none, 1 SV, 2 Hue
    int hoverSwatch = -1;
    bool hoverClose = false;
    int focusSwatch = -1;

    // Layout rects (DIPs)
    float cardW = 264.f;
    float cardH = 342.f;
    RectF headerRect;
    RectF closeRect;
    RectF svRect;
    RectF hueRect;
    RectF previewOrigRect;
    RectF previewNewRect;
    std::vector<ColorSwatch> swatches;
    std::vector<RectF> swatchRects;

    // Cached SV/Hue bitmaps
    std::unique_ptr<Bitmap> svBitmap;
    double svCachedHue = -1.0;
    int svCachedW = 0, svCachedH = 0;
    std::unique_ptr<Bitmap> hueBitmap;
    int hueCachedW = 0, hueCachedH = 0;

    void buildSwatchList() {
        swatches.clear();
        const auto& prim = primaryColorSwatches();
        const auto& ext = extendedColorSwatches();
        for (const auto& s : prim) swatches.push_back(s);
        for (const auto& s : ext) swatches.push_back(s);
        // Append up to 4 domain extra swatches if not already present
        int addedExtra = 0;
        for (const auto& ex : opts.extraSwatches) {
            bool dup = false;
            for (const auto& s : swatches) {
                if (sameRgb(s.rgba, ex.rgba)) { dup = true; break; }
            }
            if (!dup && addedExtra < 4) {
                swatches.push_back(ex);
                ++addedExtra;
            }
        }
    }

    void layout() {
        buildSwatchList();
        const float pad = 12.f;
        const float contentW = cardW - pad * 2.f; // 240
        headerRect = RectF(0.f, 0.f, cardW, 32.f);
        closeRect = RectF(cardW - 30.f, 5.f, 22.f, 22.f);

        const float svTop = 36.f;
        const float svH = 128.f;
        const float hueW = 18.f;
        const float hueGap = 8.f;
        svRect = RectF(pad, svTop, contentW - hueW - hueGap, svH);
        hueRect = RectF(svRect.GetRight() + hueGap, svTop, hueW, svH);

        const float previewY = svRect.GetBottom() + 10.f;
        previewOrigRect = RectF(pad, previewY, 18.f, 34.f);
        previewNewRect = RectF(pad + 18.f, previewY, 18.f, 34.f);

        // Swatches: 2 groups of 4 per row (or 4 per row for optional extra row)
        swatchRects.clear();
        const float swTop = previewY + 46.f;
        const float cell = 24.f;
        const float gap = 4.f;
        const float groupGap = 12.f;
        // Left 4x2 (indices 0..7): primary 8
        for (int i = 0; i < 8 && i < int(swatches.size()); ++i) {
            int col = i % 4, row = i / 4;
            float x = pad + col * (cell + gap);
            float y = swTop + row * (cell + gap);
            swatchRects.push_back(RectF(x, y, cell, cell));
        }
        // Right 4x2 (indices 8..15): extended 8 (white + classic presets)
        const float rightX = pad + 4 * cell + 3 * gap + groupGap;
        for (int i = 8; i < 16 && i < int(swatches.size()); ++i) {
            int idx = i - 8;
            int col = idx % 4, row = idx / 4;
            float x = rightX + col * (cell + gap);
            float y = swTop + row * (cell + gap);
            swatchRects.push_back(RectF(x, y, cell, cell));
        }
        float bottomY = swTop + 2 * cell + gap;
        // Optional extra row (indices 16..19)
        if (swatches.size() > 16) {
            float ey = bottomY + 6.f;
            for (size_t i = 16; i < swatches.size(); ++i) {
                int col = int(i - 16) % 4;
                float x = pad + col * (cell + gap);
                swatchRects.push_back(RectF(x, ey, cell, cell));
            }
            bottomY = ey + cell;
        }
        cardH = bottomY + 12.f + 30.f + pad;
    }

    void positionControls() {
        if (!hwnd) return;
        auto px = [&](float dip) { return int(std::lround(dip * scale)); };
        const float pad = 12.f;
        const float previewY = svRect.GetBottom() + 10.f;
        const float inputY = previewY + 12.f;
        const float inputH = 22.f;
        const float hexX = pad + 44.f;
        const float hexW = 72.f;
        const float rgbGap = 4.f;
        const float rgbW = 36.f;
        const float rX = hexX + hexW + 8.f;
        const float gX = rX + rgbW + rgbGap;
        const float bX = gX + rgbW + rgbGap;

        if (hexEdit) MoveWindow(hexEdit, px(hexX), px(inputY), px(hexW), px(inputH), TRUE);
        if (rEdit) MoveWindow(rEdit, px(rX), px(inputY), px(rgbW), px(inputH), TRUE);
        if (gEdit) MoveWindow(gEdit, px(gX), px(inputY), px(rgbW), px(inputH), TRUE);
        if (bEdit) MoveWindow(bEdit, px(bX), px(inputY), px(rgbW), px(inputH), TRUE);

        const float btnW = 76.f;
        const float btnH = 28.f;
        const float btnY = cardH - pad - btnH;
        if (cancelBtn) MoveWindow(cancelBtn, px(cardW - pad - btnW), px(btnY), px(btnW), px(btnH), TRUE);
        if (okBtn) MoveWindow(okBtn, px(cardW - pad - btnW * 2.f - 8.f), px(btnY), px(btnW), px(btnH), TRUE);
    }

    void setColorRgba(uint32_t rgba, bool updateHsv, bool updateHexField, bool updateRgbFields) {
        currentColor = (rgba & 0xFFFFFF00u) | uint32_t(opts.initialAlpha);
        int r = int((currentColor >> 24) & 255u);
        int g = int((currentColor >> 16) & 255u);
        int b = int((currentColor >> 8) & 255u);
        if (updateHsv) {
            double nh = hue, ns = sat, nv = val;
            rgbToHsv(r, g, b, nh, ns, nv);
            if (ns > 1e-6) hue = nh;
            sat = ns;
            val = nv;
        }
        syncTextFields(updateHexField, updateRgbFields);
        if (hwnd) InvalidateRect(hwnd, nullptr, FALSE);
    }

    void syncTextFields(bool updateHex, bool updateRgb) {
        if (!hwnd || updatingControls) return;
        updatingControls = true;
        if (updateHex && hexEdit) {
            auto hex = formatHexRgba(currentColor);
            wchar_t cur[32] = {};
            GetWindowTextW(hexEdit, cur, 32);
            if (hex != cur) SetWindowTextW(hexEdit, hex.c_str());
        }
        if (updateRgb) {
            int vals[3] = {
                int((currentColor >> 24) & 255u),
                int((currentColor >> 16) & 255u),
                int((currentColor >> 8) & 255u)
            };
            HWND edits[3] = {rEdit, gEdit, bEdit};
            for (int i = 0; i < 3; ++i) {
                if (!edits[i]) continue;
                auto txtVal = std::to_wstring(vals[i]);
                wchar_t cur[16] = {};
                GetWindowTextW(edits[i], cur, 16);
                if (txtVal != cur) SetWindowTextW(edits[i], txtVal.c_str());
            }
        }
        updatingControls = false;
    }

    void readHexField() {
        if (!hexEdit || updatingControls) return;
        wchar_t buf[32] = {};
        GetWindowTextW(hexEdit, buf, 32);
        uint32_t parsed = 0;
        if (parseHexColor(buf, parsed, opts.initialAlpha)) {
            setColorRgba(parsed, true, false, true);
        }
    }

    void readRgbFields() {
        if (!rEdit || !gEdit || !bEdit || updatingControls) return;
        HWND edits[3] = {rEdit, gEdit, bEdit};
        int vals[3] = {0, 0, 0};
        for (int i = 0; i < 3; ++i) {
            wchar_t buf[16] = {};
            GetWindowTextW(edits[i], buf, 16);
            if (!buf[0]) return;
            wchar_t* end = nullptr;
            long v = std::wcstol(buf, &end, 10);
            if (!end || *end || v < 0 || v > 255) return;
            vals[i] = int(v);
        }
        uint32_t rgba = (uint32_t(vals[0]) << 24) | (uint32_t(vals[1]) << 16) | (uint32_t(vals[2]) << 8) | uint32_t(opts.initialAlpha);
        setColorRgba(rgba, true, true, false);
    }

    void confirm() {
        // Flush any valid pending hex input before closing
        if (hexEdit && GetFocus() == hexEdit) readHexField();
        result.action = ColorPickerAction::ColorSelected;
        result.color = currentColor;
        result.alpha = opts.initialAlpha;
        finished = true;
    }

    void cancel() {
        result.action = ColorPickerAction::Cancelled;
        result.color = originalColor;
        result.alpha = opts.initialAlpha;
        finished = true;
    }

    void ensureSvBitmap() {
        const int w = std::max(1, int(std::lround(svRect.Width)));
        const int h = std::max(1, int(std::lround(svRect.Height)));
        if (svBitmap && svCachedW == w && svCachedH == h && std::abs(svCachedHue - hue) < 0.05) return;
        svBitmap.reset(new Bitmap(w, h, PixelFormat32bppARGB));
        BitmapData data = {};
        Rect lockRect(0, 0, w, h);
        if (svBitmap->LockBits(&lockRect, ImageLockModeWrite, PixelFormat32bppARGB, &data) == Ok) {
            BYTE* base = static_cast<BYTE*>(data.Scan0);
            for (int y = 0; y < h; ++y) {
                double v = 1.0 - (h > 1 ? double(y) / (h - 1) : 0.0);
                uint32_t* row = reinterpret_cast<uint32_t*>(base + y * data.Stride);
                for (int x = 0; x < w; ++x) {
                    double s = w > 1 ? double(x) / (w - 1) : 0.0;
                    int r, g, b;
                    hsvToRgb(hue, s, v, r, g, b);
                    row[x] = (0xFFu << 24) | (uint32_t(r) << 16) | (uint32_t(g) << 8) | uint32_t(b);
                }
            }
            svBitmap->UnlockBits(&data);
        }
        svCachedHue = hue;
        svCachedW = w;
        svCachedH = h;
    }

    void ensureHueBitmap() {
        const int w = std::max(1, int(std::lround(hueRect.Width)));
        const int h = std::max(1, int(std::lround(hueRect.Height)));
        if (hueBitmap && hueCachedW == w && hueCachedH == h) return;
        hueBitmap.reset(new Bitmap(w, h, PixelFormat32bppARGB));
        BitmapData data = {};
        Rect lockRect(0, 0, w, h);
        if (hueBitmap->LockBits(&lockRect, ImageLockModeWrite, PixelFormat32bppARGB, &data) == Ok) {
            BYTE* base = static_cast<BYTE*>(data.Scan0);
            for (int y = 0; y < h; ++y) {
                double hh = (h > 1 ? double(y) / (h - 1) : 0.0) * 360.0;
                int r, g, b;
                hsvToRgb(hh, 1.0, 1.0, r, g, b);
                uint32_t argb = (0xFFu << 24) | (uint32_t(r) << 16) | (uint32_t(g) << 8) | uint32_t(b);
                uint32_t* row = reinterpret_cast<uint32_t*>(base + y * data.Stride);
                for (int x = 0; x < w; ++x) row[x] = argb;
            }
            hueBitmap->UnlockBits(&data);
        }
        hueCachedW = w;
        hueCachedH = h;
    }

    void updateFromPointer(float x, float y) {
        if (dragMode == 1) {
            sat = std::max(0.0, std::min(1.0, double(x - svRect.X) / std::max(1.f, svRect.Width)));
            val = std::max(0.0, std::min(1.0, 1.0 - double(y - svRect.Y) / std::max(1.f, svRect.Height)));
            int r, g, b;
            hsvToRgb(hue, sat, val, r, g, b);
            uint32_t rgba = (uint32_t(r) << 24) | (uint32_t(g) << 16) | (uint32_t(b) << 8) | uint32_t(opts.initialAlpha);
            setColorRgba(rgba, false, true, true);
        } else if (dragMode == 2) {
            double ratio = std::max(0.0, std::min(1.0, double(y - hueRect.Y) / std::max(1.f, hueRect.Height)));
            hue = ratio * 359.999;
            int r, g, b;
            hsvToRgb(hue, sat, val, r, g, b);
            uint32_t rgba = (uint32_t(r) << 24) | (uint32_t(g) << 16) | (uint32_t(b) << 8) | uint32_t(opts.initialAlpha);
            setColorRgba(rgba, false, true, true);
        }
    }

    void paintContent(Graphics& g) {
        const auto pal = ColorPickerTheme::current();
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
        g.Clear(pal.surface);

        // Subtle outer border
        Pen outerPen(pal.border, 1.f);
        g.DrawRectangle(&outerPen, 0.5f, 0.5f, cardW - 1.f, cardH - 1.f);

        // Header caption
        std::wstring caption = opts.title.empty() ? std::wstring(L"更多颜色") : opts.title;
        label(g, caption, RectF(12.f, 6.f, cardW - 48.f, 22.f), 11.5f, pal.mutedText, true, false);

        // Close button
        if (hoverClose) {
            GraphicsPath cp;
            roundPath(cp, closeRect, 5.f);
            SolidBrush hb(pal.hoverBg);
            g.FillPath(&hb, &cp);
        }
        {
            Pen xp(hoverClose ? pal.text : pal.mutedText, 1.4f);
            xp.SetStartCap(LineCapRound);
            xp.SetEndCap(LineCapRound);
            float cx = closeRect.X + closeRect.Width * 0.5f;
            float cy = closeRect.Y + closeRect.Height * 0.5f;
            g.DrawLine(&xp, cx - 4.f, cy - 4.f, cx + 4.f, cy + 4.f);
            g.DrawLine(&xp, cx + 4.f, cy - 4.f, cx - 4.f, cy + 4.f);
        }

        // SV square
        ensureSvBitmap();
        if (svBitmap) {
            auto st = g.Save();
            GraphicsPath svClip;
            roundPath(svClip, svRect, 6.f);
            g.SetClip(&svClip);
            g.DrawImage(svBitmap.get(), svRect);
            g.Restore(st);
            Pen svBorder(pal.border, 1.f);
            g.DrawPath(&svBorder, &svClip);

            // SV indicator ring
            float ix = svRect.X + float(sat) * svRect.Width;
            float iy = svRect.Y + float(1.0 - val) * svRect.Height;
            Pen darkRing(Color(190, 0, 0, 0), 2.4f);
            Pen lightRing(Color(255, 255, 255, 255), 1.4f);
            g.DrawEllipse(&darkRing, ix - 5.5f, iy - 5.5f, 11.f, 11.f);
            g.DrawEllipse(&lightRing, ix - 5.5f, iy - 5.5f, 11.f, 11.f);
        }

        // Hue bar
        ensureHueBitmap();
        if (hueBitmap) {
            auto st = g.Save();
            GraphicsPath hueClip;
            roundPath(hueClip, hueRect, 6.f);
            g.SetClip(&hueClip);
            g.DrawImage(hueBitmap.get(), hueRect);
            g.Restore(st);
            Pen hueBorder(pal.border, 1.f);
            g.DrawPath(&hueBorder, &hueClip);

            float hy = hueRect.Y + float(hue / 360.0) * hueRect.Height;
            RectF thumb(hueRect.X - 1.5f, std::max(hueRect.Y, std::min(hueRect.GetBottom() - 6.f, hy - 3.f)), hueRect.Width + 3.f, 6.f);
            GraphicsPath tp;
            roundPath(tp, thumb, 3.f);
            SolidBrush tf(Color::White);
            Pen tb(Color(180, 15, 23, 42), 1.2f);
            g.FillPath(&tf, &tp);
            g.DrawPath(&tb, &tp);
        }

        // Split preview (left: original, right: current)
        {
            RectF fullPrev(previewOrigRect.X, previewOrigRect.Y,
                           previewOrigRect.Width + previewNewRect.Width, previewOrigRect.Height);
            auto st = g.Save();
            GraphicsPath prevClip;
            roundPath(prevClip, fullPrev, 6.f);
            g.SetClip(&prevClip);
            SolidBrush origBrush(rgbaToGdip((originalColor & 0xFFFFFF00u) | 255u));
            SolidBrush newBrush(rgbaToGdip((currentColor & 0xFFFFFF00u) | 255u));
            g.FillRectangle(&origBrush, previewOrigRect);
            g.FillRectangle(&newBrush, previewNewRect);
            g.Restore(st);
            Pen pb(pal.border, 1.f);
            g.DrawPath(&pb, &prevClip);
        }

        // Labels above HEX / R / G / B inputs
        const float previewY = svRect.GetBottom() + 10.f;
        const float hexX = 12.f + 44.f;
        const float rX = hexX + 72.f + 8.f;
        const float gX = rX + 36.f + 4.f;
        const float bX = gX + 36.f + 4.f;
        label(g, L"HEX", RectF(hexX, previewY - 2.f, 72.f, 13.f), 9.5f, pal.mutedText, false, false, true);
        label(g, L"R", RectF(rX, previewY - 2.f, 36.f, 13.f), 9.5f, pal.mutedText, false, true, true);
        label(g, L"G", RectF(gX, previewY - 2.f, 36.f, 13.f), 9.5f, pal.mutedText, false, true, true);
        label(g, L"B", RectF(bX, previewY - 2.f, 36.f, 13.f), 9.5f, pal.mutedText, false, true, true);

        // Divider above swatches
        const float divY = previewY + 40.f;
        Pen divPen(pal.divider, 1.f);
        g.DrawLine(&divPen, 12.f, divY, cardW - 12.f, divY);

        // Swatches
        for (size_t i = 0; i < swatches.size() && i < swatchRects.size(); ++i) {
            bool sel = sameRgb(currentColor, swatches[i].rgba);
            bool hov = hoverSwatch == int(i);
            bool foc = focusSwatch == int(i);
            paintSwatchTile(g, swatchRects[i], swatches[i].rgba, sel, hov, foc, pal);
        }
    }

    void paintDialogButton(DRAWITEMSTRUCT* item) {
        if (!item) return;
        const auto pal = ColorPickerTheme::current();
        const bool primary = (item->CtlID == IDOK);
        const bool pressed = (item->itemState & ODS_SELECTED) != 0;
        const bool focused = (item->itemState & ODS_FOCUS) != 0;
        Graphics g(item->hDC);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
        g.Clear(pal.surface);
        g.ScaleTransform(scale, scale);
        float w = item->rcItem.right / scale;
        float h = item->rcItem.bottom / scale;
        RectF r(1.f, 1.f, w - 2.f, h - 2.f);
        Color fill = primary
            ? (pressed ? mix(pal.accent, Color::Black, 0.18) : pal.accent)
            : (pressed ? pal.activeBg : pal.hoverBg);
        Color edge = primary ? fill : pal.border;
        Color fg = primary ? Color::White : pal.text;
        GraphicsPath p;
        roundPath(p, r, 6.f);
        SolidBrush fb(fill);
        g.FillPath(&fb, &p);
        Pen bp(focused ? pal.accent : edge, focused ? 1.4f : 1.f);
        g.DrawPath(&bp, &p);
        label(g, primary ? L"确定" : L"取消", r, 11.5f, fg, primary, true);
    }

    int hitSwatch(float x, float y) const {
        for (size_t i = 0; i < swatchRects.size(); ++i) {
            if (swatchRects[i].Contains(x, y)) return int(i);
        }
        return -1;
    }

    static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
        auto* self = reinterpret_cast<CustomColorDialog*>(GetWindowLongPtrW(h, GWLP_USERDATA));
        if (m == WM_NCCREATE) {
            self = reinterpret_cast<CustomColorDialog*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);
            SetWindowLongPtrW(h, GWLP_USERDATA, LONG_PTR(self));
            self->hwnd = h;
        }
        if (!self) return DefWindowProcW(h, m, w, l);

        switch (m) {
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(h, &ps);
            RECT rc;
            GetClientRect(h, &rc);
            int pw = std::max(1, int(rc.right));
            int ph = std::max(1, int(rc.bottom));
            Bitmap buffer(pw, ph, PixelFormat32bppARGB);
            {
                Graphics g(&buffer);
                g.SetPageUnit(UnitPixel);
                g.ScaleTransform(self->scale, self->scale);
                self->paintContent(g);
            }
            Graphics dest(dc);
            dest.SetPageUnit(UnitPixel);
            dest.DrawImage(&buffer, Rect(0, 0, pw, ph), 0, 0, pw, ph, UnitPixel);
            EndPaint(h, &ps);
            return 0;
        }
        case WM_DRAWITEM:
            self->paintDialogButton(reinterpret_cast<DRAWITEMSTRUCT*>(l));
            return TRUE;
        case WM_CTLCOLOREDIT: {
            const auto pal = ColorPickerTheme::current();
            HDC dc = reinterpret_cast<HDC>(w);
            SetTextColor(dc, RGB(pal.text.GetR(), pal.text.GetG(), pal.text.GetB()));
            SetBkColor(dc, RGB(pal.inputBg.GetR(), pal.inputBg.GetG(), pal.inputBg.GetB()));
            if (!self->editBgBrush) {
                self->editBgBrush = CreateSolidBrush(RGB(pal.inputBg.GetR(), pal.inputBg.GetG(), pal.inputBg.GetB()));
            }
            return LRESULT(self->editBgBrush);
        }
        case WM_LBUTTONDOWN: {
            float x = GET_X_LPARAM(l) / self->scale;
            float y = GET_Y_LPARAM(l) / self->scale;
            if (self->closeRect.Contains(x, y)) {
                self->cancel();
                return 0;
            }
            if (self->svRect.Contains(x, y)) {
                self->dragMode = 1;
                SetCapture(h);
                SetFocus(h);
                self->updateFromPointer(x, y);
                return 0;
            }
            if (self->hueRect.Contains(x, y)) {
                self->dragMode = 2;
                SetCapture(h);
                SetFocus(h);
                self->updateFromPointer(x, y);
                return 0;
            }
            if (self->previewOrigRect.Contains(x, y)) {
                self->setColorRgba(self->originalColor, true, true, true);
                return 0;
            }
            int sw = self->hitSwatch(x, y);
            if (sw >= 0 && size_t(sw) < self->swatches.size()) {
                self->focusSwatch = sw;
                self->setColorRgba(self->swatches[size_t(sw)].rgba, true, true, true);
                return 0;
            }
            if (self->headerRect.Contains(x, y)) {
                ReleaseCapture();
                SendMessageW(h, WM_NCLBUTTONDOWN, HTCAPTION, 0);
                return 0;
            }
            return 0;
        }
        case WM_LBUTTONDBLCLK: {
            float x = GET_X_LPARAM(l) / self->scale;
            float y = GET_Y_LPARAM(l) / self->scale;
            int sw = self->hitSwatch(x, y);
            if (sw >= 0 && size_t(sw) < self->swatches.size()) {
                self->setColorRgba(self->swatches[size_t(sw)].rgba, true, true, true);
                self->confirm();
                return 0;
            }
            return 0;
        }
        case WM_MOUSEMOVE: {
            float x = GET_X_LPARAM(l) / self->scale;
            float y = GET_Y_LPARAM(l) / self->scale;
            if (self->dragMode != 0) {
                self->updateFromPointer(x, y);
                return 0;
            }
            TRACKMOUSEEVENT tme = {sizeof(tme), TME_LEAVE, h, 0};
            TrackMouseEvent(&tme);
            int nextSw = self->hitSwatch(x, y);
            bool nextClose = self->closeRect.Contains(x, y);
            if (nextSw != self->hoverSwatch || nextClose != self->hoverClose) {
                self->hoverSwatch = nextSw;
                self->hoverClose = nextClose;
                InvalidateRect(h, nullptr, FALSE);
            }
            return 0;
        }
        case WM_LBUTTONUP:
            if (self->dragMode != 0) {
                self->dragMode = 0;
                if (GetCapture() == h) ReleaseCapture();
            }
            return 0;
        case WM_CAPTURECHANGED:
            self->dragMode = 0;
            return 0;
        case WM_MOUSELEAVE:
            if (self->hoverSwatch != -1 || self->hoverClose) {
                self->hoverSwatch = -1;
                self->hoverClose = false;
                InvalidateRect(h, nullptr, FALSE);
            }
            return 0;
        case WM_COMMAND: {
            int id = LOWORD(w), code = HIWORD(w);
            if (id == IDOK) { self->confirm(); return 0; }
            if (id == IDCANCEL) { self->cancel(); return 0; }
            if (code == EN_CHANGE && !self->updatingControls) {
                if (id == 101) self->readHexField();
                else if (id >= 102 && id <= 104) self->readRgbFields();
                return 0;
            }
            return 0;
        }
        case WM_KEYDOWN:
            if (w == VK_ESCAPE) { self->cancel(); return 0; }
            if (w == VK_RETURN) { self->confirm(); return 0; }
            break;
        case WM_CLOSE:
            self->cancel();
            return 0;
        case WM_DESTROY:
            if (self->uiFont) { DeleteObject(self->uiFont); self->uiFont = nullptr; }
            if (self->editBgBrush) { DeleteObject(self->editBgBrush); self->editBgBrush = nullptr; }
            self->hwnd = nullptr;
            break;
        }
        return DefWindowProcW(h, m, w, l);
    }

    static void registerClass() {
        static bool registered = false;
        if (registered) return;
        WNDCLASSW wc = {};
        wc.style = CS_DBLCLKS | CS_DROPSHADOW;
        wc.lpfnWndProc = proc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
        wc.lpszClassName = L"MoleculeStudioCustomColorDialog";
        RegisterClassW(&wc);
        registered = true;
    }

    ColorPickerResult runModal(const ColorPickerOptions& options) {
        opts = options;
        if (opts.title.empty() || opts.title == L"颜色") opts.title = L"更多颜色";
        originalColor = (opts.initialColor & 0xFFFFFF00u) | uint32_t(opts.initialAlpha);
        currentColor = originalColor;
        int r = int((currentColor >> 24) & 255u);
        int g = int((currentColor >> 16) & 255u);
        int b = int((currentColor >> 8) & 255u);
        rgbToHsv(r, g, b, hue, sat, val);
        result = ColorPickerResult{};
        result.color = originalColor;
        result.alpha = opts.initialAlpha;
        finished = false;

        registerClass();
        HWND topOwner = opts.owner ? GetAncestor(opts.owner, GA_ROOT) : nullptr;
        if (!topOwner) topOwner = opts.owner;
        UINT dpi = topOwner ? GetDpiForWindow(topOwner) : 96u;
        if (!dpi) dpi = 96u;
        scale = dpi / 96.f;

        layout();
        const int pxW = std::max(1, int(std::ceil(cardW * scale)));
        const int pxH = std::max(1, int(std::ceil(cardH * scale)));

        int x = 0, y = 0;
        if (opts.hasAnchorRect) {
            if (opts.anchorRight) {
                x = opts.anchorRect.right + int(std::round(6.f * scale));
                y = opts.anchorRect.top;
            } else {
                x = opts.anchorRect.left;
                y = opts.anchorRect.bottom + int(std::round(4.f * scale));
            }
        } else {
            POINT pt = {};
            GetCursorPos(&pt);
            x = pt.x;
            y = pt.y;
        }

        MONITORINFO mi = {};
        mi.cbSize = sizeof(mi);
        HMONITOR mon = topOwner ? MonitorFromWindow(topOwner, MONITOR_DEFAULTTONEAREST)
                                : MonitorFromPoint(POINT{x, y}, MONITOR_DEFAULTTONEAREST);
        if (GetMonitorInfoW(mon, &mi)) {
            if (opts.hasAnchorRect && opts.anchorRight && x + pxW > mi.rcWork.right) {
                x = opts.anchorRect.left - pxW - int(std::round(6.f * scale));
            }
            if (opts.hasAnchorRect && !opts.anchorRight && y + pxH > mi.rcWork.bottom) {
                y = opts.anchorRect.top - pxH - int(std::round(4.f * scale));
            }
            if (x + pxW > mi.rcWork.right) x = mi.rcWork.right - pxW;
            if (x < mi.rcWork.left) x = mi.rcWork.left;
            if (y + pxH > mi.rcWork.bottom) y = mi.rcWork.bottom - pxH;
            if (y < mi.rcWork.top) y = mi.rcWork.top;
        }

        HINSTANCE inst = GetModuleHandleW(nullptr);
        hwnd = CreateWindowExW(
            WS_EX_TOOLWINDOW | WS_EX_CONTROLPARENT,
            L"MoleculeStudioCustomColorDialog",
            studio_i18n::tr(opts.title).c_str(),
            WS_POPUP | WS_CLIPCHILDREN,
            x, y, pxW, pxH,
            topOwner, nullptr, inst, this);
        if (!hwnd) return result;
        enableRoundedWindowCorners(hwnd);

        uiFont = CreateFontW(-MulDiv(12, dpi, 96), 0, 0, 0, FW_NORMAL, 0, 0, 0,
                             DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Microsoft YaHei UI");
        hexEdit = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_BORDER | ES_AUTOHSCROLL | ES_UPPERCASE,
                                  0, 0, 10, 10, hwnd, reinterpret_cast<HMENU>(INT_PTR(101)), inst, nullptr);
        rEdit = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_BORDER | ES_NUMBER | ES_CENTER,
                                0, 0, 10, 10, hwnd, reinterpret_cast<HMENU>(INT_PTR(102)), inst, nullptr);
        gEdit = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_BORDER | ES_NUMBER | ES_CENTER,
                                0, 0, 10, 10, hwnd, reinterpret_cast<HMENU>(INT_PTR(103)), inst, nullptr);
        bEdit = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_BORDER | ES_NUMBER | ES_CENTER,
                                0, 0, 10, 10, hwnd, reinterpret_cast<HMENU>(INT_PTR(104)), inst, nullptr);
        okBtn = CreateWindowExW(0, L"BUTTON", studio_i18n::tr(L"确定").c_str(),
                                WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON | BS_OWNERDRAW,
                                0, 0, 10, 10, hwnd, reinterpret_cast<HMENU>(INT_PTR(IDOK)), inst, nullptr);
        cancelBtn = CreateWindowExW(0, L"BUTTON", studio_i18n::tr(L"取消").c_str(),
                                    WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                                    0, 0, 10, 10, hwnd, reinterpret_cast<HMENU>(INT_PTR(IDCANCEL)), inst, nullptr);
        SendMessageW(hexEdit, EM_SETLIMITTEXT, 7, 0);
        for (HWND e : {rEdit, gEdit, bEdit}) SendMessageW(e, EM_SETLIMITTEXT, 3, 0);
        for (HWND c : {hexEdit, rEdit, gEdit, bEdit, okBtn, cancelBtn}) {
            if (c && uiFont) SendMessageW(c, WM_SETFONT, WPARAM(uiFont), TRUE);
        }

        positionControls();
        syncTextFields(true, true);

        const bool hadDriver = bool(customColorTestDriver());
        const bool wasOwnerEnabled = (!hadDriver && topOwner && IsWindowEnabled(topOwner));
        if (wasOwnerEnabled) EnableWindow(topOwner, FALSE);

        ShowWindow(hwnd, hadDriver ? SW_SHOWNOACTIVATE : SW_SHOWNORMAL);
        UpdateWindow(hwnd);
        if (!hadDriver) {
            SetFocus(hexEdit);
            SendMessageW(hexEdit, EM_SETSEL, 0, -1);
        }

        if (hadDriver) {
            auto driver = customColorTestDriver();
            driver(*this);
            if (!finished) cancel();
        } else {
            MSG msg = {};
            while (!finished && hwnd && IsWindow(hwnd)) {
                BOOL got = GetMessageW(&msg, nullptr, 0, 0);
                if (got <= 0) {
                    if (got == 0) PostQuitMessage(int(msg.wParam));
                    break;
                }
                if (msg.message == WM_KEYDOWN && (msg.hwnd == hwnd || IsChild(hwnd, msg.hwnd))) {
                    if (msg.wParam == VK_ESCAPE) {
                        cancel();
                        continue;
                    }
                    if (msg.wParam == VK_RETURN && msg.hwnd != cancelBtn) {
                        confirm();
                        continue;
                    }
                }
                if (IsDialogMessageW(hwnd, &msg)) continue;
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
        }

        if (wasOwnerEnabled && IsWindow(topOwner)) {
            EnableWindow(topOwner, TRUE);
        }
        if (hwnd && IsWindow(hwnd)) {
            DestroyWindow(hwnd);
        }
        hwnd = nullptr;
        if (wasOwnerEnabled && IsWindow(topOwner)) {
            SetActiveWindow(topOwner);
        }
        return result;
    }
};

struct ColorPopover {
    static float shadowPad() { return 8.f; }

    ColorPickerOptions opts;
    ColorPickerResult result;
    bool wantsMore = false;
    bool finished = false;

    HWND hwnd = nullptr;
    HWND tip = nullptr;
    HFONT tipFont = nullptr;
    UINT tipFontDpi = 0;
    std::wstring tipText;
    float scale = 1.f;
    POINT screenPos = {0, 0};

    // Layout geometry in DIPs (relative to layered window including shadowPad)
    float cardW = 152.f;
    float cardH = 148.f;
    RectF cardRect;
    RectF noFillRect;
    std::vector<RectF> primaryRects;
    std::vector<RectF> extraRects;
    RectF transparencyLabelRect;
    RectF transparencyTrackRect;
    RectF resetRect;
    RectF moreRect;

    // Interactive state
    // Focus encoding:
    //   -1: none
    //   -2: noFill
    //   0..7: primary swatches
    //   100..: extra swatches (100 + idx)
    //   -3: transparency track
    //   -4: reset
    //   -5: more colors
    int hoverTarget = -1;
    int focusTarget = 0;
    bool draggingAlpha = false;
    int transparencyPercent = 0; // 0 (opaque) .. 100 (fully transparent)

    static constexpr UINT kTipTimer = 301;

    static int alphaToPercent(uint8_t alpha) {
        int pct = int(std::lround((255.0 - double(alpha)) * 100.0 / 255.0));
        pct = ((pct + 5) / 10) * 10;
        return std::max(0, std::min(100, pct));
    }

    static uint8_t percentToAlpha(int percent) {
        percent = std::max(0, std::min(100, percent));
        return uint8_t(((100 - percent) * 255 + 50) / 100);
    }

    void layout() {
        const float padX = 11.f;
        const float padY = 9.f;
        const float cell = 26.f;
        const float gap = 8.f;
        const float gridW = 4.f * cell + 3.f * gap; // 128
        const float contentW = opts.showTransparency ? std::max(gridW, 152.f) : gridW;
        cardW = padX * 2.f + contentW;

        const float ox = shadowPad();
        const float oy = shadowPad();
        float y = oy + padY;

        // Simple Color caption
        y += 18.f + 6.f;

        // Optional No Fill button
        noFillRect = RectF();
        if (opts.showNoFill) {
            noFillRect = RectF(ox + padX, y, contentW, 26.f);
            y += 26.f + 7.f;
        }

        // Primary 2x4 rounded-square swatches (centered if contentW > gridW)
        const float gridStartX = ox + padX + (contentW - gridW) * 0.5f;
        primaryRects.clear();
        for (int i = 0; i < 8; ++i) {
            int col = i % 4, row = i / 4;
            primaryRects.push_back(RectF(gridStartX + col * (cell + gap), y + row * (cell + gap), cell, cell));
        }
        y += 2.f * cell + gap;

        // Optional extra 4-per-row swatches (e.g., shape fill soft presets)
        extraRects.clear();
        if (!opts.extraSwatches.empty()) {
            y += 6.f;
            int rows = int((opts.extraSwatches.size() + 3) / 4);
            for (size_t i = 0; i < opts.extraSwatches.size(); ++i) {
                int col = int(i) % 4, row = int(i) / 4;
                extraRects.push_back(RectF(gridStartX + col * (cell + gap), y + row * (cell + gap), cell, cell));
            }
            y += rows * cell + std::max(0, rows - 1) * gap;
        }

        // Optional Transparency bar
        transparencyLabelRect = RectF();
        transparencyTrackRect = RectF();
        if (opts.showTransparency) {
            y += 7.f; // divider space
            transparencyLabelRect = RectF(ox + padX, y + 3.f, contentW, 16.f);
            y += 20.f;
            transparencyTrackRect = RectF(ox + padX, y, contentW, 20.f);
            y += 20.f;
        }

        // Optional Reset button
        resetRect = RectF();
        if (opts.showReset) {
            y += 7.f;
            resetRect = RectF(ox + padX, y, contentW, 26.f);
            y += 26.f;
        }

        // Divider + "更多颜色…"
        y += 8.f + 1.f + 6.f;
        moreRect = RectF(ox + padX, y, contentW, 26.f);
        y += 26.f + padY;

        cardH = y - oy;
        cardRect = RectF(ox, oy, cardW, cardH);
    }

    RECT cardScreenRect() const {
        const int padPx = int(std::round(shadowPad() * scale));
        const int totalW = std::max(1, int(std::ceil((cardW + shadowPad() * 2.f) * scale)));
        const int totalH = std::max(1, int(std::ceil((cardH + shadowPad() * 2.f) * scale)));
        const int cardWPx = std::max(1, totalW - padPx * 2);
        const int cardHPx = std::max(1, totalH - padPx * 2);
        return RECT{
            screenPos.x + padPx,
            screenPos.y + padPx,
            screenPos.x + padPx + cardWPx,
            screenPos.y + padPx + cardHPx
        };
    }

    int hitTest(float x, float y) const {
        if (opts.showNoFill && noFillRect.Contains(x, y)) return -2;
        for (size_t i = 0; i < primaryRects.size(); ++i) {
            if (primaryRects[i].Contains(x, y)) return int(i);
        }
        for (size_t i = 0; i < extraRects.size(); ++i) {
            if (extraRects[i].Contains(x, y)) return 100 + int(i);
        }
        if (opts.showTransparency && transparencyTrackRect.Contains(x, y)) return -3;
        if (opts.showReset && resetRect.Contains(x, y)) return -4;
        if (moreRect.Contains(x, y)) return -5;
        return -1;
    }

    void paintContent(Graphics& g) const {
        const auto pal = ColorPickerTheme::current();
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
        g.Clear(Color(0, 0, 0, 0));

        // Subtle multi-layer soft elevation shadow around card
        for (int pass = 0; pass < 3; ++pass) {
            float expand = float(3 - pass);
            float dy = float(2 + (2 - pass));
            BYTE alpha = pal.dark ? BYTE(22 + pass * 16) : BYTE(7 + pass * 5);
            GraphicsPath sp;
            roundPath(sp, RectF(cardRect.X - expand * 0.5f, cardRect.Y + dy,
                                cardRect.Width + expand, cardRect.Height),
                      10.f + expand * 0.4f);
            SolidBrush sb(Color(alpha, 15, 23, 42));
            g.FillPath(&sb, &sp);
        }

        // Card surface + subtle outline
        GraphicsPath cardPath;
        roundPath(cardPath, cardRect, 10.f);
        SolidBrush surfBrush(pal.surface);
        g.FillPath(&surfBrush, &cardPath);
        Pen borderPen(pal.border, 1.f);
        g.DrawPath(&borderPen, &cardPath);

        // Simple caption
        const float padX = 11.f;
        const float padY = 9.f;
        std::wstring caption = opts.title.empty() ? std::wstring(L"颜色") : opts.title;
        label(g, caption, RectF(cardRect.X + padX + 2.f, cardRect.Y + padY, cardRect.Width - padX * 2.f - 4.f, 18.f),
              11.f, pal.mutedText, true, false);

        // Optional No Fill button
        if (opts.showNoFill) {
            const bool active = opts.noFillActive;
            const bool hot = (hoverTarget == -2 || focusTarget == -2);
            if (active || hot) {
                GraphicsPath np;
                roundPath(np, noFillRect, 6.f);
                SolidBrush nb(active ? pal.activeBg : pal.hoverBg);
                g.FillPath(&nb, &np);
                if (active || focusTarget == -2) {
                    Pen bp(active ? pal.activeBorder : pal.accent, 1.f);
                    g.DrawPath(&bp, &np);
                }
            }
            // Small diagonal-slash swatch icon
            RectF iconBox(noFillRect.X + 7.f, noFillRect.Y + 5.f, 16.f, 16.f);
            GraphicsPath ib;
            roundPath(ib, iconBox, 3.5f);
            SolidBrush wb(Color::White);
            g.FillPath(&wb, &ib);
            Pen ip(pal.border, 1.f);
            g.DrawPath(&ip, &ib);
            Pen slash(Color(255, 220, 38, 38), 1.4f);
            g.DrawLine(&slash, iconBox.X + 2.5f, iconBox.GetBottom() - 2.5f,
                       iconBox.GetRight() - 2.5f, iconBox.Y + 2.5f);
            label(g, opts.noFillLabel, RectF(noFillRect.X + 29.f, noFillRect.Y, noFillRect.Width - 34.f, noFillRect.Height),
                  11.f, active ? pal.accent : pal.text, active, false);
        }

        // Primary 2x4 swatches
        const auto& prim = primaryColorSwatches();
        for (size_t i = 0; i < prim.size() && i < primaryRects.size(); ++i) {
            bool sel = !(opts.showNoFill && opts.noFillActive) && sameRgb(opts.initialColor, prim[i].rgba);
            bool hov = (hoverTarget == int(i));
            bool foc = (focusTarget == int(i));
            paintSwatchTile(g, primaryRects[i], prim[i].rgba, sel, hov, foc, pal);
        }

        // Optional extra swatches
        for (size_t i = 0; i < opts.extraSwatches.size() && i < extraRects.size(); ++i) {
            bool sel = !(opts.showNoFill && opts.noFillActive) && sameRgb(opts.initialColor, opts.extraSwatches[i].rgba);
            bool hov = (hoverTarget == 100 + int(i));
            bool foc = (focusTarget == 100 + int(i));
            paintSwatchTile(g, extraRects[i], opts.extraSwatches[i].rgba, sel, hov, foc, pal);
        }

        // Optional Transparency bar
        if (opts.showTransparency) {
            Pen divPen(pal.divider, 1.f);
            float dy = transparencyLabelRect.Y - 4.f;
            g.DrawLine(&divPen, cardRect.X + padX, dy, cardRect.GetRight() - padX, dy);

            label(g, L"填充透明度", RectF(transparencyLabelRect.X, transparencyLabelRect.Y,
                                          transparencyLabelRect.Width - 36.f, transparencyLabelRect.Height),
                  10.5f, pal.mutedText, false, false);
            std::wstring pctText = std::to_wstring(transparencyPercent) + L"%";
            label(g, pctText, RectF(transparencyLabelRect.GetRight() - 36.f, transparencyLabelRect.Y,
                                    36.f, transparencyLabelRect.Height),
                  10.5f, pal.text, true, true, true);

            // Track
            const float trackH = 6.f;
            RectF track(transparencyTrackRect.X + 4.f,
                        transparencyTrackRect.Y + (transparencyTrackRect.Height - trackH) * 0.5f,
                        transparencyTrackRect.Width - 8.f, trackH);
            if (focusTarget == -3) {
                GraphicsPath fp;
                roundPath(fp, transparencyTrackRect, 5.f);
                Pen fpen(pal.accent, 1.f);
                g.DrawPath(&fpen, &fp);
            }
            GraphicsPath tp;
            roundPath(tp, track, 3.f);
            SolidBrush trackBg(pal.dark ? Color(255, 58, 66, 80) : Color(255, 226, 232, 240));
            g.FillPath(&trackBg, &tp);

            float frac = float(transparencyPercent) / 100.f;
            float fillW = std::max(6.f, track.Width * frac);
            if (transparencyPercent > 0) {
                GraphicsPath afp;
                roundPath(afp, RectF(track.X, track.Y, fillW, track.Height), 3.f);
                SolidBrush ab(pal.accent);
                g.FillPath(&ab, &afp);
            }

            float thumbX = track.X + track.Width * frac;
            float thumbY = track.Y + track.Height * 0.5f;
            SolidBrush thumbFill(Color::White);
            Pen thumbPen(pal.accent, 1.8f);
            g.FillEllipse(&thumbFill, thumbX - 5.5f, thumbY - 5.5f, 11.f, 11.f);
            g.DrawEllipse(&thumbPen, thumbX - 5.5f, thumbY - 5.5f, 11.f, 11.f);
        }

        // Optional Reset button
        if (opts.showReset) {
            bool hot = (hoverTarget == -4 || focusTarget == -4);
            if (hot) {
                GraphicsPath rp;
                roundPath(rp, resetRect, 6.f);
                SolidBrush rb(pal.hoverBg);
                g.FillPath(&rb, &rp);
                if (focusTarget == -4) {
                    Pen bp(pal.accent, 1.f);
                    g.DrawPath(&bp, &rp);
                }
            }
            label(g, opts.resetLabel, resetRect, 12.f, hot ? pal.accent : pal.text, false, true);
        }

        // Divider + "更多颜色…"
        Pen divPen(pal.divider, 1.f);
        float ruleY = moreRect.Y - 7.f;
        g.DrawLine(&divPen, cardRect.X + padX, ruleY, cardRect.GetRight() - padX, ruleY);

        bool moreHot = (hoverTarget == -5 || focusTarget == -5);
        if (moreHot) {
            GraphicsPath mp;
            roundPath(mp, moreRect, 6.f);
            SolidBrush mb(pal.hoverBg);
            g.FillPath(&mb, &mp);
            if (focusTarget == -5) {
                Pen bp(pal.accent, 1.f);
                g.DrawPath(&bp, &mp);
            }
        }
        // Subtle 4-dot palette glyph on left of "更多颜色…"
        {
            const float gx = moreRect.X + 8.f;
            const float gy = moreRect.Y + (moreRect.Height - 12.f) * 0.5f;
            const Color dots[4] = {
                Color(255, 37, 99, 235),
                Color(255, 220, 38, 38),
                Color(255, 22, 163, 74),
                Color(255, 234, 179, 8)
            };
            for (int d = 0; d < 4; ++d) {
                SolidBrush db(dots[d]);
                g.FillEllipse(&db, gx + (d % 2) * 6.5f, gy + (d / 2) * 6.5f, 5.f, 5.f);
            }
        }
        label(g, L"更多颜色…", RectF(moreRect.X + 26.f, moreRect.Y, moreRect.Width - 30.f, moreRect.Height),
              12.f, moreHot ? pal.accent : pal.text, false, false);
    }

    void updateVisual() {
        if (!hwnd) return;
        const int pxW = std::max(1, int(std::ceil((cardW + shadowPad() * 2.f) * scale)));
        const int pxH = std::max(1, int(std::ceil((cardH + shadowPad() * 2.f) * scale)));

        HDC screenDC = GetDC(nullptr);
        if (!screenDC) return;
        HDC memDC = CreateCompatibleDC(screenDC);
        BITMAPINFO bmi = {};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = pxW;
        bmi.bmiHeader.biHeight = -pxH;
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;
        void* bits = nullptr;
        HBITMAP dib = CreateDIBSection(screenDC, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (memDC && dib && bits) {
            HGDIOBJ oldBmp = SelectObject(memDC, dib);
            {
                Bitmap bmp(pxW, pxH, pxW * 4, PixelFormat32bppPARGB, static_cast<BYTE*>(bits));
                Graphics g(&bmp);
                g.SetPageUnit(UnitPixel);
                g.ScaleTransform(scale, scale);
                paintContent(g);
            }
            SIZE size = {pxW, pxH};
            POINT src = {0, 0};
            BLENDFUNCTION blend = {};
            blend.BlendOp = AC_SRC_OVER;
            blend.SourceConstantAlpha = 255;
            blend.AlphaFormat = AC_SRC_ALPHA;
            UpdateLayeredWindow(hwnd, screenDC, &screenPos, &size, memDC, &src, 0, &blend, ULW_ALPHA);
            SelectObject(memDC, oldBmp);
        }
        if (dib) DeleteObject(dib);
        if (memDC) DeleteDC(memDC);
        ReleaseDC(nullptr, screenDC);
    }

    void positionWindow(bool activate) {
        if (!hwnd) return;
        const int padPx = int(std::round(shadowPad() * scale));
        const int totalW = std::max(1, int(std::ceil((cardW + shadowPad() * 2.f) * scale)));
        const int totalH = std::max(1, int(std::ceil((cardH + shadowPad() * 2.f) * scale)));
        const int cardWPx = std::max(1, totalW - padPx * 2);
        const int cardHPx = std::max(1, totalH - padPx * 2);
        const int marginPx = padPx;

        int cardX = 0, cardY = 0;
        if (opts.hasAnchorRect) {
            if (opts.anchorRight) {
                cardX = opts.anchorRect.right + int(std::round(6.f * scale));
                cardY = opts.anchorRect.top - int(std::round(12.f * scale));
            } else {
                cardX = opts.anchorRect.left;
                cardY = opts.anchorRect.bottom + int(std::round(4.f * scale));
            }
        } else {
            POINT pt = {};
            GetCursorPos(&pt);
            cardX = pt.x;
            cardY = pt.y + int(std::round(4.f * scale));
        }

        MONITORINFO mi = {};
        mi.cbSize = sizeof(mi);
        HMONITOR mon = opts.owner ? MonitorFromWindow(opts.owner, MONITOR_DEFAULTTONEAREST)
                                  : MonitorFromPoint(POINT{cardX, cardY}, MONITOR_DEFAULTTONEAREST);
        const bool hasMonitor = GetMonitorInfoW(mon, &mi) != 0;

        if (opts.hasClampRect && opts.clampRect.right > opts.clampRect.left &&
            opts.clampRect.bottom > opts.clampRect.top) {
            int topLimit = opts.clampRect.top + marginPx;
            int bottomLimit = opts.clampRect.bottom - marginPx;
            int rightLimit = opts.clampRect.right - marginPx;
            if (hasMonitor) {
                topLimit = std::max(topLimit, int(mi.rcWork.top) + marginPx);
                bottomLimit = std::min(bottomLimit, int(mi.rcWork.bottom) - marginPx);
                rightLimit = std::min(rightLimit, int(mi.rcWork.right) - marginPx);
            }
            if (cardY + cardHPx > bottomLimit) cardY = bottomLimit - cardHPx;
            if (cardY < topLimit && (bottomLimit - topLimit) >= cardHPx) cardY = topLimit;
            if (cardX + cardWPx > rightLimit && rightLimit - cardWPx >= opts.clampRect.left) {
                cardX = rightLimit - cardWPx;
            }
        }

        if (hasMonitor) {
            if (opts.hasAnchorRect && opts.anchorRight && cardX + cardWPx > mi.rcWork.right) {
                cardX = opts.anchorRect.left - cardWPx - int(std::round(6.f * scale));
            }
            if (opts.hasAnchorRect && !opts.anchorRight && cardY + cardHPx > mi.rcWork.bottom) {
                int aboveY = opts.anchorRect.top - cardHPx - int(std::round(4.f * scale));
                if (aboveY >= mi.rcWork.top) cardY = aboveY;
            }
            if (cardX + cardWPx > mi.rcWork.right) cardX = mi.rcWork.right - cardWPx;
            if (cardX < mi.rcWork.left) cardX = mi.rcWork.left;
            if (cardY + cardHPx > mi.rcWork.bottom) cardY = mi.rcWork.bottom - cardHPx;
            if (cardY < mi.rcWork.top) cardY = mi.rcWork.top;
        }

        screenPos = {cardX - padPx, cardY - padPx};
        updateVisual();
        SetWindowPos(hwnd, HWND_TOP, screenPos.x, screenPos.y, totalW, totalH,
                     SWP_SHOWWINDOW | (activate ? 0 : SWP_NOACTIVATE));
        if (activate) SetFocus(hwnd);
    }

    void hideTip() {
        if (hwnd) KillTimer(hwnd, kTipTimer);
        if (tip && IsWindow(tip)) {
            TOOLINFOW info = {};
            info.cbSize = sizeof(info);
            info.hwnd = hwnd;
            info.uId = 1;
            SendMessageW(tip, TTM_TRACKACTIVATE, FALSE, LPARAM(&info));
        }
    }

    void showTipForTarget(int target) {
        if (!hwnd) return;
        const ColorSwatch* sw = nullptr;
        RectF r;
        if (target >= 0 && target < 8) {
            sw = &primaryColorSwatches()[size_t(target)];
            r = primaryRects[size_t(target)];
        } else if (target >= 100 && size_t(target - 100) < opts.extraSwatches.size()) {
            sw = &opts.extraSwatches[size_t(target - 100)];
            r = extraRects[size_t(target - 100)];
        }
        if (!sw) return;

        std::wstring name = sw->name ? studio_i18n::tr(sw->name) : std::wstring();
        tipText = name.empty() ? formatHexRgba(sw->rgba) : (name + L"  " + formatHexRgba(sw->rgba));

        if (!tip) {
            tip = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, TOOLTIPS_CLASSW, nullptr,
                WS_POPUP | TTS_NOPREFIX, 0, 0, 0, 0, hwnd, nullptr, GetModuleHandleW(nullptr), nullptr);
            if (!tip) return;
            TOOLINFOW info = {};
            info.cbSize = sizeof(info);
            info.uFlags = TTF_TRACK | TTF_ABSOLUTE | TTF_TRANSPARENT;
            info.hwnd = hwnd;
            info.uId = 1;
            info.lpszText = const_cast<LPWSTR>(tipText.c_str());
            SendMessageW(tip, TTM_ADDTOOLW, 0, LPARAM(&info));
        }
        UINT dpi = GetDpiForWindow(hwnd);
        if (!dpi) dpi = 96;
        if (!tipFont || tipFontDpi != dpi) {
            if (HFONT f = CreateFontW(-MulDiv(12, dpi, 96), 0, 0, 0, FW_NORMAL, 0, 0, 0,
                                      DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Microsoft YaHei UI")) {
                SendMessageW(tip, WM_SETFONT, WPARAM(f), TRUE);
                if (tipFont) DeleteObject(tipFont);
                tipFont = f;
                tipFontDpi = dpi;
            }
        }
        TOOLINFOW info = {};
        info.cbSize = sizeof(info);
        info.hwnd = hwnd;
        info.uId = 1;
        info.lpszText = const_cast<LPWSTR>(tipText.c_str());
        SendMessageW(tip, TTM_UPDATETIPTEXTW, 0, LPARAM(&info));
        POINT pt = {
            screenPos.x + int(std::round(r.X * scale)),
            screenPos.y + int(std::round((r.GetBottom() + 4.f) * scale))
        };
        SendMessageW(tip, TTM_TRACKPOSITION, 0, MAKELPARAM(pt.x, pt.y));
        SendMessageW(tip, TTM_TRACKACTIVATE, TRUE, LPARAM(&info));
    }

    void selectTarget(int target) {
        if (target == -2 && opts.showNoFill) {
            result.action = ColorPickerAction::NoFill;
            result.color = opts.initialColor;
            result.alpha = opts.initialAlpha;
            finished = true;
            return;
        }
        if (target >= 0 && target < 8) {
            uint32_t c = primaryColorSwatches()[size_t(target)].rgba;
            result.action = ColorPickerAction::ColorSelected;
            result.color = (c & 0xFFFFFF00u) | uint32_t(opts.initialAlpha);
            result.alpha = opts.initialAlpha;
            finished = true;
            return;
        }
        if (target >= 100 && size_t(target - 100) < opts.extraSwatches.size()) {
            uint32_t c = opts.extraSwatches[size_t(target - 100)].rgba;
            result.action = ColorPickerAction::ColorSelected;
            result.color = (c & 0xFFFFFF00u) | uint32_t(opts.initialAlpha);
            result.alpha = opts.initialAlpha;
            finished = true;
            return;
        }
        if (target == -3 && opts.showTransparency) {
            result.action = ColorPickerAction::AlphaChanged;
            result.alpha = percentToAlpha(transparencyPercent);
            result.color = (opts.initialColor & 0xFFFFFF00u) | uint32_t(result.alpha);
            finished = true;
            return;
        }
        if (target == -4 && opts.showReset) {
            result.action = ColorPickerAction::Reset;
            result.color = opts.initialColor;
            result.alpha = opts.initialAlpha;
            finished = true;
            return;
        }
        if (target == -5) {
            wantsMore = true;
            finished = true;
            return;
        }
    }

    void updateAlphaFromX(float x) {
        const float left = transparencyTrackRect.X + 4.f;
        const float width = std::max(1.f, transparencyTrackRect.Width - 8.f);
        double frac = std::max(0.0, std::min(1.0, double(x - left) / double(width)));
        int pct = int(std::lround(frac * 10.0)) * 10;
        pct = std::max(0, std::min(100, pct));
        if (pct != transparencyPercent) {
            transparencyPercent = pct;
            updateVisual();
        }
    }

    std::vector<int> focusOrder() const {
        std::vector<int> order;
        if (opts.showNoFill) order.push_back(-2);
        for (int i = 0; i < 8; ++i) order.push_back(i);
        for (size_t i = 0; i < opts.extraSwatches.size(); ++i) order.push_back(100 + int(i));
        if (opts.showTransparency) order.push_back(-3);
        if (opts.showReset) order.push_back(-4);
        order.push_back(-5);
        return order;
    }

    void moveFocus(WPARAM key) {
        const auto order = focusOrder();
        if (order.empty()) return;
        int cur = focusTarget;
        auto it = std::find(order.begin(), order.end(), cur);
        size_t idx = (it == order.end()) ? 0 : size_t(it - order.begin());

        if (cur == -3 && opts.showTransparency && (key == VK_LEFT || key == VK_RIGHT)) {
            int delta = (key == VK_LEFT) ? -10 : 10;
            transparencyPercent = std::max(0, std::min(100, transparencyPercent + delta));
            updateVisual();
            return;
        }

        if (key == VK_TAB) {
            bool rev = (GetKeyState(VK_SHIFT) < 0);
            idx = rev ? (idx + order.size() - 1) % order.size() : (idx + 1) % order.size();
            focusTarget = order[idx];
            updateVisual();
            return;
        }

        if (key == VK_LEFT) {
            idx = (idx + order.size() - 1) % order.size();
            focusTarget = order[idx];
        } else if (key == VK_RIGHT) {
            idx = (idx + 1) % order.size();
            focusTarget = order[idx];
        } else if (key == VK_UP) {
            if (cur >= 4 && cur < 8) focusTarget = cur - 4;
            else if (cur >= 100 && cur - 100 >= 4) focusTarget = cur - 4;
            else if (cur >= 100 && cur - 100 < 4) focusTarget = 4 + (cur - 100);
            else if (cur >= 0 && cur < 4) focusTarget = opts.showNoFill ? -2 : order.back();
            else {
                idx = (idx + order.size() - 1) % order.size();
                focusTarget = order[idx];
            }
        } else if (key == VK_DOWN) {
            if (cur >= 0 && cur < 4) focusTarget = cur + 4;
            else if (cur >= 4 && cur < 8) {
                if (!opts.extraSwatches.empty()) {
                    int col = cur - 4;
                    focusTarget = 100 + std::min(col, int(opts.extraSwatches.size()) - 1);
                } else {
                    focusTarget = opts.showTransparency ? -3 : (opts.showReset ? -4 : -5);
                }
            } else if (cur >= 100) {
                int ei = cur - 100;
                if (ei + 4 < int(opts.extraSwatches.size())) focusTarget = cur + 4;
                else focusTarget = opts.showTransparency ? -3 : (opts.showReset ? -4 : -5);
            } else {
                idx = (idx + 1) % order.size();
                focusTarget = order[idx];
            }
        }
        updateVisual();
    }

    static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
        auto* self = reinterpret_cast<ColorPopover*>(GetWindowLongPtrW(h, GWLP_USERDATA));
        if (m == WM_NCCREATE) {
            self = reinterpret_cast<ColorPopover*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);
            SetWindowLongPtrW(h, GWLP_USERDATA, LONG_PTR(self));
            self->hwnd = h;
        }
        if (!self) return DefWindowProcW(h, m, w, l);

        switch (m) {
        case WM_ERASEBKGND:
            return 1;
        case WM_ACTIVATE:
            if (LOWORD(w) == WA_INACTIVE && !self->finished) {
                self->result.action = ColorPickerAction::Cancelled;
                self->finished = true;
            }
            return 0;
        case WM_CANCELMODE:
            if (!self->finished) {
                self->result.action = ColorPickerAction::Cancelled;
                self->finished = true;
            }
            return 0;
        case WM_MOUSEMOVE: {
            float x = GET_X_LPARAM(l) / self->scale;
            float y = GET_Y_LPARAM(l) / self->scale;
            if (self->draggingAlpha) {
                self->updateAlphaFromX(x);
                return 0;
            }
            TRACKMOUSEEVENT tme = {sizeof(tme), TME_LEAVE, h, 0};
            TrackMouseEvent(&tme);
            int next = self->hitTest(x, y);
            if (next != self->hoverTarget) {
                self->hoverTarget = next;
                self->hideTip();
                if (next >= 0) SetTimer(h, kTipTimer, 360, nullptr);
                self->updateVisual();
            }
            return 0;
        }
        case WM_MOUSELEAVE:
            self->hideTip();
            if (self->hoverTarget != -1) {
                self->hoverTarget = -1;
                self->updateVisual();
            }
            return 0;
        case WM_LBUTTONDOWN: {
            float x = GET_X_LPARAM(l) / self->scale;
            float y = GET_Y_LPARAM(l) / self->scale;
            self->hideTip();
            if (!self->cardRect.Contains(x, y)) {
                self->result.action = ColorPickerAction::Cancelled;
                self->finished = true;
                return 0;
            }
            int hit = self->hitTest(x, y);
            if (hit == -3 && self->opts.showTransparency) {
                self->draggingAlpha = true;
                self->focusTarget = -3;
                SetCapture(h);
                self->updateAlphaFromX(x);
            }
            return 0;
        }
        case WM_LBUTTONUP: {
            float x = GET_X_LPARAM(l) / self->scale;
            float y = GET_Y_LPARAM(l) / self->scale;
            if (self->draggingAlpha) {
                self->draggingAlpha = false;
                if (GetCapture() == h) ReleaseCapture();
                self->updateAlphaFromX(x);
                self->selectTarget(-3);
                return 0;
            }
            int hit = self->hitTest(x, y);
            if (hit != -1) {
                self->selectTarget(hit);
            } else if (!self->cardRect.Contains(x, y)) {
                self->result.action = ColorPickerAction::Cancelled;
                self->finished = true;
            }
            return 0;
        }
        case WM_RBUTTONUP:
            self->result.action = ColorPickerAction::Cancelled;
            self->finished = true;
            return 0;
        case WM_TIMER:
            if (w == kTipTimer) {
                KillTimer(h, kTipTimer);
                if (self->hoverTarget >= 0) self->showTipForTarget(self->hoverTarget);
                return 0;
            }
            break;
        case WM_KEYDOWN:
            if (w == VK_ESCAPE) {
                self->result.action = ColorPickerAction::Cancelled;
                self->finished = true;
                return 0;
            }
            if (w == VK_RETURN || w == VK_SPACE) {
                self->selectTarget(self->focusTarget);
                return 0;
            }
            if (w == VK_LEFT || w == VK_RIGHT || w == VK_UP || w == VK_DOWN || w == VK_TAB) {
                self->moveFocus(w);
                return 0;
            }
            return 0;
        case WM_NCDESTROY:
            self->hideTip();
            if (self->tip) { DestroyWindow(self->tip); self->tip = nullptr; }
            if (self->tipFont) { DeleteObject(self->tipFont); self->tipFont = nullptr; }
            self->hwnd = nullptr;
            break;
        }
        return DefWindowProcW(h, m, w, l);
    }

    static void registerClass() {
        static bool registered = false;
        if (registered) return;
        WNDCLASSW wc = {};
        wc.lpfnWndProc = proc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
        wc.lpszClassName = L"MoleculeStudioColorPopover";
        RegisterClassW(&wc);
        registered = true;
    }

    void initFocus() {
        focusTarget = 0;
        if (opts.showNoFill && opts.noFillActive) {
            focusTarget = -2;
            return;
        }
        const auto& prim = primaryColorSwatches();
        for (int i = 0; i < 8; ++i) {
            if (sameRgb(opts.initialColor, prim[size_t(i)].rgba)) {
                focusTarget = i;
                return;
            }
        }
        for (size_t i = 0; i < opts.extraSwatches.size(); ++i) {
            if (sameRgb(opts.initialColor, opts.extraSwatches[i].rgba)) {
                focusTarget = 100 + int(i);
                return;
            }
        }
    }

    ColorPickerResult runModal(const ColorPickerOptions& options) {
        opts = options;
        result = ColorPickerResult{};
        result.color = opts.initialColor;
        result.alpha = opts.initialAlpha;
        wantsMore = false;
        finished = false;
        hoverTarget = -1;
        draggingAlpha = false;
        transparencyPercent = alphaToPercent(opts.initialAlpha);
        initFocus();

        registerClass();
        HWND topOwner = opts.owner ? GetAncestor(opts.owner, GA_ROOT) : nullptr;
        if (!topOwner) topOwner = opts.owner;
        UINT dpi = topOwner ? GetDpiForWindow(topOwner) : 96u;
        if (!dpi) dpi = 96u;
        scale = dpi / 96.f;

        layout();
        hwnd = CreateWindowExW(
            WS_EX_TOOLWINDOW | WS_EX_LAYERED,
            L"MoleculeStudioColorPopover",
            studio_i18n::tr(opts.title).c_str(),
            WS_POPUP,
            0, 0, 10, 10,
            topOwner, nullptr, GetModuleHandleW(nullptr), this);
        if (!hwnd) return result;

        const bool hadDriver = bool(colorPopoverTestDriver());
        positionWindow(!hadDriver);

        if (hadDriver) {
            auto driver = colorPopoverTestDriver();
            driver(*this);
            if (!finished) {
                result.action = ColorPickerAction::Cancelled;
                finished = true;
            }
        } else {
            MSG msg = {};
            while (!finished && hwnd && IsWindow(hwnd)) {
                BOOL got = GetMessageW(&msg, nullptr, 0, 0);
                if (got <= 0) {
                    if (got == 0) PostQuitMessage(int(msg.wParam));
                    break;
                }
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
        }

        if (hwnd && IsWindow(hwnd)) DestroyWindow(hwnd);
        hwnd = nullptr;
        return result;
    }
};

inline ColorPickerResult pickColor(const ColorPickerOptions& options) {
    if (options.startExpanded) {
        CustomColorDialog dlg;
        return dlg.runModal(options);
    }
    ColorPopover popover;
    auto res = popover.runModal(options);
    if (popover.wantsMore) {
        CustomColorDialog dlg;
        ColorPickerOptions expanded = options;
        expanded.startExpanded = true;
        return dlg.runModal(expanded);
    }
    return res;
}

// Compatibility adapter for any legacy CHOOSECOLORW caller routed through studio_i18n::chooseColor.
inline BOOL chooseColorCompat(CHOOSECOLORW* value) {
    if (!value) return FALSE;
    ColorPickerOptions opts;
    opts.owner = value->hwndOwner;
    opts.title = L"颜色";
    opts.initialColor = colorRefToRgba(value->rgbResult, 255u);
    opts.initialAlpha = 255u;
    auto res = pickColor(opts);
    if (res.action == ColorPickerAction::ColorSelected) {
        value->rgbResult = rgbaToColorRef(res.color);
        return TRUE;
    }
    return FALSE;
}

inline void registerColorPickerBridge() {
    studio_i18n::colorPickerHandler() = &chooseColorCompat;
}

} // namespace studio_ui
