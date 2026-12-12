#pragma once
namespace brushworkspace {
inline bool isPainting(const std::wstring& path) {
    const wchar_t* ext=L".msbrush";
    const size_t length=wcslen(ext);
    return path.size()>=length&&_wcsicmp(path.c_str()+path.size()-length,ext)==0;
}

inline bool open(HWND owner,const std::wstring& path) {
    const auto exe=apppaths::assetFile(L"BrushWorkspace.exe");
    wchar_t host[32768]={};
    GetModuleFileNameW(nullptr,host,32768);
    auto args=L"\""+exe+L"\" --open \""+path+L"\" \""+host+L"\"";
    STARTUPINFOW startup={};startup.cb=sizeof(startup);
    PROCESS_INFORMATION process={};
    if(!CreateProcessW(exe.c_str(),&args[0],nullptr,nullptr,FALSE,0,nullptr,nullptr,&startup,&process)){
        studio_i18n::messageBox(owner,L"无法启动画笔工作区以打开 .msbrush 画稿。",L"打开画稿失败",MB_OK|MB_ICONERROR);
        return false;
    }
    CloseHandle(process.hThread);CloseHandle(process.hProcess);
    return true;
}
}

// The brush workspace returns an embedded drawing without taking over the clipboard.
inline void launchBrushWorkspace(HWND owner, integration::Session& session, bool gradient) {
    wchar_t temp[MAX_PATH], result[MAX_PATH];
    if (!GetTempPathW(MAX_PATH,temp) || !GetTempFileNameW(temp,L"msb",0,result)) return;
    std::wstring exe=apppaths::assetFile(L"BrushWorkspace.exe");
    std::wstring arguments=L"\""+exe+L"\" --editor \""+result+L"\""+(gradient?L" gradient":L"");
    STARTUPINFOW startup={}; startup.cb=sizeof(startup);
    PROCESS_INFORMATION process={};
    if (!CreateProcessW(exe.c_str(),&arguments[0],nullptr,nullptr,FALSE,0,nullptr,nullptr,&startup,&process)) {
        DeleteFileW(result); MessageBoxW(owner,L"无法启动画笔工作区。",L"MoleculeStudio",MB_ICONERROR); return;
    }
    CloseHandle(process.hThread);
    EnableWindow(owner,FALSE);
    DWORD signaled;
    do {
        signaled=MsgWaitForMultipleObjects(1,&process.hProcess,FALSE,INFINITE,QS_ALLINPUT);
        if(signaled==WAIT_OBJECT_0+1){MSG msg;while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){TranslateMessage(&msg);DispatchMessageW(&msg);}}
    } while(signaled==WAIT_OBJECT_0+1);
    DWORD code=1; GetExitCodeProcess(process.hProcess,&code);CloseHandle(process.hProcess);
    EnableWindow(owner,TRUE);SetActiveWindow(owner);
    if(code==0)try {
        auto xml=chemservice::read(result);
        if(!xml.empty()){
        // Fit the imported painting in the visible document, preserving its aspect ratio.
        tinyxml2::XMLDocument drawing;
        if(drawing.Parse(xml.c_str())!=tinyxml2::XML_SUCCESS)throw std::runtime_error("画稿格式无效");
        auto root=drawing.FirstChildElement("CDXML");
        auto page=root?root->FirstChildElement("page"):nullptr;
        auto object=page?page->FirstChildElement("embeddedobject"):nullptr;
        if(!page)throw std::runtime_error("画稿缺少页面");
        double width=page->DoubleAttribute("Width"),height=page->DoubleAttribute("Height");
        if(width<=0||height<=0)throw std::runtime_error("画稿尺寸无效");
        auto view=session.view();
        double factor=std::min(1.,std::min(view.deviceRadiusToDocument(session.renderView.widthPx*.7)/width,
                                          view.deviceRadiusToDocument(session.renderView.heightPx*.7)/height));
        auto center=view.center-Vec2(12,12);
        width*=factor*.5;height*=factor*.5;
        std::ostringstream box;box<<center.x-width<<' '<<center.y-height<<' '<<center.x+width<<' '<<center.y+height;
        if(object)object->SetAttribute("BoundingBox",box.str().c_str());
        else {std::vector<tinyxml2::XMLElement*> curves;
            for(auto item=page->FirstChildElement();item;item=item->NextSiblingElement()){
                if(!strcmp(item->Name(),"curve"))curves.push_back(item);
                else for(auto curve=item->FirstChildElement("curve");curve;curve=curve->NextSiblingElement("curve"))curves.push_back(curve);
            }
            for(auto curve:curves){
            for(auto key:{"MoleculeStudioPath","CurvePoints"}){
                auto coords=curve->Attribute(key);if(!coords)continue;
                std::istringstream input(coords);std::ostringstream output;output.precision(12);
                double x,y;while(input>>x>>y)output<<center.x-width+x*factor<<' '<<center.y-height+y*factor<<' ';
                curve->SetAttribute(key,output.str().c_str());
            }
            curve->SetAttribute("LineWidth",factor*curve->DoubleAttribute("LineWidth",1));
        }
        }
        tinyxml2::XMLPrinter printer;drawing.Print(&printer);xml=printer.CStr();
        auto err=studioio::pastePayload(session,RegisterClipboardFormatW(L"ChemDraw XML"),xml,true);
        if(err.ok()&&!object){session.selected.clear();session.refresh();}
        if(!err.ok())MessageBoxW(owner,W(err.message).c_str(),L"MoleculeStudio",MB_ICONERROR);
        }
    }catch(const std::exception& e){MessageBoxW(owner,W(e.what()).c_str(),L"MoleculeStudio",MB_ICONERROR);}
    DeleteFileW(result);
}
