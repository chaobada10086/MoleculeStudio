#pragma once
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

namespace settings_visuals {

struct Palette {
    bool highContrast = false;
    Gdiplus::Color shellBg;
    Gdiplus::Color navBg;
    Gdiplus::Color headerBg;
    Gdiplus::Color footerBg;
    Gdiplus::Color cardBg;
    Gdiplus::Color cardBorder;
    Gdiplus::Color divider;
    Gdiplus::Color hairline;
    Gdiplus::Color ink;
    Gdiplus::Color muted;
    Gdiplus::Color accent;
    Gdiplus::Color strong;
    Gdiplus::Color selected;
    Gdiplus::Color hover;
    Gdiplus::Color soft;
    Gdiplus::Color inputBg;
    Gdiplus::Color inputReadOnlyBg;
    Gdiplus::Color inputBorder;
    Gdiplus::Color inputBorderHover;
    Gdiplus::Color inputBorderDisabled;
    Gdiplus::Color badgeBg;
    Gdiplus::Color badgeBorder;
    Gdiplus::Color warnBg;
    Gdiplus::Color warnBorder;
    Gdiplus::Color warnInk;
    Gdiplus::Color okBg;
    Gdiplus::Color okBorder;
    Gdiplus::Color okInk;
};

inline bool isHighContrast() {
    static ULONGLONG lastCheck = 0;
    static bool cached = false;
    const ULONGLONG now = GetTickCount64();
    if (!lastCheck || now - lastCheck >= 1000) {
        HIGHCONTRASTW hc = { sizeof(hc) };
        cached = SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(hc), &hc, 0) && (hc.dwFlags & HCF_HIGHCONTRASTON);
        lastCheck = now;
    }
    return cached;
}

inline Palette currentPalette() {
    Palette p;
    p.highContrast = isHighContrast();
    const auto& skin = studio_ui::skinColors();
    if (p.highContrast) {
        auto sys = [](int idx) { return studio_ui::fromColorRef(GetSysColor(idx)); };
        p.shellBg = sys(COLOR_WINDOW);
        p.navBg = sys(COLOR_WINDOW);
        p.headerBg = sys(COLOR_WINDOW);
        p.footerBg = sys(COLOR_WINDOW);
        p.cardBg = sys(COLOR_WINDOW);
        p.cardBorder = sys(COLOR_WINDOWTEXT);
        p.divider = sys(COLOR_WINDOWTEXT);
        p.hairline = sys(COLOR_WINDOWTEXT);
        p.ink = sys(COLOR_WINDOWTEXT);
        p.muted = sys(COLOR_GRAYTEXT);
        p.accent = sys(COLOR_HIGHLIGHT);
        p.strong = sys(COLOR_HIGHLIGHTTEXT);
        p.selected = sys(COLOR_HIGHLIGHT);
        p.hover = sys(COLOR_BTNFACE);
        p.soft = sys(COLOR_WINDOW);
        p.inputBg = sys(COLOR_WINDOW);
        p.inputReadOnlyBg = sys(COLOR_WINDOW);
        p.inputBorder = sys(COLOR_WINDOWTEXT);
        p.inputBorderHover = sys(COLOR_HIGHLIGHT);
        p.inputBorderDisabled = sys(COLOR_GRAYTEXT);
        p.badgeBg = sys(COLOR_WINDOW);
        p.badgeBorder = sys(COLOR_WINDOWTEXT);
        p.warnBg = sys(COLOR_WINDOW);
        p.warnBorder = sys(COLOR_HIGHLIGHT);
        p.warnInk = sys(COLOR_WINDOWTEXT);
        p.okBg = sys(COLOR_WINDOW);
        p.okBorder = sys(COLOR_WINDOWTEXT);
        p.okInk = sys(COLOR_WINDOWTEXT);
        return p;
    }

    const auto accent=skin.accent;
    const auto strong=skin.strong;
    Gdiplus::Color white(255, 255, 255, 255);

    p.shellBg = studio_ui::mix(Gdiplus::Color(255, 247, 248, 251), skin.frame, 0.16);
    p.navBg = Gdiplus::Color(255, 252, 253, 255);
    p.headerBg = p.shellBg;
    p.footerBg = white;
    p.cardBg = skin.panel;
    if(skin.style!=studio_ui::SkinStyle::Classic){
        p.shellBg=p.headerBg=skin.frame;p.navBg=skin.panel;p.footerBg=skin.panel;
    }
    p.cardBorder = studio_ui::mix(white,skin.border,.85);
    p.divider = Gdiplus::Color(255, 232, 237, 244);
    p.hairline = Gdiplus::Color(255, 239, 242, 248);
    p.ink = Gdiplus::Color(255, 22, 34, 54);
    p.muted = Gdiplus::Color(255, 81, 98, 119);
    p.accent = accent;
    p.strong = strong;
    p.selected = studio_ui::mix(white, accent, 0.12);
    p.hover = studio_ui::mix(white,accent,.09);
    p.soft = Gdiplus::Color(255, 247, 249, 252);
    p.inputBg = white;
    p.inputReadOnlyBg = Gdiplus::Color(255, 247, 249, 252);
    p.inputBorder = Gdiplus::Color(255, 211, 220, 232);
    p.inputBorderHover = studio_ui::mix(white,accent,.68);
    p.inputBorderDisabled = Gdiplus::Color(255, 229, 234, 242);
    p.badgeBg = studio_ui::mix(white, accent, 0.10);
    p.badgeBorder = studio_ui::mix(white, accent, 0.28);
    p.warnBg = Gdiplus::Color(255, 255, 247, 232);
    p.warnBorder = Gdiplus::Color(255, 242, 212, 160);
    p.warnInk = Gdiplus::Color(255, 148, 86, 16);
    p.okBg = Gdiplus::Color(255, 236, 249, 243);
    p.okBorder = Gdiplus::Color(255, 179, 226, 203);
    p.okInk = Gdiplus::Color(255, 22, 114, 72);
    auto theme=studio_ui::dialogPalette();
    p.inputBg=theme.panel;p.inputReadOnlyBg=p.soft=theme.soft;p.selected=theme.selected;p.hover=theme.hover;
    if(studio_ui::night()){
        p.shellBg=p.headerBg=theme.frame;p.footerBg=p.navBg=p.cardBg=theme.panel;
        p.hairline=p.divider=p.cardBorder=p.inputBorder=p.inputBorderDisabled=theme.border;
        p.ink=studio_ui::dialogInk();p.muted=studio_ui::dialogMuted();p.strong=p.inputBorderHover=theme.strong;
        p.badgeBg=theme.selected;p.badgeBorder=theme.border;
        p.warnBg=Gdiplus::Color(73,57,36);p.warnBorder=Gdiplus::Color(136,104,61);p.warnInk=Gdiplus::Color(255,211,144);
        p.okBg=Gdiplus::Color(34,66,60);p.okBorder=Gdiplus::Color(54,109,94);p.okInk=Gdiplus::Color(144,227,197);
    }
    return p;
}

inline void drawCard(Gdiplus::Graphics& g, Gdiplus::RectF r, const Palette& p,
                     const std::wstring& title = L"", const std::wstring& subtitle = L"",
                     float radius = 10.f) {
    if (r.Width <= 2 || r.Height <= 2) return;
    auto design=studio_ui::skinColors().style;
    if(!p.highContrast&&design!=studio_ui::SkinStyle::Classic)
        radius=design==studio_ui::SkinStyle::Islands?15.f:studio_ui::skinColors().radius(8.f,32.f);
    if (!p.highContrast&&design!=studio_ui::SkinStyle::Paper) {
        Gdiplus::GraphicsPath shadowOuter;
        studio_ui::roundPath(shadowOuter, Gdiplus::RectF(r.X, r.Y + 2.f, r.Width, r.Height), radius);
        Gdiplus::SolidBrush sb1(Gdiplus::Color(8, 15, 23, 42));
        g.FillPath(&sb1, &shadowOuter);

        Gdiplus::GraphicsPath shadowInner;
        studio_ui::roundPath(shadowInner, Gdiplus::RectF(r.X, r.Y + 1.f, r.Width, r.Height), radius);
        Gdiplus::SolidBrush sb2(Gdiplus::Color(7, 15, 23, 42));
        g.FillPath(&sb2, &shadowInner);
    }
    Gdiplus::GraphicsPath path;
    studio_ui::roundPath(path, r, radius);
    Gdiplus::SolidBrush fill(p.cardBg);
    g.FillPath(&fill, &path);
    Gdiplus::Pen border(p.cardBorder, 1.f);
    g.DrawPath(&border, &path);

    if (!title.empty()) {
        float pad = 18.f;
        studio_ui::label(g, title, Gdiplus::RectF(r.X + pad, r.Y + 12.f, r.Width - pad * 2.f, 20.f),
                         13.5f, p.ink, true);
        if (!subtitle.empty()) {
            studio_ui::label(g, subtitle, Gdiplus::RectF(r.X + pad, r.Y + 32.f, r.Width - pad * 2.f, 17.f),
                             11.5f, p.muted, false);
        }
    }
}

inline void drawPill(Gdiplus::Graphics& g, Gdiplus::RectF r, const std::wstring& text,
                     Gdiplus::Color bg, Gdiplus::Color border, Gdiplus::Color fg,
                     float fontSize = 11.f, bool bold = false, bool literal = false) {
    if (r.Width <= 4 || r.Height <= 4) return;
    float radius = std::min(r.Height * 0.5f, 11.f);
    Gdiplus::GraphicsPath path;
    studio_ui::roundPath(path, r, radius);
    Gdiplus::SolidBrush fill(bg);
    g.FillPath(&fill, &path);
    Gdiplus::Pen pen(border, 1.f);
    g.DrawPath(&pen, &path);
    studio_ui::label(g, text, Gdiplus::RectF(r.X + 6.f, r.Y, std::max(1.f, r.Width - 12.f), r.Height),
                     fontSize, fg, bold, true, literal);
}

inline void drawFieldLabel(Gdiplus::Graphics& g, const std::wstring& text, float x, float y, float width,
                           const Palette& p, bool literal = false) {
    studio_ui::label(g, text, Gdiplus::RectF(x, y, std::max(1.f, width), 18.f), 11.5f, p.muted, false, false, literal);
}

// ---------------------------------------------------------------------------
// Non-destructive native control surround subclasses (rounded 6px borders,
// centered 32px input rows, IME / Tab / password / accessibility preserved).
// ---------------------------------------------------------------------------

enum : DWORD_PTR {
    kFrameSingleLine = 1,
    kFrameMultiLine = 2
};

constexpr int inputUnitWidth = 34;
constexpr int inputUnitInset = 6;

inline void setInputUnit(HWND h, const wchar_t* unit, bool deferFrame = false) {
    if (!h) return;
    if (unit && *unit) SetPropW(h, L"StudioSettingsUnit", const_cast<wchar_t*>(unit));
    else RemovePropW(h, L"StudioSettingsUnit");
    if (!deferFrame) {
        SetWindowPos(h, nullptr, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    }
}

inline void setInputOnNavBg(HWND h) {
    if (h) SetPropW(h, L"StudioSettingsNavBg", HANDLE(1));
}

inline void paintRoundedControlFrame(HWND h, HDC dc, bool isSingleLine) {
    if (!dc || isHighContrast()) return;
    RECT wr = {};
    GetWindowRect(h, &wr);
    int w = wr.right - wr.left;
    int hPx = wr.bottom - wr.top;
    if (w <= 4 || hPx <= 4) return;

    float dpi = GetDpiForWindow(h) / 96.f;
    auto p = currentPalette();
    const bool enabled = IsWindowEnabled(h) != FALSE;
    const DWORD style = DWORD(GetWindowLongPtrW(h, GWL_STYLE));
    const bool readOnly = !isSingleLine && ((style & ES_READONLY) != 0);
    const bool isPassword = isSingleLine && ((style & ES_PASSWORD) != 0);
    const wchar_t* unit = isSingleLine ? reinterpret_cast<const wchar_t*>(GetPropW(h, L"StudioSettingsUnit")) : nullptr;
    const bool onNav = GetPropW(h, L"StudioSettingsNavBg") != nullptr;
    const bool focused = (GetFocus() == h);
    const bool hot = GetPropW(h, L"StudioSettingsCtrlHot") != nullptr;

    Gdiplus::Color outerBg = onNav ? p.navBg : p.cardBg;
    Gdiplus::Color innerBg = (!enabled || readOnly) ? p.inputReadOnlyBg : p.inputBg;
    Gdiplus::Color borderCol = !enabled ? p.inputBorderDisabled
                             : focused  ? p.accent
                             : hot      ? p.inputBorderHover
                                        : p.inputBorder;
    float stroke = (focused && enabled) ? 1.5f : 1.0f;

    int saved = SaveDC(dc);
    if (isSingleLine) {
        RECT cr = {};
        GetClientRect(h, &cr);
        POINT pt = { cr.left, cr.top };
        ClientToScreen(h, &pt);
        int cl = pt.x - wr.left;
        int ct = pt.y - wr.top;
        ExcludeClipRect(dc, cl, ct, cl + (cr.right - cr.left), ct + (cr.bottom - cr.top));
    } else {
        int inset = std::max(2, int(std::lround(3.f * dpi)));
        ExcludeClipRect(dc, inset, inset, std::max(inset, w - inset), std::max(inset, hPx - inset));
    }

    {
        Gdiplus::Graphics g(dc);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);
        g.ScaleTransform(dpi, dpi);
        float lw = w / dpi, lh = hPx / dpi;

        Gdiplus::SolidBrush outerBrush(outerBg);
        g.FillRectangle(&outerBrush, 0.f, 0.f, lw, lh);

        Gdiplus::RectF box(0.5f, 0.5f, std::max(1.f, lw - 1.f), std::max(1.f, lh - 1.f));
        Gdiplus::GraphicsPath path;
        studio_ui::roundPath(path, box, 6.f);
        Gdiplus::SolidBrush innerBrush(innerBg);
        g.FillPath(&innerBrush, &path);

        Gdiplus::RectF strokeBox = (stroke > 1.1f)
            ? Gdiplus::RectF(0.75f, 0.75f, std::max(1.f, lw - 1.5f), std::max(1.f, lh - 1.5f))
            : box;
        Gdiplus::GraphicsPath strokePath;
        studio_ui::roundPath(strokePath, strokeBox, 6.f);
        Gdiplus::Pen pen(borderCol, stroke);
        g.DrawPath(&pen, &strokePath);

        if (unit && *unit && lw > 44.f) {
            bool rtl = studio_i18n::rtl();
            const float unitX = rtl ? inputUnitInset : lw - inputUnitWidth - inputUnitInset;
            Gdiplus::RectF ur(unitX, 0.f, inputUnitWidth, lh);
            studio_ui::label(g, unit, ur, 11.f, p.muted, false, true, true);
        } else if (isPassword && lw > 44.f) {
            // Subtle padlock glyph communicating encrypted credential input
            bool rtl = studio_i18n::rtl();
            float lx = rtl ? 10.f : (lw - 22.f);
            float ly = (lh - 12.f) * 0.5f;
            Gdiplus::Pen lp(focused ? p.accent : p.muted, 1.25f);
            lp.SetLineJoin(Gdiplus::LineJoinRound);
            Gdiplus::GraphicsPath body;
            studio_ui::roundPath(body, Gdiplus::RectF(lx, ly + 5.f, 10.f, 7.f), 1.8f);
            g.DrawPath(&lp, &body);
            g.DrawArc(&lp, lx + 2.f, ly, 6.f, 7.f, 180.f, 180.f);
        }
    }

    RestoreDC(dc, saved);
}

inline LRESULT CALLBACK roundedFrameProc(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR id, DWORD_PTR data) {
    const bool isSingleLine = (data == kFrameSingleLine);
    if (m == WM_NCCALCSIZE && w == TRUE && !isHighContrast()) {
        auto* ncp = reinterpret_cast<NCCALCSIZE_PARAMS*>(l);
        UINT dpi = GetDpiForWindow(h);
        if (isSingleLine) {
            LRESULT res = DefSubclassProc(h, m, w, l);
            const DWORD style = DWORD(GetWindowLongPtrW(h, GWL_STYLE));
            const int adornWidth = GetPropW(h, L"StudioSettingsUnit") ? inputUnitWidth + inputUnitInset
                                  : (style & ES_PASSWORD) ? 30 : 10;
            const bool rtl = studio_i18n::rtl();
            int padLeft = MulDiv(rtl ? adornWidth : 10, dpi, 96);
            int padRight = MulDiv(rtl ? 10 : adornWidth, dpi, 96);
            int hPx = ncp->rgrc[0].bottom - ncp->rgrc[0].top;
            int fontH = MulDiv(16, dpi, 96);
            if (HFONT hf = reinterpret_cast<HFONT>(SendMessageW(h, WM_GETFONT, 0, 0))) {
                static HFONT cachedFont = nullptr;
                static UINT cachedDpi = 0;
                static int cachedHeight = 0;
                if (hf == cachedFont && dpi == cachedDpi && cachedHeight > 0) {
                    fontH = cachedHeight;
                } else {
                    HDC dc = GetDC(h);
                    if (dc) {
                        HGDIOBJ old = SelectObject(dc, hf);
                        TEXTMETRICW tm = {};
                        if (GetTextMetricsW(dc, &tm) && tm.tmHeight > 0) {
                            fontH = tm.tmHeight;
                            cachedFont = hf;
                            cachedDpi = dpi;
                            cachedHeight = fontH;
                        }
                        SelectObject(dc, old);
                        ReleaseDC(h, dc);
                    }
                }
            }
            int padTop = std::max(MulDiv(3, dpi, 96), (hPx - fontH) / 2);
            int padBot = std::max(MulDiv(3, dpi, 96), hPx - fontH - padTop);
            if (ncp->rgrc[0].right - ncp->rgrc[0].left > padLeft + padRight + 8) {
                ncp->rgrc[0].left += padLeft;
                ncp->rgrc[0].right -= padRight;
            }
            if (hPx > padTop + padBot + 4) {
                ncp->rgrc[0].top += padTop;
                ncp->rgrc[0].bottom -= padBot;
            }
            return res;
        } else {
            int inset = std::max(2, MulDiv(3, dpi, 96));
            if (ncp->rgrc[0].right - ncp->rgrc[0].left > inset * 2 + 8 &&
                ncp->rgrc[0].bottom - ncp->rgrc[0].top > inset * 2 + 8) {
                InflateRect(&ncp->rgrc[0], -inset, -inset);
            }
            return DefSubclassProc(h, m, w, l);
        }
    }
    if (m == WM_NCHITTEST && isSingleLine && !isHighContrast()) {
        return HTCLIENT;
    }
    if (m == WM_NCPAINT && !isHighContrast()) {
        LRESULT res = isSingleLine ? 0 : DefSubclassProc(h, m, w, l);
        if (HDC dc = GetWindowDC(h)) {
            paintRoundedControlFrame(h, dc, isSingleLine);
            ReleaseDC(h, dc);
        }
        return res;
    }
    if (m == WM_PRINT && !isHighContrast()) {
        LRESULT res = DefSubclassProc(h, m, w, l);
        if (l & PRF_NONCLIENT) {
            paintRoundedControlFrame(h, reinterpret_cast<HDC>(w), isSingleLine);
        }
        return res;
    }
    if (m == WM_MOUSEMOVE && !GetPropW(h, L"StudioSettingsCtrlHot")) {
        SetPropW(h, L"StudioSettingsCtrlHot", HANDLE(1));
        TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, h, 0 };
        TrackMouseEvent(&tme);
        RedrawWindow(h, nullptr, nullptr, RDW_FRAME | RDW_INVALIDATE);
    }
    if (m == WM_MOUSELEAVE) {
        RemovePropW(h, L"StudioSettingsCtrlHot");
        RedrawWindow(h, nullptr, nullptr, RDW_FRAME | RDW_INVALIDATE);
    }
    if (m == WM_NCDESTROY) {
        RemovePropW(h, L"StudioSettingsCtrlHot");
        RemovePropW(h, L"StudioSettingsUnit");
        RemovePropW(h, L"StudioSettingsNavBg");
        RemoveWindowSubclass(h, roundedFrameProc, id);
        return DefSubclassProc(h, m, w, l);
    }
    LRESULT res = DefSubclassProc(h, m, w, l);
    if (m == WM_SETFOCUS || m == WM_KILLFOCUS || m == WM_ENABLE) {
        RedrawWindow(h, nullptr, nullptr, RDW_FRAME | RDW_INVALIDATE);
    } else if (m == WM_SETFONT && isSingleLine && l != FALSE) {
        SetWindowPos(h, nullptr, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    }
    return res;
}

// ---------------------------------------------------------------------------
// Owner-drawn read-only shortcut table presentation on top of native EDIT 931:
// preserves exact native control text, filtering, scrolling, focus and a11y,
// while rendering command names on the left and rounded keycap chips on right.
// ---------------------------------------------------------------------------

struct ShortcutRow {
    std::wstring command;
    std::vector<std::wstring> keys;
    bool header = false;
};

inline std::wstring trimWs(const std::wstring& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == L' ' || s[a] == L'\t' || s[a] == L'\r' || s[a] == L'\n')) ++a;
    while (b > a && (s[b - 1] == L' ' || s[b - 1] == L'\t' || s[b - 1] == L'\r' || s[b - 1] == L'\n')) --b;
    return s.substr(a, b - a);
}

inline std::vector<ShortcutRow> parseShortcutRows(const std::wstring& raw) {
    std::vector<ShortcutRow> rows;
    std::wistringstream ss(raw);
    std::wstring line;
    while (std::getline(ss, line)) {
        line = trimWs(line);
        if (line.empty()) continue;
        std::wstring cmd, keyPart;
        size_t tab = line.find(L'\t');
        if (tab != std::wstring::npos) {
            cmd = trimWs(line.substr(0, tab));
            keyPart = trimWs(line.substr(tab + 1));
        } else {
            // Try common separators: " — ", " - ", "  " (double space), "：" or ": "
            size_t sep = line.rfind(L"  ");
            if (sep != std::wstring::npos) {
                cmd = trimWs(line.substr(0, sep));
                keyPart = trimWs(line.substr(sep + 2));
            } else {
                for (const wchar_t* delim : { L" — ", L" – ", L" · ", L"：", L": " }) {
                    size_t pos = line.rfind(delim);
                    if (pos != std::wstring::npos) {
                        cmd = trimWs(line.substr(0, pos));
                        keyPart = trimWs(line.substr(pos + wcslen(delim)));
                        break;
                    }
                }
            }
        }
        ShortcutRow row;
        if (keyPart.empty()) {
            row.command = line;
            row.header = true;
        } else {
            row.command = cmd;
            // Split keyPart on '+' while preserving '+' itself if alone
            std::wstring cur;
            for (size_t i = 0; i < keyPart.size(); ++i) {
                if (keyPart[i] == L'+' && !cur.empty()) {
                    auto tok = trimWs(cur);
                    if (!tok.empty()) row.keys.push_back(tok);
                    cur.clear();
                } else {
                    cur.push_back(keyPart[i]);
                }
            }
            auto tok = trimWs(cur);
            if (!tok.empty()) row.keys.push_back(tok);
        }
        rows.push_back(std::move(row));
    }
    return rows;
}

inline void syncShortcutScroll(HWND h, int rowCount, int scrollRow) {
    RECT cr = {};
    GetClientRect(h, &cr);
    float dpi = GetDpiForWindow(h) / 96.f;
    int rowH = std::max(1, int(std::lround(34.f * dpi)));
    int page = std::max(1, int((cr.bottom - cr.top) / rowH));
    int maxPos = std::max(0, rowCount - page);
    scrollRow = std::max(0, std::min(scrollRow, maxPos));
    SetPropW(h, L"StudioShortcutScroll", reinterpret_cast<HANDLE>(INT_PTR(scrollRow)));
    SCROLLINFO si = { sizeof(si) };
    si.fMask = SIF_RANGE | SIF_PAGE | SIF_POS;
    si.nMin = 0;
    si.nMax = std::max(0, rowCount - 1);
    si.nPage = UINT(page);
    si.nPos = scrollRow;
    SetScrollInfo(h, SB_VERT, &si, TRUE);
}

inline const std::vector<ShortcutRow>& cachedShortcutRows(HWND h, bool rebuild = false) {
    auto* cache = reinterpret_cast<std::vector<ShortcutRow>*>(GetPropW(h, L"StudioShortcutCache"));
    if (!cache) {
        cache = new std::vector<ShortcutRow>();
        SetPropW(h, L"StudioShortcutCache", cache);
        rebuild = true;
    }
    if (rebuild) {
        int len = GetWindowTextLengthW(h);
        std::wstring text(size_t(std::max(0, len)) + 1, L'\0');
        if (len > 0) GetWindowTextW(h, &text[0], len + 1);
        text.resize(size_t(std::max(0, len)));
        *cache = parseShortcutRows(text);
    }
    return *cache;
}

inline LRESULT CALLBACK shortcutTableProc(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR id, DWORD_PTR) {
    if (isHighContrast()) {
        if (m == WM_NCDESTROY) {
            delete reinterpret_cast<std::vector<ShortcutRow>*>(RemovePropW(h, L"StudioShortcutCache"));
            RemovePropW(h, L"StudioShortcutScroll");
            RemoveWindowSubclass(h, shortcutTableProc, id);
        }
        return DefSubclassProc(h, m, w, l);
    }
    if (m == WM_PAINT || m == WM_PRINTCLIENT) {
        PAINTSTRUCT ps = {};
        HDC dc = (m == WM_PAINT) ? BeginPaint(h, &ps) : reinterpret_cast<HDC>(w);
        if (dc) {
            RECT cr = {};
            GetClientRect(h, &cr);
            int wPx = cr.right - cr.left, hPx = cr.bottom - cr.top;
            if (wPx > 4 && hPx > 4) {
                float dpi = GetDpiForWindow(h) / 96.f;
                auto p = currentPalette();
                const auto& rows = cachedShortcutRows(h);
                int scrollRow = int(reinterpret_cast<INT_PTR>(GetPropW(h, L"StudioShortcutScroll")));
                int visibleRows = std::max(1, int((hPx / dpi) / 34.f));
                int maxScroll = std::max(0, int(rows.size()) - visibleRows);
                scrollRow = std::max(0, std::min(scrollRow, maxScroll));

                HDC mem = CreateCompatibleDC(dc);
                HBITMAP bmp = mem ? CreateCompatibleBitmap(dc, wPx, hPx) : nullptr;
                HGDIOBJ oldBmp = (mem && bmp) ? SelectObject(mem, bmp) : nullptr;
                HDC target = (mem && bmp) ? mem : dc;

                {
                    Gdiplus::Graphics g(target);
                    g.Clear(p.cardBg);
                    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
                    g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);
                    g.ScaleTransform(dpi, dpi);
                    float lw = wPx / dpi, lh = hPx / dpi;

                    bool rtl = studio_i18n::rtl();
                    float y = 0.f;
                    const float rowH = 34.f;
                    Gdiplus::Pen rule(p.hairline, 1.f);
                    Gdiplus::StringFormat measureFmt;
                    measureFmt.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);

                    for (int i = scrollRow; i < int(rows.size()) && y < lh; ++i) {
                        const auto& row = rows[size_t(i)];
                        if (row.header) {
                            Gdiplus::SolidBrush hbg(p.soft);
                            g.FillRectangle(&hbg, 0.f, y, lw, rowH);
                            studio_ui::label(g, row.command, Gdiplus::RectF(14.f, y, std::max(1.f, lw - 28.f), rowH),
                                             11.5f, p.muted, true, false, true);
                        } else {
                            if ((i % 2) == 1) {
                                Gdiplus::SolidBrush alt(p.soft);
                                g.FillRectangle(&alt, 0.f, y, lw, rowH);
                            }
                            // Measure keycaps from right to left (or left to right in RTL)
                            float totalKeysW = 0.f;
                            std::vector<float> capW;
                            capW.reserve(row.keys.size());
                            for (const auto& k : row.keys) {
                                Gdiplus::RectF mb;
                                g.MeasureString(k.c_str(), int(k.size()), studio_ui::cachedFont(11.f, true),
                                                Gdiplus::PointF(0, 0), &measureFmt, &mb);
                                float cw = std::max(22.f, mb.Width + 14.f);
                                capW.push_back(cw);
                                totalKeysW += cw;
                            }
                            if (row.keys.size() > 1) totalKeysW += float(row.keys.size() - 1) * 12.f;

                            float cmdW = std::max(60.f, lw - 28.f - totalKeysW - 14.f);
                            float cmdX = rtl ? (lw - 14.f - cmdW) : 14.f;
                            studio_ui::label(g, row.command, Gdiplus::RectF(cmdX, y, cmdW, rowH),
                                             12.5f, p.ink, false, false, true);

                            float kx = rtl ? 14.f : (lw - 14.f - totalKeysW);
                            float ky = y + (rowH - 22.f) * 0.5f;
                            for (size_t ki = 0; ki < row.keys.size(); ++ki) {
                                float cw = capW[ki];
                                // Subtle bottom keycap lip
                                studio_ui::round(g, Gdiplus::RectF(kx, ky + 1.f, cw, 22.f), 5.f, Gdiplus::Color(255, 224, 230, 239));
                                Gdiplus::RectF cap(kx, ky, cw, 21.f);
                                Gdiplus::GraphicsPath cp;
                                studio_ui::roundPath(cp, cap, 5.f);
                                Gdiplus::SolidBrush cfill(p.inputReadOnlyBg);
                                g.FillPath(&cfill, &cp);
                                Gdiplus::Pen cpen(p.inputBorder, 1.f);
                                g.DrawPath(&cpen, &cp);
                                studio_ui::label(g, row.keys[ki], cap, 11.f, p.ink, true, true, true);
                                kx += cw;
                                if (ki + 1 < row.keys.size()) {
                                    studio_ui::label(g, L"+", Gdiplus::RectF(kx, ky, 12.f, 21.f), 10.5f, p.muted, false, true, true);
                                    kx += 12.f;
                                }
                            }
                        }
                        g.DrawLine(&rule, 10.f, y + rowH - 0.5f, lw - 10.f, y + rowH - 0.5f);
                        y += rowH;
                    }
                    if (rows.empty()) {
                        studio_ui::label(g, L"—", Gdiplus::RectF(0.f, 0.f, lw, lh), 13.f, p.muted, false, true, true);
                    }
                }

                if (mem && bmp) {
                    BitBlt(dc, 0, 0, wPx, hPx, mem, 0, 0, SRCCOPY);
                    SelectObject(mem, oldBmp);
                }
                if (bmp) DeleteObject(bmp);
                if (mem) DeleteDC(mem);
            }
        }
        if (m == WM_PAINT) EndPaint(h, &ps);
        return 0;
    }
    if (m == WM_ERASEBKGND) return 1;
    if (m == WM_SETTEXT) {
        LRESULT res = DefSubclassProc(h, m, w, l);
        const auto& rows = cachedShortcutRows(h, true);
        syncShortcutScroll(h, int(rows.size()), 0);
        InvalidateRect(h, nullptr, FALSE);
        return res;
    }
    if (m == WM_SIZE) {
        LRESULT res = DefSubclassProc(h, m, w, l);
        const auto& rows = cachedShortcutRows(h);
        int cur = int(reinterpret_cast<INT_PTR>(GetPropW(h, L"StudioShortcutScroll")));
        syncShortcutScroll(h, int(rows.size()), cur);
        InvalidateRect(h, nullptr, FALSE);
        return res;
    }
    if (m == WM_VSCROLL) {
        const auto& rows = cachedShortcutRows(h);
        int cur = int(reinterpret_cast<INT_PTR>(GetPropW(h, L"StudioShortcutScroll")));
        switch (LOWORD(w)) {
            case SB_LINEUP: cur -= 1; break;
            case SB_LINEDOWN: cur += 1; break;
            case SB_PAGEUP: cur -= 6; break;
            case SB_PAGEDOWN: cur += 6; break;
            case SB_TOP: cur = 0; break;
            case SB_BOTTOM: cur = int(rows.size()); break;
            case SB_THUMBTRACK: case SB_THUMBPOSITION: {
                SCROLLINFO si = { sizeof(si), SIF_TRACKPOS };
                if (GetScrollInfo(h, SB_VERT, &si)) cur = si.nTrackPos;
                break;
            }
        }
        syncShortcutScroll(h, int(rows.size()), cur);
        InvalidateRect(h, nullptr, FALSE);
        return 0;
    }
    if (m == WM_MOUSEWHEEL) {
        const auto& rows = cachedShortcutRows(h);
        int cur = int(reinterpret_cast<INT_PTR>(GetPropW(h, L"StudioShortcutScroll")));
        int delta = GET_WHEEL_DELTA_WPARAM(w);
        cur -= (delta / WHEEL_DELTA) * 3;
        syncShortcutScroll(h, int(rows.size()), cur);
        InvalidateRect(h, nullptr, FALSE);
        return 0;
    }
    if (m == WM_LBUTTONDBLCLK) {
        if (HWND parent = GetParent(h)) {
            SendMessageW(parent, WM_COMMAND, MAKEWPARAM(930, BN_CLICKED), LPARAM(GetDlgItem(parent, 930)));
        }
        return 0;
    }
    if (m == WM_NCDESTROY) {
        delete reinterpret_cast<std::vector<ShortcutRow>*>(RemovePropW(h, L"StudioShortcutCache"));
        RemovePropW(h, L"StudioShortcutScroll");
        RemoveWindowSubclass(h, shortcutTableProc, id);
    }
    return DefSubclassProc(h, m, w, l);
}

inline void styleShortcutTable(HWND h) {
    if (h) SetWindowSubclass(h, shortcutTableProc, 0x623, 0);
}

inline void styleRoundedFrame(HWND h, bool isSingleLine, bool deferFrame = false) {
    if (!h) return;
    SetWindowSubclass(h, roundedFrameProc, 0x621, isSingleLine ? kFrameSingleLine : kFrameMultiLine);
    if (!deferFrame) {
        SetWindowPos(h, nullptr, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    }
}

inline void eraseComboNonClient(HWND h, HDC dc) {
    if (!dc || isHighContrast()) return;
    RECT wr = {}, cr = {};
    GetWindowRect(h, &wr);
    GetClientRect(h, &cr);
    int w = wr.right - wr.left, hPx = wr.bottom - wr.top;
    if (w <= 0 || hPx <= 0) return;
    POINT pt = { cr.left, cr.top };
    ClientToScreen(h, &pt);
    int cl = pt.x - wr.left, ct = pt.y - wr.top;
    int saved = SaveDC(dc);
    ExcludeClipRect(dc, cl, ct, cl + (cr.right - cr.left), ct + (cr.bottom - cr.top));
    RECT full = { 0, 0, w, hPx };
    SetDCBrushColor(dc, studio_ui::nativeColor(currentPalette().cardBg));
    FillRect(dc, &full, HBRUSH(GetStockObject(DC_BRUSH)));
    RestoreDC(dc, saved);
}

inline LRESULT CALLBACK roundedComboProc(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR id, DWORD_PTR) {
    if (m == WM_NCPAINT && !isHighContrast()) {
        if (HDC dc = GetWindowDC(h)) {
            eraseComboNonClient(h, dc);
            ReleaseDC(h, dc);
        }
        return 0;
    }
    if (m == WM_PRINT && !isHighContrast()) {
        LRESULT res = DefSubclassProc(h, m, w, l);
        if (l & PRF_NONCLIENT) {
            eraseComboNonClient(h, reinterpret_cast<HDC>(w));
        }
        return res;
    }
    if ((m == WM_PAINT || m == WM_PRINTCLIENT) && !isHighContrast()) {
        PAINTSTRUCT ps = {};
        HDC dc = (m == WM_PAINT) ? BeginPaint(h, &ps) : reinterpret_cast<HDC>(w);
        if (dc) {
            RECT r = {};
            GetClientRect(h, &r);
            int wPx = r.right - r.left, hPx = r.bottom - r.top;
            if (wPx > 4 && hPx > 4) {
                float dpi = GetDpiForWindow(h) / 96.f;
                auto p = currentPalette();
                COMBOBOXINFO cbi = { sizeof(cbi) };
                const bool hasInfo = GetComboBoxInfo(h, &cbi) != FALSE;
                const bool hasEdit = hasInfo && cbi.hwndItem != nullptr && cbi.hwndItem != h;
                const bool enabled = IsWindowEnabled(h) != FALSE;
                HWND foc = GetFocus();
                const bool focused = (foc == h) || (hasEdit && foc == cbi.hwndItem);
                const bool dropped = SendMessageW(h, CB_GETDROPPEDSTATE, 0, 0) != 0;
                const bool hot = GetPropW(h, L"StudioSettingsCtrlHot") != nullptr;

                Gdiplus::Color fillCol = enabled ? p.inputBg : p.inputReadOnlyBg;
                Gdiplus::Color borderCol = !enabled              ? p.inputBorderDisabled
                                         : (focused || dropped)  ? p.accent
                                         : hot                   ? p.inputBorderHover
                                                                 : p.inputBorder;
                float stroke = ((focused || dropped) && enabled) ? 1.5f : 1.0f;

                int saved = SaveDC(dc);
                if (m == WM_PAINT && hasEdit) {
                    RECT er = {};
                    GetWindowRect(cbi.hwndItem, &er);
                    MapWindowPoints(nullptr, h, reinterpret_cast<POINT*>(&er), 2);
                    ExcludeClipRect(dc, er.left, er.top, er.right, er.bottom);
                }

                HDC mem = (m == WM_PAINT) ? CreateCompatibleDC(dc) : nullptr;
                HBITMAP bmp = mem ? CreateCompatibleBitmap(dc, wPx, hPx) : nullptr;
                HGDIOBJ oldBmp = (mem && bmp) ? SelectObject(mem, bmp) : nullptr;
                HDC target = (mem && bmp) ? mem : dc;

                {
                    Gdiplus::Graphics g(target);
                    g.Clear(p.cardBg);
                    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
                    g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);
                    g.ScaleTransform(dpi, dpi);
                    float lw = wPx / dpi, lh = hPx / dpi;

                    Gdiplus::RectF box(0.5f, 0.5f, std::max(1.f, lw - 1.f), std::max(1.f, lh - 1.f));
                    Gdiplus::GraphicsPath path;
                    studio_ui::roundPath(path, box, 6.f);
                    Gdiplus::SolidBrush innerBrush(fillCol);
                    g.FillPath(&innerBrush, &path);

                    Gdiplus::RectF strokeBox = (stroke > 1.1f)
                        ? Gdiplus::RectF(0.75f, 0.75f, std::max(1.f, lw - 1.5f), std::max(1.f, lh - 1.5f))
                        : box;
                    Gdiplus::GraphicsPath strokePath;
                    studio_ui::roundPath(strokePath, strokeBox, 6.f);
                    Gdiplus::Pen pen(borderCol, stroke);
                    g.DrawPath(&pen, &strokePath);

                    if (!hasEdit) {
                        int len = GetWindowTextLengthW(h);
                        std::wstring val(size_t(std::max(0, len)) + 1, L'\0');
                        if (len > 0) GetWindowTextW(h, &val[0], len + 1);
                        val.resize(size_t(std::max(0, len)));
                        bool rtl = studio_i18n::rtl();
                        Gdiplus::RectF textRect(rtl ? 28.f : 10.f, 0.f, std::max(1.f, lw - 38.f), lh);
                        studio_ui::label(g, val, textRect, 12.5f, enabled ? p.ink : p.muted, false, false, true);
                    }

                    // Crisp subtle chevron
                    bool rtl = studio_i18n::rtl();
                    float cx = rtl ? 14.f : (lw - 14.f);
                    float cy = lh * 0.5f;
                    Gdiplus::Pen chev(((focused || dropped) && enabled) ? p.accent : p.muted, 1.45f);
                    chev.SetLineCap(Gdiplus::LineCapRound, Gdiplus::LineCapRound, Gdiplus::DashCapRound);
                    chev.SetLineJoin(Gdiplus::LineJoinRound);
                    Gdiplus::PointF pts[] = { { cx - 3.5f, cy - 1.8f }, { cx, cy + 2.0f }, { cx + 3.5f, cy - 1.8f } };
                    g.DrawLines(&chev, pts, 3);
                }
                if (mem && bmp) {
                    BitBlt(dc, 0, 0, wPx, hPx, mem, 0, 0, SRCCOPY);
                    SelectObject(mem, oldBmp);
                }
                if (bmp) DeleteObject(bmp);
                if (mem) DeleteDC(mem);
                RestoreDC(dc, saved);
            }
        }
        if (m == WM_PAINT) EndPaint(h, &ps);
        return 0;
    }
    if (m == WM_ERASEBKGND && !isHighContrast()) return 1;
    if (m == WM_MOUSEMOVE && !GetPropW(h, L"StudioSettingsCtrlHot")) {
        SetPropW(h, L"StudioSettingsCtrlHot", HANDLE(1));
        TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, h, 0 };
        TrackMouseEvent(&tme);
        InvalidateRect(h, nullptr, FALSE);
    }
    if (m == WM_MOUSELEAVE) {
        RemovePropW(h, L"StudioSettingsCtrlHot");
        InvalidateRect(h, nullptr, FALSE);
    }
    if (m == WM_NCDESTROY) {
        RemovePropW(h, L"StudioSettingsCtrlHot");
        RemoveWindowSubclass(h, roundedComboProc, id);
        return DefSubclassProc(h, m, w, l);
    }
    LRESULT res = DefSubclassProc(h, m, w, l);
    if (m == WM_SETFOCUS || m == WM_KILLFOCUS || m == WM_ENABLE || m == CB_SETCURSEL) {
        InvalidateRect(h, nullptr, FALSE);
    }
    return res;
}

inline void styleRoundedCombo(HWND h) {
    if (!h) return;
    SetWindowSubclass(h, roundedComboProc, 0x622, 0);
}

inline void syncComboHeight(HWND combo, int targetPx) {
    if (!combo) return;
    int curItem = int(SendMessageW(combo, CB_GETITEMHEIGHT, WPARAM(-1), 0));
    if (curItem <= 0) return;
    RECT cr = {};
    GetWindowRect(combo, &cr);
    int chrome = std::min(std::max(0, int(cr.bottom - cr.top) - curItem), targetPx / 2);
    int desired = std::max(14, targetPx - chrome);
    if (desired != curItem) SendMessageW(combo, CB_SETITEMHEIGHT, WPARAM(-1), desired);
    COMBOBOXINFO cbi = { sizeof(cbi) };
    if (GetComboBoxInfo(combo, &cbi) && cbi.hwndItem && cbi.hwndItem != combo) {
        UINT dpi = GetDpiForWindow(combo);
        SendMessageW(cbi.hwndItem, EM_SETMARGINS, EC_LEFTMARGIN, MAKELPARAM(MulDiv(6, dpi, 96), 0));
    }
}

struct DrawingStylePreview {
    std::unique_ptr<Session> session;
    std::unique_ptr<compatible::Renderer> renderer;
    std::wstring signature;
    std::string error;

    static std::wstring makeSignature(const DrawingSettings& d) {
        std::wostringstream ss;
        ss << std::fixed << std::setprecision(3)
           << d.bondLength << L'|' << d.lineWidth << L'|' << d.boldWidth << L'|'
           << d.marginWidth << L'|' << d.hashSpacing << L'|' << d.bondSpacing << L'|'
           << d.chainAngle << L'|' << d.fontName << L'|' << d.fontSize << L'|'
           << d.captionFontName << L'|' << d.captionFontSize;
        return ss.str();
    }

    static std::string buildFixtureCdxml(const DrawingSettings& d) {
        const double L = std::max(4.0, std::min(80.0, d.bondLength));
        const double rad = std::max(30.0, std::min(180.0, d.chainAngle)) * 3.14159265358979323846 / 180.0;
        const double pi = 3.14159265358979323846;
        double cx = 100.0, cy = 100.0;
        double hx[6], hy[6];
        for (int i = 0; i < 6; ++i) {
            double a = -pi / 2.0 + i * (pi / 3.0);
            hx[i] = cx + L * std::cos(a);
            hy[i] = cy + L * std::sin(a);
        }
        double dir0 = -pi / 6.0;
        double x7 = hx[1] + L * std::cos(dir0);
        double y7 = hy[1] + L * std::sin(dir0);
        double dirO = dir0 - (pi - rad);
        double x8 = x7 + L * std::cos(dirO);
        double y8 = y7 + L * std::sin(dirO);
        double dirN = dir0 + (pi - rad);
        double x9 = x7 + L * std::cos(dirN);
        double y9 = y7 + L * std::sin(dirN);
        double x10 = hx[4] + L * std::cos(5.0 * pi / 6.0);
        double y10 = hy[4] + L * std::sin(5.0 * pi / 6.0);
        double x11 = hx[5] + L * std::cos(-5.0 * pi / 6.0);
        double y11 = hy[5] + L * std::sin(-5.0 * pi / 6.0);

        auto pt = [](double x, double y) {
            std::ostringstream o;
            o << std::fixed << std::setprecision(2) << x << " " << y;
            return o.str();
        };
        std::ostringstream xml;
        xml << "<CDXML BondLength=\"" << std::fixed << std::setprecision(2) << L
            << "\" LineWidth=\"" << d.lineWidth
            << "\" BoldWidth=\"" << d.boldWidth
            << "\" MarginWidth=\"" << d.marginWidth
            << "\" HashSpacing=\"" << d.hashSpacing
            << "\" BondSpacing=\"" << d.bondSpacing
            << "\" ChainAngle=\"" << d.chainAngle << "\">"
            << "<page id=\"2000000001\"><fragment id=\"100\">";
        for (int i = 0; i < 6; ++i) {
            xml << "<n id=\"" << (10 + i) << "\" p=\"" << pt(hx[i], hy[i]) << "\"/>";
        }
        xml << "<n id=\"16\" p=\"" << pt(x7, y7) << "\"/>"
            << "<n id=\"17\" p=\"" << pt(x8, y8) << "\" Element=\"8\"/>"
            << "<n id=\"18\" p=\"" << pt(x9, y9) << "\" Element=\"7\"/>"
            << "<n id=\"19\" p=\"" << pt(x10, y10) << "\"/>"
            << "<n id=\"20\" p=\"" << pt(x11, y11) << "\" Element=\"8\"/>"
            << "<b id=\"30\" B=\"10\" E=\"11\" Order=\"2\"/>"
            << "<b id=\"31\" B=\"11\" E=\"12\"/>"
            << "<b id=\"32\" B=\"12\" E=\"13\" Order=\"2\"/>"
            << "<b id=\"33\" B=\"13\" E=\"14\"/>"
            << "<b id=\"34\" B=\"14\" E=\"15\" Order=\"2\"/>"
            << "<b id=\"35\" B=\"15\" E=\"10\"/>"
            << "<b id=\"36\" B=\"11\" E=\"16\"/>"
            << "<b id=\"37\" B=\"16\" E=\"17\" Order=\"2\"/>"
            << "<b id=\"38\" B=\"16\" E=\"18\"/>"
            << "<b id=\"39\" B=\"14\" E=\"19\" Display=\"WedgeBegin\"/>"
            << "<b id=\"40\" B=\"15\" E=\"20\" Display=\"WedgedHashBegin\"/>"
            << "</fragment></page></CDXML>";
        return xml.str();
    }

    bool hasRenderable(const DrawingSettings& d) const {
        if (!d.valid() || !session || !renderer) return false;
        return makeSignature(d) == signature;
    }

    void update(const DrawingSettings& d) {
        if (!d.valid()) return;
        auto sig = makeSignature(d);
        if (sig == signature && session && renderer) return;
        signature = sig;
        error.clear();
        try {
            if (!session) session.reset(new Session());
            r62::core::Document nextDoc;
            auto err = persistence::readCdxml(buildFixtureCdxml(d), nextDoc);
            if (!err.ok()) {
                error = err.message;
                signature.clear();
                return;
            }
            session->doc = std::move(nextDoc);
            d.apply(session->doc);
            session->refresh();
            if (!renderer) {
                renderer.reset(new compatible::Renderer());
                renderer->initialize(nullptr);
            }
        } catch (const std::exception& e) {
            error = e.what();
            signature.clear();
        }
    }

    void draw(HDC dc, RECT rect, float dpi, const DrawingSettings& d, const Palette& p, bool deferUpdate = false) {
        int w = rect.right - rect.left;
        int h = rect.bottom - rect.top;
        if (w <= 20 || h <= 20) return;

        int headerPx = int(std::lround(40 * dpi));
        int footerPx = int(std::lround(54 * dpi));
        int padPx = int(std::lround(16 * dpi));

        {
            Gdiplus::Graphics g(dc);
            g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
            g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);
            g.ScaleTransform(dpi, dpi);
            Gdiplus::RectF box(rect.left / dpi, rect.top / dpi, w / dpi, h / dpi);
            drawCard(g, box, p, L"实时样式预览", L"");

            // Subtle framed specimen mat around the live renderer viewport
            Gdiplus::RectF well(box.X + 14.f, box.Y + 38.f, box.Width - 28.f,
                                std::max(24.f, box.Height - 38.f - 54.f));
            Gdiplus::GraphicsPath wp;
            studio_ui::roundPath(wp, well, 8.f);
            Gdiplus::SolidBrush wb(p.cardBg);
            g.FillPath(&wb, &wp);
            Gdiplus::Pen wpen(p.hairline, 1.f);
            g.DrawPath(&wpen, &wp);
        }

        int vw = w - padPx * 2;
        int vh = h - headerPx - footerPx - int(std::lround(4 * dpi));
        if (vw > 16 && vh > 16) {
            if (!deferUpdate) update(d);
            if (session && renderer && makeSignature(d) == signature) {
                auto bounds = session->scene.bounds();
                if (!bounds.empty()) {
                    auto view = session->renderView;
                    view.widthPx = vw;
                    view.heightPx = vh;
                    view.transform.dpiScale = 1.0;
                    view.transform.viewportCenter = r62::core::Vec2(vw * 0.5, vh * 0.5);
                    view.transform.center = (bounds.min + bounds.max) * 0.5;
                    double fitScale = std::min((vw - 24.0 * dpi) / std::max(1.0, bounds.width()),
                                               (vh - 24.0 * dpi) / std::max(1.0, bounds.height()));
                    double targetScale = std::min(fitScale, 2.05 * double(dpi));
                    view.transform.scale = std::max(0.35 * double(dpi), targetScale);
                    if (renderer->draw(session->scene, nullptr, view, nullptr).ok()) {
                        int saved = SaveDC(dc);
                        SetViewportOrgEx(dc, rect.left + padPx, rect.top + headerPx + int(std::lround(2 * dpi)), nullptr);
                        renderer->present(dc);
                        RestoreDC(dc, saved);
                    }
                }
            } else if (deferUpdate) {
                Gdiplus::Graphics g(dc);
                g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
                g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);
                g.ScaleTransform(dpi, dpi);
                studio_ui::label(g, L"正在加载样式预览…",
                                 Gdiplus::RectF((rect.left + padPx) / dpi, (rect.top + headerPx) / dpi,
                                                vw / dpi, vh / dpi),
                                 11.5f, p.muted, false, true);
            }
        }

        // Bottom caption sample using draft captionFontName / captionFontSize
        {
            Gdiplus::Graphics g(dc);
            g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
            g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);
            g.ScaleTransform(dpi, dpi);
            float lx = rect.left / dpi + 16.f;
            float ly = (rect.bottom - footerPx) / dpi + 6.f;
            float lw = w / dpi - 32.f;
            Gdiplus::Pen rule(p.hairline, 1.f);
            g.DrawLine(&rule, lx, ly, lx + lw, ly);
            float sampleSize = float(std::max(8.5, std::min(14.5, d.captionFontSize)));
            Gdiplus::Font captionFont(d.captionFontName.c_str(), sampleSize, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
            Gdiplus::SolidBrush inkBrush(p.ink);
            Gdiplus::StringFormat fmt;
            fmt.SetAlignment(Gdiplus::StringAlignmentCenter);
            fmt.SetLineAlignment(Gdiplus::StringAlignmentCenter);
            fmt.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
            fmt.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
            std::wstring sample = d.captionFontName + L" " + std::to_wstring(int(std::lround(d.captionFontSize))) + L" pt";
            g.DrawString(sample.c_str(), int(sample.size()), &captionFont,
                         Gdiplus::RectF(lx, ly + 6.f, lw, 18.f), &fmt, &inkBrush);

            wchar_t metrics[128] = {};
            swprintf(metrics, 128, L"%.1f pt · %.2f pt · %.0f°", d.bondLength, d.lineWidth, d.chainAngle);
            studio_ui::label(g, metrics, Gdiplus::RectF(lx, ly + 25.f, lw, 16.f), 10.5f, p.muted, false, true, true);
        }
    }
};

inline void drawPageGridPreview(HDC dc, RECT rect, float dpi, double widthMm, double heightMm,
                                int across, int down, bool isDefault, const Palette& p) {
    int w = rect.right - rect.left;
    int h = rect.bottom - rect.top;
    if (w <= 20 || h <= 20) return;

    Gdiplus::Graphics g(dc);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);
    g.ScaleTransform(dpi, dpi);

    Gdiplus::RectF box(rect.left / dpi, rect.top / dpi, w / dpi, h / dpi);
    drawCard(g, box, p, L"页面与网格预览", L"");

    double safeW = (std::isfinite(widthMm) && widthMm >= 25.4 && widthMm <= 5080.0) ? widthMm : 210.0;
    double safeH = (std::isfinite(heightMm) && heightMm >= 25.4 && heightMm <= 5080.0) ? heightMm : 297.0;
    int cols = std::max(1, std::min(pagedefaults::maxSheetsPerAxis, across));
    int rows = std::max(1, std::min(pagedefaults::maxSheetsPerAxis, down));

    float matX = box.X + 16.f;
    float matY = box.Y + 42.f;
    float matW = box.Width - 32.f;
    float matH = std::max(88.f, box.Height - 116.f);
    // Reserve clean room inside mat for top & right proportional dimension marks
    float areaX = matX + 16.f;
    float areaY = matY + 26.f;
    float areaW = std::max(28.f, matW - 52.f);
    float areaH = std::max(28.f, matH - 40.f);

    double totalW = safeW * cols;
    double totalH = safeH * rows;
    double aspect = totalW / std::max(1.0, totalH);
    float drawW = areaW;
    float drawH = float(drawW / aspect);
    if (drawH > areaH) {
        drawH = areaH;
        drawW = float(drawH * aspect);
    }
    drawW = std::max(24.f, drawW);
    drawH = std::max(24.f, drawH);
    float px = areaX + (areaW - drawW) * 0.5f;
    float py = areaY + (areaH - drawH) * 0.5f;

    // Quiet canvas mat
    Gdiplus::GraphicsPath matPath;
    studio_ui::roundPath(matPath, Gdiplus::RectF(matX, matY, matW, matH), 8.f);
    Gdiplus::SolidBrush matFill(p.soft);
    g.FillPath(&matFill, &matPath);
    Gdiplus::Pen matPen(p.hairline, 1.f);
    g.DrawPath(&matPen, &matPath);

    // Proportional dimension marks (top width & right height)
    {
        Gdiplus::Pen dimPen(p.inputBorderHover, 1.f);
        float topY = py - 9.f;
        g.DrawLine(&dimPen, px, topY, px + drawW, topY);
        g.DrawLine(&dimPen, px, topY - 3.f, px, topY + 3.f);
        g.DrawLine(&dimPen, px + drawW, topY - 3.f, px + drawW, topY + 3.f);
        wchar_t topTxt[48] = {};
        swprintf(topTxt, 48, L"%.0f mm", totalW);
        studio_ui::label(g, topTxt, Gdiplus::RectF(px - 10.f, topY - 15.f, drawW + 20.f, 14.f),
                         9.5f, p.muted, false, true, true);

        float rightX = px + drawW + 9.f;
        g.DrawLine(&dimPen, rightX, py, rightX, py + drawH);
        g.DrawLine(&dimPen, rightX - 3.f, py, rightX + 3.f, py);
        g.DrawLine(&dimPen, rightX - 3.f, py + drawH, rightX + 3.f, py + drawH);
        wchar_t sideTxt[48] = {};
        swprintf(sideTxt, 48, L"%.0f mm", totalH);
        const auto savedTransform = g.Save();
        g.TranslateTransform(rightX + 9.f, py + drawH * 0.5f);
        g.RotateTransform(90.f);
        studio_ui::label(g, sideTxt, Gdiplus::RectF(-42.f, -7.f, 84.f, 14.f),
                         9.5f, p.muted, false, true, true);
        g.Restore(savedTransform);
    }

    // Paper shadow + sheet
    if (!p.highContrast) {
        Gdiplus::SolidBrush sh(Gdiplus::Color(18, 15, 23, 42));
        g.FillRectangle(&sh, px + 2.f, py + 3.f, drawW, drawH);
    }
    Gdiplus::SolidBrush paper(p.cardBg);
    g.FillRectangle(&paper, px, py, drawW, drawH);
    Gdiplus::Pen sheetBorder(p.accent, 1.25f);
    g.DrawRectangle(&sheetBorder, px, py, drawW, drawH);

    // Grid lines for multi-sheet pages
    Gdiplus::Pen gridPen(p.cardBorder, 1.f);
    gridPen.SetDashStyle(Gdiplus::DashStyleDash);
    for (int c = 1; c < cols; ++c) {
        float gx = px + drawW * float(c) / float(cols);
        g.DrawLine(&gridPen, gx, py + 1.f, gx, py + drawH - 1.f);
    }
    for (int r = 1; r < rows; ++r) {
        float gy = py + drawH * float(r) / float(rows);
        g.DrawLine(&gridPen, px + 1.f, gy, px + drawW - 1.f, gy);
    }

    // Center grid label
    std::wstring gridLabel = std::to_wstring(cols) + L" × " + std::to_wstring(rows);
    studio_ui::label(g, gridLabel, Gdiplus::RectF(px, py, drawW, drawH), 12.f, p.accent, true, true, true);

    // Summary metrics below
    float infoY = box.GetBottom() - 62.f;
    wchar_t dims[128] = {};
    swprintf(dims, 128, L"%.1f × %.1f mm", safeW, safeH);
    studio_ui::label(g, dims, Gdiplus::RectF(box.X + 14.f, infoY, box.Width - 28.f, 20.f),
                     12.f, p.ink, true, true, true);
    wchar_t total[128] = {};
    swprintf(total, 128, L"%.0f × %.0f mm (%d)", totalW, totalH, cols * rows);
    studio_ui::label(g, total, Gdiplus::RectF(box.X + 14.f, infoY + 19.f, box.Width - 28.f, 17.f),
                     10.5f, p.muted, false, true, true);
    if (isDefault) {
        drawPill(g, Gdiplus::RectF(box.X + 34.f, infoY + 39.f, box.Width - 68.f, 18.f),
                 L"默认页面", p.badgeBg, p.badgeBorder, p.strong, 10.f, true);
    }
}

inline void drawContextMenuPreview(HDC dc, RECT rect, float dpi,
                                   const std::map<const contextmenu::Option*, bool>& draft,
                                   const std::map<std::wstring, bool>& foldDraft,
                                   const Palette& p) {
    int w = rect.right - rect.left;
    int h = rect.bottom - rect.top;
    if (w <= 40 || h <= 60) return;

    Gdiplus::Graphics g(dc);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);
    g.ScaleTransform(dpi, dpi);

    Gdiplus::RectF box(rect.left / dpi, rect.top / dpi, w / dpi, h / dpi);
    drawCard(g, box, p, L"右键菜单样式", L"");

    // Build a sample selection from the draft. Reuse the actual popup's
    // grouping, quick actions, icon mapping, viewport and footer renderer.
    HMENU menu=CreatePopupMenu();
    if(!menu)return;
    for(const auto& row:contextmenu::options()){
        const bool paste=&row==contextmenu::find(contextmenu::Blank,1);
        if((row.scope!=contextmenu::Selection&&!paste)||row.command==79)continue;
        auto it=draft.find(&row);
        if(it==draft.end()||!it->second)continue;
        studio_i18n::appendMenu(menu,MF_STRING,paste?contextmenu::selectionPaste:row.command,row.caption);
    }
    HMENU grouped=contextmenu::groupedMenu(contextmenu::Selection,menu,&foldDraft);
    contextmenu::ShowContext sample;
    sample.footerFormula=L"C₆H₆";
    sample.footerMass=L"78.11 g/mol";
    contextmenu::ContextMenuPopup popup;
    popup.model=contextmenu::buildModel(contextmenu::Selection,grouped,&sample);
    DestroyMenu(grouped);
    DestroyMenu(menu);
    if(popup.model.items.empty()&&popup.model.quick.empty()){
        studio_ui::label(g,L"—",box,12.f,p.muted,false,true,true);
        return;
    }
    auto& panel=popup.root;
    panel.entries=&popup.model.items;
    panel.quick=&popup.model.quick;
    panel.footerFormula=popup.model.footerFormula;
    panel.footerMass=popup.model.footerMass;
    const float zoom=std::min(1.f,(box.Width-16.f)/268.f);
    popup.workArea={0,0,LONG((box.Width-16.f)/zoom)-4,LONG((box.Height-40.f)/zoom)-4};
    popup.layoutPanel(panel);
    g.TranslateTransform(box.X+(box.Width-(panel.cardW+20.f)*zoom)*.5f,box.Y+32.f);
    g.ScaleTransform(zoom,zoom);
    popup.paintPanelContent(g,panel);
}

} // namespace settings_visuals
