#pragma once
// CDXML GraphicType alone cannot distinguish the editor's parametric presets.
namespace studio_annotation_io {
struct Parameter { const char* key; const char* attribute; };
static const Parameter parameters[]={
    {"bio.params.1","MoleculeStudioBio"},{"bio.components.1","MoleculeStudioBioComponents"},
    {"bio.plasmid.1","MoleculeStudioPlasmid"},{"bio.colors.1","MoleculeStudioBioColors"},
    {"so.symbol.params.1","MoleculeStudioSymbol"},{"so.orbital.params.1","MoleculeStudioOrbital"},
    {"so.push.params.1","MoleculeStudioPush"},{"gfx.bracket.params.1","MoleculeStudioBracket"},
    {"gfx.shape.params.1","MoleculeStudioShape"}
};
}
