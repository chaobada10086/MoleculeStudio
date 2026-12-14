#pragma once

namespace repeat_chain {
using namespace r62::core;

using studio_repeat::End;

using studio_repeat::opposite;

namespace graph {
using namespace studio_repeat;
// Match two oriented components, independent of atom numbering and drawing order.
// Compare every back edge as well as the spanning tree before accepting a copy.
inline bool matchUnit(const Document& d,const Fragment& pattern,ObjectId tail,
        const AtomSet& part,ObjectId start,ObjectId finish,Fragment& mapped){
    const size_t n=pattern.size();
    if(n!=part.size()||n>512)return false;
    std::map<ObjectId,size_t> order;
    for(size_t i=0;i<n;++i)order[pattern[i]]=i;
    AtomSet used;size_t budget=100000;
    std::function<bool(size_t)> visit=[&](size_t i){
        if(i==n)return true;
        if(!budget)return false;
        --budget;
        auto a=pattern[i];Fragment candidates;
        auto links=d.incidentBonds(a);
        if(i==0)candidates.push_back(start);
        else for(auto link:links){
            auto other=opposite(*d.bonds().alive(link),a);
            if(!order.count(other)||order[other]>=i)continue;
            auto parent=mapped[order[other]];
            for(auto edge:d.incidentBonds(parent))candidates.push_back(opposite(*d.bonds().alive(edge),parent));
            break;
        }
        for(auto b:candidates){
            if(!part.count(b)||used.count(b)||(a==tail)!=(b==finish))continue;
            auto x=d.atoms().alive(a),y=d.atoms().alive(b);
            if(x->element!=y->element||x->semantics!=y->semantics||d.atomLabel(a)!=d.atomLabel(b)||
               links.size()!=d.incidentBonds(b).size())continue;
            bool ok=true;
            for(auto link:links){
                auto p=d.bonds().alive(link);auto other=opposite(*p,a);
                if(!order.count(other)||order[other]>=i)continue;
                auto q=d.bonds().alive(d.bondBetween(b,mapped[order[other]]));
                if(!q||p->order!=q->order||p->display!=q->display||p->stereo!=q->stereo||p->semantics!=q->semantics||
                    ((p->stereo!=BondStereo::None||p->display!=BondDisplay::Normal)&&
                     (p->beginAtom==a)!=(q->beginAtom==b))){ok=false;break;}
            }
            if(!ok)continue;
            mapped.push_back(b);used.insert(b);
            if(visit(i+1))return true;
            used.erase(b);mapped.pop_back();
        }
        return false;
    };
    return visit(0);
}
inline Fragment traversal(const Document& d,const AtomSet& part,ObjectId start){
    Fragment seq{start};AtomSet seen{start};
    for(size_t i=0;i<seq.size();++i)for(auto link:d.incidentBonds(seq[i])){
        auto next=opposite(*d.bonds().alive(link),seq[i]);
        if(part.count(next)&&seen.insert(next).second)seq.push_back(next);
    }
    return seq;
}
inline std::vector<Fragment> splitUnits(const Document& d,const AtomSet& chosen,End first,End last){
    // Each bridge on an entry-to-exit path has a unique prefix size. Removing
    // path edges first identifies detours through rings, which cannot be cuts.
    std::map<ObjectId,ObjectId> parent;Fragment queue{first.atom};
    parent[first.atom]=first.atom;
    for(size_t i=0;i<queue.size();++i)for(auto link:d.incidentBonds(queue[i])){
        auto next=opposite(*d.bonds().alive(link),queue[i]);
        if(chosen.count(next)&&parent.emplace(next,queue[i]).second)queue.push_back(next);
    }
    ensure(queue.size()==chosen.size(),"请框选一段相连的结构，不要跨选多个片段");
    Fragment path{last.atom};AtomSet removed;
    while(path.back()!=first.atom){
        auto prev=parent.at(path.back());removed.insert(d.bondBetween(prev,path.back()));path.push_back(prev);
    }
    std::reverse(path.begin(),path.end());
    std::map<ObjectId,size_t> pathIndex;
    for(size_t i=0;i<path.size();++i)pathIndex[path[i]]=i;
    Fragment ordered;AtomSet seen;
    std::map<size_t,size_t> cuts;size_t furthest=0;
    for(size_t i=0;i<path.size();++i){
        Fragment stack{path[i]};
        while(!stack.empty()){
            auto id=stack.back();stack.pop_back();
            if(!chosen.count(id)||!seen.insert(id).second)continue;
            ordered.push_back(id);
            if(pathIndex.count(id))furthest=std::max(furthest,pathIndex[id]);
            for(auto link:d.incidentBonds(id))if(!removed.count(link))stack.push_back(opposite(*d.bonds().alive(link),id));
        }
        if(furthest==i&&i+1<path.size()&&connector(*d.bonds().alive(d.bondBetween(path[i],path[i+1]))))
            cuts[ordered.size()]=i;
    }
    size_t n=chosen.size();
    for(auto cut:cuts){
        size_t width=cut.first;
        if(n%width||width>n/2)continue;
        std::vector<Fragment> pieces;
        ObjectId head=first.atom,tail=path[cut.second];
        for(size_t end=width;end<=n;end+=width){
            if(end<n&&!cuts.count(end))break;
            auto exit=end==n?last.atom:path[cuts.at(end)];
            AtomSet part(ordered.begin()+end-width,ordered.begin()+end);
            Fragment mapped;
            if(pieces.empty())mapped=traversal(d,part,head);
            else if(!matchUnit(d,pieces.front(),tail,part,head,exit,mapped))break;
            pieces.push_back(std::move(mapped));
            if(end==n)return pieces;
            head=path[cuts.at(end)+1];
        }
    }
    return {queue};
}
inline ObjectId collapseFragment(Document& d,const AtomSet& chosen,const std::vector<End>& ends){
    ensure(ends.size()==2&&ends[0].outside!=ends[1].outside,"请框选一个或多个完整单元，两端各留一根连接单键");
    End first=ends[0],last=ends[1];
    ensure(connector(*d.bonds().alive(first.bond))&&connector(*d.bonds().alive(last.bond)),
        "请把双键、三键和立体键完整选入，两端各留一根普通单键");
    for(auto id:chosen)ensure(d.atoms().alive(id)->semantics.nodeType==uint8_t(NodeType::Element),
        "请先展开缩写或特殊节点，再收起重复结构");
    auto pieces=splitUnits(d,chosen,first,last);
    ensure(pieces.size()<=10000&&chosen.size()<=100000,"重复单元数量过多");
    auto& unit=pieces.front();AtomSet inside(unit.begin(),unit.end());
    auto side=flank(d,last.outside,chosen);
    ensure(pieces.size()==1||!side.count(first.outside),"片段两端在外部相连，请选择完整环系");
    auto pos=[&](ObjectId id){return d.atoms().get(id)->position;};
    Vec2 p=pos(first.atom),entry=p-pos(first.outside);
    double norm=dot(entry,entry);
    ensure(norm>1e-10,"连接键长度为零");
    std::ostringstream saved;saved.precision(17);saved<<"G1 "<<unit.size()<<" "<<pieces.size();
    for(auto& part:pieces)for(auto id:part){
        Vec2 v=pos(id)-p;saved<<" "<<dot(v,entry)/norm<<" "<<(entry.x*v.y-entry.y*v.x)/norm;
    }
    auto tail=last.atom;
    if(pieces.size()>1){
        for(auto e:boundaries(d,inside))if(e.bond!=first.bond)tail=e.atom;
        translateFlank(d,side,pos(tail)-pos(last.atom));
        reconnect(d,last,tail);
        for(size_t i=1;i<pieces.size();++i)for(auto id:pieces[i])checkedRepeat(d.removeAtom(id));
    }
    GroupRecord g;g.label="Repeat unit";
    for(auto id:unit)g.members.emplace_back(ObjectKind::Atom,id);
    for(auto id:unit)for(auto link:d.incidentBonds(id)){
        auto b=d.bonds().alive(link);
        if(b->beginAtom==id&&inside.count(b->endAtom))g.members.emplace_back(ObjectKind::Bond,link);
    }
    d.extensions({ObjectKind::Atom,first.atom}).set("pst.attr.MoleculeStudioRepeatShape",saved.str());
    d.extensions({ObjectKind::Bond,last.bond}).set(d.bonds().alive(last.bond)->beginAtom==tail?
        "pst.attr.MoleculeStudioRepeatBegin":"pst.attr.MoleculeStudioRepeatEnd","1");
    const double size=d.defaultTextSize();
    Vec2 start=p-entry*.5,finish=(pos(tail)+pos(last.outside))*.5;
    Vec2 axis=finish-start;
    ensure(length(axis)>1e-6,"重复片段的两个连接点重合");
    axis=axis*(1./length(axis));
    if(axis.x< -1.e-6||(std::abs(axis.x)<=1.e-6&&axis.y<0)){std::swap(start,finish);axis=axis*(-1.);}
    Vec2 down(-axis.y,axis.x);
    double low=0,high=0;
    for(auto id:unit){
        auto a=d.atoms().alive(id);
        double v=dot(pos(id)-start,down);
        double pad=size*((a->element!=6||!d.atomLabel(id).empty())?.86:.53);
        low=std::min(low,v-pad);high=std::max(high,v+pad);
    }
    double height=(high-low)/.94;
    start=start+down*((high+low)*.5);finish=finish+down*((high+low)*.5);
    auto rotation=std::to_string(std::lround(std::atan2(axis.y,axis.x)*65536.*180./3.141592653589793));
    auto caption=[&](Vec2 at,double font,const std::string& text){
        ObjectId id;checkedRepeat(d.addText(at,font,text,&id));g.members.emplace_back(ObjectKind::Text,id);
        d.extensions(g.members.back()).set("studio.text.RotationAngle",rotation);
    };
    caption(start+down*(height*.27)-axis*(height*.065),height,"[");
    caption(finish+down*(height*.27)-axis*(height*.265),height,"]");
    caption(finish+axis*(height*.065)+down*(height*.45+size*.42),size*.6,std::to_string(pieces.size()));
    ObjectId result;checkedRepeat(d.addGroup(g,&result));return result;
}

}
inline ObjectId collapse(Document& d,std::set<ObjectId> chosen){
    auto require=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    auto check=[](Error e){if(!e.ok())throw std::runtime_error(e.message);};
    require(!chosen.empty(),"请先框选重复单元");
    for(const auto& group:d.groups().records())if(group.isAlive())
        for(auto ref:group.members)require(ref.kind!=ObjectKind::Atom||!chosen.count(ref.id),"选区包含已分组的结构，请先取消组合");
    auto outer=studio_repeat::boundaries(d,chosen);
    // Retain terminal methyl caps only when the selection lacks attachment
    // bonds. Never discard selected side branches from a two-ended unit.
    if(outer.size()<2){
        std::vector<ObjectId> caps;
        for(auto id:chosen){
            auto links=d.incidentBonds(id);
            if(links.size()==1&&d.atoms().alive(id)->element==6&&studio_repeat::connector(*d.bonds().alive(links.front())))caps.push_back(id);
        }
        if(caps.size()+outer.size()==2)for(auto id:caps)chosen.erase(id);
        outer=studio_repeat::boundaries(d,chosen);
    }
    require(!chosen.empty(),"请保留两端连接键并选中间的单元");
    bool simple=true;size_t piAtoms=0;
    for(auto id:chosen){
        const auto& a=*d.atoms().alive(id);
        auto links=d.incidentBonds(id);
        if(a.element!=6||a.semantics.charge||a.semantics.isotope||a.semantics.radical||a.semantics.aromatic||
           a.semantics.nodeType!=uint8_t(NodeType::Element)||(!d.atomLabel(id).empty()&&d.atomLabel(id)!="C")||links.size()!=2){simple=false;break;}
        int pi=0;
        for(auto link:links){
            auto& b=*d.bonds().alive(link);
            if(b.display!=BondDisplay::Normal||b.stereo!=BondStereo::None||b.semantics!=BondSemantics::Normal||
               (b.order!=BondOrder::Single&&b.order!=BondOrder::Double))simple=false;
            if(b.order==BondOrder::Double)++pi;
        }
        if(pi>1||(a.semantics.implicitHydrogens>=0&&a.semantics.implicitHydrogens!=2-pi))simple=false;
        piAtoms+=pi;
    }
    if(!simple||(piAtoms&&piAtoms!=chosen.size()))return graph::collapseFragment(d,chosen,outer);
    const auto& ends=outer;
    require(ends.size()==2&&ends[0].outside!=ends[1].outside,"请框选一段两端各连一根单键的结构");
    for(auto e:ends)require(studio_repeat::connector(*d.bonds().alive(e.bond)),"请完整圈选双键两端");
    size_t doubles=piAtoms;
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
    const double size=d.defaultTextSize();
    auto caption=[&](Vec2 at,double font,const char* label){
        ObjectId id;check(d.addText(at,font,label,&id));group.members.emplace_back(ObjectKind::Text,id);
        return id;
    };
    const auto digits=std::to_string(path.size()/keep);
    if(keep==2 && length(q-p)>1e-6){
        // Center each square bracket on the external single bond.
        // Use a shared frame so reversed atom order gives the same drawing.
        Vec2 entry=d.atoms().get(first.outside)->position-p;
        Vec2 exit=d.atoms().get(last.outside)->position-q;
        double span=length(q-p);
        auto crossing=[&](Vec2 atom,Vec2 v){
            return atom+v*std::min(.43,.43*span/std::max(1.e-6,length(v)));
        };
        Vec2 left=crossing(p,entry),right=crossing(q,exit);
        Vec2 axis=right-left;
        if(length(axis)<1.e-6)axis=q-p;
        axis=axis*(1./length(axis));
        if(axis.x< -1.e-6||(std::abs(axis.x)<=1.e-6&&axis.y<0)){
            std::swap(left,right);axis=axis*(-1.);
        }
        const Vec2 down(-axis.y,axis.x);
        const double height=std::max(size*1.12,std::min(span*.96,size*1.70));
        const auto rotation=std::to_string(std::lround(std::atan2(axis.y,axis.x)*65536.*180./3.141592653589793));
        auto bracket=[&](Vec2 cross,bool opening){
            // Keep an ordinary editable text fallback for external CDXML readers.
            Vec2 at=cross+down*(height*.27)-axis*(height*(opening?.065:.265));
            auto id=caption(at,height,opening?"[":"]");
            d.extensions(ObjectRef(ObjectKind::Text,id)).set("studio.text.RotationAngle",rotation);
        };
        bracket(left,true);bracket(right,false);
        const double numberSize=size*.60;
        // Typeset the subscript in the local frame of the closing bracket.
        Vec2 label=right+axis*(height*.065)+down*(height*.45+numberSize*.70);
        auto countId=caption(label,numberSize,digits.c_str());
        d.extensions(ObjectRef(ObjectKind::Text,countId)).set("studio.text.RotationAngle",rotation);
    }else{
        const double height=size+std::abs(p.y-q.y);
        const double left=std::min(p.x,q.x)-size*.53,rightX=std::max(p.x,q.x)+size*.27;
        const double baseline=(p.y+q.y)*.5+height*.30;
        caption(Vec2(left,baseline),height,keep==1?"(":"[");
        caption(Vec2(rightX,baseline),height,keep==1?")":"]");
        caption(Vec2(rightX+height*.38,baseline+height*.20+size*.18),size*.72,digits.c_str());
    }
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

using studio_repeat::expand;

// Use the expanded unit plus the smaller free end. Pinning both sides of
// a long chain prevents the layout engine from correcting its bond lengths.
inline std::vector<ObjectRef> cleanupScope(const Document& d,const std::vector<ObjectRef>& expanded){
    using namespace studio_repeat;
    AtomSet selected;
    for(auto ref:expanded)if(ref.kind==ObjectKind::Atom)selected.insert(ref.id);
    AtomSet todo=selected,moving=selected;
    while(!todo.empty()){
        AtomSet part;Fragment pending{*todo.begin()};
        while(!pending.empty()){
            auto id=pending.back();pending.pop_back();
            if(!todo.erase(id))continue;
            part.insert(id);
            for(auto link:d.incidentBonds(id))pending.push_back(opposite(*d.bonds().alive(link),id));
        }
        auto ends=boundaries(d,part);
        if(ends.size()!=2)continue;
        auto left=flank(d,ends[0].outside,part);
        if(left.count(ends[1].outside))continue;
        auto right=flank(d,ends[1].outside,part);
        auto& freeEnd=left.size()<right.size()?left:right;
        moving.insert(freeEnd.begin(),freeEnd.end());
    }
    std::vector<ObjectRef> result;
    for(auto id:moving){
        ObjectRef ref(ObjectKind::Atom,id);
        if(!d.extensions(ref).findValue("pst.attr.MoleculeStudioLocked"))result.push_back(ref);
    }
    return result;
}

inline void checkDrawing(const std::string& folder){
    auto require=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    // Vinylene + para-phenylene, including a single selected unit.
    for(int copies:{1,2}){
        Session session;auto& d=session.doc;
        studio_repeat::AtomSet picked;
        auto atom=[&](double x,double y){
            ObjectId id;require(d.addAtom(Vec2(80+x,130+y),6,&id).ok(),"ring atom");return id;
        };
        auto join=[&](ObjectId a,ObjectId b,bool dbl=false){
            ObjectId link;require(d.addBond(a,b,&link).ok(),"ring edge");
            if(dbl)require(d.setBondOrder(link,BondOrder::Double).ok(),"ring order");
        };
        auto prev=atom(-20,0);
        for(int k=0;k<copies;++k){
            double x=100*k;
            ObjectId ring[6];
            for(int j=0;j<6;++j){
                double a=j*3.141592653589793/3;
                ring[j]=atom(x+20-20*cos(a),20*sin(a));picked.insert(ring[j]);
            }
            join(prev,ring[0]);
            for(int j=0;j<6;++j)join(ring[j],ring[(j+1)%6],j%2==k%2);
            auto left=atom(x+60,0),right=atom(x+80,0);
            picked.insert(left);picked.insert(right);
            join(ring[3],left);join(left,right,true);prev=right;
        }
        join(prev,atom(100*copies,0));
        auto gid=collapse(d,picked);
        auto members=d.groups().alive(gid)->members;
        auto count=members.back().id;
        require(d.stats().aliveAtoms==10&&d.plainText(count)==std::to_string(copies),"phenylene vinylene repeat detection");
        require(d.plainText(members[members.size()-3].id)=="[","phenylene brackets");
        Document tmp=d;
        require(expand(tmp,gid).size()==size_t(8*copies),"unchanged phenylene expansion");
        require(d.setTextPlain(count,"3").ok(),"edit ring count");
        auto formula=studio::analyze(d,{{ObjectKind::Group,gid}});
        require(formula.valid&&formula.plain=="C26H24","ring repeat formula");
        auto file=folder+"/phenylene"+std::to_string(copies)+".cdxml";
        require(session.save(file,true).ok(),"save ring unit");
        Session reopened;require(reopened.open(file).ok(),"reopen ring unit");
        ObjectId restored=kInvalidObjectId;
        for(auto& g:reopened.doc.groups().records())if(g.isAlive()&&g.label=="Repeat unit")restored=g.id;
        require(restored!=kInvalidObjectId&&expand(reopened.doc,restored).size()==24,"expand restored ring unit");
        int db=0;for(auto& b:reopened.doc.bonds().records())if(b.isAlive()&&b.order==BondOrder::Double)++db;
        require(db==12&&reopened.doc.stats().aliveAtoms==26,"phenylene connectivity");
    }
    for(bool different:{false,true}){
        Document d;studio_repeat::AtomSet selected;
        auto add=[&](int z,int x,int y,ObjectId parent){
            ObjectId id,b;require(d.addAtom(Vec2(x,y),z,&id).ok(),"branch atom");
            if(parent!=kInvalidObjectId)require(d.addBond(parent,id,&b).ok(),"branch bond");
            return id;
        };
        auto prev=add(6,0,0,kInvalidObjectId);
        for(int i=0;i<2;++i){
            auto c=add(6,i*40+20,0,prev);
            selected.insert(c);selected.insert(add(6,i*40+20,20,c));
            prev=add(i&&different?7:8,i*40+40,0,c);selected.insert(prev);
        }
        add(6,100,0,prev);
        auto gid=collapse(d,selected);
        auto count=d.groups().alive(gid)->members.back().id;
        require(d.plainText(count)==(different?"1":"2"),"branch and element matching");
        require(expand(d,gid).size()==6&&d.stats().aliveAtoms==8,"restore branch and heteroatoms");
    }
    // Leave at least two exterior bonds: selecting the entire chain hides
    // the straight-angle regression at the first atom beyond the selection.
    for(int repeatCount:{1,2,3,4,24}){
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
        auto folded=studio::analyze(d,{{ObjectKind::Group,*result}});
        require(folded.valid&&folded.plain==(unsaturated?"C6H10":"C6H14"),"folded formula");
        require(d.setTextPlain(count.id,"4").ok(),"edit repeat count");
        auto edited=studio::analyze(d,{{ObjectKind::Atom,atoms.front()}});
        require(edited.valid&&edited.plain==(unsaturated?"C10H14":"C6H14"),"edited repeat formula");
        Document serviceDoc;std::vector<ObjectRef> scope;
        for(const auto& atom:d.atoms().records())if(atom.isAlive())scope.emplace_back(ObjectKind::Atom,atom.id);
        require(studioio::appendChemical(d,serviceDoc,scope).ok(),"expand service snapshot");
        require(serviceDoc.stats().aliveAtoms==(unsaturated?10:6)&&d.groups().alive(*result),"service snapshot keeps source folded");
        int db=0;for(auto& b:serviceDoc.bonds().records())if(b.isAlive()&&b.order==BondOrder::Double)++db;
        require(db==(unsaturated?4:0),"service snapshot double bond count");
        {
            Document rotated=d;
            auto members=rotated.groups().alive(*result)->members;
            auto close=members[members.size()-2],open=members[members.size()-3];
            require(rotated.plainText(open.id)==(unsaturated?"[":"(")&&rotated.plainText(close.id)==(unsaturated?"]":")"),"repeat bracket type");
            auto matrix=selection::Affine2::rotation(Vec2(100,100),37.);
            auto target=matrix.apply(rotated.texts().get(count.id)->position);
            require(studio_geom::transformObjects(rotated,{{ObjectKind::Group,*result}},matrix).ok(),"rotate repeat group");
            require(length(rotated.texts().get(count.id)->position-target)<1.e-6,"repeat count follows rotation");
            auto angle=[&](ObjectRef ref){
                auto value=rotated.extensions(ref).findValue("studio.text.RotationAngle");
                return value?std::atof(value->c_str()):0.;
            };
            require(std::abs(angle(count)-angle(close))<1.&&std::abs(angle(close)-angle(open))<1.,"brackets and count share orientation");
        }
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
        try{
            const auto digest=s.doc.digest();
            Document prepared=s.doc;
            std::vector<ObjectRef> preview;
            for(auto id:folded){
                auto refs=repeat_chain::expand(prepared,id);
                preview.insert(preview.end(),refs.begin(),refs.end());
            }
            auto scope=repeat_chain::cleanupScope(prepared,preview);
            bool changed=false;
            auto clean=cleanExpandedGeometry(h,prepared,scope,&changed,{},true);
            if(!clean.ok()){error(clean);invalidate();return;}
            std::map<ObjectId,Vec2> positions;
            for(auto ref:scope)positions[ref.id]=prepared.atoms().alive(ref.id)->position;
            auto expanded=std::make_shared<std::vector<ObjectRef>>();
            auto applied=s.submit(Command("展开重复结构",kInvalidateStructure|kInvalidateGeometry|kInvalidateAppearance,
                [folded,expanded,digest,positions](CommandContext& c){
                    try{
                        if(c.document.digest()!=digest)return CommandResult::fail(ErrorCode::RevisionConflict,"结构已改变，请重新展开");
                        expanded->clear();
                        for(auto id:folded){
                            auto refs=repeat_chain::expand(c.document,id);
                            expanded->insert(expanded->end(),refs.begin(),refs.end());
                        }
                        studio_repeat::AtomSet moved;
                        for(auto& item:positions){
                            auto atom=c.document.atoms().alive(item.first);
                            if(!atom)return CommandResult::fail(ErrorCode::InvalidGeometry,"展开原子映射不完整");
                            if(length(atom->position-item.second)<1.e-8)continue;
                            studio_repeat::checkedRepeat(c.document.setAtomPosition(item.first,item.second));
                            moved.insert(item.first);
                            auto& bag=c.document.extensions({ObjectKind::Atom,item.first});
                            for(auto key:{"studio.atom.z","pst.attr.MoleculeStudioDisplayZ","pst.attr.xyz"})bag.erase(key);
                        }
                        studio_repeat::checkedRepeat(studio_repeat::reflow(c.document,moved));
                        return CommandResult::success();
                    }catch(const std::exception& e){return CommandResult::fail(ErrorCode::InvalidArgument,e.what());}
                }),"展开重复结构");
            error(applied);
            if(applied.ok()){s.selected=*expanded;status=changed?"重复结构已展开并自动整理":"已按重复次数展开";}
        }catch(const std::exception& e){status=e.what();}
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
