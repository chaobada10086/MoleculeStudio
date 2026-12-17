#pragma once
// During ordinary hover only the highlight moves. Restore its old pixels from
// the last clean D3D frame; full paints still own edits, view changes and tools.
bool App::paintCaptureMove(){
#ifdef MOLECULE_STUDIO_DX11
    const auto& tool=s.entries[s.activeIndex];
    if(!dx11Renderer||!gl||!dc||down||pan||!pointerOverCanvas||textEditor.active||
       (tool.owner!="T05"&&tool.command.find("chooseBondTool_")!=0)||
       crosshairs||cadCursorMode()!=0||splitter||!s.ghost.items().empty()||
       !inspectionMarks.empty()||electronMarkerSelected()||rotationHot||
       perspectiveTool||attachedProtonPreview||viewportZoomPending||liveSizing||
       GetUpdateRect(canvas,nullptr,FALSE))return false;
    TableControls controls;
    if(tableControlLayout(&controls))return false;
    if(!hoverFrame||hoverFrame!=dx11Renderer->presentedFrame()||hoverSerial!=s.serial||hoverView!=s.viewSerial){
        const auto before=dx11Renderer->presentedFrame();
        render(false);
        if(before==dx11Renderer->presentedFrame())return false;
        hoverFrame=dx11Renderer->presentedFrame();hoverSerial=s.serial;hoverView=s.viewSerial;
        SetRectEmpty(&previousMarker);
    }
    const auto v=s.view();
    const int saved=SaveDC(dc);
    if(!saved)return false;
    if(rulers)IntersectClipRect(dc,24,24,s.renderView.widthPx,s.renderView.heightPx);
    if(firstSheetPreview){
        auto page=studioio::Page::get(s.doc);
        auto tl=v.toDevice(Vec2(page.x,page.y)),br=v.toDevice(Vec2(page.x+page.width,page.y+page.height));
        IntersectClipRect(dc,int(std::floor(tl.x)),int(std::floor(tl.y)),int(std::ceil(br.x)),int(std::ceil(br.y)));
    }
    if(s.renderView.clipEnabled){
        auto a=s.renderView.clipMin,b=s.renderView.clipMax;
        IntersectClipRect(dc,int(std::floor(std::min(a.x,b.x))),int(std::floor(std::min(a.y,b.y))),
                          int(std::ceil(std::max(a.x,b.x))),int(std::ceil(std::max(a.y,b.y))));
    }
    bool ok=IsRectEmpty(&previousMarker)||dx11Renderer->presentRegion(dc,previousMarker);
    SetRectEmpty(&previousMarker);
    const auto spot=s.input.hotspot();
    if(ok&&spot.valid()){
        const auto marker=s.captureMarker(spot.object);
        std::vector<PointF> points;
        Box bounds;
        for(auto vertex:marker.points){
            auto p=v.toDevice(vertex);
            if(points.empty())bounds=Box(p,p);else bounds.add(p);
            points.emplace_back(float(p.x),float(p.y));
        }
        if(points.size()>=3){
            Graphics g(dc);g.SetSmoothingMode(SmoothingModeAntiAlias);
            auto color=[](uint32_t rgba){return Color(BYTE(rgba),BYTE(rgba>>24),BYTE(rgba>>16),BYTE(rgba>>8));};
            SolidBrush fill(color(marker.style.fill.rgba));
            Pen edge(color(marker.style.stroke.rgba),REAL(marker.style.strokeWidth/v.docPerDevice()));
            edge.SetLineJoin(LineJoinRound);
            const INT count=int(points.size());
            ok=g.FillPolygon(&fill,points.data(),count)==Ok&&g.DrawPolygon(&edge,points.data(),count)==Ok;
            const int pad=int(std::ceil(edge.GetWidth()*.5))+2;
            RECT rect={LONG(std::floor(bounds.min.x))-pad,LONG(std::floor(bounds.min.y))-pad,
                       LONG(std::ceil(bounds.max.x))+pad,LONG(std::ceil(bounds.max.y))+pad};
            RECT client;GetClientRect(canvas,&client);IntersectRect(&previousMarker,&rect,&client);
        }
    }
    RestoreDC(dc,saved);
    if(!ok)hoverFrame=0;
    return ok;
#else
    return false;
#endif
}