#pragma once
#include <algorithm>
#include <cmath>

namespace studio_ui {

struct CanvasScrollLayout {
    int range = 1;
    int limit = 0;
    int span = 0;
    int travel = 0;
    int begin = 0;

    bool visible() const { return limit > 0 && span > 0; }
    bool draggable() const { return limit > 0 && travel > 0; }
    bool hitsThumb(int at) const { return at >= begin && at < begin + span; }
};

inline CanvasScrollLayout computeCanvasScrollLayout(
    int thickness, int length, int minPos, int maxPos, int page, int pos) {
    CanvasScrollLayout out;
    out.range = std::max(1, maxPos - minPos + 1);
    out.limit = std::max(0, out.range - page);
    out.span = std::min(
        length,
        std::max(2 * thickness, int(std::round(length * double(page) / out.range))));
    out.travel = length - out.span;
    out.begin = out.limit
        ? int(std::round(out.travel * double(pos - minPos) / out.limit))
        : 0;
    return out;
}

inline int canvasScrollGrabOffset(const CanvasScrollLayout& layout, int at) {
    return layout.hitsThumb(at) ? (at - layout.begin) : (layout.span / 2);
}

inline int canvasScrollClampPosition(const CanvasScrollLayout& layout, int pos) {
    return std::max(0, std::min(layout.limit, pos));
}

inline int canvasScrollPositionAt(const CanvasScrollLayout& layout, int at, int grabOffset) {
    if (!layout.draggable()) return 0;
    const int clamped = std::max(0, std::min(layout.travel, at - grabOffset));
    const int raw = int(std::round(clamped * double(layout.limit) / layout.travel));
    return canvasScrollClampPosition(layout, raw);
}

inline void canvasScrollThumbCrossAxis(
    int thickness, bool held, bool hot, float& width, float& pad) {
    width = std::max(2.f, thickness * (held ? 0.50f : hot ? 0.40f : 0.25f));
    pad = (thickness - width) / 2.f;
}

} // namespace studio_ui
