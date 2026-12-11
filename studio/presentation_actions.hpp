#pragma once
#include "presentation_catalog.hpp"
void App::shapeMenu(){
    RibbonPopupGuard popupGuard(this);
    HMENU menu=CreatePopupMenu();std::map<std::string,HMENU> categories;
    const auto& shapes=presentationCatalog();
    for(size_t i=0;i<shapes.size();++i){const auto& item=shapes[i];if(!categories.count(item.category)){auto sub=CreatePopupMenu();categories[item.category]=sub;studio_i18n::appendMenu(menu,MF_POPUP,UINT_PTR(sub),W(item.category).c_str());}studio_i18n::appendMenu(categories[item.category],MF_OWNERDRAW,100+i,(LPCWSTR)UINT_PTR(10000+i));}
    POINT pt;GetCursorPos(&pt);int chosen=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_NONOTIFY,pt.x,pt.y,0,h,nullptr);DestroyMenu(menu);
    if(chosen>=100&&chosen<int(100+shapes.size()))insertAutoShape(chosen-100);
}
bool App::drawShapeItem(DRAWITEMSTRUCT* item){
    if(!item||item->CtlType!=ODT_MENU||item->itemData<10000||item->itemData>=10000+presentationCatalog().size())return false;
    const auto& shape=presentationCatalog()[item->itemData-10000];Graphics g(item->hDC);g.SetSmoothingMode(SmoothingModeAntiAlias);g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);g.TranslateTransform(float(item->rcItem.left),float(item->rcItem.top));g.ScaleTransform(scale,scale);
    float w=(item->rcItem.right-item->rcItem.left)/scale,height=(item->rcItem.bottom-item->rcItem.top)/scale;SolidBrush bg(item->itemState&ODS_SELECTED?Color(255,225,239,232):white);g.FillRectangle(&bg,0.f,0.f,w,height);
    std::vector<PointF> points;for(auto p:shape.points)points.push_back(PointF(12+float(p.x)*35,6+float(p.y)*(height-12)));SolidBrush fill(Color(255,220,239,233));Pen stroke(teal,1.2f);g.FillPolygon(&fill,points.data(),int(points.size()));g.DrawPolygon(&stroke,points.data(),int(points.size()));txt(g,shape.title,RectF(62,0,w-68,height),11);return true;
}
void App::insertAutoShape(size_t index){
    if(index>=presentationCatalog().size())return;
    s.cancel();
    s.activateCommand("chooseSelectionTool_Marquee");
    s.ghost.clear();
    patternShape=int(index);patternPlacing=true;patternDragging=false;patternPreviewPending=false;
    status="插入图案 · 在画布上拖出大小（单击使用默认大小），Esc 取消";
    if(canvas)SetCursor(LoadCursorW(0,MAKEINTRESOURCEW(32515)));
    invalidate();
}
void App::updatePatternPreview(){
    patternPreviewPending=false;
    if(!patternPlacing||patternShape<0||patternShape>=int(presentationCatalog().size()))return;
    s.ghost.clear();
    double width=std::abs(patternEnd.x-patternStart.x),height=std::abs(patternEnd.y-patternStart.y);
    if(width<=0.0||height<=0.0)return;
    Vec2 origin(std::min(patternStart.x,patternEnd.x),std::min(patternStart.y,patternEnd.y));
    const auto& shape=presentationCatalog()[size_t(patternShape)];
    PreviewItem preview;preview.primitive=PreviewPrimitive::Polygon;preview.fillEnabled=shapeFillEnabled&&(shapeFill&255u);preview.fillRGBA=shapeFill;
    for(auto point:shape.points)preview.points.push_back(origin+Vec2(point.x*width,point.y*height));
    preview.style.width=s.graphicsWidth>0?s.graphicsWidth:s.doc.defaultLineWidth();
    preview.style.colorRGBA=s.graphicsColor;
    s.ghost.add(preview);
}
void App::finishPatternPlacement(Vec2 end){
    if(!patternPlacing)return;
    patternEnd=end;int index=patternShape;patternPlacing=false;patternDragging=false;patternPreviewPending=false;patternShape=-1;
    if(GetCapture()==canvas)ReleaseCapture();
    s.ghost.clear();
    if(index<0||index>=int(presentationCatalog().size())){invalidate();return;}
    double width=std::abs(patternEnd.x-patternStart.x),height=std::abs(patternEnd.y-patternStart.y);
    double minimum=s.view().deviceRadiusToDocument(6);
    Vec2 origin;
    if(width<minimum||height<minimum){width=96;height=64;origin=patternStart-Vec2(width/2,height/2);}
    else origin=Vec2(std::min(patternStart.x,patternEnd.x),std::min(patternStart.y,patternEnd.y));
    const auto& shape=presentationCatalog()[size_t(index)];
    PathRecord path;path.closed=true;path.fillEnabled=shapeFillEnabled&&(shapeFill&255u);path.fillRGBA=shapeFill;path.style.colorRGBA=s.graphicsColor;path.style.width=s.graphicsWidth>0?s.graphicsWidth:s.doc.defaultLineWidth();
    for(auto point:shape.points)path.points.push_back(origin+Vec2(point.x*width,point.y*height));
    auto created=std::make_shared<ObjectId>(kInvalidObjectId);
    auto result=s.submit(Command("插入图案",kInvalidateGeometry|kInvalidateAppearance,[path,created](CommandContext& c){auto e=c.document.addPath(path,created.get());return e.ok()?CommandResult::success():CommandResult::fail(e.code,e.message);}),"插入图案");
    if(result.ok()){s.activateCommand("chooseSelectionTool_Marquee");s.selected={ObjectRef(ObjectKind::Path,*created)};s.refresh();status="图案已插入 · 可拖动角点调整大小，或用选择工具移动、缩放和旋转";}else error(result);
    updateCanvasCursor();invalidate();
}
void App::cancelPatternPlacement(){
    if(!patternPlacing)return;
    patternPlacing=patternDragging=patternPreviewPending=false;patternShape=-1;s.ghost.clear();
    if(GetCapture()==canvas)ReleaseCapture();
    status="已取消插入图案";updateCanvasCursor();invalidate();
}
void App::shapeFillMenu(){
    RibbonPopupGuard popupGuard(this);
    studio_ui::ColorPickerOptions opts;
    opts.owner=h;
    opts.title=L"图案填充";
    opts.initialColor=shapeFill;
    opts.initialAlpha=uint8_t(shapeFill&255u);
    opts.showNoFill=true;
    opts.noFillActive=!shapeFillEnabled;
    opts.noFillLabel=L"无填充";
    opts.showTransparency=true;
    opts.extraSwatches={
        {0xE6F2EFFFu,L"浅青色"},
        {0xDFEBFAFFu,L"浅蓝色"},
        {0xFFF0DCFFu,L"浅橙色"},
        {0xFFFFFFFFu,L"白色"}
    };
    for(const auto& group:visibleGroups()){
        for(const auto& b:group.items){
            if(b.cmd=="@shapeFill"&&b.r.X>=0){
                POINT tl={int(std::floor(b.r.X*scale)),int(std::floor(b.r.Y*scale))};
                POINT br={int(std::ceil(b.r.GetRight()*scale)),int(std::ceil(b.r.GetBottom()*scale))};
                ClientToScreen(h,&tl);ClientToScreen(h,&br);
                opts.anchorRect={tl.x,tl.y,br.x,br.y};
                opts.hasAnchorRect=true;
                break;
            }
        }
        if(opts.hasAnchorRect)break;
    }
    auto res=studio_ui::pickColor(opts);
    if(res.action==studio_ui::ColorPickerAction::NoFill){
        applyShapeFill(shapeFill,false);
    }else if(res.action==studio_ui::ColorPickerAction::AlphaChanged){
        applyShapeFill((shapeFill&0xffffff00u)|uint32_t(res.alpha),true,true);
    }else if(res.action==studio_ui::ColorPickerAction::ColorSelected){
        applyShapeFill((res.color&0xffffff00u)|(shapeFill&255u),true);
    }
}
void App::applyShapeFill(uint32_t color,bool enabled,bool alphaOnly){
    shapeFill=color;shapeFillEnabled=enabled;
    for(auto& entry:s.entries)
        if(auto tool=dynamic_cast<graphics::PlaceShapeTool*>(entry.tool.get()))tool->setPlacementFill(color,enabled);
    auto refs=studioio::expanded(s.doc,s.selected);
    if(!refs.empty())error(s.submit(Command("图案填充",kInvalidateAppearance,[refs,color,enabled,alphaOnly,end=gradientInk](CommandContext& c){for(auto ref:refs)if(ref.kind==ObjectKind::Path){auto path=c.document.paths().mutableGet(ref.id);if(path && path->closed){
            c.document.noteTouchedPath(ref.id);
            auto& bag=c.document.extensions(ref);bag.erase("studio.gradient");if(end)bag.set("studio.gradient",std::to_string(end));
            path->fillEnabled=enabled&&(color&255u);path->fillRGBA=alphaOnly?(path->fillRGBA&0xffffff00u)|(color&255u):color;
        }}else if(ref.kind==ObjectKind::Arrow && c.document.extensions(ref).find("gfx.shape.params.1")){
            graphics::ShapeParams shape;bool valid=false;
            auto e=graphics::readShape(c.document,ref.id,&shape,&valid);
            if(!e.ok())return CommandResult::fail(e.code,e.message);
            if(!valid||shape.form==graphics::ShapeForm::Line||shape.form==graphics::ShapeForm::Arc)continue;
            auto& bag=c.document.extensions(ref);bag.erase("studio.gradient");if(end)bag.set("studio.gradient",std::to_string(end));
            shape.fillRGBA=alphaOnly?(shape.fillRGBA&0xffffff00u)|(color&255u):color;shape.appearance=enabled&&(color&255u)?graphics::ShapeAppearance::Solid:graphics::ShapeAppearance::Hollow;
            e=graphics::writeShape(c.document,ref.id,shape,c.document.defaultLineWidth());
            if(!e.ok())return CommandResult::fail(e.code,e.message);
        }return CommandResult::success();}),"图案填充"));
    invalidate();
}


