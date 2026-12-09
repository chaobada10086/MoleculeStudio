#pragma once
namespace pagebrush {
struct Tip {
    double size=24,opacity=1,flow=1,hardness=1,spacing=.18,roundness=1,angle=0,scatter=0,dynamics=0,transfer=0,texture=0,jitter=0;
    uint32_t ink=0x29496BFF,end=0xEFC974FF;bool gradient=false,follow=false;
    std::string shape="round",grain="paper";
    static uint32_t color(const char* s,uint32_t fallback){return s&&s[0]=='#'&&strlen(s)==7?(uint32_t(strtoul(s+1,nullptr,16))<<8)|255:fallback;}
    void read(const tinyxml2::XMLElement* x){
        if(!x)return;
        size=std::max(1.,std::min(256.,x->DoubleAttribute("size",size)));
        opacity=x->DoubleAttribute("opacity",opacity);flow=x->DoubleAttribute("flow",flow);hardness=x->DoubleAttribute("hardness",hardness);
        spacing=x->DoubleAttribute("spacing",spacing);angle=x->DoubleAttribute("angle",angle);
        roundness=x->DoubleAttribute("roundness",roundness);scatter=x->DoubleAttribute("scatter",scatter);
        dynamics=x->DoubleAttribute("dynamics",dynamics);texture=x->DoubleAttribute("texture",texture);transfer=x->DoubleAttribute("transfer",transfer);jitter=x->DoubleAttribute("angleJitter",jitter);
        ink=color(x->Attribute("color"),ink);end=color(x->Attribute("end"),end);
        gradient=x->BoolAttribute("gradient",gradient);follow=x->BoolAttribute("follow",follow);
        if(x->Attribute("grain"))grain=x->Attribute("grain");
        if(x->Attribute("shape"))shape=x->Attribute("shape");
    }
};
inline double noise(unsigned seed,size_t index){uint32_t x=seed+uint32_t(index)*747796405u;x=(x^(x>>16))*2246822519u;return double(x^(x>>13))/4294967295.;}
inline PathRecord outline(const std::vector<Vec2>& pts,const Tip& tip,bool region,unsigned seed){
    PathRecord p;p.closed=p.fillEnabled=true;
    int alpha=int(std::round(255*std::max(0.,std::min(1.,tip.opacity*(region?1.:1.-std::pow(1.-tip.flow,1./std::max(.04,tip.spacing)))))));
    p.fillRGBA=(tip.ink&0xffffff00u)|uint32_t(alpha);p.style.colorRGBA=p.fillRGBA;p.style.width=.1;
    if(region){p.points=pts;return p;}
    if(pts.empty())return p;
    double radius=tip.size*.5,thin=tip.roundness*(tip.shape=="flat"?.32:1.);
    if(pts.size()==1){
        int n=tip.shape=="square"?4:48;
        for(int i=0;i<n;i++){double t=6.2831853*(i+(n==4?.5:0))/n,rot=tip.angle*.01745329252;
            double x=radius*cos(t),y=radius*thin*sin(t);p.points.push_back(pts[0]+Vec2(x*cos(rot)-y*sin(rot),x*sin(rot)+y*cos(rot)));}
        return p;
    }
    std::vector<Vec2> right;Vec2 startDir,endDir;double firstRadius=radius,lastRadius=radius;
    for(size_t i=0;i<pts.size();i++){
        Vec2 tangent=pts[std::min(i+1,pts.size()-1)]-pts[i?i-1:i];double len=length(tangent);
        if(len<1e-8)tangent=Vec2(1,0);else tangent=tangent*(1/len);
        Vec2 normal(-tangent.y,tangent.x);double rnd=noise(seed,i);
        double a=(tip.angle+tip.jitter*180*(rnd-.5))*.01745329252+(tip.follow?atan2(tangent.y,tangent.x):0);
        double dot=normal.x*cos(a)+normal.y*sin(a);
        double width=radius*sqrt(dot*dot+thin*thin*(1-dot*dot));
        width*=1.-tip.dynamics*.55*rnd-tip.texture*.12*(1-rnd);
        width*=1.-tip.transfer*.32*rnd;width*=.75+.25*tip.hardness;width=std::max(.15,width);
        Vec2 center=pts[i]+normal*((rnd-.5)*tip.scatter*tip.size);
        p.points.push_back(center+normal*width);right.push_back(center-normal*width);
        if(!i){startDir=tangent;firstRadius=width;}
        if(i+1==pts.size()){endDir=tangent;lastRadius=width;}
    }
    auto cap=[&](Vec2 a,Vec2 b,Vec2 dir,double r){if(tip.shape=="square")return;
        Vec2 center=(a+b)*.5,normal=(a-b)*.5;
        for(int j=1;j<20;++j){double t=j*3.14159265/20;p.points.push_back(center+normal*cos(t)+dir*(r*sin(t)));}};
    cap(p.points.back(),right.back(),endDir,lastRadius);
    p.points.insert(p.points.end(),right.rbegin(),right.rend());
    cap(right.front(),p.points.front(),startDir*(-1),firstRadius);
    return p;
}
// Sample by distance so slow mouse input and sparse pointer events yield the same spacing.
struct Sample { Vec2 at,normal; double distance; };
inline std::vector<Sample> samples(const std::vector<Vec2>& pts,double step){
    std::vector<Sample> out;if(pts.empty())return out;
    double total=0,next=0;Vec2 normal(0,1);
    for(size_t i=1;i<pts.size();++i){
        Vec2 delta=pts[i]-pts[i-1];double span=length(delta);if(span<1e-8)continue;
        normal=Vec2(-delta.y/span,delta.x/span);
        while(next<=total+span){out.push_back({pts[i-1]+delta*((next-total)/span),normal,next});next+=step;}
        total+=span;
    }
    if(out.empty()||total-out.back().distance>step*.25)out.push_back({pts.back(),normal,total});
    return out;
}
inline uint32_t mixInk(uint32_t a,uint32_t b,double t){
    uint32_t result=255;
    for(unsigned shift:{8u,16u,24u})result|=uint32_t(std::round(((a>>shift)&255)*(1-t)+((b>>shift)&255)*t))<<shift;
    return result;
}
inline std::vector<PathRecord> stroke(const std::vector<Vec2>& pts,Tip tip,bool region,unsigned seed){
    std::vector<PathRecord> paths;
    if(pts.empty())return paths;
    if(region){paths.push_back(outline(pts,tip,true,seed));return paths;}
    const bool dabs=tip.scatter>0||tip.spacing>=.6;
    if(dabs){
        auto line=samples(pts,std::max(.65,tip.size*tip.spacing));
        for(size_t i=0;i<line.size();++i){
            Tip t=tip;auto& s=line[i];
            t.size*=1-tip.dynamics*.65*noise(seed,i*5);
            t.angle+=tip.jitter*360*(noise(seed,i*5+1)-.5);
            if(t.follow)t.angle+=atan2(-s.normal.x,s.normal.y)*57.29578;
            t.opacity*=1-tip.transfer*noise(seed,i*5+2);
            if(t.gradient)t.ink=mixInk(t.ink,t.end,s.distance/std::max(1e-9,line.back().distance));
            Vec2 offset(noise(seed,i*5+3)-.5,noise(seed,i*5+4)-.5);
            paths.push_back(outline({s.at+offset*(2*tip.scatter*tip.size)},t,false,seed));
        }
    }else if(tip.gradient){
        auto line=samples(pts,std::max(.65,tip.size*.08));
        if(line.size()==1){paths.push_back(outline(pts,tip,false,seed));return paths;}
        for(size_t i=1;i<line.size();++i){
            Tip t=tip;t.ink=mixInk(t.ink,t.end,double(i-1)/std::max(size_t(1),line.size()-2));
            paths.push_back(outline({line[i-1].at,line[i].at},t,false,seed));
        }
    }else if(tip.texture>.01){
        auto line=samples(pts,std::max(.65,tip.size*std::max(.08,tip.spacing)));
        const int count=tip.grain=="bristle"?9:7;
        for(int strand=0;strand<count;++strand){
            const unsigned strandSeed=seed+7919u*strand;
            const double pos=(strand+.5)/count-.5;
            const double breadth=tip.size*tip.roundness*(tip.shape=="flat"?.32:1);
            Tip t=tip;t.shape="round";t.roundness=1;
            t.size=breadth/count*(1.2-.55*tip.texture)*(.65+.7*noise(strandSeed,1));
            t.opacity*=1-tip.texture*.58*noise(strandSeed,2);
            std::vector<Vec2> fiber;
            double total=line.back().distance;
            double trim=std::min(total*.15,tip.size*.46)*tip.texture;
            double start=trim*noise(strandSeed,3),end=total-trim*noise(strandSeed,4);
            double grainLength=std::max(.65,tip.size*(tip.grain=="bristle"?.55:.28));
            for(size_t i=0;i<line.size();++i){
                const auto& s=line[i];
                bool gap=line.size()>3&&(s.distance<start||s.distance>end||
                    (strand!=count/2&&noise(strandSeed,10+size_t(s.distance/grainLength))<tip.texture*.26));
                if(gap){
                    if(!fiber.empty()){paths.push_back(outline(fiber,t,false,strandSeed));fiber.clear();}
                    continue;
                }
                double wobble=(noise(strandSeed,i+31)-.5)*(tip.grain=="bristle"?.065:.105);
                fiber.push_back(s.at+s.normal*((pos+wobble*tip.texture)*breadth));
            }
            if(!fiber.empty())paths.push_back(outline(fiber,t,false,strandSeed));
        }
    }else if(tip.hardness<.98){
        const int layers=20;
        double full=tip.opacity*(1-std::pow(1-tip.flow,1/std::max(.04,tip.spacing)));
        double previous=0;
        for(int i=1;i<=layers;++i){
            double coverage=full*i/layers;Tip t=tip;
            t.size*=1-(1-tip.hardness)*(i-.5)/layers;t.hardness=t.flow=1;
            t.opacity=(coverage-previous)/std::max(.00001,1-previous);previous=coverage;
            paths.push_back(outline(pts,t,false,seed));
        }
    }else paths.push_back(outline(pts,tip,false,seed));
    return paths;
}
template<class Transform> inline void paint(HDC dc,const std::vector<PathRecord>& paths,bool lasso,Transform transform){
    Gdiplus::Graphics g(dc);g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    for(const auto& path:paths){
        std::vector<Gdiplus::PointF> vertices;vertices.reserve(path.points.size());
        for(auto pt:path.points){auto v=transform(pt);vertices.emplace_back(float(v.x),float(v.y));}
        if(vertices.size()<2)continue;
        uint32_t c=path.fillRGBA;Gdiplus::Color ink(BYTE(c&255),BYTE(c>>24),BYTE(c>>16),BYTE(c>>8));
        if(lasso){Gdiplus::Pen pen(ink,1.5f);pen.SetDashStyle(Gdiplus::DashStyleDash);g.DrawLines(&pen,vertices.data(),int(vertices.size()));}
        else{Gdiplus::SolidBrush brush(ink);g.FillPolygon(&brush,vertices.data(),int(vertices.size()),Gdiplus::FillModeWinding);}
    }
}
}
