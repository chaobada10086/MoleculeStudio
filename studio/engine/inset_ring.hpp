#pragma once
#include "next/core/document.hpp"
#include <map>
#include <vector>

namespace studio_inset {
using namespace r62::core;
inline bool marked(const Document& doc,ObjectId bond){
    auto value=doc.extensions(ObjectRef(ObjectKind::Bond,bond)).findValue("pst.attr.MoleculeStudioInsetDash");
    return value&&(*value=="1"||*value=="-1");
}
// Find a decorated cycle through the charge. Branches selected along with the
// ring do not belong to its perimeter. Allow the gap at a saturated carbon.
inline std::vector<ObjectId> chargedRing(const Document& doc,ObjectId owner){
    auto incident=doc.incidentBonds(owner);
    bool styled=false;
    for(auto id:incident)if(marked(doc,id))styled=true;
    if(!styled||incident.size()<2)return {};
    auto peer=[&](ObjectId edge,ObjectId at){
        auto b=doc.bonds().alive(edge);return b->beginAtom==at?b->endAtom:b->beginAtom;
    };
    std::vector<ObjectId> best;
    for(size_t i=0;i<incident.size();++i)for(size_t j=i+1;j<incident.size();++j){
        ObjectId first=peer(incident[i],owner),last=peer(incident[j],owner);
        std::vector<ObjectId> queue{first};
        std::map<ObjectId,ObjectId> parent{{first,owner}};
        std::map<ObjectId,int> missing{{first,int(!marked(doc,incident[i]))+int(!marked(doc,incident[j]))}};
        for(size_t k=0;k<queue.size()&&!parent.count(last);++k){
            auto at=queue[k];
            for(auto edge:doc.incidentBonds(at)){
                auto next=peer(edge,at);
                int gaps=missing[at]+int(!marked(doc,edge));
                if(next==owner||gaps>2||parent.count(next))continue;
                parent[next]=at;missing[next]=gaps;queue.push_back(next);
            }
        }
        if(!parent.count(last))continue;
        std::vector<ObjectId> cycle{owner};
        for(auto at=last;at!=owner;at=parent.at(at))cycle.push_back(at);
        if(int(cycle.size())-missing[last]<3)continue;
        if(best.empty()||cycle.size()<best.size())best=cycle;
    }
    return best;
}

// Resolve a Kekule form of the drawn cyclohexadienyl ion. A saturated
// centre and the formal charge use only sigma bonds. The remaining four
// ring atoms must pair into two double bonds on the marked segment.
inline void dienylOrders(const Document& doc,ObjectId owner,std::map<ObjectId,int>& orders){
    auto ring=chargedRing(doc,owner);
    if(ring.size()!=6)return;
    int saturated=-1;
    std::vector<ObjectId> edges(6);
    for(int i=0;i<6;++i){
        auto id=ring[i];auto a=doc.atoms().alive(id);
        if(a->element!=6||a->semantics.radical||(i&&a->semantics.charge))return;
        auto links=doc.incidentBonds(id);
        if(links.size()==4){
            if(saturated>=0||i==0)return;
            saturated=i;
        }
        for(auto edge:links){
            auto b=doc.bonds().alive(edge);
            auto peer=b->beginAtom==id?b->endAtom:b->beginAtom;
            if(peer==ring[(i+1)%6])edges[i]=edge;
            if(peer!=ring[(i+5)%6]&&peer!=ring[(i+1)%6]&&b->order!=BondOrder::Single)return;
        }
    }
    if(saturated<0||saturated%2==0)return;
    std::map<ObjectId,int> resolved;
    bool needsDouble=false;
    for(int i=0;i<6;++i){
        auto b=doc.bonds().alive(edges[i]);
        if(b->order!=BondOrder::Single&&b->order!=BondOrder::Double&&b->order!=BondOrder::Aromatic)return;
        if(i!=saturated&&(i+1)%6!=saturated&&!marked(doc,edges[i]))return;
        if(i==0||i==saturated)needsDouble=false;
        else needsDouble=!needsDouble;
        resolved[edges[i]]=needsDouble?2:1;
    }
    orders.insert(resolved.begin(),resolved.end());
}
}
