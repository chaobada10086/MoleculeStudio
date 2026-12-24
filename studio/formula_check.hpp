#pragma once
#include <cmath>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

namespace studio_checks {

inline int runFormulaCheck(const std::string& reportPath = std::string()) {
    using r62::core::ObjectId;
    using r62::core::ObjectKind;
    using r62::core::ObjectRef;
    using r62::core::Vec2;
    using r62::integration::Session;

    Session sample;
    ObjectId c1, c2, o, b;
    sample.doc.addAtom(Vec2(), 6, &c1);
    sample.doc.addAtom(Vec2(30, 0), 6, &c2);
    sample.doc.addAtom(Vec2(60, 0), 8, &o);
    sample.doc.addBond(c1, c2, &b);
    sample.doc.addBond(c2, o, &b);

    auto f = studio::analyze(sample.doc, {ObjectRef(ObjectKind::Atom, c1)});
    bool ok = f.valid && f.plain == "C2H6O" && std::abs(f.averageMass - 46.069) < .02;

    for (const char* caption : {"CH\xe2\x82\x82=CHOEt", "CH2=CHOEt", "EtOCH=CH\xe2\x82\x82",
                                "CH\xe2\x82\x82=CHOC\xe2\x82\x82H\xe2\x82\x85",
                                "CH\xe2\x82\x82=CHOCH\xe2\x82\x82\x43H\xe2\x82\x83", "EVE"}) {
        ObjectId textId;
        if (!sample.doc.addText(Vec2(), 11, caption, &textId).ok()) {
            ok = false;
            continue;
        }
        auto ether = studio::analyze(sample.doc, {ObjectRef(ObjectKind::Text, textId)});
        ok = ok && ether.valid && ether.plain == "C4H8O" && std::abs(ether.averageMass - 72.107) < .02;
    }
    ok = ok && studio::captionFormula("CH\xe2\x82\x82=CHOEt?").empty();

    for (const auto& input : std::vector<std::pair<std::string, std::string>>{
             {"v2o5", "V2O5"},
             {"vo2+", "VO2+"},
             {"VO\xe2\x82\x82\xe2\x81\xba", "VO2+"},
             {"VO\xc2\xb2\xe2\x81\xba", "VO+2"},
             {"na2s2o3", "Na2S2O3"},
             {"k2cro4", "K2CrO4"},
             {"na3vo4", "Na3VO4"}}) {
        auto entry = compounddata::find(input.first);
        if (!entry || entry->name != input.second) ok = false;
    }

    ok = ok && chemcompletion::normalize("v2o5", true) == "V2O5" &&
         chemcompletion::normalize("vo2+", true) == "VO2+";

    if (!reportPath.empty()) {
        std::ofstream report(reportPath);
        report << f.plain << " " << f.averageMass << " " << (ok ? "PASS" : "FAIL");
    }
    return ok ? 0 : 3;
}

} // namespace studio_checks
