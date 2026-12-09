#pragma once
#include "tautomer_picker.hpp"
inline const char* inspectionCommand(int id){
    static const char* operations[]={"inspect-stereo","inspect-equivalent","inspect-tautomer","enumerate-sdf","generate-tautomer","enumerate-drawing"};
    return id>=8201&&id<=8206?operations[id-8201]:"";
}
inline HMENU inspectionMenu(){
    HMENU menu=CreatePopupMenu();
    studio_i18n::appendMenu(menu,MF_STRING,8201,L"检查立体化学…");
    studio_i18n::appendMenu(menu,MF_STRING,8202,L"选择对称等价原子或键");
    studio_i18n::appendMenu(menu,MF_STRING,8205,L"生成互变异构体并点击插入");
    studio_i18n::appendMenu(menu,MF_STRING,8203,L"高亮互变异构区域…");
    studio_i18n::appendMenu(menu,MF_SEPARATOR,0,nullptr);
    studio_i18n::appendMenu(menu,MF_STRING,8206,L"在旁边生成枚举产物…");
    studio_i18n::appendMenu(menu,MF_STRING,8204,L"枚举取代基并导出 SDF…");
    return menu;
}
inline bool isEnumerationLabel(const std::string& name){
    return !name.empty()&&name[0]=='R'&&name.find_first_not_of("0123456789",1)==std::string::npos;
}
inline bool enumerationSites(HWND owner,const Document& doc,Document& subset,const std::map<ObjectRef,ObjectRef>& mapping,ObjectId inputSite,const std::string& inputChoices){
    namespace q=r62::templates_queries;
    std::map<std::string,std::string> choices;
    std::map<ObjectRef,std::string> sites;
    for(auto& pair:mapping){
        auto ref=pair.first;if(ref.kind!=ObjectKind::Atom)continue;
        int freeSites=0;
        if(q::readFreeSiteCount(doc,ref.id,&freeSites))throw std::runtime_error("自由位点没有有限候选，请先定义取代基");
        auto label=doc.atomLabel(ref.id);
        auto key=label=="R"?"R_"+std::to_string(ref.id):label;
        std::vector<std::string> values;
        q::ElementList list;q::AlternativeGroup group;
        if(ref.id==inputSite&&!inputChoices.empty()){
            key="Site_"+std::to_string(ref.id);choices[key]=inputChoices;
        }else if(const auto* saved=doc.extensions(ref).findValue("pst.attr.MoleculeStudioCandidates")){
            key="Site_"+std::to_string(ref.id);choices[key]=*saved;
        }else if(q::readElementList(doc,ref.id,&list)){
            if(list.negated)throw std::runtime_error("排除型元素列表无法有限枚举");
            key="Site_"+std::to_string(ref.id);
            for(int z:list.elements)values.push_back("element:"+std::string(elementSymbol(z)));
            if(list.hasDeuterium)values.push_back("D");
            if(list.hasTritium)values.push_back("T");
        }else if(const auto* raw=doc.extensions(ref).findValue("pst.attr.ElementList")){
            // Standard CDXML stores atomic numbers. The native query tool uses a separate extension.
            key="Site_"+std::to_string(ref.id);
            std::istringstream numbers(*raw);std::string token;
            while(numbers>>token){
                if(token=="NOT")throw std::runtime_error("排除型元素列表无法有限枚举");
                if(token.find_first_not_of("0123456789")!=std::string::npos)throw std::runtime_error("无效的元素列表："+*raw);
                int z=std::stoi(token);
                if(z<1||z>118)throw std::runtime_error("无效的元素序号："+token);
                values.push_back("element:"+std::string(elementSymbol(z)));
            }
            if(values.empty())throw std::runtime_error("元素列表为空");
        }else if(q::readAlternativeGroup(doc,ref,&group)){
            key=group.name.empty()?"Site_"+std::to_string(ref.id):group.name;
            for(const auto& frag:group.fragments){
                const auto* entry=q::builtinRegistry().find(frag.templateId);
                if(!entry||entry->anchors.size()!=1)throw std::runtime_error("候选模板需要单一连接点");
                auto ab=entry->meta.find("abbreviation");
                if(ab==entry->meta.end()||!nickdata::find(ab->second))throw std::runtime_error("候选模板缺少可导出的基团定义："+entry->name);
                values.push_back("group:"+ab->second);
            }
        }else if(!isEnumerationLabel(label)){
            std::vector<std::string> tokens;std::string unknown,encoded,caption;
            if(!enumchoices::split(W(label),tokens,unknown)||tokens.size()<2)continue;
            if(!enumchoices::resolve(owner,tokens,encoded,caption))return false;
            key="Site_"+std::to_string(ref.id);choices[key]=encoded;
        }
        sites[pair.second]=key;
        if(!values.empty()){
            std::string joined;for(auto& v:values){if(!joined.empty())joined+=",";joined+=v;}
            auto old=choices.find(key);
            if(old!=choices.end()&&old->second!=joined)throw std::runtime_error("同名位点定义不一致："+key);
            choices[key]=joined;
        }
    }
    if(sites.empty())throw std::runtime_error("请在母核键端输入 R1、R2，或选中带元素列表的母核");
    for(auto& site:sites){
        auto& values=choices[site.second];
        while(values.empty()){
            std::string input,unknown,caption;std::vector<std::string> tokens;
            if(!ChemistryDialog::show(owner,false,&input,W("请输入 "+site.second+" 的候选取代基")))return false;
            if(!enumchoices::split(W(input),tokens,unknown)){
                studio_i18n::messageBox(owner,W("未知取代基："+unknown).c_str(),L"取代基枚举",MB_OK|MB_ICONWARNING);
                continue;
            }
            if(!enumchoices::resolve(owner,tokens,values,caption))return false;
        }
        auto& bag=subset.extensions(site.first);
        bag.set("pst.attr.MoleculeStudioSiteName",site.second);
        bag.set("pst.attr.MoleculeStudioSiteChoices",values);
    }
    return true;
}
inline bool saveEnumeration(HWND owner,const std::string& sdf,int count){
    wchar_t filename[32768]=L"R-group-library.sdf";
    auto title=W("导出 "+std::to_string(count)+" 条结构记录");
    OPENFILENAMEW dialog={};dialog.lStructSize=sizeof(dialog);dialog.hwndOwner=owner;
    dialog.lpstrTitle=title.c_str();dialog.lpstrFile=filename;dialog.nMaxFile=32768;
    dialog.lpstrFilter=L"SDfile (*.sdf)\0*.sdf\0";dialog.lpstrDefExt=L"sdf";
    dialog.Flags=OFN_OVERWRITEPROMPT|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;
    if(!GetSaveFileNameW(&dialog))return false;
    GUID guid;CoCreateGuid(&guid);wchar_t suffix[64];StringFromGUID2(guid,suffix,64);
    std::wstring temporary=std::wstring(filename)+suffix+L".tmp";
    try{
        chemservice::write(temporary,sdf);
        if(!MoveFileExW(temporary.c_str(),filename,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))
            throw std::runtime_error("无法写入目标 SDF，请检查文件是否被占用");
    }catch(...){DeleteFileW(temporary.c_str());throw;}
    return true;
}
using InspectionRows=std::vector<std::pair<std::string,std::vector<ObjectRef>>>;
struct InspectionColor {const char* name;uint32_t rgba;};
inline const InspectionColor& inspectionColor(size_t number){
    static const InspectionColor palette[]={{"红",0xBB2844FF},{"蓝",0x205EB6FF},{"紫",0x763CA2FF},
        {"绿",0x177962FF},{"橙",0xA44B00FF},{"青",0x006D84FF}};
    return palette[(number-1)%(sizeof(palette)/sizeof(*palette))];
}
void App::appendInspectionMarks(render::OverlayScene& overlay){
    if(inspectionMarks.empty())return;
    if(inspectionSerial!=s.serial){inspectionMarks.clear();return;}
    const auto view=s.view();
    const double unit=view.deviceRadiusToDocument(scale);
    std::vector<Box> badges;
    for(const auto& mark:inspectionMarks){
        const auto ref=mark.target;
        const uint32_t color=mark.number?inspectionColor(mark.number).rgba:0x008548FF;
        Vec2 center,axis(1,0);
        double length=7*unit,halfWidth=7*unit;
        if(ref.kind==ObjectKind::Atom){
            const auto* atom=s.doc.atoms().alive(ref.id);if(!atom)continue;
            center=atom->position;
        }else{
            const auto* bond=s.doc.bonds().alive(ref.id);if(!bond)continue;
            auto a=s.doc.atoms().alive(bond->beginAtom),b=s.doc.atoms().alive(bond->endAtom);
            if(!a||!b)continue;
            const auto delta=b->position-a->position;
            const double span=std::hypot(delta.x,delta.y);if(span<1e-6)continue;
            center=(a->position+b->position)*.5;axis=delta*(1./span);
            length=std::max(4*unit,span*.33);halfWidth=5*unit;
        }
        const Vec2 across(-axis.y,axis.x);
        std::vector<Vec2> corners={center-axis*length-across*halfWidth,center+axis*length-across*halfWidth,
                                   center+axis*length+across*halfWidth,center-axis*length+across*halfWidth};
        auto add=[&](render::Primitive p,int order){
            p.layer=render::LayerId(render::layers::kGuide);p.z=order;
            if(p.kind!=render::PrimKind::Text)p.bounds=render::geom::computeBounds(p,unit);
            p.version=uint64_t(mark.number)*101+order+inspectionSerial;
            overlay.add(p);
        };
        auto shape=[&](const std::vector<Vec2>& points,uint32_t tint,double width,bool fill,int order){
            render::Primitive p;p.kind=fill?render::PrimKind::Polygon:render::PrimKind::Polyline;
            if(fill){render::Subpath contour;contour.points=points;contour.closed=true;p.subpaths.push_back(contour);}
            else p.points=points;
            p.style.fill=render::Paint(tint,fill);p.style.stroke=render::Paint(tint,!fill);p.style.strokeWidth=width;
            add(p,order);
        };
        if(!mark.number){
            std::vector<Vec2> path;
            if(ref.kind==ObjectKind::Atom){
                for(int i=0;i<=32;++i){
                    const double angle=i*6.283185307179586/32;
                    path.push_back(center+Vec2(std::cos(angle),std::sin(angle))*8.5*unit);
                }
            }else path={center-axis*length,center+axis*length};
            shape(path,0xFFFFFFFF,6*unit,false,150);
            shape(path,color,(ref.kind==ObjectKind::Atom?2.8:3.8)*unit,false,151);
            continue;
        }
        corners.push_back(corners.front());
        shape(corners,0xFFFFFFFF,4*unit,false,150);shape(corners,color,2*unit,false,151);
        Box frame(corners.front(),corners.front());for(auto pt:corners)frame.add(pt);
        const auto label=std::to_string(mark.number);
        double bw=(8*label.size()+9)*unit,bh=17*unit;
        Box badge;Vec2 start,end;
        for(int side=0;side<4;++side){
            const bool right=side%2==0,up=side<2;
            start=Vec2(right?frame.max.x:frame.min.x,up?frame.min.y:frame.max.y);
            end=start+Vec2((right?1:-1)*3*unit,(up?-1:1)*3*unit);
            badge=Box(Vec2(right?end.x:end.x-bw,up?end.y-bh:end.y),Vec2(right?end.x+bw:end.x,up?end.y:end.y+bh));
            bool crowded=false;
            for(const auto& other:badges)if(!(other.min.x>badge.max.x||other.max.x<badge.min.x||other.min.y>badge.max.y||other.max.y<badge.min.y)){crowded=true;break;}
            if(!crowded)for(const auto& atom:s.doc.atoms().records())if(atom.isAlive()&&atom.position.x>=badge.min.x-2*unit&&atom.position.x<=badge.max.x+2*unit&&atom.position.y>=badge.min.y-2*unit&&atom.position.y<=badge.max.y+2*unit){crowded=true;break;}
            if(!crowded){
                const Vec2 mid=(badge.min+badge.max)*.5;
                for(const auto& edge:s.doc.bonds().records()){
                    if(!edge.isAlive())continue;
                    auto a=s.doc.atoms().alive(edge.beginAtom),b=s.doc.atoms().alive(edge.endAtom);
                    if(!a||!b)continue;
                    const Vec2 d=b->position-a->position,v=mid-a->position;
                    const double len=d.x*d.x+d.y*d.y;
                    const double t=len?std::max(0.,std::min(1.,(v.x*d.x+v.y*d.y)/len)):0.;
                    const auto gap=a->position+d*t-mid;
                    if(std::abs(gap.x)<bw*.5+2*unit&&std::abs(gap.y)<bh*.5+2*unit){crowded=true;break;}
                }
            }
            if(!crowded)break;
        }
        badges.push_back(badge);shape({start,end},color,1.4*unit,false,152);
        shape({badge.min,Vec2(badge.max.x,badge.min.y),badge.max,Vec2(badge.min.x,badge.max.y)},color,0,true,153);
        // Stroke the badge digits in the same overlay pass as their backgrounds.
        static const std::vector<Vec2> digits[]={
            {{1,0},{5,0},{6,1.5},{6,8.5},{5,10},{1,10},{0,8.5},{0,1.5},{1,0}},
            {{.7,2.2},{3.5,0},{3.5,10}},
            {{0,2},{1.5,0},{4.5,0},{6,1.5},{6,3.5},{0,10},{6.3,10}},
            {{0,0},{6,0},{2.7,4.6},{4.8,4.6},{6,6},{6,8.2},{4.5,10},{1.4,10},{0,8.8}},
            {{5,10},{5,0},{0,6.8},{6.5,6.8}},
            {{6,0},{.7,0},{.3,4.6},{4.7,4.6},{6,6},{6,8.4},{4.5,10},{1.5,10},{0,8.8}},
            {{5.6,.2},{3.6,0},{1.3,1.7},{0,4.8},{0,8.4},{1.4,10},{4.5,10},{6,8.5},{6,6.1},{4.4,4.7},{1.6,4.7},{0,6}},
            {{0,0},{6,0},{2.2,10}},
            {{1.3,0},{4.7,0},{6,1.4},{6,3.2},{4.5,4.9},{1.5,4.9},{0,6.6},{0,8.5},{1.4,10},{4.6,10},{6,8.5},{6,6.6},{4.5,4.9},{1.5,4.9},{0,3.2},{0,1.4},{1.3,0}},
            {{.5,9.8},{2.7,10},{4.8,8.3},{6,5},{6,1.6},{4.6,0},{1.5,0},{0,1.5},{0,3.9},{1.6,5.3},{4.4,5.3},{6,4}}
        };
        for(size_t i=0;i<label.size();++i){
            const Vec2 origin=badge.min+Vec2((5.5+8*i)*unit,3.5*unit);
            std::vector<Vec2> strokes;
            for(auto point:digits[label[i]-'0'])strokes.push_back(origin+point*unit);
            shape(strokes,0xFFFFFFFF,1.6*unit,false,154);
        }
    }
}
struct InspectionResultsDialog {
    const wchar_t* title;
    const InspectionRows& rows;
    bool colored;
    POINT focus;
    static INT_PTR CALLBACK procedure(HWND dialog,UINT message,WPARAM w,LPARAM l){
        constexpr int listId=711;
        if(message==WM_INITDIALOG){
            const auto& data=*reinterpret_cast<const InspectionResultsDialog*>(l);
            SetWindowLongPtrW(dialog,DWLP_USER,l);
            studio_i18n::setWindowText(dialog,data.title);
            auto control=[&](const wchar_t* type,const wchar_t* label,DWORD style,int id,RECT rect){
                MapDialogRect(dialog,&rect);
                auto child=studio_i18n::createWindowEx(0,type,label,WS_CHILD|WS_VISIBLE|style,
                    rect.left,rect.top,rect.right-rect.left,rect.bottom-rect.top,dialog,
                    reinterpret_cast<HMENU>(INT_PTR(id)),GetModuleHandleW(nullptr),nullptr);
                SendMessageW(child,WM_SETFONT,WPARAM(GetStockObject(DEFAULT_GUI_FONT)),TRUE);
                return child;
            };
            if(data.colored){
                RECT owner,box;GetWindowRect(GetAncestor(GetParent(dialog),GA_ROOT),&owner);GetWindowRect(dialog,&box);
                MONITORINFO monitor={sizeof(MONITORINFO)};
                GetMonitorInfoW(MonitorFromPoint(data.focus,MONITOR_DEFAULTTONEAREST),&monitor);
                RECT area;if(!IntersectRect(&area,&owner,&monitor.rcWork))area=monitor.rcWork;
                const int gap=MulDiv(12,GetDpiForWindow(dialog),96),width=box.right-box.left,height=box.bottom-box.top;
                const int x=(data.focus.x-area.left>area.right-data.focus.x)?area.left+gap:area.right-width-gap;
                const int y=std::max<int>(area.top,std::min<int>(area.bottom-height,(area.top+area.bottom-height)/2));
                SetWindowPos(dialog,nullptr,std::max<int>(area.left,x),y,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
            }
            auto header=data.colored?L"按颜色和编号查看图上的位置，双击提示可单独定位。":
                L"找到 "+std::to_wstring(data.rows.size())+L" 项结果，选择要在画布上定位的项目。";
            control(L"STATIC",header.c_str(),0,0,{10,8,280,24});
            auto list=control(L"LISTBOX",L"",WS_BORDER|WS_TABSTOP|WS_VSCROLL|LBS_NOTIFY|LBS_NOINTEGRALHEIGHT|(data.colored?(LBS_OWNERDRAWFIXED|LBS_HASSTRINGS):0),listId,{10,26,280,121});
            if(data.colored)SendMessageW(list,LB_SETITEMHEIGHT,0,MulDiv(24,GetDpiForWindow(dialog),96));
            if(data.rows.size()>1)studio_i18n::sendMessage(list,LB_ADDSTRING,0,LPARAM(L"全部结果"));
            for(const auto& row:data.rows)studio_i18n::sendMessage(list,LB_ADDSTRING,0,LPARAM(W(row.first).c_str()));
            SendMessageW(list,LB_SETCURSEL,0,0);
            control(L"BUTTON",L"定位",WS_TABSTOP|BS_DEFPUSHBUTTON,IDOK,{162,130,218,148});
            control(L"BUTTON",L"取消",WS_TABSTOP,IDCANCEL,{224,130,280,148});
            SetFocus(list);
            return FALSE;
        }
        if(message==WM_DRAWITEM&&w==listId){
            auto item=reinterpret_cast<DRAWITEMSTRUCT*>(l);
            const auto* data=reinterpret_cast<const InspectionResultsDialog*>(GetWindowLongPtrW(dialog,DWLP_USER));
            if(!data||!data->colored||item->itemID==UINT(-1))return FALSE;
            const size_t number=item->itemID+(data->rows.size()==1?1:0);
            if(number>data->rows.size())return FALSE;
            const bool selected=(item->itemState&ODS_SELECTED)!=0;
            FillRect(item->hDC,&item->rcItem,GetSysColorBrush(selected?COLOR_HIGHLIGHT:COLOR_WINDOW));
            auto rect=item->rcItem;const int pad=MulDiv(6,GetDpiForWindow(dialog),96);rect.left+=pad;
            if(number){
                auto color=inspectionColor(number).rgba;
                RECT chip={rect.left,rect.top+pad/2,rect.left+pad*2,rect.bottom-pad/2};
                auto brush=CreateSolidBrush(RGB(color>>24,(color>>16)&255,(color>>8)&255));
                FillRect(item->hDC,&chip,brush);DeleteObject(brush);
            }
            rect.left+=pad*3;
            auto caption=number?W(data->rows[number-1].first):std::wstring(L"全部结果");
            const int saved=SaveDC(item->hDC);
            SetBkMode(item->hDC,TRANSPARENT);
            SetTextColor(item->hDC,GetSysColor(selected?COLOR_HIGHLIGHTTEXT:COLOR_WINDOWTEXT));
            DrawTextW(item->hDC,studio_i18n::tr(caption).c_str(),-1,&rect,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX);
            RestoreDC(item->hDC,saved);
            if(item->itemState&ODS_FOCUS)DrawFocusRect(item->hDC,&item->rcItem);
            return TRUE;
        }
        if(message==WM_COMMAND){
            const int id=LOWORD(w);
            if(id==IDOK||(id==listId&&HIWORD(w)==LBN_DBLCLK)){
                auto choice=SendDlgItemMessageW(dialog,listId,LB_GETCURSEL,0,0);
                if(choice!=LB_ERR)EndDialog(dialog,choice+1);
                return TRUE;
            }
            if(id==IDCANCEL){EndDialog(dialog,0);return TRUE;}
        }
        if(message==WM_CLOSE){EndDialog(dialog,0);return TRUE;}
        return FALSE;
    }
    int choose(HWND owner) const {
        struct {DLGTEMPLATE t;WORD menu,cls,title;} model={};
        model.t.style=WS_POPUP|WS_CAPTION|WS_SYSMENU|DS_MODALFRAME|(colored?0:DS_CENTER);
        model.t.cx=290;model.t.cy=157;
        const auto result=DialogBoxIndirectParamW(GetModuleHandleW(nullptr),&model.t,owner,procedure,LPARAM(this));
        if(result<0)throw std::runtime_error("无法打开结构检查结果窗口");
        return int(result);
    }
};
inline Vec2 enumerationOffset(Session& session,Box origin,Box products,double gap){
    const auto middle=(origin.min+origin.max)*.5,center=(products.min+products.max)*.5;
    const auto page=studioio::Page::get(session.doc);
    auto clear=[&](Vec2 offset){
        Box target(products.min+offset,products.max+offset);
        for(const auto& p:session.scene.primitives()){
            const auto& b=p.bounds;
            if(p.source.valid()&&!b.empty()&&target.min.x<b.max.x+gap*.35&&target.max.x>b.min.x-gap*.35&&
                target.min.y<b.max.y+gap*.35&&target.max.y>b.min.y-gap*.35)return false;
        }
        return true;
    };
    std::vector<Vec2> offsets={{origin.max.x+gap-products.min.x,middle.y-center.y},
        {middle.x-center.x,origin.max.y+gap-products.min.y},{origin.min.x-gap-products.max.x,middle.y-center.y},
        {middle.x-center.x,origin.min.y-gap-products.max.y}};
    for(auto offset:offsets)if(products.min.x+offset.x>=page.x&&products.min.y+offset.y>=page.y&&
        products.max.x+offset.x<=page.x+page.width*page.across&&products.max.y+offset.y<=page.y+page.height*page.down&&clear(offset))return offset;
    for(auto offset:offsets)if(clear(offset))return offset;
    return Vec2(origin.min.x-products.min.x,session.scene.bounds().max.y+gap-products.min.y);
}
void App::fragmentAnalysis(const std::string& requested,ObjectId inputSite,const std::string& inputChoices){
    std::string op=requested;
    if(bioPlacing)cancelBioPlacement();
    const bool equivalent=op=="inspect-equivalent",exporting=op=="enumerate-sdf",enumerating=exporting||op=="enumerate-drawing";
    const bool report=!enumerating&&op!="generate-tautomer";
    const wchar_t* title=equivalent?L"对称等价原子或键":enumerating?L"取代基枚举":(op=="inspect-tautomer"||op=="generate-tautomer")?L"互变异构区域":L"立体化学检查";
    const bool singleSeed=equivalent&&s.selected.size()==1&&
        (s.selected.front().kind==ObjectKind::Atom||s.selected.front().kind==ObjectKind::Bond);
    inspectionMarks.clear();InvalidateRect(canvas,nullptr,FALSE);
    bool showSummary=report,failed=false;
    try{
        auto refs=chemicalScope();if(refs.empty())throw std::runtime_error("请先绘制或选中一个分子");
        Session subset;std::map<ObjectRef,ObjectRef> mapping;
        subset.doc.setDefaultBondLength(s.doc.defaultBondLength());subset.doc.setDefaultLineWidth(s.doc.defaultLineWidth());
        subset.doc.setDefaultFont(s.doc.defaultFont());subset.doc.setDefaultTextSize(s.doc.defaultTextSize());
        for(const auto& field:s.doc.documentExtensions().entries())
            if(field.key.compare(0,13,"studio.style.")==0||field.key.compare(0,15,"studio.palette.")==0)
                subset.doc.documentExtensions().set(field.key,field.value);
        auto e=studioio::append(s.doc,subset.doc,refs,Vec2(),nullptr,&mapping);
        if(!e.ok())throw std::runtime_error(e.message);
        for(auto& pair:mapping){
            auto& bag=subset.doc.extensions(pair.second);
            bag.set("pst.attr.MoleculeStudioStereoOriginal",std::to_string(pair.first.id));
            if(singleSeed&&pair.first==s.selected.front())bag.set("pst.attr.MoleculeStudioInspectSeed","1");
        }
        if(op=="inspect-tautomer"&&!s.selected.empty()){
            std::set<ObjectRef> selected(s.selected.begin(),s.selected.end());
            bool atoms=true,bonds=true;size_t edgeCount=0;
            for(const auto& pair:mapping){
                if(pair.first.kind==ObjectKind::Atom&&!selected.count(pair.first))atoms=false;
                if(pair.first.kind==ObjectKind::Bond){++edgeCount;if(!selected.count(pair.first))bonds=false;}
            }
            if(atoms||(edgeCount>1&&bonds))op="generate-tautomer";
        }
        if(enumerating&&!enumerationSites(h,s.doc,subset.doc,mapping,inputSite,inputChoices))return;
        persistence::CdxmlWriteOptions options;options.mode=persistence::CdxmlExportMode::NewDocument;
        std::ostringstream xml;e=persistence::writeCdxml(subset.doc,xml,nullptr,nullptr,options);
        if(!e.ok())throw std::runtime_error(e.message);
        status="正在分析选中结构…（Esc 取消）";invalidate(false);UpdateWindow(h);
        std::string out;
        const bool placing=op=="generate-tautomer"||op=="enumerate-drawing";
        if(!chemservice::run(h,xml.str(),"text/xml",op=="enumerate-drawing"?"text/xml":exporting?"chemical/x-mdl-sdfile":"text/plain",op=="generate-tautomer"?"tautomer-list":op,&out))
            throw std::runtime_error(out);
        if(op=="generate-tautomer"){
            std::string drawing;
            if(!tautomerpicker::choose(h,xml.str(),out,drawing)){status="已取消互变异构体选择";invalidate();return;}
            out=std::move(drawing);
        }
        if(placing){
            auto result=std::make_shared<Session>();
            auto parsed=persistence::readCdxml(out,result->doc);
            if(!parsed.ok())throw std::runtime_error(parsed.message);
            if(result->doc.stats().aliveAtoms==0)throw std::runtime_error("未生成可编辑结构");
            std::ostringstream native;
            auto saved=integration::saveSafeNative(result->doc,native);
            if(!saved.ok())throw std::runtime_error(saved.message);
            result->refresh();
            if(!enumerating&&!publishOleClipboard(result->doc,native.str(),out))throw std::runtime_error("无法写入剪贴板，请重试");
            s.cancel();patternPlacing=ringPlacing=radicalPlacing=reagentPlacing=false;
            if(enumerating){
                subset.refresh();
                const auto origin=subset.scene.bounds(),box=result->scene.bounds();
                const double gap=std::max(8.,s.doc.defaultBondLength());
                const auto shift=enumerationOffset(s,origin,box,gap);
                auto created=std::make_shared<std::vector<ObjectRef>>();
                auto inserted=s.submit(Command("生成枚举产物",kInvalidateStructure|kInvalidateGeometry|kInvalidateAppearance,
                    [result,shift,created](CommandContext& ctx){
                        created->clear();auto e=studioio::append(result->doc,ctx.document,result->all(),shift,created.get());
                        return e.ok()?CommandResult::success():CommandResult::fail(e.code,e.message);
                    }),"生成枚举产物");
                if(!inserted.ok())throw std::runtime_error(inserted.message);
                s.activateCommand("chooseSelectionTool_Marquee");s.selected=*created;
                publishOleClipboard(result->doc,native.str(),out);
                status="枚举产物已生成在母核旁，可分别编辑";SetFocus(canvas);invalidate();return;
            }
            bioSource=result;customPlacement=true;bioPlacing=true;
            customPlacementName=enumerating?"取代基枚举产物":"互变异构体";
            status="已复制结构。点击画布放置，或按 Esc 后用 Ctrl+V 粘贴。";
            showSummary=false;SetFocus(canvas);updateCanvasCursor();
        }else if(exporting){
            size_t pos=0;int count=0;while((pos=out.find("$$$$",pos))!=std::string::npos){++count;pos+=4;}
            if(!count)throw std::runtime_error("未生成可导出的结构");
            status=saveEnumeration(h,out,count)?"已导出 "+std::to_string(count)+" 条 SDF 结构记录":"已取消导出";
        }else{
            InspectionRows rows;
            std::istringstream input(out);std::string line;
            while(std::getline(input,line)){
                auto tab=line.find('\t');if(tab==std::string::npos)continue;
                std::istringstream tokens(line.substr(tab+1));std::string token;std::vector<ObjectRef> hits;
                while(tokens>>token){
                    ObjectRef ref(token.front()=='b'?ObjectKind::Bond:ObjectKind::Atom,ObjectId(std::stoul(token.substr(1))));
                    if(namelink::aliveRef(s.doc,ref))hits.push_back(ref);
                }
                if(!hits.empty())rows.emplace_back(line.substr(0,tab),hits);
            }
            const bool stereo=op=="inspect-stereo";
            std::vector<InspectionMark> marks;
            if(stereo&&!rows.empty()){
                for(size_t i=0;i<rows.size();++i){
                    auto& row=rows[i];const size_t number=i+1;
                    marks.push_back({number,row.second.front()});
                    auto cut=row.first.rfind(" · ");
                    if(cut!=std::string::npos)row.first.erase(cut);
                    row.first=std::to_string(number)+" "+inspectionColor(number).name+"框 · "+row.first;
                }
                inspectionSerial=s.serial;inspectionMarks=marks;invalidate();UpdateWindow(canvas);
            }
            if(rows.empty())status=op=="inspect-stereo"?"检查完成。未发现需要核对的四面体构型、双键 E/Z 或楔键标记。":op=="inspect-tautomer"?"未发现可定位的互变异构区域":"检查完成。在当前分子中未找到成组的对称等价位点。";
            else{
                int pick=1;
                if(rows.size()>1||stereo){
                    POINT focus={};
                    if(stereo){
                        const auto first=marks.front().target;
                        const auto firstAtom=first.kind==ObjectKind::Atom?first.id:s.doc.bonds().alive(first.id)->beginAtom;
                        const auto origin=s.doc.atoms().alive(firstAtom)->position;
                        Box region(origin,origin);
                        for(auto mark:marks){
                            if(mark.target.kind==ObjectKind::Atom)region.add(s.doc.atoms().alive(mark.target.id)->position);
                            else if(auto edge=s.doc.bonds().alive(mark.target.id)){
                                region.add(s.doc.atoms().alive(edge->beginAtom)->position);
                                region.add(s.doc.atoms().alive(edge->endAtom)->position);
                            }
                        }
                        const auto center=s.view().toDevice((region.min+region.max)*.5);
                        focus.x=LONG(center.x);focus.y=LONG(center.y);ClientToScreen(canvas,&focus);
                    }
                    InspectionResultsDialog results={title,rows,stereo,focus};
                    pick=results.choose(h);
                    showSummary=false;
                }
                if(stereo&&pick!=1){
                    inspectionMarks.clear();if(pick>=2)inspectionMarks.push_back(marks.at(pick-2));
                }
                if(pick){
                    std::set<ObjectRef> hits;
                    for(size_t i=0;i<rows.size();++i)if(pick==1||int(i)+2==pick)hits.insert(rows[i].second.begin(),rows[i].second.end());
                    s.selected.assign(hits.begin(),hits.end());
                    status=(rows.size()==1?rows.front().first:pick==1?"全部 "+std::to_string(rows.size())+" 项":rows[pick-2].first)+" · 已选中 "+std::to_string(hits.size())+" 个对象";
                    if(equivalent&&singleSeed){
                        const bool atom=s.selected.front().kind==ObjectKind::Atom;
                        std::string kind=atom?"原子":"键";
                        status=hits.size()>1?"已选中 "+std::to_string(hits.size())+" 个对称等价的"+kind+"（含起点）。":
                            "检查完成。所选"+kind+"在该分子中没有其他对称等价的"+kind+"。";
                    }
                    if(equivalent||op=="inspect-tautomer"){
                        inspectionSerial=s.serial;
                        for(const auto& hit:hits)inspectionMarks.push_back({0,hit});
                    }
                    updateInfo();
                }else status="已取消定位";
            }
        }
    }catch(const std::exception& ex){
        status=ex.what();failed=true;showSummary=true;
    }
    invalidate();
    if(showSummary){
        UpdateWindow(canvas);
        studio_i18n::messageBox(h,W(status).c_str(),title,MB_OK|(failed?MB_ICONWARNING:MB_ICONINFORMATION));
    }
}
