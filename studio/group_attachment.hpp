#pragma once
#include "engine/hydride_labels.hpp"
#include "nickname_catalog.hpp"
#include "bridge_catalog.hpp"
#include "compound_catalog.hpp"
#include "third_party/tinyxml2/tinyxml2.h"

namespace group_attachment {
inline int ports(const char* fragment){
    tinyxml2::XMLDocument xml;
    if(xml.Parse(fragment)!=tinyxml2::XML_SUCCESS||!xml.RootElement())return 0;
    int count=0;
    for(auto n=xml.RootElement()->FirstChildElement("n");n;n=n->NextSiblingElement("n")){
        auto type=n->Attribute("NodeType");
        if(type&&std::string(type)=="ExternalConnectionPoint")++count;
    }
    return count;
}
inline bool exceeded(const r62::core::Document& doc,r62::core::ObjectId id){
    using namespace r62::core;
    const auto* atom=doc.atoms().alive(id);
    if(!atom)return false;
    const auto label=doc.atomLabel(id);
    if(label.empty()||label==elementSymbol(atom->element))return false;
    if(::studio::hydride_labels::nicknameHydride(*atom,label)||
       (atom->semantics.nodeType==uint8_t(NodeType::Element)&&
        (::studio::hydride_labels::count(atom->element,label)>0||label=="OH"||label=="HO")))return false;
    const auto& attrs=doc.extensions(ObjectRef(ObjectKind::Atom,id));
    const auto used=int(doc.incidentBonds(id).size());
    for(auto key:{"studio.compound.fragment","studio.nickname.fragment"})
        if(auto fragment=attrs.findValue(key))return used>ports(fragment->c_str());
    if(auto bridge=bridgedata::find(label))return used>ports(bridge->fragment);
    if(auto group=nickdata::find(label))return used>ports(group->fragment);
    if(auto compound=compounddata::find(label))return used>ports(compound->fragment);
    return used>1;
}
}
