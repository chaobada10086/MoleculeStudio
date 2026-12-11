#pragma once
// Native button input, paint states and page inventory for the settings acceptance run.
struct SettingsButtonAudit {
    HWND target=nullptr;
    bool intercepted=false;
    int notifications=0;
    static LRESULT CALLBACK observe(HWND parent,UINT message,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR opaque){
        auto& test=*reinterpret_cast<SettingsButtonAudit*>(opaque);
        if(message==WM_COMMAND&&HIWORD(w)==BN_CLICKED&&l&&reinterpret_cast<HWND>(l)==test.target){
            ++test.notifications;
            if(test.intercepted)return 0;
        }
        return DefSubclassProc(parent,message,w,l);
    }
    static std::vector<HWND> buttons(HWND page){
        std::vector<HWND> out;
        for(HWND c=GetWindow(page,GW_CHILD);c;c=GetWindow(c,GW_HWNDNEXT)){
            wchar_t name[64]={};GetClassNameW(c,name,64);
            if(IsWindowVisible(c)&&!_wcsicmp(name,L"Button"))out.push_back(c);
        }
        return out;
    }
    static void capture(HWND page,const std::wstring& path,bool clientOnly=false){
        RedrawWindow(page,nullptr,nullptr,RDW_INVALIDATE|RDW_UPDATENOW|RDW_ALLCHILDREN);
        RECT r;GetWindowRect(page,&r);
        auto dc=GetDC(page),mem=CreateCompatibleDC(dc);
        auto bitmap=CreateCompatibleBitmap(dc,r.right-r.left,r.bottom-r.top);auto prev=SelectObject(mem,bitmap);
        BOOL printed=TRUE;
        if(clientOnly)SendMessageW(page,WM_PRINTCLIENT,(WPARAM)mem,PRF_CLIENT);
        else printed=PrintWindow(page,mem,2);
        SelectObject(mem,prev);
        bool saved=false;
        if(printed){
            Bitmap image(bitmap,nullptr);UINT n=0,bytes=0;GetImageEncodersSize(&n,&bytes);
            std::vector<BYTE> bag(bytes);auto codecs=reinterpret_cast<ImageCodecInfo*>(bag.data());
            GetImageEncoders(n,bytes,codecs);
            for(UINT i=0;i<n;++i)if(!wcscmp(codecs[i].MimeType,L"image/png"))saved=image.Save(path.c_str(),&codecs[i].Clsid,0)==Ok;
        }
        DeleteObject(bitmap);DeleteDC(mem);ReleaseDC(page,dc);
        if(!saved)throw std::runtime_error("settings page capture failed");
    }
    static uint64_t surface(HWND button,bool inspectEdges){
        RECT r;GetClientRect(button,&r);auto dc=GetDC(button),mem=CreateCompatibleDC(dc);
        BITMAPINFO bi={};bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);bi.bmiHeader.biWidth=r.right;
        bi.bmiHeader.biHeight=-r.bottom;bi.bmiHeader.biPlanes=1;bi.bmiHeader.biBitCount=32;
        void* bytes=nullptr;auto bmp=CreateDIBSection(dc,&bi,DIB_RGB_COLORS,&bytes,nullptr,0);
        if(!bmp||!bytes)throw std::runtime_error("settings button capture failed");
        auto old=SelectObject(mem,bmp);::SendMessageW(button,WM_PRINTCLIENT,(WPARAM)mem,PRF_CLIENT);GdiFlush();
        auto pixels=static_cast<DWORD*>(bytes);size_t n=size_t(r.right)*r.bottom;
        bool clear=(pixels[0]&0xffffff)==0xffffff&&(pixels[r.right-1]&0xffffff)==0xffffff&&
                   (pixels[n-r.right]&0xffffff)==0xffffff&&(pixels[n-1]&0xffffff)==0xffffff;
        uint64_t hash=1469598103934665603ULL;
        for(size_t i=0;i<n;++i)hash=(hash^(pixels[i]&0xffffff))*1099511628211ULL;
        SelectObject(mem,old);DeleteObject(bmp);DeleteDC(mem);ReleaseDC(button,dc);
        if(inspectEdges&&!clear)throw std::runtime_error("native square corner on settings button "+std::to_string(GetDlgCtrlID(button)));
        return hash;
    }
};
