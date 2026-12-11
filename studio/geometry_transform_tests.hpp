#ifndef STUDIO_GEOMETRY_TRANSFORM_TESTS_HPP
#define STUDIO_GEOMETRY_TRANSFORM_TESTS_HPP

#include "geometry_transform.hpp"
#include "interop.hpp"
#include "next/integration/session.hpp"

#include <cmath>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace studio_geom_tests {

using namespace r62;
using namespace r62::core;

inline void require(bool ok, const std::string& message) {
    if (!ok) throw std::runtime_error("geometry_transform_tests failed: " + message);
}

inline bool near(double a, double b, double tol = 1e-4) {
    return std::fabs(a - b) <= tol;
}

struct SessionTextBounds : selection::TextBoundsProvider {
    text::GlyphCache* cache;
    explicit SessionTextBounds(text::GlyphCache& glyphs) : cache(&glyphs) {}
    bool textInkBox(const Document& document, ObjectId id, Box* out) const override {
        if (!out || !cache) return false;
        const TextRecord* text = document.texts().alive(id);
        if (!text) return false;
        text::LayoutOptions options;
        options.defaultSize = text->size > 0.0 ? text->size : document.defaultTextSize();
        options.defaultFont = text->format.fontName.empty() ? document.defaultFont() : text->format.fontName;
        options.defaultFlags = text->format.flags;
        options.align = core::TextAlign(text->format.align > 3 ? 0 : text->format.align);
        const ExtensionBag& bag = document.extensions(ObjectRef(ObjectKind::Text, id));
        if (const std::string* width = bag.findValue("studio.text.width"))
            options.widthLimit = std::atof(width->c_str());
        if (const std::string* height = bag.findValue("studio.text.LineHeight")) {
            if (std::atof(height->c_str()) > 0.0) {
                options.spacing = text::LineSpacing::Fixed;
                options.fixedLineHeight = std::atof(height->c_str());
            }
        }
        text::RichLayout layout;
        if (!text::layoutRichText(document.runs(id), Vec2(), options, cache, &layout).ok()) return false;
        if (layout.metrics.inkBox.empty() || !selection::boxFinite(layout.metrics.inkBox)) return false;
        Vec2 offset = text->position;
        offset.y -= layout.metrics.firstBaseline;
        if (text->format.align == 1) offset.x -= layout.metrics.width * 0.5;
        else if (text->format.align == 2) offset.x -= layout.metrics.width;
        *out = layout.metrics.inkBox;
        out->min = out->min + offset;
        out->max = out->max + offset;
        if (options.widthLimit > 0.0) {
            const double left = text->position.x -
                (text->format.align == 1 ? options.widthLimit * 0.5
                 : text->format.align == 2 ? options.widthLimit : 0.0);
            out->min.x = left;
            out->max.x = left + options.widthLimit;
            const double inset = std::max(1.0, options.defaultSize * 0.12);
            out->min.y -= inset;
            out->max.y += inset;
        }
        return true;
    }
};

struct BenzeneWithCO2Me {
    std::vector<ObjectId> atoms;
    std::vector<ObjectId> bonds;
    std::vector<ObjectRef> refs;
    ObjectId co2meAtom;
};

inline BenzeneWithCO2Me addSubstitutedBenzene(Document& doc, Vec2 ringCenter, double bondLen) {
    BenzeneWithCO2Me out;
    out.co2meAtom = kInvalidObjectId;
    const double kPi = 3.14159265358979323846;
    // Upright hexagon: vertices at -90, -30, 30, 90, 150, 210 deg (in y-down screen coords).
    for (int i = 0; i < 6; ++i) {
        const double ang = (-90.0 + 60.0 * i) * kPi / 180.0;
        ObjectId id = kInvalidObjectId;
        require(doc.addAtom(Vec2(ringCenter.x + bondLen * std::cos(ang),
                                 ringCenter.y + bondLen * std::sin(ang)), 6, &id).ok(),
                "add benzene ring carbon");
        out.atoms.push_back(id);
        out.refs.push_back(ObjectRef(ObjectKind::Atom, id));
    }
    for (int i = 0; i < 6; ++i) {
        ObjectId bid = kInvalidObjectId;
        require(doc.addBond(out.atoms[i], out.atoms[(i + 1) % 6], &bid).ok(), "add benzene ring bond");
        if (i % 2 == 0) doc.setBondOrder(bid, BondOrder::Double);
        out.bonds.push_back(bid);
        out.refs.push_back(ObjectRef(ObjectKind::Bond, bid));
    }
    // Substituent: ring vertex 1 (top-right) -> CH2 -> vertical up -> CO2Me
    const Vec2 v1 = doc.atoms().alive(out.atoms[1])->position;
    const Vec2 ch2Pos(v1.x + bondLen * std::cos(-30.0 * kPi / 180.0),
                      v1.y + bondLen * std::sin(-30.0 * kPi / 180.0));
    const Vec2 esterPos(ch2Pos.x, ch2Pos.y - bondLen);
    ObjectId ch2 = kInvalidObjectId, ester = kInvalidObjectId;
    ObjectId b1 = kInvalidObjectId, b2 = kInvalidObjectId;
    require(doc.addAtom(ch2Pos, 6, &ch2).ok(), "add CH2");
    require(doc.addAtom(esterPos, 6, &ester).ok(), "add CO2Me carbon");
    require(doc.setAtomLabel(ester, "CO2Me").ok(), "set CO2Me label");
    require(doc.addBond(out.atoms[1], ch2, &b1).ok(), "bond ring-CH2");
    require(doc.addBond(ch2, ester, &b2).ok(), "bond CH2-CO2Me");
    out.atoms.push_back(ch2);
    out.atoms.push_back(ester);
    out.bonds.push_back(b1);
    out.bonds.push_back(b2);
    out.refs.push_back(ObjectRef(ObjectKind::Atom, ch2));
    out.refs.push_back(ObjectRef(ObjectKind::Atom, ester));
    out.refs.push_back(ObjectRef(ObjectKind::Bond, b1));
    out.refs.push_back(ObjectRef(ObjectKind::Bond, b2));
    out.co2meAtom = ester;
    return out;
}

inline ObjectId addCircleShape(Document& doc, Vec2 center, double radius) {
    const graphics::ShapePresetSpec* spec = graphics::shapePresetByCommand("chooseDrawingTool_Circle_Hollow");
    require(spec != 0, "circle preset exists");
    const graphics::ShapeParams params = graphics::resolveShapePreset(
        spec->presetId,
        Vec2(center.x - radius, center.y - radius),
        Vec2(center.x + radius, center.y + radius),
        doc.defaultLineWidth());
    ObjectId id = kInvalidObjectId;
    require(graphics::addShape(doc, params, doc.defaultLineWidth(), &id).ok(), "add circle shape");
    return id;
}

inline std::vector<double> bondLengths(const Document& doc, const std::vector<ObjectId>& bonds) {
    std::vector<double> out;
    for (size_t i = 0; i < bonds.size(); ++i) {
        const BondRecord* b = doc.bonds().alive(bonds[i]);
        require(b != 0, "bond alive");
        const AtomRecord* a = doc.atoms().alive(b->beginAtom);
        const AtomRecord* z = doc.atoms().alive(b->endAtom);
        require(a != 0 && z != 0, "bond endpoints alive");
        out.push_back(length(z->position - a->position));
    }
    return out;
}

inline void testAlignCircleAndSubstitutedBenzene() {
    integration::Session s;
    s.doc.setDefaultBondLength(20.0);
    s.doc.setDefaultTextSize(10.0);

    const ObjectId circleId = addCircleShape(s.doc, Vec2(40.0, 50.0), 18.0);
    const ObjectRef circleRef(ObjectKind::Arrow, circleId);
    const BenzeneWithCO2Me mol = addSubstitutedBenzene(s.doc, Vec2(160.0, 120.0), 20.0);
    s.doc.rebuildDerived();
    s.refresh();

    // Confirm CO2Me visual ink extends significantly past the atom center (right and top).
    const Vec2 co2meCenter = s.doc.atoms().alive(mol.co2meAtom)->position;
    const Box molVisual0 = studio_geom::visualUnitBounds(s.doc, &s.scene, 0, mol.refs);
    const Box molGeom0 = selection::selectionBounds(s.doc, mol.refs);
    require(molVisual0.max.x > co2meCenter.x + 12.0, "CO2Me label extends visual right bound");
    require(molVisual0.min.y < co2meCenter.y - 2.0, "CO2Me label extends visual top bound");
    require(molVisual0.max.x > molGeom0.max.x + 10.0, "visual right exceeds bare atom geometry");

    const std::vector<double> initialBondLens = bondLengths(s.doc, mol.bonds);
    graphics::ShapeParams circle0;
    bool circleOk = false;
    require(graphics::readShape(s.doc, circleId, &circle0, &circleOk).ok() && circleOk, "read initial circle");
    const double initialCircleRadius = circle0.frame.halfWidth();

    std::vector<ObjectRef> selection;
    selection.push_back(circleRef);
    selection.insert(selection.end(), mol.refs.begin(), mol.refs.end());

    // Exercise all 6 alignment modes + single-step undo/redo on each mode.
    for (int modeIdx = 0; modeIdx < 6; ++modeIdx) {
        const selection::AlignMode mode = static_cast<selection::AlignMode>(modeIdx);
        const uint64_t digestBefore = s.doc.digest();
        const Box circleBefore = studio_geom::visualUnitBounds(s.doc, &s.scene, 0, {circleRef});
        const Box molBefore = studio_geom::visualUnitBounds(s.doc, &s.scene, 0, mol.refs);

        selection::TransformReport report;
        Error err = s.submit(Command("对齐测试", kInvalidateGeometry,
            [&s, selection, mode, &report](CommandContext& c) {
                SessionTextBounds metrics(s.glyphs);
                selection::AlignOptions opts;
                opts.textBounds = &metrics;
                Error e = studio_geom::alignVisualObjects(c.document, selection, mode, &s.scene, opts, &report);
                return e.ok() ? CommandResult::success() : CommandResult::fail(e.code, e.message);
            }), "对齐测试");
        require(err.ok(), "align submit succeeded");
        require(report.objectsConsidered == 2, "circle + connected benzene form exactly 2 layout units");

        const Box circleAfter = studio_geom::visualUnitBounds(s.doc, &s.scene, 0, {circleRef});
        const Box molAfter = studio_geom::visualUnitBounds(s.doc, &s.scene, 0, mol.refs);

        auto edge = [&](const Box& b) {
            switch (mode) {
            case selection::AlignMode::Left:             return b.min.x;
            case selection::AlignMode::HorizontalCenter: return (b.min.x + b.max.x) * 0.5;
            case selection::AlignMode::Right:            return b.max.x;
            case selection::AlignMode::Top:              return b.min.y;
            case selection::AlignMode::VerticalCenter:   return (b.min.y + b.max.y) * 0.5;
            case selection::AlignMode::Bottom:           return b.max.y;
            }
            return 0.0;
        };
        require(near(edge(circleAfter), edge(molAfter), 1e-4),
                "visual edges match after align mode " + std::to_string(modeIdx));

        // Verify Circle size & form preserved (not stretched) and actually moved via extension bag.
        graphics::ShapeParams circleNow;
        bool okNow = false;
        require(graphics::readShape(s.doc, circleId, &circleNow, &okNow).ok() && okNow, "read aligned circle");
        require(near(circleNow.frame.halfWidth(), initialCircleRadius, 1e-6) &&
                near(circleNow.frame.halfHeight(), initialCircleRadius, 1e-6),
                "circle radius unchanged after align");
        require(near(circleAfter.width(), circleBefore.width(), 1e-4) &&
                near(circleAfter.height(), circleBefore.height(), 1e-4),
                "circle visual dimensions unchanged after align");

        // Verify substituted benzene moved rigidly without stretching any bond.
        const std::vector<double> afterLens = bondLengths(s.doc, mol.bonds);
        require(afterLens.size() == initialBondLens.size(), "bond count preserved");
        for (size_t i = 0; i < afterLens.size(); ++i) {
            require(near(afterLens[i], initialBondLens[i], 1e-6), "bond length preserved after align");
        }
        require(near(molAfter.width(), molBefore.width(), 1e-3) &&
                near(molAfter.height(), molBefore.height(), 1e-3),
                "molecule visual dimensions unchanged after align");
        require(s.doc.atomLabel(mol.co2meAtom) == "CO2Me", "CO2Me label preserved");

        // Verify atomic undo & redo restore exact document digest.
        const uint64_t digestAfter = s.doc.digest();
        if (report.objectsMoved > 0) {
            require(digestAfter != digestBefore, "align changed document digest");
            require(s.undo().ok() && s.doc.digest() == digestBefore, "undo restores exact pre-align digest");
            require(s.undo(true).ok() && s.doc.digest() == digestAfter, "redo restores exact aligned digest");
            require(s.undo().ok() && s.doc.digest() == digestBefore, "reset to initial geometry");
        }
    }

    // Verify selecting ONLY the connected molecule is treated as 1 unit (no collapse).
    {
        const uint64_t digestBefore = s.doc.digest();
        selection::TransformReport report;
        SessionTextBounds metrics(s.glyphs);
        selection::AlignOptions opts;
        opts.textBounds = &metrics;
        require(studio_geom::alignVisualObjects(s.doc, mol.refs, selection::AlignMode::Left,
                                                &s.scene, opts, &report).ok(),
                "single molecule align call");
        require(report.objectsConsidered == 1 && report.objectsMoved == 0,
                "single connected fragment treated as 1 unit without collapsing");
        require(s.doc.digest() == digestBefore, "single molecule align leaves digest unchanged");
    }

    // Verify partial atom-only selection still aligns individual atoms (existing T05 semantics).
    {
        const std::vector<ObjectRef> partial = {
            ObjectRef(ObjectKind::Atom, mol.atoms[0]),
            ObjectRef(ObjectKind::Atom, mol.atoms[2])
        };
        const uint64_t digestBefore = s.doc.digest();
        selection::TransformReport report;
        require(s.submit(Command("局部对齐", kInvalidateGeometry,
            [&s, partial, &report](CommandContext& c) {
                SessionTextBounds metrics(s.glyphs);
                selection::AlignOptions opts;
                opts.textBounds = &metrics;
                Error e = studio_geom::alignVisualObjects(c.document, partial, selection::AlignMode::Left,
                                                          &s.scene, opts, &report);
                return e.ok() ? CommandResult::success() : CommandResult::fail(e.code, e.message);
            }), "局部对齐").ok(), "partial atom align submit");
        require(report.objectsConsidered == 2 && report.objectsMoved == 1,
                "partial atom selection aligns individually");
        require(near(s.doc.atoms().alive(mol.atoms[0])->position.x,
                     s.doc.atoms().alive(mol.atoms[2])->position.x, 1e-5),
                "partial atoms aligned in X");
        require(s.undo().ok() && s.doc.digest() == digestBefore, "partial align undoes cleanly");
    }
}

inline void testDistributeCircleBenzeneAndRect() {
    integration::Session s;
    s.doc.setDefaultBondLength(20.0);
    s.doc.setDefaultTextSize(10.0);

    const ObjectId circleId = addCircleShape(s.doc, Vec2(30.0, 40.0), 16.0);
    const ObjectRef circleRef(ObjectKind::Arrow, circleId);
    const BenzeneWithCO2Me mol = addSubstitutedBenzene(s.doc, Vec2(120.0, 90.0), 20.0);
    const graphics::ShapePresetSpec* rectSpec =
        graphics::shapePresetByCommand("chooseDrawingTool_Rectangle_Hollow");
    require(rectSpec != 0, "rect preset exists");
    ObjectId rectId = kInvalidObjectId;
    require(graphics::addShape(s.doc,
        graphics::resolveShapePreset(rectSpec->presetId, Vec2(310.0, 170.0), Vec2(350.0, 210.0), s.doc.defaultLineWidth()),
        s.doc.defaultLineWidth(), &rectId).ok(), "add rect shape");
    const ObjectRef rectRef(ObjectKind::Arrow, rectId);

    s.doc.rebuildDerived();
    s.refresh();

    std::vector<ObjectRef> selection;
    selection.push_back(circleRef);
    selection.insert(selection.end(), mol.refs.begin(), mol.refs.end());
    selection.push_back(rectRef);

    const std::vector<double> initialLens = bondLengths(s.doc, mol.bonds);

    for (int modeIdx = 0; modeIdx < 4; ++modeIdx) {
        const selection::DistributeMode mode = static_cast<selection::DistributeMode>(modeIdx);
        const uint64_t digestBefore = s.doc.digest();
        selection::DistributeReport report;
        Error err = s.submit(Command("分布测试", kInvalidateGeometry,
            [&s, selection, mode, &report](CommandContext& c) {
                SessionTextBounds metrics(s.glyphs);
                selection::DistributeOptions opts;
                opts.textBounds = &metrics;
                Error e = studio_geom::distributeVisualObjects(c.document, selection, mode,
                                                               &s.scene, opts, &report);
                if (!e.ok()) return CommandResult::fail(e.code, e.message);
                if (!report.applied) return CommandResult::fail(ErrorCode::Unsupported, report.why);
                return CommandResult::success();
            }), "分布测试");
        require(err.ok() && report.applied && report.objectsConsidered == 3,
                "distribute applied across 3 units for mode " + std::to_string(modeIdx));

        const Box b0 = studio_geom::visualUnitBounds(s.doc, &s.scene, 0, {circleRef});
        const Box b1 = studio_geom::visualUnitBounds(s.doc, &s.scene, 0, mol.refs);
        const Box b2 = studio_geom::visualUnitBounds(s.doc, &s.scene, 0, {rectRef});

        if (mode == selection::DistributeMode::HorizontalCenters) {
            const double c0 = (b0.min.x + b0.max.x) * 0.5;
            const double c1 = (b1.min.x + b1.max.x) * 0.5;
            const double c2 = (b2.min.x + b2.max.x) * 0.5;
            require(near(c1 - c0, c2 - c1, 1e-3), "horizontal visual centers evenly spaced");
        } else if (mode == selection::DistributeMode::VerticalCenters) {
            const double c0 = (b0.min.y + b0.max.y) * 0.5;
            const double c1 = (b1.min.y + b1.max.y) * 0.5;
            const double c2 = (b2.min.y + b2.max.y) * 0.5;
            require(near(c1 - c0, c2 - c1, 1e-3), "vertical visual centers evenly spaced");
        } else if (mode == selection::DistributeMode::HorizontalGaps) {
            require(near(b1.min.x - b0.max.x, b2.min.x - b1.max.x, 1e-3),
                    "horizontal visual gaps evenly spaced (accounting for CO2Me)");
        } else if (mode == selection::DistributeMode::VerticalGaps) {
            require(near(b1.min.y - b0.max.y, b2.min.y - b1.max.y, 1e-3),
                    "vertical visual gaps evenly spaced (accounting for CO2Me)");
        }

        const std::vector<double> afterLens = bondLengths(s.doc, mol.bonds);
        for (size_t i = 0; i < afterLens.size(); ++i) {
            require(near(afterLens[i], initialLens[i], 1e-6), "distribute preserves bond lengths");
        }
        const uint64_t digestAfter = s.doc.digest();
        require(s.undo().ok() && s.doc.digest() == digestBefore, "distribute undo restores digest");
        require(s.undo(true).ok() && s.doc.digest() == digestAfter, "distribute redo restores digest");
        require(s.undo().ok() && s.doc.digest() == digestBefore, "reset after distribute");
    }
}

// Simulate bottom-right selection-box handle drag using the exact same pivot and
// affine transform math as studio/selection_transform.hpp.
inline void dragBottomRightHandle(integration::Session& s, double factor) {
    require(!s.selected.empty(), "selection non-empty for handle drag");
    const Box rawBox = studioio::selectionBounds(s);
    require(!rawBox.empty(), "selection bounds non-empty");
    const Vec2 pivot = rawBox.min; // opposite corner of handle 7 (bottom-right)
    const selection::Affine2 matrix = selection::Affine2::scaling(pivot, factor, factor);
    const std::vector<ObjectRef> refs = s.selected;
    Error e = s.submit(Command("选区缩放/旋转", kInvalidateGeometry,
        [refs, matrix](CommandContext& c) {
            selection::TransformOptions opts;
            Error r = studio_geom::transformObjects(c.document, refs, matrix, opts);
            return r.ok() ? CommandResult::success() : CommandResult::fail(r.code, r.message);
        }), "选区缩放/旋转");
    require(e.ok(), "selection scale command succeeded");
}

inline void testSymbolGraphicScalingAndShrink() {
    const char* symbolCommands[] = {
        "chooseSymbolTool_CirclePlus",
        "chooseSymbolTool_CircleMinus",
        "chooseSymbolTool_Radical",
        "chooseSymbolTool_Plus",
        "chooseSymbolTool_Minus",
        "chooseSymbolTool_DoubleRadical",
        "chooseSymbolTool_RadicalCation",
        "chooseSymbolTool_RadicalAnion",
        "chooseSymbolTool_Attachment_Diamond",
        "chooseSymbolTool_PolymerBeadAttachmentPoint"
    };
    const size_t count = sizeof(symbolCommands) / sizeof(symbolCommands[0]);

    for (size_t i = 0; i < count; ++i) {
        integration::Session s;
        s.doc.setDefaultTextSize(10.0);
        const symbols::SymbolPresetSpec* spec = symbols::symbolPresetByCommand(symbolCommands[i]);
        require(spec != 0, std::string("symbol preset exists: ") + symbolCommands[i]);
        const symbols::SymbolParams initial =
            symbols::resolveSymbolPreset(spec->presetId, Vec2(100.0, 100.0), s.doc.defaultTextSize());
        ObjectId symId = kInvalidObjectId;
        require(symbols::addSymbol(s.doc, initial, s.doc.defaultLineWidth(), &symId).ok(),
                std::string("add symbol: ") + symbolCommands[i]);
        s.refresh();
        s.selected = {ObjectRef(ObjectKind::Symbol, symId)};

        require(!studio_geom::isAtomBoundChemicalSymbol(s.doc, symId),
                std::string("canvas symbol is not atom-bound: ") + symbolCommands[i]);
        require(!studio_geom::supportsNonUniformScale(s.doc, s.selected),
                std::string("canvas symbol preserves proportional scaling: ") + symbolCommands[i]);

        const Box b0 = studioio::selectionBounds(s);
        const uint64_t digest0 = s.doc.digest();
        require(!b0.empty() && b0.width() > 0.0 && b0.height() > 0.0, "initial symbol bounds valid");

        // 1. Direct shrink from default size (1.0 -> 0.45) via bottom-right handle
        dragBottomRightHandle(s, 0.45);
        symbols::SymbolParams directShrunk;
        bool ok = false;
        require(symbols::readSymbol(s.doc, symId, &directShrunk, &ok).ok() && ok, "read direct-shrunk symbol");
        require(near(directShrunk.scale, 0.45, 1e-6), std::string("direct-shrunk scale == 0.45: ") + symbolCommands[i]);
        const Box bDirectShrunk = studioio::selectionBounds(s);
        const bool horizontalOnly = (spec->kind == symbols::SymbolKind::Sign && spec->sign == symbols::GlyphSign::Minus) ||
                                    spec->kind == symbols::SymbolKind::Bar;
        require(bDirectShrunk.width() < b0.width(), std::string("direct shrink reduced visual width: ") + symbolCommands[i]);
        if (!horizontalOnly) {
            require(bDirectShrunk.height() < b0.height(), std::string("direct shrink reduced visual height: ") + symbolCommands[i]);
        }
        require(near(bDirectShrunk.min.x, b0.min.x, 0.8) && near(bDirectShrunk.min.y, b0.min.y, 0.8),
                std::string("top-left anchor preserved on direct shrink: ") + symbolCommands[i]);
        require(s.undo().ok() && s.doc.digest() == digest0, "undo direct shrink restores exact initial digest");

        // 2. Enlarge via bottom-right handle (2.4x)
        dragBottomRightHandle(s, 2.4);
        symbols::SymbolParams grown;
        require(symbols::readSymbol(s.doc, symId, &grown, &ok).ok() && ok, "read grown symbol");
        require(near(grown.scale, 2.4, 1e-6), std::string("grown scale == 2.4: ") + symbolCommands[i]);
        const Box bGrown = studioio::selectionBounds(s);
        require(bGrown.width() > b0.width() * 1.7,
                std::string("visual width grew substantially: ") + symbolCommands[i]);
        if (!horizontalOnly) {
            require(bGrown.height() > b0.height() * 1.5,
                    std::string("visual height grew substantially: ") + symbolCommands[i]);
        }
        // Top-left anchor stays pinned (within half-stroke delta).
        require(near(bGrown.min.x, b0.min.x, 0.8) && near(bGrown.min.y, b0.min.y, 0.8),
                std::string("top-left anchor preserved on enlarge: ") + symbolCommands[i]);
        if (spec->kind == symbols::SymbolKind::Ring || spec->kind == symbols::SymbolKind::Dot) {
            require(near(bGrown.width(), bGrown.height(), 1e-2),
                    std::string("circular proportions preserved on enlarge: ") + symbolCommands[i]);
        }

        // 3. Shrink from enlarged state via bottom-right handle (0.25x -> 0.6x of original)
        const uint64_t digestGrown = s.doc.digest();
        dragBottomRightHandle(s, 0.25);
        symbols::SymbolParams shrunk;
        require(symbols::readSymbol(s.doc, symId, &shrunk, &ok).ok() && ok, "read shrunk symbol");
        require(near(shrunk.scale, 0.6, 1e-6), std::string("shrunk scale == 0.6: ") + symbolCommands[i]);
        const Box bShrunk = studioio::selectionBounds(s);
        require(bShrunk.width() < b0.width(),
                std::string("visual width shrunk below original size: ") + symbolCommands[i]);
        if (!horizontalOnly) {
            require(bShrunk.height() < b0.height(),
                    std::string("visual height shrunk below original size: ") + symbolCommands[i]);
        }
        require(near(bShrunk.min.x, bGrown.min.x, 0.8) && near(bShrunk.min.y, bGrown.min.y, 0.8),
                std::string("top-left anchor preserved on shrink: ") + symbolCommands[i]);
        if (spec->kind == symbols::SymbolKind::Ring || spec->kind == symbols::SymbolKind::Dot) {
            require(near(bShrunk.width(), bShrunk.height(), 1e-2),
                    std::string("circular proportions preserved on shrink: ") + symbolCommands[i]);
        }

        // 4. Undo shrink -> back to grown; undo enlarge -> back to exact initial digest.
        require(s.undo().ok() && s.doc.digest() == digestGrown, "undo shrink restores grown state");
        require(s.undo().ok() && s.doc.digest() == digest0, "undo enlarge restores initial state");
        symbols::SymbolParams restored;
        require(symbols::readSymbol(s.doc, symId, &restored, &ok).ok() && ok && near(restored.scale, 1.0, 1e-6),
                "undo restores initial symbol scale");
    }
}

inline void testDistinguishAtomChargeFromCanvasGraphic() {
    integration::Session s;
    s.doc.setDefaultBondLength(20.0);
    s.doc.setDefaultTextSize(10.0);

    // Case A: Atom with attached chemical charge (via SymbolTool binding: so.bind.1 + atom.semantics.charge)
    ObjectId atomA = kInvalidObjectId, atomB = kInvalidObjectId, bondAB = kInvalidObjectId;
    require(s.doc.addAtom(Vec2(100.0, 100.0), 7, &atomA).ok(), "add N atom");
    require(s.doc.addAtom(Vec2(120.0, 100.0), 6, &atomB).ok(), "add C atom");
    require(s.doc.addBond(atomA, atomB, &bondAB).ok(), "add N-C bond");

    const symbols::SymbolPresetSpec* plusSpec = symbols::symbolPresetByCommand("chooseSymbolTool_CirclePlus");
    require(plusSpec != 0, "CirclePlus preset");
    ObjectId boundSymId = kInvalidObjectId;
    const symbols::SymbolParams boundInit =
        symbols::resolveSymbolPreset(plusSpec->presetId, Vec2(100.0, 100.0), s.doc.defaultTextSize());
    require(symbols::addSymbol(s.doc, boundInit, s.doc.defaultLineWidth(), &boundSymId).ok(), "add bound symbol");
    symbols::BindOptions bindOpts;
    require(symbols::bindSymbolToAtom(s.doc, boundSymId, atomA, bindOpts, 0).ok(), "bind symbol to atom");
    require(s.doc.atoms().alive(atomA)->semantics.charge == 1, "atom received +1 charge on bind");

    // Also add a free canvas graphic CirclePlus nearby (unbound).
    ObjectId freeSymId = kInvalidObjectId;
    const symbols::SymbolParams freeInit =
        symbols::resolveSymbolPreset(plusSpec->presetId, Vec2(180.0, 100.0), s.doc.defaultTextSize());
    require(symbols::addSymbol(s.doc, freeInit, s.doc.defaultLineWidth(), &freeSymId).ok(), "add free symbol");
    s.refresh();

    require(studio_geom::isAtomBoundChemicalSymbol(s.doc, boundSymId),
            "bound charge symbol is recognized as atom-bound chemical symbol");
    require(!studio_geom::isAtomBoundChemicalSymbol(s.doc, freeSymId),
            "unbound charge symbol is recognized as canvas graphic");

    // Scale both together by 2.0x about (80, 80).
    s.selected = {
        ObjectRef(ObjectKind::Atom, atomA),
        ObjectRef(ObjectKind::Atom, atomB),
        ObjectRef(ObjectKind::Bond, bondAB),
        ObjectRef(ObjectKind::Symbol, boundSymId),
        ObjectRef(ObjectKind::Symbol, freeSymId)
    };
    const uint64_t digestBefore = s.doc.digest();
    dragBottomRightHandle(s, 2.0);

    symbols::SymbolParams boundAfter, freeAfter;
    bool ok1 = false, ok2 = false;
    require(symbols::readSymbol(s.doc, boundSymId, &boundAfter, &ok1).ok() && ok1, "read bound after");
    require(symbols::readSymbol(s.doc, freeSymId, &freeAfter, &ok2).ok() && ok2, "read free after");
    require(near(boundAfter.scale, 1.0, 1e-6),
            "chemical charge attached to atom keeps standard scale (does not distort)");
    require(near(freeAfter.scale, 2.0, 1e-6),
            "free canvas graphic charge scales visually to 2.0x");
    require(s.doc.atoms().alive(atomA)->semantics.charge == 1, "atom charge semantics preserved");
    require(length(boundAfter.position - s.doc.atoms().alive(atomA)->position) < 1e-6,
            "bound symbol translates together with its atom");

    require(s.undo().ok() && s.doc.digest() == digestBefore, "mixed scale undo restores exact digest");

    // Case B: Atom with intrinsic atom.semantics.charge + MoleculeStudioChargeCircle
    s.doc.extensions(ObjectRef(ObjectKind::Atom, atomB)).set("pst.attr.MoleculeStudioChargeCircle", "1");
    AtomSemantics sem = s.doc.atoms().alive(atomB)->semantics;
    sem.charge = -1;
    require(s.doc.setAtomSemantics(atomB, sem).ok(), "set atomB charge -1");
    s.refresh();
    s.selected = {ObjectRef(ObjectKind::Atom, atomA), ObjectRef(ObjectKind::Atom, atomB), ObjectRef(ObjectKind::Bond, bondAB)};
    dragBottomRightHandle(s, 1.5);
    require(s.doc.atoms().alive(atomB)->semantics.charge == -1, "atom intrinsic charge semantics preserved");
}

inline void testGroupedShapeAndSymbolTransform() {
    integration::Session s;
    s.doc.setDefaultTextSize(10.0);
    const ObjectId circleId = addCircleShape(s.doc, Vec2(60.0, 60.0), 15.0);
    const symbols::SymbolPresetSpec* minusSpec = symbols::symbolPresetByCommand("chooseSymbolTool_CircleMinus");
    require(minusSpec != 0, "CircleMinus preset");
    ObjectId minusId = kInvalidObjectId;
    require(symbols::addSymbol(s.doc,
        symbols::resolveSymbolPreset(minusSpec->presetId, Vec2(100.0, 60.0), 10.0),
        s.doc.defaultLineWidth(), &minusId).ok(), "add CircleMinus");

    selection::GroupReport greport;
    require(selection::createGroup(s.doc, {ObjectRef(ObjectKind::Arrow, circleId), ObjectRef(ObjectKind::Symbol, minusId)},
                                   "图形组", &greport).ok(), "create group");
    s.refresh();
    s.selected = {ObjectRef(ObjectKind::Group, greport.group)};

    const uint64_t digestBefore = s.doc.digest();
    dragBottomRightHandle(s, 0.5);

    graphics::ShapeParams circleAfter;
    symbols::SymbolParams minusAfter;
    bool ok1 = false, ok2 = false;
    require(graphics::readShape(s.doc, circleId, &circleAfter, &ok1).ok() && ok1, "read grouped circle");
    require(symbols::readSymbol(s.doc, minusId, &minusAfter, &ok2).ok() && ok2, "read grouped minus");
    require(near(circleAfter.frame.halfWidth(), 7.5, 1e-5), "grouped circle shrunk to 0.5x");
    require(near(minusAfter.scale, 0.5, 1e-5), "grouped CircleMinus shrunk to 0.5x");
    require(s.undo().ok() && s.doc.digest() == digestBefore, "grouped shrink undo restores exact digest");
}

inline void testSymbolRotationAndOtherGraphicTypes() {
    // Verify symbol rotation, orbital scaling, bracket scaling, and mixed align with Text + Symbol + Shape.
    integration::Session s;
    s.doc.setDefaultTextSize(10.0);
    s.doc.setDefaultBondLength(20.0);

    // 1. Rotate a DoubleRadical symbol by 90 degrees and verify visual bounds rotate + undo.
    const symbols::SymbolPresetSpec* drSpec = symbols::symbolPresetByCommand("chooseSymbolTool_DoubleRadical");
    require(drSpec != 0, "DoubleRadical preset");
    ObjectId drId = kInvalidObjectId;
    require(symbols::addSymbol(s.doc,
        symbols::resolveSymbolPreset(drSpec->presetId, Vec2(80.0, 80.0), 10.0),
        s.doc.defaultLineWidth(), &drId).ok(), "add DoubleRadical");
    s.refresh();
    s.selected = {ObjectRef(ObjectKind::Symbol, drId)};
    const Box drBefore = studioio::selectionBounds(s);
    require(drBefore.width() > drBefore.height() + 0.5, "DoubleRadical starts horizontal");
    const uint64_t drDigest = s.doc.digest();
    const selection::Affine2 rot90 = selection::Affine2::rotation(Vec2(80.0, 80.0), -90.0);
    require(s.submit(Command("旋转符号", kInvalidateGeometry,
        [drId, rot90](CommandContext& c) {
            Error e = studio_geom::transformObjects(c.document, {ObjectRef(ObjectKind::Symbol, drId)}, rot90);
            return e.ok() ? CommandResult::success() : CommandResult::fail(e.code, e.message);
        }), "旋转符号").ok(), "rotate DoubleRadical");
    const Box drAfter = studioio::selectionBounds(s);
    require(drAfter.height() > drAfter.width() + 0.5, "DoubleRadical rotated to vertical");
    require(s.undo().ok() && s.doc.digest() == drDigest, "undo DoubleRadical rotation");

    // 2. Scale an Orbital (p_Shaded) up and down + undo.
    const symbols::OrbitalPresetSpec* orbSpec = symbols::orbitalPresetByCommand("chooseOrbitalTool_p_Shaded");
    require(orbSpec != 0, "p_Shaded orbital preset");
    ObjectId orbId = kInvalidObjectId;
    require(symbols::addOrbital(s.doc,
        symbols::resolveOrbitalPreset(orbSpec->presetId, Vec2(160.0, 80.0), 20.0, 10.0),
        s.doc.defaultLineWidth(), &orbId).ok(), "add orbital");
    s.refresh();
    s.selected = {ObjectRef(ObjectKind::Orbital, orbId)};
    const uint64_t orbDigest = s.doc.digest();
    dragBottomRightHandle(s, 0.5);
    symbols::OrbitalParams orbAfter;
    bool ok = false;
    require(symbols::readOrbital(s.doc, orbId, &orbAfter, &ok).ok() && ok && near(orbAfter.scale, 0.5, 1e-6),
            "orbital shrunk to 0.5x");
    require(s.undo().ok() && s.doc.digest() == orbDigest, "undo orbital shrink");

    // 3. Align Text + CirclePlus Symbol + Bracket together using visual bounds.
    ObjectId textId = kInvalidObjectId;
    require(s.doc.addText(Vec2(20.0, 30.0), 12.0, "Yield 95%", &textId).ok(), "add caption");
    const graphics::BracketPresetSpec* brSpec =
        graphics::bracketPresetByCommand("chooseBracketTool_SquareBrackets");
    require(brSpec != 0, "square bracket preset");
    ObjectId brId = kInvalidObjectId;
    require(graphics::addBracket(s.doc,
        graphics::resolveBracketPreset(brSpec->presetId, Vec2(220.0, 140.0), Vec2(260.0, 190.0), s.doc.defaultLineWidth()),
        s.doc.defaultLineWidth(), &brId).ok(), "add bracket");
    s.refresh();

    const std::vector<ObjectRef> mixed = {
        ObjectRef(ObjectKind::Text, textId),
        ObjectRef(ObjectKind::Symbol, drId),
        ObjectRef(ObjectKind::Bracket, brId)
    };
    const uint64_t mixedDigest = s.doc.digest();
    selection::TransformReport rep;
    require(s.submit(Command("混合对齐", kInvalidateGeometry,
        [&s, mixed, &rep](CommandContext& c) {
            SessionTextBounds metrics(s.glyphs);
            selection::AlignOptions opts;
            opts.textBounds = &metrics;
            Error e = studio_geom::alignVisualObjects(c.document, mixed, selection::AlignMode::Top,
                                                      &s.scene, opts, &rep);
            return e.ok() ? CommandResult::success() : CommandResult::fail(e.code, e.message);
        }), "混合对齐").ok(), "mixed visual align");
    SessionTextBounds metrics(s.glyphs);
    const Box bt = studio_geom::visualUnitBounds(s.doc, &s.scene, &metrics, {ObjectRef(ObjectKind::Text, textId)});
    const Box bs = studio_geom::visualUnitBounds(s.doc, &s.scene, &metrics, {ObjectRef(ObjectKind::Symbol, drId)});
    const Box bb = studio_geom::visualUnitBounds(s.doc, &s.scene, &metrics, {ObjectRef(ObjectKind::Bracket, brId)});
    require(near(bt.min.y, bs.min.y, 1e-4) && near(bs.min.y, bb.min.y, 1e-4),
            "Text + Symbol + Bracket align visually on Top edge");
    require(s.undo().ok() && s.doc.digest() == mixedDigest, "undo mixed visual align");
}

inline void testCaptionAlignRegression() {
    integration::Session s;
    s.doc.setDefaultTextSize(12.0);
    ObjectId first = kInvalidObjectId, second = kInvalidObjectId, third = kInvalidObjectId;
    require(s.doc.addText(Vec2(20, 20), 12.0, "A", &first).ok(), "add caption A");
    require(s.doc.addText(Vec2(120, 60), 20.0, "LONG CAPTION", &second).ok(), "add caption B");
    require(s.doc.addText(Vec2(320, 110), 14.0, "MEDIUM", &third).ok(), "add caption C");
    s.doc.rebuildDerived();
    s.refresh();

    SessionTextBounds metrics(s.glyphs);
    auto ink = [&](ObjectId id) {
        Box b = studio_geom::emptyBox();
        require(metrics.textInkBox(s.doc, id, &b), "measure caption ink");
        return b;
    };
    auto align = [&](selection::AlignMode mode) {
        const std::vector<ObjectRef> all = s.all();
        selection::TransformReport rep;
        require(s.submit(Command("文字对齐", kInvalidateGeometry,
            [&s, all, mode, &rep](CommandContext& c) {
                SessionTextBounds m(s.glyphs);
                selection::AlignOptions opts;
                opts.textBounds = &m;
                Error e = studio_geom::alignVisualObjects(c.document, all, mode, &s.scene, opts, &rep);
                return e.ok() ? CommandResult::success() : CommandResult::fail(e.code, e.message);
            }), "文字对齐").ok(), "caption align submit");
    };

    const Box sA = ink(first), sB = ink(second), sC = ink(third);
    require(sA.width() > 0.0 && sB.width() > sA.width() && sC.width() > 0.0, "caption ink widths");
    align(selection::AlignMode::Left);
    const Box lA = ink(first), lB = ink(second), lC = ink(third);
    require(near(lA.min.x, lB.min.x, 1e-6) && near(lB.min.x, lC.min.x, 1e-6), "caption left edges");
    align(selection::AlignMode::Right);
    const Box rA = ink(first), rB = ink(second), rC = ink(third);
    require(near(rA.max.x, rB.max.x, 1e-6) && near(rB.max.x, rC.max.x, 1e-6), "caption right edges");
    align(selection::AlignMode::HorizontalCenter);
    const Box cA = ink(first), cB = ink(second), cC = ink(third);
    const double ca = (cA.min.x + cA.max.x) * 0.5;
    const double cb = (cB.min.x + cB.max.x) * 0.5;
    const double cc = (cC.min.x + cC.max.x) * 0.5;
    require(near(ca, cb, 1e-6) && near(cb, cc, 1e-6), "caption horizontal centers");

    // Wrapped + multiline captions across all 6 modes
    ObjectId ids[3] = {first, second, third};
    for (int k = 0; k < 3; ++k) {
        TextFormat f = s.doc.texts().get(ids[k])->format;
        f.align = static_cast<uint8_t>(ids[k] % 3);
        s.doc.setTextFormat(ids[k], f);
        s.doc.extensions(ObjectRef(ObjectKind::Text, ids[k]))
            .set("studio.text.width", std::to_string(70 + ids[k] * 25));
    }
    TextRun multiline;
    multiline.utf8 = "Long first line\nSecond line\nEnd";
    s.doc.setTextRuns(second, {multiline});
    s.refresh();
    for (int modeIdx = 0; modeIdx < 6; ++modeIdx) {
        align(static_cast<selection::AlignMode>(modeIdx));
        const Box ba = ink(first), bb = ink(second), bc = ink(third);
        auto edge = [&](const Box& b) {
            return modeIdx == 0 ? b.min.x : modeIdx == 1 ? (b.min.x + b.max.x) * 0.5
                 : modeIdx == 2 ? b.max.x : modeIdx == 3 ? b.min.y
                 : modeIdx == 4 ? (b.min.y + b.max.y) * 0.5 : b.max.y;
        };
        require(near(edge(ba), edge(bb), 1e-6) && near(edge(bb), edge(bc), 1e-6),
                "wrapped caption align mode " + std::to_string(modeIdx));
    }
}

inline void runAll() {
    testCaptionAlignRegression();
    testAlignCircleAndSubstitutedBenzene();
    testDistributeCircleBenzeneAndRect();
    testSymbolGraphicScalingAndShrink();
    testDistinguishAtomChargeFromCanvasGraphic();
    testGroupedShapeAndSymbolTransform();
    testSymbolRotationAndOtherGraphicTypes();
}

} // namespace studio_geom_tests

#endif // STUDIO_GEOMETRY_TRANSFORM_TESTS_HPP
