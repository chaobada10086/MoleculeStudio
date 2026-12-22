#pragma once
void App::repaintHover(const std::string &previous) {
    if (previous == hover)
        return;
    auto dirty = [&](const RectF &r) {
        if (r.Width <= 0 || r.Height <= 0)
            return;
        RECT rect = {int(r.X * scale) - 2, int(r.Y * scale) - 2, int(std::ceil(r.GetRight() * scale)) + 2,
                     int(std::ceil(r.GetBottom() * scale)) + 2};
        InvalidateRect(h, &rect, FALSE);
    };
    auto changed = [&](const std::string &id) { return !id.empty() && (id == previous || id == hover); };
    auto buttons = [&](const std::vector<Button> &list) {
        for (const auto &b : list)
            if (changed(b.id))
                dirty(b.r);
    };
    buttons(ribbonTabs);
    buttons(quick);
    buttons(windowControls);
    if (!ribbonTab)
        buttons(chemistryQuick);
    for (const auto &group : visibleGroups())
        buttons(group.items);
    for (const auto &menu : compactMenus)
        if (changed("more:" + std::to_string(menu.second)))
            dirty(menu.first);
    if (changed("molecule-info"))
        dirty(infoRect);
    if (changed("graphics.arrowTool"))
        dirty(arrowToolPreview);
    if (changed("ribbonTabScrollLeft"))
        dirty(ribbonTabScrollLeft);
    if (changed("ribbonTabScrollRight"))
        dirty(ribbonTabScrollRight);
    lastHover = hover;
    // Repaint the highlight immediately. Coalesce the full-width hint while crossing tools.
    if (!SetTimer(h, hoverHintTimer, 65, nullptr))
        invalidateHintBar();
}

void App::invalidateHintBar() {
    RECT footer = {0, height - int(footerHeight() * scale), width, height};
    InvalidateRect(h, &footer, FALSE);
}

static LRESULT ribbonPointerMove(App *a, HWND h, LPARAM lp) {
    App::PointerScope scope(*a);
    TRACKMOUSEEVENT track = {sizeof(track), TME_LEAVE, h, 0};
    TrackMouseEvent(&track);
    float x = GET_X_LPARAM(lp) / a->scale, y = GET_Y_LPARAM(lp) / a->scale;
    float bandHNow = a->tabBandH();
    a->noteTopPointerMove(x, y, false);
    {
        const bool overClear = a->workspaceEdit && IsWindowVisible(a->workspaceEdit) &&
                               a->workspaceClearRect.Width > 0.f && a->workspaceClearRect.Contains(x, y);
        if (overClear != a->workspaceClearHover) {
            a->workspaceClearHover = overClear;
            RECT ir = {int(a->infoRect.X * a->scale) - 2, int(a->infoRect.Y * a->scale) - 2,
                       int(std::ceil(a->infoRect.GetRight() * a->scale)) + 2,
                       int(std::ceil(a->infoRect.GetBottom() * a->scale)) + 2};
            InvalidateRect(h, &ir, FALSE);
        }
    }
    if (a->ringHoldPending && !a->ringButtonAt(x, y) &&
        (std::abs(x - a->ringHoldPoint.x) > 8.f || std::abs(y - a->ringHoldPoint.y) > 8.f)) {
        KillTimer(h, 4);
        a->ringHoldPending = false;
    }
    if (a->arrowHoldPending && !a->arrowButtonAt(x, y) && !a->chairButtonAt(x, y) &&
        (std::abs(x - a->arrowHoldPoint.x) > 8.f || std::abs(y - a->arrowHoldPoint.y) > 8.f)) {
        KillTimer(h, 3);
        a->arrowHoldPending = false;
    }
    auto bandDirty = [&]() {
        if (bandHNow > 0) {
            RECT br = {0, 0, a->width, int(std::ceil(bandHNow * a->scale))};
            InvalidateRect(h, &br, FALSE);
        }
    };
    if (bandHNow > 0 && y < bandHNow && x >= a->host->tabsLeft && x <= a->host->tabsRight) {
        auto bandHit = a->host->hitBand(x, y);
        std::string band = bandHit.kind;
        if (band == "tab" || band == "close")
            band += ":" + std::to_string(bandHit.index);
        if (band != a->hover) {
            a->hideToolTip();
            auto previous = a->hover;
            a->hover = band;
            a->repaintHover(previous);
            if (a->host)
                a->host->hover = band;
            bandDirty();
            KillTimer(h, 2);
            if (a->host)
                a->host->hideTip();
            if (band.rfind("tab:", 0) == 0 || band.rfind("close:", 0) == 0)
                SetTimer(h, 2, 450, 0);
        }
        return 0;
    }
    if (bandHNow > 0 &&
        (a->hover == "plus" || a->hover == "list" || a->hover == "scrollLeft" || a->hover == "scrollRight" ||
         a->hover.rfind("tab:", 0) == 0 || a->hover.rfind("close:", 0) == 0)) {
        a->hover.clear();
        if (a->host)
            a->host->hover.clear();
        bandDirty();
        KillTimer(h, 2);
        if (a->host)
            a->host->hideTip();
    }
    std::string label;
    for (const auto &item : a->compactMenus)
        if (item.first.Contains(x, y))
            label = "more:" + std::to_string(item.second);
    // Keep pointer cost independent of the number of tools in other groups.
    if (a->ribbonVisible) {
        for (const auto &group : a->visibleGroups()) {
            if (!group.r.Contains(x, y))
                continue;
            for (const auto &button : group.items)
                if (button.r.Contains(x, y))
                    label = button.id;
        }
    }
    for (auto &b : a->quick)
        if (b.r.Contains(x, y))
            label = b.id;
    if (!a->ribbonTab)
        for (auto &b : a->chemistryQuick)
            if (b.r.Contains(x, y))
                label = b.id;
    for (auto &b : a->windowControls)
        if (b.r.Contains(x, y))
            label = b.id;
    if (a->ribbonTabsOverflow && a->ribbonTabScrollLeft.Contains(x, y))
        label = "ribbonTabScrollLeft";
    else if (a->ribbonTabsOverflow && a->ribbonTabScrollRight.Contains(x, y))
        label = "ribbonTabScrollRight";
    else
        for (auto &b : a->ribbonTabs) {
            if (b.arg == 3 && !a->aiTabVisible)
                continue;
            if (b.arg != 3 && (x < a->ribbonTabsLeft || x > a->ribbonTabsClipRight))
                continue;
            if (b.r.Contains(x, y))
                label = b.id;
        }
    if (a->infoCardAt(x, y))
        label = "molecule-info";
    if (a->arrowToolPreview.Contains(x, y))
        label = "graphics.arrowTool";
    if (label != a->hover) {
        auto previous = a->hover;
        a->hideToolTip();
        a->hover = label;
        if (!label.empty())
            SetTimer(h, 13, 310, nullptr);
        a->repaintHover(previous);
    }
    return 0;
}
