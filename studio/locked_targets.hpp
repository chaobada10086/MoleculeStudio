#pragma once
#include "next/core/document.hpp"
#include <set>
namespace studio_lock {
using namespace r62::core;
inline bool lockedTargets(const Document& doc,const std::vector<ObjectRef>& refs,bool moving){
        auto locked=[&](ObjectId id){return doc.atoms().alive(id)&&doc.extensions({ObjectKind::Atom,id}).findValue("pst.attr.MoleculeStudioLocked");};
        std::set<ObjectRef> seen;auto pending=refs;
        while(!pending.empty()){
            auto ref=pending.back();pending.pop_back();if(!seen.insert(ref).second)continue;
            if(ref.valid()&&doc.extensions(ref).findValue("pst.attr.MoleculeStudioLocked"))return true;
            if(ref.kind==ObjectKind::Bond)if(auto b=doc.bonds().alive(ref.id)){
                bool a=locked(b->beginAtom),z=locked(b->endAtom);if(moving?(a||z):(a&&z))return true;
            }
            if(ref.kind==ObjectKind::Table)if(auto table=doc.tables().alive(ref.id))
                for(auto id:table->cells)if(doc.texts().alive(id))pending.emplace_back(ObjectKind::Text,id);
            if(ref.kind==ObjectKind::Group)if(auto group=doc.groups().alive(ref.id))pending.insert(pending.end(),group->members.begin(),group->members.end());
        }
        return false;
    }
}
