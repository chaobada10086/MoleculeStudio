#pragma once
#include "template_thumbnail.hpp"
#include "bio_library.hpp"
#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace haworth_picker {

struct Entry {
    std::string key;
    std::string label;
    std::string subtitle;
    std::string fullTitle;
    bool isScaffold=false;
    bool furanose=false,projected=false;
    int fischer=-1;
    size_t bioIndex=0;
    Gdiplus::RectF cardRect;
    Gdiplus::RectF thumbRect;
};

inline std::string compactNamedTitle(const std::string& title){
    const std::string sep=" · ";
    const size_t pos=title.find(sep);
    if(pos!=std::string::npos&&pos>0)return title.substr(0,pos);
    return title;
}

inline std::vector<Entry> buildEntries(){
    std::vector<Entry> items;
    {
        Entry pyranose;
        pyranose.key="scaffold:pyranose";
        pyranose.label="平面六元环";
        pyranose.subtitle="吡喃环";
        pyranose.fullTitle="平面六元环";
        pyranose.isScaffold=true;
        pyranose.furanose=false;
        items.push_back(pyranose);
    }
    {
        Entry furanose;
        furanose.key="scaffold:furanose";
        furanose.label="平面五元环";
        furanose.subtitle="呋喃环";
        furanose.fullTitle="平面五元环";
        furanose.isScaffold=true;
        furanose.furanose=true;
        items.push_back(furanose);
    }
    std::swap(items[0],items[1]);
    for(int i=0;i<2;++i){
        Entry e=items[i];e.projected=true;e.key+=":haworth";
        e.fullTitle=e.label=e.furanose?"Haworth 五元环":"Haworth 六元环";items.push_back(e);
    }
    const auto& catalog=bioComponents();
    for(const char* suffix:{"-flat.cdxml","-haworth.cdxml","-chair_4c1.cdxml","-chair_1c4.cdxml"}){
        for(size_t i=0;i<catalog.size();++i){
            const auto& item=catalog[i];
            if(item.category!="糖类"||item.file.find(suffix)==std::string::npos||
               (item.file.find("alpha_d_")!=0&&item.file.find("beta_d_")!=0))continue;
            Entry e;e.key="bio:"+item.file;e.label=compactNamedTitle(item.title);
            e.fullTitle=item.title;e.bioIndex=i;
            e.subtitle=item.title.substr(item.title.find(" · ")+4);
            items.push_back(e);
        }
    }
    const auto& sugars=stereo_projection::sugars();
    for(size_t i=0;i<sugars.size();++i){
        Entry e;e.fischer=int(i);e.key="fischer:"+std::to_string(i);
        e.label=std::string("D-")+sugars[i].title;e.subtitle="Fischer 投影";
        e.fullTitle=e.label+" · "+e.subtitle;items.push_back(e);
    }
    return items;
}

inline std::map<std::string,std::shared_ptr<TemplateThumbnail>>& thumbnailCache(){
    static std::map<std::string,std::shared_ptr<TemplateThumbnail>> cache;
    return cache;
}

struct Picker;
inline std::function<void(Picker&)>& testDriver(){
    static std::function<void(Picker&)> fn;
    return fn;
}

struct Picker {
    std::vector<Entry> entries;
    std::function<std::shared_ptr<Session>(const Entry&)> loader;
    HWND hwnd=nullptr,owner=nullptr;
    float dpi=1.f;
    float logicalW=436.f,logicalH=448.f,contentH=448.f;
    float scrollY=0.f,maxScrollY=0.f;
    float headerH=34.f,footerH=24.f;
    Gdiplus::RectF scaffoldSectionRect,namedSectionRect,viewportRect;
    int selected=0,hover=-1,chosen=-1;
    bool finished=false,tracking=false;
    HDC frameDC=nullptr;HBITMAP frameBitmap=nullptr;HGDIOBJ originalBitmap=nullptr;
    int frameWidth=0,frameHeight=0;

    static constexpr float kPad=12.f;
    static constexpr float kGap=8.f;
    static constexpr float kColGap=8.f;
    static constexpr float kScaffoldCardH=108.f;
    static constexpr float kNamedCardH=56.f;
    static constexpr float kMaxPopupH=540.f;

    ~Picker(){releaseFrame();}

    void releaseFrame(){
        if(frameDC&&originalBitmap)SelectObject(frameDC,originalBitmap);
        if(frameBitmap)DeleteObject(frameBitmap);
        if(frameDC)DeleteDC(frameDC);
        frameDC=nullptr;frameBitmap=nullptr;originalBitmap=nullptr;
        frameWidth=0;frameHeight=0;
    }

    bool prepareFrame(HDC dc,int width,int height){
        if(frameDC&&width==frameWidth&&height==frameHeight)return true;
        releaseFrame();
        frameDC=CreateCompatibleDC(dc);
        frameBitmap=CreateCompatibleBitmap(dc,width,height);
        if(!frameDC||!frameBitmap){releaseFrame();return false;}
        originalBitmap=SelectObject(frameDC,frameBitmap);
        frameWidth=width;frameHeight=height;
        return true;
    }

    int scaffoldCount()const{
        int n=0;
        for(size_t i=0;i<entries.size();++i)if(entries[i].isScaffold)++n;
        return n;
    }

    void computeLayout(){
        logicalW=444.f;
        const float innerW=logicalW-kPad*2.f;
        const float colW=(innerW-kColGap)*0.5f;
        float y=6.f;
        scaffoldSectionRect=Gdiplus::RectF(kPad,y,innerW,18.f);
        y+=20.f;
        int scIdx=0;
        for(size_t i=0;i<entries.size();++i){
            if(!entries[i].isScaffold)continue;
            const int col=scIdx%2,row=scIdx/2;
            const float x=kPad+float(col)*(colW+kColGap);
            const float cy=y+float(row)*(kScaffoldCardH+kGap);
            entries[i].cardRect=Gdiplus::RectF(x,cy,colW,kScaffoldCardH);
            entries[i].thumbRect=Gdiplus::RectF(x+6.f,cy+6.f,colW-12.f,kScaffoldCardH-34.f);
            ++scIdx;
        }
        if(scIdx>0){
            const int scRows=(scIdx+1)/2;
            y+=float(scRows)*kScaffoldCardH+float(std::max(0,scRows-1))*kGap+10.f;
        }
        int namedIdx=0;
        for(size_t i=0;i<entries.size();++i)if(!entries[i].isScaffold)++namedIdx;
        if(namedIdx>0){
            namedSectionRect=Gdiplus::RectF(kPad,y,innerW,20.f);
            y+=22.f;
            int idx=0;
            for(size_t i=0;i<entries.size();++i){
                if(entries[i].isScaffold)continue;
                const int col=idx%2,row=idx/2;
                const float x=kPad+float(col)*(colW+kColGap);
                const float cy=y+float(row)*(kNamedCardH+6.f);
                entries[i].cardRect=Gdiplus::RectF(x,cy,colW,kNamedCardH);
                entries[i].thumbRect=Gdiplus::RectF(x+5.f,cy+5.f,68.f,kNamedCardH-10.f);
                ++idx;
            }
            const int namedRows=(namedIdx+1)/2;
            y+=float(namedRows)*kNamedCardH+float(std::max(0,namedRows-1))*6.f+8.f;
        }else{
            namedSectionRect=Gdiplus::RectF();
        }
        contentH=y;
        const float maxViewportH=kMaxPopupH-headerH-footerH;
        const float viewportH=std::min(contentH,maxViewportH);
        viewportRect=Gdiplus::RectF(0.f,headerH,logicalW,viewportH);
        logicalH=headerH+viewportH+footerH;
        maxScrollY=std::max(0.f,contentH-viewportH);
        if(scrollY>maxScrollY)scrollY=maxScrollY;
        if(scrollY<0.f)scrollY=0.f;
    }

    int hitTest(float x,float y)const{
        if(!viewportRect.Contains(x,y))return -1;
        const float cy=y-viewportRect.Y+scrollY;
        for(size_t i=0;i<entries.size();++i){
            if(entries[i].cardRect.Contains(x,cy))return int(i);
        }
        return -1;
    }

    void ensureSelectedVisible(){
        if(selected<0||selected>=int(entries.size()))return;
        const auto& r=entries[size_t(selected)].cardRect;
        if(r.Y<scrollY)scrollY=std::max(0.f,r.Y-6.f);
        else if(r.GetBottom()>scrollY+viewportRect.Height)scrollY=std::min(maxScrollY,r.GetBottom()-viewportRect.Height+6.f);
    }

    bool moveSelection(WPARAM key,bool shift=false){
        const int n=int(entries.size());
        if(n<=0)return false;
        int next=selected;
        if(next<0||next>=n)next=0;
        const int sc=scaffoldCount();
        if(key==VK_TAB){
            next=(next+(shift?-1:1)+n)%n;
        }else if(key==VK_HOME){
            next=0;
        }else if(key==VK_END){
            next=n-1;
        }else if(key==VK_LEFT){
            if(next>0)--next;
        }else if(key==VK_RIGHT){
            if(next+1<n)++next;
        }else if(key==VK_UP){
            if(next<sc){
                if(next>=2)next-=2;
            }else{
                const int rel=next-sc;
                if(rel>=2)next-=2;
                else if(sc>0)next=std::min(sc-1,rel);
            }
        }else if(key==VK_DOWN){
            if(next<sc){
                if(next+2<sc)next+=2;
                else if(sc<n)next=std::min(n-1,sc+(next%2));
            }else{
                if(next+2<n)next+=2;
            }
        }else{
            return false;
        }
        if(next!=selected){
            selected=next;
            ensureSelectedVisible();
            if(hwnd)InvalidateRect(hwnd,nullptr,FALSE);
        }
        return true;
    }

    std::shared_ptr<TemplateThumbnail> thumbnailFor(const Entry& entry){
        auto& cache=thumbnailCache();
        auto it=cache.find(entry.key);
        if(it!=cache.end())return it->second;
        if(!loader)return nullptr;
        try{
            auto session=loader(entry);
            if(!session)return nullptr;
            auto thumb=std::make_shared<TemplateThumbnail>(session);
            thumb->maxBondPixels=entry.isScaffold?28.:20.;
            cache[entry.key]=thumb;
            return thumb;
        }catch(...){
            return nullptr;
        }
    }

    void paintContent(Gdiplus::Graphics& g){
        using namespace Gdiplus;
        const auto colors=studio_ui::dialogPalette();
        const Color ink=studio_ui::dialogInk(),muted=studio_ui::dialogMuted(),teal=colors.strong;
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);

        SolidBrush bg(colors.frame);
        g.FillRectangle(&bg,0.f,0.f,logicalW,logicalH);

        // Header strip
        SolidBrush headerBg(colors.panel);
        g.FillRectangle(&headerBg,0.f,0.f,logicalW,headerH);
        txt(g,"糖环投影",RectF(kPad,0.f,180.f,headerH),13.f,ink,true,false);
        txt(g,"平面 · Haworth · 椅式 · Fischer",RectF(logicalW-210.f,0.f,210.f-kPad,headerH),10.5f,muted,false,false);
        Pen divider(colors.border,1.f);
        g.DrawLine(&divider,0.f,headerH-0.5f,logicalW,headerH-0.5f);

        // Scrollable cards viewport
        auto saved=g.Save();
        g.SetClip(viewportRect);
        g.TranslateTransform(0.f,viewportRect.Y-scrollY);

        txt(g,"糖环骨架",scaffoldSectionRect,11.f,muted,true,false);
        if(namedSectionRect.Height>0.f){
            Pen secLine(colors.border,1.f);
            g.DrawLine(&secLine,kPad,namedSectionRect.Y-4.f,logicalW-kPad,namedSectionRect.Y-4.f);
            txt(g,"单糖与投影",namedSectionRect,11.f,muted,true,false);
        }

        for(size_t i=0;i<entries.size();++i){
            const auto& entry=entries[i];
            const bool isSel=(int(i)==selected);
            const bool isHot=(int(i)==hover);
            const RectF& card=entry.cardRect;
            if(card.GetBottom()<scrollY-4.f||card.Y>scrollY+viewportRect.Height+4.f)continue;

            const Color cardFill=isSel?colors.selected:(isHot?colors.hover:colors.panel);
            const Color cardBorder=isSel?colors.accent:(isHot?Color(255,176,193,222):colors.border);
            roundbox(g,card,6.f,cardFill);
            {
                GraphicsPath path;studio_ui::roundPath(path,card,6.f);
                Pen pen(cardBorder,isSel?1.5f:1.f);
                pen.SetAlignment(PenAlignmentInset);
                g.DrawPath(&pen,&path);
            }

            // Thumbnail tile
            roundbox(g,entry.thumbRect,4.f,Color(255,250,251,253));
            auto thumb=thumbnailFor(entry);
            if(thumb){
                thumb->paint(g,entry.thumbRect);
            }else{
                txt(g,"预览不可用",entry.thumbRect,9.5f,studio_ui::muted(),false,true);
            }

            if(entry.isScaffold){
                const float labelY=entry.thumbRect.GetBottom()+3.f;
                txt(g,entry.label,RectF(card.X+6.f,labelY,card.Width-12.f,22.f),11.5f,isSel?teal:ink,isSel,true);
            }else{
                const float textX=entry.thumbRect.GetRight()+8.f;
                const float textW=std::max(10.f,card.GetRight()-textX-6.f);
                const std::string displayTitle=compactNamedTitle(U(studio_i18n::tr(W(entry.fullTitle))));
                rawTxt(g,displayTitle,RectF(textX,card.Y+7.f,textW,22.f),11.5f,isSel?teal:ink,isSel,false);
                if(!entry.subtitle.empty()){
                    rawTxt(g,entry.subtitle,RectF(textX,card.Y+29.f,textW,18.f),10.f,muted,false,false);
                }
            }
        }
        g.Restore(saved);

        // Footer hint bar
        SolidBrush footerBg(Color(255,248,249,252));
        g.FillRectangle(&footerBg,0.f,logicalH-footerH,logicalW,footerH);
        g.DrawLine(&divider,0.f,logicalH-footerH+0.5f,logicalW,logicalH-footerH+0.5f);
        txt(g,"点击或按 Enter 插入到画布 · 方向键切换 · Esc 取消",RectF(kPad,logicalH-footerH,logicalW-kPad*2.f,footerH),10.f,muted,false,true);

        // Outer border
        Pen border(Color(255,196,204,218),1.f);
        border.SetAlignment(PenAlignmentInset);
        g.DrawRectangle(&border,0.f,0.f,logicalW,logicalH);
    }

    static LRESULT CALLBACK proc(HWND h,UINT m,WPARAM wp,LPARAM lp){
        auto* p=reinterpret_cast<Picker*>(GetWindowLongPtrW(h,GWLP_USERDATA));
        if(m==WM_NCCREATE){
            p=static_cast<Picker*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
            p->hwnd=h;
            SetWindowLongPtrW(h,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(p));
        }
        if(!p)return DefWindowProcW(h,m,wp,lp);
        switch(m){
        case WM_ERASEBKGND:return 1;
        case WM_PAINT:{
            PAINTSTRUCT ps;HDC dc=BeginPaint(h,&ps);
            RECT rc={};GetClientRect(h,&rc);
            int pw=std::max(1,int(rc.right-rc.left)),ph=std::max(1,int(rc.bottom-rc.top));
            if(p->prepareFrame(dc,pw,ph)){
                Gdiplus::Graphics g(p->frameDC);
                g.SetPageUnit(Gdiplus::UnitPixel);
                g.ScaleTransform(p->dpi,p->dpi);
                p->paintContent(g);
                BitBlt(dc,0,0,pw,ph,p->frameDC,0,0,SRCCOPY);
            }
            EndPaint(h,&ps);
            return 0;
        }
        case WM_MOUSEMOVE:{
            if(!p->tracking){
                TRACKMOUSEEVENT tme={sizeof(tme),TME_LEAVE,h,0};
                TrackMouseEvent(&tme);
                p->tracking=true;
            }
            const float x=GET_X_LPARAM(lp)/p->dpi,y=GET_Y_LPARAM(lp)/p->dpi;
            const int hit=p->hitTest(x,y);
            if(hit!=p->hover){
                p->hover=hit;
                if(hit>=0)p->selected=hit;
                InvalidateRect(h,nullptr,FALSE);
            }
            return 0;
        }
        case WM_MOUSELEAVE:{
            p->tracking=false;
            if(p->hover!=-1){p->hover=-1;InvalidateRect(h,nullptr,FALSE);}
            return 0;
        }
        case WM_SETCURSOR:{
            if(LOWORD(lp)==HTCLIENT){
                POINT pt={};GetCursorPos(&pt);ScreenToClient(h,&pt);
                const int hit=p->hitTest(pt.x/p->dpi,pt.y/p->dpi);
                SetCursor(LoadCursorW(nullptr,MAKEINTRESOURCEW(hit>=0?32649:32512)));
                return TRUE;
            }
            break;
        }
        case WM_LBUTTONUP:{
            const float x=GET_X_LPARAM(lp)/p->dpi,y=GET_Y_LPARAM(lp)/p->dpi;
            const int hit=p->hitTest(x,y);
            if(hit>=0){p->chosen=hit;p->finished=true;return 0;}
            return 0;
        }
        case WM_MOUSEWHEEL:{
            if(p->maxScrollY>0.f){
                const int delta=GET_WHEEL_DELTA_WPARAM(wp);
                p->scrollY=std::max(0.f,std::min(p->maxScrollY,p->scrollY-(delta>0?42.f:-42.f)));
                InvalidateRect(h,nullptr,FALSE);
            }
            return 0;
        }
        case WM_KEYDOWN:{
            if(wp==VK_ESCAPE){p->chosen=-1;p->finished=true;return 0;}
            if(wp==VK_RETURN||wp==VK_SPACE){
                if(p->selected>=0&&p->selected<int(p->entries.size()))p->chosen=p->selected;
                p->finished=true;return 0;
            }
            if(p->moveSelection(wp,(GetKeyState(VK_SHIFT)&0x8000)!=0))return 0;
            return 0;
        }
        case WM_ACTIVATE:{
            if(LOWORD(wp)==WA_INACTIVE){p->finished=true;}
            return 0;
        }
        case WM_CLOSE:{
            p->finished=true;return 0;
        }
        }
        return DefWindowProcW(h,m,wp,lp);
    }

    int show(HWND parent,POINT anchor,int initialSelection=0){
        owner=parent;
        dpi=parent?GetDpiForWindow(parent)/96.f:1.f;
        if(dpi<=0.25f)dpi=1.f;
        computeLayout();
        if(entries.empty())return -1;
        selected=std::max(0,std::min(initialSelection,int(entries.size())-1));
        hover=-1;chosen=-1;finished=false;

        static bool registered=false;
        HINSTANCE inst=GetModuleHandleW(nullptr);
        if(!registered){
            WNDCLASSW wc={};
            wc.style=CS_DROPSHADOW;
            wc.lpfnWndProc=Picker::proc;
            wc.hInstance=inst;
            wc.hCursor=LoadCursorW(nullptr,MAKEINTRESOURCEW(32512));
            wc.lpszClassName=L"MoleculeStudioHaworthPicker";
            RegisterClassW(&wc);
            registered=true;
        }

        const int pw=int(std::ceil(logicalW*dpi));
        const int ph=int(std::ceil(logicalH*dpi));
        MONITORINFO mi={};mi.cbSize=sizeof(mi);
        RECT work={0,0,GetSystemMetrics(SM_CXSCREEN),GetSystemMetrics(SM_CYSCREEN)};
        HMONITOR mon=MonitorFromPoint(anchor,MONITOR_DEFAULTTONEAREST);
        if(mon&&GetMonitorInfoW(mon,&mi))work=mi.rcWork;
        int px=anchor.x,py=anchor.y;
        if(px+pw>work.right-4)px=std::max(int(work.left+4),int(work.right-pw-4));
        if(py+ph>work.bottom-4)py=std::max(int(work.top+4),int(anchor.y-ph-30));
        if(px<work.left+4)px=work.left+4;
        if(py<work.top+4)py=work.top+4;

        hwnd=studio_i18n::createWindowEx(WS_EX_TOOLWINDOW|WS_EX_TOPMOST,L"MoleculeStudioHaworthPicker",L"糖环投影",
                                         WS_POPUP,px,py,pw,ph,parent,nullptr,inst,this);
        if(!hwnd)return -1;
        const bool hadDriver=bool(testDriver());
        ShowWindow(hwnd,hadDriver?SW_SHOWNA:SW_SHOW);
        if(!hadDriver)SetFocus(hwnd);
        UpdateWindow(hwnd);

        if(hadDriver){
            auto driver=testDriver();
            driver(*this);
            finished=true;
        }else{
            MSG msg={};
            while(!finished&&GetMessageW(&msg,nullptr,0,0)>0){
                if(msg.message==WM_LBUTTONDOWN||msg.message==WM_RBUTTONDOWN||msg.message==WM_MBUTTONDOWN||msg.message==WM_NCLBUTTONDOWN){
                    RECT wr={};GetWindowRect(hwnd,&wr);
                    POINT screenPt={GET_X_LPARAM(msg.lParam),GET_Y_LPARAM(msg.lParam)};
                    if(msg.message!=WM_NCLBUTTONDOWN&&msg.hwnd)ClientToScreen(msg.hwnd,&screenPt);
                    if(!PtInRect(&wr,screenPt)){
                        finished=true;
                        break;
                    }
                }
                if(msg.message==WM_KEYDOWN&&(msg.hwnd!=hwnd)){
                    SendMessageW(hwnd,WM_KEYDOWN,msg.wParam,msg.lParam);
                    continue;
                }
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
        }
        DestroyWindow(hwnd);
        hwnd=nullptr;
        return chosen;
    }
};

} // namespace haworth_picker
