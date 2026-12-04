#pragma once
namespace aiquery {
namespace q=::r62::templates_queries;
inline void check(::r62::core::Error error){if(!error.ok())throw std::runtime_error(error.message);}
inline void apply(CommandContext& ctx,const std::string& mode,const std::vector<ObjectId>& atoms,int value,
                  const std::string& name,const std::vector<std::string>& templates,Vec2 position){
    if(atoms.empty())throw std::runtime_error("查询设置需要原子引用");
    std::vector<Command> commands;
    if(mode=="atom_map")check(q::setAtomMapNumber(atoms,value,&commands));
    else if(mode=="free_sites")check(q::setFreeSiteCount(atoms,value,&commands));
    else if(mode=="alternative_group"){
        if(atoms.size()!=1)throw std::runtime_error("替代基团需要单个连接原子");
        q::AlternativeGroup group;group.name=name;group.anonymous=name.empty();
        for(const auto& key:templates){
            auto entry=q::builtinRegistry().find(key);if(!entry)throw std::runtime_error("查询模板不存在："+key);
            q::AltFragment fragment;fragment.templateId=key;
            for(const auto& anchor:entry->anchors){q::AltAttachment a;a.atomIndex=anchor.atomIndex;a.rank=anchor.rank;fragment.attachments.push_back(a);}
            group.fragments.push_back(fragment);
        }
        check(q::validateAlternativeGroup(q::builtinRegistry(),group));
        Command command;check(q::writeAlternativeGroupCommand(ObjectRef(ObjectKind::Atom,atoms.front()),group,&command));commands.push_back(command);
    }else{
        q::StereoFlag flag;if(!q::stereoFlagFromName(mode,&flag.kind)||flag.kind==q::StereoFlagKind::None)throw std::runtime_error("未知立体标记");
        flag.atoms=atoms;flag.position=position;flag.textSize=ctx.document.defaultTextSize();
        check(q::validateStereoFlag(ctx.document,flag));
        for(const auto& text:ctx.document.texts().records())if(text.isAlive()){
            q::StereoFlag old;if(q::readStereoFlag(ctx.document,ObjectRef(ObjectKind::Text,text.id),&old))
                for(auto id:atoms)if(std::find(old.atoms.begin(),old.atoms.end(),id)!=old.atoms.end())
                    throw std::runtime_error("目标原子已有关联立体标记");
        }
        ObjectId text;check(ctx.document.addText(position,flag.textSize,q::stereoFlagName(flag.kind),&text));
        Command command;check(q::writeStereoFlagCommand(ObjectRef(ObjectKind::Text,text),flag,&command));commands.push_back(command);
    }
    for(auto& command:commands){auto result=command.execute(ctx);if(!result.ok())throw std::runtime_error(result.error.message);}
}
}
