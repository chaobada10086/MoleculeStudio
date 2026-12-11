#pragma once
#include "third_party/tinyxml2/tinyxml2.h"

namespace brushpath {
inline bool fillOnly(const tinyxml2::XMLElement& curve) {
    if (curve.Attribute("MoleculeStudioBrushFillOnly"))
        return curve.Attribute("MoleculeStudioBrushFillOnly", "yes") != nullptr;

    // Old brush exports used a 0.1 pt placeholder. The workspace could scale
    // it down when placing the exported artwork on a page.
    const double width = curve.DoubleAttribute("LineWidth");
    return curve.Attribute("MoleculeStudioPath") && curve.Attribute("MoleculeStudioFill") &&
           (curve.IntAttribute("CurveType") & 129) == 129 && width > 0.0 && width <= .1;
}
}
