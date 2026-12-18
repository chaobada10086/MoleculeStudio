#pragma once
#include <windows.h>
#include <windowsx.h>
#include <gdiplus.h>
#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace contextmenu {

struct ShowContext {
    std::wstring footerFormula;
    std::wstring footerMass;
    std::map<UINT, std::wstring> shortcuts;
    const RECT* workAreaOverride = nullptr;
};

enum class IconKind {
    None,
    Copy,
    Cut,
    Paste,
    Delete,
    Export,
    Image,
    Identifier,
    Clean,
    Clean3D,
    TextTidy,
    Expand,
    Collapse,
    Branch,
    Formula,
    Nmr,
    Name,
    Stereo,
    Reaction,
    Analysis,
    Projection,
    Arc,
    Table,
    Tlc,
    Electron,
    Valence
};

struct QuickAction {
    UINT id = 0;
    std::wstring caption;
    std::wstring shortcut;
    IconKind icon = IconKind::None;
    bool enabled = true;
    bool destructive = false;
    Gdiplus::RectF rect;
};

struct MenuEntry {
    bool isSeparator = false;
    bool isSubmenu = false;
    UINT id = 0;
    std::wstring caption;
    std::wstring shortcut;
    IconKind icon = IconKind::None;
    bool enabled = true;
    bool checked = false;
    bool destructive = false;
    UINT splitLeftId = 0;
    UINT splitRightId = 0;
    std::wstring splitLeftLabel;
    std::wstring splitRightLabel;
    std::vector<MenuEntry> children;
    Gdiplus::RectF rect; // in scrollable content coordinates (or panel coordinates for child)
};

struct MenuModel {
    Scope scope = Selection;
    std::vector<QuickAction> quick;
    std::vector<MenuEntry> items;
    std::wstring footerFormula;
    std::wstring footerMass;

    bool hasQuick() const { return !quick.empty(); }
    bool hasFooter() const { return !footerFormula.empty(); }
    bool empty() const {
        if (!quick.empty()) return false;
        for (const auto& item : items) {
            if (!item.isSeparator) return false;
        }
        return true;
    }
};

inline bool isDestructiveCommand(Scope scope, UINT id) {
    if (scope == Selection && id == 3) return true;
    if (scope == Electron && (id == 1 || id == 2 || id == 3)) return true;
    if ((scope == Table || scope == TableEditor) && (id == 3 || id == 6)) return true;
    if ((scope == Tlc || scope == TlcEditor) && id == 4) return true;
    return false;
}

inline IconKind iconForCommand(Scope scope, UINT id) {
    if (scope == Selection) {
        switch (id) {
            case 1: return IconKind::Copy;
            case 2: return IconKind::Cut;
            case selectionPaste: return IconKind::Paste;
            case 3: return IconKind::Delete;
            case 4: return IconKind::Clean;
            case 181: return IconKind::Clean3D;
            case 7:
            case 12: return IconKind::TextTidy;
            case 8: return IconKind::Image;
            case 9:
            case 183: return IconKind::Expand;
            case 10:
            case 182: return IconKind::Collapse;
            case 13: return IconKind::Branch;
            case 11: return IconKind::Formula;
            case 5: return IconKind::Nmr;
            case 6:
            case 187:
            case 184: return IconKind::Name;
            case 14:
            case 186: return IconKind::Stereo;
            case 185:
            case structureToCas:
            case 202:
            case 203: return IconKind::Identifier;
            case 201: return IconKind::Export;
            case 80:
            case 205:
            case 207: return IconKind::Reaction;
            default:
                if (id >= 70 && id <= 79) return IconKind::Projection;
                if (id >= 40 && id <= 53) return IconKind::Arc;
                if (id >= 8201 && id <= 8206) return IconKind::Analysis;
                return IconKind::None;
        }
    }
    if (scope == Blank) {
        if (id == 1) return IconKind::Paste;
        if (id == 204) return IconKind::Identifier;
        if (id == 206) return IconKind::Reaction;
    }
    if (scope == Electron) return IconKind::Electron;
    if (scope == Valence) return IconKind::Valence;
    if (scope == Table || scope == TableEditor) {
        if (id == 8) return IconKind::Copy;
        if (id == 9) return IconKind::Paste;
        if (id == 3 || id == 6) return IconKind::Delete;
        return IconKind::Table;
    }
    if (scope == Tlc || scope == TlcEditor) {
        if (id == 4) return IconKind::Delete;
        if (id >= 1 && id <= 3) return IconKind::Copy;
        return IconKind::Tlc;
    }
    return IconKind::None;
}

inline IconKind iconForSubmenu(Scope scope, const std::vector<MenuEntry>& children) {
    for (const auto& child : children) {
        if (child.isSeparator) continue;
        if (scope == Selection) {
            if (child.id == 8 || child.id == 185 || child.id == structureToCas ||
                child.id == 201 || child.id == 202 || child.id == 203)
                return IconKind::Export;
            if (child.id >= 8201 && child.id <= 8206) return IconKind::Analysis;
            if (child.id == 80 || child.id == 205 || child.id == 207) return IconKind::Reaction;
            if (child.id >= 70 && child.id <= 74) return IconKind::Projection;
            if (child.id >= 40 && child.id <= 53) return IconKind::Arc;
        }
        if (child.icon != IconKind::None) return child.icon;
    }
    return IconKind::None;
}

inline void splitMenuLabel(const std::wstring& raw, std::wstring& caption, std::wstring& shortcut) {
    auto tab = raw.find(L'\t');
    if (tab == std::wstring::npos) {
        caption = raw;
        shortcut.clear();
    } else {
        caption = raw.substr(0, tab);
        shortcut = raw.substr(tab + 1);
    }
}

inline std::vector<MenuEntry> parseMenuList(Scope scope, HMENU menu, const ShowContext* ctx,
                                            bool extractQuick, std::map<UINT, QuickAction>& quickOut) {
    std::vector<MenuEntry> raw;
    const int count = GetMenuItemCount(menu);
    for (int i = 0; i < count; ++i) {
        const UINT state = GetMenuState(menu, i, MF_BYPOSITION);
        if (state & MF_SEPARATOR) {
            MenuEntry sep;
            sep.isSeparator = true;
            raw.push_back(std::move(sep));
            continue;
        }
        wchar_t buf[512] = {};
        GetMenuStringW(menu, i, buf, 512, MF_BYPOSITION);
        std::wstring caption, shortcut;
        splitMenuLabel(buf, caption, shortcut);

        if (HMENU sub = GetSubMenu(menu, i)) {
            std::map<UINT, QuickAction> unused;
            auto children = parseMenuList(scope, sub, ctx, false, unused);
            bool hasCommand = false;
            for (const auto& c : children) {
                if (!c.isSeparator) { hasCommand = true; break; }
            }
            if (!hasCommand) continue;
            MenuEntry entry;
            entry.isSubmenu = true;
            entry.caption = std::move(caption);
            entry.enabled = !(state & (MF_GRAYED | MF_DISABLED));
            entry.icon = iconForSubmenu(scope, children);
            entry.children = std::move(children);
            raw.push_back(std::move(entry));
            continue;
        }

        const UINT id = GetMenuItemID(menu, i);
        if (ctx) {
            auto sc = ctx->shortcuts.find(id);
            if (sc != ctx->shortcuts.end()) shortcut = sc->second;
        }
        const bool enabled = !(state & (MF_GRAYED | MF_DISABLED));
        const bool checked = (state & MF_CHECKED) != 0;
        const bool destructive = isDestructiveCommand(scope, id);

        if (extractQuick && scope == Selection &&
            (id == 1 || id == 2 || id == selectionPaste || id == 3)) {
            QuickAction qa;
            qa.id = id;
            qa.caption = caption;
            qa.shortcut = shortcut;
            qa.icon = iconForCommand(scope, id);
            qa.enabled = enabled;
            qa.destructive = destructive;
            quickOut[id] = std::move(qa);
            continue;
        }

        MenuEntry entry;
        entry.id = id;
        entry.caption = std::move(caption);
        entry.shortcut = std::move(shortcut);
        entry.icon = iconForCommand(scope, id);
        entry.enabled = enabled;
        entry.checked = checked;
        entry.destructive = destructive;
        if (scope == Selection && id == 6 &&
            (studio_i18n::current() == 0 || studio_i18n::current() == 1)) {
            entry.splitLeftId = 6;
            entry.splitLeftLabel = L"英文";
            entry.splitRightId = structureToNameZh;
            entry.splitRightLabel = L"中文";
            entry.shortcut.clear();
        }
        raw.push_back(std::move(entry));
    }

    // Trim leading, trailing, and consecutive separators.
    std::vector<MenuEntry> clean;
    bool needSep = false;
    for (auto& e : raw) {
        if (e.isSeparator) {
            if (!clean.empty()) needSep = true;
            continue;
        }
        if (needSep) {
            MenuEntry sep;
            sep.isSeparator = true;
            clean.push_back(std::move(sep));
            needSep = false;
        }
        clean.push_back(std::move(e));
    }
    return clean;
}

inline MenuModel buildModel(Scope scope, HMENU grouped, const ShowContext* ctx) {
    MenuModel model;
    model.scope = scope;
    std::map<UINT, QuickAction> quickMap;
    model.items = parseMenuList(scope, grouped, ctx, scope == Selection, quickMap);
    if (scope == Selection) {
        const UINT order[] = {1u, 2u, selectionPaste, 3u};
        for (UINT id : order) {
            auto it = quickMap.find(id);
            if (it != quickMap.end()) model.quick.push_back(std::move(it->second));
        }
    }
    if (ctx && !ctx->footerFormula.empty()) {
        model.footerFormula = ctx->footerFormula;
        model.footerMass = ctx->footerMass;
    }
    return model;
}

inline void paintMenuGlyph(Gdiplus::Graphics& g, IconKind kind, Gdiplus::RectF r, Gdiplus::Color c) {
    using namespace Gdiplus;
    if (kind == IconKind::None) return;
    auto st = g.Save();
    g.TranslateTransform(r.X, r.Y);
    g.ScaleTransform(r.Width / 16.f, r.Height / 16.f);
    Pen pen(c, 1.35f);
    pen.SetLineJoin(LineJoinRound);
    pen.SetLineCap(LineCapRound, LineCapRound, DashCapRound);
    SolidBrush brush(c);
    auto L = [&](float x1, float y1, float x2, float y2) { g.DrawLine(&pen, x1, y1, x2, y2); };
    auto box = [&](float x, float y, float w, float h, float rad) {
        GraphicsPath p;
        studio_ui::roundPath(p, RectF(x, y, w, h), rad);
        g.DrawPath(&pen, &p);
    };

    switch (kind) {
        case IconKind::Copy:
            box(5.5f, 5.f, 8.f, 9.f, 1.5f);
            L(3.5f, 11.f, 3.5f, 3.5f);
            L(3.5f, 3.5f, 10.5f, 3.5f);
            break;
        case IconKind::Cut:
            g.DrawEllipse(&pen, 2.2f, 10.f, 4.2f, 4.2f);
            g.DrawEllipse(&pen, 9.6f, 10.f, 4.2f, 4.2f);
            L(5.5f, 10.5f, 12.2f, 2.5f);
            L(10.5f, 10.5f, 3.8f, 2.5f);
            break;
        case IconKind::Paste:
            box(3.f, 3.2f, 10.f, 11.f, 1.5f);
            box(5.5f, 1.8f, 5.f, 2.8f, 1.f);
            L(5.5f, 7.8f, 10.5f, 7.8f);
            L(5.5f, 10.8f, 9.5f, 10.8f);
            break;
        case IconKind::Delete:
            L(2.5f, 4.2f, 13.5f, 4.2f);
            L(6.f, 2.2f, 10.f, 2.2f);
            L(4.f, 4.2f, 4.8f, 13.5f);
            L(4.8f, 13.5f, 11.2f, 13.5f);
            L(11.2f, 13.5f, 12.f, 4.2f);
            L(6.8f, 6.8f, 6.8f, 11.2f);
            L(9.2f, 6.8f, 9.2f, 11.2f);
            break;
        case IconKind::Export:
            L(8.f, 2.5f, 13.5f, 2.5f);
            L(13.5f, 2.5f, 13.5f, 8.f);
            L(7.f, 9.f, 13.2f, 2.8f);
            L(6.5f, 3.5f, 3.f, 3.5f);
            L(3.f, 3.5f, 3.f, 13.f);
            L(3.f, 13.f, 12.5f, 13.f);
            L(12.5f, 13.f, 12.5f, 9.5f);
            break;
        case IconKind::Image:
            box(2.2f, 2.8f, 11.6f, 10.4f, 1.5f);
            g.FillEllipse(&brush, 4.6f, 5.f, 2.f, 2.f);
            L(3.f, 11.5f, 6.8f, 8.f);
            L(6.8f, 8.f, 9.2f, 10.f);
            L(9.2f, 10.f, 11.2f, 7.5f);
            L(11.2f, 7.5f, 13.2f, 11.5f);
            break;
        case IconKind::Identifier:
            L(5.5f, 4.2f, 2.2f, 8.f);
            L(2.2f, 8.f, 5.5f, 11.8f);
            L(10.5f, 4.2f, 13.8f, 8.f);
            L(13.8f, 8.f, 10.5f, 11.8f);
            L(8.8f, 3.5f, 7.2f, 12.5f);
            break;
        case IconKind::Clean: {
            PointF star[] = {{8, 2}, {9.4f, 6.6f}, {14, 8}, {9.4f, 9.4f}, {8, 14}, {6.6f, 9.4f}, {2, 8}, {6.6f, 6.6f}};
            g.DrawPolygon(&pen, star, 8);
            break;
        }
        case IconKind::Clean3D: {
            PointF hex[] = {{8, 2.2f}, {13, 5}, {13, 11}, {8, 13.8f}, {3, 11}, {3, 5}};
            g.DrawPolygon(&pen, hex, 6);
            L(8, 2.2f, 8, 8);
            L(8, 8, 13, 11);
            L(8, 8, 3, 11);
            break;
        }
        case IconKind::TextTidy:
            L(3.f, 3.5f, 13.f, 3.5f);
            L(8.f, 3.5f, 8.f, 13.f);
            L(5.5f, 13.f, 10.5f, 13.f);
            break;
        case IconKind::Expand:
            L(3.f, 8.f, 13.f, 8.f);
            L(3.f, 8.f, 5.8f, 5.2f);
            L(3.f, 8.f, 5.8f, 10.8f);
            L(13.f, 8.f, 10.2f, 5.2f);
            L(13.f, 8.f, 10.2f, 10.8f);
            break;
        case IconKind::Collapse:
            L(2.2f, 8.f, 6.5f, 8.f);
            L(6.5f, 8.f, 4.2f, 5.7f);
            L(6.5f, 8.f, 4.2f, 10.3f);
            L(13.8f, 8.f, 9.5f, 8.f);
            L(9.5f, 8.f, 11.8f, 5.7f);
            L(9.5f, 8.f, 11.8f, 10.3f);
            break;
        case IconKind::Branch:
            L(3.f, 8.f, 13.f, 8.f);
            L(10.f, 5.f, 13.f, 8.f);
            L(10.f, 11.f, 13.f, 8.f);
            L(6.f, 5.f, 3.f, 8.f);
            L(6.f, 11.f, 3.f, 8.f);
            break;
        case IconKind::Formula: {
            PointF hex[] = {{8, 2.2f}, {13, 5.1f}, {13, 10.9f}, {8, 13.8f}, {3, 10.9f}, {3, 5.1f}};
            g.DrawPolygon(&pen, hex, 6);
            g.DrawEllipse(&pen, 5.7f, 5.7f, 4.6f, 4.6f);
            break;
        }
        case IconKind::Nmr:
            L(2.f, 12.5f, 14.f, 12.5f);
            L(4.5f, 12.5f, 4.5f, 6.5f);
            L(7.5f, 12.5f, 7.5f, 3.2f);
            L(10.5f, 12.5f, 10.5f, 8.2f);
            L(12.5f, 12.5f, 12.5f, 5.5f);
            break;
        case IconKind::Name:
            box(2.5f, 3.5f, 11.f, 9.f, 1.5f);
            L(5.f, 6.5f, 11.f, 6.5f);
            L(5.f, 9.5f, 9.2f, 9.5f);
            break;
        case IconKind::Stereo:
            L(3.f, 12.5f, 8.f, 3.5f);
            L(8.f, 3.5f, 13.f, 12.5f);
            L(5.2f, 9.2f, 10.8f, 9.2f);
            break;
        case IconKind::Reaction:
            L(2.2f, 8.f, 13.5f, 8.f);
            L(10.f, 4.8f, 13.5f, 8.f);
            L(10.f, 11.2f, 13.5f, 8.f);
            break;
        case IconKind::Analysis:
            g.DrawEllipse(&pen, 2.5f, 2.5f, 8.2f, 8.2f);
            L(9.5f, 9.5f, 13.5f, 13.5f);
            break;
        case IconKind::Projection:
            L(8.f, 2.2f, 8.f, 13.8f);
            L(3.f, 6.f, 13.f, 6.f);
            L(3.f, 10.5f, 13.f, 10.5f);
            break;
        case IconKind::Arc:
            g.DrawArc(&pen, 2.5f, 3.5f, 11.f, 11.f, 200.f, 140.f);
            g.FillEllipse(&brush, 7.f, 10.5f, 2.2f, 2.2f);
            break;
        case IconKind::Table:
            box(2.2f, 2.5f, 11.6f, 11.f, 1.5f);
            L(2.2f, 6.5f, 13.8f, 6.5f);
            L(2.2f, 10.f, 13.8f, 10.f);
            L(7.5f, 2.5f, 7.5f, 13.5f);
            break;
        case IconKind::Tlc:
            box(3.5f, 2.f, 9.f, 12.f, 1.2f);
            L(3.5f, 11.5f, 12.5f, 11.5f);
            g.FillEllipse(&brush, 5.5f, 6.f, 2.2f, 2.2f);
            g.FillEllipse(&brush, 8.6f, 4.2f, 2.2f, 2.2f);
            break;
        case IconKind::Electron:
            g.FillEllipse(&brush, 4.f, 6.5f, 3.f, 3.f);
            g.FillEllipse(&brush, 9.f, 6.5f, 3.f, 3.f);
            break;
        case IconKind::Valence:
            g.DrawEllipse(&pen, 2.2f, 2.2f, 11.6f, 11.6f);
            L(5.2f, 8.2f, 7.2f, 10.2f);
            L(7.2f, 10.2f, 11.f, 5.8f);
            break;
        case IconKind::None:
            break;
    }
    g.Restore(st);
}

struct ContextMenuPopup;
inline std::function<void(ContextMenuPopup&)>& popupTestDriver() {
    static std::function<void(ContextMenuPopup&)> driver;
    return driver;
}

struct ContextMenuPopup {
    static constexpr float kShadowPad = 10.f;
    static constexpr float kCornerRadius = 10.f;
    static constexpr float kPadX = 6.f;
    static constexpr float kPadY = 6.f;
    static constexpr float kQuickH = 46.f;
    static constexpr float kQuickGap = 4.f;
    static constexpr float kRowH = 30.f;
    static constexpr float kSepH = 9.f;
    static constexpr float kFooterH = 28.f;
    static constexpr UINT_PTR kSubOpenTimer = 101;
    static constexpr UINT_PTR kSubCloseTimer = 102;

    struct Panel {
        HWND hwnd = nullptr;
        POINT screenPos = {0, 0};
        float cardW = 220.f;
        float cardH = 100.f;
        float fixedTop = 0.f;
        float fixedBottom = 0.f;
        float rowsViewportH = 0.f;
        float rowsContentH = 0.f;
        float scrollOffset = 0.f;
        bool scrollable = false;
        int hoverQuick = -1;
        int hoverRow = -1;
        int hoverSplit = 0; // 0 = none, 1 = left split btn, 2 = right split btn
        int focusQuick = -1;
        int focusRow = -1;
        std::vector<MenuEntry>* entries = nullptr;
        std::vector<QuickAction>* quick = nullptr;
        std::wstring footerFormula;
        std::wstring footerMass;

        float maxScroll() const { return std::max(0.f, rowsContentH - rowsViewportH); }
        Gdiplus::RectF cardRect() const { return Gdiplus::RectF(kShadowPad, kShadowPad, cardW, cardH); }
        RECT cardScreenRect(float scale) const {
            const int pad = int(std::round(kShadowPad * scale));
            return RECT{
                screenPos.x + pad,
                screenPos.y + pad,
                screenPos.x + pad + int(std::round(cardW * scale)),
                screenPos.y + pad + int(std::round(cardH * scale))
            };
        }
    };

    MenuModel model;
    HWND owner = nullptr;
    float scale = 1.f;
    RECT workArea = {0, 0, 1920, 1080};
    Panel root;
    Panel sub;
    int openSubRow = -1;
    int pendingSubRow = -1;
    bool subFocused = false;
    bool finished = false;
    int chosenId = 0;

    static void registerClasses() {
        static bool done = false;
        if (done) return;
        WNDCLASSW wc = {};
        wc.lpfnWndProc = wndProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
        wc.lpszClassName = L"MoleculeStudioContextMenu";
        RegisterClassW(&wc);
        done = true;
    }

    static float measureTextW(const std::wstring& text, float size, bool bold = false) {
        if (text.empty()) return 0.f;
        Gdiplus::Bitmap tmp(1, 1, PixelFormat32bppARGB);
        Gdiplus::Graphics g(&tmp);
        Gdiplus::Font* f = studio_ui::cachedFont(size, bold);
        Gdiplus::StringFormat fmt;
        fmt.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
        Gdiplus::RectF bounds;
        g.MeasureString(text.c_str(), int(text.size()), f, Gdiplus::PointF(0, 0), &fmt, &bounds);
        return bounds.Width;
    }

    void layoutPanel(Panel& p) {
        const bool hasQuick = p.quick && !p.quick->empty();
        const bool hasFooter = !p.footerFormula.empty();
        float maxW = hasQuick ? 248.f : 176.f;

        if (hasQuick) {
            float qNeed = 0.f;
            for (const auto& q : *p.quick) {
                qNeed = std::max(qNeed, measureTextW(q.caption, 10.5f) + 14.f);
            }
            maxW = std::max(maxW, qNeed * float(p.quick->size()) + kPadX * 2.f + kQuickGap * float(std::max<size_t>(1, p.quick->size()) - 1));
        }
        if (p.entries) {
            for (const auto& e : *p.entries) {
                if (e.isSeparator) continue;
                float cw = measureTextW(e.caption, 13.f);
                float sw = (e.splitRightId != 0) ? 104.f : (e.shortcut.empty() ? 0.f : (measureTextW(e.shortcut, 11.5f) + 22.f));
                float rightExtra = e.isSubmenu ? 24.f : 14.f;
                maxW = std::max(maxW, 36.f + cw + sw + rightExtra + kPadX);
            }
        }
        if (hasFooter) {
            float fw = measureTextW(p.footerFormula, 11.5f, true) + measureTextW(p.footerMass, 11.f) + 34.f;
            maxW = std::max(maxW, fw);
        }
        const float maxCardW = std::max(1.f, std::floor(float(workArea.right - workArea.left) / scale - 16.f));
        p.cardW = std::min(maxCardW, std::ceil(std::min(360.f, maxW)));

        float y = kPadY;
        if (hasQuick) {
            const size_t n = p.quick->size();
            const float innerW = p.cardW - kPadX * 2.f;
            const float btnW = (innerW - kQuickGap * float(n - 1)) / float(n);
            for (size_t i = 0; i < n; ++i) {
                (*p.quick)[i].rect = Gdiplus::RectF(
                    kShadowPad + kPadX + float(i) * (btnW + kQuickGap),
                    kShadowPad + y,
                    btnW,
                    kQuickH);
            }
            y += kQuickH;
            if (p.entries && !p.entries->empty()) {
                y += kSepH;
            }
        }
        p.fixedTop = y;

        float ry = 0.f;
        if (p.entries) {
            for (auto& e : *p.entries) {
                if (e.isSeparator) {
                    e.rect = Gdiplus::RectF(kShadowPad + kPadX, ry, p.cardW - kPadX * 2.f, kSepH);
                    ry += kSepH;
                } else {
                    e.rect = Gdiplus::RectF(kShadowPad + kPadX, ry, p.cardW - kPadX * 2.f, kRowH);
                    ry += kRowH;
                }
            }
        }
        p.rowsContentH = ry;
        p.fixedBottom = hasFooter ? (kFooterH + 1.f) : kPadY;

        const float desiredH = p.fixedTop + p.rowsContentH + p.fixedBottom;
        const float maxCardH = std::max(1.f, std::floor(float(workArea.bottom - workArea.top) / scale - 16.f));
        if (desiredH > maxCardH && p.rowsContentH > 0.f) {
            p.cardH = std::floor(maxCardH);
            p.rowsViewportH = std::max(0.f, p.cardH - p.fixedTop - p.fixedBottom);
            p.scrollable = true;
            p.scrollOffset = std::max(0.f, std::min(p.scrollOffset, p.maxScroll()));
        } else {
            p.cardH = std::ceil(desiredH);
            p.rowsViewportH = p.rowsContentH;
            p.scrollable = false;
            p.scrollOffset = 0.f;
        }
    }

    static void splitButtonRects(const Gdiplus::RectF& r, float rightPad, Gdiplus::RectF& leftR, Gdiplus::RectF& rightR) {
        const float bw = 42.f;
        const float bh = 22.f;
        const float gap = 4.f;
        const float by = r.Y + (r.Height - bh) * 0.5f;
        rightR = Gdiplus::RectF(r.GetRight() - rightPad - bw, by, bw, bh);
        leftR = Gdiplus::RectF(rightR.X - gap - bw, by, bw, bh);
    }

    void paintPanelContent(Gdiplus::Graphics& g, const Panel& p) const {
        using namespace Gdiplus;
        const auto& skin = studio_ui::skinColors();
        const Color surface(255, 255, 255, 255);
        const Color borderColor = skin.border;
        const Color dividerColor(255,
            BYTE((skin.border.GetR() * 2 + 255) / 3),
            BYTE((skin.border.GetG() * 2 + 255) / 3),
            BYTE((skin.border.GetB() * 2 + 255) / 3));
        const Color inkColor = studio_ui::ink();
        const Color mutedColor = studio_ui::muted();
        const Color disabledColor(255, 168, 178, 190);
        const Color dangerInk(255, 206, 46, 46);
        const Color dangerHover(255, 254, 241, 241);

        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);

        const RectF card = p.cardRect();
        // Soft multi-pass shadow
        for (int i = 4; i >= 1; --i) {
            float spread = float(i) * 1.8f;
            float dy = float(i) * 1.1f;
            BYTE alpha = BYTE(22 - i * 4);
            GraphicsPath sp;
            studio_ui::roundPath(sp, RectF(card.X - spread * 0.5f, card.Y + dy - spread * 0.35f,
                                           card.Width + spread, card.Height + spread),
                                 kCornerRadius + spread * 0.35f);
            SolidBrush sb(Color(alpha, 15, 23, 42));
            g.FillPath(&sb, &sp);
        }

        // Main card fill
        GraphicsPath cardPath;
        studio_ui::roundPath(cardPath, card, kCornerRadius);
        SolidBrush bgBrush(surface);
        g.FillPath(&bgBrush, &cardPath);

        // Quick-action strip
        if (p.quick && !p.quick->empty()) {
            for (size_t i = 0; i < p.quick->size(); ++i) {
                const auto& q = (*p.quick)[i];
                const bool hot = q.enabled && (p.hoverQuick == int(i) || p.focusQuick == int(i));
                Color tileFill = skin.soft;
                Color glyphColor = q.enabled ? (q.destructive ? Color(255, 185, 52, 52) : inkColor) : disabledColor;
                Color textColor = q.enabled ? (q.destructive ? Color(255, 185, 52, 52) : inkColor) : disabledColor;
                if (hot) {
                    tileFill = q.destructive ? dangerHover : skin.hover;
                    if (q.destructive) { glyphColor = dangerInk; textColor = dangerInk; }
                    else { glyphColor = skin.strong; textColor = skin.strong; }
                }
                GraphicsPath tp;
                studio_ui::roundPath(tp, q.rect, 6.f);
                SolidBrush tb(tileFill);
                g.FillPath(&tb, &tp);
                if (hot) {
                    Pen tpen(q.destructive ? Color(120, 220, 38, 38) : skin.border, 1.f);
                    g.DrawPath(&tpen, &tp);
                }
                RectF iconRect(q.rect.X + (q.rect.Width - 16.f) * 0.5f, q.rect.Y + 7.f, 16.f, 16.f);
                paintMenuGlyph(g, q.icon, iconRect, glyphColor);
                RectF labelRect(q.rect.X + 2.f, q.rect.Y + 25.f, q.rect.Width - 4.f, 17.f);
                Font* lf = studio_ui::cachedFont(10.5f, false);
                SolidBrush lb(textColor);
                StringFormat sf;
                sf.SetAlignment(StringAlignmentCenter);
                sf.SetLineAlignment(StringAlignmentCenter);
                sf.SetTrimming(StringTrimmingEllipsisCharacter);
                sf.SetFormatFlags(StringFormatFlagsNoWrap);
                g.DrawString(q.caption.c_str(), int(q.caption.size()), lf, labelRect, &sf, &lb);
            }
            if (p.entries && !p.entries->empty()) {
                float sepY = kShadowPad + kPadY + kQuickH + kSepH * 0.5f;
                Pen dp(dividerColor, 1.f);
                g.DrawLine(&dp, card.X + 10.f, sepY, card.GetRight() - 10.f, sepY);
            }
        }

        // Scrollable rows region
        if (p.entries && !p.entries->empty()) {
            const float viewTop = kShadowPad + p.fixedTop;
            const RectF clipRect(card.X, viewTop, card.Width, p.rowsViewportH);
            auto clipState = g.Save();
            g.SetClip(clipRect);

            const bool isRoot = (&p == &root);
            for (size_t i = 0; i < p.entries->size(); ++i) {
                const auto& e = (*p.entries)[i];
                RectF r = e.rect;
                r.Y += viewTop - p.scrollOffset;
                if (r.GetBottom() < viewTop - 2.f || r.Y > viewTop + p.rowsViewportH + 2.f) continue;

                if (e.isSeparator) {
                    float sy = r.Y + r.Height * 0.5f;
                    Pen dp(dividerColor, 1.f);
                    g.DrawLine(&dp, card.X + 10.f, sy, card.GetRight() - 10.f, sy);
                    continue;
                }

                const bool isSubOpened = isRoot && (openSubRow == int(i));
                const bool hot = e.enabled && (p.hoverRow == int(i) || p.focusRow == int(i) || isSubOpened);
                if (hot) {
                    GraphicsPath rp;
                    studio_ui::roundPath(rp, r, 6.f);
                    SolidBrush rb(e.destructive ? dangerHover : (isSubOpened ? skin.selected : skin.hover));
                    g.FillPath(&rb, &rp);
                    Pen edge(e.destructive?studio_ui::mix(dangerHover,dangerInk,.48):studio_ui::mix(skin.hover,skin.accent,.55),1.f);
                    g.DrawPath(&edge,&rp);
                }

                Color glyphColor = !e.enabled ? disabledColor
                                 : e.destructive ? (hot ? dangerInk : Color(255, 185, 52, 52))
                                 : (hot ? skin.strong : mutedColor);
                Color textColor = !e.enabled ? disabledColor
                                : e.destructive ? (hot ? dangerInk : Color(255, 185, 52, 52))
                                : inkColor;

                if (e.checked) {
                    Pen cp(e.enabled ? skin.accent : disabledColor, 1.6f);
                    cp.SetLineCap(LineCapRound, LineCapRound, DashCapRound);
                    cp.SetLineJoin(LineJoinRound);
                    float cx = r.X + 12.f, cy = r.Y + r.Height * 0.5f;
                    PointF pts[] = {{cx - 3.5f, cy}, {cx - 0.8f, cy + 2.8f}, {cx + 4.f, cy - 3.f}};
                    g.DrawLines(&cp, pts, 3);
                } else {
                    paintMenuGlyph(g, e.icon, RectF(r.X + 7.f, r.Y + (r.Height - 15.f) * 0.5f, 15.f, 15.f), glyphColor);
                }

                const float rightPad = p.scrollable ? 14.f : 8.f;
                float textRight = r.GetRight() - rightPad;
                if (e.splitRightId != 0) {
                    RectF lBtn, rBtn;
                    splitButtonRects(r, rightPad, lBtn, rBtn);
                    auto drawSplitPill = [&](const RectF& br, const std::wstring& lbl, bool btnHot) {
                        GraphicsPath bp;
                        studio_ui::roundPath(bp, br, 5.f);
                        Color fill = !e.enabled ? skin.soft : (btnHot ? skin.accent : surface);
                        Color edgeC = !e.enabled ? dividerColor : (btnHot ? skin.accent : borderColor);
                        Color txtC = !e.enabled ? disabledColor : (btnHot ? Color(255, 255, 255, 255) : inkColor);
                        SolidBrush fb(fill);
                        g.FillPath(&fb, &bp);
                        Pen ep(edgeC, 1.f);
                        g.DrawPath(&ep, &bp);
                        Font* bf = studio_ui::cachedFont(11.5f, btnHot);
                        SolidBrush tb(txtC);
                        StringFormat bfmt;
                        bfmt.SetAlignment(StringAlignmentCenter);
                        bfmt.SetLineAlignment(StringAlignmentCenter);
                        bfmt.SetFormatFlags(StringFormatFlagsNoWrap);
                        g.DrawString(lbl.c_str(), int(lbl.size()), bf, br, &bfmt, &tb);
                    };
                    const bool leftHot = e.enabled && p.hoverRow == int(i) && p.hoverSplit == 1;
                    const bool rightHot = e.enabled && p.hoverRow == int(i) && p.hoverSplit == 2;
                    drawSplitPill(lBtn, e.splitLeftLabel, leftHot);
                    drawSplitPill(rBtn, e.splitRightLabel, rightHot);
                    textRight = lBtn.X - 8.f;
                } else if (e.isSubmenu) {
                    Pen chp(e.enabled ? (hot ? skin.strong : mutedColor) : disabledColor, 1.4f);
                    chp.SetLineCap(LineCapRound, LineCapRound, DashCapRound);
                    chp.SetLineJoin(LineJoinRound);
                    float cx = r.GetRight() - rightPad - 4.f;
                    float cy = r.Y + r.Height * 0.5f;
                    PointF pts[] = {{cx - 2.2f, cy - 3.5f}, {cx + 1.8f, cy}, {cx - 2.2f, cy + 3.5f}};
                    g.DrawLines(&chp, pts, 3);
                    textRight -= 14.f;
                } else if (!e.shortcut.empty()) {
                    float sw = measureTextW(e.shortcut, 11.5f) + 6.f;
                    RectF scRect(textRight - sw, r.Y, sw, r.Height);
                    Font* scf = studio_ui::cachedFont(11.5f, false);
                    SolidBrush scb(e.enabled ? (hot?skin.strong:mutedColor) : disabledColor);
                    StringFormat scfmt;
                    scfmt.SetAlignment(StringAlignmentFar);
                    scfmt.SetLineAlignment(StringAlignmentCenter);
                    scfmt.SetFormatFlags(StringFormatFlagsNoWrap);
                    g.DrawString(e.shortcut.c_str(), int(e.shortcut.size()), scf, scRect, &scfmt, &scb);
                    textRight -= sw + 8.f;
                }

                RectF labelRect(r.X + 29.f, r.Y, std::max(10.f, textRight - (r.X + 29.f)), r.Height);
                Font* lf = studio_ui::cachedFont(13.f, false);
                SolidBrush lb(textColor);
                StringFormat lfmt;
                lfmt.SetAlignment(StringAlignmentNear);
                lfmt.SetLineAlignment(StringAlignmentCenter);
                lfmt.SetTrimming(StringTrimmingEllipsisCharacter);
                lfmt.SetFormatFlags(StringFormatFlagsNoWrap);
                g.DrawString(e.caption.c_str(), int(e.caption.size()), lf, labelRect, &lfmt, &lb);
            }

            if (p.scrollable && p.rowsViewportH > 6.f) {
                float trackH = p.rowsViewportH - 6.f;
                float thumbH = std::min(trackH, std::max(20.f, trackH * (p.rowsViewportH / p.rowsContentH)));
                float ratio = p.maxScroll() > 0.f ? (p.scrollOffset / p.maxScroll()) : 0.f;
                float thumbY = viewTop + 3.f + ratio * (trackH - thumbH);
                GraphicsPath th;
                studio_ui::roundPath(th, RectF(card.GetRight() - 6.5f, thumbY, 3.5f, thumbH), 1.75f);
                SolidBrush thb(Color(110, 100, 116, 139));
                g.FillPath(&thb, &th);
            }
            g.Restore(clipState);
        }

        // Formula footer
        if (!p.footerFormula.empty()) {
            const float fy = card.GetBottom() - kFooterH;
            auto clipState = g.Save();
            g.SetClip(&cardPath);
            SolidBrush fb(skin.soft);
            g.FillRectangle(&fb, card.X, fy, card.Width, kFooterH);
            Pen dp(dividerColor, 1.f);
            g.DrawLine(&dp, card.X, fy, card.GetRight(), fy);
            g.Restore(clipState);

            float massW = p.footerMass.empty() ? 0.f : (measureTextW(p.footerMass, 11.f) + 6.f);
            if (!p.footerMass.empty()) {
                RectF mr(card.GetRight() - 12.f - massW, fy, massW, kFooterH);
                Font* mf = studio_ui::cachedFont(11.f, false);
                SolidBrush mb(mutedColor);
                StringFormat mfmt;
                mfmt.SetAlignment(StringAlignmentFar);
                mfmt.SetLineAlignment(StringAlignmentCenter);
                mfmt.SetFormatFlags(StringFormatFlagsNoWrap);
                g.DrawString(p.footerMass.c_str(), int(p.footerMass.size()), mf, mr, &mfmt, &mb);
            }
            RectF fr(card.X + 12.f, fy, std::max(10.f, card.Width - 24.f - massW - 6.f), kFooterH);
            Font* ff = studio_ui::cachedFont(11.5f, true);
            SolidBrush fbr(inkColor);
            StringFormat ffmt;
            ffmt.SetAlignment(StringAlignmentNear);
            ffmt.SetLineAlignment(StringAlignmentCenter);
            ffmt.SetTrimming(StringTrimmingEllipsisCharacter);
            ffmt.SetFormatFlags(StringFormatFlagsNoWrap);
            g.DrawString(p.footerFormula.c_str(), int(p.footerFormula.size()), ff, fr, &ffmt, &fbr);
        }

        // Crisp card outline
        Pen borderPen(borderColor, 1.f);
        g.DrawPath(&borderPen, &cardPath);
    }

    void updatePanelVisual(Panel& p) {
        if (!p.hwnd || !IsWindow(p.hwnd)) return;
        const int wPx = std::max(1, int(std::ceil((p.cardW + kShadowPad * 2.f) * scale)));
        const int hPx = std::max(1, int(std::ceil((p.cardH + kShadowPad * 2.f) * scale)));

        HDC screenDc = GetDC(nullptr);
        HDC memDc = CreateCompatibleDC(screenDc);
        BITMAPINFO bmi = {};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = wPx;
        bmi.bmiHeader.biHeight = -hPx;
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;
        void* bits = nullptr;
        HBITMAP bmp = CreateDIBSection(memDc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (bmp && bits) {
            memset(bits, 0, size_t(wPx) * size_t(hPx) * 4);
            HGDIOBJ old = SelectObject(memDc, bmp);
            {
                Gdiplus::Bitmap surface(wPx, hPx, wPx * 4, PixelFormat32bppPARGB, static_cast<BYTE*>(bits));
                Gdiplus::Graphics g(&surface);
                g.SetPageUnit(Gdiplus::UnitPixel);
                g.ScaleTransform(scale, scale);
                paintPanelContent(g, p);
            }
            POINT ptSrc = {0, 0};
            SIZE szWnd = {wPx, hPx};
            BLENDFUNCTION bf = {};
            bf.BlendOp = AC_SRC_OVER;
            bf.SourceConstantAlpha = 255;
            bf.AlphaFormat = AC_SRC_ALPHA;
            UpdateLayeredWindow(p.hwnd, screenDc, &p.screenPos, &szWnd, memDc, &ptSrc, 0, &bf, ULW_ALPHA);
            SelectObject(memDc, old);
            DeleteObject(bmp);
        }
        DeleteDC(memDc);
        ReleaseDC(nullptr, screenDc);
    }

    void positionRoot(int anchorX, int anchorY, bool showWindow) {
        const int margin = int(std::round(6.f * scale));
        const int padPx = int(std::round(kShadowPad * scale));
        const int cardWPx = int(std::round(root.cardW * scale));
        const int cardHPx = int(std::round(root.cardH * scale));

        int cardX = anchorX;
        if (cardX + cardWPx > workArea.right - margin) {
            int flipped = anchorX - cardWPx;
            if (flipped >= workArea.left + margin) cardX = flipped;
            else cardX = workArea.right - margin - cardWPx;
        }
        if (cardX < workArea.left + margin) cardX = workArea.left + margin;

        int cardY = anchorY;
        if (cardY + cardHPx > workArea.bottom - margin) {
            int flipped = anchorY - cardHPx;
            if (flipped >= workArea.top + margin) cardY = flipped;
            else cardY = workArea.bottom - margin - cardHPx;
        }
        if (cardY < workArea.top + margin) cardY = workArea.top + margin;

        root.screenPos = {cardX - padPx, cardY - padPx};
        updatePanelVisual(root);
        if (showWindow && root.hwnd) {
            ShowWindow(root.hwnd, SW_SHOW);
            SetForegroundWindow(root.hwnd);
            SetFocus(root.hwnd);
        }
    }

    void closeSubmenu() {
        if (root.hwnd) {
            KillTimer(root.hwnd, kSubOpenTimer);
            KillTimer(root.hwnd, kSubCloseTimer);
        }
        pendingSubRow = -1;
        subFocused = false;
        if (sub.hwnd && IsWindow(sub.hwnd)) {
            DestroyWindow(sub.hwnd);
        }
        sub.hwnd = nullptr;
        sub.entries = nullptr;
        sub.hoverRow = -1;
        sub.focusRow = -1;
        sub.scrollOffset = 0.f;
        const bool wasOpen = (openSubRow != -1);
        openSubRow = -1;
        if (wasOpen) updatePanelVisual(root);
    }

    void openSubmenuForRow(int rowIndex, bool focusFirstChild) {
        if (!root.entries || rowIndex < 0 || size_t(rowIndex) >= root.entries->size()) return;
        auto& entry = (*root.entries)[size_t(rowIndex)];
        if (!entry.isSubmenu || !entry.enabled || entry.children.empty()) return;
        if (openSubRow == rowIndex && sub.hwnd && IsWindow(sub.hwnd)) {
            if (focusFirstChild) {
                subFocused = true;
                if (sub.focusRow < 0) sub.focusRow = firstEnabledRow(sub);
                updatePanelVisual(sub);
            }
            return;
        }

        closeSubmenu();
        openSubRow = rowIndex;
        sub = Panel{};
        sub.entries = &entry.children;
        layoutPanel(sub);

        sub.hwnd = CreateWindowExW(
            WS_EX_TOOLWINDOW | WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_NOACTIVATE,
            L"MoleculeStudioContextMenu", L"", WS_POPUP,
            0, 0, 10, 10, root.hwnd, nullptr, GetModuleHandleW(nullptr), this);
        if (!sub.hwnd) {
            openSubRow = -1;
            return;
        }

        const RECT parentCard = root.cardScreenRect(scale);
        const int margin = int(std::round(6.f * scale));
        const int padPx = int(std::round(kShadowPad * scale));
        const int subWPx = int(std::round(sub.cardW * scale));
        const int subHPx = int(std::round(sub.cardH * scale));

        int cardX = parentCard.right - int(std::round(2.f * scale));
        if (cardX + subWPx > workArea.right - margin) {
            int flipped = parentCard.left - subWPx + int(std::round(2.f * scale));
            if (flipped >= workArea.left + margin) cardX = flipped;
            else cardX = workArea.right - margin - subWPx;
        }
        if (cardX < workArea.left + margin) cardX = workArea.left + margin;

        const float rowTopDip = root.fixedTop + entry.rect.Y - root.scrollOffset;
        int cardY = parentCard.top + int(std::round((rowTopDip - kPadY) * scale));
        if (cardY + subHPx > workArea.bottom - margin) {
            cardY = workArea.bottom - margin - subHPx;
        }
        if (cardY < workArea.top + margin) cardY = workArea.top + margin;

        sub.screenPos = {cardX - padPx, cardY - padPx};
        if (focusFirstChild) {
            subFocused = true;
            sub.focusRow = firstEnabledRow(sub);
        }
        updatePanelVisual(root);
        updatePanelVisual(sub);
        ShowWindow(sub.hwnd, SW_SHOWNOACTIVATE);
    }

    static int firstEnabledRow(const Panel& p) {
        if (!p.entries) return -1;
        for (size_t i = 0; i < p.entries->size(); ++i) {
            const auto& e = (*p.entries)[i];
            if (!e.isSeparator && e.enabled) return int(i);
        }
        return -1;
    }

    static int lastEnabledRow(const Panel& p) {
        if (!p.entries) return -1;
        for (int i = int(p.entries->size()) - 1; i >= 0; --i) {
            const auto& e = (*p.entries)[size_t(i)];
            if (!e.isSeparator && e.enabled) return i;
        }
        return -1;
    }

    static int firstEnabledQuick(const Panel& p) {
        if (!p.quick) return -1;
        for (size_t i = 0; i < p.quick->size(); ++i) {
            if ((*p.quick)[i].enabled) return int(i);
        }
        return -1;
    }

    void ensureRowVisible(Panel& p, int rowIndex) {
        if (!p.scrollable || !p.entries || rowIndex < 0 || size_t(rowIndex) >= p.entries->size()) return;
        const auto& r = (*p.entries)[size_t(rowIndex)].rect;
        if (r.Y < p.scrollOffset) {
            p.scrollOffset = r.Y;
        } else if (r.GetBottom() > p.scrollOffset + p.rowsViewportH) {
            p.scrollOffset = r.GetBottom() - p.rowsViewportH;
        }
        p.scrollOffset = std::max(0.f, std::min(p.scrollOffset, p.maxScroll()));
    }

    void hitTestPanel(const Panel& p, float x, float y, int& outQuick, int& outRow, int* outSplit = nullptr) const {
        outQuick = -1;
        outRow = -1;
        if (outSplit) *outSplit = 0;
        if (!p.cardRect().Contains(x, y)) return;
        if (p.quick) {
            for (size_t i = 0; i < p.quick->size(); ++i) {
                if ((*p.quick)[i].rect.Contains(x, y)) {
                    outQuick = int(i);
                    return;
                }
            }
        }
        if (p.entries) {
            const float viewTop = kShadowPad + p.fixedTop;
            if (y >= viewTop && y <= viewTop + p.rowsViewportH) {
                const float contentY = y - viewTop + p.scrollOffset;
                const float rightPad = p.scrollable ? 14.f : 8.f;
                for (size_t i = 0; i < p.entries->size(); ++i) {
                    const auto& e = (*p.entries)[i];
                    if (e.isSeparator) continue;
                    if (x >= e.rect.X && x <= e.rect.GetRight() &&
                        contentY >= e.rect.Y && contentY <= e.rect.GetBottom()) {
                        outRow = int(i);
                        if (outSplit && e.splitRightId != 0) {
                            Gdiplus::RectF r = e.rect;
                            r.Y = viewTop + e.rect.Y - p.scrollOffset;
                            Gdiplus::RectF lBtn, rBtn;
                            splitButtonRects(r, rightPad, lBtn, rBtn);
                            if (rBtn.Contains(x, y)) *outSplit = 2;
                            else if (lBtn.Contains(x, y)) *outSplit = 1;
                        }
                        return;
                    }
                }
            }
        }
    }

    void activatePanelItem(Panel& p, int quickIdx, int rowIdx, int splitIdx = 0) {
        if (quickIdx >= 0 && p.quick && size_t(quickIdx) < p.quick->size()) {
            const auto& q = (*p.quick)[size_t(quickIdx)];
            if (q.enabled && q.id != 0) {
                chosenId = int(q.id);
                finished = true;
            }
            return;
        }
        if (rowIdx >= 0 && p.entries && size_t(rowIdx) < p.entries->size()) {
            const auto& e = (*p.entries)[size_t(rowIdx)];
            if (!e.enabled) return;
            if (e.isSubmenu) {
                if (&p == &root) openSubmenuForRow(rowIdx, true);
                return;
            }
            if (e.splitRightId != 0) {
                chosenId = int(splitIdx == 2 ? e.splitRightId : e.splitLeftId);
                finished = true;
                return;
            }
            if (e.id != 0) {
                chosenId = int(e.id);
                finished = true;
            }
        }
    }

    void handleKeyDown(WPARAM vk) {
        if (vk == VK_ESCAPE) {
            chosenId = 0;
            finished = true;
            return;
        }
        if (subFocused && sub.hwnd && sub.entries) {
            if (vk == VK_LEFT) {
                closeSubmenu();
                return;
            }
            if (vk == VK_RETURN || vk == VK_SPACE) {
                if (sub.focusRow >= 0) activatePanelItem(sub, -1, sub.focusRow);
                return;
            }
            if (vk == VK_DOWN || vk == VK_UP) {
                const int dir = (vk == VK_DOWN) ? 1 : -1;
                const int n = int(sub.entries->size());
                int cur = sub.focusRow;
                for (int step = 0; step < n; ++step) {
                    cur = (cur < 0) ? (dir > 0 ? 0 : n - 1) : (cur + dir + n) % n;
                    const auto& e = (*sub.entries)[size_t(cur)];
                    if (!e.isSeparator && e.enabled) {
                        sub.focusRow = cur;
                        sub.hoverRow = cur;
                        ensureRowVisible(sub, cur);
                        updatePanelVisual(sub);
                        return;
                    }
                }
            }
            return;
        }

        // Root panel keyboard navigation
        if (vk == VK_RIGHT) {
            if (root.focusQuick >= 0 && root.quick) {
                const int n = int(root.quick->size());
                for (int step = 1; step <= n; ++step) {
                    int idx = (root.focusQuick + step) % n;
                    if ((*root.quick)[size_t(idx)].enabled) {
                        root.focusQuick = idx;
                        root.hoverQuick = idx;
                        updatePanelVisual(root);
                        return;
                    }
                }
            } else if (root.focusRow >= 0 && root.entries && size_t(root.focusRow) < root.entries->size()) {
                const auto& e = (*root.entries)[size_t(root.focusRow)];
                if (e.isSubmenu && e.enabled) {
                    openSubmenuForRow(root.focusRow, true);
                }
            }
            return;
        }
        if (vk == VK_LEFT) {
            if (openSubRow >= 0) {
                closeSubmenu();
                return;
            }
            if (root.focusQuick >= 0 && root.quick) {
                const int n = int(root.quick->size());
                for (int step = 1; step <= n; ++step) {
                    int idx = (root.focusQuick - step + n) % n;
                    if ((*root.quick)[size_t(idx)].enabled) {
                        root.focusQuick = idx;
                        root.hoverQuick = idx;
                        updatePanelVisual(root);
                        return;
                    }
                }
            }
            return;
        }
        if (vk == VK_RETURN || vk == VK_SPACE) {
            if (root.focusQuick >= 0) activatePanelItem(root, root.focusQuick, -1);
            else if (root.focusRow >= 0) activatePanelItem(root, -1, root.focusRow);
            return;
        }
        if (vk == VK_DOWN || vk == VK_UP) {
            const int dir = (vk == VK_DOWN) ? 1 : -1;
            const int firstQ = firstEnabledQuick(root);
            const int firstR = firstEnabledRow(root);
            const int lastR = lastEnabledRow(root);

            if (root.focusQuick < 0 && root.focusRow < 0) {
                if (dir > 0) {
                    if (firstR >= 0) { root.focusRow = root.hoverRow = firstR; ensureRowVisible(root, firstR); }
                    else if (firstQ >= 0) { root.focusQuick = root.hoverQuick = firstQ; }
                } else {
                    if (lastR >= 0) { root.focusRow = root.hoverRow = lastR; ensureRowVisible(root, lastR); }
                    else if (firstQ >= 0) { root.focusQuick = root.hoverQuick = firstQ; }
                }
                updatePanelVisual(root);
                return;
            }

            if (root.focusQuick >= 0) {
                if (dir > 0 && firstR >= 0) {
                    root.focusQuick = root.hoverQuick = -1;
                    root.focusRow = root.hoverRow = firstR;
                    ensureRowVisible(root, firstR);
                } else if (dir < 0 && lastR >= 0) {
                    root.focusQuick = root.hoverQuick = -1;
                    root.focusRow = root.hoverRow = lastR;
                    ensureRowVisible(root, lastR);
                }
                updatePanelVisual(root);
                return;
            }

            // Moving within rows
            if (root.entries && !root.entries->empty()) {
                const int n = int(root.entries->size());
                int cur = root.focusRow;
                while (true) {
                    cur += dir;
                    if (cur < 0 || cur >= n) {
                        if (firstQ >= 0) {
                            root.focusRow = root.hoverRow = -1;
                            root.focusQuick = root.hoverQuick = firstQ;
                            closeSubmenu();
                            updatePanelVisual(root);
                            return;
                        }
                        cur = (cur < 0) ? (n - 1) : 0;
                    }
                    const auto& e = (*root.entries)[size_t(cur)];
                    if (!e.isSeparator && e.enabled) {
                        root.focusRow = root.hoverRow = cur;
                        ensureRowVisible(root, cur);
                        if (openSubRow >= 0 && openSubRow != cur) closeSubmenu();
                        updatePanelVisual(root);
                        return;
                    }
                    if (cur == root.focusRow) break;
                }
            }
        }
    }

    static LRESULT CALLBACK wndProc(HWND h, UINT msg, WPARAM w, LPARAM l) {
        auto* self = reinterpret_cast<ContextMenuPopup*>(GetWindowLongPtrW(h, GWLP_USERDATA));
        if (msg == WM_NCCREATE) {
            self = reinterpret_cast<ContextMenuPopup*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);
            SetWindowLongPtrW(h, GWLP_USERDATA, LONG_PTR(self));
        }
        if (!self) return DefWindowProcW(h, msg, w, l);

        const bool isSub = (h == self->sub.hwnd);
        Panel& p = isSub ? self->sub : self->root;

        switch (msg) {
            case WM_ERASEBKGND:
                return 1;
            case WM_MOUSEACTIVATE:
                return isSub ? MA_NOACTIVATE : MA_ACTIVATE;
            case WM_ACTIVATE:
                if (!isSub && LOWORD(w) == WA_INACTIVE && HWND(l) != self->sub.hwnd && !self->finished) {
                    self->chosenId = 0;
                    self->finished = true;
                }
                return 0;
            case WM_CANCELMODE:
                if (!self->finished) {
                    self->chosenId = 0;
                    self->finished = true;
                }
                return 0;
            case WM_MOUSEMOVE: {
                TRACKMOUSEEVENT tme = {sizeof(tme), TME_LEAVE, h, 0};
                TrackMouseEvent(&tme);
                const float x = float(GET_X_LPARAM(l)) / self->scale;
                const float y = float(GET_Y_LPARAM(l)) / self->scale;
                int hq = -1, hr = -1, hs = 0;
                self->hitTestPanel(p, x, y, hq, hr, &hs);
                if (isSub) {
                    if (self->root.hwnd) KillTimer(self->root.hwnd, kSubCloseTimer);
                    self->subFocused = true;
                    if (hr != p.hoverRow || hs != p.hoverSplit) {
                        p.hoverRow = hr;
                        p.hoverSplit = hs;
                        p.focusRow = (hr >= 0 && p.entries && (*p.entries)[size_t(hr)].enabled) ? hr : -1;
                        self->updatePanelVisual(p);
                    }
                } else {
                    if (hq != p.hoverQuick || hr != p.hoverRow || hs != p.hoverSplit) {
                        p.hoverQuick = hq;
                        p.hoverRow = hr;
                        p.hoverSplit = hs;
                        p.focusQuick = (hq >= 0 && p.quick && (*p.quick)[size_t(hq)].enabled) ? hq : -1;
                        p.focusRow = (hr >= 0 && p.entries && (*p.entries)[size_t(hr)].enabled) ? hr : -1;
                        self->subFocused = false;
                        self->updatePanelVisual(p);

                        KillTimer(h, kSubOpenTimer);
                        KillTimer(h, kSubCloseTimer);
                        if (hr >= 0 && p.entries && (*p.entries)[size_t(hr)].isSubmenu && (*p.entries)[size_t(hr)].enabled) {
                            if (self->openSubRow != hr) {
                                self->pendingSubRow = hr;
                                SetTimer(h, kSubOpenTimer, 110, nullptr);
                            }
                        } else if (self->openSubRow >= 0) {
                            SetTimer(h, kSubCloseTimer, 160, nullptr);
                        }
                    }
                }
                return 0;
            }
            case WM_MOUSELEAVE:
                if (isSub) {
                    if (p.hoverRow != -1 || p.hoverSplit != 0) {
                        p.hoverRow = -1;
                        p.hoverSplit = 0;
                        self->updatePanelVisual(p);
                    }
                } else {
                    if (p.hoverQuick != -1 || p.hoverRow != -1 || p.hoverSplit != 0) {
                        p.hoverQuick = -1;
                        p.hoverRow = -1;
                        p.hoverSplit = 0;
                        self->updatePanelVisual(p);
                    }
                }
                return 0;
            case WM_MOUSEWHEEL: {
                if (p.scrollable) {
                    const int delta = GET_WHEEL_DELTA_WPARAM(w);
                    p.scrollOffset -= float(delta) / float(WHEEL_DELTA) * kRowH * 2.f;
                    p.scrollOffset = std::max(0.f, std::min(p.scrollOffset, p.maxScroll()));
                    self->updatePanelVisual(p);
                }
                return 0;
            }
            case WM_LBUTTONDOWN: {
                const float x = float(GET_X_LPARAM(l)) / self->scale;
                const float y = float(GET_Y_LPARAM(l)) / self->scale;
                if (!p.cardRect().Contains(x, y)) {
                    self->chosenId = 0;
                    self->finished = true;
                    return 0;
                }
                int hq = -1, hr = -1;
                self->hitTestPanel(p, x, y, hq, hr);
                if (!isSub && hr >= 0 && p.entries && (*p.entries)[size_t(hr)].isSubmenu && (*p.entries)[size_t(hr)].enabled) {
                    self->openSubmenuForRow(hr, false);
                }
                return 0;
            }
            case WM_LBUTTONUP: {
                const float x = float(GET_X_LPARAM(l)) / self->scale;
                const float y = float(GET_Y_LPARAM(l)) / self->scale;
                if (!p.cardRect().Contains(x, y)) {
                    self->chosenId = 0;
                    self->finished = true;
                    return 0;
                }
                int hq = -1, hr = -1, hs = 0;
                self->hitTestPanel(p, x, y, hq, hr, &hs);
                self->activatePanelItem(p, hq, hr, hs);
                return 0;
            }
            case WM_RBUTTONUP: {
                const float x = float(GET_X_LPARAM(l)) / self->scale;
                const float y = float(GET_Y_LPARAM(l)) / self->scale;
                int hq = -1, hr = -1, hs = 0;
                self->hitTestPanel(p, x, y, hq, hr, &hs);
                if (hq >= 0 || hr >= 0) {
                    self->activatePanelItem(p, hq, hr, hs);
                } else {
                    self->chosenId = 0;
                    self->finished = true;
                }
                return 0;
            }
            case WM_TIMER:
                if (!isSub && w == kSubOpenTimer) {
                    KillTimer(h, kSubOpenTimer);
                    if (self->pendingSubRow >= 0 && self->root.hoverRow == self->pendingSubRow) {
                        self->openSubmenuForRow(self->pendingSubRow, false);
                    }
                    self->pendingSubRow = -1;
                    return 0;
                }
                if (!isSub && w == kSubCloseTimer) {
                    KillTimer(h, kSubCloseTimer);
                    if (self->openSubRow >= 0 && self->root.hoverRow != self->openSubRow && !self->subFocused) {
                        self->closeSubmenu();
                    }
                    return 0;
                }
                break;
            case WM_KEYDOWN:
                self->handleKeyDown(w);
                return 0;
        }
        return DefWindowProcW(h, msg, w, l);
    }

    int run(MenuModel&& built, int x, int y, HWND ownerHwnd, const ShowContext* ctx) {
        model = std::move(built);
        if (model.empty()) return 0;

        owner = ownerHwnd;
        finished = false;
        chosenId = 0;
        openSubRow = -1;
        pendingSubRow = -1;
        subFocused = false;

        HWND topOwner = owner ? GetAncestor(owner, GA_ROOT) : nullptr;
        if (!topOwner) topOwner = owner;
        UINT dpi = owner ? GetDpiForWindow(owner) : 96u;
        if (!dpi) dpi = 96u;
        scale = float(dpi) / 96.f;

        if (ctx && ctx->workAreaOverride) {
            workArea = *ctx->workAreaOverride;
        } else {
            HMONITOR mon = MonitorFromPoint(POINT{x, y}, MONITOR_DEFAULTTONEAREST);
            MONITORINFO mi = {};
            mi.cbSize = sizeof(mi);
            if (GetMonitorInfoW(mon, &mi)) {
                workArea = mi.rcWork;
            } else {
                SystemParametersInfoW(SPI_GETWORKAREA, 0, &workArea, 0);
            }
        }

        root = Panel{};
        root.entries = &model.items;
        root.quick = &model.quick;
        root.footerFormula = model.footerFormula;
        root.footerMass = model.footerMass;
        layoutPanel(root);

        registerClasses();
        HWND prevFocus = GetFocus();
        root.hwnd = CreateWindowExW(
            WS_EX_TOOLWINDOW | WS_EX_LAYERED | WS_EX_TOPMOST,
            L"MoleculeStudioContextMenu", L"", WS_POPUP,
            0, 0, 10, 10, topOwner, nullptr, GetModuleHandleW(nullptr), this);
        if (!root.hwnd) return 0;

        const bool hadDriver = bool(popupTestDriver());
        positionRoot(x, y, !hadDriver);

        if (hadDriver) {
            auto driver = popupTestDriver();
            driver(*this);
            if (!finished) {
                chosenId = 0;
                finished = true;
            }
        } else {
            MSG msg = {};
            while (!finished && root.hwnd && IsWindow(root.hwnd)) {
                BOOL got = GetMessageW(&msg, nullptr, 0, 0);
                if (got <= 0) {
                    if (got == 0) PostQuitMessage(int(msg.wParam));
                    break;
                }
                const bool ownWindow = (msg.hwnd == root.hwnd) || (sub.hwnd && msg.hwnd == sub.hwnd);
                if (!ownWindow) {
                    if (msg.message == WM_LBUTTONDOWN || msg.message == WM_RBUTTONDOWN ||
                        msg.message == WM_MBUTTONDOWN || msg.message == WM_NCLBUTTONDOWN ||
                        msg.message == WM_NCRBUTTONDOWN || msg.message == WM_NCMBUTTONDOWN) {
                        // Dismiss on outside click without leaking the click into canvas drawing.
                        chosenId = 0;
                        finished = true;
                        break;
                    }
                    if (msg.message == WM_KEYDOWN || msg.message == WM_SYSKEYDOWN) {
                        handleKeyDown(msg.wParam);
                        continue;
                    }
                }
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
        }

        closeSubmenu();
        if (root.hwnd && IsWindow(root.hwnd)) DestroyWindow(root.hwnd);
        root.hwnd = nullptr;
        if (!hadDriver && prevFocus && IsWindow(prevFocus)) {
            SetFocus(prevFocus);
        }
        return chosenId;
    }
};

} // namespace contextmenu
