#pragma once
namespace enumchoices {
inline std::string family(const std::string& token){
    return chemcompletion::choiceFamily(token);
}
inline std::string canonical(const std::string& token){
    const auto colon=token.find(':');
    if(colon!=std::string::npos){
        const auto prefix=token.substr(0,colon),label=token.substr(colon+1);
        if(prefix=="element"){
            auto symbol=chemcompletion::foldCase(label);
            if(!symbol.empty()&&symbol[0]>='a'&&symbol[0]<='z')symbol[0]-=32;
            return elementNumber(symbol)?"element:"+symbol:"";
        }
        if(prefix=="group"){
            if(auto entry=nickdata::find(label))return "group:"+std::string(entry->name);
            if(auto entry=customgroups::find(label))return "group:"+entry->name;
            for(const auto& entry:nickdata::nicknames)
                if(chemcompletion::foldCase(entry.name)==chemcompletion::foldCase(label))return "group:"+std::string(entry.name);
        }
        return "";
    }
    static const auto names=[](){
        std::map<std::string,std::string> map;
        for(const auto& n:nickdata::nicknames)map[chemcompletion::foldCase(n.name)]="group:"+std::string(n.name);
        for(const auto& p:nicknameform::pairs)if(nickdata::find(p.left))map.emplace(chemcompletion::foldCase(p.right),"group:"+std::string(p.left));
        size_t size=0;auto symbols=chemcompletion::elementSymbols(&size);
        for(size_t i=1;i<size;++i)map[chemcompletion::foldCase(symbols[i])]="element:"+std::string(symbols[i]);
        map["h"]="element:H";map["d"]="D";map["t"]="T";return map;
    }();
    auto key=chemcompletion::foldCase(token);
    auto found=names.find(key);if(found!=names.end())return found->second;
    if(auto entry=customgroups::find(token))return "group:"+entry->name;
    return "";
}
inline bool delimiter(wchar_t c){
    WORD type=0;GetStringTypeW(CT_CTYPE1,&c,1,&type);
    return (type&(C1_SPACE|C1_BLANK|C1_PUNCT))||(!iswalnum(c)&&c<128);
}
inline bool split(const std::wstring& text,std::vector<std::string>& tokens,std::string& unknown){
    size_t start=0;
    while(start<text.size()){
        while(start<text.size()&&delimiter(text[start]))++start;
        if(start==text.size())break;
        size_t end=std::min(text.size(),start+96);
        for(;end>start;--end){
            if(end<text.size()&&!delimiter(text[end]))continue;
            const auto token=U(text.substr(start,end-start));
            if(!family(token).empty()||!canonical(token).empty()){tokens.push_back(token);break;}
        }
        if(end==start){
            while(end<text.size()&&!delimiter(text[end]))++end;
            unknown=U(text.substr(start,end-start));return false;
        }
        start=end;
    }
    return !tokens.empty();
}
inline bool resolve(HWND owner,const std::vector<std::string>& tokens,std::string& encoded,std::string& caption){
    tinyxml2::XMLDocument xml;auto root=xml.NewElement("choices");xml.InsertEndChild(root);
    std::set<std::string> seen;
    for(const auto& token:tokens){
        auto key=family(token),value=canonical(token);
        if(!key.empty()){
            auto choice=groupchoice::choose(owner,key,false,true,false,true);
            if(choice.empty())return false;
            if(choice.front()=='#')value="element:"+choice.substr(1);
            else {
                auto name=choice=="MeS"?std::string("SMe"):choice;
                if(!nickdata::find(name))name=nicknameform::oriented(name,false);
                value="group:"+name;
            }
        }
        if(!seen.insert(value).second)continue;
        auto v=xml.NewElement("v");root->InsertEndChild(v);v->SetText(value.c_str());
        auto pos=value.find(':');auto label=pos==std::string::npos?value:value.substr(pos+1);
        if(value.compare(0,6,"group:")==0&&!nickdata::find(label)){
            if(auto entry=customgroups::find(label))v->SetAttribute("fragment",entry->fragment.c_str());
        }
        if(!caption.empty())caption+=",";
        caption+=nicknameform::visibleChoice(label);
    }
    tinyxml2::XMLPrinter printer;xml.Print(&printer);encoded=printer.CStr();return true;
}
}
