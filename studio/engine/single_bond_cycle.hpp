#pragma once
#include "next/bonds/spec.hpp"

namespace studio_bond_cycle {

inline r62::bonds::BondAxes nextAxes(const r62::bonds::BondAxes& current) {
    using namespace r62::core;
    using namespace r62::bonds;
    // Dative bond: first action converts to plain single bond.
    if (current.semantics == BondSemantics::Dative) {
        return BondAxes();
    }
    // Crossed ("either") double bond: return to plain single bond.
    if (current.stereo == BondStereo::Either) {
        BondAxes next = current;
        next.order = BondOrder::Single;
        next.stereo = BondStereo::None;
        next.side = DoubleSide::Symmetric;
        return next;
    }
    // Preserve special display styles (wedge, hash, bold, dashed, dotted, wavy)
    // and non-normal/non-aromatic semantics (hydrogen, query, etc.).
    if (current.display != BondDisplay::Normal) return current;
    if (current.semantics != BondSemantics::Normal &&
        current.semantics != BondSemantics::Aromatic) {
        return current;
    }
    BondAxes next = current;
    next.side = DoubleSide::Symmetric;
    if (current.order == BondOrder::Single || current.order == BondOrder::Unspecified) {
        next.order = BondOrder::Double;
        return next;
    }
    if (current.order == BondOrder::Double) {
        next.order = BondOrder::Triple;
        if (next.semantics == BondSemantics::Aromatic) {
            next.semantics = BondSemantics::Normal;
        }
        return next;
    }
    if (current.order == BondOrder::Triple) {
        next.order = BondOrder::Single;
        return next;
    }
    return current;
}

inline bool sameAxes(const r62::bonds::BondAxes& a, const r62::bonds::BondAxes& b) {
    return a.order == b.order && a.display == b.display &&
           a.semantics == b.semantics && a.stereo == b.stereo &&
           a.side == b.side;
}

} // namespace studio_bond_cycle
