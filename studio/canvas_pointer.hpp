#pragma once
static bool activeToolMotion(App *a, HWND h, Vec2 pixel, uint32_t pointerModifiers, WPARAM wp) {
    auto &s = a->s;
    if (a->placementPreview) {
        a->pointerPixel = pixel;
        a->placementPointer = s.view().toDocument(pixel);
        a->placementUpdatePending = true;
        a->requestGestureFrame();
        return true;
    }
    if (a->transformDragging && !a->perspectiveDragging) {
        a->pointerPixel = pixel;
        a->updateSelectionTransform(pixel, pointerModifiers);
        a->requestGestureFrame();
        return true;
    }
    if (a->draggingRingOrChain()) {
        a->pointerPixel = pixel;
        a->pointerOverCanvas = true;
        a->insertionPreviewPixel = pixel;
        a->insertionPreviewPoint = s.view().toDocument(pixel);
        a->insertionPreviewModifiers = pointerModifiers;
        a->insertionPreviewTool = s.activeIndex;
        a->insertionPreviewPending = true;
        a->requestGestureFrame();
        return true;
    }
    if (a->lockedDrag) {
        if (a->lockDragNotified) {
            if (a->lockDragWithBadge)
                a->showLockBadge();
        } else if (length(pixel - a->lockedDragStart) >= 2) {
            a->lockDragNotified = true;
            a->lockedMoveFeedback();
        }
        return true;
    }
    if (a->flowDrag) {
        a->updateFlowDrag(pixel, (wp & MK_SHIFT) != 0, false);
        return true;
    }
    if (a->repeatDragCaption.valid()) {
        a->updateRepeatCaptionDrag(pixel, false);
        return true;
    }
    if (a->perspectiveDragging) {
        a->pointerPixel = pixel;
        a->updateStructurePerspective(pixel, pointerModifiers);
        return true;
    }
    if (a->virtualBondTool) {
        a->pointerOverCanvas = true;
        a->pointerPixel = pixel;
        TRACKMOUSEEVENT track = {sizeof(track), TME_LEAVE, h, 0};
        TrackMouseEvent(&track);
        a->virtualBondGesture(PointerPhase::Move, s.view().toDocument(pixel));
        a->updateCanvasCursor();
        return true;
    }
    if (a->electronDragAtom != kInvalidObjectId) {
        a->updateElectronMarkerDrag(pixel, false);
        return true;
    }
    if (a->pan && !std::getenv("MOLECULE_STUDIO_PAN_LEGACY")) {
        a->pointerPixel = pixel;
        a->pointerOverCanvas = true;
        auto v = s.view();
        v.center = v.center - (pixel - a->panAt) * v.docPerDevice();
        a->panAt = pixel;
        s.setView(v);
        SetCursor(LoadCursorW(0, MAKEINTRESOURCEW(32646)));
        InvalidateRect(h, 0, FALSE);
        return true;
    }
    if (a->patternPlacing) {
        a->pointerPixel = pixel;
        a->pointerOverCanvas = true;
        if (std::getenv("MOLECULE_STUDIO_PATTERN_LEGACY")) {
            if (a->patternDragging) {
                a->patternEnd = s.view().toDocument(pixel);
                a->updatePatternPreview();
            }
            a->updateCanvasCursor();
            a->invalidate();
            return true;
        }
        // Coalesce high-rate pointer input; placement changes only the canvas.
        if (a->patternDragging) {
            a->patternEnd = s.view().toDocument(pixel);
            a->patternPreviewPending = true;
        }
        SetCursor(a->canvasCursor(32515));
        if (a->patternDragging || a->crosshairs)
            InvalidateRect(h, 0, FALSE);
        return true;
    }
    return false;
}
// Endpoint-only arrows can use the latest point after crossing the drag threshold.
// Mechanism arrows and free arcs consume a trace. Existing handles keep their edit semantics.
static bool needsArrowSample(const arrows::ArrowTool &arrow) {
    const auto &state = arrow.state();
    return !state.moved || state.target != kInvalidObjectId || state.pending.mechanism ||
           arrow.presetId() == 58;
}

static bool drawingMotion(App *a, HWND h, Vec2 pixel, uint32_t pointerModifiers) {
    auto &s = a->s;
    if (a->down && a->fastMarquee()) {
        a->invalidateMarquee(pixel);
        a->pointerPixel = pixel;
        a->error(s.gesture(PointerPhase::Move, s.view().toDocument(pixel), pointerModifiers));
        SetCursor(a->canvasCursor(32512));
        a->paintIfOverdue();
        return true;
    }
    if (a->down && s.objectDragActive() && !a->cloneDragging && !std::getenv("MOLECULE_STUDIO_MOVE_LEGACY")) {
        a->pointerPixel = pixel;
        a->movePreviewPoint = s.view().toDocument(pixel);
        a->movePreviewModifiers = pointerModifiers;
        a->movePreviewPending = true;
        SetCursor(LoadCursorW(0, MAKEINTRESOURCEW(32646)));
        a->requestGestureFrame();
        return true;
    }
    if (a->fastGraphicTool() && !a->wrapDragging && !a->transformDragging && !a->tableDragPending &&
        !a->cloneDragging && !a->textPlacing) {
        if (!a->pointerOverCanvas) {
            TRACKMOUSEEVENT track = {sizeof(track), TME_LEAVE, h, 0};
            TrackMouseEvent(&track);
        }
        a->pointerPixel = pixel;
        a->pointerOverCanvas = true;
        a->hover.clear();
        a->repaintHover(a->lastHover);
        a->insertionPreviewPixel = pixel;
        a->insertionPreviewPoint = s.view().toDocument(pixel);
        a->insertionPreviewModifiers = pointerModifiers;
        a->insertionPreviewTool = s.activeIndex;
        a->insertionPreviewPending = true;
        if (a->down)
            if (auto pen = dynamic_cast<arrows::DrawCurveTool *>(s.entries[s.activeIndex].tool.get()))
                pen->sample(a->insertionPreviewPoint);
        auto arrow = dynamic_cast<arrows::ArrowTool *>(s.entries[s.activeIndex].tool.get());
        if (a->down && arrow && needsArrowSample(*arrow)) {
            a->insertionPreviewPending = false;
            a->error(s.gesture(PointerPhase::Move, a->insertionPreviewPoint, pointerModifiers));
            a->updateCanvasCursor();
            a->requestGestureFrame();
            return true;
        }
        if (a->down && s.entries[s.activeIndex].command == "chooseTLCPlateTool") {
            a->requestGestureFrame();
            return true;
        }
        a->updateCanvasCursor();
        InvalidateRect(h, 0, FALSE);
        return true;
    }
    if (a->wrapDragging) {
        a->updateTextWrap(pixel);
        return true;
    }
    if (a->tableDragPending) {
        a->updateTableDrag(pixel, pointerModifiers);
        return true;
    }
    return false;
}
static LRESULT canvasPointerMove(App *a, HWND h, WPARAM wp, LPARAM lp, Vec2 pixel, uint32_t pointerModifiers) {
    App::PointerScope scope(*a);
    auto &s = a->s;
    // Captured gestures have priority over ordinary hover hit testing.
    if (!a->ribbonPinned && a->ribbonVisible)
        a->checkAutoRibbonHide();
    if (!a->down && !a->pan && !(wp & (MK_LBUTTON | MK_MBUTTON | MK_RBUTTON)))
        a->updateNameLinkTip(s.view().toDocument(pixel));
    else if (!a->nameLinkTipText.empty()) {
        a->hideNameLinkTip();
        a->nameLinkTipText.clear();
    }
    if (activeToolMotion(a, h, pixel, pointerModifiers, wp) || drawingMotion(a, h, pixel, pointerModifiers))
        return 0;
    // Generic tools and hover feedback.
    {
        const int previousContext = a->shortcutContext();
        if (!a->pointerOverCanvas) {
            TRACKMOUSEEVENT track = {sizeof(track), TME_LEAVE, h, 0};
            TrackMouseEvent(&track);
        }
        a->selectionCursorReset = false;
        a->pointerOverCanvas = true;
        a->pointerPixel = pixel;
        if (a->crosshairs)
            InvalidateRect(h, nullptr, FALSE);
        if (a->cloneDragging) {
            a->cloneDelta = s.view().toDocument(pixel) - a->clonePress;
            if (pointerModifiers & kModShift) {
                if (std::abs(a->cloneDelta.x) >= std::abs(a->cloneDelta.y))
                    a->cloneDelta.y = 0;
                else
                    a->cloneDelta.x = 0;
            }
            s.ghost.clear();
            a->requestGestureFrame();
            return 0;
        }
        if (a->textPlacing) {
            s.ghost.clear();
            PreviewItem r;
            r.primitive = PreviewPrimitive::Rect;
            r.points = {a->textPress, s.view().toDocument(pixel)};
            r.style.colorRGBA = 0x999999FF;
            s.ghost.add(r);
            a->requestGestureFrame();
            return 0;
        }
        {
            auto old = s.input.hotspot();
            const bool leftButtonHover = !a->hover.empty();
            a->hover.clear();
            if (a->pan) {
                auto v = s.view();
                v.center = v.center - (pixel - a->panAt) * v.docPerDevice();
                a->panAt = pixel;
                s.setView(v);
            } else {
                a->route(interaction::InputKind::PointerMove, lp);
                if (a->down)
                    a->error(s.gesture(PointerPhase::Move, s.view().toDocument(pixel), pointerModifiers));
            }
            const auto current = s.input.hotspot();
            const bool projectionHot = a->projectionCapture(pixel);
            const bool arrowHot = a->arrowHandleAt(pixel, nullptr, pointerModifiers) != kInvalidObjectId;
            // The marker is anchored to the object's geometry, even as the hit point slides along a bond.
            const bool redraw = old.kind != current.kind || old.object != current.object || projectionHot ||
                                a->projectionWasHot || arrowHot || a->arrowHandleWasHot;
            const bool handleFeedback =
                projectionHot || a->projectionWasHot || arrowHot || a->arrowHandleWasHot;
            a->projectionWasHot = projectionHot;
            a->arrowHandleWasHot = arrowHot;
            a->updateCanvasCursor();
            if (leftButtonHover)
                a->repaintHover(a->lastHover);
            if (a->pan || a->down)
                a->requestGestureFrame();
            else {
                if (redraw && (handleFeedback || !a->paintCaptureMove()))
                    InvalidateRect(h, nullptr, FALSE);
                a->paintIfOverdue();
                // Keyboard routing already uses the live target. Refresh its ribbon hints after a sweep.
                if (previousContext != a->shortcutContext())
                    a->deferWorkspaceSync();
            }
            return 0;
        }
    }
}
