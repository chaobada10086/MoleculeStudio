#pragma once
void App::requestGestureFrame() {
    InvalidateRect(canvas, nullptr, FALSE);
    paintIfOverdue();
}
void App::paintIfOverdue() {
    // WM_PAINT has lower priority than input. Give it a turn during a sustained sweep.
    if (now() - lastMovePaintMs >= 16)
        UpdateWindow(canvas);
}

// Only replaceable previews are queued. Stroke samples and button-up stay synchronous.
void App::consumePointerPreviews() {
    if (insertionPreviewPending) {
        insertionPreviewPending = false;
        if (s.activeIndex == insertionPreviewTool && (fastGraphicTool() || draggingRingOrChain())) {
            route(interaction::InputKind::PointerMove,
                  MAKELPARAM(int(insertionPreviewPixel.x), int(insertionPreviewPixel.y)));
            if (down)
                error(s.gesture(PointerPhase::Move, insertionPreviewPoint, insertionPreviewModifiers));
            else if (pointerOverCanvas)
                if (auto tool = dynamic_cast<arrows::ArrowTool *>(s.entries[s.activeIndex].tool.get()))
                    tool->hoverPreview(s, insertionPreviewPoint, insertionPreviewModifiers);
        }
    }
    if (placementUpdatePending) {
        placementUpdatePending = false;
        if (placementPreview) {
            double angle = templateDragAngle(placementPointer);
            if (angle != placementPaintedAngle)
                drawTemplateDrag(angle);
        }
    }
    if (patternPreviewPending) {
        patternPreviewPending = false;
        if (patternPlacing && patternDragging)
            updatePatternPreview();
    }
    if (movePreviewPending) {
        movePreviewPending = false;
        if (down && s.objectDragActive())
            error(s.gesture(PointerPhase::Move, movePreviewPoint, movePreviewModifiers));
    }
}
