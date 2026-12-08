#pragma once
static void exchangeDrawingCheck(const std::string& dir){
    auto require=[](bool value,const std::string& message){if(!value)throw std::runtime_error(message);};
    auto atom=[](Session& s,Vec2 p,int element){ObjectId id;s.doc.addAtom(p,element,&id);return id;};
    for(int element:{6,35}){
        Session s;auto left=atom(s,{-80,0},6),middle=atom(s,{0,0},6),end=atom(s,{80,0},element);
        s.doc.addBond(left,middle,nullptr);s.doc.addBond(middle,end,nullptr);s.refresh();
        auto before=s.doc.digest();s.activateCommand("chooseEdittingTool_Eraser");
        s.gesture(PointerPhase::Down,{40,0});require(s.gesture(PointerPhase::Up,{40,0}).ok(),"erase");
        require(s.doc.stats().aliveAtoms==2&&!s.doc.atoms().alive(end)&&s.doc.stats().aliveBonds==1,"orphaned endpoint");
        require(s.undo().ok()&&s.doc.digest()==before,"eraser undo");
    }
    for(auto direction:{Vec2(45,-31),Vec2(45,31)}){
        Session s;auto left=atom(s,{-30,0},6),end=atom(s,{0,0},6);s.doc.addBond(left,end,nullptr);s.refresh();
        s.activateCommand("chooseRingTool_Benzene");auto before=s.doc.digest();
        s.gesture(PointerPhase::Down,Vec2());s.gesture(PointerPhase::Move,direction);
        require(before==s.doc.digest()&&!s.ghost.empty(),"ring preview before release");
        require(s.gesture(PointerPhase::Up,direction).ok()&&s.doc.stats().aliveAtoms==7,"single vertex attachment");
        Vec2 center;for(auto& a:s.doc.atoms().records())if(a.isAlive()&&a.id!=left)center=center+a.position;
        require(dot(center,direction)>.99*length(center)*length(direction),"ring drag direction");
    }
    Session s;auto r=atom(s,{-100,0},6);atom(s,{0,-50},8);atom(s,{100,0},8);
    auto arrow=arrows::resolvePreset(1,Vec2(-30,0),Vec2(30,0),.6);ObjectId arrowId;
    require(arrows::addArrow(s.doc,arrow,.6,&arrowId).ok(),"arrow");s.refresh();s.selected=s.all();
    auto rows=reactionRows(s);std::stable_sort(rows.begin(),rows.end(),[](const yieldcalc::Row& a,const yieldcalc::Row& b){return a.role<b.role;});
    require(rows.size()==3&&rows[0].role==0&&rows[1].role==1&&rows[2].role==2,"reaction roles");
    s.selected={{ObjectKind::Atom,r}};auto svg=selectionSvg(s);
    require(svg.find("<path")!=std::string::npos,"SVG atom glyph");std::ofstream(dir+"/selection.svg")<<svg;
    s.selected=s.all();auto table=insertChargeTable(s,rows,2);
    auto cell=[&](Session& session,ObjectId t,int row,int col){std::string value;graphics::cellText(session.doc,t,row,col,&value,nullptr);return value;};
    auto change=[&](Session& session,ObjectId t,int row,int col,const std::string& value){
        return session.submit(Command("edit",kInvalidateGeometry,[&](CommandContext& ctx){
            auto e=graphics::setCellText(ctx.document,t,row,col,value,10);
            return e.ok()?CommandResult::success():CommandResult::fail(e.code,e.message);
        }),"edit");};
    require(cell(s,table,1,1)=="CH4"&&cell(s,table,3,4)=="2","initial charge table");
    require(change(s,table,3,3,"3").ok()&&cell(s,table,3,4)=="6","linked amount");
    require(s.undo().ok()&&cell(s,table,3,4)=="2","table undo");
    for(bool xml:{false,true}){
        std::string path=dir+(xml?"/reaction.cdxml":"/reaction.molstudio");
        require(s.save(path,xml).ok(),"save table");Session opened;require(opened.open(path).ok(),"open table");
        ObjectId id=kInvalidObjectId;for(auto& t:opened.doc.tables().records())if(t.isAlive())id=t.id;
        require(id!=kInvalidObjectId,"restored table missing");
        auto update=change(opened,id,1,4,"5");
        require(update.ok()&&cell(opened,id,3,4)=="5"&&cell(opened,id,1,1)=="CH4",
            "restored charge links "+path+" "+update.message+" amount="+cell(opened,id,3,4)+" formula="+cell(opened,id,1,1));
    }
    std::ofstream(dir+"/passed.txt")<<"eraser, ring preview and commit, SVG, reaction roles, table editing, undo, native/CDXML round trip";
}
static void gesturePreviewCheck(App& app,const std::string& dir){
    auto& s=app.s;
    auto require=[](bool ok,const char* why){if(!ok)throw std::runtime_error(why);};
    s.cancel();s.doc=Document();s.history.clear();s.selected.clear();s.input.bindDocument(s.doc.id());
    std::vector<ObjectRef> fragment;
    for(int row=0;row<20;++row){
        ObjectId previous=kInvalidObjectId;
        for(int j=0;j<12;++j){
            Vec2 at((row%4)*150+j*11,(row/4)*40+(j%2)*7);
            ObjectId atom;s.doc.addAtom(at,j==11?8:6,&atom);
            if(!row)fragment.emplace_back(ObjectKind::Atom,atom);
            if(j){ObjectId bond;s.doc.addBond(previous,atom,&bond);if(!row)fragment.emplace_back(ObjectKind::Bond,bond);}
            previous=atom;
        }
    }
    s.refresh();auto view=s.view();view.center=Vec2(210,60);view.scale=1.2;s.setView(view);
    auto before=s.doc.digest();std::ofstream log(dir+"/gesture-preview.txt");
    log<<"renderer "<<app.gl->name()<<"  atoms 240  samples 40  messages_per_sample 12\n";
    auto send=[&](UINT msg,Vec2 pixel){SendMessageW(app.canvas,msg,msg==WM_LBUTTONUP?0:MK_LBUTTON,MAKELPARAM(int(pixel.x),int(pixel.y)));};
    auto sweep=[&](const char* name,Vec2 center){
        std::vector<double> frames,inputs;
        for(int frame=0;frame<43;++frame){
            auto start=app.now();
            for(int i=0;i<12;++i){
                double rad=(frame*12+i)*.037;
                send(WM_MOUSEMOVE,center+Vec2(72*std::cos(rad),72*std::sin(rad)));
            }
            auto handled=app.now();
            UpdateWindow(app.canvas);
            if(frame>=3){inputs.push_back(handled-start);frames.push_back(app.now()-start);}
        }
        std::sort(frames.begin(),frames.end());std::sort(inputs.begin(),inputs.end());
        log<<name<<" frame_p50_ms "<<frames[19]<<" frame_p95_ms "<<frames[37]<<" input_p95_ms "<<inputs[37]<<std::endl;
        require(s.doc.digest()==before,"preview must leave drawing unchanged");
#ifdef MOLECULE_STUDIO_DX11
        if(app.dx11Renderer&&!app.transformDragging){
            const int w=int(s.renderView.widthPx),h=int(s.renderView.heightPx);
            std::vector<uint8_t> preview,reference;render::RenderStats stats;
            require(app.gl->readPixels(0,0,w,h,&preview).ok(),"read drag preview");
            auto overlay=s.overlay();app.appendElectronMarkerSelection(overlay);app.appendProjectionCapture(overlay);
            app.appendArrowHandleCapture(overlay);app.appendInspectionMarks(overlay);
            require(app.gl->draw(s.gpuScene,&overlay.scene(),s.renderView,&stats).ok()&&
                    app.gl->readPixels(0,0,w,h,&reference).ok()&&preview.size()==reference.size(),"read full insertion frame");
            // Changing the viewport origin can round an MSAA edge to the adjacent sample.
            // Compare every pixel, allowing this only on a handful of existing edges.
            size_t differences=0,offEdge=0;int peak=0;
            for(size_t p=0;p<preview.size();p+=4){
                int delta=0;
                for(int c=0;c<4;++c)delta=std::max(delta,std::abs(int(preview[p+c])-int(reference[p+c])));
                if(!delta)continue;
                ++differences;peak=std::max(peak,delta);
                int x=int((p/4)%w),y=int(p/4/w);bool edge=false;
                for(int ny=std::max(0,y-1);ny<=std::min(h-1,y+1);++ny)
                    for(int nx=std::max(0,x-1);nx<=std::min(w-1,x+1);++nx)
                        for(int c=0;c<3;++c)if(reference[(size_t(ny)*w+nx)*4+c]!=reference[p+c])edge=true;
                if(!edge)++offEdge;
            }
            log<<name<<" reference_different_pixels "<<differences<<" off_edge "<<offEdge<<" max_channel_delta "<<peak<<std::endl;
            require(differences<=6&&offEdge==0&&peak<=64,"partial insertion frame matches full redraw");
        }
#endif
    };
    s.activateCommand("chooseSelectionTool_Marquee");s.selected=fragment;
    auto handles=app.selectionHandlePoints();require(handles.size()==9,"rotate handle");
    auto center=view.toDevice((handles[0]+handles[7])*.5);
    send(WM_LBUTTONDOWN,view.toDevice(handles[8]));require(app.transformDragging,"press rotation handle");
    sweep("selection_rotation",center);
#ifdef MOLECULE_STUDIO_DX11
    if(app.dx11Renderer&&app.rotationGpuEligible){
        const int w=int(s.renderView.widthPx),h=int(s.renderView.heightPx);
        std::vector<uint8_t> gpu,cpu;render::RenderStats stats;
        require(app.dx11Renderer->rotationPreviewApplied()&&app.gl->readPixels(0,0,w,h,&gpu).ok(),"small selection uses GPU rotation");
        require(app.gl->draw(app.selectionTransformScene(),nullptr,s.renderView,&stats).ok()&&app.gl->readPixels(0,0,w,h,&cpu).ok(),"reference rotation");
        size_t changed=0;for(size_t i=0;i<cpu.size();++i)if(std::abs(int(cpu[i])-int(gpu[i]))>16)++changed;
        log<<"rotation_reference_different_channels "<<changed<<std::endl;
        require(changed<400,"rotated fragment and stationary neighbors match the reference");
    }
#endif
    Vec2 release=center+Vec2(70,18);
    Vec2 from=app.transformPress-app.transformPivot;
    Vec2 to=view.toDocument(Vec2(int(release.x),int(release.y)))-app.transformPivot;
    auto expected=selection::Affine2::rotation(app.transformPivot,
        (std::atan2(from.y,from.x)-std::atan2(to.y,to.x))*180/3.141592653589793);
    auto first=fragment.front().id;Vec2 finalPosition=expected.apply(s.doc.atoms().alive(first)->position);
    send(WM_LBUTTONUP,release);
    require(length(s.doc.atoms().alive(first)->position-finalPosition)<1e-5,"rotation commits the release position");
    require(!app.transformDragging&&s.doc.digest()!=before&&s.undo().ok()&&s.doc.digest()==before,"rotation release and single undo");
    s.selected.clear();Vec2 anchor=view.toDevice(Vec2(30,65));
    s.activateCommand("chooseRingTool_Benzene");send(WM_LBUTTONDOWN,anchor);
    sweep("benzene_insertion",anchor);require(!s.ghost.empty(),"ring preview visible");
    send(WM_LBUTTONUP,anchor+Vec2(-60,-16));require(s.undo().ok()&&s.doc.digest()==before,"ring release and single undo");
    s.activateCommand("chooseSelectionTool_Marquee");app.bioSource=readBioTemplate(27);app.bioIndex=27;app.bioPlacing=true;
    send(WM_LBUTTONDOWN,anchor);sweep("ATP_insertion",anchor);require(app.placementPreview&&!s.ghost.empty(),"ATP preview visible");
    SendMessageW(app.canvas,WM_KEYDOWN,VK_ESCAPE,0);UpdateWindow(app.canvas);
    require(!app.placementPreview&&s.ghost.empty()&&s.doc.digest()==before,"template cancel clears its last frame");
    ObjectId label;s.doc.addText({450,260},12,"Name",&label);
    namelink::setLink(s.doc,label,fragment,namelink::structureDigestText(s.doc,fragment));s.refresh();
    require(s.staleCaptionBounds().empty(),"fresh caption has no warning");
    app.splitter=true;app.render();auto bitmap=app.overviewDrawing.get();
    auto moved=view;moved.center=moved.center+Vec2(10,30);s.setView(moved);app.render();
    require(bitmap&&app.overviewDrawing.get()==bitmap,"panning reuses the overview drawing");
    s.doc.setElement(fragment.front().id,7);s.refresh();app.render();
    require(app.overviewSerial==s.serial&&app.overviewDrawing.get()!=bitmap,"edit refreshes overview");
    const auto& captions=s.staleCaptionBounds();require(captions.count(label)==1,"edited structure invalidates caption cache");
    auto box=captions.at(label);require(app.staleNameAt((box.min+box.max)*.5)==label&&
        app.staleNameAt(Vec2(200,100))==kInvalidObjectId,"hover uses actual caption ink bounds");
    app.splitter=false;

}
static void templateDragCheck(App& app,const std::string& dir){
    if(std::getenv("MOLECULE_STUDIO_GESTURE_PREVIEW_CHECK")){gesturePreviewCheck(app,dir);return;}
    auto require=[](bool ok,const char* why){if(!ok)throw std::runtime_error(why);};
    auto& s=app.s;app.testing=true;
    auto send=[&](UINT msg,int x,int y){
        studio_i18n::sendMessage(app.canvas,msg,msg==WM_LBUTTONUP?0:MK_LBUTTON,MAKELPARAM(x,y));
    };
    app.ringPlacing=true;auto before=s.doc.digest();
    send(WM_LBUTTONDOWN,180,130);send(WM_MOUSEMOVE,180,215);
    require(s.doc.digest()==before&&app.placementPreview&&!s.ghost.empty(),"library ring drag preview");
    send(WM_LBUTTONUP,180,215);
    require(!app.placementPreview&&!app.ringPlacing&&s.doc.stats().aliveBonds>0,"release places library ring");
    require(s.undo().ok()&&s.doc.digest()==before,"one undo removes rotated ring");
    app.bioSource=readBioTemplate(27);app.bioIndex=27;app.bioPlacing=true;
    send(WM_LBUTTONDOWN,180,130);send(WM_MOUSEMOVE,210,220);
    require(s.doc.digest()==before&&app.placementPreview&&!s.ghost.empty(),"ATP drag preview");
    studio_i18n::sendMessage(app.canvas,WM_KEYDOWN,VK_ESCAPE,0);
    require(!app.placementPreview&&!app.bioPlacing&&s.doc.digest()==before,"cancel template placement");
    std::ofstream(dir+"/drag-passed.txt")<<"ring and ATP, mouse down, move, release, undo, Escape";
}
