#pragma once
bool App::cycleAtomHydrogens(ObjectId id,bool initialize,int replacement){
    auto atom=s.doc.atoms().alive(id);if(!atom)return false;int target=replacement?replacement:atom->element;if(target!=7&&target!=8)return false;
    int charge=atom->semantics.charge;if(charge<-4||charge>1){status="当前价态暂不支持自动循环氢数";return true;}
    auto label=s.doc.atomLabel(id);std::string element=core::elementSymbol(target);
    bool prefix=false;size_t letters=0;if(!initialize&&!label.empty()&&label!=element&&!r62::integration::molecular::hydrideLabel(target,label,&prefix,&letters)){status="此原子使用自定义标签，先恢复为 O 或 N 再调整氢数";return true;}
    std::vector<ObjectId> explicitH;
    int sum=0,aromatic=0;std::vector<ObjectId> neighbors;
    for(auto bid:s.doc.incidentBonds(id)){auto bond=s.doc.bonds().alive(bid);if(!bond)continue;if(bond->semantics==BondSemantics::Hydrogen)continue;
        if(bond->semantics!=BondSemantics::Normal&&bond->semantics!=BondSemantics::Aromatic){status="查询键或特殊配位键的氢数请手动设置";return true;}
        if(bond->order==BondOrder::Aromatic||(bond->semantics==BondSemantics::Aromatic&&bond->order==BondOrder::Single)){++sum;++aromatic;}else if(bond->order>=BondOrder::Single&&bond->order<=BondOrder::Triple)sum+=int(bond->order);else {status="当前键型无法确定可连接的氢数";return true;}
        auto other=bond->beginAtom==id?bond->endAtom:bond->beginAtom;
        const auto* h=s.doc.atoms().alive(other);
        if(!initialize&&h&&h->element==1&&!h->semantics.charge&&!h->semantics.radical&&!h->semantics.isotope&&bond->order==BondOrder::Single&&s.doc.incidentBonds(other).size()==1){explicitH.push_back(other);--sum;}
        else neighbors.push_back(other);
    }
    // Aromatic N in a five-membered donor ring can carry H. Pyridine-like
    // neutral N uses its remaining valence for the aromatic pi system.
    if(target==7&&aromatic>=2){bool five=false;if(neighbors.size()==2){std::set<ObjectId> visited{id,neighbors[0]};std::function<void(ObjectId,int)> walk=[&](ObjectId at,int left){if(at==neighbors[1]){if(left==0)five=true;return;}if(!left)return;for(auto bid:s.doc.incidentBonds(at)){auto b=s.doc.bonds().alive(bid);if(!b)continue;auto next=b->beginAtom==at?b->endAtom:b->beginAtom;if(visited.count(next))continue;visited.insert(next);walk(next,left-1);visited.erase(next);}};walk(neighbors[0],3);}if(!five)++sum;}
    if(initialize&&!charge&&!atom->semantics.radical&&sum==(target==8?3:4))charge=1;
    const int neutral=(target==8?2:3)-int(atom->semantics.radical!=0)-sum;
    const bool positiveRange=charge>0||(!initialize&&s.doc.extensions(ObjectRef(ObjectKind::Atom,id)).findValue("studio.hydrogens.positive-range"));
    const int maximum=std::max(0,neutral+int(positiveRange));
    if(neutral < -1){status="当前原子已超价，不能继续增加氢";return true;}
    int current=atom->semantics.implicitHydrogens<0?std::max(0,neutral+charge):atom->semantics.implicitHydrogens+int(explicitH.size());
    int next=initialize?std::min(maximum,target==8?1:2):(current>=maximum?0:current+1);
    charge=next-neutral;
    auto base=nicknames::labelCommand(id,element);
    auto result=s.submit(Command("循环氧氮氢数",kInvalidateStructure|kInvalidateSemantics|kInvalidateGeometry|kInvalidateAppearance,[id,next,element,initialize,base,charge,positiveRange,explicitH](CommandContext& c){if(initialize){auto result=base.execute(c);if(!result.ok())return result;}auto atom=c.document.atoms().alive(id);if(!atom)return CommandResult::fail(ErrorCode::NotFound,"原子不存在");for(size_t i=next;i<explicitH.size();++i){auto e=c.document.removeObject(ObjectRef(ObjectKind::Atom,explicitH[i]));if(!e.ok())return CommandResult::fail(e.code,e.message);}
        auto sem=atom->semantics;if(initialize&&charge==1&&!sem.charge)c.document.extensions(ObjectRef(ObjectKind::Atom,id)).set("pst.attr.MoleculeStudioAutoPositive","1");sem.implicitHydrogens=std::max(0,next-int(explicitH.size()));sem.showLabel=true;sem.charge=charge;auto e=c.document.setAtomSemantics(id,sem);if(e.ok())e=c.document.setAtomLabel(id,element);if(e.ok()){auto& bag=c.document.extensions(ObjectRef(ObjectKind::Atom,id));if(positiveRange)bag.set("studio.hydrogens.positive-range","1");else bag.erase("studio.hydrogens.positive-range");bag.set("studio.hydrogens.manual","1");bag.erase("studio.atom.runs");bag.erase("studio.label.text");}return e.ok()?CommandResult::success():CommandResult::fail(e.code,e.message);}),"循环氧氮氢数");
    if(result.ok())status=element+"：氢数 "+std::to_string(next)+"（可用范围 0–"+std::to_string(maximum)+"） · 同元素键或 H 继续循环 · Ctrl+Z 撤销";else error(result);return true;
}

bool App::preferAtomHydride(ObjectId id,int element){
    auto atom=s.doc.atoms().alive(id);if(!atom||(element!=7&&element!=8))return false;
    bool first=false;size_t letters=0;auto label=s.doc.atomLabel(id);
    bool explicitCount=atom->element==element&&(s.doc.extensions(ObjectRef(ObjectKind::Atom,id)).findValue("studio.hydrogens.manual")||r62::integration::molecular::hydrideLabel(element,label,&first,&letters));
    bool bondedH=false;
    for(auto edge:s.doc.incidentBonds(id)){auto b=s.doc.bonds().alive(edge);bondedH|=s.doc.atoms().alive(b->beginAtom==id?b->endAtom:b->beginAtom)->element==1;}
    return cycleAtomHydrogens(id,!explicitCount&&!(atom->element==element&&bondedH),element);
}

inline Command deleteCanvasObjects(const std::vector<ObjectRef>& targets){
    return Command("删除",kInvalidateStructure|kInvalidateSemantics|kInvalidateAppearance,[targets](CommandContext& c){
        auto& doc=c.document;
        const auto refs=studioio::eraserTargets(doc,targets);
        std::map<ObjectId,int> removed,remaining;
        for(auto ref:std::set<ObjectRef>(refs.begin(),refs.end())){
            if(ref.kind!=ObjectKind::Atom)continue;
            auto h=doc.atoms().alive(ref.id);
            if(!h||h->element!=1||h->semantics.charge||h->semantics.radical)continue;
            auto bonds=doc.incidentBonds(ref.id);
            if(bonds.size()!=1)continue;
            auto bond=doc.bonds().alive(bonds.front());
            if(bond->order!=BondOrder::Single||bond->semantics!=BondSemantics::Normal)continue;
            auto host=bond->beginAtom==ref.id?bond->endAtom:bond->beginAtom;
            auto a=doc.atoms().alive(host);
            if(a->element!=7&&a->element!=8&&a->element!=16&&a->element!=15)continue;
            ++removed[host];
            remaining[host]=a->semantics.implicitHydrogens>=0?a->semantics.implicitHydrogens:std::max(0,chemistry::refreshAtomDerived(doc,host,{}).newHydrogenCount);
        }
        auto result=commands::deleteObjects(refs).execute(c);
        if(!result.ok())return result;
        for(auto item:removed)if(auto host=doc.atoms().alive(item.first)){
            auto sem=host->semantics;sem.charge-=item.second;sem.implicitHydrogens=remaining[item.first];sem.showLabel=true;
            auto e=doc.setAtomSemantics(item.first,sem);if(!e.ok())return CommandResult::fail(e.code,e.message);
            doc.extensions(ObjectRef(ObjectKind::Atom,item.first)).set("studio.hydrogens.manual","1");
        }
        return CommandResult::success();
    });
}
