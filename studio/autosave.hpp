#pragma once
#include "app_paths.hpp"
namespace recovery {
inline std::wstring folder(){return apppaths::dataFile(L"AutoSave");}
inline int get(const wchar_t* key,int def){return GetPrivateProfileIntW(L"Options",key,def,apppaths::dataFile(L"recovery.ini").c_str());}
inline std::map<std::wstring,int> readOptions(){
    std::map<std::wstring,int> values;
    auto path=apppaths::dataFile(L"recovery.ini");
    std::vector<wchar_t> buf(8192,L'\0');
    for(;;){
        DWORD n=GetPrivateProfileSectionW(L"Options",buf.data(),DWORD(buf.size()),path.c_str());
        if(n==0)return values;
        if(n<buf.size()-2||buf.size()>=262144)break;
        buf.resize(buf.size()*2,L'\0');
    }
    for(const wchar_t* p=buf.data();*p;p+=wcslen(p)+1){
        const wchar_t* eq=wcschr(p,L'=');
        if(!eq||eq==p)continue;
        std::wstring k(p,eq);
        for(auto& c:k)c=std::towlower(c);
        values[std::move(k)]=_wtoi(eq+1);
    }
    return values;
}
inline int getFrom(const std::map<std::wstring,int>& opts,const wchar_t* key,int def){
    std::wstring k=key?key:L"";
    for(auto& c:k)c=std::towlower(c);
    auto it=opts.find(k);
    return it==opts.end()?def:it->second;
}
inline void put(const wchar_t* key,int value){
    if(!WritePrivateProfileStringW(L"Options",key,std::to_wstring(value).c_str(),apppaths::dataFile(L"recovery.ini").c_str()))throw std::runtime_error("无法写入设置");
}
inline ULONGLONG ticks(FILETIME t){return (ULONGLONG(t.dwHighDateTime)<<32)|t.dwLowDateTime;}
inline bool isRecoveryDocument(const wchar_t* name){
    const auto ext=wcsrchr(name,L'.');
    return ext&&(_wcsicmp(ext,L".molstudio")==0||_wcsicmp(ext,L".r62doc")==0);
}
inline void prune(){
    struct Entry{std::wstring path;ULONGLONG time,size;};
    std::vector<Entry> files;WIN32_FIND_DATAW d;auto dir=folder()+L"\\";
    HANDLE search=FindFirstFileW((dir+L"????" L"-??" L"-??_??" L"-??" L"-??" L"-*.*").c_str(),&d);
    if(search==INVALID_HANDLE_VALUE)return;
    ULONGLONG total=0;
    do{if((d.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))||!isRecoveryDocument(d.cFileName))continue;
       auto size=(ULONGLONG(d.nFileSizeHigh)<<32)|d.nFileSizeLow;
       files.push_back({dir+d.cFileName,ticks(d.ftLastWriteTime),size});total+=size;
    }while(FindNextFileW(search,&d));FindClose(search);
    std::sort(files.begin(),files.end(),[](const Entry&a,const Entry&b){return a.time<b.time||(a.time==b.time&&a.path<b.path);});
    FILETIME now;GetSystemTimeAsFileTime(&now);auto age=ULONGLONG(get(L"days",365))*864000000000ULL;
    size_t count=files.size(),limit=get(L"count",1000);auto bytes=ULONGLONG(get(L"mb",512))*1048576;
    for(auto& f:files)if(count>limit||total>bytes||(age&&ticks(now)>f.time&&ticks(now)-f.time>age))
        if(DeleteFileW(f.path.c_str())){--count;total-=f.size;}
}
inline HANDLE claim(const std::wstring& path){
    // Exclusive for the lifetime of the editor. Windows releases it after a crash.
    return CreateFileW((path+L".lock").c_str(),GENERIC_READ|DELETE,0,nullptr,OPEN_ALWAYS,
                       FILE_ATTRIBUTE_TEMPORARY|FILE_FLAG_DELETE_ON_CLOSE,nullptr);
}
struct Draft {
    std::wstring path;
    HANDLE lock=INVALID_HANDLE_VALUE;
    ~Draft(){release();}
    void release(){if(lock!=INVALID_HANDLE_VALUE)CloseHandle(lock);lock=INVALID_HANDLE_VALUE;path.clear();}
    void discard(){
        if(lock!=INVALID_HANDLE_VALUE){
            DeleteFileW(path.c_str());
            DeleteFileW((path+L".large").c_str());
        }
        release();
    }
    bool attach(const std::wstring& name){
        lock=claim(name);
        if(lock==INVALID_HANDLE_VALUE)return false;
        path=name;return true;
    }
    bool create(std::wstring title){
        if(lock!=INVALID_HANDLE_VALUE)return true;
        GUID id;wchar_t guid[40]={};
        if(FAILED(CoCreateGuid(&id))||!StringFromGUID2(id,guid,40)||!apppaths::createDirectoryTree(folder()))return false;
        title=title.substr(0,60);
        for(auto& c:title)if(c<32||wcschr(L"\\/:*?\"<>|",c))c=L'_';
        return attach(folder()+L"\\draft-"+guid+L"-"+title+L".molstudio");
    }
};
struct Entry {std::wstring path,title; SYSTEMTIME time; ULONGLONG stamp;bool large;};
inline std::vector<Entry> pending(){
    std::vector<Entry> result;
    WIN32_FIND_DATAW f;auto dir=folder()+L"\\";
    auto it=FindFirstFileW((dir+L"draft-{*}-*.*").c_str(),&f);
    if(it==INVALID_HANDLE_VALUE)return result;
    do{
        std::wstring name=f.cFileName, path=dir+name;auto split=name.find(L"}-");
        if(split==std::wstring::npos||(f.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))||!isRecoveryDocument(f.cFileName))continue;
        HANDLE lock=claim(path);if(lock==INVALID_HANDLE_VALUE)continue;
        CloseHandle(lock);FILETIME local;SYSTEMTIME time={};
        FileTimeToLocalFileTime(&f.ftLastWriteTime,&local);FileTimeToSystemTime(&local,&time);
        bool large=((ULONGLONG(f.nFileSizeHigh)<<32)|f.nFileSizeLow)>file_open::largeThreshold||
                   GetFileAttributesW((path+L".large").c_str())!=INVALID_FILE_ATTRIBUTES;
        result.push_back({path,name.substr(split+2,name.rfind(L'.')-split-2),time,ticks(f.ftLastWriteTime),large});
    }while(FindNextFileW(it,&f));
    FindClose(it);
    std::sort(result.begin(),result.end(),[](const Entry& a,const Entry& b){return a.stamp>b.stamp;});
    return result;
}
inline bool writeSnapshot(const r62::core::Document& document,const std::string& sourcePath,const std::wstring& draft){
    if(!apppaths::createDirectoryTree(folder()))return false;
    SYSTEMTIME t;GetLocalTime(&t);wchar_t stamp[100];static std::atomic<unsigned> serial{0};
    swprintf(stamp,100,L"%04u-%02u-%02u_%02u-%02u-%02u-%03u-%lu-%u.molstudio",t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond,t.wMilliseconds,GetCurrentProcessId(),++serial);
    std::ostringstream out;if(!r62::integration::saveSafeNative(document,out).ok())return false;
    auto data=out.str();if(data.size()>ULONGLONG(get(L"mb",512))*1048576)return false;
    auto target=folder()+L"\\"+stamp;
    const auto& destination=draft.empty()?target:draft;auto temp=destination+L".tmp";
    FILE* fp=_wfopen(temp.c_str(),L"wb");if(!fp)return false;
    bool ok=fwrite(data.data(),1,data.size(),fp)==data.size();ok=fclose(fp)==0&&ok;
    if(ok&&MoveFileExW(temp.c_str(),destination.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)){
        if(!draft.empty()){
            if(!sourcePath.empty()&&file_open::large(W(sourcePath))){
                HANDLE marker=CreateFileW((draft+L".large").c_str(),GENERIC_WRITE,0,nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
                if(marker!=INVALID_HANDLE_VALUE)CloseHandle(marker);
            }
            CopyFileW(draft.c_str(),target.c_str(),TRUE);
        }
        return true;
    }
    DeleteFileW(temp.c_str());return false;
}
inline bool snapshot(Session& s,const std::wstring& draft=L""){
    return writeSnapshot(s.doc,s.sourcePath,draft);
}
}
