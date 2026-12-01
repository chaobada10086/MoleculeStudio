#pragma once

namespace graph_edit {
inline void check(Error error){
    if(!error.ok())throw std::runtime_error(error.message);
}
inline bool connected(const Document& doc,ObjectId a,ObjectId b,ObjectId skip=kInvalidObjectId){
    std::vector<ObjectId> queue{a};
    std::set<ObjectId> seen{a};
    for(size_t i=0;i<queue.size();++i){
        if(queue[i]==b)return true;
        for(auto id:doc.incidentBonds(queue[i])){
            if(id==skip)continue;
            const auto* edge=doc.bonds().alive(id);
            auto peer=edge->beginAtom==queue[i]?edge->endAtom:edge->beginAtom;
            if(seen.insert(peer).second)queue.push_back(peer);
        }
    }
    return false;
}
inline void ordinary(const Document& doc,ObjectId id){
    auto atom=doc.atoms().alive(id);
    if(!atom||atom->semantics.nodeType!=uint8_t(NodeType::Element))
        throw std::runtime_error("请先展开缩写或选择普通元素原子");
    const auto label=doc.atomLabel(id),symbol=std::string(core::elementSymbol(atom->element));
    const auto& ext=doc.extensions(ObjectRef(ObjectKind::Atom,id));
    if(ext.findValue("studio.nickname.fragment")||ext.findValue("studio.compound.fragment")||
       (!label.empty()&&label!=symbol&&label!=symbol+"H"&&label!=symbol+"H2"&&label!=symbol+"H3"&&label!=symbol+"H4"))
        throw std::runtime_error("请先展开原子上的自定义标签");
}
inline void recalculate(Document& doc,ObjectId id){
    auto atom=doc.atoms().alive(id);
    auto sem=atom->semantics;
    sem.implicitHydrogens=-1;
    chemistry::AtomEnvironment env;
    env.element=atom->element;env.charge=sem.charge;env.radical=sem.radical;
    for(auto bid:doc.incidentBonds(id)){
        auto b=doc.bonds().alive(bid);
        ++env.bondCount;
        env.bondOrderSum+=b->order==BondOrder::Double?2:b->order==BondOrder::Triple?3:b->order==BondOrder::Quadruple?4:1;
    }
    if(chemistry::implicitHydrogens(env).overCoordinated)
        throw std::runtime_error("修改后原子超过常规价态，请检查元素、电荷和键级");
    check(doc.setAtomSemantics(id,sem));
    check(doc.setAtomLabel(id,""));
    studioatom::set(doc,id,{});
    doc.extensions(ObjectRef(ObjectKind::Atom,id)).erase("studio.hydrogens.manual");
}
inline void apply(CommandContext& c,const std::string& op,const std::vector<ObjectRef>& refs,int value){
    auto& d=c.document;
    bool pair=op=="connect"||op=="close_ring";
    bool bondOp=op=="order"||op=="wedge"||op=="hash"||op=="plain"||op=="break"||op=="open_ring"||op=="insert";
    if(refs.empty()||(pair&&refs.size()!=2))throw std::runtime_error("请选择操作所需的原子或键");
    for(auto ref:refs){
        if(ref.kind!=(bondOp?ObjectKind::Bond:ObjectKind::Atom))throw std::runtime_error("编辑目标类型不匹配");
        if(!bondOp)ordinary(d,ref.id);
    }
    std::set<ObjectId> touched;
    if(pair){
        ObjectId a=refs[0].id,b=refs[1].id,id;
        if(a==b||d.bondBetween(a,b)!=kInvalidObjectId)throw std::runtime_error("两个端点已有连接或相同");
        if(op=="close_ring"&&!connected(d,a,b))throw std::runtime_error("闭环需要同一分子的两个原子");
        check(d.addBond(a,b,&id));touched={a,b};
    }else for(auto ref:refs){
        ObjectId id=ref.id;
        if(bondOp){
            auto edge=d.bonds().alive(id);
            if(!edge||edge->semantics!=BondSemantics::Normal)throw std::runtime_error("请选择普通共价键");
            auto a=edge->beginAtom,b=edge->endAtom;
            if(op=="wedge"||op=="hash"||op=="plain"){
                if(edge->order!=BondOrder::Single)throw std::runtime_error("楔键样式仅适用于单键");
                auto result=bonds::applyBondPresetCommand({id},op=="wedge"?"chooseBondTool_Wedged":op=="hash"?"chooseBondTool_Hashed_Wedged":"chooseBondTool_Solid").execute(c);
                check(result.error);continue;
            }
            ordinary(d,a);ordinary(d,b);touched.insert(a);touched.insert(b);
            if(op=="order"){
                if(value<1||value>3)throw std::runtime_error("键级无效");
                if(int(edge->order)!=value){
                    check(d.setBondDisplay(id,BondDisplay::Normal));check(d.setBondStereo(id,BondStereo::None));
                    check(d.setBondOrder(id,BondOrder(value)));
                }
            }else if(op=="insert"){
                if(edge->order!=BondOrder::Single||edge->display!=BondDisplay::Normal||edge->stereo!=BondStereo::None)
                    throw std::runtime_error("插入原子需要普通无方向单键");
                auto mid=(d.atoms().alive(a)->position+d.atoms().alive(b)->position)*.5;
                ObjectId atom,newBond;check(d.addAtom(mid,value,&atom));check(d.setBondEndpoints(id,a,atom));
                check(d.addBond(atom,b,&newBond));touched.insert(atom);
            }else{
                if(op=="open_ring"&&!connected(d,a,b,id))throw std::runtime_error("选中的键不在环上");
                check(d.removeBond(id));
            }
        }else if(op=="delete_atom"){
            for(auto peer:d.neighbours(id)){ordinary(d,peer);touched.insert(peer);}
            check(d.removeAtom(id));
        }else if(op=="sprout"){
            auto added=std::make_shared<rapid_sprout::Addition>();
            check(rapid_sprout::command(id,{},added).execute(c).error);
            check(d.setElement(added->atom,value));touched.insert(id);touched.insert(added->atom);
        }else{
            auto sem=d.atoms().alive(id)->semantics;
            if(op=="element"){check(d.setElement(id,value));sem.isotope=0;}
            else if(op=="charge"){if(value< -8||value>8)throw std::runtime_error("电荷超出范围");sem.charge=value;}
            else if(op=="isotope"){if(value<0||value>300)throw std::runtime_error("质量数超出范围");sem.isotope=value;}
            else throw std::runtime_error("未知的结构编辑动作");
            check(d.setAtomSemantics(id,sem));if(op!="isotope")touched.insert(id);
        }
    }
    for(auto id:touched)if(d.atoms().alive(id))recalculate(d,id);
}
}
