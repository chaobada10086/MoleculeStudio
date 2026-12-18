#pragma once
#include "app_paths.hpp"
namespace contextmenu {
enum Scope { Selection, Blank, Electron, Valence, Table, TableEditor, Tlc, TlcEditor };
constexpr UINT convertTableStyle=11;
constexpr UINT selectionPaste=15;
constexpr UINT structureToCas=188;
constexpr UINT structureToNameZh=208;
struct Option { Scope scope; int command; const wchar_t* key; const wchar_t* category; const wchar_t* caption; bool initiallyVisible; };
inline const std::vector<Option>& options(){
    static const std::vector<Option> rows={
        {Selection,1,L"menu.copy",L"编辑",L"复制",true},
        {Selection,2,L"menu.cut",L"编辑",L"剪切",true},
        {Selection,3,L"menu.delete",L"编辑",L"删除",true},
        {Selection,8,L"menu.copyPng",L"导出与标识符",L"复制为 PNG",true},
        {Selection,7,L"menu.tidyText",L"编辑",L"文字整理",true},
        {Selection,12,L"menu.untidyText",L"编辑",L"撤销文字整理",true},
        {Selection,4,L"menu.clean",L"结构编辑",L"整理结构",true},
        {Selection,181,L"menu.clean3d",L"结构编辑",L"3D 结构整理",true},
        {Selection,9,L"menu.expand",L"结构编辑",L"展开官能团 / 化合物",true},
        {Selection,10,L"menu.collapse",L"结构编辑",L"收起官能团 / 化合物",true},
        {Selection,11,L"contextMass",L"性质与命名",L"分子式 / 分子量…",false},
        {Selection,185,L"contextSmiles",L"导出与标识符",L"结构转 SMILES",true},
        {Selection,structureToCas,L"menu.structureToCas",L"导出与标识符",L"结构式转 CAS 号",true},
        {Selection,5,L"menu.nmr",L"性质与命名",L"预测核磁…",true},
        {Selection,6,L"menu.name",L"性质与命名",L"结构转命名",true},
        {Selection,13,L"menu.branch",L"结构编辑",L"换向",true},
        {Selection,14,L"menu.stereo",L"立体化学",L"标注构型",true},
        {Selection,186,L"menu.hideStereo",L"立体化学",L"收起构型标注",true},
        {Selection,187,L"menu.rename",L"性质与命名",L"重新命名",true},
        {Selection,184,L"menu.ignoreName",L"性质与命名",L"忽略本次结构变动",true},
        {Selection,183,L"menu.expandRepeat",L"结构编辑",L"展开重复结构",true},
        {Selection,182,L"menu.editRepeat",L"结构编辑",L"修改重复次数…",true},
        {Selection,80,L"menu.cycle",L"反应",L"添加催化循环路径…",true},
        {Blank,1,L"menu.paste",L"编辑",L"粘贴",true},
        {Selection,79,L"menu.projections",L"转换立体投影",L"转换立体投影",true},
        {Selection,70,L"menu.fischer",L"转换立体投影",L"费歇尔投影",true},
        {Selection,71,L"menu.sawA",L"转换立体投影",L"锯架式 · 交叉",true},
        {Selection,72,L"menu.sawB",L"转换立体投影",L"锯架式 · 重叠",true},
        {Selection,73,L"menu.newmanA",L"转换立体投影",L"纽曼投影 · 交叉",true},
        {Selection,74,L"menu.newmanB",L"转换立体投影",L"纽曼投影 · 重叠",true},
        {Selection,2963,L"menu.editFlow",L"多头流程图",L"调整箭头数量…",true},
        {Selection,2962,L"menu.deleteFlow",L"多头流程图",L"删除此分支",true},
        {Selection,2961,L"menu.appendFlow",L"多头流程图",L"追加分支箭头",true},
        {Selection,48,L"menu.copyCenter",L"弧形箭头",L"复制圆心",true},
        {Selection,49,L"menu.pasteCenter",L"弧形箭头",L"粘贴圆心",true},
        {Selection,50,L"menu.copyRadius",L"弧形箭头",L"复制半径",true},
        {Selection,51,L"menu.pasteRadius",L"弧形箭头",L"粘贴半径",true},
        {Selection,40,L"menu.copyBend",L"弧形箭头",L"复制弧度",true},
        {Selection,41,L"menu.pasteBend",L"弧形箭头",L"粘贴弧度",true},
        {Selection,44,L"menu.copyCurvature",L"弧形箭头",L"复制曲率",true},
        {Selection,45,L"menu.pasteCurvature",L"弧形箭头",L"粘贴曲率",true},
        {Selection,52,L"menu.copyStart",L"弧形箭头",L"复制起始角度",true},
        {Selection,53,L"menu.pasteStart",L"弧形箭头",L"粘贴起始角度",true},
        {Selection,42,L"menu.lockBend",L"弧形箭头",L"锁定此弧度",true},
        {Selection,43,L"menu.unlockBend",L"弧形箭头",L"解锁弧度",true},
        {Selection,46,L"menu.lockCurve",L"弧形箭头",L"锁定此曲率",true},
        {Selection,47,L"menu.unlockCurve",L"弧形箭头",L"解锁曲率",true},
        {Electron,1,L"menu.removePair",L"电子状态",L"删除孤电子对并补氢",true},
        {Electron,2,L"menu.removeRadical",L"电子状态",L"删除自由基或卡宾并补氢",true},
        {Electron,3,L"menu.removeCharge",L"电子状态",L"删除电荷并补氢",true},
        {Valence,1,L"menu.ignoreValence",L"电子状态",L"忽略此原子的价态错误",true},
        {Valence,2,L"menu.checkValence",L"电子状态",L"恢复此原子的价态检查",true},
        {Table,1,L"menu.Table.1",L"表格",L"上方插入行",true},
        {Table,2,L"menu.Table.2",L"表格",L"下方插入行",true},
        {Table,3,L"menu.Table.3",L"表格",L"删除行",true},
        {Table,4,L"menu.Table.4",L"表格",L"左侧插入列",true},
        {Table,5,L"menu.Table.5",L"表格",L"右侧插入列",true},
        {Table,6,L"menu.Table.6",L"表格",L"删除列",true},
        {Table,7,L"menu.Table.7",L"表格",L"行间距…",true},
        {Table,8,L"menu.Table.8",L"表格",L"复制表格",true},
        {Table,9,L"menu.Table.9",L"表格",L"粘贴表格",true},
        {Table,10,L"menu.Table.10",L"表格",L"编辑表格…",true},
        {Table,convertTableStyle,L"menu.Table.convertStyle",L"表格",L"切换普通表格 / 三线表",true},
        {TableEditor,1,L"menu.TableEditor.1",L"表格编辑",L"上方插入行",true},
        {TableEditor,2,L"menu.TableEditor.2",L"表格编辑",L"下方插入行",true},
        {TableEditor,3,L"menu.TableEditor.3",L"表格编辑",L"删除所选行",true},
        {TableEditor,4,L"menu.TableEditor.4",L"表格编辑",L"左侧插入列",true},
        {TableEditor,5,L"menu.TableEditor.5",L"表格编辑",L"右侧插入列",true},
        {TableEditor,6,L"menu.TableEditor.6",L"表格编辑",L"删除所选列",true},
        {TableEditor,7,L"menu.TableEditor.7",L"表格编辑",L"行间距…",true},
        {TableEditor,8,L"menu.TableEditor.8",L"表格编辑",L"复制所选单元格",true},
        {TableEditor,9,L"menu.TableEditor.9",L"表格编辑",L"粘贴多行多列",true},
        {TableEditor,convertTableStyle,L"menu.TableEditor.convertStyle",L"表格编辑",L"切换普通表格 / 三线表",true},
        {Tlc,1,L"menu.Tlc.1",L"薄层板",L"复制到左侧样品列",true},
        {Tlc,2,L"menu.Tlc.2",L"薄层板",L"复制到右侧样品列",true},
        {Tlc,3,L"menu.Tlc.3",L"薄层板",L"复制到全部样品列",true},
        {Tlc,4,L"menu.Tlc.4",L"薄层板",L"删除斑点",true},
        {Tlc,5,L"menu.Tlc.5",L"薄层板",L"编辑斑点…",true},
        {TlcEditor,1,L"menu.TlcEditor.1",L"薄层板点样设置",L"复制到左侧",true},
        {TlcEditor,2,L"menu.TlcEditor.2",L"薄层板点样设置",L"复制到右侧",true},
        {TlcEditor,3,L"menu.TlcEditor.3",L"薄层板点样设置",L"复制到全部样品列",true},
        {TlcEditor,4,L"menu.TlcEditor.4",L"薄层板点样设置",L"删除斑点",true},
        {Selection,201,L"menu.svg",L"导出与标识符",L"导出选区为 SVG…",true},
        {Selection,202,L"menu.inchi",L"导出与标识符",L"复制 InChI",true},
        {Selection,203,L"menu.inchikey",L"导出与标识符",L"复制 InChIKey",true},
        {Blank,204,L"menu.pasteInchi",L"编辑",L"粘贴 InChI 为结构",true},
        {Selection,205,L"menu.rxnOut",L"反应",L"导出所选反应为 RXN…",true},
        {Blank,206,L"menu.rxnIn",L"反应",L"导入 RXN 反应…",true},
        {Selection,207,L"menu.charges",L"反应",L"插入投料表…",true},
        {Table,208,L"menu.editCharges",L"表格",L"编辑投料表…",true},
        {Selection,8201,L"menu.inspect0",L"结构分析",L"检查立体化学…",true},
        {Selection,8202,L"menu.inspect1",L"结构分析",L"选择对称等价原子或键",true},
        {Selection,8203,L"menu.inspect2",L"结构分析",L"高亮互变异构区域…",true},
        {Selection,8204,L"menu.inspect3",L"结构分析",L"枚举取代基并导出 SDF…",true},
        {Selection,8205,L"menu.inspect4",L"结构分析",L"生成互变异构体并点击插入",true},
        {Selection,8206,L"menu.inspect5",L"结构分析",L"在旁边生成枚举产物…",true},
    };return rows;
}
inline int lookupOption(const std::map<std::wstring,int>& opts,const wchar_t* key,int def){
    std::wstring k=key?key:L"";
    for(auto& c:k)c=std::towlower(c);
    auto it=opts.find(k);
    return it==opts.end()?def:it->second;
}
inline bool visible(const Option& row,const std::map<std::wstring,int>& opts){
    bool initial=row.initiallyVisible;
    if(row.scope==Selection&&row.command>=70&&row.command<=74)
        initial=initial&&(lookupOption(opts,L"menu.projections",1)!=0);
    return lookupOption(opts,row.key,initial?1:0)!=0;
}
inline bool visible(const Option& row){
    auto path=apppaths::dataFile(L"recovery.ini");
    bool initial=row.initiallyVisible;
    if(row.scope==Selection&&row.command>=70&&row.command<=74)
        initial=initial&&GetPrivateProfileIntW(L"Options",L"menu.projections",1,path.c_str());
    return GetPrivateProfileIntW(L"Options",row.key,initial,path.c_str())!=0;
}
inline const Option* find(Scope scope,int command){
    if(scope==Selection&&command==int(selectionPaste))return find(Blank,1);
    for(const auto& row:options())if(row.scope==scope&&row.command==command)return &row;
    return nullptr;
}
inline void filter(HMENU menu,Scope scope){
    bool trailingSeparator=true;
    for(int i=GetMenuItemCount(menu)-1;i>=0;--i){
        if(auto sub=GetSubMenu(menu,i)){
            filter(sub,scope);
            if(!GetMenuItemCount(sub)){DeleteMenu(menu,i,MF_BYPOSITION);continue;}
        }else if(GetMenuState(menu,i,MF_BYPOSITION)&MF_SEPARATOR){
            if(trailingSeparator)DeleteMenu(menu,i,MF_BYPOSITION);
            trailingSeparator=true;continue;
        }else{
            const auto row=find(scope,int(GetMenuItemID(menu,i)));
            if(row&&!visible(*row)){DeleteMenu(menu,i,MF_BYPOSITION);continue;}
        }
        trailingSeparator=false;
    }
    if(GetMenuItemCount(menu)>0&&(GetMenuState(menu,0,MF_BYPOSITION)&MF_SEPARATOR))DeleteMenu(menu,0,MF_BYPOSITION);
}
inline const wchar_t* foldKey(const std::wstring& category){
    static const std::map<std::wstring,const wchar_t*> keys={
        {L"编辑",L"submenu.edit"},{L"导出与标识符",L"submenu.export"},
        {L"结构编辑",L"submenu.structure"},{L"性质与命名",L"submenu.properties"},
        {L"反应",L"submenu.reaction"},{L"结构分析",L"submenu.analysis"},
        {L"立体化学",L"submenu.stereo"},{L"转换立体投影",L"submenu.projection"},
        {L"电子状态",L"submenu.electrons"},{L"弧形箭头",L"submenu.arcs"},
        {L"表格",L"submenu.tables"},{L"表格编辑",L"submenu.tableEditor"},
        {L"薄层板",L"submenu.tlc"},{L"薄层板点样设置",L"submenu.tlcSpots"}
    };
    auto found=keys.find(category);return found==keys.end()?L"submenu.other":found->second;
}
inline bool folded(const std::wstring& category,const std::map<std::wstring,int>& opts){
    const bool defaultFolded=category==L"反应"||category==L"结构分析"||category==L"导出与标识符";
    return lookupOption(opts,foldKey(category),defaultFolded?1:0)!=0;
}
inline bool folded(const std::wstring& category){
    const bool defaultFolded=category==L"反应"||category==L"结构分析"||category==L"导出与标识符";
    return GetPrivateProfileIntW(L"Options",foldKey(category),defaultFolded?1:0,
        apppaths::dataFile(L"recovery.ini").c_str())!=0;
}
inline ULONG_PTR separatorTag(){static const char marker=0;return reinterpret_cast<ULONG_PTR>(&marker);}
struct MenuText {
    HFONT font=nullptr;
    std::map<ULONG_PTR,std::wstring> labels;
    ~MenuText(){if(font)DeleteObject(font);}
    void prepare(HMENU menu){
        for(int i=0;i<GetMenuItemCount(menu);++i){
            if(GetMenuState(menu,i,MF_BYPOSITION)&MF_SEPARATOR)continue;
            wchar_t title[512]={};GetMenuStringW(menu,i,title,512,MF_BYPOSITION);
            auto key=labels.size()+1;labels[key]=title;
            MENUITEMINFOW item={};item.cbSize=sizeof(item);item.fMask=MIIM_FTYPE|MIIM_DATA;
            item.fType=MFT_OWNERDRAW;item.dwItemData=key;SetMenuItemInfoW(menu,i,TRUE,&item);
            if(auto child=GetSubMenu(menu,i))prepare(child);
        }
    }
};
inline LRESULT CALLBACK separatorProc(HWND owner,UINT msg,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR data){
    auto& text=*reinterpret_cast<MenuText*>(data);int dpi=GetDpiForWindow(owner);
    if(msg==WM_MEASUREITEM||msg==WM_DRAWITEM){
        bool measure=msg==WM_MEASUREITEM;
        auto m=reinterpret_cast<MEASUREITEMSTRUCT*>(l);auto d=reinterpret_cast<DRAWITEMSTRUCT*>(l);
        if(m->CtlType==ODT_MENU){
            auto it=text.labels.find(measure?m->itemData:d->itemData);
            if(it!=text.labels.end()){
                auto split=it->second.find(L'\t');auto title=it->second.substr(0,split);
                auto key=split==std::wstring::npos?std::wstring():it->second.substr(split+1);
                HDC dc=measure?GetDC(owner):d->hDC;int saved=SaveDC(dc);SelectObject(dc,text.font);
                int pad=MulDiv(8,dpi,96);
                if(measure){
                    SIZE a={},b={};GetTextExtentPoint32W(dc,title.c_str(),int(title.size()),&a);GetTextExtentPoint32W(dc,key.c_str(),int(key.size()),&b);
                    m->itemWidth=a.cx+b.cx+pad*(key.empty()?3:5);m->itemHeight=a.cy+pad;
                }else{
                    RECT r=d->rcItem;bool selected=d->itemState&ODS_SELECTED;
                    FillRect(dc,&r,GetSysColorBrush(selected?COLOR_HIGHLIGHT:COLOR_MENU));SetBkMode(dc,TRANSPARENT);
                    SetTextColor(dc,GetSysColor(d->itemState&(ODS_DISABLED|ODS_GRAYED)?COLOR_GRAYTEXT:selected?COLOR_HIGHLIGHTTEXT:COLOR_MENUTEXT));
                    r.left+=2*pad;r.right-=2*pad;UINT flags=DT_SINGLELINE|DT_VCENTER;
                    if(d->itemState&ODS_CHECKED){RECT check=d->rcItem;DrawTextW(dc,L"✓",1,&check,flags);}
                    DrawTextW(dc,title.c_str(),-1,&r,flags);DrawTextW(dc,key.c_str(),-1,&r,flags|DT_RIGHT);
                }
                RestoreDC(dc,saved);if(measure)ReleaseDC(owner,dc);return TRUE;
            }
        }
    }
    if(msg==WM_MEASUREITEM){
        auto item=reinterpret_cast<MEASUREITEMSTRUCT*>(l);
        if(item&&item->CtlType==ODT_MENU&&item->itemData==separatorTag()){
            item->itemHeight=MulDiv(7,GetDpiForWindow(owner),96);item->itemWidth=1;return TRUE;
        }
    }else if(msg==WM_DRAWITEM){
        auto item=reinterpret_cast<DRAWITEMSTRUCT*>(l);
        if(item&&item->CtlType==ODT_MENU&&item->itemData==separatorTag()){
            RECT r=item->rcItem;FillRect(item->hDC,&r,GetSysColorBrush(COLOR_MENU));
            const auto bg=GetSysColor(COLOR_MENU),fg=GetSysColor(COLOR_MENUTEXT);
            auto blend=[](int ink,int paper){return (ink*3+paper*2)/5;};
            auto color=RGB(blend(GetRValue(fg),GetRValue(bg)),blend(GetGValue(fg),GetGValue(bg)),blend(GetBValue(fg),GetBValue(bg)));
            int dpi=GetDpiForWindow(owner);int inset=MulDiv(5,dpi,96);
            r.left+=inset;r.right-=inset;r.top=(r.top+r.bottom)/2;r.bottom=r.top+std::max(1,MulDiv(1,dpi,96));
            auto brush=CreateSolidBrush(color);FillRect(item->hDC,&r,brush);DeleteObject(brush);return TRUE;
        }
    }
    return DefSubclassProc(owner,msg,w,l);
}
inline HMENU groupedMenu(Scope scope,HMENU menu,const std::map<std::wstring,bool>* draftFolds=nullptr){
    // The settings preview supplies an already filtered, unsaved menu.
    if(!draftFolds)filter(menu,scope);
    struct Entry{UINT id,state;std::wstring caption;};
    std::vector<std::wstring> order;
    std::map<std::wstring,std::vector<Entry>> sections;
    std::function<void(HMENU)> collect=[&](HMENU source){
        for(int i=0;i<GetMenuItemCount(source);++i){
            if(auto child=GetSubMenu(source,i)){collect(child);continue;}
            auto state=GetMenuState(source,i,MF_BYPOSITION);if(state&MF_SEPARATOR)continue;
            UINT id=GetMenuItemID(source,i);auto option=find(scope,id);
            std::wstring category=option?option->category:L"其他";
            auto& commands=sections[category];if(commands.empty())order.push_back(category);
            wchar_t label[512]={};GetMenuStringW(source,i,label,512,MF_BYPOSITION);
            commands.push_back({id,state&(MF_CHECKED|MF_GRAYED|MF_DISABLED),label});
        }
    };
    collect(menu);
    HMENU grouped=CreatePopupMenu();
    for(const auto& category:order){
        if(GetMenuItemCount(grouped)>0){
            MENUITEMINFOW divider={};divider.cbSize=sizeof(divider);divider.fMask=MIIM_FTYPE|MIIM_DATA;
            divider.fType=MFT_SEPARATOR|MFT_OWNERDRAW;divider.dwItemData=separatorTag();
            InsertMenuItemW(grouped,GetMenuItemCount(grouped),TRUE,&divider);
        }
        HMENU target=grouped;
        if(draftFolds ? (draftFolds->count(category)&&draftFolds->at(category)) : folded(category)){
            target=CreatePopupMenu();studio_i18n::appendMenu(grouped,MF_POPUP,UINT_PTR(target),category.c_str());
        }
        for(const auto& command:sections[category])AppendMenuW(target,MF_STRING|command.state,command.id,command.caption.c_str());
    }
    return grouped;
}
inline int showNative(HMENU grouped,UINT flags,int x,int y,int reserved,HWND owner,const RECT* bounds){
    MenuText text;NONCLIENTMETRICSW metrics={};metrics.cbSize=sizeof(metrics);
    UINT dpi=GetDpiForWindow(owner);
    SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS,sizeof(metrics),&metrics,0,dpi);
    metrics.lfMenuFont.lfHeight-=MulDiv(2,dpi,72);
    text.font=CreateFontIndirectW(&metrics.lfMenuFont);
    const auto hook=SetWindowSubclass(owner,separatorProc,separatorTag(),reinterpret_cast<DWORD_PTR>(&text));
    if(hook&&text.font)text.prepare(grouped);
    int choice=GetMenuItemCount(grouped)?TrackPopupMenu(grouped,flags,x,y,reserved,owner,bounds):0;
    if(hook)RemoveWindowSubclass(owner,separatorProc,separatorTag());
    return choice;
}
}
#include "canvas_context_popup.hpp"
namespace contextmenu {
inline int show(Scope scope,HMENU menu,UINT flags,int x,int y,int reserved,HWND owner,const RECT* bounds,const ShowContext* ctx=nullptr){
    HMENU grouped=groupedMenu(scope,menu);
    int choice=0;
    if(GetMenuItemCount(grouped)>0){
        HIGHCONTRASTW hc={sizeof(hc)};
        const bool highContrast=SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof(hc),&hc,0)&&(hc.dwFlags&HCF_HIGHCONTRASTON);
        if(highContrast&&!popupTestDriver()){
            choice=showNative(grouped,flags,x,y,reserved,owner,bounds);
        }else{
            auto model=buildModel(scope,grouped,ctx);
            if(!model.empty()){
                ContextMenuPopup popup;
                choice=popup.run(std::move(model),x,y,owner,ctx);
            }
        }
    }
    DestroyMenu(grouped);return choice;
}
}
