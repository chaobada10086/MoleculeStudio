#pragma once
#include "settings_button_audit.hpp"
struct ClipboardFixture {
    std::vector<std::pair<UINT,HANDLE>> saved;bool changed=false,available=true;
    static void release(UINT format,HANDLE handle){if(!handle)return;STGMEDIUM medium={};medium.tymed=format==CF_BITMAP?TYMED_GDI:format==CF_ENHMETAFILE?TYMED_ENHMF:format==CF_METAFILEPICT?TYMED_MFPICT:TYMED_HGLOBAL;medium.hGlobal=(HGLOBAL)handle;ReleaseStgMedium(&medium);}
    HWND owner;
    ClipboardFixture(HWND owner):owner(owner){
        if(!OpenClipboard(owner)){available=false;return;}UINT format=0;
        while((format=EnumClipboardFormats(format))!=0){auto original=GetClipboardData(format);auto duplicate=original?OleDuplicateData(original,format,0):nullptr;if(!duplicate){available=false;break;}saved.push_back({format,duplicate});}CloseClipboard();
    }
    bool install(HWND owner){if(!available||!OpenClipboard(owner))return false;
        const int w=28,h=20;HGLOBAL dib=GlobalAlloc(GMEM_MOVEABLE,sizeof(BITMAPINFOHEADER)+w*h*4);if(!dib){CloseClipboard();return false;}
        auto header=(BITMAPINFOHEADER*)GlobalLock(dib);if(!header){GlobalFree(dib);CloseClipboard();return false;}memset(header,0,sizeof(*header));header->biSize=sizeof(*header);header->biWidth=w;header->biHeight=h;header->biPlanes=1;header->biBitCount=32;header->biCompression=BI_RGB;auto pixels=(DWORD*)(header+1);for(int i=0;i<w*h;i++)pixels[i]=0x00187570;GlobalUnlock(dib);
        if(!EmptyClipboard()){GlobalFree(dib);CloseClipboard();return false;}changed=true;bool ok=SetClipboardData(CF_DIB,dib)!=nullptr;if(!ok)GlobalFree(dib);CloseClipboard();return ok;
    }
    ~ClipboardFixture(){
        if(changed&&OpenClipboard(owner)){EmptyClipboard();for(auto& item:saved)if(SetClipboardData(item.first,item.second))item.second=nullptr;CloseClipboard();}
        for(const auto& item:saved)release(item.first,item.second);
    }
};
void App::settingsAiCheck(const std::string& dir){
    auto require=[](bool ok,const char* why){if(!ok)throw std::runtime_error(why);};
    if(std::getenv("MOLECULE_STUDIO_DIRECTIONAL_CHECK")){
        CreateDirectoryW(W(dir).c_str(),nullptr);
        studio_i18n::pathOverride()=W(dir+"/language.ini");studio_i18n::save(0);
        showSettings(StudioSettingsWindow::kHabits);
        auto& sw=settingsWindow;sw.silent=true;
        const int dpi=GetDpiForWindow(sw.hwnd);
        SetWindowPos(sw.hwnd,nullptr,0,0,MulDiv(960,dpi,96),MulDiv(700,dpi,96),SWP_NOMOVE|SWP_NOZORDER);
        sw.layout();sw.select(sw.kHabits);
        auto capture=[&](const char* name){UpdateWindow(sw.hwnd);SettingsButtonAudit::capture(sw.hwnd,W(dir+"/"+name+".png"));};
        SendDlgItemMessageW(sw.hwnd,sw.kCadMarquee,BM_CLICK,0,0);
        require(sw.skinDirty&&sw.skinDraft.canvas.cadMarquee,"CAD toggle");
        sw.skinDraft.canvas.preset(2);sw.syncCanvasControls();
        require(sw.skinDraft.save(W(dir+"/controls.ini"))&&studio_ui::SkinSettings::load(W(dir+"/controls.ini")).canvas.cadMarquee,"CAD preference round trip");
        for(int lang=0;lang<15;++lang){
            SendMessageW(sw.hwnd,WM_COMMAND,MAKEWPARAM(sw.kLang+lang,BN_CLICKED),0);
            require(studio_i18n::current()==lang&&SendDlgItemMessageW(sw.hwnd,sw.kPattern,CB_GETCOUNT,0,0)==3,"language refresh");
            for(const auto& entry:studio_i18n::catalog())require(*entry.second.text[lang],"empty translation");
            require(sw.text(sw.kCadMarquee)==studio_i18n::tr(L"方向框选"),"translated directional selection switch");
            require(sw.skinDraft.canvas.cadMarquee&&SendDlgItemMessageW(sw.hwnd,sw.kControlBase,CB_GETCURSEL,0,0)==2,"preserve draft");
            wchar_t title[256]={};SendDlgItemMessageW(sw.hwnd,sw.kPattern,CB_GETLBTEXT,1,LPARAM(title));
            require(studio_i18n::tr(L"CAD 网格")==title,"translated pattern");
            InvalidateRect(sw.hwnd,nullptr,FALSE);
            if(lang==0||lang==2||lang==11)capture(lang==0?"habits":lang==2?"habits-en":"habits-ar");
        }
        SendMessageW(sw.hwnd,WM_COMMAND,MAKEWPARAM(sw.kLang,BN_CLICKED),0);
        sw.select(sw.kContext);capture("menu");
        sw.menuDraft[contextmenu::find(contextmenu::Selection,1)]=false;
        sw.popupFoldDraft[L"编辑"]=true;sw.invalidateActivePreview();capture("menu-fold");
        sw.select(sw.kSkin);capture("skin");
        auto frame=sw.pagePaint[sw.kSkin];require(frame&&sw.maxScrollY>0,"cached skin page");
        for(int i=0;i<10;++i){
            sw.scrollTo(i%2?sw.maxScrollY:0);UpdateWindow(sw.hwnd);
            require(frame==sw.pagePaint[sw.kSkin],"reuse skin bitmap while scrolling");
        }
        capture("skin-bottom");
        auto tile=sw.styleChoices[4];
        SendMessageW(sw.hwnd,WM_LBUTTONDOWN,0,MAKELPARAM(sw.skinPreviewRect.left+(tile.left+tile.right)/2,sw.skinPreviewRect.top+(tile.top+tile.bottom)/2));
        require(sw.skinDraft.selected==8,"scrolled skin hit test");capture("skin-selected");
        ShowWindow(sw.hwnd,SW_HIDE);
        s.cancel();s.doc=Document();s.history.clear();s.input.bindDocument(s.doc.id());
        auto view=s.view();view.scale=3;s.setView(view);
        ObjectId first,second,third,other,edge;
        s.doc.addAtom(Vec2(0,0),6,&first);s.doc.addAtom(Vec2(40,40),6,&second);
        s.doc.addAtom(Vec2(80,40),6,&third);s.doc.addAtom(Vec2(150,0),8,&other);
        s.doc.addBond(first,second,&edge);s.doc.addBond(second,third,&edge);
        s.refresh();s.activateCommand("chooseSelectionTool_Marquee");
        // Inspect the composited preview during repeated moves, including
        // crossing back over the anchor and shrinking both tinted regions.
        {
            RECT client;GetClientRect(canvas,&client);
            MarqueeBackdrop output;
            require(output.allocate(dc,client.right,client.bottom),"preview test surface");
            s.cadMarquee=true;s.selected.clear();
            s.gesture(PointerPhase::Down,s.view().toDocument(Vec2(120,100)),0);
            require(s.selectionDragActive(),"preview gesture");
            const size_t builds=marqueeBackgroundBuilds;
            auto previewAt=[&](int x,int y){
                s.gesture(PointerPhase::Move,s.view().toDocument(Vec2(x,y)),0);
                require(renderMarquee(output.memory),"composite preview");
            };
            previewAt(205,160);
            auto blue=GetPixel(output.memory,150,120);
            auto clean=[&](int x,int y){return GetPixel(marqueeBackdrop.memory,x,y);};
            require(blue!=CLR_INVALID&&blue!=clean(150,120),"blue fill visible");
            for(int i=0;i<16;++i){
                previewAt(200+i,165+i);
                require(GetPixel(output.memory,150,120)==blue,"no tint accumulation");
            }
            previewAt(30,165);
            auto green=GetPixel(output.memory,75,120);
            require(green!=CLR_INVALID&&green!=clean(75,120)&&GetPixel(output.memory,150,120)==clean(150,120),"reversal clears old fill");
            std::vector<COLORREF> edgeSamples;
            for(int y=105;y<145;++y)edgeSamples.push_back(GetPixel(output.memory,120,y));
            for(int i=0;i<16;++i){
                previewAt(40+i,155+i);
                require(GetPixel(output.memory,75,120)==green,"stable crossing preview");
                for(int y=105;y<145;++y)require(GetPixel(output.memory,120,y)==edgeSamples[y-105],"anchored dashes");
            }
            previewAt(110,108);
            require(GetPixel(output.memory,75,120)==clean(75,120),"no trail after shrinking");
            require(marqueeBackgroundBuilds==builds+1,"one backdrop per gesture");
            s.cancel();
        }
        auto drag=[&](Vec2 a,Vec2 b,bool cad){
            s.selected.clear();s.cadMarquee=cad;
            s.gesture(PointerPhase::Down,a,0);s.gesture(PointerPhase::Move,b,0);
            require(s.selectionDragActive(),"start marquee");
            if(cad)require(s.ghost.items().back().style.colorRGBA==(b.x<a.x?0x00964AFFu:0x176AE6FFu),"direction color");
            s.gesture(PointerPhase::Up,b,0);return s.selected.size();
        };
        require(drag({-10,-10},{50,50},true)==3 &&
                std::find(s.selected.begin(),s.selected.end(),ObjectRef(ObjectKind::Bond,edge))==s.selected.end() &&
                std::find(s.selected.begin(),s.selected.end(),ObjectRef(ObjectKind::Atom,third))==s.selected.end(),
                "window selects enclosed bond and endpoints without the neighboring bond");
        require(drag({12,26},{28,14},true)==0,"window rejects a bond with both endpoints outside");
        require(drag({-10,-10},{95,50},true)==5,"window contains molecule");
        require(drag({28,14},{12,26},true)==5,"crossing middle of bond selects molecule");
        require(drag({35,3},{25,8},true)==0,"diagonal empty corner");
        require(drag({-10,-10},{50,50},false)==3,"legacy fragment selection");
        std::ofstream(dir+"/directional-ok.txt")<<"PASS";
        s.dirty=false;PostQuitMessage(0);return;
    }
    if(std::getenv("MOLECULE_STUDIO_WORKSPACE_SEARCH_CHECK")){
        ribbonTab=0;ribbonCompact=true;ribbonVisible=true;
        s.selected.clear();layout();
        require(IsWindowVisible(workspaceEdit),"empty selection shows workspace search");
        for(const auto& button:chemistryQuick)require(button.r.X<0,"compact Home hides all chemistry quick buttons");
        require(visibleGroups().size()==6&&visibleGroups().at(2).items.at(1).cmd=="chooseMultipleBondsTool_DoubleBond",
                "compact Home provides curated editing and basic bonds");
        auto settingsHits=searchWorkspace(L"绘图样式");
        require(!settingsHits.empty()&&settingsHits.front().kind==WorkspaceResult::Settings,"direct settings result");
        auto casHits=searchWorkspace(L"64-17-5");
        require(casHits.size()==1&&casHits.front().kind==WorkspaceResult::Name,"CAS result");
        auto reagentHits=searchWorkspace(L"乙醇");
        bool reagentFound=false;for(auto& hit:reagentHits)reagentFound|=hit.kind==WorkspaceResult::Reagent;
        require(reagentFound,"reagent result");
        auto sugarHits=searchWorkspace(L"糖环");
        bool sugarFound=false;for(auto& hit:sugarHits)sugarFound|=hit.kind==WorkspaceResult::UserTemplate;
        require(sugarFound,"editable reference template in search");
        SetFocus(workspaceEdit);SetWindowTextW(workspaceEdit,L"葡萄糖");
        require(IsWindowVisible(workspaceList)&&workspaceResults.size()>=6,"glucose shows multiple conformations");
        require(workspaceResults.front().kind==WorkspaceResult::Bio&&workspaceThumbnail,
                "glucose opens an actual biomolecule preview");
        SendMessageW(workspaceEdit,WM_KEYDOWN,VK_DOWN,0);
        require(SendMessageW(workspaceList,LB_GETCURSEL,0,0)==1&&workspaceThumbnail,
                "arrow keys update the highlighted result and preview");
        require(s.doc.stats().aliveAtoms==0,"browsing search does not place molecules");
        SettingsButtonAudit::capture(h,W(dir+"/workspace-glucose.png"));
        RECT originalWindow={};GetWindowRect(h,&originalWindow);
        SetWindowPos(h,nullptr,0,0,960,740,SWP_NOMOVE|SWP_NOACTIVATE|SWP_NOZORDER);
        layout();
        RECT panelBounds={};GetWindowRect(workspacePanel,&panelBounds);
        MapWindowPoints(nullptr,h,reinterpret_cast<POINT*>(&panelBounds),2);
        RECT client={};GetClientRect(h,&client);
        require(IsWindowVisible(workspaceList)&&panelBounds.left>=0&&panelBounds.right<=client.right+1,
                "search results stay inside the narrow viewport");
        SendMessageW(workspaceEdit,WM_KEYDOWN,VK_ESCAPE,0);
        require(!IsWindowVisible(workspaceList)&&!IsWindowVisible(workspacePanel),"Escape dismisses the results");
        SetWindowPos(h,nullptr,0,0,originalWindow.right-originalWindow.left,originalWindow.bottom-originalWindow.top,
                     SWP_NOMOVE|SWP_NOACTIVATE|SWP_NOZORDER);
        layout();
        SetFocus(workspaceEdit);SetWindowTextW(workspaceEdit,L"SMILES: CCO");
        require(IsWindowVisible(workspaceList),"typing opens real result list");
        SendMessageW(workspaceEdit,WM_KEYDOWN,VK_RETURN,0);
        require(!workspaceResults.empty()&&workspaceResults.front().kind==WorkspaceResult::Resolved&&
                workspaceThumbnail&&s.doc.stats().aliveAtoms==0,"Enter resolves a structure preview without inserting");
        SettingsButtonAudit::capture(h,W(dir+"/workspace-search.png"));
        SendMessageW(workspaceEdit,WM_KEYDOWN,VK_RETURN,0);
        require(bioPlacing&&customPlacement,"second Enter arms editable structure placement");
        placeBioComponent(s.view().center);
        require(s.doc.stats().aliveAtoms==3&&s.doc.stats().aliveBonds==2,"resolved SMILES places editable atoms and bonds");
        syncWorkspaceSearch();
        require(!IsWindowVisible(workspaceEdit),"selection replaces search with molecular mass");
        updateInfo();require(info.valid,"formula stays active when structure is selected");
        s.selected.clear();syncWorkspaceSearch();
        require(IsWindowVisible(workspaceEdit),"clearing selection restores search");
        s.cancel();s.doc=Document();s.history.clear();s.input.bindDocument(s.doc.id());
        ObjectId left,carbon,right,firstBond,secondBond;
        require(s.doc.addAtom(Vec2(-30,0),7,&left).ok()&&s.doc.addAtom(Vec2(0,0),6,&carbon).ok()&&
                s.doc.addAtom(Vec2(30,0),7,&right).ok(),"build cumulene atoms");
        require(s.doc.addBond(left,carbon,&firstBond).ok()&&s.doc.addBond(carbon,right,&secondBond).ok()&&
                s.doc.setBondOrder(firstBond,BondOrder::Double).ok()&&s.doc.setBondOrder(secondBond,BondOrder::Double).ok(),"build cumulene double bonds");
        s.refresh();s.fit();SetFocus(canvas);
        auto mouse=s.view().toDevice(Vec2(0,0));
        SendMessageW(canvas,WM_MOUSEMOVE,0,MAKELPARAM(int(mouse.x),int(mouse.y)));
        require(s.input.hotspot().object==ObjectRef(ObjectKind::Atom,carbon),"mouse captures central carbon");
        auto before=s.doc.digest();
        auto formulaBefore=analyze(s.doc,s.all()).plain;
        SendMessageW(canvas,WM_KEYDOWN,'C',0);
        require(s.doc.atoms().alive(carbon)->semantics.showLabel,"captured carbon is displayed");
        require(s.doc.bonds().alive(firstBond)->order==BondOrder::Double&&s.doc.bonds().alive(secondBond)->order==BondOrder::Double&&
                analyze(s.doc,s.all()).plain==formulaBefore,"carbon reveal preserves chemical identity");
        bool label=false;
        for(const auto& primitive:s.scene.primitives())if(primitive.source==ObjectRef(ObjectKind::Atom,carbon)&&!primitive.bounds.empty())
            label|=std::abs((primitive.bounds.min.x+primitive.bounds.max.x)*.5)<1.5;
        require(label,"explicit carbon renders at the existing center");
        require(s.undo().ok()&&s.doc.digest()==before&&s.undo(true).ok()&&s.doc.atoms().alive(carbon)->semantics.showLabel,
                "carbon reveal is undoable");
        s.selected.clear();s.fit();invalidate();screenshot(dir+"/explicit-carbon.png");
        std::ofstream(dir+"/workspace-search-check.json")<<"{\"passed\":true,\"compact_home\":true,\"chemical_preview\":true,\"template_and_reagent_results\":true,\"selection_restores_mass\":true}\n";
        s.dirty=false;PostQuitMessage(0);return;
    }
    if(std::getenv("MOLECULE_STUDIO_INSERT_STYLE_CHECK")){
        auto style=drawingSettings;
        style.bondLength=24;style.lineWidth=1.15;style.boldWidth=3.4;style.hashSpacing=4;
        style.bondSpacing=27;style.fontName=L"Arial";style.fontSize=13;
        style.captionFontName=L"Segoe UI";style.captionFontSize=14;
        auto reset=[&](){
            s.cancel();s.doc=Document();s.history.clear();s.selected.clear();
            s.input.bindDocument(s.doc.id());style.apply(s.doc);s.refresh();
        };
        auto vertical=[&](bool requireStereo){
            int count=0;
            for(const auto& bond:s.doc.bonds().records())if(bond.isAlive()){
                auto a=s.doc.atoms().alive(bond.beginAtom),b=s.doc.atoms().alive(bond.endAtom);
                if(requireStereo&&bond.display==BondDisplay::Normal)continue;
                if(std::abs(a->position.x-b->position.x)<1e-6&&std::abs(a->position.y-b->position.y)>1.)++count;
            }
            return count;
        };
        auto addedBond=[&](){
            require(s.doc.stats().aliveBonds==1,"one inserted bond");
            for(const auto& bond:s.doc.bonds().records())if(bond.isAlive()){
                const auto* begin=s.doc.atoms().alive(bond.beginAtom);
                const auto* end=s.doc.atoms().alive(bond.endAtom);
                require(std::abs(length(end->position-begin->position)-24)<.001,"inserted bond matches canvas length");
                ObjectRef ref(ObjectKind::Bond,bond.id);
                const auto& ext=static_cast<const Document&>(s.doc).extensions(ref);
                require(!ext.findValue("pst.attr.BoldWidth")&&!ext.findValue("pst.attr.LineWidth"),"source bond overrides removed");
                bool correct=false;
                for(const auto& primitive:s.scene.primitives())
                    if(primitive.source==ref&&std::abs(primitive.style.strokeWidth-1.15)<.001)correct=true;
                require(correct,"rendered stroke uses default line width");
            }
        };
        const char* source=R"FIX(<CDXML BondLength="30" LineWidth="4" LabelSize="8"><fonttable><font id="3" name="Times New Roman"/></fonttable><page id="1"><fragment id="2"><n id="3" Element="8" p="0 0"><t><s font="3" size="8">O</s></t></n><n id="4" Element="6" p="30 0"/><b id="5" B="3" E="4" BoldWidth="8" LineWidth="4"/></fragment></page></CDXML>)FIX";
        reset();
        bioSource=std::make_shared<Session>();require(persistence::readCdxml(source,bioSource->doc).ok(),"open custom fixture");
        customPlacement=true;placeCustomTemplate(Vec2(150,150));addedBond();
        reset();aiContext();applyAI(std::string("<result ok=\"true\"><actions><molecule bond_length=\"48\" width=\"6\"><![CDATA[")+source+"]]></molecule></actions></result>");
        addedBond();
        for(const auto& atom:s.doc.atoms().records())if(atom.isAlive()&&atom.element==8){
            auto runs=studioatom::runs(s.doc,atom.id);
            require(!runs.empty()&&runs.front().fontName=="Arial"&&std::abs(runs.front().size-13)<.001,"AI label uses canvas font and size");
        }
        for(bool five:{false,true}){
            reset();bioSource=stereo_projection::haworthScaffold(s.doc,five);
            customPlacement=true;placeCustomTemplate(Vec2(140,160));
            require(vertical(false)>=(five?4:5),"scaffold has vertical editable sites");
        }
        reset();insertBioComponent(2);require(vertical(true)>=4,"Haworth glucose retains vertical wedges");
        s.selected.clear();s.fit();invalidate();screenshot(dir+"/haworth.png");
        std::ofstream(dir+"/insertion-style-check.json")<<"{\"passed\":true,\"template\":true,\"ai\":true,\"haworth\":true}\n";
        s.dirty=false;PostQuitMessage(0);return;
    }
    if(std::getenv("MOLECULE_STUDIO_SETTINGS_REDESIGN_CHECK")){
        CreateDirectoryW(W(dir).c_str(),nullptr);
        studio_i18n::pathOverride()=W(dir+"/language.ini");studio_i18n::save(0);
        pagedefaults::pathOverride()=W(dir+"/page-defaults.ini");pagedefaults::reload();
        drawingSettings.path=W(dir+"/drawing.ini");drawingSettings.save();
        ai.storageOverride=W(dir+"/ai");CreateDirectoryW(ai.storageOverride.c_str(),nullptr);
        ai.set(702,"https://example.invalid/v1");ai.set(706,"");ai.set(704,"");ai.apiStatus="尚未测试连接";
        auto originalDigest=s.doc.digest();
        showSettings(0);auto& sw=settingsWindow;sw.silent=true;
        UINT dpi=GetDpiForWindow(sw.hwnd);
        // 1. Wide layout (default 960x700): capture all 9 pictured domains + extra categories
        SetWindowPos(sw.hwnd,nullptr,0,0,MulDiv(960,dpi,96),MulDiv(700,dpi,96),SWP_NOMOVE|SWP_NOZORDER);
        sw.layout();
        const int pictured[]={0,2,3,5,1,StudioSettingsWindow::kContext,StudioSettingsWindow::kRecovery,7,8};
        for(int cat:pictured){
            sw.select(cat);
            SettingsButtonAudit::capture(sw.hwnd,W(dir+"/redesign-page-"+std::to_string(cat)+".png"));
            if(cat==0)require(!IsRectEmpty(&sw.drawingPreviewRect),"wide drawing page shows live fixture preview");
            if(cat==2)require(!IsRectEmpty(&sw.pagePreviewRect),"wide page layout shows proportional grid preview");
            if(cat==StudioSettingsWindow::kContext)require(!IsRectEmpty(&sw.contextPreviewRect),"wide context page shows read-only draft preview");
        }
        for(int extra:{4,int(StudioSettingsWindow::kSkin)}){
            sw.select(extra);
            SettingsButtonAudit::capture(sw.hwnd,W(dir+"/redesign-page-"+std::to_string(extra)+".png"));
        }
        // 2. Immediate-persistence footer state vs dirty draft save/cancel
        sw.select(7);
        require(!sw.hasPendingChanges()&&!IsWindowEnabled(GetDlgItem(sw.hwnd,800)),"immediate page disables Save when no pending changes");
        sw.select(0);
        auto origBond=sw.text(910);
        sw.set(910,L"16.5");
        SendMessageW(sw.hwnd,WM_COMMAND,MAKEWPARAM(910,EN_CHANGE),(LPARAM)GetDlgItem(sw.hwnd,910));
        require(sw.hasPendingChanges(),"draft edit sets pending dirty state");
        sw.select(7);
        require(IsWindowEnabled(GetDlgItem(sw.hwnd,800)),"Save stays enabled on immediate page when another tab has pending changes");
        // Cancel hides without mutating persisted drawingSettings
        SendMessageW(sw.hwnd,WM_COMMAND,MAKEWPARAM(801,BN_CLICKED),(LPARAM)GetDlgItem(sw.hwnd,801));
        require(!IsWindowVisible(sw.hwnd),"Close hides settings window");
        ShowWindow(sw.hwnd,SW_SHOWNA);sw.select(0);
        require(sw.text(910)==L"16.5"&&sw.hasPendingChanges(),"reopening keeps pending draft until reset or save");
        CheckDlgButton(sw.hwnd,912,BST_UNCHECKED);
        require(sw.save()&&!sw.hasPendingChanges(),"Save persists isolated draft and clears dirty state");
        sw.set(910,origBond);SendMessageW(sw.hwnd,WM_COMMAND,MAKEWPARAM(910,EN_CHANGE),(LPARAM)GetDlgItem(sw.hwnd,910));
        require(sw.save(),"restore fixture bond length");
        // 3. Narrow & short window: graceful preview fallback + vertical scroll
        SetWindowPos(sw.hwnd,nullptr,0,0,MulDiv(740,dpi,96),MulDiv(620,dpi,96),SWP_NOMOVE|SWP_NOZORDER);
        sw.select(0);sw.layout();
        require(IsRectEmpty(&sw.drawingPreviewRect),"narrow width hides side preview gracefully");
        require(sw.maxScrollY>0,"short window enables vertical scrolling for tall pages");
        SendMessageW(sw.hwnd,WM_VSCROLL,MAKEWPARAM(SB_LINEDOWN,0),0);
        require(sw.scrollY>0,"WM_VSCROLL advances scroll offset");
        SettingsButtonAudit::capture(sw.hwnd,W(dir+"/redesign-narrow-scrolled.png"));
        sw.select(2);
        require(sw.scrollY==0&&IsRectEmpty(&sw.pagePreviewRect),"switching category resets scroll and keeps narrow fallback");
        // 4. Keyboard focus & shortcut search
        sw.select(3);
        SetFocus(GetDlgItem(sw.hwnd,810+3));
        require(GetFocus()==GetDlgItem(sw.hwnd,810+3),"nav button accepts keyboard focus");
        auto allShortcuts=sw.text(931);
        sw.set(StudioSettingsWindow::kShortcutSearch,L"Ctrl");
        SendMessageW(sw.hwnd,WM_COMMAND,MAKEWPARAM(StudioSettingsWindow::kShortcutSearch,EN_CHANGE),(LPARAM)GetDlgItem(sw.hwnd,StudioSettingsWindow::kShortcutSearch));
        require(!sw.text(931).empty()&&sw.text(931).size()<=allShortcuts.size(),"shortcut search filters without error");
        sw.set(StudioSettingsWindow::kShortcutSearch,L"");
        // 4b. Visual-pass invariants: footer Save at far right, rounded padded inputs, password semantics, aligned combos, mockup segments & nav search
        {
            RECT saveR={},closeR={};
            GetWindowRect(GetDlgItem(sw.hwnd,800),&saveR);
            GetWindowRect(GetDlgItem(sw.hwnd,801),&closeR);
            require(saveR.left>closeR.left,"primary Save sits at far right of footer");
            sw.select(0);
            RECT rAtomFont={},rCapFont={};
            GetWindowRect(GetDlgItem(sw.hwnd,914),&rAtomFont);
            GetWindowRect(GetDlgItem(sw.hwnd,1008),&rCapFont);
            require(rCapFont.top>rAtomFont.bottom,"drawing fonts use two separate rows");
            HWND bondEdit=GetDlgItem(sw.hwnd,910);
            require((GetWindowLongPtrW(bondEdit,GWL_STYLE)&WS_BORDER)==0,"inputs use rounded frame instead of native WS_BORDER");
            if(!settings_visuals::isHighContrast()){
                RECT wr={},cr={};GetWindowRect(bondEdit,&wr);GetClientRect(bondEdit,&cr);
                require((wr.right-wr.left)>(cr.right-cr.left)+4&&(wr.bottom-wr.top)>(cr.bottom-cr.top)+2,"single-line EDIT has non-client padding inside rounded surround");
            }
            require((GetWindowLongPtrW(GetDlgItem(sw.hwnd,921),GWL_STYLE)&ES_PASSWORD)!=0,"API key edit preserves ES_PASSWORD semantics");
            RECT comboR={};GetWindowRect(GetDlgItem(sw.hwnd,916),&comboR);
            int comboH=comboR.bottom-comboR.top;
            require(comboH>=MulDiv(26,dpi,96)&&comboH<=MulDiv(38,dpi,96),"combobox height aligns with 32 DIP input rows");
            // Nav search filters real navigation buttons and restores them when cleared
            sw.set(StudioSettingsWindow::kNavSearch,L"AI");
            SendMessageW(sw.hwnd,WM_COMMAND,MAKEWPARAM(StudioSettingsWindow::kNavSearch,EN_CHANGE),LPARAM(GetDlgItem(sw.hwnd,StudioSettingsWindow::kNavSearch)));
            require(IsWindowVisible(GetDlgItem(sw.hwnd,810+1))&&!IsWindowVisible(GetDlgItem(sw.hwnd,810+7)),"nav search filters matching categories");
            sw.set(StudioSettingsWindow::kNavSearch,L"");
            SendMessageW(sw.hwnd,WM_COMMAND,MAKEWPARAM(StudioSettingsWindow::kNavSearch,EN_CHANGE),LPARAM(GetDlgItem(sw.hwnd,StudioSettingsWindow::kNavSearch)));
            require(IsWindowVisible(GetDlgItem(sw.hwnd,810+7)),"clearing nav search restores all categories");
            // Page preset segment click syncs real combo 940
            sw.select(2);
            POINT a5pt={(sw.pagePaperChipRect[1].left+sw.pagePaperChipRect[1].right)/2,(sw.pagePaperChipRect[1].top+sw.pagePaperChipRect[1].bottom)/2};
            SendMessageW(sw.hwnd,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(a5pt.x,a5pt.y));
            require(SendDlgItemMessageW(sw.hwnd,940,CB_GETCURSEL,0,0)==2&&(sw.text(942)==L"148"||sw.text(943)==L"148"),"page A5 segment updates real preset combo and width");
            // Autosave interval chip updates real kMinutes edit
            sw.select(StudioSettingsWindow::kRecovery);
            auto origMins=sw.text(StudioSettingsWindow::kMinutes);
            POINT chip5={(sw.autosaveMinChipRect[1].left+sw.autosaveMinChipRect[1].right)/2,(sw.autosaveMinChipRect[1].top+sw.autosaveMinChipRect[1].bottom)/2};
            SendMessageW(sw.hwnd,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(chip5.x,chip5.y));
            require(sw.text(StudioSettingsWindow::kMinutes)==L"5","autosave chip updates real interval input");
            sw.set(StudioSettingsWindow::kMinutes,origMins);
        }
        // 5. Custom functional groups standalone window
        showCustomGroups();groupsWindow.silent=true;
        SettingsButtonAudit::capture(groupsWindow.hwnd,W(dir+"/redesign-groups.png"));
        ShowWindow(groupsWindow.hwnd,SW_HIDE);
        require(s.doc.digest()==originalDigest,"settings redesign check never mutates user document");
        std::ofstream(dir+"/settings-redesign-check.json")
            <<"{\"passed\":true,\"pictured_pages\":9,\"extra_pages\":3,\"live_previews\":true,\"narrow_fallback\":true,\"vertical_scroll\":true,\"dirty_footer\":true,\"footer_save_right\":true,\"rounded_inputs\":true,\"keyboard_focus\":true,\"document_unchanged\":true}\n";
        s.dirty=false;PostQuitMessage(0);return;
    }
    if(std::getenv("MOLECULE_STUDIO_COPY_NOTICE_CHECK")){
        ClipboardFixture original(canvas);
        require(original.available,"clipboard formats must be restorable before copy tests");
        ObjectId a,b;s.doc.addAtom({0,0},6,&a);s.doc.addAtom({25,0},6,&b);
        s.doc.addBond(a,b,nullptr);s.refresh();s.selected.clear();
        execute(Button("","","","@copyPng"));
        require(!IsWindowVisible(copyNotice),"empty selection has no success notice");
        s.selected=s.all();original.changed=true;
        for(const char* cmd:{"copyPng","copySMILES","copyInChI","copyInChIKey"}){
            execute(Button("","","","@"+std::string(cmd)));
            require(IsWindowVisible(copyNotice),("no copy confirmation: "+status).c_str());
            if(std::string(cmd)=="copyPng"){
                require(IsClipboardFormatAvailable(RegisterClipboardFormatW(L"PNG"))&&IsClipboardFormatAvailable(CF_DIB),"PNG on clipboard");
                SettingsButtonAudit::capture(copyNotice,W(dir+"/copied.png"),true);
            }else{
                require(OpenClipboard(canvas),"open copied identifier");
                HANDLE data=GetClipboardData(CF_UNICODETEXT);
                auto chars=data?static_cast<const wchar_t*>(GlobalLock(data)):nullptr;
                std::wstring value=chars?chars:L"";if(chars)GlobalUnlock(data);CloseClipboard();
                bool valid=std::string(cmd)=="copySMILES"?value.find(L"CC")!=std::wstring::npos:
                           std::string(cmd)=="copyInChI"?value.find(L"InChI=1S/C2H6")==0:value.find(L"OTMSDBZUPAUEDD-UHFFFAOYSA-N")==0;
                require(valid,"copied ethane identifier matches selected format");
            }
            require(GetFocus()!=copyNotice&&SendMessageW(copyNotice,WM_NCHITTEST,0,0)==HTTRANSPARENT,"copy confirmation preserves input");
            SendMessageW(copyNotice,WM_TIMER,1,0);
            require(!IsWindowVisible(copyNotice),"copy notification expires");
        }
        std::ofstream(dir+"/passed.txt")<<"PNG, SMILES, InChI, InChIKey, empty selection and notification";
        PostQuitMessage(0);return;
    }
    if(std::getenv("MOLECULE_STUDIO_BUTTON_AUDIT")){
        require(std::getenv("MOLECULE_STUDIO_DATA_DIR"),"button audit needs isolated data directory");
        studio_i18n::pathOverride()=W(dir+"/language.ini");studio_i18n::save(0);drawingSettings.path=W(dir+"/drawing.ini");
        ai.storageOverride=W(dir+"/ai");CreateDirectoryW(ai.storageOverride.c_str(),nullptr);
        showSettings(0);auto& sw=settingsWindow;sw.silent=true;
        SettingsButtonAudit test;std::set<std::pair<bool,int>> seen;std::ofstream rows(dir+"/settings-buttons.tsv");
        rows<<"page\tid\tcaption\tkind\tinitial_enabled\tnormal\thover\tpressed\tfocus\tdisabled\tnotifications\tresult\n";
        auto click=[](HWND b){::SendMessageW(b,BM_CLICK,0,0);};
        auto audit=[&](StudioSettingsWindow& page,int category,bool groups){
            std::string file=groups?"groups":std::to_string(category);
            SettingsButtonAudit::capture(page.hwnd,W(dir+"/page-"+file+".png"));
            SetWindowSubclass(page.hwnd,SettingsButtonAudit::observe,0x834,(DWORD_PTR)&test);
            for(auto b:SettingsButtonAudit::buttons(page.hwnd)){
                int id=GetDlgCtrlID(b);
                if(!seen.insert({groups,id}).second)continue;
                bool nav=id>=810&&id<810+sw.kCategories,check=(GetWindowLongPtrW(b,GWL_STYLE)&BS_TYPEMASK)==BS_AUTOCHECKBOX;
                bool action=!nav&&!check,language=id>=sw.kLang&&id<sw.kLang+15,enabled=IsWindowEnabled(b);
                auto title=U(AiWindow::controlText(b));
                ::SendMessageW(b,WM_MOUSELEAVE,0,0);SetFocus(page.hwnd);
                uint64_t normal=SettingsButtonAudit::surface(b,action);
                if(!enabled)EnableWindow(b,TRUE);
                ::SendMessageW(b,WM_MOUSEMOVE,0,MAKELPARAM(4,4));
                uint64_t hover=SettingsButtonAudit::surface(b,action);
                ::SendMessageW(b,BM_SETSTATE,TRUE,0);uint64_t down=SettingsButtonAudit::surface(b,action);
                ::SendMessageW(b,BM_SETSTATE,FALSE,0);::SendMessageW(b,WM_MOUSELEAVE,0,0);
                SetFocus(b);::SendMessageW(b,WM_CHANGEUISTATE,MAKEWPARAM(UIS_CLEAR,UISF_HIDEFOCUS),0);
                uint64_t focus=SettingsButtonAudit::surface(b,action);
                SetFocus(page.hwnd);EnableWindow(b,FALSE);
                uint64_t off=SettingsButtonAudit::surface(b,action);
                EnableWindow(b,TRUE);
                test.target=b;test.notifications=0;
                // External applications, modal dialogs and destructive actions are isolated at the command boundary.
                test.intercepted=!(nav||check||language||id==sw.kPresetButton||id==913||id==951||id==sw.kSkinReset||
                                   id==985||id==986||id==987||sw.aboutLink(id)||id==sw.kTutorialButton||id==800||id==801);
                std::wstring url;
                auto originalLink=page.openProjectLink;page.openProjectLink=[&](const wchar_t* value){url=value;return true;};
                int opened=0;auto originalTutorial=page.openIllustratedTutorial;page.openIllustratedTutorial=[&](){++opened;};
                auto wasChecked=::SendMessageW(b,BM_GETCHECK,0,0);
                click(b);std::string result="command intercepted";
                require(test.notifications==1,"button must emit one BN_CLICKED to its owner");
                if(nav){require(page.category==id-810,"navigation target");result="opened page";page.select(category);}
                else if(check){require(::SendMessageW(b,BM_GETCHECK,0,0)!=wasChecked,"switch changed");click(b);require(::SendMessageW(b,BM_GETCHECK,0,0)==wasChecked,"switch restored");result="toggled and restored";}
                else if(language){require(studio_i18n::current()==id-sw.kLang&&studio_i18n::load()==id-sw.kLang,"language persistence");::SendMessageW(sw.hwnd,WM_COMMAND,MAKEWPARAM(sw.kLang,BN_CLICKED),0);result="language saved";}
                else if(id==sw.kPresetButton){require(page.category==4,"AI preset subpage");page.select(category);result="opened AI preset";}
                else if(auto target=sw.aboutLink(id)){require(url==target,"link target");result="verified URL in stub";}
                else if(id==sw.kTutorialButton){require(opened==1,"guide button opens the illustrated tutorial once");result="verified tutorial callback";}
                else if(id==801){require(!IsWindowVisible(page.hwnd),"close hides settings");ShowWindow(page.hwnd,SW_SHOW);result="closed and reopened";}
                else if(!test.intercepted)result="executed in fixture";
                require(hover!=down,"hover and pressed button surfaces differ");require(focus!=off,"keyboard focus and disabled button surfaces differ");
                page.openProjectLink=originalLink;page.openIllustratedTutorial=originalTutorial;EnableWindow(b,enabled);
                rows<<file<<'\t'<<id<<'\t'<<title<<'\t'<<(nav?"navigation":check?"switch":language?"language":"action")<<'\t'<<enabled<<'\t'<<normal<<'\t'<<hover<<'\t'<<down<<'\t'<<focus<<'\t'<<off<<'\t'<<test.notifications<<'\t'<<result<<std::endl;
            }
            RemoveWindowSubclass(page.hwnd,SettingsButtonAudit::observe,0x834);
        };
        for(int page:{0,1,4,2,3,5,7,8,9,10,11}){sw.select(page);audit(sw,page,false);}
        showCustomGroups();groupsWindow.silent=true;audit(groupsWindow,sw.kGroups,true);
        std::ofstream(dir+"/buttons-passed.txt")<<seen.size()<<" actual buttons, 12 pages, five native paint states\n";
        PostQuitMessage(0);return;
    }
    if(std::getenv("MOLECULE_STUDIO_DOCK_DISPLAY_CHECK")){
        ai.storageOverride=W(dir+"/ai");CreateDirectoryW(ai.storageOverride.c_str(),nullptr);
        showAI();ai.set(711,"停靠布局测试");ai.set(723,"模型 · very-long-model-identifier-for-layout-testing");
        ai.set(709,"已附加图片：剪贴板图片");ai.set(715,"正在修正反应式绘图参数…");ai.set(729,"耗时 1:16");
        ai.toggleDock();require(ai.docked&&GetParent(ai.hwnd)==h,"dock attached");
        hover.clear();
        for(int i:{0,1,2,1,0}){
            const auto& tab=ribbonTabs[i];
            const int x=int((tab.r.X+tab.r.Width/2)*scale),y=int((tab.r.Y+tab.r.Height/2)*scale);
            ValidateRect(h,nullptr);
            auto before=ribbonTab;
            SendMessageW(h,WM_MOUSEMOVE,0,MAKELPARAM(x,y));
            HRGN damage=CreateRectRgn(0,0,0,0);
            GetUpdateRgn(h,damage,FALSE);
            bool local=PtInRegion(damage,x,y)&&!PtInRegion(damage,width/2,top-2);
            DeleteObject(damage);
            require(hover==tab.id&&before==ribbonTab&&local,"docked tab hover repaints only the tabs and hint");
            UpdateWindow(h);SendMessageW(h,WM_MOUSEMOVE,0,MAKELPARAM(x+1,y));
            require(!GetUpdateRect(h,nullptr,FALSE),"motion within a tab has no extra paint");
        }
        SendMessageW(h,WM_MOUSELEAVE,0,0);
        require(hover.empty()&&ai.get(711)=="停靠布局测试","leaving the tab preserves docked draft");
        for(double dpi:{1.,1.5,2.}){
            ai.dockScale=float(dpi);ai.updateFont();MoveWindow(ai.hwnd,0,0,int(312*dpi),int(620*dpi),TRUE);ai.layout();
            auto ctl=[&](int id){RECT r;GetWindowRect(GetDlgItem(ai.hwnd,id),&r);MapWindowPoints(nullptr,ai.hwnd,(POINT*)&r,2);return r;};
            auto model=ctl(723),dock=ctl(721),hint=ctl(709),input=ctl(711),status=ctl(715),elapsed=ctl(729);
            require(model.right<=dock.left&&hint.bottom<=input.top&&status.right<=elapsed.left,"dock rows fit");
            require((GetWindowLongPtrW(GetDlgItem(ai.hwnd,723),GWL_STYLE)&SS_ENDELLIPSIS)!=0,"single-line model label");
            HDC dc=GetDC(ai.hwnd);auto color=studio_ui::dialogPalette().frame;
            for(int id:{723,709,719,715,729}){
                auto brush=SendMessageW(ai.hwnd,WM_CTLCOLORSTATIC,(WPARAM)dc,(LPARAM)GetDlgItem(ai.hwnd,id));
                require(brush&&GetBkColor(dc)==RGB(color.GetR(),color.GetG(),color.GetB()),"native controls use pane background");
            }
            ReleaseDC(ai.hwnd,dc);
        }
        ShowWindow(h,SW_RESTORE);SendMessageW(h,WM_ENTERSIZEMOVE,0,0);
        for(int step:{0,1,2,1,0}){
            SetWindowPos(h,nullptr,0,0,int((860+step*160)*scale),int((550+step*90)*scale),SWP_NOMOVE|SWP_NOZORDER);
            SendMessageW(h,WM_TIMER,71,0);RedrawWindow(h,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN|RDW_UPDATENOW);
            RECT dock,canvasBounds,chatBox,input,attachment;GetWindowRect(ai.hwnd,&dock);GetWindowRect(canvas,&canvasBounds);
            GetWindowRect(GetDlgItem(ai.hwnd,730),&chatBox);GetWindowRect(GetDlgItem(ai.hwnd,711),&input);GetWindowRect(GetDlgItem(ai.hwnd,709),&attachment);
            require(canvasBounds.right<=dock.left&&chatBox.top>=dock.top&&chatBox.bottom<=attachment.top&&attachment.bottom<=input.top&&input.right<=dock.right,"dock and canvas after live parent resizing");
        }
        SendMessageW(h,WM_EXITSIZEMOVE,0,0);
        ai.toggleDock();require(!ai.docked&&ai.get(711)=="停靠布局测试","undock retains draft");s.dirty=false;PostMessageW(h,WM_CLOSE,0,0);return;
    }
    if(std::getenv("MOLECULE_STUDIO_NAV_TIMING")){
        showSettings(0);auto& sw=settingsWindow;
        auto draft=L"19.25";sw.set(910,draft);
        std::ofstream samples(dir+"/navigation.csv");samples<<"round,page,ms,select_ms,paint_ms\n";
        for(int round=0;round<10;++round)for(int id:{5,1,10,0,9,7,11,3,8,2}){
            auto start=std::chrono::steady_clock::now();
            SendMessageW(sw.hwnd,WM_COMMAND,MAKEWPARAM(810+id,BN_CLICKED),0);
            auto selected=std::chrono::steady_clock::now();RedrawWindow(sw.hwnd,nullptr,nullptr,RDW_UPDATENOW|RDW_ALLCHILDREN);
            samples<<round<<','<<id<<','<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()<<','<<std::chrono::duration<double,std::milli>(selected-start).count()<<','<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-selected).count()<<'\n';
            require(sw.category==id,"selected page is current");
            for(int ctl=910;ctl<=sw.kLastControl;++ctl){
                auto child=GetDlgItem(sw.hwnd,ctl);if(child&&sw.group(ctl)>=0)require(bool(IsWindowVisible(child))==(sw.group(ctl)==id),"exclusive page visibility");
            }
        }
        require(sw.text(910)==draft,"navigation retains settings draft");
        sw.select(5);sw.set(968,L"SO4");SendMessageW(sw.hwnd,WM_TIMER,2,0);
        require(!sw.completionNames.empty(),"completion search after rapid switches");
        sw.set(968,L"t bu");SendMessageW(sw.hwnd,WM_TIMER,2,0);auto list=GetDlgItem(sw.hwnd,961);
        require(!sw.completionKeys.empty()&&sw.completionKeys.front()=="tbu","filtered checkbox key");
        ListView_SetItemState(list,0,LVIS_FOCUSED|LVIS_SELECTED,LVIS_FOCUSED|LVIS_SELECTED);
        bool enabled=sw.completionRows.front().entry.enabled;
        SendMessageW(list,WM_KEYDOWN,VK_SPACE,0);
        require(sw.completionRows.front().entry.enabled!=enabled,"virtual checkbox keyboard toggle");
        RECT box={};ListView_GetItemRect(list,0,&box,LVIR_BOUNDS);
        POINT check={};bool found=false;
        for(int x=box.left;x<box.right&&!found;++x){LVHITTESTINFO hit={};hit.pt={x,(box.top+box.bottom)/2};found=ListView_HitTest(list,&hit)==0&&(hit.flags&LVHT_ONITEMSTATEICON);if(found)check=hit.pt;}
        require(found,"virtual checkbox hit target");SendMessageW(list,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(check.x,check.y));SendMessageW(list,WM_LBUTTONUP,0,MAKELPARAM(check.x,check.y));
        require(sw.completionRows.front().entry.enabled==enabled,"virtual checkbox mouse toggle");
        s.dirty=false;PostMessageW(h,WM_CLOSE,0,0);return;
    }
    if(std::getenv("MOLECULE_STUDIO_UPDATE_VERSION_CHECK")){
        showSettings(8);
        auto& sw=settingsWindow;
        const auto control=GetDlgItem(sw.hwnd,StudioSettingsWindow::kCurrentVersion);
        require(IsWindowVisible(control),"version is visible on Updates and About");
        const auto label=sw.text(StudioSettingsWindow::kCurrentVersion);
        require(label.find(L"Molecule Studio ")==0&&label.size()>16,"application version is populated");
        sw.select(0);require(!IsWindowVisible(control),"version is hidden on other settings pages");
        sw.select(8);require(IsWindowVisible(control),"version is visible after returning to Updates and About");
        std::ofstream(dir+"/settings-version.txt")<<U(label)<<"\n";
        s.dirty=false;PostMessageW(h,WM_CLOSE,0,0);return;
    }
    if(std::getenv("MOLECULE_STUDIO_COMPLETION_FORMAT_CHECK")){
        showSettings(5);auto& sw=settingsWindow;auto edit=GetDlgItem(sw.hwnd,962);
        require(IsWindowVisible(GetDlgItem(sw.hwnd,985)),"format controls visible");
        sw.set(962,L"zzfmt=Ab2C3");
        auto apply=[&](LONG a,LONG b,int id){CHARRANGE range={a,b};::SendMessageW(edit,EM_EXSETSEL,0,(LPARAM)&range);::SendMessageW(sw.hwnd,WM_COMMAND,MAKEWPARAM(id,BN_CLICKED),0);};
        apply(6,8,987);apply(8,9,986);apply(10,11,985);
        ::SendMessageW(sw.hwnd,WM_COMMAND,MAKEWPARAM(963,BN_CLICKED),0);
        require(chemcompletion::normalize("ZZFMT")=="Ab2C3","alias case normalization");
        require(chemcompletion::normalize("aB2c3")=="Ab2C3","canonical case normalization");
        require(chemcompletion::savedFormat("Ab2C3")=="44102","rich edit style persistence");
        chemcompletion::State reload;chemcompletion::loadState(reload);require(reload.custom["zzfmt"]=="Ab2C3","alias persisted");
        auto pieces=chemcompletion::segments("Ab2C3",true);require(pieces.size()==5&&pieces[2].script==-1&&pieces[4].script==1,"custom scripts restored");
        auto t=chemcompletion::readKey(L"Format_ab2c3");require(t=="44102","format survives reload");
        sw.set(968,L"t-Bu");sw.fillCompletion();UpdateWindow(sw.hwnd);
        std::ofstream(dir+"/completion-format-check.txt")<<"passed: format buttons, rich editor, alias and canonical case variants, persisted format, subscript and superscript\n";
        chemcompletion::removeCustom("zzfmt");chemcompletion::saveFormat("Ab2C3","");
        s.dirty=false;PostMessageW(h,WM_CLOSE,0,0);return;
    }
    if(std::getenv("MOLECULE_STUDIO_GROUP_TOGGLE_CHECK")){
        _putenv_s("MOLECULE_STUDIO_GROUP_LIBRARY",(dir+"/groups.xml").c_str());customgroups::loaded()=false;customgroups::entries().clear();customgroups::readError().clear();customgroups::load();
        std::ofstream log(dir+"/group-toggle-check.txt");
        auto reset=[&](){s.cancel();s.doc=Document();s.history.clear();s.selected.clear();s.input.bindDocument(s.doc.id());expandPending=false;};
        auto ready=[&](){s.refresh();s.fit();invalidate();UpdateWindow(h);UpdateWindow(canvas);ValidateRect(canvas,nullptr);};
        auto paint=[&](){require(GetUpdateRect(canvas,nullptr,FALSE)!=FALSE,"group action requests canvas repaint");auto count=canvasPaints;UpdateWindow(canvas);require(canvasPaints>count,"group action paints without blank click");};
        reset();ObjectId center,left,right,b1,b2;s.doc.addAtom(Vec2(),7,&center);s.doc.addAtom(Vec2(-30,0),6,&left);s.doc.addAtom(Vec2(30,0),6,&right);s.doc.addBond(center,left,&b1);s.doc.addBond(center,right,&b2);require(nicknames::apply(s.doc,left,"Ph").ok()&&nicknames::apply(s.doc,right,"Ph").ok(),"two abbreviation fixture");s.selected={ObjectRef(ObjectKind::Atom,left)};ready();auto original=s.doc.digest();{std::ofstream out(dir+"/original.native");integration::saveSafeNative(s.doc,out);}auto formula=studio::analyze(s.doc,s.selected);require(formula.valid&&formula.plain=="C12H11N","initial two-group formula");
        auto untouched=*s.doc.atoms().alive(right);auto otherRaw=*static_cast<const Document&>(s.doc).extensions(ObjectRef(ObjectKind::Atom,right)).findValue("studio.nickname.fragment");
        execute(Button("","","","@expandGroups"));paint();require(s.doc.stats().aliveAtoms==8,"single selected abbreviation alone expands");require(s.doc.atomLabel(right)=="Ph"&&s.doc.atoms().alive(right)->position==untouched.position&&*static_cast<const Document&>(s.doc).extensions(ObjectRef(ObjectKind::Atom,right)).findValue("studio.nickname.fragment")==otherRaw,"unselected abbreviation identity and definition preserved");require(s.doc.bonds().alive(b2)->beginAtom==center&&s.doc.bonds().alive(b2)->endAtom==right,"unselected external bond preserved");
        auto expanded=s.doc.digest();auto undoResult=s.undo();{std::ofstream out(dir+"/undone.native");integration::saveSafeNative(s.doc,out);}log<<"undo_ok="<<undoResult.ok()<<" history="<<s.history.cursor()<<" original="<<original<<" undone="<<s.doc.digest()<<"\n";log.flush();require(undoResult.ok()&&s.doc.digest()==original,"selected expansion atomic undo");require(s.undo(true).ok()&&s.doc.digest()==expanded,"selected expansion redo");
        std::ofstream(dir+"/partial-expanded.cdxml")<<persistence::writeCdxmlToString(s.doc);
        execute(Button("","","","@collapseGroups"));paint();require(s.doc.stats().aliveAtoms==3&&s.selected.size()==1,"collapse recognized subgraph only");require(!functional_groups::definition(s.doc,left).empty()&&s.doc.atomLabel(right)=="Ph","collapse restores abbreviation with unselected neighbor intact");auto collapsed=s.doc.digest();auto foldedFormula=studio::analyze(s.doc,s.selected);require(foldedFormula.valid&&foldedFormula.plain==formula.plain&&std::abs(foldedFormula.exactMass-formula.exactMass)<1e-8,"collapse preserves formula and exact mass");
        require(s.undo().ok()&&s.doc.digest()==expanded,"collapse atomic undo");require(s.undo(true).ok()&&s.doc.digest()==collapsed,"collapse redo");std::ofstream(dir+"/recollapsed.cdxml")<<persistence::writeCdxmlToString(s.doc);
        expandPending=false;execute(Button("","","","@expandGroups"));paint();std::ofstream(dir+"/reexpanded.cdxml")<<persistence::writeCdxmlToString(s.doc);require(s.doc.stats().aliveAtoms==8,"recollapsed fragment expands again");
        s.selected={ObjectRef(ObjectKind::Atom,right)};expandPending=false;execute(Button("","","","@expandGroups"));paint();require(s.doc.stats().aliveAtoms==13,"independently expand second abbreviation");
        if(!customgroups::entries().empty()){
            auto name=customgroups::entries().front().name;reset();ObjectId n,g,b;s.doc.addAtom(Vec2(),7,&n);s.doc.addAtom(Vec2(30,0),6,&g);s.doc.addBond(n,g,&b);require(nicknames::apply(s.doc,g,name).ok(),"custom fixture");s.selected={ObjectRef(ObjectKind::Atom,g)};ready();std::ofstream(dir+"/custom-before.cdxml")<<persistence::writeCdxmlToString(s.doc);auto before=studio::analyze(s.doc,s.selected);require(before.valid,"custom formula valid");double start=now();execute(Button("","","","@expandGroups"));paint();log<<"custom_expand_ms="<<now()-start<<"\n";std::ofstream(dir+"/custom-expanded.cdxml")<<persistence::writeCdxmlToString(s.doc);
            start=now();execute(Button("","","","@collapseGroups"));paint();log<<"custom_collapse_ms="<<now()-start<<"\n";require(s.doc.atomLabel(g)==name&&s.doc.stats().aliveAtoms==2,"custom library name preferred when collapsing");auto after=studio::analyze(s.doc,s.selected);require(after.valid&&before.plain==after.plain&&std::abs(before.exactMass-after.exactMass)<1e-8,"custom collapse formula invariant");std::ofstream(dir+"/custom-recollapsed.cdxml")<<persistence::writeCdxmlToString(s.doc);
        }
        reset();{ObjectId c,g,f,cl,br,b,extra;s.doc.addAtom(Vec2(),6,&c);s.doc.addAtom(Vec2(30,0),6,&g);s.doc.addAtom(Vec2(-15,-25),9,&f);s.doc.addAtom(Vec2(-15,25),17,&cl);s.doc.addAtom(Vec2(0,30),35,&br);s.doc.addBond(c,g,&b);s.doc.setBondDisplay(b,BondDisplay::Wedge);s.doc.addBond(c,f,&extra);s.doc.addBond(c,cl,&extra);s.doc.addBond(c,br,&extra);nicknames::apply(s.doc,g,"Ph");s.selected={ObjectRef(ObjectKind::Atom,g)};ready();std::ofstream(dir+"/stereo-before.cdxml")<<persistence::writeCdxmlToString(s.doc);execute(Button("","","","@expandGroups"));paint();execute(Button("","","","@collapseGroups"));paint();require(s.doc.bonds().alive(b)&&s.doc.bonds().alive(b)->beginAtom==c&&s.doc.bonds().alive(b)->endAtom==g&&s.doc.bonds().alive(b)->display==BondDisplay::Wedge,"external stereobond ID, direction and display preserved");std::ofstream(dir+"/stereo-after.cdxml")<<persistence::writeCdxmlToString(s.doc);}
        reset();ObjectId a,b,bondId;s.doc.addAtom(Vec2(),6,&a);s.doc.addAtom(Vec2(30,0),6,&b);s.doc.addBond(a,b,&bondId);s.activateCommand("chooseSelectionTool_Marquee");ready();auto originalR=s.doc.digest();pointerOverCanvas=true;pointerPixel=s.view().toDevice(s.doc.atoms().alive(b)->position);SendMessageW(canvas,WM_KEYDOWN,'R',0);paint();require(s.doc.atomLabel(b)=="R"&&s.doc.stats().aliveAtoms==2&&s.doc.stats().aliveBonds==1,"R key marks existing terminal without extra atom or bond");SendMessageW(canvas,WM_CHAR,'r',0);require(!textEditor.active,"R key character consumed");auto marked=s.doc.digest();require(s.undo().ok()&&s.doc.digest()==originalR,"R label one-step undo");require(s.undo(true).ok()&&s.doc.digest()==marked,"R label redo");SendMessageW(canvas,WM_KEYDOWN,'R',0);require(s.doc.stats().aliveAtoms==2,"repeated R does not duplicate group");
        auto canvasDigest=s.doc.digest();
        showSettings(0);
        require(!GetDlgItem(settingsWindow.hwnd,810+StudioSettingsWindow::kGroups)&&!GetDlgItem(settingsWindow.hwnd,974),"settings have no custom groups entry or controls");
        ShowWindow(settingsWindow.hwnd,SW_HIDE);
        switchTab(5);
        const Button* manager=nullptr;
        for(const auto& group:visibleGroups())for(const auto& button:group.items)if(button.cmd=="@customGroups"){
            require(!manager,"only one functional group manager entry");manager=&button;
        }
        require(ribbonTabs.size()>5&&ribbonTabs[5].id=="tabTemplates"&&manager&&manager->enabled,"Templates owns the functional group manager");
        const auto card=manager->r;
        auto point=MAKELPARAM(int((card.X+card.Width/2)*scale),int((card.Y+card.Height/2)*scale));
        SendMessageW(h,WM_LBUTTONUP,0,point);
        require(groupsWindow.groupsOnly&&IsWindowVisible(GetDlgItem(groupsWindow.hwnd,974)),"template button opens the dedicated manager");
        require(IsWindowVisible(GetDlgItem(groupsWindow.hwnd,973)),"delete button visible");
        size_t definitions=customgroups::entries().size();if(definitions){auto list=GetDlgItem(groupsWindow.hwnd,974);::SendMessageW(list,LB_SETCURSEL,0,0);::SendMessageW(list,WM_KEYDOWN,VK_DELETE,0);require(customgroups::entries().size()==definitions-1&&size_t(::SendMessageW(list,LB_GETCOUNT,0,0))==definitions-1,"Delete removes selected definition and refreshes list");require(s.doc.digest()==canvasDigest,"library deletion leaves document intact");}
        ShowWindow(groupsWindow.hwnd,SW_HIDE);screenshot(dir+"/templates-custom-groups.png");
        log<<"single_selection=true\ncollapse=true\ncustom_roundtrip=true\nR_endpoint=true\nrepaint_without_click=true\ntemplates_entry=true\nDelete_key=true\npassed\n";s.dirty=false;PostMessageW(h,WM_CLOSE,0,0);return;
    }
    if(std::getenv("MOLECULE_STUDIO_EXPAND_REFRESH_CHECK")){
        _putenv_s("MOLECULE_STUDIO_GROUP_LIBRARY",(dir+"/groups.xml").c_str());customgroups::loaded()=false;customgroups::entries().clear();customgroups::readError().clear();customgroups::load();
        std::vector<std::string> labels={"Ph"};if(!customgroups::entries().empty())labels.push_back(customgroups::entries().front().name);
        std::ofstream log(dir+"/expand-refresh-check.txt");
        for(auto label:labels){
            s.cancel();s.doc=Document();s.history.clear();s.selected.clear();s.input.bindDocument(s.doc.id());ObjectId n,g,b;
            s.doc.addAtom(Vec2(),7,&n);s.doc.addAtom(Vec2(14.4,0),6,&g);s.doc.addBond(n,g,&b);require(nicknames::apply(s.doc,g,label).ok(),"create nickname fixture");s.refresh();s.selected=s.all();s.fit();
            invalidate();UpdateWindow(h);UpdateWindow(canvas);ValidateRect(canvas,nullptr);
            std::vector<uint8_t> before,after;require(gl->readPixels(0,0,s.renderView.widthPx,s.renderView.heightPx,&before).ok(),"read collapsed picture");
            auto original=s.doc.digest();auto paints=canvasPaints;double start=now();
            execute(Button("","","","@expandGroups"));
            require(expandPending&&s.doc.digest()!=original,"toolbar expanded molecular graph");
            require(GetUpdateRect(canvas,nullptr,FALSE)!=FALSE,"expansion itself invalidates canvas without another click");
            UpdateWindow(canvas);require(canvasPaints>paints,"expansion paints without further pointer input");
            require(gl->readPixels(0,0,s.renderView.widthPx,s.renderView.heightPx,&after).ok()&&before!=after,"expanded structure immediately replaces collapsed picture");
            log<<label<<" expand_and_paint_ms="<<now()-start<<"\n";log.flush();
            auto expanded=s.doc.digest();require(s.undo().ok()&&s.doc.digest()==original,"expansion remains undoable");require(s.undo(true).ok()&&s.doc.digest()==expanded,"expansion redo");
            // Re-arm the existing second-click cleanup behavior after undo/redo.
            expandPending=true;expandDigest=s.doc.digest();expandDocument=s.doc.id();expandSelection=s.selected;
            invalidate();UpdateWindow(h);UpdateWindow(canvas);ValidateRect(canvas,nullptr);paints=canvasPaints;
            execute(Button("","","","@expandGroups"));require(!expandPending,"second toolbar click runs cleanup");
            require(GetUpdateRect(canvas,nullptr,FALSE)!=FALSE,"cleanup itself invalidates canvas");UpdateWindow(canvas);require(canvasPaints>paints,"cleanup paints without further pointer input");
        }
        s.dirty=false;log<<"passed\n";PostMessageW(h,WM_CLOSE,0,0);return;
    }
    if(std::getenv("MOLECULE_STUDIO_GROUP_PREVIEW_CHECK")){
        _putenv_s("MOLECULE_STUDIO_GROUP_LIBRARY",(dir+"/groups.xml").c_str());customgroups::loaded()=false;customgroups::entries().clear();customgroups::readError().clear();customgroups::load();require(!customgroups::entries().empty(),"custom fixture loaded");
        const auto first=customgroups::entries().front();customgroups::entries().push_back({"PhPreview",nickdata::find("Ph")->fragment});customgroups::entries().push_back({"BrokenPreview","broken"});
        studio_i18n::pathOverride()=W(dir+"/interface.ini");ai.storageOverride=W(dir+"/ai");CreateDirectoryW(ai.storageOverride.c_str(),nullptr);
        showCustomGroups();auto& sw=groupsWindow;auto original=s.doc.digest();
        auto choose=[&](int row){::SendDlgItemMessageW(sw.hwnd,974,LB_SETCURSEL,row,0);::SendMessageW(sw.hwnd,WM_COMMAND,MAKEWPARAM(974,LBN_SELCHANGE),(LPARAM)GetDlgItem(sw.hwnd,974));};
        choose(0);require(sw.groupPreview&&sw.previewName==first.name&&sw.previewError.empty(),"selected custom group previews");
        std::vector<uint8_t> a,b;
        auto pixels=[&](std::vector<uint8_t>& out){InvalidateRect(sw.hwnd,nullptr,FALSE);UpdateWindow(sw.hwnd);require(sw.groupRenderer&&sw.groupRenderer->readPixels(0,0,sw.previewRect.right-sw.previewRect.left-int(12*GetDpiForWindow(sw.hwnd)/96.),sw.previewRect.bottom-sw.previewRect.top-int(24*GetDpiForWindow(sw.hwnd)/96.),&out).ok(),"read preview pixels");};
        pixels(a);choose(1);pixels(b);require(a!=b,"selection switches structure preview");
        choose(2);require(!sw.groupPreview&&!sw.previewError.empty(),"corrupt entry has clear preview error");choose(0);
        auto formulaFixture=[&](){Session v;ObjectId n,g,bond;v.doc.addAtom(Vec2(),7,&n);v.doc.addAtom(Vec2(14.4,0),6,&g);v.doc.addBond(n,g,&bond);require(nicknames::apply(v.doc,g,first.name).ok(),"apply user definition");v.refresh();v.selected=v.all();auto before=v.doc.digest();auto formula=studio::analyze(v.doc,v.selected);require(formula.valid,"user definition formula recognized");auto xml=persistence::writeCdxmlToString(v.doc);std::ofstream(dir+"/user-before.cdxml")<<xml;auto t=App::now();std::string expanded=nicknameexpand::expand(xml);double ms=App::now()-t;std::ofstream(dir+"/user-expanded.cdxml")<<expanded;require(v.doc.digest()==before,"analysis preserves source");std::ofstream(dir+"/user-formula.txt")<<formula.plain<<"\nmass="<<formula.averageMass<<" native_ms="<<ms<<"\n";};formulaFixture();
        auto capture=[&](const char* name){RedrawWindow(sw.hwnd,nullptr,nullptr,RDW_INVALIDATE|RDW_UPDATENOW|RDW_ALLCHILDREN);RECT r;GetWindowRect(sw.hwnd,&r);HDC dc=GetDC(sw.hwnd),mem=CreateCompatibleDC(dc);auto bmp=CreateCompatibleBitmap(dc,r.right-r.left,r.bottom-r.top);auto old=SelectObject(mem,bmp);PrintWindow(sw.hwnd,mem,2);SelectObject(mem,old);Bitmap image(bmp,nullptr);UINT n=0,bytes=0;GetImageEncodersSize(&n,&bytes);std::vector<BYTE> data(bytes);auto codecs=(ImageCodecInfo*)data.data();GetImageEncoders(n,bytes,codecs);for(UINT i=0;i<n;++i)if(wcscmp(codecs[i].MimeType,L"image/png")==0)image.Save(W(dir+"/"+name+".png").c_str(),&codecs[i].Clsid,0);DeleteObject(bmp);DeleteDC(mem);ReleaseDC(sw.hwnd,dc);};
        capture("group-preview");UINT dpi=GetDpiForWindow(sw.hwnd);SetWindowPos(sw.hwnd,0,0,0,MulDiv(740,dpi,96),MulDiv(540,dpi,96),SWP_NOMOVE|SWP_NOZORDER);capture("group-preview-small");
        require(s.doc.digest()==original,"preview leaves canvas unchanged");sw.select(0);ShowWindow(sw.hwnd,SW_HIDE);s.dirty=false;std::ofstream(dir+"/group-preview-check.json")<<"{\"passed\":true,\"selection_switch\":true,\"user_formula\":true,\"source_preserved\":true,\"corrupt_entry\":true}";PostMessageW(h,WM_CLOSE,0,0);return;
    }
    if(std::getenv("MOLECULE_STUDIO_FULL_I18N")){
        CreateDirectoryW(W(dir).c_str(),nullptr);studio_i18n::pathOverride()=W(dir+"/language-test.ini");studio_i18n::current()=0;ai.storageOverride=W(dir+"/ai");CreateDirectoryW(ai.storageOverride.c_str(),nullptr);
        showSettings(0);auto digest=s.doc.digest();auto parent=settingsWindow.hwnd;
        auto button=studio_i18n::createWindowEx(0,L"BUTTON",L"开始",WS_CHILD,0,0,100,30,parent,(HMENU)7000,GetModuleHandleW(0),0);
        auto editFixture=studio_i18n::createWindowEx(0,L"EDIT",L"开始 表格 用户输入 123",WS_CHILD,0,0,100,30,parent,(HMENU)7001,GetModuleHandleW(0),0);
        auto combo=studio_i18n::createWindowEx(0,L"COMBOBOX",L"",WS_CHILD|CBS_DROPDOWNLIST,0,0,100,100,parent,(HMENU)7002,GetModuleHandleW(0),0);
        studio_i18n::sendMessage(combo,CB_ADDSTRING,0,(LPARAM)L"纵向");studio_i18n::sendMessage(combo,CB_ADDSTRING,0,(LPARAM)L"横向");studio_i18n::sendMessage(combo,CB_SETCURSEL,1,0);
        auto list=studio_i18n::createWindowEx(0,WC_LISTVIEWW,L"",WS_CHILD|LVS_REPORT,0,0,100,100,parent,(HMENU)7003,GetModuleHandleW(0),0);LVCOLUMNW col={};col.mask=LVCF_TEXT;col.pszText=(wchar_t*)L"快捷键";studio_i18n::sendMessage(list,LVM_INSERTCOLUMNW,0,(LPARAM)&col);LVITEMW item={};item.mask=LVIF_TEXT;item.pszText=(wchar_t*)L"原子热点";studio_i18n::sendMessage(list,LVM_INSERTITEMW,0,(LPARAM)&item);
        auto tabFixture=studio_i18n::createWindowEx(0,WC_TABCONTROLW,L"",WS_CHILD,0,0,100,100,parent,(HMENU)7004,GetModuleHandleW(0),0);TCITEMW tabItem={};tabItem.mask=TCIF_TEXT;tabItem.pszText=(wchar_t*)L"结构绘图";studio_i18n::sendMessage(tabFixture,TCM_INSERTITEMW,0,(LPARAM)&tabItem);
        auto actual=[](HWND h){wchar_t v[4096]={};::GetWindowTextW(h,v,4096);return std::wstring(v);};
        auto capture=[&](const std::string& name){RedrawWindow(h,0,0,RDW_INVALIDATE|RDW_UPDATENOW|RDW_ALLCHILDREN);RECT r;GetWindowRect(h,&r);int width=r.right-r.left,height=r.bottom-r.top;HDC dc=GetDC(h),mem=CreateCompatibleDC(dc);auto bmp=CreateCompatibleBitmap(dc,width,height);auto old=SelectObject(mem,bmp);PrintWindow(h,mem,2);SelectObject(mem,old);Bitmap image(bmp,nullptr);UINT n=0,bytes=0;GetImageEncodersSize(&n,&bytes);std::vector<BYTE> data(bytes);auto codecs=(ImageCodecInfo*)data.data();GetImageEncoders(n,bytes,codecs);for(UINT i=0;i<n;++i)if(wcscmp(codecs[i].MimeType,L"image/png")==0)image.Save(W(dir+"/"+name+".png").c_str(),&codecs[i].Clsid,0);DeleteObject(bmp);DeleteDC(mem);ReleaseDC(h,dc);};
        SetWindowPos(h,0,0,0,1500,950,SWP_NOMOVE|SWP_NOZORDER);ribbonCompact=false;ribbonVisible=true;ShowWindow(parent,SW_HIDE);
        for(int language=0;language<15;++language){studio_i18n::current()=language;settingsWindow.translate();studio_i18n::refreshAll();layout();
            wchar_t tabCaption[1024]={};TCITEMW tabRead={};tabRead.mask=TCIF_TEXT;tabRead.pszText=tabCaption;tabRead.cchTextMax=1024;::SendMessageW(tabFixture,TCM_GETITEMW,0,(LPARAM)&tabRead);require(std::wstring(tabCaption)==studio_i18n::tr(L"结构绘图"),"native tabs relocalize");
            require(actual(button)==studio_i18n::tr(L"开始"),"existing button relocalizes");require(actual(editFixture)==L"开始 表格 用户输入 123","user input remains verbatim");
            require(actual(combo)==studio_i18n::tr(L"横向"),"combo visible label localized");wchar_t original[100]={};studio_i18n::getWindowText(combo,original,100);require(std::wstring(original)==L"横向","combo retains canonical value");require((GetWindowLongPtrW(combo,GWL_STYLE)&WS_VISIBLE)==0,"refresh does not show hidden controls");
            wchar_t cell[1024]={};LVITEMW read={};read.iSubItem=0;read.pszText=cell;read.cchTextMax=1024;::SendMessageW(list,LVM_GETITEMTEXTW,0,(LPARAM)&read);require(std::wstring(cell)==studio_i18n::tr(L"原子热点"),"existing list cells relocalize");
            for(auto& row:studio_i18n::catalog()){require(row.second.text[language]&&*row.second.text[language],"all locale entries exist");if(language!=0&&language!=1&&language!=3)require(!studio_i18n::hasHan(row.second.text[language]),"no untranslated Chinese in locale catalog");require(std::wstring(row.second.text[language]).find(L'\u2047')==std::wstring::npos,"no tokenizer replacement symbols");}
            require(studio_i18n::tr(L"打开失败：C:\\temp\\开始.r62doc").find(L"C:\\temp\\开始.r62doc")!=std::wstring::npos,"paths in diagnostics are unchanged");
            ribbonTab=5;layout();
            bool opened=false;
            for(const auto& group:visibleGroups())for(const auto& item:group.items)if(item.cmd=="@customGroups"){
                require(!opened&&item.enabled&&item.r.X>=0,"functional group button reachable");
                auto point=MAKELPARAM(int((item.r.X+item.r.Width/2)*scale),int((item.r.Y+item.r.Height/2)*scale));
                SendMessageW(h,WM_LBUTTONUP,0,point);
                require(IsWindowVisible(groupsWindow.hwnd)&&actual(groupsWindow.hwnd)==studio_i18n::tr(L"自定义官能团"),"localized functional group manager opens");
                ShowWindow(groupsWindow.hwnd,SW_HIDE);opened=true;
            }
            require(opened,"functional group manager on Templates");
            ribbonTab=0;layout();
            if(language==2){for(size_t tab=0;tab<ribbonTabs.size();++tab){ribbonTab=tab;layout();capture("en-tab-"+std::to_string(tab));}ribbonTab=0;layout();}
            else if(language==0||language==3||language==5||language==6||language==8||language==11||language==12)capture("home-"+std::to_string(language));
        }
        require(s.doc.digest()==digest,"language changes leave document unchanged");
        DestroyWindow(tabFixture);DestroyWindow(button);DestroyWindow(editFixture);DestroyWindow(combo);DestroyWindow(list);studio_i18n::current()=0;
        std::ofstream report(dir+"/full-i18n-results.json");report<<"{\"passed\":true,\"languages\":15,\"catalog_keys\":"<<studio_i18n::catalog().size()<<",\"live_controls\":true,\"combo_canonical_value\":true,\"hidden_controls\":true,\"user_input_verbatim\":true,\"document_unchanged\":true,\"no_chinese_leaks\":true,\"english_tabs\":7}";PostQuitMessage(0);return;
    }
    if(std::getenv("MOLECULE_STUDIO_SETTINGS_ONLY")){
        CreateDirectoryW(W(dir).c_str(),nullptr);studio_i18n::pathOverride()=W(dir+"/language-test.ini");studio_i18n::current()=0;
        ai.storageOverride=W(dir+"/ai");CreateDirectoryW(ai.storageOverride.c_str(),nullptr);
        showSettings(0);auto& sw=settingsWindow;auto digest=s.doc.digest();
        require(!sw.completionReady,"hidden lists are lazy");
        sw.set(910,L"18.5");sw.set(950,L"User draft stays unchanged / 用户草稿");
        for(int category=0;category<sw.kCategories;++category){if(category==sw.kGroups)continue;sw.select(category);UpdateWindow(sw.hwnd);
            for(int id=910;id<=981;++id)if(sw.group(id)>=0&&GetDlgItem(sw.hwnd,id))require(bool(IsWindowVisible(GetDlgItem(sw.hwnd,id)))==(sw.group(id)==category),"exclusive page visibility");}
        require(sw.completionReady,"lists fill on first use");
        auto capture=[&](const std::string& file){UpdateWindow(sw.hwnd);RECT r;GetWindowRect(sw.hwnd,&r);int width=r.right-r.left,height=r.bottom-r.top;HDC dc=GetDC(sw.hwnd),mem=CreateCompatibleDC(dc);HBITMAP bmp=CreateCompatibleBitmap(dc,width,height);auto old=SelectObject(mem,bmp);PrintWindow(sw.hwnd,mem,2);SelectObject(mem,old);Bitmap image(bmp,nullptr);UINT n=0,bytes=0;GetImageEncodersSize(&n,&bytes);std::vector<BYTE> data(bytes);auto codecs=(ImageCodecInfo*)data.data();GetImageEncoders(n,bytes,codecs);for(UINT i=0;i<n;++i)if(wcscmp(codecs[i].MimeType,L"image/png")==0)image.Save(W(dir+"/"+file+".png").c_str(),&codecs[i].Clsid,0);DeleteObject(bmp);DeleteDC(mem);ReleaseDC(sw.hwnd,dc);};
        for(int language=0;language<15;++language){sw.select(7);require(IsWindowVisible(GetDlgItem(sw.hwnd,sw.kLang+language)),"language button visible");SendMessageW(sw.hwnd,WM_COMMAND,MAKEWPARAM(sw.kLang+language,BN_CLICKED),0);
            require(studio_i18n::current()==language&&studio_i18n::load()==language,"language persists");
            require(sw.text(800)==studio_i18n::tr(L"保存设置"),"button translated");
            for(auto& row:studio_i18n::catalog())require(row.second.text[language]&&*row.second.text[language],"complete language catalog");
            require(sw.text(910)==L"18.5"&&sw.text(950)==L"User draft stays unchanged / 用户草稿","draft survives language change");
            sw.select(7);capture("language-"+std::to_string(language));sw.select(0);capture("drawing-"+std::to_string(language));
            if(language==0||language==2||language==11){sw.select(sw.kContext);capture("context-"+std::to_string(language));sw.select(8);capture("about-"+std::to_string(language));}
        }
        studio_i18n::current()=0;sw.translate();
        sw.set(968,L"SO4");
        SendMessageW(sw.hwnd,WM_TIMER,2,0);require(!sw.completionKeys.empty(),"debounced formula search");
        sw.set(968,L"");SendMessageW(sw.hwnd,WM_TIMER,2,0);
        // Compare original eager visibility/layout switching with optimized switching
        // in the same binary, window and warmed data. Include synchronous paint.
        auto legacyLayout=[&](){
        RECT r;GetClientRect(sw.hwnd,&r);double dpi=GetDpiForWindow(sw.hwnd)/96.;auto px=[&](int n){return int(n*dpi);};int w=r.right,h=r.bottom,x=px(202),right=w-px(30),content=right-x;
        auto move=[&](int id,int a,int b,int c,int d){MoveWindow(GetDlgItem(sw.hwnd,id),a,b,std::max(1,c),std::max(1,d),TRUE);};
        int order[]={0,1,4,2,3,5,6};for(int i=0;i<7;i++)move(810+order[i],px(16),px(87+i*46),px(146),px(40));
        move(916,x,px(104),content,px(200));move(914,x,px(166),px(230),px(200));move(915,x+px(250),px(166),px(86),px(32));move(910,x,px(240),px(160),px(32));move(911,x+px(204),px(240),px(160),px(32));move(912,x,px(292),content-px(158),px(30));move(913,right-px(144),px(292),px(144),px(34));
        move(917,x,px(332),content,px(30));
        move(920,x,px(134),content,px(32));move(921,x,px(202),content,px(32));move(922,x,px(242),content,px(26));
        move(923,x,px(308),std::max(px(180),content-px(120)),px(220));move(924,right-px(108),px(308),px(108),px(32));move(925,x,px(354),px(118),px(34));move(926,x,px(400),content,px(40));
        move(940,x,px(145),px(200),px(230));move(941,x+px(220),px(145),px(144),px(120));
        move(942,x,px(222),px(160),px(32));move(943,x+px(204),px(222),px(160),px(32));
        move(944,x,px(305),px(160),px(32));move(945,x+px(204),px(305),px(160),px(32));
        move(946,x,px(352),content,px(26));
        move(930,x,px(143),px(180),px(36));move(931,x,px(205),content,px(200));move(932,x,px(425),content,px(28));
        move(950,x,px(142),content,std::max(px(180),h-px(340)));move(951,x,h-px(162),px(158),px(34));move(952,x,px(108),content,px(24));move(953,x,h-px(120),content,px(24));
        // 基团补齐页：总开关、公式排版、可勾选缩写清单、自定义缩写。
        move(969,x,px(96),content,px(26));move(966,x,px(128),content,px(26));
        move(960,x,px(162),px(110),px(22));move(968,x+px(114),px(158),content-px(114),px(28));
        move(970,x,px(108),content,px(100));move(971,x,px(224),content-px(150),px(30));move(972,right-px(138),px(224),px(138),px(30));move(974,x,px(270),content,std::max(px(100),h-px(420)));move(973,right-px(138),h-px(140),px(138),px(30));
        {int listTop=px(190),listHeight=std::max(px(96),h-listTop-px(246));move(961,x,listTop,content,listHeight);
         auto list=GetDlgItem(sw.hwnd,961);if(list){
            int check=px(26),origin=px(86),nameWidth=std::max(px(120),content-check-origin-px(28));
            SendMessageW(list,LVM_SETCOLUMNWIDTH,0,WPARAM(check));SendMessageW(list,LVM_SETCOLUMNWIDTH,1,WPARAM(nameWidth));SendMessageW(list,LVM_SETCOLUMNWIDTH,2,WPARAM(origin));
         }}
        move(962,x,h-px(196),std::max(px(120),content-px(270)),px(30));
        move(963,right-px(250),h-px(196),px(108),px(30));move(964,right-px(134),h-px(196),px(134),px(30));
        move(965,x,h-px(156),px(150),px(30));move(967,x+px(164),h-px(156),std::max(px(120),content-px(164)),px(30));
        move(802,x,h-px(88),content,px(28));move(800,right-px(228),h-px(46),px(126),px(32));move(801,right-px(90),h-px(46),px(90),px(32));
    };
        auto bench=[&](bool legacy){sw.paintCacheDisabled=legacy;std::vector<double> samples;for(int round=0;round<4;++round)for(int category=0;category<7;++category){auto begin=std::chrono::steady_clock::now();
            if(legacy){sw.category=category;for(int id=910;id<=974;++id){int g=sw.group(id);if(g>=0)ShowWindow(GetDlgItem(sw.hwnd,id),g==category?SW_SHOW:SW_HIDE);}for(int id=810;id<=816;++id)InvalidateRect(GetDlgItem(sw.hwnd,id),0,TRUE);legacyLayout();InvalidateRect(sw.hwnd,0,TRUE);}
            else sw.select(category);RedrawWindow(sw.hwnd,0,0,RDW_UPDATENOW|RDW_ALLCHILDREN);samples.push_back(std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count());}
            std::sort(samples.begin(),samples.end());return samples[size_t(samples.size()*.95)];};
        sw.select(6);double oldMs=bench(true),newMs=bench(false);sw.paintCacheDisabled=false;sw.select(7);
        require(s.doc.digest()==digest,"settings navigation leaves document unchanged");
        require(!studio_i18n::save(15)&&!studio_i18n::save(-1),"invalid languages rejected");
        WritePrivateProfileStringW(L"Interface",L"Language",L"invalid",studio_i18n::path().c_str());require(studio_i18n::load()==0,"unknown language falls back to Chinese");studio_i18n::save(0);
        std::ofstream report(dir+"/settings-results.json");report<<"{\"passed\":true,\"languages\":15,\"catalog_keys\":"<<studio_i18n::catalog().size()<<",\"legacy_switch_p95_ms\":"<<oldMs<<",\"optimized_switch_p95_ms\":"<<newMs<<",\"draft_preserved\":true,\"document_unchanged\":true,\"lazy_lists\":true,\"visibility\":true,\"persistence\":true}";
        PostQuitMessage(0);return;
    }
    CreateDirectoryW(W(dir+"/ai").c_str(),nullptr);ai.storageOverride=W(dir+"/ai");drawingSettings.path=W(dir+"/drawing.ini");
    showSettings(0);require(IsWindow(settingsWindow.hwnd),"settings window exists");
    require(IsWindowVisible(GetDlgItem(settingsWindow.hwnd,910))&&!IsWindowVisible(GetDlgItem(settingsWindow.hwnd,920)),"drawing category controls");
    {auto& sw=settingsWindow;auto original=drawingSettings;auto callback=sw.applyDrawing;bool silent=sw.silent;sw.silent=true;auto before=s.doc.digest();int applied=0;bool appliedCurrent=true;
        sw.applyDrawing=[&](const DrawingSettings&,bool current){++applied;appliedCurrent=current;};
        for(int id=1001;id<=1010;++id)require(IsWindowVisible(GetDlgItem(sw.hwnd,id)),"detailed drawing control visible");
        for(size_t i=0;i<journalStyles().size();++i){sw.chooseDrawingStyle(int(i));auto d=sw.drawingDraft();const auto& preset=journalStyles()[i];require(std::abs(d.hashSpacing-preset.hashSpacing)<.0001&&std::abs(d.bondSpacing-preset.bondSpacing)<.0001&&d.captionFontName==preset.captionFont,"all journal presets fill independent values");}
        sw.chooseDrawingStyle(0);sw.set(1001,L"110");sw.set(1002,L"24");sw.set(1003,L"3.2");sw.set(1004,L"2.3");sw.set(1005,L"3.5");sw.set(1008,L"Times New Roman");sw.set(1009,L"13");CheckDlgButton(sw.hwnd,912,BST_UNCHECKED);sw.dirty[0]=true;
        require(sw.save()&&applied==1&&!appliedCurrent&&s.doc.digest()==before,"save detailed defaults without applying document");
        DrawingSettings re;re.path=original.path;re.load();require(re.chainAngle==110&&re.boldWidth==3.2&&re.captionFontSize==13,"detailed UI values persist");
        SendMessageW(sw.hwnd,WM_COMMAND,MAKEWPARAM(1006,BN_CLICKED),0);require(drawingSettings.templates().size()==1,"save-as button creates reusable template");
        require(!sw.storeDrawingTemplate(L"ACS Document 1996",sw.drawingDraft()),"built-in templates protected");
        sw.fillDrawingStyles();sw.chooseDrawingStyle(int(journalStyles().size()));require(sw.drawingDraft().chainAngle==110&&sw.drawingDraft().captionFontSize==13,"reuse custom template");
        sw.set(1005,L"0");sw.dirty[0]=true;require(!sw.save()&&applied==1,"invalid detail rejected before apply");
        sw.chooseDrawingStyle(int(journalStyles().size()));SendMessageW(sw.hwnd,WM_COMMAND,MAKEWPARAM(1007,BN_CLICKED),0);require(drawingSettings.templates().empty(),"delete button removes custom template");
        {auto nextFamily=textEditor.nextFamily;auto nextSize=textEditor.nextSize;auto style=original;style.fontName=L"Arial";style.fontSize=9;style.captionFontName=L"Times New Roman";style.captionFontSize=13;style.chainAngle=110;style.bondSpacing=24;callback(style,true);
         require(textEditor.nextFamily=="Times New Roman"&&textEditor.nextSize==13,"applied caption defaults reach native text editor");textEditor.begin(kInvalidObjectId,kInvalidObjectId,Vec2(60,60));require(textEditor.family=="Times New Roman"&&textEditor.size==13,"new native caption uses independent font and size");require(textEditor.finish(false).ok(),"cancel temporary caption");require(s.undo().ok()&&s.doc.digest()==before,"undo restores every detailed drawing setting");textEditor.nextFamily=nextFamily;textEditor.nextSize=nextSize;}
        drawingSettings=original;drawingSettings.save();sw.applyDrawing=callback;sw.silent=silent;sw.dirty[0]=false;sw.populate();sw.select(0);
        std::ofstream(dir+"/detailed-settings-ui-checks.json")<<"{\"passed\":true,\"all_presets\":true,\"independent_fields\":true,\"save_without_apply\":true,\"save_as\":true,\"reuse\":true,\"delete\":true,\"invalid_rejected\":true}";
    }
    {
        auto& sw=settingsWindow;
        sw.select(sw.kContext);
        auto list=GetDlgItem(sw.hwnd,sw.kMenuList);
        require(IsWindowVisible(list)&&!sw.menuRows.empty()&&sw.menuHeaders.size()==sw.menuRows.size(),"categories start collapsed");
        auto clickHeader=[&](int row){
            RECT bounds={};ListView_GetItemRect(list,row,&bounds,LVIR_BOUNDS);
            LPARAM at=MAKELPARAM(95,(bounds.top+bounds.bottom)/2);
            SendMessageW(list,WM_LBUTTONDOWN,MK_LBUTTON,at);SendMessageW(list,WM_LBUTTONUP,0,at);
        };
        auto collapsed=sw.menuRows.size();
        for(auto& header:sw.menuHeaders){
            bool expected=header.second==L"反应"||header.second==L"结构分析"||header.second==L"导出与标识符";
            require(sw.popupFoldDraft.at(header.second)==expected,"default menu presentation");
        }
        SettingsButtonAudit::capture(sw.hwnd,W(dir+"/menu-layout.png"));
        auto clickMode=[&](int header,bool folded){
            RECT cell={};ListView_GetSubItemRect(list,header,2,LVIR_BOUNDS,&cell);
            LPARAM at=MAKELPARAM(cell.left+(cell.right-cell.left)*(folded?3:1)/4,(cell.top+cell.bottom)/2);
            SendMessageW(list,WM_LBUTTONDOWN,MK_LBUTTON,at);SendMessageW(list,WM_LBUTTONUP,0,at);
        };
        auto firstCategory=sw.menuHeaders.at(0);clickMode(0,true);clickMode(0,true);
        require(sw.menuRows.size()==collapsed&&sw.popupFoldDraft.at(firstCategory)&&!contextmenu::folded(firstCategory),"popup mode independent from settings fold and pending until save");
        sw.saveMenuChoices();sw.fillMenuChoices();require(sw.popupFoldDraft.at(firstCategory),"reload saved submenu choice");
        clickMode(0,false);sw.saveMenuChoices();clickHeader(0);
        require(sw.menuRows.size()>collapsed&&sw.menuRows[1],"click expands category");
        bool old=ListView_GetCheckState(list,1);ListView_SetCheckState(list,1,!old);
        clickHeader(0);require(sw.menuRows.size()==collapsed,"click collapses category");
        clickHeader(0);require(bool(ListView_GetCheckState(list,1))!=old,"fold preserves pending checkbox");
        ListView_SetCheckState(list,1,old);clickHeader(0);
        bool initial=ListView_GetCheckState(list,0);
        ListView_SetCheckState(list,0,!initial);
        require(sw.menuRows.size()==collapsed,"collapsed checkbox does not expand category");
        for(size_t i=0;i<sw.menuRows.size();++i)if(!sw.menuRows[i])sw.foldMenuCategory(int(i),true);
        sw.fillMenuChoices();
        std::vector<int> commands;for(size_t i=0;i<sw.menuRows.size();++i)if(sw.menuRows[i])commands.push_back(int(i));
        std::vector<bool> original;
        auto verifyAll=[&](){
            for(int i:commands){
                const auto& option=*sw.menuRows[i];
                HMENU menu=CreatePopupMenu();AppendMenuW(menu,MF_STRING,option.command,option.caption);
                contextmenu::filter(menu,option.scope);
                require((GetMenuItemCount(menu)==1)==bool(ListView_GetCheckState(list,i)),"context action follows its own preference");
                DestroyMenu(menu);
            }
        };
        auto verifySelection=[&](){
            HMENU menu=CreatePopupMenu();appendSelectionContextMenu(menu,true,true);
            for(int command:{1,2,3,4,5,6,7,8,9,10,11,12,13,185}){
                auto option=contextmenu::find(contextmenu::Selection,command);
                require(option&&contextmenu::visible(*option)==(GetMenuState(menu,command,MF_BYCOMMAND)!=UINT(-1)),"selection command matches settings");
            }
            DestroyMenu(menu);
        };
        verifyAll();verifySelection();
        {
            std::vector<bool> restored;
            for(int i:commands)restored.push_back(ListView_GetCheckState(list,i)!=FALSE);
            ListView_SetCheckState(list,0,TRUE);ListView_SetCheckState(list,0,FALSE);
            for(size_t i=1;i<sw.menuRows.size()&&sw.menuRows[i];++i)
                require(!ListView_GetCheckState(list,i),"disable whole category");
            ListView_SetCheckState(list,1,TRUE);sw.saveMenuChoices();verifyAll();
            HMENU flat=CreatePopupMenu();appendSelectionContextMenu(flat,true,true);
            HMENU grouped=contextmenu::groupedMenu(contextmenu::Selection,flat);
            require(GetMenuItemCount(grouped)>0,"visible categories");
            int separators=0;
            for(int i=0;i<GetMenuItemCount(grouped);++i){
                if(auto child=GetSubMenu(grouped,i)){
                    auto option=contextmenu::find(contextmenu::Selection,GetMenuItemID(child,0));
                    require(option&&contextmenu::folded(option->category),"only folded groups use submenus");
                }else if(!(GetMenuState(grouped,i,MF_BYPOSITION)&MF_SEPARATOR)){
                    auto option=contextmenu::find(contextmenu::Selection,GetMenuItemID(grouped,i));
                    require(!option||!contextmenu::folded(option->category),"expanded groups at top level");
                }
                if(GetMenuState(grouped,i,MF_BYPOSITION)&MF_SEPARATOR){
                    ++separators;require(i>0&&i+1<GetMenuItemCount(grouped)&&!(GetMenuState(grouped,i-1,MF_BYPOSITION)&MF_SEPARATOR),"only between visible groups");
                }
            }
            require(separators>0,"separators between categories");
            DestroyMenu(grouped);DestroyMenu(flat);
            for(size_t i=0;i<restored.size();++i)ListView_SetCheckState(list,commands[i],restored[i]);
            sw.saveMenuChoices();
        }
        for(int i:commands){original.push_back(ListView_GetCheckState(list,i)!=FALSE);ListView_SetCheckState(list,i,!original.back());}
        require(sw.save(),"save all context preferences");verifyAll();verifySelection();
        for(size_t i=0;i<original.size();++i)ListView_SetCheckState(list,commands[i],original[i]);
        require(sw.save(),"restore context preferences");verifyAll();verifySelection();
        sw.select(8);require(IsWindowVisible(GetDlgItem(sw.hwnd,sw.kStorePage))&&sw.text(sw.kStorePage).find(L"9nc68npqh23x")!=std::wstring::npos,"verified Store product link visible");
        auto guide=GetDlgItem(sw.hwnd,sw.kTutorialButton);
        require(IsWindowVisible(guide),"illustrated guide on About page");
        RECT linkBox,guideBox;GetWindowRect(GetDlgItem(sw.hwnd,984),&linkBox);GetWindowRect(guide,&guideBox);
        require(linkBox.bottom<=guideBox.top,"guide has its own row");
        int openCount=0;auto openGuide=sw.openIllustratedTutorial;sw.openIllustratedTutorial=[&](){++openCount;};
        SendMessageW(guide,BM_CLICK,0,0);sw.openIllustratedTutorial=openGuide;
        require(openCount==1,"native guide button requests tutorial");
        sw.select(3);require(!IsWindowVisible(guide),"guide exclusive to About page");auto all=sw.text(931);sw.set(sw.kShortcutSearch,L"Ctrl");require(!sw.text(931).empty()&&sw.text(931).size()<all.size(),"shortcut search narrows displayed results");sw.set(sw.kShortcutSearch,L"");
        int savedLanguage=studio_i18n::current();
        sw.select(7);
        for(int i=0;i<15;++i){
            auto btn=GetDlgItem(sw.hwnd,sw.kLang+i);
            require(IsWindowVisible(btn)&&sw.text(sw.kLang+i)==studio_i18n::name(i),"language button shows native name");
            SendMessageW(btn,BM_CLICK,0,0);require(studio_i18n::current()==i&&studio_i18n::load()==i,"language button persists");
            wchar_t entry[256]={};
            LVITEMW first={};first.iSubItem=0;first.pszText=entry;first.cchTextMax=256;SendMessageW(list,LVM_GETITEMTEXTW,commands.front(),(LPARAM)&first);
            require(std::wstring(entry)==L"      "+studio_i18n::tr(sw.menuRows[commands.front()]->caption),"context command translated");
        }
        SendMessageW(GetDlgItem(sw.hwnd,sw.kLang+savedLanguage),BM_CLICK,0,0);sw.select(0);
        std::ofstream(dir+"/menu-language-check.txt")<<"context menu toggles, shortcut search, 15 native language buttons: PASS";
    }
    bool completionVisible=IsWindowVisible(GetDlgItem(settingsWindow.hwnd,917))!=0;require(completionVisible,"group completion toggle visible in settings");
    {auto before=s.doc.digest();bool original=chemcompletion::enabled();auto apply=settingsWindow.applyDrawing;int applied=0;
        settingsWindow.applyDrawing=[&](const DrawingSettings&,bool){++applied;};
        CheckDlgButton(settingsWindow.hwnd,917,original?BST_UNCHECKED:BST_CHECKED);SendMessageW(settingsWindow.hwnd,WM_COMMAND,MAKEWPARAM(917,BN_CLICKED),0);
        bool isolated=settingsWindow.completionDirty&&!settingsWindow.dirty[0],saved=settingsWindow.save(),changed=chemcompletion::enabled()!=original;
        bool persisted=(GetPrivateProfileIntW(L"Text",L"CompleteGroupLabels",original?1:0,chemcompletion::settingsPath().c_str())!=0)==!original;
        bool restored=chemcompletion::saveEnabled(original);settingsWindow.applyDrawing=apply;CheckDlgButton(settingsWindow.hwnd,917,original?BST_CHECKED:BST_UNCHECKED);bool documentUnchanged=s.doc.digest()==before;
        {std::ofstream result(dir+"/completion-check.json");result<<std::boolalpha<<"{\"toggle_visible\":"<<completionVisible<<",\"isolated_preference_dirty\":"<<isolated<<",\"saved\":"<<saved<<",\"runtime_changed\":"<<changed<<",\"persisted\":"<<persisted<<",\"original_preference_restored\":"<<restored<<",\"drawing_apply_count\":"<<applied<<",\"document_unchanged\":"<<documentUnchanged<<"}";}
        require(isolated&&saved&&changed&&persisted&&restored&&applied==0&&documentUnchanged,"completion preference persists without applying document drawing styles");}
    {// 基团补齐页：开关、公式排版、可勾选清单与自定义缩写
        settingsWindow.select(5);
        auto list=GetDlgItem(settingsWindow.hwnd,961);
        bool pageVisible=IsWindowVisible(GetDlgItem(settingsWindow.hwnd,969))&&IsWindowVisible(GetDlgItem(settingsWindow.hwnd,966))&&IsWindowVisible(list);
        require(pageVisible,"group completion page shows its controls");
        int rows=list?int(SendMessageW(list,LVM_GETITEMCOUNT,0,0)):0;
        require(rows>0&&size_t(rows)==completionsearch::search("").size(),"completion list is populated from the dictionary");
        settingsWindow.set(968,L"Boc");settingsWindow.fillCompletion();require(int(SendMessageW(list,LVM_GETITEMCOUNT,0,0))>0&&int(SendMessageW(list,LVM_GETITEMCOUNT,0,0))<rows,"search filters abbreviations");settingsWindow.set(968,L"");settingsWindow.fillCompletion();
        int sampleRow=0;while(sampleRow<rows&&settingsWindow.completionRows[sampleRow].entry.key.empty())++sampleRow;
        require(sampleRow<rows,"at least one editable abbreviation");auto sample=settingsWindow.completionRows[sampleRow].entry;
        ListView_SetItemState(list,sampleRow,LVIS_FOCUSED,LVIS_FOCUSED);SendMessageW(list,WM_KEYDOWN,VK_SPACE,0);
        NMLISTVIEW view={};view.hdr.hwndFrom=list;view.hdr.idFrom=961;view.hdr.code=LVN_ITEMCHANGED;view.iItem=0;view.uChanged=LVIF_STATE;
        SendMessageW(settingsWindow.hwnd,WM_NOTIFY,961,(LPARAM)&view);
        bool switched=false;for(const auto& entry:chemcompletion::list())if(entry.key==sample.key)switched=entry.enabled==!sample.enabled;
        require(switched,"list checkbox switches exactly one abbreviation");
        chemcompletion::setEnabled(sample.key,sample.enabled);settingsWindow.fillCompletion();
        // The page's master switch mirrors the one in 结构绘图.
        bool original=chemcompletion::enabled();
        CheckDlgButton(settingsWindow.hwnd,969,original?BST_UNCHECKED:BST_CHECKED);
        SendMessageW(settingsWindow.hwnd,WM_COMMAND,MAKEWPARAM(969,BN_CLICKED),0);
        bool mirrored=IsDlgButtonChecked(settingsWindow.hwnd,917)==(original?BST_UNCHECKED:BST_CHECKED)&&settingsWindow.completionDirty;
        CheckDlgButton(settingsWindow.hwnd,969,original?BST_CHECKED:BST_UNCHECKED);CheckDlgButton(settingsWindow.hwnd,917,original?BST_CHECKED:BST_UNCHECKED);settingsWindow.completionDirty=false;
        require(mirrored,"completion page master switch mirrors the drawing page");

        { // Exercise real search notifications and filtered checkbox identity.
            auto query=[&](const wchar_t* q){settingsWindow.set(968,q);SendMessageW(settingsWindow.hwnd,WM_COMMAND,MAKEWPARAM(968,EN_CHANGE),0);SendMessageW(settingsWindow.hwnd,WM_TIMER,2,0);};
            query(L"SO4");bool formulaRow=false;
            for(int i=0;i<int(settingsWindow.completionKeys.size());++i)if(settingsWindow.completionKeys[i].empty()){
                LVITEMW item={};item.stateMask=LVIS_STATEIMAGEMASK;auto image=SendMessageW(list,LVM_GETITEMSTATE,i,LVIS_STATEIMAGEMASK);require(image==0,"formula rows have no per-entry checkbox");formulaRow=true;
                NMLISTVIEW change={};change.hdr.hwndFrom=list;change.hdr.idFrom=961;change.hdr.code=LVN_ITEMCHANGED;change.iItem=i;change.uChanged=LVIF_STATE;auto disabled=chemcompletion::state().disabled;SendMessageW(settingsWindow.hwnd,WM_NOTIFY,961,(LPARAM)&change);require(chemcompletion::state().disabled==disabled,"formula selection does not alter abbreviation state");
            }
            require(formulaRow&&settingsWindow.text(802).find(L"公式")!=std::wstring::npos,"SO4 exposes formula scope and explanation");
            query(L"t bu");require(!settingsWindow.completionKeys.empty()&&settingsWindow.completionKeys[0]=="tbu","normalized filtered row keeps correct checkbox key");
            bool original=true;for(auto e:chemcompletion::list())if(e.key=="tbu")original=e.enabled;
            auto disabled=chemcompletion::state().disabled;ListView_SetItemState(list,sampleRow,LVIS_FOCUSED,LVIS_FOCUSED);SendMessageW(list,WM_KEYDOWN,VK_SPACE,0);
            require((chemcompletion::state().disabled.count("tbu")!=0)==original,"filtered checkbox toggles matching abbreviation");require(chemcompletion::setEnabled("tbu",original),"restore checkbox state");require(chemcompletion::state().disabled==disabled,"other keys untouched");
            query(L"zzzzzzzzzzzzzzzz");require(settingsWindow.completionKeys.empty()&&settingsWindow.text(802).find(L"没有匹配")!=std::wstring::npos,"empty search explains no match");query(L"");
            std::ofstream(dir+"/fuzzy-ui-checks.json")<<"{\"passed\":true,\"so4_visible\":true,\"formula_no_checkbox\":true,\"filtered_checkbox_identity\":true,\"no_match_explanation\":true}";
        }
        for(int captureCategory:{0,1,5,6}){settingsWindow.set(968,captureCategory==5?L"SO4":L"");settingsWindow.fillCompletion();settingsWindow.select(captureCategory);UpdateWindow(settingsWindow.hwnd);// capture the page through the window itself, then encode with the
         // same PNG encoder lookup the canvas screenshots use.
            RECT box;GetWindowRect(settingsWindow.hwnd,&box);
            int w=std::max(1,int(box.right-box.left)),h=std::max(1,int(box.bottom-box.top));
            HDC screen=GetDC(nullptr);HDC mem=CreateCompatibleDC(screen);
            BITMAPINFO info={};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);info.bmiHeader.biWidth=w;
            info.bmiHeader.biHeight=-h;info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;
            info.bmiHeader.biCompression=BI_RGB;
            void* bits=nullptr;HBITMAP bitmap=CreateDIBSection(mem,&info,DIB_RGB_COLORS,&bits,nullptr,0);
            HGDIOBJ old=bitmap?SelectObject(mem,bitmap):nullptr;
            BOOL copied=PrintWindow(settingsWindow.hwnd,mem,2);
            if(!copied&&bits)memset(bits,0,size_t(w)*size_t(h)*4);
            if(old)SelectObject(mem,old);
            DeleteDC(mem);ReleaseDC(nullptr,screen);
            if(bitmap&&bits){
                Bitmap image(w,h,w*4,PixelFormat32bppARGB,(BYTE*)bits);
                UINT count=0,bytes=0;GetImageEncodersSize(&count,&bytes);
                std::vector<uint8_t> storage(bytes);auto codecs=(ImageCodecInfo*)storage.data();GetImageEncoders(count,bytes,codecs);
                for(UINT i=0;i<count;++i)if(wcscmp(codecs[i].MimeType,L"image/png")==0){image.Save(W(dir+(captureCategory==0?"/drawing-settings.png":captureCategory==1?"/ai-api-settings.png":captureCategory==5?"/completion-settings.png":"/custom-group-settings.png")).c_str(),&codecs[i].Clsid,0);break;}
            }
            if(bitmap)DeleteObject(bitmap);
            SetForegroundWindow(settingsWindow.hwnd);
        }
        std::ofstream result(dir+"/completion-page-check.json");
        result<<std::boolalpha<<"{\"page_visible\":"<<pageVisible<<",\"list_rows\":"<<rows<<",\"checkbox_switch\":"<<switched<<",\"master_switch_mirrors\":"<<mirrored<<"}";
        settingsWindow.set(968,L"");settingsWindow.fillCompletion();settingsWindow.select(0);
    }
    {// 页面与排版页：把当前纸张与张数设为新建文档默认值的复选框
        pagedefaults::pathOverride()=W(dir+"/interface.ini");pagedefaults::reload();
        pagedefaults::Values original=pagedefaults::load();
        struct Restore{pagedefaults::Values value;~Restore(){pagedefaults::save(value);pagedefaults::pathOverride().clear();pagedefaults::reload();}}restore{original};
        settingsWindow.populate();settingsWindow.select(2);
        auto checkbox=GetDlgItem(settingsWindow.hwnd,946);
        bool pageVisible=checkbox&&IsWindowVisible(checkbox)!=0;
        require(pageVisible,"page category shows the default-page checkbox");
        settingsWindow.select(0);require(!IsWindowVisible(checkbox),"other categories hide the default-page checkbox");settingsWindow.select(2);
        require(IsDlgButtonChecked(settingsWindow.hwnd,946)==(original.enabled?BST_CHECKED:BST_UNCHECKED),"checkbox mirrors the stored default");
        settingsWindow.set(942,L"210");settingsWindow.set(943,L"297");settingsWindow.set(944,L"30");settingsWindow.set(945,L"30");
        SendMessageW(settingsWindow.hwnd,WM_COMMAND,MAKEWPARAM(942,EN_CHANGE),(LPARAM)GetDlgItem(settingsWindow.hwnd,942));
        CheckDlgButton(settingsWindow.hwnd,946,BST_CHECKED);
        SendMessageW(settingsWindow.hwnd,WM_COMMAND,MAKEWPARAM(946,BN_CLICKED),(LPARAM)checkbox);
        bool dirty=settingsWindow.dirty[2];require(dirty,"page draft marked dirty");
        bool saved=settingsWindow.save();require(saved,"save page with the default flag");
        auto stored=pagedefaults::load();
        require(stored.enabled&&stored.across==30&&stored.down==30,"default flag and page counts persist");
        require(std::abs(stored.width-595.2756)<.01&&std::abs(stored.height-841.8898)<.01,"default paper size persists");
        Document fresh;auto page=studioio::Page::get(fresh);
        require(page.across==30&&page.down==30&&std::abs(page.width-stored.width)<.01&&std::abs(page.x+page.width*.5)<.01,"new documents start from the default page");
        require(studioio::Page::get(s.doc).across==30,"the current document receives the saved page");
        {Document explicitPage;studioio::Page own;own.width=400;own.height=650;own.across=2;own.down=3;own.store(explicitPage);
         auto kept=studioio::Page::get(explicitPage);require(kept.across==2&&kept.down==3&&std::abs(kept.width-400)<.01,"documents with their own page keep it");}
        {std::string xml; require(studioio::exportXml(s.doc,&xml).ok(),"export 30 by 30 sheets");
         Document loaded;studioio::readPage(xml,loaded);const auto grid=studioio::Page::get(loaded);
         require(loaded.documentExtensions().findValue("studio.page")&&grid.across==30&&grid.down==30,"CDXML preserves the full grid");
         auto invalid=grid;invalid.across=31;require(!invalid.valid(),"reject more than 30 columns");
         invalid=grid;invalid.down=31;require(!invalid.valid(),"reject more than 30 rows");}
        // The capture below is produced by an external screen grab; keep the
        // window on the page tab so the screenshot shows the new checkbox.
        if(GetEnvironmentVariableW(L"MOLECULE_STUDIO_PAGE_DEFAULT_KEEP_OPEN",nullptr,0)>0){settingsWindow.select(2);ShowWindow(settingsWindow.hwnd,SW_SHOWNORMAL);SetForegroundWindow(settingsWindow.hwnd);return;}
        CheckDlgButton(settingsWindow.hwnd,946,BST_UNCHECKED);
        SendMessageW(settingsWindow.hwnd,WM_COMMAND,MAKEWPARAM(946,BN_CLICKED),(LPARAM)checkbox);
        require(settingsWindow.save(),"save page without the default flag");
        require(!pagedefaults::load().enabled,"unchecking clears the stored default");
        Document blank;auto a4=studioio::Page::get(blank);
        require(a4.across==1&&a4.down==1&&std::abs(a4.width-595.2756)<.01,"new documents return to A4");
        std::ofstream(dir+"/page-defaults-check.json")<<std::boolalpha<<"{\"checkbox_visible\":"<<pageVisible<<",\"category_scoped\":true,\"persisted\":"<<stored.enabled<<",\"new_document_page\":"<<(page.across==30)<<",\"uncheck_restores_a4\":true}";
    }
    if(GetEnvironmentVariableW(L"MOLECULE_STUDIO_PAGE_DEFAULT_CHECK_ONLY",nullptr,0)>0){ShowWindow(settingsWindow.hwnd,SW_HIDE);s.dirty=false;PostMessageW(h,WM_CLOSE,0,0);return;}
    if(GetEnvironmentVariableW(L"MOLECULE_STUDIO_COMPLETION_CHECK_ONLY",nullptr,0)>0){ShowWindow(settingsWindow.hwnd,SW_HIDE);s.dirty=false;PostMessageW(h,WM_CLOSE,0,0);return;}
    settingsWindow.select(1);require(IsWindowVisible(GetDlgItem(settingsWindow.hwnd,920))&&!IsWindowVisible(GetDlgItem(settingsWindow.hwnd,910)),"API category controls");
    SendMessageW(settingsWindow.hwnd,WM_COMMAND,MAKEWPARAM(settingsWindow.kPresetButton,BN_CLICKED),(LPARAM)GetDlgItem(settingsWindow.hwnd,settingsWindow.kPresetButton));require(settingsWindow.category==4&&IsWindowVisible(GetDlgItem(settingsWindow.hwnd,950)),"preset navigation button opens editor");settingsWindow.set(950,L"测试预设：用简洁中文回复，优先排成三列。");SendMessageW(settingsWindow.hwnd,WM_COMMAND,MAKEWPARAM(950,EN_CHANGE),(LPARAM)GetDlgItem(settingsWindow.hwnd,950));require(settingsWindow.dirty[4],"prompt edit marks draft");require(settingsWindow.save(),"save custom prompt");
    ai.preset.clear();ai.load();require(ai.preset==U(settingsWindow.text(950)),"custom prompt persists");
    SendMessageW(settingsWindow.hwnd,WM_COMMAND,951,0);require(settingsWindow.text(950)==W(AiWindow::defaultPreset()),"reset preset button");require(settingsWindow.save(),"save reset preset");
    ai.preset="other";ai.load();require(ai.preset==AiWindow::defaultPreset(),"default preset reloads");
    ShowWindow(settingsWindow.hwnd,SW_HIDE);showAI();require(GetParent(ai.hwnd)==nullptr,"AI is independent top-level window");require((GetWindowLongPtrW(ai.hwnd,GWL_STYLE)&WS_MINIMIZEBOX)!=0,"AI has minimize control");require((GetWindowLongPtrW(ai.hwnd,GWL_EXSTYLE)&WS_EX_APPWINDOW)!=0,"AI appears in taskbar");
    require(!IsWindowVisible(GetDlgItem(ai.hwnd,702))&&!IsWindowVisible(GetDlgItem(ai.hwnd,706)),"API configuration is not in chat");
    ai.history.push_back({"user","conversation fixture"});ai.set(711,"draft remains through docking");ai.log("你：请画一个苯环。");ai.log("AI：conversation remains through docking");require(ai.chat.messages.size()>=3&&ai.chat.messages[ai.chat.messages.size()-2].role==L"你"&&ai.chat.messages.back().role==L"AI 助手","chat bubbles have explicit speakers");auto transcript=ai.get(710);auto digest=s.doc.digest();
    ribbonCompact=false;ribbonPinned=true;ribbonVisible=true;layout();int expandedTop=top;ribbonCompact=true;layout();require(top<expandedTop,"compact toolbar saves vertical canvas space");require(!compactMenus.empty(),"compact toolbar retains overflow tool menus");ribbonPinned=false;ribbonVisible=false;layout();require(top==int(kGroupsTop*scale),"unlocked toolbar collapses to tabs plus canvas spacing");for(const auto& q:chemistryQuick)require(q.r.X<-1000,"collapsed quick actions are hidden");switchTab(ribbonTab);require(ribbonVisible,"clicking active tab opens unlocked toolbar");execute(visibleGroups().front().items.front());require(!ribbonVisible,"choosing a tool auto-collapses unlocked toolbar");ribbonPinned=true;ribbonVisible=true;layout();
    RECT full;GetWindowRect(canvas,&full);ai.toggleDock();require(ai.docked&&GetParent(ai.hwnd)==h,"AI docks into main window");RECT canvasBox,aiBox;GetWindowRect(canvas,&canvasBox);GetWindowRect(ai.hwnd,&aiBox);require(canvasBox.right<=aiBox.left,"docked AI never covers canvas");require(canvasBox.right-canvasBox.left<full.right-full.left,"canvas makes room for sidebar");
    SendMessageW(ai.hwnd,WM_COMMAND,726,0);require(ai.paneLocked,"AI pane locks");ai.toggleDock();require(ai.docked,"locked AI pane cannot undock");SendMessageW(ai.hwnd,WM_COMMAND,726,0);require(!ai.paneLocked,"AI pane unlocks");require(ai.get(711)=="draft remains through docking"&&ai.get(710)==transcript&&ai.history.size()==1,"docking retains draft and conversation");
    RECT parent;GetWindowRect(h,&parent);SetWindowPos(h,nullptr,0,0,800,500,SWP_NOMOVE|SWP_NOZORDER);layout();RECT client;GetClientRect(ai.hwnd,&client);
    for(int id:{710,711,712,714,719,724}){RECT r;GetWindowRect(GetDlgItem(ai.hwnd,id),&r);MapWindowPoints(nullptr,ai.hwnd,(POINT*)&r,2);if(!(r.left>=0&&r.top>=0&&r.right<=client.right+1&&r.bottom<=client.bottom+1))throw std::runtime_error("sidebar control "+std::to_string(id)+" ["+std::to_string(r.left)+","+std::to_string(r.top)+","+std::to_string(r.right)+","+std::to_string(r.bottom)+"] client ["+std::to_string(client.right)+","+std::to_string(client.bottom)+"]");}
    ai.toggleDock();require(!ai.docked&&GetParent(ai.hwnd)==nullptr,"AI undocks");ShowWindow(ai.hwnd,SW_MINIMIZE);require(IsIconic(ai.hwnd),"independent AI minimizes");ShowWindow(ai.hwnd,SW_RESTORE);require(ai.get(711)=="draft remains through docking","minimize retains draft");require(s.doc.digest()==digest,"window changes do not modify document");
    SetWindowPos(h,nullptr,0,0,parent.right-parent.left,parent.bottom-parent.top,SWP_NOMOVE|SWP_NOZORDER);layout();
    bool clipboardTest=false;
    {ClipboardFixture clipboard(ai.hwnd);if(clipboard.available){require(clipboard.install(ai.hwnd),"install temporary clipboard image");require(AiWindow::clipboardImageAvailable(),"clipboard image detected");SendDlgItemMessageW(ai.hwnd,711,WM_PASTE,0,0);if(!ai.imageTemporary||ai.imagePath.empty()){
            auto diagnostic=ai.chat.messages.empty()?std::string():U(ai.chat.messages.back().text);
            throw std::runtime_error("Ctrl+V path creates image attachment: "+diagnostic);
        }require(ai.get(711)=="draft remains through docking","image paste leaves text intact");Bitmap pasted(ai.imagePath.c_str());require(pasted.GetLastStatus()==Ok&&pasted.GetWidth()==28&&pasted.GetHeight()==20,"clipboard image decodes correctly");clipboardTest=true;}}
    auto temporary=ai.imagePath;ai.clearImage();if(!temporary.empty())require(GetFileAttributesW(temporary.c_str())==INVALID_FILE_ATTRIBUTES,"clearing attachment removes temporary image");
    ai.hide();settingsWindow.select(4);ShowWindow(settingsWindow.hwnd,SW_HIDE);
    std::ofstream(dir+"/checks.json")<<"{\"category_window\":true,\"preset_button_click\":true,\"speaker_bubbles\":true,\"compact_toolbar\":true,\"toolbar_autohide\":true,\"pane_lock\":true,\"api_category\":true,\"prompt_save_reload\":true,\"prompt_reset\":true,\"independent_ai\":true,\"minimize\":true,\"dock_undock\":true,\"conversation_retained\":true,\"canvas_nonoverlap\":true,\"compact_sidebar\":true,\"clipboard_preserved\":true,\"clipboard_image_paste\":"<<(clipboardTest?"true":"false")<<",\"temporary_image_cleanup\":true}";
    if(GetFileAttributesW(W(dir+"/keep-open").c_str())!=INVALID_FILE_ATTRIBUTES){scale=GetDpiForWindow(h)/96.f;ShowWindow(h,SW_MAXIMIZE);layout();ai.set(710,"");ai.log("你：请画一个苯环，在下方标上中文名称。");ai.log("AI：我会按你的要求绘制苯环，并将名称放在结构下方。\n\n这是消息气泡的界面测试示例。");ai.set(711,"");showAI();ai.toggleDock();s.dirty=false;return;}
    s.dirty=false;PostMessageW(h,WM_CLOSE,0,0);
}
