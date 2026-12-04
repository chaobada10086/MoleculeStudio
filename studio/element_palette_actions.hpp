#pragma once
void App::initializeElements(){
    elements.attach(h);
    elements.choose=[this](int z){selectElement(z);};
    elements.recolor=[this](int z){recolorElement(z);};
}
void App::selectElement(int z){
    if(textEditor.active&&!finishText(true))return;
    s.cancel();if(patternPlacing)cancelPatternPlacement();if(ringPlacing)cancelRingPlacement();if(bioPlacing)cancelBioPlacement();
    execute(Button("","","","chooseSelectionTool_Marquee"));
    if(modelPanel.hwnd){modelPanel.interaction="modelDraw";s.selected.clear();}
    elements.active=z;elements.refresh();
    std::vector<ObjectId> atoms;for(auto ref:studioio::expanded(s.doc,s.selected))if(ref.kind==ObjectKind::Atom&&s.doc.atoms().alive(ref.id))atoms.push_back(ref.id);
    if(!atoms.empty()){
        error(s.submit(Command("设置元素",kInvalidateStructure|kInvalidateGeometry|kInvalidateSemantics|kInvalidateAppearance,[atoms,z,mass=elements.isotope](CommandContext& c){
            for(auto id:atoms){auto result=chemistry::setElementCommand(id,z).execute(c);if(!result.ok())return result;}
            auto iso=chemistry::setIsotopeCommand(atoms,mass).execute(c);return iso.ok()?CommandResult::success():iso;}),"设置元素"));
    }
    auto message=studio_i18n::tr(L"元素 %s：点击画布添加或替换原子，Esc 退出");auto slot=message.find(L"%s");if(slot!=std::wstring::npos)message.replace(slot,2,W(elementpalette::Palette::symbol(z)));status=U(message);updateInfo();invalidate();SetFocus(canvas);
}
void App::placeElement(Vec2 point){
    const int z=elements.active;if(!z)return;auto target=s.nearestAtom(point,s.snapRadiusDevice());
    error(s.submit(Command("绘制元素",kInvalidateStructure|kInvalidateGeometry|kInvalidateSemantics|kInvalidateAppearance,[target,z,point,mass=elements.isotope](CommandContext& c){
        auto id=target;if(id==kInvalidObjectId){auto e=c.document.addAtom(point,z,&id);if(!e.ok())return CommandResult::fail(e.code,e.message);}else{auto result=chemistry::setElementCommand(id,z).execute(c);if(!result.ok())return result;}
        auto iso=chemistry::setIsotopeCommand({id},mass).execute(c);return iso.ok()?CommandResult::success():iso;}),"绘制元素"));
    updateInfo();invalidate();
}
void App::recolorElement(int z){
    // All editor tabs share the settings but own separate cached scenes.
    EnumThreadWindows(GetCurrentThreadId(),[](HWND top,LPARAM)->BOOL{
        auto refresh=[](HWND window,LPARAM)->BOOL{
            wchar_t cls[64]={};GetClassNameW(window,cls,64);
            if(wcscmp(cls,L"MoleculeStudioShell")==0)SendMessageW(window,WM_APP+183,0,0);
            return TRUE;
        };
        refresh(top,0);EnumChildWindows(top,refresh,0);return TRUE;
    },0);
    invalidate();
}
void App::elementPaletteCheck(const std::string& dir){
    auto require=[](bool ok,const char* why){if(!ok)throw std::runtime_error(why);};
    if(std::getenv("MOLECULE_STUDIO_MODEL_TOOLS_CHECK")){
        ObjectId ids[5],edge;
        Vec2 points[]={{0,0},{25,0},{40,20},{65,20},{80,40}};
        for(int i=0;i<5;++i){s.doc.addAtom(points[i],6,&ids[i]);if(i)s.doc.addBond(ids[i-1],ids[i],&edge);}
        s.refresh();s.selected=s.all();setupModel();
        auto& m=modelPanel;
        require(m.smallerSide(ids[1])==std::set<ObjectId>({ids[0],ids[1]}),"drag smaller chain side");
        {
            Document imported=*m.doc;
            ModelPanel preview;preview.doc=&imported;
            for(int i=0;i<5;++i){
                imported.extensions(ObjectRef(ObjectKind::Atom,ids[i])).set("studio.atom.z",std::to_string(i+1));
                if(i%2==0){preview.offsets[ids[i]]=Vec2(3,4);preview.depth[ids[i]]=20+i;}
            }
            auto saved=preview.modelDocument();
            for(int i=0;i<5;++i){
                const auto* z=saved.extensions(ObjectRef(ObjectKind::Atom,ids[i])).findValue("studio.atom.z");
                require(z&&std::abs(atof(z->c_str())-(i%2==0?20+i:i+1))<1e-6,"snapshot retains moved and untouched atom depths");
            }
        }
        m.measuredAtoms={ids[0],ids[1]};
        double distance=25./m.units();std::ostringstream expected;expected<<std::fixed<<std::setprecision(2)<<distance<<" Å";
        require(m.measurement().find(expected.str())!=std::string::npos,"known coordinate separation in angstroms");
        m.measuredAtoms.clear();m.showDraft=true;UpdateWindow(m.hwnd);
        auto click=[&](int i){
            auto hit=m.hits.at(ids[i]).screen;auto pos=MAKELPARAM(int(hit.x),int(hit.y));
            SendMessageW(m.hwnd,WM_LBUTTONDOWN,MK_LBUTTON,pos);SendMessageW(m.hwnd,WM_LBUTTONUP,0,pos);
        };
        auto ribbonClick=[&](const std::string& id){
            for(const auto& group:visibleGroups())for(const auto& b:group.items)if(b.id==id){
                require(b.enabled&&b.r.X>=0,"3D ribbon action is available");
                auto at=MAKELPARAM(int((b.r.X+b.r.Width/2)*scale),int((b.r.Y+b.r.Height/2)*scale));
                SendMessageW(h,WM_LBUTTONDOWN,MK_LBUTTON,at);SendMessageW(h,WM_LBUTTONUP,0,at);return;
            }
            throw std::runtime_error("missing 3D ribbon action "+id);
        };
        auto snapshot=[&](const char* name){
            RedrawWindow(h,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN|RDW_UPDATENOW);
            Bitmap capture(width,height,PixelFormat32bppRGB);
            {Graphics graphics(&capture);auto target=graphics.GetHDC();PrintWindow(h,target,3);graphics.ReleaseHDC(target);}
            CLSID png;CLSIDFromString(L"{557CF406-1A04-11D3-9A73-0000F81EF32E}",&png);capture.Save(W(dir+name).c_str(),&png,nullptr);
        };
        require(IsWindowVisible(m.viewBar)&&m.interaction=="modelRotate","3D rail opens with original rotation mode");
        auto childrenFit=[&](HWND parent,const std::vector<int>& ids){
            RECT border;GetWindowRect(parent,&border);
            for(int id:ids){RECT item;GetWindowRect(GetDlgItem(parent,id),&item);
                require(item.left>=border.left&&item.top>=border.top&&item.right<=border.right&&item.bottom<=border.bottom&&item.right>item.left,"3D native controls fit allocated ribbon/rail bounds");}
        };
        childrenFit(m.viewBar,{601,602,603,604});
        for(int index:{1,2,3,0}){
            if(index==2)m.zoom=2;
            SendMessageW(GetDlgItem(m.viewBar,601+index),BM_CLICK,0,0);
            if(index==2)require(m.zoom==1,"rail fit resets model scale");
            else require(m.modelSelected(groups.front().items[index]),"rail selection matches home ribbon");
        }
        ribbonClick("modelPan");require(m.modelSelected(ModelPanel::viewTools()[1]),"home command updates 3D rail");snapshot("/model-home.png");
        auto card=MAKELPARAM(int((infoRect.X+infoRect.Width/2)*scale),int((infoRect.Y+infoRect.Height/2)*scale));
        auto savedSelection=s.selected;s.selected.clear();updateInfo();
        for(int mode=0;mode<3;++mode){
            for(int i=0;i<mode+2;++i){UpdateWindow(m.hwnd);click(i);}
            require(m.measuredAtoms.size()==size_t(mode+2),"pan tool selects measurement atoms on click");
            auto ordered=m.measuredAtoms;
            SendMessageW(h,WM_MOUSEMOVE,0,card);showToolTip();
            require(hover=="molecule-info"&&toolTipText==studio_i18n::tr(L"点击编辑测量值"),"3D card measurement tooltip independent of 2D selection");
            SendMessageW(h,WM_LBUTTONDOWN,MK_LBUTTON,card);SendMessageW(h,WM_LBUTTONUP,0,card);
            require(ribbonTab==2&&m.editor&&m.mode==mode&&m.picks==ordered,"measurement opens corresponding geometry mode with original order");
            auto field=GetDlgItem(m.editor,104);
            require(GetFocus()==field&&HIWORD(SendMessageW(field,EM_GETSEL,0,0))==GetWindowTextLengthW(field)&&LOWORD(SendMessageW(field,EM_GETSEL,0,0))==0,"whole value selected for typing");
            const wchar_t* replacement=mode==0?L"1.45":mode==1?L"115":L"45";
            for(auto cp= replacement;*cp;++cp)SendMessageW(field,WM_CHAR,*cp,0);
            SendMessageW(field,WM_KEYDOWN,VK_RETURN,0);
            double resulting;ModelPanel::V axis,pivot;
            require(m.measure(resulting,axis,pivot)&&std::abs(resulting-wcstod(replacement,nullptr))<1e-6,"typing overwrites selection and Enter applies geometry");
            m.step(false);ribbonClick("geoFinish");switchTab(0);ribbonClick("modelPan");
        }
        UpdateWindow(m.hwnd);click(0);
        auto beforePan=m.xyz(ids[1]);auto dragPoint=m.hits.at(ids[1]).screen;
        for(auto pt:{POINT{LONG(dragPoint.x),LONG(dragPoint.y)},POINT{3,3}}){
            auto pos=MAKELPARAM(pt.x,pt.y);auto dx=m.panX;
            SendMessageW(m.hwnd,WM_LBUTTONDOWN,MK_LBUTTON,pos);
            SendMessageW(m.hwnd,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(pt.x+1,pt.y+1));
            require(m.panX==dx,"click jitter does not pan");
            SendMessageW(m.hwnd,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(pt.x+28,pt.y+11));
            SendMessageW(m.hwnd,WM_LBUTTONUP,0,MAKELPARAM(pt.x+28,pt.y+11));
            require(m.panX>dx&&m.measuredAtoms==std::vector<ObjectId>{ids[0]}&&(m.xyz(ids[1])-beforePan).len()<1e-9,"pan drag preserves selections and geometry");
        }
        s.selected=savedSelection;updateInfo();ribbonClick("modelFit");
        switchTab(2);ribbonClick("modelChain");require(m.interaction=="modelChain","edit icon selects branch tool");
        for(auto pair:{std::make_pair("geoAngle",1),std::make_pair("geoTorsion",2),std::make_pair("geoMol",3),std::make_pair("geoAtom",4),std::make_pair("geoLength",0)}){
            ribbonClick(pair.first);require(m.editor&&m.mode==pair.second&&GetDlgItem(m.editor,100)==nullptr,"geometry mode lives in the ribbon");
        }
        childrenFit(m.editor,{101,102,103,104,106,108});
        UpdateWindow(m.hwnd);click(0);click(1);require(m.geoAvailable(105),"ordered atom picks enable apply");
        SetDlgItemTextW(m.editor,104,L"1.4");ribbonClick("geoApply");double val=0;ModelPanel::V axis,pivot;
        require(m.measure(val,axis,pivot)&&std::abs(val-1.4)<1e-7,"geometry ribbon applies numeric input");
        ribbonClick("geoUndo");ribbonClick("geoRedo");snapshot("/model-geometry.png");ribbonClick("geoUndo");ribbonClick("geoClear");require(m.picks.empty(),"clear numeric picks");
        ribbonClick("geoFinish");require(!m.editor,"finish closes numeric fields");
        switchTab(0);UpdateWindow(m.hwnd);
        for(int i=0;i<5;++i){click(i);require(m.measuredAtoms.back()==ids[i],"click picks projected atom");if(i)require(!m.measurement().empty(),"measurement card text");}
        require(m.measuredAtoms.size()==4&&m.measuredAtoms.front()==ids[1],"last four selections");
        SendMessageW(m.hwnd,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(2,2));SendMessageW(m.hwnd,WM_LBUTTONUP,0,MAKELPARAM(2,2));
        require(m.measuredAtoms.empty(),"blank click clears measurement");
        switchTab(2);require(ribbonTab==2&&m.interaction=="modelSingle","edit tab enables atom drag");
        for(auto key:{VK_SPACE,VK_ESCAPE,VK_RETURN}){
            execute(Button("","","","@modelChain"));SendMessageW(m.hwnd,WM_KEYDOWN,key,0);
            require(m.interaction=="modelRotate","keyboard exits drag");
        }
        auto dragAtom=[&](int i){
            UpdateWindow(m.hwnd);auto p=m.hits.at(ids[i]).screen;
            SendMessageW(m.hwnd,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(int(p.x),int(p.y)));
            SendMessageW(m.hwnd,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(int(p.x)+10,int(p.y)+5));
            SendMessageW(m.hwnd,WM_LBUTTONUP,0,MAKELPARAM(int(p.x)+10,int(p.y)+5));
        };
        auto a0=m.xyz(ids[0]),a1=m.xyz(ids[1]),a2=m.xyz(ids[2]);
        execute(Button("","","","@modelSingle"));dragAtom(1);
        require((m.xyz(ids[1])-a1).len()>0.01&&(m.xyz(ids[0])-a0).len()<1e-8&&(m.xyz(ids[2])-a2).len()<1e-8,"drag one atom leaves neighbors fixed");
        m.step(false);
        execute(Button("","","","@modelChain"));dragAtom(1);
        require((m.xyz(ids[1])-a1).len()>0.01&&((m.xyz(ids[1])-a1)-(m.xyz(ids[0])-a0)).len()<1e-8&&(m.xyz(ids[2])-a2).len()<1e-8,"drag small fragment rigidly");
        m.step(false);
        switchTab(0);execute(Button("","","","@modelView"));
        RECT canvasRect,barRect;GetWindowRect(canvas,&canvasRect);GetWindowRect(elements.bar,&barRect);
        require(canvasRect.right==canvasRect.left&&barRect.right>barRect.left&&IsWindowVisible(elements.bar),"source hidden and periodic table retained");
        execute(Button("","","","@modelView"));execute(Button("","","","@modelBox"));
        RECT viewport;GetClientRect(m.hwnd,&viewport);
        SendMessageW(m.hwnd,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(1,1));
        SendMessageW(m.hwnd,WM_LBUTTONUP,0,MAKELPARAM(viewport.right-1,viewport.bottom-1));
        require(m.moving.size()==5,"box selects five atoms");
        SendMessageW(m.hwnd,WM_KEYDOWN,VK_DELETE,0);
        require(!s.doc.stats().aliveAtoms,"Delete removes boxed atoms");
        require(s.undo().ok(),"restore model for projected edits");invalidate();
        execute(Button("","","","@modelView"));
        UpdateWindow(m.hwnd);selectElement(7);click(0);UpdateWindow(m.hwnd);
        require(s.doc.atoms().alive(ids[0])->element==7&&s.doc.atoms().alive(ids[1])->element==6,"hidden 2D: targeted element replacement");
        auto gesture=[&](POINT a,POINT b){SendMessageW(m.hwnd,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(a.x,a.y));
            SendMessageW(m.hwnd,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(b.x,b.y));SendMessageW(m.hwnd,WM_LBUTTONUP,0,MAKELPARAM(b.x,b.y));UpdateWindow(m.hwnd);};
        auto bonds=s.doc.stats().aliveBonds;
        execute(Button("","","","chooseBondTool_Solid"));gesture({60,100},{100,140});
        require(s.doc.stats().aliveBonds>bonds,"3D bond gesture with 2D hidden");
        bonds=s.doc.stats().aliveBonds;
        execute(Button("","","","chooseRingTool_Cyclohexane"));gesture({60,300},{60,300});
        require(s.doc.stats().aliveBonds>=bonds+5,"3D ring gesture with 2D hidden");
        execute(Button("","","","chooseEdittingTool_Text"));click(4);
        require(textEditor.active&&textEditor.atom==ids[4]&&textEditor.alternateView==m.hwnd,"3D inline text is attached to clicked atom");
        SetWindowTextW(textEditor.hwnd,L"CO2Me");require(finishText(true),"commit functional group");
        invalidate();require(m.expandedModel&&m.doc->stats().aliveAtoms>s.doc.stats().aliveAtoms,"abbreviation expands in 3D");
        std::ofstream(dir+"/model-tools.txt")<<"PASS: smaller branch, ordered measurements, clear, edit tab, exit key, source toggle, box deletion, targeted element, bonds, rings, abbreviation.";
        return;
    }
    auto saved=elementpalette::settings();struct Restore{elementpalette::Settings original;~Restore(){elementpalette::settings()=original;elementpalette::settings().save();}} restore{saved};
    std::set<std::pair<int,int>> positions;for(int z=1;z<=118;++z){auto p=elementpalette::Palette::cell(z);require(p.x>=0&&p.x<18&&p.y>=0&&p.y<10,"periodic table bounds");require(positions.insert({p.x,p.y}).second,"periodic table overlapping elements");require(elements.hit(22+p.x*42+19,76+p.y*42+19)==z,"periodic table hit testing");}
    // Exercise both the element table's placement path and the calculator's selection path.
    for(int z=1;z<=118;++z){
        s.doc=Document();s.selected.clear();s.refresh();elements.isotope=0;
        selectElement(z);placeElement(Vec2(0,0));
        auto id=s.doc.atoms().records().front().id;
        auto rows=yieldcalc::collect(s,{{ObjectKind::Atom,id}});
        const auto& e=chemistry::elementInfo(z);
        if(rows.size()!=1||!rows.front().formula.valid||rows.front().formula.averageMass<e.weight-.00001)
            throw std::runtime_error(std::string("calculator mass after periodic-table placement: ")+e.symbol);
        if(e.isMetal||e.valenceLow<0)require(std::abs(rows.front().formula.averageMass-e.weight)<.00001,"no implicit hydrogens on metals or isolated noble gases");
    }
    RECT c,b,v;GetWindowRect(canvas,&c);GetWindowRect(elements.bar,&b);GetWindowRect(vbar,&v);require(c.right==b.left&&b.right==v.left,"palette between canvas and scrollbar");
    s.doc=Document();s.selected.clear();s.refresh();elementpalette::settings().colors[8]=0xD32F2FFFu;selectElement(8);placeElement(Vec2(0,0));require(s.doc.stats().aliveAtoms==1,"element placement");auto id=s.doc.atoms().records().front().id;require(s.doc.atoms().alive(id)->element==8,"oxygen placed");
    auto hasInk=[&](ObjectRef ref,uint32_t ink){for(const auto& p:s.scene.primitives())if(p.source==ref&&p.style.fill.enabled&&p.style.fill.rgba==ink)return true;return false;};
    require(hasInk(ObjectRef(ObjectKind::Atom,id),0xD32F2FFFu),"oxygen rendered with palette ink");
    selectElement(7);placeElement(Vec2(0,0));require(s.doc.stats().aliveAtoms==1&&s.doc.atoms().alive(id)->element==7,"element replacement");require(s.undo().ok()&&s.doc.atoms().alive(id)->element==8,"element replacement undo");
    const uint32_t blue=0x305DDFFF;
    elementpalette::settings().colors[7]=blue;
    ObjectId caption,group,link;
    s.doc.addText(Vec2(0,50),12,"NH2",&caption);
    s.doc.addAtom(Vec2(32,0),6,&group);s.doc.addBond(id,group,&link);
    require(nicknames::apply(s.doc,group,"CONH2").ok(),"amide fixture");
    auto expansion=functional_groups::prepareExpansion(s.doc,group);
    std::vector<ObjectRef> inserted;functional_groups::applyExpansion(s.doc,expansion,inserted);s.refresh();
    require(hasInk(ObjectRef(ObjectKind::Text,caption),blue),"typed NH2 uses nitrogen ink");
    bool blueNitrogen=false;
    for(const auto& atom:s.doc.atoms().records())if(atom.isAlive()&&atom.element==7)
        blueNitrogen|=hasInk(ObjectRef(ObjectKind::Atom,atom.id),blue);
    require(blueNitrogen,"expanded amide nitrogen uses palette ink");
    auto& pins=elementpalette::settings().pins;pins.erase(std::remove(pins.begin(),pins.end(),16),pins.end());elements.selected=16;elements.action(1);require(elementpalette::settings().pinned(16),"pin element");elementpalette::Settings reload;require(reload.pinned(16)&&reload.color(8)==0xD32F2FFFu,"palette settings persist");
    elements.action(1);require(!elementpalette::settings().pinned(16),"unpin element");elementpalette::settings()=saved;require(elementpalette::settings().save(),"restore palette settings");
    int key=13*128+6;elements.pick(key);
    if(!elementpalette::settings().pinned(key))elements.action(1);
    require(elementpalette::Settings().pinned(key),"isotope pin reload");
    elements.offset=int(std::find(pins.begin(),pins.end(),key)-pins.begin());
    SendMessageW(elements.bar,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(10,int(48*elements.scale)));
    require(elements.active==6&&elements.isotope==13,"carbon-13 sidebar selection");
    elementpalette::settings()=saved;elementpalette::settings().save();elements.offset=0;
    elements.isotope=0;elements.active=0;elements.pick(key);elements.refresh();s.doc=Document();s.selected.clear();s.refresh();
    screenshot(dir+"/element-bar.png");elements.show();UpdateWindow(elements.table);
    RECT window;GetWindowRect(elements.table,&window);
    unsigned beforeMove=elements.tableRedraws;
    double moveStart=now();
    for(int i=0;i<60;++i){
        SetWindowPos(elements.table,nullptr,window.left+(i%12)*3,window.top+(i%8)*2,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
        InvalidateRect(elements.table,nullptr,FALSE);UpdateWindow(elements.table);
    }
    double moveMs=now()-moveStart;
    require(elements.tableRedraws==beforeMove,"moving an exposed table reuses the painted cells");
    SetWindowPos(elements.table,nullptr,window.left,window.top,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
    SendMessageW(elements.table,WM_KEYDOWN,VK_RIGHT,0);UpdateWindow(elements.table);
    require(elements.tableRedraws==beforeMove+1,"element selection refreshes the cached frame");
    SendMessageW(elements.table,WM_KEYDOWN,VK_LEFT,0);UpdateWindow(elements.table);
    std::ofstream(dir+"/periodic-table-move.json")<<"{\"moves\":60,\"cell_redraws\":0,\"total_ms\":"<<moveMs<<"}";
    RECT rc;GetClientRect(elements.table,&rc);HDC dc=GetDC(elements.table);Bitmap shot(rc.right,rc.bottom,PixelFormat32bppARGB);Graphics g(&shot);HDC target=g.GetHDC();elements.paint(elements.table,target,true);g.ReleaseHDC(target);ReleaseDC(elements.table,dc);CLSID png;CLSIDFromString(L"{557CF406-1A04-11D3-9A73-0000F81EF32E}",&png);shot.Save(W(dir+"/periodic-table.png").c_str(),&png,nullptr);ShowWindow(elements.table,SW_HIDE);
    for(int z:{53,13*128+6,118,81*128+35}){
        Bitmap preview(854,268,PixelFormat32bppARGB);
        {Graphics card(&preview);card.Clear(Color(255,247,249,252));card.ScaleTransform(2,2);card.TranslateTransform(-100,-68);elements.detail(card,z);}
        preview.Save(W(dir+"/card"+std::to_string(z)+".png").c_str(),&png,nullptr);
    }
    s.history.clear();ObjectId carbon,second,bond;
    s.doc.addAtom(Vec2(0,0),8,&id);s.doc.addAtom(Vec2(24,0),6,&carbon);s.doc.addAtom(Vec2(36,20),6,&second);
    s.doc.addBond(id,carbon,&bond);s.doc.addBond(carbon,second,&bond);s.refresh();
    auto terminal=s.doc.atoms().alive(id);require(terminal!=nullptr,"isotope test atom");
    pointerPixel=s.view().toDevice(terminal->position);pointerOverCanvas=true;
    require(shortcut('D',0,false),"deuterium shortcut handled");
    require(s.doc.atoms().alive(id)->element==1&&s.doc.atoms().alive(id)->semantics.isotope==2,"deuterium is hydrogen-2");
    require(s.undo().ok()&&s.doc.atoms().alive(id)->element==8,"isotope shortcut is one undo step");
    int expectedAtoms=int(s.doc.stats().aliveAtoms);
    modelPanel.create(h,s.doc);layout();
    require(IsWindow(modelPanel.hwnd),"3D child window exists");
    {RECT m,v,b;GetWindowRect(modelPanel.hwnd,&m);GetWindowRect(vbar,&v);GetWindowRect(hbar,&b);
    RECT tools;GetWindowRect(modelPanel.viewBar,&tools);require(tools.left==v.right&&m.left==tools.right&&m.bottom==b.bottom,"3D toolbar and viewport share pane boundary");}
    {
        auto& m=modelPanel;Document sample;ObjectId ids[6],bondId;
        Vec2 points[]={{0,0},{14,0},{20,12},{34,12},{60,0},{74,0}};
        for(int i=0;i<6;++i)sample.addAtom(points[i],6,&ids[i]);
        for(int i:{0,1,2,4})sample.addBond(ids[i],ids[i+1],&bondId);
        m.doc=&sample;
        auto dlg=CreateDialogParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(894),h,ModelPanel::geoDialog,(LPARAM)&m);
        require(dlg!=nullptr,"geometry dialog");
        RECT size;GetClientRect(m.hwnd,&size);auto dc=GetDC(m.hwnd);m.paint(dc,size.right,size.bottom);ReleaseDC(m.hwnd,dc);
        for(int i=0;i<2;++i){auto pt=m.hits.at(ids[i]).screen;
            SendMessageW(m.hwnd,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(int(pt.x),int(pt.y)));}
        require(m.complete()&&m.picks[0]==ids[0]&&m.picks[1]==ids[1],"3D screen picking");
        double targets[]={1.42,109.5,-63.};
        for(int i=0;i<3;++i){
            m.geoMode(i);m.picks.assign(ids,ids+i+2);
            require(!m.applyGeo(targets[i],0),"geometry edit");
            ModelPanel::V axis,pivot;double val;
            require(m.measure(val,axis,pivot)&&fabs(val-targets[i])<1e-7,"geometry target achieved");
        }
        m.updateGeo();TabCtrl_SetCurSel(GetDlgItem(dlg,100),2);
        RECT dr;GetClientRect(dlg,&dr);Bitmap img(dr.right,dr.bottom,PixelFormat32bppARGB);
        {Graphics gg(&img);auto dc2=gg.GetHDC();SendMessageW(dlg,WM_PRINT,(WPARAM)dc2,PRF_CLIENT|PRF_CHILDREN|PRF_ERASEBKGND);gg.ReleaseHDC(dc2);}
        img.Save(W(dir+"/geometry.png").c_str(),&png,nullptr);
        m.geoMode(3);m.picks={ids[4]};
        auto first=m.xyz(ids[3]);auto start=m.xyz(ids[4]);auto dist=(m.xyz(ids[5])-start).len();
        require(!m.applyGeo(2.,2)&&!m.applyGeo(90,5),"molecule transformation");
        require((m.xyz(ids[3])-first).len()<1e-8&&fabs((m.xyz(ids[5])-m.xyz(ids[4])).len()-dist)<1e-7,"rigid independent molecules");
        m.step(false);m.step(false);require((start-m.xyz(ids[4])).len()<1e-8,"geometry undo");
        m.step(true);m.step(true);require(fabs(m.xyz(ids[4]).z-2.)<1e-8,"geometry redo");
        std::ostringstream xml;require(persistence::writeCdxml(m.modelDocument(),xml).ok(),"geometry serialization");
        std::ofstream(dir+"/geometry.cdxml")<<xml.str();
        sample.addBond(ids[3],ids[0],&bondId);m.geoMode(0);m.picks={ids[0],ids[1]};
        require(m.applyGeo(1.6,0)!=nullptr,"ring edit protected");
        DestroyWindow(dlg);m.past.clear();m.future.clear();m.depth.clear();m.offsets.clear();m.doc=&s.doc;
    }
    if(std::getenv("MOLECULE_STUDIO_VMD_CHECK")){
        Document sample;auto& m=modelPanel;ObjectId ids[8],edge;
        double length=sample.defaultBondLength();
        for(int k=0;k<8;++k){
            double ang=(k%6-.5)*3.141592653589793/3,scale=k>=6?2*length:length;
            sample.addAtom(Vec2(scale*cos(ang),scale*sin(ang)),k==6?7:6,&ids[k]);
        }
        for(int k=0;k<6;++k){sample.addBond(ids[k],ids[(k+1)%6],&edge);if(k%2)sample.setBondOrder(edge,BondOrder::Double);}
        sample.addBond(ids[0],ids[6],&edge);sample.addBond(ids[1],ids[7],&edge);
        sample.setAtomLabel(ids[6],"NH2");
        require(nicknames::apply(sample,ids[7],"CO2Me").ok(),"ester abbreviation");
        m.source2D=m.doc=&sample;m.updateGroups();
        require(m.expansionError.empty(),m.expansionError.c_str());
        int heavy=0;ObjectId nitrogen=kInvalidObjectId;
        for(auto& a:m.doc->atoms().records())if(a.isAlive()){heavy+=a.element!=1;if(a.element==7)nitrogen=a.id;}
        require(heavy==11&&sample.stats().aliveAtoms==8&&nitrogen!=kInvalidObjectId,"ester heavy atoms and untouched 2D");
        auto initial=m.snapshot();m.style=16;
        require(m.png(W(dir+"/ester-hidden.png").c_str()),"ester no H");
        conformer3D(nullptr,true);require(!m.offsets.empty(),status.c_str());
        m.toggleH();int hyd=0;for(auto& h:m.extra)if(h.parent==nitrogen)++hyd;
        for(auto& b:m.doc->bonds().records())if(b.isAlive()&&(b.beginAtom==nitrogen||b.endAtom==nitrogen))
            hyd+=m.doc->atoms().alive(b.beginAtom==nitrogen?b.endAtom:b.beginAtom)->element==1;
        require(hyd==2,"amino group has two hydrogens");
        require(m.png(W(dir+"/ester.png").c_str()),"ester PNG");
        std::ostringstream xml;persistence::writeCdxml(m.modelDocument(),xml);
        std::ofstream(dir+"/ester.cdxml")<<xml.str();
        m.restoreLook(initial);
        for(auto group:{"OMe","NO2","CF3","CO2Me"}){
            require(nicknames::apply(sample,ids[7],group).ok(),"change abbreviation");m.updateGroups();
            require(m.expansionError.empty()&&m.doc->stats().aliveAtoms>8,group);
        }
        m.source2D=&s.doc;m.updateGroups();
    }
    if(std::getenv("MOLECULE_STUDIO_VMD_CHECK")){
        auto& m=modelPanel;Document ring;ObjectId ids[7],bond;
        for(int i=0;i<6;++i)ring.addAtom(Vec2(24*cos(i*3.14159/3),24*sin(i*3.14159/3)),6,&ids[i]);
        for(int i=0;i<6;++i){ring.addBond(ids[i],ids[(i+1)%6],&bond);if(i%2)ring.setBondOrder(bond,BondOrder::Double);}
        m.doc=m.source2D=&ring;m.updateGroups();m.toggleH();
        require(m.extra.size()==6,"benzene has six generated H");
        ring.addAtom(Vec2(48,0),6,&ids[6]);ring.addBond(ids[0],ids[6],&bond);m.updateGroups();
        require(m.optimizeAfter!=0,"edit schedules optimization");
        Sleep(240);m.advanceOptimization();
        ring.setElement(ids[6],8);m.updateGroups();
        ring.setElement(ids[6],6);m.updateGroups();
        require(m.runningVersion!=m.editVersion&&m.optimizeAfter,"new edits supersede pending result");
        require(m.optimization.valid()&&IsWindowEnabled(m.hwnd),"force field runs without disabling edit canvas");
        auto edited=std::chrono::steady_clock::now();for(int i=0;i<120;++i)m.updateGroups();
        std::ofstream(dir+"/edit-optimize-ms.txt")<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-edited).count()<<" ms for 120 unchanged edit notifications; ";
        auto deadline=GetTickCount64()+45000;while((m.optimization.valid()||m.optimizeAfter)&&GetTickCount64()<deadline){Sleep(15);m.advanceOptimization();}
        require(m.offsets.count(ids[6])&&m.depth.size()==7,"automatic force-field geometry after methyl edit");
        std::ofstream(dir+"/edit-optimize-ms.txt",std::ios::app)<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-edited).count()<<" ms background result";
        int methyl=0,ipso=0;for(auto h:m.extra){methyl+=h.parent==ids[6];ipso+=h.parent==ids[0];}
        require(methyl==3&&ipso==0&&m.extra.size()==8,"methyl substitution refreshes implicit H");
        m.toggleH();
        ObjectId left,right,link;
        ring.addAtom(Vec2(150,0),6,&left);ring.addAtom(Vec2(174,0),6,&right);
        m.updateGroups();m.cancelOptimization();
        m.mode=3;m.picks={ids[0]};m.moving={ids[0]};
        auto initial=m.xyz(ids[0]);auto count=m.past.size();
        m.geoDrag=true;m.dragSaved=false;m.dragGeo(12,8,false);m.endDrag(false);
        require((m.xyz(ids[0])-initial).len()<1e-10&&m.past.size()==count,"cancel restores drag");
        m.geoDrag=true;m.dragGeo(12,8,false);m.endDrag(true);
        auto manual=m.xyz(ids[0]);
        require((manual-initial).len()>0&&m.past.size()==count+1,"one drag one checkpoint");
        auto unlinked=ring;
        ring.addBond(left,right,&link);m.updateGroups();
        require(m.pendingAtoms==std::set<ObjectId>({left,right}),"optimize B only");
        Sleep(240);m.advanceOptimization();require(m.optimization.valid(),"B task started");
        ring=unlinked;m.updateGroups(-1);
        m.optimization.wait();m.advanceOptimization();
        require((manual-m.xyz(ids[0])).len()<1e-10&&!m.offsets.count(left)&&!m.optimizeAfter,"undo rejects late B result");
        m.step(false);require((initial-m.xyz(ids[0])).len()<1e-10,"A history restored");
        std::ofstream(dir+"/edit-history-pass.txt")<<"PASS";
        m.offsets.clear();m.depth.clear();m.doc=m.source2D=&s.doc;m.updateGroups();m.cancelOptimization();
    }
    for(int i=0;i<10;++i){modelPanel.style=i;InvalidateRect(modelPanel.hwnd,nullptr,FALSE);UpdateWindow(modelPanel.hwnd);}
    SendMessageW(modelPanel.hwnd,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(150,150));
    SendMessageW(modelPanel.hwnd,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(180,170));
    SendMessageW(modelPanel.hwnd,WM_LBUTTONUP,0,MAKELPARAM(180,170));
    require(modelPanel.qy>0&&modelPanel.qx<0,"3D view rotates");
    require(int(s.doc.stats().aliveAtoms)==expectedAtoms,"presets and rotation preserve atom count");
    modelPanel.style=0;RECT area;GetClientRect(modelPanel.hwnd,&area);Bitmap preview(area.right,area.bottom,PixelFormat32bppARGB);
    Graphics pg(&preview);auto surface=pg.GetHDC();modelPanel.paint(surface,area.right,area.bottom);pg.ReleaseHDC(surface);
    if(std::getenv("MOLECULE_STUDIO_VMD_CHECK")){
        Session pasted;
        const std::string paragraph="vmd可以放进这个软件里吗，这个效果没毛病非常好了，要是能集成进去就可以了，但是我不希望这个功能强制需要用户有vmd才能用，我希望可以独立实现这个效果不依赖其他软件";
        require(studioio::pastePayload(pasted,CF_UNICODETEXT,paragraph+"\r\n第二行\v第三行\x01",false).ok(),"paste mixed Chinese and Windows line breaks");
        require(!pasted.selected.empty()&&pasted.doc.plainText(pasted.selected[0].id)==paragraph+"\n第二行\n第三行","paste preserves Chinese text");
        require(pasted.undo().ok(),"undo paste");
        HWND styles=CreateDialogParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(871),h,ModelPanel::styles,(LPARAM)&modelPanel);
        require(styles&&GetDlgItem(styles,200)&&GetDlgItem(styles,216),"material preview dialog");
        RECT panel;GetClientRect(styles,&panel);
        Bitmap gallery(panel.right,panel.bottom,PixelFormat32bppRGB);
        auto initial=modelPanel.snapshot();auto presetFile=modelPanel.presetFile;
        modelPanel.presetFile=W(dir+"/check-"+std::to_string(GetTickCount64())+".ini");
        modelPanel.selectPage(styles,3);
        require(TabCtrl_GetItemCount(GetDlgItem(styles,100))==4,"unified presets");
        require(modelPanel.restoreLook(L"0 0 1 0 0 0 6 172"),"legacy custom look");
        modelPanel.setScheme(0);
        SendMessageW(styles,WM_COMMAND,400,0);
        require(modelPanel.style==0&&modelPanel.material==0&&modelPanel.hydrogens&&modelPanel.atomColors.empty(),"original classic look");
        SendDlgItemMessageW(styles,120,CB_SETCURSEL,1,0);
        SendMessageW(styles,WM_COMMAND,MAKEWPARAM(120,CBN_SELCHANGE),(LPARAM)GetDlgItem(styles,120));
        for(int k=400;k<419;++k){
            SendMessageW(styles,WM_COMMAND,k,0);
            require(modelPanel.modelColor(6)==ModelPanel::backbone(1)&&ModelPanel::presets()[modelPanel.style].bg==0xffffff,"preset color override and white background");
        }
        modelPanel.scheme=8;
        modelPanel.atomColors[6]=RGB(4,90,170);auto chosen=modelPanel.snapshot();
        SetDlgItemTextW(styles,111,L"蓝色测试");modelPanel.customPreset(styles,112);
        require(modelPanel.restoreLook(initial),"restore look");modelPanel.customPreset(styles,111);
        require(modelPanel.snapshot()==chosen,"custom preset persistence");
        modelPanel.restoreLook(initial);DeleteFileW(modelPanel.presetFile.c_str());modelPanel.presetFile=presetFile;
        modelPanel.refreshNames(styles);
        auto instructions=mcpInstallInstructions();auto file=_wfopen(W(dir+"/install.txt").c_str(),L"wb");
        require(file!=nullptr,"prompt file");fwrite(instructions.data(),2,instructions.size(),file);fclose(file);
        for(int tab=0;tab<4;++tab){modelPanel.selectPage(styles,tab);
        {Graphics capture(&gallery);auto dc=capture.GetHDC();SendMessageW(styles,WM_PRINT,(WPARAM)dc,PRF_CLIENT|PRF_CHILDREN|PRF_ERASEBKGND);capture.ReleaseHDC(dc);}
        gallery.Save(W(dir+(tab==1?"/materials.png":"/tab"+std::to_string(tab)+".png")).c_str(),&png,nullptr);
        }
        DestroyWindow(styles);
        NmrDialog settings;
        HWND box=CreateDialogParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(872),h,NmrDialog::settingsProc,(LPARAM)&settings);
        require(box&&SendDlgItemMessageW(box,732,CB_GETCOUNT,0,0)==12,"NMR settings dialog");
        require(GetDlgItem(box,406)!=nullptr,"save default checkbox");
        settings.solventIndex=3;settings.protonMHz=600.5;settings.simulate=true;settings.hzAxis=true;settings.strongCoupling=true;
        auto path=W(dir+"/defaults.ini");require(settings.saveDefaults(path),"write NMR defaults");
        NmrDialog restored;restored.loadDefaults(path);
        require(restored.solventIndex==3&&restored.protonMHz==600.5&&restored.hzAxis&&restored.simulate&&restored.strongCoupling,"read NMR defaults");
        DestroyWindow(box);
        s.selected=s.all();auto before=s.doc.atoms().alive(carbon)->position;conformer3D(nullptr,true);
        require(!modelPanel.offsets.empty()&&s.doc.atoms().alive(carbon)->position.x==before.x&&s.doc.atoms().alive(carbon)->position.y==before.y,"optimize preserves 2D");
        modelPanel.toggleH();require(modelPanel.hydrogens&&modelPanel.extra.size()==6,"show implicit hydrogens");
        modelPanel.toggleH();modelPanel.offsets.clear();modelPanel.depth.clear();
        if(auto fixture=std::getenv("MOLECULE_STUDIO_VMD_FIXTURE")){auto loaded=s.open(fixture);require(loaded.ok(),"load VMD comparison molecule");modelPanel.doc=&s.doc;}
        modelPanel.fast=false;modelPanel.hydrogens=true;
        auto view=modelPanel.hwnd;
        const auto initialSerial=modelPanel.surface.serial;
        SendMessageW(view,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(160,160));
        std::vector<double> dragTimes;
        for(int i=0;i<120;++i){
            auto started=std::chrono::steady_clock::now();
            SendMessageW(view,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(160+(i<60?i+1:119-i),160));
            GdiFlush();
            dragTimes.push_back(std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count());
        }
        require(modelPanel.fast&&modelPanel.draft.width>0&&modelPanel.surface.serial==initialSerial,"drag without ray requests");
        SendMessageW(view,WM_LBUTTONUP,0,MAKELPARAM(160,160));
        require(!modelPanel.fast,"release restores ray tracing");
        std::sort(dragTimes.begin(),dragTimes.end());
        std::ofstream(dir+"/drag-ms.txt")<<dragTimes[60]<<" "<<dragTimes[113];
        std::ofstream motion(dir+"/motion-ms.txt");
        for(int mode=0;mode<2;++mode){
            dragTimes.clear();POINT pos={300,230};ClientToScreen(view,&pos);
            if(mode==0)SendMessageW(view,WM_MBUTTONDOWN,MK_MBUTTON,MAKELPARAM(160,160));
            for(int i=0;i<120;++i){
                auto started=std::chrono::steady_clock::now();
                if(mode==0)SendMessageW(view,WM_MOUSEMOVE,MK_MBUTTON,MAKELPARAM(160+(i<60?i+1:119-i),160));
                else SendMessageW(view,WM_MOUSEWHEEL,MAKEWPARAM(0,i%2?-120:120),MAKELPARAM(pos.x,pos.y));
                GdiFlush();
                dragTimes.push_back(std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count());
            }
            if(mode==0)SendMessageW(view,WM_MBUTTONUP,0,0);else SendMessageW(view,WM_TIMER,2,0);
            std::sort(dragTimes.begin(),dragTimes.end());motion<<mode<<" "<<dragTimes[60]<<" "<<dragTimes[113]<<std::endl;
        }
        require(std::abs(modelPanel.zoom-1)<1e-6&&std::abs(modelPanel.panX)<1e-6,"pan and zoom return to start");
        auto savedLook=modelPanel.snapshot();
        for(int i=10;i<18;++i){
            modelPanel.paper(i);auto check=modelPanel.snapshot();require(modelPanel.restoreLook(check)&&modelPanel.snapshot()==check,"paper preset reload");surface=pg.GetHDC();modelPanel.paint(surface,area.right,area.bottom);pg.ReleaseHDC(surface);
            require(modelPanel.png(W(dir+"/paper"+std::to_string(i)+".png").c_str()),"paper export");
        }
        modelPanel.restoreLook(savedLook);
        modelPanel.applyLook(18);
        for(int k=1;k<8;++k){
            modelPanel.setScheme(k);
            auto& scene=modelPanel.surface.latest;
            require(scene.bg==0xffffff&&std::any_of(scene.objects.begin(),scene.objects.end(),[&](const modelray::Primitive& obj){return !obj.cylinder&&obj.color==ModelPanel::backbone(k);}),"active color in rendered scene");
            require(modelPanel.png(W(dir+"/scheme"+std::to_string(k)+".png").c_str()),"palette export");
        }
        modelPanel.setScheme(0);
        for(int mat:{0,7,13}){
            modelPanel.material=mat;
            surface=pg.GetHDC();modelPanel.paint(surface,area.right,area.bottom);pg.ReleaseHDC(surface);
            auto deadline=GetTickCount64()+30000;
            while(modelPanel.surface.shown!=modelPanel.surface.serial&&GetTickCount64()<deadline){Sleep(20);modelPanel.surface.readFrame();}
            require(modelPanel.surface.shown>0&&modelPanel.surface.shown==modelPanel.surface.serial,"VMD frame not presented");
            surface=pg.GetHDC();modelPanel.paint(surface,area.right,area.bottom);pg.ReleaseHDC(surface);
            std::string stem=dir+"/"+modelPanel.materialName(mat);
            if(!mat){
                require(modelPanel.png(W(dir+"/high.png").c_str()),"HD PNG");
                auto scene=modelPanel.surface.latest;auto begin=GetTickCount64();
                scene.samples=0;scene.w=600;scene.h=560;
                for(int i=0;i<12;++i)modelray::render(scene);
                std::ofstream(dir+"/preview-ms.txt")<<(GetTickCount64()-begin)/12.;
            }
            preview.Save(W(stem+".png").c_str(),&png,nullptr);
        }
    }
    preview.Save(W(dir+"/model-preview.png").c_str(),&png,nullptr);
    std::ofstream(dir+"/element-palette-checks.json")<<"{\"passed\":true,\"elements\":118,\"layout\":true,\"placement\":true,\"replacement_undo\":true,\"colors\":true,\"pin_persistence\":true}";
}
