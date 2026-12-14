#pragma once
namespace branch_flow {
constexpr char key[]="studio.flow.branch";
inline std::string tag(const Document& d,ObjectId id){
    auto v=d.extensions(ObjectRef(ObjectKind::Arrow,id)).findValue(key);
    return v?*v:"";
}
struct Part {
    ObjectId id=kInvalidObjectId;
    arrows::ArrowParams p;
};
struct Model {
    ObjectId owner=kInvalidObjectId;
    Part stem,bar;
    std::vector<Part> tips;
    Vec2 step;
    std::string token;
    bool read(const Document& d,ObjectId target){
        auto name=tag(d,target);
        if(name.size()<2)return false;
        token=name.substr(1);
        std::vector<ObjectId> ids;
        for(auto& g:d.groups().records())if(g.isAlive()&&std::find(g.members.begin(),g.members.end(),ObjectRef(ObjectKind::Arrow,target))!=g.members.end()){
            owner=g.id;
            for(auto ref:g.members){
                if(ref.kind!=ObjectKind::Arrow)return false;
                ids.push_back(ref.id);
            }
            break;
        }
        // The first version stored a shared tag on ungrouped components.
        if(owner==kInvalidObjectId)for(auto& r:d.arrows().records())if(r.isAlive()){
            auto t=tag(d,r.id);if(t.size()>1&&t.substr(1)==token)ids.push_back(r.id);
        }
        for(auto id:ids){
            auto t=tag(d,id);
            if(t.size()<2||t.substr(1)!=token)return false;
            Part part;part.id=id;bool ok=false;
            if(!arrows::readArrow(d,id,&part.p,&ok).ok()||!ok)return false;
            if(t[0]=='A')tips.push_back(part);
            else if(t[0]=='S'&&stem.id==kInvalidObjectId)stem=part;
            else if(t[0]=='B'&&bar.id==kInvalidObjectId)bar=part;
            else return false;
        }
        if(tips.empty()||stem.id==kInvalidObjectId)return false;
        auto down=stem.p.end-stem.p.begin;
        if(length(down)<1e-6)return false;
        if(tips.size()>1){
            if(bar.id==kInvalidObjectId)return false;
            step=(bar.p.end-bar.p.begin)*(1./(tips.size()-1));
            if(length(step)<1e-6)return false;
            std::sort(tips.begin(),tips.end(),[&](const Part& a,const Part& b){return dot(a.p.begin,step)<dot(b.p.begin,step);});
        }else step=Vec2(down.y,-down.x)*2.5;
        return true;
    }
    void layout(Vec2 first){
        for(size_t i=0;i<tips.size();++i){
            auto& p=tips[i].p;
            auto span=p.end-p.begin;
            p.begin=first+step*double(i);p.end=p.begin+span;
        }
        bar.p.begin=first;bar.p.end=tips.back().p.begin;
        auto center=(first+bar.p.end)*.5;
        stem.p.begin=stem.p.begin+(center-stem.p.end);stem.p.end=center;
    }
    void resize(size_t count,ObjectId remove=kInvalidObjectId){
        Vec2 first=tips.front().p.begin;
        if(remove!=kInvalidObjectId&&tips.size()>1){
            auto it=std::find_if(tips.begin(),tips.end(),[&](const Part& part){return part.id==remove;});
            if(it!=tips.end())tips.erase(it);
        }
        while(tips.size()<count){Part extra=tips.back();extra.id=kInvalidObjectId;tips.push_back(extra);}
        tips.resize(count);layout(first);
    }
    std::vector<ObjectRef> refs()const{
        std::vector<ObjectRef> v;
        for(auto part:{&stem,&bar})if(part->id!=kInvalidObjectId)v.emplace_back(ObjectKind::Arrow,part->id);
        for(auto& part:tips)if(part.id!=kInvalidObjectId)v.emplace_back(ObjectKind::Arrow,part.id);
        return v;
    }
};
struct Drag {
    Model original,preview;
    int handle=0;
    Vec2 start;
    bool active=false;
};
struct Picker {
    App* app;
    ObjectId target;
    int previous;
    Picker(App* value,ObjectId id,int n):app(value),target(id),previous(n){if(n)count=std::min(12,n);}
    int count=3;
    static constexpr int cells=12;
    static LRESULT CALLBACK proc(HWND w,UINT m,WPARAM wp,LPARAM lp){
        if(m==WM_NCCREATE)SetWindowLongPtrW(w,GWLP_USERDATA,LONG_PTR(((CREATESTRUCTW*)lp)->lpCreateParams));
        auto self=(Picker*)GetWindowLongPtrW(w,GWLP_USERDATA);
        if(!self)return DefWindowProcW(w,m,wp,lp);
        auto a=self->app;
        float k=a->scale;
        auto choose=[&](int n){
            ObjectId target=self->target;
            int previous=self->previous;
            DestroyWindow(w);
            if(n>0)a->branchFlow(n-previous,target);
        };
        switch(m){
        case WM_NCDESTROY:SetWindowLongPtrW(w,GWLP_USERDATA,0);delete self;break;
        case WM_KILLFOCUS:case WM_CANCELMODE:PostMessageW(w,WM_CLOSE,0,0);return 0;
        case WM_KEYDOWN:
            if(wp==VK_ESCAPE||wp==VK_RETURN){choose(wp==VK_RETURN?self->count:0);return 0;}
            self->count=std::max(1,std::min(int(cells),self->count+int(wp==VK_RIGHT)-int(wp==VK_LEFT)));
            InvalidateRect(w,nullptr,FALSE);return 0;
        case WM_MOUSEMOVE:case WM_LBUTTONUP:{
            float x=short(LOWORD(lp))/k-12,y=short(HIWORD(lp))/k;
            if(x>=0&&x<cells*26&&y>=36&&y<64){
                int n=1+int(x/26);
                if(m==WM_LBUTTONUP){choose(n);return 0;}
                if(n!=self->count){self->count=n;InvalidateRect(w,nullptr,FALSE);}
            }
            return 0;
        }
        case WM_ERASEBKGND:return 1;
        case WM_PAINT:{
            PAINTSTRUCT ps;HDC dc=BeginPaint(w,&ps);
            {
                Graphics g(dc);g.ScaleTransform(k,k);g.SetSmoothingMode(SmoothingModeAntiAlias);
                auto pal=studio_ui::skinColors();
                bool night=pal.style==studio_ui::SkinStyle::Night;
                Color fg=night?Color(230,239,251):Color(30,44,65);
                Color hi=night?Color(102,186,255):pal.accent;
                g.Clear(night?Color(44,54,68):pal.panel);
                int n=self->count;
                txt(g,"多头流程图   ·   "+std::to_string(n)+" 个箭头",RectF(14,3,312,30),13,fg,true,false);
                for(int i=0;i<cells;i++){
                    RectF rect(14.f+26*i,38,22,22);
                    Pen border(i<n?hi:pal.border,1.2f);
                    if(i<n)roundbox(g,rect,4,night?Color(49,87,123):pal.selected);
                    g.DrawRectangle(&border,rect);
                }
                Pen pen(hi,1.6f);
                float step=std::min(46.f,282.f/std::max(1,n-1)),left=168-(n-1)*step/2;
                g.DrawLine(&pen,168,74,168,87);
                if(n>1)g.DrawLine(&pen,left,87.f,336.f-left,87.f);
                for(int i=0;i<n;i++){
                    float x=left+step*i;
                    g.DrawLine(&pen,x,87.f,x,109.f);
                    g.DrawLine(&pen,x-4,104.f,x,109.f);g.DrawLine(&pen,x+4,104.f,x,109.f);
                }
                txt(g,self->previous?"点击格子更改数量，缩减时从末尾移除":"点击格子插入，右键箭头可追加分支",RectF(12,116,312,24),11,fg,false,true);
            }
            EndPaint(w,&ps);return 0;
        }}
        return DefWindowProcW(w,m,wp,lp);
    }
};
}
void App::showFlowPicker(ObjectId target){
    branch_flow::Model model;
    if(target!=kInvalidObjectId&&!model.read(s.doc,target))return;
    WNDCLASSW wc={};wc.hInstance=GetModuleHandleW(nullptr);wc.lpfnWndProc=branch_flow::Picker::proc;
    wc.lpszClassName=L"MoleculeStudioBranchPicker";wc.style=CS_DROPSHADOW;wc.hCursor=LoadCursor(nullptr,IDC_ARROW);
    RegisterClassW(&wc);
    POINT p;GetCursorPos(&p);MONITORINFO mi={sizeof(mi)};GetMonitorInfoW(MonitorFromPoint(p,MONITOR_DEFAULTTONEAREST),&mi);
    int width=int(336*scale),height=int(146*scale);
    int x=std::max(mi.rcWork.left,std::min(p.x-16,mi.rcWork.right-width));
    int y=p.y+height+6<mi.rcWork.bottom?p.y+6:p.y-height;
    auto w=CreateWindowExW(WS_EX_TOOLWINDOW,wc.lpszClassName,L"多头流程图",WS_POPUP,x,y,width,height,h,nullptr,wc.hInstance,new branch_flow::Picker(this,target,int(model.tips.size())));
    if(w){ShowWindow(w,SW_SHOW);SetFocus(w);}
}
void App::commitFlow(branch_flow::Model model,const std::vector<ObjectRef>& old){
    if(!old.empty()&&lockedTargets(old,true))return;
    if(model.owner!=kInvalidObjectId&&lockedTargets({ObjectRef(ObjectKind::Group,model.owner)},true))return;
    auto result=s.submit(Command("编辑多头流程图",kInvalidateGeometry|kInvalidateAppearance,[&](CommandContext& c){
        auto& d=c.document;
        auto put=[&](branch_flow::Part& part,char role){
            auto& p=part.p;
            bool fresh=part.id==kInvalidObjectId;
            auto e=fresh?arrows::addArrow(d,p,d.defaultLineWidth(),&part.id):arrows::writeArrow(d,part.id,p,d.defaultLineWidth());
            if(e.ok()){
                if(model.token.empty())model.token=std::to_string(GetTickCount64())+"."+std::to_string(part.id);
                ObjectRef ref(ObjectKind::Arrow,part.id);
                auto& bag=d.extensions(ref);
                bag.erase("studio.cdxml.graphic");
                bag.set(branch_flow::key,role+model.token);
                d.noteTouchedExtensions(ref,false);
            }
            return e;
        };
        auto e=put(model.stem,'S');
        if(model.tips.size()==1)model.bar.id=kInvalidObjectId;
        else if(e.ok()){
            if(model.bar.id==kInvalidObjectId){
                auto a=model.bar.p.begin,b=model.bar.p.end;
                model.bar.p=model.stem.p;model.bar.p.begin=a;model.bar.p.end=b;
            }
            e=put(model.bar,'B');
        }
        for(auto& tip:model.tips)if(e.ok())e=put(tip,'A');
        auto members=model.refs();
        if(e.ok()){
            if(model.owner==kInvalidObjectId){
                GroupRecord g;g.label="Joined arrows";g.members=members;
                e=d.addGroup(g,&model.owner);
            }else{
                d.groups().mutableGet(model.owner)->members=members;d.noteTouchedGroup(model.owner);
            }
        }
        for(auto ref:old)if(e.ok()&&std::find(members.begin(),members.end(),ref)==members.end())e=d.removeObject(ref);
        return e.ok()?CommandResult::success():CommandResult::fail(e.code,e.message);
    }),"编辑多头流程图");
    if(!result.ok()){error(result);return;}
    s.activateCommand("chooseSelectionTool_Marquee");
    s.selected={ObjectRef(ObjectKind::Group,model.owner)};
    status="双击调整数量，拖动箭头调整长度，Shift 拖动单支，拖动横线端点调整间距";
    invalidate();
}
void App::branchFlow(int count,ObjectId target){
    branch_flow::Model model;
    if(target!=kInvalidObjectId){
        if(!model.read(s.doc,target))return;
        auto old=model.refs();
        int next=int(model.tips.size())+count;
        if(next<1||next>256){status="流程图可保留 1 至 256 个箭头";invalidate();return;}
        if(count==0&&model.owner!=kInvalidObjectId)return;
        model.resize(next,count==-1?target:kInvalidObjectId);
        commitFlow(model,old);return;
    }
    if(count<1||count>12)return;
    double unit=std::max(8.,s.doc.defaultBondLength()),w=s.doc.defaultLineWidth();
    Vec2 origin=s.view().center-Vec2(0,.25*unit);
    model.step=Vec2(4*unit,0);
    auto& p=model.stem.p;
    p=arrows::resolvePreset(8,origin-Vec2(0,1.6*unit),origin,w);
    p.head.atBegin=p.head.atEnd=false;p.head.sides=arrows::HeadSides::None;p.head.shape=arrows::ArrowHeadShape::None;
    branch_flow::Part tip;
    auto first=origin-model.step*((count-1)*.5);
    tip.p=arrows::withHeadTier(arrows::resolvePreset(8,first,first+Vec2(0,2.3*unit),w),s.arrowHeadTier);
    model.tips.assign(count,tip);
    model.layout(first);
    commitFlow(model,{});
}
bool App::selectedFlow(branch_flow::Model& model){
    if(s.selected.size()!=1||s.selected.front().kind!=ObjectKind::Group)return false;
    auto g=s.doc.groups().alive(s.selected.front().id);
    return g&&!g->members.empty()&&g->members.front().kind==ObjectKind::Arrow&&model.read(s.doc,g->members.front().id);
}
bool App::beginFlowDrag(Vec2 pixel){
    if(textEditor.active||down||s.entries[s.activeIndex].command.find("SelectionTool")==std::string::npos)return false;
    branch_flow::Model model;if(!selectedFlow(model))return false;
    auto hit=[&](Vec2 p){return length(s.view().toDevice(p)-pixel)<8*scale;};
    int handle=0;
    if(hit(model.stem.p.begin))handle=-1;
    if(model.tips.size()>1){
        if(hit(model.bar.p.begin))handle=-2;
        if(hit(model.bar.p.end))handle=-3;
    }
    for(size_t i=0;i<model.tips.size();++i)if(hit(model.tips[i].p.end))handle=int(i)+1;
    if(!handle||lockedTargets(s.selected,true))return false;
    SetFocus(canvas);SetCapture(canvas);
    flowDrag=std::make_shared<branch_flow::Drag>();
    flowDrag->original=flowDrag->preview=model;flowDrag->handle=handle;flowDrag->start=pixel;
    return true;
}
void App::updateFlowDrag(Vec2 pixel,bool individual,bool finish){
    auto drag=flowDrag;if(!drag)return;
    if(length(pixel-drag->start)>2)drag->active=true;
    auto& m=drag->preview;m=drag->original;
    Vec2 delta=s.view().toDocument(pixel)-s.view().toDocument(drag->start);
    auto stretch=[&](Vec2 v,Vec2 diff){
        double size=length(v);
        return size<1e-6?v:v*(std::max(3.,size+dot(v,diff)/size)/size);
    };
    int grip=drag->handle;
    if(grip==-1)m.stem.p.begin=m.stem.p.end+stretch(m.stem.p.begin-m.stem.p.end,delta);
    else if(grip<0){
        size_t n=m.tips.size()-1;
        m.step=stretch(m.step,delta*((grip==-2?-1.:1.)/n));
        m.layout(grip==-2?m.bar.p.end-m.step*double(n):m.bar.p.begin);
    }else{
        auto& chosen=m.tips[grip-1].p;
        auto span=stretch(chosen.end-chosen.begin,delta);
        for(auto& t:m.tips)if(!individual||&t.p==&chosen)t.p.end=t.p.begin+span;
    }
    if(finish){
        flowDrag.reset();ReleaseCapture();
        if(drag->active)commitFlow(m,drag->original.refs());
    }
    InvalidateRect(canvas,nullptr,FALSE);
}
void App::drawFlowGrips(HDC dc){
    if(down||transformDragging||textEditor.active||s.entries[s.activeIndex].command.find("SelectionTool")==std::string::npos)return;
    branch_flow::Model selected;
    if(!flowDrag&&!selectedFlow(selected))return;
    auto& m=flowDrag?flowDrag->preview:selected;
    Graphics g(dc);g.SetSmoothingMode(SmoothingModeAntiAlias);
    auto point=[&](Vec2 p){auto xy=s.view().toDevice(p);return PointF(float(xy.x),float(xy.y));};
    SolidBrush fill(Color(255,26,123,236));Pen edge(Color(255,255,255),1.4f*scale);
    auto grip=[&](Vec2 p){auto xy=point(p);float r=4.5f*scale;
        RectF box(xy.X-r,xy.Y-r,2*r,2*r);g.FillEllipse(&fill,box);g.DrawEllipse(&edge,box);};
    if(flowDrag&&flowDrag->active){
        Pen ghost(Color(220,26,145,255),1.6f*scale);ghost.SetEndCap(LineCapArrowAnchor);
        for(auto& t:m.tips)g.DrawLine(&ghost,point(t.p.begin),point(t.p.end));
        ghost.SetEndCap(LineCapFlat);
        g.DrawLine(&ghost,point(m.stem.p.begin),point(m.stem.p.end));
        if(m.tips.size()>1)g.DrawLine(&ghost,point(m.bar.p.begin),point(m.bar.p.end));
    }
    grip(m.stem.p.begin);
    if(m.tips.size()>1){grip(m.bar.p.begin);grip(m.bar.p.end);}
    for(auto& t:m.tips)grip(t.p.end);
}
