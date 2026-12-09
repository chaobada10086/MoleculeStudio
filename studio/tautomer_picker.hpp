#pragma once
namespace tautomerpicker {
struct Picker {
    std::vector<std::string> keys,drawings;
    std::string source;
    groupchoice::Dialog painter{};
    std::vector<std::unique_ptr<Session>> pictures;
    size_t first=0,chosen=0;
    std::string error;
    static const size_t perPage=3;
    size_t count()const{return std::min(size_t(perPage),keys.size()-first);}
    bool load(HWND owner){
        const size_t n=count();
        if(drawings[first].empty()){
            std::string input=source+char(30),out;
            for(size_t i=0;i<n;++i)input+=keys[first+i]+"\n";
            if(!chemservice::run(owner,input,"text/plain","text/xml","tautomer-previews",&out)){error=out;return false;}
            std::istringstream in(out);
            for(size_t i=0;i<n;++i)if(!std::getline(in,drawings[first+i],char(30))){error="缺少互变异构体预览";return false;}
        }
        pictures.clear();
        for(size_t i=0;i<n;++i){
            std::unique_ptr<Session> s(new Session());
            auto read=persistence::readCdxml(drawings[first+i],s->doc);if(!read.ok()){error=read.message;return false;}
            s->refresh();pictures.push_back(std::move(s));
        }
        return true;
    }
    void cards(HWND h){
        for(int i=0;i<3;++i)if(auto child=GetDlgItem(h,1200+i))DestroyWindow(child);
        RECT area;GetWindowRect(GetDlgItem(h,1104),&area);MapWindowPoints(nullptr,h,(POINT*)&area,2);
        const int n=int(count()),width=(area.right-area.left)/n;
        for(int i=0;i<n;++i){
            auto text=L"结构 "+std::to_wstring(first+i+1);
            auto child=studio_i18n::createWindow(L"BUTTON",text.c_str(),WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_OWNERDRAW|BS_NOTIFY,
                area.left+i*width,area.top,width-3,area.bottom-area.top,h,(HMENU)(INT_PTR)(1200+i),GetModuleHandleW(nullptr),nullptr);
            SendMessageW(child,WM_SETFONT,SendMessageW(h,WM_GETFONT,0,0),FALSE);
        }
        auto header=L"选择要复制并插入的互变异构体（"+std::to_wstring(first+1)+L"–"+std::to_wstring(first+n)+L" / "+std::to_wstring(keys.size())+L"）";
        studio_i18n::setDlgItemText(h,1106,header.c_str());
        EnableWindow(GetDlgItem(h,1110),first>0);EnableWindow(GetDlgItem(h,1111),first+n<keys.size());
    }
    static INT_PTR CALLBACK proc(HWND h,UINT msg,WPARAM w,LPARAM l){
        auto d=reinterpret_cast<Picker*>(GetWindowLongPtrW(h,DWLP_USER));
        if(msg==WM_INITDIALOG){
            d=reinterpret_cast<Picker*>(l);SetWindowLongPtrW(h,DWLP_USER,l);d->painter.renderer.initialize(nullptr);
            studio_i18n::setWindowText(h,L"选择互变异构体");
            for(int i:{1101,1102,1103,1104,1105})ShowWindow(GetDlgItem(h,i),SW_HIDE);
            RECT header={10,7,370,25};MapDialogRect(h,&header);
            MoveWindow(GetDlgItem(h,1106),header.left,header.top,header.right-header.left,header.bottom-header.top,TRUE);
            for(int i=0;i<2;++i){
                RECT rc={10+i*62,191,66+i*62,207};MapDialogRect(h,&rc);
                auto b=studio_i18n::createWindow(L"BUTTON",i?L"下一页":L"上一页",WS_CHILD|WS_TABSTOP|(d->keys.size()>perPage?WS_VISIBLE:0),
                    rc.left,rc.top,rc.right-rc.left,rc.bottom-rc.top,h,(HMENU)(INT_PTR)(1110+i),GetModuleHandleW(nullptr),nullptr);
                SendMessageW(b,WM_SETFONT,SendMessageW(h,WM_GETFONT,0,0),FALSE);
            }
            d->cards(h);SetFocus(GetDlgItem(h,1200));return FALSE;
        }
        if(!d)return FALSE;
        if(msg==WM_DRAWITEM&&w>=1200&&w<1200+d->count()){
            const auto i=size_t(w-1200);auto item=*reinterpret_cast<DRAWITEMSTRUCT*>(l);RECT box=item.rcItem;
            const int footer=MulDiv(21,GetDpiForWindow(h),96);item.rcItem.bottom-=footer;
            d->painter.preview.swap(d->pictures[i]);groupchoice::drawPreview(d->painter,item);d->painter.preview.swap(d->pictures[i]);
            RECT caption=box;caption.top=item.rcItem.bottom;FillRect(item.hDC,&caption,(HBRUSH)GetStockObject(WHITE_BRUSH));
            auto text=L"结构 "+std::to_wstring(d->first+i+1);SetBkMode(item.hDC,TRANSPARENT);
            DrawTextW(item.hDC,studio_i18n::tr(text).c_str(),-1,&caption,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
            const bool selected=d->chosen==d->first+i;
            FrameRect(item.hDC,&box,GetSysColorBrush(selected?COLOR_HIGHLIGHT:COLOR_3DSHADOW));
            if(selected){InflateRect(&box,-1,-1);FrameRect(item.hDC,&box,GetSysColorBrush(COLOR_HIGHLIGHT));}
            return TRUE;
        }
        if(msg==WM_COMMAND){
            const auto id=LOWORD(w);
            if(id>=1200&&id<1200+d->count()){
                d->chosen=d->first+id-1200;
                for(size_t i=0;i<d->count();++i)InvalidateRect(GetDlgItem(h,1200+i),nullptr,TRUE);
                if(HIWORD(w)==BN_DOUBLECLICKED)EndDialog(h,IDOK);return TRUE;
            }
            if(id==1110||id==1111){
                if(id==1110&&d->first>=perPage)d->first-=perPage;
                else if(id==1111&&d->first+perPage<d->keys.size())d->first+=perPage;
                else return TRUE;
                d->chosen=d->first;
                if(!d->load(h)){EndDialog(h,-2);return TRUE;}
                d->cards(h);SetFocus(GetDlgItem(h,1200));return TRUE;
            }
            if(id==IDOK||id==IDCANCEL){EndDialog(h,id);return TRUE;}
        }
        if(msg==WM_CLOSE){EndDialog(h,IDCANCEL);return TRUE;}return FALSE;
    }
};
inline bool choose(HWND owner,const std::string& source,const std::string& list,std::string& out){
    Picker d;d.source=source;std::istringstream stream(list);
    for(std::string key;std::getline(stream,key);)if(!key.empty())d.keys.push_back(key);
    if(d.keys.empty())throw std::runtime_error("未找到其他互变异构体");
    d.drawings.resize(d.keys.size());
    if(!d.load(owner))throw std::runtime_error(d.error);
    if(d.keys.size()>1){
        auto result=DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(601),owner,Picker::proc,(LPARAM)&d);
        if(result<0)throw std::runtime_error(d.error.empty()?"无法显示互变异构体选择窗口":d.error);
        if(result!=IDOK)return false;
    }
    out=d.drawings[d.chosen];return true;
}
}
