#include <future>
#include <thread>
#include <mutex>
#include <iostream>
// New presentation layer. No dependency on the previous Window/Ribbon classes.
#define _WIN32_WINNT 0x0A00
#define WINVER 0x0A00
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "app_paths.hpp"
#include "ui_language.hpp"
#include <windowsx.h>
#include <commdlg.h>
#include <commctrl.h>
#include <wincrypt.h>
#include <winver.h>
#include <imm.h>
#include <richedit.h>
#include <richole.h>
#include <tom.h>
#include <objidl.h>
#include <shellapi.h>
#include <gdiplus.h>
#include "skill_export.hpp"
#include <GL/gl.h>
#include "ui_native_language.hpp"
#include "formula.hpp"
#include "project_test_data.hpp"
#include "ring_library_data.hpp"
#include "engine/sprout_layout.hpp"
#include "rapid_sprout.hpp"
#include "engine/valence_warnings.hpp"
#include "engine/name_link.hpp"
#include "engine/graphic_style.hpp"
#include "engine/curve_nodes.hpp"
#include "interop.hpp"
#include "next/core/commands.hpp"
#include "locked_targets.hpp"
#include "next/selection/transform.hpp"
#include "branch_direction.hpp"
#include "next/templates_queries/persist.hpp"
#include "structure_perspective.hpp"
#include "next/selection/grouping.hpp"
#include "next/selection/clipboard.hpp"
#include "next/chemistry/edit.hpp"
#include "next/advanced/perspective.hpp"
#include "next/advanced/arrange.hpp"
#include "next/integration/ring_geometry.hpp"
#include "engine/molecular_render.hpp"
#include "clean_component_spacing.hpp"
#include "engine/mechanism_layout.hpp"
#include "engine/capture_marker.hpp"
#include "engine/catalytic.hpp"
#include "engine/arrow_crossings.hpp"
#include "engine/mechanism_step.hpp"
#include "explicit_hydrogen_expansion.hpp"
#include "engine/mechanism_infer.hpp"
#include "next/arrows_curves/render_bridge.hpp"
#include <fstream>
#include <cmath>
#include <cstdio>
#include <cassert>
#include <chrono>
#include <thread>
#include <atomic>
#include <mutex>
#include <memory>
#include <functional>
#include <sstream>
#include <algorithm>
#include <climits>
#include <cwctype>
#include "compatible_renderer.hpp"
#ifdef MOLECULE_STUDIO_DX11
#include "dx11_renderer.hpp"
#endif
#include "ole_embed.hpp"
#include "ole_preview.hpp"
#include "engine/reactive_centers.hpp"
using namespace Gdiplus;
#include "ui_theme.hpp"
#include "page_dialog.hpp"
#include "canvas_context.hpp"
#include "tlc_dialog.hpp"
#include "color_picker.hpp"
#include "element_palette.hpp"
using namespace studio;
using r62::integration::Session;
#include "engine/compact_radicals.hpp"
#include "engine/diazo.hpp"
#include "engine/arrow_handle_hit.hpp"

namespace { struct App; }
namespace welcome { inline void showFirstPage(App& app); }
namespace {
struct MarqueeBackdrop {
    HDC memory=nullptr;HBITMAP bitmap=nullptr;HGDIOBJ previous=nullptr;int width=0,height=0;
    uint64_t serial=0,viewSerial=0;bool valid=false;
    void clear(){valid=false;if(memory&&previous)SelectObject(memory,previous);if(bitmap)DeleteObject(bitmap);if(memory)DeleteDC(memory);memory=nullptr;bitmap=nullptr;previous=nullptr;}
    bool allocate(HDC target,int w,int h){
        if(memory&&previous&&width==w&&height==h)return true;
        clear();
        if(w<=0||h<=0)return false;
        memory=CreateCompatibleDC(target);bitmap=CreateCompatibleBitmap(target,w,h);
        if(memory&&bitmap)previous=SelectObject(memory,bitmap);
        if(!previous){clear();return false;}
        width=w;height=h;return true;
    }
    ~MarqueeBackdrop(){clear();}
};
struct RingLibraryPicker;
struct TabHost;
static ole::DocumentObject* g_oleClipboard=nullptr;
// Editor window that currently owns clipboard/OLE UI work. In tabbed mode this
// follows the active tab so copy/OLE commands always target what the user sees.
static App* g_currentApp=nullptr;
Color ink(255,32,43,61), muted(255,87,101,124), white(255,255,255,255);
// Shared palette used by the custom-painted desktop chrome.
const Color& teal=studio_ui::skinColors().accent;
const Color& line=studio_ui::skinColors().border;
const Color& paper=studio_ui::skinColors().frame;
std::wstring W(const std::string& s){int n=MultiByteToWideChar(CP_UTF8,0,s.data(),int(s.size()),0,0);std::wstring w(n,L' ');if(n)MultiByteToWideChar(CP_UTF8,0,s.data(),int(s.size()),&w[0],n);return w;}
std::string U(const std::wstring& s){int n=WideCharToMultiByte(CP_UTF8,0,s.data(),int(s.size()),0,0,0,0);std::string u(n,' ');if(n)WideCharToMultiByte(CP_UTF8,0,s.data(),int(s.size()),&u[0],n,0,0);return u;}
std::string fullText(const Document& d,ObjectId id){std::string result;for(auto& r:d.runs(id))result+=r.utf8;return result;}
#include "open_progress.hpp"
#include "compressed_document.hpp"
#include "store_shortcut.hpp"
float uiTextWidth(const std::string& source,float size){auto text=studio_i18n::tr(W(source));static std::map<std::pair<std::wstring,float>,float> cache;auto key=std::make_pair(text,size);auto it=cache.find(key);if(it!=cache.end())return it->second;Bitmap surface(1,1,PixelFormat32bppARGB);Graphics g(&surface);Font f(L"Microsoft YaHei UI",size,FontStyleRegular,UnitPixel);RectF bounds;StringFormat format;format.SetFormatFlags(StringFormatFlagsNoWrap);g.MeasureString(text.c_str(),int(text.size()),&f,PointF(0,0),&format,&bounds);if(cache.size()>4096)cache.clear();return cache[key]=bounds.Width;}

std::string displayFormula(const std::string& plain){auto in=W(plain);std::wstring out;bool isotope=false,charge=false;const wchar_t* supers=L"⁰¹²³⁴⁵⁶⁷⁸⁹";for(wchar_t ch:in){if(ch=='[')isotope=true;if(ch==']')isotope=false;if(ch=='(')charge=true;if(ch>='0'&&ch<='9'&&!charge)out+=isotope?supers[ch-'0']:wchar_t(0x2080+ch-'0');else out+=ch;}return U(out);}
#include "mass_dialog.hpp"
void txt(Graphics& g,const std::string& s,RectF r,float size=12,Color c=ink,bool bold=false,bool center=false){if(!g.IsVisible(r))return;float measured=uiTextWidth(s,size);if(measured>r.Width-3&&r.Width>15)size=std::max(8.5f,size*(r.Width-3)/measured);Font f(L"Microsoft YaHei UI",size,bold?FontStyleBold:FontStyleRegular,UnitPixel);SolidBrush b(c);StringFormat fmt;fmt.SetLineAlignment(StringAlignmentCenter);fmt.SetAlignment(center?StringAlignmentCenter:StringAlignmentNear);fmt.SetTrimming(StringTrimmingEllipsisCharacter);fmt.SetFormatFlags(StringFormatFlagsNoWrap);auto w=studio_i18n::tr(W(s));g.DrawString(w.c_str(),int(w.size()),&f,r,&fmt,&b);}
void rawTxt(Graphics& g,const std::string& s,RectF r,float size=12,Color c=ink,bool bold=false,bool center=false){if(!g.IsVisible(r))return;Font f(L"Microsoft YaHei UI",size,bold?FontStyleBold:FontStyleRegular,UnitPixel);SolidBrush b(c);StringFormat fmt;fmt.SetLineAlignment(StringAlignmentCenter);fmt.SetAlignment(center?StringAlignmentCenter:StringAlignmentNear);fmt.SetTrimming(StringTrimmingEllipsisCharacter);auto w=W(s);g.DrawString(w.c_str(),int(w.size()),&f,r,&fmt,&b);}
void roundbox(Graphics& g,RectF r,float radius,Color c){if(!g.IsVisible(r))return;GraphicsPath p;float d=radius*2;p.AddArc(r.X,r.Y,d,d,180,90);p.AddArc(r.GetRight()-d,r.Y,d,d,270,90);p.AddArc(r.GetRight()-d,r.GetBottom()-d,d,d,0,90);p.AddArc(r.X,r.GetBottom()-d,d,d,90,90);p.CloseFigure();SolidBrush b(c);g.FillPath(&b,&p);}
struct Button {std::string id,label,icon,cmd;int arg=0;bool enabled=true,iconOnly=false;RectF r;Button(std::string i,std::string l,std::string ic,std::string c="",int a=0):id(i),label(l),icon(ic),cmd(c),arg(a){} };
struct Group {std::string name;std::vector<Button> items;RectF r;};
std::string shortcutFor(const Button& b){
    if(!b.enabled)return "";
    if(b.cmd=="@undo")return "Ctrl+Z";if(b.cmd=="@redo")return "Ctrl+Y / Ctrl+Shift+Z";
    if(b.cmd=="@all")return "Ctrl+A";if(b.cmd=="@new")return "Ctrl+N";
    if(b.cmd=="@open")return "Ctrl+O";if(b.cmd=="@save")return "Ctrl+S";
    if(b.cmd=="@fit")return "F6";if(b.cmd=="@copy")return "Ctrl+C";if(b.cmd=="@cut")return "Ctrl+X";if(b.cmd=="@paste")return "Ctrl+V";
    if(b.cmd=="@flag"){if(b.arg==kBold)return "Ctrl+B";if(b.arg==kItalic)return "Ctrl+I";if(b.arg==kUnderline)return "Ctrl+U";}
    if(b.cmd=="chooseSelectionTool_Marquee")return "空格（无热点时）";
    if(b.cmd=="chooseBondTool_Solid")return "x（无热点时）";
    if(b.cmd=="chooseEdittingTool_Text")return "t（无热点时）";
    return "";
}
std::string buttonHint(const Button& b){if(!b.enabled)return b.label+"  ·  尚未接通";auto key=shortcutFor(b);return b.label+"  ·  "+(key.empty()?"未设置快捷键":key);}
// Small vector drawings, constructed specifically for this shell.
std::vector<PointF> chairIconVertices(bool second){
    auto preset=second?rings_chains::RingPresetId::Chair2:rings_chains::RingPresetId::Chair1;
    rings_chains::RingGeometry geometry;rings_chains::buildRingGeometry(preset,1,&geometry);
    double angle=rings_chains::chairOrientationDegrees(preset)*3.141592653589793/180;
    std::vector<Vec2> vertices;Box bounds;
    for(const auto& vertex:geometry.vertices){auto p=vertex.local;Vec2 rotated(p.x*cos(angle)+p.y*sin(angle),-p.x*sin(angle)+p.y*cos(angle));vertices.push_back(rotated);bounds.add(rotated);}
    Vec2 center=(bounds.min+bounds.max)*.5,extent=bounds.max-bounds.min;
    double scale=std::min(24/extent.x,20/extent.y);std::vector<PointF> result;
    for(auto p:vertices)result.push_back(PointF(float(14+(p.x-center.x)*scale),float(14+(p.y-center.y)*scale)));
    return result;
}
#include "shell_visuals.hpp"
void icon(Graphics& g,const std::string& id,RectF r,Color c){if(!g.IsVisible(r))return;auto st=g.Save();g.TranslateTransform(r.X,r.Y);g.ScaleTransform(r.Width/28,r.Height/28);Pen p(c,1.6f);p.SetLineJoin(LineJoinRound);SolidBrush b(c);auto L=[&](float a,float z,float x,float y){g.DrawLine(&p,a,z,x,y);};
    if(utilityGlyph(g,id,c)){}
    else if(id=="genericBase"||id=="genericNu"||id=="genericProton"){bool nu=id=="genericNu";txt(g,nu?"Nu":id=="genericBase"?"B":"H",RectF(0,3,nu?23:21,25),nu?16:21,c,false,true);txt(g,id=="genericProton"?"+":"−",RectF(nu?21:19,0,9,13),10,c,false,true);}
    else if(id=="allene"){L(2,11,26,11);L(2,17,26,17);g.FillEllipse(&b,12,12,4,4);}
    else if(id=="inorganicReagents"){L(9,3,19,3);L(11,3,11,11);L(17,3,17,11);PointF flask[]={{11,11},{4,23},{5,25},{23,25},{24,23},{17,11}};g.DrawLines(&p,flask,6);L(8,18,20,18);g.FillEllipse(&b,11,20,2,2);g.FillEllipse(&b,17,21,2,2);}
    else if(id=="organicReagents"){PointF carbon[]={{3,16},{9,12},{15,16},{21,12}};g.DrawLines(&p,carbon,4);L(21,12,21,5);L(24,12,24,5);g.DrawEllipse(&p,20,1,5,3);}
    else if(id=="ionLibrary"){g.DrawEllipse(&p,2,8,13,13);L(5,14.5f,12,14.5f);L(8.5f,11,8.5f,18);g.DrawEllipse(&p,15,2,11,11);L(18,7.5f,23,7.5f);}
    else if(id=="templateImport"||id=="templateExport"){g.DrawRectangle(&p,4,3,15,22);L(8,7,15,7);L(8,11,15,11);if(id=="templateImport"){L(27,18,12,18);L(12,18,17,13);L(12,18,17,23);}else{L(12,18,27,18);L(27,18,22,13);L(27,18,22,23);}}
    else if(id=="aiChat"){PointF outline[]={{4,4},{24,4},{24,19},{12,19},{6,24},{6,19},{4,19}};g.DrawPolygon(&p,outline,7);L(8,9,20,9);L(8,14,16,14);}
    else if(id=="lock"||id=="unlock"){g.DrawRectangle(&p,6.f,12.f,16.f,12.f);g.DrawArc(&p,id=="lock"?9.f:15.f,3.f,10.f,16.f,180.f,180.f);L(14,16,14,20);}
    else if(id=="canvasColAdd"||id=="canvasColRemove"||id=="canvasRowAdd"||id=="canvasRowRemove"){
        bool column=id.find("Col")!=std::string::npos;
        g.DrawRectangle(&p,2,3,23,22);
        if(column){L(13,3,13,25);L(16,14,23,14);if(id=="canvasColAdd")L(19.5f,10.5f,19.5f,17.5f);}
        else{L(2,13,25,13);L(10,19,17,19);if(id=="canvasRowAdd")L(13.5f,15.5f,13.5f,22.5f);}
    }
    else if(id=="apiKey"){g.DrawEllipse(&p,3,3,10,10);L(12,12,24,24);L(18,18,21,15);L(22,22,25,19);}
    else if(id=="dbReagents"){
        // Reagent bottle with cap, shoulders and label lines
        g.DrawRectangle(&p,10.f,2.5f,8.f,3.5f);
        PointF bottle[]={{11,6},{11,9},{6.5f,12.5f},{6.5f,24.5f},{8,25.5f},{20,25.5f},{21.5f,24.5f},{21.5f,12.5f},{17,9},{17,6}};
        g.DrawLines(&p,bottle,10);
        g.DrawRectangle(&p,9.5f,15.f,9.f,7.5f);
        L(11.5f,17.8f,16.5f,17.8f);L(11.5f,20.3f,15.f,20.3f);
    }
    else if(id=="dbCaptureReagent"){
        // Reagent bottle + bold plus badge
        g.DrawRectangle(&p,7.5f,2.5f,7.f,3.f);
        PointF bottle[]={{8.5f,5.5f},{8.5f,8.5f},{4.5f,11.5f},{4.5f,23.5f},{6,24.5f},{15,24.5f}};
        g.DrawLines(&p,bottle,6);
        PointF rightSide[]={{13.5f,5.5f},{13.5f,8.5f},{17.5f,11.5f},{17.5f,15.f}};
        g.DrawLines(&p,rightSide,4);
        L(7.5f,15.5f,13.5f,15.5f);L(7.5f,18.5f,12.f,18.5f);
        g.DrawEllipse(&p,15.5f,15.5f,10.5f,10.5f);
        L(20.75f,18.f,20.75f,23.5f);L(18.f,20.75f,23.5f,20.75f);
    }
    else if(id=="dbSearchReagent"){
        // Benzene ring + magnifying glass
        PointF hex[]={{8.5f,4.5f},{13.5f,7.5f},{13.5f,13.5f},{8.5f,16.5f},{3.5f,13.5f},{3.5f,7.5f}};
        g.DrawPolygon(&p,hex,6);
        g.DrawEllipse(&p,6.f,8.f,5.f,5.f);
        g.DrawEllipse(&p,13.f,12.f,9.5f,9.5f);
        L(21.2f,20.2f,25.5f,24.5f);
    }
    else if(id=="dbReactions"){
        // Reaction scheme: ring -> flask/product
        PointF hex[]={{6.5f,7.5f},{10.5f,9.8f},{10.5f,14.5f},{6.5f,16.8f},{2.5f,14.5f},{2.5f,9.8f}};
        g.DrawPolygon(&p,hex,6);
        L(12.5f,12.2f,18.5f,12.2f);L(16.3f,10.f,18.5f,12.2f);L(16.3f,14.4f,18.5f,12.2f);
        PointF flask[]={{21.f,6.5f},{21.f,10.5f},{18.2f,17.5f},{19.2f,19.f},{25.3f,19.f},{26.3f,17.5f},{23.5f,10.5f},{23.5f,6.5f}};
        g.DrawLines(&p,flask,8);
        L(19.8f,6.5f,24.7f,6.5f);
        L(6.f,22.5f,22.f,22.5f);
    }
    else if(id=="dbCaptureReaction"){
        // Reaction arrow + plus badge
        PointF hex[]={{6.5f,6.5f},{10.5f,8.8f},{10.5f,13.5f},{6.5f,15.8f},{2.5f,13.5f},{2.5f,8.8f}};
        g.DrawPolygon(&p,hex,6);
        L(13.f,11.2f,24.f,11.2f);L(21.2f,8.6f,24.f,11.2f);L(21.2f,13.8f,24.f,11.2f);
        g.DrawEllipse(&p,15.5f,15.5f,10.5f,10.5f);
        L(20.75f,18.f,20.75f,23.5f);L(18.f,20.75f,23.5f,20.75f);
    }
    else if(id=="dbSearchReaction"){
        // Reaction arrow + magnifying glass
        L(3.f,10.f,17.f,10.f);L(14.2f,7.2f,17.f,10.f);L(14.2f,12.8f,17.f,10.f);
        L(6.f,6.2f,11.f,6.2f);
        g.DrawEllipse(&p,12.5f,12.f,10.f,10.f);
        L(21.f,20.5f,25.5f,25.f);
    }
    else if(id=="dbShare"){
        // Phone + wireless LAN broadcast waves
        g.DrawRectangle(&p,4.f,6.f,10.5f,17.5f);
        L(7.5f,21.f,11.f,21.f);
        g.DrawArc(&p,12.f,9.f,7.f,11.f,-55.f,110.f);
        g.DrawArc(&p,14.5f,6.f,10.5f,17.f,-55.f,110.f);
        g.FillEllipse(&b,13.5f,13.f,2.6f,2.6f);
    }
    else if(id=="search"){g.DrawEllipse(&p,4,4,13,13);L(15,15,24,24);}
    else if(id=="select"){PointF a[]={{6,3},{7,23},{12,17},{17,25},{20,23},{15,15},{23,14}};g.DrawPolygon(&p,a,7);}
    else if(id=="marqueeBox"){Pen dashed(c,1.6f);dashed.SetDashStyle(DashStyleDash);g.DrawRectangle(&dashed,4.f,5.f,20.f,18.f);}
    else if(id=="graphicLine"){L(5,22,23,6);g.FillEllipse(&b,3.2f,20.2f,3.6f,3.6f);g.FillEllipse(&b,21.2f,4.2f,3.6f,3.6f);}
    else if(id=="ellipse"){g.DrawEllipse(&p,2.5f,6.f,23.f,16.f);}
    else if(id=="shapes"){PointF tri[]={{12,4},{4,20},{20,20}};g.DrawPolygon(&p,tri,3);g.DrawEllipse(&p,14,13,10,10);}
    else if(id=="doubleEither"){L(3,20,25,8);L(6,24,22,4);}
    else if(id=="lasso"){g.DrawEllipse(&p,3,4,22,17);g.DrawBezier(&p,7,18,1,18,1,27,12,24);}
    else if(id=="erase"){PointF a[]={{4,17},{14,5},{25,13},{15,25},{10,25}};g.DrawPolygon(&p,a,5);L(9,12,20,20);}
    else if(id=="bond"||id=="double"||id=="triple"||id=="bold"||id=="dash"||id=="dot"){p.SetWidth(id=="bold"?4.5f:id=="triple"?1.8f:2.05f);if(id=="dash")p.SetDashStyle(DashStyleDash);if(id=="dot")p.SetDashStyle(DashStyleDot);if(id=="double"){L(3,21,21,3);L(7,25,25,7);}
        else if(id=="triple"){L(6,22,22,6);L(2,18,18,2);L(10,26,26,10);}
        else L(4,24,24,4);}
    else if(id=="wedge"||id=="hollow"){PointF a[]={{4,24},{19,3},{26,10}};if(id=="wedge")g.FillPolygon(&b,a,3);else g.DrawPolygon(&p,a,3);}
    else if(id=="hash"||id=="hashed"){for(int i=0;i<6;i++){float t=i/5.f,x=4+17*t,y=24-17*t,w=id=="hash"?3.4f:.8f+4.3f*t;L(x-w,y-w,x+w,y+w);}}
    else if(id=="paintBrush"){
        PointF ferrule[]={{9,15},{20,4},{24,3},{24,7},{14,19}};
        g.DrawPolygon(&p,ferrule,5);
        g.DrawBezier(&p,14,19,13,25,7,26,2,24);
        g.DrawBezier(&p,2,24,7,23,4,17,9,15);
    }
    else if(id=="vectorTrace"){
        Pen guide(c,1.f);g.DrawLine(&guide,4,22,10,7);g.DrawLine(&guide,17,22,24,5);
        g.DrawBezier(&p,4,22,10,7,17,22,24,5);
        g.FillRectangle(&b,2,20,4,4);g.FillRectangle(&b,22,3,4,4);
        g.DrawEllipse(&guide,8,5,4,4);g.DrawEllipse(&guide,15,20,4,4);
    }
    else if(id=="wave"||id=="curve"){g.DrawBezier(&p,3,23,2,2,18,31,14,13);g.DrawBezier(&p,14,13,9,-1,28,20,25,4);}
    else if((id.size()==5&&id.compare(0,4,"ring")==0&&id[4]>='3'&&id[4]<='8')||id=="benzene"||id=="diene"){int n=id=="benzene"?6:id=="diene"?5:atoi(id.substr(4).c_str());PointF a[8];for(int i=0;i<n;i++){double t=6.2831853*i/n-1.5707963;a[i]=PointF(float(14+10*cos(t)),float(14+10*sin(t)));}g.DrawPolygon(&p,a,n);if(id=="benzene"||id=="diene")for(int i=0;i<n;i+=2){if(id=="diene"&&i==4)break;auto x=a[i],y=a[(i+1)%n];L(14+(x.X-14)*.67f,14+(x.Y-14)*.67f,14+(y.X-14)*.67f,14+(y.Y-14)*.67f);}}
    else if(id=="otherRings"){PointF left[]={{3,9},{9,5},{15,9},{15,17},{9,21},{3,17}};PointF right[]={{15,9},{21,5},{27,9},{27,17},{21,21},{15,17}};g.DrawPolygon(&p,left,6);g.DrawPolygon(&p,right,6);L(20,23,23,26);L(23,26,26,23);}
    else if(id=="biomolecule"){
        g.DrawBezier(&p,7.f,3.f,7.f,11.f,21.f,17.f,21.f,25.f);
        g.DrawBezier(&p,21.f,3.f,21.f,11.f,7.f,17.f,7.f,25.f);
        Pen rung(c,1.35f);
        g.DrawLine(&rung,8.f,6.f,20.f,6.f);
        g.DrawLine(&rung,10.5f,10.f,17.5f,10.f);
        g.DrawLine(&rung,10.5f,18.f,17.5f,18.f);
        g.DrawLine(&rung,8.f,22.f,20.f,22.f);
    }
    else if(id=="drugCapsule"){
        auto pillState=g.Save();
        g.TranslateTransform(14.f,14.f);
        g.RotateTransform(-45.f);
        GraphicsPath rightHalf;
        rightHalf.AddLine(0.f,-5.5f,5.5f,-5.5f);
        rightHalf.AddArc(0.f,-5.5f,11.f,11.f,270.f,180.f);
        rightHalf.AddLine(5.5f,5.5f,0.f,5.5f);
        rightHalf.CloseFigure();
        SolidBrush tint(Color(BYTE(std::min(255,int(c.GetA()*0.30f))),c.GetR(),c.GetG(),c.GetB()));
        g.FillPath(&tint,&rightHalf);
        GraphicsPath capsule;
        capsule.AddArc(-11.f,-5.5f,11.f,11.f,90.f,180.f);
        capsule.AddArc(0.f,-5.5f,11.f,11.f,270.f,180.f);
        capsule.CloseFigure();
        g.DrawPath(&p,&capsule);
        g.DrawLine(&p,0.f,-5.5f,0.f,5.5f);
        Pen hi(c,1.2f);
        g.DrawLine(&hi,-7.5f,-1.8f,-3.f,-1.8f);
        g.Restore(pillState);
    }
    else if(id=="haworthSugar"){
        Pen thin(c,1.45f);thin.SetLineJoin(LineJoinRound);
        g.DrawLine(&thin,3.f,14.5f,8.f,8.5f);
        g.DrawLine(&thin,8.f,8.5f,16.5f,8.5f);
        g.DrawLine(&thin,25.f,14.5f,22.1f,11.0f);
        g.DrawEllipse(&thin,17.0f,5.6f,5.8f,5.8f);
        Pen boldFront(c,3.0f);boldFront.SetLineJoin(LineJoinRound);boldFront.SetStartCap(LineCapRound);boldFront.SetEndCap(LineCapRound);
        PointF front[]={{3.f,14.5f},{8.f,20.5f},{20.f,20.5f},{25.f,14.5f}};
        g.DrawLines(&boldFront,front,4);
        Pen tick(c,1.35f);
        g.DrawLine(&tick,3.f,8.5f,3.f,14.5f);
        g.DrawLine(&tick,8.f,20.5f,8.f,25.5f);
        g.DrawLine(&tick,25.f,14.5f,25.f,20.5f);
    }
    else if(id=="customTemplate"){
        PointF folder[]={{3,7},{11,7},{13,10},{25,10},{25,23},{3,23}};
        g.DrawPolygon(&p,folder,6);
        PointF hex[6];
        for(int i=0;i<6;++i){double t=6.2831853*i/6.-1.5707963;hex[i]=PointF(float(14+4.2*cos(t)),float(16.8+4.2*sin(t)));}
        Pen inner(c,1.35f);g.DrawPolygon(&inner,hex,6);
    }
    else if(id=="functionalGroup"){
        L(3,14,11,14);
        g.DrawBezier(&p,5.f,8.f,2.f,11.f,8.f,17.f,5.f,20.f);
        rawTxt(g,"R",RectF(11.f,4.f,15.f,20.f),15.f,c,true,true);
    }
    else if(id=="templateAdd"){
        PointF hex[6];
        for(int i=0;i<6;++i){double t=6.2831853*i/6.-1.5707963;hex[i]=PointF(float(11.5+7.8*cos(t)),float(13.5+7.8*sin(t)));}
        g.DrawPolygon(&p,hex,6);
        Pen plusPen(c,1.9f);plusPen.SetStartCap(LineCapRound);plusPen.SetEndCap(LineCapRound);
        g.DrawLine(&plusPen,18.5f,20.5f,26.f,20.5f);
        g.DrawLine(&plusPen,22.25f,16.75f,22.25f,24.25f);
    }
    else if(id=="star"){PointF pts[10];for(int i=0;i<10;++i){double a=-1.5707963267948966+i*0.6283185307179586;float rad=(i%2==0)?11.f:4.8f;pts[i]=PointF(14.f+float(cos(a))*rad,14.5f+float(sin(a))*rad);}g.DrawPolygon(&p,pts,10);}
    else if(id=="insetDash"){
        PointF outer[6],inner[6];for(int i=0;i<6;++i){double t=(i*60-90)*3.14159265/180;outer[i]=PointF(14+11*cos(t),14+11*sin(t));inner[i]=PointF(14+7*cos(t),14+7*sin(t));}
        g.DrawPolygon(&p,outer,6);p.SetDashStyle(DashStyleDash);g.DrawPolygon(&p,inner,6);
    }
    else if(id=="chair"||id=="chair2"){auto points=chairIconVertices(id=="chair2");g.DrawPolygon(&p,points.data(),int(points.size()));PointF marker[]={{21,23},{26,23},{23.5f,26}};g.FillPolygon(&b,marker,3);}
    else if(id=="repeatChain"){g.DrawBezier(&p,9,4,4,9,4,17,9,22);g.DrawBezier(&p,19,4,24,9,24,17,19,22);L(3,16,11,12);L(11,12,16,15);L(16,15,24,11);L(22,25,22,21);g.DrawBezier(&p,22,22,25,18,27,20,26,25);}
    else if(id=="chain"){const float h=1.73205f;PointF a[]={{2,14+h},{8,14-h},{14,14+h},{20,14-h},{26,14+h}};g.DrawLines(&p,a,5);}
    else if(id=="mechanismPair"||id=="mechanismHook"){
        p.SetWidth(2.0f);
        g.DrawBezier(&p,3,22,5,11,13,5,24,7);
        if(id=="mechanismPair"){
            PointF head[]={{26,7},{18,3},{19.1f,7},{18,10}};
            g.FillPolygon(&b,head,4);
        }else{PointF head[]={{27,7},{19,3},{20,7.8f}};g.FillPolygon(&b,head,3);}
    }
    else if(id=="lonePair"){g.FillEllipse(&b,10,5,8,8);g.FillEllipse(&b,10,16,8,8);}
    else if(id=="barePlus"||id=="bareMinus"){p.SetWidth(2.2f);L(6,14,22,14);if(id=="barePlus")L(14,6,14,22);}
    else if(id=="equivalence"){L(3,9,25,9);L(3,14,25,14);L(3,19,25,19);}
    else if(id=="virtualBond"){Pen pink(Color(0xFFF28AB8),2.4f);for(int x=3;x<25;x+=6)g.DrawLine(&pink,x,14,x+3,14);}
    else if(id=="partialPlus"||id=="partialMinus"){
        rawTxt(g,"δ",RectF(3,3,14,23),21,c,false,true);
        L(17,8,25,8);if(id=="partialPlus")L(21,4,21,12);
    }
    else if(id=="arrow"||id=="equil"){L(3,13,25,13);L(19,8,25,13);if(id=="arrow")L(19,18,25,13);else{L(3,20,25,20);L(3,20,9,25);}}
    else if(id=="oval"){g.DrawEllipse(&p,3,3,22,22);}
    else if(id=="rect"||id=="dottedRect"||id=="table"){if(id=="dottedRect")p.SetDashStyle(DashStyleDot);g.DrawRectangle(&p,4,4,20,20);if(id=="table"){L(14,4,14,24);L(4,14,24,14);}}
    else if(id=="tlcPlate"){
        GraphicsPath plate;studio_ui::roundPath(plate,RectF(5.5f,3.f,17.f,22.f),2.2f);
        SolidBrush fill(Color(BYTE(std::min(255,int(c.GetA()*0.10f))),c.GetR(),c.GetG(),c.GetB()));
        g.FillPath(&fill,&plate);g.DrawPath(&p,&plate);
        Pen front(Color(BYTE(std::min(255,int(c.GetA()*0.60f))),c.GetR(),c.GetG(),c.GetB()),1.2f);
        g.DrawLine(&front,8.f,7.5f,10.5f,7.5f);g.DrawLine(&front,12.75f,7.5f,15.25f,7.5f);g.DrawLine(&front,17.5f,7.5f,20.f,7.5f);
        Pen origin(Color(BYTE(std::min(255,int(c.GetA()*0.78f))),c.GetR(),c.GetG(),c.GetB()),1.3f);
        g.DrawLine(&origin,7.8f,20.4f,20.2f,20.4f);
        Color accent=studio_ui::accent();
        SolidBrush spotHi(Color(c.GetA(),accent.GetR(),accent.GetG(),accent.GetB()));
        g.FillEllipse(&b,8.8f,14.2f,3.6f,3.6f);
        g.FillEllipse(&spotHi,15.4f,10.2f,4.0f,4.0f);
        g.FillEllipse(&b,15.9f,15.8f,3.0f,3.0f);
    }
    else if(id=="roundRect"||id=="roundDashed"){if(id=="roundDashed")p.SetDashStyle(DashStyleDash);GraphicsPath path;path.AddArc(4,4,8,8,180,90);path.AddArc(16,4,8,8,270,90);path.AddArc(16,16,8,8,0,90);path.AddArc(4,16,8,8,90,90);path.CloseFigure();g.DrawPath(&p,&path);}
    else if(id=="bracket"){L(9,3,5,3);L(5,3,5,25);L(5,25,9,25);L(19,3,23,3);L(23,3,23,25);L(23,25,19,25);}
    else if(id=="paren"){g.DrawArc(&p,6,2,9,24,100,160);g.DrawArc(&p,13,2,9,24,-80,160);}
    else if(id=="plus"||id=="minus"){g.DrawEllipse(&p,4,4,20,20);L(9,14,19,14);if(id=="plus")L(14,9,14,19);}
    else if(id=="radical"){SolidBrush dot(c);g.FillEllipse(&dot,9,9,10,10);}
    else if(id=="copy"){g.DrawRectangle(&p,4,3,14,17);g.DrawRectangle(&p,10,9,14,17);}
    else if(id=="threeLines"){g.DrawLine(&p,3,5,25,5);g.DrawLine(&p,3,12,25,12);g.DrawLine(&p,3,24,25,24);}
    else if(id=="rowPlus"||id=="colPlus"){g.DrawRectangle(&p,3,4,19,19);if(id=="rowPlus"){L(3,10,22,10);L(3,17,22,17);}else{L(9,4,9,23);L(16,4,16,23);}L(20,18,28,18);L(24,14,24,22);}
    else if(id=="mergeCells"||id=="splitCells"){g.DrawRectangle(&p,3,5,22,18);L(3,14,25,14);if(id=="splitCells")L(14,5,14,23);else{L(14,14,14,23);L(7,9,20,9);}}
    else if(id=="fischer"){L(14,2,14,26);L(3,10,25,10);L(3,19,25,19);}
    else if(id=="newman"){g.DrawEllipse(&p,6,6,16,16);g.FillEllipse(&b,12,12,4,4);for(int k=0;k<6;++k){double a=(-90+k*60)*3.141592653589793/180.;float inner=k%2?8.f:0.f;L(14+float(cos(a))*inner,14+float(sin(a))*inner,14+float(cos(a))*13,14+float(sin(a))*13);}}
    else if(id=="sawhorse"){L(9,18,20,10);L(9,18,2,11);L(9,18,4,26);L(9,18,17,23);L(20,10,13,3);L(20,10,26,4);L(20,10,26,17);}
    else if(id=="clean3d"){
        L(13,14,8,5);L(13,14,23,9);L(13,14,5,22);
        PointF wedge[]={PointF(13,14),PointF(22,21),PointF(18,24)};
        g.FillPolygon(&b,wedge,3);
        g.FillEllipse(&b,9,10,8,8);
        g.FillEllipse(&b,5,2,6,6);g.FillEllipse(&b,20,6,6,6);
        g.FillEllipse(&b,2,19,6,6);g.FillEllipse(&b,17,19,8,8);
    }
    else if(id=="perspective"){g.DrawEllipse(&p,4,4,21,21);L(3,9,9,14);L(9,14,18,14);L(18,14,14,10);L(18,14,14,18);L(10,3,10,8);}
    else if(id=="cut"){g.DrawEllipse(&p,3,17,7,7);g.DrawEllipse(&p,17,17,7,7);L(8,19,22,3);L(20,19,6,3);}
    else if(id=="paste"){g.DrawRectangle(&p,5,5,18,21);g.DrawRectangle(&p,10,2,8,6);L(9,13,19,13);L(9,18,19,18);}
    else if(id=="undo"||id=="redo"){if(id=="redo"){g.TranslateTransform(28,0);g.ScaleTransform(-1,1);}p.SetWidth(2.15f);p.SetLineCap(LineCapRound,LineCapRound,DashCapRound);g.DrawBezier(&p,4,11,18,1,29,14,20,23);L(4,11,5,3);L(4,11,12,13);}
    else if(id=="gradient"||id=="ringFill"){
        Gdiplus::LinearGradientBrush brush(Gdiplus::Point(3,14),Gdiplus::Point(25,14),Color(255,148,224,251),Color(255,143,92,208));
        if(id=="gradient"){g.FillRectangle(&brush,4,5,20,18);g.DrawRectangle(&p,4,5,20,18);}
        else{Gdiplus::Point pts[]={{3,14},{8,5},{20,5},{25,14},{20,23},{8,23}};g.FillPolygon(&brush,pts,6);g.DrawPolygon(&p,pts,6);}
    }
    else if(id=="shapeFill"){SolidBrush fill(Color(255,198,232,224));g.FillRectangle(&fill,4,5,20,18);g.DrawRectangle(&p,4,5,20,18);L(7,19,14,12);L(14,12,18,16);}
    else if(id=="color"){txt(g,"A",RectF(1,0,26,22),22,c,true,true);SolidBrush a(teal);g.FillRectangle(&a,4,24,20,3);}
    else if(id=="ocsr"){g.DrawRectangle(&p,4,3,16,21);L(8,8,16,8);L(8,12,16,12);g.DrawEllipse(&p,14,14,10,10);L(21,23,26,28);}
    else {std::string t=id=="text"?"A":id=="boldText"?"B":id=="italic"?"I":id=="under"?"U":id=="sub"?"x₂":id=="super"?"x²":id=="formula"?"CH₂":id=="sizeUp"?"A+":id=="sizeDown"?"A−":id=="font"?"Aa":id=="fit"?"⌖":id=="stamp"?"♟":id=="pen"?"✎":id;txt(g,t,RectF(0,0,28,28),id=="formula"?12:21,c,id=="boldText",true);}
    g.Restore(st);
}
std::vector<Group> makeTools(){std::vector<Group> v;
    auto G=[&](std::string n){v.push_back(Group());v.back().name=n;};
    auto T=[&](std::string l,std::string i,std::string c){v.back().items.push_back(Button(c,l,i,c));};
    auto A=[&](std::string l,std::string i,std::string id,int n=0){v.back().items.push_back(Button(id+std::to_string(n),l,i,"@"+id,n));};
    G("选择与编辑");T("框选","select","chooseSelectionTool_Marquee");T("套索","lasso","chooseSelectionTool_Lasso");T("橡皮","erase","chooseEdittingTool_Eraser");A("结构透视","perspective","perspective");A("撤销","undo","undo");A("重做","redo","redo");A("3D 结构整理","clean3d","clean3d");
    G("化学键");T("单键","bond","chooseBondTool_Solid");T("双键","double","chooseMultipleBondsTool_DoubleBond");T("三键","triple","chooseMultipleBondsTool_TripleBond");T("交叉双键","doubleEither","chooseMultipleBondsTool_DoubleEitherBond");T("实楔","wedge","chooseBondTool_Wedged");T("虚楔","hashed","chooseBondTool_Hashed_Wedged");T("空楔","hollow","chooseBondTool_Hollow_Wedged");T("虚线","dash","chooseBondTool_Dashed");T("点线","dot","chooseBondTool_DottedHydrogen");T("短线","hash","chooseBondTool_Hashed");T("粗键","bold","chooseBondTool_Bold");T("波浪","wave","chooseBondTool_Wavy");T("配位","arrow","chooseMultipleBondsTool_DativeBond");v.back().items.push_back(Button("mechanism.allene","插入连烯","allene","@allene"));
    G("环与碳链");const char* names[]={"三元环","四元环","五元环","六元环","七元环","八元环"};const char* commands[]={"Cyclopropane","Cyclobutane","Cyclopentane","Cyclohexane","Cycloheptane","Cyclooctane"};for(int i=0;i<6;i++)T(names[i],"ring"+std::to_string(i+3),"chooseRingTool_"+std::string(commands[i]));T("苯环","benzene","chooseRingTool_Benzene");T("二烯环","diene","chooseRingTool_Cyclopentadiene");T("离域虚线","insetDash","@insetDash");T("椅式 Ⅰ","chair","chooseRingTool_Chair_Cyclohexane1");T("曲折链","chain","chooseAlkaneTool_Snaking_Chain");T("收起或展开重复结构","repeatChain","@collapseRepeat");
    G("图形与标注");T("箭头","arrow","chooseArrowTool_Large_Solid");T("曲线","curve","choosePenTool_DrawCurve");T("圆形","oval","chooseDrawingTool_Circle_Hollow");T("矩形","rect","chooseDrawingTool_Rectangle_Hollow");T("圆角矩形","roundRect","chooseDrawingTool_RoundRect_Hollow");T("方括号","bracket","chooseBracketTool_SquareBrackets");T("圆括号","paren","chooseBracketTool_Parenthesis");T("负电荷","minus","chooseSymbolTool_CircleMinus");T("正电荷","plus","chooseSymbolTool_CirclePlus");T("自由基","radical","chooseSymbolTool_Radical");T("编辑曲线","pen","choosePenTool_EditCurve");T("直线","bond","chooseDrawingTool_Line");T("虚线框","dottedRect","chooseDrawingTool_Rectangle_Dashed");T("圆角虚线框","roundDashed","chooseDrawingTool_RoundRect_Dashed");
    G("文字与格式");T("文字","text","chooseEdittingTool_Text");A("字体","font","font");A("颜色","color","color");A("加粗","boldText","flag",kBold);A("斜体","italic","flag",kItalic);A("下划线","under","flag",kUnderline);A("化学式","formula","flag",kFormula);A("下标","sub","flag",kSubscript);A("上标","super","flag",kSuperscript);A("左对齐","textalign0","textalign",0);A("居中","textalign1","textalign",1);A("右对齐","textalign2","textalign",2);A("字号 +","sizeUp","size",1);A("字号 −","sizeDown","size",-1);A("两端对齐","textalign3","textalign",3);
    G("排列与变换");A("编组","group","group");A("解组","ungroup","ungroup");A("合并","merge","merge");A("左对齐","align0","align",0);A("水平居中","align1","align",1);A("右对齐","align2","align",2);A("顶部对齐","align3","align",3);A("垂直居中","align4","align",4);A("底部对齐","align5","align",5);A("水平分布","distH","distribute",0);A("垂直分布","distV","distribute",1);A("旋转 90°","rotate","rotate");A("水平翻转","flipH","flip",0);A("垂直翻转","flipV","flip",1);A("置于顶层","front","unsupported",1);A("置于底层","back","unsupported",2);A("前移一层","layerUp","unsupported",3);A("后移一层","layerDown","unsupported",4);
    G("画布");
    A("右侧加列","canvasColAdd","canvasColumns",1);A("下方加行","canvasRowAdd","canvasRows",1);A("锁定","lock","lockSelection");
    A("右侧减列","canvasColRemove","canvasColumns",-1);A("下方减行","canvasRowRemove","canvasRows",-1);A("解锁","unlock","unlockSelection");
    for(auto& g:v)for(auto& b:g.items){if(b.cmd=="@unsupported"&&b.arg==1)b.cmd="@front";if(b.cmd=="@unsupported"&&b.arg==2)b.cmd="@back";if(b.cmd=="@unsupported")b.enabled=false;}
    return v;
}
#include "ribbon_tabs.hpp"
static std::vector<Group> compactHomeTools(){
    const auto full=makeTools();
    std::vector<Group> compact;
    auto add=[&](const char* name,size_t source,std::initializer_list<size_t> indices){
        Group group;group.name=name;
        for(auto index:indices)group.items.push_back(full.at(source).items.at(index));
        compact.push_back(std::move(group));
    };
    add("选择与编辑",0,{0,1,2});
    add("撤销与重做",0,{4,5});
    add("化学键",1,{0,1,2,4,5});
    add("常用环",2,{6,3,2,0,1,10});
    add("箭头与标注",3,{0,2,3,8,7});
    add("文字与颜色",4,{0,2});
    return compact;
}
uint32_t mods(){return (GetKeyState(VK_CONTROL)<0?uint32_t(kModControl):0u)|(GetKeyState(VK_SHIFT)<0?uint32_t(kModShift):0u)|(GetKeyState(VK_MENU)<0?uint32_t(kModAlt):0u);}
#include "nicknames.hpp"
#include "chem_service.hpp"
#include "cleanup_worker.hpp"
// Only immutable request data crosses threads. Read results after done acquires the write.
struct PendingChemistry {
    std::atomic<bool> done{false},cancel{false};
    bool ok=false;
    std::string output;
    static std::shared_ptr<PendingChemistry> start(std::string input,std::string mime,std::string target,std::string action){
        auto job=std::make_shared<PendingChemistry>();
        try{
            std::thread([job,input,mime,target,action]{
                try{job->ok=chemservice::run(nullptr,input,mime,target,action,&job->output,&job->cancel);}
                catch(...){job->output="计算失败";}
                job->done.store(true);
            }).detach();
        }catch(...){job->output="无法启动后台任务";job->done=true;}
        return job;
    }
};
#include "ambiguity_dialog.hpp"
#include "enumeration_choices.hpp"
#include "inline_text.hpp"
#include "shortcut_config.hpp"
#include "shortcut_hints.hpp"
#include "settings_dialog.hpp"
#include "drawing_settings.hpp"
#include "chem_dialog.hpp"
#include "nmr_2d_dialog.hpp"
#include "nmr_dialog.hpp"
#include "engine/single_bond_cycle.hpp"
#include "rotation_cursor.hpp"
#include "cad_cursor.hpp"
#include "chat_transcript.hpp"
#include "autosave.hpp"
#include "ai_window.hpp"
#include "settings_window.hpp"
#include "table_editor.hpp"
std::wstring arrowLabel(const arrows::PresetSpec& preset);
static std::wstring executableDirectory(){
    wchar_t exe[32768]={};
    GetModuleFileNameW(nullptr,exe,32768);
    std::wstring path=exe;
    auto slash=path.find_last_of(L"\\/");
    return slash==std::wstring::npos?std::wstring():path.substr(0,slash);
}
static bool ocsrRuntimeAvailable(){
    auto base=executableDirectory();
    return GetFileAttributesW((base+L"\\ocsr_geometry.py").c_str())!=INVALID_FILE_ATTRIBUTES&&
       GetFileAttributesW((base+L"\\ocsr_service.py").c_str())!=INVALID_FILE_ATTRIBUTES;
}
static bool fileExists(const std::wstring& path){
    DWORD attr=GetFileAttributesW(path.c_str());
    return attr!=INVALID_FILE_ATTRIBUTES&&!(attr&FILE_ATTRIBUTE_DIRECTORY);
}
static bool aiAssistantAvailable(){
    return fileExists(executableDirectory()+L"\\ai_assistant.py");
}
// The AI assistant runs on the Python interpreter named by chemistry_backend.ini
// (after the single-runtime migration that is chemistry_python\python.exe). The
// old check for a separate python\python.exe hid "开始 AI 绘图" on every install
// that only ships the merged runtime, leaving just "AI 设置" in the AI tab.
static std::wstring backendPythonPath(){
    std::wstring dir=executableDirectory();
    wchar_t buffer[32768]={};
    // Shipped next to the EXE; when the install folder is read-only (Store/MSIX) a
    // user can drop an override into the writable data folder instead.
    std::wstring ini=apppaths::settingsFile(L"chemistry_backend.ini");
    for(const wchar_t* key:{L"Python",L"ChemistryPython"}){
        DWORD length=GetPrivateProfileStringW(L"Backend",key,L"",buffer,32768,ini.c_str());
        if(!length)continue;
        std::wstring path=buffer;
        if(path.empty())continue;
        bool absolute=(path.size()>1&&path[1]==L':')||(path.size()>1&&path[0]==L'\\'&&path[1]==L'\\');
        if(!absolute)path=dir+L"\\"+path;
        if(fileExists(path))return path;
    }
    for(const wchar_t* fallback:{L"\\chemistry_python\\python.exe",L"\\python\\python.exe"}){
        std::wstring path=dir+fallback;
        if(fileExists(path))return path;
    }
    return std::wstring();
}
static bool aiDrawingAvailable(){
    return aiAssistantAvailable()&&!backendPythonPath().empty()&&fileExists(executableDirectory()+L"\\ai_plugins\\plugin.xml");
}
static bool aiRecognitionAvailable(){
    return aiAssistantAvailable()&&ocsrRuntimeAvailable();
}
#include "model_panel.hpp"

#include "page_brush.hpp"
#include "page_brush_export.hpp"
#include "left_quick_toolbar.hpp"
struct TemplateThumbnail;
struct WorkspaceResult {
    enum Kind { Command, Settings, Ring, Bio, Reagent, Drug, UserTemplate, Name, Smiles, Resolved, History };
    Kind kind;
    std::wstring title,detail,subtitle,sourceLabel,badge,formulaHint,displayTitle,groupHeader;
    int index=0,rank=0,parentIndex=-1,variantIndex=-1;
    bool multiVariant=false,casCandidate=false;
    std::string command,iconName,stableKey,filterGroup;
    std::shared_ptr<Session> source;
    WorkspaceResult(Kind k,std::wstring t,std::wstring d,int i,int r)
        :kind(k),title(std::move(t)),detail(std::move(d)),index(i),rank(r){}
};
namespace branch_flow {struct Model;struct Drag;}
struct App : TextEditHost {
    std::shared_ptr<branch_flow::Drag> flowDrag;
    void commitFlow(branch_flow::Model model,const std::vector<ObjectRef>& old);
    bool selectedFlow(branch_flow::Model& model);
    bool beginFlowDrag(Vec2 pixel);
    void updateFlowDrag(Vec2 pixel,bool individual,bool finish);
    void drawFlowGrips(HDC dc);
    struct WorkspaceFilterPill { std::string key; std::wstring label; RectF rect; };
    struct WorkspaceVariantOption {
        std::wstring label;
        int variantIndex=-1,sourceIndex=-1,sugarIndex=-1;
        bool sugarMirror=false;
        std::string formula,smiles;
    };
    HWND workspaceEdit=nullptr,workspaceList=nullptr,workspacePanel=nullptr;
    HFONT workspaceFont=nullptr;
    int workspaceFontPixels=0;
    bool workspaceBusy=false,workspaceComposing=false,workspaceHistoryMode=false;
    bool workspaceClearHover=false,workspaceEditHasText=false;
    int workspaceHoverIndex=-1,workspaceHoverFilter=-1,workspaceHoverVariant=-1;
    int workspaceHoverButton=0,workspacePressedButton=0;
    bool workspaceActionHover=false,workspaceActionPressed=false,workspaceTwoColumn=true;
    int workspacePanelW=0,workspacePanelH=0,workspaceSplitX=0,workspaceTopBandH=0;
    RectF workspaceActionRect,workspaceCopySmilesRect,workspaceFavoriteRect,workspaceClearHistoryRect;
    RectF workspaceClearRect,workspaceVariantTrackRect;
    Formula workspacePreviewFormula;
    size_t workspacePreviewAtoms=0,workspacePreviewBonds=0;
    std::string workspaceActiveFilter;
    std::vector<WorkspaceFilterPill> workspaceFilterPills;
    std::vector<WorkspaceVariantOption> workspacePreviewVariants;
    int workspacePreviewVariantSel=0;
    std::vector<RectF> workspaceVariantRects;
    std::vector<WorkspaceResult> workspaceAllResults,workspaceResults;
    std::vector<std::tuple<std::wstring,std::wstring,std::wstring>> workspaceCustomEntries;
    std::shared_ptr<TemplateThumbnail> workspaceThumbnail;
    std::map<std::string,std::shared_ptr<TemplateThumbnail>> workspaceMiniThumbs;
    std::set<std::string> workspaceMiniThumbFailed;
    void paintWorkspaceSearchBox(Graphics& g,RectF card);
    void syncWorkspaceSearch(bool place=false);
    void focusWorkspaceSearch();
    void clearWorkspaceSearch();
    void hideWorkspaceResults();
    void updateWorkspaceResults(bool force=false);
    void applyWorkspaceFilter(const std::string& filter);
    void showWorkspaceResults();
    void loadWorkspacePreviewThumbnail();
    void layoutWorkspacePreviewControls();
    void previewWorkspaceResult();
    void selectWorkspaceVariant(int localIndex);
    bool cycleWorkspaceTabKey(bool reverse=false);
    bool copyWorkspaceSmiles();
    void toggleWorkspaceFavorite();
    void activateWorkspaceResult();
    std::shared_ptr<PendingChemistry> casPreview;
    std::wstring casQuery;
    bool casFailed=false;
    void pollCasPreview();
    void stopCasPreview(){
        if(casPreview)casPreview->cancel=true;
        casPreview.reset();casQuery.clear();casFailed=false;
        if(h)KillTimer(h,0x4CA5);
    }
    bool paintWorkspaceRow(const DRAWITEMSTRUCT&);
    void paintWorkspacePanel(Graphics& g,int panelW,int panelH);
    std::vector<WorkspaceResult> searchWorkspace(const std::wstring& input);
    static LRESULT CALLBACK workspaceSearchProc(HWND,UINT,WPARAM,LPARAM,UINT_PTR,DWORD_PTR);
    static LRESULT CALLBACK workspacePanelProc(HWND,UINT,WPARAM,LPARAM);
    pagebrush::State pageBrush;
    ModelPanel modelPanel;
    void ionMenu();
    void shareTemplateSearch(RingLibraryPicker& picker,int origin,bool openFavorites=false);
    void textEditChanged()override;void textEditSelectionChanged()override;void textEditCompositionChanged(bool on)override;void textEditFinishing()override;
    StudioTableEditor tableEditor;bool tableChecking=false;void tableCheck(const std::string& dir);void tableCommand(const std::string& op);bool tablePick(Vec2 point,bool open=false);ObjectId insertTable(uint32_t rows,uint32_t cols,bool three,double cellWidth=64,double cellHeight=24);
    bool tableDragPending=false,tableDragActive=false;ObjectId draggedTable=kInvalidObjectId;DocumentId tableDragDocument=0;uint64_t tableDragSerial=0;Vec2 tableDragPress,tableDragDelta;
    ObjectId tableAt(Vec2 point,uint32_t* row=nullptr,uint32_t* col=nullptr)const;bool beginTableDrag(Vec2 pixel,uint32_t modifiers);void updateTableDrag(Vec2 pixel,uint32_t modifiers);void finishTableDrag(Vec2 pixel,uint32_t modifiers);void cancelTableDrag();const render::Scene& tableDragScene();
    render::Scene tablePreview;std::vector<size_t> tablePreviewSlots;uint64_t tablePreviewDocument=0,tablePreviewSerial=0;void tableContextMenu(Vec2 point,POINT screen);
    struct TableControls{ObjectId table=kInvalidObjectId;uint32_t rows=0,cols=0;RectF addRow,delRow,addCol,delCol;};bool tableControlLayout(TableControls* out)const;bool tableControlClick(Vec2 pixel,uint32_t modifiers);
    AiWindow ai;DocumentId aiDocument=0;uint64_t aiDocumentDigest=0;std::vector<ObjectRef> aiSelection;Vec2 aiOrigin;bool aiFileCoordinates=false;double aiWidth=0;uint32_t aiColor=0x000000FFu;
    std::string aiContext();std::string applyAI(const std::string& bytes);void showAI(const std::string& prompt="",bool settings=false);void aiCheck(const std::string& dir);struct StepPlan { Command command; std::shared_ptr<std::vector<ObjectRef>> created=std::make_shared<std::vector<ObjectRef>>(); std::shared_ptr<bool> wrapped=std::make_shared<bool>(false); std::string detail; };
    StepPlan planMechanismStep(const Document& doc,const std::vector<ObjectRef>& selection,const std::vector<ObjectRef>& scene,int mode,int arrowStyle,bool interactive,bool keepLossStructures=false);
    void generateMechanismStep(int mode=0,int arrowStyle=0);void reagentMenu(bool inorganic);void drugMenu();void placeReagent(Vec2 center);bool allenePlacing=false;void insertReactiveCenter(bool allene,const Vec2* point=nullptr);void insertMechanismRole(bool base);void catalyticAction(int action);bool editCycleNode(ObjectRef ref);bool catalyticFold(bool expand);bool catalyticEllipse(ObjectRef ref,graphics::ShapeParams* out=nullptr);ObjectId catalyticShape=kInvalidObjectId;void insertMechanismProton();void attachMechanismHydrogen(ObjectId id);void applyMechanismElectronState(int state,bool circled=false);bool mechanismStepChecking=false;void mechanismStepCheck(const std::string& dir);bool electronStateChecking=false;void electronStateCheck(const std::string& dir);bool mechanismInferChecking=false;void mechanismInferCheck(const std::string& dir);void aiUxCheck(const std::string& dir);void skillUpdateCheck(const std::string& dir);
    void showOcsr();void showOcsrDemo();void showImageToStructure();void openImageToStructure(const std::wstring& imagePath);bool insertOcsrStructure(const std::string& cdxmlPath,const std::string& recordPath,std::wstring& error);bool copyOcsrStructure(const std::string& cdxmlPath,std::wstring& error);
    bool stereoLabelChecking=false;void stereoLabelCheck(const std::string& dir);bool uiChecking=false,chromeChecking=false,aiChecking=false,aiLiveChecking=false,textWrapChecking=false,textExtendChecking=false,ringLibraryChecking=false,templateLibraryChecking=false;void templateLibraryCheck(const std::string& dir);void ringLibraryCheck(const std::string& dir);void textExtendCheck(const std::string& dir);void settingsAiCheck(const std::string& dir);void groupDirectionCheck(const std::string& dir);void completionCheck(const std::string& dir);bool groupDirectionChecking=false,completionChecking=false;void textWrapCheck(const std::string& dir);bool clipboardChecking=false;void clipboardCheck(const std::string& dir);bool arrowShortcutChecking=false;void arrowShortcutCheck(const std::string& dir);
    bool crosshairs=false,rulers=false,splitter=false,pointerOverCanvas=false,selectionCursorReset=true;uint64_t cursorRequests=0;Vec2 pointerPixel;std::string pendingName;
    std::unique_ptr<Bitmap> overviewDrawing;
    DocumentId overviewDocument=0;uint64_t overviewSerial=0;
    Box overviewPage;
    void canvasGuides(HDC target);void appendTableDragControls(render::OverlayScene& overlay);
    StudioSettingsWindow settingsWindow,groupsWindow;void showSettings(int category=0);void showCustomGroups();
    bool illustratedTutorial=false,firstSheetPreview=false;
    int guideLanguage=-1;
    void openIllustratedTutorial();
    DrawingSettings drawingSettings;
    void enableBondHabits(){
        s.bondDirectionBalance=[](int axis,int delta){
            auto file=apppaths::dataFile(L"interface.ini");
            const wchar_t* key=axis==1?L"Horizontal":L"Vertical";
            HANDLE lock=nullptr;
            if(delta){
                lock=CreateMutexW(nullptr,FALSE,L"Local\\MoleculeStudioBondDirection");
                if(!lock)return 0;
                auto wait=WaitForSingleObject(lock,1000);
                if(wait!=WAIT_OBJECT_0&&wait!=WAIT_ABANDONED){CloseHandle(lock);return 0;}
            }
            int value=int(GetPrivateProfileIntW(L"BondDirection",key,0,file.c_str()));
            if(delta){
                value=std::max(-100000000,std::min(100000000,value))+delta;
                WritePrivateProfileStringW(L"BondDirection",key,std::to_wstring(value).c_str(),file.c_str());
                ReleaseMutex(lock);CloseHandle(lock);
            }
            return value;
        };
    }
    void applyDrawingDefaults(){drawingSettings.apply(s.doc);textEditor.nextFamily=U(drawingSettings.captionFontName);textEditor.nextSize=drawingSettings.captionFontSize;s.graphicsWidth=0;s.refresh();}
    ObjectId electronDragAtom=kInvalidObjectId;
    ObjectId electronDragText=kInvalidObjectId;
    Vec2 electronDragHostPosition;
    int electronDragSite=2,electronDragPair=-1;
    Vec2 electronDragPress,electronDragCenter;
    enum { attachedProtonDragSite=6 };
    std::unique_ptr<Session> attachedProtonPreview;
    Vec2 attachedProtonPreviewPosition;
    void updateAttachedProtonDrag(Vec2 pixel,bool finish);
    bool beginElectronMarkerDrag(Vec2 pixel,uint32_t modifiers=0);
    struct ElectronMarkerHit {ObjectId atom=kInvalidObjectId;int site=0,pair=-1;Vec2 center;};
    ElectronMarkerHit selectedElectronMarker;
    DocumentId selectedElectronDocument=0;
    uint64_t selectedElectronRevision=0;
    bool electronMarkerSelected() const;
    bool deleteSelectedElectronMarker();
    void appendElectronMarkerSelection(render::OverlayScene& overlay) const;
    ElectronMarkerHit electronMarkerAt(Vec2 point,double tolerance,bool includeEditingSites,bool deleting=false) const;
    void deleteElectronMarker(ElectronMarkerHit hit);
    void updateElectronMarkerDrag(Vec2 pixel,bool finish);
    void cancelElectronMarkerDrag();
    bool radicalPlacing=false;void applyRadical(const std::vector<ObjectId>& atoms);
    int partialChargePlacement=0;
    void placePartialCharge(Vec2 point);
    bool equivalencePlacement=false;
    void placeEquivalence(Vec2 point);
    bool virtualBondTool=false;
    ObjectId virtualBondOrigin=kInvalidObjectId;
    void virtualBondGesture(PointerPhase phase,Vec2 point);
    bool ringPlacing=false,ringPreferencesLoaded=false,ringHoldPending=false,ringHoldFired=false;int ringVariant=10;Vec2 ringHoldPoint;std::vector<int> ringRecent;
    bool ringButtonAt(float x,float y);void ringMenu();void loadRingPreferences();void rememberRing(int index);void beginRingPlacement();void cancelRingPlacement();ObjectId insertRingTemplate(int index,Vec2 center,double rotation=0);
    std::shared_ptr<Session> placementPreview;
    Vec2 placementOrigin,placementPivot,placementPointer;
    std::vector<PreviewItem> placementOutlines;
    bool placementUpdatePending=false;
    double placementPaintedAngle=0;
    void drawTemplateDrag(double angle);
    double templateDragAngle(Vec2 point)const;
    void startTemplateDrag(Vec2 point);
    void finishTemplateDrag(Vec2 point);
    void clearTemplateDrag();
    bool customPlacement=false;std::string customPlacementName;void addCustomTemplate();void transferCustomTemplate(bool importing);void customTemplateMenu();void placeCustomTemplate(Vec2 center);void customTemplateCheck(const std::string& dir);bool customTemplateChecking=false;
    bool reagentPlacing=false;int reagentIndex=0;bool bioPlacing=false,bioPreferencesLoaded=false;int bioIndex=0;std::vector<int> bioRecent;std::shared_ptr<Session> bioSource;
    bool projectionChecking=false;ObjectId projectionAxis(Vec2 point);void convertProjection(ObjectId axis,int kind,int variant);void projectionMenu(int kind);void sugarProjectionMenu();void haworthProjectionMenu();bool editProjectionEndpoint(Vec2 point,bool probe=false,Vec2* capture=nullptr);bool projectionCapture(Vec2 pixel,Vec2* capture=nullptr);void appendProjectionCapture(render::OverlayScene& overlay);bool projectionWasHot=false;
    ObjectId arrowHandleAt(Vec2 pixel,Vec2* point=nullptr,uint32_t modifiers=mods());
    bool arrowHandleFeedback(Vec2* point);
    void appendArrowHandleCapture(render::OverlayScene& overlay);
    bool arrowHandleWasHot=false;bool prepareStereoLabels(std::string* output);std::string stereoCacheInput,stereoCacheOutput;bool stereoCacheOk=false;void armProjection(int kind,int variant);
    void cancelBioPlacement();void placeBioComponent(Vec2 center);void loadBioPreferences();void rememberBio(int index);
    bool phenalenePlacing=false;ObjectId insertPhenalene(Vec2 center);void cancelPhenalenePlacement();
    bool temporaryLasso=false,lassoReleasePending=false;
    void releaseTemporaryLasso(){
        if(!temporaryLasso)return;
        temporaryLasso=lassoReleasePending=false;
        if(s.entries[s.activeIndex].command=="chooseSelectionTool_Lasso")s.activateCommand("chooseSelectionTool_Marquee");
        updateCanvasCursor();invalidate();
    }
    bool perspectiveTool=false,perspectiveDragging=false,perspectiveChecking=false;
    std::set<ObjectId> perspectiveAtoms;Vec2 perspectivePivot,perspectivePress;double perspectiveYaw=0,perspectivePitch=0;DocumentId perspectiveDocument=0;uint64_t perspectiveRevision=0;struct TiltAtom{Vec2 xy,projected;double z,projectedZ;bool selected;};
    struct TiltInk{size_t slot,a,b;uint32_t color;bool shade;};
    struct TiltPreview{render::Scene scene;std::vector<TiltAtom> atoms;std::vector<TiltInk> ink;double centerZ=0;bool dirty=false;};
    std::unique_ptr<TiltPreview> perspectivePreview;
    uint64_t perspectiveFrame=0;
    const render::Scene& perspectiveScene();
    bool beginStructurePerspective(Vec2 pixel);void updateStructurePerspective(Vec2 pixel,uint32_t modifiers);void finishStructurePerspective(Vec2 pixel,uint32_t modifiers);
    bool transformDragging=false;int transformHandle=-1;Box transformBox;Vec2 transformPivot,transformPress;
    selection::Affine2 transformMatrix;std::vector<ObjectRef> transformRefs;std::set<ObjectRef> transformOwned;uint64_t transformRevision=0;
    bool wrapDragging=false;int wrapHandle=-1;ObjectId wrapText=kInvalidObjectId;int wrapAlign=0;double wrapLeft=0,wrapRight=0,wrapStartWidth=0,wrapOldPositionX=0;bool wrapHadWidth=false;std::string wrapOldWidth;uint64_t wrapPreviewAt=0;
    bool textWrapBox(Box* box);bool beginTextWrap(Vec2 pixel,int handle);void updateTextWrap(Vec2 pixel);void finishTextWrap(Vec2 pixel);void cancelTextWrap();
    std::vector<Vec2> selectionHandlePoints();int selectionHandleAt(Vec2 pixel);bool beginSelectionTransform(Vec2 pixel,uint32_t modifiers);
    void updateSelectionTransform(Vec2 pixel,uint32_t modifiers);void finishSelectionTransform(Vec2 pixel,uint32_t modifiers);void cancelSelectionTransform();const render::Scene& selectionTransformScene();
    Vec2 bondRotationVector,bondRotationDelta;
    uint64_t bondRotationPreviewRevision=0;
    std::vector<ObjectRef> bondRotationAtoms;
    std::unique_ptr<Session> bondRotationPreview;
    bool beginBondRotation(Vec2 point);
    render::Scene transformPreview;std::vector<size_t> transformPreviewSlots;uint64_t transformPreviewDocument=0,transformPreviewSerial=0;
#ifdef MOLECULE_STUDIO_DX11
    std::vector<dx11::Renderer::RotationTarget> rotationTargets;uint64_t rotationGesture=0;bool rotationGpuEligible=false;Box rotationSweepBounds;
    uint64_t cachedMoveGesture=0,cachedMoveSerial=0;
    std::vector<dx11::Renderer::RotationTarget> moveTargets;
#endif
    ShortcutConfig shortcuts;bool cloneDragging=false;Vec2 clonePress,cloneDelta;std::vector<ObjectRef> cloneRefs;std::shared_ptr<Session> cloneSource;bool selectionArrowEdit=false;
    mutable uint64_t hintGeneration=uint64_t(-1);mutable std::map<std::string,std::vector<shortcut_hints::Context>> hintCache;
    InlineTextEditor textEditor;bool textPlacing=false;Vec2 textPress;HWND fontBox=0,sizeBox=0,colorBox=0;HFONT textUiFont=0;bool syncingTextControls=false;
    MarqueeBackdrop brushBackdrop,brushComposite;bool prepareBackdrop(MarqueeBackdrop&,int,int);
    MarqueeBackdrop textBackdrop;bool textBackdropBuilding=false;
    size_t textBackgroundBuilds=0;bool renderTextBackdrop();
    bool embedded=false;ole::DocumentObject* oleObject=nullptr;
    bool liveSizing=false,resizePending=false;size_t resizeLayouts=0,resizePreviews=0;
    bool benchmarking=false;size_t shellPaints=0,canvasPaints=0;double shellMs=0,canvasMs=0;render::RenderStats lastStats;double lastOverlayMs=0,lastSceneMs=0,lastDrawMs=0,lastPresentMs=0,lastGuidesMs=0;std::string lastTitle,lastChrome,lastStatus,lastHover;
    static double now(){return std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();}
    void benchmark();
    void benchmarkFile(const std::string& file);
    void canvasBench(const std::string& file);
    void firstEditBench(const std::string& file,const std::string& out);void rigidDragCheck(const std::string& dir);
    std::unique_ptr<NmrDialog> nmrPage;std::unique_ptr<Nmr2dDialog> nmr2dPage;HWND nmrChild=0;bool isNmrPage()const{return bool(nmrPage)||bool(nmr2dPage);}void openNmrTab(const std::string& snapshot);void openNmr2dTab(const std::string& snapshot,const std::string& experiment,const std::string& solvent,const std::string& sourceName="");HWND focusSurface()const{return nmrChild?nmrChild:(textEditor.active&&IsWindowVisible(edit)?edit:canvas);}
    bool reviewEditor=false;std::function<void()> reviewChanged;
    TabHost* host=nullptr;bool tabChild=false,quitOnDestroy=true;void createGraphics();void notifyTitleChanged();
    float tabBandH()const;void layoutTabBand();void paintTabBand(Graphics& g);bool tabHotkey(UINT m,WPARAM wp);RectF infoRect,arrowToolPreview;
    void clickArrowTool(){
        if(s.entries[s.activeIndex].command==arrowCommand()){
            arrowMenu();invalidate();return;
        }
        execute(Button("graphics.arrowTool",arrowPresetName(),"arrow","@arrowTool"));
    }
    bool activateArrowPreview(float x,float y){
        if(!arrowToolPreview.Contains(x,y))return false;
        clickArrowTool();
        return true;
    }
    studio::rapid_sprout::State rapidSprout;bool rapidSproutChecking=false,hoverDeleteChecking=false;
    elementpalette::Palette elements;
    void initializeElements();void selectElement(int z);void placeElement(Vec2 point);void recolorElement(int z);void elementPaletteCheck(const std::string& dir);
    LeftQuickToolbar leftToolbar;
    void initializeLeftToolbar();
    int leftGutterPx()const{return (reviewEditor||isNmrPage())?0:int(LeftQuickToolbar::gutterWidth*scale);}
    Session s;HWND h=0,canvas=0,hbar=0,vbar=0,edit=0,apply=0,cancel=0,tip=0;HDC dc=0;HGLRC rc=0;std::unique_ptr<render::Backend> gl;compatible::Renderer* compatibleRenderer=nullptr;bool closeChecking=false,canvasDestroySeen=false,rendererReleasedBeforeCanvasDestroy=false;
#ifdef MOLECULE_STUDIO_DX11
    dx11::Renderer* dx11Renderer=nullptr;
#endif
    void shutdownRenderer(){if(gl)rendererReleasedBeforeCanvasDestroy=!canvasDestroySeen&&IsWindow(canvas);if(rc&&dc)wglMakeCurrent(dc,rc);if(gl){gl->destroy();gl.reset();}compatibleRenderer=nullptr;
#ifdef MOLECULE_STUDIO_DX11
        dx11Renderer=nullptr;
#endif
if(rc){wglMakeCurrent(nullptr,nullptr);wglDeleteContext(rc);rc=nullptr;}if(dc){ReleaseDC(canvas,dc);dc=nullptr;}}
    ~App(){if(workspaceFont)DeleteObject(workspaceFont);shutdownRenderer();}
    bool expandPending=false;uint64_t expandDigest=0;DocumentId expandDocument=0;std::vector<ObjectRef> expandSelection;
    ObjectRef repeatCaptionAt(Vec2 point) const{
        for(auto ref:s.objectsInBox(Box(point,point))){
            if(ref.kind!=ObjectKind::Text)continue;
            auto owner=s.topLevelRef(ref);
            if(owner.kind==ObjectKind::Group){
                auto group=s.doc.groups().alive(owner.id);
                if(group && group->label=="Repeat unit")return ref;
            }
        }
        return ObjectRef();
    }
    // Context clicks cover the whole repeat frame, including its empty
    // interior. Keep ordinary picking and caption dragging point-based.
    ObjectRef repeatContextAt(Vec2 point,ObjectRef picked){
        auto valid=[&](ObjectRef ref){
            auto g=ref.kind==ObjectKind::Group?s.doc.groups().alive(ref.id):nullptr;
            return g&&g->label=="Repeat unit"&&!g->members.empty()&&
                g->members.back().kind==ObjectKind::Text&&s.doc.texts().alive(g->members.back().id);
        };
        if(s.selected.size()==1&&valid(s.selected.front())){
            auto handles=selectionHandlePoints();
            if(handles.size()>=8&&studioio::inside(Box(handles[0],handles[7]),point))return s.selected.front();
        }
        auto caption=repeatCaptionAt(point);
        auto direct=s.topLevelRef(caption.valid()?caption:picked);
        if(valid(direct))return direct;
        // For unselected repeats accumulate all frames in one scene pass.
        std::map<ObjectRef,ObjectId> owners;
        std::map<ObjectId,Box> boxes;
        for(const auto& g:s.doc.groups().records()){
            if(!g.isAlive()||!valid({ObjectKind::Group,g.id}))continue;
            boxes.emplace(g.id,Box(Vec2(1,1),Vec2(-1,-1)));
            for(auto r:g.members)owners[r]=g.id;
        }
        if(boxes.empty())return {};
        auto include=[&](ObjectId id,Vec2 p){
            if(!p.finite())return;
            auto& box=boxes.at(id);
            if(box.empty())box=Box(p,p);else box.add(p);
        };
        for(auto& item:owners)if(item.first.kind==ObjectKind::Atom)
            if(auto atom=s.doc.atoms().alive(item.first.id))include(item.second,atom->position);
        for(auto& primitive:s.scene.primitives()){
            auto it=owners.find(primitive.source);
            if(it==owners.end()||primitive.bounds.empty())continue;
            include(it->second,primitive.bounds.min);include(it->second,primitive.bounds.max);
        }
        const double pad=s.view().deviceRadiusToDocument(s.view().dpiScale*.75)*3;
        ObjectRef result;double smallest=1.e100;
        for(const auto& item:boxes){
            const auto& b=item.second;
            if(!studioio::inside(b,point,pad))continue;
            double area=(b.max.x-b.min.x+2*pad)*(b.max.y-b.min.y+2*pad);
            if(area<smallest){result={ObjectKind::Group,item.first};smallest=area;}
        }
        return result;
    }
    ObjectRef repeatDragCaption;
    std::map<ObjectRef,Vec2> repeatDragOffsets;
    Vec2 repeatDragPress,repeatDragDelta,repeatPairOffset;
    Box repeatCountTravel;
    bool repeatDragMoved=false;
    bool beginRepeatCaptionDrag(Vec2 pixel,uint32_t modifiers);
    void updateRepeatCaptionDrag(Vec2 pixel,bool finish);
    void cancelRepeatCaptionDrag();
    void expandGroups();void collapseGroups();void collapseRepeat();
    std::vector<Group> groups=makeTools();std::vector<Button> quick;std::vector<Button> chemistryQuick={Button("quickConvertName","结构 ⇄ 名称","","@convertName"),Button("quickCleanStructure","结构整理","","@clean"),Button("quickExpandGroups","官能团展开","","@expandGroups"),Button("quickCollapseGroups","官能团收起","","@collapseGroups"),Button("quick3D","三维显示","","@open3D"),Button("quickImageToStructure","图片转结构","","@imageToStructure"),Button("quickStereoLabels","构型标注","","@stereoLabels"),Button("quickNMR","预测核磁","","@nmr"),Button("quickInspect","结构分析","","@inspectMenu")};float scale=1;int width=1500,height=920,top=260;bool down=false,pan=false,testing=false;bool leftPan=false;Vec2 panAt;ObjectId textId=kInvalidObjectId,atomId=kInvalidObjectId;
    // A double-click on a bond endpoint must edit that atom's label, not first
    // sprout a new bond from it. Track the click's history cursor so the sprout
    // committed by the first click can be undone when the second click arrives.
    size_t clickHistory=0;Vec2 clickPoint;bool lastBondClick=false;size_t lastBondClickHistory=0;Vec2 lastBondClickPoint;uint64_t lastBondClickTick=0;std::string hover,status="准备就绪",fileName="未命名结构",testOut;Formula info;uint64_t formulaSerial=0;std::vector<ObjectRef> formulaRefs;size_t formulaBuilds=0;
    // Hover popup for a system-name caption whose structure changed; and the
    // modal format question asked when pasting an external structure.
    HWND nameLinkTip=nullptr;std::wstring nameLinkTipText;
    ObjectId staleNameAt(Vec2 documentPoint);
    void ignoreNameChange(ObjectId id);
    std::string nameLinkTipAt(Vec2 documentPoint);
    void updateNameLinkTip(Vec2 documentPoint);
    void hideNameLinkTip();
    bool askPasteFormat(const studioio::DrawingFormat& source,const studioio::DrawingFormat& target,bool* adoptSource);
    App(){studio_ui::registerColorPickerBridge();quick={Button("new","新建","","@new"),Button("open","打开","","@open"),Button("save","保存","","@save"),Button("export","导出","","@export"),Button("fit","适合窗口","","@fit"),Button("settings","设置","","@settings"),Button("ribbonSize","展开","","@ribbonSize"),Button("fixedLength","锁定键长","","@fixedLength"),Button("ribbonPin","固定工具栏","","@ribbonPin"),Button("fileMenu","文件","","@fileMenu")};s.input.setKeymap(&shortcuts.chemistry);loadRibbon();applyDrawingDefaults();
        if(!ocsrRuntimeAvailable()){
            chemistryQuick.erase(std::remove_if(chemistryQuick.begin(),chemistryQuick.end(),[](const Button& b){return b.id=="quickImageToStructure";}),chemistryQuick.end());
            for(auto& group:groups)group.items.erase(std::remove_if(group.items.begin(),group.items.end(),[](const Button& b){return b.cmd=="@ocsr";}),group.items.end());
            groups.erase(std::remove_if(groups.begin(),groups.end(),[](const Group& g){return g.items.empty();}),groups.end());
        }
        for(auto& group:aiGroups){
            if(!aiAssistantAvailable())group.items.erase(std::remove_if(group.items.begin(),group.items.end(),[](const Button& b){return b.id=="ai.open"||b.id=="ai.example"||b.id=="ai.settings"||b.id=="ai.ocsr";}),group.items.end());
            else{
                if(!aiRecognitionAvailable())group.items.erase(std::remove_if(group.items.begin(),group.items.end(),[](const Button& b){return b.id=="ai.ocsr";}),group.items.end());
                if(!aiDrawingAvailable())group.items.erase(std::remove_if(group.items.begin(),group.items.end(),[](const Button& b){return b.id=="ai.example";}),group.items.end());
            }
        }
        aiGroups.erase(std::remove_if(aiGroups.begin(),aiGroups.end(),[](const Group& g){return g.items.empty();}),aiGroups.end());
        // The clipboard layer lives in interop.hpp with no UI dependency; install
        // the real dialog here. g_currentApp follows the active tab, so the
        // question always belongs to the document the user is looking at.
        if(!studioio::pasteFormatAsker())studioio::pasteFormatAsker()=[](const studioio::DrawingFormat& source,const studioio::DrawingFormat& target,bool* adoptSource){
            App* app=g_currentApp;if(!app)return false;return app->askPasteFormat(source,target,adoptSource);
        };
    }
    static constexpr float kTitleBandH=34.f;
    static constexpr float kTabRowY=kTitleBandH;
    static constexpr float kTabRowH=28.f;
    static constexpr float kGroupsTop=kTabRowY+kTabRowH+2.f;
    static constexpr UINT_PTR kRibbonAutoHideTimer=188;
    int ribbonTab=0;int generationArrowStyle=0;bool ribbonCompact=false,ribbonPinned=true,ribbonVisible=true;
    bool ribbonAutoSuppressed=false;
    int activeRibbonPopups=0;
    struct RibbonPopupGuard {
        App* app;
        explicit RibbonPopupGuard(App* a):app(a){if(app)++app->activeRibbonPopups;}
        ~RibbonPopupGuard(){if(app&&app->activeRibbonPopups>0)--app->activeRibbonPopups;if(app)app->checkAutoRibbonHide();}
    };
    bool showWordmark=true;
    float ribbonTabsLeft=76.f,ribbonTabsClipRight=0.f,ribbonTabsTotalWidth=0.f,ribbonTabScroll=0.f;
    bool ribbonTabsOverflow=false;
    RectF ribbonTabScrollLeft,ribbonTabScrollRight;
    void paintGenerationStyle(Graphics& g,const Button& b){
        const auto& colors=studio_ui::skinColors();
        if(hover==b.id)studio_ui::pointerTile(g,b.r,generationArrowStyle==b.arg);
        else if(generationArrowStyle==b.arg)roundbox(g,b.r,4,colors.selected);
        const float cx=b.r.X+b.r.Width*.5f,cy=b.r.Y+b.r.Height*.5f;
        const float span=std::min(25.f,b.r.Width-5.f);
        const float left=cx-span*.5f,right=cx+span*.5f;
        const float head=span*.24f,rise=head*.72f;
        Pen pen(teal,1.45f);
        pen.SetLineJoin(LineJoinRound);
        pen.SetStartCap(LineCapRound);pen.SetEndCap(LineCapRound);
        if(b.arg==0){
            g.DrawLine(&pen,left,cy,right-head*.60f,cy);
            SolidBrush ink(teal);
            PointF tip[]={{right,cy},{right-head,cy-rise},{right-head,cy+rise}};
            g.FillPolygon(&ink,tip,3);
            return;
        }
        // Match the generated equilibrium arrow: the short tip lines up with the long tail.
        auto harpoon=[&](float y,float length,float direction){
            const float tip=direction>0?right:left;
            PointF points[]={{tip-direction*length,y},{tip,y},{tip-direction*head,y-direction*rise}};
            g.DrawLines(&pen,points,3);
        };
        const float separation=std::min(3.f,b.r.Height*.13f);
        harpoon(cy-separation,b.arg==2?span*.53f:span,1.f);
        harpoon(cy+separation,b.arg==3?span*.53f:span,-1.f);
    }
    std::vector<std::pair<RectF,size_t>> compactMenus;bool ribbonIconsOnly=false,graphicsDense=false,graphicsAutoCompact=false,homeAutoCompact=false,otherAutoCompact=false,swallowHotkeyChar=false;
    // interface.ini carries user state (ribbon, TLC, skin, arrow preset, page defaults), so it lives in the writable data folder: the portable EXE folder when unpackaged, %LOCALAPPDATA%\\MoleculeStudio when packaged.
    std::wstring interfacePath(){return apppaths::dataFile(L"interface.ini");}
#include "locked_feedback.hpp"
#include "copy_feedback.hpp"
    // A first install has no saved Ribbon keys: the expanded ribbon is the default
    // (ChemDraw opens with its toolbars visible). Only an explicitly saved
    // Compact=1 or Pinned=0 restores a collapsed/auto-hidden toolbar.
    void loadRibbon(const std::wstring& settingsPath=std::wstring()){auto path=settingsPath.empty()?interfacePath():settingsPath;ribbonCompact=GetPrivateProfileIntW(L"Ribbon",L"Compact",0,path.c_str())!=0;ribbonPinned=GetPrivateProfileIntW(L"Ribbon",L"Pinned",1,path.c_str())!=0;ribbonVisible=ribbonPinned;auto& tlc=studio_tlc::preferences();tlc.lanes=std::max(1,std::min(12,int(GetPrivateProfileIntW(L"TLC",L"Lanes",3,path.c_str()))));tlc.spots=std::max(0,std::min(10,int(GetPrivateProfileIntW(L"TLC",L"Spots",1,path.c_str()))));tlc.diameter=std::max(1.,std::min(16.,GetPrivateProfileIntW(L"TLC",L"DiameterTenths",40,path.c_str())/10.));tlc.guides=GetPrivateProfileIntW(L"TLC",L"Guides",0,path.c_str())!=0;tlc.origin=GetPrivateProfileIntW(L"TLC",L"Origin",1,path.c_str())!=0;tlc.front=GetPrivateProfileIntW(L"TLC",L"Front",1,path.c_str())!=0;tlc.showRf=GetPrivateProfileIntW(L"TLC",L"ShowRf",0,path.c_str())!=0;std::vector<wchar_t> payload(131072);GetPrivateProfileStringW(L"TLC",L"Template",L"",payload.data(),DWORD(payload.size()),path.c_str());bool valid=false;auto draft=r62::experimental::decodeFigure(U(payload.data()),&valid);if(valid&&draft.kind==r62::experimental::FigureKind::TlcPlate&&r62::experimental::validateFigure(draft).ok()){tlc.plateTemplate=draft;tlc.customTemplate=true;}s.arcCurvatureMajor=GetPrivateProfileIntW(L"Arc",L"CurvatureMajor",0,path.c_str())!=0;s.arcCurvatureLocked=GetPrivateProfileIntW(L"Arc",L"CurvatureLocked",0,path.c_str())!=0;{wchar_t curve[80]={};GetPrivateProfileStringW(L"Arc",L"Curvature",L"0",curve,80,path.c_str());if(!DrawingSettings::parse(curve,-4,4,&s.arcCurvature))s.arcCurvatureLocked=false;}s.arcBendLocked=GetPrivateProfileIntW(L"Arc",L"Locked",0,path.c_str())!=0;if(s.arcCurvatureLocked)s.arcBendLocked=false;{wchar_t bend[80]={};GetPrivateProfileStringW(L"Arc",L"Bend",L"0.2071067811865475",bend,80,path.c_str());if(!DrawingSettings::parse(bend,-4,4,&s.arcBendRatio))s.arcBendLocked=false;}s.arrowHeadTier=std::max(0,std::min(4,int(GetPrivateProfileIntW(L"Arrow",L"HeadTier",3,path.c_str()))));arrowPreset=GetPrivateProfileIntW(L"Arrow",L"Preset",0,path.c_str());auto arrow=arrows::presetById(arrowPreset);if(!arrow){arrowPreset=0;arrow=arrows::presetById(0);}if(arrow&&arrow->family==arrows::ArrowFamily::Arc&&arrowPreset!=49&&arrowPreset!=57&&arrowPreset!=58){arrowPreset=58;WritePrivateProfileStringW(L"Arrow",L"Preset",L"58",path.c_str());}syncArrowSurfaces();}
    void saveRibbon(){auto path=interfacePath();WritePrivateProfileStringW(L"Ribbon",L"Compact",ribbonCompact?L"1":L"0",path.c_str());WritePrivateProfileStringW(L"Ribbon",L"Pinned",ribbonPinned?L"1":L"0",path.c_str());}
    void showRibbonGroup(size_t index){RibbonPopupGuard popupGuard(this);if(index>=visibleGroups().size())return;auto group=visibleGroups()[index];for(auto& b:group.items)if(b.cmd=="@addCustomTemplate")b.enabled=!s.selected.empty();for(size_t i=0,n=group.items.size();i<n;++i)if(group.items[i].cmd=="chooseTLCPlateTool")group.items.insert(group.items.begin()+i+1,Button("tlcSetup","薄层板点样设置…","tlcPlate","@tlcMenu"));HMENU menu=CreatePopupMenu();for(size_t i=0;i<group.items.size();i++){const auto& item=group.items[i];auto title=W(item.label);auto shortcut=shortcutFor(item);if(!shortcut.empty())title+=L"\t"+W(shortcut);studio_i18n::appendMenu(menu,MF_STRING|(item.enabled?0:MF_GRAYED),UINT_PTR(i+1),title.c_str());}POINT at={int(group.r.X*scale),int(group.r.GetBottom()*scale)};ClientToScreen(h,&at);int result=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_LEFTALIGN,at.x,at.y,0,h,nullptr);DestroyMenu(menu);if(result>0&&size_t(result)<=group.items.size()){auto& chosen=group.items[size_t(result)-1];if(chosen.icon=="chair"||chosen.icon=="chair2")chairMenu();else execute(chosen);}}

    bool isOwnedPopupWindow(HWND candidate)const{
        if(!candidate||!IsWindow(candidate)||!IsWindowVisible(candidate))return false;
        if(candidate==toolTip)return false;
        wchar_t cls[96]={};
        GetClassNameW(candidate,cls,96);
        if(_wcsicmp(cls,L"tooltips_class32")==0||_wcsicmp(cls,L"MoleculeStudioTip")==0||
           _wcsicmp(cls,L"MoleculeStudioNameLinkTip")==0)return false;
        if(wcscmp(cls,L"#32768")==0||_wcsicmp(cls,L"ComboLBox")==0)return true;
        if(candidate==workspacePanel)return true;
        const LONG_PTR style=GetWindowLongPtrW(candidate,GWL_STYLE);
        if((style&WS_POPUP)!=0){
            HWND owner=GetWindow(candidate,GW_OWNER);
            HWND root=h?GetAncestor(h,GA_ROOT):nullptr;
            if(owner&&(owner==h||(root&&owner==root)))return true;
        }
        return false;
    }
    bool isRibbonChildWindow(HWND w)const{
        if(!w)return false;
        for(HWND ctrl:{fontBox,sizeBox,colorBox,workspaceEdit,workspacePanel,workspaceList,modelPanel.editor}){
            if(ctrl&&(w==ctrl||IsChild(ctrl,w)))return true;
        }
        return false;
    }
    bool hasActiveRibbonPopup()const{
        if(activeRibbonPopups>0)return true;
        if(workspacePanel&&IsWindowVisible(workspacePanel))return true;
        if(fontBox&&IsWindowVisible(fontBox)&&SendMessageW(fontBox,CB_GETDROPPEDSTATE,0,0)!=0)return true;
        if(sizeBox&&IsWindowVisible(sizeBox)&&SendMessageW(sizeBox,CB_GETDROPPEDSTATE,0,0)!=0)return true;
        struct Probe { const App* app; bool found; };
        Probe probe{this,false};
        EnumThreadWindows(GetCurrentThreadId(),[](HWND w,LPARAM lp)->BOOL{
            auto* p=reinterpret_cast<Probe*>(lp);
            if(p->app->isOwnedPopupWindow(w)){p->found=true;return FALSE;}
            return TRUE;
        },reinterpret_cast<LPARAM>(&probe));
        return probe.found;
    }
    bool pointerInRibbonOrPopup(const POINT* screenOverride=nullptr)const{
        if(hasActiveRibbonPopup())return true;
        if(!screenOverride){
            HWND focused=GetFocus();
            if(focused&&isRibbonChildWindow(focused))return true;
        }
        POINT pt={};
        if(screenOverride)pt=*screenOverride;
        else if(!GetCursorPos(&pt))return false;
        if(h&&IsWindow(h)){
            POINT clientPt=pt;
            ScreenToClient(h,&clientPt);
            const int chromeBottom=std::max(top,int(std::ceil(kGroupsTop*scale)));
            if(clientPt.x>=0&&clientPt.x<width&&clientPt.y>=0&&clientPt.y<chromeBottom){
                if(screenOverride)return true;
                HWND under=WindowFromPoint(pt);
                HWND root=GetAncestor(h,GA_ROOT);
                if(!under||under==h||(root&&under==root)||isRibbonChildWindow(under)||isOwnedPopupWindow(under))return true;
            }
        }
        if(!screenOverride){
            HWND under=WindowFromPoint(pt);
            if(under&&(isRibbonChildWindow(under)||isOwnedPopupWindow(under)))return true;
        }
        return false;
    }
    void setAutoRibbonVisible(bool show){
        if(ribbonPinned){
            if(!ribbonVisible){ribbonVisible=true;layout();invalidate();}
            if(h)KillTimer(h,kRibbonAutoHideTimer);
            return;
        }
        if(reviewEditor||isNmrPage())return;
        if(ribbonVisible==show){
            if(show&&h)SetTimer(h,kRibbonAutoHideTimer,80,nullptr);
            return;
        }
        ribbonVisible=show;
        if(h){
            if(show)SetTimer(h,kRibbonAutoHideTimer,80,nullptr);
            else KillTimer(h,kRibbonAutoHideTimer);
        }
        layout();invalidate();
    }
    void noteTopPointerMove(float x,float y,bool fromNcCaption=false){
        if(ribbonAutoSuppressed){
            bool overPin=false;
            for(const auto& b:quick)if(b.id=="ribbonPin"&&b.r.X>=0.f&&b.r.Contains(x,y)){overPin=true;break;}
            if(!overPin)ribbonAutoSuppressed=false;
        }
        if(ribbonPinned||reviewEditor||isNmrPage())return;
        if(down||pan||cloneDragging||transformDragging||liveSizing)return;
        bool overWinCtrl=false;
        for(const auto& b:windowControls)if(b.r.Contains(x,y)){overWinCtrl=true;break;}
        const bool overInfo=(!isNmrPage()&&infoRect.Width>0.f&&infoRect.Contains(x,y));
        const bool inTopReveal=(fromNcCaption||(y>=0.f&&y<kGroupsTop))&&!overWinCtrl&&!overInfo;
        if(!ribbonVisible&&inTopReveal&&!ribbonAutoSuppressed){
            setAutoRibbonVisible(true);
        }else if(ribbonVisible&&!ribbonPinned&&h){
            SetTimer(h,kRibbonAutoHideTimer,80,nullptr);
        }
    }
    void checkAutoRibbonHide(const POINT* screenOverride=nullptr){
        if(ribbonPinned||!ribbonVisible)return;
        if(!pointerInRibbonOrPopup(screenOverride))setAutoRibbonVisible(false);
    }
    void scrollRibbonTabsBy(float delta){
        const float visible=std::max(0.f,ribbonTabsClipRight-ribbonTabsLeft);
        const float maxScroll=std::max(0.f,ribbonTabsTotalWidth-visible);
        ribbonTabScroll=std::max(0.f,std::min(maxScroll,ribbonTabScroll+delta));
    }
    void ensureRibbonTabVisible(int tab){
        if(tab<0||size_t(tab)>=ribbonTabs.size()||tab==3)return;
        const RectF& r=ribbonTabs[size_t(tab)].r;
        if(r.X<-1000.f)return;
        if(r.X<ribbonTabsLeft)ribbonTabScroll=std::max(0.f,ribbonTabScroll-(ribbonTabsLeft-r.X));
        else if(r.GetRight()>ribbonTabsClipRight)ribbonTabScroll+=r.GetRight()-ribbonTabsClipRight;
        const float visible=std::max(0.f,ribbonTabsClipRight-ribbonTabsLeft);
        const float maxScroll=std::max(0.f,ribbonTabsTotalWidth-visible);
        ribbonTabScroll=std::max(0.f,std::min(maxScroll,ribbonTabScroll));
    }

    std::vector<Group> graphicsGroups=makeExpandedTools(false),textGroups=makeExpandedTools(true),aiGroups=makeAITools(),tableGroups=makeTableTools(),templateGroups=makeTemplateTools(),mechanismGroups=makeMechanismTools(),databaseGroups=makeDatabaseTools();
    std::vector<Button> ribbonTabs={Button("tabHome","开始","","@tab",0),Button("tabGraphics","图形","","@tab",1),Button("tabText","文字","","@tab",2),Button("tabAI","AI","","@tab",3),Button("tabTable","表格","","@tab",4),Button("tabTemplates","模板","","@tab",5),Button("tabMechanism","机理绘制","","@tab",6),Button("tabDatabase","数据库","","@tab",7)};bool aiTabVisible=aiAssistantAvailable();
    std::vector<Group> compactHomeGroups=compactHomeTools();
    std::vector<Group>& visibleGroups(){return ribbonTab==7?databaseGroups:ribbonTab==6?mechanismGroups:ribbonTab==1?graphicsGroups:ribbonTab==2?textGroups:ribbonTab==3?aiGroups:ribbonTab==4?tableGroups:ribbonTab==5?templateGroups:ribbonCompact?compactHomeGroups:groups;}
    const std::vector<Group>& visibleGroups()const{return ribbonTab==7?databaseGroups:ribbonTab==6?mechanismGroups:ribbonTab==1?graphicsGroups:ribbonTab==2?textGroups:ribbonTab==3?aiGroups:ribbonTab==4?tableGroups:ribbonTab==5?templateGroups:ribbonCompact?compactHomeGroups:groups;}
    void switchTab(int tab){if(modelPanel.editor&&tab!=2)DestroyWindow(modelPanel.editor);if(modelPanel.hwnd&&tab==4){modelPanel.displaySettings();return;}if(modelPanel.hwnd&&(tab==2||tab==0)){modelPanel.editAllowed=tab==2;modelPanel.interaction=tab==2?"modelSingle":"modelRotate";modelPanel.mode=4;modelPanel.picks.clear();modelPanel.moving.clear();modelPanel.measuredAtoms.clear();}if(modelPanel.hwnd&&tab==1){execute(Button("","","","@modelStyle"));return;}if(modelPanel.hwnd&&tab!=0&&tab!=2&&tab!=5)return;hideToolTip();expandPending=false;if(tab==3&&!aiTabVisible)return;if(tab<0||size_t(tab)>=ribbonTabs.size()||(tab==ribbonTab&&ribbonVisible))return;ribbonVisible=true;ribbonTab=tab;hover.clear();if(!ribbonPinned&&h)SetTimer(h,kRibbonAutoHideTimer,80,nullptr);layout();ensureRibbonTabVisible(tab);layout();invalidate();if(modelPanel.hwnd)SetFocus(modelPanel.hwnd);}
    uint32_t arrowPreset=0;bool arrowHoldPending=false,arrowHoldFired=false;Vec2 arrowHoldPoint;
    // The preset chosen in the Graphics tab is the only thing the arrow tool
    // shortcut may use; no surface may hard-code the Large_Solid default.
    std::string arrowCommand()const{auto preset=arrows::presetById(arrowPreset);return preset?preset->sourceCommand:std::string("chooseArrowTool_Large_Solid");}
    void syncArrowSurfaces();std::string arrowPresetName()const;
    DWORD lastChairClick=0;
    bool chairButtonAt(float x,float y)const{
        for(const auto& group:visibleGroups())for(const auto& b:group.items)
            if((b.icon=="chair"||b.icon=="chair2")&&b.r.Contains(x,y))return true;
        return false;
    }
    void chairMenu(){
        RibbonPopupGuard popupGuard(this);
        for(auto& group:groups)for(auto& b:group.items)if(b.icon=="chair"||b.icon=="chair2"){
            HMENU menu=CreatePopupMenu();
            studio_i18n::appendMenu(menu,MF_STRING|(b.icon=="chair"?MF_CHECKED:0),1,L"椅式环己烷 Ⅰ");
            studio_i18n::appendMenu(menu,MF_STRING|(b.icon=="chair2"?MF_CHECKED:0),2,L"椅式环己烷 Ⅱ");
            POINT at;GetCursorPos(&at);
            int id=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON,at.x,at.y,0,h,nullptr);
            DestroyMenu(menu);lastChairClick=0;
            if(id){b.icon=id==1?"chair":"chair2";b.label=id==1?"椅式 Ⅰ":"椅式 Ⅱ";
                b.cmd=id==1?"chooseRingTool_Chair_Cyclohexane1":"chooseRingTool_Chair_Cyclohexane2";execute(b);invalidate();}
            return;
        }
    }
    bool arrowButtonAt(float x,float y)const{for(const auto& group:visibleGroups())for(const auto& b:group.items)if((b.id=="chooseArrowTool_Large_Solid"||b.id=="graphics.arrowStyle")&&b.r.Contains(x,y))return true;return false;}
    uint64_t scrollSerial=~0ull,scrollBoundsSerial=~0ull;double scrollScale=-1,scrollDpiScale=-1;int scrollW=0,scrollH=0;Vec2 scrollCenter;Box scrollBounds,scrollRange;bool scrollValid=false,scrollBoundsValid=false;
    bool hScrollActive=false,vScrollActive=false;
    double hScrollPos=0,hScrollMax=0,hScrollPage=0,hScrollContent=0,vScrollPos=0,vScrollMax=0,vScrollPage=0,vScrollContent=0;
    std::vector<Button> windowControls={Button("windowMin","最小化","windowMin","@windowMin"),Button("windowMax","最大化","windowMax","@windowMax"),Button("windowClose","关闭","windowClose","@windowClose")};
    void chooseArrowPreset(uint32_t id);
    void setArrowHeadTier(int tier,bool persist=true);
    ObjectId arcContextTarget(Vec2 point)const;
    void appendArcContextMenu(HMENU menu,ObjectId target);
    void arcCurvatureAction(ObjectId target,int action,bool persist=true);
    void graphicsStyleMenu(bool width);
    bool cycleAtomHydrogens(ObjectId id,bool initialize=false,int replacement=0);bool preferAtomHydride(ObjectId id,int element);void hydrideDefaultCheck(const std::string& dir);void bioMenu(bool openFavorites=false);void insertBioComponent(size_t index);void shapeMenu();void shapeFillMenu();void vectorFill(bool);void traceMenu();Error traceImage(const std::string&,bool);bool ringBrush=false;uint32_t ringStart=0,ringEnd=0,gradientInk=0;void applyShapeFill(uint32_t color,bool enabled,bool alphaOnly=false);void insertAutoShape(size_t index);bool drawShapeItem(DRAWITEMSTRUCT* item);uint32_t shapeFill=0xE6F2EFFFu;bool shapeFillEnabled=true;
    bool patternPlacing=false,patternDragging=false,patternPreviewPending=false;int patternShape=-1;Vec2 patternStart,patternEnd;void updatePatternPreview();void finishPatternPlacement(Vec2 end);void cancelPatternPlacement();
    void paintGraphicFormatControl(Graphics& g,const Button& button);
    bool drawGraphicStyleItem(DRAWITEMSTRUCT* item);
    Error applyTextColor(uint32_t color);
    void pickTextColor();
    uint32_t textSwatch=0x000000FFu;
    bool hasPendingColorAnchor=false,pendingColorAnchorRight=false,pendingColorHasClamp=false;
    RECT pendingColorAnchor={},pendingColorClamp={};
    bool drawTextSwatch(DRAWITEMSTRUCT* item);
    // Text objects reached by the current selection, including text inside
    // selected groups: formatting buttons and the font/size boxes act on these
    // directly, without first opening the inline editor.
    std::vector<ObjectId> selectedTexts(){std::vector<ObjectId> texts;std::set<ObjectId> seen;for(auto ref:studioio::expanded(s.doc,s.selected))if(ref.kind==ObjectKind::Text&&s.doc.texts().alive(ref.id)&&seen.insert(ref.id).second)texts.push_back(ref.id);return texts;}
    // Point size a text object effectively uses: its own size, else the first
    // explicit run size, else the document caption size.
    static double textBaseSize(const r62::core::Document& d,ObjectId id){auto text=d.texts().alive(id);if(!text)return d.defaultTextSize();if(text->size>0)return text->size;for(const auto& run:d.runs(id))if(run.size>0)return run.size;return d.defaultTextSize();}
    Error applyGraphicsStyle(double width,uint32_t color,bool setWidth,bool setColor);
    bool drawArrowMenuItem(DRAWITEMSTRUCT* item);
    bool currentFixesChecking=false;void currentFixesCheck(const std::string& dir);
    bool toolInsertChecking=false;void toolInsertCheck(const std::string& dir);
    bool insertSelectedRing(const std::string& command);
    HWND toolTip=nullptr;HFONT toolTipFont=nullptr;UINT toolTipFontDpi=0;int toolTipBaseHeight=0;std::wstring toolTipText;
    std::string toolKeys(const Button& b)const{std::string value;for(const auto& entry:toolHint(b,shortcutContext()).entries)if(!entry.related){if(!value.empty())value+=" / ";value+=entry.key;}return value;}
    std::wstring shortcutLabelFor(const std::string& cmd)const{
        for(const auto& row:shortcuts.rows)if(row.scope==0&&row.command==cmd&&row.key)return ShortcutConfig::chord(row.key,row.modifiers);
        return std::wstring();
    }
    std::string toolCaption(const Button& b)const{auto key=toolKeys(b);return b.label+(key.empty()?"":"  "+U(studio_i18n::tr(L"快捷键："))+key);}
    void hideToolTip(){KillTimer(h,13);if(toolTip){TOOLINFOW info={};info.cbSize=sizeof(info);info.hwnd=h;info.uId=1;SendMessageW(toolTip,TTM_TRACKACTIVATE,FALSE,(LPARAM)&info);}}
    bool infoCardAt(float x,float y)const{
        return infoRect.Contains(x,y)&&(!s.selected.empty()||(modelPanel.hwnd&&!modelPanel.measurement().empty()));
    }
    void activateInfoCard(){
        if(!modelPanel.hwnd){showMassCalculator();return;}
        if(!modelPanel.editableMeasurement())return;
        auto atoms=modelPanel.cardAtoms();
        int mode=int(atoms.size())-2;
        hideToolTip();
        if(!modelPanel.editor||modelPanel.mode!=mode){
            switchTab(2);
            execute(Button("","","","@modelNumeric",mode));
            if(!modelPanel.editor)return;
            modelPanel.picks=atoms;
            modelPanel.updateGeo();
        }
        auto field=GetDlgItem(modelPanel.editor,104);
        SetFocus(field);
        SendMessageW(field,EM_SETSEL,0,-1);
    }
    void showToolTip(){auto button=hintButton();if(hover=="molecule-info"){
            button.r=infoRect;
            if(modelPanel.hwnd&&!modelPanel.editableMeasurement())return;
            toolTipText=studio_i18n::tr(modelPanel.hwnd?L"点击编辑测量值":L"点击打开计算器");
        }else{
            if(hover.empty()||button.id!=hover)return;
            toolTipText=studio_i18n::tr(W(hint(button)));
            if(button.cmd=="@fit"&&studio_i18n::current()==0)toolTipText+=L"\n调整缩放，在窗口内查看完整绘图";
            if(studio_i18n::current()==0){
                if(button.cmd=="@settings")toolTipText=L"设置\n调整绘图样式、快捷键和界面外观";
                if(button.cmd=="@ribbonPin")toolTipText=ribbonPinned?L"工具栏已固定\n单击改为移出后自动隐藏":L"工具栏自动隐藏\n单击让工具栏保持展开";
                if(button.cmd=="@fixedLength")toolTipText=s.dragFixedLength?L"键长已锁定\n单击解除键长限制":L"锁定键长\n拖动原子时保持键长";
            }
        }
        if(!toolTip){toolTip=CreateWindowExW(WS_EX_TOPMOST|WS_EX_TOOLWINDOW,TOOLTIPS_CLASSW,nullptr,WS_POPUP|TTS_NOPREFIX,0,0,0,0,h,nullptr,GetModuleHandleW(nullptr),nullptr);if(!toolTip)return;TOOLINFOW info={};info.cbSize=sizeof(info);info.uFlags=TTF_TRACK|TTF_ABSOLUTE|TTF_TRANSPARENT;info.hwnd=h;info.uId=1;info.lpszText=(LPWSTR)toolTipText.c_str();SendMessageW(toolTip,TTM_ADDTOOLW,0,(LPARAM)&info);SendMessageW(toolTip,TTM_SETMAXTIPWIDTH,0,int(420*scale));}
        UINT dpi=GetDpiForWindow(h);if(!dpi)dpi=96;
        if(!toolTipFont||toolTipFontDpi!=dpi){
            NONCLIENTMETRICSW metrics={};metrics.cbSize=sizeof(metrics);SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS,sizeof(metrics),&metrics,0,dpi);
            LOGFONTW font=metrics.lfStatusFont;
            if(!toolTipFont){auto native=(HFONT)SendMessageW(toolTip,WM_GETFONT,0,0);if(native)GetObjectW(native,sizeof(font),&font);}
            toolTipBaseHeight=std::abs(font.lfHeight);font.lfHeight=-(toolTipBaseHeight+MulDiv(2,dpi,72));font.lfQuality=CLEARTYPE_QUALITY;
            auto enlarged=CreateFontIndirectW(&font);if(enlarged){SendMessageW(toolTip,WM_SETFONT,(WPARAM)enlarged,TRUE);if(toolTipFont)DeleteObject(toolTipFont);toolTipFont=enlarged;toolTipFontDpi=dpi;}
        }
        SendMessageW(toolTip,TTM_SETMAXTIPWIDTH,0,MulDiv(520,dpi,96));
        RECT padding={MulDiv(6,dpi,96),MulDiv(4,dpi,96),MulDiv(6,dpi,96),MulDiv(4,dpi,96)};
        SendMessageW(toolTip,TTM_SETMARGIN,0,(LPARAM)&padding);
        TOOLINFOW info={};info.cbSize=sizeof(info);info.hwnd=h;info.uId=1;info.lpszText=(LPWSTR)toolTipText.c_str();SendMessageW(toolTip,TTM_UPDATETIPTEXTW,0,(LPARAM)&info);
        POINT point={int(button.r.X*scale),int(button.r.GetBottom()*scale)+6};ClientToScreen(h,&point);SendMessageW(toolTip,TTM_TRACKPOSITION,0,MAKELPARAM(point.x,point.y));SendMessageW(toolTip,TTM_TRACKACTIVATE,TRUE,(LPARAM)&info);
    }
    void chromeCheck(const std::string& dir);
    void graphicStyleCheck(const std::string& dir);
    void curveNodesCheck(const std::string& dir);
void cdxmlColorCheck(const std::string& dir);
    bool toggleHoveredCarbonLabel(const interaction::Hotspot& spot,bool repeated);
    bool shortcut(UINT key,uint32_t mask,bool editor=false,bool repeated=false);
    void settingsMenu();void fileMenu();void arrowMenu();HMENU createArrowMenu();void showFlowPicker(ObjectId target=kInvalidObjectId);void branchFlow(int count,ObjectId target=kInvalidObjectId);void tlcMenu();void tlcSettings(ObjectId id=kInvalidObjectId,uint32_t spot=0);bool tlcSpotMenu(Vec2 point,POINT screen);
    bool tlcClickPending=false;Vec2 tlcClickPoint;uint32_t tlcClickModifiers=0;uint64_t tlcClickDocument=0,tlcClickSerial=0;size_t tlcClickTool=0;
    void cancelTlcClick();void commitTlcClick();bool deleteTlcSpotAt(Vec2 point);
    void editorHotkey(int index);
    void applyEditorHotkey(int index,interaction::Hotspot spot);
    struct InspectionMark { size_t number; ObjectRef target; };
    std::vector<InspectionMark> inspectionMarks;
    uint64_t inspectionSerial=0;
    void appendInspectionMarks(render::OverlayScene& overlay);
    std::function<void(render::OverlayScene&)> cyclePickOverlay;
    void fragmentAnalysis(const std::string& op,ObjectId inputSite=kInvalidObjectId,const std::string& inputChoices="");
    bool chemistryAction(const std::string& op,int arg=0,ObjectId renameTarget=kInvalidObjectId);
    bool extraAction(const std::string& op,int arg=0);
    bool arrangeAction(const std::string& op,int arg=0);
    void openModelTab();void setupModel();
    bool runModelConformer(bool optimize){
        const wchar_t* title=optimize?L"力场优化":L"3D 结构整理";
        bool ok=conformer3D(nullptr,optimize,true);
        if(!ok||optimize)studio_i18n::messageBox(h,ok?L"力场优化仅为低精度近似，仅供参考。":W(status).c_str(),title,MB_OK|(ok?MB_ICONINFORMATION:MB_ICONWARNING));
        return ok;
    }
    bool conformer3D(const std::vector<ObjectRef>* automatic=nullptr,bool optimize=true,bool showProgress=false);
    void checkEdited3D(ObjectId target=kInvalidObjectId,bool reset=false);
    DocumentId tracked3DDocument=0;
    uint64_t tracked3DRevision=~uint64_t(0);
    std::map<ObjectId,std::string> tracked3DAtoms;
    bool deferred3D=false,checking3D=false;
    ObjectId edit3DTarget=kInvalidObjectId;
    size_t last3DTool=size_t(-1);
    std::vector<ObjectRef> chemicalScope(const std::vector<ObjectRef>* linked=nullptr);
    Error finishClone(Vec2 p,uint32_t pointerModifiers=0);
    WORD canvasCursorId(Vec2 pixel){if(perspectiveTool)return perspectiveDragging||(!s.selected.empty()&&studioio::inside(studioio::selectionBounds(s),s.view().toDocument(pixel)))?32649:32512;if(pan&&!std::getenv("MOLECULE_STUDIO_PAN_LEGACY"))return 32646;if(allenePlacing||elements.active||bioPlacing||ringPlacing||phenalenePlacing||partialChargePlacement||equivalencePlacement||virtualBondTool)return 32515;if(patternPlacing)return 32515;if(radicalPlacing||s.entries[s.activeIndex].command=="chooseSymbolTool_Radical")return 32515;const auto& tool=s.entries[s.activeIndex];bool selection=tool.owner=="T05"&&tool.command.find("Eraser")==std::string::npos;if(down&&s.selectionDragActive())return 32512;if(down&&s.objectDragActive()&&!std::getenv("MOLECULE_STUDIO_MOVE_LEGACY"))return 32646;if(wrapDragging)return 32644;if(transformDragging)return transformHandle==8?32649:32646;Vec2 arrowHandlePoint;if((down&&arrowHandleFeedback(&arrowHandlePoint))||arrowHandleAt(pixel)!=kInvalidObjectId)return 32646;if(projectionCapture(pixel))return 32513;if(selection){int hit=selectionHandleAt(pixel);if(s.selected.size()==1&&s.selected.front().kind==ObjectKind::Bond&&(hit==8||studioio::inside(studioio::selectionBounds(s),s.view().toDocument(pixel),s.view().deviceRadiusToDocument(3))))return 32649;if(hit>=0){if(s.dragFixedLength){auto refs=studioio::expanded(s.doc,s.selected);for(auto r:refs)if(r.kind==ObjectKind::Atom&&(hit!=8||s.nearestAtom(s.view().toDocument(pixel),8)!=kInvalidObjectId))return 32646;}return hit==8?32649:(hit==1||hit==6)?32645:(hit==3||hit==4)?32644:(hit==0||hit==7)?32642:32643;}}if(tableDragPending||((ribbonTab==4||selection)&&tableAt(s.view().toDocument(pixel))!=kInvalidObjectId))return 32646;if(selection&&selectionCursorReset)return 32512;if(pan||cloneDragging||(down&&selection&&!s.selected.empty()))return 32646;if(tool.owner=="T09")return 32513;if(selection&&!s.selected.empty()&&studioio::inside(studioio::selectionBounds(s),s.view().toDocument(pixel),s.view().deviceRadiusToDocument(3)))return 32646;return 32512;}
    int cadCursorMode()const{int m=studio_ui::currentSkin().canvas.cursorStyle;return (m==1||m==2)?m:0;}
    bool cadCursorActiveForId(WORD id)const{
        if(cadCursorMode()==0)return false;
        if(textEditor.active||pageBrush.active||textPlacing)return false;
        if(pan||cloneDragging||transformDragging||perspectiveDragging||
           wrapDragging||tableDragPending||flowDrag||
           repeatDragCaption.valid()||electronDragAtom!=kInvalidObjectId||lockedDrag)return false;
        return id==32512||id==32515;
    }
    bool rotationHot=false;
    HCURSOR canvasCursor(WORD id){
        if(cadCursorActiveForId(id)){
            const UINT dpi=canvas?GetDpiForWindow(canvas):96;
            const bool darkCanvas=studio_ui::skinColors().style==studio_ui::SkinStyle::Night;
            return cadPointer(cadCursorMode(),dpi,darkCanvas);
        }
        if(perspectiveTool)return LoadCursorW(0,MAKEINTRESOURCEW(id));
        return id==32649?rotationPointer(GetDpiForWindow(canvas)):LoadCursorW(0,MAKEINTRESOURCEW(id));
    }
    HCURSOR cursorAt(Vec2 point){return canvasCursor(canvasCursorId(point));}
    void updateCanvasCursor(bool clientMessage=false){++cursorRequests;POINT point;if(!GetCursorPos(&point))return;if(!clientMessage&&GetCapture()!=canvas&&WindowFromPoint(point)!=canvas)return;ScreenToClient(canvas,&point);const WORD id=canvasCursorId(Vec2(point.x,point.y));bool hot=!perspectiveTool&&!transformDragging&&id==32649&&selectionHandleAt(Vec2(point.x,point.y))==8;if(hot!=rotationHot){rotationHot=hot;InvalidateRect(canvas,0,FALSE);}SetCursor(canvasCursor(id));}
    ULONGLONG captureUntil=0;
    static constexpr UINT captureTimer=181;
    static constexpr UINT captureHintsTimer=182;
    ObjectRef navigationFrom;
    UINT navigationKey=0;
    void holdCapture(interaction::Hotspot target,bool restart){
        navigationFrom=ObjectRef();
        s.input.holdHotspot(target);
        if(!s.input.holdingHotspot())return;
        if(restart||!captureUntil){
            captureUntil=GetTickCount64()+5000;
            SetTimer(canvas,captureTimer,5000,nullptr);
        }
    }
    void captureBondTip(ObjectId tip){
        const auto* atom=s.doc.atoms().alive(tip);
        if(!atom)return;
        interaction::Hotspot spot;
        spot.kind=interaction::HotspotKind::Atom;
        spot.object=ObjectRef(ObjectKind::Atom,tip);
        spot.point=atom->position;
        holdCapture(spot,true);
    }
    ObjectId lastCycleBond=kInvalidObjectId;
    Vec2 lastCyclePixel;
    ObjectId liveCapturedBond(){
        if(!pointerOverCanvas||down||pan||textEditor.active)return kInvalidObjectId;
        if(s.input.holdingHotspot()){
            const auto spot=s.input.hotspot();
            if(spot.kind==interaction::HotspotKind::Bond&&spot.object.id==lastCycleBond&&
               s.doc.bonds().alive(lastCycleBond)&&core::length(pointerPixel-lastCyclePixel)<1.0)
                return lastCycleBond;
            return kInvalidObjectId;
        }
        s.input.refreshHotspot(&s);
        const auto spot=s.input.hotspot();
        if(!spot.valid()||spot.tolerant||spot.kind!=interaction::HotspotKind::Bond)return kInvalidObjectId;
        return s.doc.bonds().alive(spot.object.id)?spot.object.id:kInvalidObjectId;
    }
    bool cycleCapturedBond(ObjectId id){
        const auto* b=s.doc.bonds().alive(id);
        if(!b)return false;
        if(lockedTargets({ObjectRef(ObjectKind::Bond,id)},false)){lockedMoveFeedback();return true;}
        bonds::BondAxes axes;
        axes.order=b->order;axes.display=b->display;axes.semantics=b->semantics;axes.stereo=b->stereo;
        axes.side=bonds::sideOf(static_cast<const Document&>(s.doc).extensions(ObjectRef(ObjectKind::Bond,id)));
        const auto next=studio_bond_cycle::nextAxes(axes);
        lastCycleBond=id;lastCyclePixel=pointerPixel;
        if(studio_bond_cycle::sameAxes(axes,next)){restoreBondCapture(id);return true;}
        const auto serial=s.serial;
        auto result=s.submit(bonds::setBondAxesCommand({id},next),"click bond");
        error(result);
        if(result.ok()){
            restoreBondCapture(id);
            if(s.serial!=serial&&pointerOverCanvas&&!down){
                if(auto tool=dynamic_cast<arrows::ArrowTool*>(s.entries[s.activeIndex].tool.get())){
                    insertionPreviewPending=false;
                    tool->hoverPreview(s,s.view().toDocument(pointerPixel),mods());
                }
            }
            invalidate();
        }
        return true;
    }
    void restoreBondCapture(ObjectId id){
        const auto* bond=s.doc.bonds().alive(id);
        if(!bond)return;
        const ObjectRef target(ObjectKind::Bond,id);
        s.input.refreshHotspot(&s);
        if(!s.input.holdingHotspot()&&s.input.hotspot().object==target)return;
        interaction::Hotspot spot;
        spot.kind=interaction::HotspotKind::Bond;
        spot.object=target;
        spot.point=(s.doc.atoms().alive(bond->beginAtom)->position+s.doc.atoms().alive(bond->endAtom)->position)*.5;
        holdCapture(spot,true);
    }
    // Simple fragment growth has one unambiguous endpoint. Rings and branches keep the attachment site.
    const BondRecord* fragmentExtension(bool redo)const{
        const auto& label=redo?s.history.redoLabel():s.history.undoLabel();
        if(label!="添加结构片段"&&label!="添加羰基")return nullptr;
        const auto& patch=redo?s.history.nextChangeSet():s.history.lastChangeSet();
        if(patch.forward.atomsSize!=patch.reverse.atomsSize+1||patch.forward.bondsSize!=patch.reverse.bondsSize+1)return nullptr;
        for(const auto& run:patch.forward.bondsAfter)for(const auto& bond:run.records)
            if(bond.id==patch.reverse.bondsSize&&bond.isAlive()&&bond.beginAtom<patch.reverse.atomsSize&&
               bond.endAtom==patch.reverse.atomsSize)return &bond;
        return nullptr;
    }
    void restoreEditedTarget(ObjectRef target){
        if(target.kind==ObjectKind::Bond){restoreBondCapture(target.id);return;}
        if(target.kind!=ObjectKind::Atom||!s.doc.atoms().alive(target.id))return;
        s.input.refreshHotspot(&s);
        if(!s.input.holdingHotspot()&&s.input.hotspot().object==target)return;
        captureBondTip(target.id);
    }
    template<class Edit> void editAtCapture(ObjectRef target,Edit edit){
        const auto document=s.doc.id();
        const auto revision=s.serial;
        const auto atomsBefore=s.doc.atoms().size();
        edit();
        if(s.doc.id()!=document||!target.valid()||textEditor.active||s.input.focus()!=interaction::InputFocus::Canvas)return;
        if(revision!=s.serial&&!s.input.holdingHotspot()){
            if(s.doc.atoms().size()>atomsBefore){
                auto extension=s.historyBond(false);
                if(!extension)extension=fragmentExtension(false);
                if(extension&&target==ObjectRef(ObjectKind::Atom,extension->beginAtom)){
                    captureBondTip(extension->endAtom);return;
                }
            }
            restoreEditedTarget(target);
        }
    }
    void expireCapture(){
        if(captureUntil&&GetTickCount64()<captureUntil)return;
        KillTimer(canvas,captureTimer);
        captureUntil=0;
        s.input.releaseHotspot();
        InvalidateRect(canvas,nullptr,FALSE);
    }
    bool navigateCapture(UINT key){
        if(key<VK_LEFT||key>VK_DOWN||down||pan||!pointerOverCanvas||
           s.input.focus()!=interaction::InputFocus::Canvas||s.input.phase()!=interaction::GesturePhase::Idle)return false;
        if(!s.input.hotspot().valid())s.input.refreshHotspot(&s);
        auto current=s.input.hotspot();
        if(!current.valid())return false;
        const Vec2 axis(key==VK_LEFT?-1:key==VK_RIGHT?1:0,key==VK_UP?-1:key==VK_DOWN?1:0);
        RECT rect;GetClientRect(canvas,&rect);
        const auto v=s.view();
        const Box viewport(v.toDocument(Vec2()),v.toDocument(Vec2(rect.right,rect.bottom)));
        auto center=[&](ObjectRef ref,Vec2& point){
            if(ref.kind==ObjectKind::Atom){
                if(auto atom=s.doc.atoms().alive(ref.id)){point=atom->position;return true;}
            }else if(ref.kind==ObjectKind::Bond){
                if(auto bond=s.doc.bonds().alive(ref.id)){
                    point=(s.doc.atoms().get(bond->beginAtom)->position+s.doc.atoms().get(bond->endAtom)->position)*.5;
                    return true;
                }
            }
            return false;
        };
        Vec2 origin;
        if(!center(current.object,origin))return false;
        interaction::Hotspot next;
        const bool continuing=s.input.holdingHotspot()&&navigationKey==key&&navigationFrom.valid();
        const auto screenOrigin=v.toDevice(origin);
        double best=1e100;
        int bestRank=5;
        auto consider=[&](ObjectRef ref,bool adjacent){
            if(ref==current.object||(continuing&&ref==navigationFrom))return;
            Vec2 p;
            if(!center(ref,p))return;
            auto screen=v.toDevice(p);
            if(screen.x<0||screen.y<0||screen.x>=rect.right||screen.y>=rect.bottom)return;
            Vec2 delta=screen-screenOrigin;
            const double ahead=dot(delta,axis);
            const double across=delta.x*axis.y-delta.y*axis.x;
            const double side=std::abs(across);
            // Imported coordinates may put a vertical or horizontal bond slightly off axis.
            const double tolerance=std::max(.01,.03*side);
            int rank;
            if(!adjacent){
                if(ahead<=.01)return;
                rank=4;
            }else if(ahead>tolerance)rank=0;
            else if(side>.01&&ahead>=-tolerance)rank=across>0?1:2;
            else if(continuing&&ahead<0)rank=3;
            else return;
            const double score=std::abs(ahead)+2*side;
            if(rank>bestRank||(rank==bestRank&&score>=best))return;
            bestRank=rank;best=score;
            next.object=ref;next.point=p;
            next.kind=ref.kind==ObjectKind::Atom?interaction::HotspotKind::Atom:interaction::HotspotKind::Bond;
        };
        if(current.kind==interaction::HotspotKind::Atom){
            for(auto id:s.doc.incidentBonds(current.object.id))consider(ObjectRef(ObjectKind::Bond,id),true);
        }else if(auto bond=s.doc.bonds().alive(current.object.id)){
            consider(ObjectRef(ObjectKind::Atom,bond->beginAtom),true);
            consider(ObjectRef(ObjectKind::Atom,bond->endAtom),true);
        }
        if(!next.valid())for(auto ref:s.objectsInBox(viewport))consider(ref,false);
        if(!next.valid())return s.selected.empty();
        insertionPreviewPending=false;
        holdCapture(next,true);
        if(bestRank<4){navigationFrom=current.object;navigationKey=key;}
        // Key repeats can keep WM_PAINT queued until key-up. Present just
        // the moving marker, without refreshing document UI or the 3D view.
        if(!paintCaptureMove())
            RedrawWindow(canvas,nullptr,nullptr,RDW_INVALIDATE|RDW_UPDATENOW|RDW_NOERASE);
        return true;
    }
    interaction::Hotspot shortcutSpot(bool* ambiguous=nullptr)const{
        auto spot=s.input.hotspot();
        if(!pointerOverCanvas||(spot.valid()&&!spot.tolerant))return spot;
        const double radius=16.*(canvas?GetDpiForWindow(canvas)/96.:1.);
        ObjectId candidate=kInvalidObjectId;
        auto view=s.view();auto center=view.toDocument(pointerPixel);double r=view.deviceRadiusToDocument(radius);
        for(auto ref:s.objectsInBox(Box(center-Vec2(r,r),center+Vec2(r,r)))){
            if(ref.kind!=ObjectKind::Atom)continue;
            const auto& atom=*s.doc.atoms().get(ref.id);
            if(length(view.toDevice(atom.position)-pointerPixel)>radius||s.doc.incidentBonds(atom.id).empty())continue;
            if(candidate!=kInvalidObjectId){if(ambiguous)*ambiguous=true;return interaction::Hotspot();}
            candidate=atom.id;
        }
        if(candidate!=kInvalidObjectId){spot.kind=interaction::HotspotKind::Atom;spot.object=ObjectRef(ObjectKind::Atom,candidate);spot.point=s.doc.atoms().get(candidate)->position;spot.tolerant=true;}
        return spot;
    }
    int shortcutContext()const{if(!pointerOverCanvas)return 1;auto context=s.input.hotspot().context();return context==interaction::HotspotContext::Atom?2:context==interaction::HotspotContext::Bond?3:1;}
    static float footerHeight(){return 30;}
    Button hintButton()const{for(const auto& tab:ribbonTabs)if(tab.id==hover)return tab;for(const auto& group:visibleGroups())for(const auto& b:group.items)if(b.id==hover)return b;for(const auto& b:quick)if(b.id==hover)return b;for(const auto& b:chemistryQuick)if(b.id==hover)return b;auto command=s.entries[s.activeIndex].command;for(const auto& group:visibleGroups())for(const auto& b:group.items)if(b.cmd==command)return b;for(const auto* collection:{&groups,&graphicsGroups,&textGroups,&tableGroups,&templateGroups,&mechanismGroups})for(const auto& group:*collection)for(const auto& button:group.items)if(button.cmd==command)return button;if(auto preset=arrows::presetByCommand(command))return Button("",preset->presetId==57?"机理鱼钩箭头":preset->presetId==49?"机理箭头":"弧线箭头","",command);return Button("",command=="chooseAlkaneTool_Acyclic_Chain"?"直链":"当前绘图工具","",command);}
    const shortcut_hints::Context& toolHint(const Button& b,int scope)const{if(hintGeneration!=shortcuts.generation){hintCache.clear();hintGeneration=shortcuts.generation;}auto arrow=arrowCommand();std::string key=b.cmd+"|"+std::to_string(b.arg)+"|"+b.label+"|"+arrow;auto found=hintCache.find(key);if(found==hintCache.end()){std::vector<shortcut_hints::Context> contexts;for(int i=1;i<=3;++i)contexts.push_back(shortcut_hints::describe(shortcuts,b,i,arrow,arrowPresetName()));found=hintCache.insert({key,contexts}).first;}return found->second[scope-1];}
    std::string hint(const Button& b,bool concise=false){
        std::string description=b.label;
        if(b.cmd=="@convertName")return "选中结构生成名称，选中名称生成结构。";
        if(modelPanel.hwnd){auto tip=modelPanel.toolTip(b.cmd);if(!tip.empty())return tip;}
        if(b.cmd=="chooseSelectionTool_Marquee")description="单击选中对象，拖动空白处框选。";
        else if(b.cmd=="chooseTLCPlateTool")description="拖动绘制薄层板，双击编辑斑点。";
        else if(b.cmd.compare(0,15,"chooseArrowTool")==0||b.cmd=="@arrows")description="拖动绘制箭头。";
        else if(b.cmd.compare(0,14,"chooseBondTool")==0||b.cmd.compare(0,23,"chooseMultipleBondsTool")==0)description="点击原子延伸化学键，拖动指定方向。";
        else if(b.cmd=="chooseEdittingTool_Text")description="点击空白处输入文字，点击原子编辑标签。";
        else if(b.cmd=="@lockSelection")description="固定选中的结构、表格、文字、图片等画布对象并防止删除。";
        else if(b.cmd=="@unlockSelection")description="恢复所选原子的移动与删除。";
        else if(b.cmd=="@allene")description="点击画布插入 C=C=C，或点击碳原子从该处接出。";
        else if(b.cmd=="chooseSelectionTool_Lasso")description="套索：在框选工具下按住 Alt 临时切换，松开恢复框选。";
        else if(b.cmd=="@carbene")description="插入卡宾：作用于选中的碳原子；未选择时插入新的卡宾碳。";
        else if(b.cmd=="@mechanismBase")description="插入通用碱 B⁻。";
        else if(b.icon=="chair"||b.icon=="chair2")description="右键、长按或双击选择椅式环己烷 Ⅰ / Ⅱ";
        else if(b.cmd=="@insetDash")description="选择需要加虚线的键或相连原子，可用于环的一部分、整环或烯丙基；再次点击可取消";
        else if(b.cmd=="@collapseRepeat")description="框选完整片段，两端各留一根单键。自动识别重复次数，单段标为 1。双击数字修改次数，再点此按钮展开。";
        else if(b.cmd=="@mechanismNu")description="插入带负电荷和孤对电子的 Nu⁻。";
        else if(b.cmd=="@mechanismProton")description="插入可捕捉、可成键的 H⁺。";
        else if(b.cmd=="@mechanismNext")description="框选同一步的机理箭头和结构，生成右侧产物；可撤销。";
        else if(b.cmd=="@mechanismPositive"||b.cmd=="@mechanismNegative")description=b.label+"：作用于选中的原子；未选择时点击原子放置。";
        else if(b.cmd=="@partialCharge")description=b.label+"：点击画布放置部分电荷。";
        else if(rings_chains::ringPresetForCommand(b.cmd))description=b.label+"：选中单个原子时在该原子上接环；选中单根键时稠合，也可拖动绘制。";
        if(ribbonTab==0&&!b.label.empty()&&description.compare(0,b.label.size(),b.label)!=0)
            description=b.label+"\n"+description;
        auto key=toolKeys(b);
        if(concise){
            auto separator=key.find(" / ");
            if(separator!=std::string::npos)key.resize(separator);
            return description+(key.empty()?"":"    ·    "+key);
        }
        std::string result=description+(key.empty()?"":"\n"+U(studio_i18n::tr(L"快捷键："))+key);
        for(int scope:{2,3}){std::string contextual;for(const auto& entry:toolHint(b,scope).entries)if(!entry.related&&key.find(entry.key)==std::string::npos){if(!contextual.empty())contextual+="；";contextual+=entry.key+"  "+entry.action;}
            if(!contextual.empty())result+=(scope==2?"\n原子上：":"\n键上：")+contextual;
        }return result;
    }
    size_t panelCursor=0;
    void repaintHover(const std::string& previous){
        auto tab=[&](const std::string& id)->const Button*{
            for(const auto& b:ribbonTabs)if(b.id==id)return &b;
            return nullptr;
        };
        const Button* oldTab=tab(previous);
        const Button* newTab=tab(hover);
        if((!oldTab&&!previous.empty())||(!newTab&&!hover.empty())||(!oldTab&&!newTab)){
            invalidate(false);
            return;
        }
        for(const Button* b:{oldTab,newTab})if(b){
            RECT rect={int(b->r.X*scale)-2,int(b->r.Y*scale)-2,
                       int(std::ceil(b->r.GetRight()*scale))+2,int(std::ceil(b->r.GetBottom()*scale))+2};
            InvalidateRect(h,&rect,FALSE);
        }
        RECT footer={0,height-int(footerHeight()*scale),width,height};
        InvalidateRect(h,&footer,FALSE);
    }
    void invalidate(bool redrawCanvas=true){
        if(modelPanel.hwnd){modelPanel.refreshViewBar();auto cursor=s.history.cursor();modelPanel.updateGroups(cursor<panelCursor?-1:0);panelCursor=cursor;InvalidateRect(modelPanel.hwnd,nullptr,FALSE);}
        if(last3DTool!=s.activeIndex){
            last3DTool=s.activeIndex;
            checkEdited3D();
        }
        // Panning changes only the viewport. Defer tool/title/formula syncing
        // until release, and update scrollbars once per painted frame.
        if(pan&&!std::getenv("MOLECULE_STUDIO_PAN_LEGACY")){if(redrawCanvas&&canvas)InvalidateRect(canvas,0,FALSE);return;}
        if(reviewEditor){updateScrollbars();syncTextControls();if(redrawCanvas&&canvas)InvalidateRect(canvas,0,FALSE);if(reviewChanged)reviewChanged();return;}
        if((down&&fastGraphicTool())||fastMarquee()||(down&&s.objectDragActive()&&!std::getenv("MOLECULE_STUDIO_MOVE_LEGACY"))){if(redrawCanvas)InvalidateRect(canvas,0,FALSE);return;}
        updateScrollbars();
        auto activeArrow=arrows::presetByCommand(s.entries[s.activeIndex].command);
        if(activeArrow){arrowPreset=activeArrow->family==arrows::ArrowFamily::Arc&&activeArrow->presetId!=49&&activeArrow->presetId!=57?58:activeArrow->presetId;syncArrowSurfaces();}
        for(auto& gr:templateGroups)for(auto& b:gr.items)if(b.cmd=="@addCustomTemplate")b.enabled=!s.selected.empty();
        updateInfo();syncTextControls();touched();
        std::string title=fileName+(s.dirty?" *":"")+"  ·  Molecule Studio 1.1.13.0";
        if(title!=lastTitle){lastTitle=title;studio_i18n::setWindowText(h,W(title).c_str());if(host)notifyTitleChanged();}
        std::ostringstream key;key<<s.graphicsWidth<<'|'<<s.graphicsColor<<'|'<<ribbonTab<<'|'<<generationArrowStyle<<'|'<<title<<'|'<<s.activeIndex<<'|'<<info.valid<<'|'<<info.plain<<'|'<<info.mass<<'|'<<s.selected.empty()<<'|'<<shortcutContext()<<'|'<<shortcuts.generation<<'|'<<hover;
        if(key.str()!=lastChrome){lastChrome=key.str();RECT r={0,0,width,top};InvalidateRect(h,&r,FALSE);}
        key.str("");key<<hover<<'|'<<status<<'|'<<s.serial<<'|'<<info.note<<'|'<<s.view().scale<<'|'<<s.activeIndex<<'|'<<shortcutContext()<<'|'<<textEditor.active<<'|'<<shortcuts.generation;
        if(key.str()!=lastStatus){lastStatus=key.str();RECT r={0,height-int(footerHeight()*scale),width,height};InvalidateRect(h,&r,FALSE);}
        if(hover!=lastHover){
            auto dirty=[&](const Button& b){if(b.id==hover||b.id==lastHover){RECT r={int(b.r.X*scale)-2,int(b.r.Y*scale)-2,int(b.r.GetRight()*scale)+2,int(b.r.GetBottom()*scale)+2};InvalidateRect(h,&r,FALSE);}};
            for(auto& gr:visibleGroups())for(auto& b:gr.items)dirty(b);for(auto& b:quick)dirty(b);for(auto& b:chemistryQuick)dirty(b);for(auto& b:windowControls)dirty(b);for(auto& b:ribbonTabs)dirty(b);lastHover=hover;
        }
        leftToolbar.syncFromHost();
        syncWorkspaceSearch();
        if(redrawCanvas)InvalidateRect(canvas,0,FALSE);
    }
    void updateInfo(){if(formulaSerial==s.serial&&formulaRefs==s.selected)return;formulaSerial=s.serial;formulaRefs=s.selected;
    // Nothing selected: leave the top-right card empty.  Analysing the whole
    // document there was slow and ambiguous, because the formula expands
    // abbreviations and implicit hydrogens so it can never match the status
    // bar's atom count.
    if(s.selected.empty()){info=Formula();return;}
    info=analyze(s.doc,s.selected);++formulaBuilds;}
    void showMassCalculator();
    void error(Error e){if(!e.ok()){status=e.message;if(e.message=="请先解锁选中的结构")lockedMoveFeedback();}}
    void layout(){++resizeLayouts;if(tabChild){float dpi=GetDpiForWindow(h)/96.f;if(dpi>0.25f)scale=dpi;}float bh=tabBandH();lastChrome.clear();lastStatus.clear();InvalidateRect(h,0,FALSE);RECT r;GetClientRect(h,&r);width=r.right;height=r.bottom;int reserved=ai.docked&&IsWindowVisible(ai.hwnd)?ai.dockWidth(width,scale)+int(12*scale):0;
        arrowToolPreview=RectF();
        if(elements.bar)ShowWindow(elements.bar,(reviewEditor||isNmrPage())?SW_HIDE:SW_SHOW);
        if(leftToolbar.hwnd){
            if(reviewEditor||isNmrPage()){leftToolbar.closeFlyout(false);ShowWindow(leftToolbar.hwnd,SW_HIDE);}
            else ShowWindow(leftToolbar.hwnd,SW_SHOW);
        }
        if(reviewEditor){
            syncWorkspaceSearch();
            top=int(32*scale);int sb=GetSystemMetricsForDpi(SM_CXVSCROLL,GetDpiForWindow(h));
            auto v=s.view();v.dpiScale=scale*96.0/72.0;s.setView(v);
            int cw=std::max(1,width-sb),ch=std::max(1,height-top-sb);
            if(canvas)MoveWindow(canvas,0,top,cw,ch,TRUE);
            if(hbar)MoveWindow(hbar,0,top+ch,cw,sb,TRUE);
            if(vbar)MoveWindow(vbar,cw,top,sb,ch,TRUE);
            if(fontBox)MoveWindow(fontBox,int(3*scale),int(3*scale),int(150*scale),int(240*scale),TRUE);
            if(sizeBox)MoveWindow(sizeBox,int(157*scale),int(3*scale),int(48*scale),int(240*scale),TRUE);
            for(int i=0;i<4;++i)if(auto b=GetDlgItem(h,410+i))MoveWindow(b,int((211+30*i)*scale),int(3*scale),int(28*scale),int(25*scale),TRUE);
            textEditor.position();updateScrollbars(true);return;
        }
        if(isNmrPage()){
            layoutTabBand();
            syncWorkspaceSearch();
            for(size_t i=0;i<windowControls.size();++i)windowControls[i].r=RectF(width/scale-120+float(i)*40,0,40,kTitleBandH);
            for(HWND c:{canvas,hbar,vbar,fontBox,sizeBox,colorBox})if(c)ShowWindow(c,SW_HIDE);
            if(nmrChild)MoveWindow(nmrChild,0,int(kTitleBandH*scale),width,std::max(1,height-int(kTitleBandH*scale)),TRUE);return;
        }
        float fullW=width/scale,w=(width-reserved)/scale;bool compactQuick=reserved&&w<640;float columns=0;for(const auto& g:visibleGroups())columns+=float((g.items.size()+2)/3);
        float cell=std::min(29.f,std::max(24.f,(w-342-10*visibleGroups().size())/columns));
        if(ribbonTab)cell=ribbonTab==1?std::min(112.f,std::max(78.f,(w-552.f)/std::max(1.f,columns-2))):ribbonTab==5?164.f:ribbonTab==3?140.f:ribbonTab==2?std::max(64.f,std::min(76.f,(w-230.f)/8.f)):90.f;constexpr float expandedBand=96.f,compactBand=42.f;
        float gh=expandedBand,step=ribbonTab?25.f:24.f;
        const bool modelEdit=ribbonTab==2&&modelPanel.hwnd;
        if(modelEdit){step=32.f;gh=114.f;}
        const bool textStrip=ribbonTab==2&&!modelPanel.hwnd;
        const float fields=textStrip?(w<720?165.f:w>=1160?290.f:232.f):0.f;
        float groupsTop=kGroupsTop;float x=12,y=groupsTop;for(auto& g:visibleGroups()){bool arrowCard=!g.items.empty()&&g.items.front().id=="graphics.arrowStyle";bool formatCard=!g.items.empty()&&g.items.front().id=="graphics.width";bool nextCard=ribbonTab==6&&!g.items.empty()&&g.items.front().id=="mechanism.next";bool styleGrid=!g.items.empty()&&g.items.front().cmd=="@generationArrowStyle";bool onlyIcons=!g.items.empty()&&std::all_of(g.items.begin(),g.items.end(),[](const Button& b){return b.iconOnly;});float groupCell=onlyIcons?36.f:cell;if(!g.items.empty()&&g.items.front().id=="graphics.mechanismNext")groupCell=std::max(groupCell,104.f);if((studio_i18n::current()>1||ribbonTab==6)&&ribbonTab&&ribbonTab!=3&&!arrowCard&&!formatCard&&!onlyIcons){for(const auto& b:g.items)groupCell=std::max(groupCell,std::min(190.f,uiTextWidth(b.label,10.f)+46.f));}if(ribbonTab==5&&!onlyIcons){groupCell=52.f;for(const auto& b:g.items)groupCell=std::max(groupCell,uiTextWidth(b.label,10.f)+38.f);}if(modelEdit){
                groupCell=96.f;
                for(const auto& b:g.items)groupCell=std::max(groupCell,uiTextWidth(b.label,13.f)+44.f);
            }
            bool roleColumn=ribbonTab==6&&!g.items.empty()&&g.items.front().id=="mechanism.base";float gw=arrowCard?176.f:formatCard?236.f:float((g.items.size()+2)/3)*groupCell+10;if(nextCard){groupCell=130.f;gw=140.f;}if(roleColumn)gw-=groupCell-36.f;float limit=!ribbonTab&&!compactQuick?w-318:(w-12-fields);if(x+gw>limit+.01f&&x>12){x=12;y+=gh+4;}
            g.r=RectF(x,y,gw,gh);for(size_t i=0;i<g.items.size();++i){g.items[i].r=styleGrid?RectF(x+5+float(i%2)*groupCell,y+2+float(i/2)*step,groupCell-2,step-2):arrowCard?RectF(x+8,y+3,gw-16,22):formatCard?RectF(x+8+float(i)*114,y+2,106,74):nextCard?RectF(x+5,y+2+float(i)*24,groupCell-2,22):RectF(x+5+(roleColumn?(i<3?0.f:36.f+float(i/3-1)*groupCell):float(i/3)*groupCell),y+2+float(i%3)*step,(roleColumn&&i<3?36.f:groupCell)-2,ribbonTab?step-2:step-1);}x+=gw+(ribbonTab==1?8:0);}
        graphicsDense=ribbonTab==1&&w<1320;graphicsAutoCompact=ribbonTab==1&&w<1040;homeAutoCompact=ribbonTab==0&&(y>groupsTop||x>w-(compactQuick?12.f:318.f));otherAutoCompact=ribbonTab>1&&ribbonTab!=3&&w<1100;
        if(ribbonTab==1&&!ribbonCompact){
            x=12;y=groupsTop;gh=expandedBand;float regular=std::min(96.f,std::max(78.f,(w-454.f)/std::max(1.f,columns-2.f)));
            for(auto& group:visibleGroups()){
                bool arrow=!group.items.empty()&&group.items.front().id=="graphics.arrowStyle",format=!group.items.empty()&&group.items.front().id=="graphics.width",arrange=group.name=="排列与变换";
                float pitch=graphicsDense?(arrange?26.f:82.f):regular;if(!group.items.empty()&&group.items.front().id=="graphics.mechanismNext")pitch=std::max(pitch,104.f);if(studio_i18n::current()>1&&!arrow&&!format){for(const auto& b:group.items)pitch=std::max(pitch,std::min(180.f,uiTextWidth(b.label,10.f)+44.f));}
                float gw=arrow?140.f:format?204.f:float((group.items.size()+2)/3)*pitch+10;
                if(x+gw>w-12&&x>12){x=12;y+=gh+4;}group.r=RectF(x,y,gw,gh);
                for(size_t i=0;i<group.items.size();++i)group.items[i].r=arrow?RectF(x+6,y+3,gw-12,22):format?RectF(x+5+float(i)*98,y+2,96,74):RectF(x+5+float(i/3)*pitch,y+2+float(i%3)*25,pitch-2,23);
                x+=gw+6;
            }
        }
        // Remove button captions before hiding tools or wrapping a second band.
        ribbonIconsOnly=!modelEdit&&ribbonTab!=0&&ribbonTab!=3&&!ribbonCompact&&(y>groupsTop||x>w-fields-12.f);
        graphicsAutoCompact=ribbonTab==1&&ribbonIconsOnly;
        otherAutoCompact=ribbonTab>1&&ribbonTab!=3&&ribbonIconsOnly;
        compactMenus.clear();
        if(ribbonTab!=0&&(ribbonCompact||ribbonIconsOnly)){
            x=12;y=groupsTop;gh=ribbonCompact?compactBand:expandedBand;
            auto& list=visibleGroups();size_t n=list.size(),rows=ribbonCompact?1:3;
            std::vector<size_t> cols(n,1);
            auto generation=[&](size_t i){return !list[i].items.empty()&&list[i].items.front().id=="mechanism.next";};
            auto styleGrid=[&](size_t i){return !ribbonCompact&&!list[i].items.empty()&&list[i].items.front().cmd=="@generationArrowStyle";};
            auto groupWidth=[&](size_t i,size_t columns){if(styleGrid(i))return 60.f;if(generation(i)&&!ribbonCompact)return 134.f;bool more=columns*rows<list[i].items.size();return std::max(std::max(50.f,std::min(100.f,uiTextWidth(list[i].name,9.f)+12.f)),float(columns)*26+8+(more?20.f:0.f));};
            float used=0;for(size_t i=0;i<n;++i)used+=groupWidth(i,cols[i])+6;
            bool grew=true;while(grew){grew=false;for(size_t i=0;i<n;++i)if(!generation(i)&&cols[i]<(list[i].items.size()+rows-1)/rows){float delta=groupWidth(i,cols[i]+1)-groupWidth(i,cols[i]);if(used+delta<=w-24-fields){++cols[i];used+=delta;grew=true;}}}
            for(size_t index=0;index<n;++index){auto& group=list[index];bool next=generation(index)&&!ribbonCompact;bool grid=styleGrid(index);
                float gw=groupWidth(index,cols[index]);size_t count=(next||grid)?group.items.size():std::min(group.items.size(),cols[index]*rows);
                group.r=RectF(x,y,gw,gh);for(auto& item:group.items)item.r=RectF(-10000,-10000,1,1);
                for(size_t i=0;i<count;++i)group.items[i].r=grid?RectF(x+4+float(i%2)*26,y+2+float(i/2)*20,24,19):next?RectF(x+4,y+2+float(i)*20,gw-8,19):RectF(x+4+float(i/rows)*26,y+2+float(i%rows)*20,24,19);
                if(count<group.items.size())compactMenus.push_back({RectF(x+gw-24,y+2,22,20),index});x+=gw+6;
            }
        }
        if(ribbonTab==0&&(ribbonCompact||homeAutoCompact)){
            x=12;y=groupsTop;gh=ribbonCompact?compactBand:expandedBand;
            float available=w-(ribbonCompact||compactQuick?24.f:330.f);
            auto& list=visibleGroups();size_t n=list.size();
            // Every group stays reachable; spend remaining width one column at a time.
            float menuWidth=24.f;std::vector<size_t> cols(n,1);
            float used=float(n)*(26.f+menuWidth+6.f);
            bool grew=true;while(grew){grew=false;for(size_t i=0;i<n;++i){
                const size_t target=ribbonCompact?std::min(list[i].items.size(),i>=2&&i<=3?size_t(3):size_t(2)):(list[i].items.size()+2)/3;
                if(cols[i]<target&&used+26.f<=available){++cols[i];used+=26.f;grew=true;}
            }}
            for(size_t index=0;index<n;++index){auto& group=list[index];
                if(!ribbonCompact&&group.name=="画布"){
                    group.r=RectF(x,y,52,gh);
                    for(size_t i=0;i<group.items.size();++i)group.items[i].r=RectF(x+2+float(i%2)*25,y+2+float(i/2)*22,24,21);
                    x+=58;continue;
                }
                size_t rows=ribbonCompact?1:3,count=std::min(group.items.size(),cols[index]*rows);
                float gw=float(cols[index])*26+menuWidth;
                if(ribbonCompact&&x>12.f&&x+gw>w-12.f){x=12.f;y+=gh+4.f;}
                group.r=RectF(x,y,gw,gh);for(auto& item:group.items)item.r=RectF(-10000,-10000,1,1);
                for(size_t i=0;i<count;++i)group.items[i].r=RectF(x+4+float(i/rows)*26,y+2+float(i%rows)*22,24,21);
                compactMenus.push_back({RectF(x+gw-23,y+2,22,21),index});x+=gw+6;
            }
        }
        if(!ribbonVisible){y=groupsTop;gh=0;compactMenus.clear();for(auto& group:visibleGroups()){group.r=RectF(-10000,-10000,1,1);for(auto& item:group.items)item.r=RectF(-10000,-10000,1,1);}}
        if(!ribbonCompact&&ribbonVisible&&ribbonTab==3){auto& group=visibleGroups().front();float cardWidth=(w-40-12*float(group.items.size()-1))/float(std::max(size_t(1),group.items.size()));group.r=RectF(12,groupsTop,w-24,expandedBand);for(size_t i=0;i<group.items.size();i++)group.items[i].r=RectF(20+float(i)*(cardWidth+12),groupsTop+6.f,cardWidth,68.f);}
        if(!ribbonCompact&&ribbonVisible&&ribbonTab==7){
            float gx=12.f;
            const float btnW=88.f,btnH=70.f,btnGap=8.f,grpPad=10.f,grpGap=10.f;
            for(auto& group:visibleGroups()){
                const float gw=std::max(106.f,grpPad*2.f+float(group.items.size())*btnW+float(std::max<size_t>(1,group.items.size())-1)*btnGap);
                group.r=RectF(gx,groupsTop,gw,expandedBand);
                for(size_t i=0;i<group.items.size();++i){
                    group.items[i].r=RectF(gx+grpPad+float(i)*(btnW+btnGap),groupsTop+5.f,btnW,btnH);
                }
                gx+=gw+grpGap;
            }
            x=gx;y=groupsTop;gh=expandedBand;
        }
        if(ribbonVisible&&ribbonTab==1){
            for(const auto& group:graphicsGroups){
                if(group.items.empty()||group.items.front().id!="graphics.arrowStyle")continue;
                arrowToolPreview=(ribbonCompact||ribbonIconsOnly)?group.items.front().r:
                    RectF(group.r.X+8,group.r.Y+29,group.r.Width-16,52);
                break;
            }
        }
        // Document units are points; include monitor scaling for both rendering
        // and pointer conversion, including moves between monitors.
        auto view=s.view();view.dpiScale=scale*96.0/72.0;s.setView(view);
        // The quick column is part of the toolbar band: with seven actions it
        // reaches a third row; keep the canvas below the last quick button in every mode.
        bool wideModelToggle=modelPanel.hwnd&&!chemistryQuick.empty()&&chemistryQuick.front().cmd=="@modelView";
        size_t quickSlots=chemistryQuick.size()+(wideModelToggle?1:0);
        int quickRows=0;float quickBottom=0;
        if(!ribbonTab&&!ribbonCompact&&ribbonVisible&&!chemistryQuick.empty()){
            if(compactQuick){quickRows=int((quickSlots+3)/4);quickBottom=y+gh+4+float(quickRows-1)*26+22;}
            else{quickRows=int((quickSlots+2)/3);quickBottom=groupsTop+2.f+float(quickRows-1)*30+26;}
        }
        bool fieldsBelow=textStrip&&ribbonVisible&&x>w-fields-12;
        float canvasTop=!ribbonVisible?kGroupsTop:(y+gh+4.f+(fieldsBelow?28.f:0.f));
        if(quickRows>0)canvasTop=std::max(canvasTop,quickBottom+4.f);
        top=int(canvasTop*scale);
        layoutTabBand();int sb=GetSystemMetricsForDpi(SM_CXVSCROLL,GetDpiForWindow(h));int ch=std::max(60,height-top-int(footerHeight()*scale)-sb);int ew=int(elementpalette::Palette::width*scale);int leftGutter=leftGutterPx();int cw=std::max(100,width-leftGutter-int(16*scale)-reserved-sb-ew);
        int canvasLeft=leftGutter+(modelPanel.hwnd?ew:0);
        if(modelPanel.editor&&ribbonTab==2){
            modelPanel.setGeoUiScale(scale);
            float edge=12;for(const auto& group:visibleGroups())edge=std::max(edge,group.r.GetRight()+6);
            bool below=ribbonCompact||y>groupsTop||w-edge<320.f;
            int left=int((below?12.f:edge)*scale),ypos=below?top:int(groupsTop*scale);
            int wide=std::min(int(650*scale),std::max(1,width-reserved-left-int(12*scale)));
            int tall=int(96*scale);
            SetWindowPos(modelPanel.editor,HWND_TOP,left,ypos,wide,tall,SWP_NOACTIVATE|(ribbonVisible?SWP_SHOWWINDOW:SWP_HIDEWINDOW));
            if(below&&ribbonVisible){top+=tall;ch=std::max(1,ch-tall);}
        }
        if(modelPanel.hwnd&&modelPanel.visible){cw=modelPanel.hideSource?0:cw/2;int left=canvasLeft+cw+(cw?sb:0);
            int barWidth=int(36*scale);SetWindowPos(modelPanel.viewBar,nullptr,left,top,barWidth,ch+sb,SWP_NOZORDER|SWP_NOACTIVATE);left+=barWidth;
            SetWindowPos(modelPanel.hwnd,nullptr,left,top,std::max(1,width-reserved-left),ch+sb,SWP_NOZORDER|SWP_NOACTIVATE|SWP_NOCOPYBITS);}
        if(!leftToolbar.hwnd)initializeLeftToolbar();
        leftToolbar.scale=scale;
        SetWindowPos(leftToolbar.hwnd,nullptr,int(LeftQuickToolbar::railInsetLeft*scale),top,int(LeftQuickToolbar::railWindowWidth*scale),ch+sb,SWP_NOZORDER|SWP_NOACTIVATE|SWP_NOCOPYBITS);
        leftToolbar.syncFromHost();
        if(!elements.bar)initializeElements();elements.scale=scale;SetWindowPos(elements.bar,nullptr,leftGutter+(modelPanel.hwnd?0:cw),top,ew,ch,SWP_NOZORDER|SWP_NOACTIVATE|SWP_NOCOPYBITS);
        // Batch children without synchronous paints during native edge tracking.
        HDWP positions=BeginDeferWindowPos(3);
        if(positions)positions=DeferWindowPos(positions,canvas,0,canvasLeft,top,cw,ch,SWP_NOZORDER|SWP_NOACTIVATE);
        if(positions)positions=DeferWindowPos(positions,hbar,0,canvasLeft,top+ch,cw,sb,SWP_NOZORDER|SWP_NOACTIVATE);
        if(positions)positions=DeferWindowPos(positions,vbar,0,leftGutter+cw+ew,top,sb,ch,SWP_NOZORDER|SWP_NOACTIVATE);
        if(positions)EndDeferWindowPos(positions);
        else {MoveWindow(canvas,canvasLeft,top,cw,ch,FALSE);MoveWindow(hbar,canvasLeft,top+ch,cw,sb,FALSE);MoveWindow(vbar,leftGutter+cw+ew,top,sb,ch,FALSE);}
        ShowWindow(hbar,cw?SW_SHOW:SW_HIDE);ShowWindow(vbar,cw?SW_SHOW:SW_HIDE);
        updateScrollbars(true);
        if(reserved){bool rescale=ai.dockScale!=scale;if(rescale){ai.dockScale=scale;ai.updateFont();}int dockTop=int(groupsTop*scale);SetWindowPos(ai.hwnd,nullptr,width-reserved,dockTop,reserved-int(12*scale),std::max(60,height-dockTop-int(footerHeight()*scale)),SWP_NOZORDER|SWP_NOACTIVATE|SWP_NOCOPYBITS);if(rescale)ai.layout();}
        for(auto& b:quick){
            if(b.id=="new"||b.id=="open"||b.id=="save"||b.id=="export"){b.r=RectF(-10000,-10000,1,1);continue;}
            if(b.id=="fileMenu")b.r=RectF(12.f,kTabRowY+3.f,56.f,22.f);
        }
        {
            auto& aiTab=ribbonTabs[3];
            float aiW=uiTextWidth(aiTab.label,13.f)+18.f;
            aiTab.r=(aiTabVisible&&!modelPanel.hwnd)?RectF(std::max(76.f,fullW-12.f-aiW),kTabRowY,aiW,kTabRowH):RectF(-10000.f,-10000.f,1.f,1.f);
            const float rowRightLimit=(aiTabVisible&&!modelPanel.hwnd)?(aiTab.r.X-8.f):(fullW-12.f);
            ribbonTabsLeft=76.f;
            std::vector<size_t> order;
            std::vector<float> tabWidths;
            float sumWidths=0.f;
            for(size_t j=0;j<ribbonTabs.size();++j){
                size_t i=modelPanel.hwnd&&j<3?(j==0?2:j-1):j;
                if(i==3)continue;
                if(modelPanel.hwnd&&i!=0&&i!=1&&i!=2&&i!=4&&i!=5){ribbonTabs[i].r=RectF(-10000,-10000,1,1);continue;}
                float tw=uiTextWidth(ribbonTabs[i].label,13.f)+14.f;
                order.push_back(i);tabWidths.push_back(tw);sumWidths+=tw;
            }
            const float availTabsW=std::max(0.f,rowRightLimit-ribbonTabsLeft);
            float gap=12.f;
            if(order.size()>1&&sumWidths+gap*float(order.size()-1)>availTabsW){
                gap=std::max(4.f,(availTabsW-sumWidths)/float(order.size()-1));
            }
            ribbonTabsTotalWidth=sumWidths+(order.size()>1?gap*float(order.size()-1):0.f);
            ribbonTabsOverflow=(ribbonTabsTotalWidth>availTabsW+0.5f);
            if(ribbonTabsOverflow&&availTabsW>=64.f){
                ribbonTabScrollRight=RectF(rowRightLimit-16.f,kTabRowY+3.f,16.f,22.f);
                ribbonTabScrollLeft=RectF(ribbonTabScrollRight.X-17.f,kTabRowY+3.f,16.f,22.f);
                ribbonTabsClipRight=std::max(ribbonTabsLeft,ribbonTabScrollLeft.X-2.f);
            }else{
                ribbonTabScrollLeft=RectF();ribbonTabScrollRight=RectF();
                ribbonTabsClipRight=std::max(ribbonTabsLeft,rowRightLimit);
            }
            const float visibleTabsW=std::max(0.f,ribbonTabsClipRight-ribbonTabsLeft);
            const float maxRibbonScroll=std::max(0.f,ribbonTabsTotalWidth-visibleTabsW);
            ribbonTabScroll=std::max(0.f,std::min(maxRibbonScroll,ribbonTabScroll));
            float tabX=ribbonTabsLeft-ribbonTabScroll;
            float tabEnd=ribbonTabsLeft;
            for(size_t k=0;k<order.size();++k){
                auto& tab=ribbonTabs[order[k]];
                tab.r=RectF(tabX,kTabRowY,tabWidths[k],kTabRowH);
                tabX+=tabWidths[k]+gap;
                tabEnd=std::max(tabEnd,std::min(tab.r.GetRight(),ribbonTabsClipRight));
            }
            if(ribbonTabsOverflow&&ribbonTabScrollRight.Width>0.f)tabEnd=std::max(tabEnd,ribbonTabScrollRight.GetRight());
            float rx=rowRightLimit;
            auto quickWidth=[&](const char* id){for(auto& b:quick)if(b.id==id)return uiTextWidth(b.id=="ribbonSize"?(ribbonCompact?"展开":"收起"):b.label,12.f)+16.f;return 50.f;};
            for(auto& b:quick)if(b.id=="fit"||b.id=="settings"||b.id=="ribbonSize"||b.id=="fixedLength"||b.id=="ribbonPin")b.r=RectF(-10000,-10000,1,1);
            auto place=[&](const char* id){float qw=quickWidth(id);if(rx-qw<tabEnd+8.f)return;for(auto& b:quick)if(b.id==id){rx-=qw;b.r=RectF(rx,kTabRowY+3.f,qw,22.f);rx-=4.f;}};
            if(!ribbonTabsOverflow){
                
                for(const char* id:{"ribbonPin","fixedLength","ribbonSize","settings","fit"})place(id);
                ribbonTabsClipRight=tabEnd;
            }
        }
        syncWorkspaceSearch(true);
        for(size_t i=0;i<windowControls.size();++i)windowControls[i].r=RectF(fullW-120+float(i)*40,0,40,kTitleBandH);
        // Seven quick actions: three per row by the formula card, four per row
        // when the AI dock squeezes the ribbon (otherwise the row overflows).
        for(size_t i=0;i<chemistryQuick.size();++i){
            size_t slot=i+(wideModelToggle&&i>0?1:0);bool wide=wideModelToggle&&i==0;
            if(!ribbonVisible||ribbonCompact){chemistryQuick[i].r=RectF(-10000,-10000,1,1);continue;}
            if(compactQuick){
                const size_t perRow=4;const float gap=6.f;
                float qw=std::max(48.f,std::min(90.f,(w-24.f-float(perRow-1)*gap)/float(perRow)));
                chemistryQuick[i].r=RectF(12+float(slot%perRow)*(qw+gap),y+gh+4+float(slot/perRow)*26,wide?2*qw+gap:qw,22);
            }else chemistryQuick[i].r=RectF(std::min(w-302.f,x+16.f)+float(slot%3)*98,groupsTop+2.f+float(slot/3)*30,wide?188:90,26);
        }
        textEditor.position();if(fontBox){
            bool show=textStrip&&ribbonVisible;
            for(HWND control:{fontBox,sizeBox,colorBox})ShowWindow(control,show?SW_SHOWNA:SW_HIDE);
            if(show){
                const float fieldLeft=fieldsBelow?12.f:std::min(w-fields-12.f,x+10.f);
                int left=int(std::max(4.f,fieldLeft)*scale),row=int((fieldsBelow?y+gh+4:groupsTop+(ribbonCompact?7.f:12.f))*scale);
                float fontWidth=fields-99;
                for(HWND ctl:{fontBox,sizeBox}){
                    int target=std::max(12,int(26*scale)-2*GetSystemMetricsForDpi(SM_CYEDGE,GetDpiForWindow(h))-2);
                    if(int(SendMessageW(ctl,CB_GETITEMHEIGHT,WPARAM(-1),0))!=target)SendMessageW(ctl,CB_SETITEMHEIGHT,WPARAM(-1),target);
                }
                MoveWindow(fontBox,left,row,int(fontWidth*scale),int(240*scale),TRUE);
                MoveWindow(sizeBox,left+int((fontWidth+6)*scale),row,int(54*scale),int(240*scale),TRUE);
                MoveWindow(colorBox,left+int((fontWidth+66)*scale),row,int(32*scale),int(26*scale),TRUE);
            }
        }
    }
    void updateScrollbars(bool force=false){
        if(!canvas||!IsWindow(canvas))return;
        int w=s.renderView.widthPx,h=s.renderView.heightPx;if(w<=0||h<=0)return;
        auto v=s.view();
        if(!force&&scrollValid&&scrollSerial==s.serial&&scrollScale==v.scale&&scrollDpiScale==v.dpiScale&&scrollW==w&&scrollH==h&&scrollCenter.x==v.center.x&&scrollCenter.y==v.center.y)return;
        scrollValid=true;scrollSerial=s.serial;scrollScale=v.scale;scrollDpiScale=v.dpiScale;scrollW=w;scrollH=h;scrollCenter=v.center;
        if(!scrollBoundsValid||scrollBoundsSerial!=s.serial||(force&&GetCapture()!=hbar&&GetCapture()!=vbar)){
            Box b=s.scene.bounds();
            auto page=studioio::Page::get(s.doc);
            if(page.width>0&&page.height>0){b.add(Vec2(page.x,page.y));b.add(Vec2(page.x+page.width*page.across,page.y+page.height*page.down));}
            double dpd=v.docPerDevice();
            if(!b.empty()){
                double mx=std::max(8.0*dpd,(b.max.x-b.min.x)*.02),my=std::max(8.0*dpd,(b.max.y-b.min.y)*.02);
                b.add(Vec2(b.min.x-mx,b.min.y-my));b.add(Vec2(b.max.x+mx,b.max.y+my));
            }
            scrollBounds=b;scrollBoundsValid=true;scrollBoundsSerial=s.serial;
        }
        auto set=[&](bool horiz,double minDoc,double maxDoc,int pagePx,double centerDoc,bool& active,double& posOut,double& maxOut,double& pageOut,double& contentOut){
            double dpd=v.docPerDevice();
            double contentPx=(maxDoc-minDoc)/std::max(1e-9,dpd);
            double page=double(pagePx);
            double maxPos=std::max(0.0,contentPx-page);
            double pos=(centerDoc-minDoc)/std::max(1e-9,dpd)-page*.5;
            pos=std::max(0.0,std::min(maxPos,pos));
            active=maxPos>0.5;
            posOut=pos;maxOut=maxPos;pageOut=page;contentOut=contentPx;
        };
        Box b=scrollBounds;
        if(b.empty()){b.add(v.center);b.add(v.center);}
        // Remember the entire panned viewport, even outside the page. Keep
        // that range fixed while dragging so the thumb does not jump.
        double dx=w*v.docPerDevice(),dy=h*v.docPerDevice();
        if(GetCapture()!=hbar&&GetCapture()!=vbar){
            b.add(b.min-Vec2(dx*.5,dy*.5));b.add(b.max+Vec2(dx*.5,dy*.5));
            b.add(v.center-Vec2(dx*.5,dy*.5));b.add(v.center+Vec2(dx*.5,dy*.5));
            scrollRange=b;
        }else if(!scrollRange.empty())b=scrollRange;
        set(true,b.min.x,b.max.x,w,v.center.x,hScrollActive,hScrollPos,hScrollMax,hScrollPage,hScrollContent);
        set(false,b.min.y,b.max.y,h,v.center.y,vScrollActive,vScrollPos,vScrollMax,vScrollPage,vScrollContent);
        auto ctrl=[&](HWND control,double content,double page,double pos){
            if(!control)return;
            SCROLLINFO si={};si.cbSize=sizeof(si);si.fMask=SIF_RANGE|SIF_PAGE|SIF_POS;si.nMin=0;si.nMax=std::max(0,int(std::ceil(content))-1);si.nPage=UINT(std::max(1.0,page));si.nPos=int(std::llround(pos));
            SCROLLINFO old={};old.cbSize=sizeof(old);old.fMask=si.fMask;
            if(GetScrollInfo(control,SB_CTL,&old)&&si.nMax==old.nMax&&si.nPage==old.nPage&&si.nPos==old.nPos)return;
            SetScrollInfo(control,SB_CTL,&si,FALSE);InvalidateRect(control,nullptr,FALSE);
            if(GetCapture()==control)UpdateWindow(control);
        };
        ctrl(hbar,hScrollContent,hScrollPage,hScrollPos);ctrl(vbar,vScrollContent,vScrollPage,vScrollPos);
    }
    void applyScroll(int bar,double pos){
        if(!scrollBoundsValid)updateScrollbars(true);
        auto v=s.view();double dpd=v.docPerDevice();
        if(bar==SB_HORZ){
            if(hScrollMax<=0)return;
            pos=std::max(0.0,std::min(hScrollMax,pos));
            v.center.x=scrollRange.min.x+(pos+hScrollPage*.5)*dpd;
        }else{
            if(vScrollMax<=0)return;
            pos=std::max(0.0,std::min(vScrollMax,pos));
            v.center.y=scrollRange.min.y+(pos+vScrollPage*.5)*dpd;
        }
        s.setView(v);
        // A drag only changes the viewport. Avoid recomputing title, selection,
        // formula and status UI on every mouse packet.
        updateScrollbars();
        InvalidateRect(canvas,nullptr,FALSE);
        if(GetCapture()!=hbar&&GetCapture()!=vbar)invalidate(false);
    }
    // Keep a premultiplied copy at the current DPI. The title strip must
    // reach the screen in a single blit, including partial hover repaints.
    std::vector<BYTE> titleIconPixels;
    void compositeTitleIcon(Bitmap& buffer,const RECT& dirty){
        const int size=std::max(1,int(std::round(22*scale)));
        const int x=int(12*scale)-dirty.left,y=int(6*scale)-dirty.top;
        if(x>=int(buffer.GetWidth())||y>=int(buffer.GetHeight())||x+size<=0||y+size<=0)return;
        const size_t bytes=size_t(size)*size*4;
        if(titleIconPixels.size()!=bytes){
            HICON logo=studio_icons::forSize(size);
            if(!logo)return;
            BITMAPINFO info={};
            info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
            info.bmiHeader.biWidth=size;info.bmiHeader.biHeight=-size;
            info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;
            HDC memory=CreateCompatibleDC(nullptr);
            if(!memory)return;
            void* pixels=nullptr;
            HBITMAP dib=CreateDIBSection(memory,&info,DIB_RGB_COLORS,&pixels,nullptr,0);
            if(dib){
                auto old=SelectObject(memory,dib);
                memset(pixels,0,bytes);
                if(DrawIconEx(memory,0,0,logo,size,size,0,nullptr,DI_NORMAL)){
                    GdiFlush();
                    auto data=static_cast<BYTE*>(pixels);
                    titleIconPixels.assign(data,data+bytes);
                }
                SelectObject(memory,old);DeleteObject(dib);
            }
            DeleteDC(memory);
            if(titleIconPixels.size()!=bytes)return;
        }
        Bitmap iconImage(size,size,size*4,PixelFormat32bppPARGB,titleIconPixels.data());
        Graphics g(&buffer);g.SetPageUnit(UnitPixel);
        g.DrawImage(&iconImage,Rect(x,y,size,size),0,0,size,size,UnitPixel);
    }
    void paintRibbonGroup(Graphics& g,RectF bounds){
        studio_ui::ribbonPanel(g,bounds,studio_ui::skinColors());
    }
    void paint(Graphics& g,bool chrome=true,bool statusBar=true){float bh=tabBandH();g.SetSmoothingMode(SmoothingModeAntiAlias);g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);g.ScaleTransform(scale,scale);float w=width/scale,hh=height/scale;SolidBrush bg(paper);g.FillRectangle(&bg,0.f,0.f,w,hh);
        if(chrome&&isNmrPage()){
            paintTabBand(g);
            if(showWordmark)txt(g,"Molecule Studio",RectF(40,0,128,kTitleBandH),13.5f,ink,true);
            for(auto& button:windowControls){if(hover==button.id){SolidBrush fill(button.id=="windowClose"?Color(255,205,49,59):studio_ui::skinColors().selected);g.FillRectangle(&fill,button.r);}icon(g,button.id=="windowMax"&&IsZoomed(h)?"windowRestore":button.icon,RectF(button.r.X+11,(kTitleBandH-18.f)*0.5f,18,18),hover=="windowClose"&&button.id=="windowClose"?white:ink);}return;
        }
        if(chrome){
        paintTabBand(g);
        if(showWordmark)txt(g,"Molecule Studio",RectF(40,0,128,kTitleBandH),13.5f,ink,true);
        {
            auto tabClip=g.Save();
            g.SetClip(RectF(ribbonTabsLeft,kTabRowY,std::max(0.f,ribbonTabsClipRight-ribbonTabsLeft),kTabRowH));
            for(const auto& tab:ribbonTabs){
                if(tab.arg==3||tab.r.X<-1000.f)continue;
                if(tab.r.GetRight()<=ribbonTabsLeft||tab.r.X>=ribbonTabsClipRight)continue;
                Color activeInk=white;
                if(tab.arg==ribbonTab)activeInk=studio_ui::selectedTab(g,RectF(tab.r.X,tab.r.Y+3,tab.r.Width,tab.r.Height-6),studio_ui::skinColors());
                else if(hover==tab.id)studio_ui::pointerTile(g,RectF(tab.r.X,tab.r.Y+2,tab.r.Width,tab.r.Height-4));
                txt(g,tab.label,tab.r,13.f,tab.arg==ribbonTab?activeInk:hover==tab.id?studio_ui::skinColors().strong:ink,tab.arg==ribbonTab,true);
            }
            g.Restore(tabClip);
            if(ribbonTabsOverflow&&ribbonTabScrollLeft.Width>0.f&&ribbonTabScrollRight.Width>0.f){
                const float visW=std::max(0.f,ribbonTabsClipRight-ribbonTabsLeft);
                const float maxSc=std::max(0.f,ribbonTabsTotalWidth-visW);
                const bool canL=ribbonTabScroll>0.5f,canR=ribbonTabScroll<maxSc-0.5f;
                if(hover=="ribbonTabScrollLeft"&&canL)roundbox(g,ribbonTabScrollLeft,3,studio_ui::skinColors().hover);
                Pen pl(canL?ink:Color(120,130,142,154),1.4f);
                float lx=ribbonTabScrollLeft.X+ribbonTabScrollLeft.Width*0.5f,ly=ribbonTabScrollLeft.Y+ribbonTabScrollLeft.Height*0.5f;
                g.DrawLine(&pl,lx+2.f,ly-3.5f,lx-2.f,ly);g.DrawLine(&pl,lx-2.f,ly,lx+2.f,ly+3.5f);
                if(hover=="ribbonTabScrollRight"&&canR)roundbox(g,ribbonTabScrollRight,3,studio_ui::skinColors().hover);
                Pen pr(canR?ink:Color(120,130,142,154),1.4f);
                float rx2=ribbonTabScrollRight.X+ribbonTabScrollRight.Width*0.5f,ry2=ribbonTabScrollRight.Y+ribbonTabScrollRight.Height*0.5f;
                g.DrawLine(&pr,rx2-2.f,ry2-3.5f,rx2+2.f,ry2);g.DrawLine(&pr,rx2+2.f,ry2,rx2-2.f,ry2+3.5f);
            }
            if(aiTabVisible&&!modelPanel.hwnd&&ribbonTabs[3].r.X>=0.f){
                const auto& tab=ribbonTabs[3];
                Color activeInk=white;
                if(tab.arg==ribbonTab)activeInk=studio_ui::selectedTab(g,RectF(tab.r.X,tab.r.Y+3,tab.r.Width,tab.r.Height-6),studio_ui::skinColors());
                else if(hover==tab.id)studio_ui::pointerTile(g,RectF(tab.r.X,tab.r.Y+2,tab.r.Width,tab.r.Height-4));
                txt(g,tab.label,tab.r,13.f,tab.arg==ribbonTab?activeInk:hover==tab.id?studio_ui::skinColors().strong:ink,tab.arg==ribbonTab,true);
            }
        }
        for(auto& button:windowControls){if(hover==button.id){SolidBrush fill(button.id=="windowClose"?Color(255,205,49,59):studio_ui::skinColors().selected);g.FillRectangle(&fill,button.r);}
            icon(g,button.id=="windowMax"&&IsZoomed(h)?"windowRestore":button.icon,RectF(button.r.X+11,(kTitleBandH-18.f)*0.5f,18,18),hover=="windowClose"&&button.id=="windowClose"?white:ink);}
        for(auto& q:quick){if(q.r.X<-1000.f)continue;if((q.id=="ribbonPin"&&ribbonPinned)||(q.id=="fixedLength"&&s.dragFixedLength)){
                if(hover==q.id)studio_ui::pointerTile(g,q.r,true);
                else roundbox(g,q.r,4,studio_ui::skinColors().selected);
                roundbox(g,RectF(q.r.X+6,q.r.GetBottom()-2,q.r.Width-12,2),1,studio_ui::skinColors().strong);
            }else if(hover==q.id)studio_ui::pointerTile(g,q.r);
            std::string label=q.id=="ribbonSize"?(ribbonCompact?"展开":"收起"):q.label;bool accent=(q.id=="ribbonPin"&&ribbonPinned)||(q.id=="fixedLength"&&s.dragFixedLength);txt(g,label,q.r,q.id=="fileMenu"?13.f:12.f,hover==q.id?studio_ui::skinColors().strong:(accent?teal:ink),q.id=="fileMenu"||hover==q.id,true);}
        // Selection card: only shown while something is selected, above the
        // tools at the far right.
        const auto modelValue=modelPanel.hwnd?modelPanel.measurement():std::string();
        const bool showCard=!s.selected.empty()||!modelValue.empty();
        RectF card=infoRect;bool cardHot=showCard&&hover=="molecule-info"&&(!modelPanel.hwnd||modelPanel.editableMeasurement());
        if(!showCard&&workspaceEdit&&IsWindowVisible(workspaceEdit)){
            paintWorkspaceSearchBox(g,card);
        }
        // Prominent selection card: a teal outline, a soft teal wash and a
        // heavier formula/mass pair so the live molecular weight reads at a glance.
        // Hovering brightens the outline/fill and the hand cursor + status hint
        // make the click-to-open calculator discoverable.
        if(showCard){
        roundbox(g,card,7,cardHot?studio_ui::skinColors().strong:studio_ui::skinColors().accent);
        roundbox(g,RectF(card.X+1,card.Y+1,card.Width-2,card.Height-2),6,cardHot?studio_ui::skinColors().strong:studio_ui::skinColors().hover);
        SolidBrush cardAccent(cardHot?studio_ui::skinColors().strong:teal);g.FillRectangle(&cardAccent,card.X+2,card.Y+8,3.f,card.Height-16.f);
        }
        if(!modelValue.empty()){txt(g,modelValue,card,15,cardHot?white:teal,true,true);}
        else if(showCard&&info.valid){
            const auto formula=displayFormula(info.plain);
            const auto mass=info.mass+" g/mol";
            if(card.Width<160.f){
                if(card.Width>=60.f)txt(g,formula,RectF(card.X+9,card.Y,card.Width-14,card.Height),13,cardHot?white:teal,true,true);
            }else{
                float split=std::min(169.f,card.Width-std::min(109.f,std::max(82.f,uiTextWidth(mass,12.f)+12.f)));
                txt(g,formula,RectF(card.X+10,card.Y,split-14,card.Height),card.Width<248.f?13.f:16.f,cardHot?white:studio_ui::skinColors().strong,true,true);
                Pen cardDivider(studio_ui::skinColors().border,1);g.DrawLine(&cardDivider,card.X+split,card.Y+7,card.X+split,card.Y+card.Height-7);
                txt(g,mass,RectF(card.X+split+4,card.Y,card.Width-split-8,card.Height),card.Width<248.f?12.f:13.5f,cardHot?white:teal,true,true);
            }
        }else if(showCard){
            txt(g,"计算器",card,12.5f,cardHot?white:teal,false,true);
        }
        if(ribbonTab==2&&!modelPanel.hwnd&&ribbonVisible&&!ribbonCompact&&fontBox&&IsWindowVisible(fontBox)){
            RECT first,last;GetWindowRect(fontBox,&first);GetWindowRect(colorBox,&last);
            MapWindowPoints(nullptr,h,(POINT*)&first,2);MapWindowPoints(nullptr,h,(POINT*)&last,2);
            if(first.top/scale<kGroupsTop+35){
                auto x=first.left/scale;
                auto width=(last.right-first.left)/scale;
                roundbox(g,RectF(x-5,kGroupsTop+4,width+10,84),7,Color::White);
                txt(g,"字体与字号",RectF(x,kGroupsTop+54,width,21),12,muted,false,true);
            }
        }
        if(!ribbonTab&&!ribbonCompact&&ribbonVisible)for(const auto& b:chemistryQuick){if(hover==b.id)studio_ui::pointerTile(g,b.r);else roundbox(g,b.r,4,studio_ui::skinColors().soft);
            txt(g,b.label,b.r,12,hover==b.id?studio_ui::skinColors().strong:ink,hover==b.id,true);}
        for(auto& gr:visibleGroups()){
            if(!ribbonVisible)continue;
            if(ribbonCompact||ribbonIconsOnly||homeAutoCompact){
                if(gr.r.X<0)continue;paintRibbonGroup(g,gr.r);
                for(auto& b:gr.items){if(b.r.X<0)continue;
                    if(b.cmd=="@generationArrowStyle"){paintGenerationStyle(g,b);continue;}
                    bool active=modelPanel.hwnd&&modelPanel.modelSelected(b)?true:allenePlacing?b.cmd=="@allene":(b.id=="graphics.arrowStyle"?arrowCommand():b.cmd)==s.entries[s.activeIndex].command;
                    if(modelPanel.hwnd&&modelPanel.interaction!="modelDraw"&&b.cmd.compare(0,6,"choose")==0)active=false;
                    if(b.enabled&&(hover==b.id||(b.id=="graphics.arrowStyle"&&hover=="graphics.arrowTool")))studio_ui::pointerTile(g,b.r,active);
                    else if(active)studio_ui::activeTool(g,b.r,studio_ui::skinColors());
                    Color c=b.enabled?(active?teal:ink):Color(255,181,188,184);
                    if(!ribbonCompact&&ribbonTab==6&&gr.name=="生成产物"){
                        if(hover!=b.id)roundbox(g,b.r,4,studio_ui::skinColors().soft);
                        icon(g,b.icon,RectF(b.r.X+4,b.r.Y+3,16,16),teal);
                        txt(g,b.label,RectF(b.r.X+23,b.r.Y,b.r.Width-26,b.r.Height),11,c);continue;
                    }
                    // Hiding captions changes layout, not the tool's drawing scale.
                    const float side=b.iconOnly?20.f:18.f;
                    RectF glyph(b.r.X+(b.r.Width-side)/2,b.r.Y+(b.r.Height-side)/2,side,side);
                    if(b.id=="graphics.arrowStyle")arrowPreview(g,arrowPreset,glyph,c);
                    else if(b.id=="graphics.color"){studio_ui::paintSwatchTile(g,glyph,s.graphicsColor,false,false,false,studio_ui::ColorPickerTheme::current());}
                    else icon(g,b.icon,glyph,c);
                }
                for(const auto& menu:compactMenus)if(gr.r.IntersectsWith(menu.first)){if(hover=="more:"+std::to_string(menu.second))studio_ui::pointerTile(g,menu.first);Pen more(teal,1.5f);float cx=menu.first.X+11,cy=menu.first.Y+10;g.DrawLine(&more,cx-3,cy-2,cx,cy+1);g.DrawLine(&more,cx,cy+1,cx+3,cy-2);}
                txt(g,gr.name,RectF(gr.r.X+3,gr.r.GetBottom()-17,gr.r.Width-6,16),11,studio_ui::mix(muted,ink,.34),false,true);continue;
            }
            paintRibbonGroup(g,gr.r);for(auto& b:gr.items){
            if(b.cmd=="@generationArrowStyle"){paintGenerationStyle(g,b);continue;}
            if(ribbonTab==3){bool primary=b.id=="ai.open";if(hover==b.id)studio_ui::pointerTile(g,b.r,false,7);else roundbox(g,b.r,8,primary?studio_ui::skinColors().hover:studio_ui::skinColors().soft);icon(g,b.icon,RectF(b.r.X+12,b.r.Y+10,20,20),teal);txt(g,b.label,RectF(b.r.X+40,b.r.Y+6,b.r.Width-48,26),13,ink,true);std::string detail=primary?"独立窗口 / 画布侧栏":b.id=="ai.mcp"?"复制安装指令与配置":"API、模型与预设提示词";txt(g,detail,RectF(b.r.X+12,b.r.Y+36,b.r.Width-24,24),10,muted);continue;}
            if(ribbonTab==7){
                bool primary=(b.id=="db.reagents"||b.id=="db.reactions");
                if(hover==b.id)studio_ui::pointerTile(g,b.r,false,7);
                else roundbox(g,b.r,7,primary?studio_ui::skinColors().hover:studio_ui::skinColors().soft);
                Color ic=hover==b.id||primary?teal:ink;
                icon(g,b.icon,RectF(b.r.X+(b.r.Width-30.f)/2.f,b.r.Y+9.f,30.f,30.f),ic);
                txt(g,b.label,RectF(b.r.X+4.f,b.r.Y+43.f,b.r.Width-8.f,22.f),12,hover==b.id?studio_ui::skinColors().strong:ink,primary,true);
                continue;
            }
            if(b.id=="graphics.width"||b.id=="graphics.color"){paintGraphicFormatControl(g,b);continue;}
            if(b.id=="graphics.arrowStyle"){
                RectF selector=b.r;
                if(hover==b.id)studio_ui::pointerTile(g,selector);else roundbox(g,selector,4,studio_ui::skinColors().hover);
                txt(g,b.label,RectF(selector.X+6,selector.Y,selector.Width-22,selector.Height),11,teal);
                Pen chevron(teal,1.4f);float cx=selector.GetRight()-10,cy=selector.Y+9;g.DrawLine(&chevron,cx-3,cy,cx,cy+3);g.DrawLine(&chevron,cx,cy+3,cx+3,cy);
                {
                    RectF preview=arrowToolPreview;
                    bool active=arrowCommand()==s.entries[s.activeIndex].command;
                    if(hover=="graphics.arrowTool")studio_ui::pointerTile(g,preview,active);else roundbox(g,preview,5,active?studio_ui::skinColors().selected:studio_ui::skinColors().soft);
                    uint32_t rgba=s.graphicsColor;Color color(BYTE(rgba),BYTE(rgba>>24),BYTE(rgba>>16),BYTE(rgba>>8));
                    arrowPreview(g,arrowPreset,RectF(preview.X+22,preview.Y+4,preview.Width-44,24),color,s.graphicsWidth,s.doc.defaultLineWidth());
                    auto preset=arrows::presetById(arrowPreset);std::string label=preset?U(arrowLabel(*preset)):"";
                    txt(g,label,RectF(preview.X+4,preview.Y+30,preview.Width-8,16),9,muted,false,true);
                }continue;
            }
            bool selected=(modelPanel.hwnd&&modelPanel.modelSelected(b))||(allenePlacing?b.cmd=="@allene":perspectiveTool?b.cmd=="@perspective":b.cmd==s.entries[s.activeIndex].command)||(b.cmd=="@autoTextLayout"&&chemcompletion::formulaLayout());
            if(modelPanel.hwnd&&modelPanel.interaction!="modelDraw"&&b.cmd.compare(0,6,"choose")==0)selected=false;
            if(b.enabled&&hover==b.id)studio_ui::pointerTile(g,b.r,selected);else if(selected)studio_ui::activeTool(g,b.r,studio_ui::skinColors());
            bool addTemplate=b.cmd=="@addCustomTemplate"&&b.enabled;if(addTemplate&&hover!=b.id)roundbox(g,b.r,4,studio_ui::skinColors().soft);Color c=b.enabled?((selected||addTemplate)?teal:ink):Color(255,181,188,184);
            auto preset=arrows::presetByCommand(b.cmd);
            if(ribbonTab==6&&gr.name=="生成产物"){
                if(hover!=b.id)roundbox(g,b.r,4,selected?studio_ui::skinColors().selected:studio_ui::skinColors().soft);
                icon(g,b.icon,RectF(b.r.X+4,b.r.Y+3,16,16),teal);
                txt(g,b.label,RectF(b.r.X+23,b.r.Y,b.r.Width-26,b.r.Height),11,c);continue;
            }
            if(modelPanel.hwnd&&ribbonTab==2){
                const float side=24.f;
                icon(g,b.icon,RectF(b.r.X+6,b.r.Y+(b.r.Height-side)*.5f,side,side),c);
                txt(g,b.label,RectF(b.r.X+36,b.r.Y,b.r.Width-41,b.r.Height),13,c);
                continue;
            }
            if(b.iconOnly){const float side=std::min(20.f,b.r.Height-2.f);icon(g,b.icon,RectF(b.r.X+(b.r.Width-side)/2,b.r.Y+(b.r.Height-side)/2,side,side),c);continue;}
            if(ribbonTab==6&&b.r.Height>60){
                roundbox(g,b.r,5,hover==b.id?studio_ui::skinColors().selected:studio_ui::skinColors().soft);
                icon(g,b.icon,RectF(b.r.X+(b.r.Width-28)/2,b.r.Y+13,28,28),teal);
                txt(g,b.label,RectF(b.r.X+5,b.r.Y+48,b.r.Width-10,30),10,c,false,true);continue;
            }
            if((ribbonTab==1&&!(graphicsDense&&gr.name=="排列与变换"))||ribbonTab==2||ribbonTab==3||ribbonTab==4||ribbonTab==5||ribbonTab==6||ribbonTab==7){
                if(preset||b.cmd=="@arrows")arrowPreview(g,preset?preset->presetId:arrowPreset,RectF(b.r.X+3,b.r.Y+(b.r.Height-16.f)*0.5f,24,16),c);
                else icon(g,b.icon,RectF(b.r.X+4,b.r.Y+(b.r.Height-16.f)*0.5f,16,16),c);
                txt(g,b.cmd=="@autoTextLayout"?(chemcompletion::formulaLayout()?"排版开":"排版关"):b.label,RectF(b.r.X+(ribbonTab==2?25.f:28.f),b.r.Y,ribbonTab==2?b.r.Width-27.f:b.r.Width-(b.cmd=="chooseTLCPlateTool"?38:29),b.r.Height),11.5f,c);
            }else{
                if(preset||b.cmd=="@arrows")arrowPreview(g,preset?preset->presetId:arrowPreset,RectF(b.r.X+2,b.r.Y,b.r.Width-4,14),c);
                else {const float side=ribbonTab==0?(toolKeys(b).empty()?18.f:15.f):16.f;icon(g,b.icon,RectF(b.r.X+(b.r.Width-side)/2,b.r.Y,side,side),c);}
            }
            if(ribbonTab!=2&&(b.id=="chooseArrowTool_Large_Solid"||b.cmd=="@arrows"||b.cmd=="chooseTLCPlateTool")){Pen chevron(c,1.f);float x=b.r.GetRight()-5,y=b.r.Y+b.r.Height-5.f;g.DrawLine(&chevron,x-2,y,x,y+2);g.DrawLine(&chevron,x,y+2,x+2,y);}
            if(ribbonTab!=1&&ribbonTab!=2&&b.cmd.compare(0,6,"choose")==0&&g.IsVisible(b.r)){const auto& keys=toolHint(b,shortcutContext());if(!toolKeys(b).empty())txt(g,studio_i18n::current()>1&&keys.badge=="空格"?std::string("Spc"):keys.badge,RectF(b.r.X,b.r.Y+12.f,b.r.Width,10.f),8.f,b.enabled?teal:muted,false,true);}}
            if(gr.items.empty()||gr.items.front().id!="graphics.arrowStyle")txt(g,gr.name,RectF(gr.r.X,gr.r.GetBottom()-17,gr.r.Width,16),11,studio_ui::mix(muted,ink,.34),false,true);
        }
        }
        if(unlockFlash>0&&unlockFlash%2==0&&ribbonTab==0&&ribbonVisible){for(const auto& group:groups)for(const auto& b:group.items)if(b.cmd=="@unlockSelection"&&b.r.X>=0){
            roundbox(g,b.r,4,studio_ui::skinColors().strong);icon(g,"unlock",RectF(b.r.X+(b.r.Width-20)/2,b.r.Y+(b.r.Height-20)/2,20,20),Color::White);}}
        if(statusBar){float y=hh-footerHeight();auto button=hintButton();auto title=hint(button,true);std::replace(title.begin(),title.end(),char(10),char(32));
        const auto& skin=studio_ui::skinColors();
        Color statusInk=ink,statusMuted=muted;
        if(skin.style==studio_ui::SkinStyle::Night){
            SolidBrush base(skin.rail);g.FillRectangle(&base,0.f,y,w,hh-y);
            statusInk=Color(226,232,239);statusMuted=Color(160,187,213);
            Pen edge(Color(75,90,108),1);g.DrawLine(&edge,0.f,y,w,y);
            roundbox(g,RectF(6,y+8,3,13),1.5f,studio_ui::mix(white,teal,.45));
        }else if(skin.style==studio_ui::SkinStyle::Minimal){
            SolidBrush enamel(white);g.FillRectangle(&enamel,0.f,y,w,hh-y);
            Pen edge(skin.border,1);g.DrawLine(&edge,0.f,y,w,y);
            statusInk=skin.strong;statusMuted=Color(82,102,134);
        }else if(skin.style==studio_ui::SkinStyle::Print){
            Pen edge(skin.border,2);g.DrawLine(&edge,0.f,y,w,y);
            SolidBrush stripe(skin.selected);g.FillRectangle(&stripe,0.f,y+2,6.f,hh-y-2);
        }else if(skin.style==studio_ui::SkinStyle::Paper){
            Pen rule(skin.border,1);g.DrawLine(&rule,0.f,y,w,y);g.DrawLine(&rule,0.f,y+3,w,y+3);
        }
        Color titleColor=statusInk;
        if(virtualBondTool)title="待成键";
        else if(equivalencePlacement)title="等同符号 ≡";
        else if(partialChargePlacement)title=partialChargePlacement<0?"标注 δ−":"标注 δ+";
        else if(patternPlacing)title="插入图案";
        else if(textEditor.active)title="文字编辑";
        else if(auto nodes=curveNodes())title=nodes->unsupported()?"此图元保留了外部格式，无法编辑节点。":nodes->selected(s)?"拖动方块移动节点，拖动圆柄调弯曲；双击线段加点，Delete 删点，Esc 退出。":"单击一条曲线开始编辑；Esc 退出。";
        else if(!s.valenceWarnings().empty()){
            const auto& warnings=s.valenceWarnings();
            const auto result=validation::assess(s.doc,*s.doc.atoms().alive(warnings.begin()->first));
            title="价态超限 · "+std::string(core::elementSymbol(result.element))+" 的价态为 "+std::to_string(result.used)+"，上限 "+std::to_string(result.limit);
            if(warnings.size()>1)title+=" · 共 "+std::to_string(warnings.size())+" 处";
            titleColor=skin.style==studio_ui::SkinStyle::Night?Color(255,255,168,152):Color(255,180,30,30);
        }
        if(!modelPanel.hwnd&&hover=="molecule-info"&&!s.selected.empty())title="计算器 · 点击打开"+(info.valid?"  |  "+info.plain+"  ·  "+info.mass+" g/mol":"");
        if(modelPanel.hwnd){auto tip=modelPanel.toolTip(hover.empty()?"@"+modelPanel.interaction:button.cmd);if(!tip.empty())title=tip;}
        const auto stats=s.doc.stats();
        const auto zoom=std::to_string(int(s.view().scale*100))+"%";
        const auto counts="原子总数 "+std::to_string(stats.aliveAtoms)+" · 键 "+std::to_string(stats.aliveBonds);
        const float zoomW=std::max(48.f,uiTextWidth(zoom,12.f)+8.f);
        const float zoomX=w-zoomW-12.f;
        const float countsW=uiTextWidth(counts,12.f)+8.f;
        const bool showCounts=zoomX-countsW>std::min(480.f,std::max(245.f,uiTextWidth(title,12.f)+50.f));
        float end=zoomX-18.f;
        if(showCounts){
            end-=countsW;
            txt(g,counts,RectF(end,y+1,countsW,27),12.f,statusMuted,false,true);
            Pen divider(studio_ui::skinColors().border,1.f);
            g.DrawLine(&divider,zoomX-9.f,y+7.f,zoomX-9.f,y+21.f);
        }
        rawTxt(g,U(studio_i18n::tr(W(title))),RectF(16,y+1,std::max(1.f,end-30.f),27),12.f,titleColor);
        if(skin.style==studio_ui::SkinStyle::Islands)roundbox(g,RectF(zoomX-3,y+4,zoomW+6,21),10,white);
        txt(g,zoom,RectF(zoomX,y+1,zoomW,27),12.f,statusInk,true,true);
        }
    }
    arrows::CurveNodes* curveNodes(){return dynamic_cast<arrows::CurveNodes*>(s.entries[s.activeIndex].tool.get());}
    const render::Scene& canvasScene(){auto nodes=curveNodes();return nodes?nodes->scene(s,s.displayScene(),s.scene,s.serial):s.displayScene();}
    render::Scene editingScene(){render::Scene scene;if(s.objectDragActive()){uint64_t ordinal=0;for(auto p:s.displayScene().primitives()){p.source=ObjectRef();p.version=s.serial*1000000+(++ordinal);scene.add(p);}return scene;}for(auto p:s.displayScene().primitives())if(p.layer.value==0)scene.add(p);
        // Keep each primitive's cacheKey/version: only the edited object is
        // removed.  Re-stamping every primitive made the renderer treat all
        // 90k of them as new and rebuild 12.7 M triangles (~2.4 s) every time
        // the inline text editor opened.
        const bool legacy=std::getenv("MOLECULE_STUDIO_LEGACY_EDITING_SCENE")!=nullptr;uint64_t ordinal=0;
        for(auto p:s.scene.primitives()){if(p.source==textEditor.editingObject())continue;p.source=ObjectRef();if(legacy)p.version=s.serial*1000000+(++ordinal);scene.add(p);}return scene;}
    render::Scene clonePreviewOverlay(const render::Scene& overlay){
        auto preview=overlay;
        if(cloneSource)for(auto p:cloneSource->scene.primitives()){
            for(auto& pt:p.points)pt=pt+cloneDelta;
            for(auto& sub:p.subpaths)for(auto& pt:sub.points)pt=pt+cloneDelta;
            p.bounds.min=p.bounds.min+cloneDelta;p.bounds.max=p.bounds.max+cloneDelta;
            // This is transient geometry, not a document object. Hash its actual
            // coordinates each frame instead of reusing the source's cache ID
            // or a fixed version that hides movement from the renderer.
            p.source=ObjectRef();p.cacheKey=0;p.version=0;preview.add(p);
        }
        return preview;
    }
    void clonePreviewCheck(const std::string& dir);void performanceAiCheck(const std::string& file,const std::string& dir);
    MarqueeBackdrop marqueeBackdrop,marqueeComposite;bool marqueeBuilding=false;size_t marqueeBackgroundBuilds=0,marqueeFastFrames=0;
    bool fastMarquee()const{const char* disabled=std::getenv("MOLECULE_STUDIO_MARQUEE_LEGACY");return !(disabled&&disabled[0]=='1')&&s.selectionDragActive();}
    bool renderMarquee(HDC target);
    void invalidateMarquee(Vec2 next);
    bool insertionPreviewPending=false;Vec2 insertionPreviewPixel,insertionPreviewPoint;uint32_t insertionPreviewModifiers=0;size_t insertionPreviewTool=0;
    bool fastGraphicTool()const{
        if(std::getenv("MOLECULE_STUDIO_INSERT_LEGACY"))return false;
        const auto& c=s.entries[s.activeIndex].command;
        return c.find("chooseArrowTool_")==0||c.find("chooseDrawingTool_")==0||c.find("chooseBracketTool_")==0||c=="chooseTableTool"||c=="chooseTLCPlateTool"||c=="choosePenTool_DrawCurve";
    }
    bool draggingRingOrChain()const{
        if(!down)return false;
        auto tool=s.entries[s.activeIndex].tool.get();
        return dynamic_cast<rings_chains::RingTool*>(tool)||dynamic_cast<rings_chains::ChainTool*>(tool);
    }
    void requestGestureFrame(){
        InvalidateRect(canvas,nullptr,FALSE);
        // WM_PAINT has lower priority than input. Give it a turn during a sustained sweep.
        if(now()-lastMovePaintMs>=16)UpdateWindow(canvas);
    }
    void insertionPerformanceCheck(const std::string& dir);
    double lastMovePaintMs=0; bool movePreviewPending=false;Vec2 movePreviewPoint;uint32_t movePreviewModifiers=0;
    void patternPerformanceCheck(const std::string& dir);void moveCheck(const std::string& dir);void interopRingCheck(const std::string& dir);
    bool viewportZoomPending=false;size_t zoomEvents=0,zoomPaints=0,zoomChromeSyncs=0;
    void zoomPerformanceCheck(const std::string& file);
    double lastPreMs=0,lastFrameMs=0;
    std::unique_ptr<render::OverlayScene> panOverlay;
    std::vector<ObjectRef> panOverlaySelection;
    uint64_t panOverlaySerial=0,panOverlayToken=0;
    double panOverlayScale=0,panOverlayDpi=0;
    bool recoveryTimer=false;
    recovery::Draft draft;
    ULONGLONG recoveryAt=0,firstDirtyAt=0,lastEditAt=0;
    uint64_t recoverySerial=0,savedRecoverySerial=0;
    bool draftWritten=false;
    std::future<bool> recoveryJob;
    uint64_t writingSerial=0;
    void clearDraft(){
        // Never allow a late writer to resurrect a saved or discarded draft.
        if(recoveryJob.valid()){recoveryJob.wait();recoveryJob=std::future<bool>();}
        draft.discard();firstDirtyAt=0;draftWritten=false;
    }
    void recoveryTick(){
        if(recoveryJob.valid()){
            if(recoveryJob.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;
            if(recoveryJob.get()){
                draftWritten=true;savedRecoverySerial=writingSerial;recoveryAt=GetTickCount64();
            }
        }
        if(!s.dirty||!recovery::get(L"enabled",1)){clearDraft();return;}
        const auto now=GetTickCount64();
        if(!firstDirtyAt||s.serial!=recoverySerial){
            if(!firstDirtyAt)firstDirtyAt=now;
            lastEditAt=now;recoverySerial=s.serial;
        }
        if(draftWritten&&(savedRecoverySerial==s.serial||
           now-recoveryAt<60000ULL*recovery::get(L"minutes",10)))return;
        if(!draftWritten&&now-lastEditAt<1500&&now-firstDirtyAt<10000)return;
        if(!draft.create(W(fileName)))return;
        try{
            auto copy=std::make_shared<r62::core::Document>(s.doc);
            copy->setSession(nullptr);
            writingSerial=s.serial;
            auto path=draft.path;auto source=s.sourcePath;
            recoveryJob=std::async(std::launch::async,[copy,path,source]{
                SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);
                try{
                    if(!recovery::writeSnapshot(*copy,source,path))return false;
                    recovery::prune();
                    return true;
                }catch(...){return false;}
            });
        }catch(...){lastEditAt=now;}
    }
    uint64_t hoverFrame=0,hoverSerial=0,hoverView=0;
    RECT previousMarker={};
    bool paintCaptureMove();
    void render(bool showCapture=true,HDC output=nullptr){
        hoverFrame=0;
        if(!recoveryTimer&&h&&!testing&&!benchmarking)recoveryTimer=SetTimer(h,187,1000,nullptr)!=0;
        double tEnter=now();lastMovePaintMs=tEnter;
        if(viewportZoomPending){viewportZoomPending=false;KillTimer(canvas,20);++zoomPaints;updateScrollbars();RECT footer={0,height-int(footerHeight()*scale),width,height};InvalidateRect(h,&footer,FALSE);}
        if(pan&&!std::getenv("MOLECULE_STUDIO_PAN_LEGACY"))updateScrollbars();
        if(insertionPreviewPending){insertionPreviewPending=false;if(s.activeIndex==insertionPreviewTool&&(fastGraphicTool()||draggingRingOrChain())){route(interaction::InputKind::PointerMove,MAKELPARAM(int(insertionPreviewPixel.x),int(insertionPreviewPixel.y)));if(down)error(s.gesture(PointerPhase::Move,insertionPreviewPoint,insertionPreviewModifiers));else if(pointerOverCanvas)if(auto tool=dynamic_cast<arrows::ArrowTool*>(s.entries[s.activeIndex].tool.get()))tool->hoverPreview(s,insertionPreviewPoint,insertionPreviewModifiers);}}
        if(placementUpdatePending){
            placementUpdatePending=false;
            if(placementPreview){
                double angle=templateDragAngle(placementPointer);
                if(angle!=placementPaintedAngle)drawTemplateDrag(angle);
            }
        }
        if(patternPreviewPending){patternPreviewPending=false;if(patternPlacing&&patternDragging)updatePatternPreview();}
        if(movePreviewPending){movePreviewPending=false;if(down&&s.objectDragActive())error(s.gesture(PointerPhase::Move,movePreviewPoint,movePreviewModifiers));}
        if(textEditor.active&&!textBackdropBuilding&&renderTextBackdrop())return;
        if(!textEditor.active)textBackdrop.clear();
        if(!marqueeBuilding&&fastMarquee()&&renderMarquee(output?output:dc))return;
        if(!s.selectionDragActive()){marqueeBackdrop.clear();marqueeComposite.clear();}
        if(compatibleRenderer)compatibleRenderer->setGridMode(studio_ui::currentSkin().canvas.values[7]);
        if(!gl)return;if(rc&&!wglMakeCurrent(dc,rc)){status="无法恢复绘图上下文";return;}
#ifdef MOLECULE_STUDIO_DX11
        if(dx11Renderer&&!transformDragging&&!s.objectDragActive()){static const std::vector<dx11::Renderer::RotationTarget> empty;dx11Renderer->setRotationPreview(nullptr,empty,nullptr,0);}
        if(dx11Renderer)dx11Renderer->setInsertionPreview((placementPreview||draggingRingOrChain()||patternDragging||(down&&fastGraphicTool()))&&!std::getenv("MOLECULE_STUDIO_INSERT_LEGACY"));
        if(dx11Renderer){
            auto style=studio_ui::skinColors().style;
            dx11Renderer->setGridMode(studio_ui::currentSkin().canvas.values[7]);
            dx11Renderer->setCanvasPalette(style==studio_ui::SkinStyle::Night);
            dx11Renderer->setSceneRevision(&s.gpuScene,s.serial);
            if(transformDragging&&rotationGpuEligible&&transformHandle==8)
                dx11Renderer->requestLocalPreview(rotationSweepBounds);
            else if(placementPreview||draggingRingOrChain())dx11Renderer->requestLocalPreview(Box({1,1},{-1,-1}));
        }
        if(dx11Renderer)dx11Renderer->setCopyPreview(cloneDragging&&cloneSource?&cloneSource->scene:nullptr,cloneDelta,cloneSource?cloneSource->doc.id():0);
#endif
        lastPreMs=now()-tEnter;
        double t0=now();
        const bool stablePan=pan&&inspectionMarks.empty()&&!electronMarkerSelected()&&!std::getenv("MOLECULE_STUDIO_PAN_LEGACY");
        render::OverlayScene transientOverlay;
        if(stablePan){
            auto v=s.view();
            if(!panOverlay||panOverlaySerial!=s.serial||panOverlaySelection!=s.selected||panOverlayScale!=v.scale||panOverlayDpi!=v.dpiScale){
                panOverlay.reset(new render::OverlayScene(s.overlay()));
                panOverlaySerial=s.serial;panOverlaySelection=s.selected;panOverlayScale=v.scale;panOverlayDpi=v.dpiScale;++panOverlayToken;
            }
        }else{panOverlay.reset();if(!transformDragging&&!perspectiveDragging&&(inspectionMarks.empty()||inspectionSerial!=s.serial))transientOverlay=s.overlay(showCapture);}
        auto& o=stablePan?*panOverlay:transientOverlay;
        if(cyclePickOverlay){o.clear();cyclePickOverlay(o);}
        else if(!transformDragging){
            appendElectronMarkerSelection(o);appendProjectionCapture(o);appendArrowHandleCapture(o);appendInspectionMarks(o);
        }
#ifdef MOLECULE_STUDIO_DX11
        if(dx11Renderer)dx11Renderer->setPanOverlay(stablePan?&o.scene():nullptr,panOverlayToken);
#endif
        double t1=now();
        render::RenderStats stats;
        if(textEditor.active){auto scene=editingScene();double t2=now();lastSceneMs=t2-t1;error(gl->draw(scene,&o.scene(),s.renderView,&stats));}
        else if(attachedProtonPreview){lastSceneMs=now()-t1;error(gl->draw(attachedProtonPreview->gpuScene,nullptr,s.renderView,&stats));}
        else if(repeatDragMoved){error(gl->draw(selectionTransformScene(),nullptr,s.renderView,&stats));}
        else if(transformDragging){bool applied=false;
#ifdef MOLECULE_STUDIO_DX11
            if(dx11Renderer&&rotationGpuEligible&&transformHandle==8){const double matrix[]={transformMatrix.m00,transformMatrix.m01,transformMatrix.m02,transformMatrix.m10,transformMatrix.m11,transformMatrix.m12};dx11Renderer->setRotationPreview(&s.gpuScene,rotationTargets,matrix,rotationGesture);lastSceneMs=now()-t1;error(gl->draw(s.gpuScene,nullptr,s.renderView,&stats));applied=dx11Renderer->rotationPreviewApplied();}
#endif
            if(!applied){const auto& preview=selectionTransformScene();lastSceneMs=now()-t1;error(gl->draw(preview,nullptr,s.renderView,&stats));}}
        else if(tableDragPending&&tableDragActive){const auto& preview=tableDragScene();render::OverlayScene controls;appendTableDragControls(controls);double t2=now();lastSceneMs=t2-t1;error(gl->draw(preview,&controls.scene(),s.renderView,&stats));}
        else if(cloneDragging&&cloneSource){
#ifdef MOLECULE_STUDIO_DX11
            if(dx11Renderer){lastSceneMs=now()-t1;error(gl->draw(s.gpuScene,&o.scene(),s.renderView,&stats));}else
#endif
            {auto preview=clonePreviewOverlay(o.scene());lastSceneMs=now()-t1;error(gl->draw(s.gpuScene,&preview,s.renderView,&stats));}}
        else {
            bool applied=false;
#ifdef MOLECULE_STUDIO_DX11
            Vec2 delta;
            bool rigid=false;
            if(dx11Renderer&&s.objectDragActive()&&!std::getenv("MOLECULE_STUDIO_MOVE_GPU_LEGACY")){
                if(cachedMoveGesture!=s.moveGesture||cachedMoveSerial!=s.serial){
                    std::vector<uint64_t> keys;moveTargets.clear();
                    rigid=s.rigidDragPreview(&delta,&keys);
                    if(rigid){
                        moveTargets.reserve(keys.size());
                        for(auto key:keys)moveTargets.emplace_back(key,1,Vec2());
                    }
                    cachedMoveGesture=s.moveGesture;cachedMoveSerial=s.serial;++rotationGesture;
                }else rigid=!moveTargets.empty()&&s.rigidDragPreview(&delta,nullptr);
            }
            if(rigid){
                const double matrix[]={1,0,delta.x,0,1,delta.y};
                dx11Renderer->setRotationPreview(&s.gpuScene,moveTargets,matrix,rotationGesture);
                lastSceneMs=now()-t1;error(gl->draw(s.gpuScene,&o.scene(),s.renderView,&stats));applied=dx11Renderer->rotationPreviewApplied();
            }
#endif
            if(!applied){const auto& scene=canvasScene();double t2=now();lastSceneMs=t2-t1;error(gl->draw(scene,&o.scene(),s.renderView,&stats));}
        }
        lastStats=stats;double t3=now();lastOverlayMs=t1-t0;lastDrawMs=t3-(t1+lastSceneMs);
        HDC presentTarget=output?output:dc;
#ifdef MOLECULE_STUDIO_DX11
        if(dx11Renderer)dx11Renderer->present(presentTarget);else
#endif
        if(compatibleRenderer)compatibleRenderer->present(presentTarget);else {SwapBuffers(dc);if(output)BitBlt(output,0,0,s.renderView.widthPx,s.renderView.heightPx,dc,0,0,SRCCOPY);}
        // The legacy backends paint the normal document, then invert the screen copy only.
#ifdef MOLECULE_STUDIO_DX11
        if(!dx11Renderer)
#endif
        if(studio_ui::skinColors().style==studio_ui::SkinStyle::Night){
            auto target=presentTarget;
            int w=int(s.renderView.widthPx),h=int(s.renderView.heightPx);
            PatBlt(target,0,0,w,h,DSTINVERT);
            Graphics screen(target);SolidBrush slate(Color(57,148,179,215));
            screen.FillRectangle(&slate,0,0,w,h);
        }
        double t4=now();lastPresentMs=t4-t3;if(!marqueeBuilding||!crosshairs)canvasGuides(presentTarget);
        double t5=now();lastGuidesMs=t5-t4;lastFrameMs=t5-tEnter;
        if(transformDragging||placementPreview||draggingRingOrChain())lastMovePaintMs=t5;
        if(std::getenv("MOLECULE_STUDIO_PERF_TRACE")&&lastFrameMs>100)
            std::fprintf(stderr,"[frame] total=%.1f pre=%.1f ov=%.1f scene=%.1f draw=%.1f pres=%.1f guides=%.1f\n",lastFrameMs,lastPreMs,lastOverlayMs,lastSceneMs,lastDrawMs,lastPresentMs,lastGuidesMs);
    }
    void route(interaction::InputKind k,LPARAM lp,uint32_t key=0,bool repeat=false){interaction::InputEvent e;e.kind=k;e.devicePosition=Vec2(GET_X_LPARAM(lp),GET_Y_LPARAM(lp));e.focus=interaction::InputFocus::Canvas;e.modifiers=mods();e.button=kButtonLeft;e.virtualKey=key;e.repeat=repeat;e.character=k==interaction::InputKind::Character?key:0;e.documentId=s.doc.id();e.viewGeneration=s.viewSerial;if(k==interaction::InputKind::Character||k==interaction::InputKind::KeyDown)s.input.refreshHotspot(&s);const auto previous=s.input.hotspot();
        bool wasHeld=s.input.holdingHotspot();
        s.input.handle(e,&s);
        if(k==interaction::InputKind::PointerMove&&!down&&!pan&&previous.valid()&&!s.input.hotspot().valid()&&
           (!wasHeld||GetTickCount64()<captureUntil))holdCapture(previous,!wasHeld);
        if(s.editAtom!=kInvalidObjectId){auto id=s.editAtom;s.editAtom=kInvalidObjectId;openText(kInvalidObjectId,id);}}
    static UINT_PTR CALLBACK saveFormatHook(HWND dialog,UINT message,WPARAM,LPARAM detail){
        if(message==WM_NOTIFY){
            auto notification=reinterpret_cast<const OFNOTIFYW*>(detail);
            if(notification->hdr.code==CDN_TYPECHANGE){
                const wchar_t* extension=saveExtension(notification->lpOFN->nFilterIndex);
                SendMessageW(GetParent(dialog),CDM_SETDEFEXT,0,reinterpret_cast<LPARAM>(extension));
            }
        }
        return 0;
    }
    static const wchar_t* saveExtension(DWORD index){return index==3?L"png":index==2?L"molstudio":L"cdxml";}
    std::string file(bool save){
        static const wchar_t saveTypes[]=L"ChemDraw XML (*.cdxml)\0*.cdxml\0MoleculeStudio 文档 (*.molstudio)\0*.molstudio\0PNG 图片 · 全部内容 (*.png)\0*.png\0";
        wchar_t buf[32768]={};
        OPENFILENAMEW f={};
        f.lStructSize=sizeof(f);
        f.hwndOwner=h;
        f.lpstrFile=buf;
        f.nMaxFile=sizeof(buf)/sizeof(*buf);
        auto dialogCaption=studio_i18n::tr(save?L"另存为…":L"打开…");
        f.lpstrTitle=dialogCaption.c_str();
        f.Flags=OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST|OFN_EXPLORER|OFN_ENABLESIZING;
        if(save){
            if(legacyNative(s.sourcePath)){
                auto stem=W(s.sourcePath.substr(0,s.sourcePath.size()-7));
                if(stem.size()+16<f.nMaxFile)wcscpy(buf,stem.c_str());
            }
            f.lpstrFilter=saveTypes;
            f.nFilterIndex=1; // ChemDraw XML is the default for interactive saves.
            f.lpstrDefExt=saveExtension(f.nFilterIndex);
            f.lpfnHook=saveFormatHook;
            f.Flags|=OFN_OVERWRITEPROMPT;
        }else{
            f.lpstrFilter=L"结构文档与画稿\0*.molstudio;*.cdxml;*.msbrush;*.rxn;*.r62doc;*.t01doc;*.mol;*.mdl;*.v3k;*.mol2;*.sdf;*.sd;*.pdb;*.ent;*.xyz;*.cif;*.mmcif;*.mcif;*.cml;*.gjf;*.com;*.tpl\0所有文件\0*.*\0";
            f.Flags|=OFN_FILEMUSTEXIST;
        }
        s.cancel();
        s.input.setFocus(interaction::InputFocus::ModalDialog);
        BOOL ok=save?studio_i18n::saveFileName(&f):GetOpenFileNameW(&f);
        s.input.setFocus(interaction::InputFocus::Canvas);
        if(ok&&save){
            const wchar_t* dot=wcsrchr(buf,L'.');
            if(!dot||_wcsicmp(dot+1,saveExtension(f.nFilterIndex))!=0){
                MessageBoxW(h,L"文件后缀和保存类型不一致。请只输入文件名，或选择与后缀对应的保存类型。",L"另存为",MB_OK|MB_ICONWARNING);
                return "";
            }
        }
        return ok?U(buf):"";
    }
    static bool legacyNative(const std::string& path){
        return path.size()>=7&&_stricmp(path.c_str()+path.size()-7,".r62doc")==0;
    }
    bool save(bool xml=false,bool saveAs=false){if(IsWindowVisible(tableEditor.hwnd)&&tableEditor.valid()&&!tableEditor.commit())return false;if(textEditor.active&&!finishText(true))return false;
        if(modelPanel.hwnd){
            if(!modelPanel.saveModel(saveAs))return false;
            auto path=U(modelPanel.savedModelPath);
            fileName=path.substr(path.find_last_of("/\\")+1);
            s.dirty=false;status="已保存";invalidate();return true;
        }
        if(embedded&&oleObject&&!saveAs){oleObject->markDirty();bool ok=oleObject->saveNow();status=ok?"已更新到容器文档":"无法写入容器存储";if(ok)s.dirty=false;return ok;}
        if(legacyNative(s.sourcePath)&&!saveAs){saveAs=true;xml=false;}
        std::string p=saveAs||s.sourcePath.empty()?file(true):s.sourcePath;if(p.empty())return false;
        if(legacyNative(p)){MessageBoxW(h,L"旧后缀仅用于打开。请另存为 .molstudio 或 .cdxml。",L"另存为",MB_OK);return false;}
        Error e=saveToPath(p,xml);error(e);
        if(!e.ok()){std::wstring message=W("无法保存文件："+p+"\n\n"+e.message+"\n\n修改仍保留在当前文档中，请重试或另存为。");studio_i18n::messageBox(h,message.c_str(),L"保存失败",MB_OK|MB_ICONERROR);}
        return e.ok();}
    Error saveToPath(const std::string& p,bool xml=false){
        // Explicit UI save/overwrite has already selected this destination.
        // Keep Session::save's source-file protection for background exporters.
        auto dot=p.find_last_of('.');std::string ext=dot==std::string::npos?"":p.substr(dot);
        for(auto& ch:ext)ch=char(tolower((unsigned char)ch));
        std::string bytes;Error e;
        if(ext==".png"){
            auto all=s.all();
            if(all.empty())return Error(ErrorCode::InvalidArgument,"当前文档没有可导出的内容");
            s.selected.swap(all);
            struct Restore{Session& session;decltype(all)& previous;~Restore(){session.selected.swap(previous);}} restore{s,all};
            auto result=copySelectionPng(&p);
            if(result.ok())status="已导出全部内容为 PNG · 可编辑文档保持不变";
            return result;
        }
        if(ext==".cdxml"||ext==".cdx"||(ext.empty()&&xml)){
            e=studioio::exportXml(s.doc,&bytes);
            if(e.ok()&&ext==".cdx"){std::string binary,why;if(!cdxbinary::fromXml(bytes,binary,why))e=Error(ErrorCode::ParseError,why);else bytes=std::move(binary);}
        }else{std::ostringstream out;e=integration::saveSafeNative(s.doc,out);bytes=out.str();}
        if(e.ok()&&ext==".molstudio")compressed_document::encode(bytes);
        if(e.ok())e=persistence::writeFileAtomic(p,bytes);
        if(e.ok()){clearDraft();s.dirty=false;s.sourcePath=p;fileName=p.substr(p.find_last_of("/\\")+1);status="已保存";}
        return e;}

    bool leave(){if(IsWindowVisible(tableEditor.hwnd)&&tableEditor.valid()&&!tableEditor.commit())return false;if(textEditor.active&&!finishText(true))return false;if(!s.dirty)return true;int a=studio_i18n::messageBox(h,L"保存当前结构后继续？",L"未保存的结构",MB_YESNOCANCEL|MB_ICONQUESTION);return a==IDNO||(a==IDYES&&save()&&!s.dirty);}
    void openText(ObjectId t,ObjectId atom=kInvalidObjectId){textEditor.begin(t,atom,s.view().center);edit=textEditor.hwnd;textBackdrop.clear();status="文字编辑 · Enter / Esc 保存，Shift+Enter 换行";invalidate();}
    // The atom a text-tool click or a typed character labels. A click on a bond
    // endpoint labels that endpoint's atom exactly like a double-click on the
    // atom (pick() prefers the bond near its ends, so the endpoint is resolved
    // from the bond record). When useSelection is set, a pointer that hits
    // nothing falls back to the selection, so "select the endpoint, switch to
    // the text tool, type" lands in that atom's label editor.
    ObjectId textToolTarget(Vec2 point,bool useSelection){
        auto nearestEnd=[&](const BondRecord& bond){auto a=s.doc.atoms().get(bond.beginAtom)->position,b=s.doc.atoms().get(bond.endAtom)->position;return core::length(a-point)<=core::length(b-point)?bond.beginAtom:bond.endAtom;};
        auto hit=s.pick(point);
        if(hit.kind==ObjectKind::Atom)return hit.id;
        if(hit.kind==ObjectKind::Bond){if(const BondRecord* bond=s.doc.bonds().alive(hit.id))return nearestEnd(*bond);}
        if(!hit.valid()){
            double dpi=canvas?GetDpiForWindow(canvas)/96.:1.;
            auto nearbyAtom=s.nearestAtom(point,16.*dpi);
            if(nearbyAtom!=kInvalidObjectId&&!s.doc.incidentBonds(nearbyAtom).empty())return nearbyAtom;
        }
        if(!useSelection)return kInvalidObjectId;
        for(auto ref:s.selected)if(ref.kind==ObjectKind::Atom&&s.doc.atoms().alive(ref.id))return ref.id;
        for(auto ref:s.selected)if(ref.kind==ObjectKind::Bond){if(const BondRecord* bond=s.doc.bonds().alive(ref.id))return nearestEnd(*bond);}
        return kInvalidObjectId;
    }
    bool finishText(bool accept){auto result=textEditor.finish(accept);textBackdrop.clear();error(result);invalidate();return result.ok();}
    void demo(){s.cancel();s.doc=Document();drawingSettings.apply(s.doc);s.history.clear();s.selected.clear();std::vector<ObjectId> atoms;for(int i=0;i<6;i++){ObjectId a;double t=6.2831853*i/6;s.doc.addAtom(Vec2(45*cos(t),45*sin(t)),6,&a);atoms.push_back(a);}for(int i=0;i<6;i++){ObjectId b;s.doc.addBond(atoms[i],atoms[(i+1)%6],&b);if(i%2==0)s.doc.setBondOrder(b,BondOrder::Double);}
        ObjectId a;
        s.doc.addText(Vec2(-46,82),11,"Benzene",&a);s.selected.push_back(ObjectRef(ObjectKind::Atom,atoms[0]));s.input.bindDocument(s.doc.id());s.refresh();s.fit();auto view=s.view();view.scale=1.3;s.setView(view);s.dirty=false;fileName="苯 · 示例";status="点选结构，右上角分子信息自动更新";}
    void initializeTextControls();
    uint32_t currentColorSwatch(){
        if(textEditor.active&&edit&&IsWindow(edit)){
            CHARFORMAT2W c={};c.cbSize=sizeof(c);
            studio_i18n::sendMessage(edit,EM_GETCHARFORMAT,SCF_SELECTION,(LPARAM)&c);
            if(c.dwMask&CFM_COLOR)return studio_ui::colorRefToRgba(c.crTextColor);
            return textEditor.format.colorRGBA;
        }
        uint32_t rgba=s.graphicsColor;
        for(auto ref:studioio::expanded(s.doc,s.selected)){
            if(!graphic_style::supported(ref.kind))continue;
            const auto& bag=static_cast<const Document&>(s.doc).extensions(ref);
            if(auto v=bag.findValue("studio.color.override"))return uint32_t(std::strtoul(v->c_str(),nullptr,10));
            if(ref.kind==ObjectKind::Text||ref.kind==ObjectKind::Atom){
                if(auto v=bag.findValue("studio.text.colors"))return uint32_t(std::strtoul(v->c_str(),nullptr,10));
            }
            if(auto v=bag.findValue("studio.color"))return uint32_t(std::strtoul(v->c_str(),nullptr,10));
            if(ref.kind==ObjectKind::Text){
                if(const auto* text=s.doc.texts().alive(ref.id))return text->format.colorRGBA;
            }else if(ref.kind==ObjectKind::Path){
                if(const auto* path=s.doc.paths().alive(ref.id))return path->style.colorRGBA;
            }else if(ref.kind==ObjectKind::Arrow&&bag.find("gfx.shape.params.1")){
                graphics::ShapeParams p;bool ok=false;
                if(graphics::readShape(s.doc,ref.id,&p,&ok).ok()&&ok)return p.style.colorRGBA;
            }else if(ref.kind==ObjectKind::Bracket&&bag.find("gfx.bracket.params.1")){
                graphics::BracketParams p;bool ok=false;
                if(graphics::readBracket(s.doc,ref.id,&p,&ok).ok()&&ok)return p.style.colorRGBA;
            }
            break;
        }
        return rgba;
    }
    void syncTextControls(){if(!fontBox||syncingTextControls)return;syncingTextControls=true;std::string family=textEditor.nextFamily;double points=textEditor.nextSize;uint32_t rgba=currentColorSwatch();if(textEditor.active){CHARFORMAT2W c={};c.cbSize=sizeof(c);studio_i18n::sendMessage(edit,EM_GETCHARFORMAT,SCF_SELECTION,(LPARAM)&c);family=U(c.szFaceName);points=c.yHeight/20.0;}else{for(auto id:selectedTexts()){auto text=s.doc.texts().alive(id);if(text){family=text->format.fontName.empty()?s.doc.defaultFont():text->format.fontName;points=textBaseSize(s.doc,id);auto runs=s.doc.runs(id);if(!runs.empty()&&!runs.front().fontName.empty())family=runs.front().fontName;break;}}for(auto ref:s.selected)if(ref.kind==ObjectKind::Atom&&s.doc.atoms().alive(ref.id)){family=s.doc.defaultFont();if(auto f=s.doc.documentExtensions().findValue("studio.style.LabelFontName"))family=*f;points=10;if(auto v=s.doc.documentExtensions().findValue("studio.style.LabelSize"))points=std::atof(v->c_str());auto runs=studioatom::runs(s.doc,ref.id);if(!runs.empty()){if(!runs.front().fontName.empty())family=runs.front().fontName;if(runs.front().size>0)points=runs.front().size;}break;}}
        if(rgba!=textSwatch){textSwatch=rgba;if(colorBox)InvalidateRect(colorBox,nullptr,FALSE);}
        wchar_t num[32];swprintf(num,32,L"%.1f",points);std::wstring number=num;if(number.size()>2&&number.substr(number.size()-2)==L".0")number.resize(number.size()-2);for(auto item:{std::make_pair(fontBox,W(family)),std::make_pair(sizeBox,number)}){COMBOBOXINFO cb={};cb.cbSize=sizeof(cb);GetComboBoxInfo(item.first,&cb);if(GetFocus()==item.first||GetFocus()==cb.hwndItem)continue;wchar_t old[256]={};studio_i18n::getWindowText(item.first,old,256);if(item.second!=old)studio_i18n::setWindowText(item.first,item.second.c_str());
            if(cb.hwndItem&&SendMessageW(item.first,CB_GETDROPPEDSTATE,0,0)==0)SendMessageW(cb.hwndItem,EM_SETSEL,0,0);}syncingTextControls=false;}
    std::vector<ObjectId> selectedLabelAtoms(){
        std::vector<ObjectId> labels;
        for(auto ref:studioio::expanded(s.doc,s.selected))if(ref.kind==ObjectKind::Atom){
            const auto* atom=s.doc.atoms().alive(ref.id);if(!atom)continue;
            auto name=s.doc.atomLabel(ref.id);
            if(atom->element==6&&(name.empty()||name=="C")&&!atom->semantics.showLabel&&
               !atom->semantics.isotope&&!s.doc.incidentBonds(ref.id).empty())continue;
            labels.push_back(ref.id);
        }
        return labels;
    }
    void applySelectionFont(const std::string& face,double points){
        if(textEditor.active){textEditor.setFont(face,points);return;}
        auto texts=selectedTexts(),atoms=selectedLabelAtoms();
        if(texts.empty()&&atoms.empty()){textEditor.setFont(face,points);return;}
        error(s.submit(Command("字体与字号",kInvalidateAppearance|kInvalidateGeometry,[texts,atoms,face,points](CommandContext& c){
            auto& doc=c.document;
            for(auto id:texts){
                auto runs=doc.runs(id);
                for(auto& run:runs){if(!face.empty())run.fontName=face;if(points>0)run.size=0;}
                auto e=doc.setTextRuns(id,runs);
                if(e.ok()&&!face.empty()){auto f=doc.texts().get(id)->format;f.fontName=face;e=doc.setTextFormat(id,f);}
                if(e.ok()&&points>0)e=doc.setTextSize(id,points);
                if(!e.ok())return CommandResult::fail(e.code,e.message);
            }
            auto labelFace=doc.documentExtensions().findValue("studio.style.LabelFontName");
            for(auto id:atoms){
                const auto& atom=*doc.atoms().alive(id);
                auto label=r62::integration::molecular::displayedLabel(doc,atom);
                auto runs=r62::integration::molecular::labelRuns(doc,atom,label,labelFace?*labelFace:doc.defaultFont());
                for(auto& run:runs){if(!face.empty())run.fontName=face;if(points>0)run.size=points;}
                doc.noteTouchedExtensions(ObjectRef(ObjectKind::Atom,id),false);
                studioatom::set(doc,id,runs);
            }
            return CommandResult::success();
        }),"字体与字号"));
    }
    void styleFromBox(HWND box,bool selected){if(syncingTextControls)return;syncingTextControls=true;wchar_t value[256]={};int index=int(studio_i18n::sendMessage(box,CB_GETCURSEL,0,0));if(selected&&index>=0)studio_i18n::sendMessage(box,CB_GETLBTEXT,index,(LPARAM)value);else studio_i18n::getWindowText(box,value,256);bool face=box==fontBox;std::string name=face?U(value):"";wchar_t* end=nullptr;double points=face?0:wcstod(value,&end);if((face&&name.empty())||(!face&&(!end||*end||points<4||points>200))){syncingTextControls=false;syncTextControls();return;}applySelectionFont(name,points);syncingTextControls=false;invalidate();}
    void execute(const Button& b);
    void fitPage(){auto p=studioio::Page::get(s.doc);auto v=s.view();v.center=Vec2(p.x+p.width*p.across*.5,p.y+p.height*p.down*.5);v.scale=.92*std::min(s.renderView.widthPx/(p.width*p.across*v.dpiScale),s.renderView.heightPx/(p.height*p.down*v.dpiScale));s.setView(v);}
    bool publishOleClipboard(const Document& subset,const std::string& native,const std::string& xml);
    void touched();
    void beginEmbedded(ole::DocumentObject& object);
    void finishEmbedded();
    void screenshot(const std::string& path,bool chrome=true,bool statusBar=true);
    void exportSelectionSvg();void reactionFile(bool exporting);void chargeTable(ObjectId table=kInvalidObjectId);
    Error copySelectionPng(const std::string* destination=nullptr);
    void probe(const std::string& dir);
    void selftest();
};

// Hover popup for "the structure this caption names has changed". A plain popup
// window (same idea as the tab tooltip in tabs_host.hpp) because the caption is
// canvas content, not a child control.
LRESULT CALLBACK nameLinkTipProc(HWND hwnd,UINT m,WPARAM wp,LPARAM lp){
    if(m==WM_PAINT){
        PAINTSTRUCT ps;HDC dc=BeginPaint(hwnd,&ps);RECT rc;GetClientRect(hwnd,&rc);
        HBRUSH bg=CreateSolidBrush(RGB(254,244,244));FillRect(dc,&rc,bg);DeleteObject(bg);
        FrameRect(dc,&rc,(HBRUSH)GetStockObject(GRAY_BRUSH));
        wchar_t text[512]={};GetWindowTextW(hwnd,text,512);
        SetBkMode(dc,TRANSPARENT);SetTextColor(dc,RGB(176,32,32));
        HGDIOBJ old=SelectObject(dc,GetStockObject(DEFAULT_GUI_FONT));
        RECT inner={7,4,rc.right-7,rc.bottom-4};
        DrawTextW(dc,text,-1,&inner,DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);
        SelectObject(dc,old);EndPaint(hwnd,&ps);return 0;
    }
    if(m==WM_ERASEBKGND)return 1;
    return DefWindowProcW(hwnd,m,wp,lp);
}

bool App::publishOleClipboard(const Document& subset,const std::string& native,const std::string& xml){
    // Another installed/portable build may have replaced this CLSID since this
    // window was opened. A newly copied object must reopen the current editor.
    const bool embeddingAvailable=ole::ensureRegistered(); // Chemical formats do not require COM server registration.
    Session temp;temp.doc=subset;
    temp.renderView.transform.scale=1;temp.renderView.transform.dpiScale=1;
    temp.refresh();
    Box bounds=temp.scene.bounds();
    for(const auto& a:subset.atoms().records())if(a.isAlive())bounds.add(a.position);
    if(bounds.empty()){s.status="选择的内容没有可嵌入的绘图范围";return false;}
    const double himetricPerPoint=2540.0/72.0;
    // Use actual rendered ink, including glyph bearings, with a 2 pt border.
    SIZE extent;extent.cx=LONG((bounds.width()+4)*himetricPerPoint);extent.cy=LONG((bounds.height()+4)*himetricPerPoint);
    if(extent.cx<100)extent.cx=100;if(extent.cy<100)extent.cy=100;
    ole::DocumentObject* object=new ole::DocumentObject();
    if(!embeddingAvailable)object->setFormatMask(4|8|16|32);
    Document embeddedDocument=subset;embeddedDocument.documentExtensions().set("studio.ole.fixed-preview","1");
    std::ostringstream embeddedBytes;integration::saveSafeNative(embeddedDocument,embeddedBytes);
    object->setContents(embeddedBytes.str(),false);
    object->setExtentHimetric(extent);
    UINT dpi=GetDpiForWindow(h);olepreview::previewDpi()=dpi?dpi:96;olepreview::previewMeasurer()=s.measurer.get();
    // Clipboard and reopened servers share the same complete vector renderer.
    object->setPreview([](const std::string& bytes,SIZE size){return olepreview::fromNative(bytes,size);});
    // Structural data belongs in chemical formats, not plain text: Office
    // otherwise prefers the XML source over the OLE/vector representation.
    object->setSerializers(nullptr,[xml]{return xml;},nullptr);
    HRESULT setHr=OleSetClipboard(static_cast<IDataObject*>(object));
    if(FAILED(setHr)){ole::logf("publishOleClipboard OleSetClipboard hr=0x%08lx",(unsigned long)setHr);s.status="无法发布可编辑的 OLE 对象，剪贴板可能正被其他程序占用，请重试";object->Release();return false;}
    // Keep the live IDataObject on the clipboard. A flushed/static clipboard makes
    // Word fall back to its CF_ENHMETAFILE and insert a picture (InlineShape.Type=3),
    // which cannot activate the server. The live object lets Word create a real
    // embedded object and double-click runs our -Embedding server. ChemDraw also
    // only flushes when the app exits or another app takes the clipboard.
    if(g_oleClipboard){g_oleClipboard->Release();g_oleClipboard=nullptr;}
    g_oleClipboard=object;
    ole::logf("publishOleClipboard live set=0x%08lx",(unsigned long)setHr);
    return true;
}
void App::touched(){if(embedded&&oleObject&&s.dirty)oleObject->markDirty();}
ObjectId App::staleNameAt(Vec2 documentPoint){
    const double pad=std::max(1.5,s.view().deviceRadiusToDocument(3));
    for(const auto& entry:s.staleCaptionBounds()){
        if(studioio::inside(entry.second,documentPoint,pad))return entry.first;
    }
    return kInvalidObjectId;
}
std::string App::nameLinkTipAt(Vec2 documentPoint){
    return staleNameAt(documentPoint)==kInvalidObjectId?"":std::string(namelink::staleMessage())+"（右键可重新命名或忽略本次变动）";
}
void App::ignoreNameChange(ObjectId id){
    if(!namelink::stale(s.doc,id))return;
    auto result=s.submit(Command("忽略本次结构变动",kInvalidateAppearance,[id](CommandContext& context){
        auto& doc=context.document;
        auto refs=namelink::linkRefs(doc,id);
        refs.erase(std::remove_if(refs.begin(),refs.end(),[&](ObjectRef ref){return !namelink::aliveRef(doc,ref);}),refs.end());
        if(refs.empty())namelink::clearLink(doc,id);
        else namelink::setLink(doc,id,refs,namelink::structureDigestText(doc,refs));
        return CommandResult::success();
    }),"忽略本次结构变动");
    error(result);
    if(result.ok()){
        hideNameLinkTip();
        nameLinkTipText.clear();
        status="已忽略本次结构变动 · 可撤销";
    }
    invalidate();
}
void App::hideNameLinkTip(){if(nameLinkTip)ShowWindow(nameLinkTip,SW_HIDE);}
void App::updateNameLinkTip(Vec2 documentPoint){
    const std::string tip=nameLinkTipAt(documentPoint);
    if(tip.empty()){if(!nameLinkTipText.empty()){nameLinkTipText.clear();hideNameLinkTip();}return;}
    const std::wstring wide=W(tip);
    if(wide==nameLinkTipText){if(nameLinkTip&&!IsWindowVisible(nameLinkTip))ShowWindow(nameLinkTip,SW_SHOWNOACTIVATE);return;}
    nameLinkTipText=wide;
    if(!nameLinkTip){
        static bool registered=false;
        if(!registered){WNDCLASSW wc={};wc.lpfnWndProc=nameLinkTipProc;wc.hInstance=GetModuleHandleW(nullptr);wc.hCursor=LoadCursorW(nullptr,MAKEINTRESOURCEW(32512));wc.lpszClassName=L"MoleculeStudioNameLinkTip";RegisterClassW(&wc);registered=true;}
        nameLinkTip=studio_i18n::createWindowEx(WS_EX_TOPMOST|WS_EX_TOOLWINDOW,L"MoleculeStudioNameLinkTip",L"",WS_POPUP,0,0,10,10,h,nullptr,GetModuleHandleW(nullptr),nullptr);
    }
    if(!nameLinkTip)return;
    SetWindowTextW(nameLinkTip,wide.c_str());
    HDC dc=GetDC(nameLinkTip);SIZE extent={};HGDIOBJ old=SelectObject(dc,GetStockObject(DEFAULT_GUI_FONT));
    GetTextExtentPoint32W(dc,wide.c_str(),int(wide.size()),&extent);
    SelectObject(dc,old);ReleaseDC(nameLinkTip,dc);
    POINT cursor={};GetCursorPos(&cursor);
    SetWindowPos(nameLinkTip,HWND_TOPMOST,cursor.x+12,cursor.y+22,extent.cx+16,extent.cy+12,SWP_NOACTIVATE|SWP_SHOWWINDOW);
    InvalidateRect(nameLinkTip,nullptr,TRUE);
}
bool App::askPasteFormat(const studioio::DrawingFormat& source,const studioio::DrawingFormat& target,bool* adoptSource){
    // A headless run must never open a modal window it cannot dismiss.
    if(testing||!IsWindow(canvas))return false;
    std::wstring text=L"从外部粘贴的内容带有与当前文档不同的默认格式。\n\n复制源格式："+W(studioio::drawingFormatSummary(source))+L"\n当前文档格式："+W(studioio::drawingFormatSummary(target))+L"\n\n是否采用复制源的格式？\n「是」= 采用复制源格式（默认）\n「否」= 保留当前文档格式";
    int choice=studio_i18n::messageBox(canvas,text.c_str(),L"粘贴格式",MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON1);
    if(choice==IDYES){*adoptSource=true;return true;}
    if(choice==IDNO){*adoptSource=false;return true;}
    return false;
}
void App::beginEmbedded(ole::DocumentObject& object){
    embedded=false;oleObject=&object;
    std::string bytes=object.contents();
    s.cancel();s.whiteCanvas=true;s.doc=Document();drawingSettings.apply(s.doc);s.graphicsWidth=0;s.history.clear();s.selected.clear();s.sourcePath.clear();
    if(!bytes.empty()){
        std::istringstream in(bytes);
        auto e=integration::loadSafeNative(s.doc,in);
        if(!e.ok()&&bytes.compare(0,8,"VjCD0100")==0){
            std::string xml,reason;
            if(cdxbinary::toXml(bytes,xml,reason)){s.doc=Document();e=persistence::readCdxml(xml,s.doc);}
            else e=Error(ErrorCode::ParseError,reason);
        }
        if(!e.ok()&&bytes.find("<CDXML")!=std::string::npos){s.doc=Document();e=persistence::readCdxml(bytes,s.doc);}
        if(!e.ok()){
            oleObject=nullptr;studio_i18n::messageBox(h,W("无法读取嵌入对象，请用生成它的版本打开。\n"+e.message).c_str(),L"MoleculeStudio",MB_OK|MB_ICONWARNING);
            return;
        }
    }
    s.input.bindDocument(s.doc.id());s.refresh();s.fit();s.dirty=false;
    fileName="嵌入对象";status="编辑嵌入对象 · 关闭窗口即写回容器文档";
    if(object.extent().cx<=0){
        Box bounds=studioio::selectionBounds(s);
        if(!bounds.empty()){
            SIZE size;size.cx=LONG((bounds.width()+8)*2540/72);size.cy=LONG((bounds.height()+8)*2540/72);
            object.setExtentHimetric(size);
        }
    }
    // OLE containers may size the server window to the object's small extent.
    // The full ribbon needs a normal editor window; otherwise the canvas is
    // clipped and the document looks read-only. Size and re-fit before showing.
    RECT work={0,0,GetSystemMetrics(SM_CXSCREEN),GetSystemMetrics(SM_CYSCREEN)};
    SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0);
    int ww=std::min(1400,int(work.right-work.left)-80);
    int hh=std::min(900,int(work.bottom-work.top)-80);
    if(ww<900)ww=900; if(hh<620)hh=620;
    int wx=work.left+(int(work.right-work.left)-ww)/2;
    int wy=work.top+(int(work.bottom-work.top)-hh)/2;
    SetWindowPos(h,0,wx,wy,ww,hh,SWP_NOZORDER);
    layout();s.fit();
    ShowWindow(h,SW_SHOW);
    // Some OLE containers restore the server to the object's extent after the
    // first show; force the editor size again once the window is visible.
    SetWindowPos(h,0,wx,wy,ww,hh,SWP_NOZORDER|SWP_FRAMECHANGED);
    layout();s.fit();
    SetForegroundWindow(h);SetFocus(canvas);UpdateWindow(h);invalidate();
    object.setSerializers([this]{std::ostringstream out;integration::saveSafeNative(s.doc,out);return out.str();},
                          [this]{std::string xml;studioio::exportXml(s.doc,&xml);return xml;},
                          [this]{return info.plain;});
    embedded=true;
    if(GetEnvironmentVariableW(L"MOLECULE_STUDIO_OLE_CYCLE_TEST",nullptr,0))SetTimer(h,94,120,nullptr);
}
void App::finishEmbedded(){
    if(textEditor.active)finishText(true);
    if(oleObject){if(!oleObject->requestCloseFromEditor()){status="写回失败，请重试保存；编辑窗口已保留";invalidate();return;}oleObject=nullptr;}
    PostQuitMessage(0);
}
struct StudioOleHost:ole::Host{
    App* app=nullptr;
    void activateDocument(ole::DocumentObject& object)override{App* target=app?app:g_currentApp;if(target)target->beginEmbedded(object);}
    void deactivateDocument()override{App* target=app?app:g_currentApp;if(target&&target->h)ShowWindow(target->h,SW_HIDE);}
    void objectClosed()override{PostQuitMessage(0);}
};
static LRESULT CALLBACK textFieldFrame(HWND box,UINT m,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR){
    if(m==WM_MOUSEMOVE||m==WM_MOUSELEAVE||m==WM_SETFOCUS||m==WM_KILLFOCUS){
        if(m==WM_MOUSEMOVE){TRACKMOUSEEVENT t={sizeof(t),TME_LEAVE,box,0};TrackMouseEvent(&t);}
        InvalidateRect(box,nullptr,FALSE);
    }
    if(m!=WM_PAINT)return DefSubclassProc(box,m,w,l);
    HIGHCONTRASTW hc={sizeof(hc)};
    if(SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof(hc),&hc,0)&&(hc.dwFlags&HCF_HIGHCONTRASTON))return DefSubclassProc(box,m,w,l);
    COMBOBOXINFO cb={};cb.cbSize=sizeof(cb);
    if(!GetComboBoxInfo(box,&cb))return DefSubclassProc(box,m,w,l);
    PAINTSTRUCT ps={};HDC dc=BeginPaint(box,&ps);
    RECT rc;GetClientRect(box,&rc);
    if(cb.hwndItem)ExcludeClipRect(dc,cb.rcItem.left,cb.rcItem.top,cb.rcItem.right,cb.rcItem.bottom);
    {
        Graphics g(dc);float dpi=GetDpiForWindow(box)/96.f;
        g.ScaleTransform(dpi,dpi);g.SetSmoothingMode(SmoothingModeAntiAlias);
        float width=rc.right/dpi,height=rc.bottom/dpi;
        auto& skin=studio_ui::skinColors();
        bool active=GetFocus()==cb.hwndItem||GetFocus()==box||SendMessageW(box,CB_GETDROPPEDSTATE,0,0);
        bool over=studio_ui::pointerOver(box)||studio_ui::pointerOver(cb.hwndItem);
        SolidBrush bg(skin.frame);g.FillRectangle(&bg,0.f,0.f,width,height);
        GraphicsPath path;studio_ui::roundPath(path,RectF(.8f,.8f,width-1.6f,height-1.6f),5);
        SolidBrush face(Color::White);g.FillPath(&face,&path);
        Pen edge(active||over?skin.accent:skin.border,active?1.6f:1.f);g.DrawPath(&edge,&path);
        float cx=(cb.rcButton.left+cb.rcButton.right)*.5f/dpi,cy=height*.5f;
        Pen arrow(active||over?skin.strong:studio_ui::muted(),1.5f);
        g.DrawLine(&arrow,cx-3,cy-1,cx,cy+2);g.DrawLine(&arrow,cx,cy+2,cx+3,cy-1);
    }
    EndPaint(box,&ps);return 0;
}
LRESULT CALLBACK fontEntryProc(HWND h,UINT m,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR data){
    if(m==WM_SETFOCUS||m==WM_KILLFOCUS||m==WM_MOUSELEAVE||m==WM_MOUSEMOVE){
        if(m==WM_MOUSEMOVE){TRACKMOUSEEVENT t={sizeof(t),TME_LEAVE,h,0};TrackMouseEvent(&t);}
        InvalidateRect(GetParent(h),nullptr,FALSE);
    }
    auto a=(App*)data;if(m==WM_KEYDOWN&&(w==VK_RETURN||w==VK_ESCAPE)){if(w==VK_RETURN)a->styleFromBox(GetParent(h),false);SetFocus(a->textEditor.active?a->edit:a->canvas);return 0;}return DefSubclassProc(h,m,w,l);}
#include "hydrogen_cycle.hpp"
#include "app_actions.hpp"
#include "arrange_actions.hpp"
#include "align_check.hpp"
#include "radical_actions.hpp"
#include "chemistry_actions.hpp"
#include "conformer3d.hpp"
#include "editor_hotkeys.hpp"
#include "extra_actions.hpp"
#include "canvas_guides.hpp"
#include "ai_query_tools.hpp"
#include "vector_fill.hpp"
#include "trace_image.hpp"
#include "ai_actions.hpp"
#include "ocsr_review_edit.hpp"
static void styleOcsr(Session& source,const Session& canvas);
static void initializeReviewEditor(App& app,HWND parent);

#include "ocsr_dialog.hpp"
#include "table_actions.hpp"
#include "ring_library_ui.hpp"
#include "ring_library_actions.hpp"
#include "calculator_dialog.hpp"
#include "phenalene_actions.hpp"
#include "structure_perspective_ui.hpp"
#include "selection_transform.hpp"
#include "text_preview.hpp"
#include "marquee_preview.hpp"
#include "hover_preview.hpp"
#include "move_checks.hpp"
#include "interop_ring_checks.hpp"
#include "presentation_actions.hpp"
#include "bio_actions.hpp"
#include "reagent_library.hpp"
#include "drug_library.hpp"
#include "custom_templates.hpp"
#include "projection_actions.hpp"
#include "arrow_bend_capture.hpp"
#include "shared_template_search.hpp"
#include "workspace_search.hpp"
#include "tlc_actions.hpp"
#include "brush_workspace.hpp"
#include "database_workspace.hpp"
#include "tabs_host.hpp"
#include "nmr_tab.hpp"
void App::showOcsr(){
    if(!ocsrRuntimeAvailable()){status="未安装图片转结构组件（缺少本地识别脚本）";invalidate();return;}
    if(textEditor.active&&!finishText(true))return;
    ocsr::Dialog::show(h,[this](const std::string& cdxml,const std::string& record,std::wstring& error){return insertOcsrStructure(cdxml,record,error);},[this](const std::string& cdxml,std::wstring& error){return copyOcsrStructure(cdxml,error);},[this](Session& preview){styleOcsr(preview,s);});
}
void App::showOcsrDemo(){
    wchar_t pdf[32768]={};
    if(!GetEnvironmentVariableW(L"MOLECULE_STUDIO_OCSR_DEMO_PDF",pdf,32768)||!pdf[0])return;
    wchar_t text[128]={};
    int page=6;
    if(GetEnvironmentVariableW(L"MOLECULE_STUDIO_OCSR_DEMO_PAGE",text,128))page=std::max(1,_wtoi(text));
    int cropX=0,cropY=0,cropW=0,cropH=0;
    if(GetEnvironmentVariableW(L"MOLECULE_STUDIO_OCSR_DEMO_CROP",text,128))swscanf(text,L"%d,%d,%d,%d",&cropX,&cropY,&cropW,&cropH);
    if(cropW<=0||cropH<=0)return;
    bool doInsert=GetEnvironmentVariableW(L"MOLECULE_STUDIO_OCSR_DEMO_INSERT",text,128)!=0;
    ocsr::Dialog::showDemo(h,[this](const std::string& cdxml,const std::string& record,std::wstring& error){
        return insertOcsrStructure(cdxml,record,error);
    },pdf,page,cropX,cropY,cropW,cropH,doInsert,[this](Session& preview){styleOcsr(preview,s);});
}

// Recognition coordinates are in image units. Apply one uniform scale so ring
// geometry/stereobonds survive, then use the active canvas drawing style.
static void styleOcsr(Session& source,const Session& canvas){
    // Reviewed output is already styled. Preserve the edited geometry and
    // appearance even if the main canvas defaults changed while it was open.
    if(source.doc.documentExtensions().findValue("pst.attr.MoleculeStudioOcsrReviewed"))return;
    if(source.doc.documentExtensions().findValue("pst.attr.MoleculeStudioOcsrSourceStyle"))return;
    std::vector<double> lengths;
    for(const auto& b:source.doc.bonds().records())if(b.isAlive()){
        auto a=source.doc.atoms().alive(b.beginAtom),z=source.doc.atoms().alive(b.endAtom);
        if(a&&z){double n=core::length(z->position-a->position);if(n>1e-6)lengths.push_back(n);}
    }
    double factor=1;
    if(!lengths.empty()){std::sort(lengths.begin(),lengths.end());factor=canvas.doc.defaultBondLength()/lengths[lengths.size()/2];}
    Box box;for(const auto& a:source.doc.atoms().records())if(a.isAlive())box.add(a.position);
    Vec2 center=box.empty()?Vec2():(box.min+box.max)*.5;
    source.doc.setDefaultBondLength(canvas.doc.defaultBondLength());
    double width=canvas.graphicsWidth>0?canvas.graphicsWidth:canvas.doc.defaultLineWidth();
    source.doc.setDefaultLineWidth(width);source.doc.setDefaultFont(canvas.doc.defaultFont());source.doc.setDefaultTextSize(canvas.doc.defaultTextSize());
    for(auto key:{"LabelSize","LabelFont","BoldWidth","HashSpacing","BondSpacing","MarginWidth"}){
        auto name=std::string("studio.style.")+key;source.doc.documentExtensions().erase(name);
        if(auto value=canvas.doc.documentExtensions().findValue(name))source.doc.documentExtensions().set(name,*value);
    }
    for(const auto& a:source.doc.atoms().records())if(a.isAlive()){
        source.doc.setAtomPosition(a.id,center+(a.position-center)*factor);
        auto ref=ObjectRef(ObjectKind::Atom,a.id);auto& ext=source.doc.extensions(ref);
        ext.erase("studio.label.offset");ext.erase("studio.label.text");ext.erase("studio.atom.source.xy");ext.erase("studio.atom.runs");
        studio::graphic_style::apply(source.doc,ref,width,canvas.graphicsColor,false,true);
    }
    for(const auto& b:source.doc.bonds().records())if(b.isAlive())studio::graphic_style::apply(source.doc,ObjectRef(ObjectKind::Bond,b.id),width,canvas.graphicsColor,true,true);
    source.graphicsWidth=canvas.graphicsWidth;source.graphicsColor=canvas.graphicsColor;
    source.doc.documentExtensions().set("pst.attr.MoleculeStudioOcsrReviewed","1");
}

bool App::insertOcsrStructure(const std::string& cdxmlPath,const std::string& recordPath,std::wstring& error){
    (void)recordPath;
    FILE* resultFile=_wfopen(W(cdxmlPath).c_str(),L"rb");
    if(!resultFile){error=L"找不到识别结果 CDXML 文件";return false;}
    std::string cdxml;
    if(fseek(resultFile,0,SEEK_END)==0){long size=ftell(resultFile);if(size>0&&size<4*1024*1024){cdxml.resize(size_t(size));rewind(resultFile);if(fread(&cdxml[0],1,size_t(size),resultFile)!=size_t(size))cdxml.clear();}}
    fclose(resultFile);
    if(cdxml.empty()){error=L"识别结果文件为空或过大";return false;}
    if(cdxml.find("<CDXML")==std::string::npos){error=L"识别结果文件不是有效的 CDXML";return false;}
    Session preview;
    auto imported=persistence::readCdxml(cdxml,preview.doc);
    if(!imported.ok()){error=L"识别结果无法导入："+W(imported.message);return false;}
    bool reviewed=preview.doc.documentExtensions().findValue("pst.attr.MoleculeStudioOcsrReviewed")!=nullptr;
    if(preview.doc.atoms().size()==0&&!reviewed){error=L"识别结果没有原子，未插入";return false;}
    if(preview.doc.atoms().size()>400){error=L"识别结果超过 400 个原子，超出画布上限";return false;}
    if(!reviewed&&(preview.doc.texts().size()||preview.doc.arrows().size()||preview.doc.paths().size()||
       preview.doc.symbols().size()||preview.doc.bioShapes().size()||preview.doc.orbitals().size()||
       preview.doc.tables().size()||preview.doc.brackets().size())){
        error=L"识别结果含有非分子对象，已拒绝插入";return false;
    }
    styleOcsr(preview,s);
    auto styled=std::make_shared<Session>();styled->doc=preview.doc;
    auto inserted=std::make_shared<std::vector<ObjectRef>>();
    Vec2 center=s.view().center;
    auto submitted=s.submit(Command("插入文献识别结构",kInvalidateStructure|kInvalidateGeometry,[styled,center,inserted](CommandContext& c){
        Session source;source.doc=styled->doc;
        Box bounds;
        for(const auto& atom:source.doc.atoms().records())if(atom.isAlive())bounds.add(atom.position);
        if(bounds.empty()){source.refresh();bounds=source.scene.bounds();}
        if(bounds.empty())return CommandResult::fail(ErrorCode::InvalidArgument,"审核画布为空");
        Vec2 middle=(bounds.min+bounds.max)*.5;
        for(const auto& atom:source.doc.atoms().records())if(atom.isAlive())source.doc.setAtomPosition(atom.id,center+(atom.position-middle));
        auto appended=studioio::append(source.doc,c.document,source.all(),Vec2(),inserted.get());
        if(!appended.ok())return CommandResult::fail(appended.code,appended.message);
        return CommandResult::success();
    }),"插入文献识别结构");
    if(!submitted.ok()){error=L"插入失败（文档未改变）："+W(submitted.message);return false;}
    s.selected=*inserted;
    s.dirty=true;
    s.refresh();
    invalidate();
    status="已插入文献识别结构 · 可编辑 · Ctrl+Z 撤销";
    return true;
}
void App::initializeTextControls(){fontBox=studio_i18n::createWindowEx(0,L"COMBOBOX",L"",WS_CHILD|WS_VISIBLE|CBS_DROPDOWN|WS_VSCROLL,0,0,100,240,h,(HMENU)401,GetModuleHandleW(0),0);sizeBox=studio_i18n::createWindowEx(0,L"COMBOBOX",L"",WS_CHILD|WS_VISIBLE|CBS_DROPDOWN|WS_VSCROLL,0,0,60,240,h,(HMENU)402,GetModuleHandleW(0),0);colorBox=CreateWindowExW(0,L"BUTTON",studio_i18n::tr(L"文字颜色").c_str(),WS_CHILD|WS_TABSTOP|BS_OWNERDRAW,0,0,0,0,h,(HMENU)403,GetModuleHandleW(0),0);studio_ui::trackButton(colorBox);studio_i18n::protect(fontBox);textUiFont=CreateFontW(-int(13*scale),0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Microsoft YaHei UI");SendMessageW(colorBox,WM_SETFONT,(WPARAM)textUiFont,TRUE);for(HWND box:{fontBox,sizeBox}){studio_i18n::sendMessage(box,WM_SETFONT,(WPARAM)textUiFont,TRUE);COMBOBOXINFO cb={};cb.cbSize=sizeof(cb);GetComboBoxInfo(box,&cb);SetWindowSubclass(cb.hwndItem,fontEntryProc,1,(DWORD_PTR)this);
    SetWindowSubclass(box,textFieldFrame,2,0);
    SendMessageW(cb.hwndItem,EM_SETMARGINS,EC_LEFTMARGIN,MAKELPARAM(int(5*scale),0));
    SendMessageW(box,CB_SETITEMHEIGHT,0,int(24*scale));}for(auto f:{L"Arial",L"Times New Roman",L"Calibri",L"Courier New",L"Microsoft YaHei",L"Symbol"})studio_i18n::sendMessage(fontBox,CB_ADDSTRING,0,(LPARAM)f);for(auto n:{L"8",L"9",L"10",L"11",L"12",L"14",L"16",L"18",L"20",L"24",L"28",L"32",L"36",L"48",L"72"})studio_i18n::sendMessage(sizeBox,CB_ADDSTRING,0,(LPARAM)n);syncTextControls();}
void App::showImageToStructure(){
    if(!ocsrRuntimeAvailable()){status="未安装图片转结构组件（缺少本地识别脚本）";invalidate();return;}
    if(textEditor.active&&!finishText(true))return;
    wchar_t file[32768]={};
    // Acceptance hook: the picker is modal, so headless verification can name
    // the image directly (same idea as MOLECULE_STUDIO_OCSR_DEMO).
    if(GetEnvironmentVariableW(L"MOLECULE_STUDIO_IMAGE_DEMO",file,32768)&&file[0]){openImageToStructure(file);return;}
    // Open the workspace first so clipboard import does not require a file.
    openImageToStructure(L"");
}
void App::openImageToStructure(const std::wstring& imagePath){
    if(!ocsrRuntimeAvailable()){status="未安装图片转结构组件（缺少本地识别脚本）";invalidate();return;}
    ocsr::Dialog::showImage(h,[this](const std::string& cdxml,const std::string& record,std::wstring& error){
        return insertOcsrStructure(cdxml,record,error);
    },[this](const std::string& cdxml,std::wstring& error){
        return copyOcsrStructure(cdxml,error);
    },imagePath,[this](Session& preview){styleOcsr(preview,s);});
}
bool App::copyOcsrStructure(const std::string& cdxmlPath,std::wstring& error){
    FILE* resultFile=_wfopen(W(cdxmlPath).c_str(),L"rb");
    if(!resultFile){error=L"找不到识别结果 CDXML 文件";return false;}
    std::string cdxml;
    if(fseek(resultFile,0,SEEK_END)==0){long size=ftell(resultFile);if(size>0&&size<4*1024*1024){cdxml.resize(size_t(size));rewind(resultFile);if(fread(&cdxml[0],1,size_t(size),resultFile)!=size_t(size))cdxml.clear();}}
    fclose(resultFile);
    if(cdxml.empty()){error=L"识别结果文件为空或过大";return false;}
    if(cdxml.find("<CDXML")==std::string::npos){error=L"识别结果文件不是有效的 CDXML";return false;}
    Session temp;
    auto imported=persistence::readCdxml(cdxml,temp.doc);
    if(!imported.ok()){error=L"识别结果无法导入："+W(imported.message);return false;}
    styleOcsr(temp,s);
    if((cdxml=persistence::writeCdxmlToString(temp.doc)).empty()){error=L"无法应用画布样式";return false;}
    temp.refresh();
    temp.selected=temp.all();
    if(temp.selected.empty()){error=L"识别结果没有可复制的对象";return false;}
    auto copied=studioio::copy(temp,h,false);
    if(!copied.ok()){error=W(copied.message);return false;}
    // studioio::copy publishes the EMF/OLE payload (identical to the editor's own
    // copy) but deliberately omits plain text so Office prefers the vector form.
    // The 复制结构 button promises "paste anywhere", so add the CDXML text too.
    int wideLength=MultiByteToWideChar(CP_UTF8,0,cdxml.c_str(),-1,0,0);
    if(wideLength>0){
        std::wstring wide(size_t(wideLength),L'\0');
        MultiByteToWideChar(CP_UTF8,0,cdxml.c_str(),-1,&wide[0],wideLength);
        if(OpenClipboard(h)){
            HGLOBAL payload=GlobalAlloc(GMEM_MOVEABLE|GMEM_ZEROINIT,wide.size()*sizeof(wchar_t));
            if(payload){
                void* locked=GlobalLock(payload);
                if(locked){memcpy(locked,wide.c_str(),wide.size()*sizeof(wchar_t));GlobalUnlock(payload);if(!SetClipboardData(CF_UNICODETEXT,payload))GlobalFree(payload);}
                else GlobalFree(payload);
            }
            CloseClipboard();
        }
    }
    status="已复制结构 · 可直接粘贴到 ChemDraw / Word / PowerPoint";
    invalidate();
    return true;
}
void App::placePartialCharge(Vec2 point){
    const int charge=partialChargePlacement;
    partialChargePlacement=0;
    if(!charge)return;
    ObjectId id=kInvalidObjectId;
    const auto result=s.submit(Command("插入部分电荷标注",kInvalidateAppearance|kInvalidateGeometry|kInvalidateStructure,
        [charge,point,&id](CommandContext& context){
            return partialCharge(context.document,charge,point,id);
        }),"插入部分电荷标注");
    error(result);
    if(result.ok()){
        s.activateCommand("chooseSelectionTool_Marquee");
        s.selected={ObjectRef(ObjectKind::Text,id)};
    }
    updateCanvasCursor();
    invalidate();
}
void App::virtualBondGesture(PointerPhase phase,Vec2 point){
    auto capture=[&](ObjectId id){
        const ObjectRef ref(ObjectKind::Atom,id);
        s.ghost.add(studio_capture::previewMarker(ref,s.captureMarker(ref)));
    };
    s.input.unwind("virtual-bond-preview");
    if(phase==PointerPhase::Down){
        virtualBondOrigin=s.nearestAtom(point,std::max(12.,s.snapRadiusDevice()));
        if(virtualBondOrigin==kInvalidObjectId){status="请从已有原子开始画待成键。";invalidate();return;}
        down=true;SetCapture(canvas);
    }
    if(virtualBondOrigin==kInvalidObjectId){
        s.ghost.clear();
        if(phase==PointerPhase::Move){
            const auto hover=s.nearestAtom(point,std::max(12.,s.snapRadiusDevice()));
            if(hover!=kInvalidObjectId)capture(hover);
        }
        invalidate();return;
    }
    const auto* atom=s.doc.atoms().alive(virtualBondOrigin);
    if(!atom){virtualBondOrigin=kInvalidObjectId;down=false;ReleaseCapture();return;}
    const auto target=s.nearestAtom(point,std::max(12.,s.snapRadiusDevice()));
    const Vec2 end=target!=kInvalidObjectId?s.doc.atoms().alive(target)->position:point;
    s.ghost.clear();
    PreviewItem line;line.primitive=PreviewPrimitive::Polyline;line.points={atom->position,end};
    line.style.colorRGBA=virtual_bonds::color;line.style.width=s.doc.defaultLineWidth();line.style.dash=uint8_t(core::DashStyle::Dashed);
    s.ghost.add(line);
    capture(virtualBondOrigin);
    if(target!=kInvalidObjectId&&target!=virtualBondOrigin)capture(target);
    if(phase==PointerPhase::Up){
        const auto origin=virtualBondOrigin;
        virtualBondOrigin=kInvalidObjectId;down=false;ReleaseCapture();s.ghost.clear();
        if(target==kInvalidObjectId||target==origin){status="待成键的两端需要捕捉两个不同原子。";invalidate();return;}
        ObjectId id=kInvalidObjectId;
        const auto result=s.submit(Command("插入待成键",kInvalidateStructure|kInvalidateGeometry|kInvalidateAppearance,
            [origin,target,&id](CommandContext& context){
                auto e=virtual_bonds::add(context.document,origin,target,&id);
                return e.ok()?CommandResult::success():CommandResult::fail(e.code,e.message);
            }),"插入待成键");
        error(result);if(result.ok())s.selected={ObjectRef(ObjectKind::Arrow,id)};
    }
    updateInfo();invalidate();
}
void App::placeEquivalence(Vec2 point){
    equivalencePlacement=false;
    ObjectId id=kInvalidObjectId;
    const double width=s.graphicsWidth;
    const uint32_t color=s.graphicsColor;
    const auto result=s.submit(Command("插入等同符号",kInvalidateStructure|kInvalidateGeometry|kInvalidateAppearance,
        [point,width,color,&id](CommandContext& context){
            return equivalence(context.document,point,width,color,id);
        }),"插入等同符号");
    error(result);
    if(result.ok()){
        s.activateCommand("chooseSelectionTool_Marquee");
        s.selected={ObjectRef(ObjectKind::Group,id)};
    }
    updateInfo();updateCanvasCursor();invalidate();
}
void App::execute(const Button& b){
    if(b.cmd=="@pageBrushOptions"){
        auto args=L"--settings \""+pagebrush::settingsFile()+L"\"";
        ShellExecuteW(h,L"open",apppaths::assetFile(L"BrushWorkspace.exe").c_str(),args.c_str(),nullptr,SW_SHOWNORMAL);
        return;
    }
    if(b.cmd=="@paintBrush"||b.cmd=="@paintGradient"){
        if(textEditor.active&&!finishText(true))return;
        execute(Button("","选择","select","chooseSelectionTool_Marquee"));
        s.selected.clear();pageBrush.active=true;pageBrush.lasso=b.cmd=="@paintGradient";SetFocus(canvas);
        status=pageBrush.lasso?"套索渐变 · 在页面上圈出区域，松开填充，Esc 选择":"画笔 · 在页面上拖动绘画，Esc 切换选择";
        invalidate();return;
    }
    if(pageBrush.active){pageBrush.active=pageBrush.drag=false;pageBrush.points.clear();if(GetCapture()==canvas)ReleaseCapture();}
    if(b.cmd=="@convertName"){
        bool fromStructure=textEditor.active&&textEditor.atom!=kInvalidObjectId;
        if(!textEditor.active){
            for(const auto& ref:studioio::expanded(s.doc,s.selected))
                if(ref.kind==ObjectKind::Atom||ref.kind==ObjectKind::Bond){fromStructure=true;break;}
        }
        execute(fromStructure?Button("","结构转命名","","@structureToName"):Button("","命名转结构","","@nameToStructure"));
        return;
    }
    firstSheetPreview=false;
    if(!textEditor.active&&b.cmd=="@delete")if(auto nodes=curveNodes()){nodes->remove(s);invalidate();return;}
    if(!textEditor.active&&(b.cmd=="@delete"||b.cmd=="@cut"||b.cmd=="chooseEdittingTool_Eraser")&&guardLockedDelete(s.selected))return;
    if(!textEditor.active&&(b.cmd=="@nudge"||b.cmd=="@rotateStep"||b.cmd=="@rotateDialog"||b.cmd=="@scaleDialog"||
       b.cmd=="@rotate"||b.cmd=="@flip"||b.cmd=="@align"||b.cmd=="@distribute")&&lockedTargets(s.selected,true)){
        lockedMoveFeedback();return;
    }
    if(b.cmd=="@lockSelection"||b.cmd=="@unlockSelection"){
        auto objects=studioio::expanded(s.doc,s.selected);
        // Bonds retain the established endpoint-lock semantics. Lock table
        // captions as well: cell editing addresses the text record directly.
        auto members=objects;
        for(auto ref:members){
            if(ref.kind==ObjectKind::Bond)objects.erase(ref);
            if(ref.kind==ObjectKind::Table)if(auto table=s.doc.tables().alive(ref.id))
                for(auto id:table->cells)if(s.doc.texts().alive(id))objects.insert({ObjectKind::Text,id});
        }
        if(objects.empty()){status="请先选择要锁定或解锁的对象";invalidate();return;}
        bool lock=b.cmd=="@lockSelection";auto label=lock?"锁定":"解锁";
        error(s.submit(Command(label,kInvalidateSemantics,[objects,lock](CommandContext& c){
            for(auto ref:objects){c.document.noteTouchedExtensions(ref,false);auto& bag=c.document.extensions(ref);
                if(lock)bag.set("pst.attr.MoleculeStudioLocked","yes");else bag.erase("pst.attr.MoleculeStudioLocked");}
            return CommandResult::success();}),label));invalidate();return;
    }
    if(modelPanel.hwnd&&b.cmd.compare(0,6,"choose")==0){modelPanel.interaction=b.cmd=="chooseSelectionTool_Marquee"?"modelBox":"modelDraw";modelPanel.measuredAtoms.clear();if(modelPanel.editor)DestroyWindow(modelPanel.editor);}
    if(b.cmd=="@perspective"||b.cmd=="@allene"||b.cmd.compare(0,6,"choose")==0)checkEdited3D();
    allenePlacing=false;
    if(b.cmd.compare(0,6,"choose")==0||b.cmd=="@new"||b.cmd=="@open"){elements.active=0;elements.refresh();}
    if(virtualBondTool){virtualBondTool=false;virtualBondOrigin=kInvalidObjectId;down=false;if(GetCapture()==canvas)ReleaseCapture();s.ghost.clear();}
    partialChargePlacement=0;
    equivalencePlacement=false;
    if(b.cmd=="@insetDash"){
        std::set<ObjectId> atoms,selectedEdges;
        std::vector<ObjectRef> pending=s.selected;
        std::set<ObjectId> groups;
        while(!pending.empty()){
            auto ref=pending.back();pending.pop_back();
            if(ref.kind==ObjectKind::Atom)atoms.insert(ref.id);
            if(ref.kind==ObjectKind::Bond)selectedEdges.insert(ref.id);
            if(ref.kind==ObjectKind::Group&&groups.insert(ref.id).second){
                if(auto group=s.doc.groups().alive(ref.id))pending.insert(pending.end(),group->members.begin(),group->members.end());
            }
        }
        // Atom selections imply the bonds between them. A bond selection alone
        // never extends into its neighbours.
        for(auto id:atoms)for(auto edge:s.doc.incidentBonds(id)){
            auto b=s.doc.bonds().alive(edge);
            if(atoms.count(b->beginAtom)&&atoms.count(b->endAtom))selectedEdges.insert(edge);
        }
        if(selectedEdges.empty()){status="请选择需要加虚线的键，或选中相连的原子";invalidate();return;}
        const char* key="pst.attr.MoleculeStudioInsetDash";
        std::map<ObjectId,std::string> sides;
        bool remove=true;
        auto cross=[](Vec2 a,Vec2 b){return a.x*b.y-a.y*b.x;};
        for(auto edge:selectedEdges){
            auto b=s.doc.bonds().alive(edge);
            if(!b||b->display!=BondDisplay::Normal||(b->order!=BondOrder::Single&&b->order!=BondOrder::Double&&b->order!=BondOrder::Aromatic)||b->stereo==BondStereo::Either)continue;
            auto pos=[&](ObjectId id){return s.doc.atoms().alive(id)->position;};
            Vec2 start=pos(b->beginAtom),axis=pos(b->endAtom)-start;
            // Find the smallest ring through this bond. Its winding determines
            // the inset side even when only a single ring edge was selected.
            std::vector<ObjectId> queue{b->endAtom};
            std::map<ObjectId,ObjectId> parent{{b->endAtom,kInvalidObjectId}};
            for(size_t k=0;k<queue.size()&&!parent.count(b->beginAtom);++k){
                auto at=queue[k];
                for(auto other:s.doc.incidentBonds(at)){
                    if(other==edge)continue;
                    auto n=s.doc.bonds().alive(other);
                    auto next=n->beginAtom==at?n->endAtom:n->beginAtom;
                    if(parent.emplace(next,at).second)queue.push_back(next);
                }
            }
            double side=0;
            if(parent.count(b->beginAtom)){
                for(auto at=b->beginAtom;at!=b->endAtom;at=parent.at(at))
                    side+=cross(pos(parent.at(at))-start,pos(at)-start);
            }else{
                // Bend the inset toward the adjoining selected allylic bond.
                for(auto end:{b->beginAtom,b->endAtom})for(auto other:s.doc.incidentBonds(end)){
                    if(other==edge||!selectedEdges.count(other))continue;
                    auto n=s.doc.bonds().alive(other);
                    side+=cross(axis,pos(n->beginAtom==end?n->endAtom:n->beginAtom)-start);
                }
            }
            sides[edge]=(std::abs(side)<1e-8&&b->order==BondOrder::Double)?"double":side<0?"-1":"1";
            if(!s.doc.extensions(ObjectRef(ObjectKind::Bond,edge)).findValue(key))remove=false;
        }
        if(sides.empty()){status="请选择普通单键、双键或芳香键";invalidate();return;}
        error(s.submit(Command("离域虚线",kInvalidateAppearance|kInvalidateGeometry,[sides,remove,key](CommandContext& c){
            for(auto entry:sides){auto& bag=c.document.extensions(ObjectRef(ObjectKind::Bond,entry.first));if(remove)bag.erase(key);else bag.set(key,entry.second);c.document.noteTouchedExtensions(ObjectRef(ObjectKind::Bond,entry.first),false);}
            return CommandResult::success();}),"离域虚线"));invalidate();return;
    }
    if(b.cmd=="@collapseRepeat"){collapseRepeat();return;}
    if(b.cmd=="@expandGroups"){expandGroups();return;}if(b.cmd=="@collapseGroups"){collapseGroups();return;}if(b.cmd=="@customGroups"){showCustomGroups();return;}
    expandPending=false;
    ringBrush=false;
    if(patternPlacing&&b.cmd!="@shapeFill")cancelPatternPlacement();
    if(ringPlacing)cancelRingPlacement();
    if(bioPlacing)cancelBioPlacement();
    if(phenalenePlacing)cancelPhenalenePlacement();
    radicalPlacing=false;
    cancelSelectionTransform();
    if(!b.cmd.empty()&&b.cmd[0]!='@')perspectiveTool=false;
    if(tableDragPending)cancelTableDrag();
    if(b.cmd=="@branchDirection"){
        if(textEditor.active&&!finishText(true))return;
        auto expanded=studioio::expanded(s.doc,s.selected);std::vector<ObjectRef> refs(expanded.begin(),expanded.end());studio::branch_direction::Plan plan;
        auto result=studio::branch_direction::resolve(s.doc,refs,&plan);
        if(result.ok())result=s.submit(studio::branch_direction::command(plan),"换向");
        status=result.ok()?(plan.alkene==kInvalidObjectId?"已将支链换到连接键另一侧 · 可撤销":
            "已沿碳碳双键翻转所选一侧 · 可撤销"):result.message;updateInfo();updateCanvasCursor();invalidate();return;
    }
    if(b.cmd=="@copyPng"){
        if(s.selected.empty()){status="请先选择要复制的结构";invalidate();return;}
        auto copyError=copySelectionPng();status=copyError.ok()?s.status:copyError.message;
        if(copyError.ok())showCopyNotice();
        invalidate();return;
    }
    if(b.cmd.compare(0,7,"@table:")==0){tableCommand(b.cmd.substr(7));return;}
    if(b.cmd=="@tab"){switchTab(b.arg);return;}
    if(b.cmd=="@ribbonSize"){ribbonCompact=!ribbonCompact;ribbonVisible=true;if(!ribbonPinned&&h)SetTimer(h,kRibbonAutoHideTimer,80,nullptr);saveRibbon();layout();invalidate();return;}
    if(b.cmd=="@ribbonPin"){ribbonPinned=!ribbonPinned;ribbonVisible=ribbonPinned;ribbonAutoSuppressed=!ribbonPinned;if(h)KillTimer(h,kRibbonAutoHideTimer);saveRibbon();status=ribbonPinned?"工具栏已锁定":"工具栏已自动隐藏 · 移至顶部展开，移出自动收起";layout();invalidate();return;}
    if(b.cmd.compare(0,4,"@db:")==0){
        const std::string op=b.cmd.substr(4);
        std::string payload;
        if(op=="searchReagent"||op=="searchReaction"||op=="captureReaction"||op=="captureReagent"){
            std::ostringstream xml;
            if(!s.selected.empty()){
                Session subset;
                auto refs=studioio::expanded(s.doc,s.selected);
                std::vector<ObjectRef> vec(refs.begin(),refs.end());
                if(studioio::append(s.doc,subset.doc,vec,Vec2(),nullptr).ok())persistence::writeCdxml(subset.doc,xml);
            }else{
                persistence::writeCdxml(s.doc,xml);
            }
            payload=xml.str();
        }
        std::wstring tab=L"reagents",act=L"open";
        if(op=="searchReagent"){tab=L"reagents";act=L"search_reagent";}
        else if(op=="captureReagent"){tab=L"reagents";act=L"capture_reagent";}
        else if(op=="uhfAudit"){tab=L"reagents";act=L"uhf_audit";}
        else if(op=="reactions"){tab=L"reactions";act=L"open";}
        else if(op=="captureReaction"){tab=L"reactions";act=L"capture_reaction";}
        else if(op=="searchReaction"){tab=L"reactions";act=L"search_reaction";}
        else if(op=="share"){tab=L"reagents";act=L"share";}
        if(databaseworkspace::launch(h,tab,act,payload)&&h)SetTimer(h,0x4DB5,250,nullptr);
        return;
    }
    if(b.cmd=="@ai"||b.cmd=="@aiSettings"||b.cmd=="@aiExample"){showAI(b.cmd=="@aiExample"?"绘制一个青蒿素":"",b.cmd=="@aiSettings");return;}
    if(b.cmd=="@ocsr"){showOcsr();return;}
    if(b.cmd=="@imageToStructure"){showImageToStructure();return;}
    if(b.cmd=="@windowMin"){ShowWindow(GetAncestor(h,GA_ROOT),SW_MINIMIZE);return;}
    if(b.cmd=="@windowMax"){HWND root=GetAncestor(h,GA_ROOT);ShowWindow(root,IsZoomed(root)?SW_RESTORE:SW_MAXIMIZE);return;}
    if(b.cmd=="@windowClose"){PostMessageW(GetAncestor(h,GA_ROOT),WM_CLOSE,0,0);return;}
    if(b.cmd=="@importCustomTemplate"||b.cmd=="@exportCustomTemplate"){transferCustomTemplate(b.cmd=="@importCustomTemplate");return;}
    if(b.cmd=="@addCustomTemplate"){addCustomTemplate();return;}
    if(b.cmd=="@customTemplates"){customTemplateMenu();return;}
    if(b.cmd=="@sugarProjection"){sugarProjectionMenu();return;}if(b.cmd=="@projection"){projectionMenu(b.arg);return;}
    if(b.cmd=="@bioComponents"){bioMenu();return;}
    if(b.cmd=="@drugLibrary"){drugMenu();return;}
    if(b.cmd=="@favoriteTemplates"){bioMenu(true);return;}
    if(b.cmd=="@haworthProjection"){haworthProjectionMenu();return;}
    if(b.cmd=="@shapes"){if(textEditor.active)finishText(true);shapeMenu();return;}
    if(b.cmd=="@traceImage"){traceMenu();return;}
    if(b.cmd=="@gradient"||b.cmd=="@ringFill"){vectorFill(b.cmd=="@ringFill");return;}
    if(b.cmd=="@shapeFill"){shapeFillMenu();return;}
    if(b.cmd=="@graphicsWidth"||b.cmd=="@graphicsColor"){if(textEditor.active&&b.cmd=="@graphicsWidth")finishText(true);graphicsStyleMenu(b.cmd=="@graphicsWidth");invalidate();return;}
    if(b.cmd=="@tlcMenu"){tlcMenu();return;}
    if(b.cmd=="@autoTextLayout"){
        if(!chemcompletion::saveFormulaLayout(!chemcompletion::formulaLayout()))status="无法保存自动文字排版设置。";
        else status=chemcompletion::formulaLayout()?"自动文字排版已开启":"自动文字排版已关闭";
        invalidate();return;
    }
    if(b.cmd=="@mechanismRadical"){if(textEditor.active&&!finishText(true))return;applyMechanismElectronState(2);return;}
    if(b.cmd=="@mechanismPositive"||b.cmd=="@mechanismNegative"||b.cmd=="@mechanismLonePair"){if(textEditor.active&&!finishText(true))return;applyMechanismElectronState(b.cmd=="@mechanismPositive"?1:b.cmd=="@mechanismNegative"?-1:0,b.arg!=0);return;}
    if(b.cmd=="@mechanismFishhook"){if(textEditor.active&&!finishText(true))return;chooseArrowPreset(57);status="机理鱼钩箭头：单电子转移；从电子来源拖到目标。";invalidate();return;}
    if(b.cmd=="@mechanism"){if(textEditor.active)finishText(true);chooseArrowPreset(49);status="机理箭头：从电子来源拖到目标，自动选择路径；Alt 自由绘制。";invalidate();return;}
    if(b.cmd=="@mechanismBase"||b.cmd=="@mechanismNu"){if(textEditor.active&&!finishText(true))return;insertMechanismRole(b.cmd=="@mechanismBase");return;}
    if(b.cmd=="@mechanismProton"){if(textEditor.active&&!finishText(true))return;insertMechanismProton();return;}
    if(b.cmd=="@partialCharge"){
        if(textEditor.active&&!finishText(true))return;
        s.cancel();partialChargePlacement=b.arg<0?-1:1;
        SetFocus(canvas);updateCanvasCursor();invalidate();return;
    }
    if(b.cmd=="@mechanismEquivalence"){
        if(textEditor.active&&!finishText(true))return;
        s.cancel();equivalencePlacement=true;
        SetFocus(canvas);updateCanvasCursor();invalidate();return;
    }
    if(b.cmd=="@virtualBond"){
        if(textEditor.active&&!finishText(true))return;
        s.cancel();virtualBondTool=true;s.selected.clear();
        SetFocus(canvas);updateCanvasCursor();invalidate();return;
    }
    if(b.cmd=="@inorganicReagents"||b.cmd=="@organicReagents"){reagentMenu(b.cmd=="@inorganicReagents");return;}
    if(b.cmd=="@commonIons"){ionMenu();return;}
    if(b.cmd=="@allene"){
        if(textEditor.active&&!finishText(true))return;
        execute(Button("","","","chooseSelectionTool_Marquee"));
        allenePlacing=true;SetFocus(canvas);updateCanvasCursor();invalidate();return;
    }
    if(b.cmd=="@carbene"){insertReactiveCenter(false);return;}
    if(b.cmd=="@mechanismTransfer"||b.cmd=="@mechanismDeprotonate"){if(textEditor.active&&!finishText(true))return;generateMechanismStep(b.cmd=="@mechanismTransfer"?1:2,generationArrowStyle);return;}
    if(b.cmd=="@generationArrowStyle"){hideToolTip();generationArrowStyle=b.arg;invalidate(false);return;}
    if(b.cmd=="@transitionState"){
        if(textEditor.active&&!finishText(true))return;auto bounds=studioio::selectionBounds(s);auto made=std::make_shared<ObjectId>();
        if(bounds.empty())bounds=Box(s.view().center-Vec2(40,26),s.view().center+Vec2(40,26));else {bounds.min=bounds.min-Vec2(10,10);bounds.max=bounds.max+Vec2(10,10);}
        error(s.submit(Command("插入过渡态中括号",kInvalidateGeometry|kInvalidateAppearance,[bounds,made](CommandContext& c){return transitionBracket(c.document,bounds,made.get());}),"过渡态"));
        s.selected={ObjectRef(ObjectKind::Bracket,*made)};s.activateCommand("chooseSelectionTool_Marquee");invalidate();return;
    }
    if(b.cmd=="@catalytic"){catalyticAction(b.arg);return;}
    if(b.cmd=="@mechanismNext"){if(textEditor.active&&!finishText(true))return;generateMechanismStep(0,generationArrowStyle);return;}
    if(b.cmd=="@branchFlow"){if(textEditor.active)finishText(true);showFlowPicker();return;}
    if(b.cmd=="@arrows"){if(textEditor.active)finishText(true);arrowMenu();invalidate();return;}
    // The configurable arrow shortcut resolves its tool command at press time.
    if(b.cmd=="@arrowTool"){execute(Button(b.id,b.label,b.icon,arrowCommand()));return;}
    if(b.cmd=="@plain"){if(textEditor.active){CHARFORMAT2W f={};f.cbSize=sizeof(f);f.dwMask=CFM_BOLD|CFM_ITALIC|CFM_UNDERLINE|CFM_SUBSCRIPT|CFM_SUPERSCRIPT;studio_i18n::sendMessage(edit,EM_SETCHARFORMAT,SCF_SELECTION,(LPARAM)&f);textEditor.resize();SetFocus(edit);}else{auto refs=s.selected;error(s.submit(Command("常规文字",kInvalidateAppearance,[refs](CommandContext& c){for(auto r:refs)if(r.kind==ObjectKind::Text){auto runs=c.document.runs(r.id);for(auto& run:runs)run.flags=0;c.document.setTextRuns(r.id,runs);}return CommandResult::success();}),"常规文字"));}invalidate();return;}
    if(b.cmd=="@otherRings"){ringMenu();return;}
    if(b.cmd=="@ringLibrary"){ringMenu();return;}
    if(b.cmd=="@phenalene"){if(textEditor.active&&!finishText(true))return;phenalenePlacing=true;status="3a1H-菲烯：点击画布放置，Esc 取消";SetFocus(canvas);updateCanvasCursor();invalidate();return;}
    if(b.cmd=="@radical"){
        std::vector<ObjectId> atoms;
        bool grouped=false;for(auto ref:s.selected)if(ref.kind==ObjectKind::Group)grouped=true;
        if(grouped){for(auto ref:studioio::expanded(s.doc,s.selected))if(ref.kind==ObjectKind::Atom&&s.doc.atoms().alive(ref.id))atoms.push_back(ref.id);}
        else for(auto ref:s.selected)if(ref.kind==ObjectKind::Atom&&s.doc.atoms().alive(ref.id))atoms.push_back(ref.id);
        if(atoms.empty()){auto hotspot=s.input.hotspot();if(hotspot.kind==interaction::HotspotKind::Atom&&s.doc.atoms().alive(hotspot.object.id))atoms.push_back(hotspot.object.id);}
        if(!atoms.empty()){applyRadical(atoms);return;}
        // Nothing selected: enter a one-click placement mode. The next canvas
        // click on an atom adds/clears its radical; Esc cancels.
        radicalPlacing=true;status="自由基：点击一个原子添加/取消，Esc 取消";SetFocus(canvas);updateCanvasCursor();invalidate();return;
    }
    if(textEditor.active&&(b.cmd=="@copy"||b.cmd=="@cut"||b.cmd=="@paste"||b.cmd=="@all"||b.cmd=="@undo"||b.cmd=="@redo")){if(b.cmd=="@all")textEditor.select(0,-1);else studio_i18n::sendMessage(edit,b.cmd=="@copy"?WM_COPY:b.cmd=="@cut"?WM_CUT:b.cmd=="@paste"?WM_PASTE:b.cmd=="@undo"?EM_UNDO:EM_REDO,0,0);textEditor.resize();SetFocus(edit);return;}
    bool formatting=b.cmd=="@flag"||b.cmd=="@size"||b.cmd=="@textalign"||b.cmd=="@font"||b.cmd=="@color";
    if(textEditor.active&&formatting){if(b.cmd=="@flag")textEditor.toggle(b.arg);else if(b.cmd=="@textalign")textEditor.align(b.arg);else if(b.cmd=="@size"){CHARFORMAT2W f={};f.cbSize=sizeof(f);studio_i18n::sendMessage(edit,EM_GETCHARFORMAT,SCF_SELECTION,(LPARAM)&f);textEditor.setFont("",std::max(4.,f.yHeight/20.0+b.arg));}else if(b.cmd=="@font"){LOGFONTW lf={};wcsncpy(lf.lfFaceName,W(textEditor.family).c_str(),LF_FACESIZE-1);CHOOSEFONTW cf={};cf.lStructSize=sizeof(cf);cf.hwndOwner=h;cf.lpLogFont=&lf;cf.Flags=CF_SCREENFONTS|CF_INITTOLOGFONTSTRUCT;if(ChooseFontW(&cf))textEditor.setFont(U(lf.lfFaceName),cf.iPointSize/10.);}else{pickTextColor();}invalidate(false);return;}
    bool convertingName=textEditor.active&&b.cmd=="@nameToStructure";Vec2 nameAnchor=textEditor.anchor;
    if(convertingName){pendingName.clear();for(auto& run:textEditor.runs())pendingName+=run.utf8;}
    if(textEditor.active&&!finishText(true))return;
    if(convertingName)for(auto& text:s.doc.texts().records())if(text.isAlive()&&text.position==nameAnchor&&fullText(s.doc,text.id)==pendingName)s.selected={ObjectRef(ObjectKind::Text,text.id)};
    if(!b.enabled){status="该功能尚未接通："+b.label;invalidate();return;}status=b.label;
    hideToolTip();if(b.cmd.empty())return;if(b.cmd[0]!='@'){if(insertSelectedRing(b.cmd))return;
        if(b.cmd=="chooseBondTool_Solid"){
            const ObjectId captured=liveCapturedBond();
            if(captured!=kInvalidObjectId){cycleCapturedBond(captured);return;}
        }
        if(b.cmd=="chooseEdittingTool_Eraser"&&!s.selected.empty()){
            auto result=s.submit(deleteCanvasObjects(s.selected),"删除");error(result);if(result.ok())s.selected.clear();
        }
        s.cancel();down=pan=cloneDragging=selectionArrowEdit=textPlacing=false;cloneSource.reset();selectionCursorReset=true;if(GetCapture()==canvas)ReleaseCapture();if(!s.activateCommand(b.cmd))status="工具不可用："+b.label;SetFocus(canvas);updateCanvasCursor();if(!ribbonPinned){ribbonVisible=false;layout();}invalidate();return;}
    std::string op=b.cmd.substr(1);
    if(chemistryAction(op,b.arg)||extraAction(op,b.arg)){}
    else if(op=="color"){
        pickTextColor();
    }
    else if(op=="settings")settingsMenu();
    else if(op=="copy"||op=="copyxml"||op=="cut"||op=="paste"){
        if(op=="paste"&&OpenClipboard(canvas)){
            bool identifier=false;auto handle=GetClipboardData(CF_UNICODETEXT);
            if(handle){auto str=static_cast<const wchar_t*>(GlobalLock(handle));if(str){identifier=wcsncmp(str,L"InChI=",6)==0;GlobalUnlock(handle);}}
            CloseClipboard();if(identifier){chemistryAction("pasteInChI",0);return;}
        }
        auto e=op=="paste"?studioio::paste(s,canvas):studioio::copy(s,canvas,op=="cut");status=e.ok()?s.status:e.message;
        if(e.ok()&&(op=="copy"||op=="copyxml"))showCopyNotice();}
    else if(op=="undo"||op=="redo"){
        bool redo=op=="redo";
        if(modelPanel.hwnd){modelPanel.endDrag(false);modelPanel.updateGroups();modelPanel.cancelOptimization();}
        const auto spot=s.input.hotspot();
        auto atom=spot.kind==interaction::HotspotKind::Atom?spot.object.id:kInvalidObjectId;
        auto extension=s.historyBond(redo);
        if(!extension)extension=fragmentExtension(redo);
        if(extension)atom=redo?extension->endAtom:extension->beginAtom;
        auto result=s.undo(redo);error(result);
        if(modelPanel.hwnd)modelPanel.updateGroups(redo?1:-1);
        checkEdited3D(kInvalidObjectId,true);
        if(IsWindowVisible(tableEditor.hwnd))tableEditor.refresh();
        if(result.ok()&&atom!=kInvalidObjectId){rapidSprout.clear();captureBondTip(atom);}
        else if(result.ok()&&spot.kind==interaction::HotspotKind::Bond)restoreBondCapture(spot.object.id);
    }else if(op=="all")s.selected=s.all();else if(op=="fit")s.fit();
    else if(op=="open"){
        if(host){auto p=file(false);if(!p.empty())host->newTab(p);}
        else if(leave()){
            auto p=file(false);
            if(brushworkspace::isPainting(W(p)))brushworkspace::open(h,W(p));
            else if(!p.empty()){
                auto e=file_open::open(h,s,p);error(e);
                if(e.ok()){
                    fileName=p.substr(p.find_last_of("/\\")+1);
                    textEditor.nextFamily=U(drawingSettings.captionFontName);
                    textEditor.nextSize=drawingSettings.captionFontSize;
                }else studio_i18n::messageBox(h,W(e.message).c_str(),L"打开失败",MB_OK|MB_ICONINFORMATION);
            }
        }
    }
    else if(op=="fileMenu")fileMenu();
    else if(op=="saveas")save(false,true);
    else if(op=="save")save();
    else if(op=="export")save(true,true);
    else if(op=="demo"){if(leave())demo();}
    else if(op=="close"){if(host){host->closeTab(this);return;}if(leave()){s.cancel();s.doc=Document();drawingSettings.apply(s.doc);s.graphicsWidth=0;s.history.clear();s.selected.clear();s.sourcePath.clear();s.input.bindDocument(s.doc.id());s.refresh();s.dirty=false;textEditor.nextFamily=U(drawingSettings.captionFontName);textEditor.nextSize=drawingSettings.captionFontSize;textEditor.nextFlags=0;fileName="未命名结构";}}
    else if(op=="actual"||op=="zoom"){auto v=s.view();v.scale=op=="actual"?1:std::max(.02,std::min(80.,v.scale*(b.arg>0?1.25:.8)));s.setView(v);}
    else if(op=="fixedLength"){s.dragFixedLength=!s.dragFixedLength;status=s.dragFixedLength?"锁定键长：开":"锁定键长：关";}
    else if(op=="fixedAngles"){s.fixedAngle=!s.fixedAngle;status=s.fixedAngle?"固定角度：开":"固定角度：关";}
    else if(op=="delete"){if(!deleteSelectedElectronMarker()){auto result=s.submit(deleteCanvasObjects(s.selected),"删除");error(result);if(result.ok())s.selected.clear();}}
    else if(op=="repeat"){error(s.history.repeat(s.doc));s.dirty=true;s.refresh();}
    else if(op=="nudge"){UINT key=UINT(b.arg&255);double step=(b.arg&256)?10:1;error(s.move(s.selected,Vec2(key==VK_LEFT?-step:key==VK_RIGHT?step:0,key==VK_UP?-step:key==VK_DOWN?step:0)));}
    else if(op=="rotateStep"||op=="rotateDialog"||op=="scaleDialog"){if(s.selected.empty()){status="请先选择结构";invalidate();return;}double value=b.arg;if(op!="rotateStep"){if(!NumberDialog::show(h,op=="rotateDialog"?L"旋转对象":L"缩放对象",op=="rotateDialog"?L"角度（正值顺时针）":L"比例（%）",op=="rotateDialog"?90:100,&value,op=="rotateDialog"?-3600:.1,op=="rotateDialog"?3600:10000))return;}auto refs=s.selected;auto bounds=studioio::selectionBounds(s);Vec2 pivot=bounds.empty()?s.view().center:(bounds.min+bounds.max)*.5;error(s.submit(Command("变换对象",kInvalidateGeometry,[refs,pivot,value,op](CommandContext& c){selection::TransformOptions opts;if(op=="scaleDialog")selection::scaleObjects(c.document,refs,pivot,value/100,opts);else selection::rotateObjects(c.document,refs,pivot,-value,opts);return CommandResult::success();}),"变换对象"));}
    else if(op=="canvasColumns"||op=="canvasRows"){
        auto page=studioio::Page::get(s.doc);
        int& count=op=="canvasColumns"?page.across:page.down;
        count+=b.arg;
        if(page.valid()){
            auto result=s.submit(Command(b.label,kInvalidateAppearance,[page](CommandContext& c){page.store(c.document);return CommandResult::success();}),b.label);
            if(result.ok()){fitPage();status="画布："+std::to_string(page.across)+" 列 × "+std::to_string(page.down)+" 行";}else error(result);
        }else status=count<1?"画布至少保留一行和一列":"画布最多支持 30 行、30 列";
    }
    else if(op=="page"){auto p=studioio::Page::get(s.doc);s.cancel();s.input.setFocus(interaction::InputFocus::ModalDialog);if(studioio::PageDialog::show(h,&p)){error(s.submit(Command("页面设置",kInvalidateAppearance,[p](CommandContext& c){p.store(c.document);return CommandResult::success();}),"页面设置"));fitPage();}s.input.setFocus(interaction::InputFocus::Canvas);}
    else if(op=="newwindow"){if(host)host->newWindow();return;}
    else if(op=="new"){if(host){host->newTab();return;}if(leave()){s.cancel();s.doc=Document();drawingSettings.apply(s.doc);s.graphicsWidth=0;s.history.clear();s.selected.clear();s.sourcePath.clear();s.input.bindDocument(s.doc.id());s.refresh();s.dirty=false;textEditor.nextFamily=U(drawingSettings.captionFontName);textEditor.nextSize=drawingSettings.captionFontSize;textEditor.nextFlags=0;fileName="未命名结构";}}
    else {
        auto refs=s.selected;
        // Formatting acts on every selected text object, including text inside a
        // selected group, without requiring the inline editor to be open first.
        std::vector<ObjectId> texts=selectedTexts();
        if(op=="flag"||op=="size"||op=="textalign"||op=="font"||op=="color"){
            if(texts.empty()&&op!="font"){status="先选中文字或包含文字的组，再设置"+b.label;invalidate();return;}
            uint32_t color=0;std::string face;double fontSize=0;
            std::string currentFace=s.doc.defaultFont();double currentSize=s.doc.defaultTextSize();
            if(!texts.empty()){auto text=s.doc.texts().alive(texts.front());
                currentFace=text->format.fontName.empty()?s.doc.defaultFont():text->format.fontName;
                currentSize=textBaseSize(s.doc,texts.front());
                auto runs=s.doc.runs(texts.front());if(!runs.empty()&&!runs.front().fontName.empty())currentFace=runs.front().fontName;
            }
            if(texts.empty()&&op=="font"){
                auto atoms=selectedLabelAtoms();
                currentFace=textEditor.nextFamily;currentSize=textEditor.nextSize;
                if(!atoms.empty()){
                    auto& atom=*s.doc.atoms().alive(atoms.front());
                    auto f=s.doc.documentExtensions().findValue("studio.style.LabelFontName");
                    auto runs=r62::integration::molecular::labelRuns(s.doc,atom,r62::integration::molecular::displayedLabel(s.doc,atom),f?*f:s.doc.defaultFont());
                    if(!runs.empty()){currentFace=runs.front().fontName;currentSize=runs.front().size;}
                }
            }
            if(op=="color"){studio_ui::ColorPickerOptions opts;opts.owner=h;opts.title=L"颜色";opts.initialColor=currentColorSwatch();auto picked=studio_ui::pickColor(opts);if(picked.action!=studio_ui::ColorPickerAction::ColorSelected)return;color=picked.color;}
            if(op=="font"){
                // Start the dialog from the selection's own face and size instead
                // of a hard-coded Arial 10, so "choose font" edits rather than resets.
                LOGFONTW lf={};HDC screen=GetDC(h);int logpixels=screen?GetDeviceCaps(screen,LOGPIXELSY):96;if(screen)ReleaseDC(h,screen);if(logpixels<=0)logpixels=96;
                lf.lfHeight=-LONG(std::lround(currentSize*logpixels/72.0));wcsncpy(lf.lfFaceName,W(currentFace).c_str(),LF_FACESIZE-1);
                CHOOSEFONTW cf={};cf.lStructSize=sizeof(cf);cf.hwndOwner=h;cf.lpLogFont=&lf;cf.Flags=CF_SCREENFONTS|CF_INITTOLOGFONTSTRUCT;
                if(!ChooseFontW(&cf))return;face=U(lf.lfFaceName);fontSize=cf.iPointSize>0?cf.iPointSize/10.:currentSize;
                applySelectionFont(face,fontSize);syncTextControls();invalidate();return;
            }
            int arg=b.arg;error(s.submit(Command("文字格式",kInvalidateAppearance|kInvalidateGeometry,[texts,op,arg,color](CommandContext& c){
                for(auto id:texts){auto runs=c.document.runs(id);auto rec=c.document.texts().get(id);if(!rec)return CommandResult::fail(ErrorCode::NotFound,"文字对象不存在");Error e;
                    if(op=="flag"){
                        if(arg==kFormula){for(auto& r:runs){r.flags&=~(kSubscript|kSuperscript);r.flags|=kFormula;}e=c.document.setTextRuns(id,runs);}
                        else{
                            // Clicking a style button applies one decision to the whole
                            // selection: any run already carrying it clears all runs.
                            bool on=true;for(const auto& r:runs)if(r.flags&arg)on=false;
                            for(auto& r:runs){if(on){r.flags|=uint16_t(arg);if(arg==kSubscript)r.flags&=~kSuperscript;if(arg==kSuperscript)r.flags&=~kSubscript;}else r.flags&=~uint16_t(arg);}
                            e=c.document.setTextRuns(id,runs);
                        }
                    }
                    else if(op=="size"){double base=App::textBaseSize(c.document,id);for(auto& r:runs)r.size=0;e=c.document.setTextRuns(id,runs);if(e.ok())e=c.document.setTextSize(id,std::max(4.,base+arg));}
                    else{auto fmt=rec->format;if(op=="textalign")fmt.align=uint8_t(arg);else fmt.colorRGBA=color;e=c.document.setTextFormat(id,fmt);}if(!e.ok())return CommandResult::fail(e.code,e.message);}
                return CommandResult::success();}),"文字格式"));
            syncTextControls();
        }else if(op=="align"||op=="distribute"||op=="group"||op=="ungroup"){arrangeAction(op,b.arg);}
        else if(refs.empty())status="请先选择要排列的对象";
        else {int arg=b.arg;Box bounds=studioio::selectionBounds(s);Vec2 pivot=bounds.empty()?s.view().center:(bounds.min+bounds.max)*.5;
            error(s.submit(Command("排列与变换",kInvalidateGeometry|kInvalidateStructure,[refs,op,arg,pivot](CommandContext& c){selection::TransformOptions opts;
                if(op=="rotate")selection::rotateObjects(c.document,refs,pivot,-90,opts);
                else if(op=="flip")selection::flipObjects(c.document,refs,pivot,arg==0,opts);
                else if(op=="merge"){auto rep=selection::mergeSelection(c.document,refs,2.0);if(!rep.mergedPairs)return CommandResult::fail(ErrorCode::Unsupported,"没有可合并的重合原子");}
                else return CommandResult::fail(ErrorCode::Unsupported,"功能尚未接通");return CommandResult::success();}),"排列与变换"));
        }
    }SetFocus(modelPanel.hwnd&&op.compare(0,5,"model")==0?modelPanel.hwnd:canvas);invalidate();
}
void App::createGraphics(){
    dc=GetDC(canvas);if(!dc)throw std::runtime_error("无法创建设备上下文");
    wchar_t mode[32]={};GetEnvironmentVariableW(L"MOLECULE_STUDIO_RENDERER",mode,32);
    bool useDx11=false;std::string dx11Error;
#ifdef MOLECULE_STUDIO_DX11
    bool preferDx11=_wcsicmp(mode,L"dx11")==0;
#ifdef MOLECULE_STUDIO_DX11_DEFAULT
    if(!mode[0])preferDx11=true;
#endif
    if(_wcsicmp(mode,L"compatible")==0)preferDx11=false;
    if(preferDx11){
        dx11Renderer=new dx11::Renderer();gl.reset(dx11Renderer);
        std::string dwhy;if(gl->initialize(&dwhy))useDx11=true;
        else{dx11Error=dwhy;gl->destroy();gl.reset();dx11Renderer=nullptr;}
    }
#endif
    if(!useDx11){
        bool useCompatible=compatible::vmwareAdapter();if(std::wstring(mode)==L"compatible")useCompatible=true;
        if(useCompatible){compatibleRenderer=new compatible::Renderer();gl.reset(compatibleRenderer);}else{
            PIXELFORMATDESCRIPTOR pf={};pf.nSize=sizeof(pf);pf.nVersion=1;pf.dwFlags=PFD_DRAW_TO_WINDOW|PFD_SUPPORT_OPENGL|PFD_DOUBLEBUFFER;pf.iPixelType=PFD_TYPE_RGBA;pf.cColorBits=32;
            int format=ChoosePixelFormat(dc,&pf);if(!format||!SetPixelFormat(dc,format,&pf))throw std::runtime_error("无法设置绘图像素格式");
            rc=wglCreateContext(dc);if(!rc||!wglMakeCurrent(dc,rc))throw std::runtime_error("无法创建 OpenGL 上下文");gl.reset(render::createGLBackend());
        }
        std::string why;if(!gl->initialize(&why))throw std::runtime_error(why);
    }
    auto rendererLog=apppaths::dataFile(L"renderer-status.txt");
    std::ofstream rendererStatus(U(rendererLog));rendererStatus<<"backend="<<gl->name()<<"\nvmware_adapter="<<compatible::vmwareAdapter()<<"\nopengl_context="<<(rc?1:0)<<"\n";
#ifdef MOLECULE_STUDIO_DX11
    if(dx11Renderer)rendererStatus<<"dx11_samples="<<dx11Renderer->samples()<<"\n";
#endif
    if(!dx11Error.empty())rendererStatus<<"dx11_error="<<dx11Error<<"\n";rendererStatus.close();
}
void App::notifyTitleChanged(){if(host)host->titleChanged(this);}
void App::fileMenu(){
    RibbonPopupGuard popupGuard(this);
    HMENU menu=CreatePopupMenu();
    studio_i18n::appendMenu(menu,MF_STRING,1,L"新建\tCtrl+N");
    studio_i18n::appendMenu(menu,MF_STRING,7,L"新建窗口\tCtrl+Shift+N");
    studio_i18n::appendMenu(menu,MF_STRING,2,L"打开…\tCtrl+O");
    studio_i18n::appendMenu(menu,MF_SEPARATOR,0,0);
    studio_i18n::appendMenu(menu,MF_STRING,3,L"保存\tCtrl+S");
    studio_i18n::appendMenu(menu,MF_STRING,4,L"另存为…");
    studio_i18n::appendMenu(menu,MF_STRING,5,modelPanel.hwnd?L"导出模型":L"导出 CDXML…");
    studio_i18n::appendMenu(menu,MF_SEPARATOR,0,0);
    studio_i18n::appendMenu(menu,MF_STRING,6,L"关闭标签页\tCtrl+W");
    POINT point;GetCursorPos(&point);
    for(const auto& b:quick)if(b.id=="fileMenu"&&b.r.X>=0){
        point={LONG(b.r.X*scale),LONG((b.r.GetBottom()+3.f)*scale)};
        ClientToScreen(h,&point);break;
    }
    int id=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_LEFTALIGN,point.x,point.y,0,h,0);
    DestroyMenu(menu);
    if(id==1)execute(Button("","新建","","@new"));
    else if(id==2)execute(Button("","打开","","@open"));
    else if(id==3)execute(Button("","保存","","@save"));
    else if(id==4)execute(Button("","另存为","","@saveas"));
    else if(id==5)execute(Button("","导出","","@export"));
    else if(id==6)execute(Button("","关闭","","@close"));
    else if(id==7)execute(Button("","新建窗口","","@newwindow"));
}
bool App::tabHotkey(UINT m,WPARAM wp){
    expandPending=false;
    if(!host)return false;
    if(m==WM_SYSKEYDOWN&&wp==VK_F4){PostMessageW(GetAncestor(h,GA_ROOT),WM_CLOSE,0,0);return true;}
    uint32_t mask=mods();
    if(mask&kModControl){
        if(wp=='T'&&!(mask&kModShift)){host->newTab();return true;}
        if(wp=='N'&&(mask&kModShift)){host->newWindow();return true;}
        if(wp=='W'){host->closeTab(this);return true;}
        if(wp==VK_F4){host->closeTab(this);return true;}
        if(wp==VK_TAB){host->cycle((mask&kModShift)?-1:1);return true;}
        if(wp>='1'&&wp<='9'){host->selectIndex(int(wp-'1'));return true;}
    }
    return false;
}
float App::tabBandH()const{return (tabChild&&host)?host->bandH:0.f;}
void App::layoutTabBand(){
    const float fullW=float(width)/scale;
    if(isNmrPage()){
        infoRect=RectF(-10000.f,-10000.f,0.f,0.f);
        if(tabChild&&host){
            const float tabsRightLimit=std::max(TabHost::kTabsLeftCompact,fullW-128.f);
            host->layoutTabs(fullW,tabsRightLimit);
            showWordmark=host->showWordmark;
        }else{
            showWordmark=(fullW>=320.f);
        }
        return;
    }
    const float controlsLeft=fullW-120.f;
    const float rightEdgeForInfo=controlsLeft-(fullW>=820.f?20.f:12.f);
    float infoW=284.f;
    if(tabChild&&host){
        float totalTabsW=0.f;
        for(int i=0;i<int(host->tabs.size());++i)totalTabsW+=host->tabWidth(i);
        // Keep the shared search / formula slot stable across selection changes.
        const float tabRoom=rightEdgeForInfo-TabHost::kTabsLeftCompact-56.f-6.f;
        if(!modelPanel.hwnd)infoW=std::max(184.f,std::min(infoW,tabRoom-totalTabsW));
        const float candRight=rightEdgeForInfo-infoW-6.f;
        const float availWithWordmark=candRight-TabHost::kTabsLeftWithWordmark-56.f;
        const bool wordmarkFits=(availWithWordmark>=120.f&&totalTabsW<=availWithWordmark+0.5f);
        if(!wordmarkFits){
            const float minTabsZone=156.f;
            if(candRight-TabHost::kTabsLeftCompact<minTabsZone){
                const float maxInfoW=std::max(0.f,rightEdgeForInfo-(TabHost::kTabsLeftCompact+minTabsZone)-6.f);
                infoW=std::max(136.f,std::min(infoW,maxInfoW));
                const float hardMaxInfoW=std::max(0.f,rightEdgeForInfo-(TabHost::kTabsLeftCompact+80.f)-6.f);
                if(infoW>hardMaxInfoW)infoW=hardMaxInfoW;
            }
        }
        infoRect=(infoW>=40.f)?RectF(rightEdgeForInfo-infoW,3.f,infoW,28.f):RectF(-10000.f,-10000.f,0.f,0.f);
        const float tabsRightLimit=(infoW>=40.f)?(infoRect.X-6.f):(controlsLeft-8.f);
        host->layoutTabs(fullW,tabsRightLimit);
        showWordmark=host->showWordmark;
    }else{
        const float candInfoX=rightEdgeForInfo-infoW;
        showWordmark=(candInfoX>=TabHost::kTabsLeftWithWordmark);
        if(!showWordmark&&candInfoX<TabHost::kTabsLeftCompact){
            infoW=std::max(0.f,rightEdgeForInfo-TabHost::kTabsLeftCompact);
        }
        infoRect=(infoW>=40.f)?RectF(rightEdgeForInfo-infoW,3.f,infoW,28.f):RectF(-10000.f,-10000.f,0.f,0.f);
    }
}
void App::paintTabBand(Graphics& g){if(!tabChild||!host)return;auto state=g.Save();g.TranslateTransform(0.f,0.f);host->paintBand(g,float(width)/scale);g.Restore(state);}
// Right-click menu for a box-selected drawing. Kept as one builder so the
// product menu and the acceptance suite inspect exactly the same entries; the
// "copy as PNG" entry sits right after 复制 and is greyed when nothing is selected.
const int kContextCopyPngId=8;
const int kContextBranchDirectionId=13;
const int kCollapseStereoCaption=186;
ObjectRef stereoCaptionAt(const Session& s,Vec2 point){
        const double labelRadius=s.view().deviceRadiusToDocument(2);
        const auto hits=s.objectsInBox(Box(point-Vec2(labelRadius,labelRadius),point+Vec2(labelRadius,labelRadius)));
        ObjectRef stereoText;
        for(auto hit:hits)if(hit.kind==ObjectKind::Text){
            const auto& bag=static_cast<const Document&>(s.doc).extensions(hit);
            if(bag.findValue("studio.stereo.label")||bag.findValue("studio.stereo.owner")){stereoText=hit;break;}
        }
    return stereoText;
}
void appendCollapseCaption(HMENU menu,ObjectRef caption){
    if(caption.valid())studio_i18n::appendMenu(menu,MF_STRING,kCollapseStereoCaption,L"收起构型标注");
}
void collapseStereoCaption(App& app,ObjectRef caption){
    auto result=app.s.submit(Command("收起构型标注",kInvalidateAppearance|kInvalidateGeometry,[caption](CommandContext& c){
        auto e=c.document.removeObject(caption);
        return e.ok()?CommandResult::success():CommandResult::fail(e.code,e.message);
    }),"收起构型标注");
    app.error(result);
    if(result.ok())app.s.selected.clear();
    app.invalidate();
}

void appendSelectionContextMenu(HMENU menu,bool structure,bool hasSelection,bool complete=true,bool casText=false,bool canPaste=true,bool compoundLabel=false){
    if(!hasSelection)return;
    studio_i18n::appendMenu(menu,MF_STRING,1,L"复制\tCtrl+C");studio_i18n::appendMenu(menu,MF_STRING,kContextCopyPngId,L"复制为 PNG");
    studio_i18n::appendMenu(menu,MF_STRING,2,L"剪切\tCtrl+X");
    studio_i18n::appendMenu(menu,MF_STRING|(canPaste?MF_ENABLED:MF_GRAYED),contextmenu::selectionPaste,L"粘贴\tCtrl+V");
    studio_i18n::appendMenu(menu,MF_STRING,3,L"删除\tDelete");
    studio_i18n::appendMenu(menu,MF_SEPARATOR,0,0);
    if(structure)studio_i18n::appendMenu(menu,MF_STRING,4,L"整理结构");
    studio_i18n::appendMenu(menu,MF_STRING,7,L"文字整理");studio_i18n::appendMenu(menu,MF_STRING,12,L"撤销文字整理");
    studio_i18n::appendMenu(menu,MF_STRING,9,casText?L"CAS 号转结构":L"展开官能团 / 化合物");
    if(structure)studio_i18n::appendMenu(menu,MF_STRING,10,L"收起官能团 / 化合物");
    studio_i18n::appendMenu(menu,MF_STRING,11,L"分子式 / 分子量…");
    if(structure||compoundLabel){
        chemservice::drawingWorker().warm();
        studio_i18n::appendMenu(menu,MF_STRING,185,L"结构转 SMILES");
        studio_i18n::appendMenu(menu,MF_STRING,contextmenu::structureToCas,L"结构式转 CAS 号");
    }
    if(structure)studio_i18n::appendMenu(menu,MF_STRING,5,L"预测核磁…");
    if(structure||compoundLabel)studio_i18n::appendMenu(menu,MF_STRING,6,L"结构转命名");
    if(structure)studio_i18n::appendMenu(menu,MF_STRING,kContextBranchDirectionId,L"换向");
    studio_i18n::appendMenu(menu,MF_STRING,201,L"导出选区为 SVG…");
    if(structure||compoundLabel){
        studio_i18n::appendMenu(menu,MF_STRING,202,L"复制 InChI");
        studio_i18n::appendMenu(menu,MF_STRING,203,L"复制 InChIKey");
    }
    studio_i18n::appendMenu(menu,MF_STRING,205,L"导出所选反应为 RXN…");
    studio_i18n::appendMenu(menu,MF_STRING,207,L"插入投料表…");
    if(complete)contextmenu::filter(menu,contextmenu::Selection);
}

#include "element_palette_actions.hpp"
void App::initializeLeftToolbar(){
    leftToolbar.attach(h);
    leftToolbar.validateCommands(s);
    leftToolbar.queryState=[this](){
        LeftQuickToolbar::HostState st;
        st.activeCommand=s.entries[s.activeIndex].command;
        st.arrowPreset=arrowPreset;
        st.activeColor=currentColorSwatch();
        st.canUndo=textEditor.active?(SendMessageW(edit,EM_CANUNDO,0,0)!=0):(s.history.cursor()>0);
#ifdef EM_CANREDO
        st.canRedo=textEditor.active?(SendMessageW(edit,EM_CANREDO,0,0)!=0):(s.history.cursor()<s.history.entries());
#else
        st.canRedo=textEditor.active?(SendMessageW(edit,WM_USER+85,0,0)!=0):(s.history.cursor()<s.history.entries());
#endif
        st.partialChargePlacement=partialChargePlacement;
        st.radicalPlacing=radicalPlacing;
        st.ringPlacing=ringPlacing;
        st.patternPlacing=patternPlacing;
        st.patternShape=patternPlacing?patternShape:-1;
        st.modalOverride=allenePlacing||perspectiveTool||elements.active!=0||pageBrush.active||virtualBondTool||equivalencePlacement||phenalenePlacing||bioPlacing;
        st.modelBlocksDrawing=modelPanel.hwnd&&modelPanel.interaction!="modelDraw";
        return st;
    };
    leftToolbar.onExecute=[this](const Button& button){
        execute(button);
    };
    leftToolbar.onColorSlotClick=[this](const Button& button,const RECT& anchorScreen,const RECT& clampScreen){
        pendingColorAnchor=anchorScreen;
        pendingColorClamp=clampScreen;
        hasPendingColorAnchor=!IsRectEmpty(&anchorScreen);
        pendingColorAnchorRight=true;
        pendingColorHasClamp=!IsRectEmpty(&clampScreen);
        execute(button);
        hasPendingColorAnchor=false;
        pendingColorHasClamp=false;
    };
    leftToolbar.onChooseArrow=[this](uint32_t presetId){
        if(textEditor.active&&!finishText(true))return;
        allenePlacing=false;
        if(patternPlacing)cancelPatternPlacement();
        if(ringPlacing)cancelRingPlacement();
        if(bioPlacing)cancelBioPlacement();
        if(phenalenePlacing)cancelPhenalenePlacement();
        radicalPlacing=false;
        partialChargePlacement=0;
        equivalencePlacement=false;
        perspectiveTool=false;
        if(virtualBondTool){virtualBondTool=false;virtualBondOrigin=kInvalidObjectId;down=false;if(GetCapture()==canvas)ReleaseCapture();s.ghost.clear();}
        if(elements.active){elements.active=0;elements.refresh();}
        chooseArrowPreset(presetId);
        SetFocus(canvas);
        updateCanvasCursor();
        invalidate();
    };
    leftToolbar.onInsertAutoShape=[this](size_t shapeIndex){
        if(textEditor.active&&!finishText(true))return;
        if(pageBrush.active){pageBrush.active=pageBrush.drag=false;pageBrush.points.clear();if(GetCapture()==canvas)ReleaseCapture();}
        allenePlacing=false;
        if(ringPlacing)cancelRingPlacement();
        if(bioPlacing)cancelBioPlacement();
        if(phenalenePlacing)cancelPhenalenePlacement();
        radicalPlacing=false;
        partialChargePlacement=0;
        equivalencePlacement=false;
        perspectiveTool=false;
        expandPending=false;
        ringBrush=false;
        cancelSelectionTransform();
        if(tableDragPending)cancelTableDrag();
        if(virtualBondTool){virtualBondTool=false;virtualBondOrigin=kInvalidObjectId;down=false;if(GetCapture()==canvas)ReleaseCapture();s.ghost.clear();}
        if(elements.active){elements.active=0;elements.refresh();}
        insertAutoShape(shapeIndex);
        if(canvas)SetFocus(canvas);
        updateCanvasCursor();
        invalidate();
    };
    leftToolbar.queryCanvasRect=[this](){
        RECT rc={};
        if(canvas&&IsWindow(canvas))GetWindowRect(canvas,&rc);
        return rc;
    };
    leftToolbar.onToolTip=[this](const Button& button,bool){
        std::string text=hint(button);
        if(!button.label.empty()&&text.compare(0,button.label.size(),button.label)!=0)
            text=button.label+"\n"+text;
        return text;
    };
    leftToolbar.onFocusCanvas=[this](){
        if(canvas)SetFocus(focusSurface());
    };
    leftToolbar.syncFromHost(true);
}
LRESULT CALLBACK canvasProc(HWND h,UINT m,WPARAM wp,LPARAM lp){auto a=(App*)GetWindowLongPtrW(h,GWLP_USERDATA);if(m==WM_NCCREATE){a=(App*)((CREATESTRUCTW*)lp)->lpCreateParams;SetWindowLongPtrW(h,GWLP_USERDATA,(LONG_PTR)a);a->canvas=h;}if(!a)return DefWindowProcW(h,m,wp,lp);if(m==WM_LBUTTONDOWN||m==WM_RBUTTONDOWN||m==WM_MBUTTONDOWN){if(a->leftToolbar.flyoutOpen())a->leftToolbar.closeFlyout(false);}if(m==WM_LBUTTONDOWN||m==WM_RBUTTONDOWN||m==WM_MBUTTONDOWN||m==WM_MOUSEWHEEL||m==WM_KEYDOWN||m==WM_CHAR){
        a->expandPending=false;
        if(a->firstSheetPreview){a->firstSheetPreview=false;InvalidateRect(h,nullptr,FALSE);}
    }auto& s=a->s;Vec2 pixel(GET_X_LPARAM(lp),GET_Y_LPARAM(lp));uint32_t pointerModifiers=mods();if(wp&MK_CONTROL)pointerModifiers|=kModControl;if(wp&MK_SHIFT)pointerModifiers|=kModShift;
    auto& brush=a->pageBrush;
    if(brush.active){
        if(m==WM_SETCURSOR){SetCursor(LoadCursor(nullptr,IDC_CROSS));return TRUE;}
        if(m==WM_RBUTTONDOWN||(m==WM_KEYDOWN&&wp==VK_ESCAPE)){
            brush.active=brush.drag=false;brush.points.clear();if(GetCapture()==h)ReleaseCapture();
            a->status="选择 · 可拖动单条笔画";a->invalidate();return 0;
        }
        if(m==WM_CAPTURECHANGED||m==WM_CANCELMODE){brush.drag=false;brush.points.clear();InvalidateRect(h,nullptr,FALSE);}
        if(m==WM_LBUTTONDOWN||m==WM_LBUTTONDBLCLK){
            SetFocus(h);SetCapture(h);brush.drag=true;brush.tip=pagebrush::current();++brush.seed;
            brush.points.assign(1,s.view().toDocument(pixel));InvalidateRect(h,nullptr,FALSE);return 0;
        }
        if(brush.drag&&(m==WM_MOUSEMOVE||m==WM_LBUTTONUP)){
            auto pt=s.view().toDocument(pixel);
            if(length(pt-brush.points.back())>=s.view().deviceRadiusToDocument(.8))brush.points.push_back(pt);
            if(m==WM_LBUTTONUP){
                auto paths=pagebrush::stroke(brush.points,brush.tip,brush.lasso,brush.seed);
                auto end=brush.lasso?brush.tip.end:0u;
                brush.drag=false;ReleaseCapture();
                if(!paths.empty()&&paths.front().points.size()>=3)a->error(s.submit(Command("画笔",kInvalidateGeometry|kInvalidateAppearance,[paths,end](CommandContext& c){
                    GroupRecord group;group.label="Brush stroke";
                    for(const auto& path:paths){
                        ObjectId id;auto e=c.document.addPath(path,&id);
                        if(!e.ok())return CommandResult::fail(e.code,e.message);
                        ObjectRef ref(ObjectKind::Path,id);group.members.push_back(ref);
                        auto& appearance=c.document.extensions(ref);
                        appearance.set("studio.brush.fillOnly","yes");
                        if(end)appearance.set("studio.gradient",std::to_string(end));
                    }
                    if(group.members.size()>1){ObjectId id;auto e=c.document.addGroup(group,&id);if(!e.ok())return CommandResult::fail(e.code,e.message);}
                    return CommandResult::success();
                }),"画笔"));a->invalidate();
            }else InvalidateRect(h,nullptr,FALSE);
            return 0;
        }
    }
    if(a->ringBrush){
        if(m==WM_RBUTTONDOWN||(m==WM_KEYDOWN&&wp==VK_ESCAPE)){a->ringBrush=false;a->status="已退出环填色";a->invalidate();return 0;}
        if(m==WM_LBUTTONUP||m==WM_LBUTTONDBLCLK)return 0;
        if(m==WM_LBUTTONDOWN){
            auto ids=ringAt(s.doc,s.view().toDocument(pixel));
            if(ids.empty())a->status="请点击闭合环内部 · Esc 退出";
            else{
                uint32_t start=a->ringStart,end=a->ringEnd;
                a->error(s.submit(Command("环填色",kInvalidateAppearance|kInvalidateGeometry,[=](CommandContext& c){
                    ringarea::paint(c.document,ids,start,end);return CommandResult::success();
                }),"环填色"));
                a->status="单击其他环继续 · Esc 或右键退出";
            }
            a->invalidate();return 0;
        }
    }
    
        if(m==WM_LBUTTONDOWN||m==WM_RBUTTONDOWN){
            auto pos=s.view().toDocument(pixel);
            ObjectId atom=s.nearestAtom(pos,s.snapRadiusDevice());
            if(atom==kInvalidObjectId){auto bond=s.doc.bonds().alive(s.nearestBond(pos,s.snapRadiusDevice()));if(bond)atom=bond->beginAtom;}
            a->edit3DTarget=atom;
            if(a->tracked3DDocument!=s.doc.id())a->checkEdited3D(atom,true);
        }
        if(m==WM_LBUTTONUP||m==WM_RBUTTONUP)PostMessageW(h,WM_APP+387,0,0);
        if(m==WM_APP+387){if(!a->down&&!a->perspectiveDragging)a->checkEdited3D(a->edit3DTarget);return 0;}
        if((m==WM_MOUSEMOVE||m==WM_LBUTTONUP) && a->down && !a->cloneDragging && s.objectDragActive() && (pointerModifiers&kModControl)){
            auto refs=s.selected;
            s.cancel();
            a->movePreviewPending=false;
            auto source=std::make_shared<Session>();
            auto result=studioio::append(s.doc,source->doc,refs,Vec2(),nullptr);
            if(!result.ok()){a->error(result);return 0;}
            source->refresh();
            a->clonePress=a->clickPoint;
            a->cloneRefs=refs;
            a->cloneSource=source;
            a->cloneDragging=true;
        }
    if(a->allenePlacing){
        if(m==WM_LBUTTONDOWN){SetFocus(h);auto at=s.view().toDocument(pixel);a->insertReactiveCenter(true,&at);return 0;}
        if(m==WM_LBUTTONUP||m==WM_LBUTTONDBLCLK)return 0;
        if(m==WM_SETCURSOR&&LOWORD(lp)==HTCLIENT){a->updateCanvasCursor(true);return TRUE;}
        if(m==WM_KEYDOWN&&wp==VK_ESCAPE){a->allenePlacing=false;a->updateCanvasCursor();a->invalidate();return 0;}
    }
    if(a->elements.active){
        if(m==WM_LBUTTONDOWN){SetFocus(h);a->placeElement(s.view().toDocument(pixel));return 0;}
        if(m==WM_LBUTTONUP||m==WM_LBUTTONDBLCLK)return 0;
        if(m==WM_SETCURSOR&&LOWORD(lp)==HTCLIENT){a->updateCanvasCursor(true);return TRUE;}
        if(m==WM_KEYDOWN&&wp==VK_ESCAPE){a->elements.active=0;a->elements.refresh();a->invalidate();return 0;}
        if(m==WM_KEYDOWN&&wp!=VK_SHIFT&&wp!=VK_CONTROL&&wp!=VK_MENU){a->elements.active=0;a->elements.refresh();}
    }
    switch(m){case WM_SETFOCUS:if(a->textEditor.active&&!a->textEditor.closing){SetFocus(a->edit);return 0;}break;case WM_DESTROY:a->canvasDestroySeen=true;a->shutdownRenderer();return 0;case WM_SIZE:s.renderView.widthPx=std::max(1,int(LOWORD(lp)));s.renderView.heightPx=std::max(1,int(HIWORD(lp)));{auto v=s.view();v.viewportCenter=Vec2(s.renderView.widthPx*.5,s.renderView.heightPx*.5);s.setView(v);}a->updateScrollbars();return 0;
    case WM_LBUTTONDOWN:{
        int drag=studio_ui::currentSkin().canvas.values[5];
        if(!a->textEditor.active&&!a->down&&(((drag==2||drag==3)&&(GetKeyState(VK_SPACE)&0x8000))||
           (drag==4&&(GetKeyState(VK_MENU)&0x8000)))){
            a->leftPan=a->pan=true;a->panAt=pixel;s.cancel();SetCapture(h);return 0;
        }
    }if(!a->ribbonPinned&&a->ribbonVisible)a->checkAutoRibbonHide();if(!a->inspectionMarks.empty()){a->inspectionMarks.clear();InvalidateRect(h,nullptr,FALSE);}a->commitTlcClick();a->insertionPreviewPending=false;
        if(a->perspectiveTool&&a->lockedTargets(s.selected,true)&&studioio::inside(studioio::selectionBounds(s),s.view().toDocument(pixel))){
            a->lockedDrag=true;a->lockDragNotified=false;a->lockedDragStart=pixel;SetCapture(h);return 0;}
        if(a->beginStructurePerspective(pixel))return 0;
        if(a->virtualBondTool){a->virtualBondGesture(PointerPhase::Down,s.view().toDocument(pixel));return 0;}
        if(a->equivalencePlacement){a->placeEquivalence(s.view().toDocument(pixel));return 0;}
        if(a->partialChargePlacement){a->placePartialCharge(s.view().toDocument(pixel));return 0;}
        if(a->bioPlacing||a->ringPlacing){a->startTemplateDrag(s.view().toDocument(pixel));return 0;}
        if(a->patternPlacing){a->patternStart=s.view().toDocument(pixel);a->patternEnd=a->patternStart;a->patternDragging=true;a->patternPreviewPending=false;SetCapture(h);s.ghost.clear();a->updateCanvasCursor();return 0;}
        if(a->radicalPlacing){
            auto point=s.view().toDocument(pixel);auto atom=s.nearestAtom(point,s.snapRadiusDevice());
            if(atom==kInvalidObjectId){a->status="自由基：这里没有原子，请点击原子或按 Esc 取消";a->invalidate();return 0;}
            a->radicalPlacing=false;a->applyRadical(std::vector<ObjectId>(1,atom));a->updateCanvasCursor();return 0;
        }
        if(a->phenalenePlacing){
            a->phenalenePlacing=false;a->insertPhenalene(s.view().toDocument(pixel));a->updateCanvasCursor();return 0;
        }
        if(!a->textEditor.active&&s.entries[s.activeIndex].command=="chooseEdittingTool_Eraser"){
            const auto marker=a->electronMarkerAt(s.view().toDocument(pixel),3,false,true);
            if(marker.atom!=kInvalidObjectId){SetFocus(h);a->deleteElectronMarker(marker);return 0;}
        }
        // Projection captions are children of a group, so generic text picking
        // cannot reach them. Route before selection handles and free-text placement.
        if(s.entries[s.activeIndex].owner=="T09"){
            if(a->textEditor.active&&!a->finishText(true))return 0;
            if(a->editProjectionEndpoint(s.view().toDocument(pixel)))return 0;
        }
        if(a->beginFlowDrag(pixel))return 0;
        // Use the same handle for hover feedback and mouse-down.
        if(s.entries[s.activeIndex].owner=="T05"&&!(pointerModifiers&kModControl)){
            auto arrow=a->arrowHandleAt(pixel,nullptr,pointerModifiers);
            if(arrow!=kInvalidObjectId){arrows::ArrowParams params;bool valid=false;
                if(arrows::readArrow(s.doc,arrow,&params,&valid).ok()&&valid)
                    if(auto preset=arrows::presetById(params.presetId)){
                        s.selected={ObjectRef(ObjectKind::Arrow,arrow)};
                        if(s.activateCommand(preset->sourceCommand))a->selectionArrowEdit=true;
                    }
            }
        }
        if(a->curveNodes()){SetFocus(h);SetCapture(h);a->down=true;a->pointerPixel=pixel;
            a->error(s.gesture(PointerPhase::Down,s.view().toDocument(pixel),pointerModifiers));a->invalidate();return 0;}
        if(a->beginRepeatCaptionDrag(pixel,pointerModifiers))return 0;
        if(a->beginElectronMarkerDrag(pixel,pointerModifiers))return 0;
        a->selectedElectronMarker={};
        if(s.entries[s.activeIndex].command.find("SelectionTool")!=std::string::npos&&!(pointerModifiers&kModControl)&&a->selectionHandleAt(pixel)>=0&&a->lockedTargets(s.selected,true)){
            a->lockedDrag=true;a->lockDragNotified=false;a->lockedDragStart=pixel;SetCapture(h);return 0;}
        if(s.selected.size()==1&&s.selected.front().kind==ObjectKind::Bond&&a->selectionHandleAt(pixel)==8&&
           a->beginSelectionTransform(pixel,pointerModifiers))return 0;
        if(a->beginSelectionTransform(pixel,pointerModifiers))return 0;
        if(a->tableControlClick(pixel,pointerModifiers))return 0;
        if(a->beginTableDrag(pixel,pointerModifiers))return 0;
        if(a->splitter){auto page=studioio::Page::get(s.doc);double pw=page.width*page.across,ph=page.height*page.down;double ow=180,oh=std::min(300.,ow*ph/pw),left=s.renderView.widthPx-ow-16,top=34,k=std::min((ow-8)/pw,(oh-8)/ph);if(pixel.x>=left&&pixel.x<=left+ow&&pixel.y>=top&&pixel.y<=top+oh){auto view=s.view();view.center=Vec2(page.x+(pixel.x-left-4)/k,page.y+(pixel.y-top-4)/k);s.setView(view);a->invalidate();return 0;}}
        if(a->textEditor.active){auto hit=s.pick(s.view().toDocument(pixel));if(!a->finishText(true))return 0;if(s.entries[s.activeIndex].owner=="T09"&&hit.kind!=ObjectKind::Text&&hit.kind!=ObjectKind::Atom){SetFocus(h);a->invalidate();return 0;}}
        if(s.entries[s.activeIndex].owner=="T09"){SetFocus(h);a->textPlacing=true;a->textPress=s.view().toDocument(pixel);SetCapture(h);return 0;}
        if(s.entries[s.activeIndex].owner=="T05"&&s.entries[s.activeIndex].command.find("Eraser")==std::string::npos){
            auto point=s.view().toDocument(pixel);
            if((pointerModifiers&kModControl)&&(s.pick(point).valid()||studioio::inside(studioio::selectionBounds(s),point)))a->cloneDragging=true;
        }
        s.cadMarquee=studio_ui::currentSkin().canvas.cadMarquee;
        a->movePreviewPending=false;a->marqueeBackdrop.clear();a->clickHistory=s.history.cursor();a->clickPoint=s.view().toDocument(pixel);a->lastBondClick=false;SetFocus(h);SetCapture(h);a->down=true;a->route(interaction::InputKind::PointerDown,lp);a->error(s.gesture(PointerPhase::Down,s.view().toDocument(pixel),pointerModifiers));
        if(!a->cloneDragging&&s.objectDragActive()&&a->lockedTargets(s.selected,true)){
            s.cancel();a->down=false;a->lockedDrag=true;a->lockDragNotified=false;a->lockedDragStart=pixel;a->invalidate();return 0;}
        if(a->cloneDragging){a->clonePress=s.view().toDocument(pixel);a->cloneDelta=Vec2();a->cloneRefs=s.selected;a->cloneSource=std::make_shared<Session>();auto e=studioio::append(s.doc,a->cloneSource->doc,a->cloneRefs,Vec2(),nullptr);if(!e.ok()){a->cloneDragging=false;a->error(e);}else a->cloneSource->refresh();}break;
    case WM_MOUSEMOVE:
        if(!a->ribbonPinned&&a->ribbonVisible)a->checkAutoRibbonHide();
        if(a->placementPreview){
            a->pointerPixel=pixel;a->placementPointer=s.view().toDocument(pixel);
            a->placementUpdatePending=true;a->requestGestureFrame();return 0;
        }
        if(a->transformDragging&&!a->perspectiveDragging){
            a->pointerPixel=pixel;a->updateSelectionTransform(pixel,pointerModifiers);
            a->requestGestureFrame();return 0;
        }
        if(a->draggingRingOrChain()){
            a->pointerPixel=pixel;a->pointerOverCanvas=true;
            a->insertionPreviewPixel=pixel;a->insertionPreviewPoint=s.view().toDocument(pixel);
            a->insertionPreviewModifiers=pointerModifiers;a->insertionPreviewTool=s.activeIndex;
            a->insertionPreviewPending=true;a->requestGestureFrame();return 0;
        }
        if(a->lockedDrag){
            if(a->lockDragNotified){if(a->lockDragWithBadge)a->showLockBadge();}
            else if(length(pixel-a->lockedDragStart)>=2){a->lockDragNotified=true;a->lockedMoveFeedback();}
            return 0;
        }
        if(a->flowDrag){a->updateFlowDrag(pixel,(wp&MK_SHIFT)!=0,false);return 0;}
        if(a->repeatDragCaption.valid()){a->updateRepeatCaptionDrag(pixel,false);return 0;}
        if(a->perspectiveDragging){a->pointerPixel=pixel;a->updateStructurePerspective(pixel,pointerModifiers);return 0;}
        if(a->virtualBondTool){a->pointerOverCanvas=true;a->pointerPixel=pixel;TRACKMOUSEEVENT track={sizeof(track),TME_LEAVE,h,0};TrackMouseEvent(&track);a->virtualBondGesture(PointerPhase::Move,s.view().toDocument(pixel));a->updateCanvasCursor();return 0;}if(a->electronDragAtom!=kInvalidObjectId){a->updateElectronMarkerDrag(pixel,false);return 0;}a->updateNameLinkTip(s.view().toDocument(pixel));if(a->pan&&!std::getenv("MOLECULE_STUDIO_PAN_LEGACY")){a->pointerPixel=pixel;a->pointerOverCanvas=true;auto v=s.view();v.center=v.center-(pixel-a->panAt)*v.docPerDevice();a->panAt=pixel;s.setView(v);SetCursor(LoadCursorW(0,MAKEINTRESOURCEW(32646)));InvalidateRect(h,0,FALSE);return 0;}if(a->patternPlacing){a->pointerPixel=pixel;a->pointerOverCanvas=true;
        if(std::getenv("MOLECULE_STUDIO_PATTERN_LEGACY")){if(a->patternDragging){a->patternEnd=s.view().toDocument(pixel);a->updatePatternPreview();}a->updateCanvasCursor();a->invalidate();return 0;}
        // Coalesce high-rate pointer input; placement changes only the canvas.
        if(a->patternDragging){a->patternEnd=s.view().toDocument(pixel);a->patternPreviewPending=true;}
        SetCursor(a->canvasCursor(32515));
        if(a->patternDragging||a->crosshairs)InvalidateRect(h,0,FALSE);return 0;}if(a->down&&a->fastMarquee()){
            a->invalidateMarquee(pixel);
            a->pointerPixel=pixel;
            a->error(s.gesture(PointerPhase::Move,s.view().toDocument(pixel),pointerModifiers));
            SetCursor(a->canvasCursor(32512));
            if(a->now()-a->lastMovePaintMs>=16.0)UpdateWindow(h);
            return 0;
        }if(a->down&&s.objectDragActive()&&!a->cloneDragging&&!std::getenv("MOLECULE_STUDIO_MOVE_LEGACY")){a->pointerPixel=pixel;a->movePreviewPoint=s.view().toDocument(pixel);a->movePreviewModifiers=pointerModifiers;a->movePreviewPending=true;SetCursor(LoadCursorW(0,MAKEINTRESOURCEW(32646)));InvalidateRect(h,0,FALSE);/* Bound paint starvation under continuous mouse input. */if(a->now()-a->lastMovePaintMs>=16.0)UpdateWindow(h);return 0;}if(a->fastGraphicTool()&&!a->wrapDragging&&!a->transformDragging&&!a->tableDragPending&&!a->cloneDragging&&!a->textPlacing){
        if(!a->pointerOverCanvas){TRACKMOUSEEVENT track={sizeof(track),TME_LEAVE,h,0};TrackMouseEvent(&track);}a->pointerPixel=pixel;a->pointerOverCanvas=true;a->hover.clear();a->insertionPreviewPixel=pixel;a->insertionPreviewPoint=s.view().toDocument(pixel);a->insertionPreviewModifiers=pointerModifiers;a->insertionPreviewTool=s.activeIndex;a->insertionPreviewPending=true;
        if(a->down)if(auto pen=dynamic_cast<arrows::DrawCurveTool*>(s.entries[s.activeIndex].tool.get()))pen->sample(a->insertionPreviewPoint);
        if(a->down&&dynamic_cast<arrows::ArrowTool*>(s.entries[s.activeIndex].tool.get())){
            a->insertionPreviewPending=false;a->error(s.gesture(PointerPhase::Move,a->insertionPreviewPoint,pointerModifiers));
            a->updateCanvasCursor();InvalidateRect(h,0,FALSE);
            if(a->now()-a->lastMovePaintMs>=16.0)UpdateWindow(h);return 0;
        }
        if(a->down&&s.entries[s.activeIndex].command=="chooseTLCPlateTool"){
            a->requestGestureFrame();return 0;
        }
        a->updateCanvasCursor();InvalidateRect(h,0,FALSE);return 0;
        }if(a->wrapDragging){a->updateTextWrap(pixel);return 0;}if(a->tableDragPending){a->updateTableDrag(pixel,pointerModifiers);return 0;}{const int previousContext=a->shortcutContext();
        if(!a->pointerOverCanvas){TRACKMOUSEEVENT track={sizeof(track),TME_LEAVE,h,0};TrackMouseEvent(&track);}
        a->selectionCursorReset=false;a->pointerOverCanvas=true;a->pointerPixel=pixel;if(a->crosshairs)InvalidateRect(h,nullptr,FALSE);if(a->cloneDragging){a->cloneDelta=s.view().toDocument(pixel)-a->clonePress;if(pointerModifiers&kModShift){if(std::abs(a->cloneDelta.x)>=std::abs(a->cloneDelta.y))a->cloneDelta.y=0;else a->cloneDelta.x=0;}s.ghost.clear();InvalidateRect(h,nullptr,FALSE);return 0;}if(a->textPlacing){s.ghost.clear();PreviewItem r;r.primitive=PreviewPrimitive::Rect;r.points={a->textPress,s.view().toDocument(pixel)};r.style.colorRGBA=0x999999FF;s.ghost.add(r);a->invalidate();return 0;}{auto old=s.input.hotspot();const bool leftButtonHover=!a->hover.empty();a->hover.clear();if(a->pan){auto v=s.view();v.center=v.center-(pixel-a->panAt)*v.docPerDevice();a->panAt=pixel;s.setView(v);}else{a->route(interaction::InputKind::PointerMove,lp);if(a->down)a->error(s.gesture(PointerPhase::Move,s.view().toDocument(pixel),pointerModifiers));if(a->cloneDragging){a->cloneDelta=s.view().toDocument(pixel)-a->clonePress;if(mods()&kModShift){if(std::abs(a->cloneDelta.x)>=std::abs(a->cloneDelta.y))a->cloneDelta.y=0;else a->cloneDelta.x=0;}}}
        const auto current=s.input.hotspot();
        const bool projectionHot=a->projectionCapture(pixel);
        const bool arrowHot=a->arrowHandleAt(pixel,nullptr,pointerModifiers)!=kInvalidObjectId;
        // The marker is anchored to the object's geometry, even as the hit point slides along a bond.
        const bool redraw=old.kind!=current.kind||old.object!=current.object||
            projectionHot||a->projectionWasHot||arrowHot||a->arrowHandleWasHot;
        const bool handleFeedback=projectionHot||a->projectionWasHot||arrowHot||a->arrowHandleWasHot;
        a->projectionWasHot=projectionHot;a->arrowHandleWasHot=arrowHot;
        a->updateCanvasCursor();
        if(a->pan||a->down||leftButtonHover)a->invalidate(a->pan||a->down||redraw);
        else{
            if(redraw&&(handleFeedback||!a->paintCaptureMove()))InvalidateRect(h,nullptr,FALSE);
            if(a->now()-a->lastMovePaintMs>=16.0)UpdateWindow(h);
            // Keyboard routing already uses the live target. Refresh its ribbon hints after a sweep.
            if(previousContext!=a->shortcutContext())SetTimer(h,App::captureHintsTimer,100,nullptr);
        }
        return 0;}}
    case WM_LBUTTONUP:if(a->leftPan){a->leftPan=a->pan=false;ReleaseCapture();a->invalidate();return 0;}if(a->flowDrag){a->updateFlowDrag(pixel,(wp&MK_SHIFT)!=0,true);return 0;}if(a->placementPreview){a->finishTemplateDrag(s.view().toDocument(pixel));return 0;}if(a->lockedDrag){if(!a->lockDragNotified&&length(pixel-a->lockedDragStart)>=2)a->lockedMoveFeedback();a->lockedDrag=false;ReleaseCapture();return 0;}if(a->repeatDragCaption.valid()){a->updateRepeatCaptionDrag(pixel,true);return 0;}if(a->virtualBondTool){a->virtualBondGesture(PointerPhase::Up,s.view().toDocument(pixel));return 0;}if(a->electronDragAtom!=kInvalidObjectId){a->updateElectronMarkerDrag(pixel,true);return 0;}if(a->down&&a->fastGraphicTool()){a->error(s.gesture(PointerPhase::Move,s.view().toDocument(pixel),pointerModifiers));}a->insertionPreviewPending=false;if(a->patternPlacing){if(a->patternDragging)a->finishPatternPlacement(s.view().toDocument(pixel));return 0;}if(a->wrapDragging){a->finishTextWrap(pixel);return 0;}if(a->transformDragging){a->finishSelectionTransform(pixel,pointerModifiers);return 0;}if(a->tableDragPending){a->finishTableDrag(pixel,pointerModifiers);return 0;}if(a->textPlacing){a->textPlacing=false;ReleaseCapture();s.ghost.clear();auto r=s.pick(a->textPress);double wrap=std::abs(s.view().toDocument(pixel).x-a->textPress.x);if(wrap<s.view().deviceRadiusToDocument(8))wrap=0;if(r.kind==ObjectKind::Text){a->openText(r.id);a->textEditor.pointCaret(pixel);}else{auto endpoint=a->textToolTarget(a->textPress,false);if(endpoint!=kInvalidObjectId)a->openText(kInvalidObjectId,endpoint);else{a->textEditor.begin(kInvalidObjectId,kInvalidObjectId,a->textPress,true,wrap);a->textBackdrop.clear();a->status="文字编辑 · Enter / Esc 保存，Shift+Enter 换行";a->invalidate();}}return 0;}
        if(a->cloneDragging){a->route(interaction::InputKind::PointerUp,lp);a->down=false;a->error(a->finishClone(s.view().toDocument(pixel),pointerModifiers));ReleaseCapture();a->invalidate();return 0;}
        if(a->down){a->route(interaction::InputKind::PointerUp,lp);a->down=false;
            Error result;
            ObjectId createdBond=kInvalidObjectId,editedBond=kInvalidObjectId;
            if(s.deferTlcSpotClick()){
                // A first release may belong to a double-click. Deposit only
                // after Windows' double-click interval has elapsed.
                a->tlcClickPending=true;a->tlcClickPoint=s.view().toDocument(pixel);
                a->tlcClickModifiers=pointerModifiers;a->tlcClickDocument=s.doc.id();a->tlcClickSerial=s.serial;a->tlcClickTool=s.activeIndex;
                SetTimer(h,19,GetDoubleClickTime(),nullptr);
            }else result=s.gesture(PointerPhase::Up,s.view().toDocument(pixel),pointerModifiers,&createdBond,&editedBond);
            if(!result.ok()&&result.message=="请先解锁选中的结构"&&s.entries[s.activeIndex].command=="chooseEdittingTool_Eraser"){ReleaseCapture();a->lockedDeleteFeedback();return 0;}
            a->error(result);
            // A plain click with a bond tool sprouts a bond/atom. Remember it so a
            // following double-click on the same endpoint can retract that sprout
            // instead of leaving a stray atom and labelling the wrong one.
            std::string activeCommand=s.entries[s.activeIndex].command;
            bool bondTool=activeCommand.find("chooseBondTool")!=std::string::npos||activeCommand.find("chooseMultipleBondsTool")!=std::string::npos;
            if(bondTool&&!result.ok()){
                ReleaseCapture();
                a->invalidate();
                std::string reason=result.message;
                if(result.code==ErrorCode::DuplicateBond)reason="这两个原子已经有化学键。要修改键级，请直接点击已有的键。";
                else if(result.code==ErrorCode::SelfBond)reason="起点和终点是同一个原子。";
                MessageBoxW(a->h,W(reason).c_str(),L"未能绘制化学键",MB_OK|MB_ICONWARNING);
                return 0;
            }
            if(bondTool&&s.history.cursor()==a->clickHistory+1&&s.history.undoLabel()=="bond.addFromSnap"){
                a->lastBondClick=true;a->lastBondClickHistory=a->clickHistory;a->lastBondClickPoint=a->clickPoint;a->lastBondClickTick=GetTickCount64();
            }
            ReleaseCapture();
            if(result.ok()&&editedBond!=kInvalidObjectId)a->restoreBondCapture(editedBond);
            if(result.ok()&&createdBond!=kInvalidObjectId){
                if(auto bond=s.doc.bonds().alive(createdBond))a->captureBondTip(bond->endAtom);
            }
            if(a->selectionArrowEdit){a->selectionArrowEdit=false;s.activateCommand("chooseSelectionTool_Marquee");}if(s.entries[s.activeIndex].owner=="T09"&&s.createdTextId!=kInvalidObjectId){auto created=s.createdTextId;s.createdTextId=kInvalidObjectId;a->openText(created);}}break;
    case WM_LBUTTONDBLCLK:{a->cancelTlcClick();s.cancel();a->down=false;if(GetCapture()==h)ReleaseCapture();a->cancelTableDrag();if(a->textEditor.active)a->finishText(true);
        auto curvePoint=s.view().toDocument(pixel);
        if(s.entries[s.activeIndex].command=="chooseBondTool_Solid"){
            auto hit=s.pick(curvePoint);
            if(hit.kind==ObjectKind::Bond&&s.doc.bonds().alive(hit.id)){
                a->pointerPixel=pixel;a->pointerOverCanvas=true;
                a->cycleCapturedBond(hit.id);
                return 0;
            }
        }
        if(!s.sourcePath.empty()&&s.sourcePath.size()>=6&&_stricmp(s.sourcePath.c_str()+s.sourcePath.size()-6,".cdxml")==0){
            auto target=s.pick(curvePoint);
            for(const auto& path:s.doc.paths().records()){
                if(!path.isAlive()||path.points.size()!=4)continue;
                ObjectRef ref(ObjectKind::Path,path.id);
                if(target.id!=kInvalidObjectId&&!(target==ref))continue;
                auto raw=s.doc.extensions(ref).findValue("studio.cdxml.graphic");
                if(!raw||raw->find("MoleculeStudioBrushV1=")==std::string::npos)continue;
                Box bounds;for(auto point:path.points)bounds.add(point);
                if(curvePoint.x<bounds.min.x||curvePoint.x>bounds.max.x||curvePoint.y<bounds.min.y||curvePoint.y>bounds.max.y)continue;
                if(s.dirty&&studio_i18n::messageBox(a->h,L"画笔工作区将打开磁盘上已保存的画稿。当前画布的修改会保留在这里。继续吗？",L"编辑笔画",MB_OKCANCEL)!=IDOK)return 0;
                brushworkspace::open(a->h,W(s.sourcePath));return 0;
            }
        }
        if(auto nodes=a->curveNodes()){nodes->insert(s,curvePoint);a->invalidate();return 0;}
        if(s.entries[s.activeIndex].command.find("SelectionTool")!=std::string::npos){
            auto hit=s.pick(curvePoint);
            auto flowTarget=a->arcContextTarget(curvePoint);
            if(flowTarget!=kInvalidObjectId&&!branch_flow::tag(s.doc,flowTarget).empty()){a->showFlowPicker(flowTarget);return 0;}
            if(a->editCycleNode(hit))return 0;
            if(hit.kind==ObjectKind::Path||hit.kind==ObjectKind::Group){
                auto id=arrows::CurveNodes::curveAt(s,curvePoint);
                if(id!=kInvalidObjectId&&s.topLevelRef(ObjectRef(ObjectKind::Path,id))==hit){
                    s.activateCommand("choosePenTool_EditCurve");a->curveNodes()->select(s,id,curvePoint);a->invalidate();return 0;}
            }
        }
        if(a->lastBondClick){
            bool recent=GetTickCount64()-a->lastBondClickTick<=DWORD(GetDoubleClickTime())+80;
            bool sameSpot=core::length(s.view().toDocument(pixel)-a->lastBondClickPoint)<s.view().deviceRadiusToDocument(8);
            bool stillLast=s.history.cursor()==a->lastBondClickHistory+1&&s.history.undoLabel()=="bond.addFromSnap";
            if(recent&&sameSpot&&stillLast){a->error(s.undo());s.refresh();}
            a->lastBondClick=false;
        }
        auto repeatCaption=a->repeatCaptionAt(s.view().toDocument(pixel));
        if(repeatCaption.valid()){
            auto owner=s.topLevelRef(repeatCaption);auto group=s.doc.groups().alive(owner.id);
            if(group && !group->members.empty() && group->members.back()==repeatCaption){
                a->openText(repeatCaption.id);a->textEditor.pointCaret(pixel,true);return 0;
            }
        }
        if(a->tablePick(s.view().toDocument(pixel),true))return 0;if(a->editProjectionEndpoint(s.view().toDocument(pixel)))return 0;auto r=s.pick(s.view().toDocument(pixel));if(r.kind==ObjectKind::Group){auto point=s.view().toDocument(pixel);double radius=s.view().deviceRadiusToDocument(2);auto hits=s.objectsInBox(Box(point-Vec2(radius,radius),point+Vec2(radius,radius)));for(auto hit:hits)if(hit.kind==ObjectKind::Text&&s.topLevelRef(hit)==r){a->openText(hit.id);a->textEditor.pointCaret(pixel,true);return 0;}}if(r62::experimental::isFigureObject(s.doc,r)){r62::experimental::PlateFigure plate;r62::experimental::PlateFrame frame;uint32_t spot=0;if(r62::experimental::readFigureAndFrame(s.doc,r.id,&plate,&frame,0).ok()){auto element=r62::experimental::pickElement(plate,frame,s.view().toDocument(pixel),s.view().deviceRadiusToDocument(8));if(element.kind==r62::experimental::ElementKind::Spot)spot=element.id;}a->tlcSettings(r.id,spot);return 0;}if(r.kind==ObjectKind::Text){a->openText(r.id);a->textEditor.pointCaret(pixel,true);}if(r.kind==ObjectKind::Atom)a->openText(kInvalidObjectId,r.id);}break;
    case WM_MBUTTONDOWN:{
        int drag=studio_ui::currentSkin().canvas.values[5];
        if(a->leftPan||drag==2||drag==4||(drag==1&&!(wp&MK_CONTROL)))return 0;
    }a->cancelTableDrag();if(a->textEditor.active)a->finishText(true);a->pan=true;a->panAt=pixel;s.cancel();SetCapture(h);break;case WM_MBUTTONUP:if(!a->pan||a->leftPan)return 0;a->pan=false;ReleaseCapture();break;
    case WM_CONTEXTMENU:{
        if(a->patternPlacing){a->cancelPatternPlacement();return 0;}
        if(a->down||a->pan)return 0;
        if(auto tool=dynamic_cast<arrows::ArrowTool*>(s.entries[s.activeIndex].tool.get()))if(tool->presetId()==58&&tool->state().active&&tool->state().arcStage>0){s.cancel();a->invalidate();}
        POINT screen={GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
        if(screen.x==-1&&screen.y==-1)GetCursorPos(&screen);
        POINT client=screen;ScreenToClient(h,&client);Vec2 point=s.view().toDocument(Vec2(client.x,client.y));
        auto ellipseRef=s.pick(point);
        const auto repeatRef=a->repeatContextAt(point,ellipseRef);
        const bool inRepeat=repeatRef.valid();
        const ObjectRef stereoText=inRepeat?ObjectRef():stereoCaptionAt(s,point);
        const ObjectId staleName=inRepeat?kInvalidObjectId:a->staleNameAt(point);
        const bool ellipseContext=!inRepeat&&a->catalyticEllipse(ellipseRef);
        ObjectId repeatCount=kInvalidObjectId;
        if(inRepeat){
            repeatCount=s.doc.groups().alive(repeatRef.id)->members.back().id;
            s.selected={repeatRef};
            InvalidateRect(h,nullptr,FALSE);
        }else{
            if(stereoText.valid())s.selected={s.topLevelRef(stereoText)};
            if(ellipseContext)s.selected={ellipseRef};
            const bool clickedCasText=ellipseRef.kind==ObjectKind::Text&&isCasText(fullText(s.doc,ellipseRef.id));
            if(staleName==kInvalidObjectId&&(clickedCasText||
                (canvasCompound(s.doc,ellipseRef)&&!studioio::expanded(s.doc,s.selected).count(ellipseRef))))
                s.selected={ellipseRef};
            if(a->tlcSpotMenu(point,screen))return 0;
            if(a->tableAt(point)!=kInvalidObjectId){a->tableContextMenu(point,screen);return 0;}
        }
        if(!inRepeat&&!a->textEditor.active){
            const auto marker=a->electronMarkerAt(point,3,false,true);
            if(marker.atom!=kInvalidObjectId){
                HMENU menu=CreatePopupMenu();
                studio_i18n::appendMenu(menu,MF_STRING,marker.site==3?1:marker.site==4?2:3,marker.site==3?L"删除孤电子对并补氢":marker.site==4?L"删除自由基或卡宾并补氢":L"删除电荷并补氢");
                const int choice=contextmenu::show(contextmenu::Electron,menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,screen.x,screen.y,0,h,nullptr);
                DestroyMenu(menu);
                if(choice)a->deleteElectronMarker(marker);
                return 0;
            }
        }
        ObjectId target=kInvalidObjectId;double best=1e100;
        if(!inRepeat)for(const auto& atom:s.doc.atoms().records())if(atom.isAlive()&&(validation::ignored(s.doc,atom.id)||validation::overValent(s.doc,atom))){
            auto marker=studio_capture::warningMarker(s.doc,s.view(),atom.id,atom.position);
            const Box bounds=render::geom::computeBounds(marker,marker.style.strokeWidth);
            if(studioio::inside(bounds,point,s.view().deviceRadiusToDocument(3))){double distance=std::hypot(point.x-atom.position.x,point.y-atom.position.y);if(distance<best){best=distance;target=atom.id;}}
        }
        const ObjectId arcTarget=inRepeat?kInvalidObjectId:a->arcContextTarget(point);
        if(target==kInvalidObjectId||staleName!=kInvalidObjectId){
            if(staleName!=kInvalidObjectId)s.selected={s.topLevelRef(ObjectRef(ObjectKind::Text,staleName))};
            else if(arcTarget!=kInvalidObjectId){auto refs=studioio::expanded(s.doc,s.selected);if(!refs.count(ObjectRef(ObjectKind::Arrow,arcTarget)))s.selected={s.topLevelRef(ObjectRef(ObjectKind::Arrow,arcTarget))};}
            // Box-selected content gets a full editing/chemistry context menu.
            if(s.selected.empty()&&(ellipseRef.kind==ObjectKind::Atom||ellipseRef.kind==ObjectKind::Bond))s.selected={ellipseRef};
            if(s.selected.empty()){auto axis=a->projectionAxis(point);if(axis!=kInvalidObjectId){auto edge=s.doc.bonds().alive(axis);for(auto id:projection_molecule::component(s.doc,edge->beginAtom))s.selected.emplace_back(ObjectKind::Atom,id);}else{
                const bool canPaste=studioio::canPaste();
                HMENU menu=CreatePopupMenu();studio_i18n::appendMenu(menu,MF_STRING|(canPaste?MF_ENABLED:MF_GRAYED),1,L"粘贴\tCtrl+V");
                studio_i18n::appendMenu(menu,MF_STRING,204,L"粘贴 InChI 为结构");studio_i18n::appendMenu(menu,MF_STRING,206,L"导入 RXN 反应…");
                contextmenu::ShowContext ctx;ctx.shortcuts[1]=a->shortcutLabelFor("@paste");
                int choice=contextmenu::show(contextmenu::Blank,menu,TPM_RETURNCMD|TPM_RIGHTBUTTON,screen.x,screen.y,0,h,nullptr,&ctx);DestroyMenu(menu);
                if(choice==204)a->chemistryAction("pasteInChI",0);else if(choice==206)a->reactionFile(false);else if(choice==1)a->execute(Button("ctxPaste","粘贴","","@paste"));return 0;
            }}
            auto refs=studioio::expanded(s.doc,s.selected);
            bool structure=false;
            for(auto r:refs)if(r.kind==ObjectKind::Atom||r.kind==ObjectKind::Bond){structure=true;break;}
            HMENU menu=CreatePopupMenu();
            if(staleName!=kInvalidObjectId){
                a->hideNameLinkTip();
                studio_i18n::appendMenu(menu,MF_STRING,187,L"重新命名");
                studio_i18n::appendMenu(menu,MF_STRING,184,L"忽略本次结构变动");
                studio_i18n::appendMenu(menu,MF_SEPARATOR,0,nullptr);
            }
            const bool casText=s.selected.size()==1&&s.selected.front().kind==ObjectKind::Text
                &&isCasText(fullText(s.doc,s.selected.front().id));
            const bool canPaste=studioio::canPaste();
            const bool compoundLabel=s.selected.size()==1&&canvasCompound(s.doc,s.selected.front());
            appendSelectionContextMenu(menu,structure,!s.selected.empty(),false,casText,canPaste,compoundLabel);
            appendCollapseCaption(menu,stereoText);
            if(repeatCount!=kInvalidObjectId){studio_i18n::appendMenu(menu,MF_STRING,183,L"展开重复结构");studio_i18n::appendMenu(menu,MF_STRING,182,L"修改重复次数…");}
            if(structure)studio_i18n::appendMenu(menu,MF_STRING,181,L"3D 结构整理");
            if(ellipseContext)studio_i18n::appendMenu(menu,MF_STRING,80,L"添加催化循环路径…");
            const auto projectionBond=a->projectionAxis(point);
            if(projectionBond!=kInvalidObjectId){HMENU forms=CreatePopupMenu();for(int i=0;i<5;++i)studio_i18n::appendMenu(forms,MF_STRING,70+i,i==0?L"费歇尔投影":i==1?L"锯架式 · 交叉":i==2?L"锯架式 · 重叠":i==3?L"纽曼投影 · 交叉":L"纽曼投影 · 重叠");studio_i18n::appendMenu(menu,MF_POPUP,UINT_PTR(forms),L"转换立体投影");}

            bool stereoCandidate=structure;
            for(auto ref:s.selected){
                if(stereoCandidate)break;
                auto top=s.topLevelRef(ref);
                auto group=top.kind==ObjectKind::Group?s.doc.groups().alive(top.id):nullptr;
                stereoCandidate=group&&isProjectionGroupName(group->label);
            }
            if(structure)studio_i18n::appendMenu(menu,MF_POPUP,UINT_PTR(inspectionMenu()),L"结构分析");
            if(stereoCandidate)studio_i18n::appendMenu(menu,MF_STRING,14,L"标注构型");
            if(arcTarget!=kInvalidObjectId){
                branch_flow::Model flow;
                if(flow.read(s.doc,arcTarget)){
                    if(flow.tips.size()>1)InsertMenuW(menu,0,MF_BYPOSITION|MF_STRING,2962,
                        branch_flow::tag(s.doc,arcTarget)[0]=='A'?L"删除此分支":L"减少一个分支");
                    InsertMenuW(menu,0,MF_BYPOSITION|MF_STRING,2961,L"追加分支箭头");
                    InsertMenuW(menu,0,MF_BYPOSITION|MF_STRING,2963,L"调整箭头数量…");
                }else a->appendArcContextMenu(menu,arcTarget);
            }
            contextmenu::ShowContext ctx;
            ctx.shortcuts[1]=a->shortcutLabelFor("@copy");
            ctx.shortcuts[2]=a->shortcutLabelFor("@cut");
            ctx.shortcuts[contextmenu::selectionPaste]=a->shortcutLabelFor("@paste");
            ctx.shortcuts[3]=a->shortcutLabelFor("@delete");
            ctx.shortcuts[4]=a->shortcutLabelFor("@clean");
            ctx.shortcuts[181]=a->shortcutLabelFor("@clean3d");
            ctx.shortcuts[6]=a->shortcutLabelFor("@structureToName");
            ctx.shortcuts[185]=a->shortcutLabelFor("@copySMILES");
            if(casText)ctx.shortcuts[9]=a->shortcutLabelFor("@nameToStructure");
            if(structure&&!s.selected.empty()){
                a->updateInfo();
                if(a->info.valid&&!a->info.plain.empty()&&a->info.averageMass>0.0){
                    ctx.footerFormula=W(displayFormula(a->info.plain));
                    wchar_t massBuf[48]={};swprintf(massBuf,48,L"%.2f g/mol",a->info.averageMass);
                    ctx.footerMass=massBuf;
                }
            }
            int choice=contextmenu::show(contextmenu::Selection,menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,screen.x,screen.y,0,h,nullptr,&ctx);DestroyMenu(menu);
            if(choice==201)a->exportSelectionSvg();else if(choice==205)a->reactionFile(true);else if(choice==207)a->chargeTable();else if(choice==202||choice==203)a->chemistryAction(choice==202?"copyInChI":"copyInChIKey",0);
            else if(choice==kCollapseStereoCaption)collapseStereoCaption(*a,stereoText);
            else if(choice==185)a->execute(Button("ctxSmiles","结构转 SMILES","","@copySMILES"));
            else if(choice==contextmenu::structureToCas)a->chemistryAction("structureToCas",0);
            else if(choice==187)a->chemistryAction("structureToName",0,staleName);
            else if(choice==184)a->ignoreNameChange(staleName);
            else if(choice==183){s.selected={repeatRef};a->collapseRepeat();}
            else if(choice==182)a->openText(repeatCount);
            else if(choice==181)a->execute(Button("ctxClean3D","3D 结构整理","","@clean3d"));
            else if(choice==80){a->catalyticShape=ellipseRef.id;a->catalyticAction(0);a->catalyticShape=kInvalidObjectId;}
            else if(choice>=70&&choice<=74)a->convertProjection(projectionBond,choice==70?0:choice<73?1:2,choice==72||choice==74?1:0);
            else if(choice==2963)a->showFlowPicker(arcTarget);
            else if(choice==2962)a->branchFlow(-1,arcTarget);
            else if(choice==2961)a->branchFlow(1,arcTarget);
            else if(choice>=40&&choice<=53)a->arcCurvatureAction(arcTarget,choice);
            else if(choice==1)a->execute(Button("ctxCopy","复制","","@copy"));
            else if(choice==kContextCopyPngId)a->execute(Button("ctxCopyPng","复制为 PNG","","@copyPng"));
            else if(choice==2)a->execute(Button("ctxCut","剪切","","@cut"));
            else if(choice==3)a->execute(Button("ctxDelete","删除","","@delete"));
            else if(choice==contextmenu::selectionPaste)a->execute(Button("ctxPaste","粘贴","","@paste"));
            else if(choice>=8201&&choice<=8206)a->fragmentAnalysis(inspectionCommand(choice));
            else if(choice==14)a->execute(Button("ctxStereo","标注构型","","@stereoLabels"));
            else if(choice==4)a->execute(Button("ctxClean","整理结构","","@clean"));
            else if(choice==7)a->execute(Button("ctxTextTidy","文字整理","","@textTidy"));
            else if(choice==kContextBranchDirectionId)a->execute(Button("ctxBranchDirection","换向","","@branchDirection"));
            else if(choice==12)a->execute(Button("ctxUndoTextTidy","撤销文字整理","","@undoTextTidy"));
            else if(choice==9){
                if(casText)a->execute(Button("ctxExpandCas","CAS 号转结构","","@nameToStructure"));
                else a->execute(Button("ctxExpandGroups","展开官能团","","@expandGroups"));
            }
            else if(choice==10)a->execute(Button("ctxCollapseGroups","收起官能团","","@collapseGroups"));
            else if(choice==11)a->showMassCalculator();
            else if(choice==5)a->execute(Button("ctxNmr","预测核磁","","@nmr"));
            else if(choice==6)a->execute(Button("ctxName","结构转命名","","@structureToName"));
            else if(choice==contextmenu::structureToNameZh)a->chemistryAction("structureToNameZh",0);
            if(choice)a->updateCanvasCursor();
            return 0;
        }
        bool ignored=validation::ignored(s.doc,target);HMENU menu=CreatePopupMenu();
        studio_i18n::appendMenu(menu,MF_STRING,ignored?2:1,ignored?L"恢复此原子的价态检查":L"忽略此原子的价态错误");
        int choice=contextmenu::show(contextmenu::Valence,menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,screen.x,screen.y,0,h,nullptr);DestroyMenu(menu);
        if(choice){a->error(s.submit(validation::setIgnored(target,!ignored),"价态提示"));a->status=ignored?"已恢复此原子的价态检查":"已忽略此原子的价态错误 · 右键可恢复";a->invalidate();}
        return 0;
    }
    case WM_MOUSELEAVE:if(!a->down&&s.input.hotspot().valid()&&!s.input.holdingHotspot())a->holdCapture(s.input.hotspot(),true);if(a->virtualBondTool&&!a->down){s.ghost.clear();}if(a->rotationHot){a->rotationHot=false;InvalidateRect(h,0,FALSE);}a->hideNameLinkTip();a->nameLinkTipText.clear();a->pointerOverCanvas=false;if(!a->draggingRingOrChain())a->insertionPreviewPending=false;if(!a->down)if(auto tool=dynamic_cast<arrows::ArrowTool*>(s.entries[s.activeIndex].tool.get()))if(tool->presetId()==49||tool->presetId()==57){s.ghost.clear();s.ghost.mutableHidden().clear();}a->invalidate(false);return 0;
    case WM_MOUSEHWHEEL:case WM_MOUSEWHEEL:{{POINT bandPoint={GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};POINT shellPoint=bandPoint;ScreenToClient(a->h,&shellPoint);float bh=a->tabBandH();float sy=shellPoint.y/a->scale;if(bh>0&&sy>=0.f&&sy<bh){int delta=GET_WHEEL_DELTA_WPARAM(wp);a->host->scrollBy(delta>0?-60.f:60.f);a->layoutTabBand();RECT br={0,0,a->width,int(std::ceil(bh*a->scale))};InvalidateRect(a->h,&br,FALSE);return 0;}if(a->ribbonTabsOverflow&&sy>=App::kTabRowY&&sy<App::kTabRowY+App::kTabRowH){int delta=GET_WHEEL_DELTA_WPARAM(wp);a->scrollRibbonTabsBy(delta>0?-60.f:60.f);a->layout();RECT br={0,int(App::kTabRowY*a->scale),a->width,int(std::ceil((App::kTabRowY+App::kTabRowH)*a->scale))};InvalidateRect(a->h,&br,FALSE);return 0;}}a->cancelTextWrap();a->cancelSelectionTransform();a->cancelTableDrag();if(a->textEditor.active)a->finishText(true);POINT p={GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};ScreenToClient(h,&p);Vec2 pos(p.x,p.y);auto v=s.view();auto anchor=v.toDocument(pos);
        const auto& controls=studio_ui::currentSkin().canvas.values;
        const int action=m==WM_MOUSEHWHEEL?2:controls[(GetKeyState(VK_MENU)&0x8000)?4:(wp&MK_CONTROL)?2:(wp&MK_SHIFT)?3:1];
        const double ticks=double(GET_WHEEL_DELTA_WPARAM(wp))/WHEEL_DELTA;
        if(action==3)return 0;
        if(action){
            const double distance=52*a->scale*v.docPerDevice()*ticks;
            if(action==1)v.center.y-=distance;else v.center.x+=m==WM_MOUSEHWHEEL?distance:-distance;
            s.setView(v);a->updateScrollbars();InvalidateRect(h,nullptr,FALSE);return 0;
        }
        const double nextScale=std::max(.02,std::min(80.,v.scale*std::pow(1.15,controls[6]?-ticks:ticks)));
        ++a->zoomEvents;
        if(nextScale==v.scale)return 0;
        v.scale=nextScale;v.center=v.center+anchor-v.toDocument(pos);s.setView(v);
#ifdef MOLECULE_STUDIO_DX11
        // A wheel gesture is interactive: the renderer may stretch the existing
        // device batch instead of re-tessellating every glyph per notch.  The exact
        // rebuild runs once, 180 ms after the last notch.
        if(a->dx11Renderer)a->dx11Renderer->setInteractive(true);
#endif
        SetTimer(h,7,180,0);
        if(!std::getenv("MOLECULE_STUDIO_ZOOM_LEGACY")){
            // Commit each anchored zoom immediately, but paint bursts at most once
            // per display frame so wheel input can keep up with detailed drawings.
            if(!a->viewportZoomPending){
                a->viewportZoomPending=true;
                const double delay=16.0-(App::now()-a->lastMovePaintMs);
                if(delay<=1.0||!SetTimer(h,20,UINT(std::ceil(delay)),nullptr))InvalidateRect(h,0,FALSE);
            }
            return 0;
        }
        ++a->zoomChromeSyncs;
        }break;
    case WM_TIMER:if(wp==App::captureHintsTimer){KillTimer(h,App::captureHintsTimer);a->invalidate(false);return 0;}if(wp==App::captureTimer){a->expireCapture();return 0;}if(wp==19){a->commitTlcClick();return 0;}
        if(wp==20){KillTimer(h,20);if(a->viewportZoomPending)InvalidateRect(h,0,FALSE);return 0;}
        if(wp==7){KillTimer(h,7);KillTimer(h,20);
#ifdef MOLECULE_STUDIO_DX11
        if(a->dx11Renderer)a->dx11Renderer->setInteractive(false);
#endif
        a->viewportZoomPending=false;++a->zoomChromeSyncs;a->updateCanvasCursor();a->invalidate();return 0;}break;
    case WM_SETCURSOR:if(LOWORD(lp)==HTCLIENT){a->updateCanvasCursor(true);return TRUE;}return DefWindowProcW(h,m,wp,lp);
    case WM_SYSKEYUP:case WM_KEYUP:
        if(wp==VK_MENU&&a->temporaryLasso){
            if(GetCapture()==h)a->lassoReleasePending=true;else a->releaseTemporaryLasso();
            return 0;
        }
        break;
    case WM_SYSKEYDOWN:case WM_KEYDOWN:
        if(!a->textEditor.active&&!a->perspectiveTool){
            int drag=studio_ui::currentSkin().canvas.values[5];
            if(wp==VK_SPACE&&(drag==2||drag==3))return 0;
            if(wp==VK_MENU&&drag==4)return 0;
        }
        if(wp==VK_MENU&&!a->textEditor.active&&!a->perspectiveTool&&!(mods()&kModControl)){
            if(a->temporaryLasso){a->lassoReleasePending=false;return 0;}
            if(GetCapture()==nullptr&&s.entries[s.activeIndex].command=="chooseSelectionTool_Marquee"){
                a->temporaryLasso=s.activateCommand("chooseSelectionTool_Lasso");a->updateCanvasCursor();a->invalidate();return 0;
            }
        }
        // An open in-place caption owns the keyboard even when the canvas is the
        // focus window (a ribbon tool button or a redirected shell key leaves it
        // there): every key, Space above all, goes to the editor instead of a
        // tool shortcut. Space only switches to the marquee tool when nothing is
        // being edited.
        if(a->textEditor.active){studio_i18n::sendMessage(a->edit,m,wp,lp);return 0;}
        if(m==WM_KEYDOWN&&mods()==0)if(auto nodes=a->curveNodes()){
            if(wp==VK_DELETE||wp==VK_BACK){if(!a->down)nodes->remove(s);a->invalidate();return 0;}
            if(wp==VK_ESCAPE||wp==VK_RETURN){
                bool cancelDrag=wp==VK_ESCAPE&&a->down&&nodes->dragging();s.cancel();a->down=false;
                if(GetCapture()==h)ReleaseCapture();
                if(!cancelDrag)s.activateCommand("chooseSelectionTool_Marquee");
                a->updateCanvasCursor();a->invalidate();return 0;}
        }
        if(a->captureUntil&&GetTickCount64()>=a->captureUntil)a->expireCapture();
        if(m==WM_KEYDOWN&&mods()==0&&a->navigateCapture(UINT(wp)))return 0;
        if(m==WM_KEYDOWN&&wp==VK_DELETE&&mods()==0&&!a->down&&a->guardLockedDelete(s.selected))return 0;
        if(m==WM_KEYDOWN&&wp==VK_DELETE&&mods()==0&&!a->down&&a->pointerOverCanvas&&a->deleteTlcSpotAt(s.view().toDocument(a->pointerPixel)))return 0;
        if(m==WM_KEYDOWN&&wp==VK_DELETE&&mods()==0&&!a->down&&a->deleteSelectedElectronMarker())return 0;
        if(m==WM_KEYDOWN&&wp==VK_DELETE&&mods()==0&&!a->down&&a->pointerOverCanvas&&s.selected.empty()){
            const auto marker=a->electronMarkerAt(s.view().toDocument(a->pointerPixel),3,false,true);
            if(marker.atom!=kInvalidObjectId){a->deleteElectronMarker(marker);return 0;}
        }
        if(m==WM_KEYDOWN&&wp=='R'&&!(mods()&(kModControl|kModAlt))&&a->pointerOverCanvas&&!a->down){
            s.input.refreshHotspot(&s);
            const auto spot=a->shortcutSpot();
            auto id=spot.kind==interaction::HotspotKind::Atom?spot.object.id:kInvalidObjectId;
            if(id!=kInvalidObjectId&&s.doc.incidentBonds(id).size()==1){
                a->insertionPreviewPending=false;auto base=nicknames::labelCommand(id,"R");auto result=s.submit(Command("末端 R 基团",kInvalidateStructure|kInvalidateSemantics|kInvalidateAppearance,[id,base](CommandContext& c)mutable{auto result=base.execute(c);if(!result.ok())return result;auto sem=c.document.atoms().alive(id)->semantics;sem.showLabel=true;auto e=c.document.setAtomSemantics(id,sem);if(e.ok())e=c.document.setAtomLabel(id,"R");return e.ok()?CommandResult::success():CommandResult::fail(e.code,e.message);}),"末端 R 基团");a->error(result);if(result.ok())a->restoreEditedTarget(spot.object);a->swallowHotkeyChar=true;a->status="已将末端标为 R 基团 · 可撤销";a->invalidate();return 0;
            }
        }
        a->swallowHotkeyChar=false;
        if(a->tabHotkey(m,wp))return 0;
        if(wp==VK_F9){a->showOcsr();return 0;}
        if(wp==VK_ESCAPE&&a->leftToolbar.flyoutOpen()){a->leftToolbar.closeFlyout(true);return 0;}
        if(a->perspectiveTool&&(wp==VK_ESCAPE||(wp==VK_SPACE&&mods()==0))){
            a->perspectiveTool=false;
            a->cancelSelectionTransform();
            a->status="框选工具";
        }
        if(wp==VK_ESCAPE&&a->patternPlacing){a->cancelPatternPlacement();return 0;}
        if(wp==VK_ESCAPE&&a->virtualBondTool){a->virtualBondTool=false;a->virtualBondOrigin=kInvalidObjectId;a->down=false;if(GetCapture()==h)ReleaseCapture();s.ghost.clear();a->updateCanvasCursor();a->invalidate();return 0;}
        if(wp==VK_ESCAPE&&a->equivalencePlacement){a->equivalencePlacement=false;a->updateCanvasCursor();a->invalidate();return 0;}
        if(wp==VK_ESCAPE&&a->partialChargePlacement){a->partialChargePlacement=0;a->updateCanvasCursor();a->invalidate();return 0;}
        if(wp==VK_ESCAPE&&a->flowDrag){a->flowDrag.reset();ReleaseCapture();a->invalidate();return 0;}
        if(wp==VK_ESCAPE&&a->repeatDragCaption.valid()){a->cancelRepeatCaptionDrag();return 0;}
        if(wp==VK_ESCAPE&&a->electronDragAtom!=kInvalidObjectId){a->cancelElectronMarkerDrag();a->selectedElectronMarker={};return 0;}
        if(wp==VK_ESCAPE&&a->radicalPlacing){a->radicalPlacing=false;a->status="已取消自由基";a->updateCanvasCursor();a->invalidate();return 0;}
        if(wp==VK_ESCAPE&&a->bioPlacing){a->cancelBioPlacement();return 0;}
        if(wp==VK_ESCAPE&&a->ringPlacing){a->cancelRingPlacement();return 0;}
        if(wp==VK_ESCAPE&&a->phenalenePlacing){a->cancelPhenalenePlacement();return 0;}
        if(wp==VK_ESCAPE&&a->wrapDragging){a->cancelTextWrap();return 0;}if(wp==VK_ESCAPE&&a->transformDragging){a->cancelSelectionTransform();return 0;}
        if(wp==VK_ESCAPE||(wp==VK_SPACE&&mods()==0&&!a->textEditor.active)){a->inspectionMarks.clear();a->cancelTlcClick();a->selectedElectronMarker={};a->radicalPlacing=false;a->cancelTableDrag();s.cancel();s.selected.clear();s.activateCommand("chooseSelectionTool_Marquee");a->down=a->pan=a->cloneDragging=a->selectionArrowEdit=a->textPlacing=false;a->cloneSource.reset();a->selectionCursorReset=true;if(GetCapture()==h)ReleaseCapture();a->updateCanvasCursor();a->invalidate();return 0;}
        if(a->shortcut(UINT(wp),mods(),false,(lp&(1<<30))!=0)){a->updateCanvasCursor();return 0;}
        if(wp==VK_ESCAPE){s.cancel();s.activateCommand("chooseSelectionTool_Marquee");a->down=a->pan=a->cloneDragging=a->selectionArrowEdit=a->textPlacing=false;a->cloneSource.reset();a->selectionCursorReset=true;if(GetCapture()==h)ReleaseCapture();a->updateCanvasCursor();}
        else if((mods()&(kModControl|kModAlt))||(wp>=VK_F5&&wp<=VK_F10)){if(m==WM_SYSKEYDOWN&&wp==VK_F4)return DefWindowProcW(h,m,wp,lp);return 0;}
        else a->route(interaction::InputKind::KeyDown,0,uint32_t(wp),(lp&(1<<30))!=0);break;
    case WM_CHAR:if(a->swallowHotkeyChar){a->swallowHotkeyChar=false;return 0;}if(a->textEditor.active){studio_i18n::sendMessage(a->edit,WM_CHAR,wp,lp);return 0;}if(wp>32&&wp!=127&&!(mods()&kModControl)){if(a->pointerOverCanvas&&!a->bioPlacing&&!a->ringPlacing&&!a->patternPlacing&&!a->radicalPlacing&&!a->virtualBondTool&&a->editProjectionEndpoint(s.view().toDocument(a->pointerPixel))){a->textEditor.select(0,-1);studio_i18n::sendMessage(a->edit,WM_CHAR,wp,lp);return 0;}a->route(interaction::InputKind::Character,0,uint32_t(wp),(lp&(1<<30))!=0);if(a->textEditor.active)studio_i18n::sendMessage(a->edit,WM_CHAR,wp,lp);else if(s.entries[s.activeIndex].owner=="T09"){auto atom=a->textToolTarget(s.view().toDocument(a->pointerPixel),true);if(atom!=kInvalidObjectId){a->openText(kInvalidObjectId,atom);studio_i18n::sendMessage(a->edit,WM_CHAR,wp,lp);}}}break;
    case WM_KILLFOCUS:case WM_CAPTURECHANGED:a->leftPan=false;if(a->flowDrag){a->flowDrag.reset();if(GetCapture()==h)ReleaseCapture();InvalidateRect(h,nullptr,FALSE);}if(a->placementPreview)a->clearTemplateDrag();a->lockedDrag=false;a->cancelRepeatCaptionDrag();if(m==WM_KILLFOCUS)s.input.releaseHotspot();if(m==WM_KILLFOCUS||a->lassoReleasePending)a->releaseTemporaryLasso();a->cancelElectronMarkerDrag();a->insertionPreviewPending=false;if(a->patternDragging)a->cancelPatternPlacement();a->cancelTextWrap();a->cancelSelectionTransform();a->cancelTableDrag();if(a->down||a->pan){s.cancel();a->down=a->pan=a->cloneDragging=a->selectionArrowEdit=false;a->cloneSource.reset();}break;
    case WM_ERASEBKGND:return 1;case WM_PAINT:{double start=App::now();PAINTSTRUCT ps;BeginPaint(h,&ps);bool preview=false;
#ifdef MOLECULE_STUDIO_DX11
        if(a->liveSizing&&a->dx11Renderer){RECT bounds;GetClientRect(h,&bounds);preview=a->dx11Renderer->presentPreview(ps.hdc,bounds.right,bounds.bottom);if(preview)++a->resizePreviews;}
#endif
        if(a->pageBrush.drag&&!preview){
            RECT r;GetClientRect(h,&r);auto& frame=a->brushBackdrop;
            auto& composite=a->brushComposite;
            if(frame.allocate(ps.hdc,r.right,r.bottom)&&composite.allocate(ps.hdc,r.right,r.bottom)){
                if(!frame.valid||frame.serial!=s.serial||frame.viewSerial!=s.viewSerial){
                    a->render(true,frame.memory);
                    frame.valid=true;frame.serial=s.serial;frame.viewSerial=s.viewSerial;
                }
                if(BitBlt(composite.memory,0,0,r.right,r.bottom,frame.memory,0,0,SRCCOPY)){
                    pagebrush::preview(composite.memory,a->pageBrush,s);
                    preview=BitBlt(ps.hdc,0,0,r.right,r.bottom,composite.memory,0,0,SRCCOPY)!=FALSE;
                }
            }
        }else if(!a->pageBrush.drag){a->brushBackdrop.clear();a->brushComposite.clear();}
        if(!preview){
            a->render(true,a->fastMarquee()?ps.hdc:nullptr);
            if(a->pageBrush.drag)pagebrush::preview(ps.hdc,a->pageBrush,s);
        }
        if(a->down&&s.entries[s.activeIndex].command=="chooseAlkaneTool_Snaking_Chain"){
            auto tool=dynamic_cast<rings_chains::ChainTool*>(s.entries[s.activeIndex].tool.get());
            if(tool&&tool->pendingPlan().valid){
                const auto& plan=tool->pendingPlan();auto start=s.doc.atoms().alive(plan.originAtom);
                int count=int(plan.atoms.size())+(!start||start->element==6);
                RECT client;GetClientRect(h,&client);float dpi=GetDpiForWindow(h)/96.f;
                Graphics g(ps.hdc);g.ScaleTransform(dpi,dpi);
                float x=std::max(0.f,std::min(float(a->pointerPixel.x/dpi+16),client.right/dpi-60));
                float y=std::max(0.f,std::min(float(a->pointerPixel.y/dpi+16),client.bottom/dpi-30));
                RectF r(x,y,60,30);SolidBrush bg(Color(255,24,72,132));g.FillRectangle(&bg,r);
                txt(g,"C"+std::to_string(count),r,19,Color::White,true,true);
            }
        }
        EndPaint(h,&ps);++a->canvasPaints;a->canvasMs+=App::now()-start;return 0;}
    default:return DefWindowProcW(h,m,wp,lp);}
    a->updateCanvasCursor();a->invalidate();return 0;
}
#include "ai_live_bridge.hpp"
LRESULT CALLBACK windowProc(HWND h,UINT m,WPARAM wp,LPARAM lp){auto a=(App*)GetWindowLongPtrW(h,GWLP_USERDATA);if(m==WM_NCCREATE){a=(App*)((CREATESTRUCTW*)lp)->lpCreateParams;a->h=h;SetWindowLongPtrW(h,GWLP_USERDATA,(LONG_PTR)a);}if(!a)return DefWindowProcW(h,m,wp,lp);
    if(m==WM_COPYDATA)return aiLiveMessage(*a,reinterpret_cast<const COPYDATASTRUCT*>(lp));
    if(a->reviewEditor){
        if(m==WM_NCHITTEST)return HTCLIENT;
        if(m==WM_PAINT){PAINTSTRUCT ps;HDC dc=BeginPaint(h,&ps);FillRect(dc,&ps.rcPaint,(HBRUSH)GetStockObject(WHITE_BRUSH));EndPaint(h,&ps);return 0;}
        if(m==WM_ERASEBKGND)return 1;
        if(m==WM_CLOSE){DestroyWindow(h);return 0;}
        if(m==WM_COMMAND&&LOWORD(wp)>=410&&LOWORD(wp)<414){
            const int flags[]={kBold,kItalic,kSubscript,kSuperscript};
            a->execute(Button("review.text","","","@flag",flags[LOWORD(wp)-410]));return 0;
        }
        if(m==WM_LBUTTONDOWN||m==WM_LBUTTONUP||m==WM_LBUTTONDBLCLK||m==WM_MOUSEMOVE||m==WM_MOUSELEAVE||m==WM_RBUTTONUP)
            return DefWindowProcW(h,m,wp,lp);
    }
    switch(m){
    case WM_NCCALCSIZE:if(wp){if(IsZoomed(h)){MONITORINFO monitor={};monitor.cbSize=sizeof(monitor);if(GetMonitorInfoW(MonitorFromWindow(h,MONITOR_DEFAULTTONEAREST),&monitor))((NCCALCSIZE_PARAMS*)lp)->rgrc[0]=monitor.rcWork;}return 0;}break;
    case WM_NCHITTEST:{POINT point={GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};ScreenToClient(h,&point);RECT client;GetClientRect(h,&client);
        int edge=int(7*a->scale);bool ring=!IsZoomed(h)&&(point.x<edge||point.x>=client.right-edge||point.y<edge||point.y>=client.bottom-edge);
        float x=point.x/a->scale,y=point.y/a->scale;
        if(a->tabChild){
            // The shell covers the frame's whole client area.  The border ring and
            // the empty caption band must reach the same-thread tab host, or the
            // frame never enters the native sizing loop and never sees a caption
            // double-click; buttons, tabs and the information card stay CLIENT.
            bool control=false;
            if(y<App::kTitleBandH){for(const auto& b:a->quick)if(b.r.Contains(x,y))control=true;for(const auto& b:a->windowControls)if(b.r.Contains(x,y))control=true;
                if(a->infoCardAt(x,y)||(a->workspaceEdit&&IsWindowVisible(a->workspaceEdit)&&a->infoRect.Contains(x,y)))control=true;
                if(a->host&&!control){auto bandHit=a->host->hitBand(x,y);control=!bandHit.kind.empty();}}
            if(control)return HTCLIENT;
            return (ring||y<App::kTitleBandH)?HTTRANSPARENT:HTCLIENT;
        }
        if(ring){bool left=point.x<edge,right=point.x>=client.right-edge,top=point.y<edge,bottom=point.y>=client.bottom-edge;
            if(top&&left)return HTTOPLEFT;if(top&&right)return HTTOPRIGHT;if(bottom&&left)return HTBOTTOMLEFT;if(bottom&&right)return HTBOTTOMRIGHT;
            if(left)return HTLEFT;if(right)return HTRIGHT;if(top)return HTTOP;if(bottom)return HTBOTTOM;}
        if(y<App::kTitleBandH){for(const auto& b:a->quick)if(b.r.Contains(x,y))return HTCLIENT;for(const auto& b:a->windowControls)if(b.r.Contains(x,y))return HTCLIENT;if(a->infoCardAt(x,y)||(a->workspaceEdit&&IsWindowVisible(a->workspaceEdit)&&a->infoRect.Contains(x,y)))return HTCLIENT;return HTCAPTION;}return HTCLIENT;}
    case WM_NCMOUSEMOVE:
        if(wp==HTCAPTION||wp==HTTOP){
            POINT pt={GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
            ScreenToClient(h,&pt);
            a->noteTopPointerMove(pt.x/a->scale,pt.y/a->scale,true);
        }
        break;
    case WM_MEASUREITEM:{auto item=(MEASUREITEMSTRUCT*)lp;if(item->CtlType==ODT_MENU){item->itemWidth=UINT((item->itemData>=3000&&item->itemData<3210?100:254)*a->scale);item->itemHeight=UINT(34*a->scale);return TRUE;}break;}
    case WM_DRAWITEM:if(a->paintWorkspaceRow(*reinterpret_cast<const DRAWITEMSTRUCT*>(lp))||a->drawTextSwatch((DRAWITEMSTRUCT*)lp)||a->drawShapeItem((DRAWITEMSTRUCT*)lp)||a->drawGraphicStyleItem((DRAWITEMSTRUCT*)lp)||a->drawArrowMenuItem((DRAWITEMSTRUCT*)lp))return TRUE;break;
    case WM_ENTERSIZEMOVE:if(a->leftToolbar.flyoutOpen())a->leftToolbar.closeFlyout(false);a->liveSizing=true;return 0;
    case WM_EXITSIZEMOVE:KillTimer(h,71);a->liveSizing=false;a->resizePending=false;if(a->canvas){a->layout();a->invalidate();}return 0;
    case WM_MOVE:if(a->leftToolbar.flyoutOpen())a->leftToolbar.closeFlyout(false);break;
    case WM_SHOWWINDOW:if(!wp&&a->leftToolbar.flyoutOpen())a->leftToolbar.closeFlyout(false);break;
    case WM_SIZE:if(a->leftToolbar.flyoutOpen())a->leftToolbar.closeFlyout(false);if(wp==SIZE_MINIMIZED)return 0;if(a->canvas){if(a->liveSizing){if(!a->resizePending){a->resizePending=true;SetTimer(h,71,33,0);}}else{a->layout();a->invalidate();}}return 0;
    case WM_GETMINMAXINFO:{auto p=(MINMAXINFO*)lp;MONITORINFO monitor={};monitor.cbSize=sizeof(monitor);if(GetMonitorInfoW(MonitorFromWindow(h,MONITOR_DEFAULTTONEAREST),&monitor)){p->ptMaxPosition.x=monitor.rcWork.left-monitor.rcMonitor.left;p->ptMaxPosition.y=monitor.rcWork.top-monitor.rcMonitor.top;p->ptMaxSize.x=monitor.rcWork.right-monitor.rcWork.left;p->ptMaxSize.y=monitor.rcWork.bottom-monitor.rcWork.top;}int minW=int(800*a->scale),minH=int(500*a->scale);if(p->ptMaxSize.x>0)minW=std::min(minW,int(p->ptMaxSize.x*3/4));if(p->ptMaxSize.y>0)minH=std::min(minH,int(p->ptMaxSize.y*3/4));p->ptMinTrackSize.x=minW;p->ptMinTrackSize.y=minH;if(a->testing){p->ptMaxTrackSize.x=8192;p->ptMaxTrackSize.y=8192;}return 0;}
    case WM_DPICHANGED:{a->scale=HIWORD(wp)/96.f;auto r=(RECT*)lp;SetWindowPos(h,0,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOZORDER);a->layout();return 0;}
    case WM_ERASEBKGND:return 1;
    case WM_PAINT:{
        double start=App::now();
        HRGN update=CreateRectRgn(0,0,0,0);GetUpdateRgn(h,update,FALSE);
        PAINTSTRUCT ps;HDC dc=BeginPaint(h,&ps);
        const bool dockVisible=a->ai.docked&&IsWindowVisible(a->ai.hwnd);
        // Never allocate or rasterize a full-screen bitmap behind the GL child.
        // Paint the ribbon, status bar and narrow canvas margins separately.
        RECT corner={};
        if(a->hbar&&a->vbar){RECT hb,vb;GetWindowRect(a->hbar,&hb);GetWindowRect(a->vbar,&vb);corner=RECT{hb.right,hb.top,vb.right,hb.bottom};MapWindowPoints(HWND_DESKTOP,h,(POINT*)&corner,2);}
        RECT dockGap={};
        if(dockVisible){
            RECT dock,scroll;GetWindowRect(a->ai.hwnd,&dock);GetWindowRect(a->vbar,&scroll);
            dockGap={scroll.right,scroll.top,dock.left,dock.bottom};
            MapWindowPoints(HWND_DESKTOP,h,(POINT*)&dockGap,2);
        }
        RECT bands[]={{0,0,a->width,a->top},{0,a->height-int(a->footerHeight()*a->scale),a->width,a->height},
            {0,a->top,a->leftGutterPx(),a->height-int(a->footerHeight()*a->scale)},
            {a->width-int(16*a->scale),a->top,a->width,a->height-int(a->footerHeight()*a->scale)},corner,dockGap};
        if(dockVisible){
            // Only clear space exposed by a moving dock. The buffered bands
            // already paint their own background and must stay visible until blitted.
            int saved=SaveDC(dc);
            if(saved){
                int clip=SIMPLEREGION;
                for(const RECT& band:bands){
                    if(IsRectEmpty(&band))continue;
                    clip=ExcludeClipRect(dc,band.left,band.top,band.right,band.bottom);
                    if(clip==NULLREGION||clip==ERROR)break;
                }
                if(clip!=NULLREGION&&clip!=ERROR){
                    SetDCBrushColor(dc,RGB(paper.GetR(),paper.GetG(),paper.GetB()));
                    FillRect(dc,&ps.rcPaint,(HBRUSH)GetStockObject(DC_BRUSH));
                }
                RestoreDC(dc,saved);
            }
        }
        Graphics dest(dc);dest.SetPageUnit(UnitPixel);
        for(size_t i=0;i<sizeof(bands)/sizeof(bands[0]);++i){const RECT& band=bands[i];RECT dirty;HRGN part=CreateRectRgnIndirect(&band);CombineRgn(part,part,update,RGN_AND);int kind=GetRgnBox(part,&dirty);DeleteObject(part);if(kind==NULLREGION||kind==ERROR)continue;
            int width=dirty.right-dirty.left,height=dirty.bottom-dirty.top;if(width<=0||height<=0)continue;
            Bitmap buffer(width,height,PixelFormat32bppARGB);
            {Graphics g(&buffer);g.SetPageUnit(UnitPixel);g.TranslateTransform(float(-dirty.left),float(-dirty.top));a->paint(g,i==0,i==1);}
            if(i!=1&&studio_ui::skinColors().style==studio_ui::SkinStyle::Night)studio_ui::cadChrome(buffer);
            if(i==0)a->compositeTitleIcon(buffer,dirty);
            dest.DrawImage(&buffer,Rect(dirty.left,dirty.top,width,height),0,0,width,height,UnitPixel);
        }
        DeleteObject(update);EndPaint(h,&ps);++a->shellPaints;a->shellMs+=App::now()-start;return 0;}
    case WM_CTLCOLOREDIT:
        if((HWND)lp==a->workspaceEdit&&a->workspaceEdit){
            const HWND focus=GetFocus();
            const bool active=focus==a->workspaceEdit||focus==a->workspaceList||
                (a->workspacePanel&&IsWindowVisible(a->workspacePanel));
            if(studio_ui::skinColors().style==studio_ui::SkinStyle::Night){
                SetTextColor((HDC)wp,RGB(230,235,241));SetBkColor((HDC)wp,RGB(42,50,63));
                SetDCBrushColor((HDC)wp,RGB(42,50,63));return (LRESULT)GetStockObject(DC_BRUSH);
            }
            SetTextColor((HDC)wp,RGB(32,43,61));
            if(active){
                SetBkColor((HDC)wp,RGB(255,255,255));
                return reinterpret_cast<LRESULT>(GetStockObject(WHITE_BRUSH));
            }
            static HBRUSH workspaceIdleBrush=CreateSolidBrush(RGB(248,250,253));
            SetBkColor((HDC)wp,RGB(248,250,253));
            return reinterpret_cast<LRESULT>(workspaceIdleBrush);
        }
        break;
    case WM_SETCURSOR:if(LOWORD(lp)==HTCLIENT){POINT p;GetCursorPos(&p);ScreenToClient(h,&p);float cx=p.x/a->scale,cy=p.y/a->scale;if(a->workspaceEdit&&IsWindowVisible(a->workspaceEdit)&&a->workspaceClearRect.Width>0.f&&a->workspaceClearRect.Contains(cx,cy)){SetCursor(LoadCursorW(0,MAKEINTRESOURCEW(32649)));return TRUE;}if(a->infoCardAt(cx,cy)&&(!a->modelPanel.hwnd||a->modelPanel.editableMeasurement())){SetCursor(LoadCursorW(0,MAKEINTRESOURCEW(32649)));return TRUE;}}break;
    case WM_MOUSEMOVE:{TRACKMOUSEEVENT track={sizeof(track),TME_LEAVE,h,0};TrackMouseEvent(&track);float x=GET_X_LPARAM(lp)/a->scale,y=GET_Y_LPARAM(lp)/a->scale;float bandHNow=a->tabBandH();
        a->noteTopPointerMove(x,y,false);
        {const bool overClear=a->workspaceEdit&&IsWindowVisible(a->workspaceEdit)&&a->workspaceClearRect.Width>0.f&&a->workspaceClearRect.Contains(x,y);
         if(overClear!=a->workspaceClearHover){a->workspaceClearHover=overClear;RECT ir={int(a->infoRect.X*a->scale)-2,int(a->infoRect.Y*a->scale)-2,int(std::ceil(a->infoRect.GetRight()*a->scale))+2,int(std::ceil(a->infoRect.GetBottom()*a->scale))+2};InvalidateRect(h,&ir,FALSE);}}
        if(a->ringHoldPending&&!a->ringButtonAt(x,y)&&(std::abs(x-a->ringHoldPoint.x)>8.f||std::abs(y-a->ringHoldPoint.y)>8.f)){KillTimer(h,4);a->ringHoldPending=false;}if(a->arrowHoldPending&&!a->arrowButtonAt(x,y)&&!a->chairButtonAt(x,y)&&(std::abs(x-a->arrowHoldPoint.x)>8.f||std::abs(y-a->arrowHoldPoint.y)>8.f)){KillTimer(h,3);a->arrowHoldPending=false;}
        auto bandDirty=[&](){if(bandHNow>0){RECT br={0,0,a->width,int(std::ceil(bandHNow*a->scale))};InvalidateRect(h,&br,FALSE);}};
        if(bandHNow>0&&y<bandHNow&&x>=a->host->tabsLeft&&x<=a->host->tabsRight){auto bandHit=a->host->hitBand(x,y);std::string band=bandHit.kind;if(band=="tab"||band=="close")band+=":"+std::to_string(bandHit.index);if(band!=a->hover){a->hideToolTip();a->hover=band;if(a->host)a->host->hover=band;bandDirty();KillTimer(h,2);if(a->host)a->host->hideTip();if(band.rfind("tab:",0)==0||band.rfind("close:",0)==0)SetTimer(h,2,450,0);}return 0;}
        if(bandHNow>0&&(a->hover=="plus"||a->hover=="list"||a->hover=="scrollLeft"||a->hover=="scrollRight"||a->hover.rfind("tab:",0)==0||a->hover.rfind("close:",0)==0)){a->hover.clear();if(a->host)a->host->hover.clear();bandDirty();KillTimer(h,2);if(a->host)a->host->hideTip();}
        std::string label;for(const auto& item:a->compactMenus)if(item.first.Contains(x,y))label="more:"+std::to_string(item.second);for(auto& gr:a->visibleGroups())for(auto& b:gr.items)if(b.r.Contains(x,y))label=b.id;for(auto& b:a->quick)if(b.r.Contains(x,y))label=b.id;if(!a->ribbonTab)for(auto& b:a->chemistryQuick)if(b.r.Contains(x,y))label=b.id;for(auto& b:a->windowControls)if(b.r.Contains(x,y))label=b.id;if(a->ribbonTabsOverflow&&a->ribbonTabScrollLeft.Contains(x,y))label="ribbonTabScrollLeft";else if(a->ribbonTabsOverflow&&a->ribbonTabScrollRight.Contains(x,y))label="ribbonTabScrollRight";else for(auto& b:a->ribbonTabs){if(b.arg==3&&!a->aiTabVisible)continue;if(b.arg!=3&&(x<a->ribbonTabsLeft||x>a->ribbonTabsClipRight))continue;if(b.r.Contains(x,y))label=b.id;}if(a->infoCardAt(x,y))label="molecule-info";if(a->arrowToolPreview.Contains(x,y))label="graphics.arrowTool";if(label!=a->hover){auto previous=a->hover;a->hideToolTip();a->hover=label;if(!label.empty())SetTimer(h,13,310,nullptr);a->repaintHover(previous);}return 0;}
    case WM_MOUSELEAVE:{auto previous=a->hover;if(a->workspaceClearHover){a->workspaceClearHover=false;RECT ir={int(a->infoRect.X*a->scale)-2,int(a->infoRect.Y*a->scale)-2,int(std::ceil(a->infoRect.GetRight()*a->scale))+2,int(std::ceil(a->infoRect.GetBottom()*a->scale))+2};InvalidateRect(h,&ir,FALSE);}a->hideToolTip();float bandHLeave=a->tabBandH();KillTimer(h,4);a->ringHoldPending=false;KillTimer(h,3);a->arrowHoldPending=false;a->hover.clear();if(a->host)a->host->hover.clear();KillTimer(h,2);if(a->host)a->host->hideTip();a->repaintHover(previous);if(bandHLeave>0){RECT br={0,0,a->width,int(std::ceil(bandHLeave*a->scale))};InvalidateRect(h,&br,FALSE);}a->checkAutoRibbonHide();return 0;}
    case WM_LBUTTONDOWN:{float x=GET_X_LPARAM(lp)/a->scale,y=GET_Y_LPARAM(lp)/a->scale;if(!a->infoCardAt(x,y)&&a->workspaceEdit&&IsWindowVisible(a->workspaceEdit)&&a->infoRect.Contains(x,y)){if(a->workspaceClearRect.Width>0.f&&a->workspaceClearRect.Contains(x,y))a->clearWorkspaceSearch();else a->focusWorkspaceSearch();return 0;}a->hideWorkspaceResults();if(a->leftToolbar.flyoutOpen())a->leftToolbar.closeFlyout(false);bool expandClick=false;for(const auto& b:a->chemistryQuick)if(b.cmd=="@expandGroups"&&b.r.Contains(x,y))expandClick=true;if(!expandClick)a->expandPending=false;float bh=a->tabBandH();a->ringHoldPending=false;a->ringHoldFired=false;if(a->ringButtonAt(x,y)){a->ringHoldPending=true;a->ringHoldPoint=Vec2(x,y);SetTimer(h,4,500,0);}a->arrowHoldPending=false;a->arrowHoldFired=false;if(a->arrowButtonAt(x,y)||a->chairButtonAt(x,y)){a->arrowHoldPending=true;a->arrowHoldPoint=Vec2(x,y);SetTimer(h,3,500,0);}bool onControl=false;for(auto& b:a->quick)if(b.r.Contains(x,y))onControl=true;for(auto& b:a->windowControls)if(b.r.Contains(x,y))onControl=true;if(a->ribbonTabsOverflow&&(a->ribbonTabScrollLeft.Contains(x,y)||a->ribbonTabScrollRight.Contains(x,y)))onControl=true;for(auto& t:a->ribbonTabs)if((t.arg!=3||a->aiTabVisible)&&(t.arg==3||(x>=a->ribbonTabsLeft&&x<=a->ribbonTabsClipRight))&&t.r.Contains(x,y))onControl=true;if(a->infoCardAt(x,y))onControl=true;if(bh>0&&y<bh&&x>=a->host->tabsLeft&&x<=a->host->tabsRight){auto hit=a->host->hitBand(x,y);if(!hit.kind.empty()){KillTimer(h,2);a->host->hideTip();a->host->bandClick(hit);return 0;}}if(a->tabChild&&y<bh&&!onControl){KillTimer(h,2);a->host->hideTip();ReleaseCapture();studio_i18n::sendMessage(GetAncestor(h,GA_ROOT),WM_NCLBUTTONDOWN,HTCAPTION,0);return 0;}break;}
    case WM_RBUTTONUP:{float x=GET_X_LPARAM(lp)/a->scale,y=GET_Y_LPARAM(lp)/a->scale;float bh=a->tabBandH();if(a->ringButtonAt(x,y)){KillTimer(h,4);a->ringHoldPending=false;a->ringMenu();return 0;}if(a->chairButtonAt(x,y)){KillTimer(h,3);a->arrowHoldPending=false;a->chairMenu();return 0;}if(a->arrowButtonAt(x,y)){KillTimer(h,3);a->arrowHoldPending=false;a->arrowHoldFired=false;a->arrowMenu();a->invalidate();return 0;}if(bh>0&&y<bh&&x>=a->host->tabsLeft&&x<=a->host->tabsRight){auto hit=a->host->hitBand(x,y);if(hit.kind=="tab")a->host->selectTab(hit.index);if(hit.kind=="plus"||hit.kind=="tab")a->host->plusMenu();return 0;}break;}
    case WM_LBUTTONUP:{float x=GET_X_LPARAM(lp)/a->scale,y=GET_Y_LPARAM(lp)/a->scale;float bh=a->tabBandH();bool ringHeld=a->ringHoldFired;a->ringHoldPending=false;a->ringHoldFired=false;KillTimer(h,4);if(ringHeld)return 0;bool arrowHeld=a->arrowHoldFired;a->arrowHoldPending=false;a->arrowHoldFired=false;KillTimer(h,3);if(arrowHeld)return 0;
        if(a->chairButtonAt(x,y)){DWORD now=GetTickCount();if(a->lastChairClick&&now-a->lastChairClick<=GetDoubleClickTime()){a->chairMenu();return 0;}a->lastChairClick=now;}else a->lastChairClick=0;
        if(a->activateArrowPreview(x,y))return 0;if(bh>0&&y<bh&&x>=a->host->tabsLeft&&x<=a->host->tabsRight)return 0;if(a->ribbonTabsOverflow&&a->ribbonTabScrollLeft.Contains(x,y)){a->scrollRibbonTabsBy(-90.f);a->layout();a->invalidate(false);return 0;}if(a->ribbonTabsOverflow&&a->ribbonTabScrollRight.Contains(x,y)){a->scrollRibbonTabsBy(90.f);a->layout();a->invalidate(false);return 0;}for(const auto& item:a->compactMenus)if(item.first.Contains(x,y)){a->showRibbonGroup(item.second);return 0;}for(const auto& tab:a->ribbonTabs){if(tab.arg==3&&!a->aiTabVisible)continue;if(tab.arg!=3&&(x<a->ribbonTabsLeft||x>a->ribbonTabsClipRight))continue;if(tab.r.Contains(x,y)){a->switchTab(tab.arg);return 0;}}for(auto& b:a->windowControls)if(b.r.Contains(x,y)){a->execute(b);return 0;}for(auto& gr:a->visibleGroups())for(auto& b:gr.items)if(b.r.Contains(x,y)){if(b.id=="chooseArrowTool_Large_Solid"){if(x>=b.r.GetRight()-8){a->arrowMenu();a->invalidate();}else a->clickArrowTool();}else if(b.cmd=="chooseTLCPlateTool"&&x>=b.r.GetRight()-12){a->tlcMenu();}else a->execute(b);return 0;}for(auto& b:a->quick)if(b.r.Contains(x,y)){a->execute(b);return 0;}if(!a->ribbonTab)for(auto& b:a->chemistryQuick)if(b.r.Contains(x,y)){a->execute(b);return 0;}if(a->infoCardAt(x,y))a->activateInfoCard();return 0;}
    case studio_ui::canvasScrollMessage:
        a->firstSheetPreview=false;a->applyScroll(int(wp),double(lp));return 0;
    case WM_HSCROLL:case WM_VSCROLL:{
        a->firstSheetPreview=false;
        HWND ctrl=(HWND)lp;if(!ctrl)return 0;SCROLLINFO si={};si.cbSize=sizeof(si);si.fMask=SIF_ALL;if(!GetScrollInfo(ctrl,SB_CTL,&si))return 0;int pos=si.nPos;
        switch(LOWORD(wp)){
            case SB_LINELEFT:pos-=40;break;
            case SB_LINERIGHT:pos+=40;break;
            case SB_PAGELEFT:pos-=std::max(1,int(si.nPage));break;
            case SB_PAGERIGHT:pos+=std::max(1,int(si.nPage));break;
            case SB_THUMBTRACK:case SB_THUMBPOSITION:pos=si.nTrackPos;break;
            case SB_LEFT:pos=si.nMin;break;
            case SB_RIGHT:pos=si.nMax;break;
            default:return 0;
        }
        int maxPos=std::max(0,si.nMax-int(si.nPage)+1);pos=std::max(0,std::min(maxPos,pos));
        a->applyScroll((m==WM_HSCROLL)?SB_HORZ:SB_VERT,pos);return 0;
    }
    case WM_MOUSEWHEEL:{POINT wheelPoint={GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};ScreenToClient(h,&wheelPoint);float wy=wheelPoint.y/a->scale;if(a->tabBandH()>0&&wy>=0.f&&wy<a->tabBandH()){int delta=GET_WHEEL_DELTA_WPARAM(wp);a->host->scrollBy(delta>0?-60.f:60.f);a->layoutTabBand();RECT wr={0,0,a->width,int(std::ceil(a->tabBandH()*a->scale))};InvalidateRect(h,&wr,FALSE);return 0;}if(a->ribbonTabsOverflow&&wy>=App::kTabRowY&&wy<App::kTabRowY+App::kTabRowH){int delta=GET_WHEEL_DELTA_WPARAM(wp);a->scrollRibbonTabsBy(delta>0?-60.f:60.f);a->layout();RECT wr={0,int(App::kTabRowY*a->scale),a->width,int(std::ceil((App::kTabRowY+App::kTabRowH)*a->scale))};InvalidateRect(h,&wr,FALSE);return 0;}break;}
    case WM_SETFOCUS:if(a->canvas){SetFocus(a->focusSurface());return 0;}break;
    case WM_KEYDOWN:if(a->canvas){studio_i18n::sendMessage(a->canvas,WM_KEYDOWN,wp,lp);return 0;}break;
    case WM_DROPFILES:if(a->host){a->host->dropFiles((HDROP)wp);return 0;}break;
    case WM_NOTIFY:if(a->textEditor.notify((NMHDR*)lp)){if(!a->textEditor.loading&&((NMHDR*)lp)->code==EN_SELCHANGE)a->syncTextControls();return 0;}break;
    case WM_COMMAND:if((HWND)lp==a->workspaceEdit&&a->workspaceEdit&&HIWORD(wp)==EN_CHANGE){a->updateWorkspaceResults();return 0;}if((HWND)lp==a->workspaceList&&a->workspaceList&&HIWORD(wp)==LBN_SELCHANGE){a->previewWorkspaceResult();a->showWorkspaceResults();return 0;}if(LOWORD(wp)==403){if(a->colorBox&&IsWindowVisible(a->colorBox)){GetWindowRect(a->colorBox,&a->pendingColorAnchor);a->hasPendingColorAnchor=true;a->pendingColorAnchorRight=false;a->pendingColorHasClamp=false;}a->execute(Button("","文字颜色","","@color"));a->hasPendingColorAnchor=false;a->pendingColorHasClamp=false;return 0;}if(LOWORD(wp)==304||LOWORD(wp)==305){a->finishText(LOWORD(wp)==304);return 0;}if((LOWORD(wp)==401||LOWORD(wp)==402)&&(HIWORD(wp)==CBN_SELCHANGE||HIWORD(wp)==CBN_KILLFOCUS)){a->styleFromBox((HWND)lp,HIWORD(wp)==CBN_SELCHANGE);return 0;}if(LOWORD(wp)==301&&HIWORD(wp)==EN_CHANGE&&!a->textEditor.loading)a->textEditor.noteContentChange();return 0;
    case studio_i18n::languageMessage:a->elements.refresh();a->leftToolbar.refresh(true);if(a->elements.active){auto message=studio_i18n::tr(L"元素 %s：点击画布添加或替换原子，Esc 退出");auto slot=message.find(L"%s");if(slot!=std::wstring::npos)message.replace(slot,2,W(elementpalette::Palette::symbol(a->elements.active)));a->status=U(message);}a->ai.bgValid=false;a->layout();a->invalidate();return 0;
    case WM_APP+185:{
        const ObjectId site=ObjectId(wp);
        auto input=std::move(a->textEditor.pendingSiteChoices);
        if(!input.empty()&&a->s.doc.atoms().alive(site)&&a->s.selected.size()==1&&a->s.selected.front()==ObjectRef(ObjectKind::Atom,site))
            a->fragmentAnalysis("enumerate-drawing",site,input);
        return 0;
    }
    case WM_APP+183:a->s.refresh();a->elements.refresh();a->leftToolbar.refresh(true);a->invalidate();return 0;
    case WM_APP+31:a->invalidate();return 0;
    case WM_APP+40:{
        // One-shot startup fit after the window has reached its final size.
        a->layout();
        const auto* initialView=a->s.doc.documentExtensions().findValue("pst.attr.MoleculeStudioInitialView");
        if(initialView&&*initialView=="FirstSheet")welcome::showFirstPage(*a);
        else if(a->s.doc.atoms().size()||a->s.doc.stats().aliveBonds)a->s.fit();
        a->invalidate();
        return 0;
    }
    case WM_APP+32:a->execute(Button("","","",wp=='S'?"@save":wp=='O'?"@open":"@new"));return 0;
    case WM_TIMER:if(wp==0x4CA5){a->pollCasPreview();return 0;}if(wp==0x4DB5){std::string xml=databaseworkspace::pollInsertPayload();if(!xml.empty()){auto source=std::make_shared<Session>();Error err=persistence::readCdxml(xml,source->doc);if(err.ok())err=studioio::readArrows(xml,source->doc);bool repaired=false;if(err.ok())err=studio::bond_hydrogens::repairCondensedHydroxyls(source->doc,repaired);if(err.ok()){fitInsertedStructure(*source,a->s.doc);auto refs=source->all();if(refs.empty())err=Error(ErrorCode::NotFound,"数据库中没有可插入的结构");else{Vec2 delta(12,12);Box bounds;bool first=true;for(auto& p:source->scene.primitives()){if(first){bounds=p.bounds;first=false;}else{bounds.add(p.bounds.min);bounds.add(p.bounds.max);}}if(!first){auto center=(bounds.min+bounds.max)*.5;auto pixel=a->s.view().toDevice(center);if(pixel.x<0||pixel.y<0||pixel.x>a->s.renderView.widthPx||pixel.y>a->s.renderView.heightPx)delta=delta+a->s.view().center-center;}auto inserted=std::make_shared<std::vector<ObjectRef>>();const auto targetFmt=studioio::drawingFormat(a->s.doc);a->s.cancel();err=a->s.submit(Command("从数据库插入",kInvalidateStructure|kInvalidateGeometry|kInvalidateAppearance,[source,refs,delta,inserted,targetFmt](CommandContext& c){inserted->clear();auto e=studioio::append(source->doc,c.document,refs,delta,inserted.get());if(e.ok())studioio::normalizePasteFormat(c.document,*inserted,targetFmt);return e.ok()?CommandResult::success():CommandResult::fail(e.code,e.message);}),"从数据库插入");if(err.ok()){a->s.selected=*inserted;a->s.activateCommand("chooseSelectionTool_Marquee");}}}if(err.ok()){a->status="已从数据库插入结构到画布（已匹配当前绘图样式）";a->invalidate();}else{MessageBoxW(h,W(err.message).c_str(),L"MoleculeStudio 数据库",MB_ICONERROR);}}return 0;}if(wp==App::kRibbonAutoHideTimer){a->checkAutoRibbonHide();return 0;}if(wp==412){if(a->unlockFlash>0)--a->unlockFlash;if(!a->unlockFlash)KillTimer(h,412);InvalidateRect(h,nullptr,FALSE);return 0;}if(wp==187){a->recoveryTick();return 0;}if(wp==13){KillTimer(h,13);a->showToolTip();return 0;}if(wp==94){KillTimer(h,94);if(a->embedded&&a->oleObject){wchar_t mode[16]={};GetEnvironmentVariableW(L"MOLECULE_STUDIO_OLE_CYCLE_TEST",mode,16);if(wcscmp(mode,L"edit")==0){for(const auto& atom:a->s.doc.atoms().records())if(atom.isAlive()){a->s.doc.setElement(atom.id,atom.element==6?7:6);a->s.refresh();break;}a->s.doc.documentExtensions().set("studio.test.ole.cycle",std::to_string(GetTickCount64()));a->oleObject->markDirty();}a->finishEmbedded();}return 0;}if(wp==71){KillTimer(h,71);a->resizePending=false;if(a->canvas){a->layout();InvalidateRect(a->canvas,0,FALSE);}return 0;}if(wp==4){KillTimer(h,4);if(a->ringHoldPending){a->ringHoldPending=false;a->ringHoldFired=true;a->ringMenu();}return 0;}if(wp==3){KillTimer(h,3);if(a->arrowHoldPending){a->arrowHoldPending=false;a->arrowHoldFired=true;if(a->chairButtonAt(a->arrowHoldPoint.x,a->arrowHoldPoint.y))a->chairMenu();else a->arrowMenu();a->invalidate();}return 0;}if(wp==2){KillTimer(h,2);if(a->host)a->host->showTip();return 0;}KillTimer(h,1);if(a->closeChecking){a->demo();a->render();a->s.dirty=false;PostMessageW(h,WM_CLOSE,0,0);return 0;}if(a->benchmarking){a->benchmark();PostQuitMessage(0);return 0;}if(a->testing){try{if(a->customTemplateChecking)a->customTemplateCheck(a->testOut);else if(a->tableChecking)a->tableCheck(a->testOut);else if(a->uiChecking)a->settingsAiCheck(a->testOut);else if(a->electronStateChecking)a->electronStateCheck(a->testOut);else if(a->mechanismInferChecking)a->mechanismInferCheck(a->testOut);else if(a->mechanismStepChecking)a->mechanismStepCheck(a->testOut);else if(a->aiChecking)a->aiCheck(a->testOut);else if(a->chromeChecking){if(std::getenv("MOLECULE_STUDIO_CURVE_NODES_CHECK")){a->curveNodesCheck(a->testOut);a->s.dirty=false;PostQuitMessage(0);}else if(std::getenv("MOLECULE_STUDIO_ELEMENT_CHECK")){a->elementPaletteCheck(a->testOut);a->s.dirty=false;PostQuitMessage(0);}else if(std::getenv("MOLECULE_STUDIO_FORMAT_CHECK")){a->graphicStyleCheck(a->testOut);a->s.dirty=false;PostQuitMessage(0);}else a->chromeCheck(a->testOut);}else if(a->templateLibraryChecking)a->templateLibraryCheck(a->testOut);else if(a->ringLibraryChecking)a->ringLibraryCheck(a->testOut);else if(a->textExtendChecking)a->textExtendCheck(a->testOut);else if(a->groupDirectionChecking)a->groupDirectionCheck(a->testOut);else if(a->completionChecking)a->completionCheck(a->testOut);else if(a->stereoLabelChecking)a->stereoLabelCheck(a->testOut);else if(a->clipboardChecking)a->clipboardCheck(a->testOut);else if(a->arrowShortcutChecking)a->arrowShortcutCheck(a->testOut);else if(a->textWrapChecking){if(std::getenv("MOLECULE_STUDIO_INTEROP_RING_CHECK"))a->interopRingCheck(a->testOut);else if(std::getenv("MOLECULE_STUDIO_INSERT_CHECK"))a->insertionPerformanceCheck(a->testOut);else if(std::getenv("MOLECULE_STUDIO_PATTERN_CHECK"))a->patternPerformanceCheck(a->testOut);else if(std::getenv("MOLECULE_STUDIO_MOVE_CHECK"))a->moveCheck(a->testOut);else a->textWrapCheck(a->testOut);}else if(a->currentFixesChecking)a->currentFixesCheck(a->testOut);else if(a->toolInsertChecking)a->toolInsertCheck(a->testOut);else a->selftest();}catch(const std::exception& e){std::ofstream(a->testOut+"/failure.txt")<<e.what();PostQuitMessage(3);}return 0;}break;
    case WM_CLOSE:a->leftToolbar.closeFlyout(false);if(a->embedded&&!a->testing){a->finishEmbedded();return 0;}if(!a->testing&&!a->leave())return 0;
        // Destroying the clipboard owner makes Windows render every offered
        // format synchronously (WM_RENDERALLFORMATS) on this thread; a large
        // structure froze the app for tens of seconds at close. Drop the OLE
        // clipboard first - pasting later needs a fresh copy either way.
        if(!a->host){if(!a->clipboardChecking)OleSetClipboard(nullptr);if(g_oleClipboard){g_oleClipboard->Release();g_oleClipboard=nullptr;}}
        a->shutdownRenderer();DestroyWindow(h);return 0;
    case WM_DESTROY:a->stopCasPreview();KillTimer(h,0x4DB5);KillTimer(h,App::kRibbonAutoHideTimer);a->leftToolbar.destroy();if(a->copyNotice){DestroyWindow(a->copyNotice);a->copyNotice=nullptr;}a->clearDraft();if(a->toolTip){DestroyWindow(a->toolTip);a->toolTip=nullptr;}if(a->toolTipFont){DeleteObject(a->toolTipFont);a->toolTipFont=nullptr;}a->shutdownRenderer();if(a->host)a->host->tabDestroyed(a);
        if(a->quitOnDestroy){
            // Last window: see WM_CLOSE - never let the OLE clipboard render
            // every format synchronously while the process tears down.
            if(!a->clipboardChecking)OleSetClipboard(nullptr);if(g_oleClipboard){g_oleClipboard->Release();g_oleClipboard=nullptr;}
            PostQuitMessage(0);
        }return 0;
    }return DefWindowProcW(h,m,wp,lp);
}
void App::screenshot(const std::string& path,bool chrome,bool statusBar){Bitmap bitmap(width,height,PixelFormat32bppARGB);Graphics g(&bitmap);paint(g,chrome,statusBar);g.ResetTransform();if(rc)wglMakeCurrent(dc,rc);auto overlay=(inspectionMarks.empty()||inspectionSerial!=s.serial)?s.overlay():render::OverlayScene();appendElectronMarkerSelection(overlay);appendProjectionCapture(overlay);appendArrowHandleCapture(overlay);appendInspectionMarks(overlay);render::RenderStats stats;
#ifdef MOLECULE_STUDIO_DX11
    if(dx11Renderer){dx11Renderer->setGridMode(studio_ui::currentSkin().canvas.values[7]);
        dx11Renderer->setCanvasPalette(studio_ui::skinColors().style==studio_ui::SkinStyle::Night);
        dx11Renderer->setCopyPreview(nullptr,Vec2(),0);static const std::vector<dx11::Renderer::RotationTarget> empty;dx11Renderer->setRotationPreview(nullptr,empty,nullptr,0);}
#endif
    if(compatibleRenderer)compatibleRenderer->setGridMode(studio_ui::currentSkin().canvas.values[7]);
    if(transformDragging||repeatDragMoved){const auto& preview=selectionTransformScene();gl->draw(preview,nullptr,s.renderView,&stats);}else if(tableDragPending&&tableDragActive){const auto& preview=tableDragScene();render::OverlayScene controls;appendTableDragControls(controls);gl->draw(preview,&controls.scene(),s.renderView,&stats);}else if(cloneDragging&&cloneSource){auto preview=clonePreviewOverlay(overlay.scene());gl->draw(s.gpuScene,&preview,s.renderView,&stats);}else gl->draw(canvasScene(),&overlay.scene(),s.renderView,&stats);if(rc)glFinish();std::vector<uint8_t> px;gl->readPixels(0,0,s.renderView.widthPx,s.renderView.heightPx,&px);int w=s.renderView.widthPx,hg=s.renderView.heightPx;
    for(size_t i=0;i<px.size();i+=4)std::swap(px[i],px[i+2]);Bitmap cv(w,hg,-w*4,PixelFormat32bppARGB,px.data()+size_t(hg-1)*w*4);
    int cvLeft=leftGutterPx()+(modelPanel.hwnd?int(elementpalette::Palette::width*scale):0),cvTop=top;
    if(canvas&&IsWindow(canvas)){RECT cr;GetWindowRect(canvas,&cr);MapWindowPoints(HWND_DESKTOP,h,(POINT*)&cr,2);cvLeft=cr.left;cvTop=cr.top;}
    g.DrawImage(&cv,cvLeft,cvTop,w,hg);
    if(chrome&&leftToolbar.hwnd&&IsWindowVisible(leftToolbar.hwnd)){RECT r;GetWindowRect(leftToolbar.hwnd,&r);MapWindowPoints(HWND_DESKTOP,h,(POINT*)&r,2);HDC target=g.GetHDC();POINT old;SetViewportOrgEx(target,r.left,r.top,&old);leftToolbar.paintTo(target,r.right-r.left,r.bottom-r.top);SetViewportOrgEx(target,old.x,old.y,nullptr);g.ReleaseHDC(target);}
    if(chrome&&elements.bar&&IsWindowVisible(elements.bar)){RECT r;GetWindowRect(elements.bar,&r);MapWindowPoints(HWND_DESKTOP,h,(POINT*)&r,2);HDC target=g.GetHDC();POINT old;SetViewportOrgEx(target,r.left,r.top,&old);elements.paint(elements.bar,target,false);SetViewportOrgEx(target,old.x,old.y,nullptr);g.ReleaseHDC(target);}
    UINT n=0,sz=0;GetImageEncodersSize(&n,&sz);std::vector<uint8_t> enc(sz);auto list=(ImageCodecInfo*)enc.data();GetImageEncoders(n,sz,list);for(UINT i=0;i<n;i++)if(wcscmp(list[i].MimeType,L"image/png")==0)bitmap.Save(W(path).c_str(),&list[i].Clsid,0);
}
// "复制为 PNG": render exactly the selected objects (content only, current
// document style) into an offscreen white canvas and publish both the original
// PNG bytes and a CF_DIB so every pasting application has a raster it can read.
// The document and the undo stack are never touched.
#include "reaction_io.hpp"
#include "exchange_drawing_checks.hpp"
Error App::copySelectionPng(const std::string* destination){
    if(s.selected.empty())return Error(ErrorCode::InvalidArgument,"请先选择要复制的结构");
    if(s.scene.empty())s.refresh();
    const auto refs=studioio::expanded(s.doc,s.selected);
    const Box bounds=studioio::selectionBounds(s);
    if(bounds.empty())return Error(ErrorCode::NotFound,"选区没有可绘制的内容");
    // Document units are PostScript points. 300 DPI is a printable resolution and
    // about 4x a 100% screen view, so small structures stay crisp without a huge
    // surface. Oversized selections are scaled down instead of failing.
    double scale=300.0/72.0;
    const double contentWidth=std::max(1.0,bounds.width()),contentHeight=std::max(1.0,bounds.height());
    const int padding=10; // device pixels of white margin on every side
    const double maxEdge=4096.0,maxPixels=16.0*1024.0*1024.0;
    struct PixelSize{int width;int height;};
    auto extent=[&](double factor){
        PixelSize size;
        size.width=int(std::ceil(contentWidth*factor))+padding*2;
        size.height=int(std::ceil(contentHeight*factor))+padding*2;
        return size;
    };
    PixelSize size=extent(scale);
    if(std::max(size.width,size.height)>maxEdge){scale*=maxEdge/std::max(size.width,size.height);size=extent(scale);}
    if(double(size.width)*double(size.height)>maxPixels){scale*=std::sqrt(maxPixels/(double(size.width)*double(size.height)));size=extent(scale);}
    if(size.width<8||size.height<8||size.width>8192||size.height>8192)return Error(ErrorCode::InvalidArgument,"选区尺寸无效，无法生成 PNG");
    render::Scene selectedScene;
    for(const auto& primitive:s.scene.primitives())if(refs.count(primitive.source))selectedScene.add(primitive);
    if(selectedScene.empty())return Error(ErrorCode::NotFound,"选区没有可绘制的内容");
    compatible::Renderer renderer;std::string rendererWhy;renderer.setTransparentBackground(true);
    if(!renderer.initialize(&rendererWhy))return Error(ErrorCode::IoError,"无法创建离屏渲染器"+(rendererWhy.empty()?std::string():std::string("：")+rendererWhy));
    render::View view=s.renderView;
    view.widthPx=double(size.width);view.heightPx=double(size.height);
    view.clipEnabled=false;
    view.transform.center=(bounds.min+bounds.max)*0.5;
    view.transform.viewportCenter=Vec2(size.width*0.5,size.height*0.5);
    view.transform.scale=scale;view.transform.dpiScale=1.0;
    render::RenderStats stats;
    Error e=renderer.draw(selectedScene,nullptr,view,&stats);
    if(!e.ok())return e;
    std::vector<uint8_t> rgba;
    e=renderer.readPixels(0,0,size.width,size.height,&rgba);
    if(!e.ok())return e;
    renderer.destroy();
    if(rgba.size()!=size_t(size.width)*size_t(size.height)*4)return Error(ErrorCode::IoError,"离屏渲染像素尺寸不一致");
    // Backend::readPixels hands back rows bottom-up (the canvas screenshot path
    // flips them the same way). GDI+ wants a top-down BGRA buffer for 32bpp, so
    // flip once here. The alpha channel is preserved: the snapshot is the drawing
    // on a transparent surface, never composited onto white first.
    std::vector<uint8_t> bgra(rgba.size());
    for(int y=0;y<size.height;++y){
        const uint8_t* source=&rgba[size_t(size.height-1-y)*size_t(size.width)*4];
        uint8_t* target=&bgra[size_t(y)*size_t(size.width)*4];
        for(int x=0;x<size.width;++x){target[size_t(x)*4]=source[size_t(x)*4+2];target[size_t(x)*4+1]=source[size_t(x)*4+1];target[size_t(x)*4+2]=source[size_t(x)*4];target[size_t(x)*4+3]=source[size_t(x)*4+3];}
    }
    // The renderer stores premultiplied alpha; wrapping it as PARGB lets the PNG
    // encoder un-premultiply into the straight alpha PNG consumers expect, so
    // anti-aliased edges keep their true colour instead of a dark fringe.
    Bitmap image(size.width,size.height,size.width*4,PixelFormat32bppPARGB,bgra.data());
    if(image.GetLastStatus()!=Ok)return Error(ErrorCode::IoError,"无法创建 PNG 图像");
    UINT encoderCount=0,encoderBytes=0;GetImageEncodersSize(&encoderCount,&encoderBytes);
    std::vector<uint8_t> encoderStorage(encoderBytes);auto encoders=(ImageCodecInfo*)encoderStorage.data();
    CLSID pngEncoder={};bool encoderFound=false;
    if(encoderBytes&&GetImageEncoders(encoderCount,encoderBytes,encoders)==Ok)for(UINT i=0;i<encoderCount;++i)if(encoders[i].MimeType&&wcscmp(encoders[i].MimeType,L"image/png")==0){pngEncoder=encoders[i].Clsid;encoderFound=true;break;}
    if(!encoderFound)return Error(ErrorCode::IoError,"PNG 编码器不可用");
    IStream* stream=nullptr;
    if(FAILED(CreateStreamOnHGlobal(nullptr,TRUE,&stream))||!stream)return Error(ErrorCode::IoError,"无法创建 PNG 编码流");
    if(image.Save(stream,&pngEncoder,nullptr)!=Ok){stream->Release();return Error(ErrorCode::IoError,"PNG 编码失败");}
    std::vector<uint8_t> png;STATSTG streamStat={};
    if(SUCCEEDED(stream->Stat(&streamStat,STATFLAG_NONAME))&&streamStat.cbSize.QuadPart>0&&streamStat.cbSize.QuadPart<64ull*1024ull*1024ull){
        HGLOBAL memory=nullptr;
        if(SUCCEEDED(GetHGlobalFromStream(stream,&memory))&&memory){
            void* locked=GlobalLock(memory);
            if(locked){png.assign(static_cast<uint8_t*>(locked),static_cast<uint8_t*>(locked)+size_t(streamStat.cbSize.QuadPart));GlobalUnlock(memory);}
        }
    }
    stream->Release();
    if(png.size()<8||png[0]!=0x89||png[1]!=0x50||png[2]!=0x4E||png[3]!=0x47)return Error(ErrorCode::IoError,"PNG 编码结果无效");
    if(destination)return persistence::writeFileAtomic(*destination,std::string(reinterpret_cast<const char*>(png.data()),png.size()));
    // CF_DIB: the registered "PNG" keeps the transparent snapshot, but a plain
    // bottom-up 24-bit BI_RGB DIB is what older Word/PowerPoint/chat builds paste
    // most reliably, so it carries the same image composited over white. A 32-bit
    // CF_DIBV5 is deliberately not offered because some Office builds interpret
    // its alpha channel and would paste a black or clipped rectangle.
    const int stride=((size.width*24+31)/32)*4;
    HGLOBAL dib=GlobalAlloc(GMEM_MOVEABLE|GMEM_ZEROINIT,sizeof(BITMAPINFOHEADER)+size_t(stride)*size_t(size.height));
    if(!dib)return Error(ErrorCode::IoError,"剪贴板内存不足");
    {
        BITMAPINFOHEADER* header=static_cast<BITMAPINFOHEADER*>(GlobalLock(dib));
        if(!header){GlobalFree(dib);return Error(ErrorCode::IoError,"剪贴板内存分配失败");}
        header->biSize=sizeof(BITMAPINFOHEADER);header->biWidth=size.width;header->biHeight=size.height;header->biPlanes=1;header->biBitCount=24;header->biCompression=BI_RGB;header->biSizeImage=DWORD(size_t(stride)*size_t(size.height));
        uint8_t* pixels=reinterpret_cast<uint8_t*>(header+1);
        for(int y=0;y<size.height;++y){
            const uint8_t* source=&bgra[size_t(y)*size_t(size.width)*4];
            uint8_t* target=pixels+size_t(size.height-1-y)*size_t(stride);
            for(int x=0;x<size.width;++x){
                // The source is premultiplied BGRA; alpha 0 means "paper", so the
                // legacy DIB gets the drawing composited over white and stays a
                // plain opaque 24-bit image that Office always understands.
                const int alpha=source[size_t(x)*4+3],coverage=255-alpha;
                target[size_t(x)*3]=uint8_t(std::min(255,int(source[size_t(x)*4])+coverage));
                target[size_t(x)*3+1]=uint8_t(std::min(255,int(source[size_t(x)*4+1])+coverage));
                target[size_t(x)*3+2]=uint8_t(std::min(255,int(source[size_t(x)*4+2])+coverage));
            }
        }
        GlobalUnlock(dib);
    }
    HGLOBAL pngPayload=GlobalAlloc(GMEM_MOVEABLE,png.size());
    if(!pngPayload){GlobalFree(dib);return Error(ErrorCode::IoError,"剪贴板内存不足");}
    {void* locked=GlobalLock(pngPayload);if(!locked){GlobalFree(pngPayload);GlobalFree(dib);return Error(ErrorCode::IoError,"剪贴板内存分配失败");}memcpy(locked,png.data(),png.size());GlobalUnlock(pngPayload);}
    if(!OpenClipboard(h)){GlobalFree(pngPayload);GlobalFree(dib);return Error(ErrorCode::Locked,"剪贴板被占用，请重试");}
    if(!EmptyClipboard()){CloseClipboard();GlobalFree(pngPayload);GlobalFree(dib);return Error(ErrorCode::IoError,"无法清空剪贴板");}
    const UINT pngFormat=RegisterClipboardFormatW(L"PNG");
    bool pngStored=pngFormat&&SetClipboardData(pngFormat,pngPayload)!=nullptr;
    if(pngStored)pngPayload=nullptr;
    bool dibStored=pngStored&&SetClipboardData(CF_DIB,dib)!=nullptr;
    if(dibStored)dib=nullptr;
    if(!pngStored||!dibStored){
        // Roll back so a consumer can never see half an image: the formats
        // already handed over belong to the clipboard and are cleared with it.
        EmptyClipboard();
        if(pngPayload)GlobalFree(pngPayload);
        if(dib)GlobalFree(dib);
        CloseClipboard();
        return Error(ErrorCode::IoError,"写入剪贴板失败，已回滚");
    }
    if(!CloseClipboard())return Error(ErrorCode::IoError,"无法完成剪贴板写入");
    s.status="已复制为 PNG（"+std::to_string(size.width)+"×"+std::to_string(size.height)+"）";
    return Error();
}
#include "mechanism_step_actions.hpp"
#include "reactive_center_actions.hpp"
#include "selected_ring_actions.hpp"
#include "tool_insert_checks.hpp"
#include "mechanism_role_actions.hpp"
#include "catalytic_ui.hpp"
#include "mechanism_step_checks.hpp"
#include "mechanism_infer_checks.hpp"
#include "electron_state_checks.hpp"
#include "rapid_sprout_checks.hpp"
#include "hover_delete_checks.hpp"
#include "structure_perspective_checks.hpp"
#include "ai_checks.hpp"
#include "graphic_style_checks.hpp"
#include "curve_nodes_checks.hpp"
#include "cdxml_color_checks.hpp"
#include "chrome_checks.hpp"
#include "stereo_label_checks.hpp"
#include "text_wrap_checks.hpp"
#include "arrow_size_preview_checks.hpp"
#include "arc_workflow_ui_checks.hpp"
#include "arrow_shortcut_checks.hpp"
#include "clipboard_checks.hpp"
#include "text_extend_checks.hpp"
#include "ring_library_checks.hpp"
#include "template_library_checks.hpp"
#include "settings_ai_checks.hpp"
#include "skill_update_checks.hpp"
#include "table_checks.hpp"
void App::probe(const std::string& dir){
    SetWindowPos(h,0,0,0,1500,950,SWP_NOMOVE|SWP_NOZORDER);layout();
    auto reset=[&](){s.cancel();s.doc=Document();s.history.clear();s.selected.clear();s.input.bindDocument(s.doc.id());s.refresh();};
    auto place=[&](const std::string& cmd){bool ok=s.activateCommand(cmd);s.gesture(PointerPhase::Down,Vec2(),0);s.gesture(PointerPhase::Up,Vec2(),0);std::ofstream f(dir+"/dump.txt",std::ios::app);f<<"place "<<cmd<<" ok="<<ok<<" active="<<s.entries[s.activeIndex].command<<" owner="<<s.entries[s.activeIndex].owner<<" lim="<<s.entries[s.activeIndex].limitation<<"\n";};
    auto shot=[&](const std::string& name){s.refresh();s.fit();invalidate();UpdateWindow(h);UpdateWindow(canvas);screenshot(dir+"/"+name+".png",false,false);};
    auto dumpRings=[&](const std::string& name){
        std::ofstream f(dir+"/dump.txt",std::ios::app);
        f<<"== "<<name<<" ==\n";
        r62::integration::RingGeometry rg(s.doc);
        f<<"spacingPercent=18 lineWidth="<<s.doc.defaultLineWidth()<<" bondLen="<<s.doc.defaultBondLength()<<"\n";
        for(const auto& b:s.doc.bonds().records()){if(!b.isAlive())continue;
            Vec2 a=s.doc.atoms().get(b.beginAtom)->position,z=s.doc.atoms().get(b.endAtom)->position;
            f<<"bond id="<<b.id<<" order="<<int(b.order)<<" A="<<b.beginAtom<<"("<<a.x<<","<<a.y<<") Z="<<b.endAtom<<"("<<z.x<<","<<z.y<<")\n";
            auto d=rg.build(b);
            f<<"  note="<<d.note<<" shapes="<<d.shapes.size()<<"\n";
            for(size_t i=0;i<d.shapes.size();++i){f<<"   shape"<<i<<" pts=";for(auto p:d.shapes[i].points)f<<"("<<p.x<<","<<p.y<<")";f<<"\n";}
        }
    };
    reset();{auto result=persistence::readCdxml(projectAcetoneXml(),s.doc);if(!result.ok())throw std::runtime_error(result.message);s.refresh();shot("carbonyl_project");}
    reset();place("chooseRingTool_Cyclopentane");shot("ring5");
    reset();place("chooseRingTool_Cyclopentadiene");dumpRings("diene");shot("diene");
    reset();place("chooseRingTool_Benzene");shot("benzene");
    reset();place("chooseRingTool_Chair_Cyclohexane1");dumpRings("chair1");shot("chair1");
    reset();place("chooseRingTool_Chair_Cyclohexane2");dumpRings("chair2");shot("chair2");
    auto dbg=[&](const char* tag){std::ofstream f(dir+"/dump.txt",std::ios::app);
        f<<"[dbg] "<<tag<<" syms="<<s.doc.symbols().size()<<" atoms="<<s.doc.stats().aliveAtoms
         <<" toolid="<<(s.entries[s.activeIndex].tool?s.entries[s.activeIndex].tool->id():std::string("<none>"))<<"\n";
        s.refresh();int i=0;
        for(const auto&pr:s.scene.primitives())f<<"  p"<<i++<<" "<<render::primKindName(pr.kind)<<" text="<<pr.text<<"\n";};
    reset();place("chooseSymbolTool_CirclePlus");dbg("plus");shot("plus");
    reset();place("chooseSymbolTool_CircleMinus");dbg("minus");shot("minus");
    reset();s.activateCommand("chooseTLCPlateTool");s.gesture(PointerPhase::Down,Vec2(-110,-85),0);s.gesture(PointerPhase::Move,Vec2(110,85),0);s.gesture(PointerPhase::Up,Vec2(110,85),0);shot("tlc");
    reset();s.activateCommand("chooseAlkaneTool_Snaking_Chain");s.gesture(PointerPhase::Down,Vec2(-110,0),0);s.gesture(PointerPhase::Move,Vec2(120,25),0);s.gesture(PointerPhase::Up,Vec2(120,25),0);shot("chain");
    auto raw=[&](const std::string& name){invalidate();UpdateWindow(h);UpdateWindow(canvas);screenshot(dir+"/"+name+".png",false,false);};
    reset();place("chooseRingTool_Benzene");s.fit();
    s.activateCommand("chooseSelectionTool_Marquee");
    s.gesture(PointerPhase::Down,Vec2(-30,-20),0);s.gesture(PointerPhase::Move,Vec2(10,12),0);raw("marquee_mid");
    s.gesture(PointerPhase::Up,Vec2(10,12),0);raw("marquee_after");
    reset();place("chooseRingTool_Benzene");s.fit();s.selected.clear();
    s.activateCommand("chooseEdittingTool_Text");s.gesture(PointerPhase::Down,Vec2(40,30),0);s.gesture(PointerPhase::Up,Vec2(40,30),0);
    s.selected=s.all();raw("text_after");
    s.dirty=false;PostQuitMessage(0);
}
void require(bool ok,const char* msg){if(!ok)throw std::runtime_error(msg);}
void App::benchmark(){
    s.activateCommand("chooseRingTool_Benzene");s.gesture(PointerPhase::Down,Vec2(),0);s.gesture(PointerPhase::Up,Vec2(),0);s.activateCommand("chooseSelectionTool_Marquee");
    invalidate();UpdateWindow(h);UpdateWindow(canvas);
    std::ofstream out(testOut);const char* backendName=gl?gl->name():"none";const char* backendVendor=compatibleRenderer?"Windows GDI+ (VMware driver compatibility)":
#ifdef MOLECULE_STUDIO_DX11
        dx11Renderer?"Direct3D 11 (hardware or WARP)":
#endif
        (gl?reinterpret_cast<const char*>(glGetString(GL_VENDOR)):"none");out<<"renderer="<<backendName<<"\nvendor="<<backendVendor<<"\nsize="<<width<<"x"<<height<<" dpi="<<scale<<"\n";
    for(int drag=0;drag<2;++drag){shellPaints=canvasPaints=0;shellMs=canvasMs=0;double start=now();
        if(drag)studio_i18n::sendMessage(canvas,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(100,100));
        for(int i=0;i<60;++i){studio_i18n::sendMessage(canvas,WM_MOUSEMOVE,drag?MK_LBUTTON:0,MAKELPARAM(120+i*4,140+i));UpdateWindow(h);UpdateWindow(canvas);}
        if(drag)studio_i18n::sendMessage(canvas,WM_LBUTTONUP,0,MAKELPARAM(356,199));
        out<<(drag?"drag":"hover")<<" total_ms="<<now()-start<<" shell_paints="<<shellPaints<<" shell_ms="<<shellMs<<" canvas_paints="<<canvasPaints<<" canvas_ms="<<canvasMs<<"\n";
    }
    for(int drawing=0;drawing<2;++drawing){shellPaints=canvasPaints=0;shellMs=canvasMs=0;double start=now();
        s.activateCommand("chooseRingTool_Benzene");
        for(int i=0;i<20;++i){if(drawing){
            studio_i18n::sendMessage(canvas,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(200+i*80,300));
            studio_i18n::sendMessage(canvas,WM_LBUTTONUP,0,MAKELPARAM(200+i*80,300));
        }else{auto r=groups[0].items[i%6].r;studio_i18n::sendMessage(h,WM_MOUSEMOVE,0,MAKELPARAM(int((r.X+4)*scale),int((r.Y+4)*scale)));}
        UpdateWindow(h);UpdateWindow(canvas);}
        out<<(drawing?"draw_20_rings":"toolbar_hover_20")<<" total_ms="<<now()-start<<" shell_paints="<<shellPaints<<" shell_ms="<<shellMs<<" canvas_paints="<<canvasPaints<<" canvas_ms="<<canvasMs<<"\n";
    }
}
void App::benchmarkFile(const std::string& file){
    std::ofstream out(testOut);
    double loadStart=now();
    auto openError=s.open(file);
    double loadMs=now()-loadStart;
    out<<"file="<<file<<"\nopen_ok="<<(openError.ok()?1:0)<<" load_ms="<<loadMs<<"\n";
    if(!openError.ok()){out<<"open_error="<<openError.message<<"\n";return;}
    s.fit();updateInfo();invalidate();UpdateWindow(h);UpdateWindow(canvas);
    if(std::getenv("MOLECULE_STUDIO_MARQUEE_ONLY")){
        s.selected.clear();s.activateCommand("chooseSelectionTool_Marquee");s.cancel();
        int x=3,y=3;while(y<80&&s.pick(s.view().toDocument(Vec2(x,y))).valid())y+=4;
        studio_i18n::sendMessage(canvas,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(x,y));UpdateWindow(canvas);
        bool deferred=s.selectionDragActive();auto revision=s.serial;auto rebuild=s.rebuilds;auto events=s.input.stats().events;auto formulas=formulaBuilds;auto backgrounds=marqueeBackgroundBuilds;
        double started=now();const int frames=80;
        for(int i=0;i<frames;++i){int px=100+int((s.renderView.widthPx-120)*i/(frames-1)),py=100+int((s.renderView.heightPx-120)*i/(frames-1));studio_i18n::sendMessage(canvas,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(px,py));UpdateWindow(canvas);deferred=deferred&&s.selected.empty()&&s.serial==revision&&s.rebuilds==rebuild;}
        double movesMs=now()-started;auto movesEvents=s.input.stats().events-events;auto dragFormulaBuilds=formulaBuilds-formulas;
        started=now();studio_i18n::sendMessage(canvas,WM_LBUTTONUP,0,MAKELPARAM(int(s.renderView.widthPx)-20,int(s.renderView.heightPx)-20));double releaseMs=now()-started;
        out<<"marquee_frames="<<frames<<" move_ms="<<movesMs<<" per_frame_ms="<<movesMs/frames<<" release_ms="<<releaseMs<<" selected="<<s.selected.size()<<" deferred_selection="<<deferred<<" routed_move_events="<<movesEvents<<" formula_rebuilds_during_drag="<<dragFormulaBuilds<<" backdrop_rebuilds_during_drag="<<(marqueeBackgroundBuilds-backgrounds)<<" fast_frames="<<marqueeFastFrames<<"\n";
        out<<"checks="<<((deferred&&!s.selected.empty()&&!s.selectionDragActive())?"PASS":"FAIL")<<"\n";s.cancel();return;
    }
    int effectiveSamples=0;
#ifdef MOLECULE_STUDIO_DX11
    if(dx11Renderer)effectiveSamples=dx11Renderer->samples();
#endif
    out<<"samples="<<effectiveSamples<<"\n";
    int editX=0,editY=0;ObjectId editTarget=kInvalidObjectId;double lastOpMs=0;
    auto measure=[&](const char* label,int frames,int mode){
        shellPaints=canvasPaints=0;shellMs=canvasMs=0;
        std::vector<double> samples;
        double start=now();uint64_t buildUs=0,drawUs=0,syncUs=0,batchUs=0,vbUs=0;int panWhy=0;double ovMs=0,scMs=0,drMs=0,prMs=0,guMs=0,opMs=0;size_t meshRebuilds=0;
        for(int i=0;i<frames;++i){
            if(mode==1){auto v=s.view();v.center.x+=6;s.setView(v);}
            else if(mode==2){auto v=s.view();v.scale*=(i%2?1.04:1.0/1.04);s.setView(v);}
            else if(mode==3){if(i%2)s.selected=s.all();else s.selected.clear();}
            else if(mode==4){int w=1000+(i%5)*220,h=680+(i%4)*130;SetWindowPos(this->h,0,0,0,w,h,SWP_NOMOVE|SWP_NOZORDER);layout();}
            else if(mode==5){studio_i18n::sendMessage(canvas,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(editX+i*3,editY));}
            else if(mode==6){s.undo(i%2!=0);}
            else if(mode==7){auto* atom=s.doc.atoms().mutableGet(editTarget);if(atom&&atom->isAlive()){atom->element=(i%2)?6:8;double t=now();s.refresh();lastOpMs=now()-t;}}
            else if(mode==8){auto* anchor=s.doc.atoms().mutableGet(editTarget);if(anchor&&anchor->isAlive()){ObjectId id;Vec2 p=anchor->position+Vec2(12.0+i*2.0,12.0);if(s.doc.addAtom(p,6,&id).ok())s.doc.addBond(editTarget,id,nullptr);double t=now();s.refresh();lastOpMs=now()-t;}}
            else if(mode==9){if(editTarget!=kInvalidObjectId){ObjectId anchor=editTarget;double t=now();s.submit(Command("perf add",kInvalidateStructure|kInvalidateGeometry,[anchor](CommandContext& c){auto* a=c.document.atoms().alive(anchor);if(!a)return CommandResult::success();ObjectId id;if(c.document.addAtom(a->position+Vec2(12.0,12.0),6,&id).ok())c.document.addBond(anchor,id,nullptr);return CommandResult::success();}),"perf add");lastOpMs=now()-t;}}
            else if(mode==10){if(editTarget!=kInvalidObjectId){ObjectId id=editTarget;double t=now();s.submit(Command("perf element",kInvalidateStructure|kInvalidateGeometry,[id](CommandContext& c){auto* a=c.document.atoms().mutableGet(id);if(a&&a->isAlive())a->element=(a->element==6)?8:6;return CommandResult::success();}),"perf element");lastOpMs=now()-t;}}
            double before=canvasMs;invalidate();UpdateWindow(canvas);
            samples.push_back(canvasMs-before);buildUs+=lastStats.buildMicros;drawUs+=lastStats.drawMicros;
            ovMs+=lastOverlayMs;scMs+=lastSceneMs;drMs+=lastDrawMs;prMs+=lastPresentMs;guMs+=lastGuidesMs;meshRebuilds+=lastStats.meshRebuilds;opMs+=lastOpMs;lastOpMs=0;
#ifdef MOLECULE_STUDIO_DX11
            if(dx11Renderer){syncUs+=dx11Renderer->syncMicros();batchUs+=dx11Renderer->batchMicros();vbUs+=dx11Renderer->vertexMicros();panWhy=dx11Renderer->panWhy();}
#endif
        }
        std::sort(samples.begin(),samples.end());
        double p50=samples.empty()?0:samples[samples.size()/2];
        double p95=samples.empty()?0:samples[std::min<size_t>(samples.size()-1,size_t(samples.size()*0.95))];
        out<<label<<" frames="<<frames<<" canvas_paints="<<canvasPaints
           <<" canvas_ms="<<canvasMs<<" avg_ms="<<(canvasPaints?canvasMs/canvasPaints:0)
           <<" build_us="<<(frames?buildUs/frames:0)<<" draw_us="<<(frames?drawUs/frames:0)
           <<" sync_us="<<(frames?syncUs/frames:0)<<" batch_us="<<(frames?batchUs/frames:0)<<" vb_us="<<(frames?vbUs/frames:0)<<" pan_why="<<panWhy
           <<" ov_ms="<<(frames?ovMs/frames:0)<<" sc_ms="<<(frames?scMs/frames:0)<<" dr_ms="<<(frames?drMs/frames:0)<<" pr_ms="<<(frames?prMs/frames:0)<<" gu_ms="<<(frames?guMs/frames:0)
           <<" mesh_rebuilds="<<(frames?meshRebuilds/frames:0)<<" op_ms="<<(frames?opMs/frames:0)
           <<" min_ms="<<(samples.empty()?0:samples.front())
           <<" p50_ms="<<p50<<" p95_ms="<<p95<<" max_ms="<<(samples.empty()?0:samples.back())
           <<" wall_ms="<<(now()-start)<<"\n";
    };
    auto setZoom=[&](double zoom){s.selected.clear();s.fit();if(zoom!=1.0){auto v=s.view();v.scale*=zoom;s.setView(v);}invalidate();UpdateWindow(canvas);};
    measure("static",20,0);
    s.fit();invalidate();UpdateWindow(canvas);
    measure("pan",40,1);
    s.fit();invalidate();UpdateWindow(canvas);
    measure("zoom",30,2);
    s.fit();invalidate();UpdateWindow(canvas);
    measure("overlay",30,3);
    for(double z: {2.0,4.0,8.0}){
        std::string n=std::to_string(int(z));
        setZoom(z);measure(("static_x"+n).c_str(),15,0);
        measure(("pan_x"+n).c_str(),20,1);
    }
    SetWindowPos(h,0,0,0,1500,950,SWP_NOMOVE|SWP_NOZORDER);layout();
    measure("resize",12,4);

    // A real atom drag: press on an atom near the viewport centre, then move it
    // three device pixels per frame.  This exercises dragScene, not the command
    // history, exactly like an interactive move.
    s.selected.clear();s.fit();invalidate();UpdateWindow(h);UpdateWindow(canvas);
    Vec2 editDev;double bestDistance=1e18;
    for(const auto& atom:s.doc.atoms().records())if(atom.isAlive()){
        Vec2 d=s.view().toDevice(atom.position);
        if(d.x<30||d.y<30||d.x>width-30||d.y>height-30)continue;
        double distance=std::hypot(d.x-width*0.5,d.y-height*0.5);
        if(distance<bestDistance){bestDistance=distance;editTarget=atom.id;editDev=d;}
    }
    bool editHit=false;
    if(editTarget!=kInvalidObjectId){
        editX=int(editDev.x+0.5);editY=int(editDev.y+0.5);
        double pressStart=now();
        studio_i18n::sendMessage(canvas,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(editX,editY));
        out<<"edit_press_ms="<<(now()-pressStart)<<"\n";
        for(const auto& ref:s.selected)if(ref.kind==ObjectKind::Atom&&ref.id==editTarget)editHit=true;
        out<<"edit_hit="<<(editHit?1:0)<<" edit_atom="<<editTarget<<"\n";
        if(editHit){
            measure("edit_move",30,5);
            studio_i18n::sendMessage(canvas,WM_LBUTTONUP,0,MAKELPARAM(editX+87,editY));
            updateInfo();invalidate();UpdateWindow(canvas);
            screenshot(testOut+".edit.png",false,false);
            measure("undo_redo",10,6);
            s.selected.clear();s.fit();invalidate();UpdateWindow(canvas);
            measure("struct_element",10,7);
            measure("struct_add",8,8);
            measure("struct_cmd_add",8,9);
            measure("struct_cmd_element",10,10);
        }else{
            studio_i18n::sendMessage(canvas,WM_LBUTTONUP,0,MAKELPARAM(editX,editY));
        }
    }
    out<<"edit_done=1\n";
}

#include "zoom_performance_checks.hpp"
void App::canvasBench(const std::string& file){
    if(std::getenv("MOLECULE_STUDIO_ZOOM_CHECK")){zoomPerformanceCheck(file);return;}
    // Interactive repaint budget of one document, measured through the real
    // canvas render path (no WM_PAINT, so a slow frame cannot hide behind the
    // message queue).  Every phase a frame pays for is reported separately.
    std::ofstream out(testOut);
    double openStart=now();
    auto openError=s.open(file);
    out<<"file="<<file<<"\nopen_ok="<<(openError.ok()?1:0)<<" open_ms="<<(now()-openStart)<<"\n";
    if(!openError.ok()){out<<"open_error="<<openError.message<<"\n";return;}
    s.dirty=false;
    RECT cr={};GetClientRect(canvas,&cr);
    out<<"canvas_px="<<(cr.right-cr.left)<<"x"<<(cr.bottom-cr.top)<<"\n";
    auto drawFrame=[&](){double a=now();render();return now()-a;};
    s.fit();
    double warmMs=drawFrame();
    out<<"warmup_ms="<<warmMs;
#ifdef MOLECULE_STUDIO_DX11
    if(dx11Renderer)out<<" samples="<<dx11Renderer->samplesUsed()<<" resolve_us="<<dx11Renderer->resolveMicros()<<" readback_us="<<dx11Renderer->readbackMicros()<<" present_us="<<dx11Renderer->presentMicros();
#endif
    out<<" triangles="<<lastStats.triangles<<" prims="<<lastStats.primitivesTotal<<" drawn="<<lastStats.primitivesDrawn<<" culled="<<lastStats.primitivesCulled<<"\n";

    // Optional pixel dumps: two runs at the same view must produce the same
    // pixels, so a rendering optimisation can be checked instead of asserted.
    int dumpIndex=0;
    const char* dumpEnv=std::getenv("MOLECULE_STUDIO_BENCH_DUMP");
    auto dump=[&](const char* label){
        if(!dumpEnv||!gl)return;
        std::vector<uint8_t> pixels;
        if(!gl->readPixels(0,0,s.renderView.widthPx,s.renderView.heightPx,&pixels).ok())return;
        std::ostringstream name;name<<testOut<<".dump"<<dumpIndex++<<"."<<label<<".rgba";
        std::ofstream file(name.str(),std::ios::binary);
        file.write(reinterpret_cast<const char*>(pixels.data()),std::streamsize(pixels.size()));
        out<<"dump="<<name.str()<<" bytes="<<pixels.size()<<"\n";
    };
    std::function<void(const char*,int,const std::function<void(int)>&)> run=
        [&](const char* label,int frames,const std::function<void(int)>& step){
        std::vector<double> samples;
        double total=0,build=0,draw=0,resolve=0,readback=0,present=0,guides=0,overlay=0,scene=0;
        size_t triangles=0;
        for(int i=0;i<frames;++i){
            double frameStart=now();step(i);
            drawFrame();double ms=now()-frameStart;samples.push_back(ms);total+=ms;
            build+=double(lastStats.buildMicros);draw+=double(lastStats.drawMicros);
            present+=lastPresentMs;guides+=lastGuidesMs;overlay+=lastOverlayMs;scene+=lastSceneMs;
            triangles+=lastStats.triangles;
#ifdef MOLECULE_STUDIO_DX11
            if(dx11Renderer){resolve+=double(dx11Renderer->resolveMicros());readback+=double(dx11Renderer->readbackMicros());}
#endif
        }
        std::sort(samples.begin(),samples.end());
        out<<label<<" frames="<<frames<<" avg_ms="<<total/frames<<" p50_ms="<<samples[samples.size()/2]
           <<" min_ms="<<samples.front()<<" max_ms="<<samples.back()
           <<" build_us="<<build/frames<<" draw_us="<<draw/frames<<" resolve_us="<<resolve/frames<<" readback_us="<<readback/frames
           <<" present_ms="<<present/frames<<" guides_ms="<<guides/frames<<" overlay_ms="<<overlay/frames<<" scene_ms="<<scene/frames
           <<" triangles="<<(triangles/frames)<<" drawn="<<lastStats.primitivesDrawn<<" culled="<<lastStats.primitivesCulled<<"\n";
    };
    auto frameLine=[&](const char* label,int i,double ms){
        out<<label<<i<<" ms="<<ms<<" build_us="<<lastStats.buildMicros<<" draw_us="<<lastStats.drawMicros;
#ifdef MOLECULE_STUDIO_DX11
        if(dx11Renderer)out<<" hash_us="<<dx11Renderer->hashMicros()<<" fg_us="<<dx11Renderer->foregroundMicros()<<" sync_us="<<dx11Renderer->syncMicros()<<" batch_us="<<dx11Renderer->batchMicros()<<" vb_us="<<dx11Renderer->vertexMicros()<<" readback_us="<<dx11Renderer->readbackMicros();
#endif
        out<<"\n";
    };

    run("static",6,[](int){});
    dump("fit");
    run("pan_x",24,[&](int){auto v=s.view();v.center.x+=6;s.setView(v);});
    run("pan_y",24,[&](int){auto v=s.view();v.center.y+=6;s.setView(v);});
    for(bool selected:{false,true}){
        s.selected=selected?s.all():std::vector<ObjectRef>();
        auto originalSelection=s.selected;auto revision=s.serial;auto builds=s.rebuilds;auto history=s.history.cursor();auto dirty=s.dirty;
        s.fit();drawFrame();auto before=s.view();
        studio_i18n::sendMessage(canvas,WM_MBUTTONDOWN,MK_MBUTTON,MAKELPARAM(300,200));
        run(selected?"mouse_pan_selected":"mouse_pan",24,[&](int i){studio_i18n::sendMessage(canvas,WM_MOUSEMOVE,MK_MBUTTON,MAKELPARAM(304+i*4,202+i*2));});
        dump(selected?"pan_selected":"pan_empty");
        auto after=s.view();
        studio_i18n::sendMessage(canvas,WM_MBUTTONUP,0,MAKELPARAM(396,248));
        bool preserved=s.serial==revision&&s.rebuilds==builds&&s.history.cursor()==history&&s.dirty==dirty&&s.selected==originalSelection;
        bool exact=core::length(after.center-(before.center-Vec2(96,48)*before.docPerDevice()))<1e-7;
        out<<"mouse_pan_check selected="<<selected<<" preserved="<<preserved<<" exact_delta="<<exact<<" released="<<(!pan&&GetCapture()!=canvas)<<"\n";
        drawFrame();
    }
    s.selected.clear();s.fit();drawFrame();
#ifdef MOLECULE_STUDIO_DX11
    if(dx11Renderer)dx11Renderer->setInteractive(true);
#endif
    run("zoom_in",24,[&](int){auto v=s.view();v.scale*=1.06;s.setView(v);});
    dump("zoom_in_stretched");
#ifdef MOLECULE_STUDIO_DX11
    if(dx11Renderer){dx11Renderer->setInteractive(false);double settle=drawFrame();out<<"zoom_in_settle_ms="<<settle<<" build_us="<<lastStats.buildMicros<<" draw_us="<<lastStats.drawMicros<<" triangles="<<lastStats.triangles<<"\n";}
    dump("zoom_in_settle");
    if(dx11Renderer)dx11Renderer->setInteractive(true);
#endif
    run("zoom_out",24,[&](int){auto v=s.view();v.scale/=1.06;s.setView(v);});
#ifdef MOLECULE_STUDIO_DX11
    if(dx11Renderer){dx11Renderer->setInteractive(false);double settle=drawFrame();out<<"zoom_out_settle_ms="<<settle<<" build_us="<<lastStats.buildMicros<<" draw_us="<<lastStats.drawMicros<<" triangles="<<lastStats.triangles<<"\n";}
    dump("zoom_out_settle");
#endif
    run("select_toggle",8,[&](int i){if(i%2)s.selected=s.all();else s.selected.clear();});
    for(double zoom: {2.0,4.0}){
        s.selected.clear();s.fit();{auto v=s.view();v.scale*=zoom;s.setView(v);}drawFrame();
        std::string prefix="x"+std::to_string(int(zoom));
        run((prefix+"_static").c_str(),4,[](int){});
        dump(prefix.c_str());
        run((prefix+"_pan").c_str(),12,[&](int){auto v=s.view();v.center.x+=6;s.setView(v);});
    }
    s.selected.clear();s.fit();drawFrame();
    ObjectId target=kInvalidObjectId;Vec2 dev;double best=1e18;
    for(const auto& atom:s.doc.atoms().records())if(atom.isAlive()){
        Vec2 d=s.view().toDevice(atom.position);
        if(d.x<30||d.y<30||d.x>s.renderView.widthPx-30||d.y>s.renderView.heightPx-30)continue;
        double distance=std::hypot(d.x-s.renderView.widthPx*0.5,d.y-s.renderView.heightPx*0.5);
        if(distance<best){best=distance;target=atom.id;dev=d;}
    }
    if(target!=kInvalidObjectId){
        int x=int(dev.x),y=int(dev.y);
        studio_i18n::sendMessage(canvas,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(x,y));
        out<<"drag_atom_hit="<<(s.selected.empty()?0:1)<<"\n";
        for(int i=0;i<16;++i){
            studio_i18n::sendMessage(canvas,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(x+i*3,y+i*2));
            frameLine("drag_atom_frame",i,drawFrame());
        }
        double releaseStart=now();
        studio_i18n::sendMessage(canvas,WM_LBUTTONUP,0,MAKELPARAM(x+45,y+30));
        out<<"drag_atom_release_ms="<<(now()-releaseStart)<<"\n";
        drawFrame();
        dump("drag_atom");
        out<<"drag_atom_after_ms="<<lastFrameMs<<" build_us="<<lastStats.buildMicros<<" draw_us="<<lastStats.drawMicros<<"\n";
    }
    s.selected=s.all();s.fit();drawFrame();
    out<<"all_selected="<<s.selected.size()<<"\n";
    if(!s.selected.empty()){
        Vec2 anchor=s.view().toDevice(Vec2());
        // Pick an atom inside the frame, away from resize/rotate handles.
        for(const auto& atom:s.doc.atoms().records())if(atom.isAlive()){
            auto point=s.view().toDevice(atom.position);
            if(point.x>20&&point.y>20&&point.x<s.renderView.widthPx-20&&point.y<s.renderView.heightPx-20&&selectionHandleAt(point)<0){anchor=point;break;}
        }
        int x=int(anchor.x),y=int(anchor.y);
        studio_i18n::sendMessage(canvas,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(x,y));
        Vec2 diagnosticDelta;std::vector<uint64_t> diagnosticKeys;
        out<<"drag_selection_object="<<s.objectDragActive()<<" transform="<<transformDragging<<" rigid="<<s.rigidDragPreview(&diagnosticDelta,&diagnosticKeys)<<"\n";
        run("drag_selection",10,[&](int i){studio_i18n::sendMessage(canvas,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(x+i*3,y+i*2));});
        studio_i18n::sendMessage(canvas,WM_LBUTTONUP,0,MAKELPARAM(x+27,y+18));
        drawFrame();
        out<<"drag_selection_after_ms="<<lastFrameMs<<" build_us="<<lastStats.buildMicros<<" draw_us="<<lastStats.drawMicros<<"\n";
    }
    if(s.doc.arrows().size()&& !s.selected.empty()){
        auto refs=s.selected;
        auto handles=selectionHandlePoints();
        if(handles.size()==9){
            auto pixel=s.view().toDevice(handles[7]);
            if(beginSelectionTransform(pixel,0)){
                auto end=pixel+Vec2(24,18);
                run("scale_selection",10,[&](int i){updateSelectionTransform(pixel+(end-pixel)*(i/9.),0);});
                double start=now();finishSelectionTransform(end,0);out<<"scale_commit_ms="<<(now()-start)<<"\n";
            }
        }
        Document copy;double start=now();auto e=studioio::append(s.doc,copy,refs,Vec2(20,20),nullptr);
        out<<"copy_selection_model_ms="<<(now()-start)<<" ok="<<e.ok()<<" arrows="<<copy.arrows().size()<<"\n";
    }
    s.selected.clear();
    out<<"done\n";
}
#include "clone_preview_checks.hpp"
#include "rigid_drag_checks.hpp"
#include "performance_ai_checks.hpp"
}
static App* createEditorTab(HINSTANCE,HWND,const std::string&,bool,std::unique_ptr<App> editor=nullptr);
namespace {
#include "nmr_tabs_rotation_checks.hpp"
#include "nmr_parallel_checks.hpp"
void App::firstEditBench(const std::string& file,const std::string& outPath){
    if(std::getenv("MOLECULE_STUDIO_EXPAND_ARTIFACT_CHECK")){
      CreateDirectoryW(W(outPath).c_str(),0);
      auto check=[](bool ok,const char* why){if(!ok)throw std::runtime_error(why);};
      auto adjacency=[&](){for(const auto& a:s.doc.atoms().records())if(a.isAlive()){
        std::vector<ObjectId> actual,expected;
        for(auto id:s.doc.incidentBonds(a.id)){auto b=s.doc.bonds().alive(id);if(b)actual.push_back(id);}
        for(const auto& b:s.doc.bonds().records())if(b.isAlive()&&(b.beginAtom==a.id||b.endAtom==a.id))expected.push_back(b.id);
        std::sort(actual.begin(),actual.end());std::sort(expected.begin(),expected.end());check(actual==expected,"adjacency matches live bond endpoints");
      }};
      check(s.open(file).ok(),"open fixture");s.selected.clear();s.fit();screenshot(outPath+"/before.png");s.selected=s.all();auto original=s.doc.digest();expandGroups();check(expandPending,"expanded");adjacency();check(studio::validation::overValentAtoms(s.doc).empty(),"expansion has no false valence warnings");
      auto expanded=s.doc.digest();s.selected.clear();s.fit();screenshot(outPath+"/expanded-live.png");s.save(outPath+"/expanded-live.cdxml",true);s.refresh();screenshot(outPath+"/expanded-refresh.png");
      check(s.undo().ok()&&s.doc.digest()==original,"undo expansion");adjacency();check(s.undo(true).ok()&&s.doc.digest()==expanded,"redo expansion");adjacency();check(studio::validation::overValentAtoms(s.doc).empty(),"redo valence");
      s.selected=s.all();chemistryAction("clean");adjacency();check(studio::validation::overValentAtoms(s.doc).empty(),"cleanup valence");s.selected.clear();s.fit();screenshot(outPath+"/clean.png");
      std::ofstream(outPath+"/artifact-checks.json")<<"{\"passed\":true,\"adjacency_matches_bonds\":true,\"no_false_valence\":true,\"undo_redo\":true,\"cleanup\":true}";s.dirty=false;return;
    }
    if(std::getenv("MOLECULE_STUDIO_NMR_PARALLEL_CHECK")){checkNmrParallel(*this,file,outPath);return;}
    if(std::getenv("MOLECULE_STUDIO_NMR_ROTATION_CHECK")){checkNmrTabsAndRotation(*this,file,outPath);return;}
    if(std::getenv("MOLECULE_STUDIO_PERFORMANCE_AI_CHECK")){performanceAiCheck(file,outPath);return;}
    if(std::getenv("MOLECULE_STUDIO_RIGID_DRAG_CHECK")){rigidDragCheck(outPath);return;}
    if(std::getenv("MOLECULE_STUDIO_CLONE_CHECK")){clonePreviewCheck(outPath);return;}
    std::ofstream out(outPath);
    double t0=now();
    auto openError=s.open(file);
    out<<"open_ok="<<(openError.ok()?1:0)<<" open_ms="<<(now()-t0)<<"\n";
    if(!openError.ok()){out<<"open_error="<<openError.message<<"\n";return;}
    s.fit();updateInfo();invalidate();UpdateWindow(h);UpdateWindow(canvas);
    ObjectId target=kInvalidObjectId;Vec2 dev;double best=1e18;
    for(const auto& atom:s.doc.atoms().records())if(atom.isAlive()){
        Vec2 d=s.view().toDevice(atom.position);
        if(d.x<30||d.y<30||d.x>width-30||d.y>height-30)continue;
        double distance=std::hypot(d.x-width*0.5,d.y-height*0.5);
        if(distance<best){best=distance;target=atom.id;dev=d;}
    }
    out<<"target="<<target<<"\n";
    if(target==kInvalidObjectId)return;
    if(std::getenv("MOLECULE_STUDIO_FIRST_TEXT")){
        int x=int(dev.x),y=int(dev.y);
        double a=now();
        studio_i18n::sendMessage(canvas,WM_LBUTTONDBLCLK,MK_LBUTTON,MAKELPARAM(x,y));
        UpdateWindow(h);UpdateWindow(canvas);
        out<<"text_open_ms="<<(now()-a)<<" edit="<<(edit?1:0)<<"\n";
        if(edit){
            const wchar_t* keys=L"NO";
            for(int i=0;i<3;++i){
                a=now();
                if(i<2)studio_i18n::sendMessage(edit,WM_CHAR,WPARAM(keys[i]),1);
                else studio_i18n::sendMessage(edit,WM_CHAR,WPARAM(VK_BACK),1);
                UpdateWindow(h);UpdateWindow(canvas);
                out<<"text_char"<<i<<"_ms="<<(now()-a)<<" frame_ms="<<lastFrameMs<<" pre_ms="<<lastPreMs<<" build_us="<<lastStats.buildMicros<<" sc_ms="<<lastSceneMs<<" dr_ms="<<lastDrawMs<<"\n";
            }
            screenshot(outPath+".text.png",false,false);
            // Discard the benchmark's input so its text cannot open a group-choice dialog.
            a=now();finishText(false);UpdateWindow(h);UpdateWindow(canvas);
            out<<"text_close_ms="<<(now()-a)<<"\n";
        }
        out<<"done\n";return;
    }
    if(std::getenv("MOLECULE_STUDIO_FIRST_DRAG")){
        int x=int(dev.x),y=int(dev.y);
        double a=now();studio_i18n::sendMessage(canvas,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(x,y));UpdateWindow(canvas);
        out<<"drag_press_ms="<<(now()-a)<<" canvas_ms="<<canvasMs<<"\n";
        for(int pass=1;pass<=2;++pass){
            if(pass==2){
                a=now();studio_i18n::sendMessage(canvas,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(x,y));UpdateWindow(canvas);
                out<<"drag2_press_ms="<<(now()-a)<<" canvas_ms="<<canvasMs<<"\n";
            }
            for(int i=1;i<=6;++i){
                a=now();double c0=canvasMs;
                studio_i18n::sendMessage(canvas,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(x+(pass-1)*40+i*3,y+(pass-1)*40+i*3));UpdateWindow(canvas);
                out<<"drag"<<pass<<"_move"<<i<<"_ms="<<(now()-a)<<" canvas_ms="<<(canvasMs-c0)<<" build_us="<<lastStats.buildMicros<<" frame_ms="<<lastFrameMs<<" pre_ms="<<lastPreMs<<" ov_ms="<<lastOverlayMs<<" dr_ms="<<lastDrawMs<<" sc_ms="<<lastSceneMs<<" gu_ms="<<lastGuidesMs<<"\n";
            }
            a=now();studio_i18n::sendMessage(canvas,WM_LBUTTONUP,0,MAKELPARAM(x+(pass-1)*40+18,y+(pass-1)*40+18));UpdateWindow(canvas);
            out<<"drag"<<pass<<"_release_ms="<<(now()-a)<<" canvas_ms="<<canvasMs<<"\n";
        }
        out<<"done\n";return;
    }
    s.selected={ObjectRef(ObjectKind::Atom,target)};
    double a=now();updateInfo();invalidate();UpdateWindow(h);UpdateWindow(canvas);out<<"select_ms="<<(now()-a)<<"\n";
    auto step=[&](const char* tag,int element){
        a=now();
        auto e=s.submit(commands::setElements({target},element),tag);
        double b=now();
        updateInfo();invalidate();double c0=canvasMs;UpdateWindow(h);UpdateWindow(canvas);double c=now();
        out<<tag<<" ok="<<(e.ok()?1:0)<<" submit_ms="<<(b-a)<<" paint_ms="<<(c-b)
           <<" canvas_ms="<<(canvasMs-c0)<<" build_us="<<lastStats.buildMicros<<" draw_us="<<lastStats.drawMicros
           <<" so_ms="<<lastSceneMs<<" ov_ms="<<lastOverlayMs<<" dr_ms="<<lastDrawMs<<" pr_ms="<<lastPresentMs;
#ifdef MOLECULE_STUDIO_DX11
        if(dx11Renderer)out<<" sync_us="<<dx11Renderer->syncMicros()<<" batch_us="<<dx11Renderer->batchMicros()<<" vb_us="<<dx11Renderer->vertexMicros()<<" mesh_rebuilds="<<lastStats.meshRebuilds;
#endif
        out<<"\n";
    };
    const int cur=s.doc.atoms().get(target)->element;
    const int other=cur==6?8:6;
    step("edit1_real",other);
    step("edit2_noop",other);
    step("edit3_real",cur);
    step("edit4_noop",cur);
    out<<"done\n";
}

#include "endpoint_double_click_checks.hpp"
#include "chemdraw_compatibility_checks.hpp"
void App::selftest(){
    // The suite writes fixtures, screenshots and the final tests.json into
    // testOut; the command line hands us a path that may not exist yet. Create
    // it so a clean "delete the output directory, then run --test" works.
    CreateDirectoryW(W(testOut).c_str(),0);
    DeleteFileW(W(testOut+"/failure.txt").c_str());DeleteFileW(W(testOut+"/tests.json").c_str());
    auto checkNames=[&](){
#include "name_link_checks.hpp"
    };
    if(std::getenv("MOLECULE_STUDIO_NAME_CHECK")){checkNames();s.dirty=false;PostMessageW(h,WM_CLOSE,0,0);return;}
    if(perspectiveChecking){checkStructurePerspective(*this,testOut);s.dirty=false;PostMessageW(h,WM_CLOSE,0,0);return;}
    if(hoverDeleteChecking){if(std::getenv("MOLECULE_STUDIO_TEMPLATE_DRAG_CHECK"))templateDragCheck(*this,testOut);else checkHoverDelete(*this,testOut);s.dirty=false;PostMessageW(h,WM_CLOSE,0,0);return;}
    if(rapidSproutChecking){checkRapidSproutHotkeys(*this,testOut);s.dirty=false;PostMessageW(h,WM_CLOSE,0,0);return;}
    // ChemDraw-facing save invariants run first: they are cheap, self-contained, and
    // a regression here makes every CDXML the product writes unreadable.
    cdxmlColorCheck(testOut);
    chemdrawCompatibilityCheck(*this,testOut);
    if(std::getenv("MOLECULE_STUDIO_COMPAT_ONLY")){s.dirty=false;PostMessageW(h,WM_CLOSE,0,0);return;}
    endpointDoubleClickCheck(*this,testOut);
#include "valence_warning_tests.hpp"
#include "interaction_tests.hpp"
#include "sprout_hotkey_tests.hpp"
    checkRapidSproutHotkeys(*this,testOut);
    checkStructurePerspective(*this,testOut);
    checkHoverDelete(*this,testOut);
#include "chemistry_tests.hpp"
#include "carbonyl_tests.hpp"
#include "aldehyde_angle_tests.hpp"
#include "stereo_render_tests.hpp"
#include "shortcut_hint_tests.hpp"
#include "cursor_cleanup_tests.hpp"
#include "compatible_renderer_tests.hpp"
#include "paste_format_checks.hpp"
    checkNames();
    {
        Session drawn;drawn.activateCommand("chooseRingTool_Benzene");drawn.gesture(PointerPhase::Down,Vec2(),0);drawn.gesture(PointerPhase::Up,Vec2(),0);auto e=drawn.save(testOut+"/toolbar_benzene.cdxml",true);require(e.ok(),e.message.c_str());std::string bytes;persistence::readFileBytes(testOut+"/toolbar_benzene.cdxml",&bytes);tinyxml2::XMLDocument xml;require(xml.Parse(bytes.c_str())==tinyxml2::XML_SUCCESS,"parse actual toolbar benzene");int singles=0,doubles=0,aromatic=0;auto fragment=xml.RootElement()->FirstChildElement("page")->FirstChildElement("fragment");for(auto b=fragment->FirstChildElement("b");b;b=b->NextSiblingElement("b")){std::string order=b->Attribute("Order");if(order=="1")++singles;if(order=="2")++doubles;if(order=="1.5")++aromatic;}require(singles==3&&doubles==3&&aromatic==0,"tool-created benzene must export three explicit double bonds");
    }
    {
        s.doc=Document();s.history.clear();s.selected.clear();s.input.bindDocument(s.doc.id());s.refresh();auto view=s.view();view.scale=1;view.center=Vec2();s.setView(view);s.activateCommand("chooseEdittingTool_Text");
        auto pixel=s.view().toDevice(Vec2(-30,20));LPARAM where=MAKELPARAM(int(pixel.x),int(pixel.y));auto before=s.doc.digest();studio_i18n::sendMessage(canvas,WM_LBUTTONDOWN,MK_LBUTTON,where);studio_i18n::sendMessage(canvas,WM_LBUTTONUP,0,where);require(textEditor.active&&IsWindowVisible(edit),"text tool enters inline editor");require(s.doc.stats().aliveTexts==0,"empty text draft creates no document object");
        RECT editorBounds,canvasBounds;GetWindowRect(edit,&editorBounds);GetWindowRect(canvas,&canvasBounds);require(std::abs(editorBounds.left-canvasBounds.left-int(pixel.x))<6,"inline editor stays at clicked x");require(editorBounds.top<canvasBounds.top+int(pixel.y),"text baseline at clicked y");
        studio_i18n::sendMessage(edit,EM_REPLACESEL,TRUE,(LPARAM)L"Benzene 123 中文");studio_i18n::sendMessage(edit,EM_REPLACESEL,TRUE,(LPARAM)L"\rSecond line");require(textEditor.value().find(L"中文")!=std::wstring::npos,"native Unicode entry");POINT scroll={};studio_i18n::sendMessage(edit,EM_GETSCROLLPOS,0,(LPARAM)&scroll);require(scroll.y==0,"inline multiline editor must keep the first line visible");studio_i18n::sendMessage(edit,WM_KEYDOWN,VK_RETURN,0);require(!textEditor.active&&s.doc.stats().aliveTexts==1,"Enter commits inline text");require(fullText(s.doc,0)=="Benzene 123 中文\nSecond line",(std::string("native Enter becomes a stored line break: ")+fullText(s.doc,0)).c_str());require(s.doc.texts().get(0)->size==10,"original Arial 10-point default");auto committed=s.doc.digest();require(s.undo().ok()&&s.doc.digest()==before,"one completed caption is one undo step");require(s.undo(true).ok()&&s.doc.digest()==committed,"redo complete caption");
        openText(0);textEditor.select(0,7);textEditor.toggle(kBold);textEditor.setFont("Times New Roman");finishText(true);auto runs=s.doc.runs(0);require(runs.size()>=2&&(runs.front().flags&kBold)&&runs.front().fontName=="Times New Roman","format only selected characters");require(fullText(s.doc,0)=="Benzene 123 中文\nSecond line","formatting preserves caption text");
        auto e=s.save(testOut+"/inline_text.cdxml",true);require(e.ok(),e.message.c_str());Session reloaded;e=reloaded.open(testOut+"/inline_text.cdxml");require(e.ok(),e.message.c_str());require(fullText(reloaded.doc,0)==fullText(s.doc,0),"inline multiline CDXML text roundtrip");
        textEditor.begin(kInvalidObjectId,kInvalidObjectId,Vec2(50,50));finishText(true);require(s.doc.stats().aliveTexts==1,"empty draft leaves no blank caption");
        s.selected=s.all();screenshot(testOut+"/text_at_100percent.png");
    }

    // P1 drawing UX: ChemDraw's Arial 10 default, automatic abbreviation case
    // at a bond terminus, object-level text formatting without the editor, and
    // the expanded first-run toolbar.
    {
        s.doc=Document();drawingSettings.apply(s.doc);s.history.clear();s.selected.clear();s.input.bindDocument(s.doc.id());s.refresh();
        require(s.doc.defaultFont()=="Arial"&&std::abs(s.doc.defaultTextSize()-10)<1e-6,"new document uses the ChemDraw Arial 10 default");
        textEditor.begin(kInvalidObjectId,kInvalidObjectId,Vec2(0,0));
        studio_i18n::sendMessage(edit,EM_REPLACESEL,TRUE,(LPARAM)L"Default font");require(textEditor.finish(true).ok(),"commit default-font caption");
        ObjectId caption=kInvalidObjectId;for(const auto& text:s.doc.texts().records())if(text.isAlive())caption=text.id;
        require(caption!=kInvalidObjectId&&!s.doc.runs(caption).empty()&&s.doc.runs(caption).front().fontName=="Arial","new caption is Arial");
        require(std::abs(textBaseSize(s.doc,caption)-10)<1e-6,"new caption is 10 pt");
        ObjectId left,right,bond;
        require(s.doc.addAtom(Vec2(0,40),6,&left).ok()&&s.doc.addAtom(Vec2(30,40),6,&right).ok()&&s.doc.addBond(left,right,&bond).ok(),"label fixture");
        s.refresh();openText(kInvalidObjectId,right);
        require(textEditor.family=="Arial"&&std::abs(textEditor.size-10)<1e-6,"bond-end label editor uses Arial 10");
        studio_i18n::sendMessage(edit,EM_REPLACESEL,TRUE,(LPARAM)L"cn");require(finishText(true),"commit lower-case cyano");
        require(s.doc.atomLabel(right)=="CN","bond-end cn is auto-cased to CN");
        require(static_cast<const Document&>(s.doc).extensions(ObjectRef(ObjectKind::Atom,right)).findValue("studio.nickname.fragment")!=nullptr,"CN is recognised as a functional group");
        auto expansion=functional_groups::prepareExpansion(s.doc,right);
        require(expansion.anchor!=kInvalidObjectId&&expansion.graph&&expansion.graph->atoms().size()>=2,"cyano expands to a nitrile");
        require(chemcompletion::normalize("Co")=="Co"&&chemcompletion::normalize("Cn")=="Cn"&&chemcompletion::normalize("N")=="N","exactly typed element symbols keep their case");
        require(chemcompletion::normalize("bpin")=="Bpin"&&chemcompletion::normalize("tbu")=="tBu"&&chemcompletion::normalize("boc")=="Boc","new abbreviations are auto-cased");
        require(chemcompletion::normalize("iam")=="iam","unreviewed ambiguous key is not guessed");
        auto formatDigest=s.doc.digest();s.selected={ObjectRef(ObjectKind::Text,caption)};
        execute(Button("","加粗","","@flag",kBold));
        require(!s.doc.runs(caption).empty()&&(s.doc.runs(caption).front().flags&kBold)!=0,"bold applies to the selected text object without opening the editor");
        execute(Button("","增大字号","","@size",1));
        require(std::abs(textBaseSize(s.doc,caption)-11)<1e-6,"size button grows the selected text from its inherited size");
        require(s.undo().ok()&&s.undo().ok()&&s.doc.digest()==formatDigest,"object text formatting is undoable");
        std::wstring ribbon=W(testOut)+L"/ribbon-default.ini";DeleteFileW(ribbon.c_str());loadRibbon(ribbon);
        require(!ribbonCompact&&ribbonPinned&&ribbonVisible,"first run opens the expanded toolbar");
        WritePrivateProfileStringW(L"Ribbon",L"Compact",L"1",ribbon.c_str());loadRibbon(ribbon);
        require(ribbonCompact,"a saved compact preference is still honored");
        DeleteFileW(ribbon.c_str());loadRibbon();ribbonCompact=false;ribbonVisible=true;layout();
    }

    {
        std::vector<std::string> files;for(int variant=0;variant<32;++variant){auto path=testOut+"/project-corpus-"+std::to_string(variant)+".cdxml";std::ofstream(path)<<projectCorpusXml(variant);files.push_back(path);}std::ofstream report(testOut+"/corpus.tsv");report<<"file\tatoms\tbonds\tstatus\n";
        size_t i=0;for(auto f:files){Session a;auto e=a.open(f);require(e.ok(),(f+": "+e.message).c_str());std::string dst=testOut+"/corpus_"+std::to_string(i++)+".cdxml";e=a.save(dst,true);require(e.ok(),(f+": "+e.message).c_str());Session b;e=b.open(dst);require(e.ok(),(f+": "+e.message).c_str());require(a.doc.stats().aliveAtoms==b.doc.stats().aliveAtoms&&a.doc.stats().aliveBonds==b.doc.stats().aliveBonds,"corpus atom/bond counts changed");
            std::vector<std::string> left,right;auto graph=[](const Document& d){std::vector<std::string> keys;for(auto& atom:d.atoms().records())if(atom.isAlive()){std::vector<int> neighbors;for(auto& bond:d.bonds().records())if(bond.isAlive()&&(bond.beginAtom==atom.id||bond.endAtom==atom.id))neighbors.push_back(int(bond.order)*1000+d.atoms().get(bond.beginAtom==atom.id?bond.endAtom:bond.beginAtom)->element);std::sort(neighbors.begin(),neighbors.end());std::ostringstream key;key<<atom.element<<','<<atom.semantics.charge<<','<<atom.semantics.isotope<<','<<d.atomLabel(atom.id);for(auto n:neighbors)key<<','<<n;keys.push_back(key.str());}std::sort(keys.begin(),keys.end());return keys;};require(graph(a.doc)==graph(b.doc),(f+": chemistry changed").c_str());report<<f<<'\t'<<a.doc.stats().aliveAtoms<<'\t'<<a.doc.stats().aliveBonds<<"\tPASS\n";
        }
        require(files.size()>=30,"compatibility corpus missing");
    }

    {
        // ChemDraw 21 wraps query-atom labels in <objecttag Name="query"> and writes
        // page metadata as id-less <annotation> elements at page level. Both used to
        // abort the load with "unsupported node child" / "object has no CDXML id".
        const std::string fixture =
            "<?xml version=\"1.0\" encoding=\"UTF-8\" ?>\n"
            "<CDXML CreationProgram=\"MoleculeStudio 0.9.3.2\" BoundingBox=\"0 0 500 500\" LabelFont=\"3\" LabelSize=\"10\" BondLength=\"14.4\" color=\"0\" bgcolor=\"1\">\n"
            "<fonttable><font id=\"3\" charset=\"iso-8859-1\" name=\"Arial\"/></fonttable>\n"
            "<colortable><color r=\"1\" g=\"1\" b=\"1\"/><color r=\"0\" g=\"0\" b=\"0\"/></colortable>\n"
            "<page id=\"100\" BoundingBox=\"0 0 500 500\" WidthPages=\"1\" HeightPages=\"1\">\n"
            "<fragment id=\"101\">\n"
            "<n id=\"102\" p=\"100 100\" FreeSites=\"1\" AS=\"N\"><objecttag TagType=\"Unknown\" Name=\"query\"><t p=\"98 104\" CaptionLineHeight=\"variable\"><s font=\"3\" size=\"8.1\" color=\"0\">*</s></t></objecttag></n>\n"
            "</fragment>\n"
            "<annotation Keyword=\"GUID\" Content=\"00000000-0000-0000-0000-000000000000\"/>\n"
            "<annotation Keyword=\"Name\" Content=\"Test Page\"/>\n"
            "</page>\n</CDXML>\n";
        const std::string fixturePath=testOut+"/objecttag_annotation.cdxml";
        {std::ofstream f(fixturePath.c_str(),std::ios::binary);f.write(fixture.data(),fixture.size());}
        Session query;auto qe=query.open(fixturePath);require(qe.ok(),("objecttag query import: "+qe.message).c_str());
        require(query.doc.stats().aliveAtoms==1,"objecttag query atom imported");
        auto queryTags=static_cast<const Document&>(query.doc).extensions(ObjectRef(ObjectKind::Atom,0)).findValue("studio.atom.tags");
        require(queryTags&&queryTags->find(">*<")!=std::string::npos&&query.doc.atomLabel(0).empty(),"objecttag query stays a separate visible annotation");
        bool queryVisible=false;for(const auto& primitive:query.scene.primitives())if(primitive.source==ObjectRef(ObjectKind::Atom,0)&&(!primitive.points.empty()||!primitive.subpaths.empty()))queryVisible=true;
        require(queryVisible,"objecttag query produces visible geometry");
        const std::string roundTrip=testOut+"/objecttag_annotation_roundtrip.cdxml";
        auto qs=query.save(roundTrip,true);require(qs.ok(),qs.message.c_str());
        Session queryBack;auto qb=queryBack.open(roundTrip);require(qb.ok(),("objecttag roundtrip: "+qb.message).c_str());
        auto roundTripTags=static_cast<const Document&>(queryBack.doc).extensions(ObjectRef(ObjectKind::Atom,0)).findValue("studio.atom.tags");
        require(queryBack.doc.stats().aliveAtoms==1&&roundTripTags&&roundTripTags->find(">*<")!=std::string::npos&&queryBack.doc.atomLabel(0).empty(),"objecttag query survives save/reload");
    }

    {
        Session imported;auto e=persistence::readCdxml(projectBenzeneXml(),imported.doc);require(e.ok(),e.message.c_str());require(imported.doc.stats().aliveAtoms==6,"project CDXML import");require(imported.doc.defaultFont()=="Arial","resolve numeric font ID");
        ObjectId tid;imported.doc.addText(Vec2(80,80),12,"Font 中文",&tid);auto runs=imported.doc.runs(tid);for(auto& run:runs)run.fontName="Times New Roman";imported.doc.setTextRuns(tid,runs);imported.refresh();
        std::string original=projectBenzeneXml();auto encoding=original.find("UTF-8");if(encoding!=std::string::npos)original.replace(encoding,5,"UTF-16");auto wide=W(original);std::ofstream utf16(testOut+"/utf16.cdxml",std::ios::binary);utf16.put(char(255));utf16.put(char(254));utf16.write((const char*)wide.data(),wide.size()*sizeof(wchar_t));utf16.close();Session unicode;auto ue=unicode.open(testOut+"/utf16.cdxml");require(ue.ok()&&unicode.doc.stats().aliveAtoms==6,"UTF16 CDXML import");

        auto p=studioio::Page::get(imported.doc);require(p.valid(),"import page size");
        e=imported.save(testOut+"/cdxml_import_export.cdxml",true);require(e.ok(),e.message.c_str());Session fonts;e=fonts.open(testOut+"/cdxml_import_export.cdxml");require(e.ok(),e.message.c_str());bool times=false;for(const auto& text:fonts.doc.texts().records())if(text.isAlive())for(const auto& run:fonts.doc.runs(text.id))if(run.fontName=="Times New Roman")times=true;require(times,"new font table entry on imported document");
    }
    {
        Session clip;clip.activateCommand("chooseRingTool_Benzene");clip.gesture(PointerPhase::Down,Vec2(),0);clip.gesture(PointerPhase::Up,Vec2(),0);
        ObjectId text;clip.doc.addText(Vec2(-20,55),12,"Benzene 中文",&text);
        std::vector<TextRun> rich(2);rich[0].utf8="Benzene";rich[0].flags=kBold;rich[1].utf8=" 中文";rich[1].flags=kItalic;rich[1].size=14;clip.doc.setTextRuns(text,rich);
        PathRecord path;path.points={Vec2(80,20),Vec2(100,50)};ObjectId pid;clip.doc.addPath(path,&pid);clip.refresh();clip.selected=clip.all();
        Session oleSource;std::vector<ObjectId> ringIds;for(int i=0;i<6;i++){ObjectId id;double angle=6.2831853*i/6;oleSource.doc.addAtom(Vec2(45*cos(angle),45*sin(angle)),6,&id);ringIds.push_back(id);}for(int i=0;i<6;i++){ObjectId bond;oleSource.doc.addBond(ringIds[i],ringIds[(i+1)%6],&bond);if(i%2==0)oleSource.doc.setBondOrder(bond,BondOrder::Double);}oleSource.refresh();oleSource.selected=oleSource.all();
        require(studioio::copy(oleSource,canvas,false).ok(),"OLE clipboard copy");
        {IDataObject* oleClip=nullptr;require(SUCCEEDED(OleGetClipboard(&oleClip))&&oleClip,"OLE clipboard publisher");
         FORMATETC oleEtc={};oleEtc.cfFormat=CLIPFORMAT(ole::fmtEmbedSource());oleEtc.dwAspect=DVASPECT_CONTENT;oleEtc.lindex=-1;oleEtc.tymed=TYMED_ISTORAGE;
         STGMEDIUM oleMedium={};HRESULT oleHr=oleClip->GetData(&oleEtc,&oleMedium);
         {std::ofstream diagnostic(testOut+"/ole_getdata.txt");diagnostic<<"hr=0x"<<std::hex<<(unsigned long)oleHr<<std::dec<<" tymed=0x"<<std::hex<<(unsigned long)oleMedium.tymed<<std::dec<<" cf="<<unsigned(oleEtc.cfFormat)<<" contents="<<(oleMedium.pstg?ole::readContents(oleMedium.pstg).size():0)<<"\n";}
         require(SUCCEEDED(oleHr)&&oleMedium.tymed==TYMED_ISTORAGE,"OLE Embed Source storage");
         CLSID oleClass={};require(SUCCEEDED(ReadClassStg(oleMedium.pstg,&oleClass))&&IsEqualCLSID(oleClass,ole::kDocClsid),"OLE storage class");
         std::string oleContents=ole::readContents(oleMedium.pstg);require(!oleContents.empty(),"OLE CONTENTS stream");
         IStorage* oleTestStg=ole::createMemoryStorage();IOleObject* oleLoaded=nullptr;
         HRESULT oleCreateHr=OleCreateFromData(oleClip,IID_IOleObject,OLERENDER_DRAW,nullptr,nullptr,oleTestStg,(void**)&oleLoaded);
         require(SUCCEEDED(oleCreateHr)&&oleLoaded,"OLE CreateFromData");
         if(oleLoaded)oleLoaded->Release();if(oleTestStg)oleTestStg->Release();
         Document previewDoc;std::istringstream previewIn(oleContents);Error previewError=integration::loadSafeNative(previewDoc,previewIn);
         size_t previewTriangles=0;std::string previewDiagnostics;HENHMETAFILE preview=previewError.ok()?olepreview::renderDocument(previewDoc,SIZE{4000,3000},&previewTriangles,&previewDiagnostics):nullptr;
         {std::ofstream diagnosticFile(testOut+"/ole_scene.txt");diagnosticFile<<previewDiagnostics;}
         ENHMETAHEADER header={};UINT headerSize=preview?GetEnhMetaFileHeader(preview,sizeof(header),&header):0;UINT previewBits=preview?GetEnhMetaFileBits(preview,0,nullptr):0;
         {Session debugSession;debugSession.doc=previewDoc;debugSession.refresh();Box debugBounds=debugSession.scene.bounds();std::ofstream emfLog(testOut+"/ole_emf.txt");emfLog<<"load="<<previewError.ok()<<" message="<<previewError.message<<" handle="<<(void*)preview<<" header="<<headerSize<<" bits="<<previewBits<<" triangles="<<previewTriangles<<" scene="<<debugSession.scene.size()<<" bounds="<<debugBounds.min.x<<","<<debugBounds.min.y<<","<<debugBounds.max.x<<","<<debugBounds.max.y<<" status="<<debugSession.status<<"\n";}
         require(preview&&headerSize>0,"OLE EMF preview");
         if(preview){UINT previewBytes=GetEnhMetaFileBits(preview,0,nullptr);std::vector<BYTE> emfData(previewBytes);if(previewBytes)GetEnhMetaFileBits(preview,previewBytes,emfData.data());std::ofstream emfFile(testOut+"/ole_preview.emf",std::ios::binary);emfFile.write(reinterpret_cast<const char*>(emfData.data()),emfData.size());}
         if(preview)DeleteEnhMetaFile(preview);
         ReleaseStgMedium(&oleMedium);oleClip->Release();}
        require(studioio::copy(clip,canvas,false).ok(),"copy to real system clipboard");
        std::ofstream beforeFile(testOut+"/clipboard_before.r62doc");r62::integration::saveSafeNative(clip.doc,beforeFile);beforeFile.close();auto digest=clip.doc.digest();auto n=clip.doc.stats().aliveAtoms;
        auto e=studioio::paste(clip,canvas);require(e.ok(),e.message.c_str());require(clip.doc.stats().aliveAtoms==n*2&&clip.dirty,"paste draws and marks dirty");require(clip.doc.paths().size()==2,"copy graphics");require(clip.doc.runs(1).size()==2,"paste preserves rich text runs");
        auto pasted=clip.doc.digest();auto undoError=clip.undo();std::ofstream afterFile(testOut+"/clipboard_after_undo.r62doc");r62::integration::saveSafeNative(clip.doc,afterFile);afterFile.close();require(undoError.ok(),undoError.message.c_str());require(clip.doc.digest()==digest,"paste is one undo step");require(clip.undo(true).ok()&&clip.doc.digest()==pasted,"redo paste");
        auto first=clip.doc.atoms().records().back().position;e=studioio::paste(clip,canvas);require(e.ok(),e.message.c_str());auto second=clip.doc.atoms().records().back().position;require(second.x>first.x&&second.y>first.y,"repeated paste cascades down right");
        auto beforeCut=clip.doc.digest();e=studioio::copy(clip,canvas,true);require(e.ok(),e.message.c_str());require(clip.undo().ok()&&clip.doc.digest()==beforeCut,"cut is one undo step");
    }
    {
        Session sheet;studioio::Page p;p.width=842;p.height=595;p.across=2;p.down=3;p.store(sheet.doc);
        auto e=sheet.save(testOut+"/pages_2x3.cdxml",true);require(e.ok(),e.message.c_str());
        std::string savedBytes;require(persistence::readFileBytes(testOut+"/pages_2x3.cdxml",&savedBytes).ok(),"read saved page CDXML");
        tinyxml2::XMLDocument saved;require(saved.Parse(savedBytes.c_str())==tinyxml2::XML_SUCCESS,"parse saved page CDXML");
        auto savedPage=saved.RootElement()?saved.RootElement()->FirstChildElement("page"):nullptr;require(savedPage,"saved CDXML has a page");
        require(std::string(savedPage->Attribute("DrawingSpace")?savedPage->Attribute("DrawingSpace"):"")=="poster","canvas is written as a poster drawing space");
        require(std::abs(savedPage->DoubleAttribute("Width",0)-1684)<.1&&std::abs(savedPage->DoubleAttribute("Height",0)-1785)<.1,"canvas width and height are written");
        Session reopen;e=reopen.open(testOut+"/pages_2x3.cdxml");require(e.ok(),e.message.c_str());auto q=studioio::Page::get(reopen.doc);require(q.across==2&&q.down==3&&std::abs(q.width-842)<.1&&std::abs(q.height-595)<.1,"page settings roundtrip");
    }

    {Session ring;ring.activateCommand("chooseRingTool_Benzene");
     ring.gesture(PointerPhase::Down,Vec2(),0);ring.gesture(PointerPhase::Up,Vec2(),0);
     auto f=analyze(ring.doc,ring.all());require(f.valid&&f.plain=="C6H6"&&std::abs(f.averageMass-78.114)<.03,"drawn benzene formula including aromatic double semantics");}
    {Document d;ObjectId o;d.addAtom(Vec2(),8,&o);auto f=analyze(d,{ObjectRef(ObjectKind::Atom,o)});require(f.valid&&f.plain=="H2O"&&std::abs(f.averageMass-18.015)<.01,"water with implicit H");
     AtomSemantics sem;sem.isotope=18;d.setAtomSemantics(o,sem);f=analyze(d,{ObjectRef(ObjectKind::Atom,o)});require(f.valid&&std::abs(f.averageMass-20.015)<.01,"isotope mass");
     sem.charge=-1;d.setAtomSemantics(o,sem);require(!analyze(d,{ObjectRef(ObjectKind::Atom,o)}).valid,"unresolved ionic H");
     sem.implicitHydrogens=1;d.setAtomSemantics(o,sem);require(analyze(d,{ObjectRef(ObjectKind::Atom,o)}).valid,"explicit ionic H");
     d.setAtomLabel(o,"R");require(!analyze(d,{ObjectRef(ObjectKind::Atom,o)}).valid,"query label cannot invent mass");}
    {Document d;ObjectId c1,c2,o,b;d.addAtom(Vec2(),6,&c1);d.addAtom(Vec2(30,0),6,&c2);d.addAtom(Vec2(60,0),8,&o);d.addBond(c1,c2,&b);d.addBond(c2,o,&b);auto f=analyze(d,{ObjectRef(ObjectKind::Atom,c1)});require(f.valid&&f.plain=="C2H6O"&&std::abs(f.averageMass-46.069)<.02,"whole ethanol from atom selection");
     ObjectId water;d.addAtom(Vec2(100,0),8,&water);f=analyze(d,{ObjectRef(ObjectKind::Atom,c1),ObjectRef(ObjectKind::Atom,water)});require(f.components==2&&f.plain=="C2H8O2","multi-structure total");}
    // Test actual button dispatch, model changes, native file roundtrip and
    // information card invalidation; screenshots contain the real GL output.
    demo();require(s.save(testOut+"/studio_export.cdxml",true).ok(),"export to ChemDraw");{Document check;auto e=persistence::readCdxmlFile(testOut+"/studio_export.cdxml",check);require(e.ok(),e.message.c_str());require(check.atomLabel(0).empty(),"caption must not become atom label");}updateInfo();require(info.plain=="C6H6","benzene formula");require(std::abs(info.averageMass-78.114)<.03,"benzene mass");screenshot(testOut+"/studio.png");
    size_t cache=formulaBuilds;updateInfo();require(cache==formulaBuilds,"selection info recomputed without change");
    auto before=s.doc.digest();s.selected={ObjectRef(ObjectKind::Atom,0)};error(s.submit(commands::setElements({0},8),"test element"));updateInfo();
    // Element edits infer oxonium at bond-order sum 3. Check its explicit
    // positive charge, while keeping unresolved neutral overvalence invalid.
    require(info.valid&&s.doc.atoms().alive(0)->semantics.charge==1&&s.doc.atoms().alive(0)->semantics.implicitHydrogens==0,"element edit explicitly resolves oxonium valence");
    {Document neutral=s.doc;auto sem=neutral.atoms().alive(0)->semantics;sem.charge=0;sem.implicitHydrogens=-1;neutral.setAtomSemantics(0,sem);require(!analyze(neutral,s.selected).valid,"neutral overvalence must remain unresolved");}
    execute(Button("","","","@undo"));require(s.doc.digest()==before,"undo digest");updateInfo();require(info.plain=="C6H6","undo formula refresh");
    s.doc=Document();s.selected.clear();updateInfo();require(!info.valid&&info.atoms==0,"empty document has no formula");
    s.activateCommand("chooseBondTool_Solid");auto count=s.doc.stats().aliveAtoms;s.gesture(PointerPhase::Down,Vec2(-150,-100),0);s.gesture(PointerPhase::Move,Vec2(-120,-100),0);s.gesture(PointerPhase::Up,Vec2(-120,-100),0);require(s.doc.stats().aliveAtoms==count+2,"draw bond");execute(Button("","","","@undo"));require(s.doc.stats().aliveAtoms==count,"undo new bond");
    std::string f=testOut+"/roundtrip.r62doc";require(s.save(f).ok(),"save");Session restored;require(restored.open(f).ok()&&restored.doc.digest()==s.doc.digest(),"reload digest");
    // Exercise visible Home buttons; collapsed items are reached through group menus.
    ribbonTab=0;ribbonVisible=true;ribbonCompact=false;layout();
    for(auto& gr:groups)for(auto& b:gr.items)if(b.cmd[0]!='@'){bool found=false;for(auto& e:s.entries)if(e.command==b.cmd&&e.limitation.empty())found=true;require(found,b.cmd.c_str());
        if(b.r.X<0||b.r.Y<0)continue;studio_i18n::sendMessage(h,WM_LBUTTONUP,0,MAKELPARAM(int((b.r.X+b.r.Width/2)*scale),int((b.r.Y+b.r.Height/2)*scale)));require(s.entries[s.activeIndex].command==b.cmd,("toolbar click dispatch: "+b.cmd).c_str());}
    ObjectId tid;s.doc.addText(Vec2(0,110),12,"H2O 中文",&tid);s.refresh();s.selected={ObjectRef(ObjectKind::Text,tid)};
    execute(Button("","化学式","","@flag",kFormula));require(fullText(s.doc,tid)=="H2O 中文","formula formatting preserves UTF8");bool sub=false;for(auto& r:s.doc.runs(tid))if(r.flags&kFormula)sub=true;require(sub,"formula digit subscript");
    require(buttonHint(Button("","撤销","","@undo"))=="撤销  ·  Ctrl+Z","shortcut status label");
    demo();s.selected=s.all();s.activateCommand("chooseSelectionTool_Marquee");updateInfo();for(int w:{1100,1500}){SetWindowPos(h,0,0,0,w,900,SWP_NOMOVE|SWP_NOZORDER);layout();require(height-top-int(footerHeight()*scale)>height*.50,"toolbar leaves over half the window for drawing");for(const auto& b:chemistryQuick){require(b.r.GetRight()*scale<=width&&b.r.GetBottom()*scale<top,"chemistry quick button is inside the toolbar");for(const auto& group:groups)require(!b.r.IntersectsWith(group.r),"chemistry quick button does not overlap a tool group");}for(auto& gr:groups)for(auto& b:gr.items)require(b.r.GetRight()*scale<=width+1&&b.r.GetBottom()*scale<top,"toolbar clipped");screenshot(testOut+"/studio_"+std::to_string(w)+".png");}
    scale=2;SetWindowPos(h,0,0,0,3300,1800,SWP_NOMOVE|SWP_NOZORDER);layout();s.fit();for(auto& gr:groups)for(auto& b:gr.items)require(b.r.GetRight()*scale<=width+1&&b.r.GetBottom()*scale<top,"200 percent toolbar clipped");require(height-top-int(footerHeight()*scale)>height*.50,"high DPI canvas too small");screenshot(testOut+"/studio_200percent.png");
    auto& undoButton=groups[0].items[3];studio_i18n::sendMessage(h,WM_MOUSEMOVE,0,MAKELPARAM(int((undoButton.r.X+3)*scale),int((undoButton.r.Y+3)*scale)));require(hover==undoButton.id,"hover hit testing");screenshot(testOut+"/hover_shortcut.png");studio_i18n::sendMessage(h,WM_MOUSELEAVE,0,0);require(hover.empty(),"hover clears on leave");
    // Task 7/8 acceptance: unconfigured-API banner with its direct settings route, and AI turns
    // centred on the visible viewport without dragging the user's existing objects along.
    aiUxCheck(testOut);skillUpdateCheck(testOut);
#include "copy_png_checks.hpp"
    std::ofstream(testOut+"/tests.json")<<"{\"formula\":true,\"selection_clear\":true,\"undo_refresh\":true,\"cache\":true,\"draw_undo\":true,\"save_reload\":true,\"tool_routes\":true,\"responsive_layout\":true,\"old_ui_linked\":false,\"cdxml_interop\":true,\"clipboard_undo_redo\":true,\"ole_embed\":true,\"ole_emf_preview\":true,\"paper_layout\":true,\"toolbar_benzene_three_doubles\":true,\"inline_native_text\":true,\"inline_text_undo\":true,\"shortcut_defaults_and_customization\":true,\"interior_and_partial_drag\":true,\"ctrl_drag_copy_undo\":true,\"free_arrow_resize\":true,\"all_arrow_styles_roundtrip\":true,\"editor_hotkeys\":97,\"windows_command_shortcuts\":75,\"structural_nicknames\":521,\"query_nicknames\":43,\"native_systematic_naming\":true,\"native_2d_cleanup\":true,\"rdkit_3d_cleanup\":true,\"chemdraw_text_defaults\":true,\"abbreviation_auto_case\":true,\"functional_group_catalog\":true,\"text_format_without_editor\":true,\"ribbon_default_expanded\":true,\"paste_format_decision\":true,\"paste_blank_canvas_adopts_source\":true,\"paste_prompt_default_source\":true,\"paste_internal_no_prompt\":true,\"independent_names\":true,\"name_link_stale_frame\":true,\"name_link_hover_tip\":true,\"name_link_persists\":true,\"ai_config_banner\":true,\"ai_centred_insert\":true,\"copy_as_png\":true,\"copy_as_png_transparent\":true,\"copy_as_png_selection_only\":true,\"copy_as_png_clipboard_formats\":true,\"copy_as_png_document_unchanged\":true,\"copy_as_png_text_arrow\":true,\"skill_export\":true,\"updater_manual_only\":true}";s.dirty=false;PostMessageW(h,WM_CLOSE,0,0);
}
}
#include "drawing_settings_checks.hpp"
#include "free_arc_checks.hpp"
#include "current_fixes_checks.hpp"
#include "arrow_style_checks.hpp"
#include "bond_hydrogen_checks.hpp"
#include "custom_group_checks.hpp"
#include "fuzzy_search_checks.hpp"
#include "expand_group_checks.hpp"
#include "sprout_layout_tests.hpp"
#include "triple_bond_checks.hpp"
#include "pattern_drag_checks.hpp"
#include "insertion_performance_checks.hpp"
#include "drag_preview_checks.hpp"
#include "fixed_drag_checks.hpp"
#include "nmr_visual_checks.hpp"
#include "alias_label_checks.hpp"
#include "groups_copy_checks.hpp"
#include "nickname_direction_checks.hpp"
#include "completion_checks.hpp"
// One wiring point for the inline text editor: the tabbed factory and the
// single-window path must stay identical. Content/selection/composition
// events reach the preview through the TextEditHost interface, which is
// injected at initialize() and cannot be forgotten; only the two callbacks
// that are genuinely per-window (status bar, app shortcuts) live here.
static LRESULT CALLBACK casTextContextProc(HWND window,UINT message,WPARAM wp,LPARAM lp,UINT_PTR,DWORD_PTR data){
    auto& app=*reinterpret_cast<App*>(data);
    if(message!=WM_CONTEXTMENU||!app.textEditor.active||app.textEditor.atom!=kInvalidObjectId)
        return DefSubclassProc(window,message,wp,lp);
    const auto value=U(app.textEditor.value());
    const bool cas=isCasText(value);
    if(!cas&&!compoundLabelEntry(value))return DefSubclassProc(window,message,wp,lp);
    POINT position={GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
    if(position.x==-1&&position.y==-1)GetCursorPos(&position);
    HMENU menu=CreatePopupMenu();
    if(cas)studio_i18n::appendMenu(menu,MF_STRING,9,L"CAS 号转结构");
    else{
        for(int id:{6,int(contextmenu::structureToCas),185,202,203}){
            const auto* row=contextmenu::find(contextmenu::Selection,id);
            if(row&&contextmenu::visible(*row))studio_i18n::appendMenu(menu,MF_STRING,id,row->caption);
        }
    }
    studio_i18n::appendMenu(menu,MF_SEPARATOR,0,nullptr);
    studio_i18n::appendMenu(menu,MF_STRING,1,L"复制");
    studio_i18n::appendMenu(menu,MF_STRING,2,L"剪切");
    studio_i18n::appendMenu(menu,MF_STRING,3,L"粘贴");
    const int choice=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,position.x,position.y,0,window,nullptr);
    DestroyMenu(menu);
    if(choice==9)app.execute(Button("ctxExpandCas","CAS 号转结构","","@nameToStructure"));
    else if(choice>=6){
        if(!app.finishText(true))return 0;
        if(app.s.selected.size()!=1||!canvasCompound(app.s.doc,app.s.selected.front())){
            app.status="未匹配到唯一的库内化合物";app.invalidate(false);return 0;
        }
        app.chemistryAction(choice==6?"structureToName":choice==contextmenu::structureToNameZh?"structureToNameZh":choice==contextmenu::structureToCas?"structureToCas":
                            choice==185?"copySMILES":choice==202?"copyInChI":"copyInChIKey");
    }
    else if(choice)SendMessageW(window,choice==1?WM_COPY:choice==2?WM_CUT:WM_PASTE,0,0);
    return 0;
}
static void wireTextEditor(App& a){
    SetWindowSubclass(a.textEditor.hwnd,casTextContextProc,1,reinterpret_cast<DWORD_PTR>(&a));
    a.textEditor.completed=[&a](const Error& e,bool accept,ObjectId atom){
        if(e.ok()&&accept&&atom!=kInvalidObjectId)a.restoreEditedTarget(ObjectRef(ObjectKind::Atom,atom));
        a.status=e.ok()?(accept?"文字已保存 · Ctrl+Z 可撤销":"已取消本次文字修改"):"未保存："+e.message;a.invalidate();};
    a.textEditor.shortcut=[&a](UINT,WPARAM key){if(a.shortcut(UINT(key),mods(),true))return true;bool managed=((mods()&kModControl)&&key>='A'&&key<='Z')||(key>=VK_F5&&key<=VK_F10);return managed;};
}
void App::textEditChanged(){syncTextControls();if(reviewEditor&&reviewChanged)reviewChanged();}
void App::textEditSelectionChanged(){}
void App::textEditCompositionChanged(bool){}
void App::textEditFinishing(){textBackdrop.clear();}
namespace {
// The review embeds the real editor window, canvasProc, RichEdit host, renderer,
// input router and command history. Only the document chrome is compacted.
static void initializeReviewEditor(App& a,HWND parent){
    a.reviewEditor=true;a.tabChild=true;a.quitOnDestroy=false;
    HINSTANCE inst=GetModuleHandleW(nullptr);
    HWND h=studio_i18n::createWindowEx(0,L"MoleculeStudioShell",L"结构编辑小画布",WS_CHILD|WS_CLIPCHILDREN|WS_CLIPSIBLINGS,
        0,0,100,100,parent,nullptr,inst,&a);
    if(!h)throw std::runtime_error("无法创建审核编辑器");
    a.scale=GetDpiForWindow(h)/96.f;
    studio_i18n::createWindowEx(0,L"MoleculeStudioCanvas",L"",WS_CHILD|WS_VISIBLE|WS_CLIPSIBLINGS,0,0,100,100,h,nullptr,inst,&a);
    a.hbar=studio_i18n::createWindowEx(0,L"SCROLLBAR",L"",WS_CHILD|WS_VISIBLE|SBS_HORZ,0,0,10,10,h,nullptr,inst,nullptr);
    a.vbar=studio_i18n::createWindowEx(0,L"SCROLLBAR",L"",WS_CHILD|WS_VISIBLE|SBS_VERT,0,0,10,10,h,nullptr,inst,nullptr);
    studio_ui::styleCanvasScroll(a.hbar);studio_ui::styleCanvasScroll(a.vbar);
    ImmAssociateContext(a.canvas,nullptr);
    a.textEditor.initialize(h,a.canvas,&a.s,&a);a.edit=a.textEditor.hwnd;wireTextEditor(a);
    a.initializeTextControls();
    const wchar_t* labels[]={L"B",L"I",L"x₂",L"x²"};
    for(int i=0;i<4;++i){auto b=studio_i18n::createWindowEx(0,L"BUTTON",labels[i],WS_CHILD|WS_VISIBLE|BS_PUSHBUTTON,
        0,0,28,25,h,HMENU(UINT_PTR(410+i)),inst,nullptr);studio_i18n::sendMessage(b,WM_SETFONT,WPARAM(a.textUiFont),TRUE);}
    a.createGraphics();a.layout();
}

}
static App* createEditorTab(HINSTANCE inst,HWND parent,const std::string& path,bool demo,std::unique_ptr<App> editor){
    App* ap=editor?editor.release():new App();
    App& a=*ap;
    a.enableBondHabits();
    a.tabChild=true;
    a.quitOnDestroy=false;
    // TabHost shows the child after its document and final layout are ready.
    HWND h=studio_i18n::createWindowEx(0,L"MoleculeStudioShell",L"Molecule Studio 1.1.13.0",WS_CHILD|WS_CLIPCHILDREN|WS_CLIPSIBLINGS,0,0,1400,900,parent,0,inst,ap);
    if(!h){delete ap;return nullptr;}
    a.scale=GetDpiForWindow(h)/96.f;
    DragAcceptFiles(h,TRUE);
    {UINT dpi=GetDpiForWindow(h);olepreview::previewDpi()=dpi?dpi:96;}
    studio_i18n::createWindowEx(0,L"MoleculeStudioCanvas",L"",WS_CHILD|WS_VISIBLE|WS_CLIPSIBLINGS,0,0,100,100,h,0,inst,ap);
    a.hbar=studio_i18n::createWindowEx(0,L"SCROLLBAR",L"",WS_CHILD|WS_VISIBLE|SBS_HORZ,0,0,10,10,h,0,inst,0);
    a.vbar=studio_i18n::createWindowEx(0,L"SCROLLBAR",L"",WS_CHILD|WS_VISIBLE|SBS_VERT,0,0,10,10,h,0,inst,0);
    studio_ui::styleCanvasScroll(a.hbar);studio_ui::styleCanvasScroll(a.vbar);
    ImmAssociateContext(a.canvas,nullptr); // Drawing shortcuts stay outside IME; begin() restores the context for text.
    a.textEditor.initialize(h,a.canvas,&a.s,&a);a.edit=a.textEditor.hwnd;
    wireTextEditor(a);
    a.initializeTextControls();
    a.createGraphics();
    a.layout();
    { wchar_t demoFlag[8]={}; if(GetEnvironmentVariableW(L"MOLECULE_STUDIO_OCSR_DEMO",demoFlag,8)) a.showOcsrDemo(); }
    // Acceptance hook for the image branch of OCSR: open the image directly at startup
    { wchar_t imageFlag[32768]={}; if(GetEnvironmentVariableW(L"MOLECULE_STUDIO_IMAGE_DEMO",imageFlag,32768)&&imageFlag[0]) a.showImageToStructure(); }
    if(!path.empty()){
        Error e;
        std::string ext=path.substr(path.find_last_of('.')+1);for(auto& ch:ext)ch=char(tolower((unsigned char)ch));
        if(ext=="rxn"){e=readReactionDocument(a.h,path,a.s.doc);if(e.ok()){a.s.refresh();a.s.fit();a.s.sourcePath.clear();}}
        else if(auto fmt=ModelPanel::formatFor(W(ext))){
            try{
                std::string xml;
                if(!chemservice::run(h,chemservice::read(W(path)),"text/plain","text/xml",std::string("import3d;")+fmt->writer+";planar",&xml))throw std::runtime_error(xml);
                e=persistence::readCdxml(xml,a.s.doc);
                if(e.ok()){a.setupModel();
                    tinyxml2::XMLDocument imported;imported.Parse(xml.c_str());
                    std::vector<std::array<double,3>> coords;
                    nicknameexpand::walk(imported.RootElement(),[&](tinyxml2::XMLElement* node){
                        if(auto raw=node->Attribute("MoleculeStudioOriginalXYZ")){std::array<double,3> v{};std::istringstream in(raw);if(in>>v[0]>>v[1]>>v[2])coords.push_back(v);}
                    });
                    size_t index=0;for(auto& atom:a.s.doc.atoms().records())if(atom.isAlive()&&index<coords.size()){
                        auto v=coords[index++];a.modelPanel.offsets[atom.id]=Vec2(v[0],v[1])-atom.position;a.modelPanel.depth[atom.id]=v[2];}
                    a.modelPanel.toggleH();a.s.dirty=false;}
            }catch(const std::exception& ex){e=Error(ErrorCode::ParseError,ex.what());}
        }else e=file_open::open(h,a.s,path);
        a.error(e);
        if(e.ok())a.fileName=path.substr(path.find_last_of("/\\")+1);
        else studio_i18n::messageBox(h,W("打开失败："+e.message).c_str(),L"打开失败",MB_OK|MB_ICONINFORMATION);
    }else if(demo)a.demo();
    a.textEditor.nextFamily=U(a.drawingSettings.captionFontName);
    a.textEditor.nextSize=a.drawingSettings.captionFontSize;
    a.updateInfo();
    for(auto* list:{&a.groups,&a.graphicsGroups,&a.textGroups})for(auto& gr:*list)for(auto& b:gr.items)if(!b.cmd.empty()&&b.cmd[0]!='@'){bool found=false;for(auto& entry:a.s.entries)if(entry.command==b.cmd&&entry.limitation.empty())found=true;b.enabled=found;}
    a.leftToolbar.validateCommands(a.s);
    g_currentApp=ap;
    // Acceptance hook: feed an existing recognition record straight into the very
    // function the 复制结构 button calls, and log the outcome.  It must run after
    // g_currentApp exists because the OLE/EMF publisher goes through the app.
    { wchar_t fixture[32768]={}; if(GetEnvironmentVariableW(L"MOLECULE_STUDIO_OCSR_COPY_FIXTURE",fixture,32768)&&fixture[0]){std::wstring copyError;bool copied=a.copyOcsrStructure(U(std::wstring(fixture)),copyError);std::wstring line=copied?L"ok":(L"fail "+copyError);FILE* logFile=_wfopen(L"t6-copy-check.txt",L"wb");if(logFile){fwprintf(logFile,L"%ls\n",line.c_str());fclose(logFile);}} }
    // Fit only the drawing created here. The welcome poster is loaded later and sets its own view.
    if(a.s.doc.atoms().size()||a.s.doc.stats().aliveBonds||a.s.doc.documentExtensions().findValue("pst.attr.MoleculeStudioInitialView"))PostMessageW(h,WM_APP+40,0,0);
    return ap;
}
#include "welcome.hpp"
static bool openIllustratedGuide(TabHost& host){
    for(int i=0;i<int(host.tabs.size());++i)if(host.tabs[i]->illustratedTutorial&&host.tabs[i]->guideLanguage==studio_i18n::current()){host.selectTab(i);return true;}
    const auto previousCount=host.tabs.size();
    host.newTab();
    if(host.tabs.size()==previousCount)return false;
    auto* app=host.tabs.back();
    if(!welcome::load(*app,host.inst,welcome::Guide::Illustrated)){
        host.closeTab(app);return false;
    }
    host.selectTab(int(host.tabs.size())-1);
    welcome::showFirstPage(*app);
    return true;
}
void App::openIllustratedTutorial(){
    bool opened=false;
    if(host)opened=openIllustratedGuide(*host);
    else{
        wchar_t exe[32768]={};
        if(GetModuleFileNameW(nullptr,exe,32768))opened=INT_PTR(ShellExecuteW(h,L"open",exe,L"--illustrated-tutorial",nullptr,SW_SHOWNORMAL))>32;
    }
    if(opened){
        ShowWindow(settingsWindow.hwnd,SW_HIDE);
        if(host){SetForegroundWindow(host->hwnd);SetFocus(host->tabs[host->active]->focusSurface());}
    }else studio_i18n::messageBox(h,L"无法打开简易图文教程",L"打开失败",MB_OK|MB_ICONWARNING);
}
// A printable canvas shortcut can open RichEdit. Decide whether to generate its
// WM_CHAR while handling that key, before another queued key can change focus.
static void dispatchEditorMessage(MSG& msg,App* app){
    if(app&&msg.hwnd==app->canvas&&msg.message==WM_KEYDOWN&&msg.wParam>=VK_SPACE&&
       msg.wParam<=VK_OEM_102&&!(mods()&(kModControl|kModAlt))){
        app->swallowHotkeyChar=false;
        DispatchMessageW(&msg);
        if(!IsWindow(msg.hwnd)||reinterpret_cast<App*>(GetWindowLongPtrW(msg.hwnd,GWLP_USERDATA))!=app)return;
        if(!app->swallowHotkeyChar)TranslateMessage(&msg);
        app->swallowHotkeyChar=false;
        return;
    }
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
}
static int runTabbedStudio(HINSTANCE inst,const std::vector<std::string>& initialFiles,std::unique_ptr<App> firstEditor){
    const std::string initialFile=initialFiles.empty()?std::string():initialFiles.front();
    TabHost host;
    host.inst=inst;
    host.factory=[inst,&firstEditor](HWND parent,const std::string& path,bool demo){
        return createEditorTab(inst,parent,path,demo,std::move(firstEditor));
    };
    host.create();
    if(!host.hwnd)return 2;
    store_shortcut::repairLegacyLinks();
    studioio::olePublisher()=[](const Document& subset,const std::string& native,const std::string& xml){return g_currentApp?g_currentApp->publishOleClipboard(subset,native,xml):false;};
    const bool illustrated=initialFile=="--illustrated-tutorial";
    const bool firstLaunch=initialFiles.empty()&&!illustrated&&!welcome::seen();
    if(firstLaunch){
        host.newTab();
        if(!host.tabs.empty()&&welcome::load(*host.tabs.back(),inst)){
            host.selectTab(host.active);
            welcome::rememberSeen();
        }
    }
    ShowWindow(host.hwnd,SW_MAXIMIZE);
    host.layout();
    if(firstLaunch&&!host.tabs.empty())welcome::showFirstPage(*host.tabs.front());
    if(illustrated){if(!openIllustratedGuide(host)){host.newTab();studio_i18n::messageBox(host.hwnd,L"无法打开简易图文教程",L"打开失败",MB_OK|MB_ICONWARNING);}}
    else if(!firstLaunch||!initialFile.empty()){
        if(initialFiles.empty())host.newTab();
        else for(const auto& file:initialFiles)host.newTab(file);
    }
    host.openRecoveredTabs(!initialFile.empty());
    SetTimer(host.hwnd, 413, 100, [](HWND window, UINT, UINT_PTR timer, DWORD){
        KillTimer(window, timer);
        chemservice::warmServices();
    });
    SetTimer(host.hwnd,414,2400,[](HWND window,UINT,UINT_PTR timer,DWORD){
        KillTimer(window,timer);
        ocsr::warmRecognition();
    });
    if(host.tabs.empty())host.newTab();
    if(host.active>=0&&host.active<int(host.tabs.size()))SetFocus(host.tabs[host.active]->canvas);
    MSG msg={};
    while(GetMessageW(&msg,0,0,0)>0){
        bool handled=false;
        for(size_t i=0;i<host.tabs.size();++i){
            App* app=host.tabs[i];
            auto& model=app->modelPanel;
            if(model.hwnd&&msg.message==WM_KEYDOWN&&(msg.hwnd==model.hwnd||IsChild(model.viewBar,msg.hwnd)||(model.editor&&IsChild(model.editor,msg.hwnd)))){
                auto binding=app->shortcuts.match(UINT(msg.wParam),mods(),0);
                if(binding&&(binding->command=="@save"||binding->command=="@saveas")){
                    app->execute(Button("","","",binding->command));handled=true;break;
                }
            }
            if(app->nmrChild&&(msg.hwnd==app->nmrChild||IsChild(app->nmrChild,msg.hwnd))){
                if(msg.message==WM_KEYDOWN&&app->tabHotkey(msg.message,msg.wParam))handled=true;
                else handled=IsDialogMessageW(app->nmrChild,&msg)||handled;
            }
            if(IsWindow(app->tableEditor.hwnd)&&(msg.hwnd==app->tableEditor.hwnd||IsChild(app->tableEditor.hwnd,msg.hwnd)))handled=IsDialogMessageW(app->tableEditor.hwnd,&msg)||handled;
            for(HWND dialog:{app->settingsWindow.hwnd,app->groupsWindow.hwnd})if(IsWindow(dialog)&&(msg.hwnd==dialog||IsChild(dialog,msg.hwnd)))handled=IsDialogMessageW(dialog,&msg)||handled;
            if(IsWindow(app->ai.hwnd)&&(msg.hwnd==app->ai.hwnd||IsChild(app->ai.hwnd,msg.hwnd)))handled=IsDialogMessageW(app->ai.hwnd,&msg)||handled;
        }
        if(handled)continue;
        dispatchEditorMessage(msg,host.active>=0&&host.active<int(host.tabs.size())?host.tabs[host.active]:nullptr);
    }
    int code=int(msg.wParam);
    while(!host.tabs.empty()){
        App* app=host.tabs.back();
        host.tabs.pop_back();
        if(IsWindow(app->h))DestroyWindow(app->h);
        delete app;
    }
    host.reap();
    return code;
}
#include "symbol_test.hpp"
int WINAPI WinMain(HINSTANCE inst,HINSTANCE,LPSTR,int){studio_i18n::buttonStyler()=studio_ui::styleNativeButton;studio_i18n::dialogStyler()=studio_ui::styleDialog;apppaths::applyToChildEnvironment();int serviceArgc=0;LPWSTR* serviceArgv=CommandLineToArgvW(GetCommandLineW(),&serviceArgc);if(serviceArgc==3&&std::wstring(serviceArgv[1])==L"--symbol-test-dump")return writeSymbolTestDump(serviceArgv[2]);if(serviceArgc>1&&std::wstring(serviceArgv[1])==L"--chem-service"){int code=chemservice::worker(serviceArgc,serviceArgv);LocalFree(serviceArgv);return code;}LocalFree(serviceArgv);ULONG_PTR token;GdiplusStartupInput gi;GdiplusStartup(&token,&gi,0);int result=0;try{
    // Per-monitor scaling; all hit rectangles use the same logical coordinates.
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    studio_i18n::DialogHook dialogHook;
    HRESULT oleInit=OleInitialize(nullptr);
    int argc=0;LPWSTR* argv=CommandLineToArgvW(GetCommandLineW(),&argc);std::wstring first=argc>1?argv[1]:L"";
    if(first==L"--brush-vector"&&argc==4)return pagebrush::exportPainting(argv[2],argv[3]);
    if(argc==2&&brushworkspace::isPainting(first)){
        const bool opened=brushworkspace::open(nullptr,first);
        LocalFree(argv);if(SUCCEEDED(oleInit))OleUninitialize();GdiplusShutdown(token);
        return opened?0:2;
    }
    if(first==L"--formula-check"){
        Session sample;ObjectId c1,c2,o,b;
        sample.doc.addAtom(Vec2(),6,&c1);sample.doc.addAtom(Vec2(30,0),6,&c2);sample.doc.addAtom(Vec2(60,0),8,&o);
        sample.doc.addBond(c1,c2,&b);sample.doc.addBond(c2,o,&b);
        auto f=analyze(sample.doc,{ObjectRef(ObjectKind::Atom,c1)});
        bool ok=f.valid&&f.plain=="C2H6O"&&std::abs(f.averageMass-46.069)<.02;
        for(const char* caption:{"CH₂=CHOEt","CH2=CHOEt","EtOCH=CH₂","CH₂=CHOC₂H₅","CH₂=CHOCH₂CH₃","EVE"}){
            ObjectId textId;
            if(!sample.doc.addText(Vec2(),11,caption,&textId).ok()){ok=false;continue;}
            auto ether=analyze(sample.doc,{ObjectRef(ObjectKind::Text,textId)});
            ok=ok&&ether.valid&&ether.plain=="C4H8O"&&std::abs(ether.averageMass-72.107)<.02;
        }
        ok=ok&&captionFormula("CH₂=CHOEt?").empty();
        for(const auto& input:std::vector<std::pair<std::string,std::string>>{
            {"v2o5","V2O5"},{"vo2+","VO2+"},{"VO₂⁺","VO2+"},{"VO²⁺","VO+2"},{"na2s2o3","Na2S2O3"},{"k2cro4","K2CrO4"},{"na3vo4","Na3VO4"}}){
            auto entry=compounddata::find(input.first);
            if(!entry||entry->name!=input.second)ok=false;
        }
        ok=ok&&chemcompletion::normalize("v2o5",true)=="V2O5"&&chemcompletion::normalize("vo2+",true)=="VO2+";
        if(argc>2){std::ofstream report(U(argv[2]));report<<f.plain<<" "<<f.averageMass<<" "<<(ok?"PASS":"FAIL");}
        LocalFree(argv);if(SUCCEEDED(oleInit))OleUninitialize();GdiplusShutdown(token);return ok?0:3;
    }
    bool embeddingMode=_wcsicmp(first.c_str(),L"-Embedding")==0||_wcsicmp(first.c_str(),L"--embedding")==0;
    bool clipboardCopyMode=_wcsicmp(first.c_str(),L"--clipboard-copy")==0;
    ole::setPreviewFactory([](const std::string& bytes,SIZE size){return olepreview::fromNative(bytes,size);});
    // Register the OLE class object before the comparatively slow UI/renderer
    // startup. Word probes the class immediately after launching -Embedding and
    // otherwise starts several throw-away servers that never receive a client.
    DWORD oleCookie=0;
    if(embeddingMode){
        HRESULT classHr=ole::registerClassObject(&oleCookie);
        if(FAILED(classHr)){studio_i18n::messageBox(0,L"无法注册 OLE 类对象。",L"Molecule Studio",MB_OK|MB_ICONERROR);LocalFree(argv);if(SUCCEEDED(oleInit))OleUninitialize();studio_ui::clearFonts();GdiplusShutdown(token);return 3;}
    }
    if(_wcsicmp(first.c_str(),L"--register")==0||first==L"--register-quiet"){
        bool ok=ole::registerServer(ole::exePath(),false);
        if(first!=L"--register-quiet")studio_i18n::messageBox(0,ok?L"Molecule Studio 已注册为 OLE 对象服务器，可在 Word/PowerPoint 的“插入对象”里找到。":L"注册 OLE 对象服务器失败（无法写入 HKCU\Software\Classes）。",L"Molecule Studio",MB_OK|(ok?MB_ICONINFORMATION:MB_ICONERROR));
        LocalFree(argv);if(SUCCEEDED(oleInit))OleUninitialize();studio_ui::clearFonts();GdiplusShutdown(token);return ok?0:1;
    }
    if(_wcsicmp(first.c_str(),L"--unregister")==0){
        ole::registerServer(ole::exePath(),true);LocalFree(argv);if(SUCCEEDED(oleInit))OleUninitialize();studio_ui::clearFonts();GdiplusShutdown(token);return 0;
    }
    std::unique_ptr<App> editor(new App());
    App& a=*editor;
    if(first==L"--ai-query-library"){
        int code=0;try{
            if(argc!=3)throw std::runtime_error("Expected catalog output path");
            tinyxml2::XMLDocument xml;auto root=xml.NewElement("templates");xml.InsertEndChild(root);
            for(const auto& entry:aiquery::q::builtinRegistry().entries())if(!entry.anchors.empty()){
                auto node=xml.NewElement("template");root->InsertEndChild(node);
                node->SetAttribute("id",entry.templateId.c_str());node->SetAttribute("name",entry.name.c_str());
                node->SetAttribute("attachments",int(entry.anchors.size()));
            }
            tinyxml2::XMLPrinter printer;xml.Print(&printer);chemservice::write(argv[2],printer.CStr());
        }catch(const std::exception& e){std::fprintf(stderr,"%s\n",e.what());code=2;}
        LocalFree(argv);if(SUCCEEDED(oleInit))OleUninitialize();studio_ui::clearFonts();GdiplusShutdown(token);return code;
    }
    if(first==L"--ai-conformer"){
        int code=0;
        try{
            if(argc!=4)throw std::runtime_error("Expected source and output CDXML");
            auto opened=a.s.open(U(argv[2]));if(!opened.ok())throw std::runtime_error(opened.message);
            auto refs=a.chemicalScope();
            a.conformer3D(&refs);
            if(a.status!="已自动整理编辑后的三维结构")throw std::runtime_error(a.status);
            auto saved=a.s.save(U(argv[3]),true);if(!saved.ok())throw std::runtime_error(saved.message);
        }catch(const std::exception& e){std::fprintf(stderr,"%s\n",e.what());code=2;}
        LocalFree(argv);if(SUCCEEDED(oleInit))OleUninitialize();studio_ui::clearFonts();GdiplusShutdown(token);return code;
    }
    a.aiFileCoordinates=(first==L"--ai-stdio"||first==L"--ai-scene"||first==L"--ai-apply"||first==L"--ai-gestures");
    if(first==L"--ai-page-geometry"||first==L"--ai-page-png"){
        int code=0;
        try{
            bool raster=first==L"--ai-page-png";
            if(argc!=(raster?7:4))throw std::runtime_error("Expected source, output and raster dimensions");
            auto opened=a.s.open(U(argv[2]));
            if(!opened.ok())throw std::runtime_error(opened.message);
            a.s.refresh();
            auto page=studioio::Page::get(a.s.doc);
            render::Scene scene;
            for(const auto& primitive:a.s.scene.primitives()){
                if(!raster&&primitive.text.compare(0,10,"CDXML-EMF:")==0)throw std::runtime_error("Embedded EMF export is unsupported");
                if(primitive.layer.value!=0)scene.add(primitive);
            }
            auto view=a.s.renderView;
            view.widthPx=page.width*page.across;view.heightPx=page.height*page.down;
            view.transform.center=Vec2(page.x,page.y);view.transform.viewportCenter=Vec2(0,0);
            view.transform.scale=view.transform.dpiScale=1;
            if(raster){
                int width=_wtoi(argv[4]),height=_wtoi(argv[5]);
                double dpi=_wtof(argv[6]),pw=view.widthPx,ph=view.heightPx;
                if(dpi>0){width=int(std::round(pw*dpi/72));height=int(std::round(ph*dpi/72));}
                else if(width==0)width=int(std::round(height*pw/ph));
                else if(height==0)height=int(std::round(width*ph/pw));
                if(width<=0||height<=0||width>16384||height>16384||int64_t(width)*height>64ll*1024*1024)
                    throw std::runtime_error("PNG limit: 16384 pixels per side and 64 megapixels");
                double scale=std::min(width/pw,height/ph);
                view.widthPx=width;view.heightPx=height;
                view.transform.scale=scale;
                view.transform.viewportCenter=Vec2((width-pw*scale)/2,(height-ph*scale)/2);
                view.clipEnabled=true;view.clipMin=view.transform.viewportCenter;
                view.clipMax=view.clipMin+Vec2(pw*scale,ph*scale);
                compatible::Renderer renderer;std::string why;
                if(!renderer.initialize(&why))throw std::runtime_error(why);
                auto err=renderer.draw(scene,nullptr,view,nullptr);
                if(!err.ok())throw std::runtime_error(err.message);
                if(!renderer.savePng(argv[3],scale*72))throw std::runtime_error("Cannot encode PNG");
            }else{
            render::Batcher batcher;render::Batch batch;
            batcher.sync(scene,view,nullptr,nullptr,true);
            batcher.buildBatch(scene,view,true,&batch,nullptr,true,false);
            std::ostringstream out;out.precision(10);
            out<<view.widthPx<<" "<<view.heightPx<<"\n";
            for(const auto& run:batch.triangleRanges){
                auto& prim=scene.primitives().at(run.primitiveIndex);
                out<<render::resolvePaint(run.rgba)<<" "<<(render::directContourPrimitive(prim)?"contours":"mesh")<<" ";
                if(render::directContourPrimitive(prim)){
                    auto contour=[&](const std::vector<Vec2>& pts){
                        out<<pts.size()<<" ";
                        for(auto p:pts){auto q=view.transform.toDevice(p);out<<q.x<<" "<<q.y<<" ";}
                    };
                    if(prim.subpaths.empty())contour(prim.points);
                    else for(const auto& sub:prim.subpaths)contour(sub.points);
                }else for(int i=0;i+2<run.count;i+=3){
                    const float* v=&batch.triangleVertices.at((run.first+i)*2);
                    out<<"3 ";
                    for(int k=0;k<6;++k)out<<v[k]<<" ";
                }
                out<<"\n";
            }
            chemservice::write(argv[3],out.str());
            }
        }catch(const std::exception& e){std::fprintf(stderr,"%s\n",e.what());code=2;}
        embedded::clearCaches();
        LocalFree(argv);if(SUCCEEDED(oleInit))OleUninitialize();studio_ui::clearFonts();GdiplusShutdown(token);return code;
    }
    if(first==L"--ai-tool-list"||first==L"--ai-gestures"){
        int code=0;
        try{
            tinyxml2::XMLDocument xml;
            if(first==L"--ai-tool-list"){
                if(argc!=3)throw std::runtime_error("Expected catalog output path");
                auto root=xml.NewElement("tools");xml.InsertEndChild(root);
                for(const auto& entry:a.s.entries){
                    if(!entry.limitation.empty())continue;
                    auto node=xml.NewElement("tool");root->InsertEndChild(node);
                    node->SetAttribute("command",entry.command.c_str());
                    node->SetAttribute("category",entry.category.c_str());
                    node->SetAttribute("owner",entry.owner.c_str());
                }
                tinyxml2::XMLPrinter printer;xml.Print(&printer);chemservice::write(argv[2],printer.CStr());
            }else{
                if(argc!=5)throw std::runtime_error("Expected source, gesture plan and output paths");
                if(std::wstring(argv[2])!=L"-"){
                    auto opened=a.s.open(U(argv[2]));if(!opened.ok())throw std::runtime_error(opened.message);
                }
                else{auto page=studioio::Page::get(a.s.doc);page.x=page.y=0;page.store(a.s.doc);}
                a.aiContext();
                if(xml.Parse(chemservice::read(argv[3]).c_str())!=tinyxml2::XML_SUCCESS||!xml.FirstChildElement("gestures"))
                    throw std::runtime_error("Invalid gesture plan");
                runNativeGestures(a.s,xml.RootElement(),a.aiOrigin);
                auto saved=a.s.save(U(argv[4]),true);if(!saved.ok())throw std::runtime_error(saved.message);
            }
        }catch(const std::exception& e){std::fprintf(stderr,"%s\n",e.what());code=2;}
        LocalFree(argv);if(SUCCEEDED(oleInit))OleUninitialize();studio_ui::clearFonts();GdiplusShutdown(token);return code;
    }
    if(first==L"--ai-stdio"){
        // Requests arrive on a private pipe owned by the file-tool worker.
        const Document empty=a.s.doc;
        std::string line;
        while(std::getline(std::cin,line)){
            try{
                tinyxml2::XMLDocument xml;
                if(line.size()>262144||xml.Parse(line.c_str())!=tinyxml2::XML_SUCCESS)throw std::runtime_error("Invalid native request");
                auto q=xml.FirstChildElement("request");
                if(!q||!q->Attribute("source")||!q->Attribute("output"))throw std::runtime_error("Missing request paths");
                a.s.cancel();a.s.selected.clear();a.s.history.clear();a.s.sourcePath.clear();
                a.s.doc=empty;a.s.input.bindDocument(a.s.doc.id());a.s.refresh();a.s.dirty=false;
                std::string source=q->Attribute("source");
                if(source!="-"){auto e=a.s.open(source);if(!e.ok())throw std::runtime_error(e.message);}
                else{auto page=studioio::Page::get(a.s.doc);page.x=page.y=0;page.store(a.s.doc);}
                auto context=a.aiContext();
                if(auto plan=q->Attribute("plan")){
                    a.applyAI(chemservice::read(W(plan)));auto e=a.s.save(q->Attribute("output"),true);if(!e.ok())throw std::runtime_error(e.message);
                }else chemservice::write(W(q->Attribute("output")),context);
                std::cout<<"OK"<<std::endl;
            }catch(const std::exception& e){std::string message=e.what();std::replace(message.begin(),message.end(),'\n',' ');std::replace(message.begin(),message.end(),'\r',' ');std::cout<<"ERROR "<<message<<std::endl;}
        }
        LocalFree(argv);if(SUCCEEDED(oleInit))OleUninitialize();studio_ui::clearFonts();GdiplusShutdown(token);return 0;
    }
    if(first==L"--ai-scene"||first==L"--ai-apply"){
        int code=0;
        try{
            if(argc!=(first==L"--ai-scene"?4:5))throw std::runtime_error("Expected input CDXML, optional action plan, and output path");
            if(std::wstring(argv[2])!=L"-"){
                auto opened=a.s.open(U(argv[2]));
                if(!opened.ok())throw std::runtime_error(opened.message);
            }
            if(std::wstring(argv[2])==L"-"){auto page=studioio::Page::get(a.s.doc);page.x=page.y=0;page.store(a.s.doc);}
            const auto context=a.aiContext();
            if(first==L"--ai-scene")chemservice::write(argv[3],context);
            else{
                a.applyAI(chemservice::read(argv[3]));
                auto saved=a.s.save(U(argv[4]),true);
                if(!saved.ok())throw std::runtime_error(saved.message);
            }
        }catch(const std::exception& e){std::fprintf(stderr,"%s\n",e.what());code=2;}
        LocalFree(argv);if(SUCCEEDED(oleInit))OleUninitialize();studio_ui::clearFonts();GdiplusShutdown(token);return code;
    }
    if(argc>2&&first==L"--expand-group-check"){int code=0;try{expandGroupCheck(a,U(argv[2]));}catch(const std::exception& e){std::ofstream(U(argv[2])+"/error.txt")<<e.what();code=2;}LocalFree(argv);if(SUCCEEDED(oleInit))OleUninitialize();studio_ui::clearFonts();GdiplusShutdown(token);return code;}
    if(argc>2&&first==L"--fuzzy-search-check"){int code=0;try{fuzzySearchCheck(U(argv[2]));}catch(const std::exception& e){std::ofstream(U(argv[2])+"/error.txt")<<e.what();code=2;}LocalFree(argv);if(SUCCEEDED(oleInit))OleUninitialize();studio_ui::clearFonts();GdiplusShutdown(token);return code;}
    if(argc>2&&first==L"--repeat-chain-check"){int code=0;try{repeat_chain::checkDrawing(U(argv[2]));}catch(const std::exception& e){std::fprintf(stderr,"%s\n",e.what());code=2;}LocalFree(argv);if(SUCCEEDED(oleInit))OleUninitialize();studio_ui::clearFonts();GdiplusShutdown(token);return code;}
    if(argc>2&&first==L"--custom-group-check"){int code=0;try{customGroupCheck(U(argv[2]));}catch(const std::exception& e){std::ofstream(U(argv[2])+"/error.txt")<<e.what();code=2;}LocalFree(argv);if(SUCCEEDED(oleInit))OleUninitialize();studio_ui::clearFonts();GdiplusShutdown(token);return code;}
    if(argc>2&&first==L"--hydrogen-check"){
        int code=0;try{bondHydrogenCheck(U(argv[2]));}catch(const std::exception& e){std::ofstream(U(argv[2])+"/error.txt")<<e.what();code=2;}LocalFree(argv);if(SUCCEEDED(oleInit))OleUninitialize();studio_ui::clearFonts();GdiplusShutdown(token);return code;
    }
    if(argc>2&&first==L"--sprout-check"){
        int code=0;try{sproutLayoutCheck(a,U(argv[2]));}catch(const std::exception& e){std::ofstream(U(argv[2])+"/error.txt")<<e.what();code=2;}LocalFree(argv);if(SUCCEEDED(oleInit))OleUninitialize();studio_ui::clearFonts();GdiplusShutdown(token);return code;
    }
#ifdef MOLECULE_STUDIO_DX11
    if(argc>2&&first==L"--canvas-skin-check"){
        int code=0;
        try{
            auto file=std::wstring(argv[2])+L"/palette-test.ini";
            for(int old:{8,9,10}){
                std::wstring legacy=std::to_wstring(old);
                for(int j=0;j<11;++j)legacy+=L" "+std::to_wstring(500+j);
                if(!WritePrivateProfileStringW(L"Skin",L"Palette",legacy.c_str(),file.c_str()))
                    throw std::runtime_error("write palette test");
                auto migrated=studio_ui::SkinSettings::load(file);
                if(migrated.selected!=size_t(old==8?5:old-1)||migrated.colors[8]!=509||migrated.colors[9]!=510)
                    throw std::runtime_error("palette migration");
                if(!migrated.save(file)||studio_ui::SkinSettings::load(file).colors!=migrated.colors)
                    throw std::runtime_error("palette reload");
            }
            dx11::Renderer renderer;std::string why;
            if(!renderer.initialize(&why))throw std::runtime_error(why);
            render::View view;view.widthPx=320;view.heightPx=240;view.transform.center=Vec2();
            view.transform.viewportCenter=Vec2(160,120);view.transform.scale=view.transform.dpiScale=1;
            render::Scene scene;
            for(int i=0;i<2;++i){
                render::Primitive p;p.kind=render::PrimKind::Polygon;p.version=1+i;
                p.style.fill=render::Paint(i?0x0055FFFF:0x000000FF,true);p.style.stroke.enabled=false;
                double x=i?40:-40;render::Subpath path;path.closed=true;
                path.points={{x-10,-10},{x+10,-10},{x+10,10},{x-10,10}};p.subpaths.push_back(path);
                p.bounds=Box(Vec2(x-10,-10),Vec2(x+10,10));scene.add(p);
            }
            std::vector<uint8_t> pixels,firstFrame;
            for(int mode:{0,1,0}){
                renderer.setCanvasPalette(mode);render::RenderStats stats;
                if(!renderer.draw(scene,nullptr,view,&stats).ok()||!renderer.readPixels(0,0,320,240,&pixels).ok())
                    throw std::runtime_error("canvas readback");
                auto at=[&](int x,int y,int c){return pixels[4*(y*320+x)+c];};
                if(mode==0){
                    if(at(10,10,0)<250||at(120,120,0)>5||(!firstFrame.empty()&&firstFrame!=pixels))
                        throw std::runtime_error("light palette round trip");
                    firstFrame=pixels;
                }
                if(mode==1&&(at(10,10,0)!=33||at(10,10,1)!=40||at(10,10,2)!=48||
                    at(120,120,1)<233||at(120,120,1)>240||at(200,120,1)<165||at(200,120,1)>176))
                    throw std::runtime_error("CAD palette");
            }
            renderer.destroy();
        }catch(const std::exception& e){std::ofstream(U(argv[2])+"/error.txt")<<e.what();code=2;}
        LocalFree(argv);if(SUCCEEDED(oleInit))OleUninitialize();studio_ui::clearFonts();GdiplusShutdown(token);return code;
    }
#endif
    if(argc>2&&first==L"--cycle-editor-check"){
        int code=0;
        try{cycle_editor::modelCheck();cycle_editor::pickerCheck(a);}
        catch(const std::exception& e){std::ofstream(U(argv[2])+"/error.txt")<<e.what();code=2;}
        LocalFree(argv);if(SUCCEEDED(oleInit))OleUninitialize();studio_ui::clearFonts();GdiplusShutdown(token);return code;
    }
    if(argc>2&&first==L"--arc-check"){
        int code=0;try{freeArcCheck(a,U(argv[2]));arrowStyleCheck(U(argv[2]));}catch(const std::exception& e){std::ofstream(U(argv[2])+"/error.txt")<<e.what();code=2;}LocalFree(argv);if(SUCCEEDED(oleInit))OleUninitialize();studio_ui::clearFonts();GdiplusShutdown(token);return code;
    }
    if(argc>2&&first==L"--drawing-check"){
        int checkCode=0;try{drawingSettingsCheck(a,U(argv[2]));}catch(const std::exception& e){std::ofstream(U(argv[2])+"/error.txt")<<e.what();checkCode=2;}LocalFree(argv);if(SUCCEEDED(oleInit))OleUninitialize();studio_ui::clearFonts();GdiplusShutdown(token);return checkCode;
    }
    if(argc>2&&first==L"--triple-check"){
        int checkCode=0;try{tripleBondCheck(a,U(argv[2]));}catch(const std::exception& e){std::ofstream(U(argv[2])+"/error.txt")<<e.what();checkCode=2;}LocalFree(argv);if(SUCCEEDED(oleInit))OleUninitialize();studio_ui::clearFonts();GdiplusShutdown(token);return checkCode;
    }
    if(argc>2&&first==L"--pattern-check"){
        int checkCode=0;try{patternDragCheck(a,U(argv[2]));}catch(const std::exception& e){std::ofstream(U(argv[2])+"/error.txt")<<e.what();checkCode=2;}LocalFree(argv);if(SUCCEEDED(oleInit))OleUninitialize();studio_ui::clearFonts();GdiplusShutdown(token);return checkCode;
    }
    if(argc>2&&first==L"--exchange-drawing-check"){
        int code=0;try{exchangeDrawingCheck(U(argv[2]));}catch(const std::exception& ex){std::ofstream(U(argv[2])+"/error.txt")<<ex.what();code=2;}
        LocalFree(argv);if(SUCCEEDED(oleInit))OleUninitialize();studio_ui::clearFonts();GdiplusShutdown(token);return code;
    }
    if(argc>2&&first==L"--groups-copy-check"){int code=0;try{groupsCopyCheck(a,U(argv[2]));}catch(const std::exception& e){std::ofstream(U(argv[2])+"/error.txt")<<e.what();code=2;}LocalFree(argv);if(SUCCEEDED(oleInit))OleUninitialize();studio_ui::clearFonts();GdiplusShutdown(token);return code;}
    if(argc>2&&first==L"--alias-label-check"){
        int checkCode=0;try{aliasLabelCheck(U(argv[2]));}catch(const std::exception& e){std::ofstream(U(argv[2])+"/error.txt")<<e.what();checkCode=2;}LocalFree(argv);if(SUCCEEDED(oleInit))OleUninitialize();studio_ui::clearFonts();GdiplusShutdown(token);return checkCode;
    }
    if(argc>2&&first==L"--nmr-visual-check"){
        int checkCode=0;try{nmrVisualCheck(U(argv[2]));}catch(const std::exception& e){std::ofstream(U(argv[2])+"/error.txt")<<e.what();checkCode=2;}LocalFree(argv);if(SUCCEEDED(oleInit))OleUninitialize();studio_ui::clearFonts();GdiplusShutdown(token);return checkCode;
    }
    if(argc>2&&first==L"--fixed-drag-check"){
        int checkCode=0;try{fixedDragCheck(a,U(argv[2]));}catch(const std::exception& e){std::ofstream(U(argv[2])+"/error.txt")<<e.what();checkCode=2;}LocalFree(argv);if(SUCCEEDED(oleInit))OleUninitialize();studio_ui::clearFonts();GdiplusShutdown(token);return checkCode;
    }
    if(argc>2&&first==L"--drag-preview-check"){
        int checkCode=0;try{dragPreviewCheck(a,U(argv[2]));}catch(const std::exception& e){std::ofstream(U(argv[2])+"/error.txt")<<e.what();checkCode=2;}LocalFree(argv);if(SUCCEEDED(oleInit))OleUninitialize();studio_ui::clearFonts();GdiplusShutdown(token);return checkCode;
    }
    if(argc>2&&first==L"--align-check"){
        int checkCode=0;try{checkCode=alignTextCheck(a,U(argv[2]));}catch(const std::exception& e){std::ofstream(U(argv[2])+"/error.txt")<<e.what();checkCode=2;}LocalFree(argv);if(SUCCEEDED(oleInit))OleUninitialize();studio_ui::clearFonts();GdiplusShutdown(token);return checkCode;
    }
    a.projectionChecking=argc>2&&first==L"--projection-check";a.currentFixesChecking=a.projectionChecking||(argc>2&&first==L"--current-fixes-check");a.toolInsertChecking=argc>2&&first==L"--tool-insert-check";a.perspectiveChecking=argc>2&&first==L"--perspective-check";a.hoverDeleteChecking=argc>2&&first==L"--hover-delete-check";a.rapidSproutChecking=argc>2&&first==L"--rapid-sprout-check";a.electronStateChecking=argc>2&&first==L"--electron-state-check";a.mechanismInferChecking=argc>2&&first==L"--mechanism-infer-check";a.mechanismStepChecking=argc>2&&first==L"--mechanism-step-check";a.customTemplateChecking=argc>2&&first==L"--custom-template-check";a.tableChecking=argc>2&&first==L"--table-check";a.uiChecking=argc>2&&first==L"--settings-ai-check";a.aiLiveChecking=argc>2&&first==L"--ai-live-check";a.aiChecking=a.aiLiveChecking||(argc>2&&first==L"--ai-check");a.chromeChecking=argc>2&&first==L"--chrome-check";a.stereoLabelChecking=argc>2&&first==L"--stereo-label-check";a.ringLibraryChecking=argc>2&&first==L"--ring-library-check";a.templateLibraryChecking=argc>2&&first==L"--template-library-check";a.textExtendChecking=argc>2&&first==L"--text-extend-check";a.groupDirectionChecking=argc>2&&first==L"--group-direction-check";a.completionChecking=argc>2&&(first==L"--completion-check"||first==L"--group-choice-ui-check");a.textWrapChecking=argc>2&&first==L"--text-wrap-check";a.clipboardChecking=argc>2&&first==L"--clipboard-check";a.arrowShortcutChecking=argc>2&&first==L"--arrow-shortcut-check";a.testing=argc>2&&(first==L"--test"||a.currentFixesChecking||a.toolInsertChecking||a.perspectiveChecking||a.hoverDeleteChecking||a.rapidSproutChecking||a.clipboardChecking||a.electronStateChecking||a.mechanismInferChecking||a.mechanismStepChecking||a.customTemplateChecking||a.tableChecking||a.chromeChecking||a.aiChecking||a.uiChecking||a.stereoLabelChecking||a.textWrapChecking||a.arrowShortcutChecking||a.textExtendChecking||a.ringLibraryChecking||a.templateLibraryChecking||a.groupDirectionChecking||a.completionChecking);a.benchmarking=argc>2&&first==L"--bench";a.closeChecking=argc>2&&first==L"--close-check";bool probing=argc>2&&first==L"--probe";bool shotMode=argc>3&&first==L"--shot";bool perfMode=argc>3&&first==L"--perf";bool firstEditMode=argc>3&&first==L"--first-edit";bool canvasBenchMode=argc>3&&first==L"--canvas-bench";if(a.testing||a.benchmarking||probing||a.closeChecking)a.testOut=U(argv[2]);std::string shotFile,perfFile,firstEditFile;if(shotMode){a.testOut=U(argv[3]);shotFile=U(argv[2]);}if(perfMode){a.testOut=U(argv[2]);perfFile=U(argv[3]);}if(firstEditMode){a.testOut=U(argv[2]);firstEditFile=U(argv[3]);}if(canvasBenchMode){a.testOut=U(argv[2]);perfFile=U(argv[3]);}int shotW=1500,shotH=950;double shotPanX=0,shotPanY=0,shotZoom=1;if(shotMode&&argc>5){shotW=std::max(640,_wtoi(argv[4]));shotH=std::max(480,_wtoi(argv[5]));}if(shotMode&&argc>7){shotPanX=_wtof(argv[6]);shotPanY=_wtof(argv[7]);}if(shotMode&&argc>8)shotZoom=_wtof(argv[8]);
    studioio::olePublisher()=[&a](const Document& subset,const std::string& native,const std::string& xml){return a.publishOleClipboard(subset,native,xml);};
    if(!embeddingMode&&!a.testing&&!a.benchmarking&&!a.closeChecking&&!probing&&!shotMode&&!perfMode&&!firstEditMode&&!canvasBenchMode)ole::registerServer(ole::exePath(),false);
    WNDCLASSW wc={};wc.lpfnWndProc=windowProc;wc.hInstance=inst;wc.hCursor=LoadCursorW(0,MAKEINTRESOURCEW(32512));wc.hIcon=LoadIconW(inst,MAKEINTRESOURCEW(1));wc.lpszClassName=L"MoleculeStudioShell";RegisterClassW(&wc);wc.style=CS_OWNDC|CS_DBLCLKS;wc.lpfnWndProc=canvasProc;wc.lpszClassName=L"MoleculeStudioCanvas";RegisterClassW(&wc);
    // The measurement hook below runs in the single-window path, so it also disables tab hosting.
    bool tabbedMode=!embeddingMode&&!a.testing&&!a.benchmarking&&!a.closeChecking&&!probing&&!shotMode&&!perfMode&&!firstEditMode&&!canvasBenchMode&&!clipboardCopyMode&&GetEnvironmentVariableW(L"MOLECULE_STUDIO_OPEN_AI",nullptr,0)==0;
    if(tabbedMode||first==L"--illustrated-tutorial"){
        std::vector<std::string> initialFiles;
        for(int i=1;i<argc;++i)initialFiles.push_back(U(argv[i]));
        LocalFree(argv);
        int code=runTabbedStudio(inst,initialFiles,std::move(editor));
        embedded::clearCaches();
        if(SUCCEEDED(oleInit))OleUninitialize();
        studio_ui::clearFonts();GdiplusShutdown(token);
        return code;
    }
    g_currentApp=&a;
    HWND h=studio_i18n::createWindowEx(0,L"MoleculeStudioShell",L"Molecule Studio 1.1.13.0",WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,CW_USEDEFAULT,CW_USEDEFAULT,1560,950,0,0,inst,&a);
    a.scale=(a.testing||shotMode||perfMode)?1.f:GetDpiForWindow(h)/96.f;{UINT dpi=GetDpiForWindow(h);olepreview::previewDpi()=dpi?dpi:96;}
    SetWindowPos(h,0,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER|SWP_FRAMECHANGED);
    studio_i18n::createWindowEx(0,L"MoleculeStudioCanvas",L"",WS_CHILD|WS_VISIBLE|WS_CLIPSIBLINGS,0,0,100,100,h,0,inst,&a);
    a.hbar=studio_i18n::createWindowEx(0,L"SCROLLBAR",L"",WS_CHILD|WS_VISIBLE|SBS_HORZ,0,0,10,10,h,0,inst,0);
    a.vbar=studio_i18n::createWindowEx(0,L"SCROLLBAR",L"",WS_CHILD|WS_VISIBLE|SBS_VERT,0,0,10,10,h,0,inst,0);
    studio_ui::styleCanvasScroll(a.hbar);studio_ui::styleCanvasScroll(a.vbar);
    // Canvas letters are chemistry/tool shortcuts; the sibling RichEdit retains
    // its own IME context for actual Chinese text entry.
    ImmAssociateContext(a.canvas,nullptr); // Drawing shortcuts stay outside IME; begin() restores the context for text.
    a.textEditor.initialize(h,a.canvas,&a.s,&a);a.edit=a.textEditor.hwnd;
    wireTextEditor(a);
    a.initializeTextControls();
    a.createGraphics();
    a.layout();if(clipboardCopyMode){if(argc>2)a.error(a.s.open(U(argv[2])));else a.demo();a.s.selected=a.s.all();auto copyError=studioio::copy(a.s,a.canvas,false);a.status=copyError.ok()?a.s.status:copyError.message;a.s.refresh();a.invalidate();}else if(shotMode){auto p=U(argv[2]);a.error(a.s.open(p));a.fileName=p.substr(p.find_last_of("/\\")+1);}else if(argc>1&&!embeddingMode&&!a.testing&&!a.benchmarking&&!a.closeChecking&&!probing&&!shotMode&&!perfMode&&!firstEditMode){auto p=U(argv[1]);if(p=="--demo")a.demo();else{a.error(file_open::open(a.h,a.s,p));a.fileName=p.substr(p.find_last_of("/\\")+1);}}a.textEditor.nextFamily=U(a.drawingSettings.captionFontName);a.textEditor.nextSize=a.drawingSettings.captionFontSize;a.updateInfo();LocalFree(argv);
    // Unknown tool names are never silently mapped to a different shape.
    for(auto* list:{&a.groups,&a.graphicsGroups,&a.textGroups})for(auto& gr:*list)for(auto& b:gr.items)if(!b.cmd.empty()&&b.cmd[0]!='@'){bool found=false;for(auto& e:a.s.entries)if(e.command==b.cmd&&e.limitation.empty())found=true;b.enabled=found;}
    a.leftToolbar.validateCommands(a.s);
    static StudioOleHost oleHost;oleHost.app=&a;ole::setDefaultHost(&oleHost);
    if(embeddingMode){
        // Out-of-place OLE server: stay hidden until the container calls DoVerb.
        a.embedded=true;ShowWindow(h,SW_HIDE);CoResumeClassObjects();
    }else{
        ShowWindow(h,a.closeChecking?SW_HIDE:(a.testing||probing||shotMode||perfMode||firstEditMode||canvasBenchMode)?SW_SHOWNOACTIVATE:SW_MAXIMIZE);
        // SW_MAXIMIZE resizes the shell AFTER the command-line file was opened and
        // fitted. When the display is smaller than the 1560x950 creation size, the
        // canvas shrinks but the view transform still belongs to the old viewport,
        // which leaves the drawing off-screen (a blank canvas). Re-layout and fit
        // once the final client size is known.
        if(!a.testing&&!a.benchmarking&&!a.closeChecking&&!probing&&!shotMode&&!perfMode){
            // SW_MAXIMIZE may still be settling when this line runs; the client
            // rect can change after it returns. Fit once the size messages have
            // been processed, or the drawing is fitted to the pre-maximize size.
            PostMessageW(h,WM_APP+40,0,0);
        }
    }
    UpdateWindow(h);
    // Test hook: open the assistant at start-up so its window can be measured without
    // driving the ribbon by hand. Inert unless the variable is set.
    if(GetEnvironmentVariableW(L"MOLECULE_STUDIO_OPEN_AI",nullptr,0)>0&&!a.testing&&!embeddingMode)a.showAI();
    if(shotMode){
        SetWindowPos(h,0,0,0,shotW,shotH,SWP_NOMOVE|SWP_NOZORDER);a.layout();
        a.s.fit();if(shotZoom!=1.0){auto v=a.s.view();v.scale*=shotZoom;a.s.setView(v);}a.s.refresh();a.updateInfo();
        a.invalidate();UpdateWindow(h);UpdateWindow(a.canvas);
        if(shotPanX!=0||shotPanY!=0){auto v=a.s.view();double s=v.scale*v.dpiScale;v.center.x-=shotPanX/s;v.center.y-=shotPanY/s;a.s.setView(v);a.invalidate();UpdateWindow(a.canvas);}
        a.screenshot(a.testOut,false,false);a.s.dirty=false;PostQuitMessage(0);
    }
    if(perfMode){
        SetWindowPos(h,0,0,0,1500,950,SWP_NOMOVE|SWP_NOZORDER);a.layout();
        a.benchmarkFile(perfFile);a.s.dirty=false;PostQuitMessage(0);
    }
    if(firstEditMode){
        SetWindowPos(h,0,0,0,1500,950,SWP_NOMOVE|SWP_NOZORDER);a.layout();
        a.firstEditBench(firstEditFile,a.testOut);a.s.dirty=false;PostQuitMessage(0);
    }
    if(canvasBenchMode){
        SetWindowPos(h,0,0,0,1500,950,SWP_NOMOVE|SWP_NOZORDER);a.layout();
        a.canvasBench(perfFile);a.s.dirty=false;PostQuitMessage(0);
    }
    if(probing)a.probe(a.testOut);if(a.testing||a.benchmarking||a.closeChecking)SetTimer(h,1,300,0);else if(!probing&&!shotMode&&!perfMode&&!embeddingMode)SetFocus(a.canvas);
    MSG msg;while(GetMessageW(&msg,0,0,0)>0){if(IsWindow(a.tableEditor.hwnd)&&(msg.hwnd==a.tableEditor.hwnd||IsChild(a.tableEditor.hwnd,msg.hwnd))&&IsDialogMessageW(a.tableEditor.hwnd,&msg))continue;if(IsWindow(a.settingsWindow.hwnd)&&(msg.hwnd==a.settingsWindow.hwnd||IsChild(a.settingsWindow.hwnd,msg.hwnd))&&IsDialogMessageW(a.settingsWindow.hwnd,&msg))continue;if(IsWindow(a.groupsWindow.hwnd)&&(msg.hwnd==a.groupsWindow.hwnd||IsChild(a.groupsWindow.hwnd,msg.hwnd))&&IsDialogMessageW(a.groupsWindow.hwnd,&msg))continue;if(IsWindow(a.ai.hwnd)&&(msg.hwnd==a.ai.hwnd||IsChild(a.ai.hwnd,msg.hwnd))&&IsDialogMessageW(a.ai.hwnd,&msg))continue;dispatchEditorMessage(msg,&a);}result=int(msg.wParam);if(a.closeChecking){bool ok=a.canvasDestroySeen&&a.rendererReleasedBeforeCanvasDestroy&&!a.gl&&!a.rc&&!a.dc;std::ofstream(a.testOut)<<"{\"closed\":true,\"resources_released_before_canvas_destroy\":"<<(ok?"true":"false")<<"}";if(!ok)result=4;}a.shutdownRenderer();if(g_oleClipboard){/* Rendering every offered format here (OleFlushClipboard) froze the app for tens of seconds when the last copy held a large structure; drop the clipboard instead. */OleSetClipboard(nullptr);g_oleClipboard->Release();g_oleClipboard=nullptr;}if(oleCookie)CoRevokeClassObject(oleCookie);if(SUCCEEDED(oleInit))OleUninitialize();
}catch(const std::exception& e){studio_i18n::messageBox(0,W(e.what()).c_str(),L"Molecule Studio",MB_OK|MB_ICONERROR);result=2;}embedded::clearCaches();studio_ui::clearFonts();GdiplusShutdown(token);return result;}












