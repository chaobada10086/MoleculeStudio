#pragma once
#include "ui_language.hpp"
#include <array>
#include <cmath>
#include <sstream>
namespace studio_ui {
inline std::map<std::pair<float,bool>,std::unique_ptr<Font>>& fontCache(){static std::map<std::pair<float,bool>,std::unique_ptr<Font>> fonts;return fonts;}
inline void clearFonts(){fontCache().clear();}
inline Font* cachedFont(float size,bool bold){auto& f=fontCache()[{size,bold}];if(!f)f.reset(new Font(L"Microsoft YaHei UI",size,bold?FontStyleBold:FontStyleRegular,UnitPixel));return f.get();}

enum class SkinStyle { Classic, Night, Islands, Paper, Print, Minimal };
struct SkinPreset {
    const wchar_t* name; COLORREF color; SkinStyle style;
    SkinPreset(const wchar_t* n,COLORREF c,SkinStyle s=SkinStyle::Classic):name(n),color(c),style(s){}
};
constexpr size_t skinCount=10;
inline const std::array<SkinPreset,skinCount>& skinPresets(){
    static const std::array<SkinPreset,skinCount> presets={{
        {L"柔和蓝",RGB(64,98,190)}, {L"GPT 绿",RGB(23,117,109)},
        {L"岩板紫",RGB(113,86,161)}, {L"琥珀棕",RGB(158,91,37)},
        {L"石墨灰",RGB(76,94,107)},
        {L"深灰 CAD",RGB(43,125,206),SkinStyle::Night},
        {L"浮岛",RGB(0,127,105),SkinStyle::Islands},
        {L"手稿",RGB(163,67,37),SkinStyle::Paper},
        {L"彩印",RGB(200,47,64),SkinStyle::Print},
        {L"白瓷",RGB(36,77,170),SkinStyle::Minimal}
    }};
    return presets;
}
struct CanvasPreferences {
    bool cadMarquee=false;
    int cursorStyle=0;
    // Preset, plain/Ctrl/Shift/Alt wheel, drag binding, reverse zoom, background.
    std::array<int,8> values={{0,0,0,0,0,0,0,0}};
    void preset(int n){
        static const int presets[][7]={
            {0,0,0,0,0,0,0},{1,0,0,1,2,0,0},{2,0,0,1,2,1,1},
            {3,1,2,2,0,2,0},{4,1,0,2,2,0,0},{5,1,0,2,2,3,0}};
        if(n>=0&&n<6)std::copy(presets[n],presets[n]+7,values.begin());
        else values[0]=6;
    }
    void load(const std::wstring& path){
        cadMarquee=GetPrivateProfileIntW(L"Canvas",L"CadMarquee",0,path.c_str())!=0;
        int cursor=int(GetPrivateProfileIntW(L"Canvas",L"CursorStyle",0,path.c_str()));
        cursorStyle=(cursor>=0&&cursor<=2)?cursor:0;
        wchar_t buf[96]={};GetPrivateProfileStringW(L"Canvas",L"Controls",L"",buf,96,path.c_str());
        std::wistringstream in(buf);auto tmp=values;int limits[]={6,3,3,3,3,4,1,2};
        for(size_t i=0;i<tmp.size();++i)if(!(in>>tmp[i])||tmp[i]<0||tmp[i]>limits[i])return;
        values=tmp;
    }
    bool save(const std::wstring& path)const{
        std::wstring v;for(int i:values)v+=std::to_wstring(i)+L" ";
        int cursor=(cursorStyle>=0&&cursorStyle<=2)?cursorStyle:0;
        return WritePrivateProfileStringW(L"Canvas",L"CadMarquee",cadMarquee?L"1":L"0",path.c_str())&&
               WritePrivateProfileStringW(L"Canvas",L"CursorStyle",std::to_wstring(cursor).c_str(),path.c_str())&&
               WritePrivateProfileStringW(L"Canvas",L"Controls",v.c_str(),path.c_str())!=FALSE;
    }
};
struct SkinSettings {
    CanvasPreferences canvas;
    size_t selected=0;
    std::array<COLORREF,skinCount> colors;
    // CLR_INVALID retains the original surface treatment for each preset.
    std::array<COLORREF,skinCount> themes;
    size_t classic=0;
    SkinSettings(){themes.fill(CLR_INVALID);for(size_t i=0;i<colors.size();++i)colors[i]=skinPresets()[i].color;}
    static SkinSettings load(const std::wstring& path){
        wchar_t value[256]={};
        GetPrivateProfileStringW(L"Skin",L"Palette",L"",value,256,path.c_str());
        std::wistringstream input(value);
        SkinSettings result;
        if(!(input>>result.selected))return SkinSettings();
        std::array<COLORREF,21> saved={};size_t count=0;
        while(count<saved.size()&&(input>>saved[count])){
            if(saved[count]>0xFFFFFF&&!(count>=11&&saved[count]==CLR_INVALID))return SkinSettings();
            ++count;
        }
        if(count==21){
            if(saved[10]>=5)return SkinSettings();
            result.classic=saved[10];
            std::copy(saved.begin()+11,saved.end(),result.themes.begin());
            count=10;
        }
        if((count!=5&&count!=8&&count!=10&&count!=11)||result.selected>=count)return SkinSettings();
        // r64 stored a retired preset before Print and Minimal.
        if(count==11)result.selected=result.selected==8?5:result.selected>8?result.selected-1:result.selected;
        for(size_t i=0;i<result.colors.size()&&i<count;++i){
            auto c=saved[i+(count==11&&i>=8)];
            if(count!=10&&((i==5&&(c==RGB(0,205,229)||c==RGB(26,104,211)))||
                          (i==9&&c==RGB(48,67,78))))continue;
            result.colors[i]=c;
        }
        result.canvas.load(path);
        if(result.selected<5)result.classic=result.selected;
        return result;
    }
    bool save(const std::wstring& path)const{
        std::wstring value=std::to_wstring(selected);
        for(auto color:colors)value+=L" "+std::to_wstring(color);
        value+=L" "+std::to_wstring(selected<5?selected:classic);
        for(auto color:themes)value+=L" "+std::to_wstring(color);
        return canvas.save(path)&&WritePrivateProfileStringW(L"Skin",L"Palette",value.c_str(),path.c_str())!=FALSE;
    }
};
inline SkinSettings& currentSkin(){
    static SkinSettings settings=SkinSettings::load(studio_i18n::path());
    return settings;
}
inline Color fromColorRef(COLORREF color){return Color(255,GetRValue(color),GetGValue(color),GetBValue(color));}
inline Color mix(Color a,Color b,double t){
    auto blend=[t](BYTE x,BYTE y){return BYTE(std::lround(x+(y-x)*t));};
    return Color(255,blend(a.GetR(),b.GetR()),blend(a.GetG(),b.GetG()),blend(a.GetB(),b.GetB()));
}
struct SkinColors {
    Color accent,strong,selected,hover,soft,frame,tab,border;
    SkinStyle style;
    Color panel,rail;
    COLORREF themeColor=CLR_INVALID;
    explicit SkinColors(COLORREF color,SkinStyle design=SkinStyle::Classic):style(design){
        Color base=fromColorRef(color), white(Color::White);
        accent=base;
        auto linear=[](double v){v/=255;return v<=.04045?v/12.92:std::pow((v+.055)/1.055,2.4);};
        auto luminance=[&](Color c){return .2126*linear(c.GetR())+.7152*linear(c.GetG())+.0722*linear(c.GetB());};
        // Keep white text readable even when the user picks a very light color.
        while(luminance(accent)>.1833)accent=mix(accent,Color(Color::Black),.07);
        strong=mix(accent,Color(Color::Black),.20);
        selected=mix(white,base,.19);
        hover=mix(white,base,.105);
        soft=mix(white,base,.045);
        frame=mix(Color(255,246,247,249),base,.036);
        tab=mix(Color(255,243,244,246),base,.075);
        border=mix(Color(255,221,225,231),base,.105);
        panel=rail=white;
        if(style==SkinStyle::Night){
            // The ribbon is composited into a dark surface after icon rendering.
            frame=Color(246,248,250);tab=Color(250,251,252);panel=Color(234,238,242);
            rail=Color(46,55,68);border=Color(190,201,213);
            selected=mix(white,accent,.30);hover=mix(white,accent,.19);
        }else if(style==SkinStyle::Print){
            frame=Color(255,244,221);tab=Color(247,222,180);panel=Color(255,253,241);
            rail=panel;border=Color(56,46,49);selected=Color(255,216,88);hover=Color(255,233,166);
        }else if(style==SkinStyle::Minimal){
            panel=rail=white;tab=Color(230,237,248);frame=Color(241,245,251);
            border=Color(185,201,226);soft=white;
            selected=mix(white,accent,.12);hover=mix(white,accent,.07);
        }else if(style==SkinStyle::Islands){
            frame=Color(255,232,244,241);tab=Color(255,217,236,232);
            border=Color(255,187,214,208);soft=mix(white,accent,.055);
        }else if(style==SkinStyle::Paper){
            frame=Color(255,245,240,228);tab=Color(255,234,226,207);
            rail=panel=Color(255,255,252,244);border=Color(255,204,192,166);
            soft=Color(255,250,246,236);hover=mix(panel,accent,.10);selected=mix(panel,accent,.16);
        }
    }
    float radius(float original,float h)const{
        if(style==SkinStyle::Print)return 1.f;
        if(style==SkinStyle::Minimal)return h*.5f;
        if(style==SkinStyle::Islands)return h*.5f;
        if(style==SkinStyle::Paper)return std::min(1.5f,h*.25f);
        return style==SkinStyle::Night?std::min(4.f,h*.25f):original;
    }
};
inline COLORREF defaultTheme(size_t index){
    const auto& preset=skinPresets()[index];
    if(preset.style==SkinStyle::Night)return RGB(42,50,63);
    auto c=SkinColors(preset.color,preset.style).frame;
    return RGB(c.GetR(),c.GetG(),c.GetB());
}
inline SkinColors paletteFor(const SkinSettings& settings,size_t index){
    SkinColors s(settings.colors[index],skinPresets()[index].style);
    if(s.style==SkinStyle::Classic){
        // Changing the accent alone must not change the toolbar background.
        auto surfaces=SkinColors(skinPresets()[index].color);
        s.frame=surfaces.frame;s.tab=surfaces.tab;s.border=surfaces.border;
    }
    auto tint=settings.themes[index];
    if(tint==CLR_INVALID||tint==defaultTheme(index))return s;
    s.themeColor=tint;
    Color base=fromColorRef(tint);
    if(s.style==SkinStyle::Night){
        // Keep the pre-composition ribbon light. Tint the dark surfaces after conversion.
        while(std::max({base.GetR(),base.GetG(),base.GetB()})>100)base=mix(base,Color(Color::Black),.1);
        s.themeColor=RGB(base.GetR(),base.GetG(),base.GetB());
        s.rail=mix(base,Color(Color::White),.035);
    }else{
        while(std::min({base.GetR(),base.GetG(),base.GetB()})<194)base=mix(base,Color(Color::White),.12);
        s.frame=base;s.tab=mix(base,Color(Color::Black),.055);
        s.panel=mix(base,Color(Color::White),.76);
        s.rail=mix(base,Color(Color::White),.55);
        s.soft=mix(base,Color(Color::White),.38);
        if(s.style!=SkinStyle::Print)s.border=mix(base,Color(Color::Black),.20);
    }
    return s;
}
inline SkinColors& skinColors(){
    const auto& settings=currentSkin();
    static SkinColors colors=paletteFor(settings,settings.selected);
    return colors;
}
// Convert only the invalidated chrome band, including pre-rendered tool icons.
// The underlying palette stays suitable for white preview cards and print dialogs.
inline void cadChrome(Bitmap& band){
    auto tint=skinColors().themeColor;
    if(tint==CLR_INVALID)tint=RGB(42,50,63);
    BitmapData data={};Rect area(0,0,int(band.GetWidth()),int(band.GetHeight()));
    if(band.LockBits(&area,ImageLockModeRead|ImageLockModeWrite,PixelFormat32bppARGB,&data)!=Ok)return;
    for(int y=0;y<area.Height;++y){
        auto row=reinterpret_cast<BYTE*>(data.Scan0)+y*data.Stride;
        for(int x=0;x<area.Width;++x,row+=4){
            int r=row[2],g=row[1],b=row[0],v=(r+g*2+b)/4;
            int hi=std::max({r,g,b}),lo=std::min({r,g,b});
            if(hi-lo>42){
                if(r>g+40&&r>b+40){row[2]=244;row[1]=BYTE(g>105?184:121);row[0]=BYTE(g>105?92:116);}
                else if(v>150){row[2]=55;row[1]=87;row[0]=122;}
                else{
                    // Preserve the preset accent and semantic icon colors at a softer contrast.
                    row[2]=BYTE(106+132*(r-lo)/(hi-lo));
                    row[1]=BYTE(120+106*(g-lo)/(hi-lo));
                    row[0]=BYTE(130+115*(b-lo)/(hi-lo));
                }
            }else{
                int tone=std::max(0,std::min(212,245-v));
                row[2]=BYTE(std::min(255,GetRValue(tint)+tone*87/100));row[1]=BYTE(std::min(255,GetGValue(tint)+tone*86/100));row[0]=BYTE(std::min(255,GetBValue(tint)+tone*83/100));
            }
        }
    }
    band.UnlockBits(&data);
}
inline bool night(){return skinColors().style==SkinStyle::Night;}
inline SkinColors dialogPalette(){
    auto s=skinColors();
    if(s.style==SkinStyle::Night){
        s.frame=Color(38,46,57);s.panel=Color(50,60,73);s.border=Color(80,96,115);
        s.soft=Color(58,70,85);s.hover=Color(66,83,103);s.selected=Color(52,84,120);
        if(s.themeColor!=CLR_INVALID){
            s.frame=fromColorRef(s.themeColor);
            s.panel=mix(s.frame,Color(Color::White),.055);
            s.soft=mix(s.frame,Color(Color::White),.095);
            s.border=mix(s.frame,Color(Color::White),.21);
        }
        s.strong=mix(Color(222,241,255),s.accent,.22);
    }
    return s;
}
inline Color dialogInk(){return night()?Color(229,236,245):Color(32,43,61);}
inline Color dialogMuted(){return night()?Color(177,193,212):Color(87,105,131);}
inline unsigned& skinRevision(){static unsigned revision=0;return revision;}
inline void styleDialog(HWND h);
inline void applySkin(const SkinSettings& settings){
    currentSkin()=settings;
    skinColors()=paletteFor(settings,settings.selected);
    ++skinRevision();
    EnumThreadWindows(GetCurrentThreadId(),[](HWND window,LPARAM)->BOOL{
        if(GetPropW(window,L"MoleculeStudioDialogReady"))styleDialog(window);
        RedrawWindow(window,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN);
        return TRUE;
    },0);
}
inline Color accent(){return skinColors().accent;}
inline Color ink(){return Color(255,34,48,59);}
inline Color muted(){return Color(255,105,121,133);}
inline Color background(){return skinColors().frame;}
inline void roundPath(GraphicsPath& path,RectF r,float radius){
    float d=radius*2;path.AddArc(r.X,r.Y,d,d,180,90);path.AddArc(r.GetRight()-d,r.Y,d,d,270,90);path.AddArc(r.GetRight()-d,r.GetBottom()-d,d,d,0,90);path.AddArc(r.X,r.GetBottom()-d,d,d,90,90);path.CloseFigure();
}
inline void round(Graphics& g,RectF r,float radius,Color fill){
    GraphicsPath path;roundPath(path,r,radius);SolidBrush brush(fill);g.FillPath(&brush,&path);
}
// Shared by the live ribbon and the settings thumbnails.
inline Color selectedTab(Graphics& g,RectF r,const SkinColors& s){
    if(s.style==SkinStyle::Minimal){
        r.Inflate(-1,-1);GraphicsPath contour;roundPath(contour,r,r.Height*.5f);
        SolidBrush glaze(Color(255,255,255));g.FillPath(&glaze,&contour);
        Pen rim(s.accent,1.2f);g.DrawPath(&rim,&contour);return s.strong;
    }
    if(s.style==SkinStyle::Print){
        round(g,RectF(r.X+2,r.Y+2,r.Width-2,r.Height-2),1,s.border);
        round(g,RectF(r.X,r.Y,r.Width-2,r.Height-2),1,s.accent);return Color(Color::White);
    }
    if(s.style==SkinStyle::Paper){
        round(g,RectF(r.X+3,r.GetBottom()-2,r.Width-6,2),1,s.accent);
        return s.strong;
    }
    if(s.style==SkinStyle::Night){
        round(g,r,2,s.selected);
        round(g,RectF(r.X+2,r.GetBottom()-2,r.Width-4,2),1,s.accent);return s.strong;
    }else round(g,r,s.radius(5,r.Height),s.accent);
    return Color(Color::White);
}
inline void ribbonPanel(Graphics& g,RectF r,const SkinColors& s){
    if(s.style==SkinStyle::Minimal){
        r.Inflate(-3,-2);
        round(g,RectF(r.X,r.Y+1.6f,r.Width,r.Height),9,Color(68,117,142,183));
        LinearGradientBrush glaze(r,Color(255,255,255),Color(247,250,255),90.f);
        GraphicsPath face;roundPath(face,r,9);g.FillPath(&glaze,&face);
        Pen rim(Color(206,218,238),1);g.DrawPath(&rim,&face);
        return;
    }
    if(s.style==SkinStyle::Print){
        r.Inflate(-3,-3);round(g,RectF(r.X+2,r.Y+2,r.Width,r.Height),1,s.border);
        round(g,r,1,s.panel);Pen edge(s.border,1.25f);g.DrawRectangle(&edge,r);
        return;
    }
    if(s.style==SkinStyle::Islands){
        r.Inflate(-2,-1.5f);
        round(g,RectF(r.X,r.Y+1.5f,r.Width,r.Height),12,Color(31,22,83,74));
        round(g,r,12,s.panel);return;
    }
    SolidBrush fill(s.panel);g.FillRectangle(&fill,r);
    Pen divider(s.border,1);
    if(s.style==SkinStyle::Night){
        SolidBrush strip(s.soft);g.FillRectangle(&strip,r.X,r.GetBottom()-17,r.Width,17.f);
        g.DrawLine(&divider,r.GetRight()-1,r.Y,r.GetRight()-1,r.GetBottom());
    }else if(s.style==SkinStyle::Paper){
        g.DrawLine(&divider,r.X,r.Y,r.GetRight(),r.Y);
        g.DrawLine(&divider,r.X,r.GetBottom()-1,r.GetRight(),r.GetBottom()-1);
        divider.SetDashStyle(DashStyleDash);
        g.DrawLine(&divider,r.GetRight()-1,r.Y+4,r.GetRight()-1,r.GetBottom()-4);
    }else g.DrawLine(&divider,r.GetRight()-1,r.Y+7,r.GetRight()-1,r.GetBottom()-7);
}
inline void activeTool(Graphics& g,RectF r,const SkinColors& s){
    round(g,r,s.radius(4,std::min(r.Width,r.Height)),s.selected);
    if(s.style==SkinStyle::Print){Pen edge(s.border,1.2f);r.Inflate(-1,-1);g.DrawRectangle(&edge,r);}
    if(s.style==SkinStyle::Minimal){
        r.Inflate(-1,-1);GraphicsPath rim;roundPath(rim,r,std::min(r.Height,r.Width)*.5f);
        Pen edge(s.accent,1.1f);g.DrawPath(&edge,&rim);
    }
    if(s.style==SkinStyle::Paper)round(g,RectF(r.X,r.Y+2,2,r.Height-4),1,s.accent);
    if(s.style==SkinStyle::Night)round(g,RectF(r.X+4,r.GetBottom()-2,r.Width-8,2),1,s.accent);
}
// Keep pointer feedback visible on both white tools and the tinted window frame.
inline COLORREF nativeColor(Color c){return RGB(c.GetR(),c.GetG(),c.GetB());}
inline bool pointerOver(HWND hwnd){
    if(!hwnd||!IsWindowEnabled(hwnd))return false;
    POINT pt;
    return GetCursorPos(&pt)&&WindowFromPoint(pt)==hwnd;
}
// Native and owner-drawn controls share the same rollover invalidation.
inline LRESULT CALLBACK rolloverProc(HWND h,UINT msg,WPARAM w,LPARAM l,UINT_PTR id,DWORD_PTR tracking){
    if(msg==WM_MOUSEMOVE&&!tracking){
        TRACKMOUSEEVENT event={sizeof(event),TME_LEAVE,h,0};
        if(TrackMouseEvent(&event)){
            SetWindowSubclass(h,rolloverProc,id,1);
            InvalidateRect(h,nullptr,FALSE);
        }
    }else if(msg==WM_MOUSELEAVE){
        SetWindowSubclass(h,rolloverProc,id,0);
        InvalidateRect(h,nullptr,FALSE);
    }else if(msg==WM_NCDESTROY)RemoveWindowSubclass(h,rolloverProc,id);
    return DefSubclassProc(h,msg,w,l);
}
inline void trackButton(HWND h){if(h)SetWindowSubclass(h,rolloverProc,0x518A,0);}
inline void pointerTile(Graphics& g,RectF rect,bool selected=false,float radius=4.f){
    if(rect.Width<4||rect.Height<4||!g.IsVisible(rect))return;
    auto& palette=skinColors();
    RectF inner(rect.X+.6f,rect.Y+.6f,rect.Width-1.2f,rect.Height-1.2f);
    GraphicsPath path;roundPath(path,inner,palette.radius(radius,std::min(inner.Height,inner.Width)));
    SolidBrush bg(mix(Color(Color::White),palette.accent,selected?.29:.16));
    Pen edge(selected?palette.strong:mix(Color(Color::White),palette.accent,.76),1.15f);
    g.FillPath(&bg,&path);g.DrawPath(&edge,&path);
}
inline void label(Graphics& g,const std::wstring& text,RectF r,float size,Color color,bool bold=false,bool center=false,bool literal=false){
    if(!g.IsVisible(r))return;Font* f=cachedFont(size,bold);SolidBrush b(color);StringFormat format;format.SetFormatFlags(StringFormatFlagsNoWrap|(studio_i18n::rtl()?StringFormatFlagsDirectionRightToLeft:0));format.SetLineAlignment(StringAlignmentCenter);format.SetTrimming(StringTrimmingEllipsisCharacter);if(studio_i18n::rtl())format.SetAlignment(StringAlignmentFar);if(center)format.SetAlignment(StringAlignmentCenter);auto localized=literal?text:studio_i18n::tr(text);g.DrawString(localized.c_str(),int(localized.size()),f,r,&format,&b);
}
inline bool button(DRAWITEMSTRUCT* item,bool primary=false,bool selected=false,float customScale=0,bool toolbar=false){
    if(item->CtlType!=ODT_BUTTON)return false;Graphics g(item->hDC);g.SetSmoothingMode(SmoothingModeAntiAlias);g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
    auto theme=dialogPalette();
    float dpi=customScale>0?customScale:GetDpiForWindow(item->hwndItem)/96.f;RectF r(0,0,float(item->rcItem.right),float(item->rcItem.bottom));SolidBrush bg((toolbar||GetPropW(item->hwndItem,L"Studio.CanvasAction"))?theme.panel:theme.frame);g.FillRectangle(&bg,r);
    bool disabled=(item->itemState&ODS_DISABLED)!=0,pressed=(item->itemState&ODS_SELECTED)!=0;
    // Secondary buttons must read as buttons, not as plain text: give them a tinted
    // surface and a visible outline on the white settings pages.
    Color fill=primary?accent():selected?theme.selected:theme.soft;
    Color border=primary?theme.strong:theme.border;
    if(pressed)fill=primary?theme.strong:theme.selected;if(disabled){fill=mix(theme.frame,theme.panel,.55);border=theme.border;}
    if(toolbar&&!disabled)fill=pressed?theme.selected:selected?theme.hover:theme.soft;
    const bool hot=!disabled&&pointerOver(item->hwndItem);
    if(night()&&!disabled){if(pressed||hot)fill=primary?Color(43,111,173):theme.hover;}
    else if(hot&&!pressed){
        fill=primary?theme.strong:mix(Color(Color::White),accent(),selected?.25:.14);
        border=accent();
    }
    if(!disabled&&pressed)border=theme.strong;
    GraphicsPath shape;roundPath(shape,RectF(1,1,r.Width-2,r.Height-2),theme.radius(toolbar?4.f:6.f,std::min(r.Width-2,r.Height-2)/dpi)*dpi);
    SolidBrush brush(fill);g.FillPath(&brush,&shape);
    if(!toolbar||hot||pressed){Pen outline(border,(hot?1.25f:1.f)*dpi);g.DrawPath(&outline,&shape);}
    int n=studio_i18n::getWindowTextLength(item->hwndItem);std::wstring value(size_t(n)+1,0);studio_i18n::getWindowText(item->hwndItem,&value[0],n+1);value.resize(n);
    float size=12.5f*dpi;bool literal=studio_i18n::protectedText(item->hwndItem);auto localized=literal?value:studio_i18n::tr(value);RectF bounds;StringFormat measure;measure.SetFormatFlags(StringFormatFlagsNoWrap);
    g.MeasureString(localized.c_str(),int(localized.size()),cachedFont(size,primary||selected),PointF(0,0),&measure,&bounds);
    if(bounds.Width>r.Width-16*dpi)size=std::max(9*dpi,size*(r.Width-16*dpi)/bounds.Width);
    label(g,value,RectF(8*dpi,0,r.Width-16*dpi,r.Height),size,disabled?dialogMuted():primary?Color(255,255,255,255):selected?theme.strong:dialogInk(),primary||selected,true,literal);
    if(!disabled&&(item->itemState&ODS_FOCUS)&&r.Height>12*dpi&&r.Width>12*dpi){
        GraphicsPath ring;roundPath(ring,RectF(4*dpi,4*dpi,r.Width-8*dpi,r.Height-8*dpi),3*dpi);
        Pen outline(primary?Color(Color::White):theme.strong,dpi);outline.SetDashStyle(DashStyleDot);g.DrawPath(&outline,&ring);
    }return true;
}
// Retain the native button class, keyboard handling and accessibility state.
inline LRESULT CALLBACK nativeButtonPaint(HWND h,UINT msg,WPARAM w,LPARAM l,UINT_PTR id,DWORD_PTR){
    const DWORD style=DWORD(GetWindowLongPtrW(h,GWL_STYLE));
    const DWORD type=style&BS_TYPEMASK;
    if((msg==WM_PAINT||msg==WM_PRINTCLIENT)&&(type==BS_PUSHBUTTON||type==BS_DEFPUSHBUTTON)){
        HIGHCONTRASTW contrast={sizeof(HIGHCONTRASTW)};
        SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof(contrast),&contrast,0);
        if(contrast.dwFlags&HCF_HIGHCONTRASTON)return DefSubclassProc(h,msg,w,l);
        DRAWITEMSTRUCT item={};item.CtlType=ODT_BUTTON;item.hwndItem=h;item.CtlID=GetDlgCtrlID(h);
        GetClientRect(h,&item.rcItem);
        if(!IsWindowEnabled(h))item.itemState|=ODS_DISABLED;
        if(SendMessageW(h,BM_GETSTATE,0,0)&BST_PUSHED)item.itemState|=ODS_SELECTED;
        if(GetFocus()==h&&!(SendMessageW(h,WM_QUERYUISTATE,0,0)&UISF_HIDEFOCUS))item.itemState|=ODS_FOCUS;
        PAINTSTRUCT ps={};item.hDC=msg==WM_PAINT?BeginPaint(h,&ps):reinterpret_cast<HDC>(w);
        if(item.hDC)button(&item,type==BS_DEFPUSHBUTTON);
        if(msg==WM_PAINT)EndPaint(h,&ps);
        return 0;
    }
    if(msg==WM_NCDESTROY)RemoveWindowSubclass(h,nativeButtonPaint,id);
    return DefSubclassProc(h,msg,w,l);
}
inline void styleNativeButton(HWND h){
    auto style=DWORD(GetWindowLongPtrW(h,GWL_STYLE));
    auto type=style&BS_TYPEMASK;
    if((type==BS_PUSHBUTTON||type==BS_DEFPUSHBUTTON)&&!(style&(BS_BITMAP|BS_ICON|BS_MULTILINE)))
        {trackButton(h);SetWindowSubclass(h,nativeButtonPaint,0x518,0);}
}
// Canvas controls use one thumb geometry for both drawing and dragging.
// The underlying Win32 scroll range remains available for keyboard and accessibility.
constexpr UINT canvasScrollMessage=WM_APP+615;
inline LRESULT CALLBACK canvasScrollProc(HWND h,UINT m,WPARAM w,LPARAM l,UINT_PTR id,DWORD_PTR){
    if(m==WM_NCDESTROY)RemoveWindowSubclass(h,canvasScrollProc,id);
    if(m==WM_ERASEBKGND)return 1;
    if(m!=WM_PAINT&&m!=WM_PRINTCLIENT&&m!=WM_LBUTTONDOWN&&m!=WM_LBUTTONDBLCLK&&
       m!=WM_LBUTTONUP&&m!=WM_MOUSEMOVE&&m!=WM_MOUSELEAVE&&m!=WM_CAPTURECHANGED&&m!=WM_CANCELMODE)
        return DefSubclassProc(h,m,w,l);
    RECT rc={};GetClientRect(h,&rc);
    const bool vert=(GetWindowLongW(h,GWL_STYLE)&SBS_VERT)!=0;
    const int size=vert?rc.right:rc.bottom,length=vert?rc.bottom:rc.right;
    SCROLLINFO si={};si.cbSize=sizeof(si);si.fMask=SIF_ALL;GetScrollInfo(h,SB_CTL,&si);
    const int range=std::max(1,si.nMax-si.nMin+1),limit=std::max(0,range-int(si.nPage));
    const int span=std::min(length,std::max(2*size,int(std::round(length*double(si.nPage)/range))));
    const int travel=length-span,begin=limit?int(std::round(travel*double(si.nPos-si.nMin)/limit)):0;
    const int at=short(vert?HIWORD(l):LOWORD(l));
    const bool held=GetCapture()==h&&GetPropW(h,L"MS.Canvas.Scroll.Anchor");
    constexpr auto anchor=L"MS.Canvas.Scroll.Anchor";
    auto send=[&](int pos){SendMessageW(GetParent(h),canvasScrollMessage,vert?SB_VERT:SB_HORZ,std::max(0,std::min(limit,pos)));};
    if(m==WM_PAINT||m==WM_PRINTCLIENT){
        PAINTSTRUCT ps={};HDC dc=m==WM_PAINT?BeginPaint(h,&ps):(HDC)w;
        {
            HDC mem=CreateCompatibleDC(dc);HBITMAP surface=mem?CreateCompatibleBitmap(dc,rc.right,rc.bottom):nullptr;
            HGDIOBJ prev=surface?SelectObject(mem,surface):nullptr;
            {
            Graphics g(surface?mem:dc);g.SetSmoothingMode(SmoothingModeAntiAlias);
            auto palette=dialogPalette();auto track=night()?palette.rail:palette.frame;
            SolidBrush bg(track);g.FillRectangle(&bg,0,0,int(rc.right),int(rc.bottom));
            if(limit>0&&span>0){
                const bool hot=held||pointerOver(h);
                // Keep the full control hittable even when the thumb is narrow.
                const float width=std::max(2.f,size*(held?.50f:hot?.40f:.25f)),pad=(size-width)/2;
                RectF bar=vert?RectF(pad,begin,width,span):RectF(begin,pad,span,width);
                const auto ink=night()?Color(200,207,216):Color(82,92,105);
                round(g,bar,width*.48f,mix(track,ink,held?.92:hot?.68:.38));
            }
            }
            if(surface){
                BitBlt(dc,0,0,rc.right,rc.bottom,mem,0,0,SRCCOPY);SelectObject(mem,prev);DeleteObject(surface);
            }
            if(mem)DeleteDC(mem);
        }
        if(m==WM_PAINT)EndPaint(h,&ps);return 0;
    }
    if(m==WM_LBUTTONDOWN||m==WM_LBUTTONDBLCLK){
        if(!limit||!travel)return 0;
        int grab=at>=begin&&at<begin+span?at-begin:span/2;
        SetPropW(h,anchor,(HANDLE)(INT_PTR)(1+grab));SetCapture(h);
        if(at<begin||at>=begin+span)send(int(std::round(std::max(0,std::min(travel,at-grab))*double(limit)/travel)));
    }else if(m==WM_MOUSEMOVE||m==WM_LBUTTONUP){
        if(!held){TRACKMOUSEEVENT t={sizeof(t),TME_LEAVE,h,0};TrackMouseEvent(&t);}
        // Capture changes can post a hover packet with stale coordinates.
        if(held&&m==WM_MOUSEMOVE&&!(w&MK_LBUTTON))return 0;
        if(held&&travel>0){
            int offset=int((INT_PTR)GetPropW(h,anchor))-1;
            send(int(std::round(std::max(0,std::min(travel,at-offset))*double(limit)/travel)));
        }
        if(m==WM_LBUTTONUP&&held){RemovePropW(h,anchor);ReleaseCapture();}
        else if(held)return 0;
    }else if(m!=WM_MOUSELEAVE){
        RemovePropW(h,anchor);if(held)ReleaseCapture();
    }
    InvalidateRect(h,nullptr,FALSE);return 0;
}
inline void styleCanvasScroll(HWND h){if(h)SetWindowSubclass(h,canvasScrollProc,0x66b,0);}
// Dialog scrollbar controls retain native tracking.
inline LRESULT CALLBACK scrollPaint(HWND h,UINT m,WPARAM w,LPARAM l,UINT_PTR id,DWORD_PTR){
    if(m==WM_ERASEBKGND)return 1;
    if(m==WM_PAINT||m==WM_PRINTCLIENT){
        PAINTSTRUCT ps={};HDC dc=m==WM_PAINT?BeginPaint(h,&ps):(HDC)w;
        RECT b={};GetClientRect(h,&b);
        SCROLLBARINFO info={};info.cbSize=sizeof(info);
        bool valid=GetScrollBarInfo(h,OBJID_CLIENT,&info)!=FALSE;
        auto s=dialogPalette();bool vert=(GetWindowLongW(h,GWL_STYLE)&SBS_VERT)!=0;
        {
            Graphics g(dc);g.SetSmoothingMode(SmoothingModeAntiAlias);
            SolidBrush bg(night()?s.rail:s.frame);g.FillRectangle(&bg,0,0,int(b.right),int(b.bottom));
            float thickness=float(vert?b.right:b.bottom),len=float(vert?b.bottom:b.right);
            float wide=std::max(2.f,thickness*(pointerOver(h)?.42f:.23f));
            float start=valid?float(info.xyThumbTop):0,end=valid?float(info.xyThumbBottom):len;
            if(end>start){
                RectF bar=vert?RectF((thickness-wide)/2,start,wide,end-start):RectF(start,(thickness-wide)/2,end-start,wide);
                round(g,bar,wide*.49f,pointerOver(h)?s.strong:night()?Color(126,146,166):mix(s.frame,s.strong,.5));
            }
        }
        if(m==WM_PAINT)EndPaint(h,&ps);return 0;
    }
    if(m==WM_NCDESTROY)RemoveWindowSubclass(h,scrollPaint,id);
    auto result=DefSubclassProc(h,m,w,l);
    if(m==SBM_SETSCROLLINFO||m==SBM_SETPOS||m==WM_LBUTTONDOWN||m==WM_LBUTTONUP||m==WM_MOUSELEAVE||m==WM_MOUSEMOVE){
        if(m==WM_MOUSEMOVE){TRACKMOUSEEVENT t={sizeof(t),TME_LEAVE,h,0};TrackMouseEvent(&t);}
        InvalidateRect(h,nullptr,FALSE);
    }
    return result;
}
inline void styleScroll(HWND h){if(h)SetWindowSubclass(h,scrollPaint,0x66a,0);}
inline void dialogCaption(HWND h){
    typedef HRESULT (WINAPI *SetAttr)(HWND,DWORD,LPCVOID,DWORD);
    static auto fn=(SetAttr)GetProcAddress(LoadLibraryW(L"dwmapi.dll"),"DwmSetWindowAttribute");
    if(!fn)return;
    auto skin=dialogPalette();BOOL dark=night();
    COLORREF bg=nativeColor(skin.frame),fg=nativeColor(dialogInk()),edge=nativeColor(skin.border);
    fn(h,20,&dark,sizeof(dark));fn(h,35,&bg,sizeof(bg));fn(h,36,&fg,sizeof(fg));fn(h,34,&edge,sizeof(edge));
}
inline bool dialogHighContrast(){
    static ULONGLONG last=0;static bool cached=false;
    ULONGLONG now=GetTickCount64();
    if(!last||now-last>=1000){
        HIGHCONTRASTW hc={sizeof(hc)};
        cached=SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof(hc),&hc,0)&&(hc.dwFlags&HCF_HIGHCONTRASTON);
        last=now;
    }
    return cached;
}
inline LRESULT CALLBACK dialogPaint(HWND h,UINT m,WPARAM w,LPARAM l,UINT_PTR id,DWORD_PTR){
    if(m==WM_NCDESTROY)RemoveWindowSubclass(h,dialogPaint,id);
    if((m==WM_THEMECHANGED||m==WM_SHOWWINDOW)&&!(GetWindowLongW(h,GWL_STYLE)&WS_CHILD))dialogCaption(h);
    if(m==WM_CTLCOLORDLG||m==WM_CTLCOLORSTATIC||m==WM_CTLCOLORBTN||m==WM_CTLCOLOREDIT||m==WM_CTLCOLORLISTBOX){
        if(dialogHighContrast())return DefSubclassProc(h,m,w,l);
        HWND child=(HWND)l;HDC dc=(HDC)w;
        bool input=m==WM_CTLCOLOREDIT||m==WM_CTLCOLORLISTBOX||studio_i18n::editable(child);
        auto skin=dialogPalette();auto bg=input?skin.panel:skin.frame;
        auto cls=studio_i18n::className(h);
        if(cls==L"MoleculeStudioCalculatorCards"||cls==L"SysListView32")
            bg=input?skin.soft:skin.panel;
        else if(cls==L"MoleculeStudioSettings"&&m!=WM_CTLCOLORDLG){
            if(!input&&GetDlgCtrlID(child)==981)bg=skin.frame;
            else bg=skin.panel;
        }
        SetBkColor(dc,nativeColor(bg));SetTextColor(dc,nativeColor(IsWindowEnabled(child)?dialogInk():dialogMuted()));
        SetDCBrushColor(dc,nativeColor(bg));
        return (LRESULT)GetStockObject(DC_BRUSH);
    }
    return DefSubclassProc(h,m,w,l);
}

// The list owns the header. Keep its native hit testing and column sizing.
inline LRESULT CALLBACK listChrome(HWND h,UINT m,WPARAM w,LPARAM l,UINT_PTR id,DWORD_PTR){
    if(m==WM_NCDESTROY)RemoveWindowSubclass(h,listChrome,id);
    if(m==WM_NOTIFY&&l&&night()){
        auto d=reinterpret_cast<NMCUSTOMDRAW*>(l);
        if(d->hdr.code==NM_CUSTOMDRAW&&d->hdr.hwndFrom==ListView_GetHeader(h)){
            auto theme=dialogPalette();
            if(d->dwDrawStage==CDDS_PREPAINT){
                SetDCBrushColor(d->hdc,nativeColor(theme.soft));
                FillRect(d->hdc,&d->rc,HBRUSH(GetStockObject(DC_BRUSH)));
                return CDRF_NOTIFYITEMDRAW|CDRF_NOTIFYPOSTPAINT;
            }
            if(d->dwDrawStage==CDDS_POSTPAINT){
                RECT tail={};GetClientRect(d->hdr.hwndFrom,&tail);
                int count=Header_GetItemCount(d->hdr.hwndFrom);
                for(int i=0;i<count;++i){
                    RECT cell={};
                    if(Header_GetItemRect(d->hdr.hwndFrom,i,&cell))tail.left=std::max(tail.left,cell.right);
                }
                if(tail.left<tail.right){
                    SetDCBrushColor(d->hdc,nativeColor(theme.soft));
                    FillRect(d->hdc,&tail,HBRUSH(GetStockObject(DC_BRUSH)));
                }
                return CDRF_DODEFAULT;
            }
            if(d->dwDrawStage==CDDS_ITEMPREPAINT){
                wchar_t text[512]={};HDITEMW col={};col.mask=HDI_TEXT|HDI_FORMAT;
                col.pszText=text;col.cchTextMax=512;
                SendMessageW(d->hdr.hwndFrom,HDM_GETITEMW,d->dwItemSpec,(LPARAM)&col);
                if(col.fmt&(HDF_OWNERDRAW|HDF_IMAGE|HDF_CHECKBOX|HDF_SORTUP|HDF_SORTDOWN))return CDRF_DODEFAULT;
                int state=SaveDC(d->hdc);RECT r=d->rc;
                SetDCBrushColor(d->hdc,nativeColor((d->uItemState&CDIS_HOT)?theme.hover:theme.soft));
                FillRect(d->hdc,&r,HBRUSH(GetStockObject(DC_BRUSH)));
                RECT sep={r.right-1,r.top,r.right,r.bottom};
                SetDCBrushColor(d->hdc,nativeColor(theme.border));FillRect(d->hdc,&sep,HBRUSH(GetStockObject(DC_BRUSH)));
                SetBkMode(d->hdc,TRANSPARENT);SetTextColor(d->hdc,nativeColor(dialogInk()));
                InflateRect(&r,-MulDiv(5,GetDpiForWindow(h),96),0);
                DrawTextW(d->hdc,text,-1,&r,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX|
                    (col.fmt&HDF_CENTER?DT_CENTER:col.fmt&HDF_RIGHT?DT_RIGHT:DT_LEFT));
                RestoreDC(d->hdc,state);return CDRF_SKIPDEFAULT;
            }
        }
    }
    return DefSubclassProc(h,m,w,l);
}
inline LRESULT CALLBACK cuePaint(HWND h,UINT m,WPARAM w,LPARAM l,UINT_PTR id,DWORD_PTR){
    if(m==WM_NCDESTROY)RemoveWindowSubclass(h,cuePaint,id);
    auto result=DefSubclassProc(h,m,w,l);
    if((m==WM_PAINT||m==WM_PRINTCLIENT)&&night()&&!GetWindowTextLengthW(h)&&GetFocus()!=h){
        wchar_t cue[512]={};
        if(SendMessageW(h,EM_GETCUEBANNER,(WPARAM)cue,512)&&cue[0]){
            HDC dc=m==WM_PAINT?GetDC(h):HDC(w);
            if(dc){
                int state=SaveDC(dc);RECT r={};SendMessageW(h,EM_GETRECT,0,(LPARAM)&r);
                SelectObject(dc,(HFONT)SendMessageW(h,WM_GETFONT,0,0));
                SetDCBrushColor(dc,nativeColor(dialogPalette().panel));FillRect(dc,&r,HBRUSH(GetStockObject(DC_BRUSH)));
                SetBkMode(dc,TRANSPARENT);SetTextColor(dc,nativeColor(dialogMuted()));
                DrawTextW(dc,cue,-1,&r,DT_LEFT|DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX);
                RestoreDC(dc,state);if(m==WM_PAINT)ReleaseDC(h,dc);
            }
        }
    }
    return result;
}
inline void themeScrollFrame(HWND h){
    using ThemeFn=HRESULT(WINAPI*)(HWND,LPCWSTR,LPCWSTR);
    static auto setTheme=(ThemeFn)GetProcAddress(LoadLibraryW(L"uxtheme.dll"),"SetWindowTheme");
    if(setTheme)setTheme(h,night()?L"DarkMode_Explorer":nullptr,nullptr);
}
// Retain native keyboard, accessibility, mouse capture and drop-down behaviour.
inline LRESULT CALLBACK dialogChoicePaint(HWND h,UINT m,WPARAM w,LPARAM l,UINT_PTR id,DWORD_PTR tabs){
    if(m==WM_NCDESTROY)RemoveWindowSubclass(h,dialogChoicePaint,id);
    if(m==WM_PAINT||m==WM_PRINTCLIENT||m==WM_ERASEBKGND){
        HIGHCONTRASTW hc={sizeof(hc)};
        if(SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof(hc),&hc,0)&&(hc.dwFlags&HCF_HIGHCONTRASTON))return DefSubclassProc(h,m,w,l);
        if(m==WM_ERASEBKGND)return 1;
        PAINTSTRUCT ps={};HDC dc=m==WM_PAINT?BeginPaint(h,&ps):(HDC)w;
        if(dc){
            RECT r;GetClientRect(h,&r);float dpi=GetDpiForWindow(h)/96.f;
            auto p=dialogPalette();Graphics g(dc);g.SetSmoothingMode(SmoothingModeAntiAlias);
            g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
            auto ink=IsWindowEnabled(h)?dialogInk():dialogMuted();
            SolidBrush bg(p.frame);g.FillRectangle(&bg,0,0,int(r.right),int(r.bottom));
            if(tabs){
                int sel=TabCtrl_GetCurSel(h);
                for(int i=0;i<TabCtrl_GetItemCount(h);++i){
                    RECT t={};if(!TabCtrl_GetItemRect(h,i,&t))continue;
                    wchar_t buf[256]={};TCITEMW item={};item.mask=TCIF_TEXT;item.pszText=buf;item.cchTextMax=256;
                    SendMessageW(h,TCM_GETITEMW,i,(LPARAM)&item);
                    RectF box(float(t.left),float(t.top),float(t.right-t.left),float(t.bottom-t.top));
                    round(g,box,4*dpi,i==sel?p.selected:p.frame);
                    label(g,buf,box,12*dpi,i==sel?p.strong:ink,i==sel,true,true);
                    if(i==sel){Pen line(p.accent,(GetFocus()==h?2.5f:1.5f)*dpi);g.DrawLine(&line,box.X+4*dpi,box.GetBottom()-dpi,box.GetRight()-4*dpi,box.GetBottom()-dpi);}
                }
            }else{
                float width=float(r.right),height=float(r.bottom),mid=height*.5f;
                SolidBrush fill(p.panel);g.FillRectangle(&fill,0,0,int(r.right),int(r.bottom));
                Pen border(GetFocus()==h?p.accent:p.border,dpi);g.DrawRectangle(&border,.5f,.5f,width-1,height-1);
                std::wstring value(GetWindowTextLengthW(h)+1,0);GetWindowTextW(h,&value[0],int(value.size()));value.resize(wcslen(value.c_str()));
                label(g,value,RectF(4*dpi,0,std::max(1.f,width-20*dpi),height),std::min(13*dpi,height*.66f),ink,false,false,true);
                Pen arrow(ink,1.25f*dpi);g.DrawLine(&arrow,width-13*dpi,mid-2*dpi,width-9*dpi,mid+2*dpi);g.DrawLine(&arrow,width-9*dpi,mid+2*dpi,width-5*dpi,mid-2*dpi);
            }
        }
        if(m==WM_PAINT)EndPaint(h,&ps);return 0;
    }
    auto result=DefSubclassProc(h,m,w,l);
    if(m==CB_SETCURSEL||m==TCM_SETCURSEL||m==WM_SETFOCUS||m==WM_KILLFOCUS||m==WM_LBUTTONUP||m==WM_KEYUP||m==WM_ENABLE)InvalidateRect(h,nullptr,FALSE);
    return result;
}
inline void styleDialog(HWND h){
    if(studio_i18n::className(h)==L"MoleculeStudioSettings")themeScrollFrame(h);
    dialogCaption(h);
    SetWindowSubclass(h,dialogPaint,0x66b,0);
    EnumChildWindows(h,[](HWND c,LPARAM)->BOOL{
        auto cls=studio_i18n::className(c);
        if(cls==L"ScrollBar")styleScroll(c);
        if(cls==L"#32770"||(GetWindow(c,GW_CHILD)&&(cls==L"Static"||cls==L"#32770"||cls==L"MoleculeStudioCalculatorCards"||cls==L"SysListView32"||cls==L"ComboBox")))
            SetWindowSubclass(c,dialogPaint,0x66b,0);
        if(cls==L"SysTabControl32"&&!(GetWindowLongW(c,GWL_STYLE)&(TCS_OWNERDRAWFIXED|TCS_VERTICAL)))
            SetWindowSubclass(c,dialogChoicePaint,0x66e,1);
        if(cls==L"ComboBox"){
            themeScrollFrame(c);
            DWORD style=GetWindowLongW(c,GWL_STYLE);
            if((style&3)==CBS_DROPDOWNLIST&&!(style&(CBS_OWNERDRAWFIXED|CBS_OWNERDRAWVARIABLE))&&studio_i18n::className(GetParent(c))!=L"MoleculeStudioSettings")
                SetWindowSubclass(c,dialogChoicePaint,0x66e,0);
        }
        if(cls==L"ListBox"||cls==L"MoleculeStudioCalculatorCards")themeScrollFrame(c);
        if(cls==L"Button"){
            styleNativeButton(c);
            int kind=GetWindowLongW(c,GWL_STYLE)&BS_TYPEMASK;
            if(kind==BS_AUTOCHECKBOX||kind==BS_CHECKBOX||kind==BS_AUTORADIOBUTTON||kind==BS_RADIOBUTTON){
                using ThemeFn=HRESULT(WINAPI*)(HWND,LPCWSTR,LPCWSTR);
                static auto setTheme=(ThemeFn)GetProcAddress(LoadLibraryW(L"uxtheme.dll"),"SetWindowTheme");
                if(setTheme)setTheme(c,night()?L"":nullptr,night()?L"":nullptr);
            }
        }
        if(cls==L"Edit")SetWindowSubclass(c,cuePaint,0x66d,0);
        if(cls==L"RICHEDIT50W"&&GetDlgCtrlID(c)==962&&studio_i18n::className(GetParent(c))==L"MoleculeStudioSettings"){
            SendMessageW(c,EM_SETBKGNDCOLOR,0,nativeColor(dialogPalette().panel));
            CHARFORMAT2W fmt={};fmt.cbSize=sizeof(fmt);fmt.dwMask=CFM_COLOR;fmt.crTextColor=nativeColor(dialogInk());
            SendMessageW(c,EM_SETCHARFORMAT,SCF_DEFAULT,(LPARAM)&fmt);
            if(GetWindowTextLengthW(c))SendMessageW(c,EM_SETCHARFORMAT,SCF_ALL,(LPARAM)&fmt);
        }
        if(cls==L"SysListView32"||cls==L"ListBox"||cls==L"Edit"){
            themeScrollFrame(c);
        }
        if(cls==L"SysListView32"){
            SetWindowSubclass(c,listChrome,0x66c,0);
            auto theme=dialogPalette();
            SendMessageW(c,LVM_SETBKCOLOR,0,nativeColor(theme.panel));
            SendMessageW(c,LVM_SETTEXTBKCOLOR,0,nativeColor(theme.panel));
            SendMessageW(c,LVM_SETTEXTCOLOR,0,nativeColor(dialogInk()));
        }
        return TRUE;
    },0);
    InvalidateRect(h,nullptr,FALSE);
}
inline HFONT font(HWND h,int size=13,bool bold=false){return CreateFontW(-MulDiv(size,GetDpiForWindow(h),96),0,0,0,bold?FW_SEMIBOLD:FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Microsoft YaHei UI");}
}
