#pragma once
#include "mechanism_visual_anchors.hpp"
namespace r62 { namespace studio_capture {
constexpr uint32_t blue = 0x2786BFFFu;
constexpr double radiusPx = 14.;

inline render::Primitive baseMarker(const core::ViewTransform& view,uint32_t color=blue){
    render::Primitive marker;
    marker.kind=render::PrimKind::Polygon;
    marker.layer=render::LayerId(900);
    marker.z=100;
    marker.style.stroke=render::Paint(color,true);
    marker.style.strokeWidth=view.deviceRadiusToDocument(1.8);
    marker.style.fill=render::Paint((color&0xFFFFFF00u)|0x30u,true);
    return marker;
}

inline void roundedFrame(render::Primitive& marker,core::Vec2 center,core::Vec2 axis,
                         double w,double h,double corner){
    using core::Vec2;
    const Vec2 normal(-axis.y,axis.x);
    const Vec2 corners[]={{w-corner,h-corner},{-w+corner,h-corner},
                          {-w+corner,-h+corner},{w-corner,-h+corner}};
    for(int i=0;i<4;++i)for(int j=0;j<=6;++j){
        const double angle=(i+j/6.)*1.5707963267948966;
        const auto v=corners[i]+Vec2(std::cos(angle),std::sin(angle))*corner;
        marker.points.push_back(center+axis*v.x+normal*v.y);
    }
}

inline render::Primitive siteMarker(const core::ViewTransform& view,core::Vec2 center,
                                    const core::Box* glyphs=nullptr,uint32_t color=blue){
    using core::Vec2;
    auto marker=baseMarker(view,color);
    const double px=view.deviceRadiusToDocument(1.);
    const double radius=radiusPx*px;
    if(glyphs){
        center=(glyphs->min+glyphs->max)*.5;
        const double w=std::max(radius,glyphs->width()*.5+4*px);
        const double h=std::max(radius,glyphs->height()*.5+4*px);
        roundedFrame(marker,center,Vec2(1,0),w,h,5*px);
        marker.style.fill.rgba=(color&0xFFFFFF00u)|0x14u;
    }else{
        for(int i=0;i<48;++i){
            const double angle=i*6.283185307179586/48;
            marker.points.push_back(center+Vec2(std::cos(angle),std::sin(angle))*radius);
        }
    }
    return marker;
}

inline render::Primitive atomMarker(const core::Document& doc,const core::ViewTransform& view,
                                    core::ObjectId atom,core::Vec2 center){
    const auto& boxes=arrows::mechanismVisualBoxes(doc);
    const auto it=boxes.find(atom);
    if(it!=boxes.end()&&it->second.hasBody){
        auto label=arrows::mechanismLabelEnvelope(it->second);
        return siteMarker(view,center,&label);
    }
    return siteMarker(view,center);
}

inline core::PreviewItem previewMarker(core::ObjectRef ref,const render::Primitive& marker){
    core::PreviewItem item;
    item.subject=ref;
    item.primitive=core::PreviewPrimitive::Polygon;
    item.points=marker.points;
    item.style.colorRGBA=marker.style.stroke.rgba;
    item.style.width=marker.style.strokeWidth;
    item.fillEnabled=marker.style.fill.enabled;
    item.fillRGBA=marker.style.fill.rgba;
    return item;
}

// Store the visible ink in bond-local coordinates when the drawing is built.
// Pointer moves can then reuse the clipped strokes, including offset double bonds.
inline core::Box bondInkBounds(const std::vector<render::Primitive>& ink,core::Vec2 begin,core::Vec2 end){
    using namespace core;
    const auto delta=end-begin;
    const double span=length(delta);
    Box bounds(Vec2(1,1),Vec2(-1,-1));
    if(span<1e-8)return bounds;
    const auto axis=delta*(1./span);
    const Vec2 normal(-axis.y,axis.x);
    for(const auto& stroke:ink){
        const double half=stroke.style.stroke.enabled?stroke.style.strokeWidth*.5:0.;
        for(const auto point:stroke.points){
            const auto v=point-begin;
            const double x=dot(v,axis),y=dot(v,normal);
            if(bounds.empty())bounds=Box(Vec2(x,y-half),Vec2(x,y+half));
            else{bounds.add(Vec2(x,y-half));bounds.add(Vec2(x,y+half));}
        }
    }
    return bounds;
}

inline render::Primitive bondMarker(const core::ViewTransform& view,core::Vec2 begin,core::Vec2 end,const core::Box& ink){
    using namespace core;
    auto marker=baseMarker(view);
    const double span=length(end-begin);
    if(span<1e-8||ink.empty()||ink.width()<1e-8)return marker;
    const double px=view.deviceRadiusToDocument(1.);
    const auto axis=(end-begin)*(1./span);
    const Vec2 normal(-axis.y,axis.x);
    const auto center=begin+axis*((ink.min.x+ink.max.x)*.5)+normal*((ink.min.y+ink.max.y)*.5);
    const double w=ink.width()*.40;
    const double h=std::max(6*px,ink.height()*.5+4*px);
    roundedFrame(marker,center,axis,w,h,std::min(5*px,std::min(w,h)));
    marker.style.fill.rgba=0x2786BF24u;
    marker.style.stroke.rgba=0x2786BFA0u;
    marker.style.strokeWidth=1.4*px;
    return marker;
}
} }
