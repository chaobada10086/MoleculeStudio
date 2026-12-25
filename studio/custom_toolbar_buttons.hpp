#pragma once

// User-customizable sidebar buttons and hardware-composited (WS_EX_LAYERED)
// floating buttons with zero-trail dragging/resizing and a modern icon-based
// customization dialog. Persists configuration in interface.ini under [CustomToolbar].

namespace studio_custom_toolbar {

struct ToolItem {
    std::string category;
    std::string id;
    std::string label;
    std::string icon;
    std::string cmd;
    int arg = 0;
    uint32_t arrowPresetId = 0;

    Button toButton() const {
        Button b(id.empty() ? ("custom." + cmd) : id, label, icon, cmd, arg);
        b.enabled = true;
        return b;
    }
};

struct FloatingSpec {
    ToolItem tool;
    float x = 24.f;
    float y = 24.f;
    float w = 48.f;
    float h = 48.f;
    bool locked = false;
};

struct Config {
    std::vector<ToolItem> sidebar;
    std::vector<FloatingSpec> floating;
};

inline std::string escapeField(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        if (c == '\\' || c == '|' || c == '\r' || c == '\n') {
            out.push_back('\\');
            out.push_back(c == '\r' ? 'r' : c == '\n' ? 'n' : c);
        } else {
            out.push_back(c);
        }
    }
    return out;
}

inline std::vector<std::string> splitFields(const std::string& line) {
    std::vector<std::string> fields;
    std::string cur;
    bool esc = false;
    for (char c : line) {
        if (esc) {
            cur.push_back(c == 'r' ? '\r' : c == 'n' ? '\n' : c);
            esc = false;
        } else if (c == '\\') {
            esc = true;
        } else if (c == '|') {
            fields.push_back(cur);
            cur.clear();
        } else {
            cur.push_back(c);
        }
    }
    fields.push_back(cur);
    return fields;
}

inline void saveConfig(const Config& cfg, const std::wstring& iniPath) {
    const wchar_t* sec = L"CustomToolbar";
    WritePrivateProfileStringW(sec, nullptr, nullptr, iniPath.c_str());
    WritePrivateProfileStringW(sec, L"SidebarCount", std::to_wstring(cfg.sidebar.size()).c_str(), iniPath.c_str());
    for (size_t i = 0; i < cfg.sidebar.size(); ++i) {
        const auto& t = cfg.sidebar[i];
        std::string line = escapeField(t.label) + "|" + escapeField(t.icon) + "|" + escapeField(t.cmd) + "|" +
                           std::to_string(t.arg) + "|" + std::to_string(t.arrowPresetId) + "|" + escapeField(t.category);
        std::wstring key = L"Sidebar" + std::to_wstring(i);
        WritePrivateProfileStringW(sec, key.c_str(), W(line).c_str(), iniPath.c_str());
    }
    WritePrivateProfileStringW(sec, L"FloatingCount", std::to_wstring(cfg.floating.size()).c_str(), iniPath.c_str());
    for (size_t i = 0; i < cfg.floating.size(); ++i) {
        const auto& f = cfg.floating[i];
        const auto& t = f.tool;
        char nums[128];
        snprintf(nums, sizeof(nums), "%d|%u|%.1f|%.1f|%.1f|%.1f|%d",
                 t.arg, t.arrowPresetId, f.x, f.y, f.w, f.h, f.locked ? 1 : 0);
        std::string line = escapeField(t.label) + "|" + escapeField(t.icon) + "|" + escapeField(t.cmd) + "|" +
                           nums + "|" + escapeField(t.category);
        std::wstring key = L"Floating" + std::to_wstring(i);
        WritePrivateProfileStringW(sec, key.c_str(), W(line).c_str(), iniPath.c_str());
    }
}

inline Config loadConfig(const std::wstring& iniPath) {
    Config cfg;
    const wchar_t* sec = L"CustomToolbar";
    int sc = std::max(0, std::min(64, int(GetPrivateProfileIntW(sec, L"SidebarCount", 0, iniPath.c_str()))));
    wchar_t buf[1024];
    for (int i = 0; i < sc; ++i) {
        std::wstring key = L"Sidebar" + std::to_wstring(i);
        GetPrivateProfileStringW(sec, key.c_str(), L"", buf, 1024, iniPath.c_str());
        if (!buf[0]) continue;
        auto f = splitFields(U(buf));
        if (f.size() < 5 || f[2].empty()) continue;
        ToolItem t;
        t.id = "left.custom." + std::to_string(i);
        t.label = f[0];
        t.icon = f[1];
        t.cmd = f[2];
        t.arg = std::atoi(f[3].c_str());
        t.arrowPresetId = uint32_t(std::strtoul(f[4].c_str(), nullptr, 10));
        if (f.size() >= 6) t.category = f[5];
        cfg.sidebar.push_back(std::move(t));
    }
    int fc = std::max(0, std::min(64, int(GetPrivateProfileIntW(sec, L"FloatingCount", 0, iniPath.c_str()))));
    for (int i = 0; i < fc; ++i) {
        std::wstring key = L"Floating" + std::to_wstring(i);
        GetPrivateProfileStringW(sec, key.c_str(), L"", buf, 1024, iniPath.c_str());
        if (!buf[0]) continue;
        auto f = splitFields(U(buf));
        if (f.size() < 10 || f[2].empty()) continue;
        FloatingSpec sp;
        sp.tool.id = "float.custom." + std::to_string(i);
        sp.tool.label = f[0];
        sp.tool.icon = f[1];
        sp.tool.cmd = f[2];
        sp.tool.arg = std::atoi(f[3].c_str());
        sp.tool.arrowPresetId = uint32_t(std::strtoul(f[4].c_str(), nullptr, 10));
        sp.x = float(std::atof(f[5].c_str()));
        sp.y = float(std::atof(f[6].c_str()));
        sp.w = std::max(32.f, std::min(144.f, float(std::atof(f[7].c_str()))));
        sp.h = std::max(32.f, std::min(88.f, float(std::atof(f[8].c_str()))));
        sp.locked = std::atoi(f[9].c_str()) != 0;
        if (f.size() >= 11) sp.tool.category = f[10];
        cfg.floating.push_back(std::move(sp));
    }
    return cfg;
}

inline void drawToolGlyph(Graphics& g, const ToolItem& tool, RectF r, Color c) {
    if (tool.arrowPresetId != 0) {
        RectF ab(r.X, r.Y + r.Height * 0.14f, r.Width, r.Height * 0.72f);
        arrowPreview(g, tool.arrowPresetId, ab, c);
    } else if (!tool.icon.empty()) {
        icon(g, tool.icon, r, c);
    } else {
        std::wstring w = studio_i18n::tr(W(tool.label));
        if (w.size() > 2) w = w.substr(0, 2);
        FontFamily fam(L"Microsoft YaHei UI");
        Font font(&fam, std::max(8.5f, std::min(11.5f, r.Height * 0.56f)), FontStyleRegular, UnitPixel);
        StringFormat fmt;
        fmt.SetAlignment(StringAlignmentCenter);
        fmt.SetLineAlignment(StringAlignmentCenter);
        fmt.SetFormatFlags(StringFormatFlagsNoWrap);
        SolidBrush br(c);
        g.DrawString(w.c_str(), -1, &font, r, &fmt, &br);
    }
}

struct FloatingButtonManager {
    static constexpr float kShadowPad = 6.f;
    static constexpr UINT kTipTimer = 301;

    struct Widget {
        FloatingButtonManager* owner = nullptr;
        size_t index = 0;
        HWND hwnd = nullptr;
        bool hover = false;
        bool hoverResize = false;
        bool pressed = false;
        bool dragging = false;
        bool resizing = false;
        POINT downScreen = {0, 0};
        float startX = 0.f, startY = 0.f, startW = 48.f, startH = 48.f;
    };

    HWND parent = nullptr;
    HWND tip = nullptr;
    HFONT tipFont = nullptr;
    UINT tipFontDpi = 0;
    std::wstring tipText;
    int tipWidgetIndex = -1;
    RECT canvasRect = {0, 0, 800, 600};
    float scale = 1.f;
    bool visible = true;
    LeftQuickToolbar::HostState cachedState;
    std::vector<FloatingSpec> items;
    std::vector<std::unique_ptr<Widget>> widgets;

    std::function<void(const Button&)> onExecute;
    std::function<void(uint32_t)> onChooseArrow;
    std::function<void()> onChanged;
    std::function<void()> onOpenCustomize;
    std::function<void()> onFocusCanvas;
    std::function<std::string(const Button&, bool)> onToolTip;

    ~FloatingButtonManager() { destroy(); }

    static void registerClass() {
        static bool registered = false;
        if (registered) return;
        WNDCLASSW wc = {};
        wc.style = CS_DBLCLKS;
        wc.lpfnWndProc = widgetProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
        wc.lpszClassName = L"MoleculeStudioFloatingButton";
        RegisterClassW(&wc);
        registered = true;
    }

    HWND topOwner() const {
        if (!parent || !IsWindow(parent)) return nullptr;
        HWND root = GetAncestor(parent, GA_ROOT);
        return root ? root : parent;
    }

    bool shouldShow() const {
        if (!visible || !parent || !IsWindow(parent) || !IsWindowVisible(parent)) return false;
        HWND root = topOwner();
        if (!root || !IsWindowVisible(root) || IsIconic(root)) return false;
        return (canvasRect.right - canvasRect.left) > 16 && (canvasRect.bottom - canvasRect.top) > 16;
    }

    void attach(HWND p) {
        parent = p;
        registerClass();
        rebuild();
    }

    void hideTip() {
        for (auto& w : widgets) {
            if (w && w->hwnd) KillTimer(w->hwnd, kTipTimer);
        }
        if (tip && IsWindow(tip)) {
            TOOLINFOW ti = {};
            ti.cbSize = sizeof(ti);
            ti.hwnd = topOwner();
            ti.uId = 77;
            SendMessageW(tip, TTM_TRACKACTIVATE, FALSE, LPARAM(&ti));
        }
        tipWidgetIndex = -1;
    }

    void showTipFor(size_t idx) {
        if (idx >= widgets.size() || idx >= items.size()) return;
        HWND hw = widgets[idx]->hwnd;
        HWND ownerWin = topOwner();
        if (!hw || !ownerWin || !IsWindowVisible(hw)) return;
        std::string raw = onToolTip ? onToolTip(items[idx].tool.toButton(), false) : items[idx].tool.label;
        if (raw.empty()) raw = items[idx].tool.label;
        tipText = studio_i18n::tr(W(raw));
        if (tipText.empty()) return;

        if (!tip || !IsWindow(tip)) {
            tip = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, TOOLTIPS_CLASSW, nullptr,
                                  WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP,
                                  CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
                                  ownerWin, nullptr, GetModuleHandleW(nullptr), nullptr);
            if (!tip) return;
            SendMessageW(tip, TTM_SETMAXTIPWIDTH, 0, 320);
            TOOLINFOW ti = {};
            ti.cbSize = sizeof(ti);
            ti.uFlags = TTF_TRACK | TTF_ABSOLUTE;
            ti.hwnd = ownerWin;
            ti.uId = 77;
            ti.lpszText = const_cast<wchar_t*>(tipText.c_str());
            SendMessageW(tip, TTM_ADDTOOLW, 0, LPARAM(&ti));
        }
        UINT dpi = GetDpiForWindow(ownerWin);
        if (!dpi) dpi = 96;
        if (!tipFont || tipFontDpi != dpi) {
            if (tipFont) DeleteObject(tipFont);
            tipFont = CreateFontW(-MulDiv(9, int(dpi), 72), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                  DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Microsoft YaHei UI");
            tipFontDpi = dpi;
            if (tipFont) SendMessageW(tip, WM_SETFONT, WPARAM(tipFont), FALSE);
        }
        TOOLINFOW ti = {};
        ti.cbSize = sizeof(ti);
        ti.uFlags = TTF_TRACK | TTF_ABSOLUTE;
        ti.hwnd = ownerWin;
        ti.uId = 77;
        ti.lpszText = const_cast<wchar_t*>(tipText.c_str());
        SendMessageW(tip, TTM_UPDATETIPTEXTW, 0, LPARAM(&ti));
        RECT wr = {};
        GetWindowRect(hw, &wr);
        int padPx = int(std::round(kShadowPad * scale));
        int tx = wr.left + padPx;
        int ty = wr.bottom - padPx + int(std::round(6.f * scale));
        SendMessageW(tip, TTM_TRACKPOSITION, 0, MAKELPARAM(tx, ty));
        SendMessageW(tip, TTM_TRACKACTIVATE, TRUE, LPARAM(&ti));
        tipWidgetIndex = int(idx);
    }

    void destroy() {
        hideTip();
        if (tip) { DestroyWindow(tip); tip = nullptr; }
        if (tipFont) { DeleteObject(tipFont); tipFont = nullptr; tipFontDpi = 0; }
        for (auto& w : widgets) {
            if (w && w->hwnd) {
                DestroyWindow(w->hwnd);
                w->hwnd = nullptr;
            }
        }
        widgets.clear();
    }

    bool itemActive(const ToolItem& t) const {
        if (t.cmd == "@undo" || t.cmd == "@redo" || t.cmd == "@color") return false;
        if (cachedState.modelBlocksDrawing && t.cmd.compare(0, 6, "choose") == 0) return false;
        if (t.arrowPresetId != 0) {
            if (cachedState.partialChargePlacement || cachedState.radicalPlacing || cachedState.ringPlacing || cachedState.patternPlacing || cachedState.modalOverride)
                return false;
            const auto* p = arrows::presetByCommand(cachedState.activeCommand);
            return p && p->presetId == t.arrowPresetId;
        }
        if (t.cmd == "@partialCharge") return cachedState.partialChargePlacement != 0 && ((t.arg < 0) == (cachedState.partialChargePlacement < 0));
        if (t.cmd == "chooseSymbolTool_Radical" && cachedState.radicalPlacing) return true;
        if (t.cmd == "@otherRings" && cachedState.ringPlacing) return true;
        if (t.cmd == "@shapes" && cachedState.patternPlacing) return true;
        if (cachedState.partialChargePlacement || cachedState.radicalPlacing || cachedState.ringPlacing || cachedState.patternPlacing || cachedState.modalOverride)
            return false;
        return !t.cmd.empty() && t.cmd == cachedState.activeCommand;
    }

    void rebuild() {
        destroy();
        HWND ownerWin = topOwner();
        if (!ownerWin) return;
        registerClass();
        for (size_t i = 0; i < items.size(); ++i) {
            auto w = std::unique_ptr<Widget>(new Widget());
            w->owner = this;
            w->index = i;
            w->hwnd = CreateWindowExW(
                WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
                L"MoleculeStudioFloatingButton", W(items[i].tool.label).c_str(),
                WS_POPUP,
                0, 0, 1, 1,
                ownerWin, nullptr, GetModuleHandleW(nullptr), w.get());
            widgets.push_back(std::move(w));
        }
        layout(canvasRect, scale, visible);
    }

    void clampSpec(FloatingSpec& sp) const {
        sp.w = std::max(32.f, std::min(144.f, sp.w));
        sp.h = std::max(32.f, std::min(88.f, sp.h));
        float cw = std::max(120.f, (canvasRect.right - canvasRect.left) / std::max(0.5f, scale));
        float ch = std::max(120.f, (canvasRect.bottom - canvasRect.top) / std::max(0.5f, scale));
        sp.x = std::max(4.f, std::min(std::max(4.f, cw - sp.w - 4.f), sp.x));
        sp.y = std::max(4.f, std::min(std::max(4.f, ch - sp.h - 4.f), sp.y));
    }

    POINT screenOriginFor(const FloatingSpec& sp) const {
        POINT origin = {canvasRect.left, canvasRect.top};
        if (parent && IsWindow(parent)) ClientToScreen(parent, &origin);
        int padPx = int(std::round(kShadowPad * scale));
        return {
            origin.x + int(std::round(sp.x * scale)) - padPx,
            origin.y + int(std::round(sp.y * scale)) - padPx
        };
    }

    // Fast move-only path: DWM moves the GPU sprite with zero repaint and zero canvas invalidation!
    void moveWidgetOnly(size_t i) {
        if (i >= widgets.size() || i >= items.size()) return;
        HWND hw = widgets[i]->hwnd;
        if (!hw || !IsWindow(hw)) return;
        if (!shouldShow()) {
            if (IsWindowVisible(hw)) ShowWindow(hw, SW_HIDE);
            return;
        }
        clampSpec(items[i]);
        POINT pt = screenOriginFor(items[i]);
        UINT flags = SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE;
        if (!IsWindowVisible(hw)) flags |= SWP_SHOWWINDOW;
        SetWindowPos(hw, nullptr, pt.x, pt.y, 0, 0, flags);
    }

    void repositionAll() {
        for (size_t i = 0; i < widgets.size(); ++i) moveWidgetOnly(i);
    }

    void setVisible(bool vis) {
        visible = vis;
        if (!shouldShow()) {
            for (auto& w : widgets) {
                if (w && w->hwnd && IsWindowVisible(w->hwnd)) ShowWindow(w->hwnd, SW_HIDE);
            }
        } else {
            for (size_t i = 0; i < widgets.size(); ++i) updateWidgetVisual(i, true);
        }
    }

    void updateWidgetVisual(size_t i, bool ensureShown = false) {
        if (i >= widgets.size() || i >= items.size()) return;
        auto& wg = *widgets[i];
        HWND hw = wg.hwnd;
        if (!hw || !IsWindow(hw)) return;
        if (!shouldShow()) {
            if (IsWindowVisible(hw)) ShowWindow(hw, SW_HIDE);
            return;
        }
        auto& sp = items[i];
        clampSpec(sp);
        int padPx = int(std::round(kShadowPad * scale));
        int pw = std::max(24, int(std::round(sp.w * scale)));
        int ph = std::max(24, int(std::round(sp.h * scale)));
        int surfW = pw + 2 * padPx;
        int surfH = ph + 2 * padPx;

        BITMAPINFO bmi = {};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = surfW;
        bmi.bmiHeader.biHeight = -surfH;
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;

        HDC screenDc = GetDC(nullptr);
        HDC memDc = CreateCompatibleDC(screenDc);
        void* bits = nullptr;
        HBITMAP dib = CreateDIBSection(memDc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (dib && bits) {
            memset(bits, 0, size_t(surfW) * size_t(surfH) * 4);
            HGDIOBJ oldBmp = SelectObject(memDc, dib);
            {
                Graphics g(memDc);
                g.SetPageUnit(UnitPixel);
                g.ScaleTransform(scale, scale);
                g.SetSmoothingMode(SmoothingModeAntiAlias);
                g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);

                const auto pal = LeftQuickToolbar::palette();
                const bool active = itemActive(sp.tool);
                const float rad = std::min(12.f, std::min(sp.w, sp.h) * 0.26f);
                RectF card(kShadowPad, kShadowPad, sp.w, sp.h);

                // Soft DWM-composited drop shadow
                if (pal.shadowOuter.GetA() > 0) {
                    GraphicsPath s1;
                    studio_ui::roundPath(s1, RectF(card.X, card.Y + 2.5f, card.Width, card.Height), rad);
                    SolidBrush b1(pal.shadowOuter);
                    g.FillPath(&b1, &s1);
                }
                if (pal.shadowInner.GetA() > 0) {
                    GraphicsPath s2;
                    studio_ui::roundPath(s2, RectF(card.X, card.Y + 1.f, card.Width, card.Height), rad);
                    SolidBrush b2(pal.shadowInner);
                    g.FillPath(&b2, &s2);
                }

                GraphicsPath path;
                studio_ui::roundPath(path, card, rad);
                Color bg = active ? pal.activeBg : (wg.pressed ? pal.pressedBg : (wg.hover ? pal.hoverBg : pal.surface));
                SolidBrush fill(bg);
                g.FillPath(&fill, &path);

                Color borderCol = active ? pal.activeIcon : (wg.hover ? pal.activeIcon : pal.border);
                Pen border(borderCol, active || wg.hover ? 1.5f : 1.05f);
                g.DrawPath(&border, &path);

                Color fg = (active || wg.hover) ? pal.activeIcon : pal.icon;
                const bool showWideLabel = (sp.w >= sp.h + 24.f);
                const bool showStackedLabel = (!showWideLabel && sp.h >= 62.f);
                const bool hasIcon = sp.tool.arrowPresetId != 0 || !sp.tool.icon.empty();
                std::wstring txt = studio_i18n::tr(W(sp.tool.label));
                FontFamily fam(L"Microsoft YaHei UI");

                if (showWideLabel && hasIcon) {
                    float side = std::max(16.f, std::min(32.f, sp.h * 0.52f));
                    float fontPx = std::max(11.f, std::min(16.f, sp.h * 0.30f));
                    Font font(&fam, fontPx, FontStyleRegular, UnitPixel);
                    RectF measured;
                    g.MeasureString(txt.c_str(), -1, &font, PointF(0, 0), &measured);
                    float gap = 6.f;
                    float maxTextW = std::max(16.f, sp.w - side - gap - 18.f);
                    float usedTextW = std::min(maxTextW, measured.Width + 2.f);
                    float totalW = side + gap + usedTextW;
                    float startX = card.X + (sp.w - totalW) * 0.5f;

                    RectF icRect(startX, card.Y + (sp.h - side) * 0.5f, side, side);
                    drawToolGlyph(g, sp.tool, icRect, fg);

                    RectF textRect(icRect.GetRight() + gap, card.Y + 2.f, usedTextW, sp.h - 4.f);
                    StringFormat fmt;
                    fmt.SetAlignment(StringAlignmentNear);
                    fmt.SetLineAlignment(StringAlignmentCenter);
                    fmt.SetTrimming(StringTrimmingEllipsisCharacter);
                    fmt.SetFormatFlags(StringFormatFlagsNoWrap);
                    SolidBrush tb(fg);
                    g.DrawString(txt.c_str(), -1, &font, textRect, &fmt, &tb);
                } else if (showStackedLabel && hasIcon) {
                    float side = std::max(20.f, std::min(34.f, sp.h * 0.44f));
                    float fontPx = std::max(10.5f, std::min(13.f, sp.h * 0.17f));
                    Font font(&fam, fontPx, FontStyleRegular, UnitPixel);
                    float labelH = fontPx + 5.f;
                    float gap = 3.f;
                    float startY = card.Y + (sp.h - (side + gap + labelH)) * 0.5f;
                    RectF icRect(card.X + (sp.w - side) * 0.5f, startY, side, side);
                    drawToolGlyph(g, sp.tool, icRect, fg);
                    RectF textRect(card.X + 4.f, icRect.GetBottom() + gap, sp.w - 8.f, labelH);
                    StringFormat fmt;
                    fmt.SetAlignment(StringAlignmentCenter);
                    fmt.SetLineAlignment(StringAlignmentCenter);
                    fmt.SetTrimming(StringTrimmingEllipsisCharacter);
                    fmt.SetFormatFlags(StringFormatFlagsNoWrap);
                    SolidBrush tb(fg);
                    g.DrawString(txt.c_str(), -1, &font, textRect, &fmt, &tb);
                } else if (hasIcon) {
                    float side = std::max(16.f, std::min(34.f, std::min(sp.w, sp.h) * 0.54f));
                    RectF icRect(card.X + (sp.w - side) * 0.5f, card.Y + (sp.h - side) * 0.5f, side, side);
                    drawToolGlyph(g, sp.tool, icRect, fg);
                } else {
                    RectF textRect(card.X + 6.f, card.Y + 2.f, std::max(10.f, sp.w - 12.f), sp.h - 4.f);
                    float pt = std::max(10.f, std::min(15.f, std::min(sp.h * 0.34f, sp.w * 0.24f)));
                    Font font(&fam, pt, FontStyleRegular, UnitPixel);
                    StringFormat fmt;
                    fmt.SetAlignment(StringAlignmentCenter);
                    fmt.SetLineAlignment(StringAlignmentCenter);
                    fmt.SetTrimming(StringTrimmingEllipsisCharacter);
                    if (!showWideLabel) fmt.SetFormatFlags(StringFormatFlagsNoWrap);
                    SolidBrush tb(fg);
                    std::wstring shortTxt = txt;
                    if (!showWideLabel && shortTxt.size() > 2 && sp.w < 58.f) shortTxt = shortTxt.substr(0, 2);
                    g.DrawString(shortTxt.c_str(), -1, &font, textRect, &fmt, &tb);
                }

                if ((wg.hover || wg.resizing) && !sp.locked) {
                    Pen grip(wg.hoverResize || wg.resizing ? pal.activeIcon : pal.affordance, 1.3f);
                    grip.SetStartCap(LineCapRound);
                    grip.SetEndCap(LineCapRound);
                    g.DrawLine(&grip, card.GetRight() - 9.f, card.GetBottom() - 3.5f, card.GetRight() - 3.5f, card.GetBottom() - 9.f);
                    g.DrawLine(&grip, card.GetRight() - 5.5f, card.GetBottom() - 3.5f, card.GetRight() - 3.5f, card.GetBottom() - 5.5f);
                }
            }
            // Premultiply alpha for UpdateLayeredWindow
            uint8_t* p = static_cast<uint8_t*>(bits);
            const size_t pixels = size_t(surfW) * size_t(surfH);
            for (size_t k = 0; k < pixels; ++k, p += 4) {
                const uint32_t a = p[3];
                if (a < 255) {
                    p[0] = uint8_t((p[0] * a + 127) / 255);
                    p[1] = uint8_t((p[1] * a + 127) / 255);
                    p[2] = uint8_t((p[2] * a + 127) / 255);
                }
            }

            POINT dstPt = screenOriginFor(sp);
            SIZE dstSz = {surfW, surfH};
            POINT srcPt = {0, 0};
            BLENDFUNCTION bf = {};
            bf.BlendOp = AC_SRC_OVER;
            bf.SourceConstantAlpha = 255;
            bf.AlphaFormat = AC_SRC_ALPHA;
            UpdateLayeredWindow(hw, screenDc, &dstPt, &dstSz, memDc, &srcPt, 0, &bf, ULW_ALPHA);
            if (ensureShown && !IsWindowVisible(hw)) ShowWindow(hw, SW_SHOWNA);

            SelectObject(memDc, oldBmp);
            DeleteObject(dib);
        }
        DeleteDC(memDc);
        ReleaseDC(nullptr, screenDc);
    }

    void layout(const RECT& canvasInParent, float sc, bool vis) {
        bool scaleChanged = std::abs(scale - (sc > 0.1f ? sc : 1.f)) > 1e-3f;
        canvasRect = canvasInParent;
        scale = sc > 0.1f ? sc : 1.f;
        visible = vis;
        if (!shouldShow()) {
            for (auto& w : widgets) {
                if (w && w->hwnd && IsWindowVisible(w->hwnd)) ShowWindow(w->hwnd, SW_HIDE);
            }
            return;
        }
        for (size_t i = 0; i < widgets.size(); ++i) {
            if (scaleChanged || !IsWindowVisible(widgets[i]->hwnd)) updateWidgetVisual(i, true);
            else moveWidgetOnly(i);
        }
    }

    void syncState(const LeftQuickToolbar::HostState& st, bool force = false) {
        bool changed = force ||
            cachedState.activeCommand != st.activeCommand ||
            cachedState.arrowPreset != st.arrowPreset ||
            cachedState.partialChargePlacement != st.partialChargePlacement ||
            cachedState.radicalPlacing != st.radicalPlacing ||
            cachedState.ringPlacing != st.ringPlacing ||
            cachedState.patternPlacing != st.patternPlacing ||
            cachedState.modalOverride != st.modalOverride ||
            cachedState.modelBlocksDrawing != st.modelBlocksDrawing;
        cachedState = st;
        if (changed && shouldShow()) {
            for (size_t i = 0; i < widgets.size(); ++i) updateWidgetVisual(i, false);
        }
    }

    static bool inResizeCorner(float cx, float cy, float w, float h) {
        return cx >= w - 13.f && cy >= h - 13.f && cx <= w + 2.f && cy <= h + 2.f;
    }

    void showContextMenu(Widget& wg, POINT ptScreen) {
        if (wg.index >= items.size()) return;
        HMENU menu = CreatePopupMenu();
        AppendMenuW(menu, MF_STRING, 1, L"小尺寸 (36×36)");
        AppendMenuW(menu, MF_STRING, 2, L"中尺寸 (48×48)");
        AppendMenuW(menu, MF_STRING, 3, L"大尺寸 (64×64)");
        AppendMenuW(menu, MF_STRING, 4, L"宽标签 (112×40)");
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING | (items[wg.index].locked ? MF_CHECKED : 0), 5, L"锁定位置和大小");
        AppendMenuW(menu, MF_STRING, 6, L"自定义工具栏…");
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING, 7, L"删除此悬浮按钮");
        int cmd = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, ptScreen.x, ptScreen.y, 0, wg.hwnd, nullptr);
        DestroyMenu(menu);
        if (!cmd || wg.index >= items.size()) return;
        size_t idx = wg.index;
        if (cmd == 1) { items[idx].w = 36.f; items[idx].h = 36.f; updateWidgetVisual(idx, true); if (onChanged) onChanged(); }
        else if (cmd == 2) { items[idx].w = 48.f; items[idx].h = 48.f; updateWidgetVisual(idx, true); if (onChanged) onChanged(); }
        else if (cmd == 3) { items[idx].w = 64.f; items[idx].h = 64.f; updateWidgetVisual(idx, true); if (onChanged) onChanged(); }
        else if (cmd == 4) { items[idx].w = 112.f; items[idx].h = 40.f; updateWidgetVisual(idx, true); if (onChanged) onChanged(); }
        else if (cmd == 5) { items[idx].locked = !items[idx].locked; updateWidgetVisual(idx, false); if (onChanged) onChanged(); }
        else if (cmd == 6) { if (onOpenCustomize) onOpenCustomize(); }
        else if (cmd == 7) {
            items.erase(items.begin() + ptrdiff_t(idx));
            rebuild();
            if (onChanged) onChanged();
        }
    }

    static LRESULT CALLBACK widgetProc(HWND h, UINT m, WPARAM w, LPARAM l) {
        auto* wg = reinterpret_cast<Widget*>(GetWindowLongPtrW(h, GWLP_USERDATA));
        if (m == WM_NCCREATE) {
            wg = reinterpret_cast<Widget*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);
            SetWindowLongPtrW(h, GWLP_USERDATA, LONG_PTR(wg));
        }
        if (!wg || !wg->owner) return DefWindowProcW(h, m, w, l);
        auto* mgr = wg->owner;
        if (wg->index >= mgr->items.size()) return DefWindowProcW(h, m, w, l);

        switch (m) {
        case WM_MOUSEACTIVATE:
            return MA_NOACTIVATE;
        case WM_NCHITTEST: {
            POINT pt = {GET_X_LPARAM(l), GET_Y_LPARAM(l)};
            ScreenToClient(h, &pt);
            float cx = pt.x / mgr->scale - kShadowPad;
            float cy = pt.y / mgr->scale - kShadowPad;
            const auto& sp = mgr->items[wg->index];
            if (cx < 0.f || cy < 0.f || cx > sp.w || cy > sp.h) return HTTRANSPARENT;
            return HTCLIENT;
        }
        case WM_SETCURSOR: {
            if (LOWORD(l) == HTCLIENT) {
                const auto& sp = mgr->items[wg->index];
                if (!sp.locked && (wg->hoverResize || wg->resizing)) {
                    SetCursor(LoadCursorW(nullptr, MAKEINTRESOURCEW(32642))); // IDC_SIZENWSE
                } else if (wg->dragging) {
                    SetCursor(LoadCursorW(nullptr, MAKEINTRESOURCEW(32646))); // IDC_SIZEALL
                } else {
                    SetCursor(LoadCursorW(nullptr, MAKEINTRESOURCEW(32649))); // IDC_HAND
                }
                return TRUE;
            }
            break;
        }
        case WM_MOUSEMOVE: {
            TRACKMOUSEEVENT tme = {sizeof(tme), TME_LEAVE, h, 0};
            TrackMouseEvent(&tme);
            auto& sp = mgr->items[wg->index];
            float cx = GET_X_LPARAM(l) / mgr->scale - kShadowPad;
            float cy = GET_Y_LPARAM(l) / mgr->scale - kShadowPad;
            if (wg->resizing) {
                POINT cur;
                GetCursorPos(&cur);
                sp.w = wg->startW + (cur.x - wg->downScreen.x) / mgr->scale;
                sp.h = wg->startH + (cur.y - wg->downScreen.y) / mgr->scale;
                mgr->updateWidgetVisual(wg->index, false);
                return 0;
            }
            if (wg->pressed && !sp.locked) {
                POINT cur;
                GetCursorPos(&cur);
                if (!wg->dragging && (std::abs(cur.x - wg->downScreen.x) > 4 || std::abs(cur.y - wg->downScreen.y) > 4)) {
                    wg->dragging = true;
                }
                if (wg->dragging) {
                    sp.x = wg->startX + (cur.x - wg->downScreen.x) / mgr->scale;
                    sp.y = wg->startY + (cur.y - wg->downScreen.y) / mgr->scale;
                    mgr->moveWidgetOnly(wg->index);
                    return 0;
                }
            }
            bool wasHover = wg->hover;
            bool nextResize = !sp.locked && inResizeCorner(cx, cy, sp.w, sp.h);
            if (!wg->hover || wg->hoverResize != nextResize) {
                wg->hover = true;
                wg->hoverResize = nextResize;
                if (!wasHover) SetTimer(h, kTipTimer, 380, nullptr);
                mgr->updateWidgetVisual(wg->index, false);
            }
            return 0;
        }
        case WM_TIMER:
            if (w == kTipTimer) {
                KillTimer(h, kTipTimer);
                if (wg->hover && !wg->pressed && !wg->dragging && !wg->resizing) mgr->showTipFor(wg->index);
                return 0;
            }
            break;
        case WM_MOUSELEAVE:
            KillTimer(h, kTipTimer);
            if (mgr->tipWidgetIndex == int(wg->index)) mgr->hideTip();
            if (wg->hover || wg->hoverResize) {
                wg->hover = false;
                wg->hoverResize = false;
                mgr->updateWidgetVisual(wg->index, false);
            }
            return 0;
        case WM_LBUTTONDOWN: {
            mgr->hideTip();
            auto& sp = mgr->items[wg->index];
            float cx = GET_X_LPARAM(l) / mgr->scale - kShadowPad;
            float cy = GET_Y_LPARAM(l) / mgr->scale - kShadowPad;
            GetCursorPos(&wg->downScreen);
            wg->startX = sp.x;
            wg->startY = sp.y;
            wg->startW = sp.w;
            wg->startH = sp.h;
            wg->pressed = true;
            wg->dragging = false;
            wg->resizing = !sp.locked && inResizeCorner(cx, cy, sp.w, sp.h);
            SetCapture(h);
            SetWindowPos(h, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            mgr->updateWidgetVisual(wg->index, false);
            return 0;
        }
        case WM_LBUTTONUP: {
            bool wasDrag = wg->dragging;
            bool wasResize = wg->resizing;
            bool wasPressed = wg->pressed;
            wg->pressed = false;
            wg->dragging = false;
            wg->resizing = false;
            if (GetCapture() == h) ReleaseCapture();
            mgr->updateWidgetVisual(wg->index, false);
            if (wasDrag || wasResize) {
                if (mgr->onChanged) mgr->onChanged();
                if (mgr->onFocusCanvas) mgr->onFocusCanvas();
                return 0;
            }
            if (wasPressed && wg->index < mgr->items.size()) {
                const auto tool = mgr->items[wg->index].tool;
                if (tool.arrowPresetId != 0 && mgr->onChooseArrow) mgr->onChooseArrow(tool.arrowPresetId);
                else if (mgr->onExecute) mgr->onExecute(tool.toButton());
                if (mgr->onFocusCanvas) mgr->onFocusCanvas();
            }
            return 0;
        }
        case WM_MOUSEWHEEL: {
            if ((GetKeyState(VK_CONTROL) & 0x8000) && !mgr->items[wg->index].locked) {
                float step = GET_WHEEL_DELTA_WPARAM(w) > 0 ? 6.f : -6.f;
                mgr->items[wg->index].w += step;
                mgr->items[wg->index].h += step;
                mgr->updateWidgetVisual(wg->index, false);
                if (mgr->onChanged) mgr->onChanged();
                return 0;
            }
            break;
        }
        case WM_RBUTTONUP: {
            mgr->hideTip();
            POINT pt = {GET_X_LPARAM(l), GET_Y_LPARAM(l)};
            ClientToScreen(h, &pt);
            mgr->showContextMenu(*wg, pt);
            return 0;
        }
        case WM_CAPTURECHANGED:
            wg->pressed = wg->dragging = wg->resizing = false;
            mgr->updateWidgetVisual(wg->index, false);
            return 0;
        case WM_NCDESTROY:
            wg->hwnd = nullptr;
            break;
        }
        return DefWindowProcW(h, m, w, l);
    }
};

struct CustomizeDialogState {
    HWND hwnd = nullptr;
    HWND owner = nullptr;
    HFONT font = nullptr;
    HBRUSH surfaceBrush = nullptr;
    HBRUSH editBrush = nullptr;
    HDC bgDc = nullptr;
    HBITMAP bgBmp = nullptr;
    int bgW = 0, bgH = 0;
    size_t bgCatCount = SIZE_MAX, bgSideCount = SIZE_MAX, bgFloatCount = SIZE_MAX;
    UINT dpi = 96;
    float scale = 1.f;
    std::vector<ToolItem> catalog;
    std::vector<std::string> categories;
    std::vector<size_t> filtered;
    Config* config = nullptr;
    std::function<void()> onApply;

    HWND catCombo = nullptr;
    HWND searchEdit = nullptr;
    HWND catalogList = nullptr;
    HWND sidebarList = nullptr;
    HWND floatingList = nullptr;
    int hotButton = 0;

    int px(int v) const { return MulDiv(v, int(dpi), 96); }

    static LRESULT CALLBACK btnHoverProc(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR data) {
        auto* st = reinterpret_cast<CustomizeDialogState*>(data);
        if (m == WM_MOUSEMOVE) {
            TRACKMOUSEEVENT tme = {sizeof(tme), TME_LEAVE, h, 0};
            TrackMouseEvent(&tme);
            int id = GetDlgCtrlID(h);
            if (st->hotButton != id) { st->hotButton = id; InvalidateRect(h, nullptr, FALSE); }
        } else if (m == WM_MOUSELEAVE) {
            if (st->hotButton == GetDlgCtrlID(h)) { st->hotButton = 0; InvalidateRect(h, nullptr, FALSE); }
        }
        return DefSubclassProc(h, m, w, l);
    }

    void populateCatalog() {
        SendMessageW(catalogList, WM_SETREDRAW, FALSE, 0);
        SendMessageW(catalogList, LB_RESETCONTENT, 0, 0);
        filtered.clear();
        int catIdx = int(SendMessageW(catCombo, CB_GETCURSEL, 0, 0));
        std::string selectedCat = (catIdx > 0 && size_t(catIdx) < categories.size()) ? categories[size_t(catIdx)] : "";
        wchar_t qbuf[128] = {};
        GetWindowTextW(searchEdit, qbuf, 128);
        std::wstring query = qbuf;
        std::transform(query.begin(), query.end(), query.begin(), ::towlower);

        for (size_t i = 0; i < catalog.size(); ++i) {
            const auto& item = catalog[i];
            if (!selectedCat.empty() && item.category != selectedCat) continue;
            std::wstring label = studio_i18n::tr(W(item.label));
            std::wstring cat = studio_i18n::tr(W(item.category));
            if (!query.empty()) {
                std::wstring lowL = label, lowC = cat;
                std::transform(lowL.begin(), lowL.end(), lowL.begin(), ::towlower);
                std::transform(lowC.begin(), lowC.end(), lowC.begin(), ::towlower);
                if (lowL.find(query) == std::wstring::npos && lowC.find(query) == std::wstring::npos) continue;
            }
            filtered.push_back(i);
            SendMessageW(catalogList, LB_ADDSTRING, 0, LPARAM(label.c_str()));
        }
        if (!filtered.empty()) SendMessageW(catalogList, LB_SETCURSEL, 0, 0);
        SendMessageW(catalogList, WM_SETREDRAW, TRUE, 0);
        InvalidateRect(catalogList, nullptr, FALSE);
        InvalidateRect(hwnd, nullptr, FALSE);
    }

    void populateLists(int selSide = -1, int selFloat = -1) {
        SendMessageW(sidebarList, WM_SETREDRAW, FALSE, 0);
        SendMessageW(sidebarList, LB_RESETCONTENT, 0, 0);
        for (const auto& t : config->sidebar) {
            std::wstring row = studio_i18n::tr(W(t.label));
            SendMessageW(sidebarList, LB_ADDSTRING, 0, LPARAM(row.c_str()));
        }
        if (selSide >= 0 && selSide < int(config->sidebar.size()))
            SendMessageW(sidebarList, LB_SETCURSEL, WPARAM(selSide), 0);
        SendMessageW(sidebarList, WM_SETREDRAW, TRUE, 0);
        InvalidateRect(sidebarList, nullptr, FALSE);

        SendMessageW(floatingList, WM_SETREDRAW, FALSE, 0);
        SendMessageW(floatingList, LB_RESETCONTENT, 0, 0);
        for (const auto& f : config->floating) {
            std::wstring row = studio_i18n::tr(W(f.tool.label));
            SendMessageW(floatingList, LB_ADDSTRING, 0, LPARAM(row.c_str()));
        }
        if (selFloat >= 0 && selFloat < int(config->floating.size()))
            SendMessageW(floatingList, LB_SETCURSEL, WPARAM(selFloat), 0);
        SendMessageW(floatingList, WM_SETREDRAW, TRUE, 0);
        InvalidateRect(floatingList, nullptr, FALSE);
        InvalidateRect(hwnd, nullptr, FALSE);
    }

    void drawOwnerButton(const DRAWITEMSTRUCT* dis) const {
        const auto pal = LeftQuickToolbar::palette();
        const auto& skin = studio_ui::skinColors();
        int w = dis->rcItem.right - dis->rcItem.left;
        int h = dis->rcItem.bottom - dis->rcItem.top;
        if (w <= 0 || h <= 0) return;

        Bitmap buf(w, h, PixelFormat32bppARGB);
        {
            Graphics g(&buf);
            g.SetPageUnit(UnitPixel);
            g.ScaleTransform(scale, scale);
            g.SetSmoothingMode(SmoothingModeAntiAlias);
            g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);

            const float lw = w / scale, lh = h / scale;
            const bool primary = (dis->CtlID == IDOK);
            const bool accentTint = (dis->CtlID == 201 || dis->CtlID == 202);
            const bool danger = (dis->CtlID == 214 || dis->CtlID == 224);
            const bool pressed = (dis->itemState & ODS_SELECTED) != 0;
            const bool hot = (hotButton == int(dis->CtlID));

            Color parentBg = (dis->CtlID == IDOK) ? pal.gutter : pal.surface;
            g.Clear(parentBg);

            RectF r(0.5f, 0.5f, lw - 1.f, lh - 1.f);
            GraphicsPath path;
            studio_ui::roundPath(path, r, 7.f);

            Color bg, bd, fg;
            if (primary) {
                Color acc = skin.accent;
                bg = pressed ? studio_ui::mix(acc, Color(255, 0, 0, 0), 0.16f)
                             : hot ? studio_ui::mix(acc, Color(255, 255, 255, 255), 0.12f) : acc;
                bd = bg;
                fg = Color(255, 255, 255, 255);
            } else if (accentTint) {
                bg = pressed ? pal.pressedBg
                             : hot ? studio_ui::mix(pal.activeBg, pal.activeIcon, 0.14f) : pal.activeBg;
                bd = hot ? pal.activeIcon : pal.activeBorder;
                fg = pal.activeIcon;
            } else if (danger) {
                Color red(255, 210, 62, 62);
                bg = pressed ? studio_ui::mix(pal.surface, red, 0.16f)
                             : hot ? studio_ui::mix(pal.surface, red, 0.09f) : pal.surface;
                bd = hot ? red : pal.border;
                fg = hot ? red : pal.icon;
            } else {
                bg = pressed ? pal.pressedBg : hot ? pal.hoverBg : pal.surface;
                bd = hot ? pal.activeIcon : pal.border;
                fg = hot ? pal.activeIcon : pal.icon;
            }

            SolidBrush fb(bg);
            g.FillPath(&fb, &path);
            Pen bp(bd, 1.f);
            g.DrawPath(&bp, &path);

            wchar_t text[128] = {};
            GetWindowTextW(dis->hwndItem, text, 128);
            FontFamily fam(L"Microsoft YaHei UI");
            Font font(&fam, primary || accentTint ? 12.5f : 12.f, primary ? FontStyleBold : FontStyleRegular, UnitPixel);
            StringFormat fmt;
            fmt.SetAlignment(StringAlignmentCenter);
            fmt.SetLineAlignment(StringAlignmentCenter);
            fmt.SetFormatFlags(StringFormatFlagsNoWrap);
            SolidBrush tb(fg);
            g.DrawString(text, -1, &font, RectF(0, 0, lw, lh), &fmt, &tb);
        }
        Graphics dest(dis->hDC);
        dest.SetPageUnit(UnitPixel);
        dest.DrawImage(&buf, Rect(int(dis->rcItem.left), int(dis->rcItem.top), w, h), 0, 0, w, h, UnitPixel);
    }

    void drawListRow(const DRAWITEMSTRUCT* dis) const {
        if (dis->itemID == UINT(-1)) return;
        const auto pal = LeftQuickToolbar::palette();
        int w = dis->rcItem.right - dis->rcItem.left;
        int h = dis->rcItem.bottom - dis->rcItem.top;
        if (w <= 0 || h <= 0) return;

        const ToolItem* tool = nullptr;
        std::wstring badge;
        if (dis->CtlID == 103 && dis->itemID < filtered.size()) {
            tool = &catalog[filtered[dis->itemID]];
            badge = studio_i18n::tr(W(tool->category));
        } else if (dis->CtlID == 104 && dis->itemID < config->sidebar.size()) {
            tool = &config->sidebar[dis->itemID];
        } else if (dis->CtlID == 105 && dis->itemID < config->floating.size()) {
            const auto& f = config->floating[dis->itemID];
            tool = &f.tool;
            wchar_t sz[48];
            swprintf(sz, 48, L"%d×%d%ls", int(std::round(f.w)), int(std::round(f.h)), f.locked ? L" · 锁定" : L"");
            badge = sz;
        }
        if (!tool) return;

        Bitmap buf(w, h, PixelFormat32bppARGB);
        {
            Graphics g(&buf);
            g.SetPageUnit(UnitPixel);
            g.ScaleTransform(scale, scale);
            g.SetSmoothingMode(SmoothingModeAntiAlias);
            g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);

            const float lw = w / scale, lh = h / scale;
            const bool selected = (dis->itemState & ODS_SELECTED) != 0;
            g.Clear(pal.surface);

            if (selected) {
                RectF sel(3.f, 2.f, lw - 6.f, lh - 4.f);
                GraphicsPath sp;
                studio_ui::roundPath(sp, sel, 6.f);
                SolidBrush sb(pal.activeBg);
                g.FillPath(&sb, &sp);
                Pen pen(pal.activeBorder, 1.f);
                g.DrawPath(&pen, &sp);
            }

            // Icon chip
            const float chip = lh - 10.f;
            RectF chipR(9.f, 5.f, chip, chip);
            GraphicsPath cp;
            studio_ui::roundPath(cp, chipR, 5.f);
            SolidBrush cb(selected ? pal.surface : pal.hoverBg);
            g.FillPath(&cb, &cp);
            RectF glyphR(chipR.X + 3.5f, chipR.Y + 3.5f, chipR.Width - 7.f, chipR.Height - 7.f);
            drawToolGlyph(g, *tool, glyphR, selected ? pal.activeIcon : pal.icon);

            // Right pill badge (category or size)
            float rightLimit = lw - 10.f;
            if (!badge.empty()) {
                FontFamily fam(L"Microsoft YaHei UI");
                Font bfont(&fam, 10.5f, FontStyleRegular, UnitPixel);
                RectF measured;
                g.MeasureString(badge.c_str(), -1, &bfont, PointF(0, 0), &measured);
                float bw = std::min(104.f, measured.Width + 12.f);
                float bh = 18.f;
                RectF br(lw - bw - 10.f, (lh - bh) * 0.5f, bw, bh);
                GraphicsPath bp;
                studio_ui::roundPath(bp, br, 9.f);
                SolidBrush bbg(selected ? pal.surface : pal.gutter);
                g.FillPath(&bbg, &bp);
                StringFormat bfmt;
                bfmt.SetAlignment(StringAlignmentCenter);
                bfmt.SetLineAlignment(StringAlignmentCenter);
                bfmt.SetTrimming(StringTrimmingEllipsisCharacter);
                bfmt.SetFormatFlags(StringFormatFlagsNoWrap);
                SolidBrush bfg(selected ? pal.activeIcon : pal.mutedText);
                g.DrawString(badge.c_str(), -1, &bfont, br, &bfmt, &bfg);
                rightLimit = br.X - 6.f;
            }

            // Label
            FontFamily fam(L"Microsoft YaHei UI");
            Font lfont(&fam, 12.5f, selected ? FontStyleBold : FontStyleRegular, UnitPixel);
            StringFormat lfmt;
            lfmt.SetAlignment(StringAlignmentNear);
            lfmt.SetLineAlignment(StringAlignmentCenter);
            lfmt.SetTrimming(StringTrimmingEllipsisCharacter);
            lfmt.SetFormatFlags(StringFormatFlagsNoWrap);
            SolidBrush lfg(selected ? pal.activeIcon : pal.icon);
            std::wstring label = studio_i18n::tr(W(tool->label));
            g.DrawString(label.c_str(), -1, &lfont,
                         RectF(chipR.GetRight() + 9.f, 0.f, std::max(20.f, rightLimit - chipR.GetRight() - 9.f), lh),
                         &lfmt, &lfg);
        }
        Graphics dest(dis->hDC);
        dest.SetPageUnit(UnitPixel);
        dest.DrawImage(&buf, Rect(int(dis->rcItem.left), int(dis->rcItem.top), w, h), 0, 0, w, h, UnitPixel);
    }

    void invalidateBgCache() {
        bgCatCount = SIZE_MAX;
        if (hwnd && IsWindow(hwnd)) InvalidateRect(hwnd, nullptr, FALSE);
    }

    void paintDialog(HDC dc, int pw, int ph) {
        if (pw <= 0 || ph <= 0) return;
        const size_t cCat = filtered.size();
        const size_t cSide = config ? config->sidebar.size() : 0;
        const size_t cFloat = config ? config->floating.size() : 0;
        if (!bgDc || !bgBmp || bgW != pw || bgH != ph || bgCatCount != cCat || bgSideCount != cSide || bgFloatCount != cFloat) {
            if (bgBmp) { DeleteObject(bgBmp); bgBmp = nullptr; }
            if (!bgDc) bgDc = CreateCompatibleDC(dc);
            bgBmp = CreateCompatibleBitmap(dc, pw, ph);
            SelectObject(bgDc, bgBmp);
            bgW = pw; bgH = ph; bgCatCount = cCat; bgSideCount = cSide; bgFloatCount = cFloat;

            const auto pal = LeftQuickToolbar::palette();
            Graphics g(bgDc);
            g.SetPageUnit(UnitPixel);
            g.ScaleTransform(scale, scale);
            g.SetSmoothingMode(SmoothingModeAntiAlias);
            g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
            g.Clear(pal.gutter);

            FontFamily fam(L"Microsoft YaHei UI");
            Font titleF(&fam, 16.f, FontStyleBold, UnitPixel);
            Font subF(&fam, 11.5f, FontStyleRegular, UnitPixel);
            Font secF(&fam, 13.f, FontStyleBold, UnitPixel);
            Font labelF(&fam, 11.5f, FontStyleRegular, UnitPixel);
            SolidBrush textBr(pal.icon);
            SolidBrush mutedBr(pal.mutedText);

            g.DrawString(L"自定义工具栏与悬浮按钮", -1, &titleF, PointF(20.f, 14.f), &textBr);
            g.DrawString(L"将常用工具固定到左侧边栏，或在画布添加可自由拖动与调大小的悬浮按钮", -1, &subF, PointF(20.f, 38.f), &mutedBr);

            auto drawCard = [&](RectF r, const wchar_t* heading, size_t count) {
                GraphicsPath p;
                studio_ui::roundPath(p, r, 10.f);
                SolidBrush bg(pal.surface);
                g.FillPath(&bg, &p);
                Pen bd(pal.border, 1.f);
                g.DrawPath(&bd, &p);

                g.DrawString(heading, -1, &secF, PointF(r.X + 14.f, r.Y + 11.f), &textBr);
                wchar_t cnt[24];
                swprintf(cnt, 24, L"%zu 项", count);
                StringFormat rf;
                rf.SetAlignment(StringAlignmentFar);
                g.DrawString(cnt, -1, &labelF, RectF(r.X, r.Y + 12.f, r.Width - 14.f, 18.f), &rf, &mutedBr);
            };

            drawCard(RectF(18.f, 64.f, 362.f, 404.f), L"可选按钮库", cCat);
            g.DrawString(L"分类", -1, &labelF, PointF(32.f, 102.f), &mutedBr);
            g.DrawString(L"搜索", -1, &labelF, PointF(206.f, 102.f), &mutedBr);
            drawCard(RectF(394.f, 64.f, 328.f, 196.f), L"侧边栏自定义按钮", cSide);
            drawCard(RectF(394.f, 272.f, 328.f, 196.f), L"画布悬浮按钮", cFloat);
            g.DrawString(L"提示：按住悬浮按钮拖动可移动位置，拖动右下角或 Ctrl+滚轮可调整大小，右键可切换预设尺寸或删除。",
                         -1, &labelF, RectF(20.f, 482.f, 590.f, 24.f), nullptr, &mutedBr);
        }
        BitBlt(dc, 0, 0, pw, ph, bgDc, 0, 0, SRCCOPY);
    }

    static LRESULT CALLBACK dlgProc(HWND h, UINT m, WPARAM w, LPARAM l) {
        auto* st = reinterpret_cast<CustomizeDialogState*>(GetWindowLongPtrW(h, GWLP_USERDATA));
        if (m == WM_NCCREATE) {
            st = reinterpret_cast<CustomizeDialogState*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);
            SetWindowLongPtrW(h, GWLP_USERDATA, LONG_PTR(st));
            st->hwnd = h;
        }
        if (!st) return DefWindowProcW(h, m, w, l);

        if (m == WM_CREATE) {
            st->dpi = GetDpiForWindow(h);
            if (!st->dpi) st->dpi = 96;
            st->scale = float(st->dpi) / 96.f;
            const auto pal = LeftQuickToolbar::palette();
            st->surfaceBrush = CreateSolidBrush(RGB(pal.surface.GetR(), pal.surface.GetG(), pal.surface.GetB()));
            st->editBrush = CreateSolidBrush(RGB(pal.surface.GetR(), pal.surface.GetG(), pal.surface.GetB()));
            st->font = CreateFontW(-MulDiv(9, int(st->dpi), 72), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                   DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Microsoft YaHei UI");
            auto mk = [&](const wchar_t* cls, const wchar_t* txt, DWORD style, int x, int y, int cw, int ch, int id, DWORD ex = 0) {
                HWND c = CreateWindowExW(ex, cls, txt, WS_CHILD | WS_VISIBLE | style,
                                         st->px(x), st->px(y), st->px(cw), st->px(ch),
                                         h, HMENU(INT_PTR(id)), GetModuleHandleW(nullptr), nullptr);
                SendMessageW(c, WM_SETFONT, WPARAM(st->font), TRUE);
                if (wcscmp(cls, L"BUTTON") == 0 && (style & BS_OWNERDRAW))
                    SetWindowSubclass(c, btnHoverProc, 1, DWORD_PTR(st));
                return c;
            };

            st->catCombo = mk(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 64, 98, 132, 240, 101);
            st->searchEdit = mk(L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP | WS_BORDER, 238, 98, 128, 24, 102);

            st->catalogList = mk(L"LISTBOX", L"",
                                 LBS_NOTIFY | LBS_OWNERDRAWFIXED | LBS_HASSTRINGS | LBS_NOINTEGRALHEIGHT | WS_VSCROLL | WS_TABSTOP | WS_BORDER,
                                 32, 132, 334, 282, 103);
            SendMessageW(st->catalogList, LB_SETITEMHEIGHT, 0, st->px(34));

            mk(L"BUTTON", L"＋ 添加到侧边栏", WS_TABSTOP | BS_OWNERDRAW, 32, 424, 162, 32, 201);
            mk(L"BUTTON", L"↗ 添加为悬浮按钮", WS_TABSTOP | BS_OWNERDRAW, 204, 424, 162, 32, 202);

            st->sidebarList = mk(L"LISTBOX", L"",
                                 LBS_NOTIFY | LBS_OWNERDRAWFIXED | LBS_HASSTRINGS | LBS_NOINTEGRALHEIGHT | WS_VSCROLL | WS_TABSTOP | WS_BORDER,
                                 408, 100, 300, 112, 104);
            SendMessageW(st->sidebarList, LB_SETITEMHEIGHT, 0, st->px(32));
            mk(L"BUTTON", L"上移", WS_TABSTOP | BS_OWNERDRAW, 408, 220, 70, 28, 211);
            mk(L"BUTTON", L"下移", WS_TABSTOP | BS_OWNERDRAW, 484, 220, 70, 28, 212);
            mk(L"BUTTON", L"移除", WS_TABSTOP | BS_OWNERDRAW, 560, 220, 70, 28, 213);
            mk(L"BUTTON", L"清空", WS_TABSTOP | BS_OWNERDRAW, 636, 220, 72, 28, 214);

            st->floatingList = mk(L"LISTBOX", L"",
                                  LBS_NOTIFY | LBS_OWNERDRAWFIXED | LBS_HASSTRINGS | LBS_NOINTEGRALHEIGHT | WS_VSCROLL | WS_TABSTOP | WS_BORDER,
                                  408, 308, 300, 112, 105);
            SendMessageW(st->floatingList, LB_SETITEMHEIGHT, 0, st->px(32));
            mk(L"BUTTON", L"放大", WS_TABSTOP | BS_OWNERDRAW, 408, 428, 70, 28, 221);
            mk(L"BUTTON", L"缩小", WS_TABSTOP | BS_OWNERDRAW, 484, 428, 70, 28, 222);
            mk(L"BUTTON", L"居中", WS_TABSTOP | BS_OWNERDRAW, 560, 428, 70, 28, 223);
            mk(L"BUTTON", L"删除", WS_TABSTOP | BS_OWNERDRAW, 636, 428, 72, 28, 224);

            mk(L"BUTTON", L"完成", WS_TABSTOP | BS_OWNERDRAW, 626, 476, 96, 32, IDOK);

            for (const auto& c : st->categories) {
                std::wstring wc = studio_i18n::tr(W(c));
                SendMessageW(st->catCombo, CB_ADDSTRING, 0, LPARAM(wc.c_str()));
            }
            SendMessageW(st->catCombo, CB_SETCURSEL, 0, 0);
            st->populateCatalog();
            st->populateLists();
            return 0;
        }
        if (m == WM_ERASEBKGND) return 1;
        if (m == WM_PAINT) {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(h, &ps);
            RECT rc;
            GetClientRect(h, &rc);
            st->paintDialog(dc, rc.right, rc.bottom);
            EndPaint(h, &ps);
            return 0;
        }
        if (m == WM_CTLCOLORLISTBOX || m == WM_CTLCOLOREDIT) {
            const auto pal = LeftQuickToolbar::palette();
            HDC hdc = HDC(w);
            SetBkColor(hdc, RGB(pal.surface.GetR(), pal.surface.GetG(), pal.surface.GetB()));
            SetTextColor(hdc, RGB(pal.icon.GetR(), pal.icon.GetG(), pal.icon.GetB()));
            return LRESULT(st->surfaceBrush);
        }
        if (m == WM_DRAWITEM) {
            const auto* dis = reinterpret_cast<const DRAWITEMSTRUCT*>(l);
            if (dis->CtlType == ODT_BUTTON) { st->drawOwnerButton(dis); return TRUE; }
            if (dis->CtlType == ODT_LISTBOX) { st->drawListRow(dis); return TRUE; }
        }
        if (m == WM_COMMAND) {
            int id = LOWORD(w);
            int code = HIWORD(w);
            if ((id == 101 && code == CBN_SELCHANGE) || (id == 102 && code == EN_CHANGE)) {
                st->populateCatalog();
                return 0;
            }
            if (id == 201 || (id == 103 && code == LBN_DBLCLK)) {
                int sel = int(SendMessageW(st->catalogList, LB_GETCURSEL, 0, 0));
                if (sel >= 0 && size_t(sel) < st->filtered.size()) {
                    ToolItem item = st->catalog[st->filtered[size_t(sel)]];
                    item.id = "left.custom." + std::to_string(st->config->sidebar.size());
                    st->config->sidebar.push_back(std::move(item));
                    st->populateLists(int(st->config->sidebar.size()) - 1, -1);
                    if (st->onApply) st->onApply();
                }
                return 0;
            }
            if (id == 202) {
                int sel = int(SendMessageW(st->catalogList, LB_GETCURSEL, 0, 0));
                if (sel >= 0 && size_t(sel) < st->filtered.size()) {
                    FloatingSpec sp;
                    sp.tool = st->catalog[st->filtered[size_t(sel)]];
                    sp.tool.id = "float.custom." + std::to_string(st->config->floating.size());
                    int n = int(st->config->floating.size());
                    sp.x = 28.f + float((n % 5) * 60);
                    sp.y = 28.f + float((n / 5) * 60);
                    sp.w = sp.tool.icon.empty() && sp.tool.arrowPresetId == 0 ? 96.f : 48.f;
                    sp.h = sp.tool.icon.empty() && sp.tool.arrowPresetId == 0 ? 38.f : 48.f;
                    st->config->floating.push_back(std::move(sp));
                    st->populateLists(-1, int(st->config->floating.size()) - 1);
                    if (st->onApply) st->onApply();
                }
                return 0;
            }
            if (id == 211 || id == 212 || id == 213 || id == 214) {
                int sel = int(SendMessageW(st->sidebarList, LB_GETCURSEL, 0, 0));
                auto& vec = st->config->sidebar;
                if (id == 211 && sel > 0 && sel < int(vec.size())) {
                    std::swap(vec[size_t(sel)], vec[size_t(sel - 1)]);
                    st->populateLists(sel - 1, -1);
                    if (st->onApply) st->onApply();
                } else if (id == 212 && sel >= 0 && sel + 1 < int(vec.size())) {
                    std::swap(vec[size_t(sel)], vec[size_t(sel + 1)]);
                    st->populateLists(sel + 1, -1);
                    if (st->onApply) st->onApply();
                } else if (id == 213 && sel >= 0 && sel < int(vec.size())) {
                    vec.erase(vec.begin() + sel);
                    st->populateLists(std::min(sel, int(vec.size()) - 1), -1);
                    if (st->onApply) st->onApply();
                } else if (id == 214 && !vec.empty()) {
                    vec.clear();
                    st->populateLists(-1, -1);
                    if (st->onApply) st->onApply();
                }
                return 0;
            }
            if (id == 221 || id == 222 || id == 223 || id == 224) {
                int sel = int(SendMessageW(st->floatingList, LB_GETCURSEL, 0, 0));
                auto& vec = st->config->floating;
                if (sel >= 0 && sel < int(vec.size())) {
                    if (id == 221) { vec[size_t(sel)].w = std::min(144.f, vec[size_t(sel)].w + 8.f); vec[size_t(sel)].h = std::min(88.f, vec[size_t(sel)].h + 8.f); st->populateLists(-1, sel); if (st->onApply) st->onApply(); }
                    else if (id == 222) { vec[size_t(sel)].w = std::max(32.f, vec[size_t(sel)].w - 8.f); vec[size_t(sel)].h = std::max(32.f, vec[size_t(sel)].h - 8.f); st->populateLists(-1, sel); if (st->onApply) st->onApply(); }
                    else if (id == 223) { vec[size_t(sel)].x = 60.f; vec[size_t(sel)].y = 60.f; st->populateLists(-1, sel); if (st->onApply) st->onApply(); }
                    else if (id == 224) { vec.erase(vec.begin() + sel); st->populateLists(-1, std::min(sel, int(vec.size()) - 1)); if (st->onApply) st->onApply(); }
                }
                return 0;
            }
            if (id == IDOK || id == IDCANCEL) {
                DestroyWindow(h);
                return 0;
            }
        }
        if (m == WM_CLOSE) {
            DestroyWindow(h);
            return 0;
        }
        if (m == WM_DESTROY) {
            if (st->bgBmp) { DeleteObject(st->bgBmp); st->bgBmp = nullptr; }
            if (st->bgDc) { DeleteDC(st->bgDc); st->bgDc = nullptr; }
            if (st->font) { DeleteObject(st->font); st->font = nullptr; }
            if (st->surfaceBrush) { DeleteObject(st->surfaceBrush); st->surfaceBrush = nullptr; }
            if (st->editBrush) { DeleteObject(st->editBrush); st->editBrush = nullptr; }
            if (st->owner && IsWindow(st->owner)) {
                EnableWindow(st->owner, TRUE);
                SetForegroundWindow(st->owner);
            }
            st->hwnd = nullptr;
            return 0;
        }
        return DefWindowProcW(h, m, w, l);
    }
};

inline void showCustomizeDialog(HWND owner, const std::vector<ToolItem>& catalog, Config& config, std::function<void()> onApply) {
    static bool registered = false;
    if (!registered) {
        WNDCLASSW wc = {};
        wc.lpfnWndProc = CustomizeDialogState::dlgProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
        wc.hbrBackground = nullptr;
        wc.lpszClassName = L"MoleculeStudioCustomizeToolbarDialog";
        RegisterClassW(&wc);
        registered = true;
    }

    CustomizeDialogState st;
    st.owner = GetAncestor(owner, GA_ROOT);
    if (!st.owner) st.owner = owner;
    st.catalog = catalog;
    st.categories.push_back("全部");
    for (const auto& item : catalog) {
        if (!item.category.empty() && std::find(st.categories.begin(), st.categories.end(), item.category) == st.categories.end())
            st.categories.push_back(item.category);
    }
    st.config = &config;
    st.onApply = std::move(onApply);

    UINT dpi = GetDpiForWindow(st.owner);
    if (!dpi) dpi = 96;
    RECT rc = {0, 0, MulDiv(740, int(dpi), 96), MulDiv(520, int(dpi), 96)};
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_VISIBLE | WS_CLIPCHILDREN;
    AdjustWindowRectEx(&rc, style, FALSE, WS_EX_DLGMODALFRAME);
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    RECT pr = {};
    GetWindowRect(st.owner, &pr);
    int x = pr.left + ((pr.right - pr.left) - w) / 2;
    int y = pr.top + ((pr.bottom - pr.top) - h) / 2;

    HWND dlg = CreateWindowExW(
        WS_EX_DLGMODALFRAME, L"MoleculeStudioCustomizeToolbarDialog", L"自定义工具栏与悬浮按钮",
        style, x, y, w, h, st.owner, nullptr, GetModuleHandleW(nullptr), &st);
    if (!dlg) return;

    EnableWindow(st.owner, FALSE);
    MSG msg;
    while (st.hwnd && IsWindow(st.hwnd) && GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE) {
            DestroyWindow(st.hwnd);
            continue;
        }
        if (!IsDialogMessageW(st.hwnd, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
}

} // namespace studio_custom_toolbar
