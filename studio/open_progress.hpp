#pragma once
#include <future>

namespace file_open {
constexpr uint64_t largeThreshold=10ULL*1024*1024;
inline bool large(const std::wstring& path){
    WIN32_FILE_ATTRIBUTE_DATA info={};
    return GetFileAttributesExW(path.c_str(),GetFileExInfoStandard,&info)&&
        !(info.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)&&
        ((uint64_t(info.nFileSizeHigh)<<32)|info.nFileSizeLow)>largeThreshold;
}
inline bool isCdxml(const std::wstring& filename){
    auto dot=filename.rfind(L'.');
    return dot!=std::wstring::npos&&_wcsicmp(filename.c_str()+dot,L".cdxml")==0;
}

struct PendingDocument {
    Document document;
    bool repaired=false;
    std::future<Error> worker;
};

inline HRESULT CALLBACK progressDialog(HWND hwnd,UINT message,WPARAM,LPARAM,LONG_PTR data){
    auto& pending=*reinterpret_cast<PendingDocument*>(data);
    const bool ready=pending.worker.wait_for(std::chrono::milliseconds(0))==std::future_status::ready;
    if(message==TDN_CREATED){
        if(auto button=GetDlgItem(hwnd,IDCANCEL))ShowWindow(button,SW_HIDE);
        SendMessageW(hwnd,TDM_SET_PROGRESS_BAR_MARQUEE,TRUE,32);
    }
    else if(message==TDN_TIMER&&ready)SendMessageW(hwnd,TDM_CLICK_BUTTON,IDCANCEL,0);
    else if(message==TDN_BUTTON_CLICKED&&!ready)return S_FALSE;
    return S_OK;
}

inline Error open(HWND owner,Session& session,const std::string& path,bool recovering=false,bool largeDraft=false){
    const auto filename=W(path);
    if(!largeDraft&&!(large(filename)&&(recovering||isCdxml(filename))))return session.open(path);

    owner=GetAncestor(owner,GA_ROOT);
    const auto name=filename.substr(filename.find_last_of(L"/\\")+1);
    if(!recovering){
        auto message=L"“"+name+L"”文件体积较大，打开可能需要较长时间。";
        studio_i18n::messageBox(owner,message.c_str(),L"打开大文件",MB_OK|MB_ICONINFORMATION);
    }
    PendingDocument pending;
    try{
        pending.worker=std::async(std::launch::async,[&]{
            return Session::readOpenDocument(path,pending.document,pending.repaired);
        });
        auto title=studio_i18n::tr(recovering?L"正在恢复备份":L"正在打开大文件");
        auto content=studio_i18n::tr(L"正在读取并解析文档，请稍候。");
        TASKDIALOGCONFIG config={};
        config.cbSize=sizeof(config);config.hwndParent=owner;config.pszWindowTitle=L"MoleculeStudio";
        config.pszMainInstruction=title.c_str();config.pszContent=content.c_str();
        config.dwFlags=TDF_POSITION_RELATIVE_TO_WINDOW|TDF_SHOW_MARQUEE_PROGRESS_BAR|TDF_CALLBACK_TIMER;
        // Use a hidden internal button to close from the timer after parsing.
        // The standard Close action is rejected while the worker owns the document.
        TASKDIALOG_BUTTON done={IDCANCEL,L"完成"};
        config.pButtons=&done;config.cButtons=1;config.pfCallback=progressDialog;
        config.lpCallbackData=reinterpret_cast<LONG_PTR>(&pending);
        using Show=HRESULT(WINAPI*)(const TASKDIALOGCONFIG*,int*,int*,BOOL*);
        auto dialog=reinterpret_cast<Show>(GetProcAddress(GetModuleHandleW(L"comctl32.dll"),"TaskDialogIndirect"));
        if(dialog)dialog(&config,nullptr,nullptr,nullptr);
        auto result=pending.worker.get();
        if(result.ok())session.installOpenDocument(path,std::move(pending.document),pending.repaired);
        return result;
    }catch(const std::exception& e){
        return Error(ErrorCode::InvalidArgument,e.what());
    }
}
}
