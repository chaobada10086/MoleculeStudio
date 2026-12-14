#pragma once
#include "next/selection/grouping.hpp"
#include <algorithm>
#include <cmath>
#include <sstream>
#include <stdexcept>
#include <set>
#include <map>
#include <functional>
namespace studio_repeat {
using namespace r62::core;
struct End { ObjectId atom, outside, bond; };
inline ObjectId opposite(const BondRecord& b,ObjectId id){
    return b.beginAtom==id?b.endAtom:b.beginAtom;
}

// Two attachment bonds define an oriented fragment. All internal rings and
// substituents belong to the fragment, including branches off the main path.
using AtomSet=std::set<ObjectId>;
using Fragment=std::vector<ObjectId>;
inline void ensure(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
inline void checkedRepeat(Error error){if(!error.ok())throw std::runtime_error(error.message);}
inline bool connector(const BondRecord& b){
    return b.order==BondOrder::Single&&b.stereo==BondStereo::None&&
        b.display==BondDisplay::Normal&&b.semantics==BondSemantics::Normal;
}
inline std::vector<End> boundaries(const Document& d,const AtomSet& ids){
    std::vector<End> ends;
    for(auto id:ids)for(auto link:d.incidentBonds(id)){
        auto other=opposite(*d.bonds().alive(link),id);
        if(!ids.count(other))ends.push_back({id,other,link});
    }
    return ends;
}
inline AtomSet flank(const Document& d,ObjectId start,const AtomSet& stop){
    AtomSet seen;Fragment stack{start};
    while(!stack.empty()){
        auto id=stack.back();stack.pop_back();
        if(stop.count(id)||!seen.insert(id).second)continue;
        for(auto link:d.incidentBonds(id))stack.push_back(opposite(*d.bonds().alive(link),id));
    }
    return seen;
}
inline void translateFlank(Document& d,const AtomSet& side,Vec2 delta){
    if(length(delta)<1e-9)return;
    for(auto id:side)checkedRepeat(d.setAtomPosition(id,d.atoms().get(id)->position+delta));
    for(auto& g:d.groups().records())if(g.isAlive()&&g.label=="Repeat unit"){
        bool move=false;
        for(auto ref:g.members)if(ref.kind==ObjectKind::Atom&&side.count(ref.id))move=true;
        if(move)for(auto ref:g.members)if(ref.kind==ObjectKind::Text&&d.texts().alive(ref.id))
            checkedRepeat(d.setTextPosition(ref.id,d.texts().get(ref.id)->position+delta));
    }
}
inline void reconnect(Document& d,End e,ObjectId atom){
    auto b=*d.bonds().alive(e.bond);
    checkedRepeat(d.setBondEndpoints(b.id,b.beginAtom==e.atom?atom:b.beginAtom,b.endAtom==e.atom?atom:b.endAtom));
}

// Rebuild the frame from the two current boundary bonds after atom layout.
// Text identities, edited counts and user drag offsets are intentionally kept.
inline Error reflow(Document& d,const AtomSet& moved){
    try{
        for(const auto& g:d.groups().records()){
            if(!g.isAlive()||g.label!="Repeat unit"||g.members.size()<4)continue;
            Fragment unit;std::vector<ObjectRef> captions;
            for(auto r:g.members){
                if(r.kind==ObjectKind::Atom&&d.atoms().alive(r.id))unit.push_back(r.id);
                if(r.kind==ObjectKind::Text&&d.texts().alive(r.id))captions.push_back(r);
            }
            if(unit.empty()||captions.size()!=3)continue;
            auto ends=boundaries(d,AtomSet(unit.begin(),unit.end()));
            if(ends.size()!=2)continue;
            bool affected=moved.count(ends[0].outside)||moved.count(ends[1].outside);
            for(auto id:unit)if(moved.count(id))affected=true;
            if(!affected)continue;
            auto pos=[&](ObjectId id){return d.atoms().alive(id)->position;};
            auto first=ends[0],last=ends[1];
            auto edge=d.bonds().alive(first.bond);
            if(static_cast<const Document&>(d).extensions({ObjectKind::Bond,first.bond}).findValue(
                edge->beginAtom==first.atom?"pst.attr.MoleculeStudioRepeatBegin":"pst.attr.MoleculeStudioRepeatEnd"))std::swap(first,last);
            auto p=pos(first.atom),q=pos(last.atom),entry=p-pos(first.outside);
            auto& bag=d.extensions({ObjectKind::Atom,first.atom});
            auto shape=bag.findValue("pst.attr.MoleculeStudioRepeatShape");
            bool generic=shape&&shape->compare(0,3,"G1 ")==0;
            // Before a subsequent expansion, discard coordinates from the old
            // pose. A generic fragment still needs its ordered template.
            if(generic){
                double norm=dot(entry,entry);if(norm<1e-10)continue;
                std::ostringstream data;data.precision(17);data<<"G1 "<<unit.size()<<" 1";
                for(auto id:unit){
                    auto v=pos(id)-p;
                    data<<" "<<dot(v,entry)/norm<<" "<<(entry.x*v.y-entry.y*v.x)/norm;
                }
                bag.set("pst.attr.MoleculeStudioRepeatShape",data.str());
            }else bag.erase("pst.attr.MoleculeStudioRepeatShape");
            const double size=d.defaultTextSize();
            auto place=[&](int i,Vec2 at,double height,const std::string& rotation){
                auto ref=captions[i];auto& props=d.extensions(ref);
                if(auto value=props.findValue("pst.attr.MoleculeStudioRepeatOffset")){
                    std::istringstream input(*value);double x,y;
                    if(input>>x>>y&&std::isfinite(x)&&std::isfinite(y))at=at+Vec2(x,y);
                }
                checkedRepeat(d.setTextPosition(ref.id,at));
                if(i<2){
                    auto runs=d.runs(ref.id);
                    for(auto& run:runs)run.size=height;
                    checkedRepeat(d.setTextRuns(ref.id,runs));
                    checkedRepeat(d.setTextSize(ref.id,height));
                }
                d.extensions(ref).set("studio.text.RotationAngle",rotation);
            };
            if(unit.size()==1&&d.plainText(captions.front().id)=="("){
                place(0,p+Vec2(-size*.53,size*.30),size,"0");
                place(1,p+Vec2(size*.27,size*.30),size,"0");
                place(2,p+Vec2(size*.65,size*.68),0,"0");
                continue;
            }
            double t=generic?.5:.43;
            Vec2 a=p-entry*t,b=q+(pos(last.outside)-q)*t;
            Vec2 axis=b-a;
            if(length(axis)<1e-6)continue;
            axis=axis*(1./length(axis));
            if(axis.x< -1e-6||(std::abs(axis.x)<=1e-6&&axis.y<0)){std::swap(a,b);axis=axis*(-1.);}
            Vec2 down(-axis.y,axis.x);
            double height=std::max(size*1.12,std::min(length(q-p)*.96,size*1.70));
            if(generic){
                double low=0,high=0;
                for(auto id:unit){
                    double v=dot(pos(id)-a,down);
                    double pad=size*((d.atoms().alive(id)->element!=6||!d.atomLabel(id).empty())?.86:.53);
                    low=std::min(low,v-pad);high=std::max(high,v+pad);
                }
                height=(high-low)/.94;
                a=a+down*((low+high)*.5);b=b+down*((low+high)*.5);
            }
            auto angle=std::to_string(std::lround(std::atan2(axis.y,axis.x)*65536.*180./3.141592653589793));
            place(0,a+down*(height*.27)-axis*(height*.065),height,angle);
            place(1,b+down*(height*.27)-axis*(height*.265),height,angle);
            auto font=d.texts().alive(captions.back().id)->size;
            place(2,b+axis*(height*.065)+down*(height*.45+font*.70),0,angle);
        }
        return Error();
    }catch(const std::exception& e){return Error(ErrorCode::InvalidGeometry,e.what());}
}

inline void copyAppearance(Document& d,ObjectRef src,ObjectRef dst){
    const auto entries=d.extensions(src).entries();
    for(auto& v:entries)if(v.key=="studio.color.override"||v.key=="pst.attr.DoublePosition"||
        v.key=="pst.attr.BoldWidth"||v.key=="pst.attr.MoleculeStudioLonePairs"||
        v.key=="pst.attr.MoleculeStudioChargePosition"||v.key=="pst.attr.MoleculeStudioRadicalPosition")
        d.extensions(dst).set(v.key,v.value);
}
inline std::vector<ObjectRef> expandFragment(Document& d,ObjectId groupId,const std::vector<ObjectRef>& members,
        const Fragment& unit,End first,End last,size_t count,const std::string& shape){
    ensure(unit.size()<=100000/count,"展开后的原子过多，请减小重复次数");
    AtomSet inside(unit.begin(),unit.end());
    auto side=flank(d,last.outside,inside);
    ensure(count==1||!side.count(first.outside),"两端在外部相连，不能延长此片段");
    auto pos=[&](ObjectId id){return d.atoms().get(id)->position;};
    auto origin=pos(first.atom),axis=origin-pos(first.outside);
    Vec2 normal(-axis.y,axis.x);
    std::map<ObjectId,size_t> index;
    std::vector<BondRecord> edges;
    for(size_t i=0;i<unit.size();++i){
        index[unit[i]]=i;
        for(auto link:d.incidentBonds(unit[i])){
            auto b=*d.bonds().alive(link);
            if(b.beginAtom==unit[i]&&inside.count(b.endAtom))edges.push_back(b);
        }
    }
    ensure(index.count(last.atom)&&index.count(first.atom),"重复单元连接点丢失");
    std::istringstream in(shape);std::string tag;size_t width=0,copies=0;
    in>>tag>>width>>copies;
    ensure(tag=="G1"&&width==unit.size()&&copies&&copies<=100000/width,"重复单元骨架已改变");
    std::vector<Vec2> saved;
    for(size_t i=0;i<width*copies;++i){
        double x,y;ensure(bool(in>>x>>y)&&std::isfinite(x)&&std::isfinite(y),"重复单元坐标损坏");
        saved.push_back(origin+axis*x+normal*y);
    }
    auto at=[&](size_t k,size_t i)->Vec2{
        if(!k)return pos(unit[i]);
        if(k<copies)return saved[k*width+i];
        // Extend the final pitch. Alternate the two bond directions for
        // single-atom units to avoid replacing a zigzag by a straight line.
        auto pitch=pos(last.outside)-origin;
        if(width==1&&copies==1)return origin+(pitch+axis)*double(k/2)+pitch*double(k%2);
        if(copies>1)pitch=saved[(copies-1)*width+index.at(first.atom)]-saved[(copies-2)*width+index.at(first.atom)];
        return saved[(copies-1)*width+i]+pitch*double(k-copies+1);
    };
    const auto tailIndex=index.at(last.atom);
    if(count>1)translateFlank(d,side,at(count-1,tailIndex)-pos(last.atom));
    std::vector<ObjectRef> result;
    for(auto id:unit)result.emplace_back(ObjectKind::Atom,id);
    ObjectId tail=last.atom;
    for(size_t k=1;k<count;++k){
        Fragment ids(width);
        for(size_t i=0;i<width;++i){
            auto a=*d.atoms().alive(unit[i]);a.position=at(k,i);a.sourceId=0;
            checkedRepeat(d.addAtomRecord(a,&ids[i]));
            auto label=d.atomLabel(unit[i]);
            if(!label.empty())checkedRepeat(d.setAtomLabel(ids[i],label));
            result.emplace_back(ObjectKind::Atom,ids[i]);
            copyAppearance(d,{ObjectKind::Atom,unit[i]},result.back());
        }
        for(auto b:edges){
            ObjectId id;b.sourceId=0;
            b.beginAtom=ids[index.at(b.beginAtom)];b.endAtom=ids[index.at(b.endAtom)];
            checkedRepeat(d.addBondRecord(b,&id));
            copyAppearance(d,{ObjectKind::Bond,b.id},{ObjectKind::Bond,id});
        }
        ObjectId join;checkedRepeat(d.addBond(tail,ids[index.at(first.atom)],&join));
        tail=ids[tailIndex];
    }
    if(count>1)reconnect(d,last,tail);
    d.extensions({ObjectKind::Atom,first.atom}).erase("pst.attr.MoleculeStudioRepeatShape");
    d.extensions({ObjectKind::Bond,last.bond}).erase(d.bonds().alive(last.bond)->beginAtom==tail?
        "pst.attr.MoleculeStudioRepeatBegin":"pst.attr.MoleculeStudioRepeatEnd");
    r62::selection::GroupReport report;
    r62::selection::ungroup(d,{groupId},false,&report);
    for(auto ref:members)if(ref.kind==ObjectKind::Text)checkedRepeat(d.removeObject(ref));
    return result;
}

inline std::vector<ObjectRef> expand(Document& d,ObjectId groupId){
    const auto* group=d.groups().alive(groupId);
    auto require=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    auto check=[](Error e){if(!e.ok())throw std::runtime_error(e.message);};
    require(group && group->label=="Repeat unit" && !group->members.empty(),"请先选择收起的重复结构");
    const auto members=group->members;
    require(members.back().kind==ObjectKind::Text && d.texts().alive(members.back().id),"缺少重复次数");
    const auto digits=d.plainText(members.back().id);
    require(!digits.empty() && digits.find_first_not_of("0123456789")==std::string::npos,
            "请先双击重复次数，输入正整数后展开");
    const auto count=std::strtoul(digits.c_str(),nullptr,10);
    require(count>0 && count<=10000,"请输入 1 至 10000 的重复次数");
    std::vector<ObjectId> unit;
    for(auto ref:members)if(ref.kind==ObjectKind::Atom && d.atoms().alive(ref.id))unit.push_back(ref.id);
    require(!unit.empty(),"重复单元骨架已改变");
    std::vector<End> ends;
    for(auto id:unit)for(auto link:d.incidentBonds(id)){
        const auto& bond=*d.bonds().alive(link);
        auto other=opposite(bond,id);
        if(std::find(unit.begin(),unit.end(),other)==unit.end())ends.push_back({id,other,link});
    }
    require(ends.size()==2 && ends[0].outside!=ends[1].outside,"展开需要两端的连接键");
    auto exitKey=[&](End e){return d.bonds().alive(e.bond)->beginAtom==e.atom?
        "pst.attr.MoleculeStudioRepeatBegin":"pst.attr.MoleculeStudioRepeatEnd";};
    if(d.extensions(ObjectRef(ObjectKind::Bond,ends[0].bond)).findValue(exitKey(ends[0])))std::swap(ends[0],ends[1]);
    const auto first=ends[0],last=ends[1];
    if(auto shape=static_cast<const Document&>(d).extensions({ObjectKind::Atom,first.atom}).findValue("pst.attr.MoleculeStudioRepeatShape")){
        if(shape->compare(0,3,"G1 ")==0){
            const auto data=*shape;
            return expandFragment(d,groupId,members,unit,first,last,count,data);
        }
    }
    require(unit.size()==1 || unit.size()==2,"重复单元骨架已改变");
    if(unit.front()!=first.atom)std::reverse(unit.begin(),unit.end());
    require(unit.back()==last.atom,"重复结构连接位置已改变");
    const auto pos=[&](ObjectId id){return d.atoms().get(id)->position;};
    const auto origin=pos(first.outside),oldEnd=pos(last.outside),axis=oldEnd-origin;
    std::vector<Vec2> points;
    double handedness=1;
    auto& bag=d.extensions(ObjectRef(ObjectKind::Atom,first.atom));
    if(auto shape=bag.findValue("pst.attr.MoleculeStudioRepeatShape")){
        std::istringstream input(*shape);double x,y;input>>handedness;
        while(input>>x>>y)points.push_back(origin+axis*x+Vec2(-axis.y,axis.x)*y);
    }
    if(points.size()<unit.size()+1){
        points.clear();for(auto id:unit)points.push_back(pos(id));
        points.push_back(oldEnd);handedness=1;
    }
    const size_t total=count*unit.size();
    const size_t originalCount=points.size()-1;
    while(points.size()<=total){
        size_t n=points.size();
        Vec2 step=n>=3?points[n-2]-points[n-3]:points[0]-origin;
        points.push_back(points.back()+step);
    }
    points.resize(total+1);
    std::set<ObjectId> right;std::vector<ObjectId> todo(1,last.outside);
    while(!todo.empty()){
        auto id=todo.back();todo.pop_back();
        if(std::find(unit.begin(),unit.end(),id)!=unit.end() || !right.insert(id).second)continue;
        for(auto b:d.incidentBonds(id))todo.push_back(opposite(*d.bonds().alive(b),id));
    }
    if(right.count(first.outside)){
        // Both flanks are linked through a ring. Keep those atoms fixed and
        // fit the expanded path between the existing attachment positions.
        const auto span=points.back()-origin;
        double norm=dot(span,span);require(norm>1e-12,"重复链端点重合，无法展开");
        for(auto& p:points){
            auto v=p-origin;
            p=origin+axis*(dot(v,span)/norm)+Vec2(-axis.y,axis.x)*((span.x*v.y-span.y*v.x)/norm);
        }
    }else{
        auto oldAxis=oldEnd-pos(last.atom),newAxis=points.back()-points[total-1];
        require(length(oldAxis)>1e-8 && length(newAxis)>1e-8,"重复链端点重合，无法展开");
        oldAxis=oldAxis*(1/length(oldAxis));newAxis=newAxis*(1/length(newAxis));
        bool simple=true;
        for(auto id:right){
            if(d.atoms().get(id)->element!=6 || d.incidentBonds(id).size()>2 || !d.atomLabel(id).empty())simple=false;
            for(auto b:d.incidentBonds(id))if(d.bonds().get(b)->stereo!=BondStereo::None || d.bonds().get(b)->display!=BondDisplay::Normal)simple=false;
        }
        for(const auto& g:d.groups().records())if(g.isAlive())for(auto ref:g.members)if(ref.kind==ObjectKind::Atom && right.count(ref.id))simple=false;
        if(!simple)handedness=1;
        else if(total%2!=originalCount%2)handedness=-handedness;
        auto transform=[&](Vec2 p){auto v=p-oldEnd;return points.back()+newAxis*dot(v,oldAxis)+
            Vec2(-newAxis.y,newAxis.x)*(handedness*(oldAxis.x*v.y-oldAxis.y*v.x));};
        for(auto id:right)check(d.setAtomPosition(id,transform(pos(id))));
        for(const auto& g:d.groups().records())if(g.isAlive()&&g.label=="Repeat unit"){
            bool attached=false;
            for(auto ref:g.members)if(ref.kind==ObjectKind::Atom && right.count(ref.id))attached=true;
            if(attached)for(auto ref:g.members)if(ref.kind==ObjectKind::Text && d.texts().alive(ref.id))
                check(d.setTextPosition(ref.id,transform(d.texts().get(ref.id)->position)));
        }
    }
    bag.erase("pst.attr.MoleculeStudioRepeatShape");
    d.extensions(ObjectRef(ObjectKind::Bond,last.bond)).erase(exitKey(last));
    for(size_t i=0;i<unit.size();++i)check(d.setAtomPosition(unit[i],points[i]));
    std::vector<ObjectRef> result;
    for(auto id:unit)result.emplace_back(ObjectKind::Atom,id);
    auto end=unit.back();
    for(size_t i=unit.size();i<total;++i){
        ObjectId id,b;check(d.addAtom(points[i],6,&id));check(d.addBond(end,id,&b));
        if(unit.size()==2 && i%2==1)check(d.setBondOrder(b,BondOrder::Double));
        result.emplace_back(ObjectKind::Atom,id);end=id;
    }
    auto bond=*d.bonds().alive(last.bond);
    check(d.setBondEndpoints(last.bond,bond.beginAtom==last.atom?end:bond.beginAtom,bond.endAtom==last.atom?end:bond.endAtom));
    r62::selection::GroupReport report;
    r62::selection::ungroup(d,{groupId},false,&report);
    for(auto ref:members)if(ref.kind==ObjectKind::Text)check(d.removeObject(ref));
    return result;
}


// The input atom IDs describe complete connected components. Expand only
// their repeats, preserving the IDs used for links in the original drawing.
inline std::vector<ObjectId> affected(const Document& doc,const std::set<ObjectId>& atoms){
    std::vector<ObjectId> result;
    for(const auto& g:doc.groups().records())if(g.isAlive()&&g.label=="Repeat unit"){
        for(auto ref:g.members)if(ref.kind==ObjectKind::Atom&&atoms.count(ref.id)){
            result.push_back(g.id);break;
        }
    }
    return result;
}
inline void materialize(Document& copy,const std::vector<ObjectId>& groups,std::set<ObjectId>& atoms){
    for(auto id:groups){
        for(auto ref:expand(copy,id))atoms.insert(ref.id);
        if(copy.groups().alive(id))throw std::runtime_error("无法展开重复单元");
    }
}
}
