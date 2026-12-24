#include "view_commands.hpp"
#include "canvas_wheel.hpp"
#include <cmath>
#include <cstdio>

namespace {

int g_failures = 0;

void expectNear(const char* name, double actual, double expected, double eps = 1e-9) {
    if (std::fabs(actual - expected) > eps) {
        std::fprintf(stderr, "FAIL %s: expected %.9f, got %.9f\n", name, expected, actual);
        ++g_failures;
    }
}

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

struct FakeView {
    double scale = 1.0;
};

struct FakeSession {
    FakeView current;
    bool dragFixedLength = false;
    bool fixedAngle = false;
    int fitCount = 0;
    FakeView view() const { return current; }
    void setView(const FakeView& v) { current = v; }
    void fit() { ++fitCount; }
};

void testViewCommands() {
    FakeSession s;
    std::string status;

    expectBool("cmd.fit", studio_view::tryExecuteViewCommand(s, "fit", 0, status), true);
    expectEq("cmd.fit.count", s.fitCount, 1);

    expectBool("cmd.zoom_in", studio_view::tryExecuteViewCommand(s, "zoom", 1, status), true);
    expectNear("cmd.zoom_in.scale", s.current.scale, 1.25);

    expectBool("cmd.zoom_out", studio_view::tryExecuteViewCommand(s, "zoom", -1, status), true);
    expectNear("cmd.zoom_out.scale", s.current.scale, 1.0);

    s.current.scale = 75.0;
    studio_view::tryExecuteViewCommand(s, "zoom", 1, status);
    expectNear("cmd.zoom_max", s.current.scale, 80.0);

    s.current.scale = 0.021;
    studio_view::tryExecuteViewCommand(s, "zoom", -1, status);
    expectNear("cmd.zoom_min", s.current.scale, 0.02);

    expectBool("cmd.actual", studio_view::tryExecuteViewCommand(s, "actual", 0, status), true);
    expectNear("cmd.actual.scale", s.current.scale, 1.0);

    expectBool("cmd.fixedLen", studio_view::tryExecuteViewCommand(s, "fixedLength", 0, status), true);
    expectBool("cmd.fixedLen.on", s.dragFixedLength, true);
    expectBool("cmd.fixedAng", studio_view::tryExecuteViewCommand(s, "fixedAngles", 0, status), true);
    expectBool("cmd.fixedAng.on", s.fixedAngle, true);

    expectBool("cmd.unknown", studio_view::tryExecuteViewCommand(s, "save", 0, status), false);
}

void testWheelMath() {
    std::array<int, 8> controls = {{1, 0, 1, 2, 3, 0, 0, 0}};
    // Horizontal wheel always resolves to action 2 (horizontal pan).
    expectEq("wheel.hwheel", studio_wheel::resolveWheelAction(true, controls, false, false, false), 2);
    // Modifier precedence: Alt > Ctrl > Shift > plain.
    expectEq("wheel.plain", studio_wheel::resolveWheelAction(false, controls, false, false, false), 0);
    expectEq("wheel.ctrl", studio_wheel::resolveWheelAction(false, controls, false, true, false), 1);
    expectEq("wheel.shift", studio_wheel::resolveWheelAction(false, controls, false, false, true), 2);
    expectEq("wheel.alt", studio_wheel::resolveWheelAction(false, controls, true, true, true), 3);

    // Zoom scaling & reverse zoom & clamping.
    expectNear("wheel.zoom_in", studio_wheel::computeWheelZoomScale(1.0, 1.0, false), 1.15);
    expectNear("wheel.zoom_rev", studio_wheel::computeWheelZoomScale(1.0, 1.0, true), 1.0 / 1.15);
    expectNear("wheel.zoom_hi", studio_wheel::computeWheelZoomScale(78.0, 2.0, false), 80.0);
    expectNear("wheel.zoom_lo", studio_wheel::computeWheelZoomScale(0.02, -1.0, false), 0.02);
    expectNear("wheel.pan", studio_wheel::computeWheelPanDistance(1.5f, 0.5, 2.0), 78.0);
}

} // namespace

int main() {
    testViewCommands();
    testWheelMath();
    if (g_failures) {
        std::fprintf(stderr, "view_and_wheel: %d failure(s)\n", g_failures);
        return 1;
    }
    std::printf("view_and_wheel: all checks passed\n");
    return 0;
}
