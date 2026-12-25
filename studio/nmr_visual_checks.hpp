#pragma once
static void nmrVisualCheck(const std::string& dir){
    NmrDialog nmr;
    if(!nmr.parse("NMR1H\t1\nformula\tC2H6O\ncoverage\t6\t6\npeak\t3.6500\t2\t2\tq（示意）\tCSP5q\tgood\t3\t1.18\npeak\t1.1800\t3\t1\tt（示意）\tCSP5q\tgood\t2\t3.65\npeak\t2.2000\t1\t3\t—\tCSP5q\tmedium\n"))throw std::runtime_error("parse sample");
    auto require=[](bool ok,const char* why){if(!ok)throw std::runtime_error(why);};require(nmr.solventIndex==1&&nmr.protonMHz==400,"default CDCl3 and 400 MHz");auto lines=nmr.spectrumLines();require(lines.size()==8,"quartet triplet and unsimulated line counts");
    require(std::abs(lines[1].area/lines[0].area-3)<1e-8&&std::abs(lines[2].area/lines[0].area-3)<1e-8&&std::abs(lines[3].area/lines[0].area-1)<1e-8,"quartet relative intensity");
    require(std::abs(lines[5].area/lines[4].area-2)<1e-8,"triplet relative intensity");require(std::abs((lines[1].ppm-lines[0].ppm)*400-7)<1e-8,"line spacing Hz");
    nmr.protonMHz=800;lines=nmr.spectrumLines();require(std::abs((lines[1].ppm-lines[0].ppm)*800-7)<1e-8,"frequency changes ppm spacing, not J");nmr.protonMHz=400;
    for(int nucleus=0;nucleus<3;++nucleus){
        nmr.carbon=nucleus==1;nmr.fluorine=nucleus==2;nmr.protonMHz=400;
        const double baseHalfWidth=nmr.profileHalfWidthPpm();
        nmr.protonMHz=800;
        const double halfWidth=nmr.profileHalfWidthPpm();
        require(std::abs(baseHalfWidth-2.0*halfWidth)<1e-12&&
                std::abs(2.0*halfWidth*nmr.nucleusMHz()-1.0)<1e-12,
                "doubling frequency halves ppm width while retaining 1 Hz FWHM");
        const auto profileLines=nmr.spectrumLines();
        const auto points=studio_nmr_profile::sampleFractions(0.0,12.0,400,profileLines,halfWidth);
        const double peak=profileLines.front().ppm;
        for(double offset:{-halfWidth,halfWidth}){
            const double sample=(12.0-(peak+offset))/12.0;
            require(std::binary_search(points.begin(),points.end(),sample),"subpixel half-maximum shoulder is sampled");
        }
    }
    nmr.carbon=nmr.fluorine=false;nmr.protonMHz=400;
    nmr.peaks[0].partner=3.60;lines=nmr.spectrumLines();require(lines.size()==5,"strong coupling remains unsimulated");nmr.peaks[0].partner=1.18;
    double low,high;nmr.chartRange(true,&low,&high);double originalSpan=high-low;RectF rangeRect(16,136,500,198);nmr.zoomChart(rangeRect,300,2);nmr.chartRange(true,&low,&high);require(std::abs((high-low)*2-originalSpan)<1e-8,"chart zoom changes ppm span");
    double exportLow,exportHigh;nmr.chartRange(false,&exportLow,&exportHigh);require(std::abs(exportHigh-exportLow-originalSpan)<1e-8,"report remains full spectrum");nmr.resetChart();
    nmr.structure=std::make_shared<Session>();ObjectId a,b,bondId;require(nmr.structure->doc.addAtom(Vec2(0,0),6,&a).ok()&&nmr.structure->doc.addAtom(Vec2(30,0),8,&b).ok()&&nmr.structure->doc.addBond(a,b,&bondId).ok(),"structure fixture");nmr.structure->refresh();
    RectF moleculeRect(580,136,400,198);nmr.zoomStructure(moleculeRect,Vec2(780,235),2);require(std::abs(nmr.structureZoom-2)<1e-8,"structure zoom");nmr.structureZoom=1;nmr.structurePan=Vec2();
    // Two atom annotations assigned to one multiplet must respond as one row.
    auto first=nmr.peaks.front();first.atom="11";first.label="#11: 3.65";first.predictionRow=0;
    auto second=first;second.atom="22";second.label="#22: 3.65";
    NmrDialog::applyAnnotations(nmr.structure->doc,{first,second},{{11,a},{22,b}},false);
    nmr.structure->refresh();
    // Exercise actual Win32 window messages rather than only the math helpers.
    INITCOMMONCONTROLSEX init={sizeof(init),ICC_LISTVIEW_CLASSES|ICC_TAB_CLASSES};InitCommonControlsEx(&init);
    WNDCLASSEXW wc={};wc.cbSize=sizeof(wc);wc.style=CS_DBLCLKS;wc.lpfnWndProc=NmrDialog::proc;wc.hInstance=GetModuleHandleW(0);wc.lpszClassName=L"NmrZoomRegressionWindow";RegisterClassExW(&wc);
    HWND h=CreateWindowExW(0,wc.lpszClassName,L"NMR test",WS_OVERLAPPEDWINDOW,0,0,1100,720,nullptr,nullptr,wc.hInstance,&nmr);require(h!=nullptr,"create NMR window");
    require(SendMessageW(GetDlgItem(h,732),CB_GETCURSEL,0,0)==1,"CDCl3 selected by default");wchar_t frequency[40]={};GetWindowTextW(GetDlgItem(h,734),frequency,40);require(wcstod(frequency,nullptr)==400,"400 MHz shown by default");
    require(SendMessageW(h,WM_ERASEBKGND,0,0)==1,"no visible background erase");
    RECT full,two,settings,closeBtn,summary;
    GetWindowRect(GetDlgItem(h,738),&full);GetWindowRect(GetDlgItem(h,742),&two);
    GetWindowRect(GetDlgItem(h,740),&settings);GetWindowRect(GetDlgItem(h,748),&closeBtn);GetWindowRect(GetDlgItem(h,720),&summary);
    require(full.top==two.top&&two.top==settings.top&&settings.top==closeBtn.top&&full.right<=two.left&&two.right<=settings.left&&settings.right<=closeBtn.left,"NMR action row");
    require(summary.top>=full.bottom&&summary.top-full.bottom<=nmr.px(8),"compact NMR summary");
    require(nmr.segRects[0].Width>0&&nmr.segRects[0].GetRight()<=nmr.segRects[1].X&&nmr.segRects[1].GetRight()<=nmr.segRects[2].X,"segmented nucleus tabs ordered");
    require(Header_GetItemCount(ListView_GetHeader(nmr.list))==7,"peak table has 7 columns including confidence");
    {wchar_t q0[64]={},q2[64]={};LVITEMW it={};it.mask=LVIF_TEXT;it.iSubItem=4;it.pszText=q0;it.cchTextMax=64;SendMessageW(nmr.list,LVM_GETITEMTEXTW,0,(LPARAM)&it);it.pszText=q2;SendMessageW(nmr.list,LVM_GETITEMTEXTW,2,(LPARAM)&it);
    require(wcscmp(q0,L"高")==0&&wcscmp(q2,L"中")==0,"confidence column reflects real quality");}
    {RECT copyBtn,copyImg,exportBtn,doneBtn,listRect;
    GetWindowRect(GetDlgItem(h,722),&copyBtn);GetWindowRect(GetDlgItem(h,725),&copyImg);GetWindowRect(GetDlgItem(h,726),&exportBtn);GetWindowRect(GetDlgItem(h,IDCANCEL),&doneBtn);GetWindowRect(nmr.list,&listRect);
    require(copyBtn.top==copyImg.top&&copyImg.top==exportBtn.top&&exportBtn.top==doneBtn.top,"footer buttons aligned");
    require(copyBtn.right<=copyImg.left&&copyImg.right<=exportBtn.left&&exportBtn.right<=doneBtn.left&&listRect.bottom<=doneBtn.top,"footer buttons ordered below peak table");}
    require(NmrDialog::absentNucleus("当前结构不含氟原子，无需预测氟谱")&&!NmrDialog::absentNucleus("网络异常"),"absent nucleus distinct from error");
    {auto bar=GetDlgItem(h,744);require(bar!=nullptr,"vertical gain control");
    auto setGain=[&](int pos){SendMessageW(bar,TBM_SETPOS,TRUE,pos);SendMessageW(h,WM_VSCROLL,TB_THUMBTRACK,(LPARAM)bar);};
    setGain(45);require(nmr.amplitude==2.,"gain doubles");setGain(60);require(nmr.amplitude==1.,"gain resets");}
    RectF chart,molecule;nmr.previewRects(h,&chart,&molecule);auto wheel=[&](double x,double y){POINT point={LONG(x*nmr.dpi/96),LONG(y*nmr.dpi/96)};ClientToScreen(h,&point);SendMessageW(h,WM_MOUSEWHEEL,MAKEWPARAM(0,WHEEL_DELTA),MAKELPARAM(point.x,point.y));};
    wheel(chart.X+chart.Width*.55,chart.Y+chart.Height*.5);require(nmr.chartZoom>1,"chart wheel message");wheel(molecule.X+molecule.Width*.5,molecule.Y+molecule.Height*.5);require(nmr.structureZoom>1,"structure wheel message");
    {int x=int((molecule.X+molecule.Width*.5)*nmr.dpi/96),y=int((molecule.Y+molecule.Height*.5)*nmr.dpi/96);SendMessageW(h,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(x,y));SendMessageW(h,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(x+40,y+20));SendMessageW(h,WM_LBUTTONUP,0,MAKELPARAM(x+40,y+20));require(core::length(nmr.structurePan)>1,"structure pan message");}
    SendMessageW(h,WM_LBUTTONDBLCLK,MK_LBUTTON,MAKELPARAM(int((molecule.X+molecule.Width*.5)*nmr.dpi/96),int((molecule.Y+molecule.Height*.5)*nmr.dpi/96)));require(nmr.structureZoom==1,"structure double click reset");
    SendMessageW(h,WM_LBUTTONDBLCLK,MK_LBUTTON,MAKELPARAM(int((chart.X+chart.Width*.5)*nmr.dpi/96),int((chart.Y+chart.Height*.5)*nmr.dpi/96)));require(nmr.chartZoom==1&&nmr.chartFocus<0,"chart double click reset");
    // Repaint both interactive previews at two DPI scales. The completed buffer
    // must match a fresh render and be reused across same-size frames.
    auto equalPixels=[&](Bitmap& left,Bitmap& right){
        Rect rect(0,0,left.GetWidth(),left.GetHeight());BitmapData a={},b={};
        require(left.LockBits(&rect,ImageLockModeRead,PixelFormat32bppRGB,&a)==Ok,"lock frame");
        require(right.LockBits(&rect,ImageLockModeRead,PixelFormat32bppRGB,&b)==Ok,"lock reference");bool equal=true;
        for(int y=0;y<rect.Height;++y)if(std::memcmp((char*)a.Scan0+y*a.Stride,(char*)b.Scan0+y*b.Stride,size_t(rect.Width)*4))equal=false;
        left.UnlockBits(&a);right.UnlockBits(&b);return equal;
    };
    HDC dc=GetDC(h);RECT client;GetClientRect(h,&client);Bitmap* retained=nullptr;
    ShowWindow(h,SW_SHOWNOACTIVATE);
    UpdateWindow(h);
    nmr.resetChart();
    nmr.paint(h,dc);
    require(nmr.structureHits.size()==2&&nmr.structureHits[0].row==0&&nmr.structureHits[1].row==0,"both equivalent labels use the peak row");
    require(nmr.chartTools.size()>=4,"chart header tools rendered");
    {auto clickTool=[&](int toolId){
        for(const auto& tool:nmr.chartTools)if(tool.id==toolId){
            int x=nmr.px(int(tool.rect.X+tool.rect.Width*.5f)),y=nmr.px(int(tool.rect.Y+tool.rect.Height*.5f));
            SendMessageW(h,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(x,y));
            SendMessageW(h,WM_LBUTTONUP,0,MAKELPARAM(x,y));return true;
        }return false;
    };
    require(clickTool(1)&&nmr.chartZoom>1,"chart + button zooms in");
    double zoomed=nmr.chartZoom;
    require(clickTool(2)&&nmr.chartZoom<zoomed,"chart - button zooms out");
    require(clickTool(3)&&nmr.chartZoom==1&&nmr.chartFocus<0,"chart reset button restores full range");
    require(clickTool(4)&&nmr.hzAxis,"chart axis pill toggles Hz");
    require(clickTool(4)&&!nmr.hzAxis,"chart axis pill toggles back to ppm");}
    {const auto& pill=nmr.structureHits[0];
    int pxClick=nmr.px(int(pill.bounds.X+pill.bounds.Width*.5f)),pyClick=nmr.px(int(pill.bounds.Y+pill.bounds.Height*.5f));
    SendMessageW(h,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(pxClick,pyClick));
    SendMessageW(h,WM_LBUTTONUP,0,MAKELPARAM(pxClick,pyClick));
    require(nmr.chartFocus==0&&(ListView_GetItemState(nmr.list,0,LVIS_SELECTED)&LVIS_SELECTED)!=0,"clicking atom pill focuses its peak");
    SendMessageW(h,WM_COMMAND,738,0);
    require(nmr.chartFocus<0&&ListView_GetSelectedCount(nmr.list)==0,"full spectrum clears selection");}
    auto moveOver=[&](const NmrDialog::HoverArea& target){
        int x=nmr.px(int(target.bounds.X+target.bounds.Width*.5f)),y=nmr.px(int(target.bounds.Y+target.bounds.Height*.5f));
        SendMessageW(h,WM_MOUSEMOVE,0,MAKELPARAM(x,y));
    };
    auto hoverSecondPeak=[&](){
        ListView_EnsureVisible(nmr.list,1,FALSE);
        RECT item={};require(ListView_GetItemRect(nmr.list,1,&item,LVIR_BOUNDS),"second peak table row exists");
        SendMessageW(nmr.list,WM_MOUSEMOVE,0,MAKELPARAM(7,(item.top+item.bottom)/2));
    };
    hoverSecondPeak();
    require(nmr.hoverRow==1&&nmr.chartFocus<0,"hovering table picks a row without zooming");
    for(auto target:nmr.structureHits){
        moveOver(target);require(nmr.hoverRow==0,"either equivalent label activates its assignment");
        SendMessageW(h,WM_MOUSELEAVE,0,0);require(nmr.hoverRow==-1,"leaving a label clears highlight");
    }
    nmr.chartFocus=0;nmr.paint(h,dc);int hoveredLines=0;
    for(auto target:nmr.chartHits)if(target.row==0){
        moveOver(target);require(nmr.hoverRow==0,"each component of a resolved multiplet activates its assignment");++hoveredLines;
    }
    auto frame=nmr.chartGroupFrame(chart.X+42,chart.Y+16,chart.GetRight()-20,chart.GetBottom()-32);
    for(const auto& hit:nmr.chartHits)if(hit.row==0)
        require(hit.bounds.X>=frame.X&&hit.bounds.GetRight()<=frame.GetRight()&&hit.bounds.Y>=frame.Y,"one frame encloses every split line");
    hoverSecondPeak();
    require(nmr.hoverRow==1,"off-screen peak row is hovered");
    nmr.paint(h,dc);
    require(nmr.chartFocus==0&&std::any_of(nmr.chartHits.begin(),nmr.chartHits.end(),[](const NmrDialog::HoverArea& hit){return hit.row==1;}),"off-screen hovered peak is visible while preserving the selected zoom");
    SendMessageW(nmr.list,WM_MOUSELEAVE,0,0);
    require(hoveredLines==4&&ListView_GetSelectedCount(nmr.list)==0,"hover preserves selection for the complete quartet");
    nmr.simulate=true;nmr.longRange=false;nmr.simulated={{3.62,1,0,{}},{3.68,2,0,{1}},{1.18,1,1,{}}};
    nmr.hoverRow=0;nmr.paint(h,dc);
    require(nmr.chartHits.size()==3&&!nmr.chartGroupFrame(chart.X+42,chart.Y+16,chart.GetRight()-20,chart.GetBottom()-32).IsEmptyArea(),
            "simulated multiplet keeps one enclosing assignment frame");
    nmr.hoverRow=1;
    require(!nmr.chartGroupFrame(chart.X+42,chart.Y+16,chart.GetRight()-20,chart.GetBottom()-32).IsEmptyArea(),
            "mixed transition also belongs to its second peak-table row");
    nmr.resetChart();nmr.longRange=true;nmr.longRangePartners[0].insert(22);
    nmr.hoverRow=1;nmr.paint(h,dc);
    const auto mainFrame=nmr.chartGroupFrame(chart.X+42,chart.Y+48,chart.GetRight()-20,chart.GetBottom()-32);
    require(nmr.chartHits.size()==3&&!mainFrame.IsEmptyArea()&&mainFrame.Width<60.f,
            "long-range hover surrounds the primary peak without spanning a distant shared transition");
    require(nmr.isCoupledAtom(0,22)&&!nmr.isCoupledAtom(0,11)&&!nmr.isCoupledAtom(1,22),
            "only source atoms mapped to the hovered long-range assignment are marked");
    nmr.longRange=false;nmr.longRangePartners.clear();nmr.simulate=false;nmr.simulated.clear();nmr.hoverRow=-1;
    SendMessageW(h,WM_MOUSELEAVE,0,0);nmr.resetChart();nmr.paint(h,dc);ValidateRect(h,nullptr);
    auto beforeBurst=nmr.chartFrames;
    for(int i=0;i<12;++i){
        wheel(chart.X+chart.Width*.55,chart.Y+chart.Height*.5);
        UpdateWindow(h);
    }
    require(nmr.wheelFramePending&&nmr.chartFrames==beforeBurst,"rapid wheel input coalesced");
    require(std::abs(nmr.chartZoom-std::pow(1.25,12))<1e-8,"all wheel steps applied");
    DWORD deadline=GetTickCount()+500;
    while(nmr.wheelFramePending&&int(deadline-GetTickCount())>0){
        MSG timer;
        if(PeekMessageW(&timer,h,WM_TIMER,WM_TIMER,PM_REMOVE))DispatchMessageW(&timer);
        else Sleep(1);
    }
    UpdateWindow(h);
    require(!nmr.wheelFramePending&&nmr.chartFrames==beforeBurst+1,"final zoom frame presented");
    for(UINT scale:{96u,144u}){nmr.dpi=scale;
        for(int frame=0;frame<6;++frame){nmr.chartZoom=1+frame*.25;nmr.chartCenter=3;nmr.structureZoom=1+frame*.1;nmr.structurePan=Vec2(frame*4,-frame*2);
            nmr.paint(h,dc);require(nmr.paintBuffer!=nullptr,"completed offscreen frame");if(retained)require(retained==nmr.paintBuffer.get(),"same-size paint reuses buffer");retained=nmr.paintBuffer.get();
            Bitmap expected(client.right,client.bottom,PixelFormat32bppRGB);{Graphics graphics(&expected);nmr.paintContent(graphics,client.right,client.bottom);}require(equalPixels(*nmr.paintBuffer,expected),"buffer equals complete reference frame");
        }
        nmr.previewRects(h,&chart,&molecule);ValidateRect(h,nullptr);nmr.invalidatePreview(h,1);RECT dirty;require(GetUpdateRect(h,&dirty,FALSE)&&dirty.left==LONG(std::floor(chart.X*scale/96))&&dirty.right==LONG(std::ceil(chart.GetRight()*scale/96)),"chart repaint excludes structure and controls");
        ValidateRect(h,nullptr);nmr.invalidatePreview(h,2);require(GetUpdateRect(h,&dirty,FALSE)&&dirty.left==LONG(std::floor(molecule.X*scale/96))&&dirty.right==LONG(std::ceil(molecule.GetRight()*scale/96)),"structure repaint excludes chart and controls");
    }
    ShowWindow(h,SW_HIDE);ReleaseDC(h,dc);nmr.dpi=96;nmr.structureZoom=1;nmr.structurePan=Vec2();nmr.resetChart();
    SendMessageW(GetDlgItem(h,732),CB_SETCURSEL,0,0);nmr.applyConditions(h);require(nmr.solventIndex==1&&SendMessageW(GetDlgItem(h,732),CB_GETCURSEL,0,0)==1,"unspecified solvent resolves to CDCl3");
    DestroyWindow(h);if(nmr.font){DeleteObject(nmr.font);nmr.font=0;}
    Bitmap image(1400,650,PixelFormat32bppARGB);Graphics g(&image);g.Clear(Color::White);g.SetSmoothingMode(SmoothingModeAntiAlias);g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    nmr.drawChart(g,RectF(20,20,1300,260),false);nmr.chartFocus=0;nmr.drawChart(g,RectF(20,320,1300,260));
    UINT count=0,size=0;GetImageEncodersSize(&count,&size);std::vector<uint8_t> buffer(size);auto codecs=reinterpret_cast<ImageCodecInfo*>(buffer.data());GetImageEncoders(count,size,codecs);bool saved=false;
    for(UINT i=0;i<count;++i)if(codecs[i].MimeType&&wcscmp(codecs[i].MimeType,L"image/png")==0){saved=image.Save(W(dir+"/nmr-chart.png").c_str(),&codecs[i].Clsid,0)==Ok;break;}
    if(!saved)throw std::runtime_error("save chart image");
    require(nmr.writeReport(W(dir+"/nmr-report.png")),"report export");require(nmr.csv().find(L"assumed_coupling_hz")!=std::wstring::npos,"CSV identifies assumed J");
    nmr.carbon=true;nmr.chartFocus=-1;nmr.chartZoom=1;nmr.chartRange(true,&low,&high);originalSpan=high-low;nmr.zoomChart(rangeRect,300,2);nmr.chartRange(true,&low,&high);require(std::abs((high-low)*2-originalSpan)<1e-8,"carbon chart zoom");require(nmr.csv().find(L"assumed_coupling_hz")==std::wstring::npos,"carbon CSV unchanged");
    {
        Nmr2dDialog nmr2d;
        const std::string cosyPayload="NMR2D\t1\nexperiment\tCOSY\nsolvent\tcdcl3\nformula\tC2H6O\nhetero\t0\nx_axis\t¹H\ny_axis\t¹H\nx_range\t0.680000\t4.150000\ny_range\t0.680000\t4.150000\nnote\t按键连关系推断候选相关峰。 化学位移由 CSP5 预测，边际一维谱为模型位移示意，峰高与点大小不表示实验峰强。\npoint\t1.180000\t1.180000\npoint\t1.180000\t3.650000\npoint\t3.650000\t1.180000\nsvg\t<svg xmlns=\"http://www.w3.org/2000/svg\"></svg>\n";
        require(nmr2d.parse(cosyPayload)&&nmr2d.experiment=="COSY"&&!nmr2d.hetero&&nmr2d.xAxis=="¹H"&&nmr2d.yAxis=="¹H"&&nmr2d.points.size()==3&&!nmr2d.svg.empty(),"parse 2D COSY payload");
        require(!nmr2d.hasModelXPeaks&&!nmr2d.hasModelYPeaks&&nmr2d.xPeaks.size()==2&&nmr2d.yPeaks.size()==2,"legacy 2D payload falls back to unique correlation trace peaks");
        Nmr2dDialog emptyHmbc;
        require(emptyHmbc.parse("NMR2D\t1\nexperiment\tHMBC\nsolvent\tcdcl3\nformula\tCH4\nhetero\t1\nx_axis\t¹H\ny_axis\t¹³C\nx_range\t-0.3\t0.7\ny_range\t-7.0\t3.0\nnote\t按键连关系推断候选相关峰。\nx_peak\t0.230000\t4.0000\ny_peak\t-2.300000\t1.0000\nsvg\t<svg></svg>\n")&&emptyHmbc.hetero&&emptyHmbc.points.empty()&&emptyHmbc.xPeaks.size()==1&&emptyHmbc.yPeaks.size()==1,"parse empty 2D HMBC payload with modeled 1D traces");
        Nmr2dDialog bad2d;
        require(!bad2d.parse("NMR1H\t1\n")&&!bad2d.parse("NMR2D\t1\nexperiment\tINVALID\nx_range\t0\t10\ny_range\t0\t10\n"),"reject invalid 2D payload");
        nmr2d.loaded=true;
        WNDCLASSEXW wc2d={};wc2d.cbSize=sizeof(wc2d);wc2d.style=CS_DBLCLKS;wc2d.lpfnWndProc=Nmr2dDialog::proc;wc2d.hInstance=GetModuleHandleW(0);wc2d.lpszClassName=L"Nmr2dVisualCheckWindow";RegisterClassExW(&wc2d);
        HWND h2d=CreateWindowExW(0,wc2d.lpszClassName,L"NMR 2D test",WS_OVERLAPPEDWINDOW,0,0,960,680,nullptr,nullptr,wc2d.hInstance,&nmr2d);
        require(h2d!=nullptr,"create 2D NMR window");
        require(SendMessageW(h2d,WM_ERASEBKGND,0,0)==1,"2D window suppresses background erase");
        require(IsWindowEnabled(GetDlgItem(h2d,761))!=FALSE,"2D export SVG button enabled when SVG ready");
        HDC dc2d=GetDC(h2d);nmr2d.paint(h2d,dc2d);require(nmr2d.paintBuffer!=nullptr,"2D offscreen paint succeeds");ReleaseDC(h2d,dc2d);
        RECT rc2d;GetClientRect(h2d,&rc2d);
        const float w2d=rc2d.right*96.f/nmr2d.dpi,h2dLog=rc2d.bottom*96.f/nmr2d.dpi;
        RectF area2d=nmr2d.plotArea(w2d,h2dLog);
        RectF top2d=nmr2d.topTraceArea(w2d,h2dLog);
        RectF left2d=nmr2d.leftTraceArea(w2d,h2dLog);
        require(std::abs(top2d.X-area2d.X)<1e-4f&&std::abs(top2d.Width-area2d.Width)<1e-4f&&top2d.GetBottom()<area2d.Y,"2D top 1D trace aligns horizontally with map");
        require(std::abs(left2d.Y-area2d.Y)<1e-4f&&std::abs(left2d.Height-area2d.Height)<1e-4f&&left2d.GetRight()<area2d.X,"2D left 1D trace aligns vertically with map");
        require(nmr2d.mapXToScreen(top2d,nmr2d.baseXHi)<nmr2d.mapXToScreen(top2d,nmr2d.baseXLo)&&nmr2d.mapYToScreen(left2d,nmr2d.baseYLo)<nmr2d.mapYToScreen(left2d,nmr2d.baseYHi),"2D trace axis directions match NMR convention");
        POINT wheelPt={LONG((area2d.X+area2d.Width*.5f)*nmr2d.dpi/96.f),LONG((area2d.Y+area2d.Height*.5f)*nmr2d.dpi/96.f)};
        ClientToScreen(h2d,&wheelPt);
        SendMessageW(h2d,WM_MOUSEWHEEL,MAKEWPARAM(0,WHEEL_DELTA),MAKELPARAM(wheelPt.x,wheelPt.y));
        require(nmr2d.viewZoom>1.0,"2D wheel zoom increases zoom");
        require(std::abs(nmr2d.mapXToScreen(top2d,1.18)-nmr2d.mapXToScreen(area2d,1.18))<1e-4f&&std::abs(nmr2d.mapYToScreen(left2d,3.65)-nmr2d.mapYToScreen(area2d,3.65))<1e-4f,"2D traces share zoomed ppm transform");
        POINT topWheelPt={LONG((top2d.X+top2d.Width*.4f)*nmr2d.dpi/96.f),LONG((top2d.Y+top2d.Height*.5f)*nmr2d.dpi/96.f)};
        ClientToScreen(h2d,&topWheelPt);
        double zoomBeforeTop=nmr2d.viewZoom;
        SendMessageW(h2d,WM_MOUSEWHEEL,MAKEWPARAM(0,WHEEL_DELTA),MAKELPARAM(topWheelPt.x,topWheelPt.y));
        require(nmr2d.viewZoom>zoomBeforeTop,"wheel over marginal trace shares zoom");
        int midX=int((area2d.X+area2d.Width*.5f)*nmr2d.dpi/96.f),midY=int((area2d.Y+area2d.Height*.5f)*nmr2d.dpi/96.f);
        SendMessageW(h2d,WM_LBUTTONDBLCLK,MK_LBUTTON,MAKELPARAM(midX,midY));
        require(std::abs(nmr2d.viewZoom-1.0)<1e-8,"2D double click resets zoom");
        float ptX=nmr2d.mapXToScreen(area2d,nmr2d.points[1].x);
        float ptY=nmr2d.mapYToScreen(area2d,nmr2d.points[1].y);
        SendMessageW(h2d,WM_MOUSEMOVE,0,MAKELPARAM(int(ptX*nmr2d.dpi/96.f),int(ptY*nmr2d.dpi/96.f)));
        require(nmr2d.hoverPoint==1&&nmr2d.hasHoverCursor&&nmr2d.hoverXPeak>=0&&nmr2d.hoverYPeak>=0,"2D hover snaps to correlation point and links both marginal peaks");
        require(std::abs(nmr2d.xPeaks[size_t(nmr2d.hoverXPeak)].ppm-1.18)<1e-4&&std::abs(nmr2d.yPeaks[size_t(nmr2d.hoverYPeak)].ppm-3.65)<1e-4,"2D COSY hover maps to matching 1H peaks on both traces");
        {std::wstring readout=nmr2d.hoveredReadoutText();require(readout.find(L"\u00B9H")!=std::wstring::npos&&readout.find(L"1.180")!=std::wstring::npos&&readout.find(L"3.650")!=std::wstring::npos,"2D COSY hover readout shows both 1H ppm values");}
        dc2d=GetDC(h2d);nmr2d.paint(h2d,dc2d);ReleaseDC(h2d,dc2d);
        SendMessageW(h2d,WM_MOUSELEAVE,0,0);
        require(nmr2d.hoverPoint<0&&nmr2d.hoverXPeak<0&&nmr2d.hoverYPeak<0&&!nmr2d.hasHoverCursor&&nmr2d.hoveredReadoutText().empty(),"2D leave clears hover and linked trace highlights");
        // Heteronuclear HSQC payload with an extra quaternary carbonyl 13C peak outside the correlation-point set.
        const std::string hsqcPayload="NMR2D\t1\nexperiment\tHSQC\nsolvent\tcdcl3\nformula\tC4H8O2\nhetero\t1\nx_axis\t¹H\ny_axis\t¹³C\nx_range\t0.760000\t4.620000\ny_range\t9.200000\t176.100000\nnote\t按键连关系推断候选相关峰。 化学位移由 CSP5 预测，边际一维谱为模型位移示意，峰高与点大小不表示实验峰强。\nx_peak\t4.120000\t2.0000\t3\t1.260000\nx_peak\t2.050000\t3.0000\t0\t0.000000\nx_peak\t1.260000\t3.0000\t2\t4.120000\ny_peak\t171.100000\t1.0000\ny_peak\t60.400000\t1.0000\ny_peak\t21.000000\t1.0000\ny_peak\t14.200000\t1.0000\npoint\t1.260000\t14.200000\npoint\t2.050000\t21.000000\npoint\t4.120000\t60.400000\nsvg\t<svg xmlns=\"http://www.w3.org/2000/svg\"></svg>\n";
        require(nmr2d.parse(hsqcPayload)&&nmr2d.hetero&&nmr2d.xAxis=="¹H"&&nmr2d.yAxis=="¹³C","parse HSQC payload with 1H top and 13C left axes");
        require(nmr2d.hasModelXPeaks&&nmr2d.hasModelYPeaks&&nmr2d.xPeaks.size()==3&&nmr2d.yPeaks.size()==4&&nmr2d.points.size()==3,"HSQC retains quaternary 13C peak outside correlation points");
        require(std::abs(2.0*nmr2d.axisHalfWidthPpm(false)*nmr2d.axisNucleusMHz(false)-1.0)<1e-12&&std::abs(2.0*nmr2d.axisHalfWidthPpm(true)*nmr2d.axisNucleusMHz(true)-1.0)<1e-12,"2D marginal traces reuse 1 Hz FWHM profile");
        require(nmr2d.traceLines(false).size()==8&&nmr2d.traceLines(true).size()==4,"1H trace expands first-order multiplets while 13C remains unsplit");
        float hsqcX=nmr2d.mapXToScreen(area2d,4.12),hsqcY=nmr2d.mapYToScreen(area2d,60.4);
        SendMessageW(h2d,WM_MOUSEMOVE,0,MAKELPARAM(int(hsqcX*nmr2d.dpi/96.f),int(hsqcY*nmr2d.dpi/96.f)));
        require(nmr2d.hoverPoint==2&&nmr2d.hoverXPeak==0&&nmr2d.hoverYPeak==1,"HSQC hover snaps and maps to exact 1H and 13C marginal peaks");
        {std::wstring readout=nmr2d.hoveredReadoutText();require(readout.find(L"\u00B9H")!=std::wstring::npos&&readout.find(L"\u00B9\u00B3C")!=std::wstring::npos&&readout.find(L"4.120")!=std::wstring::npos&&readout.find(L"60.40")!=std::wstring::npos,"HSQC hover readout includes both 1H and 13C nucleus/ppm values");}
        dc2d=GetDC(h2d);nmr2d.paint(h2d,dc2d);ReleaseDC(h2d,dc2d);
        SendMessageW(h2d,WM_MOUSELEAVE,0,0);
        require(nmr2d.hoverPoint<0&&nmr2d.hoverXPeak<0&&nmr2d.hoverYPeak<0&&!nmr2d.hasHoverCursor,"HSQC leave clears hover state");
        DestroyWindow(h2d);
    }
    std::ofstream(dir+"/nmr-chart-check.json")<<"{\"default_cdcl3_400mhz\":true,\"unspecified_cdcl3\":true,\"buffered_preview\":true,\"no_background_erase\":true,\"preview_only_repaint\":true,\"dpi_96_144\":true,\"parsing\":true,\"quartet_triplet_intensities\":true,\"hz_spacing\":true,\"strong_coupling_omitted\":true,\"full_chart\":true,\"focused_chart\":true,\"wheel_zoom\":true,\"structure_pan\":true,\"double_click_reset\":true,\"report_full_range\":true,\"report_export\":true,\"carbon_zoom\":true,\"segmented_tabs\":true,\"chart_toolbar_buttons\":true,\"atom_click_select\":true,\"confidence_column\":true,\"footer_layout\":true,\"nmr_2d_viewer\":true}";
}

