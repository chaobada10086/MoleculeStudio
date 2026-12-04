// Lock feedback uses the same atom extension as the document mutation guard.
    int unlockFlash=0;
    HWND lockBadge=nullptr;
    bool lockedDrag=false,lockDragNotified=false,lockDragWithBadge=false;
    Vec2 lockedDragStart;
    bool lockedTargets(const std::vector<ObjectRef>& refs,bool moving)const{return studio_lock::lockedTargets(s.doc,refs,moving);}
    bool lockWarningHidden(){return GetPrivateProfileIntW(L"Canvas",L"HideLockedDeleteWarning",0,interfacePath().c_str())!=0;}
    static void positionLockBadge(HWND window,int size){
        POINT pt;GetCursorPos(&pt);MONITORINFO mi={sizeof(mi)};GetMonitorInfoW(MonitorFromPoint(pt,MONITOR_DEFAULTTONEAREST),&mi);
        int x=pt.x+size+12>mi.rcWork.right?pt.x-size-4:pt.x+12;
        int y=pt.y+size+8>mi.rcWork.bottom?pt.y-size-4:pt.y+8;
        RECT bounds;GetWindowRect(window,&bounds);
        if(bounds.left!=x||bounds.top!=y||bounds.right-bounds.left!=size||!IsWindowVisible(window))
            SetWindowPos(window,HWND_TOPMOST,x,y,size,size,SWP_NOACTIVATE|SWP_SHOWWINDOW);
    }
    static LRESULT CALLBACK lockBadgeProc(HWND window,UINT msg,WPARAM wp,LPARAM lp){
        if(msg==WM_NCHITTEST)return HTTRANSPARENT;
        if(msg==WM_TIMER&&wp==1){KillTimer(window,1);KillTimer(window,2);ShowWindow(window,SW_HIDE);return 0;}
        if(msg==WM_TIMER&&wp==2&&IsWindowVisible(window)){RECT bounds;GetWindowRect(window,&bounds);positionLockBadge(window,bounds.right-bounds.left);return 0;}
        if(msg==WM_PAINT){PAINTSTRUCT ps;HDC dc=BeginPaint(window,&ps);RECT r;GetClientRect(window,&r);
            {Graphics g(dc);g.SetSmoothingMode(SmoothingModeAntiAlias);g.Clear(Color(255,255,0,255));
            roundbox(g,RectF(0,0,float(r.right),float(r.bottom)),6,studio_ui::skinColors().strong);
            icon(g,"lock",RectF(2,2,float(r.right)-4,float(r.bottom)-4),Color::White);}
            EndPaint(window,&ps);return 0;}
        return DefWindowProcW(window,msg,wp,lp);
    }
    void showLockBadge(){
        if(!lockBadge){WNDCLASSW cls={};cls.hInstance=GetModuleHandleW(nullptr);cls.lpfnWndProc=lockBadgeProc;cls.lpszClassName=L"MoleculeStudioLockedPointer";RegisterClassW(&cls);
            lockBadge=CreateWindowExW(WS_EX_NOACTIVATE|WS_EX_TRANSPARENT|WS_EX_TOOLWINDOW|WS_EX_LAYERED,cls.lpszClassName,L"",WS_POPUP,0,0,0,0,h,nullptr,cls.hInstance,nullptr);
            if(!lockBadge)return;SetLayeredWindowAttributes(lockBadge,RGB(255,0,255),0,LWA_COLORKEY);}
        positionLockBadge(lockBadge,int(24*scale));SetTimer(lockBadge,1,750,nullptr);SetTimer(lockBadge,2,32,nullptr);
    }
    void lockedMoveFeedback(){status="请先解锁选中的对象";lockDragWithBadge=lockWarningHidden();if(lockDragWithBadge)showLockBadge();invalidate(false);}
    void lockedDeleteFeedback(){
        const wchar_t* warning=L"有被锁定的对象，请解锁之后再删除";
        status=U(warning);ribbonCompact=false;ribbonVisible=true;switchTab(0);
        if(modelPanel.hwnd&&std::none_of(groups.begin(),groups.end(),[](const Group& g){return g.name=="画布";}))
            groups.push_back(Group{"画布",{Button("unlockSelection0","解锁","unlock","@unlockSelection")},{}});
        layout();invalidate();UpdateWindow(h);
        if(lockWarningHidden())showLockBadge();
        else{
            auto title=studio_i18n::tr(L"锁定"),message=studio_i18n::tr(warning),checkbox=studio_i18n::tr(L"以后不再显示");
            TASKDIALOGCONFIG cfg={};cfg.cbSize=sizeof(cfg);cfg.hwndParent=GetAncestor(h,GA_ROOT);cfg.dwFlags=TDF_SIZE_TO_CONTENT;if(studio_i18n::rtl())cfg.dwFlags|=TDF_RTL_LAYOUT;
            auto okay=studio_i18n::tr(L"确定");TASKDIALOG_BUTTON button={IDOK,okay.c_str()};cfg.cButtons=1;cfg.pButtons=&button;cfg.nDefaultButton=IDOK;cfg.pszWindowTitle=title.c_str();cfg.pszContent=message.c_str();cfg.pszVerificationText=checkbox.c_str();cfg.pszMainIcon=TD_INFORMATION_ICON;
            using Prompt=HRESULT(WINAPI*)(const TASKDIALOGCONFIG*,int*,int*,BOOL*);
            auto fn=(Prompt)GetProcAddress(GetModuleHandleW(L"comctl32.dll"),"TaskDialogIndirect");BOOL checked=FALSE;int clicked=0;
            if(!fn||FAILED(fn(&cfg,&clicked,nullptr,&checked)))studio_i18n::messageBox(h,warning,L"锁定",MB_OK);
            if(checked)WritePrivateProfileStringW(L"Canvas",L"HideLockedDeleteWarning",L"1",interfacePath().c_str());
        }
        unlockFlash=4;SetTimer(h,412,220,nullptr);InvalidateRect(h,nullptr,FALSE);
    }
    bool guardLockedDelete(const std::vector<ObjectRef>& refs){if(!lockedTargets(refs,false))return false;lockedDeleteFeedback();return true;}
