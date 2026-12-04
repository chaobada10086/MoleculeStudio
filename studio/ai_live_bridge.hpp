#pragma once
static void runNativeGestures(Session& session,const tinyxml2::XMLElement* root,Vec2 origin){
    int count=0;std::string activeCommand;
    for(auto item=root->FirstChildElement();item;item=item->NextSiblingElement()){
        if(++count>120||!item->Attribute("command")||!*item->Attribute("command")||(activeCommand!=item->Attribute("command")&&!session.activateCommand(item->Attribute("command"))))
            throw std::runtime_error("Unsupported native tool or too many gestures");
        activeCommand=item->Attribute("command");
        std::vector<Vec2> path;
        for(auto pt=item->FirstChildElement("point");pt;pt=pt->NextSiblingElement("point")){
            double x,y;
            if(path.size()>=2048||pt->QueryDoubleAttribute("x",&x)||pt->QueryDoubleAttribute("y",&y)||
                !std::isfinite(x)||!std::isfinite(y)||std::abs(x)>200000||std::abs(y)>200000)
                throw std::runtime_error("Invalid gesture point");
            path.push_back(origin+Vec2(x,y));
        }
        if(path.empty())throw std::runtime_error("Missing gesture points");
        int modifiers=item->IntAttribute("modifiers");if(modifiers<0||modifiers>15)throw std::runtime_error("Invalid modifiers");
        auto send=[&](PointerPhase phase,Vec2 p){auto err=session.gesture(phase,p,modifiers);if(!err.ok())throw std::runtime_error(err.message);};
        send(PointerPhase::Down,path.front());
        for(size_t i=1;i<path.size();++i)send(PointerPhase::Move,path[i]);
        send(PointerPhase::Up,path.back());
    }
    if(!count)throw std::runtime_error("Empty gesture plan");
}

// Local clients use a private, randomly named page-file mapping for the reply.
// No paths or file operations are accepted by the running editor.
static LRESULT aiLiveMessage(App& a,const COPYDATASTRUCT* message){
    const DWORD capacity=8*1024*1024;
    if(!message||message->dwData!=0x4d534149||message->cbData!=32||!message->lpData)return 0;
    std::string nonce(static_cast<const char*>(message->lpData),32);
    if(nonce.find_first_not_of("0123456789abcdef")!=std::string::npos)return 0;
    std::wstring name=L"Local\\MoleculeStudioAI-"+std::wstring(nonce.begin(),nonce.end());
    HANDLE mapping=OpenFileMappingW(FILE_MAP_READ|FILE_MAP_WRITE,FALSE,name.c_str());
    if(!mapping)return 0;
    char* bytes=static_cast<char*>(MapViewOfFile(mapping,FILE_MAP_READ|FILE_MAP_WRITE,0,0,capacity));
    CloseHandle(mapping);if(!bytes)return 0;
    DWORD size=0;std::memcpy(&size,bytes,sizeof(size));std::string reply;char ok=0;
    // aiContext also backs the in-app assistant. Preserve an outstanding request.
    auto doc=a.aiDocument;auto digest=a.aiDocumentDigest;auto selected=a.aiSelection;
    auto origin=a.aiOrigin;auto width=a.aiWidth;auto color=a.aiColor;
    try{
        if(size>capacity-5||a.reviewEditor||a.textEditor.active||!IsWindowEnabled(a.h))
            throw std::runtime_error("请先结束当前编辑或对话框，再读取画布");
        tinyxml2::XMLDocument xml;
        if(xml.Parse(bytes+5,size)!=tinyxml2::XML_SUCCESS||!xml.FirstChildElement("live"))
            throw std::runtime_error("无效的画布请求");
        auto root=xml.RootElement();auto scene=a.aiContext();
        // Include selection, viewport origin and style as well as document contents.
        std::ostringstream token;token.precision(17);
        token<<a.aiDocument<<'-'<<a.aiDocumentDigest<<'-'<<a.s.serial<<'-'<<a.aiOrigin.x<<'-'<<a.aiOrigin.y<<'-'<<std::hash<std::string>()(scene);
        if(root->Attribute("op","inspect")){
            tinyxml2::XMLDocument snapshot;snapshot.Parse(scene.c_str());
            snapshot.RootElement()->SetAttribute("revision",token.str().c_str());
            tinyxml2::XMLPrinter printer;snapshot.Print(&printer);reply=printer.CStr();
        }else if(root->Attribute("op","apply")||root->Attribute("op","gestures")){
            if(!root->Attribute("revision",token.str().c_str()))throw std::runtime_error("画布或选区已更改，请重新读取后再提交");
            if(root->Attribute("op","gestures")){
                auto gestures=root->FirstChildElement("gestures");if(!gestures)throw std::runtime_error("缺少手势计划");
                Session scratch;scratch.doc=a.s.doc;scratch.selected=a.s.selected;scratch.setView(a.s.view());scratch.refresh();
                scratch.graphicsWidth=a.s.graphicsWidth;scratch.graphicsColor=a.s.graphicsColor;
                runNativeGestures(scratch,gestures,a.aiOrigin);
                if(scratch.doc.digest()!=a.s.doc.digest()){
                    auto prepared=std::make_shared<Document>(scratch.doc);
                    auto err=a.s.submit(Command("AI 原生工具绘图",kInvalidateStructure|kInvalidateGeometry|kInvalidateAppearance,
                        [prepared](CommandContext& c){c.document=*prepared;return CommandResult::success();}),"AI 原生工具绘图");
                    if(!err.ok())throw std::runtime_error(err.message);
                }
                a.s.selected=scratch.selected;a.invalidate();reply="原生手势已应用";
            }else{
                auto result=root->FirstChildElement("result");if(!result)throw std::runtime_error("缺少绘图动作");
                tinyxml2::XMLPrinter printer;result->Accept(&printer);reply=a.applyAI(printer.CStr());
            }
        }else throw std::runtime_error("未知画布操作");
        if(reply.size()>capacity-5)throw std::runtime_error("画布响应超过传输上限");
        ok=1;
    }catch(const std::exception& e){reply=e.what();}
    a.aiDocument=doc;a.aiDocumentDigest=digest;a.aiSelection.swap(selected);a.aiOrigin=origin;a.aiWidth=width;a.aiColor=color;
    size=DWORD(reply.size());std::memcpy(bytes,&size,4);bytes[4]=ok;std::memcpy(bytes+5,reply.data(),size);
    UnmapViewOfFile(bytes);return 1;
}
