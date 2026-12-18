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
#include "settings_visuals.hpp"
struct StudioSettingsWindow {
    static LRESULT CALLBACK groupListKey(HWND list,UINT message,WPARAM key,LPARAM data,UINT_PTR subclass,DWORD_PTR context){
        auto self=reinterpret_cast<StudioSettingsWindow*>(context);
        if(message==WM_KEYDOWN&&key==VK_DELETE){if(!(data&(1LL<<30)))::SendMessageW(self->hwnd,WM_COMMAND,MAKEWPARAM(973,BN_CLICKED),(LPARAM)GetDlgItem(self->hwnd,973));return 0;}
        if(message==WM_NCDESTROY)RemoveWindowSubclass(list,groupListKey,subclass);return DefSubclassProc(list,message,key,data);
    }
    static constexpr int kNavWidth=176,kFooterHeight=52,kContentInset=28;
    HWND hwnd=0,owner=0;HFONT font=0;HBRUSH readOnlyInputBrush=nullptr,shellBrush=nullptr;int category=0;bool loading=false,dirty[5]={false,false,false,false,false},waiting=false,completionDirty=false,formulaDirty=false,completionFilling=false;
    bool recoveryDirty=false,menuDirty=false;
    bool aiPopulated=false,menuChoicesReady=false,shortcutsReady=false,previewPending=false,constructing=false;
    HICON aboutIcon=nullptr;int aboutIconSize=0;
    HBITMAP viewportBuffer=nullptr;int viewportBufferW=0,viewportBufferH=0;
    static constexpr UINT_PTR kPreviewTimer=3;
    int scrollY=0,maxScrollY=0,wheelRemainder=0;
    settings_visuals::DrawingStylePreview drawingPreview;
    RECT drawingPreviewRect={},pagePreviewRect={},contextPreviewRect={},skinPreviewRect={};
    RECT pagePaperChipRect[4]={},pageOrientChipRect[2]={},autosaveMinChipRect[5]={};
    bool hasPendingChanges()const{
        return dirty[0]||dirty[1]||dirty[2]||dirty[3]||dirty[4]||completionDirty||formulaDirty||skinDirty||recoveryDirty||menuDirty;
    }
    static bool immediatePage(int page){return page==7||page==8;}
    bool aboutCloseOnly()const{return category==8&&!hasPendingChanges();}
    void updateFooterState(){
        if(!hwnd||groupsOnly)return;
        if(auto saveBtn=GetDlgItem(hwnd,800)){
            bool enable=!immediatePage(category)||hasPendingChanges();
            if(bool(IsWindowEnabled(saveBtn))!=enable)EnableWindow(saveBtn,enable);
            const bool show=!aboutCloseOnly();
            if(bool(GetWindowLongPtrW(saveBtn,GWL_STYLE)&WS_VISIBLE)!=show){
                ShowWindow(saveBtn,show?SW_SHOWNA:SW_HIDE);
                layout();
            }
        }
        RECT r;GetClientRect(hwnd,&r);UINT dpi=GetDpiForWindow(hwnd);
        RECT footer={MulDiv(kNavWidth,dpi,96),std::max(0L,r.bottom-MulDiv(kFooterHeight,dpi,96)),r.right,r.bottom};
        InvalidateRect(hwnd,&footer,FALSE);
    }
    void invalidateActivePreview(){
        if(!hwnd)return;
        if(category==0&&!IsRectEmpty(&drawingPreviewRect)){discardPage(0);InvalidateRect(hwnd,&drawingPreviewRect,FALSE);}
        else if(category==2){discardPage(2);InvalidateRect(hwnd,nullptr,FALSE);}
        else if(category==kContext&&!IsRectEmpty(&contextPreviewRect)){discardPage(kContext);InvalidateRect(hwnd,&contextPreviewRect,FALSE);}
        else if(category==kRecovery){discardPage(kRecovery);InvalidateRect(hwnd,nullptr,FALSE);}
        else if(category==kSkin)invalidateSkinPreview();
    }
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
        auto p=settings_visuals::currentPalette();
        {Graphics g(dc);g.SetSmoothingMode(SmoothingModeAntiAlias);g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
        RectF card(float(previewRect.left),float(previewRect.top),float(previewRect.right-previewRect.left),float(previewRect.bottom-previewRect.top));
        GraphicsPath path;studio_ui::roundPath(path,card,10.f*dpi);
        SolidBrush bg(p.cardBg);g.FillPath(&bg,&path);
        Pen border(p.cardBorder,1.f*dpi);g.DrawPath(&border,&path);
        studio_ui::label(g,previewName.empty()?L"结构式预览":W(previewName),RectF(float(previewRect.left+10*dpi),float(previewRect.top+2*dpi),float(previewRect.right-previewRect.left-20*dpi),20*dpi),11*dpi,p.muted);}
        int w=previewRect.right-previewRect.left-int(12*dpi),h=previewRect.bottom-previewRect.top-int(24*dpi);
        if(groupPreview&&groupRenderer&&w>0&&h>0){
            auto& session=*groupPreview;auto bounds=session.scene.bounds();if(bounds.empty())return;
            auto view=session.renderView;view.widthPx=w;view.heightPx=h;view.transform.dpiScale=1;view.transform.viewportCenter=Vec2(w*.5,h*.5);view.transform.center=(bounds.min+bounds.max)*.5;
            view.transform.scale=std::min(2.0*double(dpi),std::min((w-12*dpi)/std::max(1.,bounds.width()),(h-12*dpi)/std::max(1.,bounds.height())));
            if(groupRenderer->draw(session.scene,nullptr,view,nullptr).ok()){int saved=SaveDC(dc);SetViewportOrgEx(dc,previewRect.left+int(6*dpi),previewRect.top+int(22*dpi),nullptr);groupRenderer->present(dc);RestoreDC(dc,saved);}
        }else{Graphics g(dc);studio_ui::label(g,previewError.empty()?L"选择一行查看结构":W(previewError),RectF(float(previewRect.left+10*dpi),float(previewRect.top+34*dpi),float(previewRect.right-previewRect.left-20*dpi),60*dpi),11*dpi,p.muted);}
    }
    void fillGroups(){auto list=GetDlgItem(hwnd,974);studio_i18n::sendMessage(list,LB_RESETCONTENT,0,0);customgroups::load();for(auto& e:customgroups::entries())studio_i18n::sendMessage(list,LB_ADDSTRING,0,(LPARAM)W(e.name).c_str());if(!customgroups::entries().empty())::SendMessageW(list,LB_SETCURSEL,0,0);updateGroupPreview();}

    enum {kGroups=6,kSkin=9,kRecovery=10,kContext=11,kHabits=12,kCategories=13,kControlBase=1440,kPattern=1447,kPagePattern=1448,kCadMarquee=1449,kCursorStyle=1450,kNavSearch=805,kLang=1400,kPresetButton=1420,kShortcutSearch=1421,kMenuList=1422,kStorePage=1423,kTutorialButton=1424,kCheckUpdates=1425,kFeedback=1426,kReleaseNotes=1427,kCurrentVersion=989,kThemeChoose=1012,kSkinChoose,kSkinReset,kAuto,kMinutes,kCount,kMb,kAge,kDays,kFolder,kEnter,kSkinDefaults,kLastControl=kSkinDefaults};
    studio_ui::SkinSettings skinDraft;
    std::wstring skinPath;
    bool skinDirty=false;
    unsigned paintSkin=0;
    static std::wstring skinHex(COLORREF color){
        wchar_t value[8]={};
        swprintf(value,8,L"#%02X%02X%02X",unsigned(GetRValue(color)),unsigned(GetGValue(color)),unsigned(GetBValue(color)));
        return value;
    }
    COLORREF skinValue(bool theme)const{
        size_t i=skinDraft.selected;
        if(!theme)return skinDraft.colors[i];
        return skinDraft.themes[i]==CLR_INVALID?studio_ui::defaultTheme(i):skinDraft.themes[i];
    }
    void syncCanvasControls(){
        CheckDlgButton(hwnd,kCadMarquee,skinDraft.canvas.cadMarquee?BST_CHECKED:BST_UNCHECKED);
        for(int i=0;i<8;++i)SendDlgItemMessageW(hwnd,kControlBase+i,CB_SETCURSEL,skinDraft.canvas.values[i],0);
        SendDlgItemMessageW(hwnd,kPagePattern,CB_SETCURSEL,skinDraft.canvas.values[7],0);
        SendDlgItemMessageW(hwnd,kCursorStyle,CB_SETCURSEL,skinDraft.canvas.cursorStyle,0);
    }
    void syncSkin(){
        if(groupsOnly)return;
        if(skinDraft.selected<5)skinDraft.classic=skinDraft.selected;
        if(GetDlgItem(hwnd,kThemeChoose))set(kThemeChoose,L"主题色 "+skinHex(skinValue(true)));
        if(GetDlgItem(hwnd,kSkinChoose))set(kSkinChoose,L"强调色 "+skinHex(skinValue(false)));
    }
    void changedSkin(){
        syncSkin();skinDirty=true;updateFooterState();invalidateSkinPreview();
    }
    void invalidateSkinPreview(){
        discardPage(kSkin);
        if(!hwnd)return;
        if(!IsRectEmpty(&skinPreviewRect)){InvalidateRect(hwnd,&skinPreviewRect,FALSE);return;}
        UINT dpi=GetDpiForWindow(hwnd);
        RECT region={MulDiv(220,dpi,96),MulDiv(254,dpi,96),MulDiv(740,dpi,96),MulDiv(390,dpi,96)};
        InvalidateRect(hwnd,&region,FALSE);
    }
    static constexpr int styleCount=int(studio_ui::skinCount)-4;
    RECT styleChoices[styleCount]={};
    void drawSkinPreview(HDC dc){
        if(category!=kSkin||IsRectEmpty(&skinPreviewRect))return;
        auto palette=studio_ui::paletteFor(skinDraft,skinDraft.selected);
        auto p=settings_visuals::currentPalette();
        Graphics g(dc);
        float dpi=GetDpiForWindow(hwnd)/96.f;
        g.ScaleTransform(dpi,dpi);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
        RectF card(skinPreviewRect.left/dpi,skinPreviewRect.top/dpi,(skinPreviewRect.right-skinPreviewRect.left)/dpi,(skinPreviewRect.bottom-skinPreviewRect.top)/dpi);
        settings_visuals::drawCard(g,card,p,L"选择皮肤");
        float ix=card.X+16.f,iy=card.Y+42.f,iw=card.Width-32.f;
        if(iw<100)return;
        bool night=palette.style==studio_ui::SkinStyle::Night;
        studio_ui::round(g,RectF(ix,iy,iw,52),7,night?palette.rail:palette.frame);
        RectF tab(ix+8,iy+11,76,30);
        auto fg=studio_ui::selectedTab(g,tab,palette);
        studio_ui::label(g,L"开始",tab,13,fg,true,true);
        studio_ui::label(g,L"结构编辑",RectF(ix+88,iy+10,80,32),12,night?Color(235,248,255):Color(32,43,61),false,true);
        RectF tool(ix+178,iy+10,32,32);
        studio_ui::activeTool(g,tool,palette);
        Pen iconPen(palette.strong,2.f);
        g.DrawLine(&iconPen,tool.X+8,tool.Y+24,tool.X+24,tool.Y+8);
        if(iw>315){
            RectF button(ix+iw-92,iy+11,82,30);
            studio_ui::round(g,button,palette.radius(6,30),palette.accent);
            studio_ui::label(g,L"保存",button,12,Color::White,true,true);
        }
        float tw=(iw-20)/3;
        for(int i=0;i<styleCount;++i){
            const size_t index=i==0?skinDraft.classic:size_t(i+4);
            const auto& preset=studio_ui::skinPresets()[index];
            bool selected=skinDraft.selected==index;
            auto theme=studio_ui::paletteFor(skinDraft,index);
            bool cad=theme.style==studio_ui::SkinStyle::Night;
            float x=ix+(i%3)*(tw+10),y=iy+68+(i/3)*158;
            RectF tile(x,y,tw,147);
            // Keep hit rectangles local to the cached card as the viewport scrolls.
            styleChoices[i]={LONG((x-card.X)*dpi),LONG((y-card.Y)*dpi),LONG((x+tw-card.X)*dpi),LONG((y+147-card.Y)*dpi)};
            studio_ui::round(g,tile,9,cad?theme.rail:selected?theme.selected:theme.frame);
            RectF mini(x+6,y+6,tw-12,105);
            auto saved=g.Save();g.SetClip(mini,CombineModeIntersect);
            SolidBrush face(cad?theme.rail:theme.frame);g.FillRectangle(&face,mini);
            RectF page(x+8,y+9,std::min(tw*.41f,60.f),13);
            auto tabInk=studio_ui::selectedTab(g,page,theme);
            studio_ui::round(g,RectF(page.X+6,page.Y+4,page.Width-12,2),1,
                tabInk);
            float groupW=(tw-12)/2;
            for(int j=0;j<2;++j){
                float start=x+6+j*groupW;
                if(cad)studio_ui::round(g,RectF(start+1,y+25,groupW-2,28),1,Color(54,64,78));
                else studio_ui::ribbonPanel(g,RectF(start,y+25,groupW,28),theme);
                for(int k=0;k<3;++k){
                    float u=start+groupW*(k+1)/4;
                    Pen symbol(cad?(k?Color(222,228,234):Color(122,180,234)):k==0?theme.accent:Color(83,99,122),1.25f);
                    g.DrawLine(&symbol,u-3,y+39,u+3,y+33);
                }
                studio_ui::round(g,RectF(start+groupW*.28f,y+45,groupW*.44f,2),1,theme.border);
            }
            SolidBrush sheet(cad?Color(33,40,48):Color(Color::White));
            g.FillRectangle(&sheet,x+26,y+56,tw-32,51.f);
            if(i==2){
                for(int j=0;j<2;++j)studio_ui::round(g,RectF(x+8,y+57+j*25,15,22),6,theme.rail);
            }else studio_ui::round(g,RectF(x+6,y+55,18,52),1,theme.rail);
            for(int j=0;j<3;++j){
                float v=y+65+16*j;
                if(j==0)studio_ui::round(g,RectF(x+10,v-5,10,10),(i==2||i==5)?5.f:1.f,theme.accent);
                Pen pen(j==0||cad?Color(Color::White):Color(83,99,122),1.2f);
                g.DrawLine(&pen,x+13,v+2,x+17,v-2);
            }
            Pen bond(cad?Color(231,236,241):Color(32,43,61),1.4f);PointF ring[6];float cx=x+tw*.5f+7;
            for(int j=0;j<6;++j)ring[j]=PointF(cx+12*float(sin(j*1.047198)),y+82-12*float(cos(j*1.047198)));
            g.DrawPolygon(&bond,ring,6);if(cad)bond.SetColor(Color(105,170,234));g.DrawLine(&bond,ring[1],PointF(cx+21,y+70));
            studio_ui::round(g,RectF(x+6,y+107,tw-12,4),1,cad?theme.rail:theme.border);
            g.Restore(saved);
            studio_ui::label(g,i==0?L"经典":preset.name,RectF(x,y+111,tw,34),13,cad?Color(235,243,252):selected?theme.strong:Color(32,43,61),true,true);
            GraphicsPath outline;studio_ui::roundPath(outline,tile,9);
            Pen edge(selected?theme.accent:theme.border,selected?2.f:1.f);g.DrawPath(&edge,&outline);
        }
    }
    bool completionReady=false,groupsOnly=false;
    std::function<void()> groupsChanged;
    std::vector<HWND> pageControls[kCategories];
    bool pageNeedsRelayout[kCategories]={};
    bool pageCreated[kCategories]={};
    HFONT completionFonts[4]={};
    void clearCompletionFonts(){for(auto& f:completionFonts){if(f)DeleteObject(f);f=nullptr;}}
    HFONT completionFont(const LOGFONTW& base,bool italic,bool script){
        auto& cached=completionFonts[(italic?1:0)+(script?2:0)];
        if(!cached){auto spec=base;spec.lfItalic=italic;if(script)spec.lfHeight=LONG(base.lfHeight*.72);cached=CreateFontIndirectW(&spec);}
        return cached?cached:font;
    }
    void drawNavigation(HDC dc,int page,const std::wstring& caption,int width,int height,float scale,unsigned flags){
        const bool selected=flags&1,pressed=flags&2,disabled=flags&4,hot=flags&8,focus=flags&16;
        auto p=settings_visuals::currentPalette();
        Graphics g(dc);g.Clear(p.navBg);g.ScaleTransform(scale,scale);
        g.SetSmoothingMode(SmoothingModeAntiAlias);g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
        float w=width/scale,h=height/scale;
        if(!disabled&&(selected||pressed||hot)){
            Color fill=pressed?studio_ui::mix(p.selected,p.accent,.24):hot?studio_ui::mix(p.navBg,p.accent,selected?.23:.14):p.selected;
            studio_ui::round(g,RectF(1.f,1.f,w-2.f,h-2.f),7.f,fill);
        }
        if(focus&&!disabled){GraphicsPath path;studio_ui::roundPath(path,RectF(1.f,1.f,w-2.f,h-2.f),7.f);Pen ring(p.accent,1.2f);g.DrawPath(&ring,&path);}
        bool rtl=studio_i18n::rtl();
        if(selected&&!disabled)studio_ui::round(g,RectF(rtl?w-5.f:2.f,h*.5f-8.f,3.f,16.f),1.5f,p.accent);
        Color color=disabled?p.muted:(selected||hot)?p.strong:p.ink;
        auto state=g.Save();g.TranslateTransform(rtl?w-28.f:12.f,(h-18.f)*.5f);g.ScaleTransform(.9f,.9f);
        Pen pen(selected?p.accent:p.muted,1.5f);pen.SetLineJoin(LineJoinRound);pen.SetLineCap(LineCapRound,LineCapRound,DashCapRound);
        auto line=[&](int x,int y,int u,int v){g.DrawLine(&pen,x,y,u,v);};
        auto box=[&](float x,float y,float a,float b,float radius){GraphicsPath path;studio_ui::roundPath(path,RectF(x,y,a,b),radius);g.DrawPath(&pen,&path);};
        switch(page){
        case 0:
            line(2,14,2,3);line(2,3,13,3);
            box(5,6,13,12,1.5f);line(5,10,18,10);line(10,10,10,18);
            break;
        case 1:box(5,5,10,10,2);box(8,8,4,4,1);for(int k:{7,13}){line(k,2,k,5);line(k,15,k,18);line(2,k,5,k);line(15,k,18,k);}break;
        case kHabits:box(4,1,12,18,6);line(10,2,10,8);line(4,9,16,9);break;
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
        studio_ui::label(g,caption,RectF(rtl?8.f:37.f,0.f,w-45.f,h),12.5f,color,selected);
    }
    struct ButtonImage{HBITMAP bitmap=nullptr;int width=0,height=0;UINT dpi=0;unsigned skin=0;std::wstring caption;};
    std::map<std::pair<UINT,unsigned>,ButtonImage> buttonImages;
    static LRESULT CALLBACK checkboxPaint(HWND h,UINT m,WPARAM w,LPARAM l,UINT_PTR id,DWORD_PTR){
        if(m==WM_ERASEBKGND&&!settings_visuals::isHighContrast())return 1;
        if(m==WM_PAINT||m==WM_PRINTCLIENT){
            if(settings_visuals::isHighContrast())return DefSubclassProc(h,m,w,l);
            PAINTSTRUCT ps={};HDC dc=m==WM_PAINT?BeginPaint(h,&ps):reinterpret_cast<HDC>(w);
            if(dc){
                RECT r;GetClientRect(h,&r);
                int wPx=r.right-r.left,hPx=r.bottom-r.top;
                if(wPx>0&&hPx>0){
                    HDC mem=(m==WM_PAINT)?CreateCompatibleDC(dc):nullptr;
                    HBITMAP bmp=mem?CreateCompatibleBitmap(dc,wPx,hPx):nullptr;
                    HGDIOBJ oldBmp=(mem&&bmp)?SelectObject(mem,bmp):nullptr;
                    HDC target=(mem&&bmp)?mem:dc;
                    {
                        Graphics g(target);g.SetSmoothingMode(SmoothingModeAntiAlias);g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
                        float dpi=GetDpiForWindow(h)/96.f,width=wPx/dpi,height=hPx/dpi;
                        g.Clear(studio_ui::dialogPalette().panel);g.ScaleTransform(dpi,dpi);
                        const bool on=SendMessageW(h,BM_GETCHECK,0,0)==BST_CHECKED,rtl=studio_i18n::rtl(),enabled=IsWindowEnabled(h)!=FALSE;
                        auto p=settings_visuals::currentPalette();float x=rtl?width-36.f:2.f,y=(height-18.f)/2.f;
                        Color track=on?p.accent:Color(255,203,213,225);
                        bool pressed=(SendMessageW(h,BM_GETSTATE,0,0)&BST_PUSHED)!=0,hot=GetPropW(h,L"StudioSettingsHot")!=nullptr;
                        if(!enabled)track=p.inputBorderDisabled;
                        else if(pressed||hot)track=on?studio_ui::mix(track,p.strong,pressed?.55:.24):studio_ui::mix(track,p.muted,pressed?.35:.18);
                        if(enabled&&GetFocus()==h&&!(SendMessageW(h,WM_QUERYUISTATE,0,0)&UISF_HIDEFOCUS)){
                            GraphicsPath path;studio_ui::roundPath(path,RectF(x-1.5f,y-2.f,37.f,22.f),11.f);Pen ring(p.accent,1.1f);g.DrawPath(&ring,&path);
                        }
                        studio_ui::round(g,RectF(x,y,34.f,18.f),9.f,track);
                        float kx=x+((on!=rtl)?18.f:2.f);
                        SolidBrush shadow(Color(24,15,23,42));g.FillEllipse(&shadow,kx,y+2.6f,14.f,14.f);
                        SolidBrush knob(Color::White);g.FillEllipse(&knob,kx,y+2.f,14.f,14.f);
                        auto caption=AiWindow::controlText(h);studio_ui::label(g,caption,RectF(rtl?3.f:44.f,0.f,std::max(1.f,width-47.f),height),12.5f,enabled?p.ink:p.muted);
                    }
                    if(mem&&bmp){BitBlt(dc,0,0,wPx,hPx,mem,0,0,SRCCOPY);SelectObject(mem,oldBmp);}
                    if(bmp)DeleteObject(bmp);
                    if(mem)DeleteDC(mem);
                }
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
    enum class ActionIcon { None, Check, Close, Template, Delete, Reset, External, Book, Store, Code, Mail };
    static ActionIcon actionIcon(int id,bool selected){
        switch(id){
            case 800:return ActionIcon::Check;
            case 801:return ActionIcon::Close;
            case 1006:return ActionIcon::Template;
            case 1007:case 964:case 973:return ActionIcon::Delete;
            case 913:case 951:case 965:case kSkinDefaults:case kSkinReset:return ActionIcon::Reset;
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
            case ActionIcon::Store:
                g.DrawRectangle(&pen,2,5,10,8);g.DrawArc(&pen,5,1,4,7,180,180);
                line(5,8,9,8);line(5,10,9,10);line(7,8,7,10);break;
            case ActionIcon::Code:
                line(4,4,1,7);line(1,7,4,10);line(10,4,13,7);line(13,7,10,10);line(8,3,6,11);break;
            case ActionIcon::Mail:
                g.DrawRectangle(&pen,1,3,12,8);line(1,4,7,8);line(7,8,13,4);break;
            case ActionIcon::None:break;
        }
        g.Restore(state);
    }
    void drawAction(HDC dc,int id,const std::wstring& caption,int width,int height,float dpi,unsigned state){
        // Clear the full native rectangle, including the exterior of the rounded surface.
        Graphics g(dc);g.SetSmoothingMode(SmoothingModeAntiAlias);g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
        g.ScaleTransform(dpi,dpi);
        const auto p=settings_visuals::currentPalette();
        const float w=width/dpi,h=height/dpi;
        const bool selected=state&1,pressed=state&2,disabled=state&4,hot=state&8,focus=state&16;
        const bool primary=id==800,language=id>=kLang&&id<kLang+15,link=id==984||id==kStorePage;
        g.Clear(language?p.shellBg:(id==800||id==801)?p.footerBg:p.cardBg);
        if(id==kThemeChoose||id==kSkinChoose){
            bool theme=id==kThemeChoose;auto value=skinValue(theme);
            RectF field(1,1,w-2,h-2);
            studio_ui::round(g,field,7,pressed?p.selected:hot?p.hover:p.inputBg);
            GraphicsPath path;studio_ui::roundPath(path,field,7);
            Pen edge(hot||focus?p.accent:p.inputBorder,hot||focus?1.6f:1.f);
            g.DrawPath(&edge,&path);
            RectF swatch(11,(h-24)/2,24,24);
            studio_ui::round(g,swatch,5,studio_ui::fromColorRef(value));
            GraphicsPath rim;studio_ui::roundPath(rim,swatch,5);Pen stroke(p.cardBorder,1.f);g.DrawPath(&stroke,&rim);
            studio_ui::label(g,theme?L"主题色":L"强调色",RectF(45,0,w-136,h),13,p.ink,true);
            studio_ui::label(g,skinHex(value),RectF(w-92,0,68,h),12,p.muted,false,true);
            Pen arrow(p.muted,1.5f);
            g.DrawLine(&arrow,w-20,h/2-2,w-16,h/2+2);g.DrawLine(&arrow,w-16,h/2+2,w-12,h/2-2);
            return;
        }
        if(link||id==kTutorialButton||id==kFeedback){
            const bool rtl=studio_i18n::rtl();
            const auto& ink=disabled?p.muted:p.ink;
            if(hot||pressed||focus){
                studio_ui::round(g,RectF(0,1,w,std::max(1.f,h-2)),5.f,pressed?p.selected:p.hover);
                if(focus){Pen ring(p.accent,1.f);g.DrawRectangle(&ring,1.f,2.f,w-2.f,h-4.f);}
            }
            if(id!=kFeedback){Pen divider(p.divider,1.f);g.DrawLine(&divider,3.f,h-1.f,w-3.f,h-1.f);}
            const wchar_t* title=id==kStorePage?L"在 Microsoft Store 中查看":id==984?L"GitHub 源代码":
                                 id==kTutorialButton?L"打开简易图文教程":L"反馈问题";
            const wchar_t* detail=id==kStorePage?storeUrl()+8:id==984?githubUrl()+8:id==kFeedback?feedbackUrl()+7:L"";
            ActionIcon glyph=id==kStorePage?ActionIcon::Store:id==984?ActionIcon::Code:id==kTutorialButton?ActionIcon::Book:ActionIcon::Mail;
            actionGlyph(g,glyph,ink,rtl?w-18.f:2.f,(h-14.f)/2);
            actionGlyph(g,ActionIcon::External,p.muted,rtl?3.f:w-17.f,(h-14.f)/2);
            const RectF label(26.f,*detail?7.f:0.f,std::max(1.f,w-52.f),*detail?20.f:h);
            studio_ui::label(g,title,label,12.5f,ink);
            if(*detail)studio_ui::label(g,detail,RectF(26.f,27.f,label.Width,17.f),10.5f,p.muted,false,false,true);
            return;
        }
        if(language){
            static const wchar_t* secondaryNames[15]={
                L"Chinese (Simplified)",L"Chinese (Traditional)",L"English",L"Japanese",L"Korean",
                L"French",L"German",L"Spanish",L"Russian",L"Portuguese",
                L"Italian",L"Arabic",L"Hindi",L"Indonesian",L"Vietnamese"
            };
            int langIdx=id-kLang;
            Color fill=p.cardBg,edge=p.cardBorder,titleInk=p.ink,subInk=p.muted;
            if(selected){fill=p.selected;edge=p.accent;titleInk=p.strong;}
            if(!disabled&&(hot||pressed)){
                fill=pressed?p.selected:p.hover;
                edge=pressed?p.accent:p.inputBorderHover;
                if(pressed)titleInk=p.strong;
            }
            if(disabled){fill=p.inputReadOnlyBg;edge=p.inputBorderDisabled;titleInk=p.muted;subInk=titleInk;}
            RectF surface(1.5f,1.5f,std::max(1.f,w-3.f),std::max(1.f,h-3.f));
            GraphicsPath outline;studio_ui::roundPath(outline,surface,8.f);
            SolidBrush brush(fill);g.FillPath(&brush,&outline);
            Pen border(edge,selected?1.5f:1.f);g.DrawPath(&border,&outline);
            if(focus){GraphicsPath ring;studio_ui::roundPath(ring,RectF(.65f,.65f,std::max(1.f,w-1.3f),std::max(1.f,h-1.3f)),9.f);Pen acc(p.accent,1.15f);g.DrawPath(&acc,&ring);}
            const bool rtl=studio_i18n::rtl();
            float lift=pressed&&!disabled?0.5f:0.f;
            float textL=rtl?(selected?34.f:12.f):14.f;
            float textW=std::max(1.f,w-textL-(rtl?14.f:(selected?34.f:12.f)));
            studio_ui::label(g,caption,RectF(textL,8.f+lift,textW,20.f),13.f,titleInk,true,false,true);
            if(langIdx>=0&&langIdx<15){
                studio_ui::label(g,secondaryNames[langIdx],RectF(textL,28.f+lift,textW,16.f),10.5f,subInk,false,false,true);
            }
            if(selected&&!disabled){
                float cx=rtl?14.f:(w-28.f),cy=(h-16.f)*0.5f+lift;
                SolidBrush cb(p.accent);g.FillEllipse(&cb,cx,cy,16.f,16.f);
                Pen ck(Color::White,1.6f);ck.SetLineCap(LineCapRound,LineCapRound,DashCapRound);ck.SetLineJoin(LineJoinRound);
                PointF pts[]={{cx+4.2f,cy+8.2f},{cx+7.0f,cy+11.0f},{cx+11.8f,cy+5.4f}};
                g.DrawLines(&ck,pts,3);
            }
            return;
        }
        const auto icon=actionIcon(id,selected);
        bool quiet=id==801||icon==ActionIcon::Reset||icon==ActionIcon::Delete;
        Color fill=p.inputBg,ink=p.ink,edge=p.inputBorder;
        if(primary){
            fill=pressed?p.strong:hot?studio_ui::mix(p.accent,p.strong,.42):p.accent;
            ink=Color::White;edge=fill;
        }else if(selected){
            fill=p.selected;ink=p.strong;edge=p.accent;
        }else if(id==kReleaseNotes){
            ink=p.strong;edge=p.cardBorder;
        }else if(quiet){
            fill=p.soft;edge=p.cardBorder;ink=p.ink;
        }
        if(!primary&&!disabled&&(hot||pressed)){
            fill=pressed?p.selected:p.hover;
            edge=pressed?p.accent:p.inputBorderHover;
            ink=pressed?p.strong:p.ink;
        }
        if(disabled){fill=p.inputReadOnlyBg;edge=p.inputBorderDisabled;ink=p.muted;}
        RectF surface(1.5f,1.5f,std::max(1.f,w-3.f),std::max(1.f,h-3.f));GraphicsPath outline;studio_ui::roundPath(outline,surface,language?7.f:6.f);
        SolidBrush brush(fill);g.FillPath(&brush,&outline);Pen border(edge,selected&&language?1.4f:1.f);g.DrawPath(&border,&outline);
        if(focus){GraphicsPath ring;studio_ui::roundPath(ring,RectF(.65f,.65f,std::max(1.f,w-1.3f),std::max(1.f,h-1.3f)),language?8.f:7.f);Pen accent(p.accent,1.15f);g.DrawPath(&accent,&ring);}
        auto value=language?caption:studio_i18n::tr(caption);
        const bool withIcon=icon!=ActionIcon::None,rtl=studio_i18n::rtl();
        const float gap=withIcon?6.f:0.f,glyph=withIcon?14.f:0.f,inset=9.f;
        const float available=std::max(1.f,w-2*inset-glyph-gap);
        bool bold=primary||selected;float size=id==kReleaseNotes?11.5f:12.5f;
        StringFormat format;format.SetFormatFlags(StringFormatFlagsNoWrap);RectF measured;
        g.MeasureString(value.c_str(),int(value.size()),studio_ui::cachedFont(size,bold),PointF(),&format,&measured);
        if(measured.Width>available)size=std::max(9.f,size*available/measured.Width);
        g.MeasureString(value.c_str(),int(value.size()),studio_ui::cachedFont(size,bold),PointF(),&format,&measured);
        float textWidth=std::min(available,measured.Width+2),content=textWidth+glyph+gap;
        float x=(w-content)/2;
        float lift=pressed&&!disabled?0.5f:0.f;
        bool glyphRight=rtl;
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
    bool renderingFullPage=false;
    HBITMAP pagePaint[kCategories]={};int paintWidth=0,paintHeight=0,paintLanguage=-1;UINT paintDpi=0;bool paintCacheDisabled=false;
    void discardPage(int page){if(pagePaint[page])DeleteObject(pagePaint[page]);pagePaint[page]=nullptr;}
    void clearPaintCache(){for(auto& image:pagePaint){if(image)DeleteObject(image);image=nullptr;}if(viewportBuffer){DeleteObject(viewportBuffer);viewportBuffer=nullptr;viewportBufferW=viewportBufferH=0;}}

    HWND navTips=nullptr;
    std::wstring navTipText;
    std::map<int,std::wstring> captions;std::wstring statusSource;
    void translate(){bool previousLoading=loading;loading=true;for(auto& c:captions){studio_i18n::setDlgItemText(hwnd,c.first,studio_i18n::tr(c.second).c_str());auto control=GetDlgItem(hwnd,c.first);auto ex=GetWindowLongPtrW(control,GWL_EXSTYLE);SetWindowLongPtrW(control,GWL_EXSTYLE,studio_i18n::rtl()?ex|WS_EX_RTLREADING:ex&~WS_EX_RTLREADING);}studio_i18n::setWindowText(hwnd,(L"Molecule Studio · "+studio_i18n::tr(L"设置")).c_str());
        syncSkin();
        if(auto combo=GetDlgItem(hwnd,941)){int selected=int(studio_i18n::sendMessage(combo,CB_GETCURSEL,0,0));studio_i18n::sendMessage(combo,CB_RESETCONTENT,0,0);for(auto v:{L"纵向",L"横向"})studio_i18n::sendMessage(combo,CB_ADDSTRING,0,(LPARAM)studio_i18n::tr(v).c_str());studio_i18n::sendMessage(combo,CB_SETCURSEL,selected,0);}
        if(auto paper=GetDlgItem(hwnd,940)){int selected=int(studio_i18n::sendMessage(paper,CB_GETCURSEL,0,0));studio_i18n::sendMessage(paper,CB_DELETESTRING,6,0);studio_i18n::sendMessage(paper,CB_ADDSTRING,0,(LPARAM)studio_i18n::tr(L"自定义").c_str());studio_i18n::sendMessage(paper,CB_SETCURSEL,selected,0);}
        if(GetDlgItem(hwnd,961))for(int col=1;col<3;++col){auto name=studio_i18n::tr(col==1?L"缩写":L"来源");LVCOLUMNW c={};c.mask=LVCF_TEXT;c.pszText=&name[0];studio_i18n::sendDlgItemMessage(hwnd,961,LVM_SETCOLUMNW,col,(LPARAM)&c);}
        if(GetDlgItem(hwnd,968))studio_i18n::sendDlgItemMessage(hwnd,968,EM_SETCUEBANNER,TRUE,(LPARAM)studio_i18n::tr(L"搜索缩写、别名或公式（如 SO4）…").c_str());
        if(GetDlgItem(hwnd,971))studio_i18n::sendDlgItemMessage(hwnd,971,EM_SETCUEBANNER,TRUE,(LPARAM)studio_i18n::tr(L"缩写名称，例如 Ns").c_str());
        // The indented captions are composed after translation. Refresh the
        // labels in place so switching languages preserves unsaved checkboxes.
        auto menuList=GetDlgItem(hwnd,kMenuList);
        for(size_t i=0;menuList&&i<menuRows.size();++i){
            if(!menuRows[i])showPopupMode(menuList,int(i));
            auto caption=menuCaption(int(i));
            LVITEMW item={};item.pszText=const_cast<wchar_t*>(caption.c_str());
            ::SendMessageW(menuList,LVM_SETITEMTEXTW,i,(LPARAM)&item);
        }
        if(completionReady)fillCompletion();if(shortcutsReady)filterShortcuts();
        if(!statusSource.empty())studio_i18n::setDlgItemText(hwnd,802,studio_i18n::tr(statusSource).c_str());
        if(GetDlgItem(hwnd,kShortcutSearch))SendDlgItemMessageW(hwnd,kShortcutSearch,EM_SETCUEBANNER,TRUE,(LPARAM)studio_i18n::tr(L"搜索快捷键").c_str());
        SendDlgItemMessageW(hwnd,kNavSearch,EM_SETCUEBANNER,TRUE,(LPARAM)studio_i18n::tr(L"搜索设置…").c_str());
        RedrawWindow(hwnd,0,0,RDW_INVALIDATE|RDW_ALLCHILDREN);loading=previousLoading;
    }
    DrawingSettings* drawing=nullptr;AiWindow* ai=nullptr;studioio::Page page;DocumentId pageDocument=0;
    std::function<void()> ensureAi;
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
    ~StudioSettingsWindow(){for(auto& b:buttonImages)if(b.second.bitmap)DeleteObject(b.second.bitmap);clearCompletionFonts();clearPaintCache();if(aboutIcon)DestroyIcon(aboutIcon);if(readOnlyInputBrush)DeleteObject(readOnlyInputBrush);if(shellBrush)DeleteObject(shellBrush);if(IsWindow(hwnd))DestroyWindow(hwnd);if(font)DeleteObject(font);}
    std::wstring text(int id)const{return AiWindow::controlText(GetDlgItem(hwnd,id));}
    void set(int id,const std::wstring& value){
        if(!groupsOnly&&hwnd){int p=group(id);if(p>=0&&p!=kGroups&&!pageCreated[p])ensurePageCreated(p);}
        if(id==802)statusSource=value;auto translated=(id==802?studio_i18n::tr(value):value);if(id==926)translated=studio_i18n::tr(translated);if(text(id)!=translated)studio_i18n::setDlgItemText(hwnd,id,translated.c_str());
    }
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
    static int group(int id){if(id==kCadMarquee||id==kCursorStyle)return kHabits;if(id==kPagePattern)return 2;if(id==kPattern)return kSkin;if(id>=kControlBase&&id<kPattern)return kHabits;if(id==kMenuList)return kContext;if(id>=kStorePage&&id<=kReleaseNotes)return 8;if(id>=kLang&&id<kLang+15)return 7;if(id==kPresetButton||id==kEnter)return 1;if(id==kShortcutSearch)return 3;if(id>=kAuto&&id<=kFolder)return kRecovery;if((id>=kThemeChoose&&id<=kSkinReset)||id==kSkinDefaults)return kSkin;if(id>=1001&&id<=1010)return 0;if(id>=985&&id<=987)return 5;if(id==kCurrentVersion||(id>=983&&id<=984))return 8;if(id==980||id==981)return 7;if(id>=970&&id<=974)return 6;if(id==988||id==968)return 5;if(id>=960&&id<=974)return 5;if(id>=950&&id<=953)return 4;if(id>=910&&id<=917)return 0;if(id==927||id==1197)return 1;if(id>=920&&id<=926)return 1;if(id>=940&&id<=946)return 2;if(id>=930&&id<=932)return 3;return -1;}
    std::vector<DrawingSettings> customStyles;
    DrawingSettings drawingDraft()const{
        DrawingSettings d=*drawing;struct Field{int id;double low,high;double* value;const char* title;};
        for(auto f:std::vector<Field>{{910,2,200,&d.bondLength,"键长 2–200 pt"},{911,.1,12,&d.lineWidth,"线宽 0.1–12 pt"},{915,4,96,&d.fontSize,"原子字号 4–96 pt"},{1001,30,180,&d.chainAngle,"链角 30–180°"},{1002,1,100,&d.bondSpacing,"键间距 1–100%"},{1003,.1,24,&d.boldWidth,"粗键宽 0.1–24 pt"},{1004,0,20,&d.marginWidth,"留白 0–20 pt"},{1005,.1,20,&d.hashSpacing,"虚楔线间距 0.1–20 pt"},{1009,4,96,&d.captionFontSize,"文字字号 4–96 pt"}})if(!DrawingSettings::parse(text(f.id).c_str(),f.low,f.high,f.value))throw std::runtime_error(std::string("请输入有效数值：")+f.title);
        d.fontName=text(914);d.captionFontName=text(1008);d.preset=text(916);if(d.preset.empty())d.preset=L"自定义参数";if(!d.valid())throw std::runtime_error("请检查字体名称及详细绘图参数。");return d;
    }
    void drawingFields(const DrawingSettings& d){bool was=loading;loading=true;set(910,number(d.bondLength));set(911,number(d.lineWidth));set(914,d.fontName);set(915,number(d.fontSize));set(1001,number(d.chainAngle));set(1002,number(d.bondSpacing));set(1003,number(d.boldWidth));set(1004,number(d.marginWidth));set(1005,number(d.hashSpacing));set(1008,d.captionFontName);set(1009,number(d.captionFontSize));loading=was;}
    void fillDrawingStyles(){bool was=loading;loading=true;customStyles=drawing->templates();bool found=journalStyle(drawing->preset)!=nullptr;for(const auto& x:customStyles)found|=x.preset==drawing->preset;if(!found)customStyles.push_back(*drawing);auto combo=GetDlgItem(hwnd,916);::SendMessageW(combo,CB_RESETCONTENT,0,0);for(const auto& x:journalStyles())::SendMessageW(combo,CB_ADDSTRING,0,(LPARAM)x.name);for(const auto& x:customStyles)::SendMessageW(combo,CB_ADDSTRING,0,(LPARAM)x.preset.c_str());::SendMessageW(combo,CB_SETCURSEL,::SendMessageW(combo,CB_FINDSTRINGEXACT,WPARAM(-1),(LPARAM)drawing->preset.c_str()),0);loading=was;}
    void chooseDrawingStyle(int i){if(i<0)return;DrawingSettings d=*drawing;if(size_t(i)<journalStyles().size()){d.use(journalStyles()[size_t(i)]);set(1010,journalStyles()[size_t(i)].source);EnableWindow(GetDlgItem(hwnd,1007),FALSE);}else{size_t k=size_t(i)-journalStyles().size();if(k>=customStyles.size())return;d=customStyles[k];set(1010,L"自定义模板 · 所有参数均可独立修改");EnableWindow(GetDlgItem(hwnd,1007),TRUE);}::SendDlgItemMessageW(hwnd,916,CB_SETCURSEL,i,0);drawingFields(d);dirty[0]=true;updateFooterState();invalidateActivePreview();}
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
        set(967,std::to_wstring(completionRows.size())+(studio_i18n::current()==0?L" 项":studio_i18n::current()==1?L" 項":L""));
        if(category==5&&!text(968).empty())set(802,completionRows.empty()?L"没有匹配结果；支持缩写、别名与常用公式，清空可查看全部缩写。":formulas?L"公式行展示排版预览，由上方公式排版开关控制；不代表可展开官能团。":L"按精确、包含、近似排序；搜索不会修改实际化学标签。");
    }
    void ensureAiPopulated(){
        if(aiPopulated||!ai)return;
        if(!IsWindow(ai->hwnd)&&ensureAi)ensureAi();
        bool was=loading;loading=true;
        if(text(950).empty())set(950,W(ai->preset));
        if(IsWindow(ai->hwnd)){
            set(920,W(ai->get(702)));set(921,W(ai->get(706)));
            CheckDlgButton(hwnd,922,IsDlgButtonChecked(ai->hwnd,707));
            set(923,W(ai->get(704)));refreshModels();
        }
        set(926,W(ai->apiStatus));
        loading=was;
        aiPopulated=true;
    }
    bool ensureCompletionRichEdit(){
        if(!hwnd||groupsOnly||GetDlgItem(hwnd,962))return false;
        LoadLibraryW(L"Msftedit.dll");
        auto control=studio_i18n::createWindowEx(0,L"RICHEDIT50W",L"",WS_CHILD|WS_CLIPSIBLINGS|WS_TABSTOP|ES_AUTOHSCROLL|ES_NOHIDESEL,0,0,1,1,hwnd,(HMENU)(INT_PTR)962,GetModuleHandleW(nullptr),nullptr);
        if(!control)return false;
        pageControls[5].push_back(control);
        settings_visuals::styleRoundedFrame(control,false);
        ::SendMessageW(control,EM_SETBKGNDCOLOR,0,studio_ui::nativeColor(settings_visuals::currentPalette().inputBg));
        ::SendMessageW(control,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,MAKELPARAM(8,8));
        studio_i18n::sendMessage(control,EM_SETLIMITTEXT,120,0);
        if(font)studio_i18n::sendMessage(control,WM_SETFONT,(WPARAM)font,FALSE);
        if(studio_i18n::rtl()){
            auto ex=GetWindowLongPtrW(control,GWL_EXSTYLE);
            SetWindowLongPtrW(control,GWL_EXSTYLE,ex|WS_EX_RTLREADING);
        }
        return true;
    }
    void populatePage(int p){
        if(groupsOnly||!hwnd||p<0||p>=kCategories||!pageCreated[p])return;
        bool was=loading;loading=true;
        if(p==0){
            CheckDlgButton(hwnd,917,chemcompletion::enabled()?BST_CHECKED:BST_UNCHECKED);
            fillDrawingStyles();drawingFields(*drawing);
            set(1010,journalStyle(drawing->preset)?journalStyle(drawing->preset)->source:L"自定义参数 · 所有参数均可独立修改");
            EnableWindow(GetDlgItem(hwnd,1007),journalStyle(drawing->preset)==nullptr);
            CheckDlgButton(hwnd,912,BST_CHECKED);
        }else if(p==1){
            auto opts=recovery::readOptions();
            CheckDlgButton(hwnd,kEnter,recovery::getFrom(opts,L"enter",1));
            if(ai&&IsWindow(ai->hwnd))ensureAiPopulated();
        }else if(p==2){
            page=getPage();pageDocument=getDocument();
            set(942,number(page.width*25.4/72));set(943,number(page.height*25.4/72));
            set(944,std::to_wstring(page.across));set(945,std::to_wstring(page.down));
            studio_i18n::sendDlgItemMessage(hwnd,940,CB_SETCURSEL,6,0);
            studio_i18n::sendDlgItemMessage(hwnd,941,CB_SETCURSEL,page.width>page.height?1:0,0);
            CheckDlgButton(hwnd,946,pagedefaults::current().enabled?BST_CHECKED:BST_UNCHECKED);
            SendDlgItemMessageW(hwnd,kPagePattern,CB_SETCURSEL,skinDraft.canvas.values[7],0);
        }else if(p==4){
            if(ai&&IsWindow(ai->hwnd))ensureAiPopulated();
            else set(950,L"");
        }else if(p==5){
            bool compOn=GetDlgItem(hwnd,917)?(IsDlgButtonChecked(hwnd,917)==BST_CHECKED):chemcompletion::enabled();
            CheckDlgButton(hwnd,969,compOn?BST_CHECKED:BST_UNCHECKED);
            CheckDlgButton(hwnd,966,chemcompletion::formulaLayout()?BST_CHECKED:BST_UNCHECKED);
        }else if(p==kSkin){
            syncSkin();
            SendDlgItemMessageW(hwnd,kPattern,CB_SETCURSEL,skinDraft.canvas.values[7],0);
        }else if(p==kRecovery){
            auto opts=recovery::readOptions();
            CheckDlgButton(hwnd,kAuto,recovery::getFrom(opts,L"enabled",1));
            set(kMinutes,std::to_wstring(recovery::getFrom(opts,L"minutes",10)));
            set(kCount,std::to_wstring(recovery::getFrom(opts,L"count",1000)));
            set(kMb,std::to_wstring(recovery::getFrom(opts,L"mb",512)));
            int days=recovery::getFrom(opts,L"days",365),values[]={0,365,30,7,1},i=0;
            while(i<5&&values[i]!=days)++i;
            SendDlgItemMessageW(hwnd,kAge,CB_SETCURSEL,i,0);
            set(kDays,std::to_wstring(days?days:365));
            EnableWindow(GetDlgItem(hwnd,kDays),i==5);
        }else if(p==kHabits){
            syncCanvasControls();
        }
        loading=was;
    }
    void populate(){
        loading=true;for(auto& d:dirty)d=false;completionDirty=false;formulaDirty=false;recoveryDirty=false;menuDirty=false;
        aiPopulated=false;menuChoicesReady=false;shortcutsReady=false;completionReady=false;
        clearPaintCache();skinDraft=studio_ui::currentSkin();skinDirty=false;
        for(int p=0;p<kCategories;++p)if(pageCreated[p])populatePage(p);
        set(802,customgroups::readError().empty()?L"更改选项后点击“保存设置”":W(customgroups::readError()));
        loading=false;updateFooterState();invalidateActivePreview();
    }
    static const wchar_t* storeUrl(){return L"https://apps.microsoft.com/detail/9nc68npqh23x";}
    static const wchar_t* githubUrl(){return L"https://github.com/chaobada10086/MoleculeStudio";}
    static const wchar_t* storeUpdateUrl(){return L"ms-windows-store://pdp/?ProductId=9nc68npqh23x";}
    static const wchar_t* feedbackUrl(){return L"mailto:3240226726@qq.com";}
    static const wchar_t* releaseNotesUrl(){return L"https://github.com/chaobada10086/MoleculeStudio/releases";}
    static const wchar_t* aboutLink(int id){
        switch(id){
            case 984:return githubUrl();
            case kStorePage:return storeUrl();
            case kCheckUpdates:return storeUpdateUrl();
            case kFeedback:return feedbackUrl();
            case kReleaseNotes:return releaseNotesUrl();
            default:return nullptr;
        }
    }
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
        auto& folded=popupFoldDraft.at(menuHeaders.at(header));folded=!folded;showPopupMode(list,header);menuDirty=true;updateFooterState();invalidateActivePreview();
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
        auto opts=recovery::readOptions();
        for(auto& row:contextmenu::options())if(!(row.scope==contextmenu::Selection&&row.command==79)){
            menuDraft[&row]=contextmenu::visible(row,opts);
            if(!popupFoldDraft.count(row.category))popupFoldDraft[row.category]=contextmenu::folded(row.category,opts);
        }
        menuChoicesReady=true;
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
        auto p=settings_visuals::currentPalette();
        Graphics g(cd.hdc);g.SetSmoothingMode(SmoothingModeAntiAlias);g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
        float dpi=GetDpiForWindow(list)/96.f;
        g.ScaleTransform(dpi,dpi);
        float x=row.left/dpi,y=row.top/dpi,w=(row.right-row.left)/dpi,height=(row.bottom-row.top)/dpi,cy=y+height*.5f;
        SolidBrush bg(selected?p.hover:group?p.cardBg:p.soft);
        g.FillRectangle(&bg,x,y,w,height);
        if(group){Pen rule(p.hairline,1/dpi);g.DrawLine(&rule,x,y+height-1/dpi,x+w,y+height-1/dpi);}
        wchar_t count[40]={};
        LVITEMW summary={};summary.iSubItem=1;summary.pszText=count;summary.cchTextMax=40;
        SendMessageW(list,LVM_GETITEMTEXTW,i,(LPARAM)&summary);
        bool checked=ListView_GetCheckState(list,i)!=FALSE,partial=group&&!checked&&_wtoi(count)>0;
        float bx=x+(group?8:32);
        studio_ui::round(g,RectF(bx,cy-7,14,14),3.5f,checked||partial?p.accent:p.inputBorder);
        if(!checked&&!partial)studio_ui::round(g,RectF(bx+1.2f,cy-5.8f,11.6f,11.6f),2.5f,p.cardBg);
        else{
            Pen mark(Color::White,1.6f);mark.SetLineJoin(LineJoinRound);mark.SetLineCap(LineCapRound,LineCapRound,DashCapRound);
            if(partial)g.DrawLine(&mark,bx+3.5f,cy,bx+10.5f,cy);
            else{PointF tick[]={{bx+3.2f,cy},{bx+6,cy+2.6f},{bx+10.7f,cy-3}};g.DrawLines(&mark,tick,3);}
        }
        if(group){
            float cx=x+35;
            PointF collapsed[]={{cx-1.8f,cy-3.2f},{cx+1.6f,cy},{cx-1.8f,cy+3.2f}};
            PointF expanded[]={{cx-3.2f,cy-1.6f},{cx,cy+1.6f},{cx+3.2f,cy-1.6f}};
            Pen arrow(p.muted,1.4f);arrow.SetLineJoin(LineJoinRound);
            g.DrawLines(&arrow,expandedCategories.count(menuHeaders.at(i))?expanded:collapsed,3);
        }
        float labelX=x+(group?48:55);
        studio_ui::label(g,group?menuHeaders.at(i):menuRows[i]->caption,RectF(labelX,y,countCell.left/dpi-labelX-3,height),12.5f,p.ink,group);
        if(group){
            studio_ui::label(g,count,RectF(countCell.left/dpi,y,(countCell.right-countCell.left)/dpi,height),11.5f,p.muted,false,true,true);
            RectF track(mode.left/dpi,mode.top/dpi,(mode.right-mode.left)/dpi,(mode.bottom-mode.top)/dpi);
            studio_ui::round(g,track,6,p.soft);
            bool folded=popupFoldDraft.at(menuHeaders.at(i));
            for(int side=0;side<2;++side){
                bool active=bool(side)==folded;
                RectF segment(track.X+side*track.Width*.5f+2,track.Y+2,track.Width*.5f-4,track.Height-4);
                if(active){
                    studio_ui::round(g,segment,4,p.cardBg);
                    GraphicsPath sp;studio_ui::roundPath(sp,segment,4);Pen sborder(p.cardBorder,0.8f);g.DrawPath(&sborder,&sp);
                }
                studio_ui::label(g,side?L"子菜单":L"平铺",segment,11.f,active?p.strong:p.muted,active,true);
            }
        }
        if(selected&&GetFocus()==list){
            SolidBrush bar(p.accent);g.FillRectangle(&bar,x,y+5,2.5f,height-10);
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
                    self->menuDirty=true;self->updateFooterState();self->invalidateActivePreview();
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
        menuSummary(list,i);changingMenu=false;menuDirty=true;updateFooterState();invalidateActivePreview();
    }
    void saveMenuChoices(){
        if(!menuDirty||!menuChoicesReady)return;
        auto opts=recovery::readOptions();
        for(auto& entry:menuDraft)if(entry.second!=contextmenu::visible(*entry.first,opts))recovery::put(entry.first->key,entry.second);
        for(auto& entry:popupFoldDraft)if(entry.second!=contextmenu::folded(entry.first,opts))recovery::put(contextmenu::foldKey(entry.first),entry.second);
    }
    void filterShortcuts(){
        if(!shortcutSummary)return;
        shortcutsReady=true;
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
        if(category==7||aboutCloseOnly())set(802,L"");
        else if((previous==7||previous==8)&&statusSource.empty())set(802,L"更改选项后点击“保存设置”");
        HWND focus=GetFocus();if(focus&&IsChild(hwnd,focus)&&group(GetDlgCtrlID(focus))==previous)SetFocus(GetDlgItem(hwnd,810+(category==4?1:category)));
        const bool createdPage=ensurePageCreated(category);
        if(category==1||category==4)ensureAiPopulated();
        if(category==3&&!shortcutsReady)filterShortcuts();
        const bool createdRichEdit=(category==5)&&ensureCompletionRichEdit();
        if(category==kContext&&!menuChoicesReady)fillMenuChoices();
        if(category==5&&!completionReady)fillCompletion();

        wheelRemainder=0;
        const bool wasScrolled=scrollY!=0;
        scrollY=0;
        updateScrollBar();

        // Hide old controls (and clear any footer clip region) before positioning and showing new ones.
        std::vector<HWND> toHide,toShow;
        auto hidePage=[&](int page){
            for(auto c:pageControls[page]){
                if(RemovePropW(c,L"StudioFooterClip")){SetWindowRgn(c,nullptr,FALSE);pageNeedsRelayout[page]=true;}
                if(GetWindowLongPtrW(c,GWL_STYLE)&WS_VISIBLE)toHide.push_back(c);
            }
        };
        if(previous>=0){
            if(wasScrolled)pageNeedsRelayout[previous]=true;
            hidePage(previous);
        }else{
            for(int page=0;page<kCategories;++page)if(page!=category)hidePage(page);
        }
        const UINT hideShowFlags=SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE|SWP_NOREDRAW;
        if(!toHide.empty()){
            HDWP batch=BeginDeferWindowPos(int(toHide.size()));
            for(auto c:toHide)if(batch)batch=DeferWindowPos(batch,c,nullptr,0,0,0,0,hideShowFlags|SWP_HIDEWINDOW);
            if(!batch||!EndDeferWindowPos(batch))for(auto c:toHide)ShowWindow(c,SW_HIDE);
        }

        // Reposition active page controls if needed so nothing previously parked offscreen stays stranded.
        if(createdPage||createdRichEdit){layout(false);pageNeedsRelayout[category]=false;}
        else if(pageNeedsRelayout[category]||wasScrolled||maxScrollY>0){layout(true);pageNeedsRelayout[category]=false;}
        else clipPageToFooter();

        for(auto c:pageControls[category]){
            if(!(GetWindowLongPtrW(c,GWL_STYLE)&WS_VISIBLE))toShow.push_back(c);
        }
        if(!toShow.empty()){
            HDWP batch=BeginDeferWindowPos(int(toShow.size()));
            for(auto c:toShow)if(batch)batch=DeferWindowPos(batch,c,nullptr,0,0,0,0,hideShowFlags|SWP_SHOWWINDOW);
            if(!batch||!EndDeferWindowPos(batch))for(auto c:toShow)ShowWindow(c,SW_SHOWNA);
        }

        if(!groupsOnly)for(int id:{914,1008,923})if(group(id)==category){
            COMBOBOXINFO info={sizeof(info)};
            if(GetComboBoxInfo(GetDlgItem(hwnd,id),&info)&&info.hwndItem&&info.hwndItem!=GetFocus())
                SendMessageW(info.hwndItem,EM_SETSEL,-1,0);
        }
        updateFooterState();
        if(category==4)SetFocus(GetDlgItem(hwnd,950));
        if(previous>=0)InvalidateRect(GetDlgItem(hwnd,810+(previous==4?1:previous)),nullptr,FALSE);
        InvalidateRect(GetDlgItem(hwnd,810+(category==4?1:category)),nullptr,FALSE);
        if(IsWindowVisible(hwnd)){
            RECT content;GetClientRect(hwnd,&content);content.left=MulDiv(kNavWidth,GetDpiForWindow(hwnd),96);
            RedrawWindow(hwnd,&content,nullptr,RDW_INVALIDATE|RDW_NOCHILDREN);
            for(auto c:pageControls[category])RedrawWindow(c,nullptr,nullptr,RDW_INVALIDATE|RDW_FRAME|RDW_ALLCHILDREN);
        }
    }
    bool syncAPI(){
        ensureAiPopulated();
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
            if(dirty[0])draft=drawingDraft();
            if(dirty[2]){double width,height,across,down;if(!DrawingSettings::parse(text(942).c_str(),25.4,5080,&width)||!DrawingSettings::parse(text(943).c_str(),25.4,5080,&height)||!DrawingSettings::parse(text(944).c_str(),1,pagedefaults::maxSheetsPerAxis,&across)||!DrawingSettings::parse(text(945).c_str(),1,pagedefaults::maxSheetsPerAxis,&down)||across!=int(across)||down!=int(down))throw std::runtime_error("请检查纸张尺寸和张数：宽高 25.4–5080 mm；横向、纵向各 1–30 张。");draftPage.width=width*72/25.4;draftPage.height=height*72/25.4;draftPage.across=int(across);draftPage.down=int(down);if(getDocument()!=pageDocument)throw std::runtime_error("当前文档已切换，请重新打开设置后修改页面。");}
            if(!groupsOnly){
                if(menuDirty)saveMenuChoices();
                if(recoveryDirty){
                    if(GetDlgItem(hwnd,kMinutes)){
                        auto positive=[&](int id){auto str=text(id);double n;if(!DrawingSettings::parse(str.c_str(),1,1000000,&n)||n!=int(n)){select(kRecovery);throw std::runtime_error("请输入 1 至 1000000 之间的整数");}return int(n);};
                        int mins=positive(kMinutes),count=positive(kCount),mb=positive(kMb),index=SendDlgItemMessageW(hwnd,kAge,CB_GETCURSEL,0,0),values[]={0,365,30,7,1};
                        int days=index>=0&&index<5?values[index]:positive(kDays);
                        recovery::put(L"minutes",mins);recovery::put(L"count",count);recovery::put(L"mb",mb);recovery::put(L"days",days);recovery::put(L"enabled",IsDlgButtonChecked(hwnd,kAuto)==BST_CHECKED);
                    }
                    if(GetDlgItem(hwnd,kEnter))recovery::put(L"enter",IsDlgButtonChecked(hwnd,kEnter)==BST_CHECKED);
                    if(ai&&IsWindow(ai->hwnd))ai->syncImageStatus();
                }
            }
            if((dirty[1]||dirty[4])&&!aiPopulated)ensureAiPopulated();
            if(dirty[1]&&!syncAPI()){select(1);return false;}
            if(completionDirty){
                bool compOn=GetDlgItem(hwnd,917)?(IsDlgButtonChecked(hwnd,917)==BST_CHECKED):(IsDlgButtonChecked(hwnd,969)==BST_CHECKED);
                if(!chemcompletion::saveEnabled(compOn))throw std::runtime_error("无法保存基团补齐设置，请检查程序目录是否可写。");
            }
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
            for(auto& d:dirty)d=false;completionDirty=false;formulaDirty=false;recoveryDirty=false;menuDirty=false;set(802,savedDefault?L"已保存 · 当前文档已更新，并设为新建文档默认页面":L"已保存 · 设置已更新");updateFooterState();invalidateActivePreview();return true;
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
    int naturalContentHeight(int cat)const{
        switch(cat){
            case 0:return 692;
            case 1:return 552;
            case 2:return 554;
            case 3:return 470;
            case 4:return 460;
            case 5:return 564;
            case 7:return 438;
            case 8:return 559;
            case kSkin:return 704;
            case kHabits:return 610;
            case kRecovery:return 506;
            case kContext:return 470;
            default:return 470;
        }
    }
    void filterNavigation(bool selectFirst=false){
        if(!hwnd||groupsOnly)return;
        auto query=settings_visuals::trimWs(text(kNavSearch));
        int order[]={0,1,2,3,kHabits,kContext,5,kRecovery,kSkin,7,8};
        const wchar_t* titles[]={L"绘图样式",L"AI 与 API",L"页面与排版",L"快捷键",L"AI 预设提示词",L"基团补齐",L"自定义官能团",L"语言",L"更新与关于",L"皮肤",L"自动保存",L"右键菜单",L"操作习惯"};
        const wchar_t* subtitles[]={L"详细绘图参数与自定义模板",L"连接服务、选择模型，配置只需一次",L"纸张尺寸、排版与画布背景（纯色、网格、点阵）",L"熟悉的操作，让绘图保持流畅",L"编辑反应条件分行、上下标和紧凑排版偏好",L"搜索缩写，设置自动补齐与公式排版",L"从选中的完整结构保存可展开的官能团",L"界面语言",L"Microsoft Store · GitHub",L"点击下方卡片切换皮肤，配色按皮肤单独保存",L"为有未保存修改的文档保留恢复副本",L"选择画布右键菜单显示的命令",L"选择操作预设，再单独调整滚轮和拖动方式"};
        double dpi=GetDpiForWindow(hwnd)/96.;
        auto px=[&](int n){return int(std::lround(n*dpi));};
        int row=0,firstMatch=-1;
        for(int i:order){
            int cat=i;
            HWND btn=GetDlgItem(hwnd,810+cat);
            if(!btn)continue;
            bool match=query.empty();
            if(!match){
                auto t=studio_i18n::tr(titles[cat]);
                auto s=studio_i18n::tr(subtitles[cat]);
                if(cat==kHabits)s+=L" 框选 窗口 窗交 光标 十字 "+studio_i18n::tr(L"方向框选")+L" "+studio_i18n::tr(L"光标")+L" "+studio_i18n::tr(L"十字光标带方框")+L" "+studio_i18n::tr(L"十字光标");
                if(cat==2||cat==kSkin)s+=L" 页面背景 点背景 点状背景 网格 点阵 CAD grid dots background";
                match=FindStringOrdinal(FIND_FROMSTART,t.c_str(),-1,query.c_str(),-1,TRUE)>=0||
                      FindStringOrdinal(FIND_FROMSTART,s.c_str(),-1,query.c_str(),-1,TRUE)>=0;
            }
            if(match){
                if(firstMatch<0)firstMatch=cat;
                MoveWindow(btn,px(10),px(82+row*36),px(kNavWidth-20),px(33),FALSE);
                if(!IsWindowVisible(btn))ShowWindow(btn,SW_SHOWNA);
                ++row;
            }else{
                if(IsWindowVisible(btn))ShowWindow(btn,SW_HIDE);
            }
        }
        RECT navRect={0,px(78),px(kNavWidth),px(500)};
        InvalidateRect(hwnd,&navRect,FALSE);
        if(selectFirst&&firstMatch>=0&&firstMatch!=category)select(firstMatch);
    }
    void updateScrollBar(){
        if(!hwnd||groupsOnly)return;
        RECT r;GetClientRect(hwnd,&r);
        double dpi=GetDpiForWindow(hwnd)/96.;
        int viewH=std::max(1,int(r.bottom/dpi)-kFooterHeight);
        int natH=naturalContentHeight(category);
        maxScrollY=std::max(0,natH-viewH);
        scrollY=std::max(0,std::min(scrollY,maxScrollY));
        SCROLLINFO si={sizeof(si)};
        si.fMask=SIF_RANGE|SIF_PAGE|SIF_POS|SIF_DISABLENOSCROLL;
        si.nMin=0;
        si.nMax=maxScrollY>0?natH-1:0;
        si.nPage=maxScrollY>0?UINT(viewH):UINT(natH+1);
        si.nPos=scrollY;
        SetScrollInfo(hwnd,SB_VERT,&si,TRUE);
    }
    void clipPageToFooter(){
        if(groupsOnly||category<0||category>=kCategories)return;
        RECT client;GetClientRect(hwnd,&client);
        int bottom=client.bottom-MulDiv(kFooterHeight,GetDpiForWindow(hwnd),96);
        for(HWND child:pageControls[category]){
            RECT r;if(!GetWindowRect(child,&r))continue;
            MapWindowPoints(nullptr,hwnd,reinterpret_cast<POINT*>(&r),2);
            // Park the whole control outside the client area. Preserve the
            // page visibility state and its keyboard tab order.
            if(r.top>=bottom){
                pageNeedsRelayout[category]=true;
                if(RemovePropW(child,L"StudioFooterClip"))SetWindowRgn(child,nullptr,FALSE);
                if(r.top<client.bottom)SetWindowPos(child,nullptr,r.left,client.bottom,0,0,
                    SWP_NOZORDER|SWP_NOSIZE|SWP_NOACTIVATE|SWP_NOREDRAW|SWP_NOCOPYBITS);
                continue;
            }
            if(r.bottom>bottom){
                pageNeedsRelayout[category]=true;
                HRGN clip=CreateRectRgn(0,0,r.right-r.left,std::max(0L,bottom-r.top));
                if(clip&&!SetWindowRgn(child,clip,FALSE))DeleteObject(clip);
                else if(clip)SetPropW(child,L"StudioFooterClip",HANDLE(1));
            }else if(RemovePropW(child,L"StudioFooterClip"))SetWindowRgn(child,nullptr,FALSE);
        }
    }
    void scrollTo(int next){
        if(next==scrollY)return;
        scrollY=next;
        SetScrollPos(hwnd,SB_VERT,next,TRUE);
        layout(true);
        RECT content;GetClientRect(hwnd,&content);
        UINT dpi=GetDpiForWindow(hwnd);
        content.left=MulDiv(kNavWidth,dpi,96);
        content.bottom-=MulDiv(kFooterHeight,dpi,96);
        // Let queued wheel and thumb packets coalesce into a single composite.
        // A synchronous repaint here stalls every subsequent tracking packet.
        RedrawWindow(hwnd,&content,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN|RDW_NOERASE);
    }
    void layout(bool scrolling=false){
        if(!scrolling)updateScrollBar();
        RECT r;GetClientRect(hwnd,&r);double dpi=GetDpiForWindow(hwnd)/96.;auto px=[&](int n){return int(std::lround(n*dpi));};
        int w=r.right,h=r.bottom;
        int lw=int(std::lround(w/dpi)),lh=int(std::lround(h/dpi));
        struct MoveOp{HWND child;int x,y,w,h;};
        struct ComboSync{int id;int targetDip;};
        std::vector<MoveOp> fullMoves;
        std::vector<ComboSync> pendingCombos;
        std::vector<std::pair<HWND,POINT>> shifts;
        if(!scrolling){fullMoves.reserve(112);pendingCombos.reserve(16);}
        auto move=[&](int id,int a,int b,int c,int d){
            auto child=GetDlgItem(hwnd,id);if(!child)return;
            if(scrolling){
                if(group(id)==category){
                    if(b>=h-px(kFooterHeight))b=h;
                    RECT old;GetWindowRect(child,&old);MapWindowPoints(nullptr,hwnd,(POINT*)&old,2);
                    if(old.left!=a||old.top!=b)shifts.push_back({child,{a,b}});
                }
                return;
            }
            int nw=std::max(1,c),nh=std::max(1,d);
            RECT old;GetWindowRect(child,&old);MapWindowPoints(0,hwnd,(POINT*)&old,2);
            if(old.left!=a||old.top!=b||old.right-old.left!=nw||old.bottom-old.top!=nh)
                fullMoves.push_back({child,a,b,nw,nh});
        };
        auto flushFullMoves=[&](){
            if(!fullMoves.empty()){
                const UINT flags=SWP_NOZORDER|SWP_NOACTIVATE|SWP_NOREDRAW;
                HDWP batch=BeginDeferWindowPos(int(fullMoves.size()));
                for(const auto& m:fullMoves)if(batch)batch=DeferWindowPos(batch,m.child,nullptr,m.x,m.y,m.w,m.h,flags);
                if(!batch||!EndDeferWindowPos(batch))
                    for(const auto& m:fullMoves)MoveWindow(m.child,m.x,m.y,m.w,m.h,FALSE);
                fullMoves.clear();
            }
            for(const auto& cs:pendingCombos)settings_visuals::syncComboHeight(GetDlgItem(hwnd,cs.id),px(cs.targetDip));
            pendingCombos.clear();
        };
        auto syncCombo=[&](int id,int targetDip=32){if(!scrolling)pendingCombos.push_back({id,targetDip});};
        if(groupsOnly){
            int gx=28,gright=lw-28,gcontent=gright-gx;
            int previewW=std::min(280,gcontent/2);
            int listCardW=gcontent-previewW-14;
            int listTop=266,listH=std::max(96,lh-kFooterHeight-listTop-56);
            move(970,px(gx+18),px(108),px(gcontent-36),px(78));
            move(971,px(gx+18),px(192),px(gcontent-36-148),px(32));
            move(972,px(gright-18-138),px(192),px(138),px(32));
            move(974,px(gx+18),px(listTop),px(listCardW-36),px(listH));
            previewRect={px(gright-previewW),px(238),px(gright),px(listTop+listH+46)};
            move(973,px(gx+18),px(listTop+listH+8),px(138),px(32));
            move(802,px(gx),px(lh-36),px(gcontent-110),px(22));
            move(801,px(gright-88),px(lh-41),px(88),px(30));
            flushFullMoves();
            return;
        }
        int sy=scrollY;
        int x=kNavWidth+kContentInset,right=lw-kContentInset,content=std::max(320,right-x);
        int footerTop=lh-kFooterHeight;

        // Left navigation search + compact fixed rail
        if(!scrolling){move(kNavSearch,px(10),px(44),px(kNavWidth-20),px(30));filterNavigation(false);}

        // Category 0: Drawing style (two-row fonts, unit-aligned 3-col bonds, ~285-292 DIP live preview)
        if(pageCreated[0]){
            bool showPrev=content>=600;
            int prevW=showPrev?std::min(292,std::max(240,content*40/100)):0;
            int mainW=showPrev?(content-prevW-14):content;
            int mx=x+18,mw=mainW-36;
            if(showPrev)drawingPreviewRect={px(right-prevW),px(78-sy),px(right),px(468-sy)};
            else drawingPreviewRect={};
            bool compactTemplateNames=studio_i18n::current()<2;
            int saveW=compactTemplateNames?106:128,delW=compactTemplateNames?74:98;
            int delX=mx+mw-delW,saveX=delX-6-saveW;
            move(916,px(mx),px(114-sy),px(std::max(96,saveX-6-mx)),px(240));syncCombo(916);
            move(1006,px(saveX),px(114-sy),px(saveW),px(32));
            move(1007,px(delX),px(114-sy),px(delW),px(32));
            move(1010,px(mx),px(150-sy),px(mw),px(18));

            int sizeW=78;
            move(914,px(mx),px(231-sy),px(std::max(100,mw-sizeW-10)),px(220));syncCombo(914);
            move(915,px(mx+mw-sizeW),px(231-sy),px(sizeW),px(32));
            move(1008,px(mx),px(289-sy),px(std::max(100,mw-sizeW-10)),px(220));syncCombo(1008);
            move(1009,px(mx+mw-sizeW),px(289-sy),px(sizeW),px(32));

            int col=(mw-20)/3;
            int ids[]={910,911,1003,1001,1002,1004,1005};
            int rowY[]={387,442,497};
            for(int i=0;i<7;++i)move(ids[i],px(mx+(i%3)*(col+10)),px(rowY[i/3]-sy),px(col),px(32));

            move(912,px(mx),px(607-sy),px(mw-132),px(26));
            move(913,px(mx+mw-124),px(605-sy),px(124),px(30));
            move(917,px(mx),px(641-sy),px(mw),px(26));
        }

        // Category 1: AI & API
        if(pageCreated[1]){
            int mx=x+18,mw=content-36;
            move(920,px(mx),px(134-sy),px(mw),px(32));
            move(921,px(mx),px(192-sy),px(mw),px(32));
            move(922,px(mx),px(229-sy),px(mw),px(24));

            int btnW=106;
            move(923,px(mx),px(324-sy),px(std::max(140,mw-btnW*2-16)),px(220));syncCombo(923);
            move(924,px(mx+mw-btnW*2-8),px(324-sy),px(btnW),px(32));
            move(925,px(mx+mw-btnW),px(324-sy),px(btnW),px(32));
            move(926,px(mx+14),px(363-sy),px(std::max(80,mw-14)),px(22));

            move(kPresetButton,px(mx),px(448-sy),px(136),px(32));
            move(kEnter,px(mx+148),px(450-sy),px(std::max(120,mw-148)),px(28));
            int skillW=210;
            move(1197,px(mx),px(488-sy),px(std::max(160,mw-skillW-10)),px(32));
            move(927,px(mx+mw-skillW),px(488-sy),px(skillW),px(32));
        }

        // Category 2: Page & layout (real-backed paper & orientation segments + proportional dimension preview)
        if(pageCreated[2]){
            bool showPrev=content>=580;
            int prevW=showPrev?std::min(286,std::max(236,content*40/100)):0;
            int mainW=showPrev?(content-prevW-14):content;
            int mx=x+18,mw=mainW-36;
            if(showPrev)pagePreviewRect={px(right-prevW),px(78-sy),px(right),px(468-sy)};
            else pagePreviewRect={};
            int leftW=(mw-12)*62/100;
            int rightW=mw-12-leftW;
            int segW=leftW/4;
            for(int i=0;i<4;++i){
                int sx=mx+i*segW;
                int sw=(i==3)?(mx+leftW-sx):segW;
                pagePaperChipRect[i]={px(sx),px(116-sy),px(sx+sw),px(146-sy)};
            }
            int oSegW=rightW/2;
            for(int i=0;i<2;++i){
                int sx=mx+leftW+12+i*oSegW;
                int sw=(i==1)?(mx+mw-sx):oSegW;
                pageOrientChipRect[i]={px(sx),px(116-sy),px(sx+sw),px(146-sy)};
            }
            move(940,px(mx),px(154-sy),px(leftW),px(230));syncCombo(940);
            move(941,px(mx+leftW+12),px(154-sy),px(rightW),px(120));syncCombo(941);
            int half=(mw-12)/2;
            move(942,px(mx),px(213-sy),px(half),px(32));
            move(943,px(mx+half+12),px(213-sy),px(half),px(32));

            move(944,px(mx),px(329-sy),px(half),px(32));
            move(945,px(mx+half+12),px(329-sy),px(half),px(32));
            move(946,px(mx),px(371-sy),px(mw),px(28));
            move(kPagePattern,px(mx+half+12),px(493-sy),px(half),px(148));syncCombo(kPagePattern);
        }

        // Category 3: Keyboard shortcuts (table with keycaps)
        if(pageCreated[3]){
            int mx=x+18,mw=content-36;
            int card2H=std::max(240,footerTop-174-16);
            move(kShortcutSearch,px(mx),px(118-sy),px(std::max(140,mw-154)),px(32));
            move(930,px(mx+mw-144),px(118-sy),px(144),px(32));
            move(931,px(mx),px(214-sy),px(mw),px(std::max(120,card2H-78)));
            move(932,px(mx),px(174+card2H-30-sy),px(mw),px(20));
        }

        // Category 4: AI Preset subpage
        if(pageCreated[4]){
            int mx=x+18,mw=content-36;
            int cardH=std::max(280,footerTop-78-16);
            move(952,px(mx),px(116-sy),px(mw),px(20));
            move(950,px(mx),px(140-sy),px(mw),px(std::max(120,cardH-136)));
            move(951,px(mx),px(78+cardH-66-sy),px(154),px(32));
            move(953,px(mx),px(78+cardH-28-sy),px(mw),px(20));
        }

        // Category 5: Group completion
        if(pageCreated[5]){
            int mx=x+18,mw=content-36;
            move(969,px(mx),px(116-sy),px(std::max(160,mw-164)),px(26));
            move(988,px(mx+mw-154),px(114-sy),px(154),px(30));
            move(966,px(mx),px(148-sy),px(mw),px(26));

            int card3H=124;
            int card3Y=std::max(380,footerTop-16-card3H);
            int card2H=std::max(176,card3Y-12-190);
            move(960,0,0,0,0);
            move(968,px(mx),px(229-sy),px(std::max(120,mw-94)),px(32));
            move(967,px(mx+mw-80),px(234-sy),px(80),px(22));
            move(961,px(mx),px(269-sy),px(mw),px(std::max(84,card2H-92)));
            if(!scrolling)if(auto list=GetDlgItem(hwnd,961)){
                int check=px(26),origin=px(96),nameWidth=std::max(px(120),px(mw)-check-origin-px(30));
                int widths[]={check,nameWidth,origin};
                for(int i=0;i<3;++i)if(int(studio_i18n::sendMessage(list,LVM_GETCOLUMNWIDTH,i,0))!=widths[i])studio_i18n::sendMessage(list,LVM_SETCOLUMNWIDTH,i,widths[i]);
            }

            for(int i=0;i<3;++i)move(985+i,px(mx+i*74),px(card3Y+40-sy),px(68),px(28));
            move(965,px(mx+mw-136),px(card3Y+39-sy),px(136),px(30));
            move(962,px(mx),px(card3Y+76-sy),px(std::max(120,mw-222)),px(32));
            if(!scrolling)if(auto edit=GetDlgItem(hwnd,962))RedrawWindow(edit,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_FRAME);
            move(963,px(mx+mw-214),px(card3Y+76-sy),px(92),px(32));
            move(964,px(mx+mw-116),px(card3Y+76-sy),px(116),px(32));
        }

        // Category 7: Language (unboxed 3-column cards directly on pale shell)
        if(pageCreated[7]){
            int langW=(content-24)/3;
            for(int i=0;i<15;++i)move(kLang+i,px(x+(i%3)*(langW+12)),px(78+(i/3)*64-sy),px(langW),px(54));
            move(981,px(x),px(402-sy),px(content),px(24));
        }

        // Category 8: About & update
        if(pageCreated[8]){
            int mx=x+18,mw=content-36;
            move(kCurrentVersion,px(mx+91),px(137-sy),px(92),px(21));
            move(983,px(mx+91),px(165-sy),px(std::max(100,mw-91)),px(30));
            move(kCheckUpdates,px(mx+mw-118),px(128-sy),px(118),px(32));
            move(kStorePage,px(mx),px(237-sy),px(mw),px(46));
            move(984,px(mx),px(283-sy),px(mw),px(46));
            move(kTutorialButton,px(mx),px(329-sy),px(mw),px(37));
            move(kFeedback,px(mx),px(366-sy),px(mw),px(46));
            move(kReleaseNotes,px(mx+mw-92),px(478-sy),px(92),px(29));
        }

        // Category 9: Skin & Category 12: Habits
        if(pageCreated[kSkin]||pageCreated[kHabits]){
            int mx=x+18,mw=content-36;
            int half=(mw-12)/2;
            move(kThemeChoose,px(mx),px(96-sy),px(half),px(44));
            move(kSkinChoose,px(mx+half+12),px(96-sy),px(half),px(44));
            move(kSkinReset,px(mx),px(150-sy),px(half),px(30));
            move(kSkinDefaults,px(mx+half+12),px(150-sy),px(half),px(30));
            move(kPattern,px(mx+half+12),px(192-sy),px(half),px(150));
            skinPreviewRect={px(x),px(246-sy),px(right),px(680-sy)};
            move(kCadMarquee,px(mx),px(513-sy),px(mw),px(28));
            for(int i=0;i<7;++i)move(kControlBase+i,px(mx+mw/3),px(98+i*52-sy),px(2*mw/3),px(232));
            move(kCursorStyle,px(mx+mw/3),px(98+7*52-sy),px(2*mw/3),px(232));
        }

        // Category 10: Autosave / Recovery (with real-value interval chips)
        if(pageCreated[kRecovery]){
            int mx=x+18,mw=content-36;
            move(kAuto,px(mx),px(114-sy),px(mw),px(26));
            move(kMinutes,px(mx),px(166-sy),px(122),px(32));
            int chipX=mx+134,chipAvail=std::max(120,mw-134);
            int chipW=std::min(56,(chipAvail-24)/5);
            for(int i=0;i<5;++i){
                int cx=chipX+i*(chipW+6);
                autosaveMinChipRect[i]={px(cx),px(167-sy),px(cx+chipW),px(197-sy)};
            }
            int half=(mw-16)/2;
            move(kCount,px(mx),px(280-sy),px(half),px(32));
            move(kMb,px(mx+half+16),px(280-sy),px(half),px(32));
            move(kAge,px(mx),px(340-sy),px(half),px(240));syncCombo(kAge);
            move(kDays,px(mx+half+16),px(340-sy),px(half),px(32));
            int folderBtnW=186;
            move(kFolder,px(mx+mw-folderBtnW),px(440-sy),px(folderBtnW),px(32));
        }

        // Category 11: Context menu (with responsive read-only draft preview)
        if(pageCreated[kContext]){
            bool showPrev=content>=600;
            int prevW=showPrev?std::min(264,std::max(224,content*36/100)):0;
            int mainW=showPrev?(content-prevW-14):content;
            int cardH=std::max(260,footerTop-78-16);
            if(showPrev)contextPreviewRect={px(right-prevW),px(78-sy),px(right),px(78+cardH-sy)};
            else contextPreviewRect={};
            move(kMenuList,px(x+14),px(120-sy),px(mainW-28),px(std::max(140,cardH-56)));
            auto menuList=GetDlgItem(hwnd,kMenuList);
            if(!scrolling&&menuList){
                int available=px(mainW-48);
                int countWidth=px(64),modeWidth=px(138);
                ListView_SetColumnWidth(menuList,0,std::max(px(140),available-countWidth-modeWidth));
                ListView_SetColumnWidth(menuList,1,countWidth);
                ListView_SetColumnWidth(menuList,2,modeWidth);
            }
        }

        if(scrolling){
            const UINT flags=SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE|SWP_NOREDRAW|SWP_NOCOPYBITS;
            if(shifts.empty()){clipPageToFooter();return;}
            HDWP batch=BeginDeferWindowPos(int(shifts.size()));
            for(auto& item:shifts)if(batch)batch=DeferWindowPos(batch,item.first,nullptr,item.second.x,item.second.y,0,0,flags);
            if(!batch||!EndDeferWindowPos(batch))
                for(auto& item:shifts)SetWindowPos(item.first,nullptr,item.second.x,item.second.y,0,0,flags);
            clipPageToFooter();
            return;
        }
        // Compact anchored footer (Close left of primary Save at far right)
        int saveW=116,closeW=84;
        move(802,px(x),px(lh-36),px(std::max(100,content-saveW-closeW-20)),px(20));
        move(801,px(right-closeW-(aboutCloseOnly()?0:saveW+8)),px(lh-41),px(closeW),px(30));
        move(800,px(right-saveW),px(lh-41),px(saveW),px(30));
        flushFullMoves();
        clipPageToFooter();
    }
    void drawPage(HDC dc,RECT r){
        float dpi=GetDpiForWindow(hwnd)/96.f;
        Graphics g(dc);g.ScaleTransform(dpi,dpi);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
        float w=r.right/dpi,h=r.bottom/dpi;
        auto p=settings_visuals::currentPalette();

        SolidBrush shell(p.shellBg);g.FillRectangle(&shell,0.f,0.f,w,h);
        if(groupsOnly){
            float fTop=h-float(kFooterHeight);
            SolidBrush footer(p.footerBg);g.FillRectangle(&footer,0.f,fTop,w,float(kFooterHeight));
            Pen div(p.divider,1.f);
            g.DrawLine(&div,0.f,fTop,w,fTop);
            studio_ui::label(g,L"自定义官能团",RectF(28.f,18.f,w-56.f,28.f),21.f,p.ink,true);
            studio_ui::label(g,L"从选中的完整结构保存可展开的官能团",RectF(28.f,46.f,w-56.f,18.f),12.5f,p.muted);
            float gw=w-56.f;
            float previewW=std::min(280.f,gw*0.5f);
            float listCardW=gw-previewW-14.f;
            float listCardH=std::max(140.f,fTop-238.f-12.f);
            settings_visuals::drawCard(g,RectF(28.f,74.f,gw,156.f),p,L"创建自定义官能团");
            settings_visuals::drawCard(g,RectF(28.f,238.f,listCardW,listCardH),p,L"已保存官能团");
            return;
        }

        // Compact fixed left navigation rail
        float navW=float(kNavWidth);
        SolidBrush nav(p.navBg);g.FillRectangle(&nav,0.f,0.f,navW,h);
        studio_ui::label(g,L"设置",RectF(18.f,16.f,navW-36.f,26.f),15.5f,p.ink,true);

        // Clipped scrollable content viewport (with integrated page header on pale cool gray shell)
        float footerTop=h-float(kFooterHeight);
        float x=navW+float(kContentInset),right=w-float(kContentInset),content=std::max(320.f,right-x);
        float sy=renderingFullPage?0.f:float(scrollY);
        auto clipState=g.Save();
        g.SetClip(RectF(navW,0.f,w-navW,std::max(1.f,footerTop)));

        const wchar_t* titles[]={L"绘图样式",L"AI 与 API",L"页面与排版",L"快捷键",L"AI 预设提示词",L"基团补齐",L"自定义官能团",L"语言",L"更新与关于",L"皮肤",L"自动保存",L"右键菜单",L"操作习惯"};
        const wchar_t* subtitles[]={L"详细绘图参数与自定义模板",L"连接服务、选择模型，配置只需一次",L"纸张尺寸、排版与画布背景（纯色、网格、点阵）",L"熟悉的操作，让绘图保持流畅",L"编辑反应条件分行、上下标和紧凑排版偏好",L"搜索缩写，设置自动补齐与公式排版",L"从选中的完整结构保存可展开的官能团",L"界面语言",L"Microsoft Store · GitHub",L"点击下方卡片切换皮肤，配色按皮肤单独保存",L"为有未保存修改的文档保留恢复副本",L"选择画布右键菜单显示的命令",L"选择操作预设，再单独调整滚轮和拖动方式"};
        studio_ui::label(g,titles[category],RectF(x,18.f-sy,content,28.f),21.f,p.ink,true);
        studio_ui::label(g,subtitles[category],RectF(x,47.f-sy,content,18.f),12.5f,p.muted);

        if(category==0){
            bool showPrev=content>=600.f;
            float prevW=showPrev?std::min(292.f,std::max(240.f,content*0.40f)):0.f;
            float mainW=showPrev?(content-prevW-14.f):content;
            float mx=x+18.f,mw=mainW-36.f;
            settings_visuals::drawCard(g,RectF(x,78.f-sy,mainW,92.f),p,L"预设模板 / 期刊样式");
            settings_visuals::drawCard(g,RectF(x,180.f-sy,mainW,146.f),p,L"字体与字号");
            float sizeW=78.f;
            settings_visuals::drawFieldLabel(g,L"原子标签字体",mx,212.f-sy,mw-sizeW-10.f,p);
            settings_visuals::drawFieldLabel(g,L"字号",mx+mw-sizeW,212.f-sy,sizeW,p);
            settings_visuals::drawFieldLabel(g,L"普通文字字体",mx,270.f-sy,mw-sizeW-10.f,p);
            settings_visuals::drawFieldLabel(g,L"字号",mx+mw-sizeW,270.f-sy,sizeW,p);

            settings_visuals::drawCard(g,RectF(x,336.f-sy,mainW,250.f),p,L"键与几何参数");
            float col=(mw-20.f)/3.f;
            const wchar_t* labels[]={L"键长",L"线宽",L"粗键宽",L"链角",L"键间距",L"标签留白",L"虚楔线间距"};
            float rowLY[]={368.f,423.f,478.f};
            for(int i=0;i<7;++i)settings_visuals::drawFieldLabel(g,labels[i],mx+(i%3)*(col+10.f),rowLY[i/3]-sy,col,p);
            {
                const auto note=studio_i18n::tr(L"各项可独立修改；另存模板后可重复使用。已有结构坐标不缩放。");
                SolidBrush noteInk(p.muted);
                StringFormat wrap;
                if(studio_i18n::rtl())wrap.SetFormatFlags(StringFormatFlagsDirectionRightToLeft);
                wrap.SetTrimming(StringTrimmingEllipsisWord);
                g.DrawString(note.c_str(),int(note.size()),studio_ui::cachedFont(12.f,false),RectF(mx,534.f-sy,mw,48.f),&wrap,&noteInk);
            }

            settings_visuals::drawCard(g,RectF(x,596.f-sy,mainW,82.f),p);
        }
        else if(category==1){
            float mx=x+18.f,mw=content-36.f;
            settings_visuals::drawCard(g,RectF(x,78.f-sy,content,182.f),p,L"连接与凭据");
            settings_visuals::drawFieldLabel(g,L"API 基础地址 · 兼容 Chat Completions",mx,115.f-sy,mw,p);
            settings_visuals::drawFieldLabel(g,L"API Key",mx,173.f-sy,mw,p);
            settings_visuals::drawCard(g,RectF(x,272.f-sy,content,124.f),p,L"模型与连接状态");
            settings_visuals::drawFieldLabel(g,L"模型",mx,305.f-sy,mw,p);
            settings_visuals::drawCard(g,RectF(x,408.f-sy,content,126.f),p,L"对话与集成");
        }
        else if(category==2){
            bool showPrev=content>=580.f;
            float prevW=showPrev?std::min(286.f,std::max(236.f,content*0.40f)):0.f;
            float mainW=showPrev?(content-prevW-14.f):content;
            float mx=x+18.f,mw=mainW-36.f;
            float half=(mw-12.f)*0.5f;
            settings_visuals::drawCard(g,RectF(x,78.f-sy,mainW,184.f),p,L"纸张尺寸与方向");
            settings_visuals::drawFieldLabel(g,L"宽度",mx,194.f-sy,half,p);
            settings_visuals::drawFieldLabel(g,L"高度",mx+half+12.f,194.f-sy,half,p);

            settings_visuals::drawCard(g,RectF(x,274.f-sy,mainW,194.f),p,L"页面张数与默认设置");
            settings_visuals::drawCard(g,RectF(x,480.f-sy,mainW,58.f),p);
            settings_visuals::drawFieldLabel(g,L"画布背景图案",mx,498.f-sy,half,p);
            settings_visuals::drawFieldLabel(g,L"横向张数",mx,310.f-sy,half,p);
            settings_visuals::drawFieldLabel(g,L"纵向张数",mx+half+12.f,310.f-sy,half,p);
            studio_ui::label(g,L"页面设置应用到当前文档，可按 Ctrl+Z 撤销。",RectF(mx,406.f-sy,mw,20.f),11.5f,p.ink);
            studio_ui::label(g,L"勾选后，新建文档沿用这套纸张与张数；取消勾选则新建文档回到 A4。",RectF(mx,428.f-sy,mw,20.f),11.f,p.muted);
        }
        else if(category==3){
            float card2H=std::max(240.f,footerTop-174.f-16.f);
            settings_visuals::drawCard(g,RectF(x,78.f-sy,content,84.f),p,L"搜索与管理");
            settings_visuals::drawCard(g,RectF(x,174.f-sy,content,card2H),p,L"快捷键清单");
        }
        else if(category==4){
            float cardH=std::max(280.f,footerTop-78.f-16.f);
            settings_visuals::drawCard(g,RectF(x,78.f-sy,content,cardH),p,L"AI 预设提示词");
        }
        else if(category==5){
            float card3H=124.f;
            float card3Y=std::max(380.f,footerTop-16.f-card3H);
            float card2H=std::max(176.f,card3Y-12.f-190.f);
            settings_visuals::drawCard(g,RectF(x,78.f-sy,content,100.f),p,L"自动补齐行为");
            settings_visuals::drawCard(g,RectF(x,190.f-sy,content,card2H),p,L"缩写清单");
            settings_visuals::drawCard(g,RectF(x,card3Y-sy,content,card3H),p,L"自定义缩写与格式");
        }
        else if(category==7){
            // Unboxed 3-column language cards sit directly on the pale cool gray shell.
        }
        else if(category==8){
            settings_visuals::drawCard(g,RectF(x,78.f-sy,content,128.f),p);
            studio_ui::label(g,L"Molecule Studio",RectF(x+109.f,100.f-sy,content-255.f,34.f),22.f,p.ink,true,false,true);
            if(content>=475.f)
                settings_visuals::drawPill(g,RectF(x+203.f,138.f-sy,105.f,20.f),L"Microsoft Store",
                                           p.badgeBg,p.badgeBorder,p.strong,10.f,false,true);
            settings_visuals::drawCard(g,RectF(x,218.f-sy,content,203.f),p);
            studio_ui::label(g,L"链接",RectF(x+18.f,222.f-sy,content-36.f,15.f),12.f,p.ink,true);
            settings_visuals::drawCard(g,RectF(x,433.f-sy,content,86.f),p,L"更新日志");
            auto version=text(kCurrentVersion);
            auto notes=version==L"1.1.9.0"?version+L" · "+studio_i18n::tr(L"右键菜单自定义、结构命名与教程入口"):
                studio_i18n::tr(L"查看历次发布的更新内容");
            studio_ui::label(g,notes,RectF(x+18.f,478.f-sy,content-143.f,29.f),11.5f,p.ink,false,false,true);
            studio_ui::label(g,L"© Molecule Studio",RectF(x,531.f-sy,content,22.f),10.5f,p.muted,false,false,true);
        }
        else if(category==kSkin){
            settings_visuals::drawCard(g,RectF(x,78.f-sy,content,158.f),p);
            settings_visuals::drawFieldLabel(g,L"画布背景图案",x+18,197.f-sy,content*.44f,p);
        }
        else if(category==kHabits){
            settings_visuals::drawCard(g,RectF(x,78.f-sy,content,512.f),p);
            float half=(content-44.f)*.5f;
            studio_ui::label(g,L"左 → 右 · 蓝框全包含",RectF(x+18,548-sy,half,22),12,Color(23,96,198),true);
            studio_ui::label(g,L"右 → 左 · 绿框相交即选",RectF(x+26+half,548-sy,half,22),12,Color(0,123,67),true);
            const wchar_t* labels[]={L"操作预设",L"滚轮",L"Ctrl + 滚轮",L"Shift + 滚轮",L"Alt + 滚轮",L"拖动画布",L"缩放方向",L"光标"};
            for(int i=0;i<8;++i)settings_visuals::drawFieldLabel(g,labels[i],x+18,103.f+i*52-sy,content*.32f,p);
        }
        else if(category==kRecovery){
            float mx=x+18.f,mw=content-36.f;
            float half=(mw-16.f)*0.5f;
            settings_visuals::drawCard(g,RectF(x,78.f-sy,content,136.f),p,L"自动保存开关与频率");
            settings_visuals::drawFieldLabel(g,L"保存间隔（分钟）",mx,146.f-sy,mw,p);
            settings_visuals::drawCard(g,RectF(x,226.f-sy,content,162.f),p,L"存储上限与保留期限");
            settings_visuals::drawFieldLabel(g,L"文件数量上限",mx,261.f-sy,half,p);
            settings_visuals::drawFieldLabel(g,L"空间上限",mx+half+16.f,261.f-sy,half,p);
            settings_visuals::drawFieldLabel(g,L"保留期限",mx,321.f-sy,half,p);
            settings_visuals::drawFieldLabel(g,L"自定义天数",mx+half+16.f,321.f-sy,half,p);
            settings_visuals::drawCard(g,RectF(x,400.f-sy,content,90.f),p,L"恢复目录");
            RectF pathWell(mx,440.f-sy,std::max(60.f,mw-198.f),32.f);
            GraphicsPath pp;studio_ui::roundPath(pp,pathWell,6.f);
            SolidBrush pfill(p.soft);g.FillPath(&pfill,&pp);
            Pen ppen(p.hairline,1.f);g.DrawPath(&ppen,&pp);
            studio_ui::label(g,recovery::folder(),RectF(pathWell.X+10.f,pathWell.Y,std::max(20.f,pathWell.Width-20.f),pathWell.Height),11.f,p.muted,false,false,true);
        }
        else if(category==kContext){
            bool showPrev=content>=600.f;
            float prevW=showPrev?std::min(264.f,std::max(224.f,content*0.36f)):0.f;
            float mainW=showPrev?(content-prevW-14.f):content;
            float cardH=std::max(260.f,footerTop-78.f-16.f);
            settings_visuals::drawCard(g,RectF(x,78.f-sy,mainW,cardH),p,L"分类与命令");
        }
        g.Restore(clipState);

        // Compact anchored footer bar + quiet structural dividers
        SolidBrush footer(p.footerBg);g.FillRectangle(&footer,navW,footerTop,w-navW,float(kFooterHeight));
        Pen divider(p.divider,1.f);
        g.DrawLine(&divider,navW,0.f,navW,h);
        g.DrawLine(&divider,navW,footerTop,w,footerTop);
    }
    void drawDynamicOverlays(HDC dc,RECT r){
        float dpi=GetDpiForWindow(hwnd)/96.f;
        auto p=settings_visuals::currentPalette();
        if(groupsOnly){drawGroupPreview(dc);return;}

        int saved=SaveDC(dc);
        IntersectClipRect(dc,int(std::lround(kNavWidth*dpi)),0,r.right,std::max(0,int(r.bottom)-int(std::lround(kFooterHeight*dpi))));
        if(category==0&&!IsRectEmpty(&drawingPreviewRect)&&RectVisible(dc,&drawingPreviewRect)){
            DrawingSettings draft=*drawing;
            try{draft=drawingDraft();}catch(...){}
            const bool ready=drawingPreview.hasRenderable(draft);
            if(!ready&&!previewPending){
                previewPending=true;
                SetTimer(hwnd,kPreviewTimer,16,nullptr);
            }
            drawingPreview.draw(dc,drawingPreviewRect,dpi,draft,p,!ready);
        }else if(category==1){
            // Real connection status dot beside status label 926
            Graphics g(dc);g.ScaleTransform(dpi,dpi);g.SetSmoothingMode(SmoothingModeAntiAlias);
            float x=float(kNavWidth+kContentInset)+18.f,sy=float(scrollY);
            auto st=ai?W(ai->apiStatus):std::wstring();
            bool ok=st.find(L"成功")!=std::wstring::npos||st.find(L"已获取")!=std::wstring::npos||st.find(L"OK")!=std::wstring::npos;
            bool err=st.find(L"失败")!=std::wstring::npos||st.find(L"错误")!=std::wstring::npos||st.find(L"无效")!=std::wstring::npos;
            Color dot=ok?p.okInk:err?p.warnInk:p.muted;
            SolidBrush db(dot);g.FillEllipse(&db,x+2.f,370.f-sy,7.f,7.f);
        }else if(category==2){
            // Interactive real-backed Paper Size & Orientation segment bars
            {
                Graphics g(dc);g.ScaleTransform(dpi,dpi);
                g.SetSmoothingMode(SmoothingModeAntiAlias);g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
                int selPaper=int(studio_i18n::sendDlgItemMessage(hwnd,940,CB_GETCURSEL,0,0));
                int selOrient=int(studio_i18n::sendDlgItemMessage(hwnd,941,CB_GETCURSEL,0,0));
                auto drawSegGroup=[&](const RECT* rects,int count,const wchar_t* const* labels,const int* mapIdx,int activeVal,bool literal){
                    if(count<=0||IsRectEmpty(&rects[0]))return;
                    RectF track(rects[0].left/dpi,rects[0].top/dpi,(rects[count-1].right-rects[0].left)/dpi,(rects[0].bottom-rects[0].top)/dpi);
                    studio_ui::round(g,track,7.f,p.soft);
                    for(int i=0;i<count;++i){
                        RectF seg(rects[i].left/dpi+2.f,rects[i].top/dpi+2.f,(rects[i].right-rects[i].left)/dpi-4.f,(rects[i].bottom-rects[i].top)/dpi-4.f);
                        bool active=(mapIdx[i]==activeVal);
                        if(active){
                            studio_ui::round(g,seg,5.f,p.cardBg);
                            GraphicsPath sp;studio_ui::roundPath(sp,seg,5.f);Pen sb(p.cardBorder,0.9f);g.DrawPath(&sb,&sp);
                        }
                        studio_ui::label(g,labels[i],seg,11.5f,active?p.strong:p.muted,active,true,literal);
                    }
                };
                const int paperIdx[]={0,2,4,6};
                std::wstring customTr=studio_i18n::tr(L"自定义");
                const wchar_t* paperResolved[]={L"A4",L"A5",L"Letter",customTr.c_str()};
                drawSegGroup(pagePaperChipRect,4,paperResolved,paperIdx,selPaper,true);

                std::wstring portTr=studio_i18n::tr(L"纵向"),landTr=studio_i18n::tr(L"横向");
                const wchar_t* orientResolved[]={portTr.c_str(),landTr.c_str()};
                const int orientIdx[]={0,1};
                drawSegGroup(pageOrientChipRect,2,orientResolved,orientIdx,selOrient,true);
            }
            if(!IsRectEmpty(&pagePreviewRect)){
                double wMm=page.width*25.4/72.0,hMm=page.height*25.4/72.0,across=page.across,down=page.down;
                DrawingSettings::parse(text(942).c_str(),25.4,5080,&wMm);
                DrawingSettings::parse(text(943).c_str(),25.4,5080,&hMm);
                DrawingSettings::parse(text(944).c_str(),1,pagedefaults::maxSheetsPerAxis,&across);
                DrawingSettings::parse(text(945).c_str(),1,pagedefaults::maxSheetsPerAxis,&down);
                bool isDefault=IsDlgButtonChecked(hwnd,946)==BST_CHECKED;
                settings_visuals::drawPageGridPreview(dc,pagePreviewRect,dpi,wMm,hMm,int(across),int(down),isDefault,p);
            }
        }else if(category==8){
            const int size=int(std::lround(74.f*dpi));
            if(!aboutIcon||aboutIconSize!=size){
                if(aboutIcon)DestroyIcon(aboutIcon);
                aboutIcon=static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(1),
                                                        IMAGE_ICON,size,size,0));
                aboutIconSize=aboutIcon?size:0;
            }
            if(aboutIcon){
                const int x=int(std::lround((kNavWidth+kContentInset+18)*dpi));
                const int y=int(std::lround((104-(renderingFullPage?0:scrollY))*dpi));
                DrawIconEx(dc,x,y,aboutIcon,size,size,0,nullptr,DI_NORMAL);
            }
        }else if(category==kRecovery){
            // Real-value interval quick chips beside kMinutes
            Graphics g(dc);g.ScaleTransform(dpi,dpi);
            g.SetSmoothingMode(SmoothingModeAntiAlias);g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
            int curMin=_wtoi(text(kMinutes).c_str());
            static const int presets[5]={1,5,10,15,30};
            for(int i=0;i<5;++i){
                if(IsRectEmpty(&autosaveMinChipRect[i]))continue;
                RectF cr(autosaveMinChipRect[i].left/dpi,autosaveMinChipRect[i].top/dpi,
                         (autosaveMinChipRect[i].right-autosaveMinChipRect[i].left)/dpi,
                         (autosaveMinChipRect[i].bottom-autosaveMinChipRect[i].top)/dpi);
                bool active=(curMin==presets[i]);
                GraphicsPath cp;studio_ui::roundPath(cp,cr,6.f);
                SolidBrush cf(active?p.selected:p.soft);g.FillPath(&cf,&cp);
                Pen cb(active?p.accent:p.cardBorder,active?1.2f:1.f);g.DrawPath(&cb,&cp);
                std::wstring lbl=std::to_wstring(presets[i])+L"m";
                studio_ui::label(g,lbl,cr,11.5f,active?p.strong:p.muted,active,true,true);
            }
        }else if(category==kContext&&!IsRectEmpty(&contextPreviewRect)){
            settings_visuals::drawContextMenuPreview(dc,contextPreviewRect,dpi,menuDraft,popupFoldDraft,p);
        }else if(category==kSkin){
            drawSkinPreview(dc);
        }
        RestoreDC(dc,saved);
    }
    static bool bakedOverlayCategory(int cat){
        return cat==0||cat==2||cat==8||cat==kSkin||cat==kRecovery||cat==kContext;
    }
    void drawBakedOverlaysToCache(HDC memory,RECT full,int scrollPx){
        renderingFullPage=true;
        if(category==0||category==kSkin||category==kContext){
            RECT& preview=category==kSkin?skinPreviewRect:category==0?drawingPreviewRect:contextPreviewRect;
            RECT saved=preview;
            if(!IsRectEmpty(&preview))OffsetRect(&preview,0,scrollPx);
            drawDynamicOverlays(memory,full);
            preview=saved;
        }else if(category==2){
            RECT savedPrev=pagePreviewRect,savedPaper[4],savedOrient[2];
            if(!IsRectEmpty(&pagePreviewRect))OffsetRect(&pagePreviewRect,0,scrollPx);
            for(int i=0;i<4;++i){savedPaper[i]=pagePaperChipRect[i];if(!IsRectEmpty(&pagePaperChipRect[i]))OffsetRect(&pagePaperChipRect[i],0,scrollPx);}
            for(int i=0;i<2;++i){savedOrient[i]=pageOrientChipRect[i];if(!IsRectEmpty(&pageOrientChipRect[i]))OffsetRect(&pageOrientChipRect[i],0,scrollPx);}
            drawDynamicOverlays(memory,full);
            pagePreviewRect=savedPrev;
            for(int i=0;i<4;++i)pagePaperChipRect[i]=savedPaper[i];
            for(int i=0;i<2;++i)pageOrientChipRect[i]=savedOrient[i];
        }else if(category==kRecovery){
            RECT savedChips[5];
            for(int i=0;i<5;++i){savedChips[i]=autosaveMinChipRect[i];if(!IsRectEmpty(&autosaveMinChipRect[i]))OffsetRect(&autosaveMinChipRect[i],0,scrollPx);}
            drawDynamicOverlays(memory,full);
            for(int i=0;i<5;++i)autosaveMinChipRect[i]=savedChips[i];
        }else if(category==8){
            drawDynamicOverlays(memory,full);
        }
        renderingFullPage=false;
    }
    void paint(){
        PAINTSTRUCT ps;HDC dc=BeginPaint(hwnd,&ps);RECT r;GetClientRect(hwnd,&r);
        if(category<0||category>=kCategories||r.right<=0||r.bottom<=0){EndPaint(hwnd,&ps);return;}
        UINT dpi=GetDpiForWindow(hwnd);
        if(paintWidth!=r.right||paintHeight!=r.bottom||paintLanguage!=studio_i18n::current()||paintDpi!=dpi||paintSkin!=studio_ui::skinRevision()){
            if(paintSkin!=studio_ui::skinRevision()&&readOnlyInputBrush){DeleteObject(readOnlyInputBrush);readOnlyInputBrush=nullptr;}
            if(paintSkin!=studio_ui::skinRevision()&&shellBrush){DeleteObject(shellBrush);shellBrush=nullptr;}
            clearPaintCache();paintWidth=r.right;paintHeight=r.bottom;paintLanguage=studio_i18n::current();paintDpi=dpi;paintSkin=studio_ui::skinRevision();
        }
        const bool baked=!groupsOnly&&bakedOverlayCategory(category);
        HDC memory=paintCacheDisabled?nullptr:CreateCompatibleDC(dc);
        const int extra=MulDiv(maxScrollY,dpi,96);
        const int scrollPx=MulDiv(scrollY,dpi,96);
        RECT full=r;full.bottom+=extra;
        bool fresh=!pagePaint[category];
        if(memory&&fresh)pagePaint[category]=CreateCompatibleBitmap(dc,r.right,full.bottom);
        if(memory&&pagePaint[category]){
            auto prev=SelectObject(memory,pagePaint[category]);
            if(fresh){
                renderingFullPage=true;drawPage(memory,full);renderingFullPage=false;
                if(baked)drawBakedOverlaysToCache(memory,full,scrollPx);
            }
            int left=groupsOnly?0:MulDiv(kNavWidth,dpi,96);
            int end=std::max(0,int(r.bottom)-MulDiv(kFooterHeight,dpi,96));
            if(baked){
                if(left)BitBlt(dc,0,0,left,r.bottom,memory,0,0,SRCCOPY);
                BitBlt(dc,left,0,r.right-left,end,memory,left,scrollPx,SRCCOPY);
                BitBlt(dc,left,end,r.right-left,r.bottom-end,memory,left,end+extra,SRCCOPY);
            }else{
                HDC frameDc=CreateCompatibleDC(dc);
                if(frameDc&&(!viewportBuffer||viewportBufferW!=r.right||viewportBufferH!=r.bottom)){
                    if(viewportBuffer)DeleteObject(viewportBuffer);
                    viewportBuffer=CreateCompatibleBitmap(dc,r.right,r.bottom);
                    viewportBufferW=viewportBuffer?r.right:0;
                    viewportBufferH=viewportBuffer?r.bottom:0;
                }
                if(frameDc&&viewportBuffer){
                    auto prevFrame=SelectObject(frameDc,viewportBuffer);
                    if(left)BitBlt(frameDc,0,0,left,r.bottom,memory,0,0,SRCCOPY);
                    BitBlt(frameDc,left,0,r.right-left,end,memory,left,scrollPx,SRCCOPY);
                    BitBlt(frameDc,left,end,r.right-left,r.bottom-end,memory,left,end+extra,SRCCOPY);
                    drawDynamicOverlays(frameDc,r);
                    BitBlt(dc,0,0,r.right,r.bottom,frameDc,0,0,SRCCOPY);
                    SelectObject(frameDc,prevFrame);
                }else{
                    if(left)BitBlt(dc,0,0,left,r.bottom,memory,0,0,SRCCOPY);
                    BitBlt(dc,left,0,r.right-left,end,memory,left,scrollPx,SRCCOPY);
                    BitBlt(dc,left,end,r.right-left,r.bottom-end,memory,left,end+extra,SRCCOPY);
                    drawDynamicOverlays(dc,r);
                }
                if(frameDc)DeleteDC(frameDc);
            }
            SelectObject(memory,prev);
        }else{
            HDC frameDc=CreateCompatibleDC(dc);
            if(frameDc&&(!viewportBuffer||viewportBufferW!=r.right||viewportBufferH!=r.bottom)){
                if(viewportBuffer)DeleteObject(viewportBuffer);
                viewportBuffer=CreateCompatibleBitmap(dc,r.right,r.bottom);
                viewportBufferW=viewportBuffer?r.right:0;
                viewportBufferH=viewportBuffer?r.bottom:0;
            }
            if(frameDc&&viewportBuffer){
                auto prevFrame=SelectObject(frameDc,viewportBuffer);
                drawPage(frameDc,r);
                drawDynamicOverlays(frameDc,r);
                BitBlt(dc,0,0,r.right,r.bottom,frameDc,0,0,SRCCOPY);
                SelectObject(frameDc,prevFrame);
            }else{
                drawPage(dc,r);
                drawDynamicOverlays(dc,r);
            }
            if(frameDc)DeleteDC(frameDc);
        }
        if(memory)DeleteDC(memory);
        EndPaint(hwnd,&ps);
    }
    static LRESULT CALLBACK proc(HWND h,UINT m,WPARAM w,LPARAM l){auto self=(StudioSettingsWindow*)GetWindowLongPtrW(h,GWLP_USERDATA);if(m==WM_NCCREATE){self=(StudioSettingsWindow*)((CREATESTRUCTW*)l)->lpCreateParams;self->hwnd=h;SetWindowLongPtrW(h,GWLP_USERDATA,(LONG_PTR)self);}if(!self)return DefWindowProcW(h,m,w,l);
        switch(m){case WM_SIZE:if(self->constructing||w==SIZE_MINIMIZED)return 0;self->layout();RedrawWindow(h,0,0,RDW_INVALIDATE|RDW_ALLCHILDREN|RDW_FRAME|RDW_UPDATENOW);return 0;case WM_GETMINMAXINFO:{auto p=(MINMAXINFO*)l;UINT dpi=GetDpiForWindow(h);p->ptMinTrackSize={MulDiv(740,dpi,96),MulDiv(620,dpi,96)};return 0;}
        case WM_VSCROLL:{
            if(self->maxScrollY<=0)return 0;
            int next=self->scrollY;
            switch(LOWORD(w)){
                case SB_LINEUP:next-=28;break;
                case SB_LINEDOWN:next+=28;break;
                case SB_PAGEUP:next-=self->naturalContentHeight(self->category)-self->maxScrollY;break;
                case SB_PAGEDOWN:next+=self->naturalContentHeight(self->category)-self->maxScrollY;break;
                case SB_TOP:next=0;break;
                case SB_BOTTOM:next=self->maxScrollY;break;
                case SB_THUMBTRACK:case SB_THUMBPOSITION:{
                    SCROLLINFO si={sizeof(si),SIF_TRACKPOS};
                    if(GetScrollInfo(h,SB_VERT,&si))next=si.nTrackPos;
                    break;
                }
            }
            next=std::max(0,std::min(self->maxScrollY,next));
            self->scrollTo(next);
            return 0;
        }
        case WM_MOUSEWHEEL:{
            if(self->maxScrollY<=0)return 0;
            int delta=GET_WHEEL_DELTA_WPARAM(w);
            self->wheelRemainder+=delta*42;
            int next=std::max(0,std::min(self->scrollY-self->wheelRemainder/WHEEL_DELTA,self->maxScrollY));
            self->wheelRemainder%=WHEEL_DELTA;
            self->scrollTo(next);
            return 0;
        }
        case WM_LBUTTONDOWN:{
            POINT pt={GET_X_LPARAM(l),GET_Y_LPARAM(l)};
            if(self->category==kSkin&&PtInRect(&self->skinPreviewRect,pt)){
                POINT local={pt.x-self->skinPreviewRect.left,pt.y-self->skinPreviewRect.top};
                for(int i=0;i<styleCount;++i)if(PtInRect(&self->styleChoices[i],local)){
                    size_t next=i==0?self->skinDraft.classic:size_t(i+4);
                    if(next!=self->skinDraft.selected){
                        self->skinDraft.selected=next;
                        self->changedSkin();
                    }
                    return 0;
                }
            }
            if(self->category==2){
                static const int paperIdx[4]={0,2,4,6};
                for(int i=0;i<4;++i)if(PtInRect(&self->pagePaperChipRect[i],pt)){
                    studio_i18n::sendDlgItemMessage(h,940,CB_SETCURSEL,paperIdx[i],0);
                    SendMessageW(h,WM_COMMAND,MAKEWPARAM(940,CBN_SELCHANGE),LPARAM(GetDlgItem(h,940)));
                    InvalidateRect(h,nullptr,FALSE);
                    return 0;
                }
                for(int i=0;i<2;++i)if(PtInRect(&self->pageOrientChipRect[i],pt)){
                    studio_i18n::sendDlgItemMessage(h,941,CB_SETCURSEL,i,0);
                    SendMessageW(h,WM_COMMAND,MAKEWPARAM(941,CBN_SELCHANGE),LPARAM(GetDlgItem(h,941)));
                    InvalidateRect(h,nullptr,FALSE);
                    return 0;
                }
            }else if(self->category==kRecovery){
                static const int presets[5]={1,5,10,15,30};
                for(int i=0;i<5;++i)if(PtInRect(&self->autosaveMinChipRect[i],pt)){
                    self->set(kMinutes,std::to_wstring(presets[i]));
                    SendMessageW(h,WM_COMMAND,MAKEWPARAM(kMinutes,EN_CHANGE),LPARAM(GetDlgItem(h,kMinutes)));
                    InvalidateRect(h,nullptr,FALSE);
                    return 0;
                }
            }
            return DefWindowProcW(h,m,w,l);
        }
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
                    bool selected=ListView_GetItemState(header->hwndFrom,int(d->nmcd.dwItemSpec),LVIS_SELECTED)!=0;
                    if(settings_visuals::isHighContrast()){
                        FillRect(d->nmcd.hdc,&r,GetSysColorBrush(selected?COLOR_HIGHLIGHT:COLOR_WINDOW));
                        SetTextColor(d->nmcd.hdc,GetSysColor(selected?COLOR_HIGHLIGHTTEXT:COLOR_WINDOWTEXT));
                    }else{
                        auto p=settings_visuals::currentPalette();
                        auto fillCol=selected?RGB(p.selected.GetR(),p.selected.GetG(),p.selected.GetB()):studio_ui::nativeColor(p.cardBg);
                        HBRUSH bgBrush=CreateSolidBrush(fillCol);
                        if(bgBrush){FillRect(d->nmcd.hdc,&r,bgBrush);DeleteObject(bgBrush);}
                        SetTextColor(d->nmcd.hdc,RGB(p.ink.GetR(),p.ink.GetG(),p.ink.GetB()));
                    }
                    int saved=SaveDC(d->nmcd.hdc);IntersectClipRect(d->nmcd.hdc,r.left,r.top,r.right,r.bottom);SetBkMode(d->nmcd.hdc,TRANSPARENT);
                    LOGFONTW base={};GetObjectW(self->font,sizeof(base),&base);auto italic=chemitalic::maskUtf8(name);auto custom=chemcompletion::savedFormat(name);int x=r.left+4;size_t at=0;
                    for(auto piece:pieces)for(size_t k=0;k<piece.text.size();){size_t bytes=(unsigned char)piece.text[k]<128?1:((unsigned char)piece.text[k]<224?2:3);auto ch=W(piece.text.substr(k,bytes));bool isItalic=custom.size()==name.size()&&at<custom.size()?((custom[at]-'0')&4)!=0:at<italic.size()&&italic[at];auto font=self->completionFont(base,isItalic,piece.script!=0);auto old=SelectObject(d->nmcd.hdc,font);SIZE size={};GetTextExtentPoint32W(d->nmcd.hdc,ch.c_str(),int(ch.size()),&size);int y=r.top+(r.bottom-r.top-abs(base.lfHeight))/2+(piece.script<0?abs(base.lfHeight)/3:piece.script>0?-abs(base.lfHeight)/5:0);TextOutW(d->nmcd.hdc,x,y,ch.c_str(),int(ch.size()));x+=size.cx;SelectObject(d->nmcd.hdc,old);at+=bytes;k+=bytes;}
                    RestoreDC(d->nmcd.hdc,saved);return CDRF_SKIPDEFAULT;
                }
                if(d->nmcd.dwDrawStage==(CDDS_ITEMPREPAINT|CDDS_SUBITEM)&&d->iSubItem==2&&d->nmcd.dwItemSpec<self->completionRows.size()&&!settings_visuals::isHighContrast()){
                    RECT r={};ListView_GetSubItemRect(header->hwndFrom,int(d->nmcd.dwItemSpec),2,LVIR_BOUNDS,&r);
                    bool selected=ListView_GetItemState(header->hwndFrom,int(d->nmcd.dwItemSpec),LVIS_SELECTED)!=0;
                    auto p=settings_visuals::currentPalette();
                    const auto& hit=self->completionRows[d->nmcd.dwItemSpec];
                    auto label=studio_i18n::tr(hit.reference?L"待定结构":hit.formula?L"公式排版":hit.entry.custom?L"自定义":L"内置");
                    float dpi=GetDpiForWindow(header->hwndFrom)/96.f;
                    int saved=SaveDC(d->nmcd.hdc);
                    {
                        Graphics g(d->nmcd.hdc);g.SetSmoothingMode(SmoothingModeAntiAlias);g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
                        SolidBrush bg(selected?p.selected:p.cardBg);g.FillRectangle(&bg,Rect(r.left,r.top,r.right-r.left,r.bottom-r.top));
                        g.ScaleTransform(dpi,dpi);
                        float lx=r.left/dpi+4.f,ly=r.top/dpi+2.f,lw=std::max(10.f,(r.right-r.left)/dpi-8.f),lh=std::max(12.f,(r.bottom-r.top)/dpi-4.f);
                        Color pillBg=hit.entry.custom?p.badgeBg:hit.formula?Color(255,243,240,255):p.soft;
                        Color pillBd=hit.entry.custom?p.badgeBorder:hit.formula?Color(255,216,208,248):p.cardBorder;
                        Color pillFg=hit.entry.custom?p.strong:hit.formula?Color(255,96,74,178):p.muted;
                        if(lh<18.f)studio_ui::label(g,label,RectF(lx,ly-2.f,lw,lh+4.f),11.5f,pillFg,hit.entry.custom,true,true);
                        else settings_visuals::drawPill(g,RectF(lx,ly,lw,lh),label,pillBg,pillBd,pillFg,11.f,hit.entry.custom,true);
                    }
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
        case WM_COMMAND:{int id=LOWORD(w),event=HIWORD(w);
            if(l&&(event==CBN_SETFOCUS||event==CBN_KILLFOCUS||event==CBN_DROPDOWN||event==CBN_CLOSEUP)){InvalidateRect(reinterpret_cast<HWND>(l),nullptr,FALSE);}
            if(!self->loading&&self->maxScrollY>0&&group(id)==self->category&&
               ((event==EN_SETFOCUS&&studio_i18n::className((HWND)l)==L"Edit")||
                (event==BN_SETFOCUS&&studio_i18n::className((HWND)l)==L"Button")||
                (event==CBN_SETFOCUS&&studio_i18n::className((HWND)l)==L"ComboBox"))){
                RECT box,client;GetWindowRect((HWND)l,&box);MapWindowPoints(nullptr,h,(POINT*)&box,2);GetClientRect(h,&client);
                if(box.bottom>client.bottom-MulDiv(kFooterHeight,GetDpiForWindow(h),96))self->scrollTo(self->maxScrollY);
                else if(box.top<0)self->scrollTo(0);
            }
            if(id==kNavSearch&&event==EN_CHANGE){self->filterNavigation(false);return 0;}
            if(id>=810&&id<810+kCategories){self->select(id-810);return 0;}if(id==kFolder){auto dir=recovery::folder();if(apppaths::createDirectoryTree(dir))ShellExecuteW(h,L"open",dir.c_str(),nullptr,nullptr,SW_SHOW);return 0;}if(id==kEnter){if(!self->loading){self->recoveryDirty=true;self->updateFooterState();}return 0;}if(id==kAge&&event==CBN_SELCHANGE){EnableWindow(GetDlgItem(h,kDays),SendDlgItemMessageW(h,kAge,CB_GETCURSEL,0,0)==5);if(!self->loading){self->recoveryDirty=true;self->updateFooterState();}}if(id==800){self->save();return 0;}if(id==801||id==IDCANCEL){ShowWindow(h,SW_HIDE);return 0;}
            if(id==kCadMarquee&&event==BN_CLICKED&&!self->loading){
                self->skinDraft.canvas.cadMarquee=IsDlgButtonChecked(h,id)==BST_CHECKED;
                self->skinDirty=true;self->updateFooterState();return 0;
            }
            if(id==kCursorStyle&&event==CBN_SELCHANGE&&!self->loading){
                int choice=int(SendDlgItemMessageW(h,id,CB_GETCURSEL,0,0));
                if(choice>=0&&choice<=2){
                    self->skinDraft.canvas.cursorStyle=choice;
                    self->skinDirty=true;self->updateFooterState();
                }
                return 0;
            }
            if(id>=kControlBase&&id<=kPagePattern&&event==CBN_SELCHANGE&&!self->loading){
                int choice=int(SendDlgItemMessageW(h,id,CB_GETCURSEL,0,0));
                if(choice<0)return 0;
                auto& draft=self->skinDraft.canvas;
                if(id==kControlBase)draft.preset(choice);
                else if(id>=kPattern)draft.values[7]=choice;
                else{draft.values[id-kControlBase]=choice;draft.values[0]=6;}
                self->syncCanvasControls();self->skinDirty=true;self->updateFooterState();return 0;
            }
            if((id==kSkinDefaults||id==kSkinReset)&&event==BN_CLICKED){
                auto& draft=self->skinDraft;
                size_t i=draft.selected;
                if(id==kSkinDefaults){
                    studio_ui::SkinSettings defaults;
                    draft.colors=defaults.colors;draft.themes=defaults.themes;
                }else{
                    draft.colors[i]=studio_ui::skinPresets()[i].color;draft.themes[i]=CLR_INVALID;
                }
                self->changedSkin();
                self->set(802,id==kSkinDefaults?L"全部主题配色已重置，保存后生效。":L"当前皮肤配色已重置，保存后生效。");
                return 0;
            }
            if((id==kThemeChoose||id==kSkinChoose)&&event==BN_CLICKED){
                bool theme=id==kThemeChoose;
                studio_ui::ColorPickerOptions opts;
                opts.owner=h;opts.title=theme?L"主题色":L"强调色";
                opts.initialColor=studio_ui::colorRefToRgba(self->skinValue(theme));
                opts.showReset=true;opts.resetLabel=L"恢复默认颜色";
                opts.hasAnchorRect=GetWindowRect(GetDlgItem(h,id),&opts.anchorRect)!=FALSE;
                auto res=studio_ui::pickColor(opts);
                auto& draft=self->skinDraft;
                size_t i=draft.selected;
                auto& value=theme?draft.themes[i]:draft.colors[i];
                if(res.action==studio_ui::ColorPickerAction::ColorSelected)value=studio_ui::rgbaToColorRef(res.color);
                else if(res.action==studio_ui::ColorPickerAction::Reset)value=theme?CLR_INVALID:studio_ui::skinPresets()[i].color;
                else return 0;
                self->changedSkin();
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
            if(id==969&&event==BN_CLICKED){bool on=IsDlgButtonChecked(h,969)==BST_CHECKED;CheckDlgButton(h,917,on?BST_CHECKED:BST_UNCHECKED);self->completionDirty=true;self->updateFooterState();return 0;}
            if(id==966&&event==BN_CLICKED){self->formulaDirty=true;self->updateFooterState();return 0;}
            if(id==951){self->set(950,W(AiWindow::defaultPreset()));self->dirty[4]=true;self->updateFooterState();self->set(802,L"已恢复默认预设，点击保存设置后生效。");return 0;}
            if(id==913){DrawingSettings d=*self->drawing;d.acsDefaults();self->drawingFields(d);studio_i18n::sendDlgItemMessage(h,916,CB_SETCURSEL,0,0);self->set(1010,journalStyles().front().source);EnableWindow(GetDlgItem(h,1007),FALSE);self->dirty[0]=true;self->updateFooterState();self->invalidateActivePreview();return 0;}
            if(id==930){if(self->editShortcuts)self->editShortcuts();self->filterShortcuts();return 0;}
            if(id==924||id==925){if(self->syncAPI()){self->ai->start(true,id==924);self->waiting=true;self->poll();}return 0;}
            if(id==1197&&event==BN_CLICKED){self->set(802,copyMcpInstructions(h)?L"已复制 MCP 接入提示词":L"剪贴板忙，请重试");return 0;}
            if(id==927&&event==BN_CLICKED){self->exportSkillNow();return 0;}
            if(id==kPresetButton){self->select(4);return 0;}if(id==kShortcutSearch&&event==EN_CHANGE){self->filterShortcuts();return 0;}
            if(id==kTutorialButton&&event==BN_CLICKED){if(self->openIllustratedTutorial)self->openIllustratedTutorial();return 0;}
            if(event==BN_CLICKED){
                if(const auto url=aboutLink(id)){
                    auto open=[&](const wchar_t* target){return self->openProjectLink?self->openProjectLink(target):
                        INT_PTR(ShellExecuteW(h,L"open",target,nullptr,nullptr,SW_SHOWNORMAL))>32;};
                    if(!open(url)&&!(id==kCheckUpdates&&open(storeUrl())))self->set(802,url);
                    return 0;
                }
            }
            if(id==1006&&event==BN_CLICKED){try{auto d=self->drawingDraft();std::wstring name=L"我的绘图模板";if(!self->silent&&!DrawingStyleNameDialog::show(h,name))return 0;bool exists=false;for(const auto& row:self->drawing->templates())exists|=_wcsicmp(row.preset.c_str(),name.c_str())==0;if(exists&&!self->silent&&studio_i18n::messageBox(h,L"同名自定义模板已存在，替换它的参数？",L"保存模板",MB_YESNO|MB_ICONQUESTION)!=IDYES)return 0;if(!self->storeDrawingTemplate(name,d))throw std::runtime_error("无法保存模板，请检查名称或文件权限。");self->fillDrawingStyles();self->customStyles=self->drawing->templates();auto combo=GetDlgItem(h,916);::SendMessageW(combo,CB_RESETCONTENT,0,0);for(const auto& x:journalStyles())::SendMessageW(combo,CB_ADDSTRING,0,(LPARAM)x.name);for(const auto& x:self->customStyles)::SendMessageW(combo,CB_ADDSTRING,0,(LPARAM)x.preset.c_str());::SendMessageW(combo,CB_SETCURSEL,::SendMessageW(combo,CB_FINDSTRINGEXACT,WPARAM(-1),(LPARAM)name.c_str()),0);self->dirty[0]=true;self->set(1010,L"自定义模板 · 所有参数均可独立修改");self->set(802,L"模板已另存；点击“保存设置”应用当前参数。");EnableWindow(GetDlgItem(h,1007),TRUE);}catch(const std::exception& e){self->set(802,W(e.what()));}return 0;}
            if(id==1007&&event==BN_CLICKED){if(!self->silent&&studio_i18n::messageBox(h,L"删除选中的自定义模板？",L"删除模板",MB_YESNO|MB_ICONQUESTION)!=IDYES)return 0;if(self->eraseDrawingTemplate(self->text(916))){self->fillDrawingStyles();::SendDlgItemMessageW(h,916,CB_SETCURSEL,0,0);self->chooseDrawingStyle(0);self->set(802,L"自定义模板已删除，内置模板保留。");}return 0;}
            if(self->loading)return 0;
            if(id==917&&event==BN_CLICKED){self->completionDirty=true;if(GetDlgItem(h,969))CheckDlgButton(h,969,IsDlgButtonChecked(h,917));self->updateFooterState();return 0;}
            if((id==kAuto&&event==BN_CLICKED)||((id==kMinutes||id==kCount||id==kMb||id==kDays)&&event==EN_CHANGE)){self->recoveryDirty=true;self->updateFooterState();if(id==kMinutes){self->discardPage(kRecovery);InvalidateRect(h,nullptr,FALSE);}}
            int g=group(id);if(g>=0&&g<5&&(event==EN_CHANGE||event==CBN_EDITCHANGE||event==CBN_SELCHANGE||event==BN_CLICKED)){self->dirty[g]=true;self->updateFooterState();if(g==0||g==2)self->invalidateActivePreview();}
            if(id==916&&event==CBN_SELCHANGE){self->chooseDrawingStyle(int(::SendDlgItemMessageW(h,916,CB_GETCURSEL,0,0)));return 0;}
            if(group(id)==0&&(event==EN_CHANGE||event==CBN_EDITCHANGE||((id==914||id==1008)&&event==CBN_SELCHANGE))&&id!=916){::SendDlgItemMessageW(h,916,CB_SETCURSEL,WPARAM(-1),0);self->set(1010,L"自定义参数 · 点击“另存为模板”保存为可复用模板");self->invalidateActivePreview();}

            if((id==940||id==941)&&event==CBN_SELCHANGE){int index=int(studio_i18n::sendDlgItemMessage(h,940,CB_GETCURSEL,0,0)),orientation=int(studio_i18n::sendDlgItemMessage(h,941,CB_GETCURSEL,0,0));double sizes[][2]={{210,297},{297,420},{148,210},{176,250},{215.9,279.4},{215.9,355.6}};
                if(index>=0&&index<6){self->set(942,number(sizes[index][orientation?1:0]));self->set(943,number(sizes[index][orientation?0:1]));}else{double width,height;if(DrawingSettings::parse(self->text(942).c_str(),25.4,5080,&width)&&DrawingSettings::parse(self->text(943).c_str(),25.4,5080,&height)&&(orientation==1)!=(width>height)){self->set(942,number(height));self->set(943,number(width));}}self->invalidateActivePreview();InvalidateRect(h,nullptr,FALSE);}
            return 0;}
        case WM_TIMER:
            if(w==2){KillTimer(h,2);self->fillCompletion();}
            else if(w==kPreviewTimer){
                KillTimer(h,kPreviewTimer);self->previewPending=false;
                if(self->category==0&&IsWindowVisible(h)&&self->drawing){
                    DrawingSettings draft=*self->drawing;
                    try{draft=self->drawingDraft();}catch(...){}
                    self->drawingPreview.update(draft);
                    if(self->pagePaint[0]&&!IsRectEmpty(&self->drawingPreviewRect)){
                        HDC screen=GetDC(h),mem=screen?CreateCompatibleDC(screen):nullptr;
                        if(mem){
                            auto old=SelectObject(mem,self->pagePaint[0]);
                            UINT dpi=GetDpiForWindow(h);
                            RECT dst=self->drawingPreviewRect;
                            OffsetRect(&dst,0,MulDiv(self->scrollY,dpi,96));
                            self->drawingPreview.draw(mem,dst,dpi/96.f,draft,settings_visuals::currentPalette(),false);
                            SelectObject(mem,old);DeleteDC(mem);
                        }else self->discardPage(0);
                        if(screen)ReleaseDC(h,screen);
                    }else self->discardPage(0);
                    if(!IsRectEmpty(&self->drawingPreviewRect))InvalidateRect(h,&self->drawingPreviewRect,FALSE);
                }
            }
            else self->poll();
            return 0;
        case WM_CLOSE:KillTimer(h,2);KillTimer(h,kPreviewTimer);self->previewPending=false;ShowWindow(h,SW_HIDE);return 0;
        case WM_DESTROY:for(auto& page:self->pageControls)page.clear();for(auto& f:self->pageCreated)f=false;for(auto& f:self->pageNeedsRelayout)f=false;KillTimer(h,1);KillTimer(h,2);KillTimer(h,kPreviewTimer);self->previewPending=false;self->hwnd=0;return 0;
        case WM_ERASEBKGND:{
            RECT r;GetClientRect(h,&r);
            if(w&&r.right>0&&r.bottom>0&&(self->paintWidth!=r.right||self->paintHeight!=r.bottom||self->category<0||self->category>=kCategories||!self->pagePaint[self->category])){
                HDC dc=reinterpret_cast<HDC>(w);
                SetDCBrushColor(dc,studio_ui::nativeColor(settings_visuals::currentPalette().shellBg));
                FillRect(dc,&r,HBRUSH(GetStockObject(DC_BRUSH)));
            }
            return 1;
        }
        case WM_PAINT:self->paint();return 0;
        case WM_DRAWITEM:{auto item=(DRAWITEMSTRUCT*)l;return self->paintButton(item);}
        case WM_CTLCOLOREDIT:{
            if(settings_visuals::isHighContrast())return DefWindowProcW(h,m,w,l);
            auto p=settings_visuals::currentPalette();
            SetBkColor((HDC)w,studio_ui::nativeColor(p.cardBg));
            SetTextColor((HDC)w,RGB(p.ink.GetR(),p.ink.GetG(),p.ink.GetB()));
            SetDCBrushColor((HDC)w,GetBkColor((HDC)w));return (LRESULT)GetStockObject(DC_BRUSH);
        }
        case WM_CTLCOLORSTATIC:case WM_CTLCOLORBTN:{
            if(settings_visuals::isHighContrast())return DefWindowProcW(h,m,w,l);
            auto p=settings_visuals::currentPalette();
            HWND ctl=reinterpret_cast<HWND>(l);
            int ctlId=GetDlgCtrlID(ctl);
            wchar_t cls[32]={};if(ctl)GetClassNameW(ctl,cls,32);
            if(_wcsicmp(cls,L"Edit")==0){
                if(!self->readOnlyInputBrush)self->readOnlyInputBrush=CreateSolidBrush(RGB(p.inputReadOnlyBg.GetR(),p.inputReadOnlyBg.GetG(),p.inputReadOnlyBg.GetB()));
                SetBkColor((HDC)w,RGB(p.inputReadOnlyBg.GetR(),p.inputReadOnlyBg.GetG(),p.inputReadOnlyBg.GetB()));
                SetTextColor((HDC)w,IsWindowEnabled(ctl)?RGB(p.ink.GetR(),p.ink.GetG(),p.ink.GetB()):RGB(p.muted.GetR(),p.muted.GetG(),p.muted.GetB()));
                return (LRESULT)(self->readOnlyInputBrush?self->readOnlyInputBrush:GetStockObject(WHITE_BRUSH));
            }
            if(ctlId==981){
                if(!self->shellBrush)self->shellBrush=CreateSolidBrush(RGB(p.shellBg.GetR(),p.shellBg.GetG(),p.shellBg.GetB()));
                SetBkColor((HDC)w,RGB(p.shellBg.GetR(),p.shellBg.GetG(),p.shellBg.GetB()));
                SetTextColor((HDC)w,RGB(p.muted.GetR(),p.muted.GetG(),p.muted.GetB()));
                return (LRESULT)(self->shellBrush?self->shellBrush:GetStockObject(WHITE_BRUSH));
            }
            SetBkColor((HDC)w,studio_ui::nativeColor(p.cardBg));
            SetTextColor((HDC)w,ctlId==kCurrentVersion?RGB(p.ink.GetR(),p.ink.GetG(),p.ink.GetB()):RGB(p.muted.GetR(),p.muted.GetG(),p.muted.GetB()));
            SetDCBrushColor((HDC)w,GetBkColor((HDC)w));return (LRESULT)GetStockObject(DC_BRUSH);
        }
        }return DefWindowProcW(h,m,w,l);
    }
    void updateFont(bool redraw=true){
        auto next=studio_ui::font(hwnd);
        if(!next)return;
        clearCompletionFonts();auto old=font;font=next;
        for(auto control=GetWindow(hwnd,GW_CHILD);control;control=GetWindow(control,GW_HWNDNEXT))
            studio_i18n::sendMessage(control,WM_SETFONT,(WPARAM)font,redraw?TRUE:FALSE);
        if(auto list=GetDlgItem(hwnd,kMenuList)){
            // The list owns the current image list. Its height sets the report row pitch.
            auto spacer=ImageList_Create(1,MulDiv(29,GetDpiForWindow(list),96),ILC_COLOR32,0,1);
            if(spacer){auto previous=ListView_SetImageList(list,spacer,LVSIL_SMALL);if(previous)ImageList_Destroy(previous);}
        }
        if(old)DeleteObject(old);
    }
    HWND createChild(const wchar_t* cls,const wchar_t* title,int id,DWORD style=0){
        auto inst=GetModuleHandleW(nullptr);
        auto control=studio_i18n::createWindowEx(0,cls,title,WS_CHILD|WS_CLIPSIBLINGS|style,0,0,1,1,hwnd,(HMENU)(INT_PTR)id,inst,nullptr);
        if(control&&_wcsicmp(cls,L"BUTTON")==0&&(style&BS_TYPEMASK)==BS_AUTOCHECKBOX)SetWindowSubclass(control,checkboxPaint,0x424,0);
        if(control&&_wcsicmp(cls,L"COMBOBOX")==0)settings_visuals::styleRoundedCombo(control);
        int page=group(id);
        if(control&&page>=0)pageControls[page].push_back(control);
        if(id==914||id==1008||id==916||id==923||id==961||id==974||id==980)studio_i18n::protect(control);
        if(title&&*title&&wcscmp(cls,L"EDIT")!=0&&wcscmp(cls,L"COMBOBOX")!=0)captions[id]=title;
        return control;
    }
    HWND createButton(const wchar_t* title,int id){
        auto c=createChild(L"BUTTON",title,id,WS_TABSTOP|BS_OWNERDRAW);
        SetWindowSubclass(c,buttonSurface,0x423,reinterpret_cast<DWORD_PTR>(this));
        return c;
    }
    HWND createEdit(const wchar_t* title,int id,DWORD style=0){
        bool multi=(style&ES_MULTILINE)!=0;
        auto c=createChild(L"EDIT",title,id,WS_TABSTOP|(multi?0:ES_AUTOHSCROLL)|style);
        settings_visuals::styleRoundedFrame(c,!multi,true);
        if(multi)::SendMessageW(c,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,MAKELPARAM(8,8));
        return c;
    }
    void styleLazyPageControls(int page){
        const bool rtl=studio_i18n::rtl();
        const bool dialogReady=GetPropW(hwnd,L"MoleculeStudioDialogReady")!=nullptr;
        for(HWND c:pageControls[page]){
            if(font)studio_i18n::sendMessage(c,WM_SETFONT,(WPARAM)font,FALSE);
            if(rtl&&captions.count(GetDlgCtrlID(c))){
                auto ex=GetWindowLongPtrW(c,GWL_EXSTYLE);
                SetWindowLongPtrW(c,GWL_EXSTYLE,ex|WS_EX_RTLREADING);
            }
            if(dialogReady){
                auto cls=studio_i18n::className(c);
                if(cls==L"ComboBox"){
                    studio_ui::themeScrollFrame(c);
                    if(GetWindow(c,GW_CHILD))SetWindowSubclass(c,studio_ui::dialogPaint,0x66b,0);
                }else if(cls==L"Edit"){
                    SetWindowSubclass(c,studio_ui::cuePaint,0x66d,0);
                    studio_ui::themeScrollFrame(c);
                }else if(cls==L"SysListView32"){
                    studio_ui::themeScrollFrame(c);
                    if(GetWindow(c,GW_CHILD))SetWindowSubclass(c,studio_ui::dialogPaint,0x66b,0);
                    SetWindowSubclass(c,studio_ui::listChrome,0x66c,0);
                    auto theme=studio_ui::dialogPalette();
                    SendMessageW(c,LVM_SETBKCOLOR,0,studio_ui::nativeColor(theme.panel));
                    SendMessageW(c,LVM_SETTEXTBKCOLOR,0,studio_ui::nativeColor(theme.panel));
                    SendMessageW(c,LVM_SETTEXTCOLOR,0,studio_ui::nativeColor(studio_ui::dialogInk()));
                }else if(cls==L"Button"){
                    int kind=GetWindowLongW(c,GWL_STYLE)&BS_TYPEMASK;
                    if(kind==BS_AUTOCHECKBOX||kind==BS_CHECKBOX){
                        using ThemeFn=HRESULT(WINAPI*)(HWND,LPCWSTR,LPCWSTR);
                        static auto setTheme=(ThemeFn)GetProcAddress(LoadLibraryW(L"uxtheme.dll"),"SetWindowTheme");
                        if(setTheme)setTheme(c,studio_ui::night()?L"":nullptr,studio_ui::night()?L"":nullptr);
                    }
                }
            }
        }
        if(page==kContext){
            if(auto list=GetDlgItem(hwnd,kMenuList)){
                auto spacer=ImageList_Create(1,MulDiv(29,GetDpiForWindow(list),96),ILC_COLOR32,0,1);
                if(spacer){auto previous=ListView_SetImageList(list,spacer,LVSIL_SMALL);if(previous)ImageList_Destroy(previous);}
            }
        }
    }
    bool ensurePageCreated(int page){
        if(groupsOnly||!hwnd||page<0||page>=kCategories||page==kGroups||pageCreated[page])return false;
        bool wasLoading=loading;loading=true;
        auto child=[&](const wchar_t* cls,const wchar_t* title,int id,DWORD style=0){return createChild(cls,title,id,style);};
        auto button=[&](const wchar_t* title,int id){return createButton(title,id);};
        auto edit=[&](const wchar_t* title,int id,DWORD style=0){return createEdit(title,id,style);};
        auto canvasCombo=[&](int i,std::initializer_list<const wchar_t*> names){
            child(L"COMBOBOX",L"",kControlBase+i,WS_TABSTOP|CBS_DROPDOWNLIST|WS_VSCROLL);
            for(auto label:names)studio_i18n::sendDlgItemMessage(hwnd,kControlBase+i,CB_ADDSTRING,0,(LPARAM)label);
        };
        switch(page){
        case 0:
            child(L"COMBOBOX",L"",916,WS_TABSTOP|CBS_DROPDOWNLIST|WS_VSCROLL);for(auto& style:journalStyles())studio_i18n::sendDlgItemMessage(hwnd,916,CB_ADDSTRING,0,(LPARAM)style.name);
            child(L"COMBOBOX",L"",914,WS_TABSTOP|CBS_DROPDOWN|CBS_AUTOHSCROLL|WS_VSCROLL);studio_i18n::sendDlgItemMessage(hwnd,914,CB_LIMITTEXT,120,0);for(auto name:{L"Arial",L"Helvetica",L"Times New Roman",L"Calibri",L"Courier New",L"Microsoft YaHei",L"Symbol"})studio_i18n::sendDlgItemMessage(hwnd,914,CB_ADDSTRING,0,(LPARAM)name);
            edit(L"10",915);edit(L"14.40",910);edit(L"0.60",911);edit(L"120",1001);edit(L"18",1002);edit(L"2",1003);edit(L"1.6",1004);edit(L"2.5",1005);
            button(L"另存为模板…",1006);button(L"删除模板",1007);child(L"STATIC",L"",1010);
            child(L"COMBOBOX",L"",1008,WS_TABSTOP|CBS_DROPDOWN|CBS_AUTOHSCROLL|WS_VSCROLL);studio_i18n::sendDlgItemMessage(hwnd,1008,CB_LIMITTEXT,120,0);for(auto name:{L"Arial",L"Helvetica",L"Times New Roman",L"Calibri",L"Courier New"})::SendDlgItemMessageW(hwnd,1008,CB_ADDSTRING,0,(LPARAM)name);
            edit(L"10",1009);child(L"BUTTON",L"同时应用到当前文档的默认格式",912,WS_TABSTOP|BS_AUTOCHECKBOX);button(L"恢复默认值",913);
            for(int uid:{910,911,915,1003,1004,1005,1009})settings_visuals::setInputUnit(GetDlgItem(hwnd,uid),L"pt",true);
            settings_visuals::setInputUnit(GetDlgItem(hwnd,1001),L"°",true);
            settings_visuals::setInputUnit(GetDlgItem(hwnd,1002),L"%",true);
            child(L"BUTTON",L"自动补齐基团大小写和连字符（如 tbu → t-Bu）",917,WS_TABSTOP|BS_AUTOCHECKBOX);
            break;
        case 1:
            edit(L"https://api.deepseek.com",920);edit(L"",921,ES_PASSWORD);studio_i18n::sendDlgItemMessage(hwnd,921,EM_SETLIMITTEXT,512,0);
            child(L"BUTTON",L"在这台电脑记住密钥（Windows 加密保存）",922,WS_TABSTOP|BS_AUTOCHECKBOX);
            child(L"COMBOBOX",L"",923,WS_TABSTOP|CBS_DROPDOWN|CBS_AUTOHSCROLL|WS_VSCROLL);studio_i18n::sendDlgItemMessage(hwnd,923,CB_LIMITTEXT,120,0);
            button(L"获取模型",924);button(L"测试连接",925);child(L"STATIC",L"尚未测试连接",926);
            button(L"预设提示词",kPresetButton);button(L"另存 AI 绘图 Skill…",927);button(L"复制 MCP 接入提示词，粘贴到自己的 AI",1197);
            child(L"BUTTON",L"Enter 发送，Ctrl+Enter 换行（取消勾选可对调）",kEnter,WS_TABSTOP|BS_AUTOCHECKBOX);
            break;
        case 2:
            child(L"COMBOBOX",L"",940,WS_TABSTOP|CBS_DROPDOWNLIST|WS_VSCROLL);for(auto name:{L"A4",L"A3",L"A5",L"B5 (ISO)",L"US Letter",L"US Legal",L"自定义"})studio_i18n::sendDlgItemMessage(hwnd,940,CB_ADDSTRING,0,(LPARAM)name);
            child(L"COMBOBOX",L"",941,WS_TABSTOP|CBS_DROPDOWNLIST);for(auto name:{L"纵向",L"横向"})studio_i18n::sendDlgItemMessage(hwnd,941,CB_ADDSTRING,0,(LPARAM)name);
            edit(L"210",942);edit(L"297",943);edit(L"1",944);edit(L"1",945);
            settings_visuals::setInputUnit(GetDlgItem(hwnd,942),L"mm",true);
            settings_visuals::setInputUnit(GetDlgItem(hwnd,943),L"mm",true);
            child(L"BUTTON",L"同时设为新建文档的默认页面（宽高与张数）",946,WS_TABSTOP|BS_AUTOCHECKBOX);
            canvasCombo(8,{L"纯色",L"CAD 网格",L"点阵"});
            break;
        case 3:
            edit(L"",kShortcutSearch);
            SendDlgItemMessageW(hwnd,kShortcutSearch,EM_SETCUEBANNER,TRUE,(LPARAM)studio_i18n::tr(L"搜索快捷键").c_str());
            button(L"编辑快捷键…",930);
            {auto shortcutList=edit(L"",931,ES_MULTILINE|ES_READONLY|WS_VSCROLL);settings_visuals::styleShortcutTable(shortcutList);}
            child(L"STATIC",L"支持修改、清除与恢复 默认快捷键。",932);
            break;
        case 4:
            edit(L"",950,ES_MULTILINE|ES_AUTOVSCROLL|ES_WANTRETURN|WS_VSCROLL);studio_i18n::sendDlgItemMessage(hwnd,950,EM_SETLIMITTEXT,6000,0);
            button(L"恢复默认预设",951);child(L"STATIC",L"预设提示词",952);
            child(L"STATIC",L"试剂与当量在上，溶剂温度时间在下；保存后从下一次发送起生效。",953);
            break;
        case 5:
            child(L"BUTTON",L"启用基团自动补齐（按下面的清单识别官能团缩写）",969,WS_TABSTOP|BS_AUTOCHECKBOX);
            child(L"BUTTON",L"公式排版：原子数下标、同位素与电荷上标，支持自由基（SO4 → SO₄²⁻）",966,WS_TABSTOP|BS_AUTOCHECKBOX);
            button(L"歧义官能团选择…",988);child(L"STATIC",L"",960);
            {auto list=child(WC_LISTVIEWW,L"",961,LVS_REPORT|LVS_OWNERDATA|LVS_SINGLESEL|LVS_SHOWSELALWAYS|WS_TABSTOP);
             settings_visuals::styleRoundedFrame(list,false);
             studio_i18n::sendMessage(list,LVM_SETEXTENDEDLISTVIEWSTYLE,0,LPARAM(LVS_EX_FULLROWSELECT|LVS_EX_CHECKBOXES|LVS_EX_DOUBLEBUFFER));
             ListView_SetCallbackMask(list,LVIS_STATEIMAGEMASK);SetWindowSubclass(list,completionInput,1,reinterpret_cast<DWORD_PTR>(this));
             const wchar_t* headers[]={L"",L"缩写",L"来源"};const int widths[]={28,300,60};
             for(int i=0;i<3;i++){LVCOLUMNW column={};column.mask=LVCF_TEXT|LVCF_WIDTH;column.cx=widths[i];column.pszText=const_cast<wchar_t*>(headers[i]);studio_i18n::sendMessage(list,LVM_INSERTCOLUMNW,UINT(i),(LPARAM)&column);}}
            edit(L"",968);studio_i18n::sendDlgItemMessage(hwnd,968,EM_SETCUEBANNER,TRUE,(LPARAM)studio_i18n::tr(L"搜索缩写、别名或公式（如 SO4）…").c_str());
            button(L"上标",985);button(L"下标",986);button(L"斜体",987);
            button(L"添加",963);button(L"删除选中",964);button(L"恢复默认",965);child(L"STATIC",L"",967);
            break;
        case 7:
            for(int i=0;i<15;++i){auto lang=button(studio_i18n::name(i),kLang+i);studio_i18n::protect(lang);::SetWindowTextW(lang,studio_i18n::name(i));captions.erase(kLang+i);}
            child(L"STATIC",L"选择语言后立即生效并自动保存。",981);
            break;
        case 8:
            {const auto version=executableVersion();child(L"STATIC",version.c_str(),kCurrentVersion,SS_NOPREFIX);}
            child(L"STATIC",L"商店版本由 Microsoft Store 自动更新，无需手动下载安装包。",983);
            button(L"github.com/chaobada10086/MoleculeStudio",984);
            button(L"Microsoft Store   ·   apps.microsoft.com/detail/9nc68npqh23x",kStorePage);
            button(L"打开简易图文教程",kTutorialButton);
            button(L"商店更新",kCheckUpdates);
            button(L"反馈问题",kFeedback);
            button(L"查看全部",kReleaseNotes);
            break;
        case kSkin:
            canvasCombo(7,{L"纯色",L"CAD 网格",L"点阵"});
            button(L"",kThemeChoose);button(L"",kSkinChoose);
            button(L"重置当前皮肤",kSkinReset);button(L"恢复默认配色",kSkinDefaults);
            break;
        case kRecovery:
            child(L"BUTTON",L"启用自动保存",kAuto,WS_TABSTOP|BS_AUTOCHECKBOX);
            for(int id:{kMinutes,kCount,kMb,kDays})edit(L"",id,ES_NUMBER);
            settings_visuals::setInputUnit(GetDlgItem(hwnd,kMinutes),L"min",true);
            settings_visuals::setInputUnit(GetDlgItem(hwnd,kMb),L"MB",true);
            settings_visuals::setInputUnit(GetDlgItem(hwnd,kDays),L"d",true);
            child(L"COMBOBOX",L"",kAge,WS_TABSTOP|CBS_DROPDOWNLIST);
            for(auto name:{L"无限制",L"一年",L"一个月（30天）",L"一星期",L"一天",L"自定义"})studio_i18n::sendDlgItemMessage(hwnd,kAge,CB_ADDSTRING,0,(LPARAM)name);
            button(L"打开自动保存文件夹",kFolder);
            break;
        case kContext:
            {auto list=child(WC_LISTVIEWW,L"",kMenuList,WS_TABSTOP|LVS_REPORT|LVS_SINGLESEL|LVS_SHOWSELALWAYS|LVS_NOSORTHEADER);
             settings_visuals::styleRoundedFrame(list,false);
             SetWindowSubclass(list,menuListProc,kMenuList,reinterpret_cast<DWORD_PTR>(this));
             ListView_SetExtendedListViewStyle(list,LVS_EX_CHECKBOXES|LVS_EX_FULLROWSELECT|LVS_EX_DOUBLEBUFFER);
             const wchar_t* columns[]={L"分类与命令",L"已启用",L"右键菜单样式"};
             for(int i=0;i<3;++i){
                 LVCOLUMNW column={};column.mask=LVCF_TEXT|LVCF_WIDTH|LVCF_FMT;column.fmt=i?LVCFMT_CENTER:LVCFMT_LEFT;column.cx=i?140:320;column.pszText=const_cast<wchar_t*>(columns[i]);
                 studio_i18n::sendMessage(list,LVM_INSERTCOLUMNW,i,(LPARAM)&column);
             }}
            break;
        case kHabits:
            canvasCombo(0,{L"默认（滚轮始终缩放）",L"滚轮缩放 · Shift 纵向滚动",L"反向缩放 · Ctrl + 中键平移",
                           L"Alt + 滚轮缩放 · 空格拖动",L"Ctrl + 滚轮缩放 · 中键平移",L"触控板",L"自定义"});
            for(int i=1;i<=4;++i)canvasCombo(i,{L"缩放",L"上下滚动",L"左右滚动",L"不操作"});
            canvasCombo(5,{L"鼠标中键",L"Ctrl + 中键",L"空格 + 左键",L"中键或空格 + 左键",L"Alt + 左键"});
            canvasCombo(6,{L"向上滚动放大",L"向下滚动放大"});
            child(L"COMBOBOX",L"",kCursorStyle,WS_TABSTOP|CBS_DROPDOWNLIST|WS_VSCROLL);
            for(auto label:{L"默认",L"十字光标带方框",L"十字光标"})studio_i18n::sendDlgItemMessage(hwnd,kCursorStyle,CB_ADDSTRING,0,(LPARAM)label);
            child(L"BUTTON",L"方向框选",kCadMarquee,WS_TABSTOP|BS_AUTOCHECKBOX);
            break;
        default:loading=wasLoading;return false;
        }
        pageCreated[page]=true;
        styleLazyPageControls(page);
        populatePage(page);
        if(page==kHabits)ensurePageCreated(kSkin);
        loading=wasLoading;
        return true;
    }
    void show(HWND parent,int initial=0,bool showGroups=false){owner=parent;groupsOnly=showGroups;if(!IsWindow(hwnd)){
        constructing=true;
        WNDCLASSW wc={};wc.lpfnWndProc=proc;wc.hInstance=GetModuleHandleW(0);wc.hCursor=LoadCursorW(0,MAKEINTRESOURCEW(32512));wc.hIcon=LoadIconW(wc.hInstance,MAKEINTRESOURCEW(1));wc.lpszClassName=L"MoleculeStudioSettings";RegisterClassW(&wc);RECT r;GetWindowRect(parent,&r);UINT dpi=GetDpiForWindow(parent);
        MONITORINFO mi={};mi.cbSize=sizeof(mi);GetMonitorInfoW(MonitorFromWindow(parent,MONITOR_DEFAULTTONEAREST),&mi);int width=std::min(MulDiv(groupsOnly?820:960,dpi,96),int(mi.rcWork.right-mi.rcWork.left)-20),height=std::min(MulDiv(groupsOnly?640:700,dpi,96),int(mi.rcWork.bottom-mi.rcWork.top)-20);
        studio_i18n::createWindowEx(WS_EX_CONTROLPARENT,L"MoleculeStudioSettings",groupsOnly?L"自定义官能团":L"Molecule Studio · 设置",WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN|(groupsOnly?0:WS_VSCROLL),mi.rcWork.left+(mi.rcWork.right-mi.rcWork.left-width)/2,mi.rcWork.top+(mi.rcWork.bottom-mi.rcWork.top-height)/2,width,height,parent,nullptr,wc.hInstance,this);
        if(groupsOnly){
            createChild(L"STATIC",L"1  画出完整官能团，用一根单键连接末端 R 原子。\n2  框选整组结构（包括 R），在此输入缩写并保存。\n示例：Ns = 邻硝基苯磺酰基，R 连接硫原子。\nR 是外部连接占位，保存后不会作为真实原子展开。",970);createEdit(L"",971);studio_i18n::sendDlgItemMessage(hwnd,971,EM_SETLIMITTEXT,24,0);studio_i18n::sendDlgItemMessage(hwnd,971,EM_SETCUEBANNER,TRUE,(LPARAM)L"缩写名称，例如 Ns");createButton(L"保存画布选区",972);createButton(L"删除所选定义",973);auto groupList=createChild(L"LISTBOX",L"",974,WS_TABSTOP|WS_VSCROLL|LBS_NOTIFY);settings_visuals::styleRoundedFrame(groupList,false);
            createButton(L"关闭",801);
            createChild(L"STATIC",L"",802);
            for(int id:{801,802,970,971,972,973,974})ShowWindow(GetDlgItem(hwnd,id),SW_SHOWNA);
            SetWindowSubclass(GetDlgItem(hwnd,974),groupListKey,1,reinterpret_cast<DWORD_PTR>(this));
            updateFont();
        }else{
            navTips=CreateWindowExW(WS_EX_TOPMOST,TOOLTIPS_CLASSW,nullptr,WS_POPUP|TTS_ALWAYSTIP|TTS_NOPREFIX,0,0,0,0,hwnd,nullptr,wc.hInstance,nullptr);
            auto navSearch=createEdit(L"",kNavSearch);settings_visuals::setInputOnNavBg(navSearch);ShowWindow(navSearch,SW_SHOW);
            const wchar_t* categories[]={L"绘图样式",L"AI 与 API",L"页面与排版",L"快捷键",L"AI 预设",L"基团补齐",L"自定义官能团",L"语言",L"更新与关于",L"皮肤",L"自动保存",L"右键菜单",L"操作习惯"};
            for(int i=0;i<kCategories;i++){
                if(i==kGroups||i==4)continue;
                auto nav=createButton(categories[i],810+i);ShowWindow(nav,SW_SHOW);
                TOOLINFOW tip={sizeof(TOOLINFOW)};tip.hwnd=hwnd;tip.uId=UINT_PTR(nav);tip.uFlags=TTF_SUBCLASS|TTF_IDISHWND;tip.lpszText=LPSTR_TEXTCALLBACKW;
                SendMessageW(navTips,TTM_ADDTOOLW,0,reinterpret_cast<LPARAM>(&tip));
            }
            createButton(L"保存设置",800);createButton(L"关闭",801);createChild(L"STATIC",L"",802);
            for(int id:{800,801,802})ShowWindow(GetDlgItem(hwnd,id),SW_SHOW);
            updateFont(false);
            SendDlgItemMessageW(hwnd,kNavSearch,EM_SETCUEBANNER,TRUE,(LPARAM)studio_i18n::tr(L"搜索设置…").c_str());
            if(studio_i18n::rtl()){
                for(auto& c:captions){
                    auto control=GetDlgItem(hwnd,c.first);
                    if(control)SetWindowLongPtrW(control,GWL_EXSTYLE,GetWindowLongPtrW(control,GWL_EXSTYLE)|WS_EX_RTLREADING);
                }
            }
            SetTimer(hwnd,1,350,nullptr);
        }
        constructing=false;
        if(groupsOnly)layout();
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
        ShowWindow(hwnd,SW_SHOWNORMAL);RedrawWindow(hwnd,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN|RDW_FRAME);SetForegroundWindow(hwnd);
    }
};

