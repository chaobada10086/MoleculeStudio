#pragma once
#include "element_color_settings.hpp"
#include "next/core/contracts.hpp"
#include <functional>
#include <map>
#include <sstream>

// A shared, persisted palette; the selected drawing element belongs to each tab.
namespace elementpalette {
inline Gdiplus::Color rgba(uint32_t color){return Gdiplus::Color(BYTE(color),BYTE(color>>24),BYTE(color>>16),BYTE(color>>8));}
struct Palette {
    HWND bar=nullptr,table=nullptr,owner=nullptr;float scale=1,tableScale=1;int active=0,selected=6,hover=-1,offset=0;
    HDC frameDC=nullptr;HBITMAP frameBitmap=nullptr;HGDIOBJ previousBitmap=nullptr;
    int frameWidth=0,frameHeight=0,frameLanguage=-1,frameSelection=-1;
    unsigned frameSkin=0,tableRedraws=0;
    float frameScale=0;
    bool frameDirty=true;
    void releaseFrame(){
        if(frameDC&&previousBitmap)SelectObject(frameDC,previousBitmap);
        if(frameBitmap)DeleteObject(frameBitmap);
        if(frameDC)DeleteDC(frameDC);
        frameDC=nullptr;frameBitmap=nullptr;previousBitmap=nullptr;frameDirty=true;
    }
    void presentTable(HWND hwnd,HDC target,const RECT& damaged){
        RECT rc;GetClientRect(hwnd,&rc);
        if(rc.right<=0||rc.bottom<=0||IsRectEmpty(&damaged))return;
        if(!frameDC||frameWidth!=rc.right||frameHeight!=rc.bottom){
            releaseFrame();
            frameDC=CreateCompatibleDC(target);frameBitmap=CreateCompatibleBitmap(target,rc.right,rc.bottom);
            if(!frameDC||!frameBitmap){releaseFrame();paint(hwnd,target,true);return;}
            previousBitmap=SelectObject(frameDC,frameBitmap);frameWidth=rc.right;frameHeight=rc.bottom;
        }
        if(frameDirty||frameSelection!=selected||frameScale!=tableScale||
           frameLanguage!=studio_i18n::current()||frameSkin!=studio_ui::skinRevision()){
            paint(hwnd,frameDC,true);++tableRedraws;
            frameSelection=selected;frameScale=tableScale;frameLanguage=studio_i18n::current();
            frameSkin=studio_ui::skinRevision();frameDirty=false;
        }
        BitBlt(target,damaged.left,damaged.top,damaged.right-damaged.left,damaged.bottom-damaged.top,
               frameDC,damaged.left,damaged.top,SRCCOPY);
    }
    int isotope=0,selectedMass=0;
    int pinKey()const{return selected+128*selectedMass;}
    void pick(int key){selected=key%128;selectedMass=key/128;refresh();}
    static std::string nuclide(int key){
        static const char* digits[]={"⁰","¹","²","³","⁴","⁵","⁶","⁷","⁸","⁹"};
        std::string result;if(key>128)for(auto c:std::to_string(key/128))result+=digits[c-'0'];
        return result+symbol(key%128);
    }
    static void detail(Gdiplus::Graphics& g,int key){
        using namespace Gdiplus;int z=key%128;const auto& e=info(z);
        auto state=g.Save();
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
        Color ink(255,30,45,63),muted(255,88,106,126),hair(255,221,228,235);
        auto group=cell(z);
        bool violet=group.x==16||group.y>=8,green=group.x>=12&&!violet;
        Color accent=violet?Color(255,85,63,146):green?Color(255,15,108,92):Color(255,42,83,143);
        Color tint=violet?Color(255,241,237,251):green?Color(255,231,245,240):Color(255,235,242,252);
        auto panel=[&](float x,float y,float w,float h,float radius,Color color,bool stroke){
            GraphicsPath path;float d=radius*2;
            path.AddArc(x,y,d,d,180.f,90.f);path.AddArc(x+w-d,y,d,d,270.f,90.f);
            path.AddArc(x+w-d,y+h-d,d,d,0.f,90.f);path.AddArc(x,y+h-d,d,d,90.f,90.f);path.CloseFigure();
            SolidBrush bg(color);g.FillPath(&bg,&path);if(stroke){Pen p(hair,1);g.DrawPath(&p,&path);}
        };
        auto text=[&](std::string str,RectF r,float size,Color color,bool bold,StringAlignment align,const wchar_t* face){
            int n=MultiByteToWideChar(CP_UTF8,0,str.data(),int(str.size()),nullptr,0);
            if(n<=0)return;std::wstring v(n,L'\0');MultiByteToWideChar(CP_UTF8,0,str.data(),int(str.size()),&v[0],n);
            StringFormat fmt;fmt.SetFormatFlags(StringFormatFlagsNoWrap);fmt.SetAlignment(align);fmt.SetLineAlignment(StringAlignmentCenter);
            int style=bold?FontStyleBold:FontStyleRegular;Font f(face,size,style,UnitPixel);
            RectF measured;g.MeasureString(v.c_str(),n,&f,PointF(0,0),&measured);
            Font fit(face,size*std::min(1.f,(r.Width-2)/std::max(1.f,measured.Width)),style,UnitPixel);
            SolidBrush brush(color);g.DrawString(v.c_str(),n,&fit,r,&fmt,&brush);
        };
        auto nearAlign=StringAlignmentNear,farAlign=StringAlignmentFar;
        auto ui=L"Microsoft YaHei UI",latin=L"Segoe UI";
        auto skin=studio_ui::dialogPalette();
        if(studio_ui::night()){ink=studio_ui::dialogInk();muted=studio_ui::dialogMuted();hair=skin.border;tint=skin.selected;accent=skin.strong;}
        panel(113,78,402,115,10,skin.panel,true);
        panel(121,86,99,99,7,tint,false);
        text(std::to_string(z),RectF(129,90,52,21),13,accent,true,nearAlign,latin);
        text(nuclide(key),RectF(123,105,95,68),key>128?37:49,accent,false,StringAlignmentCenter,L"Cambria");
        std::string name=e.name;auto pos=name.find(' ');auto m=isotopeMass(key);
        if(pos!=std::string::npos){
            text(name.substr(0,pos),RectF(233,82,33,31),20,ink,true,nearAlign,ui);
            text(name.substr(pos+1),RectF(263,84,155,29),15,muted,false,nearAlign,latin);
        }else text(name,RectF(233,82,200,31),18,ink,true,nearAlign,latin);
        if(m)text("中子 "+std::to_string(key/128-z),RectF(419,84,83,29),12,accent,false,farAlign,ui);
        Pen line(hair,1);g.DrawLine(&line,236,115,499,115);
        bool ref=z==43||z==61||(z>=84&&z<=89)||z==91||z>92;
        float step=m?23.f:31.f,y=m?118.f:121.f;
        auto row=[&](const char* label,std::string value,bool cfg){
            text(label,RectF(234,y,74,step),12,muted,false,nearAlign,ui);
            text(value,RectF(306,y,196,step),cfg?15.f:16.f,ink,!cfg,farAlign,cfg?ui:latin);
            y+=step;
        };
        row(ref?"参考质量":"原子量",std::string(e.mass)+(ref?" u":""),false);
        if(m)row("同位素质量",std::string(m)+" u",false);
        row("电子排布",e.orbit,true);
        g.Restore(state);
    }
    std::function<void(int)> choose;
    std::function<void(int)> recolor;
    static constexpr int width=36;
    static const char* symbol(int z){return r62::core::elementSymbol(z);}
    static POINT cell(int z){
        if(z==1)return {0,0};if(z==2)return {17,0};
        if(z<=10)return {z<=4?z-3:z+7,1};
        if(z<=18)return {z<=12?z-11:z-1,2};
        if(z<=36)return {z-19,3};if(z<=54)return {z-37,4};
        if(z<=56)return {z-55,5};if(z<=71)return {z-55,8};
        if(z<=86)return {z-69,5};if(z<=88)return {z-87,6};
        if(z<=103)return {z-87,9};return {z-101,6};
    }
    int hit(float x,float y)const{for(int z=1;z<=118;++z){auto p=cell(z);if(Gdiplus::RectF(22.f+p.x*42.f,76.f+p.y*42.f,39,39).Contains(x,y))return z;}return 0;}
    static void label(Gdiplus::Graphics& g,const std::string& value,Gdiplus::RectF box,float size,Gdiplus::Color color,bool bold=false,bool translate=true){
        Gdiplus::Font font(L"Microsoft YaHei UI",size,bold?Gdiplus::FontStyleBold:Gdiplus::FontStyleRegular,Gdiplus::UnitPixel);Gdiplus::SolidBrush brush(color);Gdiplus::StringFormat fmt;fmt.SetAlignment(Gdiplus::StringAlignmentCenter);fmt.SetLineAlignment(Gdiplus::StringAlignmentCenter);int n=MultiByteToWideChar(CP_UTF8,0,value.c_str(),-1,nullptr,0);std::wstring wide(n,L'\0');MultiByteToWideChar(CP_UTF8,0,value.c_str(),-1,&wide[0],n);wide.resize(n-1);auto text=translate?studio_i18n::tr(wide):wide;if(translate&&studio_i18n::rtl())fmt.SetFormatFlags(Gdiplus::StringFormatFlagsDirectionRightToLeft);Gdiplus::RectF measured;g.MeasureString(text.c_str(),int(text.size()),&font,Gdiplus::PointF(0,0),&measured);if(measured.Width>box.Width-6){float fit=std::max(7.5f,size*(box.Width-6)/measured.Width);Gdiplus::Font fitted(L"Microsoft YaHei UI",fit,bold?Gdiplus::FontStyleBold:Gdiplus::FontStyleRegular,Gdiplus::UnitPixel);g.DrawString(text.c_str(),int(text.size()),&fitted,box,&fmt,&brush);return;}g.DrawString(text.c_str(),int(text.size()),&font,box,&fmt,&brush);
    }
    static void box(Gdiplus::Graphics& g,Gdiplus::RectF r,Gdiplus::Color color){Gdiplus::SolidBrush b(color);g.FillRectangle(&b,r);}
    void refresh(){frameDirty=true;if(bar)InvalidateRect(bar,nullptr,FALSE);if(table)InvalidateRect(table,nullptr,FALSE);}
    void save(){if(!settings().save())studio_i18n::messageBox(table?table:owner,L"无法保存元素栏设置，请检查设置文件是否可写。",L"MoleculeStudio",MB_OK|MB_ICONWARNING);refresh();}
    int capacity()const{RECT rc;GetClientRect(bar,&rc);return std::max(1,int((rc.bottom/scale-66)/30));}
    void paint(HWND hwnd,HDC dc,bool full){
        using namespace Gdiplus;RECT rc;GetClientRect(hwnd,&rc);Bitmap buffer(std::max(1,int(rc.right)),std::max(1,int(rc.bottom)),PixelFormat32bppARGB);{ Graphics g(&buffer);g.SetPageUnit(UnitPixel);float dpi=full?tableScale:scale;g.ScaleTransform(dpi,dpi);g.SetSmoothingMode(SmoothingModeAntiAlias);g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);auto skin=studio_ui::dialogPalette();
        bool porcelain=skin.style==studio_ui::SkinStyle::Minimal;
        bool night=studio_ui::night();
        g.Clear(full?skin.frame:porcelain?skin.frame:skin.rail);
        auto glyph=[&](int z){
            auto c=rgba(settings().color(z));
            return night?studio_ui::mix(c,Color(228,238,251),settings().colors.count(z)?.49:.96):c;
        };
        auto tile=[&](RectF r,Color fill,bool selected){
            if(!porcelain){studio_ui::round(g,r,skin.radius(4,r.Height),fill);return;}
            GraphicsPath path;studio_ui::roundPath(path,r,r.Height*.5f);
            SolidBrush brush(fill);g.FillPath(&brush,&path);
            Pen edge(selected?skin.accent:skin.border,selected?1.3f:.85f);g.DrawPath(&edge,&path);
        };
        if(!full){
            if(porcelain){
                RectF rail(1,2,34,rc.bottom/dpi-4);
                studio_ui::round(g,rail,17,skin.panel);
                GraphicsPath rim;studio_ui::roundPath(rim,rail,17);Pen edge(skin.border,1);g.DrawPath(&edge,&rim);
            }else{Pen edge(skin.border,1);g.DrawLine(&edge,0.f,0.f,0.f,rc.bottom/dpi);}
            RectF icon(4,5,28,28);tile(icon,hover==0?skin.selected:skin.hover,hover==0);
            // Miniature periodic table: s block, lower d block, raised p block
            // and detached f-block line. Draw on a 24-DIP grid for a crisp silhouette.
            const float left=6.5f,top=11.f;
            for(int row=0;row<4;++row){
                for(int col=0;col<8;++col){
                    bool occupied=row==0?(col==0||col==7):row==1?(col<2||col>=5):true;
                    if(occupied)box(g,RectF(left+col*2.9f,top+row*3.1f,2.3f,2.5f),skin.strong);
                }
            }
            box(g,RectF(left+5.8f,top+13.2f,13.8f,1.7f),skin.accent);
            int cap=capacity();offset=std::max(0,std::min(offset,std::max(0,int(settings().pins.size())-cap)));
            for(int i=0;i<cap&&offset+i<int(settings().pins.size());++i){int key=settings().pins[offset+i],z=key%128;bool on=active==z&&isotope==key/128;RectF r(4,40.f+i*30,28,28);if(porcelain||on||hover==i+1)tile(r,on?skin.selected:hover==i+1?skin.hover:skin.panel,on);label(g,nuclide(key),r,key>128?11:14,glyph(z),on,false);if(settings().colors.count(z))box(g,RectF(10,r.GetBottom()-3,16,2),rgba(settings().color(z)));}
            if(int(settings().pins.size())>cap){label(g,"‹",RectF(2,rc.bottom/dpi-25,16,23),17,skin.accent,false,false);label(g,"›",RectF(18,rc.bottom/dpi-25,16,23),17,skin.accent,false,false);}
        }else{
            label(g,"元素周期表",RectF(22,22,756,32),20,skin.strong,true);
            for(int z=1;z<=118;++z){auto p=cell(z);RectF r(22.f+p.x*42,76.f+p.y*42,39,39);Color fill=Color(255,238,243,250);if(p.y>=8)fill=Color(255,244,239,249);else if(p.x>=12)fill=Color(255,233,246,240);fill=studio_ui::mix(skin.panel,fill,night?.09:.55);if(z==selected)fill=skin.selected;
                if(porcelain){GraphicsPath rim;studio_ui::roundPath(rim,r,8);SolidBrush bg(fill);g.FillPath(&bg,&rim);Pen edge(z==selected?skin.accent:skin.border,z==selected?2.f:.6f);g.DrawPath(&edge,&rim);}
                else{box(g,r,fill);Pen edge(z==selected?skin.accent:skin.border,z==selected?2.f:.6f);g.DrawRectangle(&edge,r);}label(g,std::to_string(z),RectF(r.X+2,r.Y+1,25,11),7.5f,studio_ui::dialogMuted(),false,false);label(g,symbol(z),RectF(r.X,r.Y+9,39,26),15,glyph(z),true,false);if(settings().pinned(z))box(g,RectF(r.GetRight()-6,r.Y+4,3,3),skin.accent);}
            label(g,"57–71",RectF(106,286,39,39),9,skin.strong,false,false);label(g,"89–103",RectF(106,328,39,39),9,skin.strong,false,false);
            detail(g,pinKey());
            const char* names[]={selectedMass?"使用同位素":"使用元素",settings().pinned(pinKey())?"取消固定":"固定到侧栏","元素颜色…","恢复默认颜色","同位素…"};
            for(int i=0;i<5;++i){RectF r(22.f+i*151,510,145,32);tile(r,i==0?skin.accent:skin.panel,i==0);label(g,names[i],r,12,i==0?Color::White:skin.strong,i==0);}
            label(g,"点击元素后选择操作；Enter 使用，Space 固定 / 取消固定，Esc 关闭",RectF(22,555,756,25),11,studio_ui::dialogMuted());
        }
        } // Release the bitmap drawing context before presenting its pixels.
        // Copy physical pixels 1:1. The natural-size overload applies image DPI again on a scaled display.
        Graphics dest(dc);
        dest.SetPageUnit(UnitPixel);
        dest.DrawImage(&buffer,Rect(0,0,rc.right,rc.bottom),0,0,rc.right,rc.bottom,UnitPixel);
    }
    void action(int command){
        if(command==4){
            struct Choice{int z,mass;const wchar_t* label;};
            static const Choice choices[]={{1,2,L"D (²H)"},{1,3,L"T (³H)"},{5,10,L"¹⁰B"},{5,11,L"¹¹B"},{6,13,L"¹³C"},{6,14,L"¹⁴C"},{7,15,L"¹⁵N"},{8,17,L"¹⁷O"},{8,18,L"¹⁸O"},{9,19,L"¹⁹F"},{14,29,L"²⁹Si"},{15,31,L"³¹P"},{16,34,L"³⁴S"},{17,37,L"³⁷Cl"},{35,81,L"⁸¹Br"}};
            HMENU menu=CreatePopupMenu();
            for(unsigned i=0;i<sizeof(choices)/sizeof(*choices);++i)AppendMenuW(menu,MF_STRING,i+1,choices[i].label);
            POINT p;GetCursorPos(&p);int id=TrackPopupMenu(menu,TPM_RETURNCMD,p.x,p.y,0,table,nullptr);DestroyMenu(menu);
            if(id){auto choice=choices[id-1];pick(choice.z+128*choice.mass);}
        }
        if(command==0){isotope=selectedMass;active=selected;if(choose)choose(selected);ShowWindow(table,SW_HIDE);SetFocus(owner);}
        if(command==1){auto& pins=settings().pins;auto it=std::find(pins.begin(),pins.end(),pinKey());if(it==pins.end()){pins.push_back(pinKey());offset=std::max(0,int(pins.size())-capacity());}else pins.erase(it);save();}
        if(command==2){
            studio_ui::ColorPickerOptions opts;
            opts.owner=table?table:owner;
            opts.title=L"元素颜色";
            opts.initialColor=settings().color(selected);
            opts.showReset=true;
            opts.resetLabel=L"恢复默认颜色";
            if(table&&IsWindow(table)){
                POINT tl={int(std::floor((22.f+2*151.f)*tableScale)),int(std::floor(510.f*tableScale))};
                POINT br={int(std::ceil((22.f+2*151.f+145.f)*tableScale)),int(std::ceil(542.f*tableScale))};
                ClientToScreen(table,&tl);ClientToScreen(table,&br);
                opts.anchorRect={tl.x,tl.y,br.x,br.y};
                opts.hasAnchorRect=true;
            }
            auto res=studio_ui::pickColor(opts);
            if(res.action==studio_ui::ColorPickerAction::ColorSelected){
                settings().colors[selected]=(res.color&0xFFFFFF00u)|255u;
                save();if(recolor)recolor(selected);
            }else if(res.action==studio_ui::ColorPickerAction::Reset){
                settings().colors.erase(selected);
                save();if(recolor)recolor(selected);
            }
        }
        if(command==3){settings().colors.erase(selected);save();if(recolor)recolor(selected);}
    }
    static LRESULT CALLBACK proc(HWND h,UINT m,WPARAM w,LPARAM l){
        Palette* self=(Palette*)GetWindowLongPtrW(h,GWLP_USERDATA);if(m==WM_NCCREATE){self=(Palette*)((CREATESTRUCTW*)l)->lpCreateParams;SetWindowLongPtrW(h,GWLP_USERDATA,(LONG_PTR)self);}if(!self)return DefWindowProcW(h,m,w,l);bool full=h==self->table;float dpi=full?self->tableScale:self->scale;
        switch(m){
        case WM_ERASEBKGND:return 1;
        case WM_NCDESTROY:if(full){self->releaseFrame();self->table=nullptr;}break;
        case WM_PAINT:{PAINTSTRUCT ps;auto dc=BeginPaint(h,&ps);if(full)self->presentTable(h,dc,ps.rcPaint);else self->paint(h,dc,false);EndPaint(h,&ps);return 0;}
        case WM_CLOSE:ShowWindow(h,SW_HIDE);return 0;
        case WM_MOUSEMOVE:if(!full){int y=int(GET_Y_LPARAM(l)/dpi);int next=y<36?0:y>=40?(y-40)/30+1:-1;if(next==self->hover)return 0;self->hover=next;TRACKMOUSEEVENT t={sizeof(t),TME_LEAVE,h,0};TrackMouseEvent(&t);InvalidateRect(h,nullptr,FALSE);}return 0;
        case WM_MOUSELEAVE:if(!full&&self->hover!=-1){self->hover=-1;InvalidateRect(h,nullptr,FALSE);}return 0;
        case WM_MOUSEWHEEL:if(!full){self->offset+=GET_WHEEL_DELTA_WPARAM(w)>0?-3:3;InvalidateRect(h,nullptr,FALSE);}return 0;
        case WM_LBUTTONDOWN:{float x=GET_X_LPARAM(l)/dpi,y=GET_Y_LPARAM(l)/dpi;
            if(full){if(int z=self->hit(x,y)){self->pick(z);}else if(y>=510&&y<=542&&x>=22&&x<777)self->action(int((x-22)/151));}
            else if(y<36)self->show();else {RECT rc;GetClientRect(h,&rc);if(y>rc.bottom/dpi-25&&int(settings().pins.size())>self->capacity()){self->offset+=x<18?-self->capacity():self->capacity();self->refresh();}else if(y>=40){int index=self->offset+int((y-40)/30);if(index<int(settings().pins.size())&&int((y-40)/30)<self->capacity()){self->pick(settings().pins[index]);self->isotope=self->selectedMass;self->active=self->selected;if(self->choose)self->choose(self->active);self->refresh();}}}return 0;}
        case WM_RBUTTONUP:if(!full){int row=int((GET_Y_LPARAM(l)/dpi-40)/30);if(GET_Y_LPARAM(l)/dpi>=40&&row>=0&&row<self->capacity()&&row+self->offset<int(settings().pins.size()))self->pick(settings().pins[row+self->offset]);self->show();}return 0;
        case WM_KEYDOWN:if(w==VK_ESCAPE){if(full)ShowWindow(h,SW_HIDE);SetFocus(self->owner);return 0;}if(full){if(w==VK_RETURN)self->action(0);else if(w==VK_SPACE)self->action(1);else if(w==VK_LEFT||w==VK_UP)self->pick(std::max(1,self->selected-1));else if(w==VK_RIGHT||w==VK_DOWN)self->pick(std::min(118,self->selected+1));self->refresh();return 0;}break;
        }return DefWindowProcW(h,m,w,l);
    }
    static void registerClass(){static bool registered=false;if(registered)return;WNDCLASSW wc={};wc.lpfnWndProc=proc;wc.hInstance=GetModuleHandleW(nullptr);wc.hCursor=LoadCursorW(nullptr,MAKEINTRESOURCEW(32512));wc.lpszClassName=L"MoleculeStudioElementPalette";RegisterClassW(&wc);registered=true;}
    void attach(HWND parent){owner=parent;registerClass();bar=studio_i18n::createWindowEx(0,L"MoleculeStudioElementPalette",L"元素快捷栏",WS_CHILD|WS_VISIBLE,0,0,36,300,parent,nullptr,GetModuleHandleW(nullptr),this);}
    void show(){
        if(!table){MONITORINFO monitor={sizeof(monitor)};GetMonitorInfoW(MonitorFromWindow(owner,MONITOR_DEFAULTTONEAREST),&monitor);tableScale=std::min(GetDpiForWindow(owner)/96.f,std::min((monitor.rcWork.right-monitor.rcWork.left-40)/816.f,(monitor.rcWork.bottom-monitor.rcWork.top-80)/600.f));registerClass();table=studio_i18n::createWindowEx(WS_EX_TOOLWINDOW,L"MoleculeStudioElementPalette",L"元素周期表",WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU,int(monitor.rcWork.left+30),int(monitor.rcWork.top+30),int(804*tableScale),int(600*tableScale)+GetSystemMetrics(SM_CYCAPTION),owner,nullptr,GetModuleHandleW(nullptr),this);}
        ShowWindow(table,SW_SHOW);SetForegroundWindow(table);SetFocus(table);refresh();
    }
};
}
