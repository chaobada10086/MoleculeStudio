#pragma once
#include "template_thumbnail.hpp"
#include "ring_library_template.hpp"
#include "structure_library_store.hpp"
static TemplateLibraryModel ringLibraryModel(){
    TemplateLibraryModel model;
    for(auto category:ring_library::categories)model.categories.push_back(category);
    for(const auto& p:ring_library::parents)model.parents.push_back({p.title,p.english,std::string(p.key)+" "+p.aliases,p.category,p.firstVariant,p.variantCount,structure_store::ringKey(p.key)});
    for(const auto& v:ring_library::variants)model.variants.push_back({v.parent,v.title,v.formula});
    model.load=[](int index){auto source=std::make_shared<Session>();auto created=std::make_shared<std::vector<ObjectRef>>();auto e=source->submit(ringTemplateCommand(index,Vec2(),source->doc.defaultBondLength(),created),"缩略图");if(!e.ok())throw std::runtime_error(e.message);return source;};
    return model;
}
struct RingLibraryPicker{
    struct LibraryTab{
        std::string label;
        bool isCustom=false,hasRecent=false,hasReagentScopes=false,loaded=false;
        TemplateLibraryModel ownedModel;
        TemplateLibraryModel* modelPtr=nullptr;
        std::vector<int> recent;
        std::vector<bool> reagentInorganic;
        int selected=0,categoryIndex=-1,scrollRow=0;
        std::string defaultCategory;
        std::function<void(LibraryTab&)> loader;
        TemplateLibraryModel& model(){return modelPtr?*modelPtr:ownedModel;}
        const TemplateLibraryModel& model()const{return modelPtr?*modelPtr:ownedModel;}
    };
    struct CategoryRow{
        enum Kind{All,Recent,Favorites,ReagentInorganic,ReagentOrganic,Category};
        Kind kind;
        std::string key,label;
        int count;
        bool raw;
        CategoryRow(Kind kind,const std::string& key,const std::string& label,int count,bool raw):
            kind(kind),key(key),label(label),count(count),raw(raw){}
    };
    struct GridItem{
        int tabIndex,parentIndex;
        GridItem(int tabIndex,int parentIndex):tabIndex(tabIndex),parentIndex(parentIndex){}
    };
    struct CardHit{
        int tabIndex,parentIndex;
        RectF rect,starRect;
        std::string stableKey;
        CardHit(int tabIndex,int parentIndex,const RectF& rect,const RectF& starRect,std::string stableKey):
            tabIndex(tabIndex),parentIndex(parentIndex),rect(rect),starRect(starRect),stableKey(std::move(stableKey)){}
    };

    TemplateLibraryModel model=ringLibraryModel();
    std::vector<bool> reagentInorganic;
    const wchar_t* actionLabel=L"插入到画布";
    HWND hwnd=0,owner=0,search=0,category=0,variant=0,place=0,cancel=0,vscroll=0;
    HFONT font=0;
    HBRUSH railBrush=nullptr,editBrush=nullptr;
    HDC frameDC=nullptr;HBITMAP frameBitmap=nullptr;HGDIOBJ originalBitmap=nullptr;
    int frameWidth=0,frameHeight=0,wheelRemainder=0;

    void releaseFrame(){
        if(frameDC&&originalBitmap)SelectObject(frameDC,originalBitmap);
        if(frameBitmap)DeleteObject(frameBitmap);
        if(frameDC)DeleteDC(frameDC);
        frameDC=nullptr;frameBitmap=nullptr;originalBitmap=nullptr;
    }
    void releaseBrushes(){
        if(railBrush){DeleteObject(railBrush);railBrush=nullptr;}
        if(editBrush){DeleteObject(editBrush);editBrush=nullptr;}
    }
    ~RingLibraryPicker(){releaseFrame();releaseBrushes();}
    bool prepareFrame(HDC dc,int width,int height){
        if(frameDC&&width==frameWidth&&height==frameHeight)return true;
        releaseFrame();
        frameDC=CreateCompatibleDC(dc);frameBitmap=CreateCompatibleBitmap(dc,width,height);
        if(!frameDC||!frameBitmap){releaseFrame();return false;}
        originalBitmap=SelectObject(frameDC,frameBitmap);frameWidth=width;frameHeight=height;
        return true;
    }

    float dpi=1;
    int page=0,selected=10,result=-1,columns=3,rows=3;
    std::vector<int> recent;
    std::wstring query;

    // Multi-tab shared Structure Library state.
    bool enableTabs=false,initialFavorites=false;
    int initialTab=0,activeTab=0,selectedTab=0;
    int acceptedTab=-1,acceptedVariant=-1;
    std::vector<LibraryTab> tabs;
    std::vector<CategoryRow> categoryRows;
    std::vector<GridItem> filtered;
    std::vector<CardHit> cards;
    std::vector<RectF> tabRects;
    RectF favoritesTabRect;
    std::vector<std::wstring> variantLabels;
    std::vector<RectF> variantSegmentRects;
    RectF variantTrackRect,inspectorStarRect;
    RectF searchBoxRect,searchClearRect,gridViewportRect;
    float headerH=54.f,footerH=54.f,railW=192.f,inspectorW=296.f,sbW=14.f;
    int hoverCard=-1,hoverStarCard=-1,hoverTab=-1,categoryHover=-1,hoverVariantSegment=-1;
    bool hoverClear=false,hoverInspectorStar=false,hoverFavoritesTab=false,trackingMouse=false,sharedLoaded=false;
    std::function<bool(int,int)> chooseTabResult;

    // Legacy hooks preserved for source compatibility if referenced externally.
    int localParents=-1;bool sharedExpanded=false;
    std::function<void()> expandSharedSearch;
    std::function<bool(int)> chooseSharedResult;

    static std::wstring lower(std::wstring text){for(auto& c:text)c=std::towlower(c);return text;}
    static bool matches(int parent,const std::wstring& text){return ringLibraryModel().matches(parent,text);}

    // Palette: white & light gray surfaces with muted blue accent.
    static Color colAccent(){return studio_ui::night()?studio_ui::dialogPalette().strong:studio_ui::accent();}
    static Color colAccentSoft(){return studio_ui::dialogPalette().hover;}
    static Color colAccentHover(){return studio_ui::mix(colSurface(),colAccent(),.14);}
    static Color colSurface(){return studio_ui::dialogPalette().panel;}
    static Color colBgGray(){return studio_ui::dialogPalette().frame;}
    static Color colPreviewBg(){return Color(255,250,251,253);}
    static Color colBorder(){return studio_ui::dialogPalette().border;}
    static Color colBorderHover(){return studio_ui::mix(colSurface(),colAccent(),.74);}
    static Color colDivider(){return colBorder();}
    static Color colInk(){return studio_ui::dialogInk();}
    static Color colMuted(){return studio_ui::dialogMuted();}
    static Color colSubtle(){return studio_ui::mix(colMuted(),colSurface(),.18);}

    static void strokeRoundBox(Graphics& g,RectF r,float radius,Color c,float width=1.f){
        if(!g.IsVisible(r))return;
        GraphicsPath p;studio_ui::roundPath(p,r,radius);
        Pen pen(c,width);pen.SetAlignment(PenAlignmentInset);
        g.DrawPath(&pen,&p);
    }

    LibraryTab& tabAt(int index){return tabs.at(size_t(index));}
    const LibraryTab& tabAt(int index)const{return tabs.at(size_t(index));}
    void ensureTabLoaded(int index){
        if(index<0||index>=int(tabs.size()))return;
        auto& t=tabs[size_t(index)];
        if(t.loaded)return;
        t.loaded=true;
        if(t.loader)t.loader(t);
        if(!t.model().variants.empty())t.selected=std::max(0,std::min(t.selected,int(t.model().variants.size())-1));
        else t.selected=0;
    }
    void ensureAllTabsLoaded(){
        if(sharedLoaded)return;
        sharedLoaded=true;
        for(int i=0;i<int(tabs.size());++i)ensureTabLoaded(i);
    }

    int selectedParent()const{
        if(selectedTab<0||selectedTab>=int(tabs.size()))return -1;
        const auto& m=tabAt(selectedTab).model();
        if(selected<0||selected>=int(m.variants.size()))return -1;
        return m.variants[size_t(selected)].parent;
    }

    int favoriteCount(){
        const auto& favs=structure_store::favorites();
        if(favs.empty())return 0;
        if(enableTabs)ensureAllTabsLoaded();
        int total=0;
        auto exists=[&](const std::string& key){
            if(enableTabs){
                for(size_t ti=0;ti<tabs.size();++ti){
                    const auto& m=tabs[ti].model();
                    for(const auto& p:m.parents)if(!p.stableKey.empty()&&p.stableKey==key)return true;
                }
                return false;
            }
            const auto& m=tabAt(activeTab).model();
            for(const auto& p:m.parents)if(!p.stableKey.empty()&&p.stableKey==key)return true;
            return false;
        };
        for(const auto& key:favs)if(exists(key))++total;
        return total;
    }

    int findCategoryRow(CategoryRow::Kind kind,const std::string& key="")const{
        for(size_t i=0;i<categoryRows.size();++i){
            if(categoryRows[i].kind==kind&&(kind!=CategoryRow::Category||categoryRows[i].key==key))return int(i);
        }
        return -1;
    }

    void rebuildCategories(bool preserveCurrent=false){
        auto& t=tabAt(activeTab);
        const auto& m=t.model();
        bool hadPrev=preserveCurrent&&t.categoryIndex>=0&&t.categoryIndex<int(categoryRows.size());
        CategoryRow::Kind prevKind=hadPrev?categoryRows[size_t(t.categoryIndex)].kind:CategoryRow::All;
        std::string prevKey=hadPrev?categoryRows[size_t(t.categoryIndex)].key:std::string();

        categoryRows.clear();
        if(t.hasRecent){
            std::vector<int> uniqueRecent;
            for(int vid:t.recent){
                if(vid>=0&&vid<int(m.variants.size())){
                    int p=m.variants[size_t(vid)].parent;
                    if(std::find(uniqueRecent.begin(),uniqueRecent.end(),p)==uniqueRecent.end())uniqueRecent.push_back(p);
                }
            }
            categoryRows.push_back({CategoryRow::Recent,"","最近使用",int(uniqueRecent.size()),false});
        }
        categoryRows.push_back({CategoryRow::Favorites,"",enableTabs?"全部收藏":"收藏",favoriteCount(),false});
        const int allRowIndex=int(categoryRows.size());
        categoryRows.push_back({CategoryRow::All,"",enableTabs?"本类全部":"全部",int(m.parents.size()),false});
        if(t.hasReagentScopes&&t.reagentInorganic.size()==m.parents.size()){
            int inorg=0,org=0;
            for(bool flag:t.reagentInorganic)if(flag)++inorg;else ++org;
            categoryRows.push_back({CategoryRow::ReagentInorganic,"","常见无机试剂",inorg,false});
            categoryRows.push_back({CategoryRow::ReagentOrganic,"","常见有机合成试剂",org,false});
        }
        std::map<std::string,int> counts;
        for(const auto& p:m.parents)++counts[p.category];
        for(const auto& c:m.categories){
            int n=counts.count(c)?counts[c]:0;
            if(n>0)categoryRows.push_back({CategoryRow::Category,c,c,n,t.isCustom});
        }
        if(!t.defaultCategory.empty()){
            for(size_t i=0;i<categoryRows.size();++i){
                if(categoryRows[i].label==t.defaultCategory||categoryRows[i].key==t.defaultCategory){
                    t.categoryIndex=int(i);break;
                }
            }
            t.defaultCategory.clear();
        }else if(hadPrev){
            int match=findCategoryRow(prevKind,prevKey);
            t.categoryIndex=(match>=0)?match:allRowIndex;
        }else if(t.categoryIndex<0){
            t.categoryIndex=allRowIndex;
        }
        t.categoryIndex=std::max(0,std::min(t.categoryIndex,int(categoryRows.size())-1));
        if(category){
            const LRESULT firstVisible=preserveCurrent?SendMessageW(category,LB_GETTOPINDEX,0,0):0;
            SendMessageW(category,WM_SETREDRAW,FALSE,0);
            studio_i18n::sendMessage(category,LB_RESETCONTENT,0,0);
            for(const auto& row:categoryRows)studio_i18n::sendMessage(category,LB_ADDSTRING,0,(LPARAM)W(row.label).c_str());
            studio_i18n::sendMessage(category,LB_SETCURSEL,WPARAM(t.categoryIndex),0);
            SendMessageW(category,LB_SETTOPINDEX,WPARAM(std::max<LRESULT>(0,firstVisible)),0);
            SendMessageW(category,WM_SETREDRAW,TRUE,0);
            InvalidateRect(category,nullptr,TRUE);
        }
    }

    void layoutVariantControl(){
        variantLabels.clear();
        variantSegmentRects.clear();
        variantTrackRect=RectF();
        if(!hwnd||filtered.empty()||selectedParent()<0)return;
        const auto& m=tabAt(selectedTab).model();
        const auto& p=m.parents[size_t(selectedParent())];
        if(p.variantCount<=1)return;
        RECT rc={};GetClientRect(hwnd,&rc);
        float w=rc.right/dpi,h=rc.bottom/dpi;
        if(w<=0.f||h<=0.f)return;
        float bodyH=std::max(120.f,h-headerH-footerH);
        float ix=w-inspectorW+16.f,iw=std::max(40.f,inspectorW-32.f);
        float previewH=std::min(204.f,std::max(116.f,bodyH*0.36f));
        float y=headerH+14.f+previewH+10.f;
        for(int i=0;i<p.variantCount;++i)
            variantLabels.push_back(studio_i18n::tr(W(m.variants[size_t(p.firstVariant+i)].title)));
        auto seg=studio_segmented::compute(variantLabels,ix,y,iw,1.f);
        variantTrackRect=seg.trackRect;
        variantSegmentRects=std::move(seg.itemRects);
    }

    void syncVariantControl(){
        hoverVariantSegment=-1;
        layoutVariantControl();
    }

    void selectVariantLocal(int localIdx){
        if(filtered.empty()||selectedParent()<0)return;
        const auto& p=tabAt(selectedTab).model().parents[size_t(selectedParent())];
        if(localIdx<0||localIdx>=p.variantCount)return;
        selected=p.firstVariant+localIdx;
        tabAt(selectedTab).selected=selected;
        InvalidateRect(hwnd,0,FALSE);
    }

    void toggleFavoriteKey(const std::string& key){
        if(key.empty())return;
        structure_store::toggleFavorite(key);
        int curGroup=tabAt(activeTab).categoryIndex;
        bool inFavorites=(curGroup>=0&&curGroup<int(categoryRows.size())&&
                          categoryRows[size_t(curGroup)].kind==CategoryRow::Favorites);
        rebuildCategories(true);
        if(inFavorites&&query.empty())filter();
        else InvalidateRect(hwnd,0,FALSE);
    }

    void selectItem(int tabIdx,int parentIdx){
        if(tabIdx<0||tabIdx>=int(tabs.size()))return;
        auto& t=tabAt(tabIdx);
        const auto& m=t.model();
        if(parentIdx<0||parentIdx>=int(m.parents.size()))return;
        const auto& parent=m.parents[size_t(parentIdx)];
        bool changed=(selectedTab!=tabIdx||selectedParent()!=parentIdx);
        selectedTab=tabIdx;
        if(changed){
            selected=parent.firstVariant;
            if(tabIdx==activeTab&&t.categoryIndex>=0&&t.categoryIndex<int(categoryRows.size())&&
               categoryRows[size_t(t.categoryIndex)].kind==CategoryRow::Recent){
                for(int id:t.recent)if(id>=0&&id<int(m.variants.size())&&m.variants[size_t(id)].parent==parentIdx){selected=id;break;}
            }
        }
        t.selected=selected;
        syncVariantControl();
        InvalidateRect(hwnd,0,FALSE);
    }

    int totalRows()const{
        if(filtered.empty()||columns<=0)return 0;
        return int((filtered.size()+size_t(columns)-1)/size_t(columns));
    }
    int maxScrollRow()const{
        return std::max(0,totalRows()-std::max(1,rows));
    }
    void updateScrollbar(){
        if(!vscroll)return;
        int tr=totalRows(),maxR=maxScrollRow();
        page=std::max(0,std::min(page,maxR));
        if(activeTab>=0&&activeTab<int(tabs.size()))tabAt(activeTab).scrollRow=page;
        ShowWindow(vscroll,maxR>0?SW_SHOW:SW_HIDE);
        if(maxR>0){
            SCROLLINFO si={};si.cbSize=sizeof(si);
            si.fMask=SIF_RANGE|SIF_PAGE|SIF_POS;
            si.nMin=0;si.nMax=std::max(0,tr-1);
            si.nPage=UINT(std::max(1,rows));
            si.nPos=page;
            SetScrollInfo(vscroll,SB_CTL,&si,TRUE);
        }
    }
    void scrollTo(int target){
        int clamped=std::max(0,std::min(maxScrollRow(),target));
        if(clamped==page)return;
        page=clamped;
        updateScrollbar();
        RECT rc;GetClientRect(hwnd,&rc);
        RECT grid={LONG(railW*dpi),LONG(headerH*dpi),LONG((rc.right/dpi-inspectorW)*dpi),rc.bottom-LONG(footerH*dpi)};
        InvalidateRect(hwnd,&grid,FALSE);
    }
    void turnPage(int delta){scrollTo(page+delta);}

    void ensureSelectedVisible(){
        int idx=-1;
        for(size_t i=0;i<filtered.size();++i){
            if(filtered[i].tabIndex==selectedTab&&filtered[i].parentIndex==selectedParent()){idx=int(i);break;}
        }
        if(idx<0)return;
        int r=idx/std::max(1,columns);
        if(r<page)scrollTo(r);
        else if(r>=page+std::max(1,rows))scrollTo(r-std::max(1,rows)+1);
    }

    void filter(){
        filtered.clear();
        wchar_t value[512]={};
        if(search)studio_i18n::getWindowText(search,value,512);
        query=value;
        int group=category?int(studio_i18n::sendMessage(category,LB_GETCURSEL,0,0)):0;
        if(group<0||group>=int(categoryRows.size()))group=0;
        tabAt(activeTab).categoryIndex=group;

        const bool searching=!query.empty();
        const bool viewingFavorites=!searching&&group>=0&&group<int(categoryRows.size())&&
            categoryRows[size_t(group)].kind==CategoryRow::Favorites;
        if((searching||viewingFavorites)&&enableTabs)ensureAllTabsLoaded();

        auto appendFromTab=[&](int ti,bool ignoreCategory){
            const auto& t=tabAt(ti);
            const auto& m=t.model();
            if(ignoreCategory){
                if(!query.empty()&&m.matchRank){
                    std::vector<std::pair<int,int>> ranked;
                    for(int i=0;i<int(m.parents.size());++i){
                        int r=m.matchRank(i,query);
                        if(r>=0)ranked.emplace_back(r,i);
                    }
                    std::stable_sort(ranked.begin(),ranked.end(),[](const std::pair<int,int>& a,const std::pair<int,int>& b){return a.first<b.first;});
                    for(const auto& item:ranked)filtered.push_back({ti,item.second});
                    return;
                }
                for(int i=0;i<int(m.parents.size());++i)
                    if(m.matches(i,query))filtered.push_back({ti,i});
                return;
            }
            const auto& row=categoryRows[size_t(group)];
            if(row.kind==CategoryRow::Recent){
                std::vector<int> seen;
                for(int vid:t.recent){
                    if(vid<0||vid>=int(m.variants.size()))continue;
                    int p=m.variants[size_t(vid)].parent;
                    if(m.matches(p,query)&&std::find(seen.begin(),seen.end(),p)==seen.end()){
                        seen.push_back(p);
                        filtered.push_back({ti,p});
                    }
                }
            }else if(row.kind==CategoryRow::ReagentInorganic||row.kind==CategoryRow::ReagentOrganic){
                bool wantInorg=(row.kind==CategoryRow::ReagentInorganic);
                for(int i=0;i<int(m.parents.size());++i){
                    bool isInorg=i<int(t.reagentInorganic.size())?t.reagentInorganic[size_t(i)]:false;
                    if(isInorg==wantInorg&&m.matches(i,query))filtered.push_back({ti,i});
                }
            }else if(row.kind==CategoryRow::Category){
                for(int i=0;i<int(m.parents.size());++i)
                    if(m.parents[size_t(i)].category==row.key&&m.matches(i,query))filtered.push_back({ti,i});
            }else{
                for(int i=0;i<int(m.parents.size());++i)
                    if(m.matches(i,query))filtered.push_back({ti,i});
            }
        };

        if(viewingFavorites){
            const auto& favs=structure_store::favorites();
            for(const auto& key:favs){
                bool matched=false;
                if(enableTabs){
                    for(int ti=0;ti<int(tabs.size())&&!matched;++ti){
                        const auto& m=tabAt(ti).model();
                        for(int pi=0;pi<int(m.parents.size());++pi){
                            if(!m.parents[size_t(pi)].stableKey.empty()&&m.parents[size_t(pi)].stableKey==key){
                                filtered.push_back({ti,pi});
                                matched=true;
                                break;
                            }
                        }
                    }
                }else{
                    const auto& m=tabAt(activeTab).model();
                    for(int pi=0;pi<int(m.parents.size());++pi){
                        if(!m.parents[size_t(pi)].stableKey.empty()&&m.parents[size_t(pi)].stableKey==key){
                            filtered.push_back({activeTab,pi});
                            break;
                        }
                    }
                }
            }
        }else{
            appendFromTab(activeTab,searching);
            if(searching&&enableTabs){
                for(int ti=0;ti<int(tabs.size());++ti){
                    if(ti==activeTab)continue;
                    appendFromTab(ti,true);
                }
            }
        }

        page=0;
        if(!filtered.empty()){
            bool kept=false;
            for(const auto& item:filtered){
                if(item.tabIndex==selectedTab&&item.parentIndex==selectedParent()){kept=true;break;}
            }
            if(kept)selectItem(selectedTab,selectedParent());
            else selectItem(filtered[0].tabIndex,filtered[0].parentIndex);
            ensureSelectedVisible();
        }else{
            syncVariantControl();
        }
        updateScrollbar();
        if(place)EnableWindow(place,!filtered.empty());
        positionSearchEdit();
        InvalidateRect(hwnd,0,FALSE);
    }

    bool isFavoritesSelected()const{
        if(activeTab<0||activeTab>=int(tabs.size()))return false;
        int group=tabAt(activeTab).categoryIndex;
        return group>=0&&group<int(categoryRows.size())&&
            categoryRows[size_t(group)].kind==CategoryRow::Favorites;
    }

    void selectFavorites(){
        int favRow=findCategoryRow(CategoryRow::Favorites);
        if(favRow<0)return;
        tabAt(activeTab).categoryIndex=favRow;
        if(category){
            studio_i18n::sendMessage(category,LB_SETCURSEL,WPARAM(favRow),0);
            SendMessageW(category,LB_SETTOPINDEX,0,0);
        }
        if(!query.empty()&&search){
            studio_i18n::setWindowText(search,L"");
        }else{
            filter();
        }
    }

    void switchTab(int target){
        if(target<0||target>=int(tabs.size()))return;
        const bool leavingFavorites=isFavoritesSelected();
        if(target==activeTab&&!leavingFavorites)return;
        tabAt(activeTab).scrollRow=page;
        if(leavingFavorites){
            int allRow=findCategoryRow(CategoryRow::All);
            tabAt(activeTab).categoryIndex=(allRow>=0)?allRow:0;
        }
        activeTab=target;
        ensureTabLoaded(activeTab);
        selectedTab=activeTab;
        selected=tabAt(activeTab).selected;
        hoverCard=-1;
        rebuildCategories();
        if(isFavoritesSelected()){
            int allRow=findCategoryRow(CategoryRow::All);
            if(allRow>=0){
                tabAt(activeTab).categoryIndex=allRow;
                if(category)studio_i18n::sendMessage(category,LB_SETCURSEL,WPARAM(allRow),0);
            }
        }
        filter();
    }

    float cardHeight()const{
        if(activeTab>=0&&activeTab<int(tabs.size())&&activeTab==1&&enableTabs)return 154.f;
        return 146.f;
    }

    void computeMetrics(float w,float h){
        headerH=54.f;
        footerH=54.f;
        railW=(w<760.f)?148.f:(w<940.f?172.f:192.f);
        inspectorW=(w<760.f)?214.f:(w<940.f?252.f:296.f);
        sbW=std::max(12.f,GetSystemMetricsForDpi(SM_CXVSCROLL,UINT(std::max(72.f,dpi*96.f)))/dpi);
        float bodyH=std::max(120.f,h-headerH-footerH);
        float gridAreaW=std::max(140.f,w-railW-inspectorW);
        gridViewportRect=RectF(railW,headerH,gridAreaW-sbW,bodyH);
        float pad=14.f,gap=10.f;
        float innerW=std::max(120.f,gridViewportRect.Width-pad*2.f);
        columns=innerW<250.f?1:std::max(2,std::min(5,int((innerW+gap)/158.f)));
        float ch=cardHeight();
        rows=std::max(1,int((bodyH-pad+gap)/(ch+gap)));

        // Header search box
        float searchW=(w<780.f)?168.f:(w<980.f?220.f:268.f);
        searchBoxRect=RectF(w-searchW-16.f,11.f,searchW,32.f);
        searchClearRect=RectF(searchBoxRect.GetRight()-24.f,searchBoxRect.Y+4.f,20.f,24.f);

        // Header top tabs (+ Favorites entry in the same row)
        tabRects.clear();
        favoritesTabRect=RectF();
        if(enableTabs&&tabs.size()>1){
            const float startX=16.f;
            const float maxRight=std::max(startX+120.f,searchBoxRect.X-14.f);
            const float availW=maxRight-startX;
            const float padX=(w<820.f)?8.f:14.f;
            const float tabGap=(w<820.f)?4.f:8.f;
            const size_t totalTabs=tabs.size()+1;
            const float starExtra=16.f;
            std::vector<float> widths(totalTabs,0.f);
            float sumW=0.f;
            for(size_t i=0;i<tabs.size();++i){
                widths[i]=uiTextWidth(tabs[i].label,12.5f)+padX*2.f;
                sumW+=widths[i];
            }
            widths[tabs.size()]=uiTextWidth("收藏夹",12.5f)+starExtra+padX*2.f;
            sumW+=widths[tabs.size()];
            const float totalGaps=tabGap*float(totalTabs-1);
            const float budget=std::max(float(totalTabs)*36.f,availW-totalGaps);
            if(sumW>budget&&sumW>0.f){
                const float ratio=budget/sumW;
                for(float& tw:widths)tw=std::max(36.f,tw*ratio);
                float scaledSum=0.f;
                for(float tw:widths)scaledSum+=tw;
                if(scaledSum>budget&&scaledSum>0.f){
                    const float fix=budget/scaledSum;
                    for(float& tw:widths)tw*=fix;
                }
            }
            float tx=startX;
            for(size_t i=0;i<tabs.size();++i){
                tabRects.push_back(RectF(tx,9.f,widths[i],36.f));
                tx+=widths[i]+tabGap;
            }
            favoritesTabRect=RectF(tx,9.f,widths[tabs.size()],36.f);
        }
    }

    void positionSearchEdit(){
        if(!search)return;
        float rightInset=query.empty()?8.f:26.f;
        float ex=searchBoxRect.X+28.f,ey=searchBoxRect.Y+7.f;
        float ew=std::max(40.f,searchBoxRect.Width-28.f-rightInset),eh=19.f;
        SetWindowPos(search,0,int(ex*dpi),int(ey*dpi),int(ew*dpi),int(eh*dpi),SWP_NOZORDER|SWP_NOACTIVATE);
    }

    void positionVariantControl(){
        layoutVariantControl();
    }

    void layout(){
        if(!hwnd)return;
        RECT rc;GetClientRect(hwnd,&rc);
        float w=rc.right/dpi,h=rc.bottom/dpi;
        if(w<=0||h<=0)return;
        computeMetrics(w,h);
        auto pos=[&](HWND ctrl,float x,float y,float cw,float ch){
            if(ctrl)SetWindowPos(ctrl,0,int(x*dpi),int(y*dpi),int(cw*dpi),int(ch*dpi),SWP_NOZORDER|SWP_NOACTIVATE);
        };
        positionSearchEdit();
        pos(category,0.f,headerH+6.f,railW-1.f,std::max(40.f,h-headerH-footerH-12.f));
        if(category)SendMessageW(category,LB_SETITEMHEIGHT,0,MAKELPARAM(int(32*dpi),0));
        pos(vscroll,w-inspectorW-sbW,headerH+1.f,sbW,std::max(40.f,h-headerH-footerH-2.f));
        positionVariantControl();

        float primaryW=std::max(114.f,uiTextWidth(U(actionLabel),12.f)+28.f);
        float cancelW=std::max(84.f,uiTextWidth("取消",12.f)+28.f);
        float btnY=h-footerH+(footerH-32.f)*0.5f;
        pos(place,w-16.f-primaryW,btnY,primaryW,32.f);
        pos(cancel,w-16.f-primaryW-10.f-cancelW,btnY,cancelW,32.f);
        updateScrollbar();
        InvalidateRect(hwnd,0,FALSE);
    }

    void paintHeader(Graphics& g,float w){
        SolidBrush whiteBrush(colSurface());
        g.FillRectangle(&whiteBrush,0.f,0.f,w,headerH);
        Pen divider(colDivider(),1.f);
        g.DrawLine(&divider,0.f,headerH-0.5f,w,headerH-0.5f);

        if(enableTabs&&tabs.size()>1){
            const bool favActive=query.empty()&&isFavoritesSelected();
            for(size_t i=0;i<tabs.size()&&i<tabRects.size();++i){
                const auto& r=tabRects[i];
                bool active=(query.empty()&&!favActive&&int(i)==activeTab);
                bool hot=(int(i)==hoverTab);
                if(active){
                    roundbox(g,r,6.f,colAccentSoft());
                    SolidBrush bar(colAccent());
                    g.FillRectangle(&bar,r.X+10.f,headerH-2.5f,std::max(12.f,r.Width-20.f),2.5f);
                }else if(hot){
                    roundbox(g,r,6.f,colAccentHover());
                }
                txt(g,tabs[i].label,r,12.5f,active?colAccent():colInk(),active,true);
            }
            if(favoritesTabRect.Width>0.f){
                const auto& r=favoritesTabRect;
                if(favActive){
                    roundbox(g,r,6.f,colAccentSoft());
                    SolidBrush bar(colAccent());
                    g.FillRectangle(&bar,r.X+10.f,headerH-2.5f,std::max(12.f,r.Width-20.f),2.5f);
                }else if(hoverFavoritesTab){
                    roundbox(g,r,6.f,colAccentHover());
                }
                const float starR=5.5f;
                const float textW=std::min(std::max(20.f,r.Width-24.f),uiTextWidth("收藏夹",12.5f));
                const float groupW=starR*2.f+5.f+textW;
                const float gx=r.X+std::max(6.f,(r.Width-groupW)*0.5f);
                const Color starFill=favActive?colAccent():Color(255,245,180,12);
                const Color starStroke=favActive?colAccent():(hoverFavoritesTab?colAccent():colMuted());
                studio_ui_icons::drawStar(g,gx+starR,r.Y+r.Height*0.5f,starR,favActive,starFill,starStroke,1.3f);
                RectF textRect(gx+starR*2.f+5.f,r.Y,std::max(16.f,r.GetRight()-(gx+starR*2.f+5.f)-4.f),r.Height);
                txt(g,"收藏夹",textRect,12.5f,favActive?colAccent():colInk(),favActive,false);
            }
        }else{
            txt(g,model.title,RectF(18.f,0.f,std::max(80.f,searchBoxRect.X-28.f),headerH),16.f,colInk(),true,false);
        }

        // Rounded search field frame
        bool searchFocused=(GetFocus()==search);
        roundbox(g,searchBoxRect,6.f,colSurface());
        strokeRoundBox(g,searchBoxRect,6.f,searchFocused?colAccent():colBorder(),searchFocused?1.5f:1.f);
        // Magnifying glass icon
        Pen glass(searchFocused?colAccent():colMuted(),1.4f);
        float gx=searchBoxRect.X+10.f,gy=searchBoxRect.Y+10.f;
        g.DrawEllipse(&glass,gx,gy,9.f,9.f);
        g.DrawLine(&glass,gx+7.8f,gy+7.8f,gx+12.f,gy+12.f);
        // Clear 'x' button when query is non-empty
        if(!query.empty()){
            if(hoverClear)studio_ui::pointerTile(g,RectF(searchClearRect.X+1.f,searchClearRect.Y+3.f,18.f,18.f),false,7);
            Pen xp(hoverClear?colInk():colMuted(),1.4f);
            float cx=searchClearRect.X+10.f,cy=searchClearRect.Y+12.f;
            g.DrawLine(&xp,cx-3.5f,cy-3.5f,cx+3.5f,cy+3.5f);
            g.DrawLine(&xp,cx+3.5f,cy-3.5f,cx-3.5f,cy+3.5f);
        }
    }

    void paintGrid(Graphics& g,float h){
        SolidBrush bg(colBgGray());
        g.FillRectangle(&bg,railW,headerH,gridViewportRect.Width+sbW,h-headerH-footerH);
        Pen railLine(colDivider(),1.f);
        g.DrawLine(&railLine,railW-0.5f,headerH,railW-0.5f,h-footerH);

        cards.clear();
        auto saved=g.Save();
        g.SetClip(gridViewportRect,CombineModeIntersect);

        float pad=14.f,gap=10.f;
        float innerW=std::max(120.f,gridViewportRect.Width-pad*2.f);
        float cw=(innerW-float(std::max(1,columns)-1)*gap)/float(std::max(1,columns));
        float ch=cardHeight();
        int tr=totalRows();
        int startRow=std::max(0,std::min(page,maxScrollRow()));
        int endRow=std::min(tr,startRow+rows+1); // +1 allows partial bottom row peek

        for(int r=startRow;r<endRow;++r){
            for(int c=0;c<columns;++c){
                int idx=r*columns+c;
                if(idx>=int(filtered.size()))break;
                const auto& item=filtered[size_t(idx)];
                auto& t=tabAt(item.tabIndex);
                auto& m=t.model();
                const auto& p=m.parents[size_t(item.parentIndex)];
                RectF box(gridViewportRect.X+pad+float(c)*(cw+gap),
                          gridViewportRect.Y+pad+float(r-startRow)*(ch+gap),
                          cw,ch);
                RectF starRect(box.GetRight()-25.f,box.Y+5.f,20.f,20.f);
                cards.push_back({item.tabIndex,item.parentIndex,box,starRect,p.stableKey});

                bool isSel=(item.tabIndex==selectedTab&&item.parentIndex==selectedParent());
                bool isHot=(int(cards.size())-1==hoverCard);
                bool isStarHot=(int(cards.size())-1==hoverStarCard);
                bool isFav=!p.stableKey.empty()&&structure_store::isFavorite(p.stableKey);

                roundbox(g,box,8.f,colSurface());
                if(isSel||isHot){
                    // Subtle muted-blue wash along caption strip + crisp selection border
                    RectF captionTint(box.X+1.f,box.GetBottom()-44.f,box.Width-2.f,43.f);
                    roundbox(g,captionTint,7.f,isSel?studio_ui::dialogPalette().selected:colAccentSoft());
                    SolidBrush capTop(isSel?studio_ui::dialogPalette().selected:colAccentSoft());
                    g.FillRectangle(&capTop,box.X+1.f,box.GetBottom()-44.f,box.Width-2.f,10.f);
                }
                strokeRoundBox(g,box,8.f,isSel?colAccent():(isHot?colBorderHover():colBorder()),isSel?2.f:(isHot?1.6f:1.f));

                int vi=isSel?selected:p.firstVariant;
                RectF thumbRect(box.X+8.f,box.Y+10.f,box.Width-16.f,box.Height-58.f);
                roundbox(g,thumbRect,4.f,colPreviewBg());
                m.paint(g,vi,thumbRect);

                // Subtle top-left badge for multi-variant structures or cross-tab results (leaves top-right clear for star)
                if(enableTabs&&item.tabIndex!=activeTab){
                    float bw=std::min(box.Width-38.f,uiTextWidth(t.label,8.5f)+10.f);
                    RectF badge(box.X+6.f,box.Y+6.f,bw,16.f);
                    roundbox(g,badge,4.f,colAccentSoft());
                    txt(g,t.label,badge,8.5f,colAccent(),false,true);
                }else if(p.variantCount>1){
                    std::string vc=std::to_string(p.variantCount)+(studio_i18n::current()<2?(studio_i18n::current()==0?" 种":" 種"):"×");
                    RectF badge(box.X+6.f,box.Y+6.f,std::max(32.f,uiTextWidth(vc,10.f)+7.f),17.f);
                    roundbox(g,badge,4.f,isSel?colAccentSoft():colBgGray());
                    rawTxt(g,vc,badge,10.f,isSel?colAccent():colMuted(),true,true);
                }

                // Top-right favorite star toggle button
                if(!p.stableKey.empty()){
                    if(isStarHot)roundbox(g,starRect,9.f,Color(255,255,239,190));
                    const Color starFill(255,245,180,12);
                    const Color starStroke=(isFav||isStarHot)?Color(255,169,107,3):colSubtle();
                    studio_ui_icons::drawStar(g,starRect.X+10.f,starRect.Y+10.f,6.2f,isFav,starFill,starStroke,1.25f);
                }

                auto drawTitle=t.isCustom?rawTxt:txt;
                drawTitle(g,p.title,RectF(box.X+8.f,box.GetBottom()-42.f,box.Width-16.f,20.f),12.5f,isSel?colAccent():colInk(),true,true);
                std::string detail=p.english;
                if((detail.empty()||detail==p.title)&&vi>=0&&vi<int(m.variants.size())&&!m.variants[size_t(vi)].formula.empty())
                    detail=displayFormula(m.variants[size_t(vi)].formula);
                if(!detail.empty())
                    drawTitle(g,detail,RectF(box.X+8.f,box.GetBottom()-22.f,box.Width-16.f,17.f),10.5f,colMuted(),false,true);
            }
        }

        if(filtered.empty()){
            std::string emptyMsg="没有找到匹配的结构";
            std::string emptySub;
            if(query.empty()){
                int gIdx=tabAt(activeTab).categoryIndex;
                if(gIdx>=0&&gIdx<int(categoryRows.size())&&categoryRows[size_t(gIdx)].kind==CategoryRow::Favorites){
                    emptyMsg="暂无收藏的结构";
                    emptySub="点击结构卡片上的星标即可收藏";
                }else if(gIdx>=0&&gIdx<int(categoryRows.size())&&categoryRows[size_t(gIdx)].kind==CategoryRow::Recent){
                    emptyMsg="最近还没有使用记录";
                }else if(tabAt(activeTab).isCustom){
                    emptyMsg="还没有保存自定义模板";
                }
            }
            txt(g,emptyMsg,RectF(gridViewportRect.X+20.f,gridViewportRect.Y+80.f,gridViewportRect.Width-40.f,32.f),14.f,colMuted(),false,true);
            if(!emptySub.empty())
                txt(g,emptySub,RectF(gridViewportRect.X+20.f,gridViewportRect.Y+112.f,gridViewportRect.Width-40.f,22.f),11.f,colSubtle(),false,true);
        }
        g.Restore(saved);
    }

    void paintInspector(Graphics& g,float w,float h){
        float x0=w-inspectorW,bodyH=std::max(120.f,h-headerH-footerH);
        SolidBrush whiteBrush(colSurface());
        g.FillRectangle(&whiteBrush,x0,headerH,inspectorW,bodyH);
        Pen divider(colDivider(),1.f);
        g.DrawLine(&divider,x0+0.5f,headerH,x0+0.5f,h-footerH);

        float ix=x0+16.f,iw=inspectorW-32.f,iy=headerH+14.f;
        float bottomLimit=h-footerH-10.f;
        inspectorStarRect=RectF();
        if(filtered.empty()||selectedParent()<0){
            variantLabels.clear();
            variantSegmentRects.clear();
            variantTrackRect=RectF();
            txt(g,"选择一个结构查看详情",RectF(ix,headerH+bodyH*0.4f,iw,28.f),12.f,colMuted(),false,true);
            return;
        }
        auto& t=tabAt(selectedTab);
        auto& m=t.model();
        const auto& p=m.parents[size_t(selectedParent())];
        const auto& v=m.variants[size_t(selected)];

        // Large structure preview card
        float previewH=std::min(204.f,std::max(116.f,bodyH*0.36f));
        RectF previewBox(ix,iy,iw,previewH);
        roundbox(g,previewBox,8.f,colPreviewBg());
        strokeRoundBox(g,previewBox,8.f,colBorder(),1.f);
        m.paintLarge(g,selected,RectF(previewBox.X+10.f,previewBox.Y+10.f,previewBox.Width-20.f,previewBox.Height-20.f));
        iy+=previewH+10.f;

        // Horizontal segmented variant selector right below preview (omitted for single-variant entries)
        if(p.variantCount>1){
            layoutVariantControl();
            int localSel=std::max(0,std::min(p.variantCount-1,selected-p.firstVariant));
            studio_segmented::paint(g,{variantTrackRect,variantSegmentRects},variantLabels,
                                    localSel,hoverVariantSegment,1.f,
                                    colAccent(),colAccent(),colInk(),colMuted(),colBorder());
            iy=variantTrackRect.GetBottom()+12.f;
        }else{
            variantLabels.clear();
            variantSegmentRects.clear();
            variantTrackRect=RectF();
            iy+=2.f;
        }

        // Title & favorite star toggle + subtitle
        auto drawName=t.isCustom?rawTxt:txt;
        float titleW=iw;
        if(!p.stableKey.empty()){
            inspectorStarRect=RectF(ix+iw-24.f,iy,24.f,24.f);
            titleW=std::max(40.f,iw-28.f);
            bool isFav=structure_store::isFavorite(p.stableKey);
            if(hoverInspectorStar)roundbox(g,inspectorStarRect,6.f,isFav?Color(255,254,243,199):colBgGray());
            const Color starFill(255,245,180,12);
            const Color starStroke=isFav?Color(255,202,138,4):(hoverInspectorStar?colAccent():colSubtle());
            studio_ui_icons::drawStar(g,inspectorStarRect.X+12.f,inspectorStarRect.Y+12.f,7.f,isFav,starFill,starStroke,1.3f);
        }
        drawName(g,p.title,RectF(ix,iy,titleW,24.f),15.f,colInk(),true,false);
        iy+=24.f;
        if(!p.english.empty()&&p.english!=p.title){
            drawName(g,p.english,RectF(ix,iy,iw,18.f),10.5f,colMuted(),false,false);
            iy+=18.f;
        }
        iy+=8.f;

        // Metadata section divider
        if(iy+24.f<bottomLimit){
            Pen hairline(colDivider(),1.f);
            g.DrawLine(&hairline,ix,iy,ix+iw,iy);
            iy+=8.f;
        }

        // Real metadata rows from catalog + live session analysis
        auto meta=m.metadata(selected);
        std::vector<std::tuple<std::string,std::string,bool>> rowsData;
        if(!p.category.empty())rowsData.push_back({"分类",p.category,t.isCustom});
        std::string formulaStr=!v.formula.empty()?v.formula:meta.formula;
        if(!formulaStr.empty())rowsData.push_back({"分子式",displayFormula(formulaStr),true});
        if(meta.validFormula&&meta.mass>0.){
            char mbuf[48]={};std::snprintf(mbuf,sizeof(mbuf),"%.2f g/mol",meta.mass);
            rowsData.push_back({"分子量",mbuf,true});
        }
        if(meta.atoms>0){
            rowsData.push_back({"原子 / 键",std::to_string(meta.atoms)+" / "+std::to_string(meta.bonds),true});
        }
        if(!v.title.empty()&&(p.variantCount>1||(v.title!="结构式"&&v.title!="标准结构"))){
            rowsData.push_back({"形态",v.title,false});
        }
        if(enableTabs){
            rowsData.push_back({"结构库",t.label,false});
        }

        float labelW=std::min(76.f,iw*0.36f);
        for(const auto& row:rowsData){
            if(iy+22.f>bottomLimit)break;
            txt(g,std::get<0>(row),RectF(ix,iy,labelW,22.f),10.5f,colMuted(),false,false);
            RectF valRect(ix+labelW+6.f,iy,iw-labelW-6.f,22.f);
            // Right-aligned metadata value
            Font f(L"Microsoft YaHei UI",10.5f,FontStyleRegular,UnitPixel);
            SolidBrush b(colInk());
            StringFormat fmt;
            fmt.SetLineAlignment(StringAlignmentCenter);
            fmt.SetAlignment(StringAlignmentFar);
            fmt.SetTrimming(StringTrimmingEllipsisCharacter);
            fmt.SetFormatFlags(StringFormatFlagsNoWrap);
            std::wstring valW=std::get<2>(row)?W(std::get<1>(row)):studio_i18n::tr(W(std::get<1>(row)));
            g.DrawString(valW.c_str(),int(valW.size()),&f,valRect,&fmt,&b);
            iy+=24.f;
        }
    }

    void paintFooter(Graphics& g,float w,float h){
        float fy=h-footerH;
        SolidBrush whiteBrush(colSurface());
        g.FillRectangle(&whiteBrush,0.f,fy,w,footerH);
        Pen divider(colDivider(),1.f);
        g.DrawLine(&divider,0.f,fy+0.5f,w,fy+0.5f);

        float primaryW=std::max(114.f,uiTextWidth(U(actionLabel),12.f)+28.f);
        float cancelW=std::max(84.f,uiTextWidth("取消",12.f)+28.f);
        float textMaxW=std::max(80.f,w-primaryW-cancelW-56.f);
        std::string hint=(w<760.f)
            ?("共 "+std::to_string(filtered.size())+" 项")
            :("共 "+std::to_string(filtered.size())+" 项 · 双击或 Enter 插入 · Esc 取消");
        if(enableTabs){
            auto scope=(!query.empty()?"全库搜索":isFavoritesSelected()?"全部收藏":tabs[activeTab].label);
            hint=U(studio_i18n::tr(W(scope)))+"   ·   "+hint;
        }
        txt(g,hint,RectF(16.f,fy,textMaxW,footerH),12.f,colMuted(),false,false);
    }

    void paint(Graphics& g){
        RECT rc;GetClientRect(hwnd,&rc);
        float w=rc.right/dpi,h=rc.bottom/dpi;
        g.SetPageUnit(UnitPixel);
        g.Clear(colBgGray());
        g.ScaleTransform(dpi,dpi);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);

        // Left rail background fill (behind/around owner-drawn listbox)
        SolidBrush railFill(colBgGray());
        g.FillRectangle(&railFill,0.f,headerH,railW,std::max(0.f,h-headerH-footerH));

        paintGrid(g,h);
        paintInspector(g,w,h);
        paintHeader(g,w);
        paintFooter(g,w,h);
    }

    void paintCategoryItem(DRAWITEMSTRUCT* dis){
        if(!dis||dis->CtlType!=ODT_LISTBOX)return;
        RECT r=dis->rcItem;
        int pw=r.right-r.left,ph=r.bottom-r.top;
        if(pw<=0||ph<=0)return;
        Graphics g(dis->hDC);
        g.SetPageUnit(UnitPixel);
        g.TranslateTransform(float(r.left),float(r.top));
        g.ScaleTransform(dpi,dpi);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
        float w=pw/dpi,h=ph/dpi;
        SolidBrush bg(colBgGray());
        g.FillRectangle(&bg,0.f,0.f,w,h);
        if(dis->itemID==UINT(-1)||dis->itemID>=categoryRows.size())return;
        const auto& row=categoryRows[dis->itemID];
        bool isSel=(dis->itemState&ODS_SELECTED)!=0;
        bool isHot=(int(dis->itemID)==categoryHover);
        if(isSel){
            roundbox(g,RectF(8.f,2.f,w-16.f,h-4.f),6.f,colAccentSoft());
            roundbox(g,RectF(8.f,7.f,3.f,h-14.f),1.5f,colAccent());
        }else if(isHot){
            roundbox(g,RectF(8.f,2.f,w-16.f,h-4.f),6.f,colAccentSoft());
        }
        auto drawLbl=row.raw?rawTxt:txt;
        float textLeft=18.f;
        if(row.kind==CategoryRow::Recent){
            studio_ui_icons::drawClock(g,23.f,h*0.5f,5.6f,isSel?colAccent():colMuted(),1.3f);
            textLeft=36.f;
        }else if(row.kind==CategoryRow::Favorites){
            const Color starFill=isSel?colAccent():Color(255,245,180,12);
            const Color starStroke=isSel?colAccent():colMuted();
            studio_ui_icons::drawStar(g,23.f,h*0.5f,6.0f,isSel,starFill,starStroke,1.3f);
            textLeft=36.f;
            if(dis->itemID+1<categoryRows.size()){
                Pen sep(colDivider(),1.f);
                g.DrawLine(&sep,14.f,h-0.5f,w-14.f,h-0.5f);
            }
        }
        drawLbl(g,row.label,RectF(textLeft,0.f,std::max(30.f,w-textLeft-44.f),h),12.5f,isSel?colAccent():colInk(),isSel,false);
        // Right-aligned real count
        std::wstring cnt=std::to_wstring(row.count);
        Font cf(L"Microsoft YaHei UI",11.5f,isSel?FontStyleBold:FontStyleRegular,UnitPixel);
        SolidBrush cb(isSel?colAccent():colMuted());
        StringFormat fmt;
        fmt.SetLineAlignment(StringAlignmentCenter);
        fmt.SetAlignment(StringAlignmentFar);
        fmt.SetFormatFlags(StringFormatFlagsNoWrap);
        g.DrawString(cnt.c_str(),int(cnt.size()),&cf,RectF(w-53.f,0.f,40.f,h),&fmt,&cb);
    }

    void moveSelection(int delta){
        if(filtered.empty())return;
        int cur=-1;
        for(size_t i=0;i<filtered.size();++i){
            if(filtered[i].tabIndex==selectedTab&&filtered[i].parentIndex==selectedParent()){cur=int(i);break;}
        }
        int next=cur<0?0:std::max(0,std::min(int(filtered.size())-1,cur+delta));
        selectItem(filtered[size_t(next)].tabIndex,filtered[size_t(next)].parentIndex);
        ensureSelectedVisible();
    }

    void accept(){
        if(filtered.empty()||selectedParent()<0)return;
        if(enableTabs&&selectedTab!=initialTab){
            acceptedTab=selectedTab;
            acceptedVariant=selected;
            result=-1;
        }else{
            result=selected;
        }
        DestroyWindow(hwnd);
    }

    static LRESULT CALLBACK editProc(HWND h,UINT m,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR data){
        auto self=(RingLibraryPicker*)data;
        if(m==WM_KEYDOWN){
            if(w==VK_RETURN){self->accept();return 0;}
            if(w==VK_ESCAPE){DestroyWindow(self->hwnd);return 0;}
            if(w==VK_DOWN){self->moveSelection(self->columns);return 0;}
            if(w==VK_UP){self->moveSelection(-self->columns);return 0;}
            if(w==VK_NEXT){self->turnPage(std::max(1,self->rows));return 0;}
            if(w==VK_PRIOR){self->turnPage(-std::max(1,self->rows));return 0;}
        }
        if(m==WM_SETFOCUS||m==WM_KILLFOCUS){
            RECT sr={LONG((self->searchBoxRect.X-2)*self->dpi),LONG((self->searchBoxRect.Y-2)*self->dpi),
                     LONG((self->searchBoxRect.GetRight()+2)*self->dpi),LONG((self->searchBoxRect.GetBottom()+2)*self->dpi)};
            InvalidateRect(self->hwnd,&sr,FALSE);
        }
        return DefSubclassProc(h,m,w,l);
    }

    static LRESULT CALLBACK catProc(HWND h,UINT m,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR data){
        auto self=(RingLibraryPicker*)data;
        if(m==WM_MOUSEMOVE){
            LRESULT hit=SendMessageW(h,LB_ITEMFROMPOINT,0,l);
            int idx=HIWORD(hit)==0?int(LOWORD(hit)):-1;
            if(idx!=self->categoryHover){
                self->categoryHover=idx;
                InvalidateRect(h,nullptr,FALSE);
            }
            TRACKMOUSEEVENT tme={sizeof(tme),TME_LEAVE,h,0};TrackMouseEvent(&tme);
        }else if(m==WM_MOUSELEAVE){
            if(self->categoryHover!=-1){self->categoryHover=-1;InvalidateRect(h,nullptr,FALSE);}
        }
        return DefSubclassProc(h,m,w,l);
    }

    static LRESULT CALLBACK proc(HWND h,UINT m,WPARAM w,LPARAM l){
        auto self=(RingLibraryPicker*)GetWindowLongPtrW(h,GWLP_USERDATA);
        if(m==WM_NCCREATE){self=(RingLibraryPicker*)((CREATESTRUCTW*)l)->lpCreateParams;self->hwnd=h;SetWindowLongPtrW(h,GWLP_USERDATA,(LONG_PTR)self);}
        if(!self)return DefWindowProcW(h,m,w,l);
        if(m==WM_CREATE){
            self->railBrush=CreateSolidBrush(RGB(246,247,250));
            self->editBrush=CreateSolidBrush(RGB(255,255,255));
            self->font=CreateFontW(-int(12*self->dpi),0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Microsoft YaHei UI");
            auto child=[&](const wchar_t* type,const wchar_t* title,DWORD style,int id){
                auto control=studio_i18n::createWindowEx(0,type,title,WS_CHILD|WS_VISIBLE|WS_TABSTOP|style,0,0,10,10,h,(HMENU)UINT_PTR(id),GetModuleHandleW(0),0);
                studio_i18n::sendMessage(control,WM_SETFONT,(WPARAM)self->font,TRUE);
                return control;
            };
            self->search=child(L"EDIT",L"",ES_AUTOHSCROLL,101);
            studio_i18n::sendMessage(self->search,EM_SETCUEBANNER,TRUE,(LPARAM)W(self->model.cue).c_str());
            SetWindowSubclass(self->search,editProc,1,(DWORD_PTR)self);
            self->category=child(L"LISTBOX",L"",LBS_NOTIFY|LBS_OWNERDRAWFIXED|LBS_HASSTRINGS|LBS_NOINTEGRALHEIGHT|WS_VSCROLL,102);
            SetWindowSubclass(self->category,catProc,1,(DWORD_PTR)self);
            self->variant=nullptr;
            self->cancel=child(L"BUTTON",L"取消",BS_PUSHBUTTON,IDCANCEL);
            self->place=child(L"BUTTON",self->actionLabel,BS_DEFPUSHBUTTON,104);
            self->vscroll=CreateWindowExW(0,L"SCROLLBAR",L"",WS_CHILD|SBS_VERT,0,0,10,10,h,(HMENU)UINT_PTR(107),GetModuleHandleW(0),0);
            self->layout();
            self->rebuildCategories();
            if(self->initialFavorites){
                int favRow=self->findCategoryRow(CategoryRow::Favorites);
                if(favRow>=0){
                    self->tabAt(self->activeTab).categoryIndex=favRow;
                    if(self->category){
                        studio_i18n::sendMessage(self->category,LB_SETCURSEL,WPARAM(favRow),0);
                        SendMessageW(self->category,LB_SETTOPINDEX,0,0);
                    }
                }
            }
            self->filter();
            return 0;
        }
        if(m==WM_MEASUREITEM){
            auto* mis=(MEASUREITEMSTRUCT*)l;
            if(mis&&mis->CtlID==102){mis->itemHeight=UINT(std::max(24,int(32*self->dpi)));return TRUE;}
        }
        if(m==WM_DRAWITEM){
            auto* dis=(DRAWITEMSTRUCT*)l;
            if(dis&&dis->CtlID==102){self->paintCategoryItem(dis);return TRUE;}
        }
        if(m==WM_CTLCOLORLISTBOX){
            SetBkColor((HDC)w,RGB(246,247,250));
            return (LRESULT)self->railBrush;
        }
        if(m==WM_CTLCOLOREDIT){
            SetBkColor((HDC)w,RGB(255,255,255));
            SetTextColor((HDC)w,RGB(28,38,54));
            return (LRESULT)self->editBrush;
        }
        if(m==WM_GETMINMAXINFO){
            auto* mmi=(MINMAXINFO*)l;
            mmi->ptMinTrackSize.x=int(680*self->dpi);
            mmi->ptMinTrackSize.y=int(480*self->dpi);
            return 0;
        }
        if(m==WM_SIZE){if(self->search)self->layout();return 0;}
        if(m==WM_DPICHANGED){
            self->dpi=std::max(0.75f,HIWORD(w)/96.f);
            if(self->font)DeleteObject(self->font);
            self->font=CreateFontW(-int(12*self->dpi),0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Microsoft YaHei UI");
            for(HWND ctrl:{self->search,self->category,self->variant,self->place,self->cancel})
                if(ctrl)studio_i18n::sendMessage(ctrl,WM_SETFONT,(WPARAM)self->font,TRUE);
            auto* suggested=(RECT*)l;
            SetWindowPos(h,nullptr,suggested->left,suggested->top,suggested->right-suggested->left,suggested->bottom-suggested->top,SWP_NOZORDER|SWP_NOACTIVATE);
            self->layout();
            return 0;
        }
        if(m==WM_PAINT){
            PAINTSTRUCT ps;HDC dc=BeginPaint(h,&ps);RECT rc;GetClientRect(h,&rc);
            if(rc.right>0&&rc.bottom>0&&self->prepareFrame(dc,rc.right,rc.bottom)){
                {Graphics g(self->frameDC);self->paint(g);}
                auto r=ps.rcPaint;BitBlt(dc,r.left,r.top,r.right-r.left,r.bottom-r.top,self->frameDC,r.left,r.top,SRCCOPY);
            }else if(rc.right>0&&rc.bottom>0){Graphics g(dc);self->paint(g);}
            EndPaint(h,&ps);return 0;
        }
        if(m==WM_ERASEBKGND)return 1;
        if(m==WM_VSCROLL){
            if((HWND)l==self->vscroll){
                SCROLLINFO si={};si.cbSize=sizeof(si);si.fMask=SIF_ALL;
                GetScrollInfo(self->vscroll,SB_CTL,&si);
                int target=self->page;
                switch(LOWORD(w)){
                    case SB_LINEUP:target-=1;break;
                    case SB_LINEDOWN:target+=1;break;
                    case SB_PAGEUP:target-=std::max(1,self->rows);break;
                    case SB_PAGEDOWN:target+=std::max(1,self->rows);break;
                    case SB_TOP:target=0;break;
                    case SB_BOTTOM:target=self->maxScrollRow();break;
                    case SB_THUMBTRACK:case SB_THUMBPOSITION:target=si.nTrackPos;break;
                }
                self->scrollTo(target);
                return 0;
            }
        }
        if(m==WM_COMMAND){
            int id=LOWORD(w),code=HIWORD(w);
            if(id==IDCANCEL){DestroyWindow(h);return 0;}
            if(id==IDOK||id==104){self->accept();return 0;}
            if(id==101&&code==EN_CHANGE)self->filter();
            else if(id==102&&code==LBN_SELCHANGE)self->filter();
            return 0;
        }
        if(m==WM_SETCURSOR){
            if(LOWORD(l)==HTCLIENT){
                POINT pt={};GetCursorPos(&pt);ScreenToClient(h,&pt);
                float x=pt.x/self->dpi,y=pt.y/self->dpi;
                bool hand=(!self->query.empty()&&self->searchClearRect.Contains(x,y))||
                          self->inspectorStarRect.Contains(x,y)||
                          self->favoritesTabRect.Contains(x,y);
                if(!hand)for(const auto& r:self->tabRects)if(r.Contains(x,y)){hand=true;break;}
                if(!hand)for(const auto& r:self->variantSegmentRects)if(r.Contains(x,y)){hand=true;break;}
                if(!hand&&self->gridViewportRect.Contains(x,y)){
                    for(const auto& card:self->cards)
                        if(!card.stableKey.empty()&&card.starRect.Contains(x,y)){hand=true;break;}
                }
                if(hand){SetCursor(LoadCursorW(nullptr,MAKEINTRESOURCEW(32649)));return TRUE;}
            }
        }
        if(m==WM_MOUSEMOVE){
            float x=GET_X_LPARAM(l)/self->dpi,y=GET_Y_LPARAM(l)/self->dpi;
            if(!self->trackingMouse){
                TRACKMOUSEEVENT tme={sizeof(tme),TME_LEAVE,h,0};
                TrackMouseEvent(&tme);self->trackingMouse=true;
            }
            int newTab=-1;
            for(size_t i=0;i<self->tabRects.size();++i)if(self->tabRects[i].Contains(x,y)){newTab=int(i);break;}
            int newCard=-1,newStarCard=-1;
            if(self->gridViewportRect.Contains(x,y)){
                for(size_t i=0;i<self->cards.size();++i){
                    if(self->cards[i].rect.Contains(x,y)){
                        newCard=int(i);
                        if(!self->cards[i].stableKey.empty()&&self->cards[i].starRect.Contains(x,y))newStarCard=int(i);
                        break;
                    }
                }
            }
            int newSeg=-1;
            for(size_t i=0;i<self->variantSegmentRects.size();++i)
                if(self->variantSegmentRects[i].Contains(x,y)){newSeg=int(i);break;}
            bool newClear=!self->query.empty()&&self->searchClearRect.Contains(x,y);
            bool newInspStar=self->inspectorStarRect.Contains(x,y);
            bool newFavTab=self->favoritesTabRect.Contains(x,y);
            if(newTab!=self->hoverTab||newCard!=self->hoverCard||newStarCard!=self->hoverStarCard||
               newSeg!=self->hoverVariantSegment||newClear!=self->hoverClear||
               newInspStar!=self->hoverInspectorStar||newFavTab!=self->hoverFavoritesTab){
                self->hoverTab=newTab;self->hoverCard=newCard;self->hoverStarCard=newStarCard;
                self->hoverVariantSegment=newSeg;self->hoverClear=newClear;
                self->hoverInspectorStar=newInspStar;self->hoverFavoritesTab=newFavTab;
                InvalidateRect(h,nullptr,FALSE);
            }
            return 0;
        }
        if(m==WM_MOUSELEAVE){
            self->trackingMouse=false;
            if(self->hoverTab!=-1||self->hoverCard!=-1||self->hoverStarCard!=-1||
               self->hoverVariantSegment!=-1||self->hoverClear||self->hoverInspectorStar||self->hoverFavoritesTab){
                self->hoverTab=-1;self->hoverCard=-1;self->hoverStarCard=-1;
                self->hoverVariantSegment=-1;self->hoverClear=false;self->hoverInspectorStar=false;self->hoverFavoritesTab=false;
                InvalidateRect(h,nullptr,FALSE);
            }
            return 0;
        }
        if(m==WM_LBUTTONUP||m==WM_LBUTTONDBLCLK){
            float x=GET_X_LPARAM(l)/self->dpi,y=GET_Y_LPARAM(l)/self->dpi;
            if(m==WM_LBUTTONUP&&!self->query.empty()&&self->searchClearRect.Contains(x,y)){
                studio_i18n::setWindowText(self->search,L"");
                SetFocus(self->search);
                return 0;
            }
            if(m==WM_LBUTTONUP){
                if(self->favoritesTabRect.Contains(x,y)){self->selectFavorites();return 0;}
                for(size_t i=0;i<self->tabRects.size();++i){
                    if(self->tabRects[i].Contains(x,y)){self->switchTab(int(i));return 0;}
                }
                for(size_t i=0;i<self->variantSegmentRects.size();++i){
                    if(self->variantSegmentRects[i].Contains(x,y)){self->selectVariantLocal(int(i));return 0;}
                }
                if(self->inspectorStarRect.Contains(x,y)&&self->selectedParent()>=0){
                    const auto& p=self->tabAt(self->selectedTab).model().parents[size_t(self->selectedParent())];
                    self->toggleFavoriteKey(p.stableKey);
                    return 0;
                }
            }
            if(self->gridViewportRect.Contains(x,y)){
                for(const auto& card:self->cards){
                    if(!card.stableKey.empty()&&card.starRect.Contains(x,y)){
                        if(m==WM_LBUTTONUP)self->toggleFavoriteKey(card.stableKey);
                        return 0;
                    }
                    if(card.rect.Contains(x,y)){
                        self->selectItem(card.tabIndex,card.parentIndex);
                        if(m==WM_LBUTTONDBLCLK)self->accept();
                        break;
                    }
                }
            }
            return 0;
        }
        if(m==WM_MOUSEWHEEL){
            if(l!=0&&self->category){
                POINT pt={GET_X_LPARAM(l),GET_Y_LPARAM(l)};
                RECT cr={};GetWindowRect(self->category,&cr);
                if(PtInRect(&cr,pt))return SendMessageW(self->category,m,w,l);
            }
            self->wheelRemainder+=GET_WHEEL_DELTA_WPARAM(w);
            int delta=-self->wheelRemainder/WHEEL_DELTA;
            self->wheelRemainder%=WHEEL_DELTA;
            if(delta!=0)self->turnPage(delta);
            return 0;
        }
        if(m==WM_KEYDOWN){
            if(w==VK_ESCAPE)DestroyWindow(h);
            else if(w==VK_RETURN)self->accept();
            else if(w==VK_LEFT)self->moveSelection(-1);
            else if(w==VK_RIGHT)self->moveSelection(1);
            else if(w==VK_UP)self->moveSelection(-self->columns);
            else if(w==VK_DOWN)self->moveSelection(self->columns);
            else if(w==VK_NEXT||w==VK_PRIOR)self->turnPage((w==VK_NEXT?1:-1)*std::max(1,self->rows));
            return 0;
        }
        if(m==WM_DESTROY){
            self->releaseFrame();
            self->releaseBrushes();
            return 0;
        }
        if(m==WM_CLOSE){DestroyWindow(h);return 0;}
        return DefWindowProcW(h,m,w,l);
    }

    int show(HWND parent,int initial,const std::vector<int>& history){
        owner=GetAncestor(parent,GA_ROOT);
        recent=history;
        result=-1;acceptedTab=-1;acceptedVariant=-1;
        if(tabs.empty()){
            LibraryTab single;
            single.label=model.title;
            single.isCustom=(std::wstring(model.windowClass)==L"MoleculeStudioCustomTemplates");
            single.hasRecent=!history.empty()||std::wstring(model.windowClass)==L"MoleculeStudioRingLibrary"||std::wstring(model.windowClass)==L"MoleculeStudioBioLibrary";
            single.loaded=true;
            single.modelPtr=&model;
            single.recent=history;
            single.selected=model.variants.empty()?0:std::max(0,std::min(initial,int(model.variants.size())-1));
            tabs.push_back(std::move(single));
            initialTab=activeTab=selectedTab=0;
            enableTabs=false;
        }else{
            auto& initTab=tabAt(initialTab);
            initTab.modelPtr=&model;
            initTab.loaded=true;
            if(!history.empty())initTab.recent=history;
            initTab.selected=model.variants.empty()?0:std::max(0,std::min(initial,int(model.variants.size())-1));
            activeTab=selectedTab=initialTab;
        }
        selected=tabAt(activeTab).selected;

        dpi=std::max(0.75f,GetDpiForWindow(owner)/96.f);
        WNDCLASSW wc={};wc.lpfnWndProc=proc;wc.hInstance=GetModuleHandleW(0);wc.hCursor=LoadCursorW(0,MAKEINTRESOURCEW(32512));wc.style=CS_DBLCLKS;wc.lpszClassName=model.windowClass;RegisterClassW(&wc);
        MONITORINFO monitor={sizeof(monitor)};GetMonitorInfoW(MonitorFromWindow(owner,MONITOR_DEFAULTTONEAREST),&monitor);
        float workW=float(monitor.rcWork.right-monitor.rcWork.left);
        float workH=float(monitor.rcWork.bottom-monitor.rcWork.top);
        float availW=(workW-36.f)/dpi,availH=(workH-40.f)/dpi;
        if(availW<680.f||availH<500.f){
            dpi=std::max(0.6f,std::min(dpi,std::min((workW-30.f)/700.f,(workH-36.f)/520.f)));
            availW=(workW-36.f)/dpi;availH=(workH-40.f)/dpi;
        }
        float logicalW=std::min(1120.f,std::max(680.f,availW));
        float logicalH=std::min(700.f,std::max(500.f,availH));
        DWORD style=WS_POPUP|WS_CAPTION|WS_SYSMENU|WS_THICKFRAME|WS_MAXIMIZEBOX|WS_CLIPCHILDREN;
        RECT windowRect={0,0,int(logicalW*dpi),int(logicalH*dpi)};
        AdjustWindowRectEx(&windowRect,style,0,WS_EX_DLGMODALFRAME);
        int width=std::min(int(workW),int(windowRect.right-windowRect.left));
        int height=std::min(int(workH),int(windowRect.bottom-windowRect.top));
        RECT host;GetWindowRect(owner,&host);
        int x=std::max(int(monitor.rcWork.left),std::min(int((host.left+host.right-width)/2),int(monitor.rcWork.right)-width));
        int y=std::max(int(monitor.rcWork.top),std::min(int((host.top+host.bottom-height)/2),int(monitor.rcWork.bottom)-height));
        std::wstring caption=enableTabs?L"结构库":W(model.title+" · 结构库");
        studio_i18n::createWindowEx(WS_EX_DLGMODALFRAME,wc.lpszClassName,caption.c_str(),style,x,y,width,height,owner,0,wc.hInstance,this);
        if(!hwnd){if(font)DeleteObject(font);return -1;}
        EnableWindow(owner,FALSE);ShowWindow(hwnd,SW_SHOW);SetFocus(search);
        MSG msg={};
        while(IsWindow(hwnd)&&GetMessageW(&msg,0,0,0)>0){
            if(!IsDialogMessageW(hwnd,&msg)){TranslateMessage(&msg);DispatchMessageW(&msg);}
        }
        if(msg.message==WM_QUIT)PostQuitMessage(int(msg.wParam));
        EnableWindow(owner,TRUE);SetForegroundWindow(owner);
        if(font){DeleteObject(font);font=nullptr;}
        if(acceptedTab>=0&&chooseTabResult&&chooseTabResult(acceptedTab,acceptedVariant))return -1;
        if(result>=0&&chooseSharedResult&&chooseSharedResult(result))return -1;
        return result;
    }
};
