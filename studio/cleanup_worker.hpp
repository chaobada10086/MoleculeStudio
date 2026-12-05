#pragma once
// The GUI thread owns one lazy worker. Auto-reset events hand off the input
// and result files only after their writer has closed them.
namespace chemservice {
class CleanupWorker {
    HANDLE process=nullptr, request=nullptr, done=nullptr;
    std::wstring prefix, configuration;
    bool busy=false;

    void stop(){
        if(process){
            if(WaitForSingleObject(process,0)==WAIT_TIMEOUT){
                TerminateProcess(process,1);
                WaitForSingleObject(process,INFINITE);
            }
            CloseHandle(process);
            process=nullptr;
        }
        if(request){CloseHandle(request);request=nullptr;}
        if(done){CloseHandle(done);done=nullptr;}
        if(!prefix.empty()){
            DeleteFileW((prefix+L".in").c_str());
            DeleteFileW((prefix+L".out").c_str());
            prefix.clear();
        }
    }
    bool start(){
        auto dir=apppaths::exeDir(), ini=apppaths::settingsFile(L"chemistry_backend.ini");
        wchar_t python[32768]={}, runtime[32768]={},temp[32768]={};
        chemistryPython(ini,python,32768);
        GetPrivateProfileStringW(L"Backend",L"RuntimeDirectory",dir.c_str(),runtime,32768,ini.c_str());
        auto cwd=relativeTo(dir,runtime);
        auto command=L"\""+relativeTo(dir,python)+L"\" -X utf8 -c \"import sys; sys.path.insert(0, sys.argv[1]); from chemistry_open import cleanup_worker; cleanup_worker(*sys.argv[2:])\" \""+cwd+L"\" ";
        if(process && command==configuration && WaitForSingleObject(process,0)==WAIT_TIMEOUT)return true;
        stop();
        GUID guid; wchar_t uuid[64]={};
        DWORD len=GetTempPathW(32768,temp);
        if(!len||len>=32768||FAILED(CoCreateGuid(&guid))||!StringFromGUID2(guid,uuid,64))return false;
        std::wstring name=std::wstring(L"Local\\MoleculeStudioClean-")+uuid;
        prefix=std::wstring(temp)+L"MoleculeStudioClean-"+uuid;
        request=CreateEventW(nullptr,FALSE,FALSE,(name+L"-request").c_str());
        done=CreateEventW(nullptr,FALSE,FALSE,(name+L"-done").c_str());
        if(!request||!done){stop();return false;}
        configuration=command;
        command+=std::to_wstring(GetCurrentProcessId())+L" "+name+L" \""+prefix+L"\"";
        STARTUPINFOW si={};si.cb=sizeof(si);PROCESS_INFORMATION pi={};
        if(!CreateProcessW(nullptr,&command[0],nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,cwd.c_str(),&si,&pi)){stop();return false;}
        CloseHandle(pi.hThread);process=pi.hProcess;return true;
    }
public:
    ~CleanupWorker(){stop();}
    // false means the configured runtime lacks worker support or exited.
    bool attempt(HWND owner,const std::string& input,std::string* output,bool& success){
        if(busy||!start())return false;
        busy=true;
        bool handled=false;
        bool enabled=owner&&IsWindowEnabled(owner);
        if(enabled){EnableWindow(owner,FALSE);GetAsyncKeyState(VK_ESCAPE);}
        try{
            write(prefix+L".in",input);
            if(!SetEvent(request))throw std::runtime_error("无法通知整理进程");
            HANDLE handles[]={done,process};
            ULONGLONG startTime=GetTickCount64();
            for(;;){
                DWORD wait=MsgWaitForMultipleObjects(2,handles,FALSE,30,QS_ALLINPUT);
                if(wait==WAIT_OBJECT_0){
                    auto result=read(prefix+L".out");
                    if(result.empty())break;
                    success=result.front()=='0';*output=result.substr(1);handled=true;break;
                }
                if(wait==WAIT_OBJECT_0+1||wait==WAIT_FAILED)break;
                bool cancel=owner&&(GetAsyncKeyState(VK_ESCAPE)&1);
                MSG msg;
                while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){
                    if(msg.message==WM_QUIT){PostQuitMessage(int(msg.wParam));cancel=true;break;}
                    if(msg.message==WM_KEYDOWN&&msg.wParam==VK_ESCAPE){cancel=true;break;}
                    TranslateMessage(&msg);DispatchMessageW(&msg);
                }
                if(cancel||GetTickCount64()-startTime>=35000){
                    stop();*output=cancel?"已取消化学服务":"开源化学计算超时";success=false;handled=true;break;
                }
            }
        }catch(const std::exception&){/* Retry using the one-shot service. */}
        if(!handled)stop();
        if(!prefix.empty()){
            DeleteFileW((prefix+L".in").c_str());
            DeleteFileW((prefix+L".out").c_str());
        }
        if(enabled&&IsWindow(owner))EnableWindow(owner,TRUE);
        busy=false;
        return handled;
    }
};
inline bool runCleanup(HWND owner,const std::string& input,std::string* output){
    static thread_local CleanupWorker worker;
    bool success=false;
    if(worker.attempt(owner,input,output,success))return success;
    return run(owner,input,"text/xml","text/xml","clean",output);
}
}
