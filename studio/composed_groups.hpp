#pragma once
#include "nickname_expand.hpp"

#include "center_branches.hpp"
namespace composedgroups {
using centerbranches::Branches;
using centerbranches::parse;
inline std::string fragment(const Branches& spec){
    // Expand the library's own one-port templates along radial bonds; the
    // temporary carbon at id 3 becomes the parent molecule's attachment port.
    std::ostringstream out;
    out<<"<CDXML BondLength='30'><page id='1'><fragment id='2'><n id='3' p='-30 0'/>"
       <<"<n id='4' p='0 0' NumHydrogens='"<<(spec.chain?2:0)<<"' Element='"<<r62::core::elementNumber(spec.center)
       <<"' Charge='"<<(spec.halide.empty()?0:1)<<"'/>";
    if(spec.linker.empty())out<<"<b id='5' B='3' E='4'/>";
    else{
        int element=spec.linker=="NH"?7:spec.linker=="S"?16:8;
        out<<"<n id='6' p='-15 0' Element='"<<element<<"' NumHydrogens='"<<(element==7?1:0)
           <<"'/><b id='5' B='3' E='6'/><b id='7' B='6' E='4'/>";
    }
    int parent=4;double cx=0,cy=0;
    for(int i=1;i<spec.chain;++i){
        cx+=30*.866025403784;cy+=i%2?15:-15;
        out<<"<n id='"<<100+i<<"' p='"<<cx<<" "<<cy<<"' Element='6' NumHydrogens='2'/><b id='"<<200+i<<"' B='"<<parent<<"' E='"<<100+i<<"'/>";
        parent=100+i;
    }
    for(size_t i=0;i<spec.groups.size();++i){
        const auto& group=spec.groups[i];
        double angle=spec.chain?(spec.chain%2?1:-1)*3.141592653589793/6:
            3.141592653589793*(2.*(i+1)/(spec.groups.size()+1)-1.);
        out<<"<n id='"<<10+i<<"' p='"<<cx+30*std::cos(angle)<<" "<<cy+30*std::sin(angle)<<"'";
        int element=(group=="H"||group=="F"||group=="Cl"||group=="Br"||group=="I"||group=="=O")?r62::core::elementNumber(group=="=O"?"O":group):0;
        if(element)out<<" Element='"<<element<<"' NumHydrogens='0'/>";
        else out<<" NodeType='Nickname'><t><s>"<<group<<"</s></t></n>";
        out<<"<b id='"<<20+i<<"' B='"<<parent<<"' E='"<<10+i<<"' Order='"<<(group=="=O"?2:1)<<"'/>";
    }
    out<<"</fragment></page></CDXML>";
    tinyxml2::XMLDocument xml;
    auto expanded=nicknameexpand::expand(out.str());
    if(xml.Parse(expanded.c_str())!=tinyxml2::XML_SUCCESS)return "";
    auto frag=xml.RootElement()->FirstChildElement("page")->FirstChildElement("fragment");
    double right=0,top=0;int next=0;
    for(auto item=frag->FirstChildElement();item;item=item->NextSiblingElement()){
        next=std::max(next,item->IntAttribute("id"));
        if(std::string(item->Name())!="n")continue;
        auto xy=nicknameexpand::point(item);right=std::max(right,xy.first);top=std::min(top,xy.second);
        if(item->IntAttribute("id")==3)item->SetAttribute("NodeType","ExternalConnectionPoint");
    }
    if(!spec.halide.empty()){
        auto ion=xml.NewElement("n");ion->SetAttribute("id",next+1);
        ion->SetAttribute("Element",r62::core::elementNumber(spec.halide));ion->SetAttribute("Charge",-1);
        ion->SetAttribute("NumHydrogens",0);std::ostringstream xy;xy<<right+24<<" "<<top;ion->SetAttribute("p",xy.str().c_str());
        frag->InsertEndChild(ion);
    }
    tinyxml2::XMLPrinter printer;frag->Accept(&printer);return printer.CStr();
}
inline std::string fragment(const std::string& label){
    Branches spec;return parse(label,spec)?fragment(spec):std::string();
}
inline const char* membership(){return "pst.attr.MoleculeStudioComposedGroup";}
}
