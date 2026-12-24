#include "canvas_scroll_geometry.hpp"
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace {

int g_failures = 0;

void expectEq(const char* name, int actual, int expected) {
    if (actual != expected) {
        std::fprintf(stderr, "FAIL %s: expected %d, got %d\n", name, expected, actual);
        ++g_failures;
    }
}

void expectBool(const char* name, bool actual, bool expected) {
    if (actual != expected) {
        std::fprintf(stderr, "FAIL %s: expected %s, got %s\n",
                     name, expected ? "true" : "false", actual ? "true" : "false");
        ++g_failures;
    }
}

void expectNear(const char* name, float actual, float expected, float eps = 1e-4f) {
    if (std::fabs(actual - expected) > eps) {
        std::fprintf(stderr, "FAIL %s: expected %.4f, got %.4f\n", name, expected, actual);
        ++g_failures;
    }
}

void testNoScrollRange() {
    using namespace studio_ui;
    // Page fills or exceeds range.
    auto full = computeCanvasScrollLayout(14, 400, 0, 99, 100, 0);
    expectEq("no_range.range", full.range, 100);
    expectEq("no_range.limit", full.limit, 0);
    expectEq("no_range.span", full.span, 400);
    expectEq("no_range.travel", full.travel, 0);
    expectEq("no_range.begin", full.begin, 0);
    expectBool("no_range.visible", full.visible(), false);
    expectBool("no_range.draggable", full.draggable(), false);
    expectEq("no_range.pos", canvasScrollPositionAt(full, 120, 10), 0);

    // Inverted min/max clamps range to 1.
    auto inverted = computeCanvasScrollLayout(14, 300, 10, 5, 1, 10);
    expectEq("inverted.range", inverted.range, 1);
    expectEq("inverted.limit", inverted.limit, 0);
    expectBool("inverted.visible", inverted.visible(), false);
}

void testShortTrackAndMinSpan() {
    using namespace studio_ui;
    // Track shorter than 2 * thickness: thumb fills the track, travel is 0.
    auto shortTrack = computeCanvasScrollLayout(16, 24, 0, 999, 100, 200);
    expectEq("short.span", shortTrack.span, 24);
    expectEq("short.travel", shortTrack.travel, 0);
    expectEq("short.begin", shortTrack.begin, 0);
    expectBool("short.visible", shortTrack.visible(), true);
    expectBool("short.draggable", shortTrack.draggable(), false);
    expectEq("short.pos", canvasScrollPositionAt(shortTrack, 12, 6), 0);

    // Zero-length track: invisible and non-draggable.
    auto empty = computeCanvasScrollLayout(14, 0, 0, 999, 100, 0);
    expectEq("empty.span", empty.span, 0);
    expectBool("empty.visible", empty.visible(), false);
    expectBool("empty.draggable", empty.draggable(), false);

    // Very small page relative to range clamps thumb span to 2 * thickness.
    auto minThumb = computeCanvasScrollLayout(14, 600, 0, 9999, 10, 5000);
    expectEq("min_thumb.range", minThumb.range, 10000);
    expectEq("min_thumb.limit", minThumb.limit, 9990);
    expectEq("min_thumb.span", minThumb.span, 28);
    expectEq("min_thumb.travel", minThumb.travel, 572);
    expectEq("min_thumb.begin", minThumb.begin, int(std::round(572.0 * 5000.0 / 9990.0)));
    expectBool("min_thumb.draggable", minThumb.draggable(), true);
}

void testEndpointsAndRounding() {
    using namespace studio_ui;
    // Standard 500 px track, range 1000 (0..999), page 200 -> limit 800, span 100, travel 400.
    auto atStart = computeCanvasScrollLayout(14, 500, 0, 999, 200, 0);
    expectEq("start.span", atStart.span, 100);
    expectEq("start.travel", atStart.travel, 400);
    expectEq("start.begin", atStart.begin, 0);

    auto atEnd = computeCanvasScrollLayout(14, 500, 0, 999, 200, 800);
    expectEq("end.begin", atEnd.begin, 400);

    // Non-zero nMin offset (-500..499, range 1000, page 200, limit 800).
    auto shiftedStart = computeCanvasScrollLayout(14, 500, -500, 499, 200, -500);
    auto shiftedMid = computeCanvasScrollLayout(14, 500, -500, 499, 200, -100);
    auto shiftedEnd = computeCanvasScrollLayout(14, 500, -500, 499, 200, 300);
    expectEq("shifted.start", shiftedStart.begin, 0);
    expectEq("shifted.mid", shiftedMid.begin, 200);
    expectEq("shifted.end", shiftedEnd.begin, 400);

    // Halfway rounding check: length 301, range 3, page 1 -> limit 2, span round(100.33)=100, travel 201.
    // pos=1 -> 201 * 1 / 2 = 100.5 -> std::round -> 101.
    auto half = computeCanvasScrollLayout(14, 301, 0, 2, 1, 1);
    expectEq("half.span", half.span, 100);
    expectEq("half.travel", half.travel, 201);
    expectEq("half.begin", half.begin, 101);
}

void testTrackClickAndOutOfBoundsDrag() {
    using namespace studio_ui;
    // length 500, range 1000, page 200 -> limit 800, span 100, travel 400, pos 400 -> begin 200..299.
    auto mid = computeCanvasScrollLayout(14, 500, 0, 999, 200, 400);
    expectEq("mid.begin", mid.begin, 200);

    // Thumb hit boundaries: [begin, begin + span).
    expectBool("hit.before", mid.hitsThumb(199), false);
    expectBool("hit.first", mid.hitsThumb(200), true);
    expectBool("hit.last", mid.hitsThumb(299), true);
    expectBool("hit.after", mid.hitsThumb(300), false);

    // Grabbing inside thumb preserves pointer offset.
    int grabInside = canvasScrollGrabOffset(mid, 235);
    expectEq("grab.inside", grabInside, 35);
    expectEq("drag.stay", canvasScrollPositionAt(mid, 235, grabInside), 400);
    expectEq("drag.move_right", canvasScrollPositionAt(mid, 285, grabInside), 500);

    // Clicking track centers thumb on click (grab = span / 2 = 50).
    int grabBefore = canvasScrollGrabOffset(mid, 100);
    expectEq("grab.before", grabBefore, 50);
    expectEq("click.before", canvasScrollPositionAt(mid, 100, grabBefore), 100);

    int grabAfter = canvasScrollGrabOffset(mid, 400);
    expectEq("grab.after", grabAfter, 50);
    expectEq("click.after", canvasScrollPositionAt(mid, 400, grabAfter), 700);

    // Clicking near track edges and dragging far out of bounds clamps cleanly to [0, limit].
    expectEq("click.very_start", canvasScrollPositionAt(mid, 10, grabBefore), 0);
    expectEq("drag.negative", canvasScrollPositionAt(mid, -500, grabInside), 0);
    expectEq("click.very_end", canvasScrollPositionAt(mid, 495, grabAfter), 800);
    expectEq("drag.past_end", canvasScrollPositionAt(mid, 1500, grabInside), 800);
}

void testAxisSymmetryAndCrossAxis() {
    using namespace studio_ui;
    // Horizontal and vertical bars share the exact same scalar model.
    auto horiz = computeCanvasScrollLayout(21, 720, 0, 1499, 300, 450);
    auto vert = computeCanvasScrollLayout(21, 720, 0, 1499, 300, 450);
    expectEq("sym.span", horiz.span, vert.span);
    expectEq("sym.travel", horiz.travel, vert.travel);
    expectEq("sym.begin", horiz.begin, vert.begin);
    int gH = canvasScrollGrabOffset(horiz, 500);
    int gV = canvasScrollGrabOffset(vert, 500);
    expectEq("sym.grab", gH, gV);
    expectEq("sym.pos", canvasScrollPositionAt(horiz, 500, gH),
             canvasScrollPositionAt(vert, 500, gV));

    // Cross-axis width & padding at 100% (14px) and 150% (21px) DPI.
    float w = 0.f, p = 0.f;
    canvasScrollThumbCrossAxis(14, false, false, w, p);
    expectNear("dpi100.idle.w", w, 3.5f);
    expectNear("dpi100.idle.p", p, 5.25f);

    canvasScrollThumbCrossAxis(14, false, true, w, p);
    expectNear("dpi100.hot.w", w, 5.6f);
    expectNear("dpi100.hot.p", p, 4.2f);

    canvasScrollThumbCrossAxis(14, true, true, w, p);
    expectNear("dpi100.held.w", w, 7.0f);
    expectNear("dpi100.held.p", p, 3.5f);

    canvasScrollThumbCrossAxis(21, true, true, w, p);
    expectNear("dpi150.held.w", w, 10.5f);
    expectNear("dpi150.held.p", p, 5.25f);

    // Narrow control clamps thumb width to 2.0f.
    canvasScrollThumbCrossAxis(4, false, false, w, p);
    expectNear("narrow.w", w, 2.0f);
    expectNear("narrow.p", p, 1.0f);
}

} // namespace

int main() {
    testNoScrollRange();
    testShortTrackAndMinSpan();
    testEndpointsAndRounding();
    testTrackClickAndOutOfBoundsDrag();
    testAxisSymmetryAndCrossAxis();
    if (g_failures) {
        std::fprintf(stderr, "canvas_scroll_geometry: %d failure(s)\n", g_failures);
        return 1;
    }
    std::printf("canvas_scroll_geometry: all checks passed\n");
    return 0;
}
