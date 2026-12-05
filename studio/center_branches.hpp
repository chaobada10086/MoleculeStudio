#pragma once
#include "condensed_group.hpp"
#include <functional>

namespace centerbranches {
struct Branches {
    std::string center, halide, spelling, reversed, linker;
    bool carbonyl=false;
    std::vector<std::string> groups;
    bool centerFirst=true;
    int chain=0;
};
struct Ligand {std::string name, key, entry;};
inline const std::vector<Ligand>& ligands(){
    static const auto names=[](){
        std::vector<Ligand> result;
        auto add=[&](std::string name,std::string entry){result.push_back({name,condensed::lower(name),entry});};
        for(const char* atom:{"H","F","Cl","Br","I","=O","O"})add(atom,atom);
        for(const char* preferred:{"Boc","Cbz","Fmoc","Ph","Me","Et","Bn","Mes","Ns","Ac"})
            if(nickdata::find(preferred))add(preferred,preferred);
        for(const auto& entry:nickdata::nicknames){
            std::string name=entry.name,raw=entry.fragment;
            if(name.empty()||name.size()>32||name.find_first_of("()")!=std::string::npos)continue;
            auto port=raw.find("ExternalConnectionPoint");
            if(port==std::string::npos||raw.find("ExternalConnectionPoint",port+1)!=std::string::npos)continue;
            add(name,name);
        }
        for(std::string name:{"tBu","sBu","iBu","nBu","iPr","nPr"}){
            auto entry=name;entry.insert(1,"-");if(!nickdata::find(name)&&nickdata::find(entry))add(name,entry);
        }
        std::stable_sort(result.begin(),result.end(),[](const Ligand& a,const Ligand& b){return a.key.size()>b.key.size();});
        return result;
    }();
    return names;
}
// One attachment and one C=O leave precisely one single-bonded residue.
inline Branches acyl(const std::string& residue,const std::string& linker=""){
    Branches s;s.center="C";s.carbonyl=true;s.linker=linker;s.groups={"=O",residue};
    std::string r=residue,back=r;
    if(r=="H"){s.spelling="CHO";s.reversed="OHC";}
    else if(r=="OH"){s.spelling="COOH";s.reversed="HOOC";}
    else if(r.size()>1&&r[0]=='O'&&r[1]>='A'&&r[1]<='Z'&&r!="OCOMe"){
        s.spelling="CO2"+r.substr(1);s.reversed=r.substr(1)+"O2C";
    }else if(r=="OtBu"||r=="OiPr"||r=="OiBu"){
        s.spelling="CO2"+r.substr(1);s.reversed=r.substr(1)+"O2C";
    }else{
        if(r=="NH2")back="H2N";
        else if(r=="NHMe"||r=="NHEt")back=r.substr(2)+"HN";
        else if(r=="NMe2"||r=="NEt2")back=r.substr(1)+"N";
        else if(r=="SMe"||r=="SEt"||r=="SPh")back=r.substr(1)+"S";
        s.spelling="CO"+r;s.reversed=back+"CO";
    }
    if(!linker.empty()){
        if((linker=="O"||linker=="NH")&&r=="Me"){s.spelling=linker+"Ac";s.reversed=linker=="O"?"AcO":"AcHN";}
        else if(linker=="O"&&r=="Ph"){s.spelling="OBz";s.reversed="BzO";}
        else if(linker=="NH"&&r=="OtBu"){s.spelling="NHBoc";s.reversed="BocHN";}
        else{s.spelling=linker+s.spelling;s.reversed+=linker=="NH"?"HN":linker;}
    }
    return s;
}
inline const Branches* compactAcyl(const std::string& label){
    static const auto forms=[](){
        std::map<std::string,Branches> table;
        for(const auto* linker:{"","O","NH","S"})for(const auto& l:ligands()){
            if(l.name=="O"||l.name=="=O")continue;
            const auto spec=acyl(l.entry,linker);
            table.emplace(spec.spelling,spec);table.emplace(spec.reversed,spec);
        }
        return table;
    }();
    auto pos=forms.find(label);
    if(pos!=forms.end())return &pos->second;
    if(label.size()<=2)return nullptr;
    const auto folded=condensed::lower(label);
    // At a bond end, "co" followed by a recognized residue can denote CO–R.
    // Respect an explicitly cased cobalt symbol in either drawing direction.
    const auto last=label.size()-2;
    const bool forward=folded.compare(0,2,"co")==0&&label.compare(0,2,"Co")!=0;
    const bool reverse=folded.compare(last,2,"co")==0&&label.compare(last,2,"Co")!=0;
    if(!forward&&!reverse)return nullptr;
    static const auto foldedForms=[](){
        std::map<std::string,const Branches*> result;
        for(const auto& form:forms){
            if(!form.second.linker.empty())continue;
            auto inserted=result.emplace(condensed::lower(form.first),&form.second);
            auto& candidate=inserted.first->second;
            if(!inserted.second&&candidate&&candidate->groups!=form.second.groups)candidate=nullptr;
        }
        return result;
    }();
    auto resolved=foldedForms.find(folded);
    return resolved==foldedForms.end()?nullptr:resolved->second;
}
inline bool explicitAcyl(const std::string& input,Branches& result){
    auto text=condensed::lower(input);const auto eq=text.find('=');
    if(eq==std::string::npos||text.compare(eq,2,"=o")||text.find('=',eq+1)!=std::string::npos)return false;
    size_t start=eq,end=eq+2;
    if(start&&text[start-1]=='('&&end<text.size()&&text[end]==')'){--start;++end;}
    auto left=text.substr(0,start),right=text.substr(end);
    for(const auto* prefix:{"","O","NH","S"}){
        std::string head=condensed::lower(prefix)+"c",tail="c"+condensed::lower(std::string(prefix)=="NH"?"HN":prefix);
        std::string token;
        if(left==head)token=right;
        else if(right==tail)token=left;
        else if(right.empty()&&left.compare(0,head.size(),head)==0)token=left.substr(head.size());
        else if(left.size()>1&&left.back()=='c'&&
                (right==condensed::lower(prefix)||(right=="hn"&&std::string(prefix)=="NH"))){
            token=left.substr(0,left.size()-1);
            static const std::map<std::string,std::string> backwards={{"meo","ome"},{"eto","oet"},{"bno","obn"},{"pho","oph"},{"tbuo","otbu"},{"h3co","ome"},{"h2n","nh2"},{"mehn","nhme"},{"ethn","nhet"},{"me2n","nme2"},{"et2n","net2"},{"mes","sme"},{"ets","set"},{"ho","oh"}};
            auto it=backwards.find(token);if(it!=backwards.end())token=it->second;
        }else continue;
        if(token.size()>2&&token.front()=='('&&token.back()==')')token=token.substr(1,token.size()-2);
        static const std::map<std::string,std::string> aliases={{"","H"},{"o","OH"},{"n","NH2"},{"ch3","Me"},{"och3","OMe"},{"och2ch3","OEt"},{"ch2ch3","Et"},{"nhch3","NHMe"},{"nhch2ch3","NHEt"},{"n(ch3)2","NMe2"},{"n(me)2","NMe2"},{"n(et)2","NEt2"}};
        auto alias=aliases.find(token);
        if(alias!=aliases.end()){result=acyl(alias->second,prefix);return true;}
        for(const auto& l:ligands())if(l.key==token&&l.name!="=O"){result=acyl(l.entry,prefix);return true;}
    }
    return false;
}
inline bool branches(const std::string& body,bool reversed,Branches& spec,bool diagnostic=false){
    const auto folded=condensed::lower(body);
    std::vector<std::string> runs, groups, trialRuns, trialGroups;
    int best=100000;bool ambiguous=false;
    // Prefer ordinary substituents at a bond end. Try shorter tokens too:
    // NMeOEt must remain parseable even when MeO is a catalogue entry.
    static const std::string usual="|H|F|Cl|Br|I|O|=O|Me|Et|Ph|Bn|Bz|Ac|Boc|Cbz|Fmoc|Ns|Mes|Ts|Tf|CF3|CN|NO2|NMe2|NEt2|NH2|OH|OMe|OEt|OAc|OPh|OBn|OCF3|SMe|SEt|CO2Me|CO2Et|COOH|tBu|iBu|nBu|sBu|iPr|nPr|";
    const bool hasCase=body!=folded;
    std::function<void(size_t,int)> scan=[&](size_t at,int score){
        if(score>best)return;
        if(at==body.size()){
            if(score<best){best=score;runs=trialRuns;groups=trialGroups;ambiguous=false;}
            else if(groups!=trialGroups){
                auto a=groups,b=trialGroups;std::sort(a.begin(),a.end());std::sort(b.begin(),b.end());
                if(a!=b)ambiguous=true;
            }
            return;
        }
        if(trialRuns.size()>= (diagnostic?6u:4u))return;
        bool parens=body[at]=='(';if(parens)++at;
        for(const auto& ligand:ligands()){
            if(folded.compare(at,ligand.key.size(),ligand.key))continue;
            size_t end=at+ligand.key.size();
            if(parens&&(end==body.size()||body[end++]!=')'))continue;
            std::string run=parens?"("+ligand.name+")":ligand.name;
            int repeat=1;
            if(end<body.size()&&body[end]>='1'&&body[end]<=(diagnostic?'9':'4')){
                repeat=body[end]-'0';run+=body[end++];
                if(diagnostic&&end<body.size()&&std::isdigit(static_cast<unsigned char>(body[end]))){repeat=repeat*10+body[end]-'0';run+=body[end++];}
            }
            if(!diagnostic&&trialGroups.size()+repeat>4)continue;
            int cost=1+(usual.find("|"+ligand.name+"|")==std::string::npos?10:0);
            if(hasCase&&body.compare(at,ligand.name.size(),ligand.name))cost+=100;
            trialRuns.push_back(run);trialGroups.insert(trialGroups.end(),repeat,ligand.entry);
            scan(end,score+cost);
            trialGroups.resize(trialGroups.size()-repeat);trialRuns.pop_back();
        }
    };
    scan(0,0);if(ambiguous)return false;spec.groups=std::move(groups);
    if(reversed)std::reverse(spec.groups.begin(),spec.groups.end());
    for(const auto& run:runs)spec.spelling+=run;
    for(auto it=runs.rbegin();it!=runs.rend();++it)spec.reversed+=*it;
    return !runs.empty();
}
inline bool parse(const std::string& input,Branches& result){
    if(input.size()<2||input.size()>96||r62::core::elementNumber(input))return false;
    if(explicitAcyl(input,result))return true;
    if(const auto* spec=compactAcyl(input)){result=*spec;return true;}
    if(input.compare(0,2,"Co")==0&&(input.size()==2||!std::islower(static_cast<unsigned char>(input[2]))))return false;
    const auto halo=condensed::terminalHalides(input);
    if(halo.label.canOrient){
        result=Branches();result.center=halo.center;result.groups=halo.branches;result.spelling=halo.label.spelling;
        result.reversed=halo.label.reversed;result.centerFirst=halo.label.centerFirst;return true;
    }
    const auto text=condensed::lower(input);
    size_t pos=0;int chain=0;std::string prefix;
    while(text.compare(pos,3,"ch2")==0||text.compare(pos,5,"(ch2)")==0){
        if(text[pos]!='('){pos+=3;++chain;prefix+="CH2";continue;}
        pos+=5;prefix+="(CH2)";int count=0;
        while(pos<text.size()&&std::isdigit((unsigned char)text[pos])){
            if(!count&&text[pos]=='0')return false;
            prefix+=text[pos];count=count*10+text[pos++]-'0';if(count>24)return false;
        }
        chain+=count?count:1;
    }
    if(chain){
        Branches spec;spec.center="C";spec.chain=chain;
        if(chain<=24&&branches(input.substr(pos),false,spec)&&spec.groups.size()==1&&spec.groups[0]!="O"&&spec.groups[0]!="=O"){
            spec.spelling=prefix+spec.spelling;spec.reversed+=prefix;result=spec;return true;
        }
    }
    for(const auto& model:condensed::attachmentCenters()){
        std::string center=model.symbol,key=condensed::lower(center);
        if(text.size()<=key.size())continue;
        for(bool first:{true,false}){
            if(text.compare(first?0:text.size()-key.size(),key.size(),key))continue;
            Branches spec;spec.center=center;spec.centerFirst=first;
            if(!branches(first?input.substr(key.size()):input.substr(0,input.size()-key.size()),!first,spec))continue;
            if((center=="P"||center=="N")&&spec.groups.size()==4){
                const auto last=spec.groups.back();
                bool organic=false;for(const auto& ligand:spec.groups)if(const auto* n=nickdata::find(ligand))organic|=std::string(n->formula).find("C")!=std::string::npos&&ligand!="Cl";
                if(organic&&(last=="F"||last=="Cl"||last=="Br"||last=="I")){spec.halide=last;spec.groups.pop_back();}
            }
            int order=1,oxo=0;
            for(auto& g:spec.groups){if(g=="O"||g=="=O"){++oxo;g="=O";order+=2;}else ++order;}
            bool valid=order==model.valence;
            if(!spec.halide.empty())valid=order==4&&!oxo;
            else if(center=="P"||center=="As")valid=(order==3&&!oxo)||(order==5&&oxo==1);
            else if(center=="S"||center=="Se"||center=="Te")valid=(order==2&&!oxo)||(order==4&&oxo==1)||(order==6&&oxo==2);
            else if(model.valence!=4&&oxo)valid=false;
            if(!valid)continue;
            if(input.find('=')!=std::string::npos&&center=="C"&&oxo==1&&spec.groups.size()==2){
                result=acyl(spec.groups.front()=="=O"?spec.groups.back():spec.groups.front());return true;
            }
            spec.spelling=first?center+spec.spelling:spec.spelling+center;
            spec.reversed=first?spec.reversed+center:center+spec.reversed;
            result=spec;return true;
        }
    }
    return false;
}
}
