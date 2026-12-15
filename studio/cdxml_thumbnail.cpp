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
#include <map>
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
// Render ordinary CDXML directly. Never execute embedded content or resolve
// external resources. Fit the first non-empty page to the thumbnail.
static HRESULT structurePreview(XMLElement* page,UINT cx,HBITMAP* result){
    struct Node {float x,y;std::wstring label;};
    struct Bond {int a,b,order;std::string display;};
    std::map<int,Node> nodes;std::vector<Bond> bonds;
    std::vector<XMLElement*> pending;
    if(page)pending.push_back(page);
    int remaining=100000;
    float l=1e8f,t=l,r=-l,b=r;
    const wchar_t* symbols[]= {L"",L"H",L"He",L"Li",L"Be",L"B",L"",L"N",L"O",L"F",L"Ne",L"Na",L"Mg",L"Al",L"Si",L"P",L"S",L"Cl",L"Ar",L"K",L"Ca",L"Sc",L"Ti",L"V",L"Cr",L"Mn",L"Fe",L"Co",L"Ni",L"Cu",L"Zn",L"Ga",L"Ge",L"As",L"Se",L"Br",L"Kr",L"Rb",L"Sr",L"Y",L"Zr",L"Nb",L"Mo",L"Tc",L"Ru",L"Rh",L"Pd",L"Ag",L"Cd",L"In",L"Sn",L"Sb",L"Te",L"I",L"Xe",L"Cs",L"Ba",L"La",L"Ce",L"Pr",L"Nd",L"Pm",L"Sm",L"Eu",L"Gd",L"Tb",L"Dy",L"Ho",L"Er",L"Tm",L"Yb",L"Lu",L"Hf",L"Ta",L"W",L"Re",L"Os",L"Ir",L"Pt",L"Au",L"Hg",L"Tl",L"Pb",L"Bi",L"Po",L"At",L"Rn",L"Fr",L"Ra",L"Ac",L"Th",L"Pa",L"U"};
    while(!pending.empty()){
        auto parent=pending.back();pending.pop_back();
        for(auto e=parent->FirstChildElement();e;e=e->NextSiblingElement()){
            if(--remaining<0)return E_FAIL;
            if(!strcmp(e->Name(),"fragment")||!strcmp(e->Name(),"group"))pending.push_back(e);
            if(!strcmp(e->Name(),"b"))bonds.push_back({e->IntAttribute("B"),e->IntAttribute("E"),e->IntAttribute("Order",1),e->Attribute("Display")?e->Attribute("Display"):""});
            if(strcmp(e->Name(),"n")||!e->Attribute("p"))continue;
            int id=e->IntAttribute("id"),z=e->IntAttribute("Element",6);
            float x,y;std::istringstream xy(e->Attribute("p"));xy.imbue(std::locale::classic());
            if(!id||!(xy>>x>>y)||!(std::abs(x)<1e7&&std::abs(y)<1e7))continue;
            std::wstring name=z>=0&&size_t(z)<sizeof(symbols)/sizeof(*symbols)?symbols[z]:L"?";
            if(auto text=e->FirstChildElement("t")){
                std::string utf;
                for(auto run=text->FirstChildElement("s");run&&utf.size()<80;run=run->NextSiblingElement("s"))
                    if(run->GetText())utf.append(run->GetText(),std::min<size_t>(80,strlen(run->GetText())));
                wchar_t buf[96]={};if(!utf.empty()&&MultiByteToWideChar(CP_UTF8,0,utf.c_str(),-1,buf,96))name=buf;
            }else if(z!=6){
                int nh=e->IntAttribute("NumHydrogens");
                if(nh>0){name+=L"H";if(nh>1)name+=std::to_wstring(nh);}
                int q=e->IntAttribute("Charge");
                if(q&&q>=-9&&q<=9){if(std::abs(q)>1)name+=std::to_wstring(std::abs(q));name+=q>0?L"+":L"-";}
            }
            nodes[id]={x,y,name};
            l=std::min(l,x);r=std::max(r,x);t=std::min(t,y);b=std::max(b,y);
        }
    }
    if(nodes.empty()||(!bonds.size()&&nodes.size()==1&&nodes.begin()->second.label.empty()))return E_FAIL;
    float side=float(std::min(cx,1024u)),scale=.80f*side/std::max(30.f,std::max(r-l,b-t));
    auto project=[&](const Node& n){return PointF(side*.5f+(n.x-(l+r)*.5f)*scale,side*.5f+(n.y-(t+b)*.5f)*scale);};
    Bitmap bitmap(static_cast<int>(side),static_cast<int>(side),PixelFormat32bppRGB);
    {
        Graphics g(&bitmap);g.Clear(Color::White);g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
        float width=std::max(1.f,std::min(side*.014f,scale*.85f));
        Pen pen(Color(30,39,48),width);SolidBrush dark(Color(30,39,48)),paper(Color::White);
        for(auto& bond:bonds){
            if(!nodes.count(bond.a)||!nodes.count(bond.b))continue;
            PointF a=project(nodes.at(bond.a)),z=project(nodes.at(bond.b));
            float dx=z.X-a.X,dy=z.Y-a.Y,len=std::hypot(dx,dy);if(len<.1f)continue;
            float nx=-dy/len*width*1.55f,ny=dx/len*width*1.55f;
            if(bond.display.find("Wedge")==0){
                if(bond.display.find("End")!=std::string::npos)std::swap(a,z);
                if(bond.display.find("Hash")!=std::string::npos){
                    for(int i=1;i<=6;++i){float u=i/6.f,x=a.X+u*(z.X-a.X),y=a.Y+u*(z.Y-a.Y);g.DrawLine(&pen,x-u*nx,y-u*ny,x+u*nx,y+u*ny);}
                }else{PointF tri[]={a,{z.X+nx,z.Y+ny},{z.X-nx,z.Y-ny}};g.FillPolygon(&dark,tri,3);}
            }else{
                int order=std::max(1,std::min(3,bond.order));
                for(int i=1-order;i<order;i+=2)g.DrawLine(&pen,a.X+i*nx,a.Y+i*ny,z.X+i*nx,z.Y+i*ny);
            }
        }
        Font font(L"Arial",std::max(5.f,std::min(side*.092f,scale*9.f)),FontStyleRegular,UnitPixel);
        StringFormat fmt;fmt.SetAlignment(StringAlignmentCenter);fmt.SetLineAlignment(StringAlignmentCenter);
        for(auto& kv:nodes)if(!kv.second.label.empty()){
            auto p=project(kv.second);auto str=kv.second.label.c_str();RectF bounds;
            g.MeasureString(str,-1,&font,p,&fmt,&bounds);g.FillRectangle(&paper,bounds);
            g.DrawString(str,-1,&font,p,&fmt,&dark);
        }
    }
    return bitmap.GetHBITMAP(Color::White,result)==Ok?S_OK:E_FAIL;
}
static HRESULT render(IStream* stream,UINT cx,HBITMAP* result){
    STATSTG st={};if(FAILED(stream->Stat(&st,STATFLAG_NONAME))||st.cbSize.QuadPart>128*1024*1024||!cx)return E_FAIL;
    std::vector<char> bytes(size_t(st.cbSize.QuadPart)+1);ULONG got=0;
    if(FAILED(stream->Read(bytes.data(),ULONG(bytes.size()-1),&got))||got+1!=bytes.size())return E_FAIL;
    tinyxml2::XMLDocument doc;if(doc.Parse(bytes.data(),got)!=tinyxml2::XML_SUCCESS)return E_FAIL;
    auto root=doc.FirstChildElement("CDXML");auto page=root?root->FirstChildElement("page"):nullptr;
    std::vector<XMLElement*> items;
    if(!page||page->NextSiblingElement("page")||!collect(page->FirstChildElement(),items)||items.empty()){
        for(int i=0;page&&i<8;++i,page=page->NextSiblingElement("page"))
            if(SUCCEEDED(structurePreview(page,cx,result)))return S_OK;
        return E_FAIL;
    }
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
