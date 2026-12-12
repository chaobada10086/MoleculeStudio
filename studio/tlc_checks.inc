if(GetFileAttributesW(W(dir+"/tlc-check").c_str())!=INVALID_FILE_ATTRIBUTES){
    using namespace r62::experimental;
    s.dirty=false;execute(Button("","新建","","@new"));
    auto savedPrefs=studio_tlc::preferences();auto& prefs=studio_tlc::preferences();prefs=studio_tlc::Preferences();prefs.lanes=4;prefs.spots=2;prefs.diameter=5;
    s.graphicsColor=0x000000FFu;s.graphicsWidth=1.19;s.activateCommand("chooseTLCPlateTool");
    s.gesture(PointerPhase::Down,Vec2(-70,-100),0);s.gesture(PointerPhase::Move,Vec2(70,100),0);
    bool previewBackground=false;auto preview=s.overlay();for(const auto& p:preview.scene().primitives())if(p.style.fill.enabled&&p.bounds.max.x-p.bounds.min.x>100&&p.bounds.max.y-p.bounds.min.y>100){require(p.style.fill.rgba==0xFFFFFFFFu,"TLC drag preview background remains white with black pen");previewBackground=true;}require(previewBackground,"TLC preview has visible board");
    s.gesture(PointerPhase::Up,Vec2(70,100),0);require(s.doc.symbols().size()==1,"one native TLC board");ObjectId plate=ObjectId(s.doc.symbols().size()-1);PlateFigure figure;PlateFrame frame;
    require(readFigureAndFrame(s.doc,plate,&figure,&frame,0).ok()&&figure.lanes.size()==4&&figure.spots.size()==8,"tool creates configured lanes and spots");
    auto checkPaint=[&](Session& session,uint32_t background){bool bg=false,dot=false;for(const auto& p:session.scene.primitives())if(isFigureObject(session.doc,p.source)&&p.style.fill.enabled){double w=p.bounds.max.x-p.bounds.min.x,h=p.bounds.max.y-p.bounds.min.y;if(w>100&&h>100){require(p.style.fill.rgba==background,"plate fill independent of current pen color");bg=true;}else if(p.z==16&&w>4&&w<8&&h>4&&h<8){require(p.style.fill.rgba==0x303030FFu,"spot retains separate dark fill");dot=true;}}require(bg&&dot,"plate background and round spots both visible");};
    checkPaint(s,0xFFFFFFFFu);s.selected.clear();s.activateCommand("chooseSelectionTool_Marquee");switchTab(1);ribbonCompact=false;ribbonVisible=true;layout();s.fit();screenshot(dir+"/tlc-visible.png");
    // Reproduce the user's old light gray plate carrying a black pen override.
    figure.plateFillRGBA=0xF2F2F2FFu;require(writeFigure(s.doc,plate,figure).ok(),"legacy gray fixture");s.refresh();checkPaint(s,0xF2F2F2FFu);
    s.doc.extensions(figureRef(plate)).set("studio.color.override",std::to_string(0x1B756DFFu));s.refresh();checkPaint(s,0xF2F2F2FFu);
    auto original=s.doc.digest();auto changed=prefs;changed.lanes=6;changed.spots=3;auto firstSpot=figure.spots.front();auto candidate=studio_tlc::configure(figure,frame,changed);candidate.spots.front().tailLengthV=.12;candidate.spots.front().tailOpacity=.42;
    require(candidate.spots.size()==18&&candidate.lanes.size()==6&&candidate.spots[0].id==firstSpot.id&&candidate.spots[0].v==firstSpot.v,"count change keeps surviving spot identities and heights");
    require(s.submit(Command("薄层板点样设置",kInvalidateStructure|kInvalidateGeometry,[plate,candidate](CommandContext& c){auto e=writeFigure(c.document,plate,candidate);return e.ok()?CommandResult::success():CommandResult::fail(e.code,e.message);}),"点样").ok(),"apply counts");auto after=s.doc.digest();require(s.undo().ok()&&s.doc.digest()==original,"count edit single undo");require(s.undo(true).ok()&&s.doc.digest()==after,"count edit exact redo");
    auto reduced=changed;reduced.lanes=2;reduced.spots=1;auto smaller=studio_tlc::configure(candidate,frame,reduced);require(smaller.lanes.size()==2&&smaller.spots.size()==2&&validateFigure(smaller).ok(),"decreasing counts leaves valid references");
    auto display=changed;display.guides=true;auto shown=studio_tlc::configure(candidate,frame,display,false);require(shown.spots.size()==candidate.spots.size()&&shown.spots[1].u==candidate.spots[1].u&&shown.spots[1].v==candidate.spots[1].v,"display-only edits preserve spot positions");
    bool visibleTail=false;for(const auto& primitive:s.scene.primitives())if(primitive.source==figureRef(plate)&&primitive.z==15&&primitive.style.fill.enabled&&(primitive.style.fill.rgba&255u)>40u)visibleTail=true;require(visibleTail,"tail has visible canvas geometry in active renderer");
    require(cdxbinary::objectTag("tlcplate")==0x801d&&cdxbinary::objectTag("tlclane")==0x801e&&cdxbinary::objectTag("tlcspot")==0x801f,"native ChemDraw TLC binary object tags");
    {std::string bytes,decoded,why;require(cdxbinary::fromXml("<CDXML><page id='1'><tlcplate id='2' ShowOrigin='no' ShowSolventFront='no' ShowBorders='yes'/></page></CDXML>",bytes,why)&&cdxbinary::toXml(bytes,decoded,why),"native TLC flags roundtrip");tinyxml2::XMLDocument tree;tree.Parse(decoded.c_str());auto plate=tree.RootElement()->FirstChildElement("page")->FirstChildElement("tlcplate");require(std::string(plate->Attribute("ShowOrigin"))=="no"&&std::string(plate->Attribute("ShowSolventFront"))=="no"&&std::string(plate->Attribute("ShowBorders"))=="yes","native presence-only flags preserve false values");}
    // Lane guides must never control ChemDraw's outer TLC border.
    for(bool guides:{false,true}){auto checkFigure=candidate;checkFigure.showLaneBorders=guides;require(writeFigure(s.doc,plate,checkFigure).ok(),"set lane guide fixture");s.refresh();std::string xml;require(studioio::exportXml(s.doc,&xml).ok(),"export TLC border fixture");tinyxml2::XMLDocument tree;tree.Parse(xml.c_str());auto node=tree.RootElement()->FirstChildElement("page")->FirstChildElement("tlcplate");require(node&&node->Attribute("ShowBorders")&&std::string(node->Attribute("ShowBorders"))=="yes","native outer border enabled independently of lane guides");std::string bytes,decoded,why;require(cdxbinary::fromXml(xml,bytes,why)&&cdxbinary::toXml(bytes,decoded,why)&&decoded.find("ShowBorders=\"yes\"")!=std::string::npos,"CDX retains outer TLC border");std::ofstream(dir+(guides?"/tlc-guides-on.cdxml":"/tlc-guides-off.cdxml"))<<xml;std::ofstream(dir+(guides?"/tlc-guides-on.cdx":"/tlc-guides-off.cdx"),std::ios::binary).write(bytes.data(),bytes.size());}
    require(writeFigure(s.doc,plate,candidate).ok(),"restore TLC fixture");s.refresh();
    s.selected.clear();auto saved=s.save(dir+"/tlc.r62doc",false);require(saved.ok(),saved.message.c_str());saved=s.save(dir+"/tlc.cdxml",true);require(saved.ok(),saved.message.c_str());
    {std::ifstream file(dir+"/tlc.cdxml",std::ios::binary);std::string xml((std::istreambuf_iterator<char>(file)),std::istreambuf_iterator<char>());require(xml.find("<tlcplate")!=std::string::npos&&xml.find("<tlclane")!=std::string::npos&&xml.find("<tlcspot")!=std::string::npos&&xml.find(" Tail=")!=std::string::npos,"CDXML uses native ChemDraw TLC objects and tail");}
    for(const char* suffix:{"r62doc","cdxml"}){Session reopened;require(reopened.open(dir+"/tlc."+suffix).ok(),"TLC reopen");require(reopened.doc.symbols().size()==1,"saved TLC remains one editable board");PlateFigure actual;PlateFrame position;require(readFigureAndFrame(reopened.doc,0,&actual,&position,0).ok()&&actual.spots.size()==18&&actual.lanes.size()==6,"counts survive reopen");require((std::string(suffix)=="cdxml"||core::length(position.centre-frame.centre)<1e-8)&&core::length(position.axisU-frame.axisU)<1e-8&&core::length(position.axisV-frame.axisV)<1e-8,"frame survives reopen");require(actual.spots[0].id==candidate.spots[0].id&&actual.spots[0].v==candidate.spots[0].v&&actual.spots[0].tailLengthV==candidate.spots[0].tailLengthV&&actual.spots[0].tailOpacity==candidate.spots[0].tailOpacity,"saved spot identity, position and tail");checkPaint(reopened,0xF2F2F2FFu);}
    {Session direct;require(direct.open(dir+"/tlc.cdxml").ok(),"direct edit fixture");direct.activateCommand("chooseSelectionTool_Marquee");PlateFigure board;PlateFrame bounds;require(readFigureAndFrame(direct.doc,0,&board,&bounds,0).ok(),"direct edit board");auto originalSpot=board.spots.front();auto from=bounds.pointAt(originalSpot.u,originalSpot.v);auto to=bounds.pointAt(board.lanes[2].u+.05,originalSpot.v-.12);
     require(direct.gesture(PointerPhase::Down,from).ok()&&direct.gesture(PointerPhase::Move,to).ok(),"preview spot drag");auto ghost=direct.overlay();bool snapped=false;for(const auto& item:ghost.scene().primitives())if(std::abs((item.bounds.min.x+item.bounds.max.x)*.5-bounds.pointAt(board.lanes[2].u,0).x)<1e-6)snapped=true;require(snapped,"drag preview snaps to column");require(direct.gesture(PointerPhase::Up,to).ok(),"commit spot drag");require(readFigure(direct.doc,0,&board,0).ok(),"read dragged board");auto moved=findSpot(board,originalSpot.id);require(moved&&moved->laneId==board.lanes[2].id&&std::abs(moved->u-board.lanes[2].u)<1e-8&&std::abs(moved->v-(originalSpot.v-.12))<.001&&board.spots.size()==18,"direct spot drag moves only one spot");require(direct.undo().ok(),"spot move undo");
     require(direct.gesture(PointerPhase::Down,from,core::kModControl).ok()&&direct.gesture(PointerPhase::Move,to,core::kModControl).ok()&&direct.gesture(PointerPhase::Up,to,core::kModControl).ok(),"Ctrl drag spot");require(readFigure(direct.doc,0,&board,0).ok()&&board.spots.size()==19&&findSpot(board,originalSpot.id)&&findSpot(board,originalSpot.id)->v==originalSpot.v,"Ctrl drag copies without moving original");}
    if(GetFileAttributesW(W(dir+"/tlc-chemdraw-roundtrip.cdxml").c_str())!=INVALID_FILE_ATTRIBUTES){Session chemDraw;auto opened=chemDraw.open(dir+"/tlc-chemdraw-roundtrip.cdxml");require(opened.ok(),"ChemDraw resaved TLC reopens in Studio");PlateFigure roundtrip;PlateFrame nativeFrame;require(readFigureAndFrame(chemDraw.doc,0,&roundtrip,&nativeFrame,0).ok()&&roundtrip.lanes.size()==6&&roundtrip.spots.size()==18,"ChemDraw resaved TLC remains editable with all lanes and spots");}
    // A click adds a spot to the nearest sample column, including when guides
    // are hidden. It must never accidentally place a second board.
    auto point=frame.pointAt(candidate.lanes[1].u+.03,.95);s.activateCommand("chooseTLCPlateTool");s.gesture(PointerPhase::Down,point,0);s.gesture(PointerPhase::Up,point,0);PlateFigure clicked;require(readFigure(s.doc,plate,&clicked,0).ok()&&clicked.spots.size()==19&&clicked.spots.back().laneId==candidate.lanes[1].id&&std::abs(clicked.spots.back().u-candidate.lanes[1].u)<1e-8&&std::abs(studio_tlc::rf(clicked,clicked.spots.back()))<1e-8&&s.doc.symbols().size()==1,"single click adds assigned spot inside existing board");
    require(std::abs(clicked.spots.back().radiusU*frame.halfWidth()-clicked.spots.back().radiusV*frame.halfHeight())<1e-8,"click-added spots stay round on a rectangular board");
    // Use the real Windows click sequence: the first UP must not deposit ink
    // before DBLCLK opens the detail editor.
    {auto prior=studio_tlc::preferences();studio_tlc::preferences()=studio_tlc::Preferences();
     auto defaults=studio_tlc::create(frame);require(defaults.lanes.size()==3&&defaults.spots.size()==3,"default TLC has three spots in three sample lanes");studio_tlc::preferences()=prior;}
    {s.selected.clear();s.fit();s.activateCommand("chooseTLCPlateTool");
     auto click=frame.pointAt(candidate.lanes[1].u,.4);auto pixel=s.view().toDevice(click);auto packed=MAKELPARAM(int(std::lround(pixel.x)),int(std::lround(pixel.y)));
     auto before=s.doc.digest();auto history=s.history.cursor();size_t count=clicked.spots.size();
     SendMessageW(canvas,WM_LBUTTONDOWN,MK_LBUTTON,packed);SendMessageW(canvas,WM_LBUTTONUP,0,packed);
     require(tlcClickPending&&s.doc.digest()==before&&s.history.cursor()==history,"first click defers TLC deposit without document or undo edits");
     SetPropW(h,L"tlc.double.count",(HANDLE)count);
     SetTimer(h,9184,30,[](HWND owner,UINT,UINT_PTR timer,DWORD){
        HWND popup=GetWindow(owner,GW_ENABLEDPOPUP);if(popup==owner||!GetDlgItem(popup,220))return;
        KillTimer(owner,timer);auto dialog=reinterpret_cast<TlcDialog*>(GetWindowLongPtrW(popup,DWLP_USER));
        size_t expected=(size_t)GetPropW(owner,L"tlc.double.count");SetPropW(owner,L"tlc.double.result",(HANDLE)(dialog&&dialog->figure.spots.size()==expected?1:2));
        PostMessageW(popup,WM_COMMAND,IDCANCEL,0);
     });
     SendMessageW(canvas,WM_LBUTTONDBLCLK,MK_LBUTTON,packed);SendMessageW(canvas,WM_LBUTTONUP,0,packed);
     require((size_t)RemovePropW(h,L"tlc.double.result")==1&&!tlcClickPending&&s.doc.digest()==before&&s.history.cursor()==history,"double click opens unchanged board without extra spot");RemovePropW(h,L"tlc.double.count");
     SendMessageW(canvas,WM_TIMER,19,0);require(s.doc.digest()==before,"cancelled double-click timer cannot add later");
     SendMessageW(canvas,WM_LBUTTONDOWN,MK_LBUTTON,packed);SendMessageW(canvas,WM_LBUTTONUP,0,packed);SendMessageW(canvas,WM_TIMER,19,0);
     PlateFigure single;require(readFigure(s.doc,plate,&single,0).ok()&&single.spots.size()==count+1&&!tlcClickPending&&s.history.cursor()==history+1,"single click still adds exactly one spot after double-click interval");
     require(s.undo().ok()&&s.doc.digest()==before,"delayed single spot is one undo step");
    }
    #include "tlc_independent_checks.inc"
    #include "tlc_persistence_checks.inc"
    {
        auto gfx=makeExpandedTools(false);
        std::string tlcIconId;
        for(const auto& gr:gfx)for(const auto& item:gr.items)if(item.cmd=="chooseTLCPlateTool")tlcIconId=item.icon;
        require(tlcIconId=="tlcPlate","TLC ribbon button uses dedicated tlcPlate icon");
        auto renderIcon=[&](const std::string& id){
            Bitmap bmp(32,32,PixelFormat32bppARGB);
            Graphics g(&bmp);g.SetPageUnit(UnitPixel);g.Clear(Color(0,0,0,0));g.SetSmoothingMode(SmoothingModeAntiAlias);
            icon(g,id,RectF(2.f,2.f,28.f,28.f),Color(255,20,30,40));
            std::vector<uint32_t> px;px.reserve(32*32);int ink=0;
            for(int y=0;y<32;++y)for(int x=0;x<32;++x){Color c;bmp.GetPixel(x,y,&c);px.push_back(c.GetValue());if(c.GetA()>40)++ink;}
            require(ink>=20,"rendered icon has visible geometry");
            return px;
        };
        require(renderIcon("tlcPlate")!=renderIcon("table"),"dedicated TLC icon is distinct from table icon");
    }
    s.activateCommand("chooseSelectionTool_Marquee");s.selected.clear();s.fit();screenshot(dir+"/tlc-adjusted.png");s.dirty=false;studio_tlc::preferences()=savedPrefs;
    std::ofstream(dir+"/tlc-checks.json")<<"{\"white_drag_preview\":true,\"legacy_gray_background\":true,\"independent_spot_color\":true,\"adjustable_counts\":true,\"dialog_controls\":true,\"undo_redo\":true,\"native_and_cdxml_roundtrip\":true,\"click_add_spot\":true,\"double_click_no_extra_spot\":true,\"deferred_click_single_undo\":true,\"default_three_spots\":true}";
}
