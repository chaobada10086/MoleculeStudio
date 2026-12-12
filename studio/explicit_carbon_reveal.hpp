#ifndef STUDIO_EXPLICIT_CARBON_REVEAL_HPP
#define STUDIO_EXPLICIT_CARBON_REVEAL_HPP

#include "engine/atom_runs.hpp"
#include "keymap_data.hpp"
#include "next/core/commands.hpp"
#include "next/core/document.hpp"
#include <cstring>

namespace explicit_carbon_reveal {

inline bool isLowercaseCarbonBinding(const keymap::Hotkey& binding) {
    return binding.object && binding.key && binding.command && binding.value &&
           std::strcmp(binding.object, "Atom") == 0 &&
           std::strcmp(binding.key, "c") == 0 &&
           std::strcmp(binding.command, "LABELTEXT") == 0 &&
           std::strcmp(binding.value, "C") == 0;
}

inline bool canReveal(const ::r62::core::Document& doc, ::r62::core::ObjectId id) {
    using namespace ::r62::core;
    const AtomRecord* atom = doc.atoms().alive(id);
    if (!atom) return false;
    if (atom->element != 6) return false;
    if (atom->semantics.nodeType != uint8_t(NodeType::Element)) return false;
    const size_t degree = doc.incidentBonds(id).size();
    if (degree == 0) return false;
    return !::studioatom::showsLabel(doc, *atom, degree);
}

inline ::r62::core::Command command(::r62::core::ObjectId id) {
    using namespace ::r62::core;
    return Command("显示碳原子", kInvalidateAppearance, [id](CommandContext& c) {
        const AtomRecord* atom = c.document.atoms().alive(id);
        if (!atom) return CommandResult::fail(ErrorCode::NotFound, "原子不存在");
        if (!canReveal(c.document, id)) return CommandResult::noChange();
        AtomSemantics sem = atom->semantics;
        sem.showLabel = true;
        Error e = c.document.setAtomSemantics(id, sem);
        if (!e.ok()) return CommandResult::fail(e.code, e.message);
        if (!c.document.atomLabel(id).empty()) {
            e = c.document.setAtomLabel(id, "");
            if (!e.ok()) return CommandResult::fail(e.code, e.message);
        }
        const ObjectRef ref(ObjectKind::Atom, id);
        const ExtensionBag& existing = static_cast<const Document&>(c.document).extensions(ref);
        if (existing.findValue("studio.atom.runs") ||
            existing.findValue("studio.label.text") ||
            existing.findValue("studio.label.offset")) {
            c.document.noteTouchedExtensions(ref, false);
            ExtensionBag& bag = c.document.extensions(ref);
            bag.erase("studio.atom.runs");
            bag.erase("studio.label.text");
            bag.erase("studio.label.offset");
        }
        return CommandResult::success(kInvalidateAppearance);
    });
}

} // namespace explicit_carbon_reveal

#endif
