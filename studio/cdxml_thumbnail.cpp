// Explorer thumbnail provider for MoleculeStudio painting documents.
#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <thumbcache.h>
#include <shlwapi.h>
#include <shobjidl.h>
#include <algorithm>
#include <cmath>
#include <sstream>
#include <vector>
#include "third_party/tinyxml2/tinyxml2.h"
using namespace Gdiplus;
using tinyxml2::XMLElement;
static LONG objects;
static const CLSID provider={0x704450fc,0xabb3,0x4879,{0xae,0xd1,0x2f,0x6b,0xba,0xc1,0x91,0x54}};
static const CLSID quicklook={0x76534d17,0xfe65,0x4b05,{0xa5,0xad,0x9d,0x6a,0x84,0x3d,0x6e,0x6b}};
static Color ink(unsigned v){return Color(BYTE(v),BYTE(v>>24),BYTE(v>>16),BYTE(v>>8));}
static bool collect(XMLElement* el,std::vector<XMLElement*>& elements){
    for(;el;el=el->NextSiblingElement()){
        if(el->Attribute("MoleculeStudioPath")||el->Attribute("MoleculeStudioRaster")||(el->Attribute("MoleculeStudioOutlineFor")&&el->Attribute("CurvePoints")))elements.push_back(el);
        else if(!strcmp(el->Name(),"group")||!strcmp(el->Name(),"fragment")){if(!collect(el->FirstChildElement(),elements))return false;}
        else return false;
    }
    return true;
}
// Read only the plain uncompressed bitmap in the raster object's EMF fallback.
static bool raster(const char* hex,Graphics& g,const RectF& bounds){
    if(!hex)return false;size_t n=strlen(hex)/2;std::vector<BYTE> b(n);
    auto digit=[](char c){return c>='0'&&c<='9'?c-'0':(c|32)>='a'&&(c|32)<='f'?(c|32)-'a'+10:-1;};
    for(size_t i=0;i<n;++i){int a=digit(hex[2*i]),d=digit(hex[2*i+1]);if(a<0||d<0)return false;b[i]=BYTE(a*16+d);}
    for(size_t i=0;i+8<=n;){DWORD type,size;memcpy(&type,&b[i],4);memcpy(&size,&b[i+4],4);
        if(size<8||size>n-i)return false;
        if(type==EMR_STRETCHDIBITS&&size>=80){
            EMRSTRETCHDIBITS rec;memcpy(&rec,&b[i],sizeof(rec));
            if(rec.offBmiSrc>size-40||rec.offBitsSrc>=size)return false;
            BITMAPINFO bi={};memcpy(&bi.bmiHeader,&b[i+rec.offBmiSrc],40);auto& h=bi.bmiHeader;
            if(h.biSize!=40||h.biCompression!=BI_RGB||h.biWidth<=0||h.biWidth>8192||h.biHeight<=0||h.biHeight>8192||
               (h.biBitCount!=16&&h.biBitCount!=24&&h.biBitCount!=32))return false;
            size_t stride=((size_t(h.biWidth)*h.biBitCount+31)/32)*4;
            if(stride*h.biHeight>size-rec.offBitsSrc)return false;
            Bitmap img(&bi,&b[i+rec.offBitsSrc]);return g.DrawImage(&img,bounds)==Ok;
        }i+=size;
    }return false;
}
static HRESULT render(IStream* stream,UINT cx,HBITMAP* result){
    STATSTG st={};if(FAILED(stream->Stat(&st,STATFLAG_NONAME))||st.cbSize.QuadPart>128*1024*1024||!cx)return E_FAIL;
    std::vector<char> bytes(size_t(st.cbSize.QuadPart)+1);ULONG got=0;
    if(FAILED(stream->Read(bytes.data(),ULONG(bytes.size()-1),&got))||got+1!=bytes.size())return E_FAIL;
    tinyxml2::XMLDocument doc;if(doc.Parse(bytes.data(),got)!=tinyxml2::XML_SUCCESS)return E_FAIL;
    auto root=doc.FirstChildElement("CDXML");auto page=root?root->FirstChildElement("page"):nullptr;
    std::vector<XMLElement*> items;if(!page||page->NextSiblingElement("page")||!collect(page->FirstChildElement(),items)||items.empty())return E_FAIL;
    double l,t,r,b;std::istringstream box(root->Attribute("BoundingBox")?root->Attribute("BoundingBox"):page->Attribute("BoundingBox")?page->Attribute("BoundingBox"):"");
    if(!(box>>l>>t>>r>>b)||!(r>l&&b>t))return E_FAIL;
    double scale=std::min(cx,2048u)/std::max(r-l,b-t);
    Bitmap bitmap(std::max(1,int(std::ceil((r-l)*scale))),std::max(1,int(std::ceil((b-t)*scale))),PixelFormat32bppRGB);
    {Graphics g(&bitmap);g.Clear(Color::White);g.SetSmoothingMode(SmoothingModeAntiAlias);g.ScaleTransform(float(scale),float(scale));g.TranslateTransform(float(-l),float(-t));
    for(auto e:items){
        if(e->Attribute("MoleculeStudioRaster")){
            double x,y,z,w;std::istringstream bb(e->Attribute("BoundingBox")?e->Attribute("BoundingBox"):"");
            if(!(bb>>x>>y>>z>>w)||!raster(e->Attribute("EnhancedMetafile"),g,RectF(x,y,z-x,w-y)))return E_FAIL;continue;
        }
        const char* raw=e->Attribute("MoleculeStudioPath");if(!raw)raw=e->Attribute("CurvePoints");std::vector<PointF> pts;char* end;
        while(*raw){double x=strtod(raw,&end);if(end==raw)break;raw=end;double y=strtod(raw,&end);if(end==raw)return E_FAIL;raw=end;pts.emplace_back(float(x),float(y));}
        if(pts.size()<2)continue;
        auto color=ink(e->UnsignedAttribute("MoleculeStudioFill"));if(!e->Attribute("MoleculeStudioFill")){int index=e->IntAttribute("color")-2;auto table=root->FirstChildElement("colortable");auto entry=table?table->FirstChildElement("color"):nullptr;while(entry&&index-->0)entry=entry->NextSiblingElement("color");color=entry?Color(255,BYTE(entry->DoubleAttribute("r")*255),BYTE(entry->DoubleAttribute("g")*255),BYTE(entry->DoubleAttribute("b")*255)):Color(Color::Black); }GraphicsPath path(FillModeWinding);
        const char* kinds=e->Attribute("MoleculeStudioPathKinds");
        if(kinds&&strlen(kinds)==pts.size()){
            for(size_t j=1;j<pts.size();++j){auto a=pts[j-1],q=pts[j];
                if(kinds[j]=='1'&&j+1<pts.size()){auto z=pts[++j];path.AddBezier(a,PointF((a.X+2*q.X)/3,(a.Y+2*q.Y)/3),PointF((z.X+2*q.X)/3,(z.Y+2*q.Y)/3),z);}
                else path.AddLine(a,q);}
        }else path.AddLines(pts.data(),int(pts.size()));
        if(e->IntAttribute("CurveType")&128){path.CloseFigure();RectF bounds;path.GetBounds(&bounds);
            if(e->Attribute("MoleculeStudioGradient")&&bounds.Width>0&&bounds.Height>0){LinearGradientBrush brush(bounds,color,ink(e->UnsignedAttribute("MoleculeStudioGradient")),LinearGradientModeHorizontal);g.FillPath(&brush,&path);}
            else{SolidBrush brush(color);g.FillPath(&brush,&path);}
        }else{if(e->IntAttribute("CurveType")&1)path.CloseFigure();Pen pen(color,float(e->DoubleAttribute("LineWidth",1)));g.DrawPath(&pen,&path);}
    }}
    return bitmap.GetHBITMAP(Color::White,result)==Ok?S_OK:E_FAIL;
}
struct Handler:IThumbnailProvider,IInitializeWithStream,IInitializeWithFile{
    LONG refs=1;IStream* stream=nullptr;std::wstring file;
    Handler(){InterlockedIncrement(&objects);}~Handler(){if(stream)stream->Release();InterlockedDecrement(&objects);}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id,void** p){*p=nullptr;if(id==IID_IUnknown||id==__uuidof(IThumbnailProvider))*p=static_cast<IThumbnailProvider*>(this);else if(id==IID_IInitializeWithStream)*p=static_cast<IInitializeWithStream*>(this);else if(id==IID_IInitializeWithFile)*p=static_cast<IInitializeWithFile*>(this);else return E_NOINTERFACE;AddRef();return S_OK;}
    ULONG STDMETHODCALLTYPE AddRef(){return InterlockedIncrement(&refs);}ULONG STDMETHODCALLTYPE Release(){auto n=InterlockedDecrement(&refs);if(!n)delete this;return n;}
    HRESULT STDMETHODCALLTYPE Initialize(IStream* s,DWORD){if(stream||!s)return E_UNEXPECTED;s->AddRef();stream=s;return S_OK;}
    HRESULT STDMETHODCALLTYPE Initialize(LPCWSTR f,DWORD){if(stream||!f)return E_UNEXPECTED;file=f;return SHCreateStreamOnFileEx(f,STGM_READ|STGM_SHARE_DENY_NONE,0,FALSE,nullptr,&stream);}
    HRESULT STDMETHODCALLTYPE GetThumbnail(UINT cx,HBITMAP* out,WTS_ALPHATYPE* a){
        if(!out||!a||!stream)return E_INVALIDARG;*out=nullptr;*a=WTSAT_RGB;
        LARGE_INTEGER zero={};stream->Seek(zero,STREAM_SEEK_SET,nullptr);ULONG_PTR token;GdiplusStartupInput config;
        if(GdiplusStartup(&token,&config,nullptr)==Ok){HRESULT hr=E_FAIL;try{hr=render(stream,cx,out);}catch(...){hr=E_FAIL;}GdiplusShutdown(token);if(SUCCEEDED(hr))return hr;}
        IThumbnailProvider* legacy=nullptr;HRESULT hr=CoCreateInstance(quicklook,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&legacy));if(FAILED(hr))return hr;
        stream->Seek(zero,STREAM_SEEK_SET,nullptr);IInitializeWithStream* init=nullptr;
        hr=legacy->QueryInterface(IID_PPV_ARGS(&init));if(SUCCEEDED(hr)){hr=init->Initialize(stream,STGM_READ);init->Release();}
        if(FAILED(hr)){STATSTG st={};stream->Stat(&st,0);IInitializeWithFile* f=nullptr;if(SUCCEEDED(legacy->QueryInterface(IID_PPV_ARGS(&f)))){if(!file.empty()||st.pwcsName)hr=f->Initialize(file.empty()?st.pwcsName:file.c_str(),STGM_READ);f->Release();}CoTaskMemFree(st.pwcsName);}
        if(SUCCEEDED(hr))hr=legacy->GetThumbnail(cx,out,a);legacy->Release();return hr;
    }
};
struct Factory:IClassFactory{
    LONG refs=1;Factory(){InterlockedIncrement(&objects);}~Factory(){InterlockedDecrement(&objects);}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID i,void** p){*p=nullptr;if(i!=IID_IClassFactory&&i!=IID_IUnknown)return E_NOINTERFACE;*p=this;AddRef();return S_OK;}
    ULONG STDMETHODCALLTYPE AddRef(){return InterlockedIncrement(&refs);}ULONG STDMETHODCALLTYPE Release(){auto n=InterlockedDecrement(&refs);if(!n)delete this;return n;}
    HRESULT STDMETHODCALLTYPE CreateInstance(IUnknown* outer,REFIID i,void** p){if(outer)return CLASS_E_NOAGGREGATION;auto h=new Handler;auto hr=h->QueryInterface(i,p);h->Release();return hr;}
    HRESULT STDMETHODCALLTYPE LockServer(BOOL lock){if(lock)InterlockedIncrement(&objects);else InterlockedDecrement(&objects);return S_OK;}
};
extern "C" __declspec(dllexport) HRESULT WINAPI DllGetClassObject(REFCLSID c,REFIID i,void** p){if(c!=provider)return CLASS_E_CLASSNOTAVAILABLE;auto f=new Factory;auto hr=f->QueryInterface(i,p);f->Release();return hr;}
extern "C" __declspec(dllexport) HRESULT WINAPI DllCanUnloadNow(){return objects?S_FALSE:S_OK;}
