#pragma once
inline std::wstring mcpInstallInstructions(){
    wchar_t exe[32768]={},local[32768]={};GetModuleFileNameW(nullptr,exe,32768);GetEnvironmentVariableW(L"LOCALAPPDATA",local,32768);
    std::wstring script=exe;script.resize(script.find_last_of(L"\\/")+1);script+=L"skills/moleculestudio-draw/scripts/moleculestudio_mcp.py";
    std::wstring env=std::wstring(local)+L"/MoleculeStudio/mcp-venv";
    for(auto p:{&script,&env})std::replace(p->begin(),p->end(),L'\\',L'/');
    auto quote=[](std::wstring path){std::wstring out=L"'";for(auto ch:path){out+=ch;if(ch==L'\'')out+=ch;}return out+L"'";};
    std::wstring python=env+L"/Scripts/python.exe";
    return L"请在这台 Windows 电脑上为当前 Agent 安装并接入 MoleculeStudio MCP。请实际执行安装和连接测试。先检查脚本路径和已有配置，复用现有环境或用本机 Python 3.10+ 创建独立环境。以下为 PowerShell 命令，请使用支持 venv 的独立 Python，避免修改软件内置环境。若没有可用版本，请先确认安装方式。\r\n\r\n"
        L"$server = "+quote(script)+L"\r\n$venv = "+quote(env)+L"\r\n$python = Join-Path $venv 'Scripts/python.exe'\r\n"
        L"if (!(Test-Path -LiteralPath $python)) {\r\n  if (Get-Command py -ErrorAction SilentlyContinue) { py -3 -m venv $venv }\r\n  elseif (Get-Command python -ErrorAction SilentlyContinue) { python -m venv $venv }\r\n  else { throw '请用独立 Python 的完整路径运行 -m venv $venv' }\r\n}\r\n& $python -m pip install 'mcp>=1,<2'\r\n& $python $server --print-config\r\n\r\n"
        L"将脚本输出的配置合并到当前 Agent 的 MCP 设置，保留其他服务器。支持 stdio 的客户端也可使用以下配置。\r\n"
        L"{\"mcpServers\":{\"moleculestudio\":{\"command\":\""+python+L"\",\"args\":[\""+script+L"\"]}}}\r\n\r\n"
        L"重新加载连接，列出工具并调用 catalog 验证。告知我安装位置、连接状态，以及是否需要重启客户端。";
}
inline bool copyMcpInstructions(HWND h){
    auto text=mcpInstallInstructions();
    if(!OpenClipboard(h))return false;
    auto memory=GlobalAlloc(GMEM_MOVEABLE,(text.size()+1)*sizeof(wchar_t));
    bool ok=false;
    if(memory){auto target=GlobalLock(memory);if(target){memcpy(target,text.c_str(),(text.size()+1)*sizeof(wchar_t));GlobalUnlock(memory);
        ok=EmptyClipboard()&&SetClipboardData(CF_UNICODETEXT,memory);}if(!ok)GlobalFree(memory);}
    CloseClipboard();if(ok)MessageBoxW(h,L"安装提示词和 MCP 配置已复制成功。请粘贴到你自己的 Agent 对话中，让它完成安装和连接。",L"接入 MCP",MB_OK|MB_ICONINFORMATION);return ok;
}
