#ifndef STUDIO_GEOMETRY_TRANSFORM_HPP
#define STUDIO_GEOMETRY_TRANSFORM_HPP

#include "next/arrows_curves/geometry.hpp"
#include "next/arrows_curves/model.hpp"
#include "next/biodraw/model.hpp"
#include "next/core/document.hpp"
#include "next/experimental/model.hpp"
#include "next/graphics/geometry.hpp"
#include "next/graphics/model.hpp"
#include "next/graphics/tables.hpp"
#include "next/render/geometry.hpp"
#include "next/selection/bounds.hpp"
#include "next/selection/transform.hpp"
#include "next/symbols_orbitals/geometry.hpp"
#include "next/symbols_orbitals/model.hpp"
#include "third_party/tinyxml2/tinyxml2.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iomanip>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace studio_geom {

using namespace r62;
using namespace r62::core;

inline bool isAtomBoundChemicalSymbol(const Document& doc, ObjectId id) {
    if (!doc.symbols().alive(id)) return false;
    if (experimental::isFigureObject(doc, ObjectRef(ObjectKind::Symbol, id))) return false;
    bool bindOk = false;
    const symbols::SymbolBinding binding = symbols::symbolBinding(doc, id, &bindOk);
    if (!bindOk || !binding.bound()) return false;
    if (!doc.atoms().alive(binding.atom)) return false;
    symbols::SymbolParams params;
    bool decoded = false;
    if (!symbols::readSymbol(doc, id, &params, &decoded).ok() || !decoded) return false;
    return symbols::symbolCarriesChemistry(params);
}

inline bool isRefAlive(const Document& doc, const ObjectRef& ref) {
    switch (ref.kind) {
    case ObjectKind::Atom:     return doc.atoms().alive(ref.id) != 0;
    case ObjectKind::Bond:     return doc.bonds().alive(ref.id) != 0;
    case ObjectKind::Text:     return doc.texts().alive(ref.id) != 0;
    case ObjectKind::Path:     return doc.paths().alive(ref.id) != 0;
    case ObjectKind::Table:    return doc.tables().alive(ref.id) != 0;
    case ObjectKind::Group:    return doc.groups().alive(ref.id) != 0;
    case ObjectKind::Arrow:    return doc.arrows().alive(ref.id) != 0;
    case ObjectKind::Bracket:  return doc.brackets().alive(ref.id) != 0;
    case ObjectKind::Orbital:  return doc.orbitals().alive(ref.id) != 0;
    case ObjectKind::Symbol:   return doc.symbols().alive(ref.id) != 0;
    case ObjectKind::BioShape: return doc.bioShapes().alive(ref.id) != 0;
    default: return false;
    }
}

inline void collectGroupLeaves(const Document& doc, ObjectId groupId, uint32_t depth,
                               std::set<ObjectId>* visiting, std::vector<ObjectRef>* out) {
    if (!out || depth > 64) return;
    if (!visiting->insert(groupId).second) return;
    const GroupRecord* group = doc.groups().alive(groupId);
    if (group) {
        for (size_t i = 0; i < group->members.size(); ++i) {
            const ObjectRef& member = group->members[i];
            if (!member.valid()) continue;
            if (member.kind == ObjectKind::Group) {
                collectGroupLeaves(doc, member.id, depth + 1, visiting, out);
            } else if (isRefAlive(doc, member)) {
                out->push_back(member);
            }
        }
    }
    visiting->erase(groupId);
}

inline std::vector<ObjectRef> flattenLeaves(const Document& doc, const std::vector<ObjectRef>& refs) {
    std::vector<ObjectRef> raw;
    for (size_t i = 0; i < refs.size(); ++i) {
        const ObjectRef& ref = refs[i];
        if (!ref.valid() || !isRefAlive(doc, ref)) continue;
        if (ref.kind == ObjectKind::Group) {
            std::set<ObjectId> visiting;
            collectGroupLeaves(doc, ref.id, 0, &visiting, &raw);
        } else {
            raw.push_back(ref);
        }
    }
    std::sort(raw.begin(), raw.end());
    raw.erase(std::unique(raw.begin(), raw.end()), raw.end());
    return raw;
}

inline bool supportsNonUniformScale(const Document& doc, const std::vector<ObjectRef>& refs) {
    const std::vector<ObjectRef> leaves = flattenLeaves(doc, refs);
    if (leaves.empty()) return false;
    for (size_t i = 0; i < leaves.size(); ++i) {
        const ObjectRef& ref = leaves[i];
        if (ref.kind == ObjectKind::Arrow || ref.kind == ObjectKind::Bracket ||
            ref.kind == ObjectKind::BioShape || ref.kind == ObjectKind::Table) {
            continue;
        }
        if (ref.kind == ObjectKind::Symbol && experimental::isFigureObject(doc, ref)) {
            continue;
        }
        return false;
    }
    return true;
}

inline bool transformCdxmlSymbolGraphic(Document& doc, ObjectId id, const selection::Affine2& matrix) {
    const ObjectRef ref(ObjectKind::Symbol, id);
    const std::string* raw = static_cast<const Document&>(doc).extensions(ref).findValue("studio.cdxml.graphic");
    if (!raw) return false;
    tinyxml2::XMLDocument xml;
    if (xml.Parse(raw->c_str()) != tinyxml2::XML_SUCCESS) return false;
    tinyxml2::XMLElement* elem = xml.RootElement();
    if (!elem) return false;
    const char* graphicType = elem->Attribute("GraphicType");
    if (!graphicType || std::string(graphicType) != "Symbol") return false;
    const char* bboxAttr = elem->Attribute("BoundingBox");
    if (!bboxAttr) return false;
    Vec2 a, b;
    std::istringstream in(bboxAttr);
    if (!(in >> a.x >> a.y >> b.x >> b.y)) return false;

    const Vec2 newA = matrix.apply(a);
    const Vec2 newB = matrix.apply(b);
    if (!newA.finite() || !newB.finite()) return false;
    const double span = length(newB - newA);
    Vec2 finalB = newB;
    if (span < 1e-4) {
        const double oldSpan = length(b - a);
        const Vec2 dir = oldSpan > 1e-9 ? (b - a) * (1.0 / oldSpan) : Vec2(1.0, 0.0);
        finalB = newA + dir * 1e-4;
    }

    std::ostringstream boxOut;
    boxOut << std::setprecision(14) << newA.x << ' ' << newA.y << ' ' << finalB.x << ' ' << finalB.y;
    elem->SetAttribute("BoundingBox", boxOut.str().c_str());
    tinyxml2::XMLPrinter printer(0, true);
    elem->Accept(&printer);
    doc.extensions(ref).set("studio.cdxml.graphic", printer.CStr());
    doc.noteTouchedExtensions(ref, false);

    AnnotationRecord* rec = doc.symbols().mutableGet(id);
    if (rec && rec->isAlive()) {
        Vec2 geom[4];
        for (int k = 0; k < 4; ++k) geom[k] = matrix.apply(rec->geometry[k]);
        geom[0] = newA;
        doc.setAnnotationGeometry(id, geom, 4);
    }
    return true;
}

// Extension-aware affine transform (translation, rotation, uniform/non-uniform
// scaling, flip). Every extension-backed object updates both its authoritative
// extension payload and its core record mirror so rendering, hit testing and
// undo/redo stay exact.
inline Error transformObjects(Document& doc, const std::vector<ObjectRef>& refs,
                              const selection::Affine2& matrix,
                              const selection::TransformOptions& options = selection::TransformOptions(),
                              selection::TransformReport* outReport = 0) {
    if (!matrix.finite()) {
        return Error(ErrorCode::InvalidGeometry, "变换矩阵无效");
    }
    const std::vector<ObjectRef> leaves = flattenLeaves(doc, refs);
    if (leaves.empty()) return Error::success();

    const bool translationOnly = matrix.isTranslationOnly();
    const Vec2 translationDelta(matrix.m02, matrix.m12);
    const double kPi = 3.14159265358979323846;

    // Old vinyl groups had an upright count even on a slanted bracket.
    // Bring the count into the bracket frame before rotating both together.
    if(!translationOnly&&matrix.determinant()>0&&std::abs(std::atan2(matrix.m10,matrix.m00))>1e-9){
        std::set<ObjectId> texts;
        for(auto ref:leaves)if(ref.kind==ObjectKind::Text)texts.insert(ref.id);
        for(const auto& group:doc.groups().records()){
            if(!group.isAlive()||group.label!="Repeat unit"||group.members.size()<3)continue;
            const auto count=group.members.back(),close=group.members[group.members.size()-2];
            if(count.kind!=ObjectKind::Text||close.kind!=ObjectKind::Text||
               !texts.count(count.id)||!texts.count(close.id))continue;
            const auto* number=doc.texts().alive(count.id);
            const auto* bracket=doc.texts().alive(close.id);
            if(!number||!bracket||(doc.plainText(close.id)!=")"&&doc.plainText(close.id)!="]"))continue;
            const Document& source=doc;
            auto angle=source.extensions(close).findValue("studio.text.RotationAngle");
            if(!angle)continue;
            const std::string rotation=*angle;
            auto before=source.extensions(count).findValue("studio.text.RotationAngle");
            if(before&&std::abs(std::atof(before->c_str())-std::atof(rotation.c_str()))<1.)continue;
            if(!source.extensions(count).findValue("pst.attr.MoleculeStudioRepeatOffset")&&
               !source.extensions(close).findValue("pst.attr.MoleculeStudioRepeatOffset")){
                const double a=std::atof(rotation.c_str())/65536.*kPi/180.;
                const Vec2 axis(std::cos(a),std::sin(a)),down(-axis.y,axis.x);
                auto e=doc.setTextPosition(count.id,bracket->position+axis*(bracket->size*.33)+
                    down*(bracket->size*.18+number->size*.70));
                if(!e.ok())return e;
            }
            doc.extensions(count).set("studio.text.RotationAngle",rotation);
        }
    }
    std::set<ObjectId> handledTableTexts;
    std::vector<ObjectRef> fallback;
    selection::TransformReport local;

    // Transform tables first so their cell Text records are recorded before we
    // dispatch standalone Text objects (preventing double transforms).
    for (size_t i = 0; i < leaves.size(); ++i) {
        const ObjectRef& ref = leaves[i];
        if (ref.kind != ObjectKind::Table) continue;
        graphics::TableData table;
        bool ok = false;
        Error e = graphics::readTable(doc, ref.id, &table, &ok);
        if (!e.ok()) return e;
        if (!ok) {
            fallback.push_back(ref);
            continue;
        }
        for (size_t c = 0; c < table.cells.size(); ++c) {
            if (table.cells[c].kind == graphics::CellKind::Text &&
                table.cells[c].text != kInvalidObjectId) {
                handledTableTexts.insert(table.cells[c].text);
            }
        }
        if (translationOnly) {
            table.grid.frame.min = table.grid.frame.min + translationDelta;
            table.grid.frame.max = table.grid.frame.max + translationDelta;
        } else {
            const Box oldFrame = table.grid.frame;
            const Vec2 corners[4] = {
                oldFrame.min,
                Vec2(oldFrame.max.x, oldFrame.min.y),
                oldFrame.max,
                Vec2(oldFrame.min.x, oldFrame.max.y)
            };
            Vec2 mapped0 = matrix.apply(corners[0]);
            if (!mapped0.finite()) return Error(ErrorCode::InvalidGeometry, "表格变换结果无效");
            Box newFrame(mapped0, mapped0);
            for (int k = 1; k < 4; ++k) {
                Vec2 mapped = matrix.apply(corners[k]);
                if (!mapped.finite()) return Error(ErrorCode::InvalidGeometry, "表格变换结果无效");
                newFrame.add(mapped);
            }
            const double oldW = std::max(1e-6, oldFrame.width());
            const double oldH = std::max(1e-6, oldFrame.height());
            const double sx = std::max(0.01, newFrame.width() / oldW);
            const double sy = std::max(0.01, newFrame.height() / oldH);
            for (size_t c = 0; c < table.grid.columnWidths.size(); ++c)
                table.grid.columnWidths[c] = std::max(1.0, table.grid.columnWidths[c] * sx);
            for (size_t r = 0; r < table.grid.rowHeights.size(); ++r)
                table.grid.rowHeights[r] = std::max(1.0, table.grid.rowHeights[r] * sy);
            table.grid.frame = Box(newFrame.min,
                                   Vec2(newFrame.min.x + table.grid.totalWidth(),
                                        newFrame.min.y + table.grid.totalHeight()));
        }
        e = graphics::writeTable(doc, ref.id, table);
        if (!e.ok()) return e;
        ++local.tablesMoved;
    }

    auto transformShapeFrame = [&](graphics::ShapeFrame& frame) {
        if (translationOnly) {
            frame.centre = frame.centre + translationDelta;
            return;
        }
        const Vec2 origin = frame.centre;
        frame.centre = matrix.apply(origin);
        frame.axisU = matrix.apply(origin + frame.axisU) - frame.centre;
        frame.axisV = matrix.apply(origin + frame.axisV) - frame.centre;
    };

    for (size_t i = 0; i < leaves.size(); ++i) {
        const ObjectRef& ref = leaves[i];
        if (ref.kind == ObjectKind::Table) continue;

        if (ref.kind == ObjectKind::Text) {
            if (!handledTableTexts.count(ref.id)) fallback.push_back(ref);
            continue;
        }
        if (ref.kind == ObjectKind::Atom || ref.kind == ObjectKind::Bond || ref.kind == ObjectKind::Path) {
            fallback.push_back(ref);
            continue;
        }

        const ExtensionBag& ex = static_cast<const Document&>(doc).extensions(ref);

        if (ref.kind == ObjectKind::Arrow) {
            if (ex.find("gfx.shape.params.1")) {
                graphics::ShapeParams p;
                bool ok = false;
                Error e = graphics::readShape(doc, ref.id, &p, &ok);
                if (!e.ok()) return e;
                if (ok) {
                    transformShapeFrame(p.frame);
                    if (!translationOnly) {
                        if (p.form == graphics::ShapeForm::Line) {
                            const double len = length(p.frame.axisU);
                            p.frame.axisV = len > 1e-12
                                ? Vec2(-p.frame.axisU.y / len, p.frame.axisU.x / len)
                                : Vec2(0.0, 1.0);
                        }
                        graphics::swapCircleForOval(&p);
                    }
                    e = graphics::writeShape(doc, ref.id, p, doc.defaultLineWidth());
                    if (!e.ok()) return e;
                    ++local.annotationsMoved;
                    continue;
                }
            } else if (ex.find("so.push.params.1")) {
                symbols::PushParams p;
                bool ok = false;
                Error e = symbols::readPush(doc, ref.id, &p, &ok);
                if (!e.ok()) return e;
                if (ok) {
                    p.begin = matrix.apply(p.begin);
                    p.end = matrix.apply(p.end);
                    if (!translationOnly) {
                        const double f = matrix.uniformFactor();
                        if (std::isfinite(f) && f > 0.0) p.sagitta *= f;
                        if (matrix.determinant() < 0.0) p.sagitta = -p.sagitta;
                    }
                    e = symbols::writePush(doc, ref.id, p, doc.defaultLineWidth());
                    if (!e.ok()) return e;
                    ++local.annotationsMoved;
                    continue;
                }
            } else {
                arrows::ArrowParams p;
                bool ok = false;
                Error e = arrows::readArrow(doc, ref.id, &p, &ok);
                if (!e.ok()) return e;
                if (ok) {
                    if (!p.virtualBond) {
                        const Vec2 oldBegin = p.begin;
                        const Vec2 oldEnd = p.end;
                        p.begin = matrix.apply(oldBegin);
                        p.end = matrix.apply(oldEnd);
                        for (size_t k = 0; k < p.route.size(); ++k) {
                            p.route[k] = matrix.apply(p.route[k]);
                        }
                        if (!translationOnly && std::abs(p.arcSagitta) > 1e-12) {
                            const Vec2 mid = arrows::arcMidpoint(oldBegin, oldEnd, p.arcSagitta);
                            p.arcSagitta = arrows::sagittaFromHandleDrag(p.begin, p.end, matrix.apply(mid));
                        }
                        e = arrows::writeArrow(doc, ref.id, p, doc.defaultLineWidth());
                        if (!e.ok()) return e;
                        ++local.annotationsMoved;
                    }
                    continue;
                }
            }
            fallback.push_back(ref);
            continue;
        }

        if (ref.kind == ObjectKind::Bracket) {
            graphics::BracketParams p;
            bool ok = false;
            Error e = graphics::readBracket(doc, ref.id, &p, &ok);
            if (!e.ok()) return e;
            if (ok) {
                transformShapeFrame(p.frame);
                e = graphics::writeBracket(doc, ref.id, p, doc.defaultLineWidth());
                if (!e.ok()) return e;
                ++local.annotationsMoved;
                continue;
            }
            fallback.push_back(ref);
            continue;
        }

        if (ref.kind == ObjectKind::Symbol) {
            if (experimental::isFigureObject(doc, ref)) {
                experimental::PlateFrame f;
                Error e = experimental::readFrame(doc, ref.id, &f);
                if (!e.ok()) return e;
                if (translationOnly) {
                    f.centre = f.centre + translationDelta;
                } else {
                    const Vec2 origin = f.centre;
                    f.centre = matrix.apply(origin);
                    f.axisU = matrix.apply(origin + f.axisU) - f.centre;
                    f.axisV = matrix.apply(origin + f.axisV) - f.centre;
                }
                if (!f.degenerate()) {
                    e = experimental::writeFrame(doc, ref.id, f);
                    if (!e.ok()) return e;
                    ++local.annotationsMoved;
                }
                continue;
            }
            if (ex.find("so.push.params.1")) {
                symbols::PushParams p;
                bool ok = false;
                Error e = symbols::readPush(doc, ref.id, &p, &ok);
                if (!e.ok()) return e;
                if (ok) {
                    p.begin = matrix.apply(p.begin);
                    p.end = matrix.apply(p.end);
                    if (!translationOnly) {
                        const double f = matrix.uniformFactor();
                        if (std::isfinite(f) && f > 0.0) p.sagitta *= f;
                        if (matrix.determinant() < 0.0) p.sagitta = -p.sagitta;
                    }
                    e = symbols::writePush(doc, ref.id, p, doc.defaultLineWidth());
                    if (!e.ok()) return e;
                    ++local.annotationsMoved;
                    continue;
                }
            }
            symbols::SymbolParams p;
            bool ok = false;
            Error e = symbols::readSymbol(doc, ref.id, &p, &ok);
            if (!e.ok()) return e;
            if (ok) {
                // Distinguish a canvas graphic glyph from a chemical charge/radical
                // bound to an alive atom: canvas graphics scale and rotate freely,
                // while atom-bound chemical symbols keep their standard chemical size.
                const bool atomBoundChem = isAtomBoundChemicalSymbol(doc, ref.id);
                p.position = matrix.apply(p.position);
                if (!translationOnly && !atomBoundChem) {
                    const double factor = matrix.uniformFactor();
                    if (std::isfinite(factor) && factor > 0.0) {
                        p.scale = std::max(0.01, std::min(100.0, p.scale * factor));
                    }
                    if (matrix.determinant() > 0.0) {
                        const double deltaDeg = std::atan2(-matrix.m10, matrix.m00) * 180.0 / kPi;
                        if (std::abs(deltaDeg) > 1e-9) {
                            p.rotation = std::fmod(p.rotation + deltaDeg, 360.0);
                        }
                    } else if (matrix.determinant() < 0.0) {
                        const double rad = p.rotation * kPi / 180.0;
                        const Vec2 dir(std::cos(rad), -std::sin(rad));
                        const Vec2 mapped(matrix.m00 * dir.x + matrix.m01 * dir.y,
                                          matrix.m10 * dir.x + matrix.m11 * dir.y);
                        if (lengthSq(mapped) > 1e-18) {
                            p.rotation = std::atan2(-mapped.y, mapped.x) * 180.0 / kPi;
                        }
                    }
                }
                e = symbols::writeSymbol(doc, ref.id, p, doc.defaultLineWidth());
                if (!e.ok()) return e;
                ++local.annotationsMoved;
                continue;
            }
            if (!translationOnly && transformCdxmlSymbolGraphic(doc, ref.id, matrix)) {
                ++local.annotationsMoved;
                continue;
            }
            fallback.push_back(ref);
            continue;
        }

        if (ref.kind == ObjectKind::Orbital) {
            symbols::OrbitalParams p;
            bool ok = false;
            Error e = symbols::readOrbital(doc, ref.id, &p, &ok);
            if (!e.ok()) return e;
            if (ok) {
                p.position = matrix.apply(p.position);
                if (!translationOnly) {
                    const double factor = matrix.uniformFactor();
                    if (std::isfinite(factor) && factor > 0.0) {
                        p.scale = std::max(0.01, std::min(100.0, p.scale * factor));
                    }
                    if (matrix.determinant() > 0.0) {
                        const double deltaDeg = std::atan2(-matrix.m10, matrix.m00) * 180.0 / kPi;
                        if (std::abs(deltaDeg) > 1e-9) {
                            p.rotation = std::fmod(p.rotation + deltaDeg, 360.0);
                        }
                    } else if (matrix.determinant() < 0.0) {
                        const double rad = p.rotation * kPi / 180.0;
                        const Vec2 dir(std::cos(rad), -std::sin(rad));
                        const Vec2 mapped(matrix.m00 * dir.x + matrix.m01 * dir.y,
                                          matrix.m10 * dir.x + matrix.m11 * dir.y);
                        if (lengthSq(mapped) > 1e-18) {
                            p.rotation = std::atan2(-mapped.y, mapped.x) * 180.0 / kPi;
                        }
                    }
                }
                e = symbols::writeOrbital(doc, ref.id, p, doc.defaultLineWidth());
                if (!e.ok()) return e;
                ++local.annotationsMoved;
                continue;
            }
            fallback.push_back(ref);
            continue;
        }

        if (ref.kind == ObjectKind::BioShape) {
            biodraw::BioShapeParams p;
            bool ok = false;
            Error e = biodraw::readBioShape(doc, ref.id, &p, &ok);
            if (!e.ok()) return e;
            if (ok) {
                if (translationOnly) {
                    p.centre = p.centre + translationDelta;
                } else {
                    Vec2 worldU, worldV;
                    biodraw::frameAxes(p, &worldU, &worldV);
                    const Vec2 origin = p.centre;
                    p.centre = matrix.apply(origin);
                    p.axisU = matrix.apply(origin + worldU) - p.centre;
                    p.axisV = matrix.apply(origin + worldV) - p.centre;
                    p.rotationDeg = 0.0;
                    p.scale = 1.0;
                }
                e = biodraw::writeBioShape(doc, ref.id, p, doc.defaultLineWidth());
                if (!e.ok()) return e;
                ++local.annotationsMoved;
                continue;
            }
            fallback.push_back(ref);
            continue;
        }

        fallback.push_back(ref);
    }

    if (!fallback.empty()) {
        const selection::TransformReport rest =
            selection::transformObjects(doc, fallback, matrix, options);
        local.atomsMoved += rest.atomsMoved;
        local.textsMoved += rest.textsMoved;
        local.pathsMoved += rest.pathsMoved;
        local.annotationsMoved += rest.annotationsMoved;
        local.tablesMoved += rest.tablesMoved;
        local.groupsTouched += rest.groupsTouched;
        local.bondEndpointsMoved += rest.bondEndpointsMoved;
        local.bondsUnaffected += rest.bondsUnaffected;
        local.textSizesChanged += rest.textSizesChanged;
        local.refsSkippedDead += rest.refsSkippedDead;
        local.refsSkippedUnsupported += rest.refsSkippedUnsupported;
    }

    if (outReport) *outReport = local;
    return Error::success();
}

// ============================================================================
// Visual bounds & extension-aware align / distribute
// ============================================================================
inline Box emptyBox() {
    return Box(Vec2(1.0, 1.0), Vec2(-1.0, -1.0));
}

inline Box primitiveVisualBounds(const render::Primitive& p) {
    if (p.kind == render::PrimKind::Marker) {
        return p.bounds;
    }
    if (p.style.stroke.enabled) {
        if (!p.bounds.empty() && selection::boxFinite(p.bounds)) return p.bounds;
    }
    // Unstroked filled polygons (e.g. glyph contours such as CO2Me or captions,
    // filled dots, ring fills) and invisible layout rects (text wrap frame,
    // CDXML-EMF frame) use exact vertex bounds without computeBounds()'s
    // unconditional default-stroke inflation.
    Box b = emptyBox();
    auto add = [&](const Vec2& pt) {
        if (!pt.finite()) return;
        if (b.empty()) b = Box(pt, pt);
        else b.add(pt);
    };
    if (p.kind == render::PrimKind::Polygon && !p.subpaths.empty()) {
        for (size_t s = 0; s < p.subpaths.size(); ++s) {
            for (size_t i = 0; i < p.subpaths[s].points.size(); ++i) {
                add(p.subpaths[s].points[i]);
            }
        }
    } else {
        for (size_t i = 0; i < p.points.size(); ++i) add(p.points[i]);
    }
    if (!b.empty()) return b;
    return p.bounds;
}

inline bool textHasRotation(const Document& doc, ObjectId id) {
    const std::string* angle =
        doc.extensions(ObjectRef(ObjectKind::Text, id)).findValue("studio.text.RotationAngle");
    return angle && std::abs(std::atof(angle->c_str())) > 1e-7;
}

inline Box fallbackObjectVisualBounds(const Document& doc, const ObjectRef& ref,
                                      const selection::TextBoundsProvider* textBounds) {
    if (!ref.valid() || !isRefAlive(doc, ref)) return emptyBox();
    if (ref.kind == ObjectKind::Text && textBounds) {
        Box ink;
        if (textBounds->textInkBox(doc, ref.id, &ink) && !ink.empty() && selection::boxFinite(ink)) {
            return ink;
        }
    }
    const ExtensionBag& ex = doc.extensions(ref);
    const double lw = doc.defaultLineWidth() > 0.0 ? doc.defaultLineWidth() : 0.6;
    if (ref.kind == ObjectKind::Arrow) {
        if (ex.find("gfx.shape.params.1")) {
            graphics::ShapeParams p;
            bool ok = false;
            if (graphics::readShape(doc, ref.id, &p, &ok).ok() && ok) {
                const Box b = graphics::shapeBounds(p, graphics::strokeSpecFor(p, lw));
                if (!b.empty() && selection::boxFinite(b)) return b;
            }
        } else if (ex.find("so.push.params.1")) {
            symbols::PushParams p;
            bool ok = false;
            if (symbols::readPush(doc, ref.id, &p, &ok).ok() && ok) {
                Box b(p.begin, p.begin);
                b.add(p.end);
                return selection::inflateBox(b, lw * 0.5);
            }
        } else {
            arrows::ArrowParams p;
            bool ok = false;
            if (arrows::readArrow(doc, ref.id, &p, &ok).ok() && ok) {
                Box b(p.begin, p.begin);
                b.add(p.end);
                for (size_t i = 0; i < p.route.size(); ++i) b.add(p.route[i]);
                if (std::abs(p.arcSagitta) > 1e-12) b.add(arrows::arcMidpoint(p.begin, p.end, p.arcSagitta));
                return selection::inflateBox(b, lw * 0.5);
            }
        }
    } else if (ref.kind == ObjectKind::Bracket) {
        graphics::BracketParams p;
        bool ok = false;
        if (graphics::readBracket(doc, ref.id, &p, &ok).ok() && ok) {
            const double textSize = doc.defaultTextSize() > 0.0 ? doc.defaultTextSize() : 10.0;
            const Box b = graphics::bracketBounds(p, graphics::strokeSpecFor(p, lw), textSize);
            if (!b.empty() && selection::boxFinite(b)) return b;
        }
    } else if (ref.kind == ObjectKind::Symbol) {
        if (experimental::isFigureObject(doc, ref)) {
            const Box b = experimental::figureObjectBounds(doc, ref.id);
            if (!b.empty() && selection::boxFinite(b)) return b;
        } else {
            symbols::SymbolParams p;
            bool ok = false;
            if (symbols::readSymbol(doc, ref.id, &p, &ok).ok() && ok) {
                symbols::ShapeGeometry g;
                if (symbols::buildSymbolGeometry(p, lw, symbols::Tessellation(), &g).ok() &&
                    !g.bounds.empty() && selection::boxFinite(g.bounds)) {
                    return g.bounds;
                }
            }
        }
    } else if (ref.kind == ObjectKind::Orbital) {
        symbols::OrbitalParams p;
        bool ok = false;
        if (symbols::readOrbital(doc, ref.id, &p, &ok).ok() && ok) {
            symbols::ShapeGeometry g;
            if (symbols::buildOrbitalGeometry(p, lw, symbols::Tessellation(), &g).ok() &&
                !g.bounds.empty() && selection::boxFinite(g.bounds)) {
                return g.bounds;
            }
        }
    } else if (ref.kind == ObjectKind::BioShape) {
        biodraw::BioShapeParams p;
        bool ok = false;
        if (biodraw::readBioShape(doc, ref.id, &p, &ok).ok() && ok) {
            const Box b = biodraw::frameAabb(p);
            if (!b.empty() && selection::boxFinite(b)) return b;
        }
    } else if (ref.kind == ObjectKind::Table) {
        graphics::TableData t;
        bool ok = false;
        if (graphics::readTable(doc, ref.id, &t, &ok).ok() && ok) {
            if (!t.grid.frame.empty() && selection::boxFinite(t.grid.frame)) return t.grid.frame;
        }
    }
    return selection::objectBounds(doc, ref);
}

inline std::set<ObjectRef> expandVisualScope(const Document& doc, const std::vector<ObjectRef>& refs) {
    std::set<ObjectRef> scope;
    std::vector<ObjectRef> pending;
    auto push = [&](const ObjectRef& r) {
        if (r.valid() && isRefAlive(doc, r) && scope.insert(r).second) pending.push_back(r);
    };
    for (size_t i = 0; i < refs.size(); ++i) push(refs[i]);
    bool hasAtoms = false;
    while (!pending.empty()) {
        const ObjectRef r = pending.back();
        pending.pop_back();
        if (r.kind == ObjectKind::Atom) hasAtoms = true;
        if (r.kind == ObjectKind::Group) {
            const GroupRecord* g = doc.groups().alive(r.id);
            if (g) {
                for (size_t i = 0; i < g->members.size(); ++i) push(g->members[i]);
            }
        } else if (r.kind == ObjectKind::Bond) {
            const BondRecord* b = doc.bonds().alive(r.id);
            if (b) {
                push(ObjectRef(ObjectKind::Atom, b->beginAtom));
                push(ObjectRef(ObjectKind::Atom, b->endAtom));
            }
        } else if (r.kind == ObjectKind::Table) {
            const TableRecord* t = doc.tables().alive(r.id);
            if (t) {
                for (size_t i = 0; i < t->cells.size(); ++i) {
                    if (t->cells[i] != kInvalidObjectId) push(ObjectRef(ObjectKind::Text, t->cells[i]));
                }
            }
        }
    }
    if (hasAtoms) {
        const std::vector<BondRecord>& bonds = doc.bonds().records();
        for (size_t i = 0; i < bonds.size(); ++i) {
            if (!bonds[i].isAlive()) continue;
            if (scope.count(ObjectRef(ObjectKind::Atom, bonds[i].beginAtom)) &&
                scope.count(ObjectRef(ObjectKind::Atom, bonds[i].endAtom))) {
                scope.insert(ObjectRef(ObjectKind::Bond, bonds[i].id));
            }
        }
    }
    return scope;
}

// Actual rendered visual bounds of one layout unit (or selection subset).
// Uses live rendered scene primitives so rendered shapes, bonds, and visible
// atom labels (e.g. CO2Me) align by their exact on-screen visual extents.
inline Box visualUnitBounds(const Document& doc, const render::Scene* scene,
                            const selection::TextBoundsProvider* textBounds,
                            const std::vector<ObjectRef>& refs) {
    const std::set<ObjectRef> scope = expandVisualScope(doc, refs);
    if (scope.empty()) return emptyBox();

    Box box = emptyBox();
    std::set<ObjectRef> textMeasuredRefs;
    std::set<ObjectRef> sceneMeasuredRefs;

    // For unrotated captions, StudioTextBounds gives exact rich-text / wrap-box
    // metrics (matching alignTextCheck and text-box frame rules).
    for (std::set<ObjectRef>::const_iterator it = scope.begin(); it != scope.end(); ++it) {
        if (it->kind != ObjectKind::Text) continue;
        if (!textBounds || textHasRotation(doc, it->id)) continue;
        Box ink;
        if (textBounds->textInkBox(doc, it->id, &ink) && !ink.empty() && selection::boxFinite(ink)) {
            selection::unionBox(&box, ink);
            textMeasuredRefs.insert(*it);
        }
    }

    if (scene) {
        const std::vector<render::Primitive>& prims = scene->primitives();
        for (size_t i = 0; i < prims.size(); ++i) {
            const render::Primitive& p = prims[i];
            if (!scope.count(p.source) || textMeasuredRefs.count(p.source)) continue;
            const Box pb = primitiveVisualBounds(p);
            if (!pb.empty() && selection::boxFinite(pb)) {
                selection::unionBox(&box, pb);
                sceneMeasuredRefs.insert(p.source);
            }
        }
    }

    // Include atom centers (so unlabeled bare atoms still have valid extents)
    // and fall back to document geometry for any object absent from the scene.
    for (std::set<ObjectRef>::const_iterator it = scope.begin(); it != scope.end(); ++it) {
        if (it->kind == ObjectKind::Group) continue;
        if (it->kind == ObjectKind::Atom) {
            const AtomRecord* atom = doc.atoms().alive(it->id);
            if (atom && atom->position.finite()) {
                selection::unionBox(&box, Box(atom->position, atom->position));
            }
            continue;
        }
        if (textMeasuredRefs.count(*it) || sceneMeasuredRefs.count(*it)) continue;
        const Box fb = fallbackObjectVisualBounds(doc, *it, textBounds);
        if (!fb.empty() && selection::boxFinite(fb)) selection::unionBox(&box, fb);
    }

    return box;
}

struct LayoutUnit {
    std::vector<ObjectRef> refs;
    std::vector<ObjectId> atoms;
    ObjectId boundAtom;
    Box box;
    bool fromGroup;
    bool fromBond;
    LayoutUnit() : boundAtom(kInvalidObjectId), box(emptyBox()), fromGroup(false), fromBond(false) {}
};

struct UnionFind {
    std::vector<size_t> parent;
    std::vector<size_t> rank;
    explicit UnionFind(size_t n) : parent(n), rank(n, 0) {
        for (size_t i = 0; i < n; ++i) parent[i] = i;
    }
    size_t find(size_t x) {
        while (parent[x] != x) {
            parent[x] = parent[parent[x]];
            x = parent[x];
        }
        return x;
    }
    void unite(size_t a, size_t b) {
        a = find(a);
        b = find(b);
        if (a == b) return;
        if (rank[a] < rank[b]) std::swap(a, b);
        parent[b] = a;
        if (rank[a] == rank[b]) ++rank[a];
    }
};

inline void addUniqueAtom(std::vector<ObjectId>* ids, ObjectId id) {
    if (!ids || id == kInvalidObjectId) return;
    if (std::find(ids->begin(), ids->end(), id) == ids->end()) ids->push_back(id);
}

// Split refs into independent layout units with the same connected-fragment
// rules as selection::alignObjects/distributeObjects, plus visual bounding
// boxes from the rendered scene.
inline std::vector<LayoutUnit> buildVisualLayoutUnits(const Document& doc,
                                                      const std::vector<ObjectRef>& refs,
                                                      const render::Scene* scene,
                                                      const selection::TextBoundsProvider* textBounds) {
    std::vector<LayoutUnit> seeds;
    std::set<ObjectRef> seen;
    for (size_t i = 0; i < refs.size(); ++i) {
        const ObjectRef& ref = refs[i];
        if (!ref.valid() || !seen.insert(ref).second || !isRefAlive(doc, ref)) continue;
        LayoutUnit unit;
        if (ref.kind == ObjectKind::Group) {
            std::set<ObjectId> visiting;
            collectGroupLeaves(doc, ref.id, 0, &visiting, &unit.refs);
            if (unit.refs.empty()) continue;
            unit.fromGroup = true;
            for (size_t r = 0; r < unit.refs.size(); ++r) {
                const ObjectRef& leaf = unit.refs[r];
                if (leaf.kind == ObjectKind::Atom) {
                    addUniqueAtom(&unit.atoms, leaf.id);
                } else if (leaf.kind == ObjectKind::Bond) {
                    const BondRecord* bond = doc.bonds().alive(leaf.id);
                    if (bond) {
                        addUniqueAtom(&unit.atoms, bond->beginAtom);
                        addUniqueAtom(&unit.atoms, bond->endAtom);
                    }
                }
            }
        } else if (ref.kind == ObjectKind::Bond) {
            const BondRecord* bond = doc.bonds().alive(ref.id);
            if (!bond) continue;
            unit.refs.push_back(ref);
            unit.fromBond = true;
            addUniqueAtom(&unit.atoms, bond->beginAtom);
            addUniqueAtom(&unit.atoms, bond->endAtom);
        } else {
            unit.refs.push_back(ref);
            if (ref.kind == ObjectKind::Atom) {
                addUniqueAtom(&unit.atoms, ref.id);
            } else if (ref.kind == ObjectKind::Symbol && isAtomBoundChemicalSymbol(doc, ref.id)) {
                bool bindOk = false;
                const symbols::SymbolBinding binding = symbols::symbolBinding(doc, ref.id, &bindOk);
                if (bindOk && binding.bound()) unit.boundAtom = binding.atom;
            }
        }
        seeds.push_back(unit);
    }
    if (seeds.empty()) return std::vector<LayoutUnit>();

    UnionFind uf(seeds.size());
    std::map<ObjectRef, size_t> ownerByRef;
    std::map<ObjectId, size_t> ownerByAtom;
    for (size_t i = 0; i < seeds.size(); ++i) {
        for (size_t r = 0; r < seeds[i].refs.size(); ++r) {
            std::map<ObjectRef, size_t>::iterator found = ownerByRef.find(seeds[i].refs[r]);
            if (found == ownerByRef.end()) ownerByRef[seeds[i].refs[r]] = i;
            else uf.unite(found->second, i);
        }
        for (size_t a = 0; a < seeds[i].atoms.size(); ++a) {
            std::map<ObjectId, size_t>::iterator found = ownerByAtom.find(seeds[i].atoms[a]);
            if (found == ownerByAtom.end()) ownerByAtom[seeds[i].atoms[a]] = i;
            else uf.unite(found->second, i);
        }
    }

    // If a bound chemical symbol is selected together with its host atom, keep
    // it attached to that molecule's layout unit.
    for (size_t i = 0; i < seeds.size(); ++i) {
        if (seeds[i].boundAtom == kInvalidObjectId) continue;
        std::map<ObjectId, size_t>::iterator host = ownerByAtom.find(seeds[i].boundAtom);
        if (host != ownerByAtom.end()) uf.unite(host->second, i);
    }

    // Merge atom-only units connected by a live document bond so a complete
    // connected chemical fragment moves as one rigid unit.
    std::vector<bool> atomOnly(seeds.size(), false);
    for (size_t i = 0; i < seeds.size(); ++i) {
        atomOnly[i] = !seeds[i].fromGroup && !seeds[i].fromBond;
        for (size_t r = 0; r < seeds[i].refs.size() && atomOnly[i]; ++r) {
            if (seeds[i].refs[r].kind != ObjectKind::Atom) atomOnly[i] = false;
        }
    }
    std::map<size_t, bool> rootAtomOnly;
    for (size_t i = 0; i < seeds.size(); ++i) {
        const size_t root = uf.find(i);
        std::map<size_t, bool>::iterator found = rootAtomOnly.find(root);
        if (found == rootAtomOnly.end()) rootAtomOnly[root] = atomOnly[i];
        else found->second = found->second && atomOnly[i];
    }
    const std::vector<BondRecord>& bonds = doc.bonds().records();
    for (size_t b = 0; b < bonds.size(); ++b) {
        if (!bonds[b].isAlive()) continue;
        std::map<ObjectId, size_t>::iterator begin = ownerByAtom.find(bonds[b].beginAtom);
        std::map<ObjectId, size_t>::iterator end = ownerByAtom.find(bonds[b].endAtom);
        if (begin == ownerByAtom.end() || end == ownerByAtom.end()) continue;
        const size_t ra = uf.find(begin->second);
        const size_t rb = uf.find(end->second);
        if (ra == rb) continue;
        if (rootAtomOnly[ra] && rootAtomOnly[rb]) uf.unite(ra, rb);
    }

    // Document connected components to distinguish a complete fragment selection
    // (one rigid unit) from a partial subset of atoms (individually alignable).
    std::map<ObjectId, std::vector<ObjectId> > adjacency;
    for (size_t b = 0; b < bonds.size(); ++b) {
        if (!bonds[b].isAlive()) continue;
        adjacency[bonds[b].beginAtom].push_back(bonds[b].endAtom);
        adjacency[bonds[b].endAtom].push_back(bonds[b].beginAtom);
    }
    std::map<ObjectId, int> componentOf;
    std::vector<size_t> componentSize;
    for (std::map<ObjectId, size_t>::const_iterator it = ownerByAtom.begin();
         it != ownerByAtom.end(); ++it) {
        if (componentOf.count(it->first)) continue;
        const int comp = static_cast<int>(componentSize.size());
        size_t count = 0;
        std::vector<ObjectId> pending(1, it->first);
        componentOf[it->first] = comp;
        while (!pending.empty()) {
            const ObjectId atom = pending.back();
            pending.pop_back();
            ++count;
            std::map<ObjectId, std::vector<ObjectId> >::const_iterator near = adjacency.find(atom);
            if (near == adjacency.end()) continue;
            for (size_t n = 0; n < near->second.size(); ++n) {
                const ObjectId next = near->second[n];
                if (componentOf.count(next)) continue;
                componentOf[next] = comp;
                pending.push_back(next);
            }
        }
        componentSize.push_back(count);
    }

    std::map<size_t, LayoutUnit> merged;
    for (size_t i = 0; i < seeds.size(); ++i) {
        const size_t root = uf.find(i);
        LayoutUnit& target = merged[root];
        target.refs.insert(target.refs.end(), seeds[i].refs.begin(), seeds[i].refs.end());
        target.atoms.insert(target.atoms.end(), seeds[i].atoms.begin(), seeds[i].atoms.end());
        target.fromGroup = target.fromGroup || seeds[i].fromGroup;
        target.fromBond = target.fromBond || seeds[i].fromBond;
    }

    std::vector<LayoutUnit> units;
    for (std::map<size_t, LayoutUnit>::iterator it = merged.begin(); it != merged.end(); ++it) {
        LayoutUnit unit = it->second;
        std::sort(unit.refs.begin(), unit.refs.end());
        unit.refs.erase(std::unique(unit.refs.begin(), unit.refs.end()), unit.refs.end());
        std::sort(unit.atoms.begin(), unit.atoms.end());
        unit.atoms.erase(std::unique(unit.atoms.begin(), unit.atoms.end()), unit.atoms.end());

        bool rigid = unit.fromGroup || unit.fromBond;
        if (!rigid) {
            bool onlyAtoms = !unit.refs.empty();
            for (size_t r = 0; r < unit.refs.size(); ++r) {
                if (unit.refs[r].kind != ObjectKind::Atom) {
                    onlyAtoms = false;
                    break;
                }
            }
            if (onlyAtoms) {
                bool complete = !unit.atoms.empty();
                int comp = -1;
                for (size_t a = 0; a < unit.atoms.size(); ++a) {
                    std::map<ObjectId, int>::const_iterator found = componentOf.find(unit.atoms[a]);
                    if (found == componentOf.end()) { complete = false; break; }
                    if (comp < 0) comp = found->second;
                    else if (comp != found->second) { complete = false; break; }
                }
                if (complete && comp >= 0 &&
                    componentSize[static_cast<size_t>(comp)] == unit.atoms.size()) {
                    rigid = true;
                }
            } else {
                rigid = true;
            }
        }

        if (rigid) {
            unit.box = visualUnitBounds(doc, scene, textBounds, unit.refs);
            if (!unit.box.empty()) units.push_back(unit);
            continue;
        }
        for (size_t a = 0; a < unit.atoms.size(); ++a) {
            LayoutUnit one;
            one.refs.push_back(ObjectRef(ObjectKind::Atom, unit.atoms[a]));
            one.atoms.push_back(unit.atoms[a]);
            one.box = visualUnitBounds(doc, scene, textBounds, one.refs);
            if (!one.box.empty()) units.push_back(one);
        }
    }
    return units;
}

inline void addTransformReport(selection::TransformReport* total, const selection::TransformReport& one) {
    if (!total) return;
    total->atomsMoved += one.atomsMoved;
    total->textsMoved += one.textsMoved;
    total->pathsMoved += one.pathsMoved;
    total->annotationsMoved += one.annotationsMoved;
    total->tablesMoved += one.tablesMoved;
    total->groupsTouched += one.groupsTouched;
    total->bondEndpointsMoved += one.bondEndpointsMoved;
    total->bondsUnaffected += one.bondsUnaffected;
    total->textSizesChanged += one.textSizesChanged;
    total->refsSkippedDead += one.refsSkippedDead;
    total->refsSkippedUnsupported += one.refsSkippedUnsupported;
}

inline Error alignVisualObjects(Document& doc, const std::vector<ObjectRef>& refs,
                                selection::AlignMode mode, const render::Scene* scene,
                                const selection::AlignOptions& options,
                                selection::TransformReport* report) {
    selection::TransformReport total;
    const std::vector<LayoutUnit> units =
        buildVisualLayoutUnits(doc, refs, scene, options.textBounds);
    total.objectsConsidered = units.size();
    if (units.size() < 2) {
        if (report) *report = total;
        return Error::success();
    }

    Box reference = emptyBox();
    bool haveReference = false;
    size_t anchored = size_t(-1);
    switch (options.reference) {
    case selection::AlignReference::SelectionBounds: {
        for (size_t i = 0; i < units.size(); ++i) selection::unionBox(&reference, units[i].box);
        haveReference = !reference.empty();
        break;
    }
    case selection::AlignReference::Page: {
        if (!options.page.empty()) { reference = options.page; haveReference = true; }
        break;
    }
    case selection::AlignReference::KeyObject: {
        for (size_t i = 0; i < units.size(); ++i) {
            if (std::find(units[i].refs.begin(), units[i].refs.end(), options.keyObject) !=
                units[i].refs.end()) {
                anchored = i;
                reference = units[i].box;
                break;
            }
        }
        if (anchored == size_t(-1)) {
            std::vector<ObjectRef> single(1, options.keyObject);
            reference = visualUnitBounds(doc, scene, options.textBounds, single);
            haveReference = !reference.empty();
        } else {
            haveReference = !reference.empty();
        }
        break;
    }
    }
    if (!haveReference) {
        if (report) *report = total;
        return Error::success();
    }

    const double kLayoutEpsilon = 1e-9;
    const Vec2 referenceCenter = selection::boxCenter(reference);
    selection::TransformOptions transformOptions;
    transformOptions.textSizePolicy = options.textSizePolicy;
    for (size_t i = 0; i < units.size(); ++i) {
        if (i == anchored) continue;
        const Box& box = units[i].box;
        Vec2 delta(0.0, 0.0);
        switch (mode) {
        case selection::AlignMode::Left:             delta.x = reference.min.x - box.min.x; break;
        case selection::AlignMode::HorizontalCenter: delta.x = referenceCenter.x - selection::boxCenter(box).x; break;
        case selection::AlignMode::Right:            delta.x = reference.max.x - box.max.x; break;
        case selection::AlignMode::Top:              delta.y = reference.min.y - box.min.y; break;
        case selection::AlignMode::VerticalCenter:   delta.y = referenceCenter.y - selection::boxCenter(box).y; break;
        case selection::AlignMode::Bottom:           delta.y = reference.max.y - box.max.y; break;
        }
        if (std::fabs(delta.x) <= kLayoutEpsilon && std::fabs(delta.y) <= kLayoutEpsilon) continue;
        selection::TransformReport one;
        Error e = transformObjects(doc, units[i].refs, selection::Affine2::translation(delta),
                                   transformOptions, &one);
        if (!e.ok()) return e;
        addTransformReport(&total, one);
        ++total.objectsMoved;
    }
    if (report) *report = total;
    return Error::success();
}

inline Error distributeVisualObjects(Document& doc, const std::vector<ObjectRef>& refs,
                                     selection::DistributeMode mode, const render::Scene* scene,
                                     const selection::DistributeOptions& options,
                                     selection::DistributeReport* outReport) {
    selection::DistributeReport report;
    const std::vector<LayoutUnit> units =
        buildVisualLayoutUnits(doc, refs, scene, options.textBounds);
    report.objectsConsidered = units.size();
    report.transform.objectsConsidered = units.size();
    if (units.size() < 3) {
        report.applied = false;
        report.why = "分布需要至少三个可独立移动的对象（当前 " +
                     std::to_string(units.size()) + " 个）";
        if (outReport) *outReport = report;
        return Error::success();
    }

    const bool horizontal = (mode == selection::DistributeMode::HorizontalCenters ||
                             mode == selection::DistributeMode::HorizontalGaps);
    const bool gapsMode = (mode == selection::DistributeMode::HorizontalGaps ||
                           mode == selection::DistributeMode::VerticalGaps);

    std::vector<size_t> order(units.size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::sort(order.begin(), order.end(), [&](size_t a, size_t b) {
        const double ka = gapsMode
            ? (horizontal ? units[a].box.min.x : units[a].box.min.y)
            : (horizontal ? selection::boxCenter(units[a].box).x : selection::boxCenter(units[a].box).y);
        const double kb = gapsMode
            ? (horizontal ? units[b].box.min.x : units[b].box.min.y)
            : (horizontal ? selection::boxCenter(units[b].box).x : selection::boxCenter(units[b].box).y);
        if (ka != kb) return ka < kb;
        const double ma = gapsMode
            ? (horizontal ? units[a].box.max.x : units[a].box.max.y)
            : (horizontal ? units[a].box.min.x : units[a].box.min.y);
        const double mb = gapsMode
            ? (horizontal ? units[b].box.max.x : units[b].box.max.y)
            : (horizontal ? units[b].box.min.x : units[b].box.min.y);
        if (ma != mb) return ma < mb;
        return units[a].refs.front() < units[b].refs.front();
    });

    const double kLayoutEpsilon = 1e-9;
    selection::TransformOptions transformOptions;
    const size_t first = order.front();
    const size_t last = order.back();
    if (gapsMode) {
        double used = 0.0;
        for (size_t i = 0; i < order.size(); ++i) {
            used += horizontal ? units[order[i]].box.width() : units[order[i]].box.height();
        }
        const double start = horizontal ? units[first].box.min.x : units[first].box.min.y;
        const double end = horizontal ? units[last].box.max.x : units[last].box.max.y;
        const double gap = (end - start - used) / static_cast<double>(order.size() - 1);
        if (!std::isfinite(gap)) {
            report.applied = false;
            report.why = "所选对象范围无效，无法分布";
            if (outReport) *outReport = report;
            return Error::success();
        }
        double cursor = start;
        for (size_t i = 0; i < order.size(); ++i) {
            const LayoutUnit& unit = units[order[i]];
            const double current = horizontal ? unit.box.min.x : unit.box.min.y;
            const double delta = cursor - current;
            if (i > 0 && i + 1 < order.size() && std::fabs(delta) > kLayoutEpsilon) {
                const Vec2 d = horizontal ? Vec2(delta, 0.0) : Vec2(0.0, delta);
                selection::TransformReport one;
                Error e = transformObjects(doc, unit.refs, selection::Affine2::translation(d),
                                           transformOptions, &one);
                if (!e.ok()) return e;
                addTransformReport(&report.transform, one);
                ++report.objectsMoved;
            }
            cursor += (horizontal ? unit.box.width() : unit.box.height()) + gap;
        }
    } else {
        const double start = horizontal ? selection::boxCenter(units[first].box).x
                                        : selection::boxCenter(units[first].box).y;
        const double end = horizontal ? selection::boxCenter(units[last].box).x
                                      : selection::boxCenter(units[last].box).y;
        const double step = (end - start) / static_cast<double>(order.size() - 1);
        if (!std::isfinite(step)) {
            report.applied = false;
            report.why = "所选对象范围无效，无法分布";
            if (outReport) *outReport = report;
            return Error::success();
        }
        for (size_t i = 1; i + 1 < order.size(); ++i) {
            const LayoutUnit& unit = units[order[i]];
            const double desired = start + step * static_cast<double>(i);
            const double current = horizontal ? selection::boxCenter(unit.box).x
                                              : selection::boxCenter(unit.box).y;
            const double delta = desired - current;
            if (std::fabs(delta) <= kLayoutEpsilon) continue;
            const Vec2 d = horizontal ? Vec2(delta, 0.0) : Vec2(0.0, delta);
            selection::TransformReport one;
            Error e = transformObjects(doc, unit.refs, selection::Affine2::translation(d),
                                       transformOptions, &one);
            if (!e.ok()) return e;
            addTransformReport(&report.transform, one);
            ++report.objectsMoved;
        }
    }

    report.transform.objectsMoved = report.objectsMoved;
    report.applied = true;
    if (outReport) *outReport = report;
    return Error::success();
}

} // namespace studio_geom

#endif // STUDIO_GEOMETRY_TRANSFORM_HPP
