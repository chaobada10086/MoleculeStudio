#pragma once
// The marker in the template occupies the scaffold position. Align the marker
// bond to the original attachment without reflecting stereochemical geometry.
namespace fragment_edit {
inline CommandResult replace(Document& doc,ObjectId keep,ObjectId first,const Session& shape,
                             ObjectId marker,ObjectId root,const std::set<ObjectId>& expected){
    auto edge=doc.bondBetween(keep,first);
    const auto* b=doc.bonds().alive(edge);
    if(!b||b->order!=BondOrder::Single||b->semantics!=BondSemantics::Normal)
        return CommandResult::fail(ErrorCode::InvalidArgument,"替换需要普通单键连接");
    std::set<ObjectId> leaving{first};
    std::vector<ObjectId> queue{first};
    for(size_t i=0;i<queue.size();++i)for(auto next:doc.neighbours(queue[i])){
        if(queue[i]==first&&next==keep)continue;
        if(next==keep||!expected.count(next))
            return CommandResult::fail(ErrorCode::InvalidArgument,"片段与保留骨架还有其他连接");
        if(leaving.insert(next).second)queue.push_back(next);
    }
    if(leaving!=expected)return CommandResult::fail(ErrorCode::InvalidArgument,"待替换片段已变化");
    const auto start=doc.atoms().alive(keep)->position,axis=doc.atoms().alive(first)->position-start;
    Document copy=shape.doc;
    const auto origin=copy.atoms().alive(marker)->position,vector=copy.atoms().alive(root)->position-origin;
    if(length(axis)<1e-6||length(vector)<1e-6)return CommandResult::fail(ErrorCode::InvalidGeometry,"连接键长度为零");
    double angle=atan2(axis.y,axis.x)-atan2(vector.y,vector.x);
    const double scale=doc.defaultBondLength()/copy.defaultBondLength();
    const auto attachment=doc.atoms().alive(first)->position,localRoot=copy.atoms().alive(root)->position;
    auto err=copy.removeAtom(marker);
    for(const auto& a:copy.atoms().records())if(err.ok()&&a.isAlive()){
        auto v=a.position-localRoot;
        err=copy.setAtomPosition(a.id,attachment+Vec2(v.x*cos(angle)-v.y*sin(angle),v.x*sin(angle)+v.y*cos(angle))*scale);
    }
    std::map<ObjectRef,ObjectRef> map;
    if(err.ok())err=studioio::append(copy,doc,aiobjects::all(copy),Vec2(),nullptr,&map);
    if(!err.ok())return CommandResult::fail(err.code,err.message);
    const auto replacement=map.at(ObjectRef(ObjectKind::Atom,root)).id;
    b=doc.bonds().alive(edge);
    err=doc.setBondEndpoints(edge,b->beginAtom==first?replacement:keep,b->endAtom==first?replacement:keep);
    for(auto id:leaving)if(err.ok())err=doc.removeAtom(id);
    return err.ok()?CommandResult::success():CommandResult::fail(err.code,err.message);
}
}
