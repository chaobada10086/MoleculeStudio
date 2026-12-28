#pragma once
#include "next/core/contracts.hpp"
#include "nickname_catalog.hpp"
#include <algorithm>
#include <cctype>
#include <map>
#include <string>
#include <vector>

namespace condensed {
using Counts = std::map<std::string,int>;
struct Result {
    std::string spelling, reversed, formula;
    bool centerFirst=false, canOrient=false, autoFormat=true;
};
struct Unit {
    std::string spelling;
    Counts counts;
    bool center=false;
};
inline std::string lower(std::string text){
    for(char& c:text)if(c>='A'&&c<='Z')c+=32;
    return text;
}
// A single bond to the parent consumes one valence. Each H or halogen
// consumes one more. Use this topology to resolve case before formatting.
struct HaloGroup {
    Result label;
    std::string center;
    std::vector<std::string> branches;
};
struct AttachmentCenter {const char* symbol;int valence;};
inline const std::vector<AttachmentCenter>& attachmentCenters(){
    static const std::vector<AttachmentCenter> centers={{"Si",4},{"Ge",4},{"Sn",4},{"Al",3},{"Ga",3},{"In",3},{"As",3},
        {"Se",2},{"Te",2},{"B",3},{"C",4},{"N",3},{"P",3},{"O",2},{"S",2}};
    return centers;
}
inline HaloGroup terminalHalides(std::string input){
    if(input.size()<2||input.size()>96)return {};
    for(size_t i=0;i+2<input.size();++i){
        if((unsigned char)input[i]==0xe2&&(unsigned char)input[i+1]==0x82&&
            (unsigned char)input[i+2]>=0x80&&(unsigned char)input[i+2]<=0x89)
            input.replace(i,3,1,char('0'+(unsigned char)input[i+2]-0x80));
    }
    const auto folded=lower(input);
    if(folded.find_first_of("fcbi")==std::string::npos)return {};
    if(r62::core::elementNumber(input))return {};
    for(const auto& center:attachmentCenters()){
        const auto key=lower(center.symbol);
        if(folded.size()<=key.size())continue;
        for(bool first:{true,false}){
            const size_t start=first?0:folded.size()-key.size();
            if(folded.compare(start,key.size(),key)!=0)continue;
            size_t pos=first?key.size():0,end=first?folded.size():start;
            HaloGroup group;group.center=center.symbol;
            std::vector<std::string> runs;
            Counts counts{{group.center,1}};
            bool halogen=false;
            while(pos<end){
                bool parens=folded[pos]=='(';if(parens)++pos;
                std::string atom;
                for(const char* name:{"Cl","Br","F","I","H"}){
                    const auto token=lower(name);
                    if(pos+token.size()<=end&&folded.compare(pos,token.size(),token)==0){atom=name;pos+=token.size();break;}
                }
                if(atom.empty()||(parens&&(pos>=end||folded[pos++]!=')'))){runs.clear();break;}
                std::string run=parens?"("+atom+")":atom;
                int n=1;
                if(pos<end&&folded[pos]>='0'&&folded[pos]<='9'){
                    n=folded[pos++]-'0';if(n<1||n>3){runs.clear();break;}run+=char('0'+n);
                }
                runs.push_back(run);counts[atom]+=n;
                group.branches.insert(group.branches.end(),n,atom);halogen|=atom!="H";
                if(int(group.branches.size())>=center.valence)break;
            }
            if(!halogen||runs.empty()||pos!=end||int(group.branches.size())+1!=center.valence)continue;
            if(first)runs.insert(runs.begin(),group.center);else runs.push_back(group.center);
            for(const auto& run:runs)group.label.spelling+=run;
            for(auto it=runs.rbegin();it!=runs.rend();++it)group.label.reversed+=*it;
            for(const auto& e:counts){group.label.formula+=e.first;if(e.second>1)group.label.formula+=std::to_string(e.second);}
            group.label.centerFirst=first;group.label.canOrient=true;
            if(!first)std::reverse(group.branches.begin(),group.branches.end());
            return group;
        }
    }
    return {};
}
inline const std::map<std::string,Unit>& vocabulary(){
    static const auto words=[](){
        std::map<std::string,Unit> table;
        for(int z=1;z<=118;++z){
            auto symbol=r62::core::elementSymbol(z);
            if(!symbol)continue;
            Unit u;u.spelling=symbol;u.counts[symbol]=1;
            u.center=std::any_of(attachmentCenters().begin(),attachmentCenters().end(),
                [&](const AttachmentCenter& c){return u.spelling==c.symbol;})||
                std::string("|Mg|Fe|Co|Ni|Cu|Zn|Pd|Pt|Rh|Ru|Ir|Au|Ti|Zr|").find("|"+u.spelling+"|")!=std::string::npos;
            table[lower(symbol)]=u;
        }
        // Use the attachment formulas from the existing fragment catalogue.
        for(const char* name:{"Ph","Me","Et","Bn","Bz","Ac","Ts","Boc","Cbz","Fmoc","Piv","Tf","Ns","Mes","Tol",
                              "t-Bu","s-Bu","n-Bu","i-Bu","i-Pr","n-Pr","TMS","TBS","TIPS","Bpin","Cp"}){
            const auto* entry=nickdata::find(name);
            if(!entry)continue;
            Unit u;u.spelling=name;
            const std::string formula=entry->formula;
            for(size_t i=0;i<formula.size();){
                size_t start=i++;
                while(i<formula.size()&&formula[i]>='a'&&formula[i]<='z')++i;
                auto symbol=formula.substr(start,i-start);
                int count=0;
                while(i<formula.size()&&formula[i]>='0'&&formula[i]<='9')count=count*10+formula[i++]-'0';
                u.counts[symbol]+=count?count:1;
            }
            table[lower(u.spelling)]=u;
            auto dash=u.spelling.find('-');
            if(dash!=std::string::npos){
                u.spelling.erase(dash,1);
                table[lower(u.spelling)]=u;
            }
        }
        return table;
    }();
    return words;
}
class Parser {
    const std::string& input;
    size_t pos=0;
    bool fragment=false, grouped=false;
    bool sequence(std::vector<Unit>& units,int depth){
        while(pos<input.size()&&input[pos]!=')'){
            Unit u;
            if(input[pos]=='('){
                if(depth>=8)return false;
                ++pos;std::vector<Unit> nested;
                if(!sequence(nested,depth+1)||pos==input.size())return false;
                ++pos;grouped=true;u.spelling="(";
                for(const auto& n:nested){
                    u.spelling+=n.spelling;
                    for(const auto& e:n.counts)u.counts[e.first]+=e.second;
                }
                u.spelling+=")";
            }else{
                const auto& words=vocabulary();
                for(size_t n=std::min<size_t>(4,input.size()-pos);n>0;--n){
                    auto raw=input.substr(pos,n);
                    auto it=words.find(lower(raw));
                    if(it==words.end()||(raw!=it->second.spelling&&raw!=lower(raw)))continue;
                    u=it->second;pos+=n;
                    fragment|=u.counts.size()>1;
                    break;
                }
                if(u.spelling.empty())return false;
            }
            size_t start=pos;int count=0;
            while(pos<input.size()&&input[pos]>='0'&&input[pos]<='9'){
                if(pos==start&&input[pos]=='0')return false;
                count=count*10+(input[pos++]-'0');
                if(count>999)return false;
            }
            if(pos!=start){
                u.spelling+=input.substr(start,pos-start);u.center=false;
                for(auto& e:u.counts){
                    if(e.second>100000/count)return false;
                    e.second*=count;
                }
            }
            units.push_back(u);
        }
        return !units.empty();
    }
public:
    explicit Parser(const std::string& s):input(s){}
    Result run(){
        Result r;std::vector<Unit> units;
        if(input.size()<3||input.size()>96||!sequence(units,0)||pos!=input.size()||
           units.size()<2||(!fragment&&!grouped&&input.find_first_of("0123456789")==std::string::npos))return r;
        r.canOrient=units.front().center||units.back().center;
        r.centerFirst=units.front().center;
        Counts counts;
        for(const auto& u:units){
            r.spelling+=u.spelling;
            for(const auto& e:u.counts)counts[e.first]+=e.second;
        }
        if(!fragment&&!grouped&&input!=r.spelling)return Result();
        // A plain hydrocarbon cannot have more H than its saturated acyclic
        // counterpart. Keep the parse for explicit formatting and analysis.
        if(!fragment&&!grouped&&counts.size()==2&&counts.count("C")&&counts.count("H"))
            r.autoFormat=counts.at("H")<=2*counts.at("C")+2;
        for(auto it=units.rbegin();it!=units.rend();++it)r.reversed+=it->spelling;
        for(const auto& e:counts){
            if(e.second>100000)return Result();
            r.formula+=e.first;
            if(e.second!=1)r.formula+=std::to_string(e.second);
        }
        return r;
    }
};
inline Result parse(const std::string& s){
    auto halo=terminalHalides(s);
    return halo.label.canOrient?halo.label:Parser(s).run();
}
} // namespace condensed
