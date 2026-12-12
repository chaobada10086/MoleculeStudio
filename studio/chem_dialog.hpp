#ifndef STUDIO_CHEM_DIALOG_HPP
#define STUDIO_CHEM_DIALOG_HPP
#include "chem_completion.hpp"
#include "abbreviation_glossary.hpp"
struct ChemistryDialog {
    std::wstring site;
    std::string value;bool nickname=false;HWND input=0,list=0;HFONT font=0;UINT dpi=96;std::vector<std::string> visible;
    int px(int value)const{return MulDiv(value,int(dpi),96);}
    void layout(HWND h,UINT resolution){
        if(!font||dpi!=resolution){dpi=resolution?resolution:96;HFONT old=font;font=CreateFontW(-MulDiv(12,int(dpi),72),0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Microsoft YaHei UI");for(int id:{610,611,612,613,IDCANCEL,IDOK})if(auto child=GetDlgItem(h,id))studio_i18n::sendMessage(child,WM_SETFONT,(WPARAM)font,TRUE);if(old)DeleteObject(old);}
        RECT r;GetClientRect(h,&r);int margin=px(16),width=r.right-2*margin;
        auto move=[&](int id,int x,int y,int w,int height){if(auto child=GetDlgItem(h,id))SetWindowPos(child,0,x,y,w,height,SWP_NOZORDER|SWP_NOACTIVATE);};
        move(610,margin,px(16),width,px(26));move(611,margin,px(48),width,px(34));
        if(nickname){move(612,margin,px(94),width,std::max(px(80),int(r.bottom)-px(176)));move(613,margin,r.bottom-px(76),width,px(26));}
        else move(613,margin,px(94),width,px(26));
        move(IDCANCEL,r.right-px(228),r.bottom-px(50),px(96),px(34));move(IDOK,r.right-px(122),r.bottom-px(50),px(106),px(34));InvalidateRect(h,0,TRUE);
    }
    void sizeToDpi(HWND h){dpi=GetDpiForWindow(h);if(!dpi)dpi=96;RECT frame={0,0,px(560),px(nickname?420:182)};AdjustWindowRectExForDpi(&frame,DWORD(GetWindowLongPtrW(h,GWL_STYLE)),FALSE,DWORD(GetWindowLongPtrW(h,GWL_EXSTYLE)),dpi);int width=frame.right-frame.left,height=frame.bottom-frame.top;RECT owner;GetWindowRect(GetParent(h),&owner);MONITORINFO monitor={};monitor.cbSize=sizeof(monitor);GetMonitorInfoW(MonitorFromWindow(h,MONITOR_DEFAULTTONEAREST),&monitor);int x=std::max(int(monitor.rcWork.left),std::min(int((owner.left+owner.right-width)/2),int(monitor.rcWork.right-width))),y=std::max(int(monitor.rcWork.top),std::min(int((owner.top+owner.bottom-height)/2),int(monitor.rcWork.bottom-height)));SetWindowPos(h,0,x,y,width,height,SWP_NOZORDER|SWP_NOACTIVATE);}
    std::vector<std::string> meanings;
    void filter(HWND h){
        wchar_t text[4096]={};GetWindowTextW(input,text,4096);const auto term=chemcompletion::foldCase(U(text));
        SendMessageW(list,WM_SETREDRAW,FALSE,0);SendMessageW(list,LB_RESETCONTENT,0,0);
        visible.clear();meanings.clear();std::set<std::string> seen;
        auto add=[&](const std::string& name,const std::string& meaning={}){
            auto display=meaning.empty()?name:name+"   ·   "+meaning;
            if(chemcompletion::foldCase(display).find(term)==std::string::npos||!seen.insert(display).second)return;
            visible.push_back(name);meanings.push_back(meaning);auto title=W(display);
            SendMessageW(list,LB_ADDSTRING,0,(LPARAM)title.c_str());
        };
        for(auto& n:nickdata::nicknames)add(n.name);
        for(auto& b:bridgedata::entries)add(b.name);
        for(auto& c:compounddata::index())if(c.second.entry)add(c.second.spelling);
        for(auto& c:groupreference::choices)add(c.key);
        customgroups::load();for(auto& g:customgroups::entries())add(g.name);
        for(auto& term:abbreviation_glossary::entries)add(term.name,term.meaning);
        SendMessageW(list,WM_SETREDRAW,TRUE,0);InvalidateRect(list,nullptr,TRUE);
        EnableWindow(GetDlgItem(h,IDOK),TRUE);
        std::wstring count=std::to_wstring(visible.size())+L" 项";studio_i18n::setDlgItemText(h,613,count.c_str());
    }
    bool showReference(HWND h,int index){
        if(index<0||size_t(index)>=meanings.size())return false;
        bool reference=!meanings[index].empty();
        EnableWindow(GetDlgItem(h,IDOK),!reference);
        auto note=reference?studio_i18n::tr(L"仅供查阅")+L" · "+W(meanings[index]):W(visible[index]);
        SetDlgItemTextW(h,613,note.c_str());return reference;
    }
    static INT_PTR CALLBACK proc(HWND h,UINT m,WPARAM w,LPARAM l){auto d=(ChemistryDialog*)GetWindowLongPtrW(h,DWLP_USER);if(m==WM_INITDIALOG){d=(ChemistryDialog*)l;SetWindowLongPtrW(h,DWLP_USER,(LONG_PTR)d);studio_i18n::setWindowText(h,!d->site.empty()?L"枚举取代基":d->nickname?L"选择缩写":L"名称转结构");d->sizeToDpi(h);auto child=[&](const wchar_t* cls,const wchar_t* title,DWORD style,int x,int y,int width,int height,int id){auto c=studio_i18n::createWindowEx(cls==std::wstring(L"EDIT")?WS_EX_CLIENTEDGE:0,cls,title,WS_CHILD|WS_VISIBLE|style,x,y,width,height,h,(HMENU)(INT_PTR)id,GetModuleHandleW(0),0);studio_i18n::sendMessage(c,WM_SETFONT,(WPARAM)d->font,TRUE);return c;};RECT r;GetClientRect(h,&r);int width=r.right;child(L"STATIC",!d->site.empty()?d->site.c_str():d->nickname?L"搜索或输入缩写（例如 Boc、Fmoc、Ph、Ala）：":L"输入 SMILES 或英文系统名称（例如 CCO 或 ethanol）",0,16,16,width-32,24,610);d->input=child(L"EDIT",W(d->value).c_str(),WS_TABSTOP|ES_AUTOHSCROLL,16,44,width-32,28,611);if(d->nickname){d->list=child(L"LISTBOX",L"",WS_TABSTOP|WS_BORDER|WS_VSCROLL|LBS_NOTIFY,16,84,width-32,r.bottom-175,612);child(L"STATIC",L"",0,16,r.bottom-80,width-32,24,613);studio_i18n::protect(d->list);d->filter(h);}else child(L"STATIC",d->site.empty()?L"也可输入 CAS 号，例如 50-78-2。":L"用逗号分隔元素或基团，例如 F, Cl, Br 或 Me, Et, Ph。",0,16,86,width-32,24,613);child(L"BUTTON",L"取消",WS_TABSTOP, width-204,r.bottom-46,86,28,IDCANCEL);child(L"BUTTON",!d->site.empty()?L"确定":d->nickname?L"插入":L"生成结构",WS_TABSTOP|BS_DEFPUSHBUTTON,width-108,r.bottom-46,92,28,IDOK);d->layout(h,d->dpi);SetFocus(d->input);studio_i18n::sendMessage(d->input,EM_SETSEL,0,-1);return FALSE;}
        if(m==WM_DPICHANGED&&d){auto bounds=(RECT*)l;SetWindowPos(h,0,bounds->left,bounds->top,bounds->right-bounds->left,bounds->bottom-bounds->top,SWP_NOZORDER|SWP_NOACTIVATE);d->layout(h,HIWORD(w));return TRUE;}
        if(m==WM_COMMAND){if(LOWORD(w)==IDCANCEL){EndDialog(h,0);return TRUE;}if(LOWORD(w)==611&&HIWORD(w)==EN_CHANGE&&d->nickname){d->filter(h);return TRUE;}if(LOWORD(w)==612&&HIWORD(w)==LBN_SELCHANGE){d->showReference(h,int(SendMessageW(d->list,LB_GETCURSEL,0,0)));return TRUE;}if(LOWORD(w)==IDOK||(LOWORD(w)==612&&HIWORD(w)==LBN_DBLCLK)){wchar_t value[4096]={};if(d->nickname&&SendMessageW(d->list,LB_GETCURSEL,0,0)!=LB_ERR){int i=int(SendMessageW(d->list,LB_GETCURSEL,0,0));if(d->showReference(h,i))return TRUE;if(i>=0&&size_t(i)<d->visible.size())d->value=d->visible[i];}else{studio_i18n::getWindowText(d->input,value,4096);d->value=U(value);}if(d->value.empty())return TRUE;if(d->nickname&&!nickdata::find(d->value)&&!nickdata::findAlias(d->value)&&!customgroups::find(d->value)&&!bridgedata::find(d->value)&&!compounddata::find(d->value)&&!chemcompletion::multipleMeanings(d->value)){for(size_t i=0;i<d->visible.size();++i)if(d->visible[i]==d->value&&!d->meanings[i].empty()){SendMessageW(d->list,LB_SETCURSEL,i,0);d->showReference(h,int(i));return TRUE;}studio_i18n::setDlgItemText(h,613,L"未找到该缩写，请核对大小写或从列表选择。");return TRUE;}EndDialog(h,1);return TRUE;}}
        if(m==WM_DESTROY&&d){DeleteObject(d->font);return TRUE;}return FALSE;
    }
    static bool show(HWND owner,bool nickname,std::string* value,const std::wstring& site=L""){ChemistryDialog d;d.site=site;d.nickname=nickname;d.value=*value;struct Template{DLGTEMPLATE t;WORD menu,cls,title;}t={};t.t.style=WS_POPUP|WS_CAPTION|WS_SYSMENU|DS_MODALFRAME|DS_CENTER;t.t.cx=390;t.t.cy=nickname?300:125;auto result=DialogBoxIndirectParamW(GetModuleHandleW(0),&t.t,owner,proc,(LPARAM)&d);if(result==1)*value=d.value;return result==1;}
};
#endif
