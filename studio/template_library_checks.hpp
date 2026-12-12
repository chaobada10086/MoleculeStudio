#pragma once
#include "settings_button_audit.hpp"
static bool bioScrollVerified=false;
static int bioCheckDialogMode=0;static bool bioCheckDialogSeen=false;
static std::string libraryCaptureDir,libraryCaptureError;
static void CALLBACK exerciseBioDialog(HWND owner,UINT,UINT_PTR timer,DWORD){
    auto dialog=FindWindowW(L"MoleculeStudioBioLibrary",nullptr);DWORD pid=0;if(dialog)GetWindowThreadProcessId(dialog,&pid);if(pid!=GetCurrentProcessId())return;
    KillTimer(owner,timer);bioCheckDialogSeen=true;
    if(bioCheckDialogMode==2){
        try{
            auto picker=reinterpret_cast<RingLibraryPicker*>(GetWindowLongPtrW(dialog,GWLP_USERDATA));
            if(!picker||picker->tabs.size()!=5||picker->activeTab!=1)throw std::runtime_error("shared library tabs");
            if(picker->variant!=nullptr)throw std::runtime_error("variant dropdown should be replaced by segmented control");
            const int favRow=picker->findCategoryRow(RingLibraryPicker::CategoryRow::Favorites);
            const int allRow=picker->findCategoryRow(RingLibraryPicker::CategoryRow::All);
            if(favRow<0||allRow<0||favRow>=allRow)throw std::runtime_error("favorites row above categories");
            RECT favoriteBounds={},railBounds={};
            if(SendMessageW(picker->category,LB_GETITEMRECT,WPARAM(favRow),LPARAM(&favoriteBounds))==LB_ERR||
               !GetClientRect(picker->category,&railBounds)||favoriteBounds.top<0||favoriteBounds.bottom>railBounds.bottom)
                throw std::runtime_error("favorites visible when structure library opens");
            SetWindowTextW(picker->search,L"葡萄糖");
            UpdateWindow(dialog);
            if(picker->filtered.size()<2||picker->variantSegmentRects.size()<3)
                throw std::runtime_error("glucose results and segmented projection selector");
            SettingsButtonAudit::capture(dialog,W(libraryCaptureDir+"/structure-library.png"));
            const auto clickLogical=[&](const RectF& r){
                LPARAM lp=MAKELPARAM(int((r.X+r.Width*0.5f)*picker->dpi),int((r.Y+r.Height*0.5f)*picker->dpi));
                SendMessageW(dialog,WM_LBUTTONUP,0,lp);
            };
            const int firstVar=picker->tabAt(1).model().parents.at(size_t(picker->selectedParent())).firstVariant;
            clickLogical(picker->variantSegmentRects[2]);
            if(picker->selected!=firstVar+2)throw std::runtime_error("glucose segmented projection click");
            if(picker->variantSegmentRects.size()>=4){
                clickLogical(picker->variantSegmentRects[3]);
                if(picker->selected!=firstVar+3)throw std::runtime_error("glucose Fischer segmented projection click");
            }
            UpdateWindow(dialog);
            if(picker->cards.empty()||picker->cards[0].stableKey.empty())throw std::runtime_error("structure card star key");
            const std::string favKey=picker->cards[0].stableKey;
            const bool wasFav=structure_store::isFavorite(favKey);
            clickLogical(picker->cards[0].starRect);
            if(structure_store::isFavorite(favKey)==wasFav)throw std::runtime_error("card star toggles favorite");
            structure_store::reload();
            if(structure_store::isFavorite(favKey)==wasFav)throw std::runtime_error("favorite state persists across reload");
            if(!structure_store::isFavorite(favKey))structure_store::setFavorite(favKey,true);
            if(picker->favoritesTabRect.Width<=0.f||picker->tabRects.size()!=5||
               picker->favoritesTabRect.X<picker->tabRects.back().GetRight()||
               picker->favoritesTabRect.GetRight()>=picker->searchBoxRect.X)
                throw std::runtime_error("top favorites button layout");
            clickLogical(picker->favoritesTabRect);
            if(!picker->isFavoritesSelected()||SendMessageW(picker->category,LB_GETCURSEL,0,0)!=favRow)
                throw std::runtime_error("top favorites button enters favorites");
            bool foundInFavs=false;
            for(const auto& item:picker->filtered){
                if(picker->tabAt(item.tabIndex).model().parents.at(size_t(item.parentIndex)).stableKey==favKey){
                    foundInFavs=true;break;
                }
            }
            if(!foundInFavs)throw std::runtime_error("favorites view lists favorited structure");
            // Clicking the original top category tab exits favorites and restores its normal list.
            clickLogical(picker->tabRects[1]);
            if(picker->isFavoritesSelected()||picker->activeTab!=1||picker->filtered.size()<=1)
                throw std::runtime_error("clicking original top tab exits favorites");
            // Re-enter favorites via top button, then switch to a different top category tab.
            clickLogical(picker->favoritesTabRect);
            if(!picker->isFavoritesSelected())throw std::runtime_error("re-enter favorites via top button");
            clickLogical(picker->tabRects[0]);
            if(picker->isFavoritesSelected()||picker->activeTab!=0||picker->filtered.empty())
                throw std::runtime_error("clicking other top tab exits favorites");
            clickLogical(picker->tabRects[1]);
            SetWindowTextW(picker->search,L"ATP");
            if(picker->filtered.empty()||!picker->variantSegmentRects.empty())
                throw std::runtime_error("single-variant omits segmented control");
        }catch(const std::exception& error){libraryCaptureError=error.what();}
        PostMessageW(dialog,WM_COMMAND,IDCANCEL,0);
        return;
    }
    if(bioCheckDialogMode==5||bioCheckDialogMode==6){
        try{
            auto picker=reinterpret_cast<RingLibraryPicker*>(GetWindowLongPtrW(dialog,GWLP_USERDATA));
            if(!picker||picker->tabs.size()!=5||picker->tabRects.size()!=5)throw std::runtime_error("favorites entry shared tabs");
            const int favRow=picker->findCategoryRow(RingLibraryPicker::CategoryRow::Favorites);
            if(favRow<0||!picker->isFavoritesSelected()||SendMessageW(picker->category,LB_GETCURSEL,0,0)!=favRow)
                throw std::runtime_error("ribbon favorites entry selects favorites");
            if(picker->favoritesTabRect.Width<=0.f||
               picker->favoritesTabRect.X<picker->tabRects.back().GetRight()||
               picker->favoritesTabRect.GetRight()>=picker->searchBoxRect.X)
                throw std::runtime_error("top favorites button non-overlap");
            picker->computeMetrics(664.f,480.f);
            if(picker->favoritesTabRect.Width<=0.f||
               picker->favoritesTabRect.X<picker->tabRects.back().GetRight()||
               picker->favoritesTabRect.GetRight()>=picker->searchBoxRect.X)
                throw std::runtime_error("top favorites button min-width non-overlap");
            picker->layout();
            if(bioCheckDialogMode==5){
                if(!picker->filtered.empty())throw std::runtime_error("empty favorites state on ribbon open");
                const auto clickLogical=[&](const RectF& r){
                    LPARAM lp=MAKELPARAM(int((r.X+r.Width*0.5f)*picker->dpi),int((r.Y+r.Height*0.5f)*picker->dpi));
                    SendMessageW(dialog,WM_LBUTTONUP,0,lp);
                };
                clickLogical(picker->tabRects[1]);
                if(picker->isFavoritesSelected()||picker->filtered.empty())
                    throw std::runtime_error("leave empty favorites via original top tab");
                clickLogical(picker->favoritesTabRect);
                if(!picker->isFavoritesSelected()||!picker->filtered.empty())
                    throw std::runtime_error("re-enter empty favorites via top button");
            }else{
                if(picker->filtered.empty())throw std::runtime_error("populated favorites state on ribbon open");
            }
        }catch(const std::exception& error){libraryCaptureError=error.what();}
        PostMessageW(dialog,WM_COMMAND,IDCANCEL,0);
        return;
    }
    if(bioCheckDialogMode==3||bioCheckDialogMode==4){
        try{
            auto picker=reinterpret_cast<RingLibraryPicker*>(GetWindowLongPtrW(dialog,GWLP_USERDATA));
            if(!picker)throw std::runtime_error("missing picker");
            SetWindowTextW(picker->search,L"葡萄糖");
            UpdateWindow(dialog);
            const size_t targetSeg=(bioCheckDialogMode==3)?2u:3u;
            if(picker->variantSegmentRects.size()<=targetSeg)throw std::runtime_error("missing glucose target segment");
            const auto& r=picker->variantSegmentRects[targetSeg];
            LPARAM lp=MAKELPARAM(int((r.X+r.Width*0.5f)*picker->dpi),int((r.Y+r.Height*0.5f)*picker->dpi));
            SendMessageW(dialog,WM_LBUTTONUP,0,lp);
            PostMessageW(dialog,WM_COMMAND,IDOK,0);
            return;
        }catch(const std::exception& error){libraryCaptureError=error.what();}
        PostMessageW(dialog,WM_COMMAND,IDCANCEL,0);
        return;
    }
    if(bioCheckDialogMode==0){
        auto picker=reinterpret_cast<RingLibraryPicker*>(GetWindowLongPtrW(dialog,GWLP_USERDATA));
        for(int tick=0;tick<12;++tick)SendMessageW(dialog,WM_MOUSEWHEEL,MAKEWPARAM(0,SHORT(-30)),0);
        UpdateWindow(dialog);bool forward=picker->page==3&&picker->frameBitmap;
        auto frame=picker->frameBitmap;
        SendMessageW(dialog,WM_MOUSEWHEEL,MAKEWPARAM(0,SHORT(WHEEL_DELTA*5)),0);UpdateWindow(dialog);
        auto dc=GetDC(dialog);POINT childPoint={1,1};MapWindowPoints(picker->category,dialog,&childPoint,1);
        bool childProtected=!PtVisible(dc,childPoint.x,childPoint.y);ReleaseDC(dialog,dc);
        bioScrollVerified=forward&&picker->page==0&&frame==picker->frameBitmap&&childProtected;
    }
    if(bioCheckDialogMode==1){SetWindowTextW(GetDlgItem(dialog,101),L"ATP");PostMessageW(dialog,WM_COMMAND,IDOK,0);}else PostMessageW(dialog,WM_COMMAND,IDCANCEL,0);
}
void App::templateLibraryCheck(const std::string& dir){
    auto require=[](bool ok,const std::string& message){if(!ok)throw std::runtime_error(message);};
    const std::wstring storeIni=W(dir+"/structure-ui-store.ini");
    DeleteFileW(storeIni.c_str());
    structure_store::PathGuard storeGuard(storeIni);

    {
        auto tplGroups=makeTemplateTools();
        bool hasFavButton=false;
        if(!tplGroups.empty()){
            for(const auto& item:tplGroups[0].items)
                if(item.id=="templates.favorites"&&item.cmd=="@favoriteTemplates"&&item.icon=="star"){hasFavButton=true;break;}
        }
        require(hasFavButton,"templates builtins group includes favorites button");
    }

    libraryCaptureDir=dir;libraryCaptureError.clear();bioCheckDialogMode=5;bioCheckDialogSeen=false;
    SetTimer(h,8,50,exerciseBioDialog);execute(Button("templates.favorites","收藏夹","star","@favoriteTemplates"));KillTimer(h,8);
    require(bioCheckDialogSeen&&libraryCaptureError.empty(),libraryCaptureError.empty()?"missing ribbon empty favorites window":libraryCaptureError);

    libraryCaptureDir=dir;libraryCaptureError.clear();bioCheckDialogMode=2;bioCheckDialogSeen=false;
    SetTimer(h,8,50,exerciseBioDialog);bioMenu();KillTimer(h,8);
    require(bioCheckDialogSeen&&libraryCaptureError.empty(),libraryCaptureError.empty()?"missing structure library window":libraryCaptureError);

    libraryCaptureError.clear();bioCheckDialogMode=6;bioCheckDialogSeen=false;
    SetTimer(h,8,50,exerciseBioDialog);execute(Button("templates.favorites","收藏夹","star","@favoriteTemplates"));KillTimer(h,8);
    require(bioCheckDialogSeen&&libraryCaptureError.empty(),libraryCaptureError.empty()?"missing ribbon populated favorites window":libraryCaptureError);

    // Verify switching segmented variants inserts the actual chosen variant (Haworth and Fischer).
    {
        auto before=s.doc.digest();
        libraryCaptureError.clear();bioCheckDialogMode=3;bioCheckDialogSeen=false;
        SetTimer(h,8,50,exerciseBioDialog);bioMenu();KillTimer(h,8);
        require(bioCheckDialogSeen&&libraryCaptureError.empty()&&bioPlacing&&!customPlacement,
                libraryCaptureError.empty()?"Haworth variant placement armed":libraryCaptureError);
        require(bioComponents().at(size_t(bioIndex)).file.find("-haworth.cdxml")!=std::string::npos,
                "switched Haworth variant armed for placement");
        placeBioComponent(s.view().center);
        require(s.doc.stats().aliveAtoms==readBioTemplate(size_t(bioIndex))->doc.stats().aliveAtoms&&
                s.undo().ok()&&s.doc.digest()==before,"switched Haworth variant placement and undo");

        libraryCaptureError.clear();bioCheckDialogMode=4;bioCheckDialogSeen=false;
        SetTimer(h,8,50,exerciseBioDialog);bioMenu();KillTimer(h,8);
        require(bioCheckDialogSeen&&libraryCaptureError.empty()&&bioPlacing&&customPlacement&&
                customPlacementName.find("费歇尔投影")!=std::string::npos,
                libraryCaptureError.empty()?"Fischer variant placement armed":libraryCaptureError);
        placeBioComponent(s.view().center);
        require(s.doc.stats().aliveAtoms>0&&s.undo().ok()&&s.doc.digest()==before,
                "switched Fischer variant placement and undo");
    }

    // Verify titlebar search: Ctrl+K empty history, segmented variants, shared favorites, history persistence, clear, command execution.
    {
        s.selected.clear();layout();syncWorkspaceSearch(true);
        require(workspaceEdit&&IsWindowVisible(workspaceEdit),"titlebar search input visible");
        require(shortcut('K',kModControl,false,false),"Ctrl+K focuses titlebar search when selection empty");
        require((GetActiveWindow()!=h||GetFocus()==workspaceEdit)&&workspaceHistoryMode&&workspacePanel&&IsWindowVisible(workspacePanel),
                "Ctrl+K opens empty history overlay immediately");

        SetWindowTextW(workspaceEdit,L"葡萄糖");
        updateWorkspaceResults(true);
        require(!workspaceHistoryMode&&workspaceResults.size()>=6&&workspaceFilterPills.size()>=2,
                "titlebar glucose search shows grouped results and category filters");
        require(workspaceVariantRects.size()>=3,"titlebar structure preview shows segmented variants");
        UpdateWindow(workspacePanel);
        SettingsButtonAudit::capture(workspacePanel,W(dir+"/workspace-search.png"));

        const int beforeSeg=workspacePreviewVariantSel;
        require(cycleWorkspaceTabKey(false)&&workspacePreviewVariantSel!=beforeSeg,"Tab switches variant in titlebar search");

        const std::string wsKey=workspaceResults[0].stableKey;
        require(!wsKey.empty(),"titlebar bio result has stable favorite key");
        const bool favBefore=structure_store::isFavorite(wsKey);
        toggleWorkspaceFavorite();
        require(structure_store::isFavorite(wsKey)!=favBefore,"titlebar preview toggles shared favorite");
        structure_store::reload();
        require(structure_store::isFavorite(wsKey)!=favBefore,"titlebar favorite persists across reload");

        // Switch to Haworth variant (index 2) and activate -> inserts Haworth and saves executed query to history.
        selectWorkspaceVariant(2);
        activateWorkspaceResult();
        require(bioPlacing&&!customPlacement&&bioComponents().at(size_t(bioIndex)).file.find("-haworth.cdxml")!=std::string::npos,
                "titlebar search inserts switched Haworth variant");
        cancelBioPlacement();

        // History persistence, dedupe, trimming, recent-first, and bounding.
        structure_store::reload();
        require(!structure_store::searchHistory().empty()&&structure_store::searchHistory().front()==L"葡萄糖",
                "executed search query persisted to history");
        require(!structure_store::recordSearchQuery(L"   "),"blank query ignored");
        for(int k=0;k<20;++k)structure_store::recordSearchQuery(L"query"+std::to_wstring(k));
        structure_store::recordSearchQuery(L"  葡萄糖  ");
        structure_store::reload();
        require(structure_store::searchHistory().size()==structure_store::kMaxSearchHistory&&
                structure_store::searchHistory().front()==L"葡萄糖",
                "history trimmed, deduplicated, recent-first, bounded, and persisted");

        // Clearing search returns to history view, and activating a history row re-searches.
        clearWorkspaceSearch();
        require(workspaceHistoryMode&&IsWindowVisible(workspacePanel)&&!workspaceResults.empty()&&
                workspaceResults.front().kind==WorkspaceResult::History&&workspaceResults.front().title==L"葡萄糖",
                "clearing titlebar search returns to history view");
        activateWorkspaceResult();
        require(!workspaceHistoryMode&&!workspaceResults.empty()&&AiWindow::controlText(workspaceEdit)==L"葡萄糖",
                "selecting history term re-runs search");

        // Exact groups take precedence over chemistry guesses and fuzzy drug matches.
        for(const wchar_t* query:{L"Ns",L"NS"}){
            auto hits=searchWorkspace(query);
            require(hits.size()>=2&&hits[0].kind==WorkspaceResult::Resolved&&hits[1].kind==WorkspaceResult::Resolved&&
                    hits[0].source&&hits[1].source&&hits[0].command!=hits[1].command,
                    "both exact Ns variants precede heuristic results");
        }

        // Mouse click/double-click, inert group headings, scrolling, keyboard, and active canvas style sync.
        {
            auto clickList=[&](int x,int y){
                LPARAM lp=MAKELPARAM(x,y);
                SendMessageW(workspaceList,WM_LBUTTONDOWN,MK_LBUTTON,lp);
                SendMessageW(workspaceList,WM_LBUTTONUP,0,lp);
            };
            auto dblClickList=[&](int x,int y){
                LPARAM lp=MAKELPARAM(x,y);
                SendMessageW(workspaceList,WM_LBUTTONDBLCLK,MK_LBUTTON,lp);
                SendMessageW(workspaceList,WM_LBUTTONUP,0,lp);
            };
            SetWindowTextW(workspaceEdit,L"ns");
            updateWorkspaceResults(true);
            UpdateWindow(workspacePanel);
            require(workspaceTwoColumn&&workspaceResults.size()>=4&&
                    workspaceResults[0].kind==WorkspaceResult::Resolved&&!workspaceResults[0].groupHeader.empty()&&
                    workspaceResults[1].kind==WorkspaceResult::Resolved&&workspaceResults[1].groupHeader.empty(),
                    "ns search exposes Ns with group header and Ns(CAS) second row");
            const auto ns0Digest=workspaceResults[0].source->doc.digest();
            const auto ns1Digest=workspaceResults[1].source->doc.digest();
            const auto ns0Stats=workspaceResults[0].source->doc.stats();
            const auto ns1Stats=workspaceResults[1].source->doc.stats();
            require(ns0Stats.aliveAtoms!=ns1Stats.aliveAtoms,"Ns and Ns(CAS) have distinct chemistry");

            RECT rc0={},rc1={};
            require(SendMessageW(workspaceList,LB_GETITEMRECT,0,LPARAM(&rc0))!=LB_ERR&&
                    SendMessageW(workspaceList,LB_GETITEMRECT,1,LPARAM(&rc1))!=LB_ERR,"ns row rects available");
            // Single click on second variant Ns(CAS) selects & updates preview without inserting.
            clickList((rc1.left+rc1.right)/2,(rc1.top+rc1.bottom)/2);
            require(SendMessageW(workspaceList,LB_GETCURSEL,0,0)==1&&
                    workspacePreviewAtoms==ns1Stats.aliveAtoms&&workspacePreviewBonds==ns1Stats.aliveBonds&&
                    workspaceThumbnail&&IsWindowVisible(workspacePanel)&&!bioPlacing&&!ringPlacing,
                    "single click on Ns(CAS) selects row and updates right preview without placing");
            UpdateWindow(workspacePanel);
            SettingsButtonAudit::capture(workspacePanel,W(dir+"/workspace-ns-second.png"));

            // Group heading band of row 0 is completely inert for hover, click, and double-click.
            const int hdrX=(rc0.left+rc0.right)/2;
            const int hdrY=rc0.top+std::max(2,int(std::lround(6.f*scale)));
            SendMessageW(workspaceList,WM_MOUSEMOVE,0,MAKELPARAM(hdrX,hdrY));
            require(workspaceHoverIndex==-1,"hovering group heading does not highlight row");
            clickList(hdrX,hdrY);
            require(SendMessageW(workspaceList,LB_GETCURSEL,0,0)==1&&workspacePreviewAtoms==ns1Stats.aliveAtoms&&
                    IsWindowVisible(workspacePanel)&&!bioPlacing,"single click on group heading is inert");
            dblClickList(hdrX,hdrY);
            require(SendMessageW(workspaceList,LB_GETCURSEL,0,0)==1&&workspacePreviewAtoms==ns1Stats.aliveAtoms&&
                    IsWindowVisible(workspacePanel)&&!bioPlacing,"double click on group heading is inert");

            // Clicking a drug row selects & previews it; its group heading is inert.
            int drugRow=-1;
            for(size_t i=0;i<workspaceResults.size();++i)
                if(workspaceResults[i].kind==WorkspaceResult::Drug&&!workspaceResults[i].groupHeader.empty()){drugRow=int(i);break;}
            require(drugRow>=2,"ns search includes drug section with group header");
            RECT rcDrug={};
            require(SendMessageW(workspaceList,LB_GETITEMRECT,WPARAM(drugRow),LPARAM(&rcDrug))!=LB_ERR,"drug row rect available");
            clickList((rcDrug.left+rcDrug.right)/2,rcDrug.top+std::max(2,int(std::lround(6.f*scale))));
            require(SendMessageW(workspaceList,LB_GETCURSEL,0,0)==1,"clicking drug group heading does not change selection");
            clickList((rcDrug.left+rcDrug.right)/2,rcDrug.bottom-std::max(4,int(std::lround(10.f*scale))));
            auto drugSrc=drug_library::loadSession(size_t(workspaceResults[size_t(drugRow)].index));
            require(SendMessageW(workspaceList,LB_GETCURSEL,0,0)==drugRow&&
                    workspacePreviewAtoms==drugSrc->doc.stats().aliveAtoms&&workspaceThumbnail&&!bioPlacing,
                    "single click on drug row selects and previews drug without placing");

            // Keyboard navigation continues cleanly from mouse-selected row.
            SendMessageW(workspaceEdit,WM_KEYDOWN,VK_UP,0);
            require(SendMessageW(workspaceList,LB_GETCURSEL,0,0)==drugRow-1,"Up arrow moves from mouse-selected row");
            SendMessageW(workspaceEdit,WM_KEYDOWN,VK_DOWN,0);
            require(SendMessageW(workspaceList,LB_GETCURSEL,0,0)==drugRow&&workspacePreviewAtoms==drugSrc->doc.stats().aliveAtoms,
                    "Down arrow returns to drug row and preview");

            // Scrolled list click hits the actual scrolled item.
            if(workspaceResults.size()>=6){
                SendMessageW(workspaceList,LB_SETTOPINDEX,2,0);
                RECT rcScrolled={};
                if(SendMessageW(workspaceList,LB_GETITEMRECT,WPARAM(drugRow+1),LPARAM(&rcScrolled))!=LB_ERR){
                    clickList((rcScrolled.left+rcScrolled.right)/2,rcScrolled.bottom-std::max(4,int(std::lround(10.f*scale))));
                    require(SendMessageW(workspaceList,LB_GETCURSEL,0,0)==drugRow+1&&!bioPlacing,
                            "clicking a scrolled result row selects exact scrolled item");
                }
                SendMessageW(workspaceList,LB_SETTOPINDEX,0,0);
            }

            // Originals were never mutated by list mini-thumbs or right-hand preview.
            require(workspaceResults[0].source->doc.digest()==ns0Digest&&
                    workspaceResults[1].source->doc.digest()==ns1Digest,
                    "workspace search previews never mutate original group sessions");

            // Double-click on Ns(CAS) inserts (arms placement) per existing convention.
            require(SendMessageW(workspaceList,LB_GETITEMRECT,1,LPARAM(&rc1))!=LB_ERR,"ns1 rect for double click");
            dblClickList((rc1.left+rc1.right)/2,(rc1.top+rc1.bottom)/2);
            require(bioPlacing&&customPlacement&&bioSource&&bioSource->doc.stats().aliveAtoms==ns1Stats.aliveAtoms,
                    "double click on Ns(CAS) arms placement for Ns(CAS)");
            cancelBioPlacement();

            // Right-hand preview inherits active canvas drawing preset and rendering style across sources.
            const Document savedDoc=s.doc;
            const double savedGWidth=s.graphicsWidth;
            const uint32_t savedGColor=s.graphicsColor;
            DrawingSettings customPreset=drawingSettings;
            customPreset.bondLength=22.0;customPreset.lineWidth=1.25;customPreset.boldWidth=3.2;
            customPreset.hashSpacing=3.5;customPreset.bondSpacing=24.0;customPreset.marginWidth=2.1;
            customPreset.fontName=L"Times New Roman";customPreset.fontSize=12.0;
            customPreset.captionFontName=L"Times New Roman";customPreset.captionFontSize=12.0;
            customPreset.apply(s.doc);
            s.graphicsColor=0x1D4ED8FFu;
            s.refresh();

            auto medianBondLen=[&](const Document& doc){
                std::vector<double> blens;
                for(const auto& b:doc.bonds().records())if(b.isAlive()){
                    auto a=doc.atoms().alive(b.beginAtom),z=doc.atoms().alive(b.endAtom);
                    if(a&&z)blens.push_back(length(z->position-a->position));
                }
                if(blens.empty())return 0.0;
                std::sort(blens.begin(),blens.end());
                return blens[blens.size()/2];
            };
            auto verifyPreviewStyle=[&](const std::string& label,double expectedMedian){
                require(workspaceThumbnail&&workspaceThumbnail->source,"preview thumbnail created for "+label);
                const auto& pd=workspaceThumbnail->source->doc;
                require(std::abs(pd.defaultBondLength()-22.0)<1e-6,"preview inherits canvas bond length: "+label);
                require(std::abs(pd.defaultLineWidth()-1.25)<1e-6,"preview inherits canvas line width: "+label);
                auto lf=pd.documentExtensions().findValue("studio.style.LabelFontName");
                require(lf&&*lf=="Times New Roman","preview inherits canvas label font: "+label);
                require(std::abs(integration::molecular::setting(pd,"LabelSize",0)-12.0)<1e-6,"preview inherits canvas label size: "+label);
                require(std::abs(integration::molecular::setting(pd,"BoldWidth",0)-3.2)<1e-6,"preview inherits canvas bold width: "+label);
                require(std::abs(integration::molecular::setting(pd,"BondSpacing",0)-24.0)<1e-6,"preview inherits canvas bond spacing: "+label);
                require(std::abs(integration::molecular::setting(pd,"HashSpacing",0)-3.5)<1e-6,"preview inherits canvas hash spacing: "+label);
                require(std::abs(integration::molecular::setting(pd,"MarginWidth",0)-2.1)<1e-6,"preview inherits canvas margin width: "+label);
                for(const auto& b:pd.bonds().records())if(b.isAlive()){
                    auto co=pd.extensions(ObjectRef(ObjectKind::Bond,b.id)).findValue("studio.color.override");
                    require(co&&*co==std::to_string(0x1D4ED8FFu),"preview bond inherits canvas color: "+label);
                }
                const double med=medianBondLen(pd);
                if(expectedMedian>0.0)
                    require(std::abs(med-expectedMedian)<0.5,"preview geometry scales to canvas bond length: "+label);
                workspaceThumbnail->prepare(260,180);
                require(!workspaceThumbnail->scene.empty()&&
                        (workspaceThumbnail->batch.triangleCount()>0||!workspaceThumbnail->batch.lineRanges.empty()),
                        "styled preview builds non-empty native batch: "+label);
            };

            // 1) Ns & Ns(CAS)
            SetWindowTextW(workspaceEdit,L"ns");
            updateWorkspaceResults(true);
            const auto styledNs0Before=workspaceResults[0].source->doc.digest();
            const auto styledNs1Before=workspaceResults[1].source->doc.digest();
            verifyPreviewStyle("Ns",22.0);
            require(SendMessageW(workspaceList,LB_GETITEMRECT,1,LPARAM(&rc1))!=LB_ERR,"styled ns1 rect");
            clickList((rc1.left+rc1.right)/2,(rc1.top+rc1.bottom)/2);
            verifyPreviewStyle("Ns(CAS)",22.0);
            require(workspaceResults[0].source->doc.digest()==styledNs0Before&&
                    workspaceResults[1].source->doc.digest()==styledNs1Before,
                    "styled Ns previews do not mutate original sources");

            // 2) Stereochemical drug (Amoxicillin)
            SetWindowTextW(workspaceEdit,L"阿莫西林");
            updateWorkspaceResults(true);
            require(!workspaceResults.empty()&&workspaceResults[0].kind==WorkspaceResult::Drug,"amoxicillin drug hit");
            auto origAmox=drug_library::loadSession(size_t(workspaceResults[0].index));
            size_t origStereo=0,prevStereo=0;
            for(const auto& b:origAmox->doc.bonds().records())
                if(b.isAlive()&&(b.display==BondDisplay::Wedge||b.display==BondDisplay::WedgeHash||b.display==BondDisplay::Wavy))++origStereo;
            verifyPreviewStyle("Drug(Amoxicillin)",22.0);
            for(const auto& b:workspaceThumbnail->source->doc.bonds().records())
                if(b.isAlive()&&(b.display==BondDisplay::Wedge||b.display==BondDisplay::WedgeHash||b.display==BondDisplay::Wavy))++prevStereo;
            require(origStereo>0&&prevStereo==origStereo,"styled drug preview preserves stereochemistry");

            // 3) Bio template (Glucose Haworth)
            SetWindowTextW(workspaceEdit,L"葡萄糖");
            updateWorkspaceResults(true);
            selectWorkspaceVariant(2);
            auto origHaworth=readBioTemplate(size_t(workspaceResults[0].index));
            const double expectedHaworthMed=medianBondLen(origHaworth->doc)*(22.0/origHaworth->doc.defaultBondLength());
            verifyPreviewStyle("Bio(Glucose Haworth)",expectedHaworthMed);
            size_t haworthBold=0,haworthStereo=0;
            for(const auto& b:workspaceThumbnail->source->doc.bonds().records())if(b.isAlive()){
                if(b.display==BondDisplay::Bold)++haworthBold;
                if(b.display==BondDisplay::Wedge||b.display==BondDisplay::WedgeHash)++haworthStereo;
            }
            require(haworthBold>0&&haworthStereo>0,"styled Haworth preview preserves bold and stereo bonds");

            // 4) Ring template (Naphthalene)
            SetWindowTextW(workspaceEdit,L"萘");
            updateWorkspaceResults(true);
            int ringRow=-1;
            for(size_t i=0;i<workspaceResults.size();++i)
                if(workspaceResults[i].kind==WorkspaceResult::Ring){ringRow=int(i);break;}
            require(ringRow>=0,"naphthalene ring template hit");
            SendMessageW(workspaceList,LB_SETCURSEL,WPARAM(ringRow),0);
            previewWorkspaceResult();
            verifyPreviewStyle("Ring(Naphthalene)",22.0);
            UpdateWindow(workspacePanel);
            SettingsButtonAudit::capture(workspacePanel,W(dir+"/workspace-styled-ring.png"));

            // 5) Reagent template (Ethanol)
            SetWindowTextW(workspaceEdit,L"乙醇");
            updateWorkspaceResults(true);
            int reagentRow=-1;
            for(size_t i=0;i<workspaceResults.size();++i)
                if(workspaceResults[i].kind==WorkspaceResult::Reagent){reagentRow=int(i);break;}
            require(reagentRow>=0,"ethanol reagent template hit");
            SendMessageW(workspaceList,LB_SETCURSEL,WPARAM(reagentRow),0);
            previewWorkspaceResult();
            verifyPreviewStyle("Reagent(Ethanol)",22.0);

            s.doc=savedDoc;s.graphicsWidth=savedGWidth;s.graphicsColor=savedGColor;s.refresh();
            hideWorkspaceResults();
        }
        auto exactGroup=searchWorkspace(L"OMe");
        require(!exactGroup.empty()&&exactGroup.front().kind==WorkspaceResult::Resolved&&exactGroup.front().source,
                "unambiguous abbreviation ranks first with a preview");
        const wchar_t* toluene=L"InChI=1S/C7H8/c1-7-5-3-2-4-6-7/h2-6H,1H3";
        SetWindowTextW(workspaceEdit,toluene);
        updateWorkspaceResults(true);
        require(!workspaceResults.empty()&&workspaceResults.front().badge==L"InChI","explicit InChI search result");
        auto beforeInchi=s.doc.digest();
        activateWorkspaceResult();
        require(!workspaceResults.empty()&&workspaceResults.front().kind==WorkspaceResult::Resolved&&workspaceThumbnail,
                "InChI resolves to a native structure preview");
        activateWorkspaceResult();
        require(bioPlacing&&bioSource&&bioSource->doc.stats().aliveAtoms==7,"InChI opens real toluene placement");
        cancelBioPlacement();
        require(s.doc.digest()==beforeInchi,"cancelling InChI placement preserves canvas");

        // Offline drug molecules: Chinese alias, English name & synonym search, preview, and 2D insertion.
        {
            require(drug_library::entries().size()>=1000,"offline drug library loaded >= 1000 drugs");
            for(const auto& q:std::vector<std::wstring>{L"阿司匹林",L"ibuprofen",L"paracetamol",L"对乙酰氨基酚",L"二甲双胍",L"阿莫西林"}){
                auto hits=searchWorkspace(q);
                bool hasDrug=false;
                for(const auto& item:hits)if(item.kind==WorkspaceResult::Drug){hasDrug=true;break;}
                require(hasDrug,"titlebar search finds offline drug: "+U(q));
            }
            SetWindowTextW(workspaceEdit,L"阿司匹林");
            updateWorkspaceResults(true);
            require(!workspaceResults.empty()&&workspaceResults.front().kind==WorkspaceResult::Drug&&workspaceThumbnail,
                    "titlebar aspirin search surfaces drug molecule with live 2D preview");
            auto beforeDrug=s.doc.digest();
            activateWorkspaceResult();
            require(bioPlacing&&customPlacement&&bioSource&&bioSource->doc.stats().aliveAtoms==13,
                    "titlebar aspirin search arms real 2D editable structure placement");
            placeBioComponent(s.view().center);
            require(s.doc.stats().aliveAtoms==13&&s.doc.stats().aliveBonds==13&&
                    s.undo().ok()&&s.doc.digest()==beforeDrug,
                    "aspirin 2D placement and single-step undo");
        }

        // Ordinary command remains searchable and executable.
        SetWindowTextW(workspaceEdit,L"单键");
        updateWorkspaceResults(true);
        int cmdIdx=-1;
        for(size_t i=0;i<workspaceResults.size();++i)
            if(workspaceResults[i].kind==WorkspaceResult::Command&&workspaceResults[i].command=="chooseBondTool_Solid"){cmdIdx=int(i);break;}
        require(cmdIdx>=0,"titlebar search finds ordinary command");
        SendMessageW(workspaceList,LB_SETCURSEL,WPARAM(cmdIdx),0);
        previewWorkspaceResult();
        activateWorkspaceResult();
        require(s.entries[s.activeIndex].command=="chooseBondTool_Solid","titlebar command executes cleanly");
        s.activateCommand("chooseSelectionTool_Marquee");
        hideWorkspaceResults();
    }

    if(std::getenv("MOLECULE_STUDIO_TEMPLATE_LAYOUT_CHECK")){
        auto before=s.doc.digest();
        bioCheckDialogMode=0;bioCheckDialogSeen=false;bioScrollVerified=false;
        SetTimer(h,8,50,exerciseBioDialog);bioMenu();KillTimer(h,8);
        require(bioCheckDialogSeen&&bioScrollVerified&&s.doc.digest()==before,"structure library scroll and cancel");
        bioCheckDialogMode=1;bioCheckDialogSeen=false;
        SetTimer(h,8,50,exerciseBioDialog);bioMenu();KillTimer(h,8);
        require(bioCheckDialogSeen&&bioPlacing&&bioIndex==27&&s.doc.digest()==before,"structure library activates ATP placement");
        placeBioComponent(s.view().center);
        require(s.doc.stats().aliveAtoms==readBioTemplate(27)->doc.stats().aliveAtoms&&
                s.undo().ok()&&s.doc.digest()==before,"structure library ATP placement and undo");
        std::ofstream(dir+"/structure-library-checks.json")<<"{\"passed\":true,\"projection\":true,\"segmented_variants\":true,\"favorites\":true,\"history\":true,\"workspace_search\":true,\"scroll\":true,\"insert\":true}";
        s.dirty=false;PostQuitMessage(0);return;
    }
    auto savePng=[&](Bitmap& image,const std::string& name){UINT count=0,bytes=0;GetImageEncodersSize(&count,&bytes);std::vector<uint8_t> data(bytes);auto codecs=(ImageCodecInfo*)data.data();GetImageEncoders(count,bytes,codecs);for(UINT i=0;i<count;++i)if(wcscmp(codecs[i].MimeType,L"image/png")==0){require(image.Save(W(dir+"/"+name+".png").c_str(),&codecs[i].Clsid,0)==Ok,"save preview sheet");return;}require(false,"PNG encoder");};
    auto rings=ringLibraryModel();auto bio=bioLibraryModel();size_t added=0,sugarForms=0;for(const auto& entry:bioComponents())if(entry.file.compare(0,10,"add202611_")==0)++added;for(const auto& variant:bio.variants)if(variant.sugarIndex>=0)++sugarForms;require(added>=50&&bio.parents.size()==122+added&&bio.variants.size()==134+added+sugarForms&&sugarForms>=8&&bio.categories.size()>10,"expanded biomolecules retain all original molecules and sugar Fischer variants");
    auto parentOfSource=[&](size_t source){for(const auto& variant:bio.variants)if(variant.sourceIndex==int(source))return variant.parent;throw std::runtime_error("missing source variant");};
    for(double factor:{.48,1.,2.}){auto source=readBioTemplate(27);auto before=source->doc;scaleBioTemplate(*source,source->doc.defaultBondLength()*factor);for(const auto& atom:before.atoms().records())if(atom.isAlive()){auto runs=studioatom::runs(before,atom.id),scaled=studioatom::runs(source->doc,atom.id);require(runs.size()==scaled.size(),"scaled ATP labels retained");for(size_t n=0;n<runs.size();++n)require(std::abs(scaled[n].size-runs[n].size*factor)<1e-6,"ATP atom font scales with bond geometry");auto original=before.extensions(ObjectRef(ObjectKind::Atom,atom.id)).findValue("studio.label.offset"),actual=source->doc.extensions(ObjectRef(ObjectKind::Atom,atom.id)).findValue("studio.label.offset");if(original&&actual){Vec2 a,b;std::istringstream x(*original),y(*actual);x>>a.x>>a.y;y>>b.x>>b.y;require(length(b-a*factor)<1e-6,"ATP label anchors scale with geometry");}}}
    for(const auto& sample:std::vector<std::wstring>{L"HEPES",L"Tris",L"DTT",L"IPTG",L"L-Carnitine",L"CoQ10",L"UDP-Glc",L"dATP"}){bool found=false;for(size_t i=0;i<bio.parents.size();++i)found|=bio.matches(int(i),sample);require(found,"new biochemical template search");}
    auto sheets=[&](TemplateLibraryModel& model,const std::string& name){
        for(int first=0;first<int(model.variants.size());first+=12){Bitmap image(1440,900,PixelFormat32bppARGB);Graphics g(&image);g.SetPageUnit(UnitPixel);g.Clear(white);g.ScaleTransform(2,2);g.SetSmoothingMode(SmoothingModeAntiAlias);
            for(int slot=0;slot<12&&first+slot<int(model.variants.size());++slot){int index=first+slot;float x=(slot%4)*180.f,y=(slot/4)*150.f;model.paint(g,index,RectF(x+5,y+5,170,100));require(!model.failures.count(index),"load "+name+" "+std::to_string(index));auto thumb=model.thumbnails.at(index);require(!thumb->scene.empty()&&(thumb->batch.triangleCount()>0||!thumb->batch.lineRanges.empty()),"nonempty native molecular preview");txt(g,model.parents[model.variants[index].parent].title,RectF(x+3,y+108,174,19),10,ink,true,true);txt(g,model.variants[index].title,RectF(x+3,y+128,174,18),9,muted,false,true);}
            savePng(image,name+"-"+std::to_string(first/12+1));
        }
    };sheets(rings,"rings");sheets(bio,"bio");
    {Bitmap image(1200,600,PixelFormat32bppARGB);Graphics g(&image);g.SetPageUnit(UnitPixel);g.Clear(white);g.SetSmoothingMode(SmoothingModeAntiAlias);g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);for(int slot=0;slot<5;++slot){int index=112+slot;float x=float(slot%3)*400,y=float(slot/3)*300;rings.paint(g,index,RectF(x+20,y+14,360,235));txt(g,rings.parents[rings.variants[index].parent].title,RectF(x+10,y+260,380,27),15,ink,true,true);txt(g,"折线结构",RectF(x+10,y+286,380,14),10,muted,false,true);}savePng(image,"crowns-redrawn");}

    // The failing screenshot: ring doubles must retain a continuous skeleton
    // stroke and a shorter inset stroke, rather than two detached centered ones.
    for(int variant:{0,1,2,3,4,5,6,7,8,9,10,12}){auto source=rings.thumbnails.at(variant)->source;integration::RingGeometry geometry(source->doc);
        for(const auto& bond:source->doc.bonds().records())if(bond.isAlive()&&bond.order==BondOrder::Double){auto data=geometry.build(bond);auto a=source->doc.atoms().get(bond.beginAtom)->position,z=source->doc.atoms().get(bond.endAtom)->position;bool axis=false,shorter=false;
            for(const auto& shape:data.shapes)if(shape.points.size()==2){axis|=length(shape.points[0]-a)<1e-6&&length(shape.points[1]-z)<1e-6;shorter|=length(shape.points[1]-shape.points[0])<length(z-a)*.99;}
            require(axis&&shorter,"continuous ring double skeleton and inset line: "+std::to_string(variant));
        }
    }
    require(bio.matches(0,L"葡萄糖")&&bio.matches(0,L"GLUCOSE")&&bio.matches(0,L"Haworth"),"bilingual sugar and projection search");require(bio.matches(parentOfSource(27),L"ATP"),"ATP alias search");require(bio.matches(parentOfSource(31),L"Ala"),"amino acid alias search");
    {std::set<std::string> files;std::map<std::string,int> counts;for(size_t i=0;i<bioComponents().size();++i){const auto& entry=bioComponents()[i];require(files.insert(entry.file).second,"stable unique template filenames");require(!entry.formula.empty()&&!entry.english.empty()&&!entry.source.empty(),"complete searchable names, formula and provenance");++counts[entry.category];}
        for(const auto& sample:std::vector<std::pair<std::string,std::wstring>>{{"nadph-flat.cdxml",L"NADPH"},{"glutathione-flat.cdxml",L"GSH"},{"cmp-flat.cdxml",L"CMP"},{"sucrose-flat.cdxml",L"蔗糖"},{"oxytocin-flat.cdxml",L"催产素"}}){bool found=false;for(size_t i=0;i<bioComponents().size();++i)if(bioComponents()[i].file==sample.first)found=bio.matches(parentOfSource(i),sample.second);require(found,"new compound is searchable: "+sample.first);}
        require(counts["代谢中间体"]==15&&counts["辅酶与维生素"]==12&&counts["神经递质与信号分子"]==8&&counts["肽类"]==4,"new category totals");}
    std::ofstream report(dir+"/bio-templates.tsv");report<<"index\ttitle\tformula\tatoms\tbonds\n";
    for(size_t i=0;i<bioComponents().size();++i){s.cancel();s.doc=Document();s.history.clear();s.selected.clear();s.input.bindDocument(s.doc.id());s.refresh();auto before=s.doc.digest();auto source=readBioTemplate(i);auto original=source->doc.stats();auto expected=studio::analyze(source->doc,source->all());insertBioComponent(i);
        auto actual=studio::analyze(s.doc,s.selected);require(s.doc.stats().aliveAtoms==original.aliveAtoms&&s.doc.stats().aliveBonds==original.aliveBonds,"biomolecule graph copied completely");require(actual.valid==expected.valid&&actual.plain==expected.plain,"biomolecule formula preserved");if(i>=132){auto formula=bioComponents()[i].formula;if(!formula.empty()&&formula.back()=='+')formula=formula.substr(0,formula.size()-1)+" (1+)";require(actual.valid&&actual.plain==formula,"new biomolecule formula is computable: "+bioComponents()[i].title+" "+actual.plain+" != "+formula);}auto after=s.doc.digest();require(s.undo().ok()&&s.doc.digest()==before,"one undo removes whole biomolecule");require(s.undo(true).ok()&&s.doc.digest()==after,"redo preserves graph and stereochemistry");std::ostringstream file;file<<dir<<"/bio_"<<std::setw(3)<<std::setfill('0')<<i<<".cdxml";require(s.save(file.str(),true).ok(),"save biomolecule");Session reopened;require(reopened.open(file.str()).ok()&&reopened.doc.stats().aliveAtoms==original.aliveAtoms&&reopened.doc.stats().aliveBonds==original.aliveBonds,"reopen biomolecule");report<<i<<'\t'<<bioComponents()[i].title<<'\t'<<actual.plain<<'\t'<<original.aliveAtoms<<'\t'<<original.aliveBonds<<'\n';
    }
    s.cancel();s.doc=Document();s.history.clear();s.selected.clear();s.input.bindDocument(s.doc.id());s.refresh();auto before=s.doc.digest();
    bioPreferencesLoaded=true;bioRecent.clear();bioIndex=0;bioCheckDialogSeen=false;bioCheckDialogMode=0;SetTimer(h,8,50,exerciseBioDialog);execute(Button("","生物分子","","@bioComponents"));KillTimer(h,8);require(bioScrollVerified,"wheel paging reuses the frame and protects child windows");require(bioCheckDialogSeen&&!bioPlacing&&s.doc.digest()==before&&IsWindowEnabled(GetAncestor(h,GA_ROOT)),"real biomolecule modal cancel restores owner and document");
    bioCheckDialogSeen=false;bioCheckDialogMode=1;SetTimer(h,8,50,exerciseBioDialog);execute(Button("","生物分子","","@bioComponents"));KillTimer(h,8);require(bioCheckDialogSeen&&bioPlacing&&bioIndex==27&&s.doc.digest()==before,"search ATP and Enter arms placement only");SendMessageW(canvas,WM_KEYDOWN,VK_ESCAPE,0);require(!bioPlacing&&s.doc.digest()==before&&bioRecent.empty(),"cancel placement does not mutate document or recent list");
    bioCheckDialogMode=1;SetTimer(h,8,50,exerciseBioDialog);bioMenu();KillTimer(h,8);auto point=s.view().toDevice(Vec2(120,100));SendMessageW(canvas,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(int(point.x),int(point.y)));SendMessageW(canvas,WM_LBUTTONUP,0,MAKELPARAM(int(point.x),int(point.y)));require(!bioPlacing&&bioRecent.size()==1&&bioRecent[0]==27&&s.doc.stats().aliveAtoms==readBioTemplate(27)->doc.stats().aliveAtoms,"real canvas click inserts ATP and updates recent");require(s.undo().ok()&&s.doc.digest()==before,"real canvas placement is one undo");
    std::ofstream(dir+"/template-library-checks.json")<<"{\"native_ring_previews\":131,\"native_bio_previews\":"<<bio.variants.size()<<",\"biomolecules\":"<<bio.parents.size()<<",\"bio_categories\":"<<bio.categories.size()<<",\"continuous_ring_doubles\":true,\"all_bio_graphs\":true,\"save_reopen\":true,\"undo_redo\":true,\"search\":true,\"modal_cancel\":true,\"ATP_canvas_placement\":true,\"placement_cancel\":true,\"recent\":true}";
    s.dirty=false;PostMessageW(h,WM_CLOSE,0,0);
}
