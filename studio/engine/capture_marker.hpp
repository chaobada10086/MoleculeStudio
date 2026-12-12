#pragma once
#include "mechanism_visual_anchors.hpp"
namespace r62 { namespace studio_capture {
constexpr uint32_t blue = 0x3D52A0FFu;
constexpr uint32_t fill = 0xAEBDF04Cu;
constexpr uint32_t bondStroke = 0x246A7EFFu;
constexpr uint32_t bondFill = 0x9ED8E44Au;
constexpr uint32_t freeEndpointStroke = 0x566BB0E8u;
constexpr uint32_t freeEndpointFill = 0xBCC7F032u;
constexpr uint32_t joinedStroke = 0x1D7A5AFFu;
constexpr uint32_t joinedFill = 0x9EE0C252u;
constexpr double strokePx = 2.2;
constexpr double bondStrokePx = 2.1;
constexpr double freeStrokePx = 2.0;
constexpr double joinedStrokePx = 2.4;
constexpr double joinedTickPx = 1.8;
constexpr double radiusPx = 14.;
constexpr double startRadiusPx = 9.;
constexpr double startDotPx = 2.8;
constexpr double freeRadiusPx = 9.;
constexpr double joinedRadiusPx = 11.0;
constexpr double warningRadiusPx = 14.;
constexpr double warningStrokePx = 1.8;

enum class EndpointRole { Start, Free, Joined };

inline bool isCaptureColor(uint32_t color){
    return color==blue||color==bondStroke;
}

inline uint32_t fillFor(uint32_t color,bool labelled=false){
    if(color==blue)return fill;
    if(color==bondStroke)return bondFill;
    return (color&0xFFFFFF00u)|(labelled?0x66u:0x80u);
}

inline void appendCirclePoints(render::Primitive& marker,core::Vec2 center,double radius,int segments=48){
    for(int i=0;i<segments;++i){
        const double angle=i*6.283185307179586/segments;
        marker.points.push_back(center+core::Vec2(std::cos(angle),std::sin(angle))*radius);
    }
}

inline render::Primitive baseMarker(const core::ViewTransform& view,uint32_t color=blue){
    render::Primitive marker;
    marker.kind=render::PrimKind::Polygon;
    marker.layer=render::LayerId(900);
    marker.z=100;
    marker.style.stroke=render::Paint(color,true);
    marker.style.strokeWidth=view.deviceRadiusToDocument(color==bondStroke?bondStrokePx:strokePx);
    marker.style.fill=render::Paint(fillFor(color,false),true);
    return marker;
}

inline void roundedFrame(render::Primitive& marker,core::Vec2 center,core::Vec2 axis,
                         double w,double h,double corner,int arcSteps=10){
    using core::Vec2;
    const Vec2 normal(-axis.y,axis.x);
    corner=std::max(0.,std::min(corner,std::min(w,h)));
    const Vec2 corners[]={{w-corner,h-corner},{-w+corner,h-corner},
                          {-w+corner,-h+corner},{w-corner,-h+corner}};
    const size_t begin=marker.points.size();
    for(int i=0;i<4;++i)for(int j=0;j<=arcSteps;++j){
        const double angle=(i+double(j)/arcSteps)*1.5707963267948966;
        const auto v=corners[i]+Vec2(std::cos(angle),std::sin(angle))*corner;
        const auto pt=center+axis*v.x+normal*v.y;
        if(marker.points.size()>begin&&core::lengthSq(pt-marker.points.back())<1e-12)continue;
        marker.points.push_back(pt);
    }
    if(marker.points.size()>begin+1&&core::lengthSq(marker.points.back()-marker.points[begin])<1e-12)
        marker.points.pop_back();
}

inline render::Primitive siteMarker(const core::ViewTransform& view,core::Vec2 center,
                                    const core::Box* glyphs=nullptr,uint32_t color=blue){
    using core::Vec2;
    auto marker=baseMarker(view,color);
    const double px=view.deviceRadiusToDocument(1.);
    const double radius=radiusPx*px;
    if(glyphs){
        center=(glyphs->min+glyphs->max)*.5;
        const double halfW=glyphs->width()*.5;
        const double halfH=glyphs->height()*.5;
        const double minHalf=11.0*px;
        const double padY=6.2*px;
        const double h=std::max(minHalf,halfH+padY);
        const double inset=h-std::sqrt(std::max(0.,h*h-halfH*halfH));
        const double w=std::max(minHalf,halfW+std::max(7.5*px,padY+inset));
        roundedFrame(marker,center,Vec2(1,0),w,h,std::min(w,h));
        marker.style.fill.rgba=fillFor(color,true);
    }else{
        appendCirclePoints(marker,center,radius,48);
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

inline render::Primitive warningMarker(const core::Document& doc,const core::ViewTransform& view,
                                       core::ObjectId atom,core::Vec2 center){
    using core::Vec2;
    render::Primitive marker;
    marker.kind=render::PrimKind::Polygon;
    marker.layer=render::LayerId(900);
    marker.z=100;
    marker.style.stroke=render::Paint(blue,true);
    marker.style.strokeWidth=view.deviceRadiusToDocument(warningStrokePx);
    marker.style.fill.enabled=false;
    const double px=view.deviceRadiusToDocument(1.);
    const double radius=warningRadiusPx*px;
    const auto& boxes=arrows::mechanismVisualBoxes(doc);
    const auto it=boxes.find(atom);
    if(it!=boxes.end()&&it->second.hasBody){
        auto label=arrows::mechanismLabelEnvelope(it->second);
        center=(label.min+label.max)*.5;
        const double w=std::max(radius,label.width()*.5+4*px);
        const double h=std::max(radius,label.height()*.5+4*px);
        roundedFrame(marker,center,Vec2(1,0),w,h,5*px,6);
    }else{
        appendCirclePoints(marker,center,radius,48);
    }
    return marker;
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
    auto marker=baseMarker(view,bondStroke);
    const double span=length(end-begin);
    if(span<1e-8||ink.empty()||ink.width()<1e-8)return marker;
    const double px=view.deviceRadiusToDocument(1.);
    const auto axis=(end-begin)*(1./span);
    const Vec2 normal(-axis.y,axis.x);
    const auto center=begin+axis*((ink.min.x+ink.max.x)*.5)+normal*((ink.min.y+ink.max.y)*.5);
    const double w=ink.width()*.40;
    const double h=std::max(6*px,ink.height()*.5+4*px);
    roundedFrame(marker,center,axis,w,h,std::min(4.0*px,std::min(w,h)));
    return marker;
}

template<class Scene>
inline void appendBondEndpoint(Scene& scene,const core::ViewTransform& view,
                               core::Vec2 center,EndpointRole role){
    using core::Vec2;
    const double px=view.deviceRadiusToDocument(1.);
    render::Primitive ring;
    ring.kind=render::PrimKind::Polygon;
    ring.layer=render::LayerId(900);
    ring.z=100;
    const double radius=(role==EndpointRole::Start?startRadiusPx:
                         role==EndpointRole::Free?freeRadiusPx:joinedRadiusPx)*px;
    const double stroke=(role==EndpointRole::Start?strokePx:
                         role==EndpointRole::Free?freeStrokePx:joinedStrokePx)*px;
    const uint32_t edgeColor=role==EndpointRole::Start?blue:
                             role==EndpointRole::Free?freeEndpointStroke:joinedStroke;
    const uint32_t washColor=role==EndpointRole::Start?fill:
                             role==EndpointRole::Free?freeEndpointFill:joinedFill;
    ring.style.stroke=render::Paint(edgeColor,true);
    ring.style.strokeWidth=stroke;
    ring.style.fill=render::Paint(washColor,true);
    appendCirclePoints(ring,center,radius,40);
    ring.bounds=render::geom::computeBounds(ring,stroke);
    scene.add(ring);

    if(role==EndpointRole::Start){
        render::Primitive dot;
        dot.kind=render::PrimKind::Polygon;
        dot.layer=render::LayerId(900);
        dot.z=101;
        dot.style.stroke.enabled=false;
        dot.style.fill=render::Paint(blue,true);
        appendCirclePoints(dot,center,startDotPx*px,24);
        dot.bounds=render::geom::computeBounds(dot,.6);
        scene.add(dot);
    }else if(role==EndpointRole::Joined){
        const double inner=radius*.45;
        const double outer=radius*.88;
        const Vec2 dirs[]={{1,0},{-1,0},{0,1},{0,-1}};
        for(auto dir:dirs){
            render::Primitive tick;
            tick.kind=render::PrimKind::Segment;
            tick.layer=render::LayerId(900);
            tick.z=101;
            tick.style.fill.enabled=false;
            tick.style.stroke=render::Paint(joinedStroke,true);
            tick.style.strokeWidth=joinedTickPx*px;
            tick.points={center+dir*inner,center+dir*outer};
            tick.bounds=render::geom::computeBounds(tick,tick.style.strokeWidth);
            scene.add(tick);
        }
    }
}
} }
