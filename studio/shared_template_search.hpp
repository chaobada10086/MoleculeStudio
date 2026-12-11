#pragma once
void App::shareTemplateSearch(RingLibraryPicker& picker,int origin,bool openFavorites){
    picker.enableTabs=true;
    picker.initialTab=(origin==0)?0:(origin==1)?1:(origin==2||origin==3)?2:(origin==5)?3:4;
    picker.initialFavorites=openFavorites;
    picker.model.cue="搜索全部模板库：环、生物分子、试剂、药物分子、自定义模板";

    auto reagentIndices=std::make_shared<std::vector<int>>();
    auto customEntries=std::make_shared<std::vector<custom_templates::Entry>>();

    picker.tabs.clear();
    picker.tabs.resize(5);

    // Tab 0: Rings
    {
        auto& t=picker.tabs[0];
        t.label="更多环";
        t.hasRecent=true;
        if(origin!=0){
            t.loader=[this](RingLibraryPicker::LibraryTab& tab){
                loadRingPreferences();
                tab.ownedModel=ringLibraryModel();
                tab.recent=ringRecent;
                tab.selected=ringVariant;
            };
        }
    }
    // Tab 1: Biomolecules
    {
        auto& t=picker.tabs[1];
        t.label="生物分子";
        t.hasRecent=true;
        if(origin!=1){
            t.loader=[this](RingLibraryPicker::LibraryTab& tab){
                loadBioPreferences();
                tab.ownedModel=bioLibraryModel();
                tab.recent.clear();
                tab.selected=0;
                for(size_t i=0;i<tab.ownedModel.variants.size();++i){
                    int src=tab.ownedModel.variants[i].sourceIndex;
                    if(src==bioIndex)tab.selected=int(i);
                    if(std::find(bioRecent.begin(),bioRecent.end(),src)!=bioRecent.end())tab.recent.push_back(int(i));
                }
            };
        }
    }
    // Tab 2: Reagents (Inorganic + Organic with real scope filters)
    {
        auto& t=picker.tabs[2];
        t.label="常见试剂";
        t.hasReagentScopes=true;
        if(origin==2||origin==3){
            t.reagentInorganic=picker.reagentInorganic;
            t.defaultCategory=(origin==2)?"常见无机试剂":"常见有机合成试剂";
        }else{
            t.loader=[reagentIndices](RingLibraryPicker::LibraryTab& tab){
                tab.ownedModel=allReagentsModel(reagentIndices.get(),&tab.reagentInorganic);
                tab.selected=0;
            };
        }
    }
    // Tab 3: Drug Molecules (offline ChEMBL small-molecule drug library)
    {
        auto& t=picker.tabs[3];
        t.label="药物分子";
        if(origin!=5){
            t.loader=[](RingLibraryPicker::LibraryTab& tab){
                tab.ownedModel=drug_library::libraryModel();
                tab.selected=0;
            };
        }
    }
    // Tab 4: Custom Templates
    {
        auto& t=picker.tabs[4];
        t.label="我的模板";
        t.isCustom=true;
        if(origin!=4){
            t.loader=[customEntries](RingLibraryPicker::LibraryTab& tab){
                *customEntries=custom_templates::entries();
                tab.ownedModel=custom_templates::modelFor(*customEntries);
                tab.selected=0;
            };
        }
    }

    picker.chooseTabResult=[this,&picker,reagentIndices,customEntries](int tabIndex,int variantIndex){
        try{
            if(bioPlacing)cancelBioPlacement();
            s.cancel();
            patternPlacing=ringPlacing=radicalPlacing=false;
            customPlacement=reagentPlacing=false;
            if(tabIndex==0){
                loadRingPreferences();
                ringVariant=variantIndex;
                beginRingPlacement();
                return true;
            }
            if(tabIndex==1){
                const auto& m=picker.tabAt(1).model();
                const auto& v=m.variants.at(size_t(variantIndex));
                bioSource=m.load(variantIndex);
                bioPlacing=true;
                customPlacement=(v.sugarIndex>=0);
                if(customPlacement){
                    customPlacementName=m.parents[size_t(v.parent)].title+" · 费歇尔投影";
                    status=customPlacementName+"：点击画布放置，Esc 取消";
                }else{
                    bioIndex=v.sourceIndex;
                    status=bioComponents().at(size_t(bioIndex)).title+"：点击画布放置，Esc 取消";
                }
                SetFocus(canvas);updateCanvasCursor();invalidate();
                return true;
            }
            if(tabIndex==2){
                reagentIndex=reagentIndices->at(size_t(variantIndex));
                bioSource=readReagentTemplate(reagentIndex);
                bioPlacing=true;reagentPlacing=true;
                status=std::string(reagentEntries().at(size_t(reagentIndex)).title)+"：点击画布放置，Esc 取消";
                SetFocus(canvas);updateCanvasCursor();invalidate();
                return true;
            }
            if(tabIndex==3){
                const auto& entry=drug_library::entries().at(size_t(variantIndex));
                bioSource=drug_library::loadSession(size_t(variantIndex));
                customPlacementName=entry.title;
                customPlacement=true;bioPlacing=true;
                status=customPlacementName+"：点击画布放置，Esc 取消";
                SetFocus(canvas);updateCanvasCursor();invalidate();
                return true;
            }
            if(tabIndex==4){
                const auto& entry=customEntries->at(size_t(variantIndex));
                bioSource=custom_templates::read(entry.path);
                customPlacementName=entry.name;
                customPlacement=true;bioPlacing=true;
                status=customPlacementName+"：点击画布放置，Esc 取消";
                SetFocus(canvas);updateCanvasCursor();invalidate();
                return true;
            }
        }catch(const std::exception& error){status=error.what();invalidate();}
        return true;
    };
}

void App::drugMenu(){
    if(textEditor.active&&!finishText(true))return;
    if(bioPlacing)cancelBioPlacement();
    RingLibraryPicker picker;
    picker.model=drug_library::libraryModel();
    shareTemplateSearch(picker,5);
    const int chosen=picker.show(h,0,{});
    if(chosen<0)return;
    try{
        const auto& entry=drug_library::entries().at(size_t(chosen));
        bioSource=drug_library::loadSession(size_t(chosen));
        s.cancel();
        patternPlacing=ringPlacing=radicalPlacing=false;
        reagentPlacing=false;
        bioPlacing=true;
        customPlacement=true;
        customPlacementName=entry.title;
        status=entry.title+"：点击画布放置，Esc 取消";
        SetFocus(canvas);
        updateCanvasCursor();
        invalidate();
    }catch(const std::exception& e){
        status=e.what();
        invalidate();
    }
}
