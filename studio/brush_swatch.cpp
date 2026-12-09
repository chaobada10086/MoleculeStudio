#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <algorithm>
#include <cstring>
#include "next/core/document.hpp"
#include "third_party/tinyxml2/tinyxml2.h"
using namespace r62::core;
#include "brush_geometry.hpp"

// The parameter window renders the same vector paths used by the native canvas.
extern "C" __declspec(dllexport) int drawBrushSample(HDC dc,const char* xml,int width,int height){
    try{
        tinyxml2::XMLDocument doc;
        if(!dc||width<1||height<1||doc.Parse(xml)!=tinyxml2::XML_SUCCESS||!doc.RootElement())return 0;
        pagebrush::Tip tip;tip.read(doc.RootElement());const double scale=std::min(width/224.,height/47.);
        const double viewWidth=width/scale,viewHeight=height/scale;
        tip.size=std::min(tip.size,viewHeight*.72);
        const double margin=std::min(viewWidth*.24,tip.size*(.55+tip.scatter)+2);
        std::vector<Vec2> points;
        for(int i=0;i<=64;++i){double t=i/64.;points.emplace_back(margin+t*(viewWidth-2*margin),viewHeight*(.50+.12*std::sin(t*6.2831853)));}
        PatBlt(dc,0,0,width,height,WHITENESS);
        pagebrush::paint(dc,pagebrush::stroke(points,tip,false,42),false,[scale](Vec2 pt){return pt*scale;});
        return 1;
    }catch(...){return 0;}
}
