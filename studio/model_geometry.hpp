
    struct V {
        double x,y,z;
        V operator+(V b)const{return {x+b.x,y+b.y,z+b.z};}
        V operator-(V b)const{return {x-b.x,y-b.y,z-b.z};}
        V operator*(double k)const{return {x*k,y*k,z*k};}
        double dot(V b)const{return x*b.x+y*b.y+z*b.z;}
        V cross(V b)const{return {y*b.z-z*b.y,z*b.x-x*b.z,x*b.y-y*b.x};}
        double len()const{return sqrt(dot(*this));}
        V unit()const{return *this*(1./std::max(1e-15,len()));}
        V turn(V axis,double rad)const{
            return *this*cos(rad)+axis.cross(*this)*sin(rad)+axis*(dot(axis)*(1-cos(rad)));
        }
    };
    struct State{std::map<ObjectId,Vec2> xy;std::map<ObjectId,double> z;std::vector<ExtraH> hs;};
    struct Pick{V screen;double rad;};
    HWND editor=nullptr;bool* dirty3D=nullptr;
    int mode=0;bool geoDrag=false,dragSaved=false,locked=false;
    V viewCenter={};double viewRadius=1,pixelScale=1;
    std::map<ObjectId,Pick> hits;
    std::vector<ObjectId> picks;std::set<ObjectId> moving;
    std::vector<State> past,future;
    static double rad(){return 3.141592653589793/180;}
    double units()const{return doc->defaultBondLength()/1.5;}
    V xyz(ObjectId id)const{
        auto a=doc->atoms().alive(id);auto pos=a->position;
        auto raw=doc->extensions(ObjectRef(ObjectKind::Atom,id)).findValue("studio.atom.z");
        double z=raw?atof(raw->c_str()):0.;
        if(offsets.count(id)){pos=pos+offsets.at(id);z=depth.at(id);}
        return V{pos.x,-pos.y,z}*(1/units());
    }
    State state()const{return {offsets,depth,extra};}
    void checkpoint(){if(past.size()>=64)past.erase(past.begin());past.push_back(state());future.clear();}
    void changed(){if(dirty3D)*dirty3D=true;InvalidateRect(hwnd,nullptr,FALSE);}
    void step(bool redo){
        auto& src=redo?future:past;auto& dest=redo?past:future;
        if(geoDrag||src.empty())return;cancelOptimization();dest.push_back(state());auto a=std::move(src.back());src.pop_back();
        offsets.swap(a.xy);depth.swap(a.z);
        if(hydrogens){if(!a.hs.empty())extra.swap(a.hs);else if(!extra.empty()){hydrogens=false;toggleH();}}
        changed();updateGeo();
    }
    std::set<ObjectId> component(ObjectId start,ObjectId a=kInvalidObjectId,ObjectId b=kInvalidObjectId)const{
        std::map<ObjectId,std::vector<ObjectId>> edges;
        for(auto& bond:doc->bonds().records())if(bond.isAlive()){
            auto x=bond.beginAtom,y=bond.endAtom;
            if((x==a&&y==b)||(x==b&&y==a))continue;
            edges[x].push_back(y);edges[y].push_back(x);
        }
        std::set<ObjectId> ids{start};std::vector<ObjectId> queue{start};
        for(size_t i=0;i<queue.size();++i)for(auto z:edges[queue[i]])if(ids.insert(z).second)queue.push_back(z);
        return ids;
    }
    int needed()const{return mode<3?mode+2:1;}
    bool complete()const{
        if(int(picks.size())!=needed())return false;
        for(auto id:picks)if(!doc->atoms().alive(id))return false;
        return true;
    }
    bool measureAtoms(const std::vector<ObjectId>& atoms,double& value,V& axis,V& pivot)const{
        if(atoms.size()<2||atoms.size()>4)return false;
        for(auto id:atoms)if(!doc->atoms().alive(id))return false;
        V a=xyz(atoms[0]),b=xyz(atoms[1]);pivot=b;
        if((a-b).len()<1e-9)return false;
        if(atoms.size()==2){axis=(b-a).unit();value=(b-a).len();return true;}
        V c=xyz(atoms[2]),u=(a-b).unit(),v=(c-b).unit();
        if((c-b).len()<1e-9)return false;
        if(atoms.size()==3){
            V cross=u.cross(v);value=atan2(cross.len(),u.dot(v))/rad();
            if(cross.len()<1e-9)cross=u.cross(fabs(u.x)<.9?V{1,0,0}:V{0,1,0});
            axis=cross.unit();return true;
        }
        axis=v;auto w=xyz(atoms[3])-c;
        u=u-axis*u.dot(axis);w=w-axis*w.dot(axis);
        if(u.len()<1e-9||w.len()<1e-9)return false;
        value=atan2(axis.cross(u).dot(w),u.dot(w))/rad();return true;
    }
    bool measure(double& value,V& axis,V& pivot)const{
        return mode<3&&complete()&&measureAtoms(picks,value,axis,pivot);
    }
    V centroid()const{V p={};for(auto id:moving)p=p+xyz(id);return p*(1./moving.size());}
    void transform(V pivot,V axis,double angle,V delta){
        cancelOptimization();
        for(auto id:moving){
            V p=((xyz(id)-pivot).turn(axis,angle)+pivot+delta)*units();
            offsets[id]=Vec2(p.x,-p.y)-doc->atoms().alive(id)->position;depth[id]=p.z;
        }
        for(auto& h:extra)if(moving.count(h.parent)){
            auto v=V{h.dx,-h.dy,h.dz}.turn(axis,angle);h.dx=v.x;h.dy=-v.y;h.dz=v.z;}
        changed();
    }
    const wchar_t* applyGeo(double target,int option){
        if(!complete()||!std::isfinite(target)||fabs(target)>10000)return L"请选择原子并输入有效数值。";
        V axis={},pivot={},delta={};double angle=0;
        if(mode<3){
            double old;if(!measure(old,axis,pivot))return L"原子重合或共线，无法定义该几何量。";
            if((mode==0&&target<.001)||(mode==1&&(target<0||target>180)))return L"长度须为正，键角须在 0–180° 内。";
            auto end=picks.back();moving={end};
            if(option==0){
                int cut=mode==0?0:1;
                moving=component(end,picks[cut],picks[cut+1]);
                if(moving.count(picks[0])||(mode>0&&moving.count(picks[1]))){
                    moving.clear();return L"无法分离该片段。可改为只移动末端原子。";}
            }
            if(mode==0)delta=axis*(target-old);
            else angle=(target-old)*rad();
        }else{
            moving=mode==3?component(picks[0]):std::set<ObjectId>{picks[0]};
            axis=option%3==0?V{1,0,0}:option%3==1?V{0,1,0}:V{0,0,1};
            if(option>=3){pivot=centroid();angle=target*rad();}
            else delta=axis*target;
        }
        checkpoint();transform(pivot,axis,angle,delta);return nullptr;
    }

    std::function<void()> geoToolsChanged;
    float geoUiScale=0;
    HFONT geoUiFont=nullptr;
    void setGeoUiScale(float scale){
        if(geoUiFont&&std::abs(scale-geoUiScale)<.001f)return;
        auto next=CreateFontW(-std::max(10,int(std::lround(13*scale))),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,
            DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Microsoft YaHei UI");
        if(!next)return;
        for(HWND child=GetWindow(editor,GW_CHILD);child;child=GetWindow(child,GW_HWNDNEXT))SendMessageW(child,WM_SETFONT,(WPARAM)next,TRUE);
        if(geoUiFont)DeleteObject(geoUiFont);geoUiFont=next;geoUiScale=scale;
    }
    bool geoAvailable(int action)const{
        if(!editor)return false;
        if(action==105){double value=0;V axis,pivot;return complete()&&(mode>=3||measure(value,axis,pivot));}
        if(action==107)return !picks.empty();
        if(action==109)return !past.empty();if(action==110)return !future.empty();return action==IDCANCEL;
    }
    void updateGeo(){
        if(!editor)return;
        int opt=int(studio_i18n::sendDlgItemMessage(editor,106,CB_GETCURSEL,0,0));
        const wchar_t* unit=mode==0||(mode>=3&&opt<3)?L" Å":L" °";
        studio_i18n::setDlgItemText(editor,103,((mode<3?std::wstring(L"目标值"):std::wstring(L"增量"))+unit).c_str());
        double val=0;V axis,pivot;bool ready=complete()&&(mode>=3||measure(val,axis,pivot));
        wchar_t num[64];swprintf(num,64,L"%.4f",val);
        std::wstring status=ready?(mode<3?std::wstring(L"当前")+L"  "+num+unit:L"已选 "+std::to_wstring(moving.size())):
            complete()?L"原子重合或共线，无法定义该几何量。":L"已选 "+std::to_wstring(picks.size())+L" / "+std::to_wstring(needed());
        studio_i18n::setDlgItemText(editor,102,status.c_str());studio_i18n::setDlgItemText(editor,104,ready?(mode>=3?L"0":num):L"");
        EnableWindow(GetDlgItem(editor,105),ready);
        EnableWindow(GetDlgItem(editor,109),!past.empty());EnableWindow(GetDlgItem(editor,110),!future.empty());
        std::wstring names;for(auto id:picks)if(auto a=doc->atoms().alive(id)){
            if(!names.empty())names+=L"  →  ";names+=W(Table::symbol(a->element))+std::to_wstring(id);}
        studio_i18n::setDlgItemText(editor,108,names.c_str());
        if(geoToolsChanged)geoToolsChanged();
        InvalidateRect(hwnd,nullptr,FALSE);
    }
    void geoMode(int i){
        mode=i;picks.clear();moving.clear();
        const wchar_t* tips[]={L"依次点选 A、B。可调键长或两个分子间的距离。",L"依次点选 A、B、C，以 B 为顶点。",L"依次点选 A、B、C、D，绕 B–C 轴旋转。",L"拖原子平移整个分子，Shift 拖动旋转。数值旋转绕分子几何中心。",L"拖动单个原子或沿坐标轴微调。"};
        studio_i18n::setDlgItemText(editor,101,tips[i]);auto cb=GetDlgItem(editor,106);studio_i18n::sendMessage(cb,CB_RESETCONTENT,0,0);
        auto add=[&](const wchar_t* s){studio_i18n::sendMessage(cb,CB_ADDSTRING,0,(LPARAM)s);};
        if(i<3){add(L"移动末端一侧的片段");add(L"只移动最后一个原子");}
        else{for(auto t:{L"沿 X 平移",L"沿 Y 平移",L"沿 Z 平移"})add(t);
            if(i==3)for(auto t:{L"绕 X 旋转",L"绕 Y 旋转",L"绕 Z 旋转"})add(t);}
        studio_i18n::sendMessage(cb,CB_SETCURSEL,0,0);updateGeo();
    }
    static LRESULT CALLBACK valueProc(HWND field,UINT message,WPARAM key,LPARAM detail,UINT_PTR,DWORD_PTR){
        if(message==WM_KEYDOWN&&key==VK_RETURN){SendMessageW(GetParent(field),WM_COMMAND,IDOK,0);return 0;}
        if(message==WM_CHAR&&key==VK_RETURN)return 0;
        return DefSubclassProc(field,message,key,detail);
    }
    static INT_PTR CALLBACK geoDialog(HWND h,UINT m,WPARAM w,LPARAM l){
        auto p=(ModelPanel*)GetWindowLongPtrW(h,DWLP_USER);
        if(m==WM_INITDIALOG){
            p=(ModelPanel*)l;p->editor=h;SetWindowLongPtrW(h,DWLP_USER,l);int i=0;
            for(auto name:{L"键长",L"键角",L"二面角",L"分子",L"原子"}){
                TCITEMW t={};t.mask=TCIF_TEXT;t.pszText=const_cast<wchar_t*>(name);
                studio_i18n::sendDlgItemMessage(h,100,TCM_INSERTITEMW,i++,(LPARAM)&t);}
            RECT v,d;GetWindowRect(p->hwnd,&v);GetWindowRect(h,&d);MONITORINFO mi={};mi.cbSize=sizeof(mi);
            GetMonitorInfoW(MonitorFromWindow(p->hwnd,MONITOR_DEFAULTTONEAREST),&mi);
            if(!(GetWindowLongPtrW(h,GWL_STYLE)&WS_CHILD))SetWindowPos(h,nullptr,std::max(mi.rcWork.left,v.left-d.right+d.left-6),std::max(mi.rcWork.top,std::min(v.top,mi.rcWork.bottom-d.bottom+d.top)),0,0,SWP_NOSIZE|SWP_NOZORDER);
            for(auto item:{std::make_pair(105,L"应用"),std::make_pair(107,L"重新选点"),std::make_pair(109,L"撤销"),std::make_pair(110,L"重做"),std::make_pair(int(IDCANCEL),L"完成")})
                studio_i18n::setDlgItemText(h,item.first,item.second);
            SetWindowSubclass(GetDlgItem(h,104),valueProc,1,0);
            p->geoMode(0);return TRUE;
        }
        if(!p)return FALSE;
        if(m==WM_SIZE&&(GetWindowLongPtrW(h,GWL_STYLE)&WS_CHILD)){
            int width=LOWORD(l);float scale=p->geoUiScale>0?p->geoUiScale:1.f;
            auto place=[&](int id,float x,float y,float wide,float high){MoveWindow(GetDlgItem(h,id),int(x*scale),int(y*scale),std::max(1,int(wide*scale)),int(high*scale),TRUE);};
            float w=width/scale;
            place(103,10,6,66,26);place(104,78,6,74,26);place(106,160,6,w-170,160);
            place(102,10,35,116,22);place(108,130,35,w-140,22);place(101,10,59,w-20,35);
            return TRUE;
        }
        if(m==WM_CTLCOLORDLG||m==WM_CTLCOLORSTATIC){SetBkMode((HDC)w,TRANSPARENT);bool heading=m==WM_CTLCOLORSTATIC&&GetDlgCtrlID((HWND)l)==103;
            SetTextColor((HDC)w,studio_ui::nativeColor(heading?studio_ui::dialogPalette().strong:studio_ui::dialogInk()));
            SetDCBrushColor((HDC)w,studio_ui::nativeColor(studio_ui::dialogPalette().soft));return (INT_PTR)GetStockObject(DC_BRUSH);}
        if(m==WM_NOTIFY&&w==100&&((NMHDR*)l)->code==TCN_SELCHANGE){p->geoMode(TabCtrl_GetCurSel(GetDlgItem(h,100)));return TRUE;}
        if(m==WM_DESTROY){if(p->geoUiFont){DeleteObject(p->geoUiFont);p->geoUiFont=nullptr;}p->geoUiScale=0;p->editor=nullptr;p->endDrag(false);if(p->interaction=="modelNumeric")p->interaction="modelRotate";
            if(p->geoToolsChanged)p->geoToolsChanged();p->picks.clear();p->moving.clear();p->mode=3;p->locked=p->geoDrag=false;p->hits.clear();PostMessageW(GetParent(p->hwnd),WM_SIZE,0,0);InvalidateRect(p->hwnd,nullptr,FALSE);return TRUE;}
        if(m==WM_CLOSE||(m==WM_COMMAND&&LOWORD(w)==IDCANCEL)){DestroyWindow(h);return TRUE;}
        if(m==WM_COMMAND){
            int id=LOWORD(w);
            if(id==106&&HIWORD(w)==CBN_SELCHANGE){if(p->mode>=3)p->updateGeo();return TRUE;}
            if(id==107){p->picks.clear();p->moving.clear();p->updateGeo();return TRUE;}
            if(id==109||id==110){p->step(id==110);return TRUE;}
            if(id==105||id==IDOK){
                wchar_t buf[128],*end;GetDlgItemTextW(h,104,buf,128);double v=wcstod(buf,&end);
                auto err=end==buf||*end?L"请输入数字。":p->applyGeo(v,int(studio_i18n::sendDlgItemMessage(h,106,CB_GETCURSEL,0,0)));
                if(err)studio_i18n::messageBox(h,err,L"几何编辑",MB_OK|MB_ICONWARNING);else p->updateGeo();return TRUE;}
        }return FALSE;
    }
    void showGeo(){
        editAllowed=true;auto parent=GetParent(hwnd);
        if(!editor)CreateDialogParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(895),parent,geoDialog,(LPARAM)this);
        if(editor){ShowWindow(editor,SW_SHOW);SetFocus(hwnd);}

    }
    ObjectId atomAt(POINT pt)const{
        ObjectId best=kInvalidObjectId;double depthHit=-1e30;
        for(auto& pair:hits){auto a=pair.second;double d=std::hypot(pt.x-a.screen.x,pt.y-a.screen.y);
            if(d>std::max(8.,a.rad)||!doc->atoms().alive(pair.first))continue;
            double z=a.screen.z+sqrt(std::max(0.,a.rad*a.rad-d*d))-(d>a.rad?1e7:0);
            if(z>depthHit){depthHit=z;best=pair.first;}}
        return best;
    }
    std::set<ObjectId> smallerSide(ObjectId atom)const{
        auto all=component(atom);
        std::set<ObjectId> largest;
        for(const auto& bond:doc->bonds().records())if(bond.isAlive()){
            ObjectId other;
            if(bond.beginAtom==atom)other=bond.endAtom;
            else if(bond.endAtom==atom)other=bond.beginAtom;
            else continue;
            auto side=component(other,atom,other);
            if(!side.count(atom)&&side.size()>largest.size())largest=std::move(side);
        }
        if(largest.empty())return {atom};
        for(auto id:largest)all.erase(id);
        return all;
    }
    const std::vector<ObjectId>& cardAtoms()const{
        return editor&&mode<3&&complete()?picks:measuredAtoms;
    }
    bool editableMeasurement()const{
        double value;V axis,pivot;
        return measureAtoms(cardAtoms(),value,axis,pivot);
    }
    std::string measurement()const{
        const auto& atoms=cardAtoms();
        if(atoms.size()<2)return {};
        double value;V axis,pivot;
        if(!measureAtoms(atoms,value,axis,pivot))return U(studio_i18n::tr(L"几何量未定义"));
        const wchar_t* label=atoms.size()==2?L"键长":atoms.size()==3?L"键角":L"二面角";
        std::ostringstream result;result<<U(studio_i18n::tr(label))<<"  ≈ "<<std::fixed<<std::setprecision(2)<<value<<(atoms.size()==2?" Å":"°");return result.str();
    }
    void selectMeasurement(POINT pt){
        auto id=atomAt(pt);
        if(id==kInvalidObjectId)measuredAtoms.clear();
        else{
            measuredAtoms.erase(std::remove(measuredAtoms.begin(),measuredAtoms.end(),id),measuredAtoms.end());
            measuredAtoms.push_back(id);
            if(measuredAtoms.size()>4)measuredAtoms.erase(measuredAtoms.begin());
        }
        InvalidateRect(GetParent(hwnd),nullptr,FALSE);
    }
    bool hitGeo(POINT pt){
        auto best=atomAt(pt);
        if(best==kInvalidObjectId)return false;
        if(mode>=3){
            picks={best};moving=mode==3?(interaction=="modelChain"?smallerSide(best):component(best)):std::set<ObjectId>{best};
            geoDrag=true;dragSaved=false;SetCapture(hwnd);
        }else{
            auto it=std::find(picks.begin(),picks.end(),best);
            if(it!=picks.end())picks.erase(it,picks.end());
            else{if(int(picks.size())>=needed())picks.clear();picks.push_back(best);}
            moving.clear();
        }
        updateGeo();return true;
    }
    V fromScreen(V v)const{
        V q={-qx,-qy,-qz};auto t=q.cross(v)*2;v=v+t*q0+q.cross(t);
        v=v.turn({1,0,0},-pitch).turn({0,1,0},-yaw);v.y=-v.y;return v;
    }
    State beforeDrag;
    bool beforeDirty=false,beforeLocked=false;
    void endDrag(bool commit){
        if(!geoDrag)return;
        geoDrag=false;
        if(dragSaved){
            if(commit){
                if(past.size()>=64)past.erase(past.begin());
                past.push_back(std::move(beforeDrag));future.clear();
            }else{
                offsets.swap(beforeDrag.xy);depth.swap(beforeDrag.z);extra.swap(beforeDrag.hs);
                locked=beforeLocked;if(dirty3D)*dirty3D=beforeDirty;
            }
            dragSaved=false;
        }
        updateGeo();InvalidateRect(hwnd,nullptr,FALSE);
    }
    void dragGeo(int dx,int dy,bool spin){
        if(!complete()||moving.empty())return;
        for(auto id:moving)if(!doc->atoms().alive(id))return;
        if(!dx&&!dy)return;
        if(!dragSaved){beforeDrag=state();beforeDirty=dirty3D&&*dirty3D;beforeLocked=locked;dragSaved=true;}
        if(spin&&mode==3)transform(centroid(),fromScreen({double(dy),double(-dx),0}).unit(),std::hypot(dx,dy)*.009,{});
        else transform({},{},0,fromScreen({double(dx),double(dy),0})*(1/pixelScale));
    }
    void markers(HDC dc){
        using namespace Gdiplus;if(!dc)return;
        Graphics g(dc);g.SetSmoothingMode(SmoothingModeAntiAlias);
        Color teal(255,0,124,124);Pen line(teal,2);SolidBrush fill(teal);
        for(auto& pair:hits){
            const auto& labels=measuredAtoms.empty()?picks:measuredAtoms;
            auto it=std::find(labels.begin(),labels.end(),pair.first);if(it==labels.end()&&!moving.count(pair.first))continue;
            auto a=pair.second;float x=a.screen.x,y=a.screen.y,r=float(std::max(6.,a.rad)+3);
            g.DrawEllipse(&line,x-r,y-r,2*r,2*r);
            if(it!=labels.end()){RectF box(x+r*.5f-4,y-r-13,23,23);g.FillEllipse(&fill,box);
                Table::label(g,std::string(1,char('A'+(it-labels.begin()))),box,14,Color::White,true,false);}
        }
    }
