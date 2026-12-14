#ifndef STUDIO_CANVAS_GUIDES_HPP
#define STUDIO_CANVAS_GUIDES_HPP
void App::appendTableDragControls(render::OverlayScene& overlay){
    TableControls c;if(!tableControlLayout(&c))return;
    const auto view=s.view();const double px=view.deviceRadiusToDocument(1);
    auto point=[&](double x,double y){return view.toDocument(Vec2(x,y));};
    auto shape=[&](render::PrimKind kind,std::vector<Vec2> points,bool fill){
        render::Primitive p;p.kind=kind;p.layer=render::LayerId(render::layers::kHighlight);p.z=120;
        p.points=std::move(points);p.style.stroke=render::Paint(0x007e73ff,true);p.style.strokeWidth=px;
        p.style.fill=render::Paint(0xffffffff,fill);p.bounds=render::geom::computeBounds(p,px);overlay.add(p);
    };
    auto button=[&](RectF r,bool plus){
        double x=r.X,y=r.Y,w=r.Width,h=r.Height;
        shape(render::PrimKind::Polygon,{point(x,y),point(x+w,y),point(x+w,y+h),point(x,y+h)},true);
        shape(render::PrimKind::Polyline,{point(x+5,y+h/2),point(x+w-5,y+h/2)},false);
        if(plus)shape(render::PrimKind::Polyline,{point(x+w/2,y+5),point(x+w/2,y+h-5)},false);
    };
    button(c.addRow,true);button(c.delRow,false);button(c.addCol,true);button(c.delCol,false);
    auto label=[&](const char* text,float x,float y){
        render::Primitive p;p.kind=render::PrimKind::Text;p.layer=render::LayerId(render::layers::kHighlight);
        p.z=121;p.text=text;p.textSize=10*px;p.points={point(x,y)};p.style.fill=render::Paint(0x53697eff,true);
        p.bounds=Box(point(x,y-12),point(x+12,y+4));overlay.add(p);
    };
    label("行",c.addRow.X-15,c.addRow.Y+13);label("列",c.addCol.X+4,c.addCol.Y-4);
}
void App::canvasGuides(HDC target){
    drawFlowGrips(target);
    const bool cad=studio_ui::skinColors().style==studio_ui::SkinStyle::Night;
    const auto rulerText=cad?Color(183,202,220):muted;
    if(firstSheetPreview){
        const auto page=studioio::Page::get(s.doc);
        auto view=s.view();
        auto tl=view.toDevice(Vec2(page.x,page.y));
        auto br=view.toDevice(Vec2(page.x+page.width,page.y+page.height));
        int saved=SaveDC(target);
        ExcludeClipRect(target,int(std::floor(tl.x)),int(std::floor(tl.y)),int(std::ceil(br.x)),int(std::ceil(br.y)));
        RECT client;GetClientRect(canvas,&client);
        SetDCBrushColor(target,cad?RGB(33,40,48):s.whiteCanvas?RGB(255,255,255):RGB(238,240,242));
        FillRect(target,&client,(HBRUSH)GetStockObject(DC_BRUSH));RestoreDC(target,saved);
    }
    TableControls tableControls;bool hasTableControls=!tableDragActive&&tableControlLayout(&tableControls);if(!crosshairs&&!rulers&&!splitter&&!hasTableControls)return;Graphics g(target);g.SetSmoothingMode(SmoothingModeAntiAlias);Pen pen(cad?Color(195,156,194,223):Color(170,130,146,157),1);int w=s.renderView.widthPx,height=s.renderView.heightPx;auto v=s.view();if(crosshairs){pen.SetDashStyle(DashStyleDot);g.DrawLine(&pen,0.f,float(pointerPixel.y),float(w),float(pointerPixel.y));g.DrawLine(&pen,float(pointerPixel.x),0.f,float(pointerPixel.x),float(height));pen.SetDashStyle(DashStyleSolid);}if(rulers){SolidBrush bg(cad?Color(45,54,67):Color(255,246,247,248));g.FillRectangle(&bg,0,0,w,22);g.FillRectangle(&bg,0,0,22,height);auto tl=v.toDocument(Vec2()),br=v.toDocument(Vec2(w,height));double step=v.scale<.4?100:v.scale<1?50:10;for(double x=std::floor(tl.x/step)*step;x<=br.x;x+=step){float px=float(v.toDevice(Vec2(x,0)).x);g.DrawLine(&pen,px,17.f,px,22.f);txt(g,std::to_string(int(x)),RectF(px+2,0,45,16),9,rulerText);}for(double y=std::floor(tl.y/step)*step;y<=br.y;y+=step){float py=float(v.toDevice(Vec2(0,y)).y);g.DrawLine(&pen,17.f,py,22.f,py);txt(g,std::to_string(int(y)),RectF(0,py+2,24,16),8,rulerText);}txt(g,"pt",RectF(1,0,19,18),8,rulerText);}
    if(hasTableControls){auto drawControl=[&](const RectF& r,const char* glyph){roundbox(g,r,4,Color(255,255,255,255));Pen edge(Color(255,0,126,115),1);g.DrawRectangle(&edge,r.X,r.Y,r.Width,r.Height);txt(g,glyph,r,18*scale,teal,true,true);};drawControl(tableControls.addRow,"+");drawControl(tableControls.delRow,"−");drawControl(tableControls.addCol,"+");drawControl(tableControls.delCol,"−");txt(g,"行",RectF(tableControls.addRow.X-17,tableControls.addRow.Y,15,18),9,muted,false,true);txt(g,"列",RectF(tableControls.addCol.X,tableControls.addCol.Y-16,18,15),9,muted,false,true);}
    if(splitter){
        auto page=studioio::Page::get(s.doc);
        double width=page.width*page.across,pageHeight=page.height*page.down;
        if(width<=0||pageHeight<=0)return;
        Box extent({page.x,page.y},{page.x+width,page.y+pageHeight});
        float ow=180,oh=float(std::min(300.,180*pageHeight/width));
        float left=float(w)-ow-16,top=34;
        double k=std::min((ow-8)/width,(oh-8)/pageHeight);
        auto point=[&](Vec2 pt){return PointF(float(4+(pt.x-page.x)*k),float(4+(pt.y-page.y)*k));};
        if(!overviewDrawing||overviewDocument!=s.doc.id()||overviewSerial!=s.serial||overviewPage!=extent){
            overviewDrawing.reset(new Bitmap(int(ow)+1,int(std::ceil(oh))+1,PixelFormat32bppPARGB));
            Graphics mini(overviewDrawing.get());mini.Clear(Color(0,0,0,0));mini.SetSmoothingMode(SmoothingModeAntiAlias);
            Pen molecule(ink,.8f);
            for(const auto& primitive:s.scene.primitives()){
                std::vector<Vec2> points;bool closed=false;render::geom::FlattenOptions f;f.tolerance=.5;
                if(!render::geom::flattenPath(primitive,f,&points,&closed)||points.size()<2)continue;
                std::vector<PointF> line;line.reserve(points.size());
                for(auto pt:points)line.push_back(point(pt));
                mini.DrawLines(&molecule,line.data(),INT(line.size()));
            }
            overviewDocument=s.doc.id();overviewSerial=s.serial;overviewPage=extent;
        }
        SolidBrush bg(Color(248,255,255,255));g.FillRectangle(&bg,left,top,ow,oh);
        g.DrawRectangle(&pen,left,top,ow,oh);
        g.DrawImage(overviewDrawing.get(),left,top,float(overviewDrawing->GetWidth()),float(overviewDrawing->GetHeight()));
        auto a=point(v.toDocument(Vec2())),b=point(v.toDocument(Vec2(w,height)));
        Pen viewport(Color(255,122,185,232),1);g.DrawRectangle(&viewport,left+a.X,top+a.Y,b.X-a.X,b.Y-a.Y);
        txt(g,"文档概览 · 点击定位",RectF(left,top+oh+2,ow,20),10,muted);
    }
}
#endif
