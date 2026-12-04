#pragma once
void App::curveNodesCheck(const std::string& dir){
    auto require=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    s.dirty=false;execute(Button("","","","@new"));
    auto view=s.view();view.center=Vec2(110,85);view.scale=2;view.dpiScale=1.5;s.setView(view);
    auto mouse=[&](UINT msg,Vec2 point){auto pixel=s.view().toDevice(point);
        SendMessageW(canvas,msg,msg==WM_LBUTTONUP?0:MK_LBUTTON,MAKELPARAM(lround(pixel.x),lround(pixel.y)));};
    auto click=[&](Vec2 point){mouse(WM_LBUTTONDOWN,point);mouse(WM_LBUTTONUP,point);};
    auto twice=[&](Vec2 point){click(point);mouse(WM_LBUTTONDBLCLK,point);mouse(WM_LBUTTONUP,point);};
    auto key=[&](UINT key){SendMessageW(canvas,WM_KEYDOWN,key,0);SendMessageW(canvas,WM_KEYUP,key,0);};
    auto capture=[&](const char* file){invalidate();UpdateWindow(canvas);screenshot(dir+file);};
    auto quadratic=[](Vec2 a,Vec2 c,Vec2 b,double t){double u=1-t;return a*(u*u)+c*(2*t*u)+b*(t*t);};
    const std::vector<Vec2> initial={{20,100},{50,40},{90,100},{130,160},{170,100}};
    ObjectId id;const auto& style=*arrows::curveStyleByCommand("curveStyle_Plain");
    require(arrows::addCurve(s.doc,initial,{0,1,0,1,0},false,style,1,&id).ok(),"make native curve");s.refresh();
    const auto path=[&](){return *s.doc.paths().alive(id);};
    s.activateCommand("chooseSelectionTool_Marquee");twice(initial[2]);
    require(curveNodes()&&curveNodes()->selected(s),"double-click enters editor from selection");
    click(initial[2]);auto current=s.overlay();int round=0,square=0;
    for(const auto& p:current.scene().primitives()){round+=p.kind==render::PrimKind::Ellipse;square+=p.kind==render::PrimKind::Rect;}
    require(round==2&&square==3,"only two neighboring handles and three anchors shown");capture("/curve-nodes.png");
    auto history=s.history.cursor();auto before=s.doc.digest();
    mouse(WM_LBUTTONDOWN,initial[1]);mouse(WM_MOUSEMOVE,{55,22});
    require(s.doc.digest()==before&&curveNodes()->dragging(),"live drag is transient");
    const auto& live=canvasScene();bool geometryChanged=false;
    for(size_t i=0;i<s.scene.size();++i)if(s.scene.primitives()[i].source==ObjectRef(ObjectKind::Path,id))
        geometryChanged|=live.primitives()[i+2].points!=s.gpuScene.primitives()[i+2].points;
    require(geometryChanged,"GPU submission contains updated curve");capture("/curve-drag.png");
    auto inkNear=[&](const char* file,Vec2 at){
        Bitmap image(W(dir+file).c_str());auto pos=s.view().toDevice(at);
        int cx=int(lround(16*scale+pos.x)),cy=int(lround(top+pos.y)),ink=0;
        for(int y=cy-4;y<=cy+4;++y)for(int x=cx-4;x<=cx+4;++x){Color c;image.GetPixel(x,y,&c);
            if(c.GetRed()<130&&c.GetGreen()<130&&c.GetBlue()<130)++ink;}
        return ink;
    };
    auto peak=quadratic(initial[0],Vec2(55,22),initial[2],.5);
    require(inkNear("/curve-drag.png",peak)>0&&inkNear("/curve-nodes.png",peak)==0,"new black curve is visible during drag");
    key(VK_ESCAPE);mouse(WM_LBUTTONUP,{55,22});
    require(curveNodes()&&s.doc.digest()==before&&s.history.cursor()==history,"Escape cancels only drag");
    click(initial[2]);mouse(WM_LBUTTONDOWN,initial[2]);mouse(WM_MOUSEMOVE,{100,82});mouse(WM_LBUTTONUP,{100,82});
    require(path().points[2]==Vec2(100,82)&&path().points[1]==Vec2(60,22)&&path().points[3]==Vec2(140,142),"anchor carries local handles");
    require(s.history.cursor()==history+1&&s.undo().ok()&&path().points==initial,"drag undo in one step");
    Vec2 at=quadratic(initial[0],initial[1],initial[2],.5);twice(at);
    auto split=path();require(split.points.size()==7&&split.pointKind==std::vector<uint8_t>({0,1,0,1,0,1,0}),"double-click splits quadratic");
    double tSplit=(split.points[1].x-initial[0].x)/(initial[1].x-initial[0].x);
    for(int i=0;i<=20;++i){double t=i/20.;Vec2 actual=t<tSplit?quadratic(split.points[0],split.points[1],split.points[2],t/tSplit):
        quadratic(split.points[2],split.points[3],split.points[4],(t-tSplit)/(1-tSplit));
        require(length(actual-quadratic(initial[0],initial[1],initial[2],t))<1e-7,"exact subdivision");}
    key(VK_DELETE);auto merged=path();require(merged.points.size()==5&&length(merged.points[1]-initial[1])<1e-6,"Delete merges split spans");
    require(s.undo().ok()&&path().points==split.points,"undo insertion removal");
    require(s.save(dir+"/native-curves.r62doc").ok(),"save native curve edits");
    Session native;require(native.open(dir+"/native-curves.r62doc").ok(),"reopen native curves");
    require(native.doc.paths().alive(id)->pointKind==split.pointKind&&native.doc.paths().alive(id)->points==split.points,"native nodes persist exactly");
    {auto v=s.view();v.scale=.7;s.setView(v);click(initial.back());require(curveNodes()->selected(s),"pick curve at low zoom");s.setView(view);}
    click({210,165});require(!curveNodes()->selected(s)&&path().points==split.points,"blank click never appends");
    key(VK_RETURN);require(!curveNodes(),"Enter exits");
    auto traceFile=dir+"/traced-input.cdxml";std::ofstream(traceFile)<<R"(<CDXML><page><curve id="3" CurveType="129" Closed="yes" MoleculeStudioPath="30 60 60 15 120 60 130 115 40 125 30 60" MoleculeStudioPathKinds="010000" CurvePoints="30 60" MoleculeStudioFill="632108031" LineWidth="1"/></page></CDXML>)";
    require(s.open(traceFile).ok(),"open native traced contour");auto traced=s.doc.paths().records().front();s.selected={ObjectRef(ObjectKind::Path,traced.id)};
    execute(Button("","","","choosePenTool_EditCurve"));require(curveNodes()&&curveNodes()->selected(s),"ribbon edits preselected traced path");
    click(traced.points[0]);mouse(WM_LBUTTONDOWN,traced.points[0]);mouse(WM_MOUSEMOVE,traced.points[0]+Vec2(-8,3));mouse(WM_LBUTTONUP,traced.points[0]+Vec2(-8,3));
    auto updated=*s.doc.paths().alive(traced.id);require(updated.points[0]!=traced.points[0]&&updated.points.front()==updated.points.back()&&updated.fillRGBA==traced.fillRGBA,"trace keeps closed seam and fill");
    require(s.save(dir+"/traced-edit.cdxml",true).ok(),"save edited trace");Session reopen;require(reopen.open(dir+"/traced-edit.cdxml").ok(),"read edited trace");
    auto saved=reopen.doc.paths().records().front();
    require(saved.points.size()==updated.points.size()&&saved.pointKind==updated.pointKind&&saved.closed==updated.closed&&saved.fillRGBA==updated.fillRGBA,"trace topology and fill round trip");
    const Vec2 pageOrigin=saved.points.front()-updated.points.front();
    for(size_t i=0;i<saved.points.size();++i)require(length(saved.points[i]-updated.points[i]-pageOrigin)<1e-6,"trace geometry round trip in page coordinates");
    key(VK_ESCAPE);s.activateCommand("choosePenTool_DrawCurve");auto size=s.doc.paths().size();
    mouse(WM_LBUTTONDOWN,{150,50});mouse(WM_MOUSEMOVE,{160,37});mouse(WM_LBUTTONUP,{185,50});
    require(!curveNodes()&&s.doc.paths().size()>size,"draw-curve gesture still creates a stroke");
    s.activateCommand("chooseArrowTool_Large_Solid");size=s.doc.arrows().size();
    mouse(WM_LBUTTONDOWN,{170,115});mouse(WM_MOUSEMOVE,{190,116});mouse(WM_LBUTTONUP,{205,118});
    require(!curveNodes()&&s.doc.arrows().size()>size,"arrow drawing still independent");
    {std::string file=dir+"/imported-curve.cdxml";std::ofstream(file)<<R"(<CDXML><page><curve id="55" BoundingBox="10 20 100 80" CurvePoints="10 20 10 20 35 20 70 80 100 80 100 80"/></page></CDXML>)";
        require(s.open(file).ok(),"open preserved external spline");auto foreign=s.doc.paths().records().front();s.setView(view);
        s.activateCommand("choosePenTool_EditCurve");auto original=s.doc.digest();click(foreign.points.front());
        require(curveNodes()->unsupported()&&!curveNodes()->selected(s)&&s.doc.digest()==original,"foreign graphic receives read-only feedback");}
    std::ofstream(dir+"/curve-nodes.txt")<<"Native window: double-click, local handles, drag preview/cancel/commit, exact insertion, deletion/undo, blank click, exit, traced CDXML round trip and independent drawing passed.";
}
