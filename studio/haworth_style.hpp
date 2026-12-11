#pragma once
#include "engine/mechanism_step.hpp"

namespace haworth_style {
using namespace r62;
using namespace core;

// Follow the editable reference: the lower edge is horizontal and the
// exocyclic handles run along the page's vertical axis.
inline std::vector<Vec2> ringPoints(bool five){
    if(five)return {{-24.24/14.4,0},{-14.84/14.4,9.9/14.4},{14.85/14.4,9.9/14.4},
                    {23.75/14.4,0},{0,-8.9/14.4}};
    return {{-24.24/14.4,0},{-14.84/14.4,9.9/14.4},{14.85/14.4,9.9/14.4},
            {23.75/14.4,0},{14.85/14.4,-8.9/14.4},{-14.84/14.4,-8.9/14.4}};
}

inline bool isForegroundOutlineEdge(size_t a,size_t b){
    if(a>b)std::swap(a,b);
    return (a==0&&b==1)||(a==1&&b==2)||(a==2&&b==3);
}

inline void boldForegroundRingBonds(Document& doc,const std::vector<ObjectId>& orderedRing,
                                    const std::vector<size_t>& outlineIndex){
    if(orderedRing.size()!=outlineIndex.size()||orderedRing.size()<5||orderedRing.size()>6)return;
    const size_t count=orderedRing.size();
    for(size_t i=0;i<count;++i){
        const size_t next=(i+1)%count;
        if(!isForegroundOutlineEdge(outlineIndex[i],outlineIndex[next]))continue;
        const ObjectId bondId=doc.bondBetween(orderedRing[i],orderedRing[next]);
        const auto* edge=doc.bonds().alive(bondId);
        if(edge&&edge->display==BondDisplay::Normal&&edge->stereo==BondStereo::None)
            doc.setBondDisplay(bondId,BondDisplay::Bold);
    }
}

inline void boldForegroundRingBonds(Document& doc,const std::vector<ObjectId>& canonicalRing){
    std::vector<size_t> identity(canonicalRing.size());
    for(size_t i=0;i<identity.size();++i)identity[i]=i;
    boldForegroundRingBonds(doc,canonicalRing,identity);
}

inline int wedge(const BondRecord& bond){return mechanism::step_detail::wedgeDepth(bond);}

inline void markPlain(Document& doc,ObjectId id){
    const auto* bond=doc.bonds().alive(id);
    if(bond&&wedge(*bond))
        doc.extensions(ObjectRef(ObjectKind::Bond,id)).set("pst.attr.MoleculeStudioHaworthPlain","yes");
}

inline int branchDirection(const Document& doc,ObjectId center,ObjectId prev,ObjectId next,
                           ObjectId branch,ObjectId other){
    std::array<ObjectId,4> ids{{prev,next,branch,other}};
    std::array<Vec2,4> points{};
    std::array<int,4> depth{};
    for(size_t i=0;i<ids.size();++i){
        points[i]=doc.atoms().alive(ids[i])->position;
        if(ids[i]==center)continue;  // Implicit H projects at the center.
        const auto* edge=doc.bonds().alive(doc.bondBetween(center,ids[i]));
        if(edge&&edge->beginAtom==center)depth[i]=wedge(*edge);
    }
    const double orientation=mechanism::step_detail::tetrahedralVolume(points,depth);
    // With the ring canonically traversed through the front edge, the sign
    // of this ordered tetrahedron determines above/below for the substituent.
    return orientation>1e-8?-1:orientation<-1e-8?1:0;
}

inline bool findRing(const Document& doc,ObjectId oxygen,ObjectId current,std::vector<ObjectId>& ring){
    for(auto next:doc.neighbours(current)){
        const auto* edge=doc.bonds().alive(doc.bondBetween(current,next));
        if(!edge||edge->order!=BondOrder::Single||edge->semantics!=BondSemantics::Normal)continue;
        if(next==oxygen){if(ring.size()==5||ring.size()==6)return true;continue;}
        const auto* atom=doc.atoms().alive(next);
        if(ring.size()==6||!atom||atom->element!=6||std::find(ring.begin(),ring.end(),next)!=ring.end())continue;
        ring.push_back(next);
        if(findRing(doc,oxygen,next,ring))return true;
        ring.pop_back();
    }
    return false;
}

inline bool projectRing(Document& doc,std::vector<ObjectId> ring){
    const size_t count=ring.size();
    const std::set<ObjectId> members(ring.begin(),ring.end());
    auto position=[&](ObjectId id){return doc.atoms().alive(id)->position;};
    auto exocyclic=[&](ObjectId id){
        auto neighbours=doc.neighbours(id);
        neighbours.erase(std::remove_if(neighbours.begin(),neighbours.end(),[&](ObjectId i){return members.count(i);}),neighbours.end());
        return neighbours;
    };
    int oxygenated=0;
    for(auto id:ring)for(auto outside:exocyclic(id))if(doc.atoms().alive(outside)->element==8){++oxygenated;break;}
    if(oxygenated<2)return false;
    auto anomericScore=[&](ObjectId id){
        int score=0;
        for(auto substituent:exocyclic(id)){
            int element=doc.atoms().alive(substituent)->element;
            if(element==8||element==7||element==16)score+=2;
        }
        return score;
    };
    int left=anomericScore(ring[1]),right=anomericScore(ring.back());
    if(left>right||(left==right&&position(ring[1]).x>position(ring.back()).x))
        std::reverse(ring.begin()+1,ring.end());

    // Starting at oxygen, the traversal goes down the left and then up the
    // right; the same order works for either ring size.
    const bool five=count==5;
    auto outline=ringPoints(five);
    std::vector<size_t> outlineIndex=five?std::vector<size_t>{4,0,1,2,3}:std::vector<size_t>{4,5,0,1,2,3};
    const double unit=doc.defaultBondLength();
    if(!(unit>0))return false;
    Vec2 center,outlineCenter;
    for(size_t i=0;i<count;++i){center=center+position(ring[i]);outlineCenter=outlineCenter+outline[i];}
    center=center*(1./count);outlineCenter=outlineCenter*(1./count);
    std::map<ObjectId,Vec2> proposed;
    for(size_t i=0;i<count;++i)proposed[ring[i]]=center+(outline[outlineIndex[i]]-outlineCenter)*unit;

    for(size_t i=1;i<count;++i){
        auto root=ring[i];auto branches=exocyclic(root);
        if(branches.size()>2)return false;
        std::stable_sort(branches.begin(),branches.end(),[&](ObjectId a,ObjectId b){
            return (doc.atoms().alive(a)->element!=1)>(doc.atoms().alive(b)->element!=1);
        });
        int firstDirection=0;
        for(auto branch:branches){
            const auto delta=position(branch)-position(root);
            int direction=firstDirection?-firstDirection:
                branchDirection(doc,root,ring[i-1],ring[(i+1)%count],branch,branches.size()==2?branches[1]:root);
            if(!direction)direction=std::abs(delta.y)>unit*.15?(delta.y<0?-1:1):i<=2?-1:1;
            std::vector<ObjectId> component{branch};
            std::set<ObjectId> seen{branch};
            for(size_t j=0;j<component.size();++j)for(auto next:doc.neighbours(component[j])){
                if(next==root)continue;
                if(members.count(next)||proposed.count(next))return false;
                if(seen.insert(next).second)component.push_back(next);
            }
            const auto origin=proposed[root];
            int element=doc.atoms().alive(branch)->element;
            double lengthOnAxis=unit*(element==1?.62:.85);
            if(component.size()==1&&(element==1||element==8)){
                // An upward label between the front and back edges must sit
                // within the opening, clear of the opposite ring bond.
                double gap=std::numeric_limits<double>::infinity();
                for(size_t side=0;side<count;++side){
                    auto a=ring[side],b=ring[(side+1)%count];
                    if(a==root||b==root)continue;
                    const auto p=proposed[a],q=proposed[b];
                    if(std::abs(p.x-q.x)<1e-8)continue;
                    const double t=(origin.x-p.x)/(q.x-p.x);
                    if(t<=0||t>=1)continue;
                    const double distance=direction*(p.y+(q.y-p.y)*t-origin.y);
                    if(distance>0)gap=std::min(gap,distance);
                }
                if(gap<lengthOnAxis+unit*.4)lengthOnAxis=std::min(lengthOnAxis,gap*.5);
            }
            if(!firstDirection)firstDirection=direction;
            const double angle=direction*1.57079632679-std::atan2(delta.y,delta.x);
            const auto onAxis=origin+Vec2(0,direction*lengthOnAxis);
            for(auto atom:component){
                auto p=position(atom)-position(branch);
                proposed[atom]=onAxis+Vec2(p.x*std::cos(angle)-p.y*std::sin(angle),p.x*std::sin(angle)+p.y*std::cos(angle));
            }
        }
    }

    // Keep wedge parity in the new layout. Abort degenerate layouts before
    // writing coordinates, so a valid input keeps its original stereochemistry.
    std::set<ObjectId> stereoCenters;
    for(const auto& bond:doc.bonds().records())if(bond.isAlive()&&wedge(bond)&&proposed.count(bond.beginAtom))
        stereoCenters.insert(bond.beginAtom);
    std::vector<ObjectId> flip;
    for(auto id:stereoCenters){
        const auto edges=doc.incidentBonds(id);
        if(edges.size()<3||edges.size()>4)continue;
        std::array<Vec2,4> before{},after{};
        std::array<int,4> depth{};
        auto mapped=[&](ObjectId a){auto found=proposed.find(a);return found==proposed.end()?position(a):found->second;};
        size_t i=0;
        for(auto edge:edges){
            const auto* bond=doc.bonds().alive(edge);
            auto other=bond->beginAtom==id?bond->endAtom:bond->beginAtom;
            before[i]=position(other);after[i]=mapped(other);depth[i]=bond->beginAtom==id?wedge(*bond):0;++i;
        }
        if(i==3){before[i]=position(id);after[i]=mapped(id);}
        auto a=mechanism::step_detail::tetrahedralVolume(before,depth);
        auto b=mechanism::step_detail::tetrahedralVolume(after,depth);
        if(std::abs(a)<1e-8||std::abs(b)<1e-8)return false;
        if(a*b<0)for(auto edge:edges){
            const auto* bond=doc.bonds().alive(edge);
            if(bond->beginAtom==id&&wedge(*bond))flip.push_back(edge);
        }
    }
    for(const auto& point:proposed)doc.setAtomPosition(point.first,point.second);
    for(auto id:flip){
        const auto before=*doc.bonds().alive(id);bool up=wedge(before)>0;
        doc.setBondDisplay(id,up?BondDisplay::WedgeHash:BondDisplay::Wedge);
        doc.setBondStereo(id,up?BondStereo::Down:BondStereo::Up);
    }
    boldForegroundRingBonds(doc,ring,outlineIndex);
    for(auto id:ring)for(auto bond:doc.incidentBonds(id))
        if(doc.bonds().alive(bond)->beginAtom==id)markPlain(doc,bond);
    return true;
}

inline void apply(Document& document){
    auto& flags=document.documentExtensions();
    if(flags.findValue("studio.haworth.layout"))return;
    for(const auto& atom:document.atoms().records()){
        if(!atom.isAlive()||atom.element!=8||document.neighbours(atom.id).size()!=2)continue;
        std::vector<ObjectId> ring{atom.id};
        if(findRing(document,atom.id,atom.id,ring))projectRing(document,ring);
    }
    flags.set("studio.haworth.layout","1");
}
}
