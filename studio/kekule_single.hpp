#pragma once
#include "next/core/document.hpp"

namespace studio {
inline bool reducedKekuleSingle(const r62::core::Document& doc,const r62::core::BondRecord& bond){
    using namespace r62::core;
    if(bond.order!=BondOrder::Single||bond.semantics!=BondSemantics::Aromatic)return false;
    // Older files kept the aromatic flag when an explicit Kekule double was
    // reduced. An isolated aromatic single is not a delocalized bond network.
    for(auto end:{bond.beginAtom,bond.endAtom})for(auto id:doc.incidentBonds(end)){
        if(id==bond.id)continue;
        auto b=doc.bonds().alive(id);
        if(b->order==BondOrder::Aromatic||(b->order==BondOrder::Single&&b->semantics==BondSemantics::Aromatic))return false;
    }
    return true;
}
}
