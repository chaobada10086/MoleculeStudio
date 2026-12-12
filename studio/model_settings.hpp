    int page=3,built=-1,colorElement=6;
    using Table=elementpalette::Palette;
    static LRESULT CALLBACK colorsProc(HWND h,UINT m,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR ptr){
        auto p=(ModelPanel*)ptr;
        if(m==WM_LBUTTONDOWN||m==WM_LBUTTONDBLCLK){
            RECT r;GetClientRect(h,&r);
            int col=GET_X_LPARAM(l)*18/r.right,row=GET_Y_LPARAM(l)*10/r.bottom;
            for(int z=1;z<=118;++z){auto c=Table::cell(z);if(c.x==col&&c.y==row){
                p->colorElement=z;SetFocus(h);InvalidateRect(h,nullptr,FALSE);
                if(m==WM_LBUTTONDBLCLK)SendMessageW(GetParent(h),WM_COMMAND,106,0);break;}}
            return 0;
        }
        if(m==WM_GETDLGCODE)return DLGC_WANTARROWS;
        if(m==WM_KEYDOWN&&(w==VK_LEFT||w==VK_RIGHT)){
            p->colorElement=std::max(1,std::min(118,p->colorElement+(w==VK_LEFT?-1:1)));
            InvalidateRect(h,nullptr,FALSE);return 0;}
        return DefSubclassProc(h,m,w,l);
    }
    void colorGrid(DRAWITEMSTRUCT* d){
        using namespace Gdiplus;
        Graphics g(d->hDC);g.Clear(Color(255,247,249,252));
        g.ScaleTransform(d->rcItem.right/756.f,d->rcItem.bottom/420.f);g.TranslateTransform(-22,-76);
        Table::detail(g,colorElement);
        for(int z=1;z<=118;++z){auto c=Table::cell(z);RectF r(23.f+42*c.x,77.f+42*c.y,39,39);
            auto v=modelColor(z);int a=GetRValue(v),b=GetGValue(v),f=GetBValue(v);
            Table::box(g,r,Color(255,a,b,f));Pen border(z==colorElement?Color(255,0,152,146):Color(255,164,178,189),z==colorElement?4.f:1.f);
            g.DrawRectangle(&border,r);Table::label(g,Table::symbol(z),r,19,a*.299+b*.587+f*.114>143?Color::Black:Color::White,true,false);}
    }
    static void paperBond(modelray::Scene& scene,modelray::apivector a,modelray::apivector b,float unit,int i,int count){
        float x=a.y-b.y,y=b.x-a.x,n=std::hypot(x,y);
        if(n<1.e-6f){x=1;y=0;n=1;}
        COLORREF c=i==14?RGB(155,157,161):i==17?RGB(104,104,104):RGB(98,102,108);
        for(int k=0;k<count;++k){
            float delta=(k-(count-1)*.5f)*unit*.108f/n;
            auto p=a,q=b;p.x+=delta*x;q.x+=delta*x;p.y+=delta*y;q.y+=delta*y;
            scene.objects.push_back({p,q,unit*presets()[i].bond*(count>1?.39f:.64f),c,true});
        }
    }
    static std::map<int,COLORREF> paperColors(int i){
        std::map<int,COLORREF> c={{1,RGB(208,213,220)},{6,i==12?RGB(141,166,180):RGB(96,109,126)},
            {7,RGB(44,107,206)},{8,RGB(214,60,48)},{16,RGB(229,171,36)},{15,RGB(214,115,37)}};
        if(i>=14){
            c[1]=RGB(240,240,237);c[6]=i==15?RGB(184,186,189):RGB(99,101,105);
            c[7]=RGB(66,88,199);c[8]=RGB(216,43,38);c[16]=RGB(231,178,42);
            c[9]=RGB(101,192,153);c[17]=RGB(83,176,63);c[35]=RGB(150,58,36);c[53]=RGB(125,73,163);
        }
        if(i==17)for(int z=1;z<=118;++z){
            int t=z==1?244:z==6?74:z==7?134:z==8?190:110;c[z]=RGB(t,t,t);}
        return c;
    }
    void paper(int i){
        style=built=i;material=finish(i);glossy=true;lightRight=false;shadows=false;occlusion=i<14&&i!=12;
        atomColors=paperColors(i);
    }
    static int presetAt(int slot){
        static const int ids[]={18,14,15,16,17,10,11,12,13,0,1,2,3,4,5,6,7,8,9};
        return ids[slot];
    }
    static bool presetH(int i){return i!=2&&i!=8&&i!=11;}
    int scheme=0;
    static const wchar_t* schemeName(int k){
        static const wchar_t* names[]={L"跟随预设",L"浅绿碳",L"湖青碳",L"丁香紫碳",L"珊瑚粉碳",L"琥珀金碳",L"石墨灰碳",L"银灰碳",L"自定义"};
        return names[k];
    }
    static COLORREF backbone(int k){
        static const COLORREF colors[]={RGB(110,110,115),RGB(157,224,132),RGB(76,207,220),RGB(178,140,222),
            RGB(245,161,145),RGB(225,160,63),RGB(91,97,108),RGB(187,193,203)};
        return colors[k];
    }
    static std::map<int,COLORREF> combination(int k){
        return {{6,backbone(k)},{1,RGB(244,245,247)},{7,RGB(49,77,207)},{8,RGB(212,37,42)},
            {16,RGB(246,215,35)},{15,RGB(215,103,27)},{9,RGB(104,207,178)},{17,RGB(40,154,61)},
            {35,RGB(146,58,37)},{53,RGB(109,57,151)}};
    }
    static std::map<int,COLORREF> defaults(int i){
        if(i>=10&&i<18)return paperColors(i);
        static const int tones[]={0,1,6,7,2,3,4,6,6,5};
        return i<10&&tones[i]?combination(tones[i]):std::map<int,COLORREF>{};
    }
    void refreshColor(){
        for(int k=27;k<=45;++k)thumbnails[k].dib.clear();
        if(palette)selectPage(palette,page);
        syncScene();UpdateWindow(hwnd);
    }
    void setScheme(int k){
        if(k<0||k>8)return;
        scheme=k;
        if(k!=8)atomColors=k?combination(k):defaults(style);
        if(palette)SendDlgItemMessageW(palette,111,CB_SETCURSEL,-1,0);
        refreshColor();
    }
    void schemeMenu(){
        HMENU menu=CreatePopupMenu();
        for(int k=0;k<8;++k)AppendMenuW(menu,MF_STRING|(scheme==k?MF_CHECKED:0),k+1,schemeName(k));
        AppendMenuW(menu,MF_SEPARATOR,0,nullptr);AppendMenuW(menu,MF_STRING,9,L"编辑元素颜色…");
        POINT pt;GetCursorPos(&pt);int id=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_RIGHTALIGN,pt.x,pt.y,0,hwnd,nullptr);
        DestroyMenu(menu);if(id==9){showStyles();selectPage(palette,2);}else if(id)setScheme(id-1);
    }
    void schemeTile(DRAWITEMSTRUCT* d){
        if(d->itemID>8)return;
        int i=int(d->itemID);auto r=d->rcItem;auto dc=d->hDC;bool sel=d->itemState&ODS_SELECTED;
        FillRect(dc,&r,GetSysColorBrush(sel?COLOR_HIGHLIGHT:COLOR_WINDOW));
        int size=(r.bottom-r.top)*2/3,x=r.left+4,y=(r.top+r.bottom-size)/2;
        COLORREF c=i>0&&i<8?backbone(i):modelColor(6);
        if(!i){auto base=defaults(style);c=base.count(6)?base[6]:backbone(0);}
        RECT sw={x,y,x+size,y+size};HBRUSH b=CreateSolidBrush(c);FillRect(dc,&sw,b);DeleteObject(b);
        r.left=x+size+5;SetBkMode(dc,TRANSPARENT);SetTextColor(dc,GetSysColor(sel?COLOR_HIGHLIGHTTEXT:COLOR_WINDOWTEXT));
        DrawTextW(dc,schemeName(i),-1,&r,DT_LEFT|DT_SINGLELINE|DT_VCENTER);
    }
    void applyLook(int i){
        auto colors=scheme?atomColors:defaults(i);
        if(i>=10&&i<18)paper(i);
        else{
            built=i;style=i==18?0:i;material=finish(i);glossy=true;
            shadows=i!=18;occlusion=false;lightRight=i%2;atomColors.clear();
        }
        atomColors.swap(colors);
        if(hydrogens!=presetH(i))toggleH();
    }
    static int finish(int i){static const int m[]={1,3,14,4,13,8,15,16,11,5,14,15,13,15,17,17,17,17,0};return m[i];}
    static const wchar_t* look(int i){static const wchar_t* names[]={L"亮面球棍",L"哑光填充",L"纤细线条",L"拉丝金属",L"白底插画",L"磨砂填充",L"粉笔大球",L"镜面铬棒",L"描边线框",L"柔光金属"};return i==18?L"经典白底":i>=10?presets()[i].name:names[i];}
    void selectPage(HWND h,int i){
        SendDlgItemMessageW(h,120,CB_SETCURSEL,scheme,0);page=i;TabCtrl_SetCurSel(GetDlgItem(h,100),i);
        auto show=[&](int id,bool on){ShowWindow(GetDlgItem(h,id),on?SW_SHOWNA:SW_HIDE);};
        for(int k=0;k<10;++k){SetDlgItemTextW(h,300+k,presets()[k].name);show(300+k,i==0);}
        for(int k=200;k<218;++k)show(k,i==1);
        for(int k:{103,104,105,107})show(k,i==1);
        for(int k:{106,108,109})show(k,i==2);
        for(int k:{110,111,112,113,115})show(k,i==3);
        for(int k=400;k<419;++k){SetDlgItemTextW(h,k,look(presetAt(k-400)));show(k,i==3);}show(117,i==2);show(114,i!=3);show(116,i==0);
        CheckDlgButton(h,103,shadows);CheckDlgButton(h,104,occlusion);CheckDlgButton(h,105,lightRight);
        RedrawWindow(h,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN);
    }
    std::wstring snapshot()const{
        std::wostringstream v;v<<style<<' '<<material<<' '<<glossy<<' '<<lightRight<<' '<<shadows<<' '<<occlusion<<L" 0 "<<hydrogens<<L" 119 "<<scheme;
        for(auto c:atomColors)v<<' '<<c.first<<' '<<c.second;return v.str();
    }
    bool restoreLook(const std::wstring& value){
        std::wistringstream v(value);int s,m,z;bool g,r,t,a;COLORREF c;std::map<int,COLORREF> colors;
        if(!(v>>s>>m>>g>>r>>t>>a)||s<0||s>=18||m<0||m>=18)return false;
        int tone=-1;bool showH=hydrogens;while(v>>std::ws&&!v.eof()){if(!(v>>z>>c)||z<0||z>119||c>0xffffff)return false;if(!z){if(c>1)return false;showH=c!=0;}else if(z==119){if(c>8)return false;tone=int(c);}else colors[z]=c;}
        scheme=tone<0?(colors.empty()?0:8):tone;style=s;material=m;glossy=g;lightRight=r;shadows=t;occlusion=a;atomColors.swap(colors);if(hydrogens!=showH)toggleH();built=-1;return true;
    }
    std::wstring presetFile=apppaths::dataFile(L"model-presets.ini");
    void refreshNames(HWND h){
        std::vector<wchar_t> names(65536);
        GetPrivateProfileStringW(L"Looks",nullptr,L"",names.data(),DWORD(names.size()),presetFile.c_str());
        SendDlgItemMessageW(h,111,CB_RESETCONTENT,0,0);
        for(auto s=names.data();*s;s+=wcslen(s)+1)if(wcslen(s)<=64)SendDlgItemMessageW(h,111,CB_ADDSTRING,0,(LPARAM)s);
    }
    void customPreset(HWND h,int id){
        wchar_t name[65]={},value[4096]={};
        auto combo=GetDlgItem(h,111);
        if(id==111)SendMessageW(combo,CB_GETLBTEXT,SendMessageW(combo,CB_GETCURSEL,0,0),(LPARAM)name);
        else GetWindowTextW(combo,name,65);
        auto warn=[&](const wchar_t* t){MessageBoxW(h,t,L"自定义预设",MB_OK|MB_ICONWARNING);};
        if(!*name||wcspbrk(name,L"=[];\r\n")||iswspace(*name)||iswspace(name[wcslen(name)-1])){warn(L"请输入有效的预设名称。");return;}
        bool exists=GetPrivateProfileStringW(L"Looks",name,L"",value,4096,presetFile.c_str())!=0;
        if(id==111){
            if(!restoreLook(value)){warn(L"无法读取此预设。");return;}
            refreshColor();selectPage(h,3);return;
        }
        if(id==113&&!exists){warn(L"请先选择要删除的预设。");return;}
        if(exists&&MessageBoxW(h,id==112?L"覆盖同名预设？":L"删除此预设？",name,MB_YESNO|MB_DEFBUTTON2)!=IDYES)return;
        HANDLE f=CreateFileW(presetFile.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(f!=INVALID_HANDLE_VALUE){DWORD count;WriteFile(f,"\xff\xfe",2,&count,nullptr);CloseHandle(f);}
        if(!WritePrivateProfileStringW(L"Looks",name,id==112?snapshot().c_str():nullptr,presetFile.c_str())){warn(L"无法写入预设文件。");return;}
        refreshNames(h);if(id==112){built=-1;SendMessageW(combo,CB_SETCURSEL,SendMessageW(combo,CB_FINDSTRINGEXACT,-1,(LPARAM)name),0);}
        selectPage(h,3);
    }
    void tile(DRAWITEMSTRUCT* item,int idx){
        bool model=idx>=17&&idx<46,full=model&&idx>=27;int i=full?idx-27:idx-17;
        auto& frame=thumbnails[idx];if(idx==46)idx=17;
        if(frame.dib.empty()){
            modelray::Scene sample;sample.w=68;sample.h=68;sample.zoom=.48f;sample.material=idx;sample.bg=RGB(255,255,255);
            if(model){
                auto spec=presets()[i==18?0:i];sample.material=full?finish(i):0;sample.bg=spec.bg;
                sample.right=full&&i<10&&i%2;sample.shadow=full&&i<10;sample.ao=i>=10&&i<14&&i!=12;sample.zoom=.44f/(.55f+spec.radius);
                if(full){
                    auto colors=scheme?atomColors:defaults(i);
                    if(!colors.count(6))colors[6]=RGB(110,110,115);
                    if(!colors.count(7))colors[7]=RGB(38,55,255);
                    if(!colors.count(8))colors[8]=RGB(255,24,24);
                    if(!colors.count(1))colors[1]=RGB(255,255,255);
                    sample.w=160;sample.h=96;sample.samples=6;
                    sample.zoom=std::min(.55f,.46f/(.69f+spec.radius*.67f));
                    modelray::apivector center={-.07f,.23f,0};
                    sample.objects.push_back({center,{},spec.radius,colors[6],false});
                    for(int z:{7,8,1}){if(z==1&&!presetH(i))continue;
                        modelray::apivector v=z==7?modelray::apivector{-.92f,-.31f,0}:z==8?modelray::apivector{.82f,-.20f,.02f}:modelray::apivector{-.02f,.69f,.48f};
                        sample.objects.push_back({v,{},spec.radius*(z==1?.67f:1.f),colors[z],false});
                        if(i>=14&&i<18)paperBond(sample,center,v,1,i,i==16&&z==8?2:1);
                        else if(spec.bond){
                            modelray::apivector mid={(center.x+v.x)/2,(center.y+v.y)/2,v.z/2};
                            sample.objects.push_back({center,mid,spec.bond*.64f,colors[6],true});
                            sample.objects.push_back({mid,v,spec.bond*.64f,colors[z],true});}
                    }
                }else for(float k:{-1.f,1.f}){
                    COLORREF c=k<0?RGB(70,80,97):RGB(218,53,55);
                    sample.objects.push_back({{k*.48f,k*.31f,0},{},spec.radius,c,false});
                    if(spec.bond)sample.objects.push_back({{k*.48f,k*.31f,0},{0,0,0},spec.bond*.64f,c,true});
                }
            }else sample.objects.push_back({{0,0,0},{},.89f,RGB(40,115,207),false});
            frame=modelray::render(sample);
        }
        auto dc=item->hDC;RECT r=item->rcItem;bool active=model?(full?built==i:style==i):idx==material;
        FillRect(dc,&r,(HBRUSH)GetStockObject(WHITE_BRUSH));
        int edge=std::max(1L,r.bottom/42);HBRUSH border=CreateSolidBrush(active?RGB(0,124,122):RGB(208,218,220));
        for(int k=0;k<(active?2:1)*edge;++k){FrameRect(dc,&r,border);InflateRect(&r,-1,-1);}DeleteObject(border);
        int size=std::min(int(r.right-r.left),int((r.bottom-r.top)*(full?.60:.70)));
        BITMAPINFO info={};auto& hdr=info.bmiHeader;hdr.biSize=sizeof(hdr);hdr.biWidth=frame.w;hdr.biHeight=frame.h;hdr.biPlanes=1;hdr.biBitCount=24;
        int width=std::min(int(r.right-r.left),size*frame.w/frame.h),height=width*frame.h/frame.w;
        SetStretchBltMode(dc,HALFTONE);StretchDIBits(dc,(r.right+r.left-width)/2,r.top+(size-height)/2,width,height,0,0,frame.w,frame.h,frame.dib.data(),&info,DIB_RGB_COLORS,SRCCOPY);
        r.top+=size;SetBkMode(dc,TRANSPARENT);SetTextColor(dc,active?RGB(0,111,109):RGB(29,48,58));
        DrawTextW(dc,model?(full?look(i):presets()[i].name):materialLabel(idx),-1,&r,DT_CENTER|DT_SINGLELINE|DT_VCENTER);
        if(item->itemState&ODS_FOCUS)DrawFocusRect(dc,&item->rcItem);
    }
    static INT_PTR CALLBACK styles(HWND h,UINT msg,WPARAM wp,LPARAM lp){
        auto p=(ModelPanel*)GetWindowLongPtrW(h,DWLP_USER);
        if(msg==WM_INITDIALOG){
            p=(ModelPanel*)lp;SetWindowLongPtrW(h,DWLP_USER,lp);
            int index=0;for(auto label:{L"模型样式",L"材质与灯光",L"元素颜色",L"预设"}){
                TCITEMW tab={};tab.mask=TCIF_TEXT;tab.pszText=const_cast<wchar_t*>(label);
                SendDlgItemMessageW(h,100,TCM_INSERTITEMW,index++,(LPARAM)&tab);}
            SetWindowSubclass(GetDlgItem(h,108),colorsProc,1,(DWORD_PTR)p);
            SendDlgItemMessageW(h,111,CB_LIMITTEXT,64,0);
            for(int k=0;k<=8;++k)SendDlgItemMessageW(h,120,CB_ADDSTRING,0,(LPARAM)schemeName(k));
            for(int n:{-1,0})SendDlgItemMessageW(h,120,CB_SETITEMHEIGHT,n,MulDiv(21,GetDpiForWindow(h),96));
            p->refreshNames(h);p->selectPage(h,p->page);
            RECT pos,view;GetWindowRect(h,&pos);GetWindowRect(p->hwnd,&view);
            MONITORINFO mi={};mi.cbSize=sizeof(mi);GetMonitorInfoW(MonitorFromWindow(p->hwnd,MONITOR_DEFAULTTONEAREST),&mi);
            SetWindowPos(h,nullptr,std::max(mi.rcWork.left,view.left-(pos.right-pos.left)-10),std::max(mi.rcWork.top,std::min(view.top,mi.rcWork.bottom-pos.bottom+pos.top)),0,0,SWP_NOSIZE|SWP_NOZORDER);return TRUE;
        }
        if(!p)return FALSE;
        if(msg==WM_NOTIFY&&wp==100&&((NMHDR*)lp)->code==TCN_SELCHANGE){
            p->selectPage(h,TabCtrl_GetCurSel(GetDlgItem(h,100)));return TRUE;}
        if(msg==WM_DRAWITEM&&wp>=300&&wp<310){p->tile((DRAWITEMSTRUCT*)lp,int(wp)-300+17);return TRUE;}
        if(msg==WM_DRAWITEM&&wp==120){p->schemeTile((DRAWITEMSTRUCT*)lp);return TRUE;}
        if(msg==WM_DRAWITEM&&wp==108){p->colorGrid((DRAWITEMSTRUCT*)lp);return TRUE;}
        if(msg==WM_DRAWITEM&&wp>=400&&wp<419){p->tile((DRAWITEMSTRUCT*)lp,presetAt(int(wp)-400)+27);return TRUE;}
        if(msg==WM_DRAWITEM&&wp>=200&&wp<218){p->tile((DRAWITEMSTRUCT*)lp,wp==217?46:int(wp)-200);return TRUE;}
        if(msg==WM_DESTROY){p->palette=nullptr;return TRUE;}
        if(msg==WM_CLOSE){DestroyWindow(h);return TRUE;}
        if(msg==WM_COMMAND){
            int id=LOWORD(wp);
            if(id==120&&HIWORD(wp)==CBN_SELCHANGE){
                int k=int(SendDlgItemMessageW(h,120,CB_GETCURSEL,0,0));
                p->setScheme(k);p->selectPage(h,k==8?2:p->page);return TRUE;
            }
            if(id==IDCANCEL||id==IDOK){DestroyWindow(h);return TRUE;}
            if(id>=200&&id<218){
                InvalidateRect(GetDlgItem(h,p->material+200),nullptr,FALSE);p->material=id-200;p->glossy=true;
                InvalidateRect(GetDlgItem(h,id),nullptr,FALSE);
            }
            if(id==114){p->selectPage(h,3);SetFocus(GetDlgItem(h,111));return TRUE;}
            if(id==112||id==113||(id==111&&HIWORD(wp)==CBN_SELCHANGE)){p->customPreset(h,id);return TRUE;}
            if(id==108&&HIWORD(wp)==BN_CLICKED)id=106;
            if(id==108||id==111)return FALSE;
            if(id>=400&&id<419)p->applyLook(presetAt(id-400));
            else if(id>=300&&id<310){p->style=id-300;p->built=-1;
            }else if((id>=103&&id<=109)||(id>=200&&id<218))p->built=-1;
            else return FALSE;
            SendDlgItemMessageW(h,111,CB_SETCURSEL,-1,0);
            if(id==103)p->shadows=IsDlgButtonChecked(h,id);if(id==104)p->occlusion=IsDlgButtonChecked(h,id);if(id==105)p->lightRight=IsDlgButtonChecked(h,id);
            if(id==106||id==109){
                int z=p->colorElement;
                if(id==109)p->atomColors.erase(z);
                else{
                    studio_ui::ColorPickerOptions opts;
                    opts.owner=h;
                    opts.title=L"元素颜色";
                    opts.initialColor=studio_ui::colorRefToRgba(p->modelColor(z));
                    opts.showReset=true;
                    opts.resetLabel=L"恢复默认颜色";
                    HWND anchorCtrl=GetDlgItem(h,106);
                    if(!anchorCtrl)anchorCtrl=GetDlgItem(h,108);
                    if(anchorCtrl&&IsWindow(anchorCtrl)){
                        GetWindowRect(anchorCtrl,&opts.anchorRect);
                        opts.hasAnchorRect=true;
                    }
                    auto res=studio_ui::pickColor(opts);
                    if(res.action==studio_ui::ColorPickerAction::ColorSelected){
                        p->atomColors[z]=studio_ui::rgbaToColorRef(res.color);
                    }else if(res.action==studio_ui::ColorPickerAction::Reset){
                        p->atomColors.erase(z);
                    }else{
                        return TRUE;
                    }
                }
                p->scheme=8;p->refreshColor();
            }
            p->selectPage(h,p->page);p->syncScene();UpdateWindow(p->hwnd);return TRUE;
        }return FALSE;
    }
