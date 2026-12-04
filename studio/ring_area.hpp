#pragma once
#include <map>
#include <set>
#include <sstream>
namespace ringarea {
using namespace r62::core;
using Edges=std::set<ObjectId>;
inline Edges parse(const std::string& s){Edges ids;std::istringstream in(s);ObjectId id;while(in>>id)ids.insert(id);return ids;}
inline bool polygon(const Document& d,const Edges& ids,std::vector<Vec2>& pts){
    if(ids.size()<3||ids.size()>256)return false;
    std::map<ObjectId,std::vector<ObjectId>> adj;
    for(auto id:ids){auto b=d.bonds().alive(id);if(!b)return false;
        adj[b->beginAtom].push_back(b->endAtom);adj[b->endAtom].push_back(b->beginAtom);}
    for(auto& item:adj)if(item.second.size()!=2)return false;
    ObjectId first=adj.begin()->first,current=first,prev=kInvalidObjectId;pts.clear();
    do{
        auto a=d.atoms().alive(current);if(!a)return false;
        pts.push_back(a->position);auto& n=adj[current];
        auto next=n[n[0]==prev?1:0];prev=current;current=next;
    }while(current!=first&&pts.size()<ids.size());
    return current==first&&pts.size()==ids.size();
}
inline bool paint(Document& d,const Edges& ids,uint32_t color,uint32_t end,int source=0){
    PathRecord p;if(!polygon(d,ids,p.points))return false;
    std::ostringstream key;for(auto id:ids)key<<id<<' ';
    ObjectId id=kInvalidObjectId;
    for(auto& old:d.paths().records())if(old.isAlive()){
        auto v=static_cast<const Document&>(d).extensions(ObjectRef(ObjectKind::Path,old.id)).findValue("studio.ring");
        if(v&&*v==key.str()){id=old.id;break;}
    }
    if(id==kInvalidObjectId){
        if(!color)return true;
        p.closed=true;p.pointKind.assign(p.points.size(),0);p.sourceId=source;
        if(!d.addPath(p,&id).ok())return false;
    }
    d.noteTouchedPath(id);auto path=d.paths().mutableGet(id);
    path->fillEnabled=color!=0;path->fillRGBA=color;
    auto& bag=d.extensions(ObjectRef(ObjectKind::Path,id));bag.set("studio.ring",key.str());
    bag.erase("studio.gradient");if(end)bag.set("studio.gradient",std::to_string(end));
    return true;
}
}
