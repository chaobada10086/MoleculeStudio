    // The native controls still own keyboard navigation, accessibility and
    // dropdown behaviour. Paint their closed state with the app theme.
    static void modelSurface(Gdiplus::Graphics& g,Gdiplus::RectF r,float radius,
                             Gdiplus::Color fill,Gdiplus::Color stroke,float width=1.f){
        Gdiplus::GraphicsPath path;studio_ui::roundPath(path,r,radius);
        Gdiplus::SolidBrush b(fill);g.FillPath(&b,&path);
        Gdiplus::Pen p(stroke,width);g.DrawPath(&p,&path);
    }
    static LRESULT CALLBACK modelFieldProc(HWND h,UINT m,WPARAM w,LPARAM l,UINT_PTR id,DWORD_PTR flags){
        using namespace Gdiplus;
        if(m==WM_NCDESTROY)RemoveWindowSubclass(h,modelFieldProc,id);
        if(m==WM_PAINT||m==WM_PRINTCLIENT||m==WM_ERASEBKGND){
            HIGHCONTRASTW contrast={sizeof(HIGHCONTRASTW)};
            SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof(contrast),&contrast,0);
            if(contrast.dwFlags&HCF_HIGHCONTRASTON)return DefSubclassProc(h,m,w,l);
        }
        if(m==WM_ERASEBKGND)return 1;
        if(m==WM_PAINT||m==WM_PRINTCLIENT){
            PAINTSTRUCT ps={};HDC dc=m==WM_PAINT?BeginPaint(h,&ps):(HDC)w;
            {
                Graphics g(dc);g.SetSmoothingMode(SmoothingModeAntiAlias);
                g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
                float scale=GetDpiForWindow(h)/96.f;g.ScaleTransform(scale,scale);
                RECT rc;GetClientRect(h,&rc);float width=rc.right/scale,height=rc.bottom/scale;
                const auto& skin=studio_ui::dialogPalette();
                bool hot=studio_ui::pointerOver(h),focus=GetFocus()==h,enabled=IsWindowEnabled(h);
                Color bg=flags&1?skin.panel:skin.frame;
                SolidBrush backing(bg);g.FillRectangle(&backing,RectF(0,0,width,height));
                wchar_t text[256]={};GetWindowTextW(h,text,256);
                if(flags&Swatch){
                    int k=int(SendMessageW(h,CB_GETCURSEL,0,0));
                    if(k>=0&&k<=8)lstrcpynW(text,schemeName(k),256);
                }
                float mid=height*.5f;
                if(flags&2){
                    bool checked=SendMessageW(h,BM_GETCHECK,0,0)==BST_CHECKED;
                    Color track=checked?studio_ui::accent():Color(255,156,171,192);
                    if(focus||hot)modelSurface(g,RectF(1,mid-10,36,20),10,skin.hover,skin.accent);
                    studio_ui::round(g,RectF(3,mid-8,32,16),8,track);
                    SolidBrush dot(Color::White);g.FillEllipse(&dot,checked?21.f:5.f,mid-6,12.f,12.f);
                    studio_ui::label(g,text,RectF(42,0,width-42,height),12.f,studio_ui::dialogInk(),false,false,true);
                }else{
                    bool open=SendMessageW(h,CB_GETDROPPEDSTATE,0,0)!=0;
                    modelSurface(g,RectF(1,1,width-2,height-2),7,enabled?skin.panel:skin.soft,
                                 focus||open?skin.accent:hot?skin.strong:skin.border,focus||open?1.6f:1.f);
                    float left=11;
                    if(flags&4){
                        auto panel=(ModelPanel*)GetWindowLongPtrW(GetParent(h),DWLP_USER);
                        if(panel){
                            int k=int(SendMessageW(h,CB_GETCURSEL,0,0));
                            if(k>=0&&k<=8){
                                auto colors=defaults(panel->style);
                                COLORREF c=k==0?(colors.count(6)?colors[6]:backbone(0)):k==8?panel->modelColor(6):backbone(k);
                                studio_ui::round(g,RectF(10,mid-6,12,12),6,studio_ui::fromColorRef(c));
                                left=28;
                            }
                        }
                    }
                    if(!(flags&8))studio_ui::label(g,text,RectF(left,0,width-left-27,height),12.f,
                                                   enabled?studio_ui::dialogInk():studio_ui::dialogMuted(),false,false,true);
                    Pen arrow(enabled?skin.strong:studio_ui::dialogMuted(),1.5f);
                    float x=width-15;
                    g.DrawLine(&arrow,x-4,mid-2,x,mid+2);g.DrawLine(&arrow,x,mid+2,x+4,mid-2);
                }
            }
            if(m==WM_PAINT)EndPaint(h,&ps);return 0;
        }
        auto result=DefSubclassProc(h,m,w,l);
        if(m==WM_SETFOCUS||m==WM_KILLFOCUS||m==WM_ENABLE||m==WM_SETTEXT||
           m==CB_SETCURSEL||m==CB_SHOWDROPDOWN||m==BM_SETCHECK||m==WM_LBUTTONUP||m==WM_KEYUP)
            InvalidateRect(h,nullptr,FALSE);
        return result;
    }
    enum ModelField { OnCard=1, Toggle=2, Swatch=4, Editable=8 };
    static void modelField(HWND parent,int id,int flags=0){
        HWND h=GetDlgItem(parent,id);if(!h)return;
        if(!(flags&Toggle)){
            int height=MulDiv(26,GetDpiForWindow(h),96);
            SendMessageW(h,CB_SETITEMHEIGHT,WPARAM(-1),height);
            SendMessageW(h,CB_SETITEMHEIGHT,0,height);
        }
        studio_ui::trackButton(h);SetWindowSubclass(h,modelFieldProc,0x3d01,flags);
    }
    static void displayCards(HWND h){
        using namespace Gdiplus;
        PAINTSTRUCT ps;HDC dc=BeginPaint(h,&ps);
        {
            Graphics g(dc);g.SetSmoothingMode(SmoothingModeAntiAlias);
            g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
            float scale=GetDpiForWindow(h)/96.f;g.ScaleTransform(scale,scale);
            const auto& skin=studio_ui::dialogPalette();
            auto card=[&](int y,int bottom,const wchar_t* title){
                RECT r={9,y,275,bottom};MapDialogRect(h,&r);
                RectF area(r.left/scale,r.top/scale,(r.right-r.left)/scale,(r.bottom-r.top)/scale);
                modelSurface(g,area,12,skin.panel,skin.border);
                studio_ui::round(g,RectF(area.X+14,area.Y+13,4,15),2,skin.accent);
                studio_ui::label(g,title,RectF(area.X+26,area.Y+4,area.Width-40,33),14,studio_ui::dialogInk(),true);
            };
            card(8,105,L"视图与性能");card(112,164,L"建模设置");
        }
        EndPaint(h,&ps);
    }
    int qualityMode=0,targetRate=45,interactiveLimit=1440;
    bool showTiming=false;
    double displayFps=0;
    int frameCount=0,previewWidth=0,previewHeight=0;
    using FrameClock=std::chrono::steady_clock;
    FrameClock::time_point lastPresent{};
    HDC bufferDC=nullptr;
    HBITMAP bufferBitmap=nullptr;
    HGDIOBJ previousBitmap=nullptr;
    int bufferWidth=0,bufferHeight=0;

    double previewLimit()const{
        if(qualityMode==1)return 2160.;
        if(qualityMode==2)return 960.;
        return interactiveLimit;
    }
    void loadDisplaySettings(){
        auto path=apppaths::dataFile(L"interface.ini");
        qualityMode=GetPrivateProfileIntW(L"Model3D",L"PreviewQuality",0,path.c_str());
        targetRate=GetPrivateProfileIntW(L"Model3D",L"TargetRate",45,path.c_str());
        if(targetRate!=30&&targetRate!=60)targetRate=45;
        showTiming=GetPrivateProfileIntW(L"Model3D",L"ShowFPS",0,path.c_str())!=0;
    }
    static INT_PTR CALLBACK displayDialog(HWND h,UINT msg,WPARAM w,LPARAM l){
        auto p=(ModelPanel*)GetWindowLongPtrW(h,DWLP_USER);
        auto file=apppaths::dataFile(L"interface.ini");
        if(msg==WM_INITDIALOG){
            p=(ModelPanel*)l;SetWindowLongPtrW(h,DWLP_USER,l);
            for(int id:{IDOK,IDCANCEL})studio_ui::styleNativeButton(GetDlgItem(h,id));
            for(auto t:{L"自动调节",L"高清优先",L"流畅优先"})studio_i18n::sendDlgItemMessage(h,101,CB_ADDSTRING,0,(LPARAM)t);
            for(auto t:{L"30 FPS",L"45 FPS",L"60 FPS"})studio_i18n::sendDlgItemMessage(h,102,CB_ADDSTRING,0,(LPARAM)t);
            for(auto t:{L"每次询问",L"自动力场优化",L"仅生成三维构象"})studio_i18n::sendDlgItemMessage(h,103,CB_ADDSTRING,0,(LPARAM)t);
            int optimize=GetPrivateProfileIntW(L"Model3D",L"OptimizeOnOpen",0,file.c_str());
            studio_i18n::sendDlgItemMessage(h,101,CB_SETCURSEL,p->qualityMode,0);
            studio_i18n::sendDlgItemMessage(h,102,CB_SETCURSEL,(p->targetRate-30)/15,0);
            studio_i18n::sendDlgItemMessage(h,103,CB_SETCURSEL,optimize==IDYES?1:optimize==IDNO?2:0,0);
            for(int id:{101,102,103})modelField(h,id,OnCard);
            modelField(h,104,OnCard|Toggle);
            CheckDlgButton(h,104,p->showTiming);
            EnableWindow(GetDlgItem(h,102),p->qualityMode==0);return TRUE;
        }
        if(msg==WM_PAINT){displayCards(h);return TRUE;}
        if(msg==WM_CTLCOLORDLG||msg==WM_CTLCOLORSTATIC||msg==WM_CTLCOLORBTN){
            auto dc=(HDC)w;SetBkMode(dc,TRANSPARENT);SetTextColor(dc,studio_ui::nativeColor(studio_ui::dialogInk()));
            SetDCBrushColor(dc,msg==WM_CTLCOLORDLG?studio_ui::nativeColor(studio_ui::dialogPalette().frame):studio_ui::nativeColor(studio_ui::dialogPalette().panel));return (INT_PTR)GetStockObject(DC_BRUSH);
        }
        if(msg==WM_COMMAND&&HIWORD(w)==CBN_CLOSEUP)InvalidateRect((HWND)l,nullptr,FALSE);
        if(msg==WM_COMMAND&&LOWORD(w)==101&&HIWORD(w)==CBN_SELCHANGE){
            EnableWindow(GetDlgItem(h,102),studio_i18n::sendDlgItemMessage(h,101,CB_GETCURSEL,0,0)==0);return TRUE;
        }
        if(msg==WM_COMMAND&&LOWORD(w)==IDOK){
            p->qualityMode=int(studio_i18n::sendDlgItemMessage(h,101,CB_GETCURSEL,0,0));
            p->targetRate=30+15*int(studio_i18n::sendDlgItemMessage(h,102,CB_GETCURSEL,0,0));
            int opt=int(studio_i18n::sendDlgItemMessage(h,103,CB_GETCURSEL,0,0));
            p->showTiming=IsDlgButtonChecked(h,104)==BST_CHECKED;p->interactiveLimit=1440;
            auto put=[&](const wchar_t* key,int v){return WritePrivateProfileStringW(L"Model3D",key,std::to_wstring(v).c_str(),file.c_str());};
            if(!(put(L"PreviewQuality",p->qualityMode)&&put(L"TargetRate",p->targetRate)&&put(L"ShowFPS",p->showTiming)&&put(L"OptimizeOnOpen",opt==1?IDYES:opt==2?IDNO:0))){
                studio_i18n::messageBox(h,L"保存设置失败，请检查设置目录。",L"3D 设置",MB_OK);return TRUE;}
            InvalidateRect(p->hwnd,nullptr,FALSE);EndDialog(h,IDOK);return TRUE;
        }
        if(msg==WM_CLOSE||(msg==WM_COMMAND&&LOWORD(w)==IDCANCEL)){EndDialog(h,IDCANCEL);return TRUE;}return FALSE;
    }
    void displaySettings(){DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(896),GetAncestor(hwnd,GA_ROOT),displayDialog,(LPARAM)this);}
    bool overSwitch(int width,POINT point)const{
        double dpi=GetDpiForWindow(hwnd)/96.;
        return point.x>=width-169*dpi&&point.x<=width-7*dpi&&point.y>=6*dpi&&point.y<=50*dpi;
    }
    void displayOverlay(HDC dc,int w,int h){
        using namespace Gdiplus;
        Graphics g(dc);g.SetSmoothingMode(SmoothingModeAntiAlias);
        float scale=GetDpiForWindow(hwnd)/96.f;
        g.ScaleTransform(scale,scale);float x=w/scale-169;
        SolidBrush bg(studio_ui::dialogPalette().soft);
        if(showingLargeOptimization){
            RectF area(8,8,std::max(1.f,w/scale-16),40);g.FillRectangle(&bg,area);
            elementpalette::Palette::label(g,U(studio_i18n::tr(largeOptimizationNotice())),area,14,Color::Black,true,false);
        }
        if(fast&&showTiming){std::string info=std::to_string(int(displayFps+.5))+" FPS   "+std::to_string(previewWidth)+" × "+std::to_string(previewHeight);
            RectF area(12,h/scale-40,184,28);studio_ui::round(g,area,7,studio_ui::dialogPalette().hover);elementpalette::Palette::label(g,info,area,12,studio_ui::dialogPalette().strong,true,false);}
        if(drawing){
            auto state=g.Save();g.ResetTransform();Pen guide(studio_ui::accent(),2);
            g.DrawLine(&guide,int(anchor.x),int(anchor.y),int(cursor.x),int(cursor.y));g.Restore(state);
        }
        if(boxing){g.ResetTransform();Pen pen(studio_ui::accent(),1.6f);pen.SetDashStyle(DashStyleDash);
            g.DrawRectangle(&pen,int(std::min(cursor.x,anchor.x)),int(std::min(cursor.y,anchor.y)),int(abs(cursor.x-anchor.x)),int(abs(cursor.y-anchor.y)));}
    }
    void releaseBuffer(){
        if(bufferDC){SelectObject(bufferDC,previousBitmap);DeleteObject(bufferBitmap);DeleteDC(bufferDC);}
        bufferDC=nullptr;bufferBitmap=nullptr;
    }
    void present(HDC dc,int w,int h){
        if(w<=0||h<=0)return;
        if(!bufferDC||w!=bufferWidth||h!=bufferHeight){
            releaseBuffer();auto mem=CreateCompatibleDC(dc);auto bmp=CreateCompatibleBitmap(dc,w,h);
            if(!mem||!bmp){if(mem)DeleteDC(mem);if(bmp)DeleteObject(bmp);paint(dc,w,h);return;}
            bufferDC=mem;bufferBitmap=bmp;previousBitmap=SelectObject(mem,bmp);bufferWidth=w;bufferHeight=h;
        }
        auto start=FrameClock::now();paint(bufferDC,w,h);
        BitBlt(dc,0,0,w,h,bufferDC,0,0,SRCCOPY);
        if(!fast){lastPresent={};frameCount=0;return;}
        GdiFlush();auto end=FrameClock::now();
        double ms=std::chrono::duration<double,std::milli>(end-start).count();
        double interval=std::chrono::duration<double,std::milli>(end-lastPresent).count();lastPresent=end;
        if(interval>0&&interval<200)displayFps=frameCount?.82*displayFps+.18*(1000/interval):1000/interval;
        previewWidth=draft.width;previewHeight=draft.height;
        if(++frameCount%6||qualityMode!=0)return;
        double budget=1000./targetRate;
        if(ms>budget*.92)interactiveLimit=std::max(640,int(interactiveLimit*.84));
        else if(ms<budget*.60)interactiveLimit=std::min(2160,int(interactiveLimit*1.12));
    }
