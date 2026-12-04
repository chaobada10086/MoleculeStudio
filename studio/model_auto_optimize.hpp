    struct OptimizedGeometry {
        std::map<ObjectId,Vec2> offsets;
        std::map<ObjectId,double> depths;
        std::vector<ExtraH> hydrogens;
        std::string error;
    };
    const Document* lastSource=nullptr;
    uint64_t seenRevision=0,seenDocument=0,editVersion=0,runningVersion=0;
    std::string optimizationError;
    ULONGLONG optimizeAfter=0;
    std::future<OptimizedGeometry> optimization;
    std::shared_ptr<std::atomic<bool>> stopOptimization;
    static const wchar_t* largeOptimizationNotice(){return L"分子超过 100 个原子，力场优化可能需要较长时间。";}
    std::shared_ptr<std::atomic<bool>> largeOptimization;
    bool showingLargeOptimization=false;
    void cancelOptimization(){
        if(showingLargeOptimization&&hwnd)InvalidateRect(hwnd,nullptr,FALSE);
        showingLargeOptimization=false;
        largeOptimization.reset();
        pendingAtoms.clear();++editVersion;optimizeAfter=0;
        if(stopOptimization)stopOptimization->store(true);
    }
    void scheduleOptimization(){
        auto pending=std::move(pendingAtoms);cancelOptimization();pendingAtoms.swap(pending);optimizationError.clear();
        if(!hwnd||!doc->stats().aliveAtoms)return;
        optimizeAfter=GetTickCount64()+220;
        SetTimer(hwnd,3,50,nullptr);
    }
    static OptimizedGeometry optimizeSnapshot(Document base,Document model,const std::set<ObjectId>& scope,const std::atomic<bool>* cancel,std::atomic<bool>& large){
        OptimizedGeometry result;
        std::map<ObjectId,size_t> indices;
        std::vector<ObjectId> ids;
        std::ostringstream input;input.precision(15);
        auto includes=[&](ObjectId id){return scope.empty()||scope.count(id);};
        size_t bonds=0;for(auto& b:model.bonds().records())if(b.isAlive()&&includes(b.beginAtom))++bonds;
        input<<(scope.empty()?model.stats().aliveAtoms:scope.size())<<' '<<bonds<<'\n'<<model.defaultBondLength()<<'\n';
        Box bounds;
        for(auto& atom:model.atoms().records())if(atom.isAlive()&&includes(atom.id)){
            if(ids.empty())bounds=Box(atom.position,atom.position);
            bounds.add(atom.position);indices[atom.id]=ids.size();ids.push_back(atom.id);
            input<<atom.element<<' '<<int(atom.semantics.charge)<<' '<<atom.semantics.isotope<<' '<<int(atom.semantics.implicitHydrogens)<<' '<<atom.position.x<<' '<<atom.position.y;
            if(auto depth=model.extensions(ObjectRef(ObjectKind::Atom,atom.id)).findValue("studio.atom.z"))input<<' '<<*depth;
            input<<'\n';
        }
        for(auto& bond:model.bonds().records())if(bond.isAlive()&&includes(bond.beginAtom)){
            int order=bond.order==BondOrder::Aromatic?4:bond.order==BondOrder::Triple?3:bond.order==BondOrder::Double?2:bond.order==BondOrder::Single?1:0;
            if(!order){result.error="查询键无法进行力场优化";return result;}
            int stereo=bond.display==BondDisplay::Wedge?1:bond.display==BondDisplay::WedgeHash?2:0;
            input<<indices.at(bond.beginAtom)<<' '<<indices.at(bond.endAtom)<<' '<<order<<' '<<stereo<<'\n';
        }
        input<<"MODEL_UNITS\n";
        std::string output;
        if(!chemservice::run(nullptr,input.str(),"text/plain","text/plain","conformer3d",&output,cancel,[&large](){large.store(true);})){result.error=output;return result;}
        std::istringstream stream(output);std::string tag;size_t count=0;
        if(!(stream>>tag>>count)||tag!="OK"||count!=ids.size()){result.error="构象原子映射无效";return result;}
        Vec2 center=(bounds.min+bounds.max)*.5;
        for(auto id:ids){
            double x,y,z;
            if(!(stream>>x>>y>>z)||!std::isfinite(x)||!std::isfinite(y)||!std::isfinite(z)){result.error="构象坐标无效";return result;}
            Vec2 position=center+Vec2(x,y);
            result.offsets[id]=position-base.atoms().alive(id)->position;result.depths[id]=z;
            setSnapshotPosition(model,id,position,z);
        }
        std::ostringstream xml;auto saved=persistence::writeCdxml(model,xml);
        if(!saved.ok()){result.error=saved.message;return result;}
        if(!chemservice::run(nullptr,xml.str(),"text/xml","text/plain","export3d;hydrogens",&output,cancel)){result.error=output;return result;}
        result.hydrogens=parseHydrogens(model,output);return result;
    }
    void advanceOptimization(){
        updateGroups();if(geoDrag)return;
        if(optimization.valid()){
            if(!showingLargeOptimization&&largeOptimization&&largeOptimization->load()){
                showingLargeOptimization=true;InvalidateRect(hwnd,nullptr,FALSE);
            }
            if(optimization.wait_for(std::chrono::milliseconds(0))!=std::future_status::ready)return;
            showingLargeOptimization=false;
            OptimizedGeometry result;
            try{result=optimization.get();}catch(const std::exception& e){result.error=e.what();}
            if(runningVersion==editVersion){
                if(result.error.empty()){
                    for(auto& item:result.offsets){offsets[item.first]=item.second;depth[item.first]=result.depths.at(item.first);}
                    pendingAtoms.clear();changed();
                    if(hydrogens)extra.swap(result.hydrogens);
                    locked=false;if(editor)updateGeo();
                }else optimizationError="自动优化未完成 · "+result.error;
                InvalidateRect(hwnd,nullptr,FALSE);
            }
        }
        if(!optimizeAfter){KillTimer(hwnd,3);return;}
        if(GetTickCount64()<optimizeAfter||GetCapture())return;
        optimizeAfter=0;runningVersion=editVersion;
        auto stop=std::make_shared<std::atomic<bool>>(false);stopOptimization=stop;
        auto large=std::make_shared<std::atomic<bool>>(false);largeOptimization=large;
        Document base=*doc,model=modelDocument();
        optimization=std::async(std::launch::async,[base=std::move(base),model=std::move(model),scope=pendingAtoms,stop,large]()mutable{
            return optimizeSnapshot(std::move(base),std::move(model),scope,stop.get(),*large);
        });
    }
