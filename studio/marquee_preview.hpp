#ifndef STUDIO_MARQUEE_PREVIEW_HPP
#define STUDIO_MARQUEE_PREVIEW_HPP
// Freeze the document pixels during selection. No hit tests, chemical analysis,
// primitive hashing or GPU readback is needed for subsequent pointer frames.
bool App::prepareBackdrop(MarqueeBackdrop& frame,int w,int h){
    if(!gl||!canvas||w<=0||h<=0)return false;
    if(!frame.valid||frame.width!=w||frame.height!=h||frame.serial!=s.serial||frame.viewSerial!=s.viewSerial){
        if(!frame.allocate(dc,w,h))return false;
        // Render directly into the clean backing store. Never show the bare
        // document between the previous and next selection previews.
        auto preview=std::move(s.ghost);s.ghost.clear();marqueeBuilding=true;
        render(false,frame.memory);
        marqueeBuilding=false;s.ghost=std::move(preview);
        frame.valid=true;
        frame.width=w;frame.height=h;frame.serial=s.serial;frame.viewSerial=s.viewSerial;
    }
    return true;
}
void App::invalidateMarquee(Vec2 next){
    const auto& path=s.selectionDragPoints();
    // Both the dotted rectangle and directional selection are bounded by their
    // endpoints. A lasso or crosshair can touch pixels outside that envelope.
    if(s.entries[s.activeIndex].command!="chooseSelectionTool_Marquee"||path.empty()||crosshairs||!marqueeBackdrop.valid||
       marqueeBackdrop.serial!=s.serial||marqueeBackdrop.viewSerial!=s.viewSerial){
        InvalidateRect(canvas,nullptr,FALSE);return;
    }
    // Include both rectangles. Windows unions outstanding moves until paint,
    // so a shrinking box or a direction reversal cannot leave a tinted trail.
    const auto view=s.view();
    const auto a=view.toDevice(path.front()),b=view.toDevice(path.back());
    const int pad=3+MulDiv(2,GetDpiForWindow(canvas),96);
    RECT dirty={LONG(std::floor(std::min({a.x,b.x,next.x})))-pad,
                LONG(std::floor(std::min({a.y,b.y,next.y})))-pad,
                LONG(std::ceil(std::max({a.x,b.x,next.x})))+pad,
                LONG(std::ceil(std::max({a.y,b.y,next.y})))+pad};
    InvalidateRect(canvas,&dirty,FALSE);
}
bool App::renderMarquee(HDC target){
    RECT client;GetClientRect(canvas,&client);int w=client.right,h=client.bottom;
    auto& frame=marqueeBackdrop;
    bool rebuild=!frame.valid||frame.width!=w||frame.height!=h||frame.serial!=s.serial||frame.viewSerial!=s.viewSerial;
    if(!prepareBackdrop(frame,w,h))return false;
    if(rebuild)++marqueeBackgroundBuilds;
    RECT dirty=client,clip;
    int kind=GetClipBox(target,&clip);
    if(kind==NULLREGION)return true;
    if(kind!=ERROR&&!IntersectRect(&dirty,&client,&clip))return true;
    const int x=dirty.left,y=dirty.top,cx=dirty.right-x,cy=dirty.bottom-y;
    if(!marqueeComposite.allocate(target,w,h))return false;
    HDC surface=marqueeComposite.memory;
    if(!BitBlt(surface,x,y,cx,cy,frame.memory,x,y,SRCCOPY))return false;
    if(crosshairs)canvasGuides(surface);
    const auto& points=s.selectionDragPoints();
    if(points.size()>1&&s.directionalMarquee()){
        const auto a=s.view().toDevice(points.front()),b=s.view().toDevice(points.back());
        const bool crossing=b.x<a.x;
        const Color color=crossing?Color(0,150,74):Color(23,106,230);
        Graphics g(surface);
        RectF rect(float(std::min(a.x,b.x)),float(std::min(a.y,b.y)),float(std::abs(a.x-b.x)),float(std::abs(a.y-b.y)));
        SolidBrush shade(Color(32,color.GetR(),color.GetG(),color.GetB()));
        Pen outline(color,std::max(1.f,1.5f*GetDpiForWindow(canvas)/96.f));
        g.FillRectangle(&shade,rect);
        if(crossing){
            // Keep dash phase fixed relative to the press point on each side.
            outline.SetDashStyle(DashStyleDash);
            const float x0=float(a.x),y0=float(a.y),x1=float(b.x),y1=float(b.y);
            g.DrawLine(&outline,x0,y0,x1,y0);g.DrawLine(&outline,x0,y1,x1,y1);
            g.DrawLine(&outline,x0,y0,x0,y1);g.DrawLine(&outline,x1,y0,x1,y1);
        }else g.DrawRectangle(&outline,rect);
    }else if(points.size()>1){
        HPEN pen=CreatePen(PS_DOT,1,RGB(70,140,205));auto oldPen=SelectObject(surface,pen);auto oldBrush=SelectObject(surface,GetStockObject(HOLLOW_BRUSH));int oldMode=SetBkMode(surface,TRANSPARENT);
        if(s.entries[s.activeIndex].command.find("Lasso")!=std::string::npos){
            std::vector<POINT> device;device.reserve(points.size()+1);for(auto p:points){auto d=s.view().toDevice(p);device.push_back(POINT{LONG(std::lround(d.x)),LONG(std::lround(d.y))});}device.push_back(device.front());Polyline(surface,device.data(),int(device.size()));
        }else{
            auto a=s.view().toDevice(points.front()),b=s.view().toDevice(points.back());
            Rectangle(surface,int(std::lround(std::min(a.x,b.x))),int(std::lround(std::min(a.y,b.y))),int(std::lround(std::max(a.x,b.x))),int(std::lround(std::max(a.y,b.y))));
        }
        SetBkMode(surface,oldMode);SelectObject(surface,oldBrush);SelectObject(surface,oldPen);DeleteObject(pen);
    }
    // GDI+ has finished drawing. Only the completed frame reaches the canvas.
    if(!BitBlt(target,x,y,cx,cy,surface,x,y,SRCCOPY))return false;
    ++marqueeFastFrames;return true;
}
#endif
