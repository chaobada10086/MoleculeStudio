#pragma once
#include <cmath>
namespace canvas_grid {
// Keep the lattice attached to the document origin. Coarsen by powers of
// two on zoom-out so the marks stay separated and the work is bounded.
template<class Transform,class Emit>
void draw(int mode,const Transform& v,int w,int h,Emit emit){
    double scale=v.scale*v.dpiScale;
    if(!mode||!(scale>0)||!std::isfinite(scale))return;
    double pitch=18*scale,minPitch=14*std::max(1.,double(v.dpiScale));
    while(pitch<minPitch)pitch*=2;
    while(pitch>=minPitch*2)pitch*=.5;
    double x0=std::fmod(v.viewportCenter.x-v.center.x*scale,5*pitch);
    double y0=std::fmod(v.viewportCenter.y-v.center.y*scale,5*pitch);
    if(x0>0)x0-=5*pitch;
    if(y0>0)y0-=5*pitch;
    if(mode==1){
        for(int i=0;x0+i*pitch<w;++i)emit(std::floor(x0+i*pitch),0,1,h,i%5?16:34);
        for(int i=0;y0+i*pitch<h;++i)emit(0,std::floor(y0+i*pitch),w,1,i%5?16:34);
    }else{
        int dot=std::max(2,int(std::lround(1.6*v.dpiScale)));
        for(double y=y0;y<h;y+=pitch)for(double x=x0;x<w;x+=pitch)
            emit(std::floor(x)-dot/2,std::floor(y)-dot/2,dot,dot,45);
    }
}
}
