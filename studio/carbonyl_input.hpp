#pragma once
#include "engine/sprout_layout.hpp"

namespace carbonylinput {
using namespace r62::core;
inline Error apply(Document& doc,ObjectId& site,Vec2 origin,ObjectId* terminal=nullptr){
    ObjectId oxygen=kInvalidObjectId,edge=kInvalidObjectId;
    Error e;
    if(site==kInvalidObjectId){
        e=doc.addAtom(origin,6,&site);if(!e.ok())return e;
    }
    auto regular=[&](ObjectId id,int element){
        const auto* atom=doc.atoms().alive(id);
        if(!atom||atom->element!=element||atom->semantics.nodeType!=uint8_t(NodeType::Element)||
           atom->semantics.charge||atom->semantics.radical||atom->semantics.aromatic)return false;
        const auto label=doc.atomLabel(id);
        return label.empty()||label==elementSymbol(element)||(element==8&&(label=="OH"||label=="HO"));
    };
    if(regular(site,8)&&doc.incidentBonds(site).size()==1){
        oxygen=site;edge=doc.incidentBonds(site).front();
        auto bond=doc.bonds().alive(edge);site=bond->beginAtom==oxygen?bond->endAtom:bond->beginAtom;
    }
    if(!regular(site,6))return Error(ErrorCode::Unsupported,"请在碳原子或与碳相连的末端氧上输入 =O");
    int order=0;
    for(auto id:doc.incidentBonds(site)){
        const auto* b=doc.bonds().alive(id);
        if(b->semantics!=BondSemantics::Normal||b->order<BondOrder::Single||b->order>BondOrder::Triple)
            return Error(ErrorCode::Unsupported,"此碳的键级不确定，无法添加羰基");
        auto other=b->beginAtom==site?b->endAtom:b->beginAtom;
        if(b->order==BondOrder::Double&&regular(other,8)&&(oxygen==kInvalidObjectId||oxygen==other)){
            if(terminal)*terminal=other;
            return Error::success();
        }
        order+=int(b->order);
    }
    if(order+(edge==kInvalidObjectId?2:1)>4)return Error(ErrorCode::Unsupported,"再加氧双键将超过碳的四价，请检查所选位置");
    if(edge!=kInvalidObjectId&&doc.bonds().alive(edge)->order!=BondOrder::Single)
        return Error(ErrorCode::Unsupported,"所选氧需要与碳以单键相连");
    if(edge==kInvalidObjectId){
        auto placement=r62::sprout_layout::resolve(doc,site);
        if(!placement.ok)return Error(ErrorCode::Unsupported,placement.rejectReason);
        Vec2 end=doc.atoms().alive(site)->position+direction(placement.directionDeg)*doc.defaultBondLength();
        e=doc.addAtom(end,8,&oxygen);if(!e.ok())return e;
        e=doc.addBond(site,oxygen,&edge);if(!e.ok())return e;
    }
    e=doc.setBondOrder(edge,BondOrder::Double);if(!e.ok())return e;
    e=doc.setBondDisplay(edge,BondDisplay::Normal);if(!e.ok())return e;
    e=doc.setBondStereo(edge,BondStereo::None);if(!e.ok())return e;
    for(auto id:{site,oxygen}){
        auto semantics=doc.atoms().alive(id)->semantics;
        semantics.implicitHydrogens=id==oxygen?0:-1;
        e=doc.setAtomSemantics(id,semantics);if(!e.ok())return e;
        doc.extensions(ObjectRef(ObjectKind::Atom,id)).erase("studio.hydrogens.manual");
    }
    if(!doc.atomLabel(oxygen).empty()&&doc.atomLabel(oxygen)!="O"){
        doc.extensions(ObjectRef(ObjectKind::Atom,oxygen)).erase("studio.atom.runs");
        doc.extensions(ObjectRef(ObjectKind::Atom,oxygen)).erase("studio.label.text");
        e=doc.setAtomLabel(oxygen,"O");
    }
    if(e.ok()&&terminal)*terminal=oxygen;
    return e;
}
}