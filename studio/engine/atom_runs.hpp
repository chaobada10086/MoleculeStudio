#pragma once
#include "next/persistence/atom_label_runs.hpp"

namespace studioatom {
inline const char* carbonHydrogenLabelKey() { return "studio.atom.showCarbonHydrogens"; }

inline bool carbonHydrogenLabelEnabled(const r62::core::Document& doc, const r62::core::AtomRecord& atom) {
    using namespace r62::core;
    if(atom.element!=6||atom.semantics.nodeType!=uint8_t(NodeType::Element))return false;
    const auto& label=doc.atomLabel(atom.id);
    return (label.empty()||label=="C")&&
        doc.extensions(ObjectRef(ObjectKind::Atom,atom.id)).findValue(carbonHydrogenLabelKey());
}
inline bool showsLabel(const r62::core::Document& doc, const r62::core::AtomRecord& atom, size_t degree) {
    if (atom.element != 6 || degree == 0 || atom.semantics.showLabel || atom.semantics.isotope ||
        atom.semantics.charge < -1 || atom.semantics.charge > 1) return true;
    const auto& label = doc.atomLabel(atom.id);
    return (!label.empty() && label != "C") || carbonHydrogenLabelEnabled(doc, atom);
}
}
