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
            for(auto t:{L"自动调节",L"高清优先",L"流畅优先"})studio_i18n::sendDlgItemMessage(h,101,CB_ADDSTRING,0,(LPARAM)t);
            for(auto t:{L"30 FPS",L"45 FPS",L"60 FPS"})studio_i18n::sendDlgItemMessage(h,102,CB_ADDSTRING,0,(LPARAM)t);
            for(auto t:{L"每次询问",L"自动力场优化",L"仅生成三维构象"})studio_i18n::sendDlgItemMessage(h,103,CB_ADDSTRING,0,(LPARAM)t);
            int optimize=GetPrivateProfileIntW(L"Model3D",L"OptimizeOnOpen",0,file.c_str());
            studio_i18n::sendDlgItemMessage(h,101,CB_SETCURSEL,p->qualityMode,0);
            studio_i18n::sendDlgItemMessage(h,102,CB_SETCURSEL,(p->targetRate-30)/15,0);
            studio_i18n::sendDlgItemMessage(h,103,CB_SETCURSEL,optimize==IDYES?1:optimize==IDNO?2:0,0);
            CheckDlgButton(h,104,p->showTiming);
            EnableWindow(GetDlgItem(h,102),p->qualityMode==0);return TRUE;
        }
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
        SolidBrush bg(Color(248,246,248,251));
        if(showingLargeOptimization){
            RectF area(8,8,std::max(1.f,w/scale-16),40);g.FillRectangle(&bg,area);
            elementpalette::Palette::label(g,U(studio_i18n::tr(largeOptimizationNotice())),area,14,Color::Black,true,false);
        }
        if(fast&&showTiming){std::string info=std::to_string(int(displayFps+.5))+" FPS   "+std::to_string(previewWidth)+" × "+std::to_string(previewHeight);
            RectF area(8,h/scale-32,180,25);g.FillRectangle(&bg,area);elementpalette::Palette::label(g,info,area,13,Color::Black,false,false);}
        if(drawing){
            auto state=g.Save();g.ResetTransform();Pen guide(Color(220,0,112,137),2);
            g.DrawLine(&guide,int(anchor.x),int(anchor.y),int(cursor.x),int(cursor.y));g.Restore(state);
        }
        if(boxing){g.ResetTransform();Pen pen(Color(255,12,132,139),2);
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
