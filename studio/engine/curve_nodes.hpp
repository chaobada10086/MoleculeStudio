#pragma once
#include "next/arrows_curves/tools.hpp"
#include "next/render/scene_builder.hpp"
#include "next/arrows_curves/render_bridge.hpp"
#include <algorithm>
#include <cmath>
#include <limits>

namespace r62 { namespace arrows {
class CurveNodes final : public core::Tool {
    using Vec = core::Vec2;
    using Path = core::PathRecord;
    using Host = core::ToolHost;
    using Result = core::CommandResult;
    using Id = core::ObjectId;
    using Ref = core::ObjectRef;
    static size_t none(){return std::numeric_limits<size_t>::max();}
    Id selected_=core::kInvalidObjectId;
    size_t anchor_=none(), grabbed_=none();
    Vec press_;
    bool moved_=false, unsupported_=false;
    std::vector<Vec> draft_;
    uint64_t revision_=0, cachedRevision_=0, cachedSerial_=0;
    render::Scene dragScene_;
    std::vector<size_t> dragSlots_;
    Id cachedPath_=core::kInvalidObjectId;
    struct Hit {Id id=core::kInvalidObjectId;size_t a=0,b=0;double t=0,distance=0;};
    static bool handle(const Path& p,size_t i){return i<p.pointKind.size()&&p.pointKind[i]==1;}
    static bool eligible(const core::Document& doc,const Path& p){
        if(!p.isAlive()||p.points.size()<2)return false;
        const auto& bag=doc.extensions(Ref(core::ObjectKind::Path,p.id));
        return !bag.findValue("studio.cdxml.graphic")&&!bag.findValue("studio.ring");
    }
    static Vec mix(Vec a,Vec b,double t){return a+(b-a)*t;}
    static Vec evaluate(Vec a,Vec c,Vec b,double t){return mix(mix(a,c,t),mix(c,b,t),t);}
    static double parameter(Vec a,Vec b,Vec p){
        auto d=b-a;double len=core::dot(d,d);
        return len>1e-18?std::max(0.,std::min(1.,core::dot(p-a,d)/len)):0.;
    }
    static double radius(Host& host,double pixels){auto v=host.view();return v.deviceRadiusToDocument(pixels*v.dpiScale);}
    static void spanHit(const Path& path,size_t a,size_t b,Vec point,Hit& hit){
        Vec start=path.points[a],end=path.points[b];bool curved=b>a+1;
        Vec c=curved?path.points[a+1]:mix(start,end,.5);
        double r=hit.distance;
        if(point.x<std::min({start.x,c.x,end.x})-r||point.x>std::max({start.x,c.x,end.x})+r||
           point.y<std::min({start.y,c.y,end.y})-r||point.y>std::max({start.y,c.y,end.y})+r)return;
        double t=parameter(start,end,point);
        if(curved){
            // Project onto short chords, then refine on the actual quadratic.
            double best=std::numeric_limits<double>::max();
            Vec previous=start;
            for(int i=1;i<=16;++i){Vec next=evaluate(start,c,end,i/16.);
                double u=parameter(previous,next,point),d=core::length(mix(previous,next,u)-point);
                if(d<best){best=d;t=(i-1+u)/16.;}previous=next;
            }
            double lo=std::max(0.,t-.065),hi=std::min(1.,t+.065);
            for(int i=0;i<25;++i){double l=(2*lo+hi)/3,h=(lo+2*hi)/3;
                if(core::length(evaluate(start,c,end,l)-point)<core::length(evaluate(start,c,end,h)-point))hi=h;else lo=l;}
            t=(lo+hi)*.5;
        }
        double distance=core::length(evaluate(start,c,end,t)-point);
        if(distance<=hit.distance){hit.id=path.id;hit.a=a;hit.b=b;hit.t=t;hit.distance=distance;}
    }
    static Hit nearest(Host& host,Vec point,Id restrictTo=core::kInvalidObjectId){
        Hit hit;hit.distance=radius(host,7);
        auto inspect=[&](const Path& p){
            if(!eligible(host.document(),p))return;
            for(size_t a=0,b=1;b<p.points.size();a=b,++b){if(handle(p,b)&&b+1<p.points.size())++b;spanHit(p,a,b,point,hit);}
            if(p.closed&&p.points.front()!=p.points.back())spanHit(p,p.points.size()-1,0,point,hit);
        };
        if(restrictTo!=core::kInvalidObjectId){auto p=host.document().paths().alive(restrictTo);if(p)inspect(*p);}
        else for(const auto& p:host.document().paths().records())inspect(p);
        return hit;
    }
    static bool closure(const Path& p){return p.closed&&p.points.size()>2&&p.points.front()==p.points.back();}
    static bool adjacent(const Path& p,size_t i,size_t anchor){
        if(anchor>=p.points.size())return false;
        if(i+1==anchor||anchor+1==i)return true;
        return closure(p)&&((anchor==0&&i+2==p.points.size())||(anchor+1==p.points.size()&&i==1));
    }
    size_t pick(const Path& p,Vec at,double r)const{
        size_t best=none();double dist=r;
        for(size_t i=0;i<p.points.size();++i){
            if(handle(p,i)&&!adjacent(p,i,anchor_))continue;
            if(closure(p)&&i+1==p.points.size())continue;
            const double d=core::length(p.points[i]-at);
            if(d<dist){dist=d;best=i;}
        }
        return best;
    }
    static core::Error write(Host& host,Id id,std::vector<Vec> points,std::vector<uint8_t> kinds){
        return host.submit(core::Command("curves.edit",core::kInvalidateGeometry|core::kInvalidateAppearance,
            [id,points,kinds](core::CommandContext& ctx){
                auto p=ctx.document.paths().mutableGet(id);
                if(!p||!p->isAlive())return Result::fail(core::ErrorCode::NotFound,"Curve missing");
                p->points=points;p->pointKind=kinds;ctx.document.noteTouchedPath(id);return Result::success();
            }),"curves.edit");
    }
    static std::vector<uint8_t> kinds(const Path& p){auto result=p.pointKind;result.resize(p.points.size());return result;}
    const Path* path(Host& host)const{
        auto p=host.document().paths().alive(selected_);
        const auto& selection=host.selection();
        return p&&selection.size()==1&&selection[0]==Ref(core::ObjectKind::Path,selected_)?p:nullptr;
    }
    void clearDrag(){grabbed_=none();moved_=false;draft_.clear();}
public:
    const core::ToolId& id()const override {static const core::ToolId id("r62.tool.pen.editCurve");return id;}
    core::ToolBehavior behavior()const override{return core::ToolBehavior::EditCurve;}
    core::Invalidation activate(Host& host)override{
        selected_=core::kInvalidObjectId;anchor_=none();unsupported_=false;clearDrag();
        if(host.selection().size()==1){auto ref=host.selection().front();
            if(ref.kind==core::ObjectKind::Path){auto p=host.document().paths().alive(ref.id);if(p&&eligible(host.document(),*p))selected_=p->id;}}
        return core::kInvalidateSelection;
    }
    bool unsupported()const{return unsupported_;}
    void historyChanged(){anchor_=none();clearDrag();}
    static Id curveAt(Host& host,Vec at){return nearest(host,at).id;}
    bool selected(Host& host)const{return path(host)!=nullptr;}
    bool dragging()const{return grabbed_!=none();}
    bool select(Host& host,Id id,Vec at){
        auto p=host.document().paths().alive(id);if(!p||!eligible(host.document(),*p))return false;
        clearDrag();unsupported_=false;selected_=id;anchor_=none();
        host.setSelection({Ref(core::ObjectKind::Path,id)});
        anchor_=pick(*p,at,radius(host,7));return true;
    }
    Result beginGesture(Host& host,const core::PointerState& p,core::HitContext& hits)override{
        clearDrag();unsupported_=false;
        auto current=path(host);
        if(current){size_t index=pick(*current,p.position,radius(host,7));
            if(index!=none()){if(!handle(*current,index))anchor_=index;
                grabbed_=index;press_=p.position;return Result::success(core::kInvalidateAppearance);}}
        auto hit=nearest(host,p.position);
        if(hit.id!=core::kInvalidObjectId){select(host,hit.id,p.position);}
        else {
            const double r=radius(host,5);Vec half(r,r);
            for(const auto& ref:hits.objectsInBox(core::Box(p.position-half,p.position+half))){
                if(ref.kind!=core::ObjectKind::Path)continue;
                auto record=host.document().paths().alive(ref.id);
                if(record&&!eligible(host.document(),*record)){unsupported_=true;break;}}
            host.clearSelection();selected_=core::kInvalidObjectId;anchor_=none();
        }
        return Result::success(core::kInvalidateSelection);
    }
    Result updateGesture(Host& host,const core::PointerState& p,core::HitContext&)override{
        auto current=path(host);
        if(!current||grabbed_>=current->points.size())return Result::noChange();
        Vec delta=p.position-press_;if(!moved_&&core::length(delta)<radius(host,1.8))return Result::noChange();
        moved_=true;draft_=current->points;++revision_;
        if(handle(*current,grabbed_)){draft_[grabbed_]=draft_[grabbed_]+delta;}
        else {
            // Repeated knots are closure seams (also used for linked traced contours).
            const Vec knot=current->points[grabbed_];
            for(size_t i=0;i<draft_.size();++i){if(!handle(*current,i)){
                if(i==grabbed_||(current->closed&&current->points[i]==knot))draft_[i]=draft_[i]+delta;
            }else if(adjacent(*current,i,grabbed_)||(current->closed&&i>0&&i+1<draft_.size()&&
                       (current->points[i-1]==knot||current->points[i+1]==knot)))draft_[i]=draft_[i]+delta;}
        }
        return Result::success(core::kInvalidateAppearance);
    }
    Result endGesture(Host& host,const core::PointerState& p,core::HitContext& hits)override{
        if(grabbed_==none())return Result::noChange();updateGesture(host,p,hits);
        auto current=path(host);core::Error e;
        if(current&&moved_&&draft_!=current->points)e=write(host,selected_,draft_,kinds(*current));
        clearDrag();return e.ok()?Result::success(core::kInvalidateAppearance):Result::fail(e.code,e.message);
    }
    Result cancelGesture(Host&)override{clearDrag();return Result::success(core::kInvalidateAppearance);}
    bool insert(Host& host,Vec at){
        auto p=path(host);if(!p||pick(*p,at,radius(host,6))!=none())return false;
        auto hit=nearest(host,at,selected_);if(hit.id!=selected_||hit.t<=1e-5||hit.t>=1-1e-5)return false;
        auto pts=p->points;auto flags=kinds(*p);const size_t middle=hit.a+1;
        if(hit.b>middle){
            auto l=mix(pts[hit.a],pts[middle],hit.t),r=mix(pts[middle],pts[hit.b],hit.t);
            pts[middle]=l;pts.insert(pts.begin()+middle+1,{mix(l,r,hit.t),r});
            flags.insert(flags.begin()+middle+1,{0,1});anchor_=middle+1;
        }else{
            auto knot=mix(pts[hit.a],pts[hit.b],hit.t);pts.insert(pts.begin()+middle,knot);
            flags.insert(flags.begin()+middle,0);anchor_=middle;
        }
        return write(host,selected_,pts,flags).ok();
    }
    bool remove(Host& host){
        auto p=path(host);if(!p||anchor_>=p->points.size()||handle(*p,anchor_))return false;
        auto pts=p->points;auto flags=kinds(*p);size_t i=anchor_;
        size_t count=std::count(flags.begin(),flags.end(),0)-(closure(*p)?1:0);
        if(count<=(p->closed?3u:2u))return false;
        if(p->closed){
            if(!closure(*p)){pts.push_back(pts.front());flags.push_back(0);}
            // A repeated internal junction joins multiple contours in a trace.
            if(std::count(pts.begin(),pts.end()-1,pts[i])>1)return false;
            if(i==0||i+1==pts.size()){
                pts.pop_back();flags.pop_back();size_t pivot=1;while(flags[pivot])++pivot;
                std::rotate(pts.begin(),pts.begin()+pivot,pts.end());std::rotate(flags.begin(),flags.begin()+pivot,flags.end());
                i=pts.size()-pivot;pts.push_back(pts.front());flags.push_back(0);
            }
        }
        bool left=i>0&&flags[i-1],right=i+1<pts.size()&&flags[i+1];
        size_t begin=i-(left?1:0),end=i+1+(right?1:0);
        bool join=(left||right)&&begin>0&&end<pts.size();
        Vec control;
        if(join){
            Vec a=pts[begin-1],m=pts[i],b=pts[end];
            Vec c1=left?pts[i-1]:mix(a,m,.5),c2=right?pts[i+1]:mix(m,b,.5);
            double d1=core::length(m-c1),d2=core::length(c2-m);
            double split=d1+d2>1e-12?std::max(.001,std::min(.999,d1/(d1+d2))):.5;
            // Fit one quadratic to the two old spans with fixed endpoints. For
            // two halves of a de Casteljau split this recovers the original curve.
            double weight=0;
            for(int n=1;n<16;++n){double t=n/16.,u=1-t,w=2*u*t;
                Vec old=t<=split?evaluate(a,c1,m,t/split):evaluate(m,c2,b,(t-split)/(1-split));
                control=control+(old-a*(u*u)-b*(t*t))*w;weight+=w*w;}
            control=control*(1/weight);
        }
        pts.erase(pts.begin()+begin,pts.begin()+end);flags.erase(flags.begin()+begin,flags.begin()+end);
        if(join){pts.insert(pts.begin()+begin,control);flags.insert(flags.begin()+begin,1);}
        anchor_=none();return write(host,selected_,pts,flags).ok();
    }
    void appendHandles(Host& host,core::PreviewScene& overlay)const{
        auto p=path(host);if(!p)return;
        const auto& pts=moved_?draft_:p->points;double unit=radius(host,1);
        auto mark=[&](core::PreviewPrimitive kind,std::vector<Vec> points,uint32_t color,uint32_t fill,double width){
            core::PreviewItem item;item.primitive=kind;item.points=std::move(points);item.style.colorRGBA=color;
            item.style.width=width*unit;item.fillEnabled=fill!=0;item.fillRGBA=fill;overlay.add(item);};
        for(size_t i=1;i+1<pts.size();++i)if(handle(*p,i)&&adjacent(*p,i,anchor_)){
            mark(core::PreviewPrimitive::Polyline,{pts[i-1],pts[i],pts[i+1]},0xCF722CFFu,0,1.3);
            mark(core::PreviewPrimitive::Circle,{pts[i],Vec(4.3*unit,0)},0x9C4A0DFFu,0xFFD3A1FFu,1.6);}
        for(size_t i=0;i<pts.size();++i)if(!handle(*p,i)&&!(closure(*p)&&i+1==pts.size())){
            auto half=Vec(1,1)*((i==anchor_?5.:3.6)*unit);
            mark(core::PreviewPrimitive::Rect,{pts[i]-half,pts[i]+half},0x1557B0FFu,i==anchor_?0x256BD5FFu:0xFFFFFFFFu,1.6);}
    }
    const render::Scene& scene(Host& host,const render::Scene& base,const render::Scene& documentScene,uint64_t serial){
        if(!moved_||base.size()!=documentScene.size()+2)return base;
        if(cachedRevision_==revision_&&cachedSerial_==serial)return dragScene_;
        auto p=path(host);if(!p)return base;
        CurveStyleSpec style;bool native=false;readCurve(host.document(),selected_,nullptr,nullptr,nullptr,&style,&native);
        if(!native)style=*curveStyleByCommand("curveStyle_Plain");
        CurveGeometry g;
        if(!buildCurveGeometry(draft_,kinds(*p),p->closed&&(native||!closure(*p)),style,
                               host.document().defaultLineWidth(),Tessellation(),&g).ok()||g.contours.empty())return base;
        const Ref ref(core::ObjectKind::Path,selected_);std::vector<render::Primitive> replacements;
        if(native)appendCurvePrimitives(g,ref,revision_,100,0,&replacements);
        if(!native){
            auto original=std::find_if(documentScene.primitives().begin(),documentScene.primitives().end(),[&](const render::Primitive& q){return q.source==ref;});
            if(original==documentScene.primitives().end())return base;
            auto q=*original;q.points=g.contours.front();replacements.push_back(q);
        }
        // Copy the stationary drawing once per drag. Normal pointer moves update
        // only the changed path slots. A topology change may add or remove contours.
        if(cachedPath_!=selected_||cachedSerial_!=serial||dragSlots_.size()!=replacements.size()){
            cachedPath_=selected_;dragSlots_.clear();dragScene_.clear();dragScene_.reserve(base.size()+replacements.size());
            bool emitted=false;
            // GPU primitives omit their source refs; the first two are the
            // backdrop and page. Document primitives retain the object identity.
            for(size_t slot=0;slot<base.size();++slot){
                if(slot<2||documentScene.primitives()[slot-2].source!=ref){dragScene_.add(base.primitives()[slot]);continue;}
                if(emitted)continue;emitted=true;
                for(auto& q:replacements){
                    auto it=std::find_if(documentScene.primitives().begin(),documentScene.primitives().end(),
                        [&](const render::Primitive& old){return old.source==ref&&old.kind==q.kind;});
                    if(it!=documentScene.primitives().end()){q.style=it->style;q.layer=it->layer;q.z=it->z;}
                    q.source=Ref();q.cacheKey=0;
                    dragSlots_.push_back(dragScene_.size());dragScene_.add(q);}
            }
        }
        for(size_t i=0;i<dragSlots_.size();++i){
            auto& target=dragScene_.mutablePrimitives()[dragSlots_[i]];
            target.points=std::move(replacements[i].points);target.subpaths=std::move(replacements[i].subpaths);
            target.version=0x8000000000000000ULL^revision_;target.bounds=render::geom::computeBounds(target,.6);}
        dragScene_.touch();
        cachedSerial_=serial;cachedRevision_=revision_;return dragScene_;
    }
};
}}
