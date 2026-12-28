// Included in App. The notification is owned by the editor and never takes focus.
    HWND copyNotice=nullptr;
    static LRESULT CALLBACK copyNoticeProc(HWND window,UINT msg,WPARAM wp,LPARAM lp){
        if(msg==WM_NCHITTEST)return HTTRANSPARENT;
        if(msg==WM_MOUSEACTIVATE)return MA_NOACTIVATE;
        if(msg==WM_TIMER&&wp==1){
            KillTimer(window,1);
            ShowWindow(window,SW_HIDE);
            return 0;
        }
        if(msg==WM_PAINT||msg==WM_PRINTCLIENT){
            PAINTSTRUCT ps={};
            HDC dc=msg==WM_PAINT?BeginPaint(window,&ps):reinterpret_cast<HDC>(wp);
            RECT bounds;GetClientRect(window,&bounds);
            float dpi=GetDpiForWindow(window)/96.f;
            {
                Graphics g(dc);g.SetSmoothingMode(SmoothingModeAntiAlias);
                g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
                g.ScaleTransform(dpi,dpi);
                float width=bounds.right/dpi,height=bounds.bottom/dpi;
                auto palette=studio_ui::dialogPalette();
                g.Clear(palette.frame);
                studio_ui::round(g,RectF(0,0,width,height),9,palette.border);
                studio_ui::round(g,RectF(1,1,width-2,height-2),8,palette.panel);
                float cy=height*.5f;
                SolidBrush green(Color(255,18,128,79));g.FillEllipse(&green,10.f,cy-8,16.f,16.f);
                PointF tick[]={{14,cy},{17,cy+3},{22,cy-3}};
                Pen stroke(Color::White,1.8f);stroke.SetLineJoin(LineJoinRound);stroke.SetLineCap(LineCapRound,LineCapRound,DashCapRound);
                g.DrawLines(&stroke,tick,3);
                studio_ui::label(g,L"已复制到剪贴板",RectF(32,0,width-40,height),13,studio_ui::dialogInk());
            }
            if(msg==WM_PAINT)EndPaint(window,&ps);
            return 0;
        }
        return DefWindowProcW(window,msg,wp,lp);
    }
    void showCopyNotice(){
        POINT cursor={};if(!GetCursorPos(&cursor))return;
        if(!copyNotice){
            WNDCLASSW cls={};cls.hInstance=GetModuleHandleW(nullptr);cls.lpfnWndProc=copyNoticeProc;
            cls.lpszClassName=L"MoleculeStudioCopyNotice";RegisterClassW(&cls);
            copyNotice=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE|WS_EX_LAYERED|WS_EX_TRANSPARENT,cls.lpszClassName,L"",
                WS_POPUP,cursor.x,cursor.y,1,1,h,nullptr,cls.hInstance,nullptr);
            if(!copyNotice)return;
            SetLayeredWindowAttributes(copyNotice,0,255,LWA_ALPHA);
        }
        MONITORINFO monitor={sizeof(monitor)};
        if(!GetMonitorInfoW(MonitorFromPoint(cursor,MONITOR_DEFAULTTONEAREST),&monitor))return;
        // Reposition before measuring so a second monitor uses its own DPI.
        SetWindowPos(copyNotice,nullptr,cursor.x,cursor.y,1,1,SWP_NOACTIVATE|SWP_NOZORDER|SWP_NOREDRAW);
        auto dpi=GetDpiForWindow(copyNotice);
        auto px=[dpi](int value){return MulDiv(value,dpi,96);};
        auto message=studio_i18n::tr(L"已复制到剪贴板");
        RectF textBounds;
        {Graphics g(copyNotice);g.MeasureString(message.c_str(),int(message.size()),studio_ui::cachedFont(13,false),PointF(),&textBounds);}
        int width=px(44+int(std::ceil(textBounds.Width))),height=px(34),gap=px(14);
        auto& area=monitor.rcWork;
        int x=cursor.x+gap+width<=area.right?cursor.x+gap:cursor.x-gap-width;
        int y=cursor.y+gap+height<=area.bottom?cursor.y+gap:cursor.y-gap-height;
        auto region=CreateRoundRectRgn(0,0,width+1,height+1,px(18),px(18));
        if(region&&!SetWindowRgn(copyNotice,region,FALSE))DeleteObject(region);
        SetWindowTextW(copyNotice,message.c_str());
        SetWindowPos(copyNotice,HWND_TOPMOST,std::max(x,int(area.left)),std::max(y,int(area.top)),width,height,SWP_NOACTIVATE|SWP_SHOWWINDOW);
        InvalidateRect(copyNotice,nullptr,FALSE);UpdateWindow(copyNotice);
        if(!SetTimer(copyNotice,1,1600,nullptr))ShowWindow(copyNotice,SW_HIDE);
    }
