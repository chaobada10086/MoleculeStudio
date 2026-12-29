#pragma once

#include "color_picker.hpp"
#include "presentation_catalog.hpp"

// Permanent left-side quick toolbar with compact vertical rail and non-clipping
// flyout popups for grouped chemistry/drawing tools.

struct LeftQuickToolbar {
    enum { gutterWidth = 56, railInsetLeft = 7, railWindowWidth = 44 };

    struct Entry {
        std::string id;
        std::string label;
        std::string icon;
        std::string cmd;
        int arg = 0;
        uint32_t arrowPresetId = 0;
        bool stickyDefault = true;
        bool enabled = true;
        Entry(std::string i, std::string l, std::string ic, std::string c,
              int a = 0, uint32_t ap = 0, bool sticky = true, bool en = true)
            : id(std::move(i)), label(std::move(l)), icon(std::move(ic)), cmd(std::move(c)),
              arg(a), arrowPresetId(ap), stickyDefault(sticky), enabled(en) {}
        Button toButton() const {
            Button b(id, label, icon, cmd, arg);
            b.enabled = enabled;
            return b;
        }
    };

    struct Slot {
        std::string id;
        std::string groupTitle;
        bool dividerBefore = false;
        bool isFlyout = false;
        bool isArrowGroup = false;
        bool isColorSlot = false;
        bool isCustomSlot = false;
        bool isCustomizeSlot = false;
        size_t customIndex = 0;
        size_t activeItem = 0;
        std::vector<Entry> items;
        RectF rect;
        bool visible = true;
        const Entry& current() const {
            return items[activeItem < items.size() ? activeItem : 0];
        }
    };

    struct HostState {
        std::string activeCommand;
        uint32_t arrowPreset = 8;
        uint32_t activeColor = 0x000000FFu;
        bool canUndo = false;
        bool canRedo = false;
        int partialChargePlacement = 0;
        bool radicalPlacing = false;
        bool ringPlacing = false;
        bool patternPlacing = false;
        int patternShape = -1;
        bool modalOverride = false;
        bool modelBlocksDrawing = false;
    };

    struct PatternCategory {
        std::string name;
        std::vector<size_t> shapeIndices;
    };

    struct RailPalette {
        bool dark = false;
        Color gutter;
        Color surface;
        Color border;
        Color divider;
        Color icon;
        Color disabledIcon;
        Color mutedText;
        Color affordance;
        Color hoverBg;
        Color pressedBg;
        Color activeBg;
        Color activeBorder;
        Color activeIcon;
        Color shadowOuter;
        Color shadowInner;
    };

    HWND hwnd = nullptr;
    HWND flyout = nullptr;
    HWND owner = nullptr;
    HWND tip = nullptr;
    HFONT tipFont = nullptr;
    UINT tipFontDpi = 0;
    std::wstring tipText;
    float scale = 1.f;

    std::vector<Slot> slots;
    // A pinned copy can share a command with a built-in tool.
    int selectedCustomSlot = -1;
    int hoverSlot = -1;
    int hoverScroll = 0; // -1 up, +1 down
    int pressedSlot = -1;
    bool holdPending = false;
    bool holdFired = false;
    PointF pressPos = PointF(0.f, 0.f);

    int scrollOffset = 0;
    int maxScroll = 0;
    bool scrollable = false;
    RectF cardRect;
    RectF upScrollRect;
    RectF downScrollRect;

    // Flyout state
    int openFlyoutSlot = -1;
    int flyoutHoverItem = -1;
    int flyoutFocusItem = -1;
    int flyoutCols = 2;
    float flyoutCellW = 112.f;
    float flyoutCellH = 28.f;
    float flyoutHeaderH = 26.f;
    float flyoutCardW = 240.f;
    float flyoutCardH = 180.f;
    static float flyoutShadowPad() { return 8.f; }
    POINT flyoutScreenPos = {0, 0};
    std::vector<RectF> flyoutItemRects;
    ULONGLONG lastFlyoutCloseTick = 0;
    int lastClosedFlyoutSlot = -1;
    bool colorPickerOpen = false;
    ULONGLONG lastColorCloseTick = 0;

    // Nested pattern catalog state inside the graphics flyout
    bool flyoutPatternMode = false;
    int flyoutPatternCategory = 0;
    bool flyoutBackHot = false;
    int flyoutPatternHoverCategory = -1;
    int flyoutPatternFocusZone = 1; // -1: back, 0: category bar, 1: shape grid
    RectF flyoutBackRect;
    std::vector<RectF> flyoutCategoryRects;
    std::vector<size_t> flyoutPatternShapeIndices;
    std::vector<PatternCategory> patternCategories;

    std::string lastSyncKey;
    HostState cachedState;

    std::function<HostState()> queryState;
    std::function<void(const Button&)> onExecute;
    std::function<void(const Button&, const RECT&, const RECT&)> onColorSlotClick;
    std::function<void(uint32_t)> onChooseArrow;
    std::function<void(size_t)> onInsertAutoShape;
    std::function<RECT()> queryCanvasRect;
    std::function<std::string(const Button&, bool)> onToolTip;
    std::function<void()> onFocusCanvas;
    std::function<void()> onCustomize;
    std::function<void(size_t, int)> onCustomSlotContext;
    std::function<void(const HostState&, bool)> onStateSynced;
    size_t builtInSlotCount = 0;

    static constexpr UINT kHoldTimer = 201;
    static constexpr UINT kTipTimer = 202;

    LeftQuickToolbar() { buildCatalog(); }
    ~LeftQuickToolbar() { destroy(); }

    static double colorLuminance(Color c) {
        auto lin = [](double v) {
            v /= 255.0;
            return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
        };
        return 0.2126 * lin(c.GetR()) + 0.7152 * lin(c.GetG()) + 0.0722 * lin(c.GetB());
    }

    static RailPalette palette() {
        const auto& skin = studio_ui::skinColors();
        HIGHCONTRASTW hc = {sizeof(hc)};
        bool highContrast = SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(hc), &hc, 0) && (hc.dwFlags & HCF_HIGHCONTRASTON);
        bool envDark = false;
        if (const char* env = std::getenv("MOLECULE_STUDIO_DARK_THEME")) envDark = env[0] == '1';
        bool dark = envDark || skin.style==studio_ui::SkinStyle::Night || colorLuminance(skin.frame) < 0.35;
        if (highContrast) {
            COLORREF winBg = GetSysColor(COLOR_WINDOW);
            dark = colorLuminance(studio_ui::fromColorRef(winBg)) < 0.35;
        }

        RailPalette p;
        p.dark = dark;
        if (dark) {
            Color bg = highContrast ? studio_ui::fromColorRef(GetSysColor(COLOR_WINDOW)) : Color(255, 28, 32, 39);
            Color fg = highContrast ? studio_ui::fromColorRef(GetSysColor(COLOR_WINDOWTEXT)) : Color(255, 230, 236, 245);
            Color accentBright = studio_ui::mix(skin.accent, Color(255, 255, 255, 255), 0.38);
            p.gutter = highContrast ? bg : (colorLuminance(skin.frame) < 0.35 ? skin.frame : bg);
            p.surface = highContrast ? bg : Color(255, 38, 43, 52);
            p.border = highContrast ? fg : Color(255, 64, 72, 86);
            p.divider = Color(255, 56, 63, 75);
            p.icon = fg;
            p.disabledIcon = Color(105, 165, 175, 190);
            p.mutedText = Color(255, 155, 166, 182);
            p.affordance = Color(255, 148, 159, 176);
            p.hoverBg = Color(255, 52, 59, 72);
            p.pressedBg = Color(255, 60, 68, 84);
            p.activeBg = studio_ui::mix(p.surface, accentBright, 0.26);
            p.activeBorder = studio_ui::mix(accentBright, p.border, 0.35);
            p.activeIcon = accentBright;
            p.shadowOuter = Color(56, 0, 0, 0);
            p.shadowInner = Color(34, 0, 0, 0);
        } else {
            p.gutter = skin.frame;
            p.surface = Color(255, 255, 255, 255);
            p.border = skin.border;
            p.divider = studio_ui::mix(skin.border, Color(255, 255, 255, 255), 0.35);
            p.icon = Color(255, 34, 46, 64);
            p.disabledIcon = Color(112, 92, 106, 126);
            p.mutedText = Color(255, 92, 106, 128);
            p.affordance = Color(255, 122, 134, 152);
            p.hoverBg = studio_ui::mix(Color(Color::White),skin.accent,.17);
            p.pressedBg = studio_ui::mix(skin.selected, skin.hover, 0.45);
            p.activeBg = skin.selected;
            p.activeBorder = studio_ui::mix(skin.accent, skin.selected, 0.55);
            p.activeIcon = skin.accent;
            p.shadowOuter = Color(16, 18, 28, 45);
            p.shadowInner = Color(10, 18, 28, 45);
        }
        if(!highContrast&&skin.style==studio_ui::SkinStyle::Night){
            p.gutter=p.surface=skin.rail;p.divider=Color(255,61,79,104);
            p.icon=Color(220,228,237);
            p.activeIcon=Color(197,228,255);
            p.activeBg=studio_ui::mix(p.surface,skin.accent,.43);
            p.hoverBg=studio_ui::mix(p.surface,Color(Color::White),.18);
        }else if(!highContrast&&!dark&&skin.style==studio_ui::SkinStyle::Paper){
            p.surface=skin.panel;p.divider=skin.border;p.icon=Color(255,60,53,45);
            p.shadowInner=p.shadowOuter=Color(0,0,0,0);
        }
        return p;
    }

    static std::wstring flyoutHintText() {
        if (studio_i18n::current() == 0) return L"单击选用当前工具；长按、双击或右键展开更多";
        if (studio_i18n::current() == 1) return L"按一下選用目前工具；長按、按兩下或右鍵展開更多";
        return L"Click for current tool; hold, double-click, or right-click for more";
    }

    void buildCatalog() {
        slots.clear();
        auto addDirect = [&](const char* id, const char* label, const char* ic, const char* cmd, int arg = 0, bool divider = false) {
            Slot s;
            s.id = id;
            s.groupTitle = label;
            s.dividerBefore = divider;
            s.isFlyout = false;
            s.items.push_back(Entry{id, label, ic, cmd, arg, 0, true, true});
            slots.push_back(std::move(s));
        };
        auto beginFlyout = [&](const char* id, const char* title, bool divider = false, bool arrowsGroup = false) -> Slot& {
            Slot s;
            s.id = id;
            s.groupTitle = title;
            s.dividerBefore = divider;
            s.isFlyout = true;
            s.isArrowGroup = arrowsGroup;
            slots.push_back(std::move(s));
            return slots.back();
        };

        // Section 1: Selection & Editing (direct buttons)
        addDirect("left.marquee", "框选", "marqueeBox", "chooseSelectionTool_Marquee");
        addDirect("left.lasso", "套索", "lasso", "chooseSelectionTool_Lasso");
        addDirect("left.undo", "撤销", "undo", "@undo");
        addDirect("left.redo", "重做", "redo", "@redo");
        addDirect("left.eraser", "橡皮", "erase", "chooseEdittingTool_Eraser");

        // Section 2: Bonds & Rings (flyout groups)
        {
            auto& bonds = beginFlyout("left.bonds", "化学键", true);
            bonds.items = {
                {"left.bond.single", "单键", "bond", "chooseBondTool_Solid"},
                {"left.bond.double", "双键", "double", "chooseMultipleBondsTool_DoubleBond"},
                {"left.bond.triple", "三键", "triple", "chooseMultipleBondsTool_TripleBond"},
                {"left.bond.wedge", "实楔", "wedge", "chooseBondTool_Wedged"},
                {"left.bond.hashedWedge", "虚楔", "hashed", "chooseBondTool_Hashed_Wedged"},
                {"left.bond.hollowWedge", "空楔", "hollow", "chooseBondTool_Hollow_Wedged"},
                {"left.bond.bold", "粗键", "bold", "chooseBondTool_Bold"},
                {"left.bond.dashed", "虚线", "dash", "chooseBondTool_Dashed"},
                {"left.bond.dotted", "点线", "dot", "chooseBondTool_DottedHydrogen"},
                {"left.bond.hashed", "短线", "hash", "chooseBondTool_Hashed"},
                {"left.bond.wavy", "波浪", "wave", "chooseBondTool_Wavy"},
                {"left.bond.doubleEither", "交叉双键", "doubleEither", "chooseMultipleBondsTool_DoubleEitherBond"},
                {"left.bond.dative", "配位", "arrow", "chooseMultipleBondsTool_DativeBond"},
                {"left.bond.chain", "曲折链", "chain", "chooseAlkaneTool_Snaking_Chain"}
            };
            const auto allBonds=bonds.items;
            bonds.items={allBonds[0],allBonds[1],allBonds[6],allBonds[7],allBonds[8],allBonds[9],allBonds[10],allBonds[11],allBonds[12],allBonds[13]};
            bonds.activeItem=0;
            addDirect("left.bond.triple","三键","triple","chooseMultipleBondsTool_TripleBond");
            auto& wedges=beginFlyout("left.wedges","楔形键");
            wedges.items={allBonds[3],allBonds[4],allBonds[5]};
            wedges.activeItem=0;
        }
        {
            auto& rings = beginFlyout("left.rings", "环与碳链", false);
            rings.items = {
                {"left.ring.3", "三元环", "ring3", "chooseRingTool_Cyclopropane"},
                {"left.ring.4", "四元环", "ring4", "chooseRingTool_Cyclobutane"},
                {"left.ring.5", "五元环", "ring5", "chooseRingTool_Cyclopentane"},
                {"left.ring.6", "六元环", "ring6", "chooseRingTool_Cyclohexane"},
                {"left.ring.7", "七元环", "ring7", "chooseRingTool_Cycloheptane"},
                {"left.ring.benzene", "苯环", "benzene", "chooseRingTool_Benzene"},
                {"left.ring.8", "八元环", "ring8", "chooseRingTool_Cyclooctane"},
                {"left.ring.diene", "二烯环", "diene", "chooseRingTool_Cyclopentadiene"},
                {"left.ring.chair1", "椅式 Ⅰ", "chair", "chooseRingTool_Chair_Cyclohexane1"},
                {"left.ring.chair2", "椅式 Ⅱ", "chair2", "chooseRingTool_Chair_Cyclohexane2"},
                {"left.ring.more", "更多环", "otherRings", "@otherRings", 0, 0, false, true}
            };
            rings.activeItem = 5; // Default to benzene while listing 3..7 + benzene cleanly
        }

        // Section 3: Text, Arrows, Graphics, Charge
        addDirect("left.text", "文字", "text", "chooseEdittingTool_Text", 0, true);
        {
            auto& arrowsGroup = beginFlyout("left.arrows", "箭头样式", false, true);
            const uint32_t presetIds[] = {8u, 10u, 40u, 9u, 38u, 39u, 13u, 32u, 14u, 15u, 58u, 49u, 57u};
            for (uint32_t pid : presetIds) {
                if (const auto* preset = arrows::presetById(pid)) {
                    if (!preset->implemented) continue;
                    arrowsGroup.items.push_back(Entry{
                        "left.arrow." + std::to_string(pid),
                        U(arrowLabel(*preset)),
                        "arrow",
                        preset->sourceCommand,
                        0,
                        pid,
                        true,
                        true
                    });
                }
            }
            if (arrowsGroup.items.empty()) {
                arrowsGroup.items.push_back(Entry{"left.arrow.8", "箭头", "arrow", "chooseArrowTool_Large_Solid", 0, 8u, true, true});
            }
            arrowsGroup.items.push_back(Entry{"left.branchFlow","多头流程图…","arrow","@branchFlow",0,0,false,true});
            arrowsGroup.activeItem = 0;
        }
        {
            auto& gfx = beginFlyout("left.graphics", "基本图形", false);
            gfx.items = {
                {"left.gfx.line", "直线", "graphicLine", "chooseDrawingTool_Line"},
                {"left.gfx.rect", "矩形", "rect", "chooseDrawingTool_Rectangle_Hollow"},
                {"left.gfx.roundRect", "圆角矩形", "roundRect", "chooseDrawingTool_RoundRect_Hollow"},
                {"left.gfx.dashedRect", "虚线框", "dottedRect", "chooseDrawingTool_Rectangle_Dashed"},
                {"left.gfx.roundDashed", "圆角虚线框", "roundDashed", "chooseDrawingTool_RoundRect_Dashed"},
                {"left.gfx.circle", "圆形", "oval", "chooseDrawingTool_Circle_Hollow"},
                {"left.gfx.ellipse", "椭圆", "ellipse", "chooseDrawingTool_Oval_Hollow"},
                {"left.gfx.bracket", "方括号", "bracket", "chooseBracketTool_SquareBrackets"},
                {"left.gfx.paren", "圆括号", "paren", "chooseBracketTool_Parenthesis"},
                {"left.gfx.curve", "曲线", "curve", "choosePenTool_DrawCurve"},
                {"left.gfx.editCurve", "编辑曲线", "pen", "choosePenTool_EditCurve"},
                {"left.gfx.shapes", "插入图案", "shapes", "@shapes", 0, 0, false, true}
            };
            gfx.activeItem = 1; // Default to hollow rectangle
        }
        {
            auto& charge = beginFlyout("left.charge", "原子电荷", false);
            charge.items = {
                {"left.charge.plus", "正电荷", "plus", "chooseSymbolTool_CirclePlus"},
                {"left.charge.minus", "负电荷", "minus", "chooseSymbolTool_CircleMinus"},
                {"left.charge.radical", "自由基", "radical", "chooseSymbolTool_Radical"},
                {"left.charge.deltaPlus", "标注 δ+", "partialPlus", "@partialCharge", 1},
                {"left.charge.deltaMinus", "标注 δ−", "partialMinus", "@partialCharge", -1},
                {"left.charge.lonePair", "插入孤对电子", "lonePair", "@mechanismLonePair", 0, 0, false, true}
            };
            charge.activeItem = 0; // Default to positive charge
        }
        // Section 4: Active Color
        {
            Slot s;
            s.id = "left.color";
            s.groupTitle = "颜色";
            s.dividerBefore = true;
            s.isFlyout = false;
            s.isColorSlot = true;
            s.items.push_back(Entry{"left.color", "颜色", "color", "@color", 0, 0, true, true});
            slots.push_back(std::move(s));
        }
        builtInSlotCount = slots.size();
        appendCustomizeSlot();
        buildPatternCategories();
    }

    void appendCustomizeSlot() {
        Slot c;
        c.id = "left.customize";
        c.groupTitle = "自定义按钮";
        c.dividerBefore = true;
        c.isFlyout = false;
        c.isCustomizeSlot = true;
        c.items.push_back(Entry{"left.customize", "自定义侧边栏与悬浮按钮", "customize", "@customizeToolbar", 0, 0, false, true});
        slots.push_back(std::move(c));
    }

    void setCustomSidebarEntries(const std::vector<Entry>& customEntries) {
        selectedCustomSlot = -1;
        if (slots.size() > builtInSlotCount) slots.resize(builtInSlotCount);
        for (size_t i = 0; i < customEntries.size(); ++i) {
            Slot s;
            s.id = customEntries[i].id.empty() ? ("left.custom." + std::to_string(i)) : customEntries[i].id;
            s.groupTitle = customEntries[i].label;
            s.dividerBefore = (i == 0);
            s.isFlyout = false;
            s.isCustomSlot = true;
            s.customIndex = i;
            s.items.push_back(customEntries[i]);
            slots.push_back(std::move(s));
        }
        appendCustomizeSlot();
        if (hwnd && IsWindow(hwnd)) {
            RECT rc;
            GetClientRect(hwnd, &rc);
            if (rc.right > 0 && rc.bottom > 0 && scale > 0.f) layoutRail(rc.right / scale, rc.bottom / scale);
            InvalidateRect(hwnd, nullptr, FALSE);
        }
    }

    void buildPatternCategories() {
        patternCategories.clear();
        const auto& catalog = presentationCatalog();
        for (size_t i = 0; i < catalog.size(); ++i) {
            const auto& catName = catalog[i].category;
            size_t found = patternCategories.size();
            for (size_t c = 0; c < patternCategories.size(); ++c) {
                if (patternCategories[c].name == catName) {
                    found = c;
                    break;
                }
            }
            if (found == patternCategories.size()) {
                patternCategories.push_back(PatternCategory{catName, {}});
            }
            patternCategories[found].shapeIndices.push_back(i);
        }
    }

    bool findPatternShapeLocation(size_t catalogIndex, int& outCat, int& outItem) const {
        for (size_t c = 0; c < patternCategories.size(); ++c) {
            const auto& list = patternCategories[c].shapeIndices;
            for (size_t i = 0; i < list.size(); ++i) {
                if (list[i] == catalogIndex) {
                    outCat = int(c);
                    outItem = int(i);
                    return true;
                }
            }
        }
        return false;
    }

    void validateCommands(const Session& session) {
        for (auto& slot : slots) {
            for (auto& entry : slot.items) {
                if (entry.cmd.empty() || entry.cmd[0] == '@') {
                    entry.enabled = true;
                    continue;
                }
                bool found = false;
                for (const auto& reg : session.entries) {
                    if (reg.command == entry.cmd && reg.limitation.empty()) {
                        found = true;
                        break;
                    }
                }
                entry.enabled = found;
            }
        }
    }

    bool entryMatchesState(const Entry& e, const HostState& st) const {
        if (e.cmd == "@undo" || e.cmd == "@redo" || e.cmd == "@color") return false;
        if (st.modelBlocksDrawing && e.cmd.compare(0, 6, "choose") == 0) return false;
        if (e.cmd == "@partialCharge") return st.partialChargePlacement != 0 && ((e.arg < 0) == (st.partialChargePlacement < 0));
        if (e.cmd == "chooseSymbolTool_Radical" && st.radicalPlacing) return true;
        if (e.cmd == "@otherRings" && st.ringPlacing) return true;
        if (e.cmd == "@shapes" && st.patternPlacing) return true;
        if (st.partialChargePlacement != 0 || st.radicalPlacing || st.ringPlacing || st.patternPlacing || st.modalOverride) return false;
        return !e.cmd.empty() && e.cmd == st.activeCommand;
    }

    bool slotActive(size_t index, const HostState& st) const {
        if (selectedCustomSlot >= 0 && slotMatchesState(size_t(selectedCustomSlot), st))
            return index == size_t(selectedCustomSlot);
        if (index >= slots.size() || !slotMatchesState(index, st)) return false;
        if (!slots[index].isCustomSlot) return true;
        // For tools selected outside the rail, prefer the built-in or first copy.
        for (size_t i = 0; i < index; ++i)
            if (slotMatchesState(i, st)) return false;
        return true;
    }

    bool slotMatchesState(size_t index, const HostState& st) const {
        if (index >= slots.size()) return false;
        const auto& slot = slots[index];
        if (slot.isColorSlot || slot.isCustomizeSlot) return false;
        if (slot.isCustomSlot && !slot.items.empty() && slot.items[0].arrowPresetId != 0) {
            if (st.modelBlocksDrawing || st.partialChargePlacement != 0 || st.radicalPlacing || st.ringPlacing || st.patternPlacing || st.modalOverride)
                return false;
            const auto* p = arrows::presetByCommand(st.activeCommand);
            return p && p->presetId == slot.items[0].arrowPresetId;
        }
        if (slot.isArrowGroup) {
            if (st.modelBlocksDrawing || st.partialChargePlacement != 0 || st.radicalPlacing || st.ringPlacing || st.patternPlacing || st.modalOverride)
                return false;
            return arrows::presetByCommand(st.activeCommand) != nullptr;
        }
        for (const auto& item : slot.items) {
            if (entryMatchesState(item, st)) return true;
        }
        return false;
    }

    bool entryEnabled(const Entry& e, const HostState& st) const {
        if (!e.enabled) return false;
        if (e.cmd == "@undo") return st.canUndo;
        if (e.cmd == "@redo") return st.canRedo;
        return true;
    }

    void syncFromHost(bool force = false) {
        if (!queryState) return;
        HostState st = queryState();
        if (selectedCustomSlot >= 0 && !slotMatchesState(size_t(selectedCustomSlot), st))
            selectedCustomSlot = -1;
        // Sync active flyout defaults when the user chooses a tool via top ribbon or shortcut.
        for (auto& slot : slots) {
            if (!slot.isFlyout || selectedCustomSlot >= 0) continue;
            if (slot.isArrowGroup) {
                for (size_t i = 0; i < slot.items.size(); ++i) {
                    if (slot.items[i].arrowPresetId == st.arrowPreset) {
                        slot.activeItem = i;
                        break;
                    }
                }
                if (const auto* activePreset = arrows::presetByCommand(st.activeCommand)) {
                    for (size_t i = 0; i < slot.items.size(); ++i) {
                        if (slot.items[i].arrowPresetId == activePreset->presetId) {
                            slot.activeItem = i;
                            break;
                        }
                    }
                }
            } else {
                for (size_t i = 0; i < slot.items.size(); ++i) {
                    if (slot.items[i].stickyDefault && entryMatchesState(slot.items[i], st)) {
                        slot.activeItem = i;
                        break;
                    }
                }
            }
        }
        cachedState = st;

        std::ostringstream key;
        key << selectedCustomSlot << '|' << st.activeCommand << '|' << st.arrowPreset << '|' << st.activeColor << '|'
            << st.canUndo << '|' << st.canRedo << '|'
            << st.partialChargePlacement << '|' << st.radicalPlacing << '|' << st.ringPlacing << '|'
            << st.patternPlacing << '|' << st.patternShape << '|'
            << st.modalOverride << '|' << st.modelBlocksDrawing << '|' << studio_ui::skinRevision() << '|'
            << studio_i18n::current() << '|' << openFlyoutSlot << '|' << colorPickerOpen << '|'
            << flyoutPatternMode << '|' << flyoutPatternCategory;
        for (const auto& slot : slots) key << '|' << slot.activeItem;
        std::string nextKey = key.str();
        if (force || nextKey != lastSyncKey) {
            lastSyncKey = std::move(nextKey);
            refresh();
            if (onStateSynced) onStateSynced(cachedState, force);
        }
    }

    void refresh(bool force = false) {
        if (force) lastSyncKey.clear();
        if (hwnd && IsWindow(hwnd)) InvalidateRect(hwnd, nullptr, FALSE);
        if (flyout && IsWindowVisible(flyout)) updateFlyoutVisual();
    }

    bool flyoutOpen() const {
        return flyout && IsWindow(flyout) && IsWindowVisible(flyout) && openFlyoutSlot >= 0;
    }

    void hideTip() {
        if (hwnd) KillTimer(hwnd, kTipTimer);
        if (tip && IsWindow(tip)) {
            TOOLINFOW info = {};
            info.cbSize = sizeof(info);
            info.hwnd = hwnd;
            info.uId = 1;
            SendMessageW(tip, TTM_TRACKACTIVATE, FALSE, (LPARAM)&info);
        }
    }

    void showTipForSlot(int index) {
        if (!hwnd || index < 0 || size_t(index) >= slots.size() || flyoutOpen()) return;
        const auto& slot = slots[size_t(index)];
        if (!slot.visible) return;
        Button btn = slot.current().toButton();
        if (slot.isArrowGroup) {
            if (const auto* preset = arrows::presetById(cachedState.arrowPreset)) {
                btn.label = U(arrowLabel(*preset));
                btn.cmd = preset->sourceCommand;
            }
        }
        std::wstring wide;
        if (slot.isColorSlot) {
            wide = studio_i18n::tr(L"颜色");
        } else {
            std::string body = onToolTip ? onToolTip(btn, slot.isFlyout) : btn.label;
            if (body.empty()) body = btn.label;
            wide = studio_i18n::tr(W(body));
            if (slot.isFlyout) {
                wide += L"\n";
                wide += flyoutHintText();
            }
        }
        tipText = wide;

        if (!tip) {
            tip = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, TOOLTIPS_CLASSW, nullptr,
                WS_POPUP | TTS_NOPREFIX, 0, 0, 0, 0, hwnd, nullptr, GetModuleHandleW(nullptr), nullptr);
            if (!tip) return;
            TOOLINFOW info = {};
            info.cbSize = sizeof(info);
            info.uFlags = TTF_TRACK | TTF_ABSOLUTE | TTF_TRANSPARENT;
            info.hwnd = hwnd;
            info.uId = 1;
            info.lpszText = (LPWSTR)tipText.c_str();
            SendMessageW(tip, TTM_ADDTOOLW, 0, (LPARAM)&info);
        }
        UINT dpi = GetDpiForWindow(hwnd);
        if (!dpi) dpi = 96;
        if (!tipFont || tipFontDpi != dpi) {
            NONCLIENTMETRICSW metrics = {};
            metrics.cbSize = sizeof(metrics);
            SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0, dpi);
            LOGFONTW lf = metrics.lfStatusFont;
            if (!tipFont) {
                if (auto native = (HFONT)SendMessageW(tip, WM_GETFONT, 0, 0)) GetObjectW(native, sizeof(lf), &lf);
            }
            int baseH = std::abs(lf.lfHeight);
            lf.lfHeight = -(baseH + MulDiv(1, dpi, 72));
            lf.lfQuality = CLEARTYPE_QUALITY;
            if (HFONT f = CreateFontIndirectW(&lf)) {
                SendMessageW(tip, WM_SETFONT, (WPARAM)f, TRUE);
                if (tipFont) DeleteObject(tipFont);
                tipFont = f;
                tipFontDpi = dpi;
            }
        }
        SendMessageW(tip, TTM_SETMAXTIPWIDTH, 0, MulDiv(420, dpi, 96));
        TOOLINFOW info = {};
        info.cbSize = sizeof(info);
        info.hwnd = hwnd;
        info.uId = 1;
        info.lpszText = (LPWSTR)tipText.c_str();
        SendMessageW(tip, TTM_UPDATETIPTEXTW, 0, (LPARAM)&info);
        POINT pt = {int(std::ceil(cardRect.GetRight() * scale)) + int(8 * scale), int(slot.rect.Y * scale)};
        ClientToScreen(hwnd, &pt);
        SendMessageW(tip, TTM_TRACKPOSITION, 0, MAKELPARAM(pt.x, pt.y));
        SendMessageW(tip, TTM_TRACKACTIVATE, TRUE, (LPARAM)&info);
    }

    void layoutRail(float viewW, float viewH) {
        const float cardX = 1.f;
        const float cardW = std::max(34.f, std::min(40.f, viewW - 4.f));
        const float topInset = 8.f;
        const float bottomInset = 8.f;
        const float availH = std::max(80.f, viewH - topInset - bottomInset);

        int dividerCount = 0;
        for (const auto& s : slots) if (s.dividerBefore) ++dividerCount;
        const int n = int(slots.size());

        auto calcHeight = [&](float btn, float gap, float padY, float divExtra) {
            return padY * 2.f + n * btn + std::max(0, n - 1) * gap + dividerCount * divExtra;
        };

        float btnSize = 32.f;
        float gap = 3.f;
        float padY = 6.f;
        float divExtra = 6.f;
        float totalH = calcHeight(btnSize, gap, padY, divExtra);

        scrollable = false;
        upScrollRect = RectF();
        downScrollRect = RectF();

        if (totalH > availH) {
            // Smoothly compact before resorting to scroll arrows.
            const float minBtn = 26.f;
            const float minGap = 1.f;
            const float minPadY = 4.f;
            const float minDivExtra = 4.f;
            const float compactH = calcHeight(minBtn, minGap, minPadY, minDivExtra);
            if (availH >= compactH) {
                float t = (availH - compactH) / std::max(1.f, totalH - compactH);
                btnSize = std::floor(minBtn + (btnSize - minBtn) * t);
                gap = minGap + (gap - minGap) * t;
                padY = minPadY + (padY - minPadY) * t;
                divExtra = minDivExtra + (divExtra - minDivExtra) * t;
                totalH = calcHeight(btnSize, gap, padY, divExtra);
            } else {
                btnSize = minBtn;
                gap = minGap;
                padY = minPadY;
                divExtra = minDivExtra;
                scrollable = true;
                totalH = availH;
            }
        }

        cardRect = RectF(cardX, topInset, cardW, std::min(totalH, availH));
        const float btnX = cardRect.X + (cardRect.Width - btnSize) * 0.5f;

        if (!scrollable) {
            scrollOffset = 0;
            maxScroll = 0;
            float y = cardRect.Y + padY;
            for (int i = 0; i < n; ++i) {
                if (slots[size_t(i)].dividerBefore) y += divExtra;
                slots[size_t(i)].rect = RectF(btnX, y, btnSize, btnSize);
                slots[size_t(i)].visible = true;
                y += btnSize + gap;
            }
        } else {
            const float arrowH = 16.f;
            upScrollRect = RectF(cardRect.X + 2.f, cardRect.Y + 2.f, cardRect.Width - 4.f, arrowH);
            downScrollRect = RectF(cardRect.X + 2.f, cardRect.GetBottom() - arrowH - 2.f, cardRect.Width - 4.f, arrowH);
            const float listTop = upScrollRect.GetBottom() + 2.f;
            const float listBottom = downScrollRect.Y - 2.f;
            const float listH = std::max(btnSize, listBottom - listTop);
            // Compute exact maximum scroll offset where the tail still fits inside listH.
            int computedMax = 0;
            for (int start = n - 1; start >= 0; --start) {
                float used = 0.f;
                for (int j = start; j < n; ++j) {
                    if (j > start && slots[size_t(j)].dividerBefore) used += divExtra;
                    used += btnSize;
                    if (j + 1 < n) used += gap;
                }
                if (used <= listH + 0.5f) computedMax = start;
                else break;
            }
            maxScroll = std::max(0, computedMax);
            scrollOffset = std::max(0, std::min(scrollOffset, maxScroll));

            float y = listTop;
            bool clipped = false;
            for (int i = 0; i < n; ++i) {
                auto& slot = slots[size_t(i)];
                if (i < scrollOffset || clipped) {
                    slot.visible = false;
                    slot.rect = RectF(-10000.f, -10000.f, 1.f, 1.f);
                    continue;
                }
                float nextY = y + ((i > scrollOffset && slot.dividerBefore) ? divExtra : 0.f);
                if (nextY + btnSize > listBottom + 0.5f) {
                    clipped = true;
                    slot.visible = false;
                    slot.rect = RectF(-10000.f, -10000.f, 1.f, 1.f);
                    continue;
                }
                y = nextY;
                slot.rect = RectF(btnX, y, btnSize, btnSize);
                slot.visible = true;
                y += btnSize + gap;
            }
        }
    }

    int maxScrollOffset() const {
        return scrollable ? maxScroll : 0;
    }

    int hitSlot(float x, float y) const {
        for (size_t i = 0; i < slots.size(); ++i) {
            if (slots[i].visible && slots[i].rect.Contains(x, y)) return int(i);
        }
        return -1;
    }

    void drawFlyoutAffordance(Graphics& g, const RectF& r, Color c) const {
        SolidBrush brush(c);
        const float right = r.GetRight() - 2.5f;
        const float bottom = r.GetBottom() - 2.5f;
        const float arm = 4.2f;
        PointF tri[3] = {
            PointF(right, bottom),
            PointF(right - arm, bottom),
            PointF(right, bottom - arm)
        };
        g.FillPolygon(&brush, tri, 3);
    }

    void drawRoundedCard(Graphics& g, const RectF& r, float radius, const RailPalette& pal) const {
        // Subtle 2-layer elevation shadow
        if (pal.shadowOuter.GetA() > 0) {
            GraphicsPath s1;
            studio_ui::roundPath(s1, RectF(r.X, r.Y + 2.f, r.Width, r.Height), radius);
            SolidBrush b1(pal.shadowOuter);
            g.FillPath(&b1, &s1);
        }
        if (pal.shadowInner.GetA() > 0) {
            GraphicsPath s2;
            studio_ui::roundPath(s2, RectF(r.X, r.Y + 1.f, r.Width, r.Height), radius);
            SolidBrush b2(pal.shadowInner);
            g.FillPath(&b2, &s2);
        }
        GraphicsPath card;
        studio_ui::roundPath(card, r, radius);
        SolidBrush fill(pal.surface);
        g.FillPath(&fill, &card);
        Pen border(pal.border, 1.f);
        g.DrawPath(&border, &card);
    }

    void paintRail(Graphics& g, float viewW, float viewH) {
        layoutRail(viewW, viewH);
        const RailPalette pal = palette();
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
        g.Clear(pal.gutter);

        const auto& design=studio_ui::skinColors();
        const bool night=design.style==studio_ui::SkinStyle::Night;
        const bool notebook=design.style==studio_ui::SkinStyle::Paper;
        const bool islands=design.style==studio_ui::SkinStyle::Islands&&!scrollable;
        if(islands){
            // The visible islands use the same tool bounds as the hit test.
            float top=0,bottom=0;
            auto finish=[&]{
                if(bottom>top)drawRoundedCard(g,RectF(cardRect.X,top-3,cardRect.Width,bottom-top+6),15,pal);
            };
            for(const auto& slot:slots)if(slot.visible){
                if(bottom==0||slot.dividerBefore){finish();top=slot.rect.Y;}
                bottom=slot.rect.GetBottom();
            }
            finish();
        }else if(design.style==studio_ui::SkinStyle::Print){
            auto r=cardRect;r.Inflate(-2,-2);studio_ui::round(g,RectF(r.X+2,r.Y+2,r.Width,r.Height),1,design.border);
            studio_ui::round(g,r,1,design.panel);Pen edge(design.border,1);g.DrawRectangle(&edge,r);
        }else if(design.style==studio_ui::SkinStyle::Minimal){
            studio_ui::round(g,cardRect,cardRect.Width*.5f,design.panel);
            GraphicsPath rim;studio_ui::roundPath(rim,cardRect,cardRect.Width*.5f);
            Pen edge(design.border,1);g.DrawPath(&edge,&rim);
        }else if(!night)drawRoundedCard(g,cardRect,notebook?1.5f:10.f,pal);

        // Group dividers between sections
        Pen divPen(pal.divider, 1.f);
        for (size_t i = 0; i < slots.size(); ++i) {
            const auto& slot = slots[i];
            if (!slot.visible || !slot.dividerBefore) continue;
            if (i == 0 || !slots[i - 1].visible) continue;
            float divY = (slots[i - 1].rect.GetBottom() + slot.rect.Y) * 0.5f;
            if(!islands)g.DrawLine(&divPen, cardRect.X + 7.f, divY, cardRect.GetRight() - 7.f, divY);
        }

        // Scroll chevrons when window height is very small
        if (scrollable) {
            int maxOff = maxScrollOffset();
            auto drawChevron = [&](const RectF& r, bool up, bool enabled, bool hot) {
                if (hot && enabled) {
                    GraphicsPath p;
                    studio_ui::roundPath(p, r, 4.f);
                    SolidBrush hb(pal.hoverBg);
                    g.FillPath(&hb, &p);
                }
                Pen pen(enabled ? (hot ? pal.activeIcon : pal.mutedText) : pal.disabledIcon, 1.4f);
                pen.SetStartCap(LineCapRound);
                pen.SetEndCap(LineCapRound);
                pen.SetLineJoin(LineJoinRound);
                float cx = r.X + r.Width * 0.5f;
                float cy = r.Y + r.Height * 0.5f;
                float dy = up ? -2.2f : 2.2f;
                PointF pts[3] = {PointF(cx - 4.f, cy - dy * 0.6f), PointF(cx, cy + dy), PointF(cx + 4.f, cy - dy * 0.6f)};
                g.DrawLines(&pen, pts, 3);
            };
            drawChevron(upScrollRect, true, scrollOffset > 0, hoverScroll < 0);
            drawChevron(downScrollRect, false, scrollOffset < maxOff, hoverScroll > 0);
        }

        // Tool buttons
        for (size_t i = 0; i < slots.size(); ++i) {
            const auto& slot = slots[i];
            if (!slot.visible) continue;
            const auto& entry = slot.current();
            const bool enabled = entryEnabled(entry, cachedState);
            const bool active = slotActive(i, cachedState);
            const bool opened = ((openFlyoutSlot == int(i)) && flyoutOpen()) || (slot.isColorSlot && colorPickerOpen);
            const bool hot = (hoverSlot == int(i)) && enabled;
            const bool pressed = (pressedSlot == int(i)) && enabled;

            if(design.style==studio_ui::SkinStyle::Minimal&&!active&&!opened&&!hot&&!pressed){
                auto face=slot.rect;face.Inflate(-1,-1);
                SolidBrush shade(design.soft);Pen rim(design.border,.9f);
                g.FillEllipse(&shade,face);g.DrawEllipse(&rim,face);
            }
            if(active&&(design.style==studio_ui::SkinStyle::Print||design.style==studio_ui::SkinStyle::Minimal)){
                studio_ui::activeTool(g,slot.rect,design);
            }else if (active) {
                GraphicsPath pill;
                studio_ui::roundPath(pill, slot.rect, design.radius(6.f,slot.rect.Height));
                SolidBrush ab(pal.activeBg);
                g.FillPath(&ab, &pill);
                if(night||notebook){
                    studio_ui::round(g,RectF(slot.rect.X-2,slot.rect.Y+3,3.f,slot.rect.Height-6),1.5f,pal.activeIcon);
                }else{
                    Pen ap(pal.activeBorder, 1.f);
                    g.DrawPath(&ap, &pill);
                }
            } else if (opened) {
                GraphicsPath pill;
                studio_ui::roundPath(pill, slot.rect, design.radius(6.f,slot.rect.Height));
                SolidBrush ob(pal.pressedBg);
                g.FillPath(&ob, &pill);
                Pen op(pal.border, 1.f);
                g.DrawPath(&op, &pill);
            } else if (pressed) {
                GraphicsPath pill;
                studio_ui::roundPath(pill, slot.rect, design.radius(6.f,slot.rect.Height));
                SolidBrush pb(pal.pressedBg);
                g.FillPath(&pb, &pill);
            } else if (hot) {
                GraphicsPath pill;
                studio_ui::roundPath(pill, slot.rect, design.radius(6.f,slot.rect.Height));
                SolidBrush hb(pal.hoverBg);
                g.FillPath(&hb, &pill);
            }

            if (hot && !pressed && !opened) {
                GraphicsPath outline;
                studio_ui::roundPath(outline, slot.rect, design.radius(6.f,slot.rect.Height));
                Pen edge(pal.activeIcon, 1.15f);
                g.DrawPath(&edge, &outline);
            }
            const Color glyphColor = !enabled ? pal.disabledIcon : (active || hot) ? pal.activeIcon : pal.icon;
            if (slot.isColorSlot) {
                const float tile = std::min(24.f, std::max(18.f, slot.rect.Width - 6.f));
                RectF tileRect(slot.rect.X + (slot.rect.Width - tile) * 0.5f,
                               slot.rect.Y + (slot.rect.Height - tile) * 0.5f, tile, tile);
                const auto cTheme = studio_ui::ColorPickerTheme::current();
                studio_ui::paintSwatchTile(g, tileRect, cachedState.activeColor, opened, false, false, cTheme);
            } else if (slot.isCustomizeSlot) {
                const float side = std::min(19.f, std::max(14.f, slot.rect.Width - 10.f));
                RectF glyph(slot.rect.X + (slot.rect.Width - side) * 0.5f,
                            slot.rect.Y + (slot.rect.Height - side) * 0.5f, side, side);
                auto st = g.Save();
                g.TranslateTransform(glyph.X, glyph.Y);
                g.ScaleTransform(glyph.Width / 28.f, glyph.Height / 28.f);
                GraphicsPath box;
                studio_ui::roundPath(box, RectF(4.f, 4.f, 20.f, 20.f), 5.f);
                Pen dash(glyphColor, 1.5f);
                dash.SetDashStyle(DashStyleDash);
                g.DrawPath(&dash, &box);
                Pen plusPen(glyphColor, 1.8f);
                plusPen.SetStartCap(LineCapRound);
                plusPen.SetEndCap(LineCapRound);
                g.DrawLine(&plusPen, 14.f, 9.5f, 14.f, 18.5f);
                g.DrawLine(&plusPen, 9.5f, 14.f, 18.5f, 14.f);
                g.Restore(st);
            } else if (slot.isArrowGroup || (slot.isCustomSlot && entry.arrowPresetId != 0)) {
                uint32_t displayPreset = slot.isCustomSlot ? entry.arrowPresetId : cachedState.arrowPreset;
                if (!arrows::presetById(displayPreset)) displayPreset = entry.arrowPresetId ? entry.arrowPresetId : 8u;
                const float aw = std::max(14.f, slot.rect.Width - 6.f);
                const float ah = std::min(16.f, slot.rect.Height - 8.f);
                RectF arrowBox(slot.rect.X + (slot.rect.Width - aw) * 0.5f,
                               slot.rect.Y + (slot.rect.Height - ah) * 0.5f, aw, ah);
                arrowPreview(g, displayPreset, arrowBox, glyphColor);
            } else if (slot.isCustomSlot && entry.icon.empty()) {
                std::wstring w = studio_i18n::tr(W(entry.label));
                if (w.size() > 2) w = w.substr(0, 2);
                FontFamily fam(L"Microsoft YaHei UI");
                Font font(&fam, std::max(8.5f, std::min(11.f, slot.rect.Height * 0.34f)), FontStyleRegular, UnitPixel);
                StringFormat fmt;
                fmt.SetAlignment(StringAlignmentCenter);
                fmt.SetLineAlignment(StringAlignmentCenter);
                fmt.SetFormatFlags(StringFormatFlagsNoWrap);
                SolidBrush tb(glyphColor);
                g.DrawString(w.c_str(), -1, &font, slot.rect, &fmt, &tb);
            } else {
                const float side = std::min(18.f, std::max(14.f, slot.rect.Width - 11.f));
                RectF glyph(slot.rect.X + (slot.rect.Width - side) * 0.5f,
                            slot.rect.Y + (slot.rect.Height - side) * 0.5f, side, side);
                const std::string displayIcon = (slot.id == "left.graphics" && cachedState.patternPlacing)
                    ? std::string("shapes") : entry.icon;
                icon(g, displayIcon, glyph, glyphColor);
            }

            if (slot.isFlyout) {
                drawFlyoutAffordance(g, slot.rect, (active || opened || hot) ? pal.activeIcon : pal.affordance);
            }
        }
    }

    void paintTo(HDC targetDc, int widthPx, int heightPx) {
        if (widthPx <= 0 || heightPx <= 0) return;
        Bitmap buffer(widthPx, heightPx, PixelFormat32bppARGB);
        {
            Graphics g(&buffer);
            g.SetPageUnit(UnitPixel);
            g.ScaleTransform(scale, scale);
            paintRail(g, widthPx / scale, heightPx / scale);
        }
        Graphics dest(targetDc);
        dest.SetPageUnit(UnitPixel);
        dest.DrawImage(&buffer, Rect(0, 0, widthPx, heightPx), 0, 0, widthPx, heightPx, UnitPixel);
    }

    void executeSlotDefault(int index) {
        if (index < 0 || size_t(index) >= slots.size()) return;
        const auto& slot = slots[size_t(index)];
        const auto& entry = slot.current();
        if (!entryEnabled(entry, cachedState)) return;
        if (slot.isCustomizeSlot) {
            if (flyoutOpen()) closeFlyout(false);
            if (onCustomize) onCustomize();
            return;
        }
        if (slot.isCustomSlot || entry.cmd.compare(0, 6, "choose") == 0 || slot.isArrowGroup)
            selectedCustomSlot = slot.isCustomSlot ? index : -1;
        if (slot.isCustomSlot && entry.arrowPresetId != 0) {
            if (onChooseArrow) onChooseArrow(entry.arrowPresetId);
            syncFromHost(true);
            return;
        }
        if (slot.isColorSlot) {
            if (flyoutOpen()) closeFlyout(false);
            RECT anchorScreen = {};
            if (hwnd && IsWindow(hwnd)) {
                POINT tl = {int(std::floor(slot.rect.X * scale)), int(std::floor(slot.rect.Y * scale))};
                POINT br = {int(std::ceil(slot.rect.GetRight() * scale)), int(std::ceil(slot.rect.GetBottom() * scale))};
                POINT cardRight = {int(std::ceil(cardRect.GetRight() * scale)), 0};
                ClientToScreen(hwnd, &tl);
                ClientToScreen(hwnd, &br);
                ClientToScreen(hwnd, &cardRight);
                anchorScreen = {tl.x, tl.y, std::max(br.x, cardRight.x), br.y};
            }
            RECT clampScreen = queryCanvasRect ? queryCanvasRect() : RECT{};
            colorPickerOpen = true;
            refresh();
            if (onColorSlotClick) onColorSlotClick(entry.toButton(), anchorScreen, clampScreen);
            else if (onExecute) onExecute(entry.toButton());
            colorPickerOpen = false;
            if (!studio_ui::colorPopoverTestDriver()) lastColorCloseTick = GetTickCount64();
            syncFromHost(true);
            return;
        }
        if (slot.isArrowGroup) {
            if (onExecute) {
                Button b("left.arrowTool", entry.label, "arrow", "@arrowTool");
                onExecute(b);
            }
        } else {
            if (onExecute) onExecute(entry.toButton());
        }
        syncFromHost(true);
    }

    void executeFlyoutItem(int slotIndex, int itemIndex) {
        if (slotIndex < 0 || size_t(slotIndex) >= slots.size()) return;
        auto& slot = slots[size_t(slotIndex)];
        if (itemIndex < 0 || size_t(itemIndex) >= slot.items.size()) return;
        const auto& entry = slot.items[size_t(itemIndex)];
        if (!entryEnabled(entry, cachedState)) return;

        if (entry.cmd == "@shapes" && onInsertAutoShape) {
            enterPatternCatalog();
            return;
        }

        selectedCustomSlot = -1;
        if (entry.stickyDefault) slot.activeItem = size_t(itemIndex);
        closeFlyout(false);

        if (slot.isArrowGroup && entry.arrowPresetId) {
            if (onChooseArrow) onChooseArrow(entry.arrowPresetId);
        } else {
            if (onExecute) onExecute(entry.toButton());
        }
        syncFromHost(true);
    }

    void enterPatternCatalog() {
        if (openFlyoutSlot < 0 || size_t(openFlyoutSlot) >= slots.size()) return;
        if (patternCategories.empty()) buildPatternCategories();
        if (patternCategories.empty()) return;

        flyoutPatternMode = true;
        flyoutBackHot = false;
        flyoutPatternHoverCategory = -1;
        flyoutHoverItem = -1;
        flyoutPatternFocusZone = 1;

        int targetCat = std::max(0, std::min(flyoutPatternCategory, int(patternCategories.size()) - 1));
        int targetItem = 0;
        if (cachedState.patternPlacing && cachedState.patternShape >= 0) {
            findPatternShapeLocation(size_t(cachedState.patternShape), targetCat, targetItem);
        }
        flyoutPatternCategory = targetCat;
        flyoutFocusItem = targetItem;

        layoutFlyout(openFlyoutSlot);
        positionFlyout(openFlyoutSlot, false);
        refresh();
    }

    void leavePatternCatalog() {
        if (!flyoutPatternMode || openFlyoutSlot < 0 || size_t(openFlyoutSlot) >= slots.size()) return;
        flyoutPatternMode = false;
        flyoutBackHot = false;
        flyoutPatternHoverCategory = -1;
        flyoutHoverItem = -1;
        flyoutPatternFocusZone = 1;

        const auto& slot = slots[size_t(openFlyoutSlot)];
        flyoutFocusItem = int(slot.activeItem);
        for (size_t i = 0; i < slot.items.size(); ++i) {
            if (slot.items[i].cmd == "@shapes") {
                flyoutFocusItem = int(i);
                break;
            }
        }

        layoutFlyout(openFlyoutSlot);
        positionFlyout(openFlyoutSlot, false);
        refresh();
    }

    void selectPatternCategory(int categoryIndex, bool keepFocusZone = false) {
        if (!flyoutPatternMode || patternCategories.empty() || openFlyoutSlot < 0) return;
        int clamped = std::max(0, std::min(categoryIndex, int(patternCategories.size()) - 1));
        flyoutPatternCategory = clamped;
        flyoutHoverItem = -1;
        if (!keepFocusZone) flyoutPatternFocusZone = 1;
        flyoutFocusItem = 0;
        layoutFlyout(openFlyoutSlot);
        positionFlyout(openFlyoutSlot, false);
        refresh();
    }

    void executePatternShape(int itemIndex) {
        if (!flyoutPatternMode || itemIndex < 0 || size_t(itemIndex) >= flyoutPatternShapeIndices.size()) return;
        const size_t catalogIndex = flyoutPatternShapeIndices[size_t(itemIndex)];
        closeFlyout(false);
        if (onInsertAutoShape) onInsertAutoShape(catalogIndex);
        syncFromHost(true);
    }

    void layoutFlyout(int slotIndex) {
        flyoutItemRects.clear();
        flyoutCategoryRects.clear();
        flyoutPatternShapeIndices.clear();
        flyoutBackRect = RectF();
        if (slotIndex < 0 || size_t(slotIndex) >= slots.size()) return;

        const float pad = 8.f;
        const float colGap = 4.f;
        const float rowGap = 3.f;
        flyoutHeaderH = 26.f;

        if (flyoutPatternMode) {
            if (patternCategories.empty()) buildPatternCategories();
            if (patternCategories.empty()) return;
            flyoutPatternCategory = std::max(0, std::min(flyoutPatternCategory, int(patternCategories.size()) - 1));

            flyoutCols = 2;
            flyoutCellW = 132.f;
            flyoutCellH = 28.f;
            const float contentW = flyoutCols * flyoutCellW + std::max(0, flyoutCols - 1) * colGap;
            flyoutCardW = pad * 2.f + contentW;

            const float cardLeft = flyoutShadowPad();
            const float cardTop = flyoutShadowPad();
            const float backW = std::max(46.f, uiTextWidth("返回", 10.5f) + 22.f);
            flyoutBackRect = RectF(cardLeft + pad, cardTop + pad - 2.f, backW, 22.f);

            const float ruleY = cardTop + pad + flyoutHeaderH - 1.f;
            const float catStartX = cardLeft + pad;
            const float catMaxX = cardLeft + pad + contentW;
            const float catPillH = 22.f;
            const float catGap = 4.f;
            float cx = catStartX;
            float cy = ruleY + 6.f;
            for (const auto& cat : patternCategories) {
                float pillW = std::min(contentW, std::max(44.f, uiTextWidth(cat.name, 10.5f) + 14.f));
                if (cx > catStartX && cx + pillW > catMaxX + 0.5f) {
                    cx = catStartX;
                    cy += catPillH + catGap;
                }
                flyoutCategoryRects.push_back(RectF(cx, cy, pillW, catPillH));
                cx += pillW + catGap;
            }
            const float gridTop = cy + catPillH + 6.f;

            int maxRows = 1;
            for (const auto& cat : patternCategories) {
                int r = int((cat.shapeIndices.size() + size_t(flyoutCols) - 1) / size_t(flyoutCols));
                if (r > maxRows) maxRows = r;
            }
            const float gridH = maxRows * flyoutCellH + std::max(0, maxRows - 1) * rowGap;
            flyoutCardH = (gridTop - cardTop) + gridH + pad;

            flyoutPatternShapeIndices = patternCategories[size_t(flyoutPatternCategory)].shapeIndices;
            for (size_t i = 0; i < flyoutPatternShapeIndices.size(); ++i) {
                int col = int(i) % flyoutCols;
                int row = int(i) / flyoutCols;
                float x = cardLeft + pad + col * (flyoutCellW + colGap);
                float y = gridTop + row * (flyoutCellH + rowGap);
                flyoutItemRects.push_back(RectF(x, y, flyoutCellW, flyoutCellH));
            }
            return;
        }

        const auto& slot = slots[size_t(slotIndex)];
        const size_t count = slot.items.size();
        flyoutCols = (count <= 4) ? 1 : 2;
        flyoutCellW = slot.isArrowGroup ? 148.f : 114.f;
        flyoutCellH = slot.isArrowGroup ? 30.f : 28.f;
        const int rows = int((count + size_t(flyoutCols) - 1) / size_t(flyoutCols));

        flyoutCardW = pad * 2.f + flyoutCols * flyoutCellW + std::max(0, flyoutCols - 1) * colGap;
        flyoutCardH = pad + flyoutHeaderH + 4.f + rows * flyoutCellH + std::max(0, rows - 1) * rowGap + pad;

        for (size_t i = 0; i < count; ++i) {
            int col = int(i) % flyoutCols;
            int row = int(i) / flyoutCols;
            float x = flyoutShadowPad() + pad + col * (flyoutCellW + colGap);
            float y = flyoutShadowPad() + pad + flyoutHeaderH + 4.f + row * (flyoutCellH + rowGap);
            flyoutItemRects.push_back(RectF(x, y, flyoutCellW, flyoutCellH));
        }
    }

    void paintFlyoutContent(Graphics& g) {
        if (openFlyoutSlot < 0 || size_t(openFlyoutSlot) >= slots.size()) return;
        const auto& slot = slots[size_t(openFlyoutSlot)];
        const RailPalette pal = palette();
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
        g.Clear(Color(0, 0, 0, 0));

        const RectF card(flyoutShadowPad(), flyoutShadowPad(), flyoutCardW, flyoutCardH);
        // Multi-layer soft elevation shadow around popover
        for (int pass = 0; pass < 3; ++pass) {
            float expand = float(3 - pass);
            float dy = float(2 + (2 - pass));
            BYTE alpha = pal.dark ? BYTE(22 + pass * 16) : BYTE(7 + pass * 5);
            GraphicsPath sp;
            studio_ui::roundPath(sp, RectF(card.X - expand * 0.5f, card.Y + dy, card.Width + expand, card.Height), 10.f + expand * 0.4f);
            SolidBrush sb(Color(alpha, 15, 23, 42));
            g.FillPath(&sb, &sp);
        }

        GraphicsPath cardPath;
        studio_ui::roundPath(cardPath, card, 10.f);
        SolidBrush surfaceBrush(pal.surface);
        g.FillPath(&surfaceBrush, &cardPath);
        Pen borderPen(pal.border, 1.f);
        g.DrawPath(&borderPen, &cardPath);

        const float pad = 8.f;
        Pen headerRule(pal.divider, 1.f);
        const float ruleY = card.Y + pad + flyoutHeaderH - 1.f;

        if (flyoutPatternMode) {
            // Back button + title header
            const bool backFocused = (flyoutPatternFocusZone == -1);
            if (backFocused) {
                GraphicsPath bp;
                studio_ui::roundPath(bp, flyoutBackRect, 5.f);
                SolidBrush ab(pal.activeBg);
                g.FillPath(&ab, &bp);
                Pen ap(pal.activeBorder, 1.f);
                g.DrawPath(&ap, &bp);
            } else if (flyoutBackHot) {
                GraphicsPath bp;
                studio_ui::roundPath(bp, flyoutBackRect, 5.f);
                SolidBrush hb(pal.hoverBg);
                g.FillPath(&hb, &bp);
            }
            const Color backFg = (backFocused || flyoutBackHot) ? pal.activeIcon : pal.icon;
            {
                Pen chev(backFg, 1.45f);
                chev.SetStartCap(LineCapRound);
                chev.SetEndCap(LineCapRound);
                chev.SetLineJoin(LineJoinRound);
                const float cx = flyoutBackRect.X + 9.5f;
                const float cy = flyoutBackRect.Y + flyoutBackRect.Height * 0.5f;
                PointF pts[3] = {PointF(cx + 2.5f, cy - 3.8f), PointF(cx - 1.5f, cy), PointF(cx + 2.5f, cy + 3.8f)};
                g.DrawLines(&chev, pts, 3);
            }
            txt(g, "返回", RectF(flyoutBackRect.X + 16.f, flyoutBackRect.Y, flyoutBackRect.Width - 20.f, flyoutBackRect.Height),
                10.5f, backFg, backFocused, false);
            txt(g, "插入图案",
                RectF(flyoutBackRect.GetRight() + 8.f, card.Y + pad - 2.f,
                      std::max(20.f, card.GetRight() - pad - flyoutBackRect.GetRight() - 12.f), flyoutHeaderH - 4.f),
                11.f, pal.mutedText, true, false);
            g.DrawLine(&headerRule, card.X + pad, ruleY, card.GetRight() - pad, ruleY);

            // Category pills
            for (size_t c = 0; c < patternCategories.size() && c < flyoutCategoryRects.size(); ++c) {
                const RectF& cr = flyoutCategoryRects[c];
                const bool selected = (int(c) == flyoutPatternCategory);
                const bool catFocused = (flyoutPatternFocusZone == 0 && selected);
                const bool hot = (int(c) == flyoutPatternHoverCategory);
                if (selected) {
                    GraphicsPath cp;
                    studio_ui::roundPath(cp, cr, 5.f);
                    SolidBrush ab(pal.activeBg);
                    g.FillPath(&ab, &cp);
                    Pen ap(catFocused ? pal.activeIcon : pal.activeBorder, catFocused ? 1.25f : 1.f);
                    g.DrawPath(&ap, &cp);
                } else if (hot) {
                    GraphicsPath cp;
                    studio_ui::roundPath(cp, cr, 5.f);
                    SolidBrush hb(pal.hoverBg);
                    g.FillPath(&hb, &cp);
                }
                const Color cfg = selected ? pal.activeIcon : hot ? pal.icon : pal.mutedText;
                txt(g, patternCategories[c].name, cr, 10.5f, cfg, selected, true);
            }

            // Shape items for the active category
            const auto& catalog = presentationCatalog();
            for (size_t i = 0; i < flyoutPatternShapeIndices.size() && i < flyoutItemRects.size(); ++i) {
                const size_t catalogIdx = flyoutPatternShapeIndices[i];
                if (catalogIdx >= catalog.size()) continue;
                const auto& shape = catalog[catalogIdx];
                const RectF& r = flyoutItemRects[i];
                const bool active = cachedState.patternPlacing && cachedState.patternShape == int(catalogIdx);
                const bool hot = (flyoutHoverItem == int(i)) || (flyoutPatternFocusZone == 1 && flyoutFocusItem == int(i));

                if (active) {
                    GraphicsPath pill;
                    studio_ui::roundPath(pill, r, 6.f);
                    SolidBrush ab(pal.activeBg);
                    g.FillPath(&ab, &pill);
                    Pen ap(pal.activeBorder, 1.f);
                    g.DrawPath(&ap, &pill);
                } else if (hot) {
                    GraphicsPath pill;
                    studio_ui::roundPath(pill, r, 6.f);
                    SolidBrush hb(pal.hoverBg);
                    g.FillPath(&hb, &pill);
                }

                const Color fg = active ? pal.activeIcon : pal.icon;
                const Color fillColor = pal.dark
                    ? studio_ui::mix(pal.surface, pal.activeIcon, active ? 0.36 : 0.22)
                    : studio_ui::mix(pal.surface, pal.activeIcon, active ? 0.24 : 0.14);
                const Color strokeColor = (active || hot) ? pal.activeIcon : pal.icon;

                const RectF box(r.X + 7.f, r.Y + (r.Height - 16.f) * 0.5f, 20.f, 16.f);
                if (shape.points.size() >= 3) {
                    std::vector<PointF> pts;
                    pts.reserve(shape.points.size());
                    for (const auto& p : shape.points) {
                        pts.push_back(PointF(box.X + float(p.x) * box.Width, box.Y + float(p.y) * box.Height));
                    }
                    SolidBrush shapeFill(fillColor);
                    Pen shapeStroke(strokeColor, 1.25f);
                    shapeStroke.SetLineJoin(LineJoinRound);
                    g.FillPolygon(&shapeFill, pts.data(), int(pts.size()));
                    g.DrawPolygon(&shapeStroke, pts.data(), int(pts.size()));
                }
                txt(g, shape.title, RectF(r.X + 33.f, r.Y, r.Width - 39.f, r.Height), 11.f, fg, active, false);
            }
            return;
        }

        // Header
        txt(g, slot.groupTitle, RectF(card.X + pad + 4.f, card.Y + pad - 2.f, card.Width - pad * 2.f - 8.f, flyoutHeaderH - 4.f),
            11.f, pal.mutedText, true, false);
        g.DrawLine(&headerRule, card.X + pad, ruleY, card.GetRight() - pad, ruleY);

        // Items
        for (size_t i = 0; i < slot.items.size() && i < flyoutItemRects.size(); ++i) {
            const auto& entry = slot.items[i];
            const RectF& r = flyoutItemRects[i];
            const bool enabled = entryEnabled(entry, cachedState);
            const bool active = slot.isArrowGroup
                ? (entry.arrowPresetId == cachedState.arrowPreset && arrows::presetByCommand(cachedState.activeCommand) != nullptr)
                : entryMatchesState(entry, cachedState);
            const bool isCurrentDefault = (i == slot.activeItem) && entry.stickyDefault;
            const bool hot = (flyoutHoverItem == int(i) || flyoutFocusItem == int(i)) && enabled;
            const bool isSubmenu = (entry.cmd == "@shapes" && onInsertAutoShape);

            if (active) {
                GraphicsPath pill;
                studio_ui::roundPath(pill, r, 6.f);
                SolidBrush ab(pal.activeBg);
                g.FillPath(&ab, &pill);
                Pen ap(pal.activeBorder, 1.f);
                g.DrawPath(&ap, &pill);
            } else if (hot) {
                GraphicsPath pill;
                studio_ui::roundPath(pill, r, 6.f);
                SolidBrush hb(pal.hoverBg);
                g.FillPath(&hb, &pill);
            }

            Color fg = !enabled ? pal.disabledIcon : active ? pal.activeIcon : pal.icon;
            if (slot.isArrowGroup) {
                RectF previewBox(r.X + 6.f, r.Y + 5.f, 38.f, r.Height - 10.f);
                if(entry.cmd=="@branchFlow"){
                    Pen line(fg,1.3f);float x=r.X+25,y=r.Y+12;
                    g.DrawLine(&line,x,y-6,x,y);g.DrawLine(&line,x-12,y,x+12,y);
                    for(int i=-1;i<=1;i++){
                        float a=x+12*i;g.DrawLine(&line,a,y,a,y+10);
                        g.DrawLine(&line,a-3,y+7,a,y+10);g.DrawLine(&line,a+3,y+7,a,y+10);
                    }
                }else arrowPreview(g, entry.arrowPresetId ? entry.arrowPresetId : 8u, previewBox, fg);
                txt(g, entry.label, RectF(r.X + 49.f, r.Y, r.Width - 55.f, r.Height), 11.f, fg, active, false);
            } else {
                const float side = 17.f;
                RectF glyph(r.X + 7.f, r.Y + (r.Height - side) * 0.5f, side, side);
                icon(g, entry.icon, glyph, fg);
                txt(g, entry.label, RectF(r.X + 29.f, r.Y, r.Width - (isSubmenu ? 42.f : 36.f), r.Height), 11.f, fg, active, false);
            }

            if (isSubmenu) {
                Pen chev((active || hot) ? pal.activeIcon : pal.affordance, 1.35f);
                chev.SetStartCap(LineCapRound);
                chev.SetEndCap(LineCapRound);
                chev.SetLineJoin(LineJoinRound);
                const float cx = r.GetRight() - 9.f;
                const float cy = r.Y + r.Height * 0.5f;
                PointF pts[3] = {PointF(cx - 2.2f, cy - 3.4f), PointF(cx + 1.5f, cy), PointF(cx - 2.2f, cy + 3.4f)};
                g.DrawLines(&chev, pts, 3);
            } else if (isCurrentDefault && !active) {
                // Subtle current-default dot when active item in group is not currently the active canvas tool
                SolidBrush dot(pal.affordance);
                g.FillEllipse(&dot, r.GetRight() - 8.f, r.Y + (r.Height - 4.f) * 0.5f, 4.f, 4.f);
            }
        }
    }

    RECT flyoutCardScreenRect() const {
        const int padPx = int(std::round(flyoutShadowPad() * scale));
        const int totalW = std::max(1, int(std::ceil((flyoutCardW + flyoutShadowPad() * 2.f) * scale)));
        const int totalH = std::max(1, int(std::ceil((flyoutCardH + flyoutShadowPad() * 2.f) * scale)));
        const int cardWPx = std::max(1, totalW - padPx * 2);
        const int cardHPx = std::max(1, totalH - padPx * 2);
        return RECT{
            flyoutScreenPos.x + padPx,
            flyoutScreenPos.y + padPx,
            flyoutScreenPos.x + padPx + cardWPx,
            flyoutScreenPos.y + padPx + cardHPx
        };
    }

    void updateFlyoutVisual() {
        if (!flyout || openFlyoutSlot < 0) return;
        const int pxW = std::max(1, int(std::ceil((flyoutCardW + flyoutShadowPad() * 2.f) * scale)));
        const int pxH = std::max(1, int(std::ceil((flyoutCardH + flyoutShadowPad() * 2.f) * scale)));

        HDC screenDC = GetDC(nullptr);
        if (!screenDC) return;
        HDC memDC = CreateCompatibleDC(screenDC);
        BITMAPINFO bmi = {};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = pxW;
        bmi.bmiHeader.biHeight = -pxH; // top-down DIB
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
                paintFlyoutContent(g);
            }
            SIZE size = {pxW, pxH};
            POINT src = {0, 0};
            BLENDFUNCTION blend = {};
            blend.BlendOp = AC_SRC_OVER;
            blend.SourceConstantAlpha = 255;
            blend.AlphaFormat = AC_SRC_ALPHA;
            UpdateLayeredWindow(flyout, screenDC, &flyoutScreenPos, &size, memDC, &src, 0, &blend, ULW_ALPHA);
            SelectObject(memDC, oldBmp);
        }
        if (dib) DeleteObject(dib);
        if (memDC) DeleteDC(memDC);
        ReleaseDC(nullptr, screenDC);
    }

    void positionFlyout(int slotIndex, bool activate) {
        if (!hwnd || !flyout || slotIndex < 0 || size_t(slotIndex) >= slots.size()) return;
        const auto& slot = slots[size_t(slotIndex)];

        const int padPx = int(std::round(flyoutShadowPad() * scale));
        const int totalW = std::max(1, int(std::ceil((flyoutCardW + flyoutShadowPad() * 2.f) * scale)));
        const int totalH = std::max(1, int(std::ceil((flyoutCardH + flyoutShadowPad() * 2.f) * scale)));
        const int cardWPx = std::max(1, totalW - padPx * 2);
        const int cardHPx = std::max(1, totalH - padPx * 2);
        const int marginPx = padPx;

        // Anchor directly beside the rail slot, independent of mouse cursor position.
        POINT anchor = {
            int(std::ceil(cardRect.GetRight() * scale)) + int(std::round(6.f * scale)),
            int(std::floor(slot.rect.Y * scale)) - int(std::round((flyoutHeaderH + 8.f) * scale))
        };
        ClientToScreen(hwnd, &anchor);
        int cardX = anchor.x;
        int cardY = anchor.y;

        RECT canvasRc = {};
        if (queryCanvasRect) canvasRc = queryCanvasRect();
        const bool hasCanvas = (canvasRc.right > canvasRc.left && canvasRc.bottom > canvasRc.top);

        MONITORINFO mi = {};
        mi.cbSize = sizeof(mi);
        const bool hasMonitor = GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &mi) != 0;

        // Keep the flyout inside the drawing surface above the horizontal scrollbar and footer.
        if (hasCanvas) {
            int topLimit = canvasRc.top + marginPx;
            int bottomLimit = canvasRc.bottom - marginPx;
            int rightLimit = canvasRc.right - marginPx;
            if (hasMonitor) {
                topLimit = std::max(topLimit, int(mi.rcWork.top) + marginPx);
                bottomLimit = std::min(bottomLimit, int(mi.rcWork.bottom) - marginPx);
                rightLimit = std::min(rightLimit, int(mi.rcWork.right) - marginPx);
            }
            if (cardY + cardHPx > bottomLimit) {
                cardY = bottomLimit - cardHPx;
            }
            if (cardY < topLimit && (bottomLimit - topLimit) >= cardHPx) {
                cardY = topLimit;
            }
            if (cardX + cardWPx > rightLimit && rightLimit - cardWPx >= canvasRc.left) {
                cardX = rightLimit - cardWPx;
            }
        }

        // Monitor work-area safety clamp
        if (hasMonitor) {
            if (cardX + cardWPx > mi.rcWork.right) {
                POINT leftAnchor = {int(std::floor(cardRect.X * scale)) - int(std::round(6.f * scale)), 0};
                ClientToScreen(hwnd, &leftAnchor);
                cardX = leftAnchor.x - cardWPx;
            }
            if (cardX < mi.rcWork.left) cardX = mi.rcWork.left;
            if (cardY + cardHPx > mi.rcWork.bottom) cardY = mi.rcWork.bottom - cardHPx;
            if (cardY < mi.rcWork.top) cardY = mi.rcWork.top;
        }

        const int x = cardX - padPx;
        const int y = cardY - padPx;
        flyoutScreenPos = {x, y};

        updateFlyoutVisual();
        SetWindowPos(flyout, HWND_TOP, x, y, totalW, totalH, SWP_SHOWWINDOW | (activate ? 0 : SWP_NOACTIVATE));
        if (activate) SetFocus(flyout);
    }

    void openFlyout(int slotIndex) {
        if (!hwnd || slotIndex < 0 || size_t(slotIndex) >= slots.size()) return;
        const auto& slot = slots[size_t(slotIndex)];
        if (!slot.isFlyout || !slot.visible) return;
        hideTip();

        openFlyoutSlot = slotIndex;
        flyoutPatternMode = false;
        flyoutBackHot = false;
        flyoutPatternHoverCategory = -1;
        flyoutPatternFocusZone = 1;
        flyoutHoverItem = -1;
        flyoutFocusItem = int(slot.activeItem);
        layoutFlyout(slotIndex);

        if (!flyout) {
            registerClasses();
            HWND topOwner = GetAncestor(owner ? owner : hwnd, GA_ROOT);
            if (!topOwner) topOwner = owner ? owner : hwnd;
            flyout = CreateWindowExW(
                WS_EX_TOOLWINDOW | WS_EX_LAYERED,
                L"MoleculeStudioLeftFlyout",
                L"",
                WS_POPUP,
                0, 0, 10, 10,
                topOwner,
                nullptr,
                GetModuleHandleW(nullptr),
                this);
            if (!flyout) {
                openFlyoutSlot = -1;
                return;
            }
        }

        positionFlyout(slotIndex, true);
        refresh();
    }

    void closeFlyout(bool restoreCanvasFocus, bool suppressRailClick = false) {
        if (suppressRailClick && openFlyoutSlot >= 0) {
            lastClosedFlyoutSlot = openFlyoutSlot;
            lastFlyoutCloseTick = GetTickCount64();
        }
        bool wasVisible = flyout && IsWindowVisible(flyout);
        openFlyoutSlot = -1;
        flyoutPatternMode = false;
        flyoutBackHot = false;
        flyoutPatternHoverCategory = -1;
        flyoutPatternFocusZone = 1;
        flyoutBackRect = RectF();
        flyoutCategoryRects.clear();
        flyoutPatternShapeIndices.clear();
        flyoutHoverItem = -1;
        flyoutFocusItem = -1;
        if (wasVisible) ShowWindow(flyout, SW_HIDE);
        refresh();
        if (restoreCanvasFocus && onFocusCanvas) onFocusCanvas();
    }

    int hitFlyoutItem(float x, float y) const {
        for (size_t i = 0; i < flyoutItemRects.size(); ++i) {
            if (flyoutItemRects[i].Contains(x, y)) return int(i);
        }
        return -1;
    }

    int hitPatternCategory(float x, float y) const {
        for (size_t i = 0; i < flyoutCategoryRects.size(); ++i) {
            if (flyoutCategoryRects[i].Contains(x, y)) return int(i);
        }
        return -1;
    }

    static LRESULT CALLBACK flyoutProc(HWND h, UINT m, WPARAM w, LPARAM l) {
        auto* self = reinterpret_cast<LeftQuickToolbar*>(GetWindowLongPtrW(h, GWLP_USERDATA));
        if (m == WM_NCCREATE) {
            self = reinterpret_cast<LeftQuickToolbar*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);
            SetWindowLongPtrW(h, GWLP_USERDATA, LONG_PTR(self));
        }
        if (!self) return DefWindowProcW(h, m, w, l);

        switch (m) {
        case WM_ERASEBKGND:
            return 1;
        case WM_ACTIVATE:
            if (LOWORD(w) == WA_INACTIVE && self->openFlyoutSlot >= 0) {
                self->closeFlyout(false, true);
            }
            return 0;
        case WM_CANCELMODE:
            if (self->openFlyoutSlot >= 0) self->closeFlyout(false);
            return 0;
        case WM_MOUSEMOVE: {
            TRACKMOUSEEVENT tme = {sizeof(tme), TME_LEAVE, h, 0};
            TrackMouseEvent(&tme);
            float x = GET_X_LPARAM(l) / self->scale;
            float y = GET_Y_LPARAM(l) / self->scale;
            if (self->flyoutPatternMode) {
                bool nextBack = self->flyoutBackRect.Contains(x, y);
                int nextCat = nextBack ? -1 : self->hitPatternCategory(x, y);
                int nextItem = (!nextBack && nextCat < 0) ? self->hitFlyoutItem(x, y) : -1;
                if (nextBack != self->flyoutBackHot ||
                    nextCat != self->flyoutPatternHoverCategory ||
                    nextItem != self->flyoutHoverItem) {
                    self->flyoutBackHot = nextBack;
                    self->flyoutPatternHoverCategory = nextCat;
                    self->flyoutHoverItem = nextItem;
                    if (nextItem >= 0) {
                        self->flyoutPatternFocusZone = 1;
                        self->flyoutFocusItem = nextItem;
                    }
                    self->updateFlyoutVisual();
                }
                return 0;
            }
            int hit = self->hitFlyoutItem(x, y);
            if (hit != self->flyoutHoverItem) {
                self->flyoutHoverItem = hit;
                if (hit >= 0) self->flyoutFocusItem = hit;
                self->updateFlyoutVisual();
            }
            return 0;
        }
        case WM_MOUSELEAVE:
            if (self->flyoutHoverItem != -1 || self->flyoutBackHot || self->flyoutPatternHoverCategory != -1) {
                self->flyoutHoverItem = -1;
                self->flyoutBackHot = false;
                self->flyoutPatternHoverCategory = -1;
                self->updateFlyoutVisual();
            }
            return 0;
        case WM_LBUTTONDOWN: {
            float x = GET_X_LPARAM(l) / self->scale;
            float y = GET_Y_LPARAM(l) / self->scale;
            const RectF card(flyoutShadowPad(), flyoutShadowPad(), self->flyoutCardW, self->flyoutCardH);
            if (!card.Contains(x, y)) self->closeFlyout(true);
            return 0;
        }
        case WM_LBUTTONUP: {
            float x = GET_X_LPARAM(l) / self->scale;
            float y = GET_Y_LPARAM(l) / self->scale;
            if (self->flyoutPatternMode) {
                if (self->flyoutBackRect.Contains(x, y)) {
                    self->leavePatternCatalog();
                } else {
                    int cat = self->hitPatternCategory(x, y);
                    if (cat >= 0) {
                        self->selectPatternCategory(cat, false);
                    } else {
                        int hit = self->hitFlyoutItem(x, y);
                        if (hit >= 0) {
                            self->executePatternShape(hit);
                        } else {
                            const RectF card(flyoutShadowPad(), flyoutShadowPad(), self->flyoutCardW, self->flyoutCardH);
                            if (!card.Contains(x, y)) self->closeFlyout(true);
                        }
                    }
                }
                return 0;
            }
            int hit = self->hitFlyoutItem(x, y);
            if (hit >= 0) {
                self->executeFlyoutItem(self->openFlyoutSlot, hit);
            } else {
                const RectF card(flyoutShadowPad(), flyoutShadowPad(), self->flyoutCardW, self->flyoutCardH);
                if (!card.Contains(x, y)) self->closeFlyout(true);
            }
            return 0;
        }
        case WM_RBUTTONUP:
            self->closeFlyout(true);
            return 0;
        case WM_KEYDOWN: {
            if (w == VK_ESCAPE) {
                self->closeFlyout(true);
                return 0;
            }
            if (self->openFlyoutSlot < 0 || size_t(self->openFlyoutSlot) >= self->slots.size()) return 0;
            if (self->flyoutPatternMode) {
                const int nCat = int(self->patternCategories.size());
                const int count = int(self->flyoutPatternShapeIndices.size());
                if (w == VK_BACK) {
                    self->leavePatternCatalog();
                    return 0;
                }
                if (w == VK_PRIOR && nCat > 0) {
                    self->selectPatternCategory((self->flyoutPatternCategory - 1 + nCat) % nCat, self->flyoutPatternFocusZone == 0);
                    return 0;
                }
                if (w == VK_NEXT && nCat > 0) {
                    self->selectPatternCategory((self->flyoutPatternCategory + 1) % nCat, self->flyoutPatternFocusZone == 0);
                    return 0;
                }
                if (w == VK_TAB) {
                    const bool reverse = (GetKeyState(VK_SHIFT) < 0);
                    int zone = self->flyoutPatternFocusZone;
                    if (reverse) zone = (zone == -1) ? 1 : (zone - 1);
                    else zone = (zone == 1) ? -1 : (zone + 1);
                    self->flyoutPatternFocusZone = zone;
                    if (zone == 1 && count > 0) {
                        self->flyoutFocusItem = std::max(0, std::min(self->flyoutFocusItem, count - 1));
                    }
                    self->updateFlyoutVisual();
                    return 0;
                }
                if (w == VK_RETURN || w == VK_SPACE) {
                    if (self->flyoutPatternFocusZone == -1) {
                        self->leavePatternCatalog();
                    } else if (self->flyoutPatternFocusZone == 0) {
                        self->flyoutPatternFocusZone = 1;
                        self->flyoutFocusItem = 0;
                        self->updateFlyoutVisual();
                    } else if (count > 0) {
                        int target = (self->flyoutFocusItem >= 0 && self->flyoutFocusItem < count) ? self->flyoutFocusItem : 0;
                        self->executePatternShape(target);
                    }
                    return 0;
                }
                if (self->flyoutPatternFocusZone == -1) {
                    if (w == VK_DOWN || w == VK_RIGHT) {
                        self->flyoutPatternFocusZone = 0;
                        self->updateFlyoutVisual();
                    }
                    return 0;
                }
                if (self->flyoutPatternFocusZone == 0) {
                    if (w == VK_LEFT && nCat > 0) {
                        self->selectPatternCategory((self->flyoutPatternCategory - 1 + nCat) % nCat, true);
                    } else if (w == VK_RIGHT && nCat > 0) {
                        self->selectPatternCategory((self->flyoutPatternCategory + 1) % nCat, true);
                    } else if (w == VK_UP) {
                        self->flyoutPatternFocusZone = -1;
                        self->updateFlyoutVisual();
                    } else if (w == VK_DOWN && count > 0) {
                        self->flyoutPatternFocusZone = 1;
                        self->flyoutFocusItem = 0;
                        self->updateFlyoutVisual();
                    }
                    return 0;
                }
                if (count <= 0) return 0;
                int next = (self->flyoutFocusItem < 0 || self->flyoutFocusItem >= count) ? 0 : self->flyoutFocusItem;
                if (w == VK_LEFT) {
                    next = (next - 1 + count) % count;
                } else if (w == VK_RIGHT) {
                    next = (next + 1) % count;
                } else if (w == VK_UP) {
                    if (next < self->flyoutCols) {
                        self->flyoutPatternFocusZone = 0;
                        self->flyoutHoverItem = -1;
                        self->updateFlyoutVisual();
                        return 0;
                    }
                    next -= self->flyoutCols;
                } else if (w == VK_DOWN) {
                    if (next + self->flyoutCols < count) next += self->flyoutCols;
                    else if (next / self->flyoutCols < (count - 1) / self->flyoutCols) next = count - 1;
                    else next = next % self->flyoutCols;
                } else {
                    return 0;
                }
                if (next != self->flyoutFocusItem) {
                    self->flyoutFocusItem = next;
                    self->flyoutHoverItem = next;
                    self->updateFlyoutVisual();
                }
                return 0;
            }
            const int count = int(self->slots[size_t(self->openFlyoutSlot)].items.size());
            if (count <= 0) return 0;
            if (w == VK_RETURN || w == VK_SPACE) {
                int target = (self->flyoutFocusItem >= 0 && self->flyoutFocusItem < count) ? self->flyoutFocusItem : 0;
                self->executeFlyoutItem(self->openFlyoutSlot, target);
                return 0;
            }
            int next = self->flyoutFocusItem < 0 ? 0 : self->flyoutFocusItem;
            if (w == VK_LEFT) next = (next - 1 + count) % count;
            else if (w == VK_RIGHT) next = (next + 1) % count;
            else if (w == VK_UP) next = (next - self->flyoutCols + count * 2) % count;
            else if (w == VK_DOWN) next = (next + self->flyoutCols) % count;
            else return 0;
            if (next != self->flyoutFocusItem) {
                self->flyoutFocusItem = next;
                self->flyoutHoverItem = next;
                self->updateFlyoutVisual();
            }
            return 0;
        }
        case WM_NCDESTROY:
            self->flyout = nullptr;
            break;
        }
        return DefWindowProcW(h, m, w, l);
    }

    static LRESULT CALLBACK railProc(HWND h, UINT m, WPARAM w, LPARAM l) {
        auto* self = reinterpret_cast<LeftQuickToolbar*>(GetWindowLongPtrW(h, GWLP_USERDATA));
        if (m == WM_NCCREATE) {
            self = reinterpret_cast<LeftQuickToolbar*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);
            SetWindowLongPtrW(h, GWLP_USERDATA, LONG_PTR(self));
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
            self->paintTo(dc, rc.right, rc.bottom);
            EndPaint(h, &ps);
            return 0;
        }
        case WM_SIZE: {
            self->hideTip();
            if (self->flyoutOpen()) self->closeFlyout(false);
            RECT rc;
            GetClientRect(h, &rc);
            if (rc.right > 0 && rc.bottom > 0 && self->scale > 0.f) {
                self->layoutRail(rc.right / self->scale, rc.bottom / self->scale);
            }
            InvalidateRect(h, nullptr, FALSE);
            return 0;
        }
        case WM_MOUSEMOVE: {
            TRACKMOUSEEVENT tme = {sizeof(tme), TME_LEAVE, h, 0};
            TrackMouseEvent(&tme);
            float x = GET_X_LPARAM(l) / self->scale;
            float y = GET_Y_LPARAM(l) / self->scale;

            if (self->holdPending) {
                if (std::abs(x - self->pressPos.X) > 6.f || std::abs(y - self->pressPos.Y) > 6.f) {
                    KillTimer(h, kHoldTimer);
                    self->holdPending = false;
                }
            }

            int nextScroll = 0;
            if (self->scrollable) {
                if (self->upScrollRect.Contains(x, y)) nextScroll = -1;
                else if (self->downScrollRect.Contains(x, y)) nextScroll = 1;
            }
            int nextSlot = nextScroll == 0 ? self->hitSlot(x, y) : -1;
            if (nextSlot != self->hoverSlot || nextScroll != self->hoverScroll) {
                self->hoverSlot = nextSlot;
                self->hoverScroll = nextScroll;
                self->hideTip();
                if (nextSlot >= 0 && !self->flyoutOpen()) {
                    SetTimer(h, kTipTimer, 420, nullptr);
                }
                InvalidateRect(h, nullptr, FALSE);
            }
            return 0;
        }
        case WM_MOUSELEAVE:
            self->hideTip();
            if (self->hoverSlot != -1 || self->hoverScroll != 0) {
                self->hoverSlot = -1;
                self->hoverScroll = 0;
                InvalidateRect(h, nullptr, FALSE);
            }
            return 0;
        case WM_MOUSEWHEEL: {
            if (!self->scrollable) return 0;
            int delta = GET_WHEEL_DELTA_WPARAM(w) > 0 ? -1 : 1;
            int next = std::max(0, std::min(self->maxScrollOffset(), self->scrollOffset + delta));
            if (next != self->scrollOffset) {
                self->scrollOffset = next;
                self->hideTip();
                InvalidateRect(h, nullptr, FALSE);
            }
            return 0;
        }
        case WM_LBUTTONDOWN: {
            float x = GET_X_LPARAM(l) / self->scale;
            float y = GET_Y_LPARAM(l) / self->scale;
            self->hideTip();
            if (self->scrollable) {
                if (self->upScrollRect.Contains(x, y) && self->scrollOffset > 0) {
                    --self->scrollOffset;
                    InvalidateRect(h, nullptr, FALSE);
                    return 0;
                }
                if (self->downScrollRect.Contains(x, y) && self->scrollOffset < self->maxScrollOffset()) {
                    ++self->scrollOffset;
                    InvalidateRect(h, nullptr, FALSE);
                    return 0;
                }
            }
            int hit = self->hitSlot(x, y);
            self->pressedSlot = hit;
            self->pressPos = PointF(x, y);
            self->holdPending = false;
            self->holdFired = false;
            if (hit >= 0) {
                SetCapture(h);
                if (self->slots[size_t(hit)].isFlyout) {
                    self->holdPending = true;
                    SetTimer(h, kHoldTimer, 320, nullptr);
                }
                InvalidateRect(h, nullptr, FALSE);
            }
            return 0;
        }
        case WM_LBUTTONDBLCLK: {
            float x = GET_X_LPARAM(l) / self->scale;
            float y = GET_Y_LPARAM(l) / self->scale;
            if (self->scrollable) {
                if (self->upScrollRect.Contains(x, y) && self->scrollOffset > 0) {
                    --self->scrollOffset;
                    InvalidateRect(h, nullptr, FALSE);
                    return 0;
                }
                if (self->downScrollRect.Contains(x, y) && self->scrollOffset < self->maxScrollOffset()) {
                    ++self->scrollOffset;
                    InvalidateRect(h, nullptr, FALSE);
                    return 0;
                }
            }
            int hit = self->hitSlot(x, y);
            if (hit >= 0 && self->slots[size_t(hit)].isFlyout) {
                KillTimer(h, kHoldTimer);
                self->holdPending = false;
                self->holdFired = true; // Prevent matching WM_LBUTTONUP from executing short click
                self->pressedSlot = -1;
                if (GetCapture() == h) ReleaseCapture();
                self->openFlyout(hit);
                return 0;
            }
            // Direct buttons (such as Undo/Redo) should execute on every rapid click.
            self->pressedSlot = hit;
            self->pressPos = PointF(x, y);
            self->holdPending = false;
            self->holdFired = false;
            if (hit >= 0) {
                SetCapture(h);
                InvalidateRect(h, nullptr, FALSE);
            }
            return 0;
        }
        case WM_LBUTTONUP: {
            KillTimer(h, kHoldTimer);
            bool wasHold = self->holdFired;
            int pressed = self->pressedSlot;
            self->holdPending = false;
            self->holdFired = false;
            self->pressedSlot = -1;
            if (GetCapture() == h) ReleaseCapture();
            InvalidateRect(h, nullptr, FALSE);
            if (wasHold) return 0;

            float x = GET_X_LPARAM(l) / self->scale;
            float y = GET_Y_LPARAM(l) / self->scale;
            int hit = self->hitSlot(x, y);
            if (hit >= 0 && hit == pressed) {
                // If clicking the same flyout button immediately after its flyout dismissed on deactivate,
                // treat it as a clean toggle-close without re-firing unwanted actions.
                if (self->slots[size_t(hit)].isFlyout &&
                    self->lastClosedFlyoutSlot == hit &&
                    GetTickCount64() - self->lastFlyoutCloseTick < 180) {
                    self->lastClosedFlyoutSlot = -1;
                    return 0;
                }
                if (self->slots[size_t(hit)].isColorSlot &&
                    GetTickCount64() - self->lastColorCloseTick < 180) {
                    return 0;
                }
                self->executeSlotDefault(hit);
            }
            return 0;
        }
        case WM_RBUTTONUP: {
            KillTimer(h, kHoldTimer);
            self->holdPending = false;
            self->holdFired = false;
            self->pressedSlot = -1;
            if (GetCapture() == h) ReleaseCapture();
            float x = GET_X_LPARAM(l) / self->scale;
            float y = GET_Y_LPARAM(l) / self->scale;
            int hit = self->hitSlot(x, y);
            if (hit >= 0 && self->slots[size_t(hit)].isFlyout) {
                if (self->lastClosedFlyoutSlot == hit &&
                    GetTickCount64() - self->lastFlyoutCloseTick < 220) {
                    self->lastClosedFlyoutSlot = -1;
                    return 0;
                }
                self->openFlyout(hit);
            } else if (hit >= 0 && self->slots[size_t(hit)].isCustomizeSlot) {
                if (self->onCustomize) self->onCustomize();
            } else if (hit >= 0 && self->slots[size_t(hit)].isCustomSlot) {
                POINT pt = {GET_X_LPARAM(l), GET_Y_LPARAM(l)};
                ClientToScreen(h, &pt);
                HMENU menu = CreatePopupMenu();
                AppendMenuW(menu, MF_STRING, 1, L"添加为悬浮按钮");
                AppendMenuW(menu, MF_STRING, 2, L"从侧边栏移除");
                AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
                AppendMenuW(menu, MF_STRING, 3, L"自定义工具栏…");
                int cmd = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, h, nullptr);
                DestroyMenu(menu);
                if (cmd && self->onCustomSlotContext)
                    self->onCustomSlotContext(self->slots[size_t(hit)].customIndex, cmd);
            }
            return 0;
        }
        case WM_CONTEXTMENU:
            return 0;
        case WM_CAPTURECHANGED:
            KillTimer(h, kHoldTimer);
            self->holdPending = false;
            if (self->pressedSlot != -1) {
                self->pressedSlot = -1;
                InvalidateRect(h, nullptr, FALSE);
            }
            return 0;
        case WM_TIMER:
            if (w == kHoldTimer) {
                KillTimer(h, kHoldTimer);
                if (self->holdPending && self->pressedSlot >= 0) {
                    int target = self->pressedSlot;
                    self->holdPending = false;
                    self->holdFired = true;
                    self->pressedSlot = -1;
                    if (GetCapture() == h) ReleaseCapture();
                    self->openFlyout(target);
                }
                return 0;
            }
            if (w == kTipTimer) {
                KillTimer(h, kTipTimer);
                if (self->hoverSlot >= 0) self->showTipForSlot(self->hoverSlot);
                return 0;
            }
            break;
        case WM_NCDESTROY:
            self->hwnd = nullptr;
            break;
        }
        return DefWindowProcW(h, m, w, l);
    }

    static void registerClasses() {
        static bool registered = false;
        if (registered) return;
        HINSTANCE inst = GetModuleHandleW(nullptr);
        WNDCLASSW wc = {};
        wc.style = CS_DBLCLKS;
        wc.lpfnWndProc = railProc;
        wc.hInstance = inst;
        wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
        wc.lpszClassName = L"MoleculeStudioLeftToolbar";
        RegisterClassW(&wc);

        WNDCLASSW fc = {};
        fc.lpfnWndProc = flyoutProc;
        fc.hInstance = inst;
        fc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
        fc.lpszClassName = L"MoleculeStudioLeftFlyout";
        RegisterClassW(&fc);
        registered = true;
    }

    void attach(HWND parent) {
        owner = parent;
        registerClasses();
        hwnd = studio_i18n::createWindowEx(
            0, L"MoleculeStudioLeftToolbar", L"左侧快捷工具栏",
            WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS,
            0, 0, railWindowWidth, 400,
            parent, nullptr, GetModuleHandleW(nullptr), this);
    }

    void destroy() {
        hideTip();
        if (tip) {
            DestroyWindow(tip);
            tip = nullptr;
        }
        if (tipFont) {
            DeleteObject(tipFont);
            tipFont = nullptr;
        }
        if (flyout) {
            DestroyWindow(flyout);
            flyout = nullptr;
        }
        if (hwnd) {
            DestroyWindow(hwnd);
            hwnd = nullptr;
        }
    }
};
