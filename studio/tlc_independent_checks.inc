// Exercise the actual editing entry point with independent lane populations.
require(writeFigure(s.doc,plate,figure).ok(),"reset four-sample fixture");s.refresh();auto beforeEditor=s.doc.digest();
SetPropW(h,L"tlc.test.output",(HANDLE)&dir);
UINT_PTR timer=SetTimer(h,9183,80,[](HWND owner,UINT,UINT_PTR timer,DWORD){
    HWND popup=GetWindow(owner,GW_ENABLEDPOPUP);if(popup==owner||!GetDlgItem(popup,220))return;KillTimer(owner,timer);
    auto d=reinterpret_cast<TlcDialog*>(GetWindowLongPtrW(popup,DWLP_USER));bool passed=d&&d->figure.lanes.size()==4;
    if(!passed){SetPropW(owner,L"tlc.test.result",(HANDLE)2);PostMessageW(popup,WM_COMMAND,IDCANCEL,0);return;}
    SendMessageW(GetDlgItem(popup,231),BM_CLICK,0,0);passed&=d->diameterSelectedOnly&&IsDlgButtonChecked(popup,231)==BST_CHECKED&&IsDlgButtonChecked(popup,230)==BST_UNCHECKED;
    SendMessageW(GetDlgItem(popup,231),BM_CLICK,0,0);passed&=!d->diameterSelectedOnly&&IsDlgButtonChecked(popup,231)==BST_UNCHECKED&&IsDlgButtonChecked(popup,230)==BST_CHECKED;
    SendMessageW(GetDlgItem(popup,230),BM_CLICK,0,0);passed&=d->diameterSelectedOnly;
    SendMessageW(GetDlgItem(popup,230),BM_CLICK,0,0);passed&=!d->diameterSelectedOnly;
    {auto original=d->figure;double diameter=d->value.diameter;SendMessageW(GetDlgItem(popup,231),BM_CLICK,0,0);SetDlgItemTextW(popup,203,L"8");passed&=d->commit(false);
     for(const auto& spot:d->figure.spots){auto before=r62::experimental::findSpot(original,spot.id);passed&=before&&(spot.id==d->spotId?std::abs(spot.radiusU*d->frame.halfWidth()*2-8)<1e-7:std::abs(spot.radiusU-before->radiusU)<1e-10);}
     SendMessageW(GetDlgItem(popup,231),BM_CLICK,0,0);SetDlgItemTextW(popup,203,L"6");passed&=d->commit(false);for(const auto& spot:d->figure.spots)passed&=std::abs(spot.radiusU*d->frame.halfWidth()*2-6)<1e-7;
     d->figure=original;d->value.diameter=diameter;d->refresh();}
    auto choose=[&](int index){SendDlgItemMessageW(popup,201,CB_SETCURSEL,index,0);SendMessageW(popup,WM_COMMAND,MAKEWPARAM(201,CBN_SELCHANGE),(LPARAM)GetDlgItem(popup,201));};
    auto point=[&](int index){SendDlgItemMessageW(popup,220,LB_SETCURSEL,index,0);SendMessageW(popup,WM_COMMAND,MAKEWPARAM(220,LBN_SELCHANGE),(LPARAM)GetDlgItem(popup,220));};
    choose(0);SetDlgItemInt(popup,202,1,FALSE);SetDlgItemTextW(popup,223,L"0.20");auto stable=d->figure.spots.front();
    choose(1);SetDlgItemInt(popup,202,3,FALSE);point(0);SetDlgItemTextW(popup,223,L"0.40");point(1);SetDlgItemTextW(popup,223,L"0.65");point(2);SetDlgItemTextW(popup,223,L"0.85");
    passed&=studio_tlc::spotsIn(d->figure,d->figure.lanes[0].id).size()==1&&studio_tlc::spotsIn(d->figure,d->figure.lanes[1].id).size()==3;
    passed&=d->figure.spots.front().id==stable.id&&d->figure.spots.front().v==stable.v;
    // Out-of-range input cannot silently move a point. The user can recover.
    double old=r62::experimental::findSpot(d->figure,d->spotId)->v;SetDlgItemTextW(popup,223,L"1.2");passed&=!d->commitRf(false)&&r62::experimental::findSpot(d->figure,d->spotId)->v==old;SetDlgItemTextW(popup,223,L"0.85");
    choose(2);SetDlgItemInt(popup,202,0,FALSE);passed&=!IsWindowEnabled(GetDlgItem(popup,223));
    choose(3);SetDlgItemInt(popup,202,2,FALSE);point(0);SetDlgItemTextW(popup,223,L"0");point(1);SetDlgItemTextW(popup,223,L"1");
    // Slider motion must paint the moved spot while the mouse is still held,
    // without clearing or rebuilding the list of spots.
    {
        choose(1);point(1);
        HWND slider=GetDlgItem(popup,241),list=GetDlgItem(popup,220);
        int resets=0,paints=0;
        auto watch=+[](HWND window,UINT message,WPARAM w,LPARAM l,UINT_PTR id,DWORD_PTR data)->LRESULT{
            if((id==9185&&message==LB_RESETCONTENT)||(id==9186&&message==WM_PAINT))
                ++*reinterpret_cast<int*>(data);
            return DefSubclassProc(window,message,w,l);
        };
        passed&=SetWindowSubclass(list,watch,9185,DWORD_PTR(&resets))!=FALSE;
        passed&=SetWindowSubclass(d->preview,watch,9186,DWORD_PTR(&paints))!=FALSE;
        const auto selected=d->spotId;
        const double pad=d->pf(8);
        RECT track={};GetClientRect(slider,&track);
        auto at=[&](double rf){return MAKELPARAM(int(std::lround(pad+rf*(track.right-2*pad))),track.bottom/2);};
        SendMessageW(slider,WM_LBUTTONDOWN,MK_LBUTTON,at(.65));
        paints=0;
        Sleep(18);
        SendMessageW(slider,WM_MOUSEMOVE,MK_LBUTTON,at(.36));
        const auto* moved=r62::experimental::findSpot(d->figure,selected);
        passed&=moved&&std::abs(studio_tlc::rf(d->figure,*moved)-.36)<.01;
        passed&=paints>0&&resets==0&&SendMessageW(list,LB_GETCURSEL,0,0)==1;
        passed&=d->figure.spots.front().v==stable.v;
        SendMessageW(slider,WM_LBUTTONUP,0,at(.36));
        RemoveWindowSubclass(d->preview,watch,9186);
        RemoveWindowSubclass(list,watch,9185);
        SetDlgItemTextW(popup,223,L"0.65");
    }
    // Drag a specific point in the preview and check Rf and other lanes.
    choose(1);point(1);auto spot=r62::experimental::findSpot(d->figure,d->spotId);auto board=d->boardRect();auto start=d->point(board,spot->u,spot->v);auto end=d->point(board,spot->u,d->figure.originV-.77*(d->figure.originV-d->figure.frontV));
    {
        HWND list=GetDlgItem(popup,220);
        int resets=0,paints=0;
        auto watch=+[](HWND window,UINT message,WPARAM w,LPARAM l,UINT_PTR id,DWORD_PTR data)->LRESULT{
            if((id==9185&&message==LB_RESETCONTENT)||(id==9186&&message==WM_PAINT))
                ++*reinterpret_cast<int*>(data);
            return DefSubclassProc(window,message,w,l);
        };
        passed&=SetWindowSubclass(list,watch,9185,DWORD_PTR(&resets))!=FALSE;
        passed&=SetWindowSubclass(d->preview,watch,9186,DWORD_PTR(&paints))!=FALSE;
        const auto selected=d->spotId;
        SendMessageW(d->preview,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(int(start.X),int(start.Y)));
        resets=paints=0;
        Sleep(18);
        const auto destination=MAKELPARAM(int(end.X),int(end.Y));
        SendMessageW(d->preview,WM_MOUSEMOVE,MK_LBUTTON,destination);
        const auto* moving=r62::experimental::findSpot(d->figure,selected);
        const auto* slider=reinterpret_cast<TlcDialog::SliderState*>(
            GetWindowLongPtrW(GetDlgItem(popup,241),GWLP_USERDATA));
        double readout=0;
        passed&=d->dragging&&GetCapture()==d->preview&&paints>0&&resets==0;
        passed&=moving&&std::abs(studio_tlc::rf(d->figure,*moving)-.77)<.005;
        passed&=slider&&std::abs(slider->val-.77)<.005;
        passed&=d->readNumber(223,0,1,&readout,false)&&std::abs(readout-.77)<.005;
        SendMessageW(d->preview,WM_LBUTTONUP,0,destination);
        RemoveWindowSubclass(d->preview,watch,9186);
        RemoveWindowSubclass(list,watch,9185);
    }
    spot=r62::experimental::findSpot(d->figure,d->spotId);passed&=std::abs(studio_tlc::rf(d->figure,*spot)-.77)<.005;
    passed&=d->figure.spots.front().v==stable.v;
    // Exercise off-column preview dragging at both vertical boundaries.
    {auto draft=d->figure;auto selected=d->spotId;auto lane=d->laneId;
     auto between=d->point(board,d->figure.lanes[2].u+.04,.99);d->dragPoint(int(between.X),int(between.Y));
     auto moved=r62::experimental::findSpot(d->figure,selected);passed&=moved&&moved->laneId==d->figure.lanes[2].id&&std::abs(moved->u-d->figure.lanes[2].u)<1e-8&&std::abs(studio_tlc::rf(d->figure,*moved))<1e-8;
     auto above=d->point(board,d->figure.lanes[2].u,-.99);d->dragPoint(int(above.X),int(above.Y));moved=r62::experimental::findSpot(d->figure,selected);passed&=std::abs(studio_tlc::rf(d->figure,*moved)-1)<1e-8;
     d->figure=draft;d->spotId=selected;d->laneId=lane;d->refresh();}
    CheckDlgButton(popup,234,BST_CHECKED);SetDlgItemTextW(popup,232,L"30");SetDlgItemTextW(popup,233,L"70");
    spot=r62::experimental::findSpot(d->figure,d->spotId);passed&=spot&&std::abs(spot->tailLengthV-.6)<1e-8&&std::abs(spot->tailOpacity-.7)<1e-8;
    CheckDlgButton(popup,207,BST_CHECKED);SendMessageW(popup,WM_COMMAND,MAKEWPARAM(207,BN_CLICKED),(LPARAM)GetDlgItem(popup,207));SetDlgItemTextW(popup,203,L"6");
    // Lane chip double-click rename (Enter commits, Escape cancels) and preview lane label double-click rename.
    {
        auto chip0=d->laneChipClientRect(0);
        passed&=chip0.Width>20.f&&chip0.Height>16.f;
        LPARAM chip0Pt=MAKELPARAM(int(chip0.X+chip0.Width*0.5f),int(chip0.Y+chip0.Height*0.5f));
        SendMessageW(d->laneStrip,WM_LBUTTONDBLCLK,MK_LBUTTON,chip0Pt);
        HWND nameEdit=GetDlgItem(popup,212);
        passed&=d->renamingLane&&d->laneId==d->figure.lanes[0].id;
        SetDlgItemTextW(popup,212,L"样品 A");
        SendMessageW(nameEdit,WM_KEYDOWN,VK_RETURN,0);
        passed&=IsWindow(popup)&&!d->renamingLane&&d->figure.lanes[0].label=="样品 A";
        // Double-click again and press Escape to cancel without losing previous label or closing dialog.
        SendMessageW(d->laneStrip,WM_LBUTTONDBLCLK,MK_LBUTTON,chip0Pt);
        passed&=d->renamingLane;
        SetDlgItemTextW(popup,212,L"临时未提交名称");
        SendMessageW(nameEdit,WM_KEYDOWN,VK_ESCAPE,0);
        passed&=IsWindow(popup)&&!d->renamingLane&&d->figure.lanes[0].label=="样品 A"&&d->text(212)==L"样品 A";
        // Double-click preview lane label for lane 1 to rename in place/name editor.
        auto br=d->boardRect();
        auto lbl1=d->laneLabelRect(br,1);
        LPARAM lbl1Pt=MAKELPARAM(int(lbl1.X+lbl1.Width*0.5f),int(lbl1.Y+lbl1.Height*0.5f));
        SendMessageW(d->preview,WM_LBUTTONDBLCLK,MK_LBUTTON,lbl1Pt);
        passed&=d->renamingLane&&d->laneId==d->figure.lanes[1].id;
        SetDlgItemTextW(popup,212,L"产物对照");
        SendMessageW(nameEdit,WM_KEYDOWN,VK_RETURN,0);
        passed&=IsWindow(popup)&&!d->renamingLane&&d->figure.lanes[1].label=="产物对照";
    }
    // Verify real window-DC WM_PAINT opacity & non-shrinking alignment (catches high-DPI DrawImage mismatch that PrintWindow hides).
    {
        auto checkRealOpaque=[&](HWND target,bool allChildren,int* outW,int* outH,std::vector<uint32_t>* outPixels){
            RECT cr={};if(!target||!GetClientRect(target,&cr)||cr.right<=0||cr.bottom<=0)return false;
            HDC wdc=GetDC(target);if(!wdc)return false;
            HBRUSH sentinel=CreateSolidBrush(RGB(255,0,255));FillRect(wdc,&cr,sentinel);DeleteObject(sentinel);ReleaseDC(target,wdc);
            RedrawWindow(target,nullptr,nullptr,RDW_INVALIDATE|RDW_UPDATENOW|(allChildren?RDW_ALLCHILDREN:0));
            wdc=GetDC(target);if(!wdc)return false;
            BITMAPINFO bi={};bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);bi.bmiHeader.biWidth=cr.right;bi.bmiHeader.biHeight=-cr.bottom;bi.bmiHeader.biPlanes=1;bi.bmiHeader.biBitCount=32;bi.bmiHeader.biCompression=BI_RGB;
            HDC mem=CreateCompatibleDC(wdc);void* bits=nullptr;HBITMAP dib=CreateDIBSection(wdc,&bi,DIB_RGB_COLORS,&bits,nullptr,0);
            int leaked=1;
            if(mem&&dib&&bits){
                HGDIOBJ old=SelectObject(mem,dib);BitBlt(mem,0,0,cr.right,cr.bottom,wdc,0,0,SRCCOPY);GdiFlush();
                const uint32_t* px=static_cast<const uint32_t*>(bits);size_t total=size_t(cr.right)*size_t(cr.bottom);
                leaked=0;for(size_t i=0;i<total;++i){int r=(px[i]>>16)&255,g=(px[i]>>8)&255,b=px[i]&255;if(r>235&&g<20&&b>235)++leaked;}
                if(outPixels){outPixels->assign(px,px+total);if(outW)*outW=int(cr.right);if(outH)*outH=int(cr.bottom);}
                SelectObject(mem,old);
            }
            if(dib)DeleteObject(dib);if(mem)DeleteDC(mem);ReleaseDC(target,wdc);
            return leaked==0;
        };
        int dw=0,dh=0;std::vector<uint32_t> dlgPx;
        passed&=checkRealOpaque(popup,true,&dw,&dh,&dlgPx)&&checkRealOpaque(d->preview,false,nullptr,nullptr,nullptr)&&checkRealOpaque(d->laneStrip,false,nullptr,nullptr,nullptr);
        int greenFooter=0,greenAbove=0;
        for(int y=0;y<dh;++y)for(int x=0;x<std::min(dw,d->px(80));++x){
            uint32_t p=dlgPx[size_t(y)*size_t(dw)+size_t(x)];int r=(p>>16)&255,g=(p>>8)&255,b=p&255;
            if(g>135&&r<70&&b<105){if(y>=d->footerTopPx)++greenFooter;else ++greenAbove;}
        }
        passed&=greenFooter>=6&&greenAbove==0;
    }
    auto output=static_cast<const std::string*>(GetPropW(owner,L"tlc.test.output"));UpdateWindow(popup);UpdateWindow(d->preview);
    {RECT r;GetClientRect(popup,&r);HDC screen=GetDC(popup),memory=CreateCompatibleDC(screen);HBITMAP bitmap=CreateCompatibleBitmap(screen,r.right,r.bottom);auto old=SelectObject(memory,bitmap);PrintWindow(popup,memory,PW_CLIENTONLY);Bitmap picture(bitmap,0);UINT count=0,bytes=0;GetImageEncodersSize(&count,&bytes);std::vector<uint8_t> storage(bytes);auto encoders=(ImageCodecInfo*)storage.data();GetImageEncoders(count,bytes,encoders);for(UINT i=0;i<count;++i)if(wcscmp(encoders[i].MimeType,L"image/png")==0){picture.Save(W(*output+"/tlc-independent-editor.png").c_str(),&encoders[i].Clsid,0);break;}SelectObject(memory,old);DeleteObject(bitmap);DeleteDC(memory);ReleaseDC(popup,screen);}
    SetPropW(owner,L"tlc.test.result",(HANDLE)(passed?1:2));PostMessageW(popup,WM_COMMAND,IDOK,0);
});
tlcSettings(plate);KillTimer(h,timer);require(GetPropW(h,L"tlc.test.result")==HANDLE(1),"independent counts, Rf input, bounds and preview drag via native controls");RemovePropW(h,L"tlc.test.result");RemovePropW(h,L"tlc.test.output");
PlateFigure independent;require(readFigure(s.doc,plate,&independent,0).ok(),"read edited board");auto checkIndependent=[&](const PlateFigure& board){int counts[]={1,3,0,2};require(board.lanes.size()==4&&board.spots.size()==6,"independent point population totals");for(int i=0;i<4;++i)require(studio_tlc::spotsIn(board,board.lanes[i].id).size()==size_t(counts[i]),"sample counts remain 1, 3, 0, 2");auto first=studio_tlc::spotsIn(board,board.lanes[0].id);require(std::abs(studio_tlc::rf(board,*findSpot(board,first[0]))-.2)<1e-8,"precise Rf input retained");auto second=studio_tlc::spotsIn(board,board.lanes[1].id);require(std::abs(studio_tlc::rf(board,*findSpot(board,second[1]))-.77)<.005,"dragged Rf retained");auto last=studio_tlc::spotsIn(board,board.lanes[3].id);require(std::abs(studio_tlc::rf(board,*findSpot(board,last[0])))<1e-8&&std::abs(studio_tlc::rf(board,*findSpot(board,last[1]))-1)<1e-8,"Rf endpoints zero and one retained");};
checkIndependent(independent);auto afterEditor=s.doc.digest();require(s.undo().ok()&&s.doc.digest()==beforeEditor,"whole editor applies in one undo");require(s.undo(true).ok()&&s.doc.digest()==afterEditor,"whole editor exact redo");
// Canceling a changed draft must not alter the document or undo history.
timer=SetTimer(h,9184,50,[](HWND owner,UINT,UINT_PTR timer,DWORD){HWND popup=GetWindow(owner,GW_ENABLEDPOPUP);if(popup==owner||!GetDlgItem(popup,220))return;KillTimer(owner,timer);SetDlgItemInt(popup,202,9,FALSE);SetDlgItemTextW(popup,223,L"0.123");PostMessageW(popup,WM_COMMAND,IDCANCEL,0);});tlcSettings(plate);KillTimer(h,timer);require(s.doc.digest()==afterEditor,"cancel editor preserves all original points and Rf");
require(s.save(dir+"/tlc-independent.r62doc",false).ok()&&s.save(dir+"/tlc-independent.cdxml",true).ok(),"save independent counts and Rf");
for(const char* suffix:{"r62doc","cdxml"}){Session reopened;require(reopened.open(dir+"/tlc-independent."+suffix).ok(),"reopen independent board");PlateFigure actual;require(readFigure(reopened.doc,0,&actual,0).ok(),"read reopened independent board");checkIndependent(actual);auto flag=reopened.doc.extensions(figureRef(0)).findValue("studio.tlc.showRf");require(flag&&*flag=="1","Rf label display survives save and reopen");}
// New boards use the customized sample pattern instead of flattening counts.
auto configured=studio_tlc::preferences();configured.customTemplate=true;configured.plateTemplate=independent;configured.diameter=6;studio_tlc::preferences()=configured;auto newBoard=studio_tlc::create(PlateFrame(Vec2(),Vec2(120,0),Vec2(0,160)));checkIndependent(newBoard);require(validateFigure(newBoard).ok(),"custom template valid at another board size");
std::ofstream(dir+"/tlc-independent-checks.json")<<"{\"independent_counts\":[1,3,0,2],\"rf_numeric\":true,\"rf_drag\":true,\"rf_bounds\":true,\"unrelated_points_preserved\":true,\"one_step_undo_redo\":true,\"cancel_preserves_document\":true,\"native_cdxml_roundtrip\":true,\"custom_template\":true}";
