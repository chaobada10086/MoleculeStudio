#pragma once
// Each service lane owns one reusable process. Auto-reset events hand off the input
// and result files only after their writer has closed them.
namespace chemservice {
class CleanupWorker {
    HANDLE process=nullptr, request=nullptr, done=nullptr;
    std::wstring prefix, configuration;
    const int lane;
    std::atomic<bool> busy{false};
    struct Release { std::atomic<bool>& flag; ~Release(){flag.store(false);} };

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
            DeleteFileW((prefix+L".out.large").c_str());
            prefix.clear();
        }
    }
    bool start(){
        auto dir=apppaths::exeDir(), ini=apppaths::settingsFile(L"chemistry_backend.ini");
        wchar_t python[32768]={}, runtime[32768]={},temp[32768]={};
        chemistryPython(ini,python,32768);
        GetPrivateProfileStringW(L"Backend",L"RuntimeDirectory",dir.c_str(),runtime,32768,ini.c_str());
        auto cwd=relativeTo(dir,runtime);
        auto command=L"\""+relativeTo(dir,python)+L"\" -X utf8 -c \"import sys; sys.path.insert(0, sys.argv[1]); import chemistry_open as c; c._warm_lane=int(sys.argv[2]); c.conversion_worker(*sys.argv[3:])\" \""+cwd+L"\" ";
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
        command+=std::to_wstring(lane)+L" "+std::to_wstring(GetCurrentProcessId())+L" "+name+L" \""+prefix+L"\"";
        STARTUPINFOW si={};si.cb=sizeof(si);PROCESS_INFORMATION pi={};
        if(!CreateProcessW(nullptr,&command[0],nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,cwd.c_str(),&si,&pi)){stop();return false;}
        CloseHandle(pi.hThread);process=pi.hProcess;return true;
    }
public:
    explicit CleanupWorker(int index):lane(index){}
    ~CleanupWorker(){stop();}
    void warm(){
        if(busy.exchange(true))return;
        Release release{busy};
        try{start();}catch(...){stop();}
    }
    // false means the configured runtime lacks worker support or exited.
    bool attempt(HWND owner,const std::string& input,std::string* output,bool& success,const std::atomic<bool>* cancellation,
                 DWORD limit,std::function<void()> largeNotice,bool waitIfBusy=false){
        ULONGLONG waitStart=GetTickCount64();
        while(busy.exchange(true)){
            if(!waitIfBusy)return false;
            bool cancel=(owner&&(GetAsyncKeyState(VK_ESCAPE)&1))||(cancellation&&cancellation->load());
            if(cancel||GetTickCount64()-waitStart>=limit){
                *output=cancel?"已取消化学服务":"开源化学计算超时";
                success=false;
                return true;
            }
            if(owner){
                MSG msg;
                while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){
                    if(msg.message==WM_QUIT){PostQuitMessage(int(msg.wParam));*output="已取消化学服务";success=false;return true;}
                    if(msg.message==WM_KEYDOWN&&msg.wParam==VK_ESCAPE){*output="已取消化学服务";success=false;return true;}
                    TranslateMessage(&msg);DispatchMessageW(&msg);
                }
            }
            Sleep(5);
        }
        Release release{busy};
        if(!start())return false;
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
                if(largeNotice&&GetFileAttributesW((prefix+L".out.large").c_str())!=INVALID_FILE_ATTRIBUTES){
                    largeNotice();largeNotice={};
                }
                bool cancel=(owner&&(GetAsyncKeyState(VK_ESCAPE)&1))||(cancellation&&cancellation->load());
                MSG msg;
                while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){
                    if(msg.message==WM_QUIT){PostQuitMessage(int(msg.wParam));cancel=true;break;}
                    if(msg.message==WM_KEYDOWN&&msg.wParam==VK_ESCAPE){cancel=true;break;}
                    TranslateMessage(&msg);DispatchMessageW(&msg);
                }
                if(cancel||GetTickCount64()-startTime>=limit){
                    stop();*output=cancel?"已取消化学服务":"开源化学计算超时";success=false;handled=true;break;
                }
            }
        }catch(const std::exception&){/* Retry using the one-shot service. */}
        if(!handled)stop();
        if(!prefix.empty()){
            DeleteFileW((prefix+L".in").c_str());
            DeleteFileW((prefix+L".out").c_str());
            DeleteFileW((prefix+L".out.large").c_str());
        }
        if(enabled&&IsWindow(owner))EnableWindow(owner,TRUE);
        return handled;
    }
};
// Shared ownership keeps a pending background request alive during shutdown.
// A busy lane falls back to an isolated request instead of queueing the UI.
inline std::shared_ptr<CleanupWorker> serviceLane(int lane){
    static const std::shared_ptr<CleanupWorker> workers[]={
        std::make_shared<CleanupWorker>(0),std::make_shared<CleanupWorker>(1),std::make_shared<CleanupWorker>(2)};
    return workers[lane];
}
inline CleanupWorker& drawingWorker(){return *serviceLane(0);}
inline void warmServices(){
    auto drawing=serviceLane(0),analysis=serviceLane(1),spectra=serviceLane(2);
    try{
        std::thread([drawing,analysis,spectra]{
            drawing->warm();
            Sleep(550);analysis->warm();
            Sleep(950);spectra->warm();
        }).detach();
    }catch(...){/* On-demand launch remains available. */}
}
inline bool run(HWND owner,const std::string& input,const std::string& inMime,const std::string& outMime,
                const std::string& action,std::string* output,const std::atomic<bool>* cancel=nullptr,
                std::function<void()> notice={}){
    if(cancel&&cancel->load()){*output="已取消化学服务";return false;}
    bool nmr=action.compare(0,3,"nmr")==0||action.compare(0,5,"spin;")==0||action.compare(0,12,"correlation;")==0;
    bool auxiliary=action=="conformer3d"||action=="trace_image"||action.compare(0,11,"properties;")==0||
                   action.compare(0,9,"import3d;")==0||action.compare(0,9,"export3d;")==0;
    auto worker=serviceLane(nmr?2:auxiliary?1:0);
    bool success=false;
    if(worker->attempt(owner,action+"\n"+inMime+"\n"+outMime+"\n"+input,output,success,cancel,
                       nmr?300000:action=="conformer3d"?30000:35000,notice,nmr))return success;
    return runOnce(owner,input,inMime,outMime,action,output,cancel,notice);
}
inline bool runDrawing(HWND owner,const std::string& input,const std::string& inMime,const std::string& outMime,const std::string& action,std::string* output){
    return run(owner,input,inMime,outMime,action,output);
}
}
