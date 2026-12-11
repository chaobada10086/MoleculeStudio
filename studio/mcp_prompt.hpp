#pragma once
#include "app_paths.hpp"
inline std::wstring mcpPowerShellLiteral(const std::wstring& value){
    std::wstring quoted=L"'";
    for(auto ch:value){quoted+=ch;if(ch==L'\'')quoted+=ch;}
    return quoted+L"'";
}
inline std::wstring mcpScriptArgument(const std::wstring& path){
    for(const auto* name:{L"LOCALAPPDATA",L"USERPROFILE",L"ProgramFiles"}){
        wchar_t root[32768]={};
        DWORD length=GetEnvironmentVariableW(name,root,32768);
        if(!length||length>=32768)continue;
        while(length&&(root[length-1]==L'\\'||root[length-1]==L'/'))--length;
        if(length&&path.size()>length&&path[length]==L'\\'&&
           CompareStringOrdinal(root,int(length),path.c_str(),int(length),TRUE)==CSTR_EQUAL)
            return std::wstring(L"(Join-Path $env:")+name+L" "+mcpPowerShellLiteral(path.substr(length+1))+L")";
    }
    return mcpPowerShellLiteral(path);
}
inline std::wstring mcpInstallInstructions(){
    const auto script=apppaths::assetFile(L"skills\\moleculestudio-draw\\scripts\\connect-mcp.ps1");
    return L"请在运行 MoleculeStudio 的这台电脑上接入本地 MCP。在 PowerShell 中执行下方命令，由当前安装生成完整的 stdio JSON 配置。已有安装 MCP SDK 的 Python 环境时，可在命令末尾加 -Python '该环境的 python.exe 完整路径'。\r\n\r\n"
        L"powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File "+mcpScriptArgument(script)+
        L"\r\n\r\n仅替换客户端配置中的 moleculestudio 条目，保留其他服务器。重新加载连接，然后调用 catalog(scope=direct) 验证。换电脑或移动绿色版后，请从该电脑上的 MoleculeStudio 重新复制，再生成配置。";
}
inline bool copyMcpInstructions(HWND h){
    auto text=mcpInstallInstructions();
    if(!OpenClipboard(h))return false;
    auto memory=GlobalAlloc(GMEM_MOVEABLE,(text.size()+1)*sizeof(wchar_t));
    bool ok=false;
    if(memory){auto target=GlobalLock(memory);if(target){memcpy(target,text.c_str(),(text.size()+1)*sizeof(wchar_t));GlobalUnlock(memory);
        ok=EmptyClipboard()&&SetClipboardData(CF_UNICODETEXT,memory);}if(!ok)GlobalFree(memory);}
    CloseClipboard();if(ok)MessageBoxW(h,L"MCP 接入命令和说明已复制。请粘贴到你自己的 Agent 对话中，让它完成安装和连接。",L"接入 MCP",MB_OK|MB_ICONINFORMATION);return ok;
}
