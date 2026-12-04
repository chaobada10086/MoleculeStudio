#pragma once
inline std::wstring mcpInstallInstructions(){
    wchar_t exe[32768]={};GetModuleFileNameW(nullptr,exe,32768);
    std::wstring script=exe;script.resize(script.find_last_of(L"\\/")+1);script+=L"skills/moleculestudio-draw/scripts/connect-mcp.ps1";
    std::wstring quoted=L"'";for(auto ch:script){quoted+=ch;if(ch==L'\'')quoted+=ch;}quoted+=L"'";
    return L"请为当前 Agent 接入 MoleculeStudio MCP。在 PowerShell 中运行以下命令，使用输出的完整 JSON 配置本地 stdio 服务。已有安装 MCP SDK 的 Python 环境时，可在命令末尾加 -Python '该环境的 python.exe 完整路径'。\r\n\r\n"
        L"powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File "+quoted+L"\r\n\r\n保留客户端已有的其他服务器，重新加载 MoleculeStudio 连接，然后列出工具并调用 catalog(scope=direct) 验证。";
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
