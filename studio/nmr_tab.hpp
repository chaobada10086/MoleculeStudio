#pragma once
void App::openNmrTab(const std::string& snapshot){
    if(!host){NmrDialog::show(h,"",nullptr,snapshot,nullptr,true);return;}
    const std::string sourceName=fileName;host->newTab();if(host->active<0)return;App* page=host->tabs[host->active];
    page->nmrPage.reset(new NmrDialog());auto& dialog=*page->nmrPage;dialog.source=snapshot;dialog.owner=page->h;dialog.compoundName=sourceName;
    dialog.asyncPredictor=[snapshot](const std::string& action,std::string* result,const std::atomic<bool>* cancel){return chemservice::run(nullptr,snapshot,"text/xml","text/x-moleculestudio-nmr",action,result,cancel);};
    dialog.openCorrelationTab=[page,snapshot,sourceName](const std::string& experiment,const std::string& solvent){
        const double mhz=page->nmrPage?page->nmrPage->protonMHz:400.0;
        page->openNmr2dTab(snapshot,experiment,solvent,sourceName);
        if(page->host&&page->host->active>=0){
            App* created=page->host->tabs[page->host->active];
            if(created&&created->nmr2dPage)created->nmr2dPage->protonMHz=mhz;
        }
    };
    dialog.closePage=[page](){if(page->host)page->host->closeTab(page);};
    page->fileName="核磁预测 · "+(sourceName.empty()?"未命名结构":sourceName);page->nmrChild=dialog.createEmbedded(page->h);
    if(!page->nmrChild){page->nmrPage.reset();page->host->closeTab(page);throw std::runtime_error("无法创建核磁预测标签页");}
    page->invalidate();page->layout();SetFocus(page->nmrChild);
}

void App::openNmr2dTab(const std::string& snapshot,const std::string& experiment,const std::string& solvent,const std::string& sourceName){
    const std::string resolvedName=sourceName.empty()?fileName:sourceName;
    if(!host){Nmr2dDialog::show(h,snapshot,experiment,solvent,resolvedName);return;}
    host->newTab();if(host->active<0)return;App* page=host->tabs[host->active];
    page->nmr2dPage.reset(new Nmr2dDialog());auto& dialog=*page->nmr2dPage;
    dialog.source=snapshot;dialog.experiment=experiment;dialog.solvent=solvent.empty()?"cdcl3":solvent;
    dialog.owner=page->h;dialog.compoundName=resolvedName;
    dialog.asyncPredictor=[snapshot](const std::string& action,std::string* result,const std::atomic<bool>* cancel){
        return chemservice::run(nullptr,snapshot,"text/xml","text/x-moleculestudio-nmr2d",action,result,cancel);
    };
    dialog.closePage=[page](){if(page->host)page->host->closeTab(page);};
    page->fileName=experiment+" · "+(resolvedName.empty()?"未命名结构":resolvedName);
    page->nmrChild=dialog.createEmbedded(page->h);
    if(!page->nmrChild){page->nmr2dPage.reset();page->host->closeTab(page);throw std::runtime_error("无法创建二维核磁标签页");}
    page->invalidate();page->layout();SetFocus(page->nmrChild);
}

void App::openModelTab(){
        if(!host||s.selected.empty()){status="请先选择需要建模的结构";return;}
        auto refs=chemicalScope();
        if(refs.empty()){status="请先选择需要建模的结构";return;}
        host->newTab();auto page=host->tabs[host->active];
        auto e=studioio::appendChemical(s.doc,page->s.doc,refs,&page->s.selected);
        if(!e.ok()){host->closeTab(page);error(e);return;}
        page->fileName="3D · "+(fileName.empty()?std::string("未命名结构"):fileName);
        const auto prefs=apppaths::dataFile(L"interface.ini");
        int answer=GetPrivateProfileIntW(L"Model3D",L"OptimizeOnOpen",0,prefs.c_str());
        if(!answer){
            TASKDIALOGCONFIG dialog={};dialog.cbSize=sizeof(dialog);dialog.hwndParent=page->h;
            dialog.dwFlags=TDF_POSITION_RELATIVE_TO_WINDOW;dialog.dwCommonButtons=TDCBF_YES_BUTTON|TDCBF_NO_BUTTON;dialog.pszWindowTitle=L"3D 建模";
            dialog.pszMainInstruction=L"立即使用力场优化所选结构？";dialog.pszVerificationText=L"以后不再询问";
            BOOL remember=FALSE;
            auto lib=GetModuleHandleW(L"comctl32.dll");
            using Prompt=HRESULT(WINAPI*)(const TASKDIALOGCONFIG*,int*,int*,BOOL*);
            auto title=studio_i18n::tr(dialog.pszWindowTitle),question=studio_i18n::tr(dialog.pszMainInstruction),rememberText=studio_i18n::tr(dialog.pszVerificationText);
            dialog.pszWindowTitle=title.c_str();dialog.pszMainInstruction=question.c_str();dialog.pszVerificationText=rememberText.c_str();
            auto prompt=lib?(Prompt)GetProcAddress(lib,"TaskDialogIndirect"):nullptr;
            if(!prompt||FAILED(prompt(&dialog,&answer,nullptr,&remember)))answer=studio_i18n::messageBox(page->h,dialog.pszMainInstruction,dialog.pszWindowTitle,MB_YESNO);
            if(remember)WritePrivateProfileStringW(L"Model3D",L"OptimizeOnOpen",std::to_wstring(answer).c_str(),prefs.c_str());
        }
        page->setupModel();
        page->runModelConformer(answer==IDYES);
        page->invalidate();return;
    }

void App::setupModel(){auto page=this;
        page->chemistryQuick={Button("modelView","显示 / 隐藏 2D","","@modelView"),Button("modelGeometry","结构编辑","","@modelGeometry"),Button("hydrogens","显示 / 隐藏氢","","@modelH"),Button("modelPng","导出高清 PNG","","@modelPng"),Button("project3d","3D Cleanup","","@modelProject"),Button("modelOptimize","力场优化","","@modelOptimize"),Button("modelImport","导入模型","","@open"),Button("modelExport","模型另存为","","@modelExport")};
        page->groups.erase(std::remove_if(page->groups.begin(),page->groups.end(),[](const Group& group){return group.name!="选择与编辑"&&group.name!="化学键"&&group.name!="环与碳链";}),page->groups.end());
        for(auto& group:page->groups)group.items.erase(std::remove_if(group.items.begin(),group.items.end(),[](const Button& b){return b.cmd=="@clean3d";}),group.items.end());
        page->groups.front().items.emplace_back("modelText","文字","text","chooseEdittingTool_Text");
        Group navigation{"三维视图",ModelPanel::viewTools(),{}};
        page->groups.insert(page->groups.begin(),navigation);
        page->textGroups={
            Group{"结构编辑",{Button("modelSingle","拖动单个原子","modelAtom","@modelSingle"),Button("modelChain","拖动链段","modelBranch","@modelChain"),ModelPanel::viewTools().back()},{}},
            Group{"几何参数",{Button("geoLength","键长","modelLength","@modelNumeric",0),Button("geoAngle","键角","modelAngle","@modelNumeric",1),
                Button("geoTorsion","二面角","modelTorsion","@modelNumeric",2),Button("geoMol","分子","modelMolecule","@modelNumeric",3),Button("geoAtom","原子","modelAtom","@modelNumeric",4)},{}},
            Group{"几何编辑",{Button("geoApply","应用","modelApply","@modelGeoAction",105),Button("geoClear","重新选点","modelClear","@modelGeoAction",107),
                Button("geoFinish","完成","modelFinish","@modelGeoAction",IDCANCEL),Button("geoUndo","撤销","undo","@modelGeoAction",109),Button("geoRedo","重做","redo","@modelGeoAction",110)},{}}
        };
        page->ribbonTabs[4].label="3D 设置";
        page->ribbonTabs[2].label="结构编辑";
        page->ribbonTabs[1].label="材质与灯光";
        auto& panel=page->modelPanel;
        panel.geoToolsChanged=[page](){
            for(auto& group:page->textGroups)for(auto& b:group.items)if(b.cmd=="@modelGeoAction")b.enabled=page->modelPanel.geoAvailable(b.arg);
            if(page->h)InvalidateRect(page->h,nullptr,FALSE);
        };
        panel.geoToolsChanged();
        panel.viewCommand=[page](const Button& b){page->execute(b);};
        panel.exitMove=[page](){page->execute(Button("modelRotate","旋转","","@modelRotate"));};
        auto canvasPoint=[page](POINT pt){
            auto& m=page->modelPanel;double best=1e100;ObjectId target=kInvalidObjectId;
            for(auto& hit:m.hits){double d=std::hypot(pt.x-hit.second.screen.x,pt.y-hit.second.screen.y);
                if(d<best){target=hit.first;best=d;}}
            auto front=m.atomAt(pt);if(front!=kInvalidObjectId){target=front;best=0;}
            if(target==kInvalidObjectId)return Vec2(pt.x,pt.y);
            auto p=m.doc->atoms().alive(target)->position;auto hit=m.hits.at(target);
            if(best>std::max(9.,hit.rad)){
                auto delta=m.fromScreen({pt.x-hit.screen.x,pt.y-hit.screen.y,0})*(m.units()/m.pixelScale);p=p+Vec2(delta.x,-delta.y);}
            return page->s.view().toDevice(p);
        };
        panel.drawingTool=[page](){auto& cmd=page->s.entries[page->s.activeIndex].command;return cmd!="chooseSelectionTool_Marquee"||page->elements.active!=0;};
        auto editableGraph=[page](){
            auto& m=page->modelPanel;if(!m.expandedModel)return true;
            auto graph=*m.doc;
            auto result=page->s.submit(Command("展开结构以编辑",kInvalidateStructure|kInvalidateGeometry,[graph](CommandContext& c){
                c.document=graph;return CommandResult::success();}),"展开结构以编辑");
            if(!result.ok()){page->error(result);return false;}
            m.updateGroups();page->s.selected.clear();return true;
        };
        panel.drawGesture=[page,canvasPoint,editableGraph](POINT a,POINT b){
            auto at=canvasPoint(a),end=canvasPoint(b);if(!editableGraph())return;
            SendMessageW(page->canvas,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(int(at.x),int(at.y)));
            SendMessageW(page->canvas,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(int(end.x),int(end.y)));
            SendMessageW(page->canvas,WM_LBUTTONUP,0,MAKELPARAM(int(end.x),int(end.y)));
            if(page->textEditor.active)page->textEditor.setAlternateView(page->modelPanel.hwnd,b);else SetFocus(page->modelPanel.hwnd);page->invalidate();
        };
        panel.editKey=[page,canvasPoint,editableGraph](UINT msg,WPARAM key,LPARAM flags){
            auto& m=page->modelPanel;auto pos=canvasPoint(m.cursor);auto selection=m.moving;
            if(msg==WM_KEYDOWN&&(key==VK_DELETE||(key>='A'&&key<='Z'&&GetKeyState(VK_CONTROL)>=0))&&!editableGraph())return;
            SendMessageW(page->canvas,WM_MOUSEMOVE,0,MAKELPARAM(int(pos.x),int(pos.y)));
            if(m.interaction=="modelBox"){
                page->s.selected.clear();
                if(selection.empty()&&(key==VK_DELETE||key=='C'))return;
                if(m.expandedModel&&!editableGraph())return;
                for(auto id:selection)if(page->s.doc.atoms().alive(id))page->s.selected.emplace_back(ObjectKind::Atom,id);
                for(const auto& b:page->s.doc.bonds().records())if(b.isAlive()&&selection.count(b.beginAtom)&&selection.count(b.endAtom))page->s.selected.emplace_back(ObjectKind::Bond,b.id);
            }
            SendMessageW(page->canvas,msg,key,flags);page->textEditor.setAlternateView(m.hwnd,m.cursor);page->invalidate();
        };
        page->modelPanel.dirty3D=&page->s.dirty;page->modelPanel.create(page->h,page->s.doc);page->layout();page->s.refresh();page->s.fit();page->s.dirty=true;
}
