#pragma once
#include <shlobj.h>

namespace store_shortcut {
inline bool redirect(const std::wstring& linkPath,const std::wstring& alias,const std::wstring& applicationId){
    IShellLinkW* link=nullptr;
    if(FAILED(CoCreateInstance(CLSID_ShellLink,nullptr,CLSCTX_INPROC_SERVER,IID_IShellLinkW,reinterpret_cast<void**>(&link))))return false;
    IPersistFile* file=nullptr;
    bool saved=false;
    if(SUCCEEDED(link->QueryInterface(IID_IPersistFile,reinterpret_cast<void**>(&file)))){
        if(SUCCEEDED(file->Load(linkPath.c_str(),STGM_READWRITE))){
            wchar_t target[32768]={},arguments[32768]={};
            if(SUCCEEDED(link->GetPath(target,32768,nullptr,SLGP_RAWPATH))&&SUCCEEDED(link->GetArguments(arguments,32768))){
                std::wstring path(target),args(arguments);
                auto leaf=path.substr(path.find_last_of(L"/\\")+1);
                auto expected=L"shell:AppsFolder\\"+applicationId;
                auto quoted=L"\""+expected+L"\"";
                if(_wcsicmp(leaf.c_str(),L"explorer.exe")==0&&
                   (_wcsicmp(args.c_str(),expected.c_str())==0||_wcsicmp(args.c_str(),quoted.c_str())==0)&&
                   SUCCEEDED(link->SetPath(alias.c_str()))&&SUCCEEDED(link->SetArguments(L""))&&
                   SUCCEEDED(link->SetWorkingDirectory(alias.substr(0,alias.find_last_of(L"/\\")).c_str()))){
                    link->SetIconLocation(alias.c_str(),0);
                    saved=SUCCEEDED(file->Save(linkPath.c_str(),TRUE));
                    if(saved)SHChangeNotify(SHCNE_UPDATEITEM,SHCNF_PATHW,linkPath.c_str(),nullptr);
                }
            }
        }
        file->Release();
    }
    link->Release();
    return saved;
}

inline void repairLegacyLinks(){
    if(!apppaths::packaged())return;
    const auto alias=apppaths::localAppDataDir()+L"\\Microsoft\\WindowsApps\\MoleculeStudio.Store.exe";
    if(GetFileAttributesW(alias.c_str())==INVALID_FILE_ATTRIBUTES)return;
    using Query=LONG (WINAPI*)(UINT32*,PWSTR);
    const auto query=reinterpret_cast<Query>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"),"GetCurrentApplicationUserModelId"));
    wchar_t id[256]={};UINT32 length=256;
    if(!query||query(&length,id)!=ERROR_SUCCESS)return;
    PWSTR folder=nullptr;
    if(FAILED(SHGetKnownFolderPath(FOLDERID_Desktop,0,nullptr,&folder)))return;
    const std::wstring directory(folder);CoTaskMemFree(folder);
    WIN32_FIND_DATAW item={};
    HANDLE matches=FindFirstFileW((directory+L"\\MoleculeStudio*.lnk").c_str(),&item);
    if(matches==INVALID_HANDLE_VALUE)return;
    do{
        if(!(item.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY))redirect(directory+L"\\"+item.cFileName,alias,id);
    }while(FindNextFileW(matches,&item));
    FindClose(matches);
}
}
