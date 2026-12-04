#pragma once
#include "third_party/tinyxml2/tinyxml2.h"
#include <algorithm>
#include <cmath>
#include <complex>
#include <iomanip>
#include <limits>
#include <map>
#include <sstream>
#include <vector>

namespace chemdraw_clearance {
using Point=std::complex<double>;
using Element=tinyxml2::XMLElement;
struct Edge {int a,b;Element* xml;};
struct Candidate {Point tip;double clearance,turn;};

inline double distanceToSegment(Point p,Point a,Point b){
    Point d=b-a;
    double t=std::norm(d)>0?((p-a)/d).real():0;
    return std::abs(p-a-std::max(0.,std::min(1.,t))*d);
}
inline double side(Point a,Point b,Point p){return (std::conj(b-a)*(p-a)).imag();}
inline bool crosses(Point a,Point b,Point c,Point d){
    return side(a,b,c)*side(a,b,d)<0 && side(c,d,a)*side(c,d,b)<0;
}

// Move only an undecorated pair of terminal methyls on a neutral saturated
// carbon. The original depiction wins unless a local collision is present
// and both replacement segments have clearance without crossing another bond.
inline bool repair(Element* fragment){
    std::map<int,Element*> nodes;
    std::map<int,Point> pos;
    std::vector<Edge> edges;
    std::map<int,std::vector<int>> adjacent;
    for(auto n=fragment->FirstChildElement("n");n;n=n->NextSiblingElement("n")){
        double x,y;
        if(!n->Attribute("p")||!(std::istringstream(n->Attribute("p"))>>x>>y))return false;
        int id=n->IntAttribute("id");nodes[id]=n;pos[id]=Point(x,y);
    }
    for(auto b=fragment->FirstChildElement("b");b;b=b->NextSiblingElement("b")){
        int a=b->IntAttribute("B"),z=b->IntAttribute("E");
        if(!nodes.count(a)||!nodes.count(z))return false;
        int index=int(edges.size());edges.push_back({a,z,b});
        adjacent[a].push_back(index);adjacent[z].push_back(index);
    }
    auto plainCarbon=[](Element* n){
        return n->IntAttribute("Element",6)==6 && !n->Attribute("NodeType") &&
               !n->IntAttribute("Charge")&&!n->Attribute("Radical")&&!n->Attribute("Isotope")&&
               !n->Attribute("xyz")&&!n->FirstChildElement();
    };
    bool changed=false;
    const double rad=std::acos(-1.)/180;
    for(const auto& row:adjacent){
        int id=row.first;
        if(row.second.size()!=4||!plainCarbon(nodes[id]))continue;
        std::vector<int> tips,core;
        bool plain=true;
        for(int index:row.second){
            const Edge& e=edges[index];int j=e.a==id?e.b:e.a;
            if((e.xml->Attribute("Order")&&!e.xml->Attribute("Order","1"))||e.xml->Attribute("Display")){
                plain=false;break;
            }
            bool methyl=adjacent[j].size()==1 && plainCarbon(nodes[j]) && nodes[j]->IntAttribute("NumHydrogens",3)==3;
            (methyl?tips:core).push_back(j);
        }
        if(!plain||tips.size()!=2||core.size()!=2)continue;
        Point center=pos[id];
        double reach=std::max(std::abs(pos[tips[0]]-center),std::abs(pos[tips[1]]-center));
        if(reach<1e-5)continue;
        auto moving=[&](int j){return j==tips[0]||j==tips[1];};
        std::vector<Point> nearby;
        for(auto p:pos)if(p.first!=id&&!moving(p.first)&&std::abs(p.second-center)<2*reach)nearby.push_back(p.second);
        std::vector<Edge> obstacles;
        for(auto e:edges)if(!moving(e.a)&&!moving(e.b)&&distanceToSegment(center,pos[e.a],pos[e.b])<2*reach)obstacles.push_back(e);
        auto clearance=[&](Point p,bool forbidCrossing){
            double len=std::abs(p-center),best=len;
            if(len<1e-5)return 0.;
            for(Point q:nearby)best=std::min(best,distanceToSegment(q,center,p));
            for(auto e:obstacles){
                if(forbidCrossing&&e.a!=id&&e.b!=id&&crosses(center,p,pos[e.a],pos[e.b]))return 0.;
                best=std::min(best,distanceToSegment(p,pos[e.a],pos[e.b]));
            }
            return best/len;
        };
        if(std::min(clearance(pos[tips[0]],false),clearance(pos[tips[1]],false))>=.32)continue;
        std::vector<Candidate> options[2];
        for(int i=0;i<2;++i){
            Point initial=pos[tips[i]]-center;
            for(int degrees=-180;degrees<180;degrees+=5){
                Point direction=initial*std::polar(1.,degrees*rad);
                if(std::abs(direction)<1e-5)continue;
                bool aligned=false;
                for(int j:core)if(std::abs(std::arg((pos[j]-center)/direction))<30*rad)aligned=true;
                if(aligned)continue;
                Point p=center+direction;
                double gap=clearance(p,true);
                if(gap>=.42)options[i].push_back({p,gap,double(std::abs(degrees))});
            }
        }
        Point result[2];double bestGap=-1,bestTurn=361;
        for(auto a:options[0])for(auto b:options[1]){
            if(std::abs(std::arg((a.tip-center)/(b.tip-center)))<40*rad)continue;
            double gap=std::min(.55,std::min(a.clearance,b.clearance)),turn=a.turn+b.turn;
            if(gap>bestGap+1e-8||(std::abs(gap-bestGap)<1e-8&&turn<bestTurn)){
                bestGap=gap;bestTurn=turn;result[0]=a.tip;result[1]=b.tip;
            }
        }
        if(bestGap<0)continue;
        for(int i=0;i<2;++i){
            int j=tips[i];pos[j]=result[i];
            std::ostringstream p;p<<std::setprecision(12)<<result[i].real()<<' '<<result[i].imag();
            nodes[j]->SetAttribute("p",p.str().c_str());
        }
        changed=true;
    }
    return changed;
}
}

