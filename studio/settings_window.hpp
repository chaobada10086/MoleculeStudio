#include "mcp_prompt.hpp"
#include "drawing_style_name.hpp"
#include "app_paths.hpp"
#pragma once
#include "chem_completion.hpp"
#include "completion_search.hpp"
#include "group_preview.hpp"
#include "page_defaults.hpp"
#include "ui_language.hpp"
#include "skill_export.hpp"
struct StudioSettingsWindow {
    static LRESULT CALLBACK groupListKey(HWND list,UINT message,WPARAM key,LPARAM data,UINT_PTR subclass,DWORD_PTR context){
        auto self=reinterpret_cast<StudioSettingsWindow*>(context);
        if(message==WM_KEYDOWN&&key==VK_DELETE){if(!(data&(1LL<<30)))::SendMessageW(self->hwnd,WM_COMMAND,MAKEWPARAM(973,BN_CLICKED),(LPARAM)GetDlgItem(self->hwnd,973));return 0;}
        if(message==WM_NCDESTROY)RemoveWindowSubclass(list,groupListKey,subclass);return DefSubclassProc(list,message,key,data);
    }
    HWND hwnd=0,owner=0;HFONT font=0;int category=0;bool loading=false,dirty[5]={false,false,false,false,false},waiting=false,completionDirty=false,formulaDirty=false,completionFilling=false;
    std::vector<std::string> completionNames;
    std::vector<std::string> completionKeys;std::function<void(const std::string&)> saveGroup;
    std::unique_ptr<Session> groupPreview;std::unique_ptr<compatible::Renderer> groupRenderer;
    std::string previewFragment,previewName,previewError;RECT previewRect={};
    void updateGroupPreview(){
        int row=int(::SendDlgItemMessageW(hwnd,974,LB_GETCURSEL,0,0));customgroups::load();
        const auto& entries=customgroups::entries();
        if(row<0||size_t(row)>=entries.size()){groupPreview.reset();groupRenderer.reset();previewFragment.clear();previewName.clear();previewError.clear();InvalidateRect(hwnd,&previewRect,FALSE);return;}
        const auto& entry=entries[size_t(row)];if(previewFragment==entry.fragment&&previewName==entry.name)return;
        groupPreview.reset();groupRenderer.reset();previewFragment=entry.fragment;previewName=entry.name;previewError.clear();
        try{groupPreview=grouppreview::load(entry.fragment);groupRenderer.reset(new compatible::Renderer());groupRenderer->initialize(nullptr);
        }catch(const std::exception& e){previewError=e.what();}
        InvalidateRect(hwnd,&previewRect,FALSE);
    }
    void drawGroupPreview(HDC dc){
        if(!groupsOnly)return;float dpi=GetDpiForWindow(hwnd)/96.f;
        {Graphics g(dc);SolidBrush bg(Color::White);g.FillRectangle(&bg,int(previewRect.left),int(previewRect.top),int(previewRect.right-previewRect.left),int(previewRect.bottom-previewRect.top));
        studio_ui::label(g,previewName.empty()?L"结构式预览":W(previewName),RectF(float(previewRect.left+8*dpi),float(previewRect.top),float(previewRect.right-previewRect.left-16*dpi),20*dpi),11*dpi,studio_ui::muted());}
        int w=previewRect.right-previewRect.left-int(12*dpi),h=previewRect.bottom-previewRect.top-int(24*dpi);
        if(groupPreview&&groupRenderer&&w>0&&h>0){
            auto& session=*groupPreview;auto bounds=session.scene.bounds();if(bounds.empty())return;
            auto view=session.renderView;view.widthPx=w;view.heightPx=h;view.transform.dpiScale=1;view.transform.viewportCenter=Vec2(w*.5,h*.5);view.transform.center=(bounds.min+bounds.max)*.5;
            view.transform.scale=std::min(2.0*double(dpi),std::min((w-12*dpi)/std::max(1.,bounds.width()),(h-12*dpi)/std::max(1.,bounds.height())));
            if(groupRenderer->draw(session.scene,nullptr,view,nullptr).ok()){int saved=SaveDC(dc);SetViewportOrgEx(dc,previewRect.left+int(6*dpi),previewRect.top+int(22*dpi),nullptr);groupRenderer->present(dc);RestoreDC(dc,saved);}
        }else{Graphics g(dc);studio_ui::label(g,previewError.empty()?L"选择一行查看结构":W(previewError),RectF(float(previewRect.left+8*dpi),float(previewRect.top+32*dpi),float(previewRect.right-previewRect.left-16*dpi),60*dpi),11*dpi,studio_ui::muted());}
    }
    void fillGroups(){auto list=GetDlgItem(hwnd,974);studio_i18n::sendMessage(list,LB_RESETCONTENT,0,0);customgroups::load();for(auto& e:customgroups::entries())studio_i18n::sendMessage(list,LB_ADDSTRING,0,(LPARAM)W(e.name).c_str());if(!customgroups::entries().empty())::SendMessageW(list,LB_SETCURSEL,0,0);updateGroupPreview();}

    enum {kGroups=6,kSkin=9,kRecovery=10,kContext=11,kCategories=12,kLang=1400,kPresetButton=1420,kShortcutSearch=1421,kMenuList=1422,kStorePage=1423,kTutorialButton=1424,kCurrentVersion=989,kSkinPreset=1011,kSkinHex,kSkinChoose,kSkinReset,kAuto,kMinutes,kCount,kMb,kAge,kDays,kFolder,kEnter,kLastControl=kEnter};
    studio_ui::SkinSettings skinDraft;
    std::wstring skinPath;
    bool skinDirty=false;
    unsigned paintSkin=0;
    static std::wstring skinHex(COLORREF color){
        wchar_t value[8]={};
        swprintf(value,8,L"#%02X%02X%02X",unsigned(GetRValue(color)),unsigned(GetGValue(color)),unsigned(GetBValue(color)));
        return value;
    }
    bool readSkinColor(COLORREF& color)const{
        auto value=text(kSkinHex);
        if(!value.empty()&&value.front()==L'#')value.erase(0,1);
        if(value.size()!=6||value.find_first_not_of(L"0123456789abcdefABCDEF")!=std::wstring::npos)return false;
        auto rgb=std::stoul(value,nullptr,16);
        color=RGB((rgb>>16)&255,(rgb>>8)&255,rgb&255);
        return true;
    }
    void fillSkinPresets(){
        auto combo=GetDlgItem(hwnd,kSkinPreset);
        studio_i18n::sendMessage(combo,CB_RESETCONTENT,0,0);
        for(const auto& preset:studio_ui::skinPresets()){
            auto name=studio_i18n::tr(preset.name);
            studio_i18n::sendMessage(combo,CB_ADDSTRING,0,(LPARAM)name.c_str());
        }
        studio_i18n::sendMessage(combo,CB_SETCURSEL,skinDraft.selected,0);
    }
    void showSkinColor(){set(kSkinHex,skinHex(skinDraft.colors[skinDraft.selected]));}
    void invalidateSkinPreview(){
        UINT dpi=GetDpiForWindow(hwnd);
        RECT region={MulDiv(202,dpi,96),MulDiv(220,dpi,96),MulDiv(542,dpi,96),MulDiv(342,dpi,96)};
        InvalidateRect(hwnd,&region,FALSE);
    }
    void drawSkinPreview(HDC dc){
        if(category!=kSkin)return;
        COLORREF color=skinDraft.colors[skinDraft.selected];
        readSkinColor(color);
        studio_ui::SkinColors palette(color);
        Graphics g(dc);
        float dpi=GetDpiForWindow(hwnd)/96.f;
        g.ScaleTransform(dpi,dpi);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        studio_ui::label(g,L"预览",RectF(202,220,300,24),12,studio_ui::ink());
        studio_ui::round(g,RectF(202,249,340,80),8,palette.frame);
        studio_ui::round(g,RectF(214,261,48,56),6,studio_ui::fromColorRef(color));
        studio_ui::round(g,RectF(276,273,116,32),5,palette.accent);
        studio_ui::label(g,L"选中标签",RectF(276,273,116,32),12,Color(Color::White),true,true);
        studio_ui::round(g,RectF(402,273,124,32),5,palette.selected);
        studio_ui::label(g,L"选中工具",RectF(402,273,124,32),12,studio_ui::ink(),true,true);
    }
    bool completionReady=false,groupsOnly=false;
    std::function<void()> groupsChanged;
    std::vector<HWND> pageControls[kCategories];
    HFONT completionFonts[4]={};
    void clearCompletionFonts(){for(auto& f:completionFonts){if(f)DeleteObject(f);f=nullptr;}}
    HFONT completionFont(const LOGFONTW& base,bool italic,bool script){
        auto& cached=completionFonts[(italic?1:0)+(script?2:0)];
        if(!cached){auto spec=base;spec.lfItalic=italic;if(script)spec.lfHeight=LONG(base.lfHeight*.72);cached=CreateFontIndirectW(&spec);}
        return cached?cached:font;
    }
    void drawNavigation(HDC dc,int page,const std::wstring& caption,int width,int height,float scale,unsigned flags){
        const bool selected=flags&1,pressed=flags&2,disabled=flags&4,hot=flags&8,focus=flags&16;
        Graphics g(dc);g.Clear(studio_ui::background());g.ScaleTransform(scale,scale);
        g.SetSmoothingMode(SmoothingModeAntiAlias);g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
        float w=width/scale,h=height/scale;
        const auto& palette=studio_ui::skinColors();
        if(!disabled&&(selected||pressed||hot)){
            Color fill=pressed?studio_ui::mix(palette.selected,palette.accent,.16):hot?palette.hover:palette.selected;
            studio_ui::round(g,RectF(2,2,w-4,h-4),6,fill);
        }
        if(focus&&!disabled){GraphicsPath path;studio_ui::roundPath(path,RectF(1,1,w-2,h-2),7);Pen ring(palette.accent,1);g.DrawPath(&ring,&path);}
        bool rtl=studio_i18n::rtl();
        if(selected&&!disabled)studio_ui::round(g,RectF(rtl?w-5:2,h*.5f-7,3,14),1.5f,palette.accent);
        Color color=disabled?studio_ui::muted():selected?palette.strong:studio_ui::ink();
        auto state=g.Save();g.TranslateTransform(rtl?w-30:12,(h-20)*.5f);
        Pen pen(selected?palette.accent:studio_ui::muted(),1.45f);pen.SetLineJoin(LineJoinRound);pen.SetLineCap(LineCapRound,LineCapRound,DashCapRound);
        auto line=[&](int x,int y,int u,int v){g.DrawLine(&pen,x,y,u,v);};
        auto box=[&](float x,float y,float a,float b,float radius){GraphicsPath path;studio_ui::roundPath(path,RectF(x,y,a,b),radius);g.DrawPath(&pen,&path);};
        switch(page){
        case 0:
            line(2,14,2,3);line(2,3,13,3);
            box(5,6,13,12,1.5f);line(5,10,18,10);line(10,10,10,18);
            break;
        case 1:box(5,5,10,10,2);box(8,8,4,4,1);for(int k:{7,13}){line(k,2,k,5);line(k,15,k,18);line(2,k,5,k);line(15,k,18,k);}break;
        case kContext:case 4:box(2,3,16,12,3);line(5,15,5,18);line(5,18,9,15);line(6,7,14,7);line(6,11,11,11);break;
        case 2:box(4,2,12,16,2);line(7,6,13,6);line(7,9,13,9);line(7,13,10,13);break;
        case 3:box(1,4,18,12,2);for(int x:{5,8,11,14})line(x,8,x,9);line(6,12,14,12);break;
        case 5:line(6,5,6,15);line(6,10,13,10);line(13,10,13,7);g.DrawEllipse(&pen,4,1,4,4);g.DrawEllipse(&pen,4,15,4,4);g.DrawEllipse(&pen,11,3,4,4);break;
        case kRecovery:box(3,2,14,16,2);line(6,3,6,8);line(6,8,13,8);line(13,8,13,3);box(6,12,8,5,1);break;
        case kSkin:{Point pts[]={{3,11},{12,2},{18,8},{9,17}};g.DrawPolygon(&pen,pts,4);line(6,9,11,14);line(6,15,3,18);break;}
        case 7:g.DrawEllipse(&pen,2,2,16,16);g.DrawEllipse(&pen,7,2,6,16);line(3,10,17,10);break;
        case 8:g.DrawEllipse(&pen,2,2,16,16);line(10,9,10,14);line(10,6,10,6+1);break;
        }
        g.Restore(state);
        studio_ui::label(g,caption,RectF(rtl?8:41,0,w-49,h),13,color,selected);
    }
    struct ButtonImage{HBITMAP bitmap=nullptr;int width=0,height=0;UINT dpi=0;unsigned skin=0;std::wstring caption;};
    std::map<std::pair<UINT,unsigned>,ButtonImage> buttonImages;
    static LRESULT CALLBACK checkboxPaint(HWND h,UINT m,WPARAM w,LPARAM l,UINT_PTR id,DWORD_PTR){
        if(m==WM_PAINT||m==WM_PRINTCLIENT){
            HIGHCONTRASTW hc={sizeof(hc)};SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof(hc),&hc,0);
            if(hc.dwFlags&HCF_HIGHCONTRASTON)return DefSubclassProc(h,m,w,l);
            PAINTSTRUCT ps={};HDC dc=m==WM_PAINT?BeginPaint(h,&ps):reinterpret_cast<HDC>(w);
            if(dc){
                Graphics g(dc);g.SetSmoothingMode(SmoothingModeAntiAlias);g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
                RECT r;GetClientRect(h,&r);float dpi=GetDpiForWindow(h)/96.f,width=r.right/dpi,height=r.bottom/dpi;
                g.Clear(Color::White);g.ScaleTransform(dpi,dpi);
                const bool on=SendMessageW(h,BM_GETCHECK,0,0)==BST_CHECKED,rtl=studio_i18n::rtl(),enabled=IsWindowEnabled(h)!=FALSE;
                auto& palette=studio_ui::skinColors();float x=rtl?width-33:2,y=(height-17)/2;
                Color track=on?palette.accent:Color(255,151,163,179);
                bool pressed=(SendMessageW(h,BM_GETSTATE,0,0)&BST_PUSHED)!=0,hot=GetPropW(h,L"StudioSettingsHot")!=nullptr;
                if(!enabled)track=palette.border;
                else if(pressed||hot)track=studio_ui::mix(track,palette.strong,pressed?.55:.24);
                if(enabled&&GetFocus()==h&&!(SendMessageW(h,WM_QUERYUISTATE,0,0)&UISF_HIDEFOCUS)){
                    GraphicsPath path;studio_ui::roundPath(path,RectF(x-1.5f,y-2,34,21),10.f);Pen ring(palette.accent,1);g.DrawPath(&ring,&path);
                }
                studio_ui::round(g,RectF(x,y,31,17),8.5f,track);
                SolidBrush knob(Color::White);g.FillEllipse(&knob,x+((on!=rtl)?16.f:2.f),y+2,13.f,13.f);
                auto caption=AiWindow::controlText(h);studio_ui::label(g,caption,RectF(rtl?3:42,0,width-45,height),12.f,enabled?studio_ui::ink():studio_ui::muted());
            }
            if(m==WM_PAINT)EndPaint(h,&ps);return 0;
        }
        if(m==WM_MOUSEMOVE&&!GetPropW(h,L"StudioSettingsHot")){
            SetPropW(h,L"StudioSettingsHot",HANDLE(1));TRACKMOUSEEVENT track={sizeof(track),TME_LEAVE,h,0};TrackMouseEvent(&track);InvalidateRect(h,nullptr,FALSE);
        }
        if(m==WM_MOUSELEAVE||m==WM_NCDESTROY){RemovePropW(h,L"StudioSettingsHot");InvalidateRect(h,nullptr,FALSE);}
        if(m==WM_NCDESTROY)RemoveWindowSubclass(h,checkboxPaint,id);
        auto result=DefSubclassProc(h,m,w,l);
        if(m==BM_SETSTATE||m==BM_SETCHECK||m==WM_SETFOCUS||m==WM_KILLFOCUS||m==WM_ENABLE||m==WM_UPDATEUISTATE)InvalidateRect(h,nullptr,FALSE);
        return result;
    }
    static LRESULT CALLBACK buttonSurface(HWND control,UINT message,WPARAM w,LPARAM l,UINT_PTR subclass,DWORD_PTR context){
        const int id=GetDlgCtrlID(control);
        const wchar_t* hot=L"StudioSettingsHot";
        if(message==WM_PAINT||message==WM_PRINTCLIENT){
            PAINTSTRUCT paint={};DRAWITEMSTRUCT item={};
            item.CtlType=ODT_BUTTON;item.CtlID=id;item.hwndItem=control;
            item.hDC=message==WM_PAINT?BeginPaint(control,&paint):reinterpret_cast<HDC>(w);
            GetClientRect(control,&item.rcItem);
            if(!IsWindowEnabled(control))item.itemState|=ODS_DISABLED;
            if(SendMessageW(control,BM_GETSTATE,0,0)&BST_PUSHED)item.itemState|=ODS_SELECTED;
            if(GetFocus()==control&&!(SendMessageW(control,WM_QUERYUISTATE,0,0)&UISF_HIDEFOCUS))item.itemState|=ODS_FOCUS;
            if(item.hDC)reinterpret_cast<StudioSettingsWindow*>(context)->paintButton(&item);
            if(message==WM_PAINT)EndPaint(control,&paint);
            return 0;
        }
        if(message==WM_NCPAINT||message==WM_ERASEBKGND)return 1;
        if(message==WM_MOUSEMOVE&&!GetPropW(control,hot)){
            SetPropW(control,hot,HANDLE(1));TRACKMOUSEEVENT t={sizeof(t),TME_LEAVE,control,0};TrackMouseEvent(&t);
            InvalidateRect(control,nullptr,FALSE);
        }else if(message==WM_MOUSELEAVE||message==WM_NCDESTROY){
            RemovePropW(control,hot);
            if(message==WM_NCDESTROY)RemoveWindowSubclass(control,buttonSurface,subclass);
            else InvalidateRect(control,nullptr,FALSE);
        }
        LRESULT result=DefSubclassProc(control,message,w,l);
        if(message==WM_SETFOCUS||message==WM_KILLFOCUS||message==WM_ENABLE||
                   message==BM_SETSTATE||message==WM_UPDATEUISTATE)InvalidateRect(control,nullptr,FALSE);
        return result;
    }
    enum class ActionIcon { None, Check, Close, Template, Delete, Reset, External, Book };
    static ActionIcon actionIcon(int id,bool selected){
        switch(id){
            case 800:return ActionIcon::Check;
            case 801:return ActionIcon::Close;
            case 1006:return ActionIcon::Template;
            case 1007:case 964:case 973:return ActionIcon::Delete;
            case 913:case 951:case 965:case kSkinReset:return ActionIcon::Reset;
            case 984:case kStorePage:return ActionIcon::External;
            case kTutorialButton:return ActionIcon::Book;
            default:return selected?ActionIcon::Check:ActionIcon::None;
        }
    }
    static void actionGlyph(Graphics& g,ActionIcon icon,Color color,float x,float y){
        auto state=g.Save();g.TranslateTransform(x,y);
        Pen pen(color,1.5f);pen.SetLineCap(LineCapRound,LineCapRound,DashCapRound);pen.SetLineJoin(LineJoinRound);
        auto line=[&](int x1,int y1,int x2,int y2){g.DrawLine(&pen,x1,y1,x2,y2);};
        switch(icon){
            case ActionIcon::Check:line(1,7,5,11);line(5,11,13,3);break;
            case ActionIcon::Close:line(3,3,11,11);line(11,3,3,11);break;
            case ActionIcon::Template:
                line(2,2,8,2);line(8,2,11,5);line(11,5,11,7);line(2,2,2,12);line(2,12,6,12);
                line(8,2,8,5);line(8,5,11,5);line(10,8,10,13);line(7,10,13,10);break;
            case ActionIcon::Delete:
                line(1,4,13,4);line(5,2,9,2);line(3,4,4,12);line(4,12,10,12);line(10,12,11,4);break;
            case ActionIcon::Reset:
                g.DrawArc(&pen,2,2,10,10,215,275);line(1,2,1,6);line(1,6,5,6);break;
            case ActionIcon::External:
                line(3,11,11,3);line(6,3,11,3);line(11,3,11,8);break;
            case ActionIcon::Book:
                line(1,2,4,2);line(4,2,7,4);line(7,4,10,2);line(10,2,13,2);line(13,2,13,11);
                line(13,11,10,11);line(10,11,7,13);line(7,13,4,11);line(4,11,1,11);line(1,11,1,2);line(7,4,7,13);break;
            case ActionIcon::None:break;
        }
        g.Restore(state);
    }
    void drawAction(HDC dc,int id,const std::wstring& caption,int width,int height,float dpi,unsigned state){
        // Clear the full native rectangle, including the exterior of the rounded surface.
        RECT pixels={0,0,width,height};FillRect(dc,&pixels,static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));
        Graphics g(dc);g.SetSmoothingMode(SmoothingModeAntiAlias);g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
        g.ScaleTransform(dpi,dpi);
        const auto& palette=studio_ui::skinColors();
        const float w=width/dpi,h=height/dpi;
        const bool selected=state&1,pressed=state&2,disabled=state&4,hot=state&8,focus=state&16;
        const bool primary=id==800,language=id>=kLang&&id<kLang+15,link=id==984||id==kStorePage;
        const auto icon=actionIcon(id,selected);
        bool quiet=id==801||icon==ActionIcon::Reset||icon==ActionIcon::Delete;
        Color fill=Color::White,ink=studio_ui::ink(),edge=Color(255,190,200,211);
        if(primary){fill=pressed?palette.strong:hot?studio_ui::mix(palette.accent,palette.strong,.45):palette.accent;ink=Color::White;edge=fill;}
        else if(selected||link){fill=selected?palette.selected:palette.soft;ink=palette.strong;edge=selected?palette.accent:palette.border;}
        else if(quiet){fill=Color(255,241,244,247);edge=fill;}
        if(!primary&&!disabled&&(hot||pressed)){fill=pressed?palette.selected:palette.hover;edge=palette.accent;ink=palette.strong;}
        if(disabled){fill=Color(255,246,247,249);edge=fill;ink=Color(255,123,133,146);}
        RectF surface(2,2,w-4,h-4);GraphicsPath outline;studio_ui::roundPath(outline,surface,4);
        SolidBrush brush(fill);g.FillPath(&brush,&outline);Pen border(edge,1);g.DrawPath(&border,&outline);
        if(focus){GraphicsPath ring;studio_ui::roundPath(ring,RectF(.65f,.65f,w-1.3f,h-1.3f),5.5f);Pen accent(palette.accent,1);g.DrawPath(&accent,&ring);}
        auto value=language?caption:studio_i18n::tr(caption);
        const bool withIcon=icon!=ActionIcon::None,rtl=studio_i18n::rtl();
        const float gap=withIcon?6.f:0.f,glyph=withIcon?14.f:0.f,inset=(link||id==kTutorialButton)?12.f:8.f;
        const float available=std::max(1.f,w-2*inset-glyph-gap);
        bool bold=primary||selected;float size=13;
        StringFormat format;format.SetFormatFlags(StringFormatFlagsNoWrap);RectF measured;
        g.MeasureString(value.c_str(),int(value.size()),studio_ui::cachedFont(size,bold),PointF(),&format,&measured);
        if(measured.Width>available)size=std::max(9.f,size*available/measured.Width);
        g.MeasureString(value.c_str(),int(value.size()),studio_ui::cachedFont(size,bold),PointF(),&format,&measured);
        float textWidth=std::min(available,measured.Width+2),content=textWidth+glyph+gap;
        float x=(link||id==kTutorialButton)?(rtl?w-inset-content:inset):(w-content)/2;
        float lift=pressed&&!disabled?1.f:0.f;
        bool glyphRight=link?!rtl:rtl;
        float ix=glyphRight?x+textWidth+gap:x,tx=withIcon&&!glyphRight?x+glyph+gap:x;
        if(withIcon)actionGlyph(g,icon,ink,ix,(h-14.f)/2+lift);
        studio_ui::label(g,value,RectF(tx,lift,textWidth,h),size,ink,bold,true,language);
    }
    bool paintButton(DRAWITEMSTRUCT* item){
        if(item->CtlType!=ODT_BUTTON)return false;
        bool selected=item->CtlID==UINT(810+(category==4?1:category))||item->CtlID==UINT(kLang+studio_i18n::current()),primary=item->CtlID==800;
        UINT dpi=GetDpiForWindow(hwnd);int w=item->rcItem.right,h=item->rcItem.bottom;
        if(w<=0||h<=0)return false;
        unsigned state=(selected?1:0)|(item->itemState&ODS_SELECTED?2:0)|(item->itemState&ODS_DISABLED?4:0)|(GetPropW(item->hwndItem,L"StudioSettingsHot")?8:0)|((item->itemState&ODS_FOCUS)&&!(item->itemState&ODS_NOFOCUSRECT)?16:0);
        auto& image=buttonImages[{item->CtlID,state}];
        const auto caption=text(item->CtlID);
        HDC memory=CreateCompatibleDC(item->hDC);if(!memory)return studio_ui::button(item,primary,selected,dpi/96.f);
        bool build=!image.bitmap||image.width!=w||image.height!=h||image.dpi!=dpi||image.skin!=studio_ui::skinRevision()||image.caption!=caption;
        if(build){
            if(image.bitmap)DeleteObject(image.bitmap);
            image.bitmap=CreateCompatibleBitmap(item->hDC,w,h);image.width=w;image.height=h;image.dpi=dpi;image.skin=studio_ui::skinRevision();image.caption=caption;
        }
        if(!image.bitmap){DeleteDC(memory);return studio_ui::button(item,primary,selected,dpi/96.f);}
        auto old=SelectObject(memory,image.bitmap);
        if(build){if(item->CtlID>=810&&item->CtlID<810+kCategories)drawNavigation(memory,int(item->CtlID)-810,caption,w,h,dpi/96.f,state);else drawAction(memory,int(item->CtlID),caption,w,h,dpi/96.f,state);}
        BitBlt(item->hDC,0,0,w,h,memory,0,0,SRCCOPY);SelectObject(memory,old);DeleteDC(memory);
        return true;
    }
    HBITMAP pagePaint[kCategories]={};int paintWidth=0,paintHeight=0,paintLanguage=-1;UINT paintDpi=0;bool paintCacheDisabled=false;
    void clearPaintCache(){for(auto& image:pagePaint){if(image)DeleteObject(image);image=nullptr;}}

    HWND navTips=nullptr;
    std::wstring navTipText;
    std::map<int,std::wstring> captions;std::wstring statusSource;
    void translate(){bool previousLoading=loading;loading=true;for(auto& c:captions){studio_i18n::setDlgItemText(hwnd,c.first,studio_i18n::tr(c.second).c_str());auto control=GetDlgItem(hwnd,c.first);auto ex=GetWindowLongPtrW(control,GWL_EXSTYLE);SetWindowLongPtrW(control,GWL_EXSTYLE,studio_i18n::rtl()?ex|WS_EX_RTLREADING:ex&~WS_EX_RTLREADING);}studio_i18n::setWindowText(hwnd,(L"Molecule Studio · "+studio_i18n::tr(L"设置")).c_str());
        fillSkinPresets();
        auto combo=GetDlgItem(hwnd,941);int selected=int(studio_i18n::sendMessage(combo,CB_GETCURSEL,0,0));studio_i18n::sendMessage(combo,CB_RESETCONTENT,0,0);for(auto v:{L"纵向",L"横向"})studio_i18n::sendMessage(combo,CB_ADDSTRING,0,(LPARAM)studio_i18n::tr(v).c_str());studio_i18n::sendMessage(combo,CB_SETCURSEL,selected,0);
        auto paper=GetDlgItem(hwnd,940);selected=int(studio_i18n::sendMessage(paper,CB_GETCURSEL,0,0));studio_i18n::sendMessage(paper,CB_DELETESTRING,6,0);studio_i18n::sendMessage(paper,CB_ADDSTRING,0,(LPARAM)studio_i18n::tr(L"自定义").c_str());studio_i18n::sendMessage(paper,CB_SETCURSEL,selected,0);
        for(int col=1;col<3;++col){auto name=studio_i18n::tr(col==1?L"缩写":L"来源");LVCOLUMNW c={};c.mask=LVCF_TEXT;c.pszText=&name[0];studio_i18n::sendDlgItemMessage(hwnd,961,LVM_SETCOLUMNW,col,(LPARAM)&c);}
        studio_i18n::sendDlgItemMessage(hwnd,968,EM_SETCUEBANNER,TRUE,(LPARAM)studio_i18n::tr(L"搜索缩写、别名或公式（如 SO4）…").c_str());
        studio_i18n::sendDlgItemMessage(hwnd,971,EM_SETCUEBANNER,TRUE,(LPARAM)studio_i18n::tr(L"缩写名称，例如 Ns").c_str());
        // The indented captions are composed after translation. Refresh the
        // labels in place so switching languages preserves unsaved checkboxes.
        auto menuList=GetDlgItem(hwnd,kMenuList);
        for(size_t i=0;menuList&&i<menuRows.size();++i){
            if(!menuRows[i])showPopupMode(menuList,int(i));
            auto caption=menuCaption(int(i));
            LVITEMW item={};item.pszText=const_cast<wchar_t*>(caption.c_str());
            ::SendMessageW(menuList,LVM_SETITEMTEXTW,i,(LPARAM)&item);
        }
        if(completionReady)fillCompletion();filterShortcuts();
        if(!statusSource.empty())studio_i18n::setDlgItemText(hwnd,802,studio_i18n::tr(statusSource).c_str());
        SendDlgItemMessageW(hwnd,kShortcutSearch,EM_SETCUEBANNER,TRUE,(LPARAM)studio_i18n::tr(L"搜索快捷键").c_str());RedrawWindow(hwnd,0,0,RDW_INVALIDATE|RDW_ALLCHILDREN);loading=previousLoading;
    }
    DrawingSettings* drawing=nullptr;AiWindow* ai=nullptr;studioio::Page page;DocumentId pageDocument=0;
    // Task 9/10. Both callbacks are invoked from a button click only - never from show(),
    // populate(), select() or the 350 ms poll timer. Automated runs set silent so a test click
    // can never open a modal dialog.
    std::function<skillexport::Result()> exportSkill;
    std::function<bool(const wchar_t*)> openProjectLink;
    std::function<void()> openIllustratedTutorial;
    bool silent=false;
    std::function<studioio::Page()> getPage;
    std::function<DocumentId()> getDocument;
    std::function<void(const DrawingSettings&,bool)> applyDrawing;
    std::function<void(const studioio::Page&,DocumentId)> applyPage;
    std::function<void()> editShortcuts;
    std::function<std::wstring()> shortcutSummary;
    ~StudioSettingsWindow(){for(auto& b:buttonImages)if(b.second.bitmap)DeleteObject(b.second.bitmap);clearCompletionFonts();clearPaintCache();if(IsWindow(hwnd))DestroyWindow(hwnd);if(font)DeleteObject(font);}
    std::wstring text(int id)const{return AiWindow::controlText(GetDlgItem(hwnd,id));}
    void set(int id,const std::wstring& value){if(id==802)statusSource=value;auto translated=(id==802?studio_i18n::tr(value):value);if(id==926)translated=studio_i18n::tr(translated);if(text(id)!=translated)studio_i18n::setDlgItemText(hwnd,id,translated.c_str());}
    static std::wstring number(double value){wchar_t s[64];swprintf(s,64,L"%.6g",value);return s;}
    static std::wstring executableVersion(){
        wchar_t path[32768]={};
        const DWORD length=GetModuleFileNameW(nullptr,path,DWORD(sizeof(path)/sizeof(path[0])));
        if(!length||length>=sizeof(path)/sizeof(path[0]))return {};
        const DWORD size=GetFileVersionInfoSizeW(path,nullptr);
        if(!size)return {};
        std::vector<BYTE> data(size);
        if(!GetFileVersionInfoW(path,0,size,data.data()))return {};
        void* info=nullptr;UINT bytes=0;
        if(!VerQueryValueW(data.data(),L"\\",&info,&bytes)||bytes<sizeof(VS_FIXEDFILEINFO))return {};
        const auto& version=*static_cast<const VS_FIXEDFILEINFO*>(info);
        return std::to_wstring(HIWORD(version.dwProductVersionMS))+L"."+
            std::to_wstring(LOWORD(version.dwProductVersionMS))+L"."+
            std::to_wstring(HIWORD(version.dwProductVersionLS))+L"."+
            std::to_wstring(LOWORD(version.dwProductVersionLS));
    }
    static int group(int id){if(id==kMenuList)return kContext;if(id==kStorePage||id==kTutorialButton)return 8;if(id>=kLang&&id<kLang+15)return 7;if(id==kPresetButton||id==kEnter)return 1;if(id==kShortcutSearch)return 3;if(id>=kAuto&&id<=kFolder)return kRecovery;if(id>=kSkinPreset&&id<=kSkinReset)return kSkin;if(id>=1001&&id<=1010)return 0;if(id>=985&&id<=987)return 5;if(id==kCurrentVersion||(id>=983&&id<=984))return 8;if(id==980||id==981)return 7;if(id>=970&&id<=974)return 6;if(id==988||id==968)return 5;if(id>=960&&id<=974)return 5;if(id>=950&&id<=953)return 4;if(id>=910&&id<=917)return 0;if(id==927||id==1197)return 1;if(id>=920&&id<=926)return 1;if(id>=940&&id<=946)return 2;if(id>=930&&id<=932)return 3;return -1;}
    std::vector<DrawingSettings> customStyles;
    DrawingSettings drawingDraft()const{
        DrawingSettings d=*drawing;struct Field{int id;double low,high;double* value;const char* title;};
        for(auto f:std::vector<Field>{{910,2,200,&d.bondLength,"键长 2–200 pt"},{911,.1,12,&d.lineWidth,"线宽 0.1–12 pt"},{915,4,96,&d.fontSize,"原子字号 4–96 pt"},{1001,30,180,&d.chainAngle,"链角 30–180°"},{1002,1,100,&d.bondSpacing,"键间距 1–100%"},{1003,.1,24,&d.boldWidth,"粗键宽 0.1–24 pt"},{1004,0,20,&d.marginWidth,"留白 0–20 pt"},{1005,.1,20,&d.hashSpacing,"虚楔线间距 0.1–20 pt"},{1009,4,96,&d.captionFontSize,"文字字号 4–96 pt"}})if(!DrawingSettings::parse(text(f.id).c_str(),f.low,f.high,f.value))throw std::runtime_error(std::string("请输入有效数值：")+f.title);
        d.fontName=text(914);d.captionFontName=text(1008);d.preset=text(916);if(d.preset.empty())d.preset=L"自定义参数";if(!d.valid())throw std::runtime_error("请检查字体名称及详细绘图参数。");return d;
    }
    void drawingFields(const DrawingSettings& d){bool was=loading;loading=true;set(910,number(d.bondLength));set(911,number(d.lineWidth));set(914,d.fontName);set(915,number(d.fontSize));set(1001,number(d.chainAngle));set(1002,number(d.bondSpacing));set(1003,number(d.boldWidth));set(1004,number(d.marginWidth));set(1005,number(d.hashSpacing));set(1008,d.captionFontName);set(1009,number(d.captionFontSize));loading=was;}
    void fillDrawingStyles(){bool was=loading;loading=true;customStyles=drawing->templates();bool found=journalStyle(drawing->preset)!=nullptr;for(const auto& x:customStyles)found|=x.preset==drawing->preset;if(!found)customStyles.push_back(*drawing);auto combo=GetDlgItem(hwnd,916);::SendMessageW(combo,CB_RESETCONTENT,0,0);for(const auto& x:journalStyles())::SendMessageW(combo,CB_ADDSTRING,0,(LPARAM)x.name);for(const auto& x:customStyles)::SendMessageW(combo,CB_ADDSTRING,0,(LPARAM)x.preset.c_str());::SendMessageW(combo,CB_SETCURSEL,::SendMessageW(combo,CB_FINDSTRINGEXACT,WPARAM(-1),(LPARAM)drawing->preset.c_str()),0);loading=was;}
    void chooseDrawingStyle(int i){if(i<0)return;DrawingSettings d=*drawing;if(size_t(i)<journalStyles().size()){d.use(journalStyles()[size_t(i)]);set(1010,journalStyles()[size_t(i)].source);EnableWindow(GetDlgItem(hwnd,1007),FALSE);}else{size_t k=size_t(i)-journalStyles().size();if(k>=customStyles.size())return;d=customStyles[k];set(1010,L"自定义模板 · 所有参数均可独立修改");EnableWindow(GetDlgItem(hwnd,1007),TRUE);}::SendDlgItemMessageW(hwnd,916,CB_SETCURSEL,i,0);drawingFields(d);dirty[0]=true;}
    bool storeDrawingTemplate(const std::wstring& name,const DrawingSettings& d){if(!DrawingSettings::safe(name,64))return false;for(const auto& x:journalStyles())if(_wcsicmp(x.name,name.c_str())==0)return false;auto rows=drawing->templates();auto copy=d;copy.preset=name;bool replaced=false;for(auto& x:rows)if(_wcsicmp(x.preset.c_str(),name.c_str())==0){x=copy;replaced=true;break;}if(!replaced)rows.push_back(copy);return drawing->saveTemplates(rows);}
    bool eraseDrawingTemplate(const std::wstring& name){auto rows=drawing->templates();auto before=rows.size();rows.erase(std::remove_if(rows.begin(),rows.end(),[&](const DrawingSettings& x){return x.preset==name;}),rows.end());return before!=rows.size()&&drawing->saveTemplates(rows);}
    void refreshModels(){
        auto combo=GetDlgItem(hwnd,923);auto original=text(923);studio_i18n::sendMessage(combo,CB_RESETCONTENT,0,0);auto src=GetDlgItem(ai->hwnd,704);int n=int(studio_i18n::sendMessage(src,CB_GETCOUNT,0,0));
        for(int i=0;i<n;i++){int length=int(studio_i18n::sendMessage(src,CB_GETLBTEXTLEN,i,0));if(length<0||length>500)continue;std::wstring s(size_t(length)+1,0);studio_i18n::sendMessage(src,CB_GETLBTEXT,i,(LPARAM)&s[0]);studio_i18n::sendMessage(combo,CB_ADDSTRING,0,(LPARAM)s.c_str());}
        set(923,original.empty()?W(ai->get(704)):original);
    }
    std::vector<completionsearch::Hit> completionRows;
    void toggleCompletion(HWND list,int row){
        if(row<0||size_t(row)>=completionRows.size())return;
        auto& hit=completionRows[row];if(hit.formula||hit.reference||hit.entry.key.empty())return;
        bool enabled=!hit.entry.enabled;
        if(chemcompletion::setEnabled(hit.entry.key,enabled)){
            for(auto& other:completionRows)if(other.entry.key==hit.entry.key)other.entry.enabled=enabled;
            set(802,enabled?L"已启用该缩写 · 立即生效":L"已停用该缩写 · 不再自动补齐");
            InvalidateRect(list,nullptr,FALSE);
        }else set(802,L"无法保存基团补齐清单，请检查程序目录是否可写。");
    }
    static LRESULT CALLBACK completionInput(HWND list,UINT m,WPARAM w,LPARAM l,UINT_PTR id,DWORD_PTR data){
        auto self=reinterpret_cast<StudioSettingsWindow*>(data);
        if(m==WM_KEYDOWN&&w==VK_SPACE){
            if(!(l&(1LL<<30)))self->toggleCompletion(list,ListView_GetNextItem(list,-1,LVNI_FOCUSED));
            return 0;
        }
        if(m==WM_LBUTTONDOWN||m==WM_LBUTTONDBLCLK){
            LVHITTESTINFO hit={};hit.pt={GET_X_LPARAM(l),GET_Y_LPARAM(l)};
            int row=ListView_HitTest(list,&hit);
            if(row>=0&&(hit.flags&LVHT_ONITEMSTATEICON)){
                SetFocus(list);ListView_SetItemState(list,row,LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);
                if(m==WM_LBUTTONDOWN)self->toggleCompletion(list,row);return 0;
            }
        }
        if(m==WM_NCDESTROY)RemoveWindowSubclass(list,completionInput,id);
        return DefSubclassProc(list,m,w,l);
    }
    void fillCompletion(){
        auto list=GetDlgItem(hwnd,961);if(!list)return;
        completionReady=true;completionFilling=true;
        completionRows=completionsearch::search(U(text(968)));
        completionKeys.clear();completionNames.clear();size_t formulas=0;
        for(const auto& hit:completionRows){completionKeys.push_back(hit.entry.key);completionNames.push_back(hit.entry.name);formulas+=hit.formula;}
        ListView_SetItemState(list,-1,0,LVIS_SELECTED|LVIS_FOCUSED);
        ListView_SetItemCountEx(list,int(completionRows.size()),0);
        if(!completionRows.empty())ListView_EnsureVisible(list,0,FALSE);
        InvalidateRect(list,nullptr,FALSE);
        completionFilling=false;
        set(967,std::to_wstring(completionRows.size())+L" · "+studio_i18n::tr(L"缩写清单"));
        if(category==5&&!text(968).empty())set(802,completionRows.empty()?L"没有匹配结果；支持缩写、别名与常用公式，清空可查看全部缩写。":formulas?L"公式行展示排版预览，由上方公式排版开关控制；不代表可展开官能团。":L"按精确、包含、近似排序；搜索不会修改实际化学标签。");
    }
    void populate(){
        loading=true;for(auto& d:dirty)d=false;completionDirty=false;formulaDirty=false;
        skinDraft=studio_ui::currentSkin();
        if(!groupsOnly){
            CheckDlgButton(hwnd,kAuto,recovery::get(L"enabled",1));CheckDlgButton(hwnd,kEnter,recovery::get(L"enter",1));
            set(kMinutes,std::to_wstring(recovery::get(L"minutes",10)));set(kCount,std::to_wstring(recovery::get(L"count",1000)));set(kMb,std::to_wstring(recovery::get(L"mb",512)));
            int days=recovery::get(L"days",365),values[]={0,365,30,7,1},i=0;while(i<5&&values[i]!=days)++i;
            SendDlgItemMessageW(hwnd,kAge,CB_SETCURSEL,i,0);set(kDays,std::to_wstring(days?days:365));EnableWindow(GetDlgItem(hwnd,kDays),i==5);
        }
        skinDirty=false;
        fillMenuChoices();
        studio_i18n::sendDlgItemMessage(hwnd,kSkinPreset,CB_SETCURSEL,skinDraft.selected,0);
        showSkinColor();
        CheckDlgButton(hwnd,917,chemcompletion::enabled()?BST_CHECKED:BST_UNCHECKED);
        completionReady=false;if(GetDlgItem(hwnd,969)){CheckDlgButton(hwnd,969,chemcompletion::enabled()?BST_CHECKED:BST_UNCHECKED);CheckDlgButton(hwnd,966,chemcompletion::formulaLayout()?BST_CHECKED:BST_UNCHECKED);}
        set(950,W(ai->preset));fillDrawingStyles();drawingFields(*drawing);set(1010,journalStyle(drawing->preset)?journalStyle(drawing->preset)->source:L"自定义参数 · 所有参数均可独立修改");EnableWindow(GetDlgItem(hwnd,1007),journalStyle(drawing->preset)==nullptr);CheckDlgButton(hwnd,912,BST_CHECKED);
        set(920,W(ai->get(702)));set(921,W(ai->get(706)));CheckDlgButton(hwnd,922,IsDlgButtonChecked(ai->hwnd,707));set(923,W(ai->get(704)));refreshModels();set(926,W(ai->apiStatus));
        page=getPage();pageDocument=getDocument();set(942,number(page.width*25.4/72));set(943,number(page.height*25.4/72));set(944,std::to_wstring(page.across));set(945,std::to_wstring(page.down));
        studio_i18n::sendDlgItemMessage(hwnd,940,CB_SETCURSEL,6,0);studio_i18n::sendDlgItemMessage(hwnd,941,CB_SETCURSEL,page.width>page.height?1:0,0);
        CheckDlgButton(hwnd,946,pagedefaults::current().enabled?BST_CHECKED:BST_UNCHECKED);
        filterShortcuts();set(802,customgroups::readError().empty()?L"更改选项后点击“保存设置”":W(customgroups::readError()));loading=false;
    }
    static const wchar_t* storeUrl(){return L"https://apps.microsoft.com/detail/9nc68npqh23x";}
    std::vector<const contextmenu::Option*> menuRows;
    std::map<int,std::wstring> menuHeaders;
    std::map<const contextmenu::Option*,bool> menuDraft;
    std::set<std::wstring> expandedCategories;
    std::map<std::wstring,bool> popupFoldDraft;
    bool changingMenu=false;
    std::wstring menuCaption(int i)const{
        if(auto row=menuRows[i])return L"      "+studio_i18n::tr(row->caption);
        const auto& name=menuHeaders.at(i);
        return std::wstring(expandedCategories.count(name)?L"▾  ":L"▸  ")+studio_i18n::tr(name);
    }
    void showPopupMode(HWND list,int header){
        auto mode=popupFoldDraft.at(menuHeaders.at(header))
            ?studio_i18n::tr(L"子菜单"):studio_i18n::tr(L"平铺");
        LVITEMW cell={};cell.iSubItem=2;cell.pszText=&mode[0];SendMessageW(list,LVM_SETITEMTEXTW,header,(LPARAM)&cell);
    }
    void togglePopupMode(HWND list,int header){
        auto& folded=popupFoldDraft.at(menuHeaders.at(header));folded=!folded;showPopupMode(list,header);
    }
    void menuSummary(HWND list,int header){
        const auto& category=menuHeaders.at(header);int count=0,enabled=0;
        for(const auto& entry:menuDraft)if(category==entry.first->category){++count;enabled+=entry.second;}
        ListView_SetCheckState(list,header,enabled==count);
        auto summary=std::to_wstring(enabled)+L" / "+std::to_wstring(count);
        LVITEMW item={};item.iSubItem=1;item.pszText=const_cast<wchar_t*>(summary.c_str());SendMessageW(list,LVM_SETITEMTEXTW,header,(LPARAM)&item);
    }
    void renderMenuChoices(){
        auto list=GetDlgItem(hwnd,kMenuList);if(!list)return;
        bool visible=IsWindowVisible(list)!=FALSE;changingMenu=true;if(visible)SendMessageW(list,WM_SETREDRAW,FALSE,0);ListView_DeleteAllItems(list);menuRows.clear();menuHeaders.clear();
        std::vector<std::wstring> categories;
        for(auto& row:contextmenu::options())if(menuDraft.count(&row)&&
            std::find(categories.begin(),categories.end(),row.category)==categories.end())categories.push_back(row.category);
        auto insert=[&](const contextmenu::Option* row){
            int i=int(menuRows.size());menuRows.push_back(row);auto label=menuCaption(i);
            LVITEMW item={};item.mask=LVIF_TEXT;item.iItem=i;item.pszText=&label[0];SendMessageW(list,LVM_INSERTITEMW,0,(LPARAM)&item);
            return i;
        };
        for(const auto& category:categories){
            int header=int(menuRows.size());menuHeaders[header]=category;insert(nullptr);menuSummary(list,header);showPopupMode(list,header);
            if(expandedCategories.count(category))for(auto& row:contextmenu::options())if(category==row.category&&menuDraft.count(&row)){
                int i=insert(&row);ListView_SetCheckState(list,i,menuDraft.at(&row));
            }
        }
        if(visible)SendMessageW(list,WM_SETREDRAW,TRUE,0);InvalidateRect(list,nullptr,TRUE);changingMenu=false;
    }
    void fillMenuChoices(){
        menuDraft.clear();popupFoldDraft.clear();
        for(auto& row:contextmenu::options())if(!(row.scope==contextmenu::Selection&&row.command==79)){
            menuDraft[&row]=contextmenu::visible(row);
            if(!popupFoldDraft.count(row.category))popupFoldDraft[row.category]=contextmenu::folded(row.category);
        }
        renderMenuChoices();
    }
    void foldMenuCategory(int header,bool expand){
        auto found=menuHeaders.find(header);if(found==menuHeaders.end())return;
        const auto name=found->second;if(bool(expandedCategories.count(name))==expand)return;
        auto list=GetDlgItem(hwnd,kMenuList);RECT old={};ListView_GetItemRect(list,header,&old,LVIR_BOUNDS);
        if(expand)expandedCategories.insert(name);else expandedCategories.erase(name);
        renderMenuChoices();
        // Rows before this header do not change when its own children fold.
        RECT current={};ListView_GetItemRect(list,header,&current,LVIR_BOUNDS);
        ListView_Scroll(list,0,current.top-old.top);
        ListView_SetItemState(list,header,LVIS_FOCUSED|LVIS_SELECTED,LVIS_FOCUSED|LVIS_SELECTED);
        ListView_EnsureVisible(list,header,FALSE);
    }
    // The native report list retains selection, keyboard navigation and accessible
    // item text. Painting and pointer handling share the same button bounds.
    static RECT menuModeBounds(HWND list,int index){
        RECT cell={};ListView_GetSubItemRect(list,index,2,LVIR_BOUNDS,&cell);
        auto dpi=GetDpiForWindow(list);InflateRect(&cell,-MulDiv(4,dpi,96),0);
        int height=MulDiv(24,dpi,96);cell.top+=(cell.bottom-cell.top-height)/2;cell.bottom=cell.top+height;
        return cell;
    }
    LRESULT drawMenuRow(NMLVCUSTOMDRAW* draw){
        auto& cd=draw->nmcd;
        if(cd.dwDrawStage==CDDS_PREPAINT)return CDRF_NOTIFYITEMDRAW;
        if(cd.dwDrawStage!=CDDS_ITEMPREPAINT||cd.dwItemSpec>=menuRows.size())return CDRF_DODEFAULT;
        HWND list=cd.hdr.hwndFrom;int i=int(cd.dwItemSpec);
        RECT row={},countCell={};
        ListView_GetItemRect(list,i,&row,LVIR_BOUNDS);ListView_GetSubItemRect(list,i,1,LVIR_BOUNDS,&countCell);
        auto mode=menuModeBounds(list,i);
        bool group=menuRows[i]==nullptr,selected=ListView_GetItemState(list,i,LVIS_SELECTED)!=0;
        auto& palette=studio_ui::skinColors();
        Graphics g(cd.hdc);g.SetSmoothingMode(SmoothingModeAntiAlias);g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
        float dpi=GetDpiForWindow(list)/96.f;
        g.ScaleTransform(dpi,dpi);
        float x=row.left/dpi,y=row.top/dpi,w=(row.right-row.left)/dpi,height=(row.bottom-row.top)/dpi,cy=y+height*.5f;
        SolidBrush bg(selected?palette.hover:group?Color(Color::White):palette.soft);
        g.FillRectangle(&bg,x,y,w,height);
        if(group){Pen rule(palette.border,1/dpi);g.DrawLine(&rule,x,y+height-1/dpi,x+w,y+height-1/dpi);}
        wchar_t count[40]={};
        LVITEMW summary={};summary.iSubItem=1;summary.pszText=count;summary.cchTextMax=40;
        SendMessageW(list,LVM_GETITEMTEXTW,i,(LPARAM)&summary);
        bool checked=ListView_GetCheckState(list,i)!=FALSE,partial=group&&!checked&&_wtoi(count)>0;
        float bx=x+(group?7:32);
        studio_ui::round(g,RectF(bx,cy-7,14,14),3,checked||partial?palette.accent:studio_ui::muted());
        if(!checked&&!partial)studio_ui::round(g,RectF(bx+1.3f,cy-5.7f,11.4f,11.4f),2,Color::White);
        else{
            Pen mark(Color::White,1.6f);mark.SetLineJoin(LineJoinRound);mark.SetLineCap(LineCapRound,LineCapRound,DashCapRound);
            if(partial)g.DrawLine(&mark,bx+3.5f,cy,bx+10.5f,cy);
            else{PointF tick[]={{bx+3.2f,cy},{bx+6,cy+2.6f},{bx+10.7f,cy-3}};g.DrawLines(&mark,tick,3);}
        }
        if(group){
            float cx=x+35;
            PointF collapsed[]={{cx-1.8f,cy-3.2f},{cx+1.6f,cy},{cx-1.8f,cy+3.2f}};
            PointF expanded[]={{cx-3.2f,cy-1.6f},{cx,cy+1.6f},{cx+3.2f,cy-1.6f}};
            Pen arrow(studio_ui::muted(),1.4f);arrow.SetLineJoin(LineJoinRound);
            g.DrawLines(&arrow,expandedCategories.count(menuHeaders.at(i))?expanded:collapsed,3);
        }
        float labelX=x+(group?48:55);
        studio_ui::label(g,group?menuHeaders.at(i):menuRows[i]->caption,RectF(labelX,y,countCell.left/dpi-labelX-3,height),13,studio_ui::ink(),group);
        if(group){
            studio_ui::label(g,count,RectF(countCell.left/dpi,y,(countCell.right-countCell.left)/dpi,height),12,studio_ui::muted(),false,true,true);
            RectF track(mode.left/dpi,mode.top/dpi,(mode.right-mode.left)/dpi,(mode.bottom-mode.top)/dpi);
            studio_ui::round(g,track,6,palette.tab);
            bool folded=popupFoldDraft.at(menuHeaders.at(i));
            for(int side=0;side<2;++side){
                bool active=bool(side)==folded;
                RectF segment(track.X+side*track.Width*.5f+2,track.Y+2,track.Width*.5f-4,track.Height-4);
                if(active)studio_ui::round(g,segment,4,Color::White);
                studio_ui::label(g,side?L"子菜单":L"平铺",segment,11.5f,active?palette.strong:studio_ui::muted(),active,true);
            }
        }
        if(selected&&GetFocus()==list){
            SolidBrush bar(palette.accent);g.FillRectangle(&bar,x,y+5,2.f,height-10);
        }
        return CDRF_SKIPDEFAULT;
    }
    static LRESULT CALLBACK menuListProc(HWND list,UINT msg,WPARAM w,LPARAM l,UINT_PTR id,DWORD_PTR data){
        auto self=reinterpret_cast<StudioSettingsWindow*>(data);
        if(msg==WM_LBUTTONDOWN||msg==WM_LBUTTONDBLCLK){
            LVHITTESTINFO hit={};hit.pt.x=GET_X_LPARAM(l);hit.pt.y=GET_Y_LPARAM(l);
            int index=ListView_SubItemHitTest(list,&hit);auto header=self->menuHeaders.find(index);
            if(index>=0&&size_t(index)<self->menuRows.size()&&hit.iSubItem==0){
                RECT bounds={};ListView_GetItemRect(list,index,&bounds,LVIR_BOUNDS);
                UINT dpi=GetDpiForWindow(list);bool group=header!=self->menuHeaders.end();
                int left=bounds.left+MulDiv(group?0:25,dpi,96);
                if(hit.pt.x>=left&&hit.pt.x<left+MulDiv(28,dpi,96)){
                    if(msg==WM_LBUTTONDOWN){
                        SetFocus(list);ListView_SetItemState(list,index,LVIS_FOCUSED|LVIS_SELECTED,LVIS_FOCUSED|LVIS_SELECTED);
                        ListView_SetCheckState(list,index,!ListView_GetCheckState(list,index));
                    }
                    return 0;
                }
                // The report list's original checkbox is still at the far left.
                if(!group&&hit.pt.x<left)return 0;
            }
            if(header!=self->menuHeaders.end()&&hit.iSubItem==2){
                auto buttons=menuModeBounds(list,index);if(!PtInRect(&buttons,hit.pt))return 0;
                if(msg==WM_LBUTTONDOWN){
                    SetFocus(list);ListView_SetItemState(list,index,LVIS_FOCUSED|LVIS_SELECTED,LVIS_FOCUSED|LVIS_SELECTED);
                    self->popupFoldDraft.at(header->second)=hit.pt.x>=(buttons.left+buttons.right)/2;
                    self->showPopupMode(list,index);
                }
                return 0;
            }
            RECT label={};
            // Full-row selection can report all item flags even over the label.
            // The checkbox occupies the space before the native label bounds.
            if(header!=self->menuHeaders.end()&&hit.iSubItem==0&&ListView_GetItemRect(list,index,&label,LVIR_LABEL)&&hit.pt.x>=label.left){
                if(msg==WM_LBUTTONDOWN){SetFocus(list);self->foldMenuCategory(index,!self->expandedCategories.count(header->second));}
                return 0;
            }
        }
        if(msg==WM_NCDESTROY)RemoveWindowSubclass(list,menuListProc,id);
        return DefSubclassProc(list,msg,w,l);
    }
    void changeMenuChoice(NMLISTVIEW* evt){
        if(changingMenu||evt->iItem<0||size_t(evt->iItem)>=menuRows.size()||
           !((evt->uOldState^evt->uNewState)&LVIS_STATEIMAGEMASK))return;
        changingMenu=true;auto list=evt->hdr.hwndFrom;int i=evt->iItem;
        bool on=ListView_GetCheckState(list,i)!=FALSE;
        if(auto row=menuRows[i]){
            menuDraft[row]=on;while(i>0&&menuRows[i])--i;
        }else{
            const auto& category=menuHeaders.at(i);
            for(auto& entry:menuDraft)if(category==entry.first->category)entry.second=on;
            for(int j=i+1;j<int(menuRows.size())&&menuRows[j];++j)ListView_SetCheckState(list,j,on);
        }
        menuSummary(list,i);changingMenu=false;
    }
    void saveMenuChoices(){
        for(auto& entry:menuDraft)if(entry.second!=contextmenu::visible(*entry.first))recovery::put(entry.first->key,entry.second);
        for(auto& entry:popupFoldDraft)if(entry.second!=contextmenu::folded(entry.first))recovery::put(contextmenu::foldKey(entry.first),entry.second);
    }
    void filterShortcuts(){
        if(!shortcutSummary)return;
        auto query=text(kShortcutSearch);
        std::wistringstream lines(shortcutSummary());std::wstring line,filtered;
        while(std::getline(lines,line)){
            if(!line.empty()&&line.back()==L'\r')line.pop_back();
            if(query.empty()||FindStringOrdinal(FIND_FROMSTART,line.c_str(),-1,query.c_str(),-1,TRUE)>=0)
                filtered+=line+L"\r\n";
        }
        set(931,filtered);
    }
    void select(int index){
        int next=groupsOnly?kGroups:std::max(0,std::min(kCategories-1,index));
        if(!groupsOnly&&next==kGroups)next=0;
        if(next==category&&IsWindowVisible(hwnd))return;
        if(category==5)KillTimer(hwnd,2);
        int previous=category;category=next;
        if(category==7)set(802,L"");
        else if(previous==7&&statusSource.empty())set(802,L"更改选项后点击“保存设置”");
        HWND focus=GetFocus();if(focus&&IsChild(hwnd,focus)&&group(GetDlgCtrlID(focus))==previous)SetFocus(GetDlgItem(hwnd,810+(category==4?1:category)));
        // Change the two pages in one window-manager operation, then repaint
        // their shared area once. Hidden pages keep their controls and drafts.
        std::vector<std::pair<HWND,bool>> changes;
        auto collect=[&](int page,bool show){
            for(auto c:pageControls[page])if(bool(GetWindowLongPtrW(c,GWL_STYLE)&WS_VISIBLE)!=show)changes.emplace_back(c,show);
        };
        if(previous>=0)collect(previous,false);
        else for(int page=0;page<kCategories;++page)if(page!=category)collect(page,false);
        collect(category,true);
        const UINT flags=SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE|SWP_NOREDRAW;
        if(!changes.empty()){
            HDWP batch=BeginDeferWindowPos(int(changes.size()));
            for(auto change:changes)if(batch)batch=DeferWindowPos(batch,change.first,nullptr,0,0,0,0,flags|(change.second?SWP_SHOWWINDOW:SWP_HIDEWINDOW));
            if(!batch||!EndDeferWindowPos(batch))for(auto change:changes)ShowWindow(change.first,change.second?SW_SHOWNA:SW_HIDE);
        }
        if(category==4)SetFocus(GetDlgItem(hwnd,950));
        if(category==5&&!completionReady)fillCompletion();
        if(previous>=0)InvalidateRect(GetDlgItem(hwnd,810+(previous==4?1:previous)),nullptr,FALSE);
        InvalidateRect(GetDlgItem(hwnd,810+(category==4?1:category)),nullptr,FALSE);
        RECT content;GetClientRect(hwnd,&content);content.left=MulDiv(178,GetDpiForWindow(hwnd),96);
        RedrawWindow(hwnd,&content,nullptr,RDW_INVALIDATE|RDW_NOCHILDREN);
        for(auto c:pageControls[category])RedrawWindow(c,nullptr,nullptr,RDW_INVALIDATE|RDW_FRAME|RDW_ALLCHILDREN);
    }
    bool syncAPI(){
        if(ai->process){set(926,L"请等待当前 AI 任务完成后修改连接配置。");return false;}
        auto endpoint=text(920),model=text(923),key=text(921);
        if(endpoint.find(L"https://")!=0||endpoint.size()>2000){set(926,L"请输入有效的 HTTPS API 基础地址。");return false;}
        if(model.empty())model=L"auto";
        if(key.size()>512||model.size()>120){set(926,L"密钥或模型名称过长。");return false;}
        ai->set(702,U(endpoint));ai->set(706,U(key));ai->set(704,U(model));CheckDlgButton(ai->hwnd,707,IsDlgButtonChecked(hwnd,922));ai->set(723,"模型 · "+U(model));
        // Minimal hook for task 7: the AI pane's "not configured" banner follows these controls,
        // and WM_SETTEXT on an EDIT does not raise EN_CHANGE. One call, no layout change.
        if(IsWindow(ai->hwnd))ai->refreshConfiguration(true);return true;
    }
    bool save(){
        try{
            DrawingSettings draft=*drawing;auto draftPage=page;
            if(skinDirty&&!readSkinColor(skinDraft.colors[skinDraft.selected])){
                select(kSkin);set(802,L"请输入六位 HEX 颜色，例如 #4062BE。");return false;
            }
            if(dirty[0])draft=drawingDraft();
            if(dirty[2]){double width,height,across,down;if(!DrawingSettings::parse(text(942).c_str(),25.4,5080,&width)||!DrawingSettings::parse(text(943).c_str(),25.4,5080,&height)||!DrawingSettings::parse(text(944).c_str(),1,pagedefaults::maxSheetsPerAxis,&across)||!DrawingSettings::parse(text(945).c_str(),1,pagedefaults::maxSheetsPerAxis,&down)||across!=int(across)||down!=int(down))throw std::runtime_error("请检查纸张尺寸和张数：宽高 25.4–5080 mm；横向、纵向各 1–30 张。");draftPage.width=width*72/25.4;draftPage.height=height*72/25.4;draftPage.across=int(across);draftPage.down=int(down);if(getDocument()!=pageDocument)throw std::runtime_error("当前文档已切换，请重新打开设置后修改页面。");}
            if(!groupsOnly){
                auto positive=[&](int id){auto str=text(id);double n;if(!DrawingSettings::parse(str.c_str(),1,1000000,&n)||n!=int(n)){select(kRecovery);throw std::runtime_error("请输入 1 至 1000000 之间的整数");}return int(n);};
                int mins=positive(kMinutes),count=positive(kCount),mb=positive(kMb),index=SendDlgItemMessageW(hwnd,kAge,CB_GETCURSEL,0,0),values[]={0,365,30,7,1};
                int days=index>=0&&index<5?values[index]:positive(kDays);
                saveMenuChoices();recovery::put(L"minutes",mins);recovery::put(L"count",count);recovery::put(L"mb",mb);recovery::put(L"days",days);recovery::put(L"enabled",IsDlgButtonChecked(hwnd,kAuto)==BST_CHECKED);
                recovery::put(L"enter",IsDlgButtonChecked(hwnd,kEnter)==BST_CHECKED);ai->syncImageStatus();
            }
            if(dirty[1]&&!syncAPI()){select(1);return false;}
            if(completionDirty&&!chemcompletion::saveEnabled(IsDlgButtonChecked(hwnd,917)==BST_CHECKED))throw std::runtime_error("无法保存基团补齐设置，请检查程序目录是否可写。");
            if(formulaDirty&&!chemcompletion::saveFormulaLayout(IsDlgButtonChecked(hwnd,966)==BST_CHECKED))throw std::runtime_error("无法保存基团公式排版设置，请检查程序目录是否可写。");
            if(dirty[0]){if(!draft.save())throw std::runtime_error("无法保存绘图默认值，请检查程序目录是否可写。");*drawing=draft;applyDrawing(draft,IsDlgButtonChecked(hwnd,912)==BST_CHECKED);}
            if(dirty[4]){auto value=U(text(950));if(value.size()>24000)throw std::runtime_error("预设提示词过长，请控制在 6000 字以内。");ai->preset=value;}
            if(dirty[1]||dirty[4])ai->save();bool savedDefault=false;
            if(dirty[2]){applyPage(draftPage,pageDocument);page=draftPage;
                pagedefaults::Values defaults;defaults.width=draftPage.width;defaults.height=draftPage.height;defaults.across=draftPage.across;defaults.down=draftPage.down;defaults.enabled=IsDlgButtonChecked(hwnd,946)==BST_CHECKED;
                if(!pagedefaults::save(defaults))throw std::runtime_error("无法保存默认页面设置，请检查程序目录是否可写。");
                savedDefault=defaults.enabled;}
            if(skinDirty){
                if(!skinDraft.save(skinPath))throw std::runtime_error("无法保存皮肤，请检查程序目录是否可写。");
                studio_ui::applySkin(skinDraft);
                skinDirty=false;
            }
            for(auto& d:dirty)d=false;completionDirty=false;formulaDirty=false;set(802,savedDefault?L"已保存 · 当前文档已更新，并设为新建文档默认页面":L"已保存 · 设置已更新");return true;
        }catch(const std::exception& e){set(802,W(e.what()));return false;}
    }
    void poll(){
        if(!IsWindowVisible(hwnd)||category!=1)return;
        bool running=ai&&ai->process;for(int id:{920,921,922,923,924,925}){auto c=GetDlgItem(hwnd,id);if(bool(IsWindowEnabled(c))==running)EnableWindow(c,!running);}
        if(category==1){if(waiting&&!running){loading=true;refreshModels();loading=false;waiting=false;}set(926,W(ai->apiStatus));}
    }
    // Task 9: only this button handler copies the built-in skill. The destination may be
    // overridden by an environment variable so the self-test never opens a folder dialog.
    bool exportSkillNow(){
        std::wstring folder;wchar_t override[32768]={};
        if(GetEnvironmentVariableW(L"MOLECULE_STUDIO_SKILL_EXPORT_DIR",override,32768))folder=override;
        else if(silent){set(802,L"测试模式未选择目标文件夹");return false;}
        else if(!skillexport::chooseFolder(hwnd,&folder)){set(802,L"已取消导出 AI 绘图 Skill");return false;}
        auto result=skillexport::exportTo(skillexport::builtinSkillDir(),folder);
        set(802,result.ok?(L"已导出 AI 绘图 Skill（"+std::to_wstring(result.files)+L" 个文件）："+result.target):result.error);
        return result.ok;
    }
    void layout(){
        RECT r;GetClientRect(hwnd,&r);double dpi=GetDpiForWindow(hwnd)/96.;auto px=[&](int n){return int(n*dpi);};int w=r.right,h=r.bottom,x=px(202),right=w-px(30),content=right-x;
        auto move=[&](int id,int a,int b,int c,int d){auto child=GetDlgItem(hwnd,id);if(!child)return;RECT old;GetWindowRect(child,&old);MapWindowPoints(0,hwnd,(POINT*)&old,2);if(old.left!=a||old.top!=b||old.right-old.left!=std::max(1,c)||old.bottom-old.top!=std::max(1,d))MoveWindow(child,a,b,std::max(1,c),std::max(1,d),FALSE);};
        if(groupsOnly){
            x=px(24);content=right-x;
            int previewWidth=std::min(px(280),content/2);
            int listWidth=content-previewWidth-px(14);
            int height=std::max(px(80),h-px(336));
            move(970,x,px(74),content,px(104));
            move(971,x,px(190),content-px(150),px(32));
            move(972,right-px(138),px(190),px(138),px(32));
            move(974,x,px(240),listWidth,height);
            previewRect={right-previewWidth,px(240),right,px(240)+height};
            move(973,x,px(250)+height,px(138),px(32));
            move(802,x,h-px(49),content-px(106),px(32));
            move(801,right-px(90),h-px(49),px(90),px(32));
            return;
        }
        int languageWidth=(content-2*px(10))/3;
        for(int i=0;i<15;++i)move(kLang+i,x+(i%3)*(languageWidth+px(10)),px(112+(i/3)*52),languageWidth,px(42));
        move(981,x,px(388),content,px(32));
        move(kMenuList,x,px(103),content,std::max(px(160),h-px(205)));
        auto menuList=GetDlgItem(hwnd,kMenuList);
        if(menuList){int available=content-px(20);int countWidth=px(70),modeWidth=px(146);
            ListView_SetColumnWidth(menuList,0,std::max(px(150),available-countWidth-modeWidth));
            ListView_SetColumnWidth(menuList,1,countWidth);ListView_SetColumnWidth(menuList,2,modeWidth);}
        move(kPresetButton,x,px(490),px(140),px(34));
        move(kShortcutSearch,x,px(143),content-px(164),px(35));
        int order[]={0,1,2,3,kContext,5,kRecovery,kSkin,7,8};for(int i=0;i<10;i++)move(810+order[i],px(16),px(85+i*42),px(146),px(40));
        move(kAuto,x,px(104),content,px(30));move(kEnter,x+px(150),px(492),content-px(150),px(30));
        for(int i=0;i<3;++i)move(kMinutes+i,x,px(175+i*62),px(180),px(30));
        move(kAge,x,px(363),px(180),px(240));move(kDays,x+px(200),px(363),px(140),px(30));
        move(kFolder,x,px(426),px(215),px(34));
        move(kSkinPreset,x,px(128),px(292),px(220));
        move(kSkinHex,x,px(187),px(116),px(30));
        move(kSkinChoose,x+px(126),px(187),px(102),px(30));
        move(kSkinReset,x+px(238),px(187),px(114),px(30));
        bool compactTemplateNames=studio_i18n::current()<2;
        int saveWidth=px(compactTemplateNames?128:154),deleteWidth=px(compactTemplateNames?82:128);
        int saveX=right-deleteWidth-px(8)-saveWidth;
        move(916,x,px(104),saveX-px(10)-x,px(240));move(1006,saveX,px(104),saveWidth,px(30));
        move(1007,right-deleteWidth,px(104),deleteWidth,px(30));move(1010,x,px(138),content,px(27));
        {int col=(content-px(16))/2;move(914,x,px(192),col-px(64),px(220));move(915,x+col-px(56),px(192),px(56),px(30));move(1008,x+col+px(16),px(192),col-px(64),px(220));move(1009,right-px(56),px(192),px(56),px(30));}
        {int col=(content-px(32))/3;int ids[]={910,911,1003,1001,1002,1004,1005};for(int i=0;i<7;++i)move(ids[i],x+(i%3)*(col+px(16)),px(256+(i/3)*60),col,px(30));}
        move(912,x,px(420),content-px(158),px(30));move(913,right-px(144),px(420),px(144),px(34));move(917,x,px(460),content,px(30));
        move(920,x,px(134),content,px(32));move(921,x,px(202),content,px(32));move(922,x,px(242),content,px(26));
        move(923,x,px(308),std::max(px(180),content-px(120)),px(220));move(924,right-px(108),px(308),px(108),px(32));move(925,x,px(354),px(118),px(34));move(926,x,px(400),content,px(40));
        // Task 9: the built-in AI drawing skill can be saved from the AI page. Kept on the same
        // row band as 测试连接 so the page does not get taller and stays inside small windows.
        move(1197,x,px(445),content,px(34));move(927,right-px(240),px(352),px(240),px(32));
        // Updates and About links.
        move(kCurrentVersion,x,px(101),content,px(28));
        move(983,x,px(139),content,px(32));move(kStorePage,x,px(177),content,px(42));move(984,x,px(235),content,px(42));
        move(kTutorialButton,x,px(293),content,px(42));
        move(940,x,px(145),px(200),px(230));move(941,x+px(220),px(145),px(144),px(120));
        move(942,x,px(222),px(160),px(32));move(943,x+px(204),px(222),px(160),px(32));
        move(944,x,px(305),px(160),px(32));move(945,x+px(204),px(305),px(160),px(32));
        move(946,x,px(352),content,px(26));
        move(930,right-px(150),px(143),px(150),px(36));move(931,x,px(205),content,px(200));move(932,x,px(425),content,px(28));
        move(950,x,px(142),content,std::max(px(180),h-px(340)));move(951,x,h-px(162),px(158),px(34));move(952,x,px(108),content,px(24));move(953,x,h-px(120),content,px(24));
        // 基团补齐页：总开关、公式排版、可勾选缩写清单、自定义缩写。
        move(969,x,px(96),content-px(160),px(26));move(988,x+content-px(154),px(94),px(154),px(28));move(966,x,px(128),content,px(26));
        move(960,x,px(162),px(110),px(22));move(968,x+px(114),px(158),content-px(114),px(28));
        {int listTop=px(190),listHeight=std::max(px(96),h-listTop-px(274));move(961,x,listTop,content,listHeight);
         auto list=GetDlgItem(hwnd,961);if(list){
            int check=px(26),origin=px(86),nameWidth=std::max(px(120),content-check-origin-px(28));
            int widths[]={check,nameWidth,origin};for(int i=0;i<3;++i)if(int(studio_i18n::sendMessage(list,LVM_GETCOLUMNWIDTH,i,0))!=widths[i])studio_i18n::sendMessage(list,LVM_SETCOLUMNWIDTH,i,widths[i]);
         }}
        for(int i=0;i<3;++i)move(985+i,x+px(i*78),h-px(227),px(74),px(26));
        move(962,x,h-px(196),std::max(px(120),content-px(270)),px(34));
        if(auto edit=GetDlgItem(hwnd,962))RedrawWindow(edit,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_FRAME);
        move(963,right-px(250),h-px(196),px(108),px(30));move(964,right-px(134),h-px(196),px(134),px(30));
        move(965,x,h-px(156),px(150),px(30));move(967,x+px(164),h-px(156),std::max(px(120),content-px(164)),px(30));
        move(802,x,h-px(88),content,px(28));move(800,right-px(228),h-px(46),px(126),px(32));move(801,right-px(90),h-px(46),px(90),px(32));
    }
    void drawPage(HDC dc,RECT r){float dpi=GetDpiForWindow(hwnd)/96.f;Graphics g(dc);g.ScaleTransform(dpi,dpi);g.SetSmoothingMode(SmoothingModeAntiAlias);g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);float w=r.right/dpi,h=r.bottom/dpi;SolidBrush bg(Color(255,255,255,255));g.FillRectangle(&bg,0.f,0.f,w,h);if(groupsOnly){
            studio_ui::label(g,L"自定义官能团",RectF(24,18,w-48,42),22,studio_ui::ink(),true);
            return;
        }
        SolidBrush nav(studio_ui::background());g.FillRectangle(&nav,0.f,0.f,178.f,h);
        SolidBrush header(studio_ui::skinColors().soft);g.FillRectangle(&header,178.f,0.f,w-178.f,83.f);
        Pen divider(studio_ui::skinColors().border,1.f);g.DrawLine(&divider,178.f,0.f,178.f,h);
        g.DrawLine(&divider,178.f,83.f,w,83.f);
        studio_ui::label(g,L"设置",RectF(26,20,146,36),18,studio_ui::ink(),true);studio_ui::label(g,L"MOLECULE STUDIO",RectF(26,55,145,20),9,studio_ui::muted());
        const wchar_t* titles[]={L"绘图样式",L"AI 与 API",L"页面与排版",L"快捷键",L"AI 预设提示词",L"基团补齐",L"自定义官能团",L"语言",L"更新与关于",L"皮肤",L"自动保存",L"右键菜单"};const wchar_t* subtitles[]={L"详细绘图参数与自定义模板",L"连接服务、选择模型，配置只需一次",L"调整当前文档的纸张尺寸和页面网格",L"熟悉的操作，让绘图保持流畅",L"编辑反应条件分行、上下标和紧凑排版偏好",L"搜索缩写，设置自动补齐与公式排版",L"从选中的完整结构保存可展开的官能团",L"界面语言",L"Microsoft Store · GitHub",L"选择预设，修改颜色后点击“保存设置”",L"为有未保存修改的文档保留恢复副本",L"选择画布右键菜单显示的命令"};
        studio_ui::label(g,titles[category],RectF(202,11,w-232,36),22,studio_ui::ink(),true);studio_ui::label(g,subtitles[category],RectF(202,48,w-232,24),12,studio_ui::muted());
        auto label=[&](const wchar_t* text,int x,int y,int width=300){studio_ui::label(g,text,RectF(float(x),float(y),float(width),24),12,studio_ui::ink());};
        if(category==0){label(L"预设模板 / 期刊样式",202,82,540);float half=(w-248)/2;label(L"原子标签字体 / 字号（pt）",202,168,int(half));label(L"普通文字字体 / 字号（pt）",int(202+half+16),168,int(half));float col=(w-264)/3;const wchar_t* labels[]={L"键长（pt）",L"线宽（pt）",L"粗键宽（pt）",L"链角（°）",L"键间距（键长 %）",L"标签留白（pt）",L"虚楔线间距（pt）"};for(int i=0;i<7;++i)label(labels[i],int(202+(i%3)*(col+16)),232+(i/3)*60,int(col));label(L"各项可独立修改；另存模板后可重复使用。已有结构坐标不缩放。",202,500,int(w-232));}
        if(category==1){label(L"API 基础地址 · 兼容 Chat Completions",202,104,540);label(L"API Key",202,172);label(L"模型",202,278);}
        if(category==kRecovery){label(L"保存间隔（分钟）",202,148);label(L"文件数量上限",202,210);label(L"空间上限（MB）",202,272);label(L"保留期限",202,338);label(L"自定义天数",402,338);}
        if(category==kSkin){label(L"预设皮肤",202,104);label(L"强调色（HEX）",202,162);}
        if(category==5){label(L"添加自定义缩写：输入 别名=标准写法，选中文字设置格式",202,h-264,620);}
        if(category==2){label(L"纸张尺寸",202,114);label(L"方向",422,114);label(L"宽度（mm）",202,191);label(L"高度（mm）",406,191);label(L"横向张数",202,274);label(L"纵向张数",406,274);label(L"页面设置应用到当前文档，可按 Ctrl+Z 撤销。",202,390,540);studio_ui::label(g,L"勾选后，新建文档沿用这套纸张与张数；取消勾选则新建文档回到 A4。",RectF(202,414,620,24),12,studio_ui::muted());}
    }
    void paint(){
        PAINTSTRUCT ps;HDC dc=BeginPaint(hwnd,&ps);RECT r;GetClientRect(hwnd,&r);
        if(category<0||category>=kCategories||r.right<=0||r.bottom<=0){EndPaint(hwnd,&ps);return;}
        UINT dpi=GetDpiForWindow(hwnd);
        if(paintWidth!=r.right||paintHeight!=r.bottom||paintLanguage!=studio_i18n::current()||paintDpi!=dpi||paintSkin!=studio_ui::skinRevision()){clearPaintCache();paintWidth=r.right;paintHeight=r.bottom;paintLanguage=studio_i18n::current();paintDpi=dpi;paintSkin=studio_ui::skinRevision();}
        if(paintCacheDisabled){drawPage(dc,r);drawGroupPreview(dc);drawSkinPreview(dc);EndPaint(hwnd,&ps);return;}
        HDC memory=CreateCompatibleDC(dc);
        if(memory){bool fresh=!pagePaint[category];if(fresh)pagePaint[category]=CreateCompatibleBitmap(dc,r.right,r.bottom);
            if(pagePaint[category]){auto previous=SelectObject(memory,pagePaint[category]);if(fresh)drawPage(memory,r);BitBlt(dc,0,0,r.right,r.bottom,memory,0,0,SRCCOPY);SelectObject(memory,previous);}
            else drawPage(dc,r);DeleteDC(memory);
        }else drawPage(dc,r);
        drawGroupPreview(dc);drawSkinPreview(dc);EndPaint(hwnd,&ps);
    }
    static LRESULT CALLBACK proc(HWND h,UINT m,WPARAM w,LPARAM l){auto self=(StudioSettingsWindow*)GetWindowLongPtrW(h,GWLP_USERDATA);if(m==WM_NCCREATE){self=(StudioSettingsWindow*)((CREATESTRUCTW*)l)->lpCreateParams;self->hwnd=h;SetWindowLongPtrW(h,GWLP_USERDATA,(LONG_PTR)self);}if(!self)return DefWindowProcW(h,m,w,l);
        switch(m){case WM_SIZE:self->layout();RedrawWindow(h,0,0,RDW_INVALIDATE|RDW_ALLCHILDREN);return 0;case WM_GETMINMAXINFO:{auto p=(MINMAXINFO*)l;UINT dpi=GetDpiForWindow(h);p->ptMinTrackSize={MulDiv(740,dpi,96),MulDiv(660,dpi,96)};return 0;}
        case WM_DPICHANGED:{auto r=(RECT*)l;SetWindowPos(h,0,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOZORDER);self->updateFont();self->layout();return 0;}
        case WM_NOTIFY:{auto navInfo=reinterpret_cast<NMHDR*>(l);
            if(navInfo&&navInfo->idFrom==kMenuList&&navInfo->code==NM_CUSTOMDRAW)
                return self->drawMenuRow(reinterpret_cast<NMLVCUSTOMDRAW*>(l));
            if(navInfo&&navInfo->idFrom==kMenuList&&navInfo->code==LVN_KEYDOWN){
                auto key=reinterpret_cast<NMLVKEYDOWN*>(l)->wVKey;
                int i=ListView_GetNextItem(navInfo->hwndFrom,-1,LVNI_FOCUSED);auto header=self->menuHeaders.find(i);
                if(header!=self->menuHeaders.end()&&key==VK_F2){self->togglePopupMode(navInfo->hwndFrom,i);return 0;}
                if(header!=self->menuHeaders.end()&&(key==VK_LEFT||key==VK_RIGHT||key==VK_RETURN)){
                    self->foldMenuCategory(i,key==VK_RIGHT||(key==VK_RETURN&&!self->expandedCategories.count(header->second)));return 0;
                }
            }
            if(navInfo&&navInfo->idFrom==kMenuList&&navInfo->code==LVN_ITEMCHANGED){self->changeMenuChoice(reinterpret_cast<NMLISTVIEW*>(l));return 0;}
            if(navInfo&&navInfo->hwndFrom==self->navTips&&navInfo->code==TTN_GETDISPINFOW){
                auto tip=reinterpret_cast<NMTTDISPINFOW*>(l);
                self->navTipText=self->text(GetDlgCtrlID(reinterpret_cast<HWND>(tip->hdr.idFrom)));
                tip->lpszText=const_cast<wchar_t*>(self->navTipText.c_str());return 0;
            }
            auto header=(NMHDR*)l;
            if(header&&header->idFrom==961&&header->code==NM_CUSTOMDRAW){auto d=(NMLVCUSTOMDRAW*)l;
                if(d->nmcd.dwDrawStage==CDDS_PREPAINT)return CDRF_NOTIFYITEMDRAW;
                if(d->nmcd.dwDrawStage==CDDS_ITEMPREPAINT)return CDRF_NOTIFYSUBITEMDRAW;
                if(d->nmcd.dwDrawStage==(CDDS_ITEMPREPAINT|CDDS_SUBITEM)&&d->iSubItem==1&&d->nmcd.dwItemSpec<self->completionNames.size()){
                    auto name=self->completionNames[d->nmcd.dwItemSpec];auto pieces=chemcompletion::segments(name,true);if(pieces.empty())pieces.push_back({name,0});
                    RECT r={};ListView_GetSubItemRect(header->hwndFrom,int(d->nmcd.dwItemSpec),1,LVIR_BOUNDS,&r);
                    bool selected=ListView_GetItemState(header->hwndFrom,int(d->nmcd.dwItemSpec),LVIS_SELECTED)!=0;FillRect(d->nmcd.hdc,&r,GetSysColorBrush(selected?COLOR_HIGHLIGHT:COLOR_WINDOW));
                    int saved=SaveDC(d->nmcd.hdc);IntersectClipRect(d->nmcd.hdc,r.left,r.top,r.right,r.bottom);SetBkMode(d->nmcd.hdc,TRANSPARENT);SetTextColor(d->nmcd.hdc,GetSysColor(selected?COLOR_HIGHLIGHTTEXT:COLOR_WINDOWTEXT));
                    LOGFONTW base={};GetObjectW(self->font,sizeof(base),&base);auto italic=chemitalic::maskUtf8(name);auto custom=chemcompletion::savedFormat(name);int x=r.left+4;size_t at=0;
                    for(auto piece:pieces)for(size_t k=0;k<piece.text.size();){size_t bytes=(unsigned char)piece.text[k]<128?1:((unsigned char)piece.text[k]<224?2:3);auto ch=W(piece.text.substr(k,bytes));bool isItalic=custom.size()==name.size()&&at<custom.size()?((custom[at]-'0')&4)!=0:at<italic.size()&&italic[at];auto font=self->completionFont(base,isItalic,piece.script!=0);auto old=SelectObject(d->nmcd.hdc,font);SIZE size={};GetTextExtentPoint32W(d->nmcd.hdc,ch.c_str(),int(ch.size()),&size);int y=r.top+(r.bottom-r.top-abs(base.lfHeight))/2+(piece.script<0?abs(base.lfHeight)/3:piece.script>0?-abs(base.lfHeight)/5:0);TextOutW(d->nmcd.hdc,x,y,ch.c_str(),int(ch.size()));x+=size.cx;SelectObject(d->nmcd.hdc,old);at+=bytes;k+=bytes;}
                    RestoreDC(d->nmcd.hdc,saved);return CDRF_SKIPDEFAULT;
                }
            }
            if(header&&header->idFrom==961&&header->code==LVN_GETDISPINFOW){
                auto& item=reinterpret_cast<NMLVDISPINFOW*>(l)->item;
                if(item.iItem<0||size_t(item.iItem)>=self->completionRows.size())return 0;
                const auto& hit=self->completionRows[item.iItem];
                if(item.mask&LVIF_STATE){item.stateMask=LVIS_STATEIMAGEMASK;item.state=hit.formula||hit.reference?0:INDEXTOSTATEIMAGEMASK(hit.entry.enabled?2:1);}
                if((item.mask&LVIF_TEXT)&&item.pszText&&item.cchTextMax>0){
                    std::wstring value;
                    if(item.iSubItem==1)value=W(hit.entry.name+(hit.formula?" → "+completionsearch::preview(hit.entry.name):""));
                    if(item.iSubItem==2)value=studio_i18n::tr(hit.reference?L"待定结构":hit.formula?L"公式排版":hit.entry.custom?L"自定义":L"内置");
                    lstrcpynW(item.pszText,value.c_str(),item.cchTextMax);
                }
                return 0;
            }
            return DefWindowProcW(h,m,w,l);}
        case WM_COMMAND:{int id=LOWORD(w),event=HIWORD(w);if(id>=810&&id<810+kCategories){self->select(id-810);return 0;}if(id==kFolder){auto dir=recovery::folder();if(apppaths::createDirectoryTree(dir))ShellExecuteW(h,L"open",dir.c_str(),nullptr,nullptr,SW_SHOW);return 0;}if(id==kEnter)return 0;if(id==kAge&&event==CBN_SELCHANGE)EnableWindow(GetDlgItem(h,kDays),SendDlgItemMessageW(h,kAge,CB_GETCURSEL,0,0)==5);if(id==800){self->save();return 0;}if(id==801||id==IDCANCEL){ShowWindow(h,SW_HIDE);return 0;}
            if(id==kSkinPreset&&event==CBN_SELCHANGE&&!self->loading){
                int next=int(studio_i18n::sendDlgItemMessage(h,kSkinPreset,CB_GETCURSEL,0,0));
                auto& draft=self->skinDraft;
                if(next<0||size_t(next)>=draft.colors.size())return 0;
                if(!self->readSkinColor(draft.colors[draft.selected])){
                    studio_i18n::sendDlgItemMessage(h,kSkinPreset,CB_SETCURSEL,draft.selected,0);
                    self->set(802,L"请输入六位 HEX 颜色，例如 #4062BE。");
                    return 0;
                }
                draft.selected=size_t(next);
                self->showSkinColor();
                self->skinDirty=true;
                self->invalidateSkinPreview();
                return 0;
            }
            if(id==kSkinHex&&event==EN_CHANGE&&!self->loading){
                self->skinDirty=true;
                self->invalidateSkinPreview();
                return 0;
            }
            if(id==kSkinReset&&event==BN_CLICKED){
                self->set(kSkinHex,skinHex(studio_ui::skinPresets()[self->skinDraft.selected].color));
                self->skinDirty=true;
                self->invalidateSkinPreview();
                return 0;
            }
            if(id==kSkinChoose&&event==BN_CLICKED){
                static COLORREF custom[16]={};
                CHOOSECOLORW picker={};
                picker.lStructSize=sizeof(picker);
                picker.hwndOwner=h;
                picker.rgbResult=self->skinDraft.colors[self->skinDraft.selected];
                self->readSkinColor(picker.rgbResult);
                picker.lpCustColors=custom;
                picker.Flags=CC_FULLOPEN|CC_RGBINIT;
                if(studio_i18n::chooseColor(&picker)){
                    self->set(kSkinHex,skinHex(picker.rgbResult));
                    self->skinDirty=true;
                    self->invalidateSkinPreview();
                }
                return 0;
            }
            if(id>=kLang&&id<kLang+15&&event==BN_CLICKED){int language=id-kLang;if(studio_i18n::save(language)){self->translate();self->layout();studio_i18n::refreshAll();RedrawWindow(self->owner,0,0,RDW_INVALIDATE|RDW_ALLCHILDREN);}else{self->set(802,L"无法保存语言设置，请检查程序目录是否可写。");}return 0;}
            if(id==968&&event==EN_CHANGE){if(!self->loading){self->completionReady=false;KillTimer(h,2);if(self->category==5)SetTimer(h,2,120,nullptr);}return 0;}
            if(id==974&&HIWORD(w)==LBN_SELCHANGE){self->updateGroupPreview();return 0;}
            if(id==972){try{if(!self->saveGroup)throw std::runtime_error("画布未连接");self->saveGroup(U(self->text(971)));self->fillGroups();if(self->groupsChanged)self->groupsChanged();self->set(971,L"");self->set(802,L"已保存官能团，可输入缩写使用");}catch(const std::exception& e){self->set(802,W(e.what()));}return 0;}
            if(id==973){int i=int(studio_i18n::sendDlgItemMessage(h,974,LB_GETCURSEL,0,0));if(i>=0){wchar_t n[64]={};studio_i18n::sendDlgItemMessage(h,974,LB_GETTEXT,i,(LPARAM)n);try{customgroups::remove(U(n));++chemcompletion::state().revision;self->fillGroups();if(self->groupsChanged)self->groupsChanged();self->set(802,L"已移除库中定义，现有文档内的结构保留");}catch(const std::exception& e){self->set(802,W(e.what()));}}return 0;}
            if(id>=985&&id<=987){auto edit=GetDlgItem(h,962);CHARFORMAT2W f={};f.cbSize=sizeof(f);::SendMessageW(edit,EM_GETCHARFORMAT,SCF_SELECTION,(LPARAM)&f);DWORD effect=id==985?CFE_SUPERSCRIPT:id==986?CFE_SUBSCRIPT:CFE_ITALIC;bool on=(f.dwEffects&effect)!=0;f.dwMask=id==987?CFM_ITALIC:CFM_SUBSCRIPT|CFM_SUPERSCRIPT;f.dwEffects=on?0:effect;::SendMessageW(edit,EM_SETCHARFORMAT,SCF_SELECTION,(LPARAM)&f);SetFocus(edit);return 0;}
            if(id==963){auto value=U(self->text(962));size_t eq=value.find('=');if(eq==std::string::npos||eq==0||eq+1>=value.size()){self->set(802,L"请按“别名=标准写法”输入，例如 tb=t-Bu");return 0;}
                auto alias=value.substr(0,eq),canonical=value.substr(eq+1);
                std::string format;auto edit=GetDlgItem(h,962);for(size_t i=eq+1;i<value.size();++i){CHARRANGE r={LONG(i),LONG(i+1)};::SendMessageW(edit,EM_EXSETSEL,0,(LPARAM)&r);CHARFORMAT2W f={};f.cbSize=sizeof(f);::SendMessageW(edit,EM_GETCHARFORMAT,SCF_SELECTION,(LPARAM)&f);format+=char('0'+((f.dwEffects&CFE_SUPERSCRIPT)?2:(f.dwEffects&CFE_SUBSCRIPT)?1:0)+((f.dwEffects&CFE_ITALIC)?4:0));}
                if(chemcompletion::saveFormat(canonical,format)&&chemcompletion::addCustom(alias,canonical)){self->fillCompletion();self->set(962,L"");self->set(802,W("已添加 "+canonical+" · 立即生效"));}
                else self->set(802,L"无法添加：别名只能用字母数字，不能是元素符号，标准写法需为可见字符。");
                return 0;}
            if(id==964){int index=-1;for(int i=0;i<int(self->completionKeys.size());++i)if(ListView_GetItemState(GetDlgItem(h,961),i,LVIS_SELECTED))index=i;
                if(index<0){self->set(802,L"请先在清单里选中要删除的自定义缩写");return 0;}
                if(chemcompletion::removeCustom(self->completionKeys[size_t(index)])){self->fillCompletion();self->set(802,L"已删除该自定义缩写");}
                else self->set(802,L"内置缩写不能删除，可取消勾选停用");
                return 0;}
            if(id==988&&event==BN_CLICKED){groupchoice::choose(h,"mes",true);return 0;}
            if(id==965&&event==BN_CLICKED){chemcompletion::resetEntries();self->fillCompletion();self->set(802,L"已恢复补齐默认值；自定义官能团结构库保留");return 0;}
            if(id==969&&event==BN_CLICKED){bool on=IsDlgButtonChecked(h,969)==BST_CHECKED;CheckDlgButton(h,917,on?BST_CHECKED:BST_UNCHECKED);self->completionDirty=true;return 0;}
            if(id==966&&event==BN_CLICKED){self->formulaDirty=true;return 0;}
            if(id==951){self->set(950,W(AiWindow::defaultPreset()));self->dirty[4]=true;self->set(802,L"已恢复默认预设，点击保存设置后生效。");return 0;}
            if(id==913){DrawingSettings d=*self->drawing;d.acsDefaults();self->drawingFields(d);studio_i18n::sendDlgItemMessage(h,916,CB_SETCURSEL,0,0);self->set(1010,journalStyles().front().source);EnableWindow(GetDlgItem(h,1007),FALSE);self->dirty[0]=true;return 0;}
            if(id==930){if(self->editShortcuts)self->editShortcuts();self->filterShortcuts();return 0;}
            if(id==924||id==925){if(self->syncAPI()){self->ai->start(true,id==924);self->waiting=true;self->poll();}return 0;}
            if(id==1197&&event==BN_CLICKED){self->set(802,copyMcpInstructions(h)?L"已复制 MCP 接入提示词":L"剪贴板忙，请重试");return 0;}
            if(id==927&&event==BN_CLICKED){self->exportSkillNow();return 0;}
            if(id==kPresetButton){self->select(4);return 0;}if(id==kShortcutSearch&&event==EN_CHANGE){self->filterShortcuts();return 0;}
            if(id==kTutorialButton&&event==BN_CLICKED){if(self->openIllustratedTutorial)self->openIllustratedTutorial();return 0;}
            if((id==984||id==kStorePage)&&event==BN_CLICKED){
                const auto url=id==kStorePage?storeUrl():L"https://github.com/chaobada10086/MoleculeStudio";
                bool opened=self->openProjectLink?self->openProjectLink(url):INT_PTR(ShellExecuteW(h,L"open",url,nullptr,nullptr,SW_SHOWNORMAL))>32;
                if(!opened)self->set(802,url);
                return 0;
            }
            if(id==1006&&event==BN_CLICKED){try{auto d=self->drawingDraft();std::wstring name=L"我的绘图模板";if(!self->silent&&!DrawingStyleNameDialog::show(h,name))return 0;bool exists=false;for(const auto& row:self->drawing->templates())exists|=_wcsicmp(row.preset.c_str(),name.c_str())==0;if(exists&&!self->silent&&studio_i18n::messageBox(h,L"同名自定义模板已存在，替换它的参数？",L"保存模板",MB_YESNO|MB_ICONQUESTION)!=IDYES)return 0;if(!self->storeDrawingTemplate(name,d))throw std::runtime_error("无法保存模板，请检查名称或文件权限。");self->fillDrawingStyles();self->customStyles=self->drawing->templates();auto combo=GetDlgItem(h,916);::SendMessageW(combo,CB_RESETCONTENT,0,0);for(const auto& x:journalStyles())::SendMessageW(combo,CB_ADDSTRING,0,(LPARAM)x.name);for(const auto& x:self->customStyles)::SendMessageW(combo,CB_ADDSTRING,0,(LPARAM)x.preset.c_str());::SendMessageW(combo,CB_SETCURSEL,::SendMessageW(combo,CB_FINDSTRINGEXACT,WPARAM(-1),(LPARAM)name.c_str()),0);self->dirty[0]=true;self->set(1010,L"自定义模板 · 所有参数均可独立修改");self->set(802,L"模板已另存；点击“保存设置”应用当前参数。");EnableWindow(GetDlgItem(h,1007),TRUE);}catch(const std::exception& e){self->set(802,W(e.what()));}return 0;}
            if(id==1007&&event==BN_CLICKED){if(!self->silent&&studio_i18n::messageBox(h,L"删除选中的自定义模板？",L"删除模板",MB_YESNO|MB_ICONQUESTION)!=IDYES)return 0;if(self->eraseDrawingTemplate(self->text(916))){self->fillDrawingStyles();::SendDlgItemMessageW(h,916,CB_SETCURSEL,0,0);self->chooseDrawingStyle(0);self->set(802,L"自定义模板已删除，内置模板保留。");}return 0;}
            if(self->loading)return 0;
            if(id==917&&event==BN_CLICKED){self->completionDirty=true;if(GetDlgItem(h,969))CheckDlgButton(h,969,IsDlgButtonChecked(h,917));return 0;}
            int g=group(id);if(g>=0&&g<5&&(event==EN_CHANGE||event==CBN_EDITCHANGE||event==CBN_SELCHANGE||event==BN_CLICKED))self->dirty[g]=true;
            if(id==916&&event==CBN_SELCHANGE){self->chooseDrawingStyle(int(::SendDlgItemMessageW(h,916,CB_GETCURSEL,0,0)));return 0;}
            if(group(id)==0&&(event==EN_CHANGE||event==CBN_EDITCHANGE||((id==914||id==1008)&&event==CBN_SELCHANGE))&&id!=916){::SendDlgItemMessageW(h,916,CB_SETCURSEL,WPARAM(-1),0);self->set(1010,L"自定义参数 · 点击“另存为模板”保存为可复用模板");}

            if((id==940||id==941)&&event==CBN_SELCHANGE){int index=int(studio_i18n::sendDlgItemMessage(h,940,CB_GETCURSEL,0,0)),orientation=int(studio_i18n::sendDlgItemMessage(h,941,CB_GETCURSEL,0,0));double sizes[][2]={{210,297},{297,420},{148,210},{176,250},{215.9,279.4},{215.9,355.6}};
                if(index>=0&&index<6){self->set(942,number(sizes[index][orientation?1:0]));self->set(943,number(sizes[index][orientation?0:1]));}else{double width,height;if(DrawingSettings::parse(self->text(942).c_str(),25.4,5080,&width)&&DrawingSettings::parse(self->text(943).c_str(),25.4,5080,&height)&&(orientation==1)!=(width>height)){self->set(942,number(height));self->set(943,number(width));}}}
            return 0;}
        case WM_TIMER:if(w==2){KillTimer(h,2);self->fillCompletion();}else self->poll();return 0;case WM_CLOSE:KillTimer(h,2);ShowWindow(h,SW_HIDE);return 0;case WM_DESTROY:for(auto& page:self->pageControls)page.clear();KillTimer(h,1);KillTimer(h,2);self->hwnd=0;return 0;
        case WM_ERASEBKGND:return 1;case WM_PAINT:self->paint();return 0;
        case WM_DRAWITEM:{auto item=(DRAWITEMSTRUCT*)l;return self->paintButton(item);}
        case WM_CTLCOLORSTATIC:case WM_CTLCOLORBTN:SetBkColor((HDC)w,RGB(255,255,255));SetTextColor((HDC)w,RGB(105,121,133));return (LRESULT)GetStockObject(WHITE_BRUSH);
        }return DefWindowProcW(h,m,w,l);
    }
    void updateFont(){
        auto next=studio_ui::font(hwnd);
        if(!next)return;
        clearCompletionFonts();auto old=font;font=next;
        for(auto control=GetWindow(hwnd,GW_CHILD);control;control=GetWindow(control,GW_HWNDNEXT))
            studio_i18n::sendMessage(control,WM_SETFONT,(WPARAM)font,TRUE);
        if(auto list=GetDlgItem(hwnd,kMenuList)){
            // The list owns the current image list. Its height sets the report row pitch.
            auto spacer=ImageList_Create(1,MulDiv(29,GetDpiForWindow(list),96),ILC_COLOR32,0,1);
            if(spacer){auto previous=ListView_SetImageList(list,spacer,LVSIL_SMALL);if(previous)ImageList_Destroy(previous);}
        }
        if(old)DeleteObject(old);
    }
    void show(HWND parent,int initial=0,bool showGroups=false){owner=parent;groupsOnly=showGroups;if(!IsWindow(hwnd)){
        WNDCLASSW wc={};wc.lpfnWndProc=proc;wc.hInstance=GetModuleHandleW(0);wc.hCursor=LoadCursorW(0,MAKEINTRESOURCEW(32512));wc.hIcon=LoadIconW(wc.hInstance,MAKEINTRESOURCEW(1));wc.lpszClassName=L"MoleculeStudioSettings";RegisterClassW(&wc);RECT r;GetWindowRect(parent,&r);UINT dpi=GetDpiForWindow(parent);
        MONITORINFO mi={};mi.cbSize=sizeof(mi);GetMonitorInfoW(MonitorFromWindow(parent,MONITOR_DEFAULTTONEAREST),&mi);int width=std::min(MulDiv(820,dpi,96),int(mi.rcWork.right-mi.rcWork.left)-20),height=std::min(MulDiv(680,dpi,96),int(mi.rcWork.bottom-mi.rcWork.top)-20);
        studio_i18n::createWindowEx(WS_EX_CONTROLPARENT,L"MoleculeStudioSettings",groupsOnly?L"自定义官能团":L"Molecule Studio · 设置",WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,mi.rcWork.left+(mi.rcWork.right-mi.rcWork.left-width)/2,mi.rcWork.top+(mi.rcWork.bottom-mi.rcWork.top-height)/2,width,height,parent,nullptr,wc.hInstance,this);
        auto child=[&](const wchar_t* cls,const wchar_t* title,int id,DWORD style=0){auto control=studio_i18n::createWindowEx(0,cls,title,WS_CHILD|style,0,0,1,1,hwnd,(HMENU)(INT_PTR)id,wc.hInstance,nullptr);if(control&&_wcsicmp(cls,L"BUTTON")==0&&(style&BS_TYPEMASK)==BS_AUTOCHECKBOX)SetWindowSubclass(control,checkboxPaint,0x424,0);int page=group(id);if(control&&page>=0)pageControls[page].push_back(control);if(id==914||id==1008||id==916||id==923||id==961||id==974||id==980)studio_i18n::protect(control);if(title&&*title&&wcscmp(cls,L"EDIT")!=0&&wcscmp(cls,L"COMBOBOX")!=0)captions[id]=title;return control;};
        auto button=[&](const wchar_t* title,int id){auto c=child(L"BUTTON",title,id,WS_TABSTOP|BS_OWNERDRAW);SetWindowSubclass(c,buttonSurface,0x423,reinterpret_cast<DWORD_PTR>(this));return c;};auto edit=[&](const wchar_t* title,int id,DWORD style=0){return child(L"EDIT",title,id,WS_TABSTOP|WS_BORDER|((style&ES_MULTILINE)?0:ES_AUTOHSCROLL)|style);};
        if(groupsOnly){
            child(L"STATIC",L"1  画出完整官能团，用一根单键连接末端 R 原子。\n2  框选整组结构（包括 R），在此输入缩写并保存。\n示例：Ns = 邻硝基苯磺酰基，R 连接硫原子。\nR 是外部连接占位，保存后不会作为真实原子展开。",970);edit(L"",971);studio_i18n::sendDlgItemMessage(hwnd,971,EM_SETLIMITTEXT,24,0);studio_i18n::sendDlgItemMessage(hwnd,971,EM_SETCUEBANNER,TRUE,(LPARAM)L"缩写名称，例如 Ns");button(L"保存画布选区",972);button(L"删除所选定义",973);child(L"LISTBOX",L"",974,WS_TABSTOP|WS_BORDER|WS_VSCROLL|LBS_NOTIFY);
            button(L"关闭",801);
            child(L"STATIC",L"",802);
            for(int id:{801,802,970,971,972,973,974})ShowWindow(GetDlgItem(hwnd,id),SW_SHOWNA);
            SetWindowSubclass(GetDlgItem(hwnd,974),groupListKey,1,reinterpret_cast<DWORD_PTR>(this));
            updateFont();
        }else{
        navTips=CreateWindowExW(WS_EX_TOPMOST,TOOLTIPS_CLASSW,nullptr,WS_POPUP|TTS_ALWAYSTIP|TTS_NOPREFIX,0,0,0,0,hwnd,nullptr,wc.hInstance,nullptr);
        const wchar_t* categories[]={L"绘图样式",L"AI 与 API",L"页面与排版",L"快捷键",L"AI 预设",L"基团补齐",L"自定义官能团",L"语言",L"更新与关于",L"皮肤",L"自动保存",L"右键菜单"};for(int i=0;i<kCategories;i++){if(i==kGroups||i==4)continue;auto nav=button(categories[i],810+i);ShowWindow(nav,SW_SHOW);
            TOOLINFOW tip={sizeof(TOOLINFOW)};tip.hwnd=hwnd;tip.uId=UINT_PTR(nav);tip.uFlags=TTF_SUBCLASS|TTF_IDISHWND;tip.lpszText=LPSTR_TEXTCALLBACKW;
            SendMessageW(navTips,TTM_ADDTOOLW,0,reinterpret_cast<LPARAM>(&tip));}
        edit(L"",950,ES_MULTILINE|ES_AUTOVSCROLL|ES_WANTRETURN|WS_VSCROLL);studio_i18n::sendDlgItemMessage(hwnd,950,EM_SETLIMITTEXT,6000,0);button(L"恢复默认预设",951);child(L"STATIC",L"预设提示词",952);child(L"STATIC",L"试剂与当量在上，溶剂温度时间在下；保存后从下一次发送起生效。",953);
        child(L"COMBOBOX",L"",916,WS_TABSTOP|CBS_DROPDOWNLIST|WS_VSCROLL);for(auto& style:journalStyles())studio_i18n::sendDlgItemMessage(hwnd,916,CB_ADDSTRING,0,(LPARAM)style.name);child(L"COMBOBOX",L"",914,WS_TABSTOP|CBS_DROPDOWN|CBS_AUTOHSCROLL|WS_VSCROLL);studio_i18n::sendDlgItemMessage(hwnd,914,CB_LIMITTEXT,120,0);for(auto name:{L"Arial",L"Helvetica",L"Times New Roman",L"Calibri",L"Courier New",L"Microsoft YaHei",L"Symbol"})studio_i18n::sendDlgItemMessage(hwnd,914,CB_ADDSTRING,0,(LPARAM)name);edit(L"10",915);edit(L"14.40",910);edit(L"0.60",911);edit(L"120",1001);edit(L"18",1002);edit(L"2",1003);edit(L"1.6",1004);edit(L"2.5",1005);button(L"另存为模板…",1006);button(L"删除模板",1007);child(L"STATIC",L"",1010);child(L"COMBOBOX",L"",1008,WS_TABSTOP|CBS_DROPDOWN|CBS_AUTOHSCROLL|WS_VSCROLL);studio_i18n::sendDlgItemMessage(hwnd,1008,CB_LIMITTEXT,120,0);for(auto name:{L"Arial",L"Helvetica",L"Times New Roman",L"Calibri",L"Courier New"})::SendDlgItemMessageW(hwnd,1008,CB_ADDSTRING,0,(LPARAM)name);edit(L"10",1009);child(L"BUTTON",L"同时应用到当前文档的默认格式",912,WS_TABSTOP|BS_AUTOCHECKBOX);button(L"恢复默认值",913);
        child(L"BUTTON",L"自动补齐基团大小写和连字符（如 tbu → t-Bu）",917,WS_TABSTOP|BS_AUTOCHECKBOX);
        child(L"BUTTON",L"启用基团自动补齐（按下面的清单识别官能团缩写）",969,WS_TABSTOP|BS_AUTOCHECKBOX);
        child(L"BUTTON",L"公式排版：原子数下标、同位素与电荷上标，支持自由基（SO4 → SO₄²⁻）",966,WS_TABSTOP|BS_AUTOCHECKBOX);
        button(L"歧义官能团选择…",988);child(L"STATIC",L"缩写清单",960);
        {auto list=child(WC_LISTVIEWW,L"",961,WS_BORDER|LVS_REPORT|LVS_OWNERDATA|LVS_SINGLESEL|LVS_SHOWSELALWAYS|WS_TABSTOP);
         studio_i18n::sendMessage(list,LVM_SETEXTENDEDLISTVIEWSTYLE,0,LPARAM(LVS_EX_FULLROWSELECT|LVS_EX_CHECKBOXES|LVS_EX_DOUBLEBUFFER));
         ListView_SetCallbackMask(list,LVIS_STATEIMAGEMASK);SetWindowSubclass(list,completionInput,1,reinterpret_cast<DWORD_PTR>(this));
         const wchar_t* headers[]={L"",L"缩写",L"来源"};const int widths[]={28,300,60};
         for(int i=0;i<3;i++){LVCOLUMNW column={};column.mask=LVCF_TEXT|LVCF_WIDTH;column.cx=widths[i];column.pszText=const_cast<wchar_t*>(headers[i]);studio_i18n::sendMessage(list,LVM_INSERTCOLUMNW,UINT(i),(LPARAM)&column);}}
        edit(L"",968);studio_i18n::sendDlgItemMessage(hwnd,968,EM_SETCUEBANNER,TRUE,(LPARAM)L"搜索缩写、别名或公式（如 SO4）…");
        LoadLibraryW(L"Msftedit.dll");auto completionEdit=child(L"RICHEDIT50W",L"",962,WS_BORDER|WS_TABSTOP|ES_AUTOHSCROLL|ES_NOHIDESEL);
        ::SendMessageW(completionEdit,EM_SETBKGNDCOLOR,0,RGB(255,255,255));
        ::SendMessageW(completionEdit,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,MAKELPARAM(6,6));
        button(L"上标",985);button(L"下标",986);button(L"斜体",987);studio_i18n::sendDlgItemMessage(hwnd,962,EM_SETLIMITTEXT,120,0);
        button(L"添加",963);button(L"删除选中",964);button(L"恢复默认",965);child(L"STATIC",L"",967);
        edit(L"https://api.deepseek.com",920);edit(L"",921,ES_PASSWORD);studio_i18n::sendDlgItemMessage(hwnd,921,EM_SETLIMITTEXT,512,0);child(L"BUTTON",L"在这台电脑记住密钥（Windows 加密保存）",922,WS_TABSTOP|BS_AUTOCHECKBOX);
        child(L"COMBOBOX",L"",923,WS_TABSTOP|CBS_DROPDOWN|CBS_AUTOHSCROLL|WS_VSCROLL);studio_i18n::sendDlgItemMessage(hwnd,923,CB_LIMITTEXT,120,0);button(L"获取模型",924);button(L"测试连接",925);child(L"STATIC",L"尚未测试连接",926);
        button(L"预设提示词",kPresetButton);button(L"另存 AI 绘图 Skill…",927);button(L"复制 MCP 接入提示词，粘贴到自己的 AI",1197);
        {
            const auto version=executableVersion();
            const auto label=version.empty()?std::wstring(L"Molecule Studio"):L"Molecule Studio "+version;
            child(L"STATIC",label.c_str(),kCurrentVersion,SS_NOPREFIX);
        }
        child(L"STATIC",L"商店版本由 Microsoft Store 自动更新，无需手动下载安装包。",983);
        button(L"github.com/chaobada10086/MoleculeStudio",984);
        edit(L"",kShortcutSearch);
        {
            auto list=child(WC_LISTVIEWW,L"",kMenuList,WS_TABSTOP|LVS_REPORT|LVS_SINGLESEL|LVS_SHOWSELALWAYS|LVS_NOSORTHEADER);
            SetWindowSubclass(list,menuListProc,kMenuList,reinterpret_cast<DWORD_PTR>(this));
            ListView_SetExtendedListViewStyle(list,LVS_EX_CHECKBOXES|LVS_EX_FULLROWSELECT|LVS_EX_DOUBLEBUFFER);
            const wchar_t* columns[]={L"分类与命令",L"已启用",L"右键菜单样式"};
            for(int i=0;i<3;++i){
                LVCOLUMNW column={};column.mask=LVCF_TEXT|LVCF_WIDTH|LVCF_FMT;column.fmt=i?LVCFMT_CENTER:LVCFMT_LEFT;column.cx=i?140:320;column.pszText=const_cast<wchar_t*>(columns[i]);
                studio_i18n::sendMessage(list,LVM_INSERTCOLUMNW,i,(LPARAM)&column);
            }
        }
        button(L"Microsoft Store   ·   apps.microsoft.com/detail/9nc68npqh23x",kStorePage);
        button(L"打开简易图文教程",kTutorialButton);
        button(L"编辑快捷键…",930);edit(L"",931,ES_MULTILINE|ES_READONLY|WS_VSCROLL);child(L"STATIC",L"支持修改、清除与恢复 默认快捷键。",932);
        child(L"COMBOBOX",L"",940,WS_TABSTOP|CBS_DROPDOWNLIST|WS_VSCROLL);for(auto name:{L"A4",L"A3",L"A5",L"B5 (ISO)",L"US Letter",L"US Legal",L"自定义"})studio_i18n::sendDlgItemMessage(hwnd,940,CB_ADDSTRING,0,(LPARAM)name);
        child(L"COMBOBOX",L"",941,WS_TABSTOP|CBS_DROPDOWNLIST);for(auto name:{L"纵向",L"横向"})studio_i18n::sendDlgItemMessage(hwnd,941,CB_ADDSTRING,0,(LPARAM)name);
        edit(L"210",942);edit(L"297",943);edit(L"1",944);edit(L"1",945);
        child(L"BUTTON",L"同时设为新建文档的默认页面（宽高与张数）",946,WS_TABSTOP|BS_AUTOCHECKBOX);
        button(L"保存设置",800);button(L"关闭",801);child(L"STATIC",L"",802);for(int id:{800,801,802})ShowWindow(GetDlgItem(hwnd,id),SW_SHOW);
        for(int i=0;i<15;++i){auto lang=button(studio_i18n::name(i),kLang+i);studio_i18n::protect(lang);::SetWindowTextW(lang,studio_i18n::name(i));captions.erase(kLang+i);}child(L"STATIC",L"选择语言后立即生效并自动保存。",981);
        child(L"BUTTON",L"启用自动保存",kAuto,WS_TABSTOP|BS_AUTOCHECKBOX);
        child(L"BUTTON",L"Enter 发送，Ctrl+Enter 换行（取消勾选可对调）",kEnter,WS_TABSTOP|BS_AUTOCHECKBOX);
        for(int id:{kMinutes,kCount,kMb,kDays})edit(L"",id,ES_NUMBER);
        child(L"COMBOBOX",L"",kAge,WS_TABSTOP|CBS_DROPDOWNLIST);
        for(auto name:{L"无限制",L"一年",L"一个月（30天）",L"一星期",L"一天",L"自定义"})studio_i18n::sendDlgItemMessage(hwnd,kAge,CB_ADDSTRING,0,(LPARAM)name);
        button(L"打开自动保存文件夹",kFolder);
        child(L"COMBOBOX",L"",kSkinPreset,WS_TABSTOP|CBS_DROPDOWNLIST|WS_VSCROLL);
        studio_i18n::protect(GetDlgItem(hwnd,kSkinPreset));
        edit(L"",kSkinHex);
        studio_i18n::sendDlgItemMessage(hwnd,kSkinHex,EM_SETLIMITTEXT,7,0);
        button(L"选取颜色…",kSkinChoose);button(L"恢复此预设",kSkinReset);
        updateFont();translate();SetTimer(hwnd,1,350,nullptr);
        }
        layout();
        }
        if(groupsOnly){
            category=kGroups;
            if(!IsWindowVisible(hwnd)){
                fillGroups();
                set(802,customgroups::readError().empty()?L"":W(customgroups::readError()));
            }
        }else{
            if(!IsWindowVisible(hwnd)){populate();category=-1;}
            select(initial);
        }
        ShowWindow(hwnd,SW_SHOWNORMAL);RedrawWindow(hwnd,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN);SetForegroundWindow(hwnd);
    }
};

