#pragma once
namespace cycle_editor {
using namespace studio::catalytic;
inline void check(Error e){if(!e.ok())throw std::runtime_error(e.message);}
inline ObjectRef atom(ObjectId id){return ObjectRef(ObjectKind::Atom,id);}
inline ObjectRef arrow(ObjectId id){return ObjectRef(ObjectKind::Arrow,id);}
struct Item {
    enum Type{Metal,Text,Structure} type=Metal;
    CatalyticMetal metal;
    std::string label;
    std::shared_ptr<Session> fragment;
    ObjectId original=kInvalidObjectId;
    bool draft=true;
    static Item text(std::string value){
        Item a;a.type=Text;a.label=value;a.draft=false;return a;
    }
    static Item capture(const Document& d,ObjectId id,bool existing=false){
        Item a;a.type=Structure;a.draft=false;
        auto refs=component(d,id);
        if(refs.empty())throw std::runtime_error("请选择一个结构式。");
        if(existing){
            a.original=id;
            if(d.extensions(atom(id)).findValue(CatalyticMetal::attr("Metal"))){
                a.metal=CatalyticMetal::read(d,id);
                if(a.metal.validate().empty())a.type=Metal;
            }else if(refs.size()==1&&d.atoms().alive(id)->semantics.nodeType==uint8_t(NodeType::Query)){
                a.type=Text;a.label=d.atomLabel(id);
            }
        }
        a.fragment=std::make_shared<Session>();
        check(studioio::append(d,a.fragment->doc,refs,Vec2()-center(d,id),nullptr));
        a.fragment->refresh();return a;
    }
    ObjectId put(Document& d,Vec2 p,bool preview)const{
        if(!preview&&original!=kInvalidObjectId)return original;
        ObjectId id=kInvalidObjectId;
        if(fragment){
            std::vector<ObjectRef> made;
            check(studioio::append(fragment->doc,d,fragment->all(),p,&made));
            for(auto r:made)if(r.kind==ObjectKind::Atom){
                if(id==kInvalidObjectId||d.extensions(r).findValue(CatalyticMetal::attr("Metal")))id=r.id;
            }
        }else if(type==Metal)id=metal.apply(d,id,p);
        else{
            check(d.addAtom(p,6,&id));auto sem=d.atoms().alive(id)->semantics;
            sem.nodeType=uint8_t(NodeType::Query);sem.showLabel=true;sem.implicitHydrogens=0;
            d.setAtomSemantics(id,sem);d.setAtomLabel(id,label);
        }
        if(id==kInvalidObjectId)throw std::runtime_error("无法插入这个结构。");
        if(!preview)d.extensions(atom(id)).set(CatalyticMetal::attr("EditorNode"),"1");
        return id;
    }
};
struct Step {
    Item core;
    std::vector<Item> add,release;
    int child=-1;
    Item& at(int slot){return slot==0?core:slot<=int(add.size())?add[slot-1]:release[slot-add.size()-1];}
    int count()const{return 1+int(add.size()+release.size());}
    Item next()const{
        Item n=core;n.original=kInvalidObjectId;n.draft=false;
        if(n.type==Item::Metal){
            auto lig=n.metal.labels();
            for(auto& a:add)if(a.type==Item::Text&&a.label.find(',')==std::string::npos&&lig.size()<8)lig.push_back(a.label);
            for(auto& a:release)if(a.type==Item::Text){
                auto it=std::find(lig.begin(),lig.end(),a.label);if(it!=lig.end())lig.erase(it);
            }
            if(lig!=n.metal.labels()){
                n.fragment.reset();n.metal.ligands.clear();
                for(auto& v:lig){if(!n.metal.ligands.empty())n.metal.ligands+=",";n.metal.ligands+=v;}
            }
        }
        return n;
    }
};
struct Ring {
    int parent=-1,focus=0;
    double rx=130,ry=110,rotation=0;
    bool cw=true,fixed=false;
    std::vector<Step> steps=std::vector<Step>(4);
};
inline double segmentGap(Vec2 p,Vec2 a,Vec2 b){
    auto v=b-a;return length(p-a-v*std::max(0.,std::min(1.,dot(p-a,v)/std::max(1e-10,dot(v,v)))));
}
struct Graph {
    struct Edge{ObjectId from,to,id;bool incoming;};
    std::map<ObjectId,Edge> cycle;
    std::multimap<ObjectId,Edge> branches;
    std::map<ObjectId,ObjectId> roots;
    explicit Graph(const Document& d){
        std::multimap<std::string,ObjectId> parents,children;
        for(auto& e:d.arrows().records())if(e.isAlive()){
            auto mode=d.extensions(arrow(e.id)).findValue(key());if(!mode)continue;
            arrows::ArrowParams p;bool valid=false;arrows::readArrow(d,e.id,&p,&valid);if(!valid)continue;
            auto a=p.electronSource,b=p.electronTarget;Edge link={a.id,b.id,e.id,*mode=="in"};
            if(*mode=="cycle"&&a.kind==ObjectKind::Atom&&b.kind==ObjectKind::Atom){
                cycle[a.id]=link;
                auto& ext=d.extensions(arrow(e.id));
                if(auto tag=ext.findValue(CatalyticMetal::attr("ChildRing")))parents.emplace(*tag,e.id);
                if(auto tag=ext.findValue(CatalyticMetal::attr("ParentRing")))children.emplace(*tag,a.id);
                for(auto r:component(d,a.id))if(r.kind==ObjectKind::Atom)roots[r.id]=a.id;
            }else if(*mode=="in"&&b.kind==ObjectKind::Arrow&&a.kind==ObjectKind::Atom)branches.emplace(b.id,link);
            else if(*mode=="out"&&a.kind==ObjectKind::Arrow&&b.kind==ObjectKind::Atom)branches.emplace(a.id,link);
        }
        // A paired tag survives renumbering. Match the nearest copy after paste.
        std::set<ObjectId> used;
        for(auto& parent:parents){
            auto range=children.equal_range(parent.first);double best=1e100;ObjectId child=kInvalidObjectId;
            for(auto it=range.first;it!=range.second;++it)if(!used.count(it->second)){
                auto edges=loop(it->second);
                for(auto e:edges){
                    auto gap=length(point(d,arrow(e.id))-point(d,arrow(parent.second)));
                    if(gap<best){best=gap;child=it->second;}
                }
            }
            if(child!=kInvalidObjectId){
                used.insert(child);branches.emplace(parent.second,Edge{parent.second,child,kInvalidObjectId,false});
            }
        }
    }
    std::vector<Edge> loop(ObjectId start)const{
        std::vector<Edge> edges;auto i=roots.find(start);if(i==roots.end())return {};
        auto root=i->second;
        do{
            auto e=cycle.find(root);if(e==cycle.end()||edges.size()>=12)return {};
            edges.push_back(e->second);auto n=roots.find(e->second.to);if(n==roots.end())return {};
            root=n->second;
        }while(root!=i->second);
        return edges.size()<3?std::vector<Edge>():edges;
    }
};
struct Plan {
    std::vector<Ring> rings=std::vector<Ring>(1);
    std::set<ObjectId> oldEdges,oldAtoms;
    Vec2 origin;
    ObjectId shape=kInvalidObjectId;
    int focusNode(ObjectId root,int idx=0){
        auto& r=rings[idx];
        for(size_t i=0;i<r.steps.size();++i){
            auto& step=r.steps[i];
            int found=step.core.original==root?idx:step.child>=0?focusNode(root,step.child):-1;
            if(found>=0){r.focus=int(i);return found;}
        }
        return -1;
    }
    void load(const Document& d,const Graph& graph,const std::vector<Graph::Edge>& edges,int idx){
        Ring r;r.parent=rings[idx].parent;r.steps.resize(edges.size());
        Vec2 mid;
        for(auto e:edges){oldEdges.insert(e.id);oldAtoms.insert(e.from);mid=mid+center(d,e.from);}
        mid=mid*(1./edges.size());if(idx==0)origin=mid;
        auto up=center(d,edges[0].from)-mid,side=center(d,edges[1].from)-mid;
        r.cw=up.x*side.y>up.y*side.x;
        r.rotation=std::atan2(up.y,up.x)+1.570796326794897;
        r.ry=std::max(1.,length(up));r.rx=1;
        for(size_t j=0;j<edges.size();++j){
            auto e=edges[j];auto& step=r.steps[j];step.core=Item::capture(d,e.from,true);
            auto delta=center(d,e.from)-mid;
            r.rx=std::max(r.rx,std::abs(delta.x*std::cos(r.rotation)+delta.y*std::sin(r.rotation)));
            auto range=graph.branches.equal_range(e.id);
            for(auto it=range.first;it!=range.second;++it){
                auto b=it->second;bool in=b.incoming;
                auto id=in?b.from:b.to;
                auto sub=graph.loop(id);
                if(!sub.empty()){
                    if(in||oldEdges.count(sub.front().id)||step.child>=0)throw std::runtime_error("此循环有共享节点，无法安全重排。");
                    step.child=int(rings.size());rings.emplace_back();rings.back().parent=idx;
                    load(d,graph,sub,step.child);
                }else{
                    (in?step.add:step.release).push_back(Item::capture(d,id,true));oldAtoms.insert(id);
                }
                if(b.id!=kInvalidObjectId)oldEdges.insert(b.id);
            }
        }
        r.rx/=std::sin(6.283185307179586*std::round(edges.size()/4.)/edges.size());
        rings[idx]=std::move(r);
    }
    void clean(Document& d)const{
        std::set<ObjectId> keep;
        std::function<void(int)> visit=[&](int idx){
            for(auto& step:rings[idx].steps){
                keep.insert(step.core.original);
                for(auto& a:step.add)keep.insert(a.original);
                for(auto& a:step.release)keep.insert(a.original);
                if(step.child>=0)visit(step.child);
            }
        };visit(0);
        for(auto id:oldEdges)check(d.removeObject(arrow(id)));
        for(auto id:oldAtoms)if(!keep.count(id)&&d.atoms().alive(id)&&
            (d.extensions(atom(id)).findValue(CatalyticMetal::attr("EditorNode"))||
             d.extensions(atom(id)).findValue(CatalyticMetal::attr("Metal")))){
            auto refs=component(d,id);
            for(auto r:refs)if(r.kind==ObjectKind::Bond)check(d.removeObject(r));
            for(auto r:refs)if(r.kind==ObjectKind::Atom)check(d.removeAtom(r.id));
        }
        if(shape!=kInvalidObjectId)check(d.removeObject(arrow(shape)));
    }
    struct Preview {
        struct Target{int ring,step;ObjectId node,edge;};
        std::vector<Target> targets;
    };
    ObjectId layout(Document& d,int idx,Vec2 pos,std::vector<ObjectRef>& made,Preview* preview=nullptr,Vec2 facing=Vec2())const{
        const auto& r=rings[idx];std::vector<ObjectId> nodes;
        for(auto& step:r.steps)nodes.push_back(step.core.put(d,pos,preview!=nullptr));
        size_t base=made.size();
        const double pi=3.141592653589793;
        auto rotate=[](Vec2 v,double t){return Vec2(v.x*cos(t)-v.y*sin(t),v.x*sin(t)+v.y*cos(t));};
        double rx=r.rx,ry=r.ry,angle=r.rotation;
        if(!r.fixed){
            double radius=0;for(auto id:nodes)radius=std::max(radius,extent(d,id));
            double minimum=(radius+10)/sin(pi/nodes.size());
            rx=std::max(rx,minimum);ry=std::max(ry,minimum);
        }
        auto phase=[&](size_t i){return -pi/2+(r.cw?1:-1)*2*pi*(i+.5)/nodes.size();};
        auto offset=[&](double t){return Vec2(rx*cos(t),ry*sin(t));};
        auto normalAt=[&](double t){return Vec2(cos(t)/rx,sin(t)/ry);};
        if(length(facing)>.5){
            // Place the midpoint of a child arc on the parent arc with opposite normals.
            double best=1e9;Vec2 contact;
            for(size_t j=0;j<nodes.size();++j){
                auto v=normalAt(phase(j));
                double turn=atan2(facing.y,facing.x)-atan2(v.y,v.x);
                turn=atan2(sin(turn),cos(turn));
                if(std::abs(turn)<best){best=std::abs(turn);angle=turn;contact=rotate(offset(phase(j)),turn);}
            }
            pos=pos-contact;
        }
        check(arrange(d,nodes,pos,rx,ry,r.cw,&made,true,angle));
        if(preview)for(size_t j=0;j<nodes.size();++j)preview->targets.push_back({idx,int(j),nodes[j],made[base+j].id});
        auto include=[&](ObjectId id){auto part=component(d,id);made.insert(made.end(),part.begin(),part.end());};
        auto connect=[&](ObjectId id,ObjectRef edge,bool incoming){
            ObjectId branch;auto a=atom(id);
            check(link(d,incoming?a:edge,incoming?edge:a,incoming?"in":"out",incoming?.28:-.28,&branch));
            made.push_back(arrow(branch));
        };
        for(size_t i=0;i<nodes.size();++i){
            include(nodes[i]);auto edge=made[base+i];auto spot=pos+rotate(offset(phase(i)),angle);
            auto v=rotate(normalAt(phase(i)),angle);auto normal=v*(1./std::max(1e-10,length(v)));
            auto tangent=Vec2(-normal.y,normal.x)*(r.cw?1.:-1.);
            auto& step=r.steps[i];if(step.child>=0)normal=normal*(-1.);
            for(int side:{-1,1}){
                double dist=40;
                for(auto& a:side<0?step.add:step.release){
                    auto id=a.put(d,spot,preview!=nullptr);double size=extent(d,id);
                    dist+=size;
                    auto target=spot+normal*dist+tangent*(side*(size+12));
                    check(integration::translateDocumentObjects(d,component(d,id),target-center(d,id)));
                    include(id);connect(id,edge,side<0);dist+=size+14;
                }

            }
            if(step.child>=0){
                auto first=made.size();
                layout(d,step.child,spot,made,preview,normal);
                if(!preview){
                    GUID guid={};if(FAILED(CoCreateGuid(&guid)))throw std::runtime_error("无法建立子循环连接。");
                    wchar_t uuid[48]={};StringFromGUID2(guid,uuid,48);
                    d.extensions(edge).set(CatalyticMetal::attr("ChildRing"),U(uuid));
                    d.extensions(made[first]).set(CatalyticMetal::attr("ParentRing"),U(uuid));
                    d.noteTouchedExtensions(edge,false);d.noteTouchedExtensions(made[first],false);
                }
            }
        }
        return nodes.front();
    }
};

struct Picker {
    App& app;
    ObjectId choice=kInvalidObjectId,hover=kInvalidObjectId;
    std::map<ObjectId,ObjectId> root;
    std::map<ObjectId,Box> boxes;
    Vec2 start,last;
    bool dragging=false,panning=false,lasso=false;
    std::vector<Vec2> trace;
    explicit Picker(App& a):app(a){}
    double px(double x)const{return x*app.scale;}
    Vec2 device(Vec2 p)const{return app.s.view().toDevice(p);}
    ObjectId hit(Vec2 q){
        auto& d=app.s.doc;double best=px(16);ObjectId result=kInvalidObjectId;
        for(auto& kv:root){
            auto gap=length(q-device(d.atoms().alive(kv.first)->position));
            if(gap<best){best=gap;result=kv.second;}
        }
        for(auto& b:d.bonds().records())if(b.isAlive()&&root.count(b.beginAtom)&&root.count(b.endAtom)){
            double gap=segmentGap(q,device(d.atoms().alive(b.beginAtom)->position),device(d.atoms().alive(b.endAtom)->position));
            if(gap<best){best=gap;result=root.at(b.beginAtom);}
        }
        if(result!=kInvalidObjectId)return result;
        best=1e20;
        for(auto& kv:boxes){
            auto a=device(kv.second.min),b=device(kv.second.max);
            if(q.x>=std::min(a.x,b.x)-px(8)&&q.x<=std::max(a.x,b.x)+px(8)&&
               q.y>=std::min(a.y,b.y)-px(8)&&q.y<=std::max(a.y,b.y)+px(8)){
                auto gap=length(q-(a+b)*.5);
                if(gap<best){best=gap;result=kv.first;}
            }
        }
        return result;
    }
    bool inside(Vec2 q)const{
        if(!lasso)return (q.x-start.x)*(q.x-last.x)<=0&&(q.y-start.y)*(q.y-last.y)<=0;
        bool odd=false;
        for(size_t i=0,j=trace.size()-1;i<trace.size();j=i++){
            auto a=trace[j],b=trace[i];
            if((a.y>q.y)!=(b.y>q.y)&&q.x<(b.x-a.x)*(q.y-a.y)/(b.y-a.y)+a.x)odd=!odd;
        }
        return odd;
    }
    ObjectId enclosed()const{
        std::map<ObjectId,int> votes;
        ObjectId result=kInvalidObjectId;int best=0;
        for(auto& pair:root)if(inside(device(app.s.doc.atoms().alive(pair.first)->position))){
            int count=++votes[pair.second];
            if(count>best){best=count;result=pair.second;}
        }
        return result;
    }
    void overlay(render::OverlayScene& o){
        auto view=app.s.view();double unit=view.deviceRadiusToDocument(app.scale);
        auto line=[&](std::vector<Vec2> path,uint32_t color,double width){
            if(path.size()<2)return;
            render::Primitive p;p.layer=render::LayerId(render::layers::kGuide);
            p.kind=render::PrimKind::Polyline;p.points=std::move(path);
            p.style.fill=render::Paint(color,false);p.style.stroke=render::Paint(color,true);p.style.strokeWidth=width*unit;
            p.bounds=render::geom::computeBounds(p,unit);p.version=GetTickCount64();o.add(p);
        };
        auto rectangle=[&](Vec2 a,Vec2 b,bool active){
            line({a,Vec2(b.x,a.y),b,Vec2(a.x,b.y),a},active?0x1855D2FF:0x608ADCFF,active?2.:1.);
        };
        if(dragging){
            if(lasso){
                std::vector<Vec2> path;
                for(auto q:trace)path.push_back(view.toDocument(q));
                path.push_back(view.toDocument(start));line(path,0x1855D2FF,1.5);
            }else rectangle(view.toDocument(start),view.toDocument(last),true);
            return;
        }
        Vec2 pad(4*unit,4*unit);
        for(auto id:{hover==choice?kInvalidObjectId:hover,choice})if(boxes.count(id)){
            auto& b=boxes.at(id);rectangle(b.min-pad,b.max+pad,id==choice);
        }
    }
    struct PickButtons {
        HWND canvas,parent,accept=nullptr,cancel=nullptr;
        int result=0;
        static LRESULT CALLBACK command(HWND h,UINT m,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR data){
            auto self=reinterpret_cast<PickButtons*>(data);
            if(m==WM_COMMAND&&l&&HIWORD(w)==BN_CLICKED){
                HWND button=reinterpret_cast<HWND>(l);
                if(button==self->accept||button==self->cancel){
                    if(IsWindowEnabled(button))self->result=button==self->accept?IDOK:IDCANCEL;
                    return 0;
                }
            }
            return DefSubclassProc(h,m,w,l);
        }
        std::function<bool(Vec2&,Vec2&)> anchor;
        void place(){
            Vec2 a,z;
            if(!anchor||!anchor(a,z)){
                ShowWindow(accept,SW_HIDE);ShowWindow(cancel,SW_HIDE);return;
            }
            RECT b={};GetClientRect(canvas,&b);
            int w=b.right,h=b.bottom;
            auto px=[&](int n){return MulDiv(n,GetDpiForWindow(canvas),96);};
            int inset=px(6),gap=px(4),height=px(33),width=std::min(px(84),w/2-inset-gap);
            if(width<1||h<height||z.x<0||a.x>w||z.y<0||a.y>h){
                ShowWindow(accept,SW_HIDE);ShowWindow(cancel,SW_HIDE);return;
            }
            int margin=width+gap+inset;
            int mid=std::max(margin,std::min(w-margin,int(std::round((a.x+z.x)*.5))));
            int below=int(std::ceil(z.y))+px(13),above=int(std::floor(a.y))-px(13)-height;
            int bottom=h-height-inset;
            int y=below<=bottom?below:above>=inset?above:below-bottom<inset-above?bottom:inset;
            POINT origin={0,0};MapWindowPoints(canvas,parent,&origin,1);
            float dpi=GetDpiForWindow(canvas)/96.f;
            int diameter=int(std::round(2*studio_ui::skinColors().radius(6.f,(std::min(width,height)-2)/dpi)*dpi))+2;
            for(HWND button:{accept,cancel}){
                RECT old;GetClientRect(button,&old);
                SetWindowPos(button,HWND_TOP,origin.x+mid+(button==accept?-gap-width:gap),origin.y+y,
                             width,height,SWP_NOACTIVATE|SWP_SHOWWINDOW);
                if(old.right!=width||old.bottom!=height){
                    auto mask=CreateRoundRectRgn(0,0,width+1,height+1,diameter,diameter);
                    if(mask&&!SetWindowRgn(button,mask,TRUE))DeleteObject(mask);
                }
            }
        }
        explicit PickButtons(HWND h):canvas(h),parent(GetParent(h)){}
        void open(){
            auto button=[&](int id,const wchar_t* caption,DWORD style){
                HWND b=CreateWindowW(L"BUTTON",caption,WS_CHILD|WS_CLIPSIBLINGS|style,0,0,0,0,parent,
                                     (HMENU)(INT_PTR)id,GetModuleHandleW(nullptr),nullptr);
                if(b){SetPropW(b,L"Studio.CanvasAction",(HANDLE)1);studio_ui::styleNativeButton(b);}
                return b;
            };
            accept=button(19621,L"确认",BS_DEFPUSHBUTTON|WS_DISABLED);
            cancel=button(19622,L"取消",BS_PUSHBUTTON);
            if(!accept||!cancel||!SetWindowSubclass(parent,command,19621,(DWORD_PTR)this))
                throw std::runtime_error("无法显示选择按钮。");
            place();
        }
        ~PickButtons(){
            if(IsWindow(parent))RemoveWindowSubclass(parent,command,19621);
            if(IsWindow(accept))DestroyWindow(accept);
            if(IsWindow(cancel))DestroyWindow(cancel);
        }
    };
    static LRESULT CALLBACK cursor(HWND h,UINT m,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR data){
        if(m==WM_SIZE||m==WM_MOVE)reinterpret_cast<PickButtons*>(data)->place();
        if(m==WM_SETCURSOR&&LOWORD(l)==HTCLIENT){SetCursor(LoadCursorW(nullptr,MAKEINTRESOURCEW(32515)));return TRUE;}
        if(m==WM_CONTEXTMENU)return 0;
        return DefSubclassProc(h,m,w,l);
    }
    bool run(){
        prepare();
        HWND canvas=app.canvas;auto owner=GetAncestor(canvas,GA_ROOT);
        auto oldStatus=app.status;
        struct Cleanup{
            App& app;HWND canvas;std::string status;
            ~Cleanup(){
                if(GetCapture()==canvas)ReleaseCapture();
                RemoveWindowSubclass(canvas,Picker::cursor,61);
                app.cyclePickOverlay=nullptr;app.status=status;
                if(IsWindow(canvas))app.invalidate();
            }
        } cleanup{app,canvas,oldStatus};
        PickButtons buttons(canvas);
        buttons.anchor=[&](Vec2& a,Vec2& z){
            auto it=boxes.find(choice);if(it==boxes.end())return false;
            a=device(it->second.min);z=device(it->second.max);return true;
        };
        buttons.open();
        SetWindowSubclass(canvas,cursor,61,(DWORD_PTR)&buttons);
        app.cyclePickOverlay=[this](render::OverlayScene& o){overlay(o);};
        app.status="选择结构  ·  点击或框选  ·  Alt 拖动套索  ·  双击或 Enter 确定  ·  右键或 Esc 返回";
        SetFocus(canvas);SetCursor(LoadCursorW(nullptr,MAKEINTRESOURCEW(32515)));app.invalidate();
        // Keep the real canvas painting and zooming, but do not pass drawing commands to tools.
        MSG msg={};
        while(IsWindow(canvas)){
            if(buttons.result)return buttons.result==IDOK&&choice!=kInvalidObjectId;
            int result=GetMessageW(&msg,nullptr,0,0);
            if(result<=0){if(!result)PostQuitMessage(int(msg.wParam));return false;}
            auto m=msg.message;
            if(m==WM_CLOSE&&msg.hwnd==owner)return false;
            if(m>=WM_KEYFIRST&&m<=WM_KEYLAST){
                if(m==WM_KEYDOWN||m==WM_SYSKEYDOWN){
                    if(msg.wParam==VK_ESCAPE||msg.wParam==VK_F4)return false;
                    if(msg.wParam==VK_RETURN&&choice!=kInvalidObjectId)return true;
                }
                continue;
            }
            if(m>=WM_NCMOUSEMOVE&&m<=WM_NCXBUTTONDBLCLK)continue;
            if(m<WM_MOUSEFIRST||m>WM_MOUSELAST){DispatchMessageW(&msg);continue;}
            if(m==WM_RBUTTONDOWN)return false;
            if(msg.hwnd==buttons.accept||msg.hwnd==buttons.cancel){
                if(hover!=kInvalidObjectId){hover=kInvalidObjectId;InvalidateRect(canvas,nullptr,FALSE);}
                DispatchMessageW(&msg);continue;
            }
            if(msg.hwnd!=canvas)continue;
            if(m==WM_MOUSEWHEEL){if(!dragging&&!panning){DispatchMessageW(&msg);buttons.place();}continue;}
            Vec2 q(GET_X_LPARAM(msg.lParam),GET_Y_LPARAM(msg.lParam));
            if(m==WM_LBUTTONDBLCLK){choice=hit(q);if(choice!=kInvalidObjectId)return true;}
            else if(m==WM_LBUTTONDOWN||m==WM_MBUTTONDOWN){
                start=last=q;panning=m==WM_MBUTTONDOWN;dragging=!panning;
                lasso=dragging&&(GetKeyState(VK_MENU)&0x8000);trace={q};SetCapture(canvas);
            }else if(m==WM_MOUSEMOVE){
                if(panning){
                    auto v=app.s.view();v.center=v.center+v.toDocument(last)-v.toDocument(q);app.s.setView(v);app.updateScrollbars();buttons.place();
                }else if(dragging){if(lasso&&length(q-trace.back())>=px(1))trace.push_back(q);}
                else {auto id=hit(q);if(id==hover)continue;hover=id;}
                last=q;
            }else if(m==WM_LBUTTONUP&&dragging){
                last=q;trace.push_back(q);dragging=false;ReleaseCapture();
                choice=(lasso?trace.size()>=4:length(q-start)>px(5))?enclosed():hit(q);
                hover=kInvalidObjectId;
                EnableWindow(buttons.accept,choice!=kInvalidObjectId);buttons.place();
                app.status=choice==kInvalidObjectId?"未选中结构，请重新选择  ·  Esc 返回":"已选中完整结构  ·  Enter 确定  ·  右键或 Esc 返回";
                app.invalidate();
            }else if(m==WM_MBUTTONUP&&panning){panning=false;ReleaseCapture();}
            InvalidateRect(canvas,nullptr,FALSE);
        }
        return false;
    }
    void prepare(){
        auto& d=app.s.doc;
        std::map<ObjectRef,Box> ink;
        for(const auto& primitive:app.s.scene.primitives()){
            if(primitive.bounds.empty())continue;
            auto& b=ink.emplace(primitive.source,primitive.bounds).first->second;
            b.add(primitive.bounds.min);b.add(primitive.bounds.max);
        }
        for(auto& a:d.atoms().records())if(a.isAlive()&&!root.count(a.id)){
            auto refs=component(d,a.id);auto& box=boxes.emplace(a.id,Box(a.position,a.position)).first->second;
            // Fit to the visible ink of bonds and labels, including scripts.
            for(auto r:refs){
                auto it=ink.find(r);
                if(it!=ink.end()){box.add(it->second.min);box.add(it->second.max);}
                if(r.kind==ObjectKind::Atom){
                    root[r.id]=a.id;
                    if(it==ink.end())box.add(d.atoms().alive(r.id)->position);
                }
            }
        }
        if(root.empty())throw std::runtime_error("画布中没有可选结构。");

    }
};
struct Editor {
    App& app;
    Plan plan;
    int index=0,slot=0;
    HWND h=nullptr;HFONT font=nullptr;double scale=1;
    bool loading=false;
    std::string issue,hint;
    std::shared_ptr<TemplateThumbnail> diagram,detail;
    Plan::Preview preview;
    bool edgeSelected=false;
    std::string pickHint;
    enum {Back=101,Minus,Plus,Direction,Rx,Ry,Add,Release,Slots,Erase,Pick,Copy,Paste,Metal,Oxide,Label,Configure,Next,Child,Drop,All,Prev,Forward,Format};
    explicit Editor(App& a):app(a){}
    Ring& ring(){return plan.rings[index];}
    Step& step(){return ring().steps[ring().focus];}
    Item& item(){return step().at(slot);}
    int px(double x)const{return int(std::round(scale*x));}
    RectF rect(int x,int y,int w,int z)const{return RectF(px(x),px(y),px(w),px(z));}
    HWND control(int id){return GetDlgItem(h,id);}
    void title(int id,std::string v){SetWindowTextW(control(id),W(v).c_str());}
    std::string value(int id){wchar_t buf[256]={};GetDlgItemTextW(h,id,buf,256);return U(buf);}
    static LRESULT CALLBACK shortcuts(HWND child,UINT m,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR data){
        if(m==WM_KEYDOWN&&(GetKeyState(VK_CONTROL)&0x8000)&&(w=='C'||w=='V')){
            int id=GetDlgCtrlID(child);
            bool chemical=IsClipboardFormatAvailable(studioio::nativeFormat())||IsClipboardFormatAvailable(RegisterClipboardFormatW(L"ChemDraw XML"))||IsClipboardFormatAvailable(cdxbinary::format());
            if(id!=Rx&&id!=Ry&&((id!=Label&&id!=Metal&&id!=Oxide)||(w=='V'&&chemical))){
                SendMessageW((HWND)data,WM_COMMAND,w=='C'?Copy:Paste,0);return 0;
            }
        }
        return DefSubclassProc(child,m,w,l);
    }
    void init(){
        SetWindowTextW(h,L"机理 · 循环编辑器");
        MONITORINFO mi={};mi.cbSize=sizeof(mi);GetMonitorInfoW(MonitorFromWindow(app.h,MONITOR_DEFAULTTONEAREST),&mi);
        auto b=mi.rcWork;double fit=std::min({GetDpiForWindow(h)/96.,(b.right-b.left-24)/1350.,(b.bottom-b.top-24)/710.});
        int width=int(1350*fit),height=int(710*fit);
        SetWindowPos(h,nullptr,(b.left+b.right-width)/2,(b.top+b.bottom-height)/2,width,height,SWP_NOZORDER);
        RECT c;GetClientRect(h,&c);scale=std::min(c.right/1330.,c.bottom/650.);
        font=CreateFontW(-px(14),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Microsoft YaHei UI");
        auto create=[&](int id,const wchar_t* name,int x,int y,int w,int z){
            bool edit=id==Rx||id==Ry||id==Label||id==Metal||id==Oxide;
            DWORD style=edit?ES_AUTOHSCROLL:(id==Slots||id==Format)?CBS_DROPDOWNLIST|WS_VSCROLL:BS_OWNERDRAW;
            HWND u=CreateWindowExW(0,edit?L"EDIT":(id==Slots||id==Format)?L"COMBOBOX":L"BUTTON",name,
                WS_CHILD|WS_VISIBLE|WS_TABSTOP|style,px(x),px(y),px(w),px(z),h,(HMENU)(INT_PTR)id,GetModuleHandleW(nullptr),nullptr);
            SendMessageW(u,WM_SETFONT,(WPARAM)font,TRUE);
            SetWindowSubclass(u,shortcuts,1,(DWORD_PTR)h);
            if(edit)SendMessageW(u,EM_SETLIMITTEXT,id==Label?80:8,0);
        };
        create(Back,L"返回上级",471,18,105,34);
        create(Minus,L"−",34,79,33,32);create(Plus,L"+",125,79,33,32);
        create(Direction,L"",166,79,89,32);
        create(Rx,L"",349,85,60,22);create(Ry,L"",488,85,60,22);
        create(Prev,L"上一步",802,18,88,34);create(Forward,L"下一步",900,18,94,34);
        create(Slots,L"",630,85,275,240);create(Erase,L"移除",914,80,78,32);
        create(Add,L"＋ 加入反应物",630,125,176,35);create(Release,L"－ 脱离产物",816,125,176,35);
        create(Pick,L"从画布上选择",630,178,174,36);create(Copy,L"复制",814,178,84,36);create(Paste,L"粘贴",908,178,84,36);
        create(Metal,L"",638,271,85,25);create(Oxide,L"",750,271,54,25);
        create(Format,L"",818,268,174,262);
        for(auto name:{L"罗马 · 括号上标",L"罗马 · 上标",L"罗马 · 括号同行",L"罗马 · 同行",
                       L"数字 · 括号上标",L"数字 · 上标",L"数字 · 括号同行",L"数字 · 同行"})
            SendDlgItemMessageW(h,Format,CB_ADDSTRING,0,(LPARAM)name);

        create(Label,L"",638,342,340,25);
        create(Configure,L"高级设置",1028,523,266,36);
        create(All,L"应用到所有空白步骤",630,390,362,35);
        create(Next,L"生成下一步草稿  →",630,438,362,40);
        create(Child,L"插入子循环",630,524,245,36);create(Drop,L"移除子循环",885,524,107,36);
        create(IDCANCEL,L"取消",1052,596,100,39);create(IDOK,L"应用循环",1164,596,130,39);
        reload(pickHint);pickHint.clear();
    }
    void render(){
        issue.clear();diagram.reset();detail.reset();preview.targets.clear();
        try{
            auto sample=std::make_shared<Session>();item().put(sample->doc,Vec2(),true);
            sample->refresh();detail=std::make_shared<TemplateThumbnail>(sample);detail->maxBondPixels=px(108);
            auto demo=std::make_shared<Session>();std::vector<ObjectRef> made;
            plan.layout(demo->doc,index,Vec2(),made,&preview);demo->refresh();
            diagram=std::make_shared<TemplateThumbnail>(demo);diagram->maxBondPixels=px(42);
        }catch(const std::exception& e){issue=e.what();}
        InvalidateRect(h,nullptr,FALSE);
    }
    void syncSlots(){
        auto& st=step();
        SendDlgItemMessageW(h,Slots,CB_RESETCONTENT,0,0);
        for(int i=0;i<st.count();++i){
            auto& it=st.at(i);
            std::string role=i==0?"中间体":i<=int(st.add.size())?"反应物 "+std::to_string(i):"产物 "+std::to_string(i-st.add.size());
            auto name=role+"    ·    "+(it.type==Item::Text?it.label:it.type==Item::Metal?it.metal.element+it.metal.state():std::string("结构式"));
            SendDlgItemMessageW(h,Slots,CB_ADDSTRING,0,(LPARAM)W(name).c_str());
        }
        SendDlgItemMessageW(h,Slots,CB_SETCURSEL,slot,0);

    }
    void reload(std::string message=""){
        loading=true;KillTimer(h,1);hint=message;
        auto& r=ring();auto& a=item();auto& st=step();
        title(Direction,r.cw?"顺时针":"逆时针");
        title(Rx,std::to_string(int(std::round(r.rx))));title(Ry,std::to_string(int(std::round(r.ry))));
        title(Child,st.child<0?"＋ 插入子循环":"进入子循环  →");
        EnableWindow(control(Drop),st.child>=0);EnableWindow(control(Back),index!=0);
        EnableWindow(control(Erase),slot!=0);EnableWindow(control(Minus),r.steps.size()>3);
        EnableWindow(control(Plus),r.steps.size()<12);EnableWindow(control(Configure),a.type==Item::Metal);
        EnableWindow(control(Child),edgeSelected||st.child>=0);
        EnableWindow(control(All),!slot&&a.type!=Item::Structure);
        title(Metal,a.type==Item::Metal?a.metal.element:"");
        title(Oxide,a.type==Item::Metal?a.metal.state():"");
        SendDlgItemMessageW(h,Format,CB_SETCURSEL,a.metal.numerals*4+a.metal.format,0);
        EnableWindow(control(Format),a.type==Item::Metal);
        title(Label,a.type==Item::Metal?a.metal.ligands:a.type==Item::Text?a.label:"");
        EnableWindow(control(Oxide),a.type==Item::Metal);
        syncSlots();
        loading=false;render();
    }
    void paint(Graphics& g){
        auto skin=studio_ui::dialogPalette();auto dark=skin.strong,accent=skin.accent;
        Color white(255,255,255),muted=studio_ui::dialogMuted();
        g.Clear(skin.frame);g.SetSmoothingMode(SmoothingModeAntiAlias);
        auto label=[&](std::string t,int x,int y,int w,int z,int size,Color col,bool bold=false,bool center=false){
            txt(g,t,rect(x,y,w,z),float(px(size)),col,bold,center);
        };
        roundbox(g,rect(18,66,574,511),px(15),skin.panel);
        roundbox(g,rect(612,66,398,511),px(15),skin.panel);
        auto& r=ring();
        label(index?"子循环  /  上级第 "+std::to_string(plan.rings[r.parent].focus+1)+" 步":"主循环",28,13,425,42,21,dark,true);
        label(edgeSelected?"箭头 "+std::to_string(r.focus+1)+" → "+std::to_string((r.focus+1)%r.steps.size()+1):"第 "+std::to_string(r.focus+1)+" 步",621,13,160,42,20,dark,true);
        label(std::to_string(r.steps.size())+" 步",67,79,58,32,14,dark,true,true);
        label("横半径",280,79,58,32,13,muted);label("纵半径",421,79,62,32,13,muted);
        SolidBrush line(skin.border);g.FillRectangle(&line,rect(342,109,68,1));g.FillRectangle(&line,rect(485,109,68,1));
        roundbox(g,rect(1016,66,290,511),px(15),skin.panel);
        label("结构大图",1028,13,250,42,20,dark,true);
        label("金属 · 可留空",630,231,101,30,13,muted);
        label("氧化态",742,231,63,30,13,muted);label("数字格式   II / 2",818,231,174,30,13,muted);
        label("配体 / 标签   ·   多个配体用逗号分隔",630,304,360,30,13,muted);
        for(auto field:{rect(630,298,99,1),rect(742,298,63,1),rect(630,370,362,1)})g.FillRectangle(&line,field);
        label(item().type==Item::Structure?"输入金属或标签将替换所选结构":item().type==Item::Metal?"金属与配体":"只显示标签",1028,78,266,32,13,muted,false,true);
        if(diagram){
            roundbox(g,rect(28,129,554,404),px(9),white);
            auto area=rect(34,143,542,378);diagram->paint(g,area);
            for(auto target:preview.targets){
                auto& doc=diagram->source->doc;
                auto p=diagram->view.transform.toDevice(center(doc,target.node));
                float x=float(area.X+p.x),y=float(area.Y+p.y);
                bool active=target.ring==index&&target.step==r.focus;
                if(active&&edgeSelected){
                    Pen pen(Color(170,41,100,224),float(px(4)));
                    auto pts=arc(target.edge);
                    for(size_t k=1;k<pts.size();++k)g.DrawLine(&pen,float(area.X+pts[k-1].x),float(area.Y+pts[k-1].y),float(area.X+pts[k].x),float(area.Y+pts[k].y));
                }
                if(target.ring!=index)continue;
                if(active&&!edgeSelected){Pen pen(accent,float(px(2)));g.DrawEllipse(&pen,RectF(x-px(26),y-px(26),px(52),px(52)));}
                auto badge=RectF(x-px(33),y-px(33),px(23),px(23));
                roundbox(g,badge,px(10),active?accent:skin.selected);
                txt(g,std::to_string(target.step+1),badge,float(px(12)),active?white:dark,true,true);
            }
        }
        if(detail){roundbox(g,rect(1026,121,270,382),px(9),white);detail->paint(g,rect(1026,121,270,382));}
        label("点击节点编辑结构，点击箭头插入子循环",33,534,544,32,13,muted,false,true);
        label("草稿沿用当前结构，仅按文字增减同名配体。",630,483,362,28,12,muted);
        label(issue.empty()?(hint.empty()?"选中箭头后，点击「插入子循环」并选择方向。":hint):issue,28,590,980,51,14,issue.empty()?dark:Color(182,61,46));
    }
    void draw(DRAWITEMSTRUCT* di){
        Graphics g(di->hDC);g.SetSmoothingMode(SmoothingModeAntiAlias);g.Clear(di->CtlID==Back||di->CtlID==Prev||di->CtlID==Forward||di->CtlID<=2?studio_ui::dialogPalette().frame:studio_ui::dialogPalette().panel);
        auto k=studio_ui::dialogPalette();int id=di->CtlID;
        bool active=id==IDOK||id==Next||(edgeSelected&&id==Child);
        bool disabled=di->itemState&ODS_DISABLED;
        RectF b(0,0,float(di->rcItem.right),float(di->rcItem.bottom));
        roundbox(g,b,px(8),disabled?k.soft:di->itemState&ODS_SELECTED?k.strong:active?k.accent:di->itemState&ODS_FOCUS?k.hover:k.selected);
        wchar_t v[128]={};GetWindowTextW(di->hwndItem,v,128);
        txt(g,U(v),b,float(px(14)),disabled?Color(150,161,178):active||(di->itemState&ODS_SELECTED)?Color(255,255,255):k.strong,true,true);
    }

    void select(int n){
        ring().focus=n;slot=0;edgeSelected=false;reload();
    }
    bool confirm(const wchar_t* prompt){return MessageBoxW(h,prompt,L"循环编辑器",MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2)==IDYES;}
    void editText(){SetFocus(control(Label));SendMessageW(control(Label),EM_SETSEL,0,-1);}
    void command(int id,int code){
        if(loading)return;
        if(id==IDCANCEL){EndDialog(h,IDCANCEL);return;}
        auto& r=ring();auto& st=step();auto& a=item();int n=int(r.steps.size()),i=r.focus;
        if(id==Label||id==Metal||id==Oxide||id==Rx||id==Ry){
            if(code==EN_CHANGE){
                if(id==Label||id==Metal||id==Oxide){
                    auto trim=[](std::string v){
                        auto b=v.find_first_not_of(" \t");return b==std::string::npos?std::string():v.substr(b,v.find_last_not_of(" \t")-b+1);
                    };
                    auto metal=trim(value(Metal)),lig=trim(value(Label));
                    for(size_t j=0;(j=lig.find("，",j))!=std::string::npos;)lig.replace(j,3,",");
                    auto cfg=a.metal;cfg.element=metal;cfg.ligands=lig;cfg.oxidation=trim(value(Oxide));
                    if(metal.empty()){
                        a=Item::text(lig.empty()?(slot?"R":"I"+std::to_string(i+1)):lig);
                        a.metal=cfg;
                    }else{
                        a=Item();a.metal=cfg;a.draft=false;
                    }
                    EnableWindow(control(Format),!metal.empty());EnableWindow(control(Oxide),!metal.empty());EnableWindow(control(Configure),!metal.empty());
                    EnableWindow(control(All),!slot);
                }else{
                    double x;if(!DrawingSettings::parse(W(value(id)).c_str(),1,2000,&x))return;
                    (id==Rx?r.rx:r.ry)=x;
                }
                SetTimer(h,1,220,nullptr);
            }
            return;
        }
        if(id==Format){
            if(code==CBN_SELCHANGE&&a.type==Item::Metal){
                int row=int(SendDlgItemMessageW(h,Format,CB_GETCURSEL,0,0));
                if(row<0||row>7)return;
                a.metal.numerals=row/4;a.metal.format=row%4;
                a.fragment.reset();a.original=kInvalidObjectId;a.draft=false;
                reload();
            }
            return;
        }
        if(id==Slots&&code!=CBN_SELCHANGE)return;
        if(id!=Slots&&code!=BN_CLICKED)return;
        if(id==IDOK){
            double v;
            for(int field:{Rx,Ry})if(!DrawingSettings::parse(W(value(field)).c_str(),1,2000,&v))throw std::runtime_error("半径需为 1–2000 pt。");
            render();if(issue.empty())EndDialog(h,IDOK);return;
        }
        if(id==Slots){int row=int(SendDlgItemMessageW(h,Slots,CB_GETCURSEL,0,0));if(row>=0)slot=row;}
        else if(id==Prev||id==Forward){select((i+n+(id==Prev?-1:1))%n);return;}
        else if(id==Direction)r.cw=!r.cw;
        else if(id==Plus&&n<12){r.steps.emplace_back();select(n);return;}
        else if(id==Minus&&n>3){
            if((!st.core.draft||st.count()>1||st.child>=0)&&!confirm(L"移除当前步骤及其支线和子循环？"))return;
            r.steps.erase(r.steps.begin()+i);select(std::min(i,n-2));return;
        }else if(id==Add||id==Release){
            if(id==Add){st.add.push_back(Item::text("R"));slot=int(st.add.size());}
            else{st.release.push_back(Item::text("P"));slot=st.count()-1;}
            reload("可直接输入名称，也可以从画布或剪贴板替换。");editText();return;
        }else if(id==Erase&&slot){
            if(slot<=int(st.add.size()))st.add.erase(st.add.begin()+slot-1);
            else st.release.erase(st.release.begin()+slot-1-st.add.size());
            slot=0;
        }else if(id==Configure){
            CycleFields f;f.title=L"金属与配体 · 留空配体可仅显示金属";
            if(a.type==Item::Metal)f.metal=a.metal;
            if(!f.show(h))return;
            a=Item();a.metal=f.metal;a.draft=false;
        }else if(id==All){
            for(int j=0;j<n;++j)if(j!=i&&r.steps[j].core.draft){
                auto& b=r.steps[j].core;b=a;b.original=kInvalidObjectId;
                if(b.type==Item::Text&&b.label=="I"+std::to_string(i+1))b.label="I"+std::to_string(j+1);
                b.draft=true;
            }
        }else if(id==Pick){
            EndDialog(h,Pick);return;
        }else if(id==Copy){
            Session tmp;a.put(tmp.doc,Vec2(),true);tmp.refresh();tmp.selected=tmp.all();
            check(studioio::copy(tmp,h,false));reload("已复制当前项目，可粘贴到其他步骤或画布。");return;
        }else if(id==Paste){
            Session tmp;auto e=studioio::paste(tmp,h);
            ObjectId root=kInvalidObjectId;
            if(e.ok())for(auto& rec:tmp.doc.atoms().records())if(rec.isAlive()){root=rec.id;break;}
            if(root==kInvalidObjectId)throw std::runtime_error("请复制一个可编辑的结构式。普通文字可粘贴到标签输入框。");
            auto part=component(tmp.doc,root);
            for(auto& rec:tmp.doc.atoms().records())if(rec.isAlive()&&std::find(part.begin(),part.end(),atom(rec.id))==part.end())
                throw std::runtime_error("每项只接受一个独立结构，请分次添加。");
            a=Item::capture(tmp.doc,root,true);a.original=kInvalidObjectId;
        }else if(id==Next){
            Item draft=st.next();
            if(i+1==n||!r.steps[i+1].core.draft){
                if(n>=12)throw std::runtime_error("一个循环最多 12 步，请先移除一步，或插入子循环。");
                r.steps.insert(r.steps.begin()+i+1,Step());
            }
            r.steps[i+1].core=draft;select(i+1);return;
        }else if(id==Back&&r.parent>=0){index=r.parent;slot=0;edgeSelected=true;}
        else if(id==Child){
            if(st.child<0){
                if(!edgeSelected)return;
                auto menu=CreatePopupMenu();
                AppendMenuW(menu,MF_STRING,1,L"顺时针");AppendMenuW(menu,MF_STRING,2,L"逆时针");
                RECT b;GetWindowRect(control(Child),&b);
                int direction=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_LEFTALIGN,b.left,b.bottom,0,h,nullptr);
                DestroyMenu(menu);if(!direction)return;
                int child=int(plan.rings.size());st.child=child;
                Ring sub;sub.parent=index;sub.steps.resize(3);sub.rx=r.rx;sub.ry=r.ry;sub.cw=direction==1;
                plan.rings.push_back(sub);index=child;
            }else index=st.child;
            slot=0;edgeSelected=false;
        }else if(id==Drop&&st.child>=0){if(!confirm(L"移除此节点下的整个子循环？"))return;st.child=-1;}
        reload();
    }
    std::vector<Vec2> arc(ObjectId id){
        arrows::ArrowParams a;bool valid=false;arrows::readArrow(diagram->source->doc,id,&a,&valid);
        if(!valid)return {};
        auto pts=arrows::routedPoints(a);for(auto& p:pts)p=diagram->view.transform.toDevice(p);return pts;
    }
    void click(int x,int y){
        if(!diagram)return;
        auto area=rect(34,143,542,378);Vec2 q(x-area.X,y-area.Y);
        double best=1e10;int hit=-1,which=index;bool edge=false;
        for(auto target:preview.targets){
            auto pts=arc(target.edge);
            for(size_t k=1;k<pts.size();++k){
                auto gap=segmentGap(q,pts[k-1],pts[k]);
                if(gap<px(12)&&gap<best){best=gap;hit=target.step;which=target.ring;edge=true;}
            }
            auto& d=diagram->source->doc;
            auto p=diagram->view.transform.toDevice(center(d,target.node));
            double distance=length(q-p);
            if(target.ring==index&&length(q-p+Vec2(px(22),px(22)))<=px(12)){hit=target.step;which=index;edge=false;break;}
            if(distance<best&&distance<std::max(double(px(24)),extent(d,target.node)*diagram->view.transform.scale)){
                hit=target.step;which=target.ring;best=distance;edge=false;
            }
        }
        if(hit>=0){
            for(int child=which;plan.rings[child].parent>=0;){
                int parent=plan.rings[child].parent;auto& r=plan.rings[parent];
                for(size_t j=0;j<r.steps.size();++j)if(r.steps[j].child==child)r.focus=int(j);
                child=parent;
            }
            index=which;ring().focus=hit;edgeSelected=edge;slot=0;reload();
        }
    }
    static INT_PTR CALLBACK proc(HWND h,UINT m,WPARAM w,LPARAM l){
        auto p=(Editor*)GetWindowLongPtrW(h,DWLP_USER);
        try{
            if(m==WM_INITDIALOG){p=(Editor*)l;p->h=h;SetWindowLongPtrW(h,DWLP_USER,l);p->init();return TRUE;}
            if(!p)return FALSE;
            switch(m){
            case WM_COMMAND:p->command(LOWORD(w),HIWORD(w));return TRUE;
            case WM_LBUTTONDOWN:p->click(GET_X_LPARAM(l),GET_Y_LPARAM(l));return TRUE;
            case WM_CLOSE:EndDialog(h,IDCANCEL);return TRUE;
            case WM_TIMER:if(w==1){KillTimer(h,1);p->syncSlots();p->render();return TRUE;}break;
            case WM_ERASEBKGND:return TRUE;
            case WM_DRAWITEM:p->draw((DRAWITEMSTRUCT*)l);return TRUE;
            case WM_PAINT:{
                PAINTSTRUCT ps;auto dc=BeginPaint(h,&ps);RECT b;GetClientRect(h,&b);
                auto mem=CreateCompatibleDC(dc);auto bmp=CreateCompatibleBitmap(dc,b.right,b.bottom);auto old=SelectObject(mem,bmp);
                {Graphics g(mem);p->paint(g);}
                BitBlt(dc,0,0,b.right,b.bottom,mem,0,0,SRCCOPY);
                SelectObject(mem,old);DeleteObject(bmp);DeleteDC(mem);EndPaint(h,&ps);return TRUE;
            }
            case WM_DESTROY:DeleteObject(p->font);break;
            }
        }catch(const std::exception& e){if(p){p->issue=e.what();InvalidateRect(h,nullptr,FALSE);}return TRUE;}
        return FALSE;
    }
    bool show(){
        struct Template{DLGTEMPLATE t;WORD menu,cls,title;}t={};
        t.t.style=WS_POPUP|WS_CAPTION|WS_SYSMENU|DS_MODALFRAME|DS_CENTER|WS_CLIPCHILDREN;
        t.t.cx=500;t.t.cy=325;
        for(;;){
            auto result=DialogBoxIndirectParamW(GetModuleHandleW(nullptr),&t.t,app.h,proc,(LPARAM)this);
            if(result!=Pick)return result==IDOK;
            pickHint="已返回，原内容保留。";
            try{
                Picker picker(app);
                if(picker.run()){
                    item()=Item::capture(app.s.doc,picker.choice);
                    pickHint="已复制所选结构，画布原件保留。";
                }
            }catch(const std::exception& e){pickHint=e.what();}
            if(!IsWindow(app.canvas))return false;
        }
    }
};
inline void pickerCheck(App& app){
    auto& s=app.s;ObjectId a,b;
    check(s.doc.addAtom(Vec2(200,180),6,&a));check(s.doc.addAtom(Vec2(222,180),8,&b));
    check(s.doc.addBond(a,b,nullptr));s.refresh();
    Editor ed(app);
    struct Template{DLGTEMPLATE t;WORD menu,cls,title;}t={};
    t.t.style=WS_POPUP|WS_CAPTION|WS_SYSMENU|DS_MODALFRAME|DS_CENTER|WS_CLIPCHILDREN;
    t.t.cx=500;t.t.cy=325;
    HWND window=CreateDialogIndirectParamW(GetModuleHandleW(nullptr),&t.t,nullptr,Editor::proc,(LPARAM)&ed);
    if(!window)throw std::runtime_error("dialog creation");
    struct Guard{HWND h;~Guard(){DestroyWindow(h);}} guard={window};
    auto click=[&](int id){SendDlgItemMessageW(window,id,BM_CLICK,0,0);};
    SendDlgItemMessageW(window,Editor::Format,CB_SETCURSEL,6,0);
    SendMessageW(window,WM_COMMAND,MAKEWPARAM(Editor::Format,CBN_SELCHANGE),0);
    if(ed.value(Editor::Oxide)!="2"||ed.item().metal.format!=2)throw std::runtime_error("oxidation format");
    click(Editor::Add);
    {
        HWND surface=CreateWindowW(L"STATIC",L"",WS_CHILD,0,0,640,480,window,nullptr,GetModuleHandleW(nullptr),nullptr);
        Picker::PickButtons buttons(surface);buttons.open();
        if(IsWindowEnabled(buttons.accept))throw std::runtime_error("premature confirm");
        Vec2 low(240,80),high(340,180);
        buttons.anchor=[&](Vec2& x,Vec2& y){x=low;y=high;return true;};
        auto checkAnchor=[&](bool above){
            buttons.place();
            RECT l,r;GetWindowRect(buttons.accept,&l);GetWindowRect(buttons.cancel,&r);
            MapWindowPoints(nullptr,surface,(POINT*)&l,2);MapWindowPoints(nullptr,surface,(POINT*)&r,2);
            if((above?l.bottom>=low.y:l.top<=high.y)||l.top!=r.top||l.left+r.right!=580)
                throw std::runtime_error("picker button anchor");
            auto region=CreateRectRgn(0,0,0,0);
            bool valid=GetWindowRgn(buttons.accept,region)!=ERROR&&!PtInRegion(region,0,0);
            DeleteObject(region);if(!valid)throw std::runtime_error("picker button corners");
        };
        checkAnchor(false);low.y=360;high.y=475;checkAnchor(true);
        EnableWindow(buttons.accept,TRUE);SendMessageW(buttons.accept,BM_CLICK,0,0);
        if(buttons.result!=IDOK)throw std::runtime_error("confirm button");
        SendMessageW(buttons.cancel,BM_CLICK,0,0);
        if(buttons.result!=IDCANCEL)throw std::runtime_error("cancel button");
    }
    Picker picker(app);picker.prepare();
    auto box=picker.boxes.at(a);
    if(box.min.x<150||box.min.y<130||box.max.x>270||box.max.y>230)throw std::runtime_error("picker bounds include origin");
    auto q=picker.device(Vec2(211,180));auto id=picker.hit(q);
    if(id!=a)throw std::runtime_error("picker bond hit");
    auto p=picker.device(Vec2(200,180));picker.lasso=true;
    picker.trace={p+Vec2(-6,-6),p+Vec2(6,-6),p+Vec2(6,6),p+Vec2(-6,6)};
    if(picker.enclosed()!=a||picker.inside(p+Vec2(9,9)))throw std::runtime_error("lasso hit");
    ed.item()=Item::capture(app.s.doc,id);ed.reload();
    if(ed.slot!=1||!ed.item().fragment||ed.item().fragment->all().size()!=3||!ed.diagram)
        throw std::runtime_error("picker confirmation: "+ed.issue);
}
inline void modelCheck(){
    Session test;auto& d=test.doc;
    ObjectId a,b;check(d.addAtom(Vec2(0,0),6,&a));check(d.addAtom(Vec2(22,0),8,&b));check(d.addBond(a,b,nullptr));
    Plan plan;plan.rings.emplace_back();plan.rings[1].parent=0;plan.rings[1].steps.resize(3);
    auto& steps=plan.rings[0].steps;
    steps[0].add.push_back(Item::text("L"));steps[0].release.push_back(Item::text("X"));
    steps[1].core=steps[0].next();
    if(steps[1].core.metal.ligands!="Ln,R1,L")throw std::runtime_error("ligand draft");
    steps[1].child=1;steps[2].core=Item::capture(d,a);steps[3].core=Item::text("I4");
    plan.rings[1].steps[0].core.metal.ligands.clear();
    std::vector<ObjectRef> made;
    auto start=plan.layout(d,0,Vec2(400,400),made);
    for(int pass=0;pass<2;++pass){
        Graph graph(d);Plan restored;auto edges=graph.loop(start);
        if(edges.size()!=4||graph.branches.size()!=3||graph.cycle.size()!=7)throw std::runtime_error("ring connectivity");
        restored.load(d,graph,edges,0);
        auto& r=restored.rings[0];
        if(restored.rings.size()!=2||r.steps[1].child!=1||r.steps[0].add.size()!=1||r.steps[0].release.size()!=1||
            component(d,r.steps[2].core.original).size()!=3||r.steps[3].core.label!="I4")throw std::runtime_error("reload");
        if(restored.rings[1].cw!=(pass==0))throw std::runtime_error("child direction");
        auto middle=[&](ObjectId edge){
            auto value=d.extensions(arrow(edge)).findValue(CatalyticMetal::attr("Path"));
            if(!value)throw std::runtime_error("missing arc");
            bool valid=false;auto path=arrows::decodeArrowParams(*value,&valid);
            auto pts=arrows::routedPoints(path);
            if(!valid||pts.empty())throw std::runtime_error("invalid arc");
            return pts[pts.size()/2];
        };
        auto join=middle(edges[1].id);double gap=1e10;
        for(auto child:graph.loop(restored.rings[1].steps[0].core.original))
            gap=std::min(gap,length(middle(child.id)-join));
        if(gap>.1)throw std::runtime_error("child contact");
        if(restored.focusNode(restored.rings[1].steps[1].core.original)!=1)throw std::runtime_error("child focus");
        if(pass==0){
            restored.rings[1].cw=false;r.steps[3].core=Item::text("I4");restored.clean(d);made.clear();start=restored.layout(d,0,restored.origin,made);
        }
    }
    if(length(d.atoms().alive(a)->position)>0.001)throw std::runtime_error("source moved");
}
} // namespace cycle_editor
