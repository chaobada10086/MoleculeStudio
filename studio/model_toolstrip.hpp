    HWND viewBar=nullptr,viewTip=nullptr;
    std::function<void(const Button&)> viewCommand;
    std::vector<std::wstring> viewHints;
    static const std::vector<Button>& viewTools(){
        static const std::vector<Button> buttons={
            Button("modelRotate","旋转","rotate","@modelRotate"),
            Button("modelPan","平移","move","@modelPan"),
            Button("modelFit","适合窗口","modelFit","@modelFit"),
            Button("modelBox","框选","modelBox","@modelBox")};
        return buttons;
    }
    bool modelSelected(const Button& b)const{
        if(b.cmd=="@modelNumeric")return editor&&b.arg==mode;
        return b.cmd=="@"+interaction;
    }
    static LRESULT CALLBACK viewButtonProc(HWND window,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR,DWORD_PTR){
        if(msg==WM_MOUSEMOVE){TRACKMOUSEEVENT track={sizeof(track),TME_LEAVE,window,0};TrackMouseEvent(&track);InvalidateRect(window,nullptr,FALSE);}
        if(msg==WM_MOUSELEAVE)InvalidateRect(window,nullptr,FALSE);
        return DefSubclassProc(window,msg,wp,lp);
    }
    static LRESULT CALLBACK viewBarProc(HWND window,UINT msg,WPARAM wp,LPARAM lp){
        if(msg==WM_NCCREATE)SetWindowLongPtrW(window,GWLP_USERDATA,LONG_PTR(((CREATESTRUCTW*)lp)->lpCreateParams));
        auto self=(ModelPanel*)GetWindowLongPtrW(window,GWLP_USERDATA);if(!self)return DefWindowProcW(window,msg,wp,lp);
        if(msg==WM_PAINT){PAINTSTRUCT ps;HDC dc=BeginPaint(window,&ps);RECT r;GetClientRect(window,&r);SetDCBrushColor(dc,studio_ui::nativeColor(studio_ui::dialogPalette().panel));FillRect(dc,&r,(HBRUSH)GetStockObject(DC_BRUSH));
            {Graphics g(dc);Pen border(studio_ui::dialogPalette().border);g.DrawLine(&border,int(r.right-1),0,int(r.right-1),int(r.bottom));}EndPaint(window,&ps);return 0;}
        if(msg==WM_SIZE){int width=int(LOWORD(lp)),gap=std::max(1,width/12),side=std::max(1,width-2*gap);
            int index=0;for(const auto& b:viewTools()){(void)b;MoveWindow(GetDlgItem(window,601+index),gap,gap+index*(side+gap),side,side,TRUE);++index;}return 0;}
        if(msg==WM_DRAWITEM){auto d=(DRAWITEMSTRUCT*)lp;int index=int(d->CtlID)-601;
            if(index<0||size_t(index)>=viewTools().size())return FALSE;
            const auto& b=viewTools()[index];bool selected=self->modelSelected(b);
            POINT pointer;GetCursorPos(&pointer);bool hover=WindowFromPoint(pointer)==d->hwndItem;
            auto colors=studio_ui::dialogPalette();Graphics g(d->hDC);g.SetSmoothingMode(SmoothingModeAntiAlias);g.Clear(colors.panel);
            float side=float(d->rcItem.right),glyph=side*.64f;
            if(hover||selected||(d->itemState&ODS_SELECTED))studio_ui::round(g,RectF(0,0,side,side),side*.18f,selected?colors.selected:colors.hover);
            if(selected)roundbox(g,RectF(side*.065f,side*.28f,side*.075f,side*.44f),side*.036f,colors.strong);
            icon(g,b.icon,RectF((side-glyph)*.5f,(side-glyph)*.5f,glyph,glyph),selected?colors.strong:studio_ui::dialogInk());
            if((d->itemState&ODS_FOCUS)&&!(d->itemState&ODS_NOFOCUSRECT)){RECT focus=d->rcItem;InflateRect(&focus,-2,-2);DrawFocusRect(d->hDC,&focus);}return TRUE;}
        if(msg==WM_COMMAND){int index=LOWORD(wp)-601;if(index>=0&&size_t(index)<viewTools().size()&&HIWORD(wp)==BN_CLICKED){
            if(self->viewCommand)self->viewCommand(viewTools()[index]);return 0;}}
        return DefWindowProcW(window,msg,wp,lp);
    }
    void refreshViewBar(){
        if(!viewBar)return;
        for(size_t i=0;i<viewTools().size();++i)InvalidateRect(GetDlgItem(viewBar,int(601+i)),nullptr,FALSE);
    }
    void createViewBar(HWND parent){
        WNDCLASSW cls={};cls.lpfnWndProc=viewBarProc;cls.hInstance=GetModuleHandleW(nullptr);cls.hCursor=LoadCursorW(nullptr,MAKEINTRESOURCEW(32512));cls.lpszClassName=L"MoleculeStudio3DViewTools";
        RegisterClassW(&cls);viewBar=CreateWindowExW(WS_EX_CONTROLPARENT,cls.lpszClassName,L"",WS_CHILD|WS_VISIBLE|WS_CLIPCHILDREN,0,0,1,1,parent,nullptr,cls.hInstance,this);
        viewTip=CreateWindowExW(WS_EX_TOPMOST,TOOLTIPS_CLASSW,nullptr,WS_POPUP|TTS_ALWAYSTIP|TTS_NOPREFIX,0,0,0,0,viewBar,nullptr,cls.hInstance,nullptr);
        SendMessageW(viewTip,TTM_SETMAXTIPWIDTH,0,MulDiv(320,GetDpiForWindow(parent),96));
        viewHints.reserve(viewTools().size());
        for(const auto& b:viewTools()){
            auto label=studio_i18n::tr(W(b.label));int id=601+int(viewHints.size());
            auto child=CreateWindowW(L"BUTTON",label.c_str(),WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_OWNERDRAW,0,0,1,1,viewBar,(HMENU)INT_PTR(id),cls.hInstance,nullptr);
            SetWindowSubclass(child,viewButtonProc,1,0);auto hint=studio_i18n::tr(W(toolTip(b.cmd)));
            viewHints.push_back(label==hint||hint.empty()?label:label+L"\n"+hint);
            TOOLINFOW ti={};ti.cbSize=sizeof(ti);ti.uFlags=TTF_IDISHWND|TTF_SUBCLASS;ti.hwnd=viewBar;ti.uId=(UINT_PTR)child;ti.lpszText=&viewHints.back()[0];
            SendMessageW(viewTip,TTM_ADDTOOLW,0,(LPARAM)&ti);
        }
    }
