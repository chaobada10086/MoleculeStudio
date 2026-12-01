#pragma once
#include "app_paths.hpp"
namespace recovery {
inline std::wstring folder(){return apppaths::dataFile(L"AutoSave");}
inline int get(const wchar_t* key,int def){return GetPrivateProfileIntW(L"Options",key,def,apppaths::dataFile(L"recovery.ini").c_str());}
inline void put(const wchar_t* key,int value){
    if(!WritePrivateProfileStringW(L"Options",key,std::to_wstring(value).c_str(),apppaths::dataFile(L"recovery.ini").c_str()))throw std::runtime_error("无法写入设置");
}
inline ULONGLONG ticks(FILETIME t){return (ULONGLONG(t.dwHighDateTime)<<32)|t.dwLowDateTime;}
inline void prune(){
    struct Entry{std::wstring path;ULONGLONG time,size;};
    std::vector<Entry> files;WIN32_FIND_DATAW d;auto dir=folder()+L"\\";
    HANDLE search=FindFirstFileW((dir+L"????" L"-??" L"-??_??" L"-??" L"-??" L"-*.r62doc").c_str(),&d);
    if(search==INVALID_HANDLE_VALUE)return;
    ULONGLONG total=0;
    do{if(d.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))continue;
       auto size=(ULONGLONG(d.nFileSizeHigh)<<32)|d.nFileSizeLow;
       files.push_back({dir+d.cFileName,ticks(d.ftLastWriteTime),size});total+=size;
    }while(FindNextFileW(search,&d));FindClose(search);
    std::sort(files.begin(),files.end(),[](const Entry&a,const Entry&b){return a.time<b.time||(a.time==b.time&&a.path<b.path);});
    FILETIME now;GetSystemTimeAsFileTime(&now);auto age=ULONGLONG(get(L"days",365))*864000000000ULL;
    size_t count=files.size(),limit=get(L"count",1000);auto bytes=ULONGLONG(get(L"mb",512))*1048576;
    for(auto& f:files)if(count>limit||total>bytes||(age&&ticks(now)>f.time&&ticks(now)-f.time>age))
        if(DeleteFileW(f.path.c_str())){--count;total-=f.size;}
}
inline bool snapshot(Session& s){
    if(!apppaths::createDirectoryTree(folder()))return false;
    SYSTEMTIME t;GetLocalTime(&t);wchar_t stamp[100];static unsigned serial=0;
    swprintf(stamp,100,L"%04u-%02u-%02u_%02u-%02u-%02u-%03u-%lu-%u.r62doc",t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond,t.wMilliseconds,GetCurrentProcessId(),++serial);
    std::ostringstream out;if(!r62::integration::saveSafeNative(s.doc,out).ok())return false;
    auto data=out.str();if(data.size()>ULONGLONG(get(L"mb",512))*1048576)return false;
    auto target=folder()+L"\\"+stamp,temp=target+L".tmp";
    FILE* fp=_wfopen(temp.c_str(),L"wb");if(!fp)return false;
    bool ok=fwrite(data.data(),1,data.size(),fp)==data.size();ok=fclose(fp)==0&&ok;
    if(ok&&MoveFileW(temp.c_str(),target.c_str()))return true;
    DeleteFileW(temp.c_str());return false;
}
}
