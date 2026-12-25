#pragma once
#include "mechanism_visual_anchors.hpp"
namespace r62 { namespace studio_capture {
constexpr uint32_t blue = 0x003FCAFFu;
constexpr uint32_t fill = 0x095DEB50u;
constexpr uint32_t bondStroke = 0xC74200FFu;
constexpr uint32_t bondFill = 0xFF741552u;
constexpr uint32_t freeEndpointStroke = 0x0050D6FFu;
constexpr uint32_t freeEndpointFill = 0x0C69ED4Fu;
constexpr uint32_t joinedStroke = 0x007345FFu;
constexpr uint32_t joinedFill = 0x00AF6550u;
constexpr double strokePx = 3.5;
constexpr double bondStrokePx = 3.2;
constexpr double freeStrokePx = 3.;
constexpr double joinedStrokePx = 3.5;
constexpr double joinedTickPx = 3.;
constexpr double radiusPx = 20.;
constexpr double startRadiusPx = 13.;
constexpr double startDotPx = 4.;
constexpr double freeRadiusPx = 13.;
constexpr double joinedRadiusPx = 18.;
constexpr double warningRadiusPx = 14.;
constexpr double warningStrokePx = 1.8;
constexpr double refBondDocDefault = 14.4;
constexpr double refBondPx = 80.;
constexpr double minScale = 0.25;

enum class EndpointRole { Start, Free, Joined };

inline double zoomScale(const core::ViewTransform& view,double bondDoc=refBondDocDefault){
    const double dpd=view.docPerDevice();
    if(dpd<=1e-12)return 1.;
    const double bond=bondDoc>1e-6?bondDoc:refBondDocDefault;
    const double bondPx=bond/dpd;
    return std::max(minScale,bondPx/refBondPx);
}

inline double scaledStrokePx(double baseStrokePx,double s){
    return std::max(1.2,baseStrokePx*s);
}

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

inline render::Primitive baseMarker(const core::ViewTransform& view,uint32_t color=blue,double bondDoc=refBondDocDefault){
    render::Primitive marker;
    marker.kind=render::PrimKind::Polygon;
    marker.layer=render::LayerId(900);
    marker.z=100;
    const double s=zoomScale(view,bondDoc);
    marker.style.stroke=render::Paint(color,true);
    marker.style.strokeWidth=view.deviceRadiusToDocument(scaledStrokePx(color==bondStroke?bondStrokePx:strokePx,s));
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
                                    const core::Box* glyphs=nullptr,uint32_t color=blue,
                                    double bondDoc=refBondDocDefault){
    using core::Vec2;
    const double s=zoomScale(view,bondDoc);
    auto marker=baseMarker(view,color,bondDoc);
    const double px=view.deviceRadiusToDocument(1.);
    const double radius=radiusPx*s*px;
    if(glyphs){
        center=(glyphs->min+glyphs->max)*.5;
        const double halfW=glyphs->width()*.5;
        const double halfH=glyphs->height()*.5;
        const double h=std::max(15.*s*px,halfH+10.*s*px);
        const double w=std::max(18.*s*px,halfW+13.*s*px);
        roundedFrame(marker,center,Vec2(1,0),w,h,9.*s*px);
        marker.style.fill.rgba=color==blue?0x145CE83Au:fillFor(color,true);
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
        return siteMarker(view,center,&label,blue,doc.defaultBondLength());
    }
    return siteMarker(view,center,nullptr,blue,doc.defaultBondLength());
}

inline render::Primitive warningMarker(const core::Document& doc,const core::ViewTransform& view,
                                       core::ObjectId atom,core::Vec2 center){
    using core::Vec2;
    const double s=zoomScale(view,doc.defaultBondLength());
    render::Primitive marker;
    marker.kind=render::PrimKind::Polygon;
    marker.layer=render::LayerId(900);
    marker.z=100;
    marker.style.stroke=render::Paint(blue,true);
    marker.style.strokeWidth=view.deviceRadiusToDocument(std::max(1.0,warningStrokePx*s));
    marker.style.fill.enabled=false;
    const double px=view.deviceRadiusToDocument(1.);
    const double radius=warningRadiusPx*s*px;
    const auto& boxes=arrows::mechanismVisualBoxes(doc);
    const auto it=boxes.find(atom);
    if(it!=boxes.end()&&it->second.hasBody){
        auto label=arrows::mechanismLabelEnvelope(it->second);
        center=(label.min+label.max)*.5;
        const double w=std::max(radius,label.width()*.5+4.*s*px);
        const double h=std::max(radius,label.height()*.5+4.*s*px);
        roundedFrame(marker,center,Vec2(1,0),w,h,5.*s*px,6);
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

inline render::Primitive bondMarker(const core::ViewTransform& view,core::Vec2 begin,core::Vec2 end,const core::Box& ink,
                                    double bondDoc=refBondDocDefault){
    using namespace core;
    const double s=zoomScale(view,bondDoc);
    auto marker=baseMarker(view,bondStroke,bondDoc);
    const double span=length(end-begin);
    if(span<1e-8||ink.empty()||ink.width()<1e-8)return marker;
    const double px=view.deviceRadiusToDocument(1.);
    const auto axis=(end-begin)*(1./span);
    const Vec2 normal(-axis.y,axis.x);
    const auto center=begin+axis*((ink.min.x+ink.max.x)*.5)+normal*((ink.min.y+ink.max.y)*.5);
    const double h=std::max(10.*s*px,ink.height()*.5+8.*s*px);
    const double w=std::max(h+2.*s*px,ink.width()*.5+3.*s*px);
    roundedFrame(marker,center,axis,w,h,std::min(w,h));
    return marker;
}

template<class Scene>
inline void appendBondEndpoint(Scene& scene,const core::ViewTransform& view,
                               core::Vec2 center,EndpointRole role,double bondDoc=refBondDocDefault){
    using core::Vec2;
    const double s=zoomScale(view,bondDoc);
    const double px=view.deviceRadiusToDocument(1.);
    render::Primitive ring;
    ring.kind=render::PrimKind::Polygon;
    ring.layer=render::LayerId(900);
    ring.z=100;
    const double radius=(role==EndpointRole::Start?startRadiusPx:
                         role==EndpointRole::Free?freeRadiusPx:joinedRadiusPx)*s*px;
    const double stroke=scaledStrokePx(role==EndpointRole::Start?strokePx:
                         role==EndpointRole::Free?freeStrokePx:joinedStrokePx,s)*px;
    const uint32_t edgeColor=role==EndpointRole::Start?blue:
                             role==EndpointRole::Free?freeEndpointStroke:joinedStroke;
    const uint32_t washColor=role==EndpointRole::Start?fill:
                             role==EndpointRole::Free?freeEndpointFill:joinedFill;
    ring.style.stroke=render::Paint(edgeColor,true);
    ring.style.strokeWidth=stroke;
    ring.style.fill=render::Paint(washColor,true);
    if(role==EndpointRole::Free)roundedFrame(ring,center,Vec2(.70710678,.70710678),radius*.82,radius*.82,2.*s*px);else appendCirclePoints(ring,center,radius,40);
    ring.bounds=render::geom::computeBounds(ring,stroke);
    scene.add(ring);

    if(role==EndpointRole::Start){
        render::Primitive dot;
        dot.kind=render::PrimKind::Polygon;
        dot.layer=render::LayerId(900);
        dot.z=101;
        dot.style.stroke.enabled=false;
        dot.style.fill=render::Paint(blue,true);
        appendCirclePoints(dot,center,std::max(1.5,startDotPx*s)*px,24);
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
            tick.style.strokeWidth=scaledStrokePx(joinedTickPx,s)*px;
            tick.points={center+dir*inner,center+dir*outer};
            tick.bounds=render::geom::computeBounds(tick,tick.style.strokeWidth);
            scene.add(tick);
        }
    }
}
} }
