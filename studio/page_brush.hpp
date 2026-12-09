#pragma once
#include "brush_geometry.hpp"
namespace pagebrush {
inline std::wstring settingsFile(){return apppaths::dataFile(L"page-brush.xml");}
inline Tip current(){Tip t;if(GetFileAttributesW(settingsFile().c_str())!=INVALID_FILE_ATTRIBUTES){
    try{auto bytes=chemservice::read(settingsFile());tinyxml2::XMLDocument doc;if(doc.Parse(bytes.c_str())==tinyxml2::XML_SUCCESS)t.read(doc.RootElement());}catch(const std::exception&){}
}return t;}
struct State {bool active=false,lasso=false,drag=false;unsigned seed=0;std::vector<Vec2> points;Tip tip;};
inline void preview(HDC dc,const State& state,const Session& s){
    if(!state.drag||state.points.empty())return;
    paint(dc,stroke(state.points,state.tip,state.lasso,state.seed),state.lasso,[&](Vec2 p){return s.view().toDevice(p);});
}
}
