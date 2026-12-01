#pragma once

namespace repeat_chain {
using namespace r62::core;

struct End { ObjectId atom, outside, bond; };

inline ObjectId opposite(const BondRecord& b,ObjectId id){
    return b.beginAtom==id?b.endAtom:b.beginAtom;
}

inline ObjectId collapse(Document& d,std::set<ObjectId> chosen){
    auto require=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    auto check=[](Error e){if(!e.ok())throw std::runtime_error(e.message);};
    require(!chosen.empty(),"请圈选连续的 CH₂ 或 CH=CH 重复链段");
    // If an entire alkane is selected, retain both terminal methyl caps.
    for(auto id:std::vector<ObjectId>(chosen.begin(),chosen.end())){
        const auto& a=*d.atoms().alive(id);
        if(a.element==6 && d.incidentBonds(id).size()==1)chosen.erase(id);
    }
    for(const auto& group:d.groups().records())if(group.isAlive())
        for(auto ref:group.members)require(ref.kind!=ObjectKind::Atom||!chosen.count(ref.id),"选区包含已分组的结构，请先取消组合");
    std::vector<End> ends;
    size_t doubles=0;
    for(auto id:chosen){
        const auto& a=*d.atoms().alive(id);
        const auto links=d.incidentBonds(id);
        require(a.element==6 && !a.semantics.charge && !a.semantics.isotope && !a.semantics.radical &&
                !a.semantics.aromatic && a.semantics.nodeType==uint8_t(NodeType::Element) &&
                (d.atomLabel(id).empty()||d.atomLabel(id)=="C") && links.size()==2,
                "请只选择未取代的连续 CH₂ 或 CH=CH 链段");
        int pi=0;
        for(auto link:links){
            const auto& b=*d.bonds().alive(link);
            auto other=opposite(b,id);
            require(b.display==BondDisplay::Normal && b.stereo==BondStereo::None &&
                    (b.order==BondOrder::Single||b.order==BondOrder::Double),"选区包含不支持收起的键型");
            if(b.order==BondOrder::Double)++pi;
            if(!chosen.count(other)){
                require(b.order==BondOrder::Single,"请完整圈选 CH=CH 单元，包括双键两端");
                ends.push_back({id,other,link});
            }
        }
        require(pi<=1 && (a.semantics.implicitHydrogens<0 || a.semantics.implicitHydrogens==2-pi),
                "选区内碳原子的氢数与重复单元不符");
        doubles+=pi;
    }
    require(ends.size()==2 && ends[0].outside!=ends[1].outside,"选区应是一段两端各连一根单键的碳链");
    require(doubles==0 || doubles==chosen.size(),"请选择同一种重复单元");
    const auto first=ends.front(),last=ends.back();
    std::vector<ObjectId> path;
    ObjectId prev=first.outside,here=first.atom;
    while(chosen.count(here) && path.size()<chosen.size()){
        path.push_back(here);
        const auto links=d.incidentBonds(here);
        const auto a=opposite(*d.bonds().alive(links[0]),here);
        ObjectId next=a==prev?opposite(*d.bonds().alive(links[1]),here):a;
        prev=here;here=next;
    }
    require(path.size()==chosen.size() && here==last.outside,"请圈选一段相连的链，不要跨选多个片段");
    const size_t keep=doubles?2:1;
    const ObjectId tail=path[keep-1];
    const Vec2 delta=d.atoms().get(tail)->position-d.atoms().get(last.atom)->position;
    std::vector<Vec2> original;
    for(auto id:path)original.push_back(d.atoms().get(id)->position);
    original.push_back(d.atoms().get(last.outside)->position);
    double handedness=1;
    std::set<ObjectId> right;
    if(path.size()>keep){
        std::vector<ObjectId> pending(1,last.outside);
        while(!pending.empty()){
            const auto id=pending.back();pending.pop_back();
            if(chosen.count(id)||!right.insert(id).second)continue;
            for(auto link:d.incidentBonds(id))pending.push_back(opposite(*d.bonds().alive(link),id));
        }
        if(!right.count(first.outside)){
            const auto position=[&](ObjectId id){return d.atoms().get(id)->position;};
            const auto cross2=[](Vec2 a,Vec2 b){return a.x*b.y-a.y*b.x;};
            const Vec2 oldOrigin=position(last.outside);
            Vec2 oldAxis=oldOrigin-position(last.atom);
            Vec2 newAxis=position(path[keep])-position(tail);
            const double oldLength=length(oldAxis),newLength=length(newAxis);
            require(oldLength>1e-8 && newLength>1e-8,"连接键长度为零，无法确定收起后的键角");
            oldAxis=oldAxis*(1/oldLength);
            newAxis=newAxis*(1/newLength);
            const Vec2 newOrigin=position(tail)+newAxis*oldLength;
            double orientation=1;
            // A simple zigzag changes phase when an odd number of vertices is
            // removed. Keep its alternating turns. For branched, labelled or
            // stereo-bearing fragments use only a proper rigid rotation.
            const auto downstream=d.incidentBonds(last.outside);
            if(downstream.size()==2){
                const auto next=opposite(*d.bonds().alive(downstream[0]==last.bond?downstream[1]:downstream[0]),last.outside);
                Vec2 incoming=position(tail)-position(keep==1?first.outside:path[keep-2]);
                if(cross2(incoming,newAxis)*cross2(oldAxis,position(next)-oldOrigin)>1e-8){
                    bool simple=true;
                    for(auto id:right){
                        const auto& atom=*d.atoms().get(id);
                        auto bonds=d.incidentBonds(id);
                        if(atom.element!=6 || !d.atomLabel(id).empty() || bonds.size()>2 ||
                           atom.semantics.nodeType!=uint8_t(NodeType::Element))simple=false;
                        for(auto bond:bonds){
                            const auto* edge=d.bonds().alive(bond);
                            if(edge->stereo!=BondStereo::None || edge->display!=BondDisplay::Normal ||
                               (edge->order!=BondOrder::Single && edge->order!=BondOrder::Double))simple=false;
                        }
                    }
                    for(const auto& group:d.groups().records())if(group.isAlive())
                        for(auto member:group.members)if(member.kind==ObjectKind::Atom && right.count(member.id))simple=false;
                    if(simple)orientation=-1;
                }
            }
            handedness=orientation;
            auto transform=[&](Vec2 p){
                const auto offset=p-oldOrigin;
                return newOrigin+newAxis*dot(offset,oldAxis)+Vec2(-newAxis.y,newAxis.x)*(orientation*cross2(oldAxis,offset));
            };
            for(auto id:right)check(d.setAtomPosition(id,transform(position(id))));
            for(const auto& group:d.groups().records()){
                if(!group.isAlive()||group.label!="Repeat unit")continue;
                bool attached=false;
                for(auto ref:group.members)if(ref.kind==ObjectKind::Atom && right.count(ref.id))attached=true;
                if(attached)for(auto ref:group.members)if(ref.kind==ObjectKind::Text){
                    auto t=d.texts().alive(ref.id);
                    if(t)check(d.setTextPosition(ref.id,transform(t->position)));
                }
            }
        }else{
            for(size_t i=0;i<keep;i++)check(d.setAtomPosition(path[i],d.atoms().get(path[i])->position-delta*.5));
        }
        const auto b=*d.bonds().alive(last.bond);
        check(d.setBondEndpoints(b.id,b.beginAtom==last.atom?tail:b.beginAtom,b.endAtom==last.atom?tail:b.endAtom));
        for(size_t i=keep;i<path.size();i++)check(d.removeAtom(path[i]));
    }
    GroupRecord group;group.label="Repeat unit";
    for(size_t i=0;i<keep;i++)group.members.emplace_back(ObjectKind::Atom,path[i]);
    if(keep==2)for(auto link:d.incidentBonds(tail))
        if(opposite(*d.bonds().alive(link),tail)==first.atom)group.members.emplace_back(ObjectKind::Bond,link);
    Vec2 p=d.atoms().get(first.atom)->position,q=d.atoms().get(tail)->position;
    double size=d.defaultTextSize(),height=size+std::abs(p.y-q.y);
    double left=std::min(p.x,q.x)-size*.53,rightX=std::max(p.x,q.x)+size*.27;
    double baseline=(p.y+q.y)*.5+height*.30;
    auto caption=[&](Vec2 at,double font,const char* label){
        ObjectId id;check(d.addText(at,font,label,&id));group.members.emplace_back(ObjectKind::Text,id);
    };
    caption(Vec2(left,baseline),height,"(");
    caption(Vec2(rightX,baseline),height,")");
    const auto digits=std::to_string(path.size()/keep);
    caption(Vec2(rightX+height*.38,baseline+height*.20+size*.18),size*.72,digits.c_str());
    // Normalized coordinates follow translations, rotations and uniform scaling
    // of the collapsed molecule, even after a CDXML save/reopen.
    const auto origin=d.atoms().get(first.outside)->position;
    const auto axis=d.atoms().get(last.outside)->position-origin;
    const double scale2=dot(axis,axis);
    if(scale2>1e-12){
        std::ostringstream shape;shape.precision(17);shape<<handedness;
        for(auto point:original){auto v=point-origin;shape<<" "<<dot(v,axis)/scale2<<" "<<(axis.x*v.y-axis.y*v.x)/scale2;}
        d.extensions(ObjectRef(ObjectKind::Atom,first.atom)).set("pst.attr.MoleculeStudioRepeatShape",shape.str());
    }
    const auto exit=d.bonds().alive(last.bond);
    d.extensions(ObjectRef(ObjectKind::Bond,last.bond)).set(exit->beginAtom==tail?
        "pst.attr.MoleculeStudioRepeatBegin":"pst.attr.MoleculeStudioRepeatEnd","1");
    ObjectId result;check(d.addGroup(group,&result));return result;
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
    require(unit.size()==1 || unit.size()==2,"重复单元骨架已改变");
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

inline void checkDrawing(const std::string& folder){
    auto require=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    // Leave at least two exterior bonds: selecting the entire chain hides
    // the straight-angle regression at the first atom beyond the selection.
    for(int repeatCount:{2,3,4,24}){
        Document d;std::vector<ObjectId> ids;std::set<ObjectId> chosen;
        for(int i=0;i<repeatCount+5;++i){
            ObjectId id,bond;const double y=(i%2)*12.0;
            require(d.addAtom(Vec2(i*20.78460969,y),6,&id).ok(),"zigzag atom");
            if(i)require(d.addBond(ids.back(),id,&bond).ok(),"zigzag bond");
            ids.push_back(id);if(i>=2 && i<2+repeatCount)chosen.insert(id);
        }
        auto groupId=collapse(d,chosen);
        std::vector<ObjectId> kept={ids[0],ids[1],ids[2]};
        kept.insert(kept.end(),ids.begin()+2+repeatCount,ids.end());
        double lastTurn=0;
        for(size_t i=2;i<kept.size();++i){
            Vec2 a=d.atoms().get(kept[i-1])->position-d.atoms().get(kept[i-2])->position;
            Vec2 b=d.atoms().get(kept[i])->position-d.atoms().get(kept[i-1])->position;
            require(std::abs(length(b)-24)<1e-6 && std::abs(dot(a,b)/(length(a)*length(b))-.5)<1e-6,"120 degree splice");
            double turn=a.x*b.y-a.y*b.x;
            require(i==2 || turn*lastTurn<0,"alternating zigzag across splice");lastTurn=turn;
        }
        require(d.plainText(d.groups().alive(groupId)->members.back().id)==std::to_string(repeatCount),"count CH2 units");
        const auto& labels=d.groups().alive(groupId)->members;
        const auto* closing=d.texts().alive(labels[labels.size()-2].id);
        const auto* number=d.texts().alive(labels.back().id);
        require(number->position.x>closing->position.x+closing->size*.33 &&
                number->position.y>closing->position.y,"repeat count sits below and outside closing parenthesis");
        auto restored=expand(d,groupId);
        require(restored.size()==size_t(repeatCount) && d.stats().aliveAtoms==ids.size(),"expand CH2");
        for(size_t i=0;i<ids.size();++i){
            ObjectId id=i>=2 && i<size_t(2+repeatCount)?restored[i-2].id:ids[i];
            require(length(d.atoms().get(id)->position-Vec2(i*20.78460969,(i%2)*12.0))<1e-5,"original pose restored");
        }
    }
    for(bool unsaturated:{false,true}){
        Session session;
        Document& d=session.doc;
        std::vector<ObjectId> atoms;
        std::set<ObjectId> selected;
        for(int i=0;i<6;++i){
            ObjectId id,bond;
            require(d.addAtom(Vec2(90+i*24,100+(i%2)*13),6,&id).ok(),"create carbon");
            if(i){
                require(d.addBond(atoms.back(),id,&bond).ok(),"create chain");
                if(unsaturated&&(i==2||i==4))require(d.setBondOrder(bond,BondOrder::Double).ok(),"install double");
            }
            atoms.push_back(id);selected.insert(id);
        }
        auto result=std::make_shared<ObjectId>(kInvalidObjectId);
        auto e=session.submit(Command("repeat",kInvalidateStructure,[result,selected](CommandContext& c){
            *result=collapse(c.document,selected);return CommandResult::success();
        }),"repeat");
        require(e.ok()&&d.stats().aliveAtoms==(unsaturated?4:3),"repeat count after fold");
        auto count=d.groups().alive(*result)->members.back();
        require(d.plainText(count.id)==(unsaturated?"2":"4"),"count complete units");
        require(d.setTextPlain(count.id,"4").ok(),"edit repeat count");
        auto file=folder+(unsaturated?"/polyene.cdxml":"/alkane.cdxml");
        require(session.save(file,true).ok(),"save repeat unit");
        Session reload;require(reload.open(file).ok(),"reopen repeat unit");
        bool found=false;
        for(const auto& group:reload.doc.groups().records())if(group.isAlive()&&group.label=="Repeat unit"){
            auto member=group.members.back();
            found=member.kind==ObjectKind::Text && reload.doc.runs(member.id).front().utf8=="4";
            auto refs=expand(reload.doc,group.id);
            require(refs.size()==size_t(unsaturated?8:4),"expand edited count after reopen");
            int doubleBonds=0;for(const auto& b:reload.doc.bonds().records())if(b.isAlive()&&b.order==BondOrder::Double)++doubleBonds;
            require(doubleBonds==(unsaturated?4:0),"expanded bond orders");break;
        }
        require(found,"restore editable repeat group");
        require(session.undo().ok()&&d.stats().aliveAtoms==6,"undo contraction");
    }
}

}

bool App::beginRepeatCaptionDrag(Vec2 pixel,uint32_t modifiers){
    const auto& tool=s.entries[s.activeIndex].command;
    if(modifiers||textEditor.active||down||transformDragging||
       (tool!="chooseSelectionTool_Marquee"&&tool!="chooseSelectionTool_Lasso"))return false;
    const auto ref=repeatCaptionAt(s.view().toDocument(pixel));
    const auto* caption=ref.valid()?s.doc.texts().alive(ref.id):nullptr;
    if(!caption)return false;
    const auto owner=s.topLevelRef(ref);
    const auto* group=s.doc.groups().alive(owner.id);
    if(!group||group->members.size()<4)return false;
    const auto count=group->members.back();
    const bool movingCount=ref==count;
    Box bracketAnchors;
    int brackets=0;
    repeatDragOffsets.clear();
    repeatPairOffset=Vec2();
    for(auto member:group->members){
        if(member.kind!=ObjectKind::Text)continue;
        const auto* text=s.doc.texts().alive(member.id);
        if(!text)continue;
        if(!(member==count)){
            if(brackets++==0)bracketAnchors=Box(text->position,text->position);
            else bracketAnchors.add(text->position);
        }
        if((member==count)!=movingCount)continue;
        Vec2 offset;
        if(auto value=s.doc.extensions(member).findValue("pst.attr.MoleculeStudioRepeatOffset")){
            std::istringstream in(*value);double x,y;
            if(in>>x>>y && std::isfinite(x)&&std::isfinite(y))offset=Vec2(x,y);
        }
        repeatDragOffsets[member]=offset;
        repeatPairOffset=repeatPairOffset+offset;
    }
    if(brackets!=2||repeatDragOffsets.empty())return false;
    repeatPairOffset=repeatPairOffset*(1.0/repeatDragOffsets.size());
    if(movingCount){
        const double size=std::max(caption->size,s.doc.defaultTextSize());
        // The count can be placed on either side even for wide unsaturated units.
        const Vec2 padding(size*(2.0+s.doc.plainText(count.id).size()*.65),size*2.0);
        repeatCountTravel=Box(bracketAnchors.min-padding-caption->position,
                              bracketAnchors.max+padding-caption->position);
        repeatCountTravel.add(Vec2());
    }
    SetFocus(canvas);
    repeatDragCaption=ref;
    repeatDragPress=pixel;
    repeatDragDelta=Vec2();
    s.selected={owner};
    selectedElectronMarker={};
    SetCapture(canvas);
    invalidate();
    return true;
}

void App::cancelRepeatCaptionDrag(){
    if(!repeatDragCaption.valid())return;
    repeatDragCaption={};
    repeatDragMoved=false;
    transformOwned.clear();
    transformPreviewDocument=0;
    if(GetCapture()==canvas)ReleaseCapture();
    invalidate();
}

void App::updateRepeatCaptionDrag(Vec2 pixel,bool finish){
    const auto motion=pixel-repeatDragPress;
    if(!repeatDragMoved && (std::abs(motion.x)>=GetSystemMetrics(SM_CXDRAG)||
                            std::abs(motion.y)>=GetSystemMetrics(SM_CYDRAG))){
        repeatDragMoved=true;
        transformOwned.clear();
        for(const auto& item:repeatDragOffsets)transformOwned.insert(item.first);
        transformPreviewDocument=0;
    }
    if(repeatDragMoved){
        const auto view=s.view();
        repeatDragDelta=view.toDocument(pixel)-view.toDocument(repeatDragPress);
        if(repeatDragOffsets.size()==1){
            repeatDragDelta.x=std::max(repeatCountTravel.min.x,std::min(repeatDragDelta.x,repeatCountTravel.max.x));
            repeatDragDelta.y=std::max(repeatCountTravel.min.y,std::min(repeatDragDelta.y,repeatCountTravel.max.y));
        }else{
            auto offset=repeatPairOffset+repeatDragDelta;
            const double radius=s.doc.defaultTextSize();
            if(length(offset)>radius)offset=offset*(radius/length(offset));
            repeatDragDelta=offset-repeatPairOffset;
        }
        transformMatrix=selection::Affine2::translation(repeatDragDelta);
        ++transformRevision;
        SetCursor(LoadCursorW(nullptr,MAKEINTRESOURCEW(32646)));
        InvalidateRect(canvas,nullptr,FALSE);
    }
    if(!finish)return;
    const auto members=repeatDragOffsets;
    const auto delta=repeatDragDelta;
    const bool changed=repeatDragMoved&&length(delta)>1e-7;
    cancelRepeatCaptionDrag();
    if(changed){
        error(s.submit(Command("移动重复标记",kInvalidateGeometry,[members,delta](CommandContext& c){
            for(const auto& item:members){
                const auto ref=item.first;
                auto text=c.document.texts().alive(ref.id);
                if(!text)return CommandResult::fail(ErrorCode::InvalidArgument,"重复标记已移除");
                auto e=c.document.setTextPosition(ref.id,text->position+delta);
                if(!e.ok())return CommandResult::fail(e.code,e.message);
                const auto offset=item.second+delta;
                std::ostringstream saved;saved.precision(17);saved<<offset.x<<" "<<offset.y;
                c.document.extensions(ref).set("pst.attr.MoleculeStudioRepeatOffset",saved.str());
            }
            return CommandResult::success();
        }),"移动重复标记"));
    }
    updateInfo();invalidate();
}

void App::collapseRepeat(){
    if(textEditor.active&&!finishText(true))return;
    std::set<ObjectId> folded;
    for(auto selected:s.selected){
        auto ref=s.topLevelRef(selected);
        auto g=ref.kind==ObjectKind::Group?s.doc.groups().alive(ref.id):nullptr;
        if(g && g->label=="Repeat unit")folded.insert(ref.id);
    }
    if(!folded.empty()){
        auto expanded=std::make_shared<std::vector<ObjectRef>>();
        auto applied=s.submit(Command("展开重复结构",kInvalidateStructure|kInvalidateGeometry|kInvalidateAppearance,
            [folded,expanded](CommandContext& c){
                try{expanded->clear();for(auto id:folded){
                    auto refs=repeat_chain::expand(c.document,id);expanded->insert(expanded->end(),refs.begin(),refs.end());
                }return CommandResult::success();}
                catch(const std::exception& e){return CommandResult::fail(ErrorCode::InvalidArgument,e.what());}
            }),"展开重复结构");
        error(applied);if(applied.ok()){s.selected=*expanded;status="已按重复次数展开";}
        updateInfo();updateCanvasCursor();invalidate();return;
    }
    auto selected=functional_groups::selection(s);
    auto result=std::make_shared<ObjectId>(kInvalidObjectId);
    auto applied=s.submit(Command("收起重复结构",kInvalidateStructure|kInvalidateGeometry|kInvalidateAppearance,
        [selected,result](CommandContext& c){
            try{*result=repeat_chain::collapse(c.document,selected);return CommandResult::success();}
            catch(const std::exception& e){return CommandResult::fail(ErrorCode::InvalidArgument,e.what());}
        }),"收起重复结构");
    error(applied);
    if(applied.ok()){
        s.activateCommand("chooseSelectionTool_Marquee");
        s.selected={ObjectRef(ObjectKind::Group,*result)};
        status="重复结构已收起 · 双击数字修改次数，再点按钮可展开";
    }
    updateInfo();updateCanvasCursor();invalidate();
}
