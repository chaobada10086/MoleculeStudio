#pragma once
// A pointer sample can request a canvas repaint, never a synchronous refresh of
// all panels. A normal commit consumes the pending refresh immediately. The
// timer also handles tools that finish with mouse leave or loss of capture.
void App::deferWorkspaceSync() {
    if (!h)
        return;
    if (SetTimer(h, workspaceTimer, 100, nullptr))
        syncPending = true;
    else if (!syncPending)
        syncPending = PostMessageW(h, WM_TIMER, workspaceTimer, 0) != FALSE;
}
void App::invalidate(bool redrawCanvas) {
    if (pointerDepth) {
        if (redrawCanvas && canvas)
            InvalidateRect(canvas, nullptr, FALSE);
        deferWorkspaceSync();
        return;
    }
    if (syncPending) {
        KillTimer(h, workspaceTimer);
        syncPending = false;
    }
    // Panning changes only the viewport. Defer tool/title/formula syncing
    // until release, and update scrollbars once per painted frame.
    if (pan && !std::getenv("MOLECULE_STUDIO_PAN_LEGACY")) {
        if (redrawCanvas && canvas)
            InvalidateRect(canvas, 0, FALSE);
        return;
    }
    if (reviewEditor) {
        updateScrollbars();
        syncTextControls();
        if (redrawCanvas && canvas)
            InvalidateRect(canvas, 0, FALSE);
        if (reviewChanged)
            reviewChanged();
        return;
    }
    if ((down && fastGraphicTool()) || fastMarquee() ||
        (down && s.objectDragActive() && !std::getenv("MOLECULE_STUDIO_MOVE_LEGACY"))) {
        if (redrawCanvas)
            InvalidateRect(canvas, 0, FALSE);
        return;
    }

    syncWorkspace();
    if (redrawCanvas && canvas)
        InvalidateRect(canvas, nullptr, FALSE);
}
void App::syncWorkspace() {
    ++workspaceSyncs;
    if (modelPanel.hwnd) {
        modelPanel.refreshViewBar();
        auto cursor = s.history.cursor();
        modelPanel.updateGroups(cursor < panelCursor ? -1 : 0);
        panelCursor = cursor;
        InvalidateRect(modelPanel.hwnd, nullptr, FALSE);
    }
    if (last3DTool != s.activeIndex) {
        last3DTool = s.activeIndex;
        checkEdited3D();
    }
    updateScrollbars();
    auto activeArrow = arrows::presetByCommand(s.entries[s.activeIndex].command);
    if (activeArrow) {
        arrowPreset = activeArrow->family == arrows::ArrowFamily::Arc && activeArrow->presetId != 49 &&
                              activeArrow->presetId != 57
                          ? 58
                          : activeArrow->presetId;
        syncArrowSurfaces();
    }
    for (auto &gr : templateGroups)
        for (auto &b : gr.items)
            if (b.cmd == "@addCustomTemplate")
                b.enabled = !s.selected.empty();
    updateInfo();
    syncTextControls();
    touched();
    std::string title = fileName + (s.dirty ? " *" : "") + "  ·  Molecule Studio 1.1.16.0";
    if (title != lastTitle) {
        lastTitle = title;
        studio_i18n::setWindowText(h, W(title).c_str());
        if (host)
            notifyTitleChanged();
    }
    std::ostringstream key;
    key << s.graphicsWidth << '|' << s.graphicsColor << '|' << ribbonTab << '|' << generationArrowStyle << '|'
        << title << '|' << s.activeIndex << '|' << info.valid << '|' << info.plain << '|' << info.mass << '|'
        << s.selected.empty() << '|' << shortcutContext() << '|' << shortcuts.generation << '|'
        << textEditor.continuousText;
    if (key.str() != lastChrome) {
        lastChrome = key.str();
        RECT r = {0, 0, width, top};
        InvalidateRect(h, &r, FALSE);
    }
    key.str("");
    key << hover << '|' << status << '|' << s.serial << '|' << info.note << '|' << s.view().scale << '|'
        << s.activeIndex << '|' << shortcutContext() << '|' << textEditor.active << '|' << shortcuts.generation;
    if (key.str() != lastStatus) {
        lastStatus = key.str();
        RECT r = {0, height - int(footerHeight() * scale), width, height};
        InvalidateRect(h, &r, FALSE);
    }
    if (hover != lastHover)
        repaintHover(lastHover);
    leftToolbar.syncFromHost();
    syncWorkspaceSearch();
}
