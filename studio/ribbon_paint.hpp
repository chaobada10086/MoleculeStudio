#pragma once
void App::paint(Graphics &g, bool chrome, bool statusBar) {
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
    g.ScaleTransform(scale, scale);
    float w = width / scale, hh = height / scale;
    SolidBrush bg(paper);
    g.FillRectangle(&bg, 0.f, 0.f, w, hh);
    if (chrome && isNmrPage()) {
        paintTabBand(g);
        if (showWordmark)
            txt(g, "Molecule Studio", RectF(40, 0, 128, kTitleBandH), 13.5f, ink, true);
        for (auto &button : windowControls) {
            if (hover == button.id) {
                SolidBrush fill(button.id == "windowClose" ? Color(255, 205, 49, 59)
                                                           : studio_ui::skinColors().selected);
                g.FillRectangle(&fill, button.r);
            }
            icon(g, button.id == "windowMax" && IsZoomed(h) ? "windowRestore" : button.icon,
                 RectF(button.r.X + 11, (kTitleBandH - 18.f) * 0.5f, 18, 18),
                 hover == "windowClose" && button.id == "windowClose" ? white : ink);
        }
        return;
    }
    if (chrome) {
        if (g.IsVisible(RectF(0, 0, w, kTitleBandH)))
            paintTabBand(g);
        if (showWordmark)
            txt(g, "Molecule Studio", RectF(40, 0, 128, kTitleBandH), 13.5f, ink, true);
        {
            auto tabClip = g.Save();
            g.SetClip(
                RectF(ribbonTabsLeft, kTabRowY, std::max(0.f, ribbonTabsClipRight - ribbonTabsLeft), kTabRowH));
            for (const auto &tab : ribbonTabs) {
                if (tab.arg == 3 || tab.r.X < -1000.f)
                    continue;
                if (tab.r.GetRight() <= ribbonTabsLeft || tab.r.X >= ribbonTabsClipRight)
                    continue;
                Color activeInk = white;
                if (tab.arg == ribbonTab)
                    activeInk = studio_ui::selectedTab(
                        g, RectF(tab.r.X, tab.r.Y + 3, tab.r.Width, tab.r.Height - 6), studio_ui::skinColors());
                else if (hover == tab.id)
                    studio_ui::pointerTile(g, RectF(tab.r.X, tab.r.Y + 2, tab.r.Width, tab.r.Height - 4));
                txt(g, tab.label, tab.r, 13.f,
                    tab.arg == ribbonTab ? activeInk
                    : hover == tab.id    ? studio_ui::skinColors().strong
                                         : ink,
                    tab.arg == ribbonTab, true);
            }
            g.Restore(tabClip);
            if (ribbonTabsOverflow && ribbonTabScrollLeft.Width > 0.f && ribbonTabScrollRight.Width > 0.f) {
                const float visW = std::max(0.f, ribbonTabsClipRight - ribbonTabsLeft);
                const float maxSc = std::max(0.f, ribbonTabsTotalWidth - visW);
                const bool canL = ribbonTabScroll > 0.5f, canR = ribbonTabScroll < maxSc - 0.5f;
                if (hover == "ribbonTabScrollLeft" && canL)
                    roundbox(g, ribbonTabScrollLeft, 3, studio_ui::skinColors().hover);
                Pen pl(canL ? ink : Color(120, 130, 142, 154), 1.4f);
                float lx = ribbonTabScrollLeft.X + ribbonTabScrollLeft.Width * 0.5f,
                      ly = ribbonTabScrollLeft.Y + ribbonTabScrollLeft.Height * 0.5f;
                g.DrawLine(&pl, lx + 2.f, ly - 3.5f, lx - 2.f, ly);
                g.DrawLine(&pl, lx - 2.f, ly, lx + 2.f, ly + 3.5f);
                if (hover == "ribbonTabScrollRight" && canR)
                    roundbox(g, ribbonTabScrollRight, 3, studio_ui::skinColors().hover);
                Pen pr(canR ? ink : Color(120, 130, 142, 154), 1.4f);
                float rx2 = ribbonTabScrollRight.X + ribbonTabScrollRight.Width * 0.5f,
                      ry2 = ribbonTabScrollRight.Y + ribbonTabScrollRight.Height * 0.5f;
                g.DrawLine(&pr, rx2 - 2.f, ry2 - 3.5f, rx2 + 2.f, ry2);
                g.DrawLine(&pr, rx2 + 2.f, ry2, rx2 - 2.f, ry2 + 3.5f);
            }
            if (aiTabVisible && !modelPanel.hwnd && ribbonTabs[3].r.X >= 0.f) {
                const auto &tab = ribbonTabs[3];
                Color activeInk = white;
                if (tab.arg == ribbonTab)
                    activeInk = studio_ui::selectedTab(
                        g, RectF(tab.r.X, tab.r.Y + 3, tab.r.Width, tab.r.Height - 6), studio_ui::skinColors());
                else if (hover == tab.id)
                    studio_ui::pointerTile(g, RectF(tab.r.X, tab.r.Y + 2, tab.r.Width, tab.r.Height - 4));
                txt(g, tab.label, tab.r, 13.f,
                    tab.arg == ribbonTab ? activeInk
                    : hover == tab.id    ? studio_ui::skinColors().strong
                                         : ink,
                    tab.arg == ribbonTab, true);
            }
        }
        for (auto &button : windowControls) {
            if (hover == button.id) {
                SolidBrush fill(button.id == "windowClose" ? Color(255, 205, 49, 59)
                                                           : studio_ui::skinColors().selected);
                g.FillRectangle(&fill, button.r);
            }
            icon(g, button.id == "windowMax" && IsZoomed(h) ? "windowRestore" : button.icon,
                 RectF(button.r.X + 11, (kTitleBandH - 18.f) * 0.5f, 18, 18),
                 hover == "windowClose" && button.id == "windowClose" ? white : ink);
        }
        for (auto &q : quick) {
            if (q.r.X < -1000.f)
                continue;
            if ((q.id == "ribbonPin" && ribbonPinned) || (q.id == "fixedLength" && s.dragFixedLength)) {
                if (hover == q.id)
                    studio_ui::pointerTile(g, q.r, true);
                else
                    roundbox(g, q.r, 4, studio_ui::skinColors().selected);
                roundbox(g, RectF(q.r.X + 6, q.r.GetBottom() - 2, q.r.Width - 12, 2), 1,
                         studio_ui::skinColors().strong);
            } else if (hover == q.id)
                studio_ui::pointerTile(g, q.r);
            std::string label = q.id == "ribbonSize" ? (ribbonCompact ? "展开" : "收起") : q.label;
            bool accent = (q.id == "ribbonPin" && ribbonPinned) || (q.id == "fixedLength" && s.dragFixedLength);
            txt(g, label, q.r, q.id == "fileMenu" ? 13.f : 12.f,
                hover == q.id ? studio_ui::skinColors().strong : (accent ? teal : ink),
                q.id == "fileMenu" || hover == q.id, true);
        }
        // Selection card: only shown while something is selected, above the
        // tools at the far right.
        if (g.IsVisible(infoRect)) {
            const auto modelValue = modelPanel.hwnd ? modelPanel.measurement() : std::string();
            const bool showCard = !s.selected.empty() || !modelValue.empty();
            RectF card = infoRect;
            bool cardHot =
                showCard && hover == "molecule-info" && (!modelPanel.hwnd || modelPanel.editableMeasurement());
            if (!showCard && workspaceEdit && IsWindowVisible(workspaceEdit)) {
                paintWorkspaceSearchBox(g, card);
            }
            // Prominent selection card: a teal outline, a soft teal wash and a
            // heavier formula/mass pair so the live molecular weight reads at a glance.
            // Hovering brightens the outline/fill and the hand cursor + status hint
            // make the click-to-open calculator discoverable.
            if (showCard) {
                roundbox(g, card, 7, cardHot ? studio_ui::skinColors().strong : studio_ui::skinColors().accent);
                roundbox(g, RectF(card.X + 1, card.Y + 1, card.Width - 2, card.Height - 2), 6,
                         cardHot ? studio_ui::skinColors().strong : studio_ui::skinColors().hover);
                SolidBrush cardAccent(cardHot ? studio_ui::skinColors().strong : teal);
                g.FillRectangle(&cardAccent, card.X + 2, card.Y + 8, 3.f, card.Height - 16.f);
            }
            if (!modelValue.empty()) {
                txt(g, modelValue, card, 15, cardHot ? white : teal, true, true);
            } else if (showCard && info.valid) {
                const auto formula = displayFormula(info.plain);
                const auto mass = info.mass + " g/mol";
                if (card.Width < 160.f) {
                    if (card.Width >= 60.f)
                        txt(g, formula, RectF(card.X + 9, card.Y, card.Width - 14, card.Height), 13,
                            cardHot ? white : teal, true, true);
                } else {
                    float split = std::min(
                        169.f, card.Width - std::min(109.f, std::max(82.f, uiTextWidth(mass, 12.f) + 12.f)));
                    txt(g, formula, RectF(card.X + 10, card.Y, split - 14, card.Height),
                        card.Width < 248.f ? 13.f : 16.f, cardHot ? white : studio_ui::skinColors().strong,
                        true, true);
                    Pen cardDivider(studio_ui::skinColors().border, 1);
                    g.DrawLine(&cardDivider, card.X + split, card.Y + 7, card.X + split,
                               card.Y + card.Height - 7);
                    txt(g, mass, RectF(card.X + split + 4, card.Y, card.Width - split - 8, card.Height),
                        card.Width < 248.f ? 12.f : 13.5f, cardHot ? white : teal, true, true);
                }
            } else if (showCard) {
                txt(g, "计算器", card, 12.5f, cardHot ? white : teal, false, true);
            }
        }
        if (ribbonTab == 2 && !modelPanel.hwnd && ribbonVisible && !ribbonCompact && fontBox &&
            IsWindowVisible(fontBox)) {
            RECT first, last;
            GetWindowRect(fontBox, &first);
            GetWindowRect(colorBox, &last);
            MapWindowPoints(nullptr, h, (POINT *)&first, 2);
            MapWindowPoints(nullptr, h, (POINT *)&last, 2);
            if (first.top / scale < kGroupsTop + 35) {
                auto x = first.left / scale;
                auto width = (last.right - first.left) / scale;
                roundbox(g, RectF(x - 5, kGroupsTop + 4, width + 10, 84), 7, Color::White);
                txt(g, "字体与字号", RectF(x, kGroupsTop + 54, width, 21), 12, muted, false, true);
            }
        }
        if (!ribbonTab && !ribbonCompact && ribbonVisible)
            for (const auto &b : chemistryQuick) {
                if (hover == b.id)
                    studio_ui::pointerTile(g, b.r);
                else
                    roundbox(g, b.r, 4, studio_ui::skinColors().soft);
                txt(g, b.label, b.r, 12, hover == b.id ? studio_ui::skinColors().strong : ink, hover == b.id,
                    true);
            }
        for (auto &gr : visibleGroups()) {
            if (!ribbonVisible || !g.IsVisible(gr.r))
                continue;
            if (ribbonCompact || ribbonIconsOnly || homeAutoCompact) {
                if (gr.r.X < 0)
                    continue;
                paintRibbonGroup(g, gr.r);
                for (auto &b : gr.items) {
                    if (b.r.X < 0 || !g.IsVisible(b.r))
                        continue;
                    if (b.cmd == "@generationArrowStyle") {
                        paintGenerationStyle(g, b);
                        continue;
                    }
                    bool active = (b.cmd == "@continuousText" && textEditor.continuousText) ||
                                          (modelPanel.hwnd && modelPanel.modelSelected(b))
                                      ? true
                                  : allenePlacing ? b.cmd == "@allene"
                                                  : (b.id == "graphics.arrowStyle" ? arrowCommand() : b.cmd) ==
                                                        s.entries[s.activeIndex].command;
                    if (modelPanel.hwnd && modelPanel.interaction != "modelDraw" &&
                        b.cmd.compare(0, 6, "choose") == 0)
                        active = false;
                    if (b.enabled &&
                        (hover == b.id || (b.id == "graphics.arrowStyle" && hover == "graphics.arrowTool")))
                        studio_ui::pointerTile(g, b.r, active);
                    else if (active)
                        studio_ui::activeTool(g, b.r, studio_ui::skinColors());
                    Color c = b.enabled ? (active ? teal : ink) : Color(255, 181, 188, 184);
                    if (!ribbonCompact && ribbonTab == 6 && gr.name == "生成产物") {
                        if (hover != b.id)
                            roundbox(g, b.r, 4, studio_ui::skinColors().soft);
                        icon(g, b.icon, RectF(b.r.X + 4, b.r.Y + 3, 16, 16), teal);
                        txt(g, b.label, RectF(b.r.X + 23, b.r.Y, b.r.Width - 26, b.r.Height), 11, c);
                        continue;
                    }
                    // Hiding captions changes layout, not the tool's drawing scale.
                    const float side = b.iconOnly ? 20.f : 18.f;
                    RectF glyph(b.r.X + (b.r.Width - side) / 2, b.r.Y + (b.r.Height - side) / 2, side, side);
                    if (b.id == "graphics.arrowStyle")
                        arrowPreview(g, arrowPreset, glyph, c);
                    else if (b.id == "graphics.color") {
                        studio_ui::paintSwatchTile(g, glyph, s.graphicsColor, false, false, false,
                                                   studio_ui::ColorPickerTheme::current());
                    } else
                        icon(g, b.icon, glyph, c);
                }
                for (const auto &menu : compactMenus)
                    if (gr.r.IntersectsWith(menu.first)) {
                        if (hover == "more:" + std::to_string(menu.second))
                            studio_ui::pointerTile(g, menu.first);
                        Pen more(teal, 1.5f);
                        float cx = menu.first.X + 11, cy = menu.first.Y + 10;
                        g.DrawLine(&more, cx - 3, cy - 2, cx, cy + 1);
                        g.DrawLine(&more, cx, cy + 1, cx + 3, cy - 2);
                    }
                txt(g, gr.name, RectF(gr.r.X + 3, gr.r.GetBottom() - 17, gr.r.Width - 6, 16), 11,
                    studio_ui::mix(muted, ink, .34), false, true);
                continue;
            }
            paintRibbonGroup(g, gr.r);
            for (auto &b : gr.items) {
                if (!g.IsVisible(b.r) && b.id != "graphics.arrowStyle")
                    continue;
                if (b.cmd == "@generationArrowStyle") {
                    paintGenerationStyle(g, b);
                    continue;
                }
                if (ribbonTab == 3) {
                    bool primary = b.id == "ai.open";
                    if (hover == b.id)
                        studio_ui::pointerTile(g, b.r, false, 7);
                    else
                        roundbox(g, b.r, 8,
                                 primary ? studio_ui::skinColors().hover : studio_ui::skinColors().soft);
                    icon(g, b.icon, RectF(b.r.X + 12, b.r.Y + 10, 20, 20), teal);
                    txt(g, b.label, RectF(b.r.X + 40, b.r.Y + 6, b.r.Width - 48, 26), 13, ink, true);
                    std::string detail = primary            ? "独立窗口 / 画布侧栏"
                                         : b.id == "ai.mcp" ? "复制安装指令与配置"
                                                            : "API、模型与预设提示词";
                    txt(g, detail, RectF(b.r.X + 12, b.r.Y + 36, b.r.Width - 24, 24), 10, muted);
                    continue;
                }
                if (ribbonTab == 7) {
                    bool primary = (b.id == "db.reagents" || b.id == "db.reactions");
                    if (hover == b.id)
                        studio_ui::pointerTile(g, b.r, false, 7);
                    else
                        roundbox(g, b.r, 7,
                                 primary ? studio_ui::skinColors().hover : studio_ui::skinColors().soft);
                    Color ic = hover == b.id || primary ? teal : ink;
                    icon(g, b.icon, RectF(b.r.X + (b.r.Width - 30.f) / 2.f, b.r.Y + 9.f, 30.f, 30.f), ic);
                    txt(g, b.label, RectF(b.r.X + 4.f, b.r.Y + 43.f, b.r.Width - 8.f, 22.f), 12,
                        hover == b.id ? studio_ui::skinColors().strong : ink, primary, true);
                    continue;
                }
                if (b.id == "graphics.width" || b.id == "graphics.color") {
                    paintGraphicFormatControl(g, b);
                    continue;
                }
                if (b.id == "graphics.arrowStyle") {
                    RectF selector = b.r;
                    if (hover == b.id)
                        studio_ui::pointerTile(g, selector);
                    else
                        roundbox(g, selector, 4, studio_ui::skinColors().hover);
                    txt(g, b.label, RectF(selector.X + 6, selector.Y, selector.Width - 22, selector.Height), 11,
                        teal);
                    Pen chevron(teal, 1.4f);
                    float cx = selector.GetRight() - 10, cy = selector.Y + 9;
                    g.DrawLine(&chevron, cx - 3, cy, cx, cy + 3);
                    g.DrawLine(&chevron, cx, cy + 3, cx + 3, cy);
                    {
                        RectF preview = arrowToolPreview;
                        bool active = arrowCommand() == s.entries[s.activeIndex].command;
                        if (hover == "graphics.arrowTool")
                            studio_ui::pointerTile(g, preview, active);
                        else
                            roundbox(g, preview, 5,
                                     active ? studio_ui::skinColors().selected : studio_ui::skinColors().soft);
                        uint32_t rgba = s.graphicsColor;
                        Color color(BYTE(rgba), BYTE(rgba >> 24), BYTE(rgba >> 16), BYTE(rgba >> 8));
                        arrowPreview(g, arrowPreset,
                                     RectF(preview.X + 22, preview.Y + 4, preview.Width - 44, 24), color,
                                     s.graphicsWidth, s.doc.defaultLineWidth());
                        auto preset = arrows::presetById(arrowPreset);
                        std::string label = preset ? U(arrowLabel(*preset)) : "";
                        txt(g, label, RectF(preview.X + 4, preview.Y + 30, preview.Width - 8, 16), 9, muted,
                            false, true);
                    }
                    continue;
                }
                bool selected = (b.cmd == "@continuousText" && textEditor.continuousText) ||
                                (modelPanel.hwnd && modelPanel.modelSelected(b)) ||
                                (allenePlacing     ? b.cmd == "@allene"
                                 : perspectiveTool ? b.cmd == "@perspective"
                                                   : b.cmd == s.entries[s.activeIndex].command) ||
                                (b.cmd == "@autoTextLayout" && chemcompletion::formulaLayout());
                if (modelPanel.hwnd && modelPanel.interaction != "modelDraw" &&
                    b.cmd.compare(0, 6, "choose") == 0)
                    selected = false;
                if (b.enabled && hover == b.id)
                    studio_ui::pointerTile(g, b.r, selected);
                else if (selected)
                    studio_ui::activeTool(g, b.r, studio_ui::skinColors());
                bool addTemplate = b.cmd == "@addCustomTemplate" && b.enabled;
                if (addTemplate && hover != b.id)
                    roundbox(g, b.r, 4, studio_ui::skinColors().soft);
                Color c = b.enabled ? ((selected || addTemplate) ? teal : ink) : Color(255, 181, 188, 184);
                auto preset = arrows::presetByCommand(b.cmd);
                if (ribbonTab == 6 && gr.name == "生成产物") {
                    if (hover != b.id)
                        roundbox(g, b.r, 4,
                                 selected ? studio_ui::skinColors().selected : studio_ui::skinColors().soft);
                    icon(g, b.icon, RectF(b.r.X + 4, b.r.Y + 3, 16, 16), teal);
                    txt(g, b.label, RectF(b.r.X + 23, b.r.Y, b.r.Width - 26, b.r.Height), 11, c);
                    continue;
                }
                if (modelPanel.hwnd && ribbonTab == 2) {
                    const float side = 24.f;
                    icon(g, b.icon, RectF(b.r.X + 6, b.r.Y + (b.r.Height - side) * .5f, side, side), c);
                    txt(g, b.label, RectF(b.r.X + 36, b.r.Y, b.r.Width - 41, b.r.Height), 13, c);
                    continue;
                }
                if (b.iconOnly) {
                    const float side = std::min(20.f, b.r.Height - 2.f);
                    icon(g, b.icon,
                         RectF(b.r.X + (b.r.Width - side) / 2, b.r.Y + (b.r.Height - side) / 2, side, side), c);
                    continue;
                }
                if (ribbonTab == 6 && b.r.Height > 60) {
                    roundbox(g, b.r, 5,
                             hover == b.id ? studio_ui::skinColors().selected : studio_ui::skinColors().soft);
                    icon(g, b.icon, RectF(b.r.X + (b.r.Width - 28) / 2, b.r.Y + 13, 28, 28), teal);
                    txt(g, b.label, RectF(b.r.X + 5, b.r.Y + 48, b.r.Width - 10, 30), 10, c, false, true);
                    continue;
                }
                if ((ribbonTab == 1 && !(graphicsDense && gr.name == "排列与变换")) || ribbonTab == 2 ||
                    ribbonTab == 3 || ribbonTab == 4 || ribbonTab == 5 || ribbonTab == 6 || ribbonTab == 7) {
                    if (preset || b.cmd == "@arrows")
                        arrowPreview(g, preset ? preset->presetId : arrowPreset,
                                     RectF(b.r.X + 3, b.r.Y + (b.r.Height - 16.f) * 0.5f, 24, 16), c);
                    else
                        icon(g, b.icon, RectF(b.r.X + 4, b.r.Y + (b.r.Height - 16.f) * 0.5f, 16, 16), c);
                    txt(g,
                        b.cmd == "@autoTextLayout" ? (chemcompletion::formulaLayout() ? "排版开" : "排版关")
                                                   : b.label,
                        RectF(b.r.X + (ribbonTab == 2 ? 25.f : 28.f), b.r.Y,
                              ribbonTab == 2 ? b.r.Width - 27.f
                                             : b.r.Width - (b.cmd == "chooseTLCPlateTool" ? 38 : 29),
                              b.r.Height),
                        11.5f, c);
                } else {
                    if (preset || b.cmd == "@arrows")
                        arrowPreview(g, preset ? preset->presetId : arrowPreset,
                                     RectF(b.r.X + 2, b.r.Y, b.r.Width - 4, 14), c);
                    else {
                        const float side = ribbonTab == 0 ? (toolKeys(b).empty() ? 18.f : 15.f) : 16.f;
                        icon(g, b.icon, RectF(b.r.X + (b.r.Width - side) / 2, b.r.Y, side, side), c);
                    }
                }
                if (ribbonTab != 2 && (b.id == "chooseArrowTool_Large_Solid" || b.cmd == "@arrows" ||
                                       b.cmd == "chooseTLCPlateTool")) {
                    Pen chevron(c, 1.f);
                    float x = b.r.GetRight() - 5, y = b.r.Y + b.r.Height - 5.f;
                    g.DrawLine(&chevron, x - 2, y, x, y + 2);
                    g.DrawLine(&chevron, x, y + 2, x + 2, y);
                }
                if (ribbonTab != 1 && ribbonTab != 2 && b.cmd.compare(0, 6, "choose") == 0 &&
                    g.IsVisible(b.r)) {
                    const auto &keys = toolHint(b, shortcutContext());
                    if (!toolKeys(b).empty())
                        txt(g,
                            studio_i18n::current() > 1 && keys.badge == "空格" ? std::string("Spc")
                                                                               : keys.badge,
                            RectF(b.r.X, b.r.Y + 12.f, b.r.Width, 10.f), 8.f, b.enabled ? teal : muted, false,
                            true);
                }
            }
            if (gr.items.empty() || gr.items.front().id != "graphics.arrowStyle")
                txt(g, gr.name, RectF(gr.r.X, gr.r.GetBottom() - 17, gr.r.Width, 16), 11,
                    studio_ui::mix(muted, ink, .34), false, true);
        }
    }
    if (unlockFlash > 0 && unlockFlash % 2 == 0 && ribbonTab == 0 && ribbonVisible) {
        for (const auto &group : groups)
            for (const auto &b : group.items)
                if (b.cmd == "@unlockSelection" && b.r.X >= 0) {
                    roundbox(g, b.r, 4, studio_ui::skinColors().strong);
                    icon(g, "unlock",
                         RectF(b.r.X + (b.r.Width - 20) / 2, b.r.Y + (b.r.Height - 20) / 2, 20, 20),
                         Color::White);
                }
    }
    if (statusBar) {
        float y = hh - footerHeight();
        auto button = hintButton();
        auto title = hint(button, true);
        std::replace(title.begin(), title.end(), char(10), char(32));
        const auto &skin = studio_ui::skinColors();
        Color statusInk = ink, statusMuted = muted;
        if (skin.style == studio_ui::SkinStyle::Night) {
            SolidBrush base(skin.rail);
            g.FillRectangle(&base, 0.f, y, w, hh - y);
            statusInk = Color(226, 232, 239);
            statusMuted = Color(160, 187, 213);
            Pen edge(Color(75, 90, 108), 1);
            g.DrawLine(&edge, 0.f, y, w, y);
            roundbox(g, RectF(6, y + 8, 3, 13), 1.5f, studio_ui::mix(white, teal, .45));
        } else if (skin.style == studio_ui::SkinStyle::Minimal) {
            SolidBrush enamel(white);
            g.FillRectangle(&enamel, 0.f, y, w, hh - y);
            Pen edge(skin.border, 1);
            g.DrawLine(&edge, 0.f, y, w, y);
            statusInk = skin.strong;
            statusMuted = Color(82, 102, 134);
        } else if (skin.style == studio_ui::SkinStyle::Print) {
            Pen edge(skin.border, 2);
            g.DrawLine(&edge, 0.f, y, w, y);
            SolidBrush stripe(skin.selected);
            g.FillRectangle(&stripe, 0.f, y + 2, 6.f, hh - y - 2);
        } else if (skin.style == studio_ui::SkinStyle::Paper) {
            Pen rule(skin.border, 1);
            g.DrawLine(&rule, 0.f, y, w, y);
            g.DrawLine(&rule, 0.f, y + 3, w, y + 3);
        }
        Color titleColor = statusInk;
        if (virtualBondTool)
            title = "待成键";
        else if (equivalencePlacement)
            title = "等同符号 ≡";
        else if (partialChargePlacement)
            title = partialChargePlacement < 0 ? "标注 δ−" : "标注 δ+";
        else if (patternPlacing)
            title = "插入图案";
        else if (textEditor.active)
            title = "文字编辑";
        else if (auto nodes = curveNodes())
            title = nodes->unsupported() ? "此图元保留了外部格式，无法编辑节点。"
                    : nodes->selected(s)
                        ? "拖动方块移动节点，拖动圆柄调弯曲；双击线段加点，Delete 删点，Esc 退出。"
                        : "单击一条曲线开始编辑；Esc 退出。";
        else if (!s.valenceWarnings().empty()) {
            const auto &warnings = s.valenceWarnings();
            const auto result = validation::assess(s.doc, *s.doc.atoms().alive(warnings.begin()->first));
            title = "价态超限 · " + std::string(core::elementSymbol(result.element)) + " 的价态为 " +
                    std::to_string(result.used) + "，上限 " + std::to_string(result.limit);
            if (warnings.size() > 1)
                title += " · 共 " + std::to_string(warnings.size()) + " 处";
            titleColor =
                skin.style == studio_ui::SkinStyle::Night ? Color(255, 255, 168, 152) : Color(255, 180, 30, 30);
        }
        if (!modelPanel.hwnd && hover == "molecule-info" && !s.selected.empty())
            title =
                "计算器 · 点击打开" + (info.valid ? "  |  " + info.plain + "  ·  " + info.mass + " g/mol" : "");
        if (modelPanel.hwnd) {
            auto tip = modelPanel.toolTip(hover.empty() ? "@" + modelPanel.interaction : button.cmd);
            if (!tip.empty())
                title = tip;
        }
        const auto stats = s.doc.stats();
        const auto zoom = std::to_string(int(s.view().scale * 100)) + "%";
        const auto counts =
            "原子总数 " + std::to_string(stats.aliveAtoms) + " · 键 " + std::to_string(stats.aliveBonds);
        const float zoomW = std::max(48.f, uiTextWidth(zoom, 12.f) + 8.f);
        const float zoomX = w - zoomW - 12.f;
        const float countsW = uiTextWidth(counts, 12.f) + 8.f;
        const bool showCounts =
            zoomX - countsW > std::min(480.f, std::max(245.f, uiTextWidth(title, 12.f) + 50.f));
        float end = zoomX - 18.f;
        if (showCounts) {
            end -= countsW;
            txt(g, counts, RectF(end, y + 1, countsW, 27), 12.f, statusMuted, false, true);
            Pen divider(studio_ui::skinColors().border, 1.f);
            g.DrawLine(&divider, zoomX - 9.f, y + 7.f, zoomX - 9.f, y + 21.f);
        }
        rawTxt(g, U(studio_i18n::tr(W(title))), RectF(16, y + 1, std::max(1.f, end - 30.f), 27), 12.f,
               titleColor);
        if (skin.style == studio_ui::SkinStyle::Islands)
            roundbox(g, RectF(zoomX - 3, y + 4, zoomW + 6, 21), 10, white);
        txt(g, zoom, RectF(zoomX, y + 1, zoomW, 27), 12.f, statusInk, true, true);
    }
}
