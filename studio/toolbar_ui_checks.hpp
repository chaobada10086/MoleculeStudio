#pragma once
#include <set>
#include <map>
#include <vector>
#include <string>
#include <fstream>
#include <stdexcept>

inline void runToolbarUiChecks(App& app,const std::string& dir){
    auto require=[](bool ok,const std::string& msg){if(!ok)throw std::runtime_error(msg);};

    // 1. Haworth 5-ring & 6-ring scaffolds + all named Haworth bio templates: 3 bold front edges, no hand adjust, visual picker + undo.
    {
        auto verifyBoldFront=[&](const Document& doc,int expectedRing,const std::string& label){
            bool found=false;
            for(const auto& atom:doc.atoms().records()){
                if(!atom.isAlive()||atom.element!=8||doc.neighbours(atom.id).size()!=2)continue;
                std::vector<ObjectId> ring{atom.id};
                if(!haworth_style::findRing(doc,atom.id,atom.id,ring))continue;
                require(int(ring.size())==expectedRing,label+" ring size");
                int bold=0,boldTouchingO=0;
                for(size_t i=0;i<ring.size();++i){
                    auto a=ring[i],b=ring[(i+1)%ring.size()];
                    const auto* edge=doc.bonds().alive(doc.bondBetween(a,b));
                    require(edge!=nullptr,label+" ring bond exists");
                    if(edge->display==BondDisplay::Bold){
                        ++bold;
                        if(a==atom.id||b==atom.id)++boldTouchingO;
                    }
                }
                require(bold==3,label+" has 3 bold front edges");
                require(boldTouchingO==0,label+" back oxygen bonds stay normal");
                found=true;break;
            }
            require(found,label+" ring located");
        };

        verifyBoldFront(stereo_projection::haworthScaffold(app.s.doc,false)->doc,6,"six-membered Haworth scaffold");
        verifyBoldFront(stereo_projection::haworthScaffold(app.s.doc,true)->doc,5,"five-membered Haworth scaffold");

        const auto entries=haworth_picker::buildEntries();
        require(entries.size()>=50&&entries[0].isScaffold&&entries[0].furanose&&!entries[0].projected,"flat five-membered sugar is the first choice");
        require(bioLibraryModel().variants.front().title=="平面式","default sugar variant is planar");
        int scaffoldCount=0,namedCount=0;
        for(const auto& e:entries){
            require(e.fullTitle.find("手调")==std::string::npos&&e.key.find("haworth-reference")==std::string::npos,
                    "hand-adjust Haworth entry removed");
            if(e.isScaffold){
                ++scaffoldCount;
            }else{
                ++namedCount;
                if(e.key.find("-haworth.cdxml")==std::string::npos)continue;
                auto sess=readBioTemplate(e.bioIndex);
                const bool five=e.key.find("ribose")!=std::string::npos;
                verifyBoldFront(sess->doc,five?5:6,e.key);
            }
        }
        require(scaffoldCount==4&&namedCount>=38,"Haworth picker covers pyranose/furanose scaffolds and named sugars");

        // Drive live native visual preview picker + placement + single-step undo.
        struct HaworthDriverGuard { ~HaworthDriverGuard(){ haworth_picker::testDriver()=nullptr; } } guard;
        bool pickerVerified=false;
        haworth_picker::testDriver()=[&](haworth_picker::Picker& p){
            pickerVerified=true;
            require(p.hwnd!=nullptr&&IsWindow(p.hwnd),"Haworth visual picker created native popup");
            require(p.entries.size()>=10,"Haworth visual picker populated");
            for(size_t i=0;i<std::min<size_t>(4,p.entries.size());++i){
                auto thumb=p.thumbnailFor(p.entries[i]);
                require(thumb&&!thumb->scene.empty(),"Haworth visual preview thumbnail rendered");
            }
            p.moveSelection(VK_RIGHT,false);
            require(p.selected==1,"Haworth picker keyboard navigation moves to six-membered scaffold");
            SendMessageW(p.hwnd,WM_KEYDOWN,VK_RETURN,0);
            require(p.chosen==1&&p.finished,"Haworth picker Enter selects active entry");
        };
        const auto beforeDigest=app.s.doc.digest();
        app.execute(Button("templates.haworth","糖环投影","haworthSugar","@haworthProjection"));
        require(pickerVerified&&app.bioPlacing&&app.customPlacement,"Haworth visual picker armed scaffold placement");
        app.placeBioComponent(app.s.view().center);
        require(app.s.doc.stats().aliveAtoms>0,"Haworth scaffold placed on canvas");
        require(app.s.undo().ok()&&app.s.doc.digest()==beforeDigest,"Haworth placement undoable in one step");
    }

    // 2. Distinct icons for template groups (bio/drug/Haworth/etc.).
    {
        auto tplGroups=makeTemplateTools();
        std::set<std::string> iconIds;
        std::map<std::string,std::vector<uint32_t>> rendered;
        for(const auto& gr:tplGroups){
            for(const auto& item:gr.items){
                require(!item.icon.empty(),"template button has icon id: "+item.id);
                require(iconIds.insert(item.icon).second,"template icon id is distinct: "+item.icon);
                Bitmap bmp(32,32,PixelFormat32bppARGB);
                {
                    Graphics g(&bmp);
                    g.SetPageUnit(UnitPixel);
                    g.Clear(Color(0,0,0,0));
                    g.SetSmoothingMode(SmoothingModeAntiAlias);
                    icon(g,item.icon,RectF(2.f,2.f,28.f,28.f),Color(255,20,30,40));
                }
                std::vector<uint32_t> pixels;
                pixels.reserve(32*32);
                int inkPixels=0;
                for(int y=0;y<32;++y)for(int x=0;x<32;++x){
                    Color px;bmp.GetPixel(x,y,&px);
                    const uint32_t v=px.GetValue();
                    pixels.push_back(v);
                    if(px.GetA()>40)++inkPixels;
                }
                require(inkPixels>=20,"template icon paints visible geometry: "+item.icon);
                for(const auto& prev:rendered){
                    require(prev.second!=pixels,"template icons render distinct bitmaps: "+item.icon+" vs "+prev.first);
                }
                rendered[item.icon]=std::move(pixels);
            }
        }
        require(iconIds.count("biomolecule")&&iconIds.count("drugCapsule")&&iconIds.count("haworthSugar")&&
                iconIds.count("otherRings")&&iconIds.count("customTemplate")&&iconIds.count("functionalGroup")&&
                iconIds.count("templateAdd"),"all template group icons present and distinct");
    }

    // 3. Compressed vertical ribbon/tab spacing across tabs and modes.
    const bool oldCompact=app.ribbonCompact,oldPinned=app.ribbonPinned,oldVisible=app.ribbonVisible;
    const int oldTab=app.ribbonTab;
    const float oldScale=app.scale;
    RECT origRect={};GetWindowRect(app.h,&origRect);

    app.scale=1.f;
    app.ribbonPinned=true;app.ribbonVisible=true;app.ribbonCompact=false;
    SetWindowPos(app.h,nullptr,0,0,1280,820,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
    for(int tab:{0,1,2,4,5,6}){
        app.ribbonTab=tab;
        app.layout();
        for(const auto& gr:app.visibleGroups()){
            require(gr.r.Y==App::kGroupsTop,"compressed ribbon group starts at kGroupsTop");
            for(const auto& b:gr.items){
                if(b.r.X<-1000.f)continue;
                require(b.r.GetBottom()<=gr.r.GetBottom()-19.f,"ribbon button clears group caption");
            }
        }
        if(tab==0)require(app.top<=160,"compressed expanded Home ribbon height");
        else require(app.top<=168,"compressed expanded non-Home ribbon height");
    }
    app.ribbonTab=0;app.ribbonCompact=true;app.layout();
    require(app.top<=112,"compressed compact Home ribbon height");
    app.ribbonCompact=false;

    // 4. Auto reveals at top then hides when pointer leaves all ribbon/tab/popup controls; Locked always visible.
    {
        app.ribbonTab=0;app.ribbonPinned=true;app.ribbonVisible=true;app.layout();
        POINT outsidePt={200,app.top+80};
        ClientToScreen(app.h,&outsidePt);
        app.checkAutoRibbonHide(&outsidePt);
        require(app.ribbonVisible,"Locked ribbon stays always visible when pointer is on canvas");

        // Switch to Auto via @ribbonPin -> immediately collapses.
        app.execute(Button("ribbonPin","锁定","","@ribbonPin"));
        require(!app.ribbonPinned&&!app.ribbonVisible,"Auto mode collapses ribbon immediately on unlock");
        require(app.top==int(App::kGroupsTop*app.scale),"collapsed Auto ribbon reclaims vertical canvas space");

        // Moving pointer off ribbonPin then into top reveal zone opens ribbon.
        app.noteTopPointerMove(120.f,App::kTabRowY+10.f,false);
        require(app.ribbonVisible,"Auto ribbon reveals when pointer enters top tab strip");

        // Moving pointer onto ribbon keeps it open.
        POINT inRibbon={120,int((App::kGroupsTop+20.f)*app.scale)};
        ClientToScreen(app.h,&inRibbon);
        app.checkAutoRibbonHide(&inRibbon);
        require(app.ribbonVisible,"Auto ribbon stays visible while pointer is inside ribbon");

        // Active popup keeps Auto ribbon open even when pointer is over canvas.
        POINT onCanvas={120,app.top+60};
        ClientToScreen(app.h,&onCanvas);
        {
            App::RibbonPopupGuard guard(&app);
            app.checkAutoRibbonHide(&onCanvas);
            require(app.ribbonVisible,"Auto ribbon stays visible while a popup control is open");
        }
        // After popup closes and pointer is outside all ribbon/tab/popup controls, hide.
        app.checkAutoRibbonHide(&onCanvas);
        require(!app.ribbonVisible,"Auto ribbon hides when pointer leaves all ribbon/tab/popup controls");

        // Top NC caption edge also reveals Auto ribbon.
        app.noteTopPointerMove(200.f,4.f,true);
        require(app.ribbonVisible,"Auto ribbon reveals at top caption edge");
        app.checkAutoRibbonHide(&onCanvas);
        require(!app.ribbonVisible,"Auto ribbon hides again after leaving top");

        // Restore Locked mode.
        app.ribbonPinned=true;app.ribbonVisible=true;app.ribbonAutoSuppressed=false;app.layout();
    }

    // 5. Narrow tab overflow: hidden wordmark first, then clip/scroll, controls never overlap.
    {
        for(int w:{1360,960,760,600,480}){
            SetWindowPos(app.h,nullptr,0,0,w,760,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
            app.layout();
            const RectF badge(12.f,6.f,22.f,22.f);
            const RectF wordmark(40.f,0.f,128.f,App::kTitleBandH);
            if(app.infoRect.Width>0.f){
                require(!badge.IntersectsWith(app.infoRect),"app badge clears info/search card at width "+std::to_string(w));
                if(app.showWordmark)require(!wordmark.IntersectsWith(app.infoRect),"visible wordmark clears info/search card at width "+std::to_string(w));
                require(app.infoRect.GetRight()<=app.windowControls.front().r.X+0.5f,"info/search card clears window controls at width "+std::to_string(w));
            }
            // Row 1 non-overlap check: fileMenu, ribbonTabs (clipped), scroll arrows, quick, aiTab.
            RectF fileRect;
            for(const auto& q:app.quick)if(q.id=="fileMenu")fileRect=q.r;
            require(fileRect.GetRight()<=app.ribbonTabsLeft,"fileMenu clears ribbon tabs at width "+std::to_string(w));
            const RectF clipZone(app.ribbonTabsLeft,App::kTabRowY,std::max(0.f,app.ribbonTabsClipRight-app.ribbonTabsLeft),App::kTabRowH);
            if(app.aiTabVisible&&!app.modelPanel.hwnd&&app.ribbonTabs[3].r.X>=0.f){
                require(clipZone.GetRight()<=app.ribbonTabs[3].r.X+0.5f,"ribbon tab clip zone clears AI tab at width "+std::to_string(w));
                if(app.ribbonTabScrollRight.Width>0.f)
                    require(app.ribbonTabScrollRight.GetRight()<=app.ribbonTabs[3].r.X+0.5f,"ribbon tab scroll clears AI tab at width "+std::to_string(w));
            }
            std::vector<RectF> row1Right;
            for(const auto& q:app.quick){
                if(q.r.X<0.f||q.id=="fileMenu")continue;
                require(q.r.X>=clipZone.GetRight()-0.5f,"quick control clears ribbon tabs at width "+std::to_string(w));
                if(app.aiTabVisible&&!app.modelPanel.hwnd&&app.ribbonTabs[3].r.X>=0.f)
                    require(q.r.GetRight()<=app.ribbonTabs[3].r.X+0.5f,"quick control clears AI tab at width "+std::to_string(w));
                for(const auto& prev:row1Right)require(!prev.IntersectsWith(q.r),"quick controls do not overlap each other");
                row1Right.push_back(q.r);
            }
        }
        // The chrome check window is a standalone editor with a native minimum
        // size. Exercise the actual document strip at a known available width.
        TabHost tabHost;
        tabHost.tabs.assign(4,&app);
        tabHost.layoutTabs(880.f,460.f);
        require(!tabHost.showWordmark&&tabHost.showScrollButtons,"narrow tab strip hides wordmark first");
        require(tabHost.tabsClipRight<=tabHost.plusRect.X&&tabHost.listRect.GetRight()<=tabHost.tabsRight,
                "clipped document tabs clear add and list controls");
    }

    // Restore original window geometry and state.
    app.scale=oldScale;
    app.ribbonCompact=oldCompact;app.ribbonPinned=oldPinned;app.ribbonVisible=oldVisible;
    app.ribbonTab=oldTab;app.ribbonAutoSuppressed=false;
    SetWindowPos(app.h,nullptr,0,0,origRect.right-origRect.left,origRect.bottom-origRect.top,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
    app.layout();

    std::ofstream(dir+"/toolbar-ui-checks.json")
        << R"({"haworth_bold_front_3":true,"haworth_no_hand_adjust":true,"haworth_visual_picker":true,"distinct_template_icons":true,"compressed_ribbon_spacing":true,"auto_reveal_and_hide":true,"locked_always_visible":true,"narrow_tab_overflow":true})";
}
