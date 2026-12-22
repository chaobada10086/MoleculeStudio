#pragma once
void App::benchmark() {
    s.activateCommand("chooseRingTool_Benzene");
    s.gesture(PointerPhase::Down, Vec2(), 0);
    s.gesture(PointerPhase::Up, Vec2(), 0);
    s.activateCommand("chooseSelectionTool_Marquee");
    invalidate();
    UpdateWindow(h);
    UpdateWindow(canvas);
    std::ofstream out(testOut);
    const char *backendName = gl ? gl->name() : "none";
    const char *backendVendor = compatibleRenderer ? "Windows GDI+ (VMware driver compatibility)" :
#ifdef MOLECULE_STUDIO_DX11
                                dx11Renderer
                                    ? "Direct3D 11 (hardware or WARP)"
                                    :
#endif
                                    (gl ? reinterpret_cast<const char *>(glGetString(GL_VENDOR)) : "none");
    out << "renderer=" << backendName << "\nvendor=" << backendVendor << "\nsize=" << width << "x" << height
        << " dpi=" << scale << "\n";
    auto sample = [&](const char *name, HWND target, int count, const std::function<LPARAM(int)> &position,
                      WPARAM keys = 0) {
        UpdateWindow(h);
        UpdateWindow(canvas);
        shellPaints = canvasPaints = 0;
        shellMs = canvasMs = 0;
        auto syncs = workspaceSyncs;
        auto builds = s.rebuilds;
        auto formulas = formulaBuilds;
        auto painted = ribbonPixels;
        auto backgrounds = marqueeBackgroundBuilds;
        auto previews = marqueeFastFrames;
        auto revision = s.serial;
        double start = now();
        int hits = 0;
        for (int i = 0; i < count; ++i) {
            auto before = hover;
            studio_i18n::sendMessage(target, WM_MOUSEMOVE, keys, position(i));
            if (before != hover)
                ++hits;
            UpdateWindow(h);
            UpdateWindow(canvas);
        }
        out << name << " total_ms=" << now() - start << " shell_paints=" << shellPaints
            << " shell_ms=" << shellMs << " canvas_paints=" << canvasPaints << " canvas_ms=" << canvasMs
            << " syncs=" << workspaceSyncs - syncs << " rebuilds=" << s.rebuilds - builds
            << " formulas=" << formulaBuilds - formulas << " changed=" << (s.serial != revision)
            << " backgrounds=" << marqueeBackgroundBuilds - backgrounds
            << " previews=" << marqueeFastFrames - previews
            << " ribbon_pixels=" << ribbonPixels - painted << " hover_changes=" << hits
            << " samples=" << count << "\n";
    };
    auto sweep = [](int i) { return MAKELPARAM(120 + i * 4, 140 + i); };
    sample("hover", canvas, 60, sweep);
    studio_i18n::sendMessage(canvas, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(100, 100));
    sample("drag", canvas, 60, sweep, MK_LBUTTON);
    studio_i18n::sendMessage(canvas, WM_LBUTTONUP, 0, MAKELPARAM(356, 199));
    auto buttonPoint = [&](const Button &b) {
        return MAKELPARAM(int((b.r.X + 4) * scale), int((b.r.Y + 4) * scale));
    };
    // Exercise full refresh requests from an extension during motion.
    auto beforeSync = workspaceSyncs;
    {
        PointerScope scope(*this);
        for (int i = 0; i < 100; ++i)
            invalidate(false);
    }
    out << "deferred during=" << workspaceSyncs-beforeSync;
    SendMessageW(h, WM_TIMER, workspaceTimer, 0);
    out << " after=" << workspaceSyncs-beforeSync << "\n";
    ribbonPinned = true;
    ribbonCompact = false;
    switchTab(0);
    layout();
    sample("toolbar_hover_20", h, 20, [&](int i) { return buttonPoint(groups[0].items[i % 6]); });
    s.activateCommand("chooseRingTool_Benzene");
    shellPaints = canvasPaints = 0;
    shellMs = canvasMs = 0;
    double start = now();
    for (int i = 0; i < 20; ++i) {
        studio_i18n::sendMessage(canvas, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(200 + i * 80, 300));
        studio_i18n::sendMessage(canvas, WM_LBUTTONUP, 0, MAKELPARAM(200 + i * 80, 300));
        UpdateWindow(h);
        UpdateWindow(canvas);
    }
    out << "draw_20_rings total_ms=" << now() - start << " shell_paints=" << shellPaints
        << " shell_ms=" << shellMs << " canvas_paints=" << canvasPaints << " canvas_ms=" << canvasMs << "\n";
    switchTab(2);
    sample("text_buttons_60", h, 60, [&](int i) { return buttonPoint(textGroups.front().items[i % 6]); });
    sample("tabs_60", h, 60, [&](int i) {
        int n = i % 6;
        return buttonPoint(ribbonTabs[n >= 3 ? n + 1 : n]);
    });
}
