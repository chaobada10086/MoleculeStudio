#pragma once
#include "model_ray.hpp"
struct ModelPanel {
    HWND hwnd=nullptr; Document* doc=nullptr;
    double yaw=.35,pitch=.25,zoom=1,panX=0,panY=0;
    double q0=1,qx=0,qy=0,qz=0;
    void rotate(double x,double y,double z){
        double angle=std::sqrt(x*x+y*y+z*z);if(angle<1e-12)return;
        double c=cos(angle*.5),k=sin(angle*.5)/angle;x*=k;y*=k;z*=k;
        double a=c*q0-x*qx-y*qy-z*qz,b=c*qx+x*q0+y*qz-z*qy;
        double d=c*qy+y*q0+z*qx-x*qz,e=c*qz+z*q0+x*qy-y*qx;
        double norm=std::sqrt(a*a+b*b+d*d+e*e);q0=a/norm;qx=b/norm;qy=d/norm;qz=e/norm;
    }
    std::string interaction="modelRotate";
    bool hideSource=false;
    std::function<void()> exitMove;
    std::vector<ObjectId> measuredAtoms;
    static std::string toolTip(const std::string& cmd){
        if(cmd=="@modelPan")return "单击原子选点，拖动平移视图，滚轮缩放。";
        if(cmd=="@modelRotate")return "左键拖动旋转，中键拖动平移，滚轮缩放。";
        if(cmd=="@modelSingle"||cmd=="@modelChain")return "拖动原子，空格、Esc 或回车退出。";
        if(cmd=="@modelBox")return "拖框选中原子，Ctrl+C 复制，Delete 删除。";
        if(cmd=="@modelFit")return "适合窗口";
        return {};
    }
    bool panning=false,panPickPending=false;HWND palette=nullptr;
    bool beyondDrag(POINT point)const{
        auto dpi=GetDpiForWindow(hwnd);
        return std::abs(point.x-anchor.x)>GetSystemMetricsForDpi(SM_CXDRAG,dpi)
            ||std::abs(point.y-anchor.y)>GetSystemMetricsForDpi(SM_CYDRAG,dpi);
    }
    modelray::Frame thumbnails[47]{}; POINT last={};int style=0;
    bool visible=true,glossy=true,lightRight=false;std::map<int,COLORREF> atomColors;
    modelray::Surface surface; int material=0;bool shadows=false,occlusion=false;
    static const char* materialName(int index){
        static const char* names[]={"Opaque","Glossy","HardPlastic","Diffuse","BrushedMetal","MetallicPastel","Steel","Glass1","Glass2","Transparent","Translucent","Edgy","EdgyShiny","Goodsell","AOShiny","AOChalky","RTChrome","Satin"};
        return names[index];
    }
    COLORREF modelColor(int z)const{
        auto custom=atomColors.find(z);if(custom!=atomColors.end())return custom->second;
        switch(z){case 1:return RGB(244,247,251);case 6:return RGB(79,91,110);case 7:return RGB(62,105,218);case 8:return RGB(222,64,68);case 9:case 17:return RGB(52,166,96);case 16:return RGB(232,176,38);default:if(!elementpalette::settings().colors.count(z)){auto v=elementpalette::info(z).rgb;return RGB(v>>16,v>>8,v);}auto c=elementpalette::rgba(elementpalette::settings().color(z));return RGB(c.GetRed(),c.GetGreen(),c.GetBlue());}
    }
    std::map<ObjectId,Vec2> offsets;std::map<ObjectId,double> depth;
    modelray::Draft draft;
    bool hydrogens=false,fast=false,showDraft=false;
    struct ExtraH{ObjectId parent;double dx,dy,dz;};
    std::vector<ExtraH> extra;
    bool editAllowed=false,boxing=false,drawing=false,observed=false;
    POINT anchor={},cursor={};

    std::function<bool()> drawingTool;
    std::function<void(POINT,POINT)> drawGesture;
    std::function<void(UINT,WPARAM,LPARAM)> editKey;
    Document* source2D=nullptr;
    std::unique_ptr<Document> expandedModel;
    std::string expansionInput,expansionError;
    using Graph=std::map<ObjectId,std::string>;
    Graph previousGraph;
    std::set<ObjectId> pendingAtoms;
    static Graph atomGraph(const Document& d){
        Graph graph;
        for(auto& a:d.atoms().records())if(a.isAlive()){
            std::ostringstream key;
            key<<a.element<<' '<<a.semantics.isotope<<' '<<int(a.semantics.charge)<<' '<<int(a.semantics.implicitHydrogens)<<' '<<int(a.semantics.radical)<<' '<<a.semantics.aromatic;
            for(auto id:d.incidentBonds(a.id)){
                auto b=d.bonds().alive(id);
                key<<';'<<b->beginAtom<<' '<<b->endAtom<<' '<<int(b->order)<<' '<<int(b->stereo)<<' '<<int(b->display);
            }
            graph[a.id]=key.str();
        }
        return graph;
    }
    static std::string topology(const Document& d){
        std::ostringstream out;
        for(auto& a:d.atoms().records())if(a.isAlive())out<<a.id<<':'<<a.element<<':'<<a.semantics.isotope<<':'<<int(a.semantics.charge)<<';';
        for(auto& b:d.bonds().records())if(b.isAlive())out<<b.beginAtom<<'-'<<b.endAtom<<':'<<int(b.order)<<';';
        return out.str();
    }
#include "model_auto_optimize.hpp"
    void updateGroups(int historyDirection=0){
        if(!source2D||(doc!=source2D&&doc!=expandedModel.get()))return;
        if(lastSource==source2D&&seenRevision==source2D->revision()&&seenDocument==source2D->id())return;
        if(lastSource!=source2D||seenDocument!=source2D->id()){
            cancelOptimization();observed=false;previousGraph.clear();
            backGraphs.clear();forwardGraphs.clear();offsets.clear();depth.clear();
            past.clear();future.clear();extra.clear();moving.clear();picks.clear();measuredAtoms.clear();hits.clear();
            expansionInput.clear();locked=false;
        }
        lastSource=source2D;seenRevision=source2D->revision();seenDocument=source2D->id();
        bool groups=false;
        for(auto& a:source2D->atoms().records())if(a.isAlive()&&
            (a.semantics.nodeType!=uint8_t(NodeType::Element)||
             source2D->extensions(ObjectRef(ObjectKind::Atom,a.id)).findValue("studio.nickname.fragment"))){groups=true;break;}
        if(!groups&&!expandedModel){
            syncGraph(historyDirection);return;
        }
        std::unique_ptr<Document> next;
        if(groups){
            try{
                std::ostringstream xml;
                auto e=persistence::writeCdxml(*source2D,xml);
                if(!e.ok())throw std::runtime_error(e.message);
                auto input=xml.str();if(expandedModel&&input==expansionInput)return;
                expansionInput=std::move(input);
                next.reset(new Document());
                auto err=persistence::readCdxml(nicknameexpand::expand(expansionInput),*next);
                if(!err.ok())throw std::runtime_error(err.message);
                for(auto& a:next->atoms().records())if(a.isAlive()&&a.semantics.nodeType!=uint8_t(NodeType::Element))
                    throw std::runtime_error("有未定义的缩写或查询原子");
                expansionError.clear();
            }catch(const std::exception& e){
                next.reset(new Document());expansionError="无法展开官能团 · "+std::string(e.what());
            }
        }else{expansionInput.clear();expansionError.clear();}
        bool reset=!next||!expandedModel||topology(*next)!=topology(*expandedModel);
        // Keep the document address stable across coordinate-only edits.
        if(next&&expandedModel)*expandedModel=std::move(*next);else expandedModel=std::move(next);
        doc=expandedModel?expandedModel.get():source2D;
        if(reset){
            cancelOptimization();observed=false;backGraphs.clear();forwardGraphs.clear();
            offsets.clear();depth.clear();past.clear();future.clear();picks.clear();moving.clear();measuredAtoms.clear();hits.clear();
            locked=false;geoDrag=false;if(editor)updateGeo();
        }
        extra.clear();if(hwnd&&expansionError.empty())scheduleOptimization();
    }
    void toggleH(){
        hydrogens=!hydrogens;extra.clear();if(!hydrogens)return;
        auto model=modelDocument();std::ostringstream xml;std::string result;
        if(!persistence::writeCdxml(model,xml).ok()||!chemservice::run(hwnd,xml.str(),"text/xml","text/plain","export3d;hydrogens",&result))return;
        extra=parseHydrogens(model,result);
    }
    static std::vector<ExtraH> parseHydrogens(const Document& model,const std::string& result){
        std::vector<ExtraH> atoms;
        std::istringstream lines(result);double x,y,z,dx,dy,dz;
        while(lines>>x>>y>>z>>dx>>dy>>dz){
            double best=.1;ObjectId parent=kInvalidObjectId;
            for(auto& atom:model.atoms().records())if(atom.isAlive()&&atom.element!=1){
                auto raw=model.extensions(ObjectRef(ObjectKind::Atom,atom.id)).findValue("studio.atom.z");
                double distance=std::hypot(x-atom.position.x,y-atom.position.y)+std::abs(z-(raw?atof(raw->c_str()):0.));
                if(distance<best){best=distance;parent=atom.id;}
            }
            if(parent!=kInvalidObjectId)atoms.push_back({parent,dx,dy,dz});
        }
        return atoms;
    }
    // Build a detached conformer snapshot. A normal 2D move would invalidate
    // the stored depths of connected atoms, including ones already copied.
    static void setSnapshotPosition(Document& model,ObjectId id,Vec2 xy,double z){
        model.atoms().mutableGet(id)->position=xy;
        model.extensions(ObjectRef(ObjectKind::Atom,id)).set("studio.atom.z",std::to_string(z));
    }
    Document modelDocument(bool includeDisplayedHydrogens=false)const{
        Document result=*doc;
        for(const auto& item:offsets)if(auto a=doc->atoms().alive(item.first))
            setSnapshotPosition(result,a->id,a->position+item.second,depth.at(a->id));
        if(includeDisplayedHydrogens&&hydrogens)for(const auto& h:extra){
            const auto* parent=result.atoms().alive(h.parent);
            if(!parent)continue;
            Vec2 point=parent->position+Vec2(h.dx,h.dy);
            double z=xyz(h.parent).z*units()+h.dz;
            ObjectId id;
            if(result.addAtom(point,1,&id).ok()){
                setSnapshotPosition(result,id,point,z);
                result.addBond(h.parent,id,nullptr);
            }
        }
        return result;
    }
    struct Preset{const wchar_t* name;float radius,bond;COLORREF bg;};
    static const Preset* presets(){
        static const Preset list[]={
            {L"经典球棍",.273f,.105f,0xffffff},{L"空间填充",.79f,0,0xffffff},
            {L"细线",.060f,.048f,0xffffff},{L"棒状",.152f,.228f,0xffffff},
            {L"白底球棍",.207f,.080f,0xffffff},{L"紧密填充",.91f,0,0xffffff},
            {L"细棒大球",.346f,.065f,0xffffff},{L"粗棒",.205f,.31f,0xffffff},
            {L"线框",.085f,.059f,0xffffff},{L"柔光球棍",.296f,.134f,0xffffff},
            {L"柔光细键",.248f,.088f,0xffffff},{L"精细骨架",.128f,.148f,0xffffff},
            {L"轮廓插画",.268f,.117f,0xffffff},{L"范德华表面",.94f,0,0xffffff},
            {L"深碳细键",.229f,.066f,0xffffff},{L"浅碳灰键",.212f,.086f,0xffffff},
            {L"多重键",.241f,.076f,0xffffff},{L"灰阶球棍",.254f,.094f,0xffffff}};
        return list;
    }
    void syncScene(){
        RECT rect={};GetClientRect(hwnd,&rect);fast=false;
        paint(nullptr,rect.right,rect.bottom);
        InvalidateRect(hwnd,nullptr,FALSE);
    }
#include "model_display.hpp"
    void paint(HDC dc,int w,int h){
        using namespace Gdiplus;
        const auto& preset=presets()[style];
        if(w<=0||h<=0)return;
        
        struct Site{double x,y,z;int element;};
        std::map<ObjectId,Site> sites;double cx=0,cy=0,cz=0;
        for(const auto& a:doc->atoms().records())if(a.isAlive()){
            auto raw=doc->extensions(ObjectRef(ObjectKind::Atom,a.id)).findValue("studio.atom.z");
            double z=raw?atof(raw->c_str()):0;
            if(!hydrogens&&a.element==1&&!a.semantics.isotope)continue;
            auto p=a.position;if(offsets.count(a.id)){p=p+offsets.at(a.id);z=depth.at(a.id);}
            sites[a.id]={p.x,p.y,z,a.element};cx+=p.x;cy+=p.y;cz+=z;
        }
        std::vector<std::pair<ObjectId,ObjectId>> bonds;
        std::map<std::pair<ObjectId,ObjectId>,int> orders;
        for(auto& b:doc->bonds().records())if(b.isAlive()){
            bonds.emplace_back(b.beginAtom,b.endAtom);
            if(style==16)orders[bonds.back()]=b.order==BondOrder::Double?2:b.order==BondOrder::Triple?3:1;
        }
        ObjectId addon=kInvalidObjectId;
        if(hydrogens)for(auto& h:extra)if(sites.count(h.parent)){
            auto a=sites[h.parent];while(sites.count(--addon)){}
            a.x+=h.dx;a.y+=h.dy;a.z+=h.dz;a.element=1;cx+=a.x;cy+=a.y;cz+=a.z;sites[addon]=a;bonds.emplace_back(h.parent,addon);
        }
        hits.clear();if(!sites.empty()){
            cx/=sites.size();cy/=sites.size();cz/=sites.size();double extent=doc->defaultBondLength();
            if(locked){cx=viewCenter.x;cy=viewCenter.y;cz=viewCenter.z;}
            for(auto& entry:sites){auto& p=entry.second;double x=p.x-cx,y=p.y-cy,z=p.z-cz;
                extent=std::max(extent,sqrt(x*x+y*y+z*z)+(style==13?doc->defaultBondLength()*1.35:0.));double d=-sin(yaw)*x+cos(yaw)*z;
                p.x=cos(yaw)*x+sin(yaw)*z;p.y=cos(pitch)*y-sin(pitch)*d;p.z=sin(pitch)*y+cos(pitch)*d;
                double tx=2*(qy*p.z-qz*p.y),ty=2*(qz*p.x-qx*p.z),tz=2*(qx*p.y-qy*p.x);
                p.x+=q0*tx+qy*tz-qz*ty;p.y+=q0*ty+qz*tx-qx*tz;p.z+=q0*tz+qx*ty-qy*tx;
            }
            if(locked)extent=viewRadius;
            if(editor||editAllowed){locked=true;viewRadius=extent;viewCenter={cx,cy,cz};}
            modelray::Scene scene;
            double scale=std::min(1.,(fast?previewLimit():std::max(1280.,previewLimit()))/std::max(w,h));
            scene.w=std::max(1,int(w*scale));scene.h=std::max(1,int(h*scale));
            scene.zoom=float(2*zoom/(4.6*std::max(1.,double(h)/w)));scene.material=glossy?material:3;
            scene.samples=fast?0:4;scene.right=lightRight;scene.shadow=shadows;scene.ao=occlusion&&!fast;scene.bg=preset.bg;
            double shiftX=panX*w/(h*scene.zoom),shiftY=panY/scene.zoom;
            auto position=[extent,shiftX,shiftY](const Site& a)->modelray::apivector{return {float(a.x/extent+shiftX),float(-a.y/extent-shiftY),float(-a.z/extent)};};
            float unit=float(doc->defaultBondLength()/extent);
            for(const auto& entry:sites){auto& a=entry.second;scene.objects.push_back({position(a),{},unit*(style==13&&a.element>0?elementpalette::info(a.element).vdw/1.5f:preset.radius*(a.element==1?.67f:1.f)),modelColor(a.element),false});
                if(doc->atoms().alive(entry.first)){
                    double k=h*scene.zoom/extent;pixelScale=k*units();
                    hits[entry.first]={{w*(.5+panX)+k*a.x,h*(.5+panY)+k*a.y,k*a.z},h*scene.zoom*scene.objects.back().radius};
                }
            }
            for(const auto& bond:bonds)if(preset.bond&&sites.count(bond.first)&&sites.count(bond.second)){
                auto a=sites.at(bond.first),b=sites.at(bond.second);
                Site mid={(a.x+b.x)/2,(a.y+b.y)/2,(a.z+b.z)/2,0};
                if(style>=14){
                    int count=style==16&&orders.count(bond)?orders.at(bond):1;
                    paperBond(scene,position(a),position(b),unit,style,count);
                }else for(const auto& end:{a,b})scene.objects.push_back({position(end),position(mid),unit*preset.bond*.64f,modelColor(end.element),true});
            }
            if(fast){draft.draw(scene);showDraft=true;draft.blit(dc,w,h);markers(dc);displayOverlay(dc,w,h);return;}
            if(!(scene==surface.latest)){
                auto temp=scene;double ratio=std::min(1.,previewLimit()/std::max(scene.w,scene.h));
                temp.w=std::max(1,int(temp.w*ratio));temp.h=std::max(1,int(temp.h*ratio));
                draft.draw(temp);showDraft=true;
            }
            surface.request(std::move(scene));if(!dc)return;
            if(showDraft&&surface.shown!=surface.serial){draft.blit(dc,w,h);markers(dc);displayOverlay(dc,w,h);return;}
            showDraft=false;surface.blit(dc,w,h);
        }
        if(!dc){surface.latest.objects.clear();return;}
        if(sites.empty()||surface.frame.dib.empty()){
            HBRUSH brush=CreateSolidBrush(preset.bg);RECT area={0,0,w,h};FillRect(dc,&area,brush);DeleteObject(brush);
        }
        markers(dc);Graphics overlay(dc);
        if(!expansionError.empty()||!optimizationError.empty())elementpalette::Palette::label(overlay,expansionError.empty()?optimizationError:expansionError,RectF(8,h*.4f,w-16.f,60),15,Color(255,155,48,30),true,false);
        displayOverlay(dc,w,h);
    }
    struct ModelFormat{const wchar_t* label;const wchar_t* suffix;const wchar_t* pattern;const char* writer;};
    static const std::vector<ModelFormat>& modelFormats(){
        static const std::vector<ModelFormat> list={
            {L"Tripos MOL2 (*.mol2)",L"mol2",L"*.mol2","mol2"},
            {L"3D SDF (*.sdf; *.sd)",L"sdf",L"*.sdf;*.sd","sdf"},
            {L"MDL MOL (*.mol; *.mdl)",L"mol",L"*.mol;*.mdl","mol"},
            {L"MDL V3000 (*.mol; *.v3k)",L"mol",L"*.mol;*.v3k","v3000"},
            {L"PDB (*.pdb; *.ent)",L"pdb",L"*.pdb;*.ent","pdb"},
            {L"XYZ (*.xyz)",L"xyz",L"*.xyz","xyz"},
            {L"CIF (*.cif)",L"cif",L"*.cif","cif"},
            {L"PDBx/mmCIF (*.mmcif; *.mcif)",L"mmcif",L"*.mmcif;*.mcif","mmcif"},
            {L"Chemical Markup Language (*.cml)",L"cml",L"*.cml","cml"},
            {L"Gaussian Cartesian (*.gjf; *.com)",L"gjf",L"*.gjf;*.com","gjf"},
            {L"CombiChem TPL (*.tpl)",L"tpl",L"*.tpl","tpl"}};
        return list;
    }
    static bool matchesFormat(const ModelFormat& fmt,const std::wstring& ext){
        return (std::wstring(fmt.pattern)+L";").find(L"*."+ext+L";")!=std::wstring::npos;
    }
    static const ModelFormat* formatFor(std::wstring ext,size_t preferred=0){
        for(auto& ch:ext)ch=towlower(ch);
        auto& items=modelFormats();
        if(preferred<items.size()&&matchesFormat(items[preferred],ext))return &items[preferred];
        for(const auto& f:items)if(matchesFormat(f,ext))return &f;
        return nullptr;
    }
    static UINT_PTR CALLBACK modelSaveHook(HWND dialog,UINT msg,WPARAM,LPARAM detail){
        if(msg==WM_NOTIFY){
            auto note=(OFNOTIFYW*)detail;
            if(note->hdr.code!=CDN_TYPECHANGE)return 0;
            DWORD i=note->lpOFN->nFilterIndex;
            if(i&&i<=modelFormats().size())
                SendMessageW(GetParent(dialog),CDM_SETDEFEXT,0,(LPARAM)modelFormats()[i-1].suffix);
        }
        return 0;
    }
    std::wstring savedModelPath;
    size_t savedFormat=0;
    bool writeModel(const std::wstring& path,const ModelFormat& format){
        updateGroups();
        if(!expansionError.empty()){studio_i18n::messageBox(hwnd,W(expansionError).c_str(),L"导出模型",MB_OK);return false;}
        std::ostringstream xml;
        auto result=persistence::writeCdxml(modelDocument(true),xml);
        std::string bytes;
        if(result.ok()&&!chemservice::run(hwnd,xml.str(),"text/xml","text/plain",std::string("export3d;")+format.writer,&bytes))
            result=Error(ErrorCode::ParseError,bytes);
        if(result.ok())result=persistence::writeFileAtomic(U(path),bytes);
        if(!result.ok())studio_i18n::messageBox(hwnd,W(result.message).c_str(),L"导出模型",MB_OK|MB_ICONERROR);
        return result.ok();
    }
    bool saveModel(bool saveAs){
        auto& formats=modelFormats();
        if(!saveAs&&!savedModelPath.empty())return writeModel(savedModelPath,formats[savedFormat]);
        wchar_t path[32768]={};
        if(!savedModelPath.empty()){
            auto suggested=savedModelPath.substr(0,savedModelPath.find_last_of(L'.'))+L"."+formats.front().suffix;
            if(suggested.size()<sizeof(path)/sizeof(*path))wcscpy(path,suggested.c_str());
        }
        std::wstring filters;
        for(const auto& fmt:formats){filters+=fmt.label;filters.push_back(0);filters+=fmt.pattern;filters.push_back(0);}
        filters.push_back(0);
        OPENFILENAMEW of={};of.lStructSize=sizeof(of);of.hwndOwner=hwnd;
        of.lpstrFile=path;of.nMaxFile=32768;of.lpstrFilter=filters.c_str();of.nFilterIndex=1;
        of.lpstrDefExt=formats.front().suffix;of.lpfnHook=modelSaveHook;
        of.Flags=OFN_OVERWRITEPROMPT|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;
        if(!studio_i18n::saveFileName(&of))return false;
        std::wstring dest=path;auto dot=dest.find_last_of(L'.'),slash=dest.find_last_of(L"\\/");
        auto fmt=dot==std::wstring::npos||(slash!=std::wstring::npos&&dot<slash)?nullptr:formatFor(dest.substr(dot+1),of.nFilterIndex-1);
        if(!fmt){studio_i18n::messageBox(hwnd,L"请选择支持的模型格式。",L"导出模型",MB_OK);return false;}
        if(!writeModel(dest,*fmt))return false;
        savedModelPath=dest;savedFormat=size_t(fmt-formats.data());
        return true;
    }
    void savePng(){
        syncScene();UpdateWindow(hwnd);
        if(surface.latest.objects.empty())return;
        wchar_t file[MAX_PATH]=L"模型.png";OPENFILENAMEW of={};of.lStructSize=sizeof(of);of.hwndOwner=hwnd;of.lpstrFile=file;of.nMaxFile=MAX_PATH;of.lpstrFilter=L"PNG\\0*.png\\0\\0";of.lpstrDefExt=L"png";of.Flags=OFN_OVERWRITEPROMPT;
        if(!GetSaveFileNameW(&of))return;
        if(!png(file))MessageBoxW(hwnd,L"无法保存 PNG",L"导出",MB_OK);
    }
    bool png(const wchar_t* file){
        syncScene();auto scene=surface.latest;if(!scene.w||!scene.h||scene.objects.empty())return false;
        double factor=4096./std::max(scene.w,scene.h);
        scene.w=int(scene.w*factor+.5);scene.h=int(scene.h*factor+.5);scene.samples=12;scene.ao=occlusion;
        auto frame=modelray::render(scene);int stride=(frame.w*3+3)&~3;
        Gdiplus::Bitmap image(frame.w,frame.h,-stride,PixelFormat24bppRGB,frame.dib.data()+stride*(frame.h-1));
        CLSID encoder;CLSIDFromString(L"{557CF406-1A04-11D3-9A73-0000F81EF32E}",&encoder);
        return image.Save(file,&encoder,nullptr)==Gdiplus::Ok;
    }
    static const wchar_t* materialLabel(int index){
        static const wchar_t* names[]={L"经典",L"亮面",L"硬塑料",L"哑光",L"拉丝金属",L"柔光金属",L"钢",L"清透玻璃",L"磨砂玻璃",L"透明",L"半透明",L"描边",L"亮面描边",L"插画",L"柔亮",L"粉笔",L"镜面铬",L"缎光"};
        return names[index];
    }
#include "model_settings.hpp"
#include "model_geometry.hpp"
#include "model_toolstrip.hpp"
    struct GraphFrame{Graph graph;State geometry;std::vector<State> undo,redo;};
    std::vector<GraphFrame> backGraphs,forwardGraphs;
    void syncGraph(int dir){
        auto graph=atomGraph(*doc);
        if(!observed){observed=true;previousGraph=std::move(graph);return;}
        if(graph==previousGraph){
            if(dir)cancelOptimization();
            else if(!pendingAtoms.empty())scheduleOptimization();
            return;
        }
        auto affected=pendingAtoms;
        cancelOptimization();optimizationError.clear();
        auto& src=dir<0?backGraphs:forwardGraphs;
        auto& dest=dir<0?forwardGraphs:backGraphs;
        if(!dir)forwardGraphs.clear();
        if(dest.size()>=32)dest.erase(dest.begin());
        dest.push_back({previousGraph,state(),std::move(past),std::move(future)});
        past.clear();future.clear();extra.clear();picks.clear();moving.clear();measuredAtoms.clear();hits.clear();locked=false;
        if(dir&&!src.empty()&&src.back().graph==graph){
            auto frame=std::move(src.back());src.pop_back();
            offsets.swap(frame.geometry.xy);depth.swap(frame.geometry.z);
            past.swap(frame.undo);future.swap(frame.redo);
            if(hydrogens)extra.swap(frame.geometry.hs);
        }else{
            for(auto& old:previousGraph)if(!graph.count(old.first)){
                offsets.erase(old.first);depth.erase(old.first);affected.erase(old.first);
            }
            for(auto& item:graph)if(!previousGraph.count(item.first)||previousGraph.at(item.first)!=item.second)
                affected.insert(item.first);
            // Expand only along bonds, including both sides of a broken bond.
            std::vector<ObjectId> queue(affected.begin(),affected.end());
            for(size_t i=0;i<queue.size();++i)for(auto bid:doc->incidentBonds(queue[i])){
                auto b=doc->bonds().alive(bid);
                auto other=b->beginAtom==queue[i]?b->endAtom:b->beginAtom;
                if(affected.insert(other).second)queue.push_back(other);
            }
            if(!affected.empty()){scheduleOptimization();pendingAtoms.swap(affected);}
        }
        previousGraph=std::move(graph);
        if(hydrogens&&extra.empty()&&!optimizeAfter){hydrogens=false;toggleH();}
        updateGeo();
    }
    void showStyles(){
        if(!palette)palette=CreateDialogParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(871),GetAncestor(hwnd,GA_ROOT),styles,(LPARAM)this);
        ShowWindow(palette,SW_SHOW);SetForegroundWindow(palette);
    }
    static LRESULT CALLBACK proc(HWND h,UINT msg,WPARAM w,LPARAM l){
        if(msg==WM_NCCREATE)SetWindowLongPtrW(h,GWLP_USERDATA,LONG_PTR(((CREATESTRUCTW*)l)->lpCreateParams));
        auto self=(ModelPanel*)GetWindowLongPtrW(h,GWLP_USERDATA);if(!self)return DefWindowProcW(h,msg,w,l);
        switch(msg){
        case WM_CREATE:SetTimer(h,1,16,nullptr);return 0;
        case WM_TIMER:if(w==3){self->advanceOptimization();return 0;}if(self->palette&&!IsWindowVisible(h))DestroyWindow(self->palette);if(w==2){KillTimer(h,2);self->fast=false;InvalidateRect(h,nullptr,FALSE);return 0;}if(!self->fast&&self->surface.readFrame())InvalidateRect(h,nullptr,FALSE);return 0;
        case WM_DESTROY:if(self->viewBar){DestroyWindow(self->viewBar);self->viewBar=nullptr;}self->cancelOptimization();self->releaseBuffer();if(self->editor)DestroyWindow(self->editor);if(self->palette)DestroyWindow(self->palette);KillTimer(h,1);return 0;
        case WM_ERASEBKGND:return 1;
        case WM_PAINT:{PAINTSTRUCT ps;auto dc=BeginPaint(h,&ps);RECT r;GetClientRect(h,&r);self->present(dc,r.right,r.bottom);EndPaint(h,&ps);return 0;}
        case WM_RBUTTONUP:return 0;
        case WM_KEYDOWN:case WM_CHAR:
            if(msg==WM_KEYDOWN&&(w==VK_RETURN||w==VK_ESCAPE||w==VK_SPACE)&&
               (self->interaction=="modelSingle"||self->interaction=="modelChain")){
                self->endDrag(w!=VK_ESCAPE);if(GetCapture()==h)ReleaseCapture();
                if(self->exitMove)self->exitMove();return 0;
            }
            if(msg==WM_KEYDOWN&&w==VK_ESCAPE&&GetCapture()==h){ReleaseCapture();return 0;}
            if(self->geoDrag)return 0;
            if((self->editAllowed||self->interaction=="modelBox"||self->interaction=="modelDraw")&&self->editKey){self->editKey(msg,w,l);return 0;}break;
        case WM_LBUTTONDBLCLK:self->locked=false;
            self->q0=1;self->qx=self->qy=self->qz=0;self->yaw=.35;self->pitch=.25;self->zoom=1;self->panX=self->panY=0;
            self->fast=true;SetTimer(h,2,120,nullptr);InvalidateRect(h,nullptr,FALSE);UpdateWindow(h);return 0;
        case WM_MBUTTONDOWN:case WM_LBUTTONDOWN:
            self->panning=msg==WM_MBUTTONDOWN||(w&MK_CONTROL)||self->interaction=="modelPan";
            self->panPickPending=msg==WM_LBUTTONDOWN&&!(w&MK_CONTROL)&&self->interaction=="modelPan";
            self->last={GET_X_LPARAM(l),GET_Y_LPARAM(l)};
            SetFocus(h);self->anchor=self->cursor=self->last;
            if(!self->panning){
                if(self->interaction=="modelDraw"&&self->drawingTool&&self->drawingTool())self->drawing=true;
                else if(self->interaction=="modelBox")self->boxing=true;
                else if((self->editor||self->interaction=="modelSingle"||self->interaction=="modelChain")&&self->hitGeo(self->last))return 0;
            }
            SetCapture(h);return 0;
        case WM_MOUSEMOVE:self->cursor={GET_X_LPARAM(l),GET_Y_LPARAM(l)};if(GetCapture()==h){
            if(self->boxing||self->drawing){InvalidateRect(h,nullptr,FALSE);return 0;}
            POINT p={GET_X_LPARAM(l),GET_Y_LPARAM(l)};
            if(self->panPickPending){
                if(!self->beyondDrag(p))return 0;
                self->panPickPending=false;
            }
            int dx=p.x-self->last.x,dy=p.y-self->last.y;if(!dx&&!dy)return 0;
            RECT r;GetClientRect(h,&r);if(!r.right||!r.bottom)return 0;
            if(self->geoDrag)self->dragGeo(dx,dy,(w&MK_SHIFT)!=0);else if(self->panning){self->panX+=double(dx)/r.right;self->panY+=double(dy)/r.bottom;}
            else{double rate=6.28/std::max(280L,std::min(r.right,r.bottom));
                if(GetKeyState('Z')<0)self->rotate(0,0,dx*rate);
                else self->rotate(GetKeyState('Y')<0?0:-dy*rate,GetKeyState('X')<0?0:dx*rate,0);}
            self->last=p;self->fast=true;KillTimer(h,2);InvalidateRect(h,nullptr,FALSE);UpdateWindow(h);
        }return 0;
        case WM_CAPTURECHANGED:self->panPickPending=self->boxing=self->drawing=false;self->endDrag(false);self->fast=false;InvalidateRect(h,nullptr,FALSE);return 0;
        case WM_MBUTTONUP:case WM_LBUTTONUP:{
            self->endDrag(true);auto draw=self->drawing;POINT pt={GET_X_LPARAM(l),GET_Y_LPARAM(l)};
            if(self->boxing){
                self->moving.clear();self->picks.clear();
                for(auto& hit:self->hits){auto p=hit.second.screen;
                    if(p.x>=std::min(pt.x,self->anchor.x)&&p.x<=std::max(pt.x,self->anchor.x)&&p.y>=std::min(pt.y,self->anchor.y)&&p.y<=std::max(pt.y,self->anchor.y))self->moving.insert(hit.first);}
                if(!self->moving.empty())self->picks={*self->moving.begin()};
            }
            if(GetCapture()==h&&self->panning&&(pt.x!=self->last.x||pt.y!=self->last.y))
                SendMessageW(h,WM_MOUSEMOVE,w,l);
            bool clickSelect=self->panPickPending||(!self->panning&&self->interaction=="modelRotate");
            if(GetCapture()==h&&msg==WM_LBUTTONUP&&clickSelect&&!self->editor&&!self->beyondDrag(pt))
                self->selectMeasurement(self->anchor);
            if(GetCapture()==h)ReleaseCapture();
            if(draw&&self->drawGesture)self->drawGesture(self->anchor,pt);
            InvalidateRect(h,nullptr,FALSE);return 0;}
        case WM_MOUSEWHEEL:{
            RECT r;GetClientRect(h,&r);if(!r.right||!r.bottom)return 0;
            POINT p={GET_X_LPARAM(l),GET_Y_LPARAM(l)};ScreenToClient(h,&p);
            double next=std::max(.2,std::min(8.,self->zoom*pow(1.12,GET_WHEEL_DELTA_WPARAM(w)/120.)));
            double factor=next/self->zoom;
            self->panX+=(double(p.x)/r.right-.5-self->panX)*(1-factor);
            self->panY+=(double(p.y)/r.bottom-.5-self->panY)*(1-factor);
            self->zoom=next;self->fast=true;if(GetCapture()!=h)SetTimer(h,2,140,nullptr);
            InvalidateRect(h,nullptr,FALSE);UpdateWindow(h);return 0;
        }
        }return DefWindowProcW(h,msg,w,l);
    }
    void create(HWND parent,Document& document){source2D=doc=&document;loadDisplaySettings();updateGroups();WNDCLASSW wc={};wc.style=CS_DBLCLKS;wc.lpfnWndProc=proc;wc.hInstance=GetModuleHandleW(nullptr);wc.hCursor=LoadCursorW(nullptr,MAKEINTRESOURCEW(32512));wc.lpszClassName=L"MoleculeStudioModelPanel";RegisterClassW(&wc);hwnd=CreateWindowW(wc.lpszClassName,L"3D",WS_CHILD|WS_VISIBLE,0,0,1,1,parent,nullptr,wc.hInstance,this);createViewBar(parent);}
};
