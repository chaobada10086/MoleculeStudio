#pragma once
#include "formula.hpp"
#include "next/graphics/tables.hpp"
namespace chargegrid {
using namespace r62;
using namespace core;
const char* const links="studio.chargeTable";
const char* const anchor="pst.attr.MoleculeStudioChargeAnchor";
inline std::string number(double value){
    std::ostringstream out;out.imbue(std::locale::classic());out<<std::setprecision(8)<<value;return out.str();
}
inline bool positive(const std::string& text,double& value){
    std::istringstream input(text);input.imbue(std::locale::classic());
    if(!(input>>value)||!std::isfinite(value)||value<=0)return false;
    input>>std::ws;return input.eof();
}
inline Error recalculate(Document& doc,ObjectId id){
    auto meta=static_cast<const Document&>(doc).extensions({ObjectKind::Table,id}).findValue(links);
    if(!meta)return Error();
    std::istringstream input(*meta);std::vector<std::string> keys;std::string key;
    while(input>>key)keys.push_back(key);
    auto table=doc.tables().alive(id);
    if(!table||table->columns!=6||table->rows!=keys.size()+1||keys.empty())
        return Error(ErrorCode::InvalidArgument,"投料表的行列由关联结构决定");
    graphics::TableData data;bool used=false;
    auto read=graphics::readTable(doc,id,&data,&used);if(!read.ok())return read;
    auto get=[&](int r,int c){
        auto cell=data.at(r,c);
        return cell&&cell->kind==graphics::CellKind::Text?doc.plainText(cell->text):std::string();
    };
    double base,equivalent;
    if(!positive(get(1,4),base)||!positive(get(1,3),equivalent))
        return Error(ErrorCode::InvalidArgument,"基准用量和当量必须为正数");
    std::map<std::string,ObjectRef> anchors;
    for(const auto& atom:doc.atoms().records())if(atom.isAlive()){
        auto guid=static_cast<const Document&>(doc).extensions({ObjectKind::Atom,atom.id}).findValue(anchor);
        if(guid)anchors.emplace(*guid,ObjectRef(ObjectKind::Atom,atom.id));
    }
    for(const auto& text:doc.texts().records())if(text.isAlive()&&text.role!=TextRole::TableCell){
        ObjectRef ref(ObjectKind::Text,text.id);auto guid=static_cast<const Document&>(doc).extensions(ref).findValue(anchor);
        if(guid)anchors.emplace(*guid,ref);
    }
    for(size_t i=0;i<keys.size();++i){
        int row=int(i+1);double eq;
        if(!positive(get(row,3),eq))return Error(ErrorCode::InvalidArgument,"请填写正数当量");
        double mmol=base*eq/equivalent;
        studio::Formula formula;
        auto found=anchors.find(keys[i]);
        if(found!=anchors.end()&&found->second.kind==ObjectKind::Text)formula=studio::analyze(doc,{found->second});
        else if(found!=anchors.end()){
            std::vector<ObjectId> queue{found->second.id};std::set<ObjectId> seen{found->second.id};
            std::vector<ObjectRef> refs;
            for(size_t j=0;j<queue.size();++j){
                auto atom=queue[j];refs.emplace_back(ObjectKind::Atom,atom);
                for(auto bid:doc.incidentBonds(atom)){
                    auto bond=doc.bonds().alive(bid);auto other=bond->beginAtom==atom?bond->endAtom:bond->beginAtom;
                    if(seen.insert(other).second)queue.push_back(other);
                    if(atom==bond->beginAtom)refs.emplace_back(ObjectKind::Bond,bid);
                }
            }
            formula=studio::analyze(doc,refs);
        }
        for(auto col:{1,2,4,5}){
            if(i==0&&col==4)continue;
            std::string value=col==1?(formula.valid?formula.plain:"结构缺失或无法计算"):
                col==4?number(mmol):!formula.valid?"—":number(col==2?formula.averageMass:formula.averageMass*mmol);
            if(get(row,col)!=value){auto e=graphics::setCellText(doc,id,row,col,value,10);if(!e.ok())return e;}
        }
    }
    return Error();
}
}
