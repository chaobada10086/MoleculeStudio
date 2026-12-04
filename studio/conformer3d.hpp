#ifndef STUDIO_CONFORMER3D_HPP
#define STUDIO_CONFORMER3D_HPP
// Record local geometry relative to each bonded neighbour so translating an
// intact molecule does not count as editing its conformation.
static std::string conformerAtomState(const Document& doc,const AtomRecord& atom){
    std::ostringstream out;const auto& a=atom.semantics;
    out<<atom.element<<' '<<int(a.charge)<<' '<<a.isotope<<' '<<int(a.implicitHydrogens)
       <<' '<<int(a.radical)<<' '<<int(a.nodeType)<<' '<<a.aromatic;
    for(auto id:doc.incidentBonds(atom.id)){
        const auto& b=*doc.bonds().alive(id);
        auto other=b.beginAtom==atom.id?b.endAtom:b.beginAtom;
        auto delta=doc.atoms().alive(other)->position-atom.position;
        out<<';'<<id<<' '<<other<<' '<<(b.beginAtom==atom.id)<<' '<<int(b.order)<<' '<<int(b.display)
           <<' '<<int(b.stereo)<<' '<<std::llround(delta.x*10000)<<' '<<std::llround(delta.y*10000);
    }
    return out.str();
}
void App::checkEdited3D(ObjectId target,bool reset){
    if(checking3D||modelPanel.hwnd)return;
    const Document& doc=s.doc;
    if(doc.id()!=tracked3DDocument)reset=true;
    if(!reset&&!deferred3D&&tracked3DRevision==doc.revision())return;
    checking3D=true;
    struct Guard{bool& flag;~Guard(){flag=false;}} guard{checking3D};
    deferred3D=false;
    std::set<ObjectId> visited;
    std::map<ObjectId,std::string> next;
    auto tracked=[&](ObjectId id){
        const auto& bag=doc.extensions(ObjectRef(ObjectKind::Atom,id));
        if(bag.findValue("studio.atom.auto3d")||(!reset&&tracked3DAtoms.count(id)))return true;
        // Older cleanup results have depth and perspective bonds, but no explicit marker.
        if(bag.findValue("studio.atom.z")||bag.findValue("pst.attr.MoleculeStudioDisplayZ"))for(auto bid:doc.incidentBonds(id))
            if(doc.extensions(ObjectRef(ObjectKind::Bond,bid)).findValue("pst.attr.ShowPerspective"))return true;
        return false;
    };
    std::vector<ObjectId> seeds;
    for(const auto& a:doc.atoms().records())if(a.isAlive()&&tracked(a.id))seeds.push_back(a.id);
    for(auto seedId:seeds){
        if(visited.count(seedId))continue;
        std::vector<ObjectId> atoms{seedId};visited.insert(seedId);
        std::vector<ObjectRef> refs;bool containsTarget=false,changed=false;
        for(size_t i=0;i<atoms.size();++i){
            auto id=atoms[i];ObjectRef ref(ObjectKind::Atom,id);refs.push_back(ref);
            containsTarget|=id==target;
            auto old=tracked3DAtoms.find(id);
            auto state=conformerAtomState(doc,*doc.atoms().alive(id));
            changed|=old!=tracked3DAtoms.end()&&old->second!=state;
            next[id]=std::move(state);
            for(auto bid:doc.incidentBonds(id)){
                auto b=doc.bonds().alive(bid);auto other=id==b->beginAtom?b->endAtom:b->beginAtom;
                if(id==b->beginAtom)refs.emplace_back(ObjectKind::Bond,bid);
                if(visited.insert(other).second)atoms.push_back(other);
            }
        }
        if(reset||!changed)continue;
        if(containsTarget){
            deferred3D=true;
            for(auto id:atoms){auto old=tracked3DAtoms.find(id);if(old!=tracked3DAtoms.end())next[id]=old->second;}
        }else{
            if(!conformer3D(&refs)){
                for(auto id:atoms)if(tracked3DAtoms.count(id))next[id]=tracked3DAtoms.at(id);
                status="3D 未更新，可重新执行三维整理 · "+status;
                continue;
            }
            for(auto id:atoms)next[id]=conformerAtomState(doc,*doc.atoms().alive(id));
        }
    }
    tracked3DAtoms.swap(next);tracked3DRevision=doc.revision();tracked3DDocument=doc.id();
}
bool App::conformer3D(const std::vector<ObjectRef>* automatic,bool optimize,bool showProgress){
    auto refs=automatic?*automatic:chemicalScope();std::vector<ObjectId> atoms,bondIds;std::map<ObjectId,int> index;Box bounds;
    if(modelPanel.hwnd){modelPanel.updateGroups();modelPanel.cancelOptimization();}
    Document& inputDoc=modelPanel.hwnd?*modelPanel.doc:s.doc;
    if(modelPanel.expandedModel){
        refs.clear();
        for(auto& a:inputDoc.atoms().records())if(a.isAlive())refs.push_back(ObjectRef(ObjectKind::Atom,a.id));
        for(auto& b:inputDoc.bonds().records())if(b.isAlive())refs.push_back(ObjectRef(ObjectKind::Bond,b.id));
    }
    for(auto r:refs)if(r.kind==ObjectKind::Atom){
        auto a=inputDoc.atoms().get(r.id);
        if(a->semantics.nodeType!=uint8_t(NodeType::Element)){status="请先展开缩写或移除查询通配符，再进行三维整理";return false;}
        if(atoms.empty())bounds=Box(a->position,a->position);
        index[r.id]=int(atoms.size());atoms.push_back(r.id);bounds.add(a->position);
    }
    if(atoms.empty()||atoms.size()>1000){status="三维整理需要选中 1–1000 个原子";return false;}
    for(auto r:refs)if(r.kind==ObjectKind::Bond)bondIds.push_back(r.id);
    std::ostringstream input;input.precision(15);input<<atoms.size()<<' '<<bondIds.size()<<'\n'<<inputDoc.defaultBondLength()<<'\n';
    for(auto id:atoms){auto a=inputDoc.atoms().get(id);input<<a->element<<' '<<int(a->semantics.charge)<<' '<<a->semantics.isotope<<' '<<int(a->semantics.implicitHydrogens);auto position=a->position;
        if(modelPanel.hwnd&&modelPanel.offsets.count(id)){position=position+modelPanel.offsets.at(id);input<<' '<<position.x<<' '<<position.y<<' '<<modelPanel.depth.at(id);}
        else{input<<' '<<position.x<<' '<<position.y;auto z=inputDoc.extensions(ObjectRef(ObjectKind::Atom,id)).findValue("studio.atom.z");if(z)input<<' '<<*z;}input<<'\n';}
    for(auto id:bondIds){
        auto b=inputDoc.bonds().get(id);
        if(b->order!=BondOrder::Single&&b->order!=BondOrder::Double&&b->order!=BondOrder::Triple&&b->order!=BondOrder::Aromatic){status="三维整理不支持未指定键级的查询键";return false;}
        int order=b->order==BondOrder::Double?2:b->order==BondOrder::Triple?3:b->order==BondOrder::Aromatic?4:1;
        int wedge=b->display==BondDisplay::Wedge?1:b->display==BondDisplay::WedgeHash?2:0;
        input<<index[b->beginAtom]<<' '<<index[b->endAtom]<<' '<<order<<' '<<wedge<<'\n';
    }
    if(modelPanel.hwnd)input<<"MODEL_UNITS\n";
    if(!optimize)input<<"EMBED_ONLY\n";
    std::string output;status="正在生成三维构象…（RDKit）";invalidate(false);UpdateWindow(h);
    HWND progress=nullptr;
    auto showNotice=[&](const wchar_t* message){
        auto label=studio_i18n::tr(message);
        if(progress)SetWindowTextW(progress,label.c_str());
        else{
            RECT area;GetClientRect(h,&area);
            int w=std::min(int(480*scale),int(area.right)),height=int(64*scale);
            progress=CreateWindowExW(WS_EX_CLIENTEDGE,L"STATIC",label.c_str(),WS_CHILD|WS_VISIBLE|SS_CENTER,
                (area.right-w)/2,(area.bottom-height)/2,w,height,h,nullptr,GetModuleHandleW(nullptr),nullptr);
        }
        if(progress){SetWindowPos(progress,HWND_TOP,0,0,0,0,SWP_NOSIZE|SWP_NOMOVE|SWP_NOACTIVATE);UpdateWindow(progress);}
    };
    if(showProgress)showNotice(L"正在生成三维构象…");
    bool okResult=chemservice::run(h,input.str(),"text/plain","text/plain","conformer3d",&output,nullptr,
        [&](){showNotice(ModelPanel::largeOptimizationNotice());});
    if(progress)DestroyWindow(progress);
    if(!okResult){status=output;return false;}
    std::istringstream result(output);std::string ok;size_t n;result>>ok>>n;
    if(ok!="OK"||n!=atoms.size()){status="三维整理返回了无效的原子映射";return false;}
    Vec2 center=(bounds.min+bounds.max)*.5;std::vector<Vec2> positions;std::vector<double> depths;
    for(size_t i=0;i<n;i++){double x,y,z;if(!(result>>x>>y>>z)||!std::isfinite(x)||!std::isfinite(y)||!std::isfinite(z)){status="三维整理返回了无效坐标";return false;}positions.push_back(center+Vec2(x,y));depths.push_back(z);}
    struct BondUpdate{ObjectId id,a,b;int display;};std::vector<BondUpdate> updates;size_t count=0;
    if(!(result>>ok>>count)||ok!="BONDS"||count!=bondIds.size()){status="三维整理返回了无效的立体键映射";return false;}
    for(size_t i=0;i<count;i++){
        size_t row,a,b;int code;if(!(result>>row>>a>>b>>code)||row!=i||a>=atoms.size()||b>=atoms.size()||code< -1||code>2){status="三维整理返回了无效的立体键";return false;}
        auto old=inputDoc.bonds().get(bondIds[i]);if(!((old->beginAtom==atoms[a]&&old->endAtom==atoms[b])||(old->beginAtom==atoms[b]&&old->endAtom==atoms[a]))){status="三维整理改变了连接关系，已保留原结构";return false;}
        if(code>=0)updates.push_back({bondIds[i],atoms[a],atoms[b],code});
    }
    if(modelPanel.hwnd){
        modelPanel.checkpoint();modelPanel.optimizationError.clear();
        for(size_t i=0;i<atoms.size();++i){
            modelPanel.offsets[atoms[i]]=positions[i]-inputDoc.atoms().alive(atoms[i])->position;
            modelPanel.depth[atoms[i]]=depths[i];
        }
        if(modelPanel.hydrogens){modelPanel.hydrogens=false;modelPanel.toggleH();}
        modelPanel.updateGeo();s.dirty=true;status="已更新右侧三维构象";invalidate();return true;
    }
    auto applied=s.submit(Command("三维构象整理",kInvalidateGeometry|kInvalidateStructure,[atoms,bondIds,positions,depths,updates](CommandContext& c){
        for(auto id:atoms){auto& bag=c.document.extensions(ObjectRef(ObjectKind::Atom,id));bag.erase("studio.atom.z");bag.erase("pst.attr.MoleculeStudioDisplayZ");bag.erase("pst.attr.xyz");}
        for(size_t i=0;i<atoms.size();i++){auto e=c.document.setAtomPosition(atoms[i],positions[i]);if(!e.ok())return CommandResult::fail(e.code,e.message);}
        for(size_t i=0;i<atoms.size();i++){c.document.extensions(ObjectRef(ObjectKind::Atom,atoms[i])).set("studio.atom.auto3d","1");c.document.extensions(ObjectRef(ObjectKind::Atom,atoms[i])).set("studio.atom.z",std::to_string(depths[i]));}
        for(auto id:bondIds)c.document.extensions(ObjectRef(ObjectKind::Bond,id)).set("pst.attr.ShowPerspective","yes");
        for(auto b:updates){auto e=c.document.setBondEndpoints(b.id,b.a,b.b);if(e.ok())e=c.document.setBondDisplay(b.id,b.display==1?BondDisplay::Wedge:b.display==2?BondDisplay::WedgeHash:BondDisplay::Normal);if(e.ok())e=c.document.setBondStereo(b.id,b.display==1?BondStereo::Up:b.display==2?BondStereo::Down:BondStereo::None);if(!e.ok())return CommandResult::fail(e.code,e.message);}
        return CommandResult::success();
    }),"三维构象整理");
    if(!applied.ok()){error(applied);return false;}
    if(automatic){status="已自动整理编辑后的三维结构";invalidate();return true;}
    checkEdited3D(kInvalidObjectId,true);
    extraAction("perspective");s.selected=refs;
    status="已整理三维构象 · 拖动旋转 · Shift 限制单轴";
    return true;
}
#endif
