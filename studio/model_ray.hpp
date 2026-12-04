#pragma once
#include <future>
#include <mutex>
namespace modelray {
#define USESINGLEFLT
#include "third_party/tachyon/src/tachyon.h"
#undef USESINGLEFLT
struct Primitive {
    apivector a,b;float radius;COLORREF color;bool cylinder;
    bool operator==(const Primitive& p)const{return a.x==p.a.x&&a.y==p.a.y&&a.z==p.a.z&&b.x==p.b.x&&b.y==p.b.y&&b.z==p.b.z&&radius==p.radius&&color==p.color&&cylinder==p.cylinder;}
};
struct Scene {
    int samples=4,w=0,h=0,material=0;float zoom=1;bool right=false,shadow=false,ao=false;COLORREF bg=0;
    std::vector<Primitive> objects;
    bool operator==(const Scene& s)const{return samples==s.samples&&w==s.w&&h==s.h&&material==s.material&&zoom==s.zoom&&right==s.right&&shadow==s.shadow&&ao==s.ao&&bg==s.bg&&objects==s.objects;}
};
struct Material {float ambient,diffuse,mirror,opacity,highlight,exponent,outline,width;};
inline apicolor rgb(COLORREF c){return {GetRValue(c)/255.f,GetGValue(c)/255.f,GetBValue(c)/255.f};}
struct Frame {int w,h;std::vector<unsigned char> dib;};
inline Frame render(const Scene& s){
    // Tachyon has process-global texture initialization. Serialize panels.
    static std::mutex lock;std::lock_guard<std::mutex> guard(lock);
    static const int initialized=rt_initialize(nullptr,nullptr);(void)initialized;
    static const Material materials[]={
        {0, 0.65, 0, 1, 0.5, 40, 0, 0}, // Opaque
        {0, 0.65, 0, 1, 1, 436.516, 0, 0}, // Glossy
        {0, 0.56, 0, 1, 0.28, 117.49, 0, 0}, // HardPlastic
        {0, 0.62, 0, 1, 0, 38.9045, 0, 0}, // Diffuse
        {0.08, 0.39, 0, 1, 0.34, 2.81838, 0, 0}, // BrushedMetal
        {0, 0.26, 0, 1, 0.55, 3.71535, 0, 0}, // MetallicPastel
        {0.25, 0, 0, 1, 0.38, 9.12011, 0, 0}, // Steel
        {0, 0.5, 0, 0.15, 0.65, 38.9045, 0, 0}, // Glass1
        {0.52, 0.76, 0, 0.68, 0.22, 58.8844, 0, 0}, // Glass2
        {0, 0.65, 0, 0.3, 0.5, 40, 0, 0}, // Transparent
        {0, 0.7, 0, 0.8, 0.6, 7.94328, 0, 0}, // Translucent
        {0, 0.66, 0, 1, 0, 177.828, 0.62, 0.94}, // Edgy
        {0, 0.66, 0, 1, 0.96, 177.828, 0.76, 0.94}, // EdgyShiny
        {0.52, 1, 0, 1, 0, 1, 4, 0.9}, // Goodsell
        {0, 0.85, 0, 1, 0.2, 38.9045, 0, 0}, // AOShiny
        {0, 0.85, 0, 1, 0, 38.9045, 0, 0}, // AOChalky
        {0.04, 0.46, 0.20, 1, 0.48, 75, 0, 0}, // RTChrome
        {0.31,0.43,0,1,0.20,72,0.35,0.96}, // Satin
    };
    auto m=materials[s.material];auto sc=rt_newscene();
    rt_resolution(sc,s.w,s.h);rt_set_numthreads(sc,std::min(12u,std::max(1u,std::thread::hardware_concurrency())));
    rt_outputfile(sc,"");rt_camera_projection(sc,RT_PROJECTION_ORTHOGRAPHIC);
    rt_camera_position(sc,{0,0,-2},{0,0,2},{0,1,0});rt_camera_zoom(sc,s.zoom);
    rt_camera_raydepth(sc,50);rt_aa_maxsamples(sc,s.samples);rt_trans_mode(sc,RT_TRANS_VMD);
    rt_shadermode(sc,s.shadow||s.ao?RT_SHADER_FULL:RT_SHADER_MEDIUM);rt_background(sc,rgb(s.bg));
    apitexture lamp={};lamp.col={1,1,1};lamp.opacity=1;
    rt_directional_light(sc,rt_texture(sc,&lamp),{s.right?-1.f:1.f,-1,2});
    rt_directional_light(sc,rt_texture(sc,&lamp),{-1,-2,.5f});
    if(s.ao){rt_rescale_lights(sc,.7f);rt_ambient_occlusion(sc,12,{.8f,.8f,.8f});}
    std::map<COLORREF,void*> textures;
    for(const auto& p:s.objects){
        void*& t=textures[p.color];
        if(!t){apitexture desc={};desc.col=rgb(p.color);desc.shadowcast=1;desc.ambient=m.ambient;desc.diffuse=m.diffuse;desc.specular=m.mirror;desc.opacity=m.opacity;
            t=rt_texture(sc,&desc);rt_tex_phong(t,m.highlight,m.exponent,RT_PHONG_PLASTIC);rt_tex_outline(t,m.outline,m.width);}
        if(!p.cylinder){rt_sphere(sc,t,p.a,p.radius);continue;}
        apivector axis={p.b.x-p.a.x,p.b.y-p.a.y,p.b.z-p.a.z};
        if(axis.x==0&&axis.y==0&&axis.z==0)continue;
        rt_fcylinder(sc,t,p.a,axis,p.radius);rt_ring(sc,t,p.a,{-axis.x,-axis.y,-axis.z},0,p.radius);rt_ring(sc,t,p.b,axis,0,p.radius);
    }
    std::vector<unsigned char> pixels(s.w*s.h*3);
    rt_rawimage_rgb24(sc,pixels.data());rt_renderscene(sc);rt_deletescene(sc);
    int stride=(s.w*3+3)&~3;Frame frame{s.w,s.h,std::vector<unsigned char>(stride*s.h)};
    for(int y=0;y<s.h;++y)for(int x=0;x<s.w;++x){auto src=&pixels[3*(y*s.w+x)];auto dst=&frame.dib[y*stride+3*x];dst[0]=src[2];dst[1]=src[1];dst[2]=src[0];}
    return frame;
}
// Short-lived orthographic preview. No worker, ray tracing or frame polling.
struct Draft {
    std::vector<DWORD> pixels;
    std::vector<float> depth;
    int width=0,height=0;
    static DWORD ink(COLORREF c,float gain){
        return (DWORD(GetRValue(c)*gain)<<16)|(DWORD(GetGValue(c)*gain)<<8)|DWORD(GetBValue(c)*gain);
    }
    void draw(const Scene& scene){
        width=scene.w;height=scene.h;
        pixels.assign(width*height,ink(scene.bg,1));depth.assign(width*height,1e20f);
        float k=height*scene.zoom;
        for(const auto& item:scene.objects){
            auto a=item.a,b=item.cylinder?item.b:item.a;
            float ax=width*.5f+k*a.x,ay=height*.5f-k*a.y;
            float vx=k*(b.x-a.x),vy=k*(a.y-b.y),vz=k*(b.z-a.z);
            float inv=1.f/std::max(1.e-8f,vx*vx+vy*vy);
            float r=std::max(.7f,k*item.radius);
            int left=std::max(0,int(ax+std::min(0.f,vx)-r)),right=std::min(width-1,int(ax+std::max(0.f,vx)+r));
            int top=std::max(0,int(ay+std::min(0.f,vy)-r)),bottom=std::min(height-1,int(ay+std::max(0.f,vy)+r));
            for(int y=top;y<=bottom;++y)for(int x=left;x<=right;++x){
                float dx=x+.5f-ax,dy=y+.5f-ay;
                float t=std::max(0.f,std::min(1.f,(dx*vx+dy*vy)*inv));
                dx-=t*vx;dy-=t*vy;
                float rim=r*r-dx*dx-dy*dy;if(rim<0)continue;
                float front=std::sqrt(rim),z=k*a.z+t*vz-front;
                int idx=y*width+x;if(z>=depth[idx])continue;
                depth[idx]=z;
                float light=(.85f*front-.4f*dy+(scene.right?.34f:-.34f)*dx)/r;
                pixels[idx]=ink(item.color,.28f+.72f*std::max(0.f,std::min(1.f,light)));
            }
        }
    }
    void blit(HDC dc,int w,int h){
        BITMAPINFO info={};auto& hdr=info.bmiHeader;hdr.biSize=sizeof(hdr);hdr.biWidth=width;hdr.biHeight=-height;hdr.biPlanes=1;hdr.biBitCount=32;
        SetStretchBltMode(dc,COLORONCOLOR);
        StretchDIBits(dc,0,0,w,h,0,0,width,height,pixels.data(),&info,DIB_RGB_COLORS,SRCCOPY);
    }
};
struct Surface {
    Scene latest;int serial=0,shown=0,working=0;Frame frame{};std::future<Frame> task;
    void launch(){working=serial;task=std::async(std::launch::async,render,latest);}
    void request(Scene scene){if(scene==latest)return;latest=std::move(scene);++serial;if(!task.valid())launch();}
    bool readFrame(){if(!task.valid()||task.wait_for(std::chrono::milliseconds(0))!=std::future_status::ready)return false;
        auto ready=task.get();if(working!=serial){launch();return false;}frame=std::move(ready);shown=working;return true;}
    void blit(HDC dc,int w,int h){if(frame.dib.empty())return;BITMAPINFO info={};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);info.bmiHeader.biWidth=frame.w;info.bmiHeader.biHeight=frame.h;info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=24;
        StretchDIBits(dc,0,0,w,h,0,0,frame.w,frame.h,frame.dib.data(),&info,DIB_RGB_COLORS,SRCCOPY);}
};
}
