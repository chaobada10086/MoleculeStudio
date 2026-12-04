#pragma once
// Verify skill export and the two links on the About page.
void App::skillUpdateCheck(const std::string& dir){
    auto require=[](bool ok,const char* why){if(!ok)throw std::runtime_error(why);};
    std::wstring base=W(dir),target=base+L"\\skill-export";
    skillexport::removeTree(target);skillexport::ensureDirectory(target);
    SetEnvironmentVariableW(L"MOLECULE_STUDIO_SKILL_EXPORT_DIR",target.c_str());
    showSettings(1);
    auto& sw=settingsWindow;
    require(IsWindow(sw.hwnd),"settings window created");
    auto insideClient=[&](int id){
        RECT control,client;if(!GetDlgItem(sw.hwnd,id))return false;
        GetWindowRect(GetDlgItem(sw.hwnd,id),&control);MapWindowPoints(nullptr,sw.hwnd,(POINT*)&control,2);
        GetClientRect(sw.hwnd,&client);
        return control.left>=0&&control.top>=0&&control.right<=client.right+1&&control.bottom<=client.bottom+1;
    };
    require(IsWindowVisible(GetDlgItem(sw.hwnd,927))&&insideClient(927),"skill export button visible inside the AI page");
    require(!GetDlgItem(sw.hwnd,928),"updater button removed");
    SendMessageW(sw.hwnd,WM_COMMAND,MAKEWPARAM(927,BN_CLICKED),0);
    std::wstring exported=target+L"\\moleculestudio-draw\\SKILL.md";
    require(GetFileAttributesW(exported.c_str())!=INVALID_FILE_ATTRIBUTES,"skill export writes SKILL.md");
    auto source=skillexport::listFiles(skillexport::builtinSkillDir());
    auto copied=skillexport::listFiles(target+L"\\moleculestudio-draw");
    require(!source.empty()&&source.size()==copied.size(),"exported skill keeps every file");
    for(size_t i=0;i<source.size()&&i<copied.size();++i){
        require(source[i].first==copied[i].first,"exported skill keeps relative paths");
        std::string a,b;require(skillexport::sha256File(source[i].second,&a)&&skillexport::sha256File(copied[i].second,&b)&&a==b,"exported skill bytes match the built-in copy");
    }
    sw.select(8);
    require(sw.category==8,"update page can be selected");
    require(insideClient(sw.kStorePage)&&insideClient(983)&&insideClient(984),"about links fit inside the page");
    auto savedHandler=sw.openProjectLink;
    std::wstring opened;
    sw.openProjectLink=[&](const wchar_t* url){opened=url;return true;};
    SendMessageW(GetDlgItem(sw.hwnd,sw.kStorePage),BM_CLICK,0,0);
    require(opened==L"https://apps.microsoft.com/detail/9nc68npqh23x","Store button opens verified product");
    SendMessageW(GetDlgItem(sw.hwnd,984),BM_CLICK,0,0);
    require(opened==L"https://github.com/chaobada10086/MoleculeStudio","GitHub button opens project");
    sw.openProjectLink=savedHandler;
    {   // Visual evidence: capture the update page so the button styling can be reviewed.
        RECT wr;GetWindowRect(sw.hwnd,&wr);
        int width=wr.right-wr.left,height=wr.bottom-wr.top;
        HDC screen=GetDC(nullptr),memory=CreateCompatibleDC(screen);
        HBITMAP bitmap=CreateCompatibleBitmap(screen,width,height);
        HGDIOBJ previous=SelectObject(memory,bitmap);
        PrintWindow(sw.hwnd,memory,2);
        SelectObject(memory,previous);DeleteDC(memory);ReleaseDC(nullptr,screen);
        Bitmap shot(bitmap,nullptr);
        CLSID encoder={0x557cf406,0x1a04,0x11d3,{0x9a,0x73,0x00,0x00,0xf8,0x1e,0xf3,0x2e}};
        shot.Save((W(dir)+L"\\settings-update-page.png").c_str(),&encoder,nullptr);
        DeleteObject(bitmap);
        require(GetFileAttributesW((W(dir)+L"\\settings-update-page.png").c_str())!=INVALID_FILE_ATTRIBUTES,"settings screenshot written");
    }
    SetEnvironmentVariableW(L"MOLECULE_STUDIO_SKILL_EXPORT_DIR",nullptr);
    sw.select(1);ShowWindow(sw.hwnd,SW_HIDE);
    std::ofstream(dir+"/skill-update-checks.json")<<"{\"skill_export\":true,\"skill_hash_matches\":true,\"store_link\":true,\"github_link\":true,\"update_category\":true}";
}
