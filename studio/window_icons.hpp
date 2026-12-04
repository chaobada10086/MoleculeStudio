#pragma once
#include <windows.h>
#include <commctrl.h>
#include <map>

namespace studio_icons {
inline HICON forSize(int pixels){
    struct Cache {
        std::map<int,HICON> icons;
        ~Cache(){for(const auto& entry:icons)DestroyIcon(entry.second);}
    };
    static Cache cache;
    auto found=cache.icons.find(pixels);
    if(found!=cache.icons.end())return found->second;
    auto icon=static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(1),IMAGE_ICON,pixels,pixels,LR_DEFAULTCOLOR));
    if(icon)cache.icons.emplace(pixels,icon);
    return icon;
}
inline void apply(HWND window,UINT dpi){
    if(auto small=forSize(GetSystemMetricsForDpi(SM_CXSMICON,dpi)))SendMessageW(window,WM_SETICON,ICON_SMALL,reinterpret_cast<LPARAM>(small));
    if(auto large=forSize(GetSystemMetricsForDpi(SM_CXICON,dpi)))SendMessageW(window,WM_SETICON,ICON_BIG,reinterpret_cast<LPARAM>(large));
}
inline LRESULT CALLBACK update(HWND window,UINT message,WPARAM w,LPARAM l,UINT_PTR id,DWORD_PTR){
    if(message==WM_DPICHANGED)apply(window,LOWORD(w));
    if(message==WM_NCDESTROY)RemoveWindowSubclass(window,update,id);
    return DefSubclassProc(window,message,w,l);
}
inline void attach(HWND window){
    apply(window,GetDpiForWindow(window));
    SetWindowSubclass(window,update,1,0);
}
}
