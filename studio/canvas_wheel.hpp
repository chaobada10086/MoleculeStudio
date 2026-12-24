#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>

namespace studio_wheel {

constexpr double kMinZoomScale = 0.02;
constexpr double kMaxZoomScale = 80.0;
constexpr double kWheelZoomFactor = 1.15;

inline int resolveWheelAction(
    bool horizontalWheel,
    const std::array<int, 8>& controls,
    bool altDown,
    bool ctrlDown,
    bool shiftDown) {
    if (horizontalWheel) return 2;
    const int slot = altDown ? 4 : ctrlDown ? 2 : shiftDown ? 3 : 1;
    return controls[slot];
}

inline double computeWheelZoomScale(double currentScale, double ticks, bool reverseZoom) {
    const double exponent = reverseZoom ? -ticks : ticks;
    return std::max(kMinZoomScale, std::min(kMaxZoomScale, currentScale * std::pow(kWheelZoomFactor, exponent)));
}

inline double computeWheelPanDistance(float uiScale, double docPerDevice, double ticks) {
    return 52.0 * double(uiScale) * docPerDevice * ticks;
}

#ifdef WM_MOUSEWHEEL
// Handles WM_MOUSEWHEEL and WM_MOUSEHWHEEL on the canvas window.
// Returns true if the message was completely handled (caller should return 0);
// returns false if the legacy zoom chrome sync path should run (caller breaks to end of switch).
template <typename AppType>
inline bool handleCanvasWheel(AppType& app, HWND h, UINT m, WPARAM wp, LPARAM lp) {
    {
        POINT bandPoint = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        POINT shellPoint = bandPoint;
        ScreenToClient(app.h, &shellPoint);
        const float bh = app.tabBandH();
        const float sy = shellPoint.y / app.scale;
        if (bh > 0 && sy >= 0.f && sy < bh) {
            const int delta = GET_WHEEL_DELTA_WPARAM(wp);
            app.host->scrollBy(delta > 0 ? -60.f : 60.f);
            app.layoutTabBand();
            RECT br = {0, 0, app.width, int(std::ceil(bh * app.scale))};
            InvalidateRect(app.h, &br, FALSE);
            return true;
        }
        if (app.ribbonTabsOverflow && sy >= AppType::kTabRowY && sy < AppType::kTabRowY + AppType::kTabRowH) {
            const int delta = GET_WHEEL_DELTA_WPARAM(wp);
            app.scrollRibbonTabsBy(delta > 0 ? -60.f : 60.f);
            app.layout();
            RECT br = {0, int(AppType::kTabRowY * app.scale), app.width,
                       int(std::ceil((AppType::kTabRowY + AppType::kTabRowH) * app.scale))};
            InvalidateRect(app.h, &br, FALSE);
            return true;
        }
    }

    app.cancelTextWrap();
    app.cancelSelectionTransform();
    app.cancelTableDrag();
    if (app.textEditor.active) app.finishText(true);

    auto& s = app.s;
    POINT p = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
    ScreenToClient(h, &p);
    r62::core::Vec2 pos(p.x, p.y);
    auto v = s.view();
    const auto anchor = v.toDocument(pos);

    const auto& controls = studio_ui::currentSkin().canvas.values;
    const int action = resolveWheelAction(
        m == WM_MOUSEHWHEEL,
        controls,
        (GetKeyState(VK_MENU) & 0x8000) != 0,
        (wp & MK_CONTROL) != 0,
        (wp & MK_SHIFT) != 0);
    const double ticks = double(GET_WHEEL_DELTA_WPARAM(wp)) / WHEEL_DELTA;
    if (action == 3) return true;
    if (action) {
        const double distance = computeWheelPanDistance(app.scale, v.docPerDevice(), ticks);
        if (action == 1) v.center.y -= distance;
        else v.center.x += (m == WM_MOUSEHWHEEL) ? distance : -distance;
        s.setView(v);
        app.updateScrollbars();
        InvalidateRect(h, nullptr, FALSE);
        return true;
    }

    const double nextScale = computeWheelZoomScale(v.scale, ticks, controls[6] != 0);
    ++app.zoomEvents;
    if (nextScale == v.scale) return true;
    v.scale = nextScale;
    v.center = v.center + anchor - v.toDocument(pos);
    s.setView(v);
#ifdef MOLECULE_STUDIO_DX11
    // A wheel gesture is interactive: the renderer may stretch the existing
    // device batch instead of re-tessellating every glyph per notch. The exact
    // rebuild runs once, 180 ms after the last notch.
    if (app.dx11Renderer) app.dx11Renderer->setInteractive(true);
#endif
    SetTimer(h, 7, 180, 0);
    if (!std::getenv("MOLECULE_STUDIO_ZOOM_LEGACY")) {
        // Commit each anchored zoom immediately, but paint bursts at most once
        // per display frame so wheel input can keep up with detailed drawings.
        if (!app.viewportZoomPending) {
            app.viewportZoomPending = true;
            const double delay = 16.0 - (AppType::now() - app.lastMovePaintMs);
            if (delay <= 1.0 || !SetTimer(h, 20, UINT(std::ceil(delay)), nullptr)) {
                InvalidateRect(h, 0, FALSE);
            }
        }
        return true;
    }
    ++app.zoomChromeSyncs;
    return false;
}
#endif

} // namespace studio_wheel
