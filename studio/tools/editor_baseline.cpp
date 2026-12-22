// Regression fixture for the actual Session implementation linked by the desktop build.
#include "next/integration/session.hpp"
#include <iostream>
#include <stdexcept>
#include <iomanip>
using namespace r62::integration;
using namespace r62::core;

static void check(bool pass, const char* detail) {
    if (!pass) throw std::runtime_error(detail);
}

using Positions = std::map<ObjectId, Vec2>;
static Positions snapshot(Session& s) {
    Positions atoms;
    for (const auto& a : s.doc.atoms().records())
        if (a.isAlive()) atoms[a.id] = a.position;
    check(atoms.size() == 6 && s.doc.stats().aliveBonds == 6 && s.all().size() == 12,
          "expected six atoms and six bonds");
    return atoms;
}

static void compare(Session& s, const Positions& expected, Vec2 delta = Vec2()) {
    const auto observed = snapshot(s);
    for (const auto& a : expected)
        check(length(observed.at(a.first) - a.second - delta) < 1e-6, "atom position changed");
}

int main() try {
    Session s;
    s.activateCommand("chooseRingTool_Benzene");
    check(s.gesture(PointerPhase::Down, Vec2()).ok(), "ring down");
    check(s.gesture(PointerPhase::Up, Vec2()).ok(), "ring up");
    const auto before = snapshot(s);
    s.activateCommand("chooseSelectionTool_Marquee");
    s.selected = s.all();
    const Vec2 at = before.begin()->second, delta(32, 16);
    check(s.gesture(PointerPhase::Down, at).ok() && s.objectDragActive(), "drag start");
    check(s.gesture(PointerPhase::Move, at + delta).ok(), "drag move");
    check(s.gesture(PointerPhase::Up, at + delta).ok(), "drag commit");
    compare(s, before, delta);
    const auto moved = snapshot(s);
    auto view = s.view();
    view.scale = 2;
    s.setView(view);
    check(std::abs(s.view().scale - 2) < 1e-9, "zoom");
    compare(s, moved);
    check(s.undo().ok(), "undo");
    compare(s, before);
    check(s.undo(true).ok(), "redo");
    compare(s, moved);
    const std::string path = "editor-baseline.r62doc";
    check(s.save(path).ok(), "save");
    Session restored;
    check(restored.open(path).ok(), "reopen");
    compare(restored, moved);
    check(restored.doc.digest() == s.doc.digest(), "document digest changed");
    std::cout << "PASS objects=12 atoms=6 bonds=6 zoom=2 drag=(32,16) undo redo reload\n";
    for (auto& a : moved)
        std::cout << std::setprecision(12) << a.second.x << " " << a.second.y << "\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << "FAIL: " << e.what() << "\n";
    return 1;
}
