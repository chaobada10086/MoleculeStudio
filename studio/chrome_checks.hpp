#pragma once
#include "toolbar_ui_checks.hpp"
void App::chromeCheck(const std::string& dir){
    auto require=[](bool value,const char* message){if(!value)throw std::runtime_error(message);};
    auto checkCaptureFeedback=[&](){
        static_assert(studio_capture::radiusPx>14&&studio_capture::startRadiusPx>9&&studio_capture::freeRadiusPx>9&&studio_capture::joinedRadiusPx>11,"capture must exceed original device-space radii");
        s.cancel();s.doc=Document();drawingSettings.apply(s.doc);s.history.clear();s.selected.clear();
        s.input.bindDocument(s.doc.id());
        ObjectId c1=kInvalidObjectId,c2=kInvalidObjectId,oh=kInvalidObjectId,cc=kInvalidObjectId,co=kInvalidObjectId;
        require(s.doc.addAtom(Vec2(-26,0),6,&c1).ok()&&s.doc.addAtom(Vec2(0,0),6,&c2).ok()&&s.doc.addAtom(Vec2(26,0),8,&oh).ok(),"capture ethanol atoms");
        require(s.doc.addBond(c1,c2,&cc).ok()&&s.doc.addBond(c2,oh,&co).ok(),"capture ethanol bonds");
        s.refresh();s.activateCommand("chooseSelectionTool_Marquee");
        const auto& visualBoxes=arrows::mechanismVisualBoxes(s.doc);
        require(visualBoxes.count(oh)&&visualBoxes.at(oh).hasBody,"OH atom exposes visible glyph envelope");
        const Box ohLabel=arrows::mechanismLabelEnvelope(visualBoxes.at(oh));
        const Vec2 ohCenter=(ohLabel.min+ohLabel.max)*.5;
        require(studio_capture::blue==0x003FCAFFu,"calibrated saturated blue capture stroke");
        require(studio_capture::fill==0x095DEB50u&&(studio_capture::fill&0xFFu)<=0x60u,"moderate pale sky blue capture fill");
        require(studio_capture::bondStroke==0xC74200FFu&&studio_capture::bondStroke!=studio_capture::blue,"whole-bond capture uses distinct orange stroke");
        require(studio_capture::bondFill==0xFF741552u&&(studio_capture::bondFill&0xFFu)<=0x60u,"whole-bond capture uses moderate pale orange fill");
        require(studio_capture::strokePx>=3.&&studio_capture::strokePx<=4.&&
                studio_capture::bondStrokePx>=3.&&studio_capture::bondStrokePx<=4.&&
                studio_capture::freeStrokePx>=3.&&studio_capture::freeStrokePx<=4.&&
                studio_capture::joinedStrokePx>=3.&&studio_capture::joinedStrokePx<=4.,"crisp legible capture outline widths");
        auto polyBounds=[](const render::Primitive& p){
            Box b(Vec2(1,1),Vec2(-1,-1));
            for(auto pt:p.points){if(b.empty())b=Box(pt,pt);else b.add(pt);}
            return b;
        };
        double prevRadiusPx=0.;
        for(double zoom:{.5,1.,2.,3.}){
            auto v=s.view();v.center=Vec2(0,0);v.scale=zoom;s.setView(v);
            const double dpd=v.docPerDevice();
            const double zs=studio_capture::zoomScale(v,s.doc.defaultBondLength());
            const double expectedStroke=studio_capture::scaledStrokePx(studio_capture::strokePx,zs);
            const double expectedBondStroke=studio_capture::scaledStrokePx(studio_capture::bondStrokePx,zs);
            // OH nucleus-label pill capture
            const auto ohMarker=s.captureMarker(ObjectRef(ObjectKind::Atom,oh));
            require(ohMarker.kind==render::PrimKind::Polygon&&ohMarker.points.size()>=24,"OH capture is a smooth rounded polygon");
            require(ohMarker.style.stroke.enabled&&ohMarker.style.stroke.rgba==studio_capture::blue,"OH capture uses shared stroke");
            require(ohMarker.style.fill.enabled&&ohMarker.style.fill.rgba==0x145CE83Au,"OH capture uses pale sky blue fill");
            require(std::abs(ohMarker.style.strokeWidth/dpd-expectedStroke)<1e-4,"OH capture stroke width scales smoothly with zoom");
            const Box ohBox=polyBounds(ohMarker);
            require(ohBox.width()>ohBox.height(),"OH capture is a horizontal pill, not a square");
            require(length((ohBox.min+ohBox.max)*.5-ohCenter)<1e-4,"OH pill centers on glyph envelope");
            require(ohBox.min.x<ohLabel.min.x-12.*zs*dpd&&ohBox.max.x>ohLabel.max.x+12.*zs*dpd&&
                    ohBox.min.y<ohLabel.min.y-9.5*zs*dpd&&ohBox.max.y>ohLabel.max.y+9.5*zs*dpd,"OH pill provides proportional padding");
            double cornerClear=1e100;
            for(auto pt:ohMarker.points)cornerClear=std::min(cornerClear,length(pt-ohBox.min));
            require(std::abs(cornerClear/dpd-9.*zs*(std::sqrt(2.)-1.))<.02,"OH frame maintains proportional corner radius");
            // Unlabeled carbon / endpoint circular capture
            const auto cMarker=s.captureMarker(ObjectRef(ObjectKind::Atom,c1));
            require(cMarker.points.size()==48,"unlabeled carbon capture is a 48-point circle");
            require(cMarker.style.stroke.rgba==studio_capture::blue&&cMarker.style.fill.rgba==studio_capture::fill,"unlabeled carbon uses shared endpoint palette");
            require(std::abs(cMarker.style.strokeWidth/dpd-expectedStroke)<1e-4,"unlabeled carbon stroke scales smoothly with zoom");
            const double expectedRadius=studio_capture::radiusPx*zs;
            require(expectedRadius>=prevRadiusPx-1e-6,"unlabeled carbon radius scales monotonically with zoom");
            prevRadiusPx=expectedRadius;
            for(auto pt:cMarker.points)
                require(std::abs(length(pt-Vec2(-26,0))/dpd-expectedRadius)<1e-3,"unlabeled carbon radius matches dynamic zoom scale");
            // Whole chemical bond capture: distinct orange ribbon sleeve
            const auto bMarker=s.captureMarker(ObjectRef(ObjectKind::Bond,cc));
            require(bMarker.points.size()>=20,"bond capture is a rounded polygon");
            require(bMarker.style.stroke.rgba==studio_capture::bondStroke&&bMarker.style.fill.rgba==studio_capture::bondFill,"bond capture uses distinct orange palette");
            require(std::abs(bMarker.style.strokeWidth/dpd-expectedBondStroke)<1e-4,"bond capture stroke scales smoothly with zoom");
            const Box bBox=polyBounds(bMarker);
            require(bBox.width()>bBox.height()&&length((bBox.min+bBox.max)*.5-Vec2(-13,0))<1e-3,"bond capture aligns cleanly along bond");
            require(bBox.height()<2.*expectedRadius*dpd,"single-bond sleeve is slimmer than endpoint circle");
            const Box ink(Vec2(0,-dpd),Vec2(26,dpd));
            const Box originalExtent=polyBounds(studio_capture::bondMarker(s.view(),Vec2(-26,0),Vec2(0,0),ink,s.doc.defaultBondLength()));
            require(std::abs(originalExtent.width()-std::max(24.*zs*dpd,26.+6.*zs*dpd))<1e-4&&std::abs(originalExtent.height()-20.*zs*dpd)<1e-4,
                    "whole-bond highlight spans the visible stroke with dynamic padding");
        }
        // Drive actual Session::overlay(true) and capture visual snapshots via screenshot().
        auto snapView=s.view();snapView.center=Vec2(0,0);snapView.scale=2.;s.setView(snapView);
        pointerOverCanvas=true;down=false;
        auto hoverWorld=[&](Vec2 world){
            auto px=s.view().toDevice(world);
            SendMessageW(canvas,WM_MOUSEMOVE,0,MAKELPARAM(int(std::lround(px.x)),int(std::lround(px.y))));
            s.input.refreshHotspot(&s);
        };
        hoverWorld(ohCenter);
        require(s.input.hotspot().object==ObjectRef(ObjectKind::Atom,oh),"pointer hover captures OH atom");
        {
            auto ov=s.overlay(true);
            bool foundOhOverlay=false,foundOhInk=false;
            for(const auto& p:ov.scene().primitives()){
                if(p.layer.value==900u&&p.z==100&&p.kind==render::PrimKind::Polygon&&p.style.stroke.enabled&&
                   p.style.stroke.rgba==studio_capture::blue&&p.style.fill.enabled&&p.style.fill.rgba==0x145CE83Au){
                    const Box b=polyBounds(p);
                    if(b.width()>b.height()&&length((b.min+b.max)*.5-ohCenter)<1e-4)foundOhOverlay=true;
                }
                if(p.layer.value==900u&&p.z==105&&p.kind==render::PrimKind::Polygon&&p.style.fill.enabled&&
                   (p.style.fill.rgba&0xFFu)==0xFFu)foundOhInk=true;
            }
            require(foundOhOverlay,"Session::overlay emits OH pill capture marker");
            require(foundOhInk,"Session::overlay re-emits OH glyph ink above capture pill");
        }
        screenshot(dir+"/capture-oh-pill.png",false,false);
        if(gl&&s.renderView.widthPx>0&&s.renderView.heightPx>0){
            std::vector<uint8_t> px;
            const int cw=s.renderView.widthPx,ch=s.renderView.heightPx;
            if(gl->readPixels(0,0,cw,ch,&px).ok()&&px.size()>=size_t(cw)*size_t(ch)*4){
                const auto tl=s.view().toDevice(ohLabel.min),br=s.view().toDevice(ohLabel.max);
                const int x0=std::max(0,int(std::floor(std::min(tl.x,br.x)))-2);
                const int x1=std::min(cw-1,int(std::ceil(std::max(tl.x,br.x)))+2);
                const int y0=std::max(0,int(std::floor(std::min(tl.y,br.y)))-2);
                const int y1=std::min(ch-1,int(std::ceil(std::max(tl.y,br.y)))+2);
                int darkest=255;
                for(int y=y0;y<=y1;++y)for(int x=x0;x<=x1;++x){
                    const size_t idx=(size_t(ch-1-y)*size_t(cw)+size_t(x))*4;
                    const int channelMax=std::max<int>(px[idx],std::max<int>(px[idx+1],px[idx+2]));
                    darkest=std::min(darkest,channelMax);
                }
                require(darkest<40,"rendered OH ink stays dark black under capture pill without washout");
                const int px0=std::max(0,x0-16),px1=std::min(cw-1,x1+16),py0=std::max(0,y0-16),py1=std::min(ch-1,y1+16);
                int blueAccentPixels=0;
                for(int y=py0;y<=py1;++y)for(int x=px0;x<=px1;++x){
                    const size_t idx=(size_t(ch-1-y)*size_t(cw)+size_t(x))*4;
                    if(int(px[idx+2])>int(px[idx])+20&&int(px[idx+2])<235)++blueAccentPixels;
                }
                require(blueAccentPixels>=12,"rendered OH pill outline has clear visible blue-violet contrast");
            }
        }
        hoverWorld(Vec2(-26,0));
        require(s.input.hotspot().object==ObjectRef(ObjectKind::Atom,c1),"pointer hover captures unlabeled carbon");
        {
            auto ov=s.overlay(true);
            bool foundCarbonInk=false;
            for(const auto& p:ov.scene().primitives())
                if(p.layer.value==900u&&p.z==105)foundCarbonInk=true;
            require(foundCarbonInk,"Session::overlay preserves carbon vertex bond ink above endpoint circle");
        }
        screenshot(dir+"/capture-carbon-circle.png",false,false);
        hoverWorld(Vec2(-13,0));
        require(s.input.hotspot().object==ObjectRef(ObjectKind::Bond,cc),"pointer hover captures C-C bond");
        {
            auto ov=s.overlay(true);
            bool foundBondOverlay=false,foundBondInk=false;
            for(const auto& p:ov.scene().primitives()){
                if(p.layer.value==900u&&p.z==100&&p.kind==render::PrimKind::Polygon&&p.style.stroke.enabled&&
                   p.style.stroke.rgba==studio_capture::bondStroke&&p.style.fill.enabled&&p.style.fill.rgba==studio_capture::bondFill)
                    foundBondOverlay=true;
                if(p.layer.value==900u&&p.z==105)foundBondInk=true;
            }
            require(foundBondOverlay,"Session::overlay emits distinct slate-teal whole-bond capture marker");
            require(foundBondInk,"Session::overlay preserves bond stroke ink above whole-bond sleeve");
        }
        screenshot(dir+"/capture-bond-pill.png",false,false);
        pointerOverCanvas=false;s.input.unwind("capture check cleanup");
        // Verify active bond-drawing Start, Free, and Joined endpoint markers are distinct.
        {
            const auto beforeDigest=s.doc.digest();
            require(s.activateCommand("chooseBondTool_Solid"),"activate solid bond tool for endpoint check");
            require(s.gesture(PointerPhase::Down,Vec2(-26,0),0).ok(),"start bond drag from c1");
            require(s.gesture(PointerPhase::Move,Vec2(-26,-26),0).ok(),"drag to free tip");
            require(s.bondDrawing&&!s.bondSnap.joined,"bond drag enters free-tip state");
            {
                auto ov=s.overlay(true);
                bool hasStartRing=false,hasStartDot=false,hasFreeRing=false;
                for(const auto& p:ov.scene().primitives())if(p.layer.value==900u&&p.kind==render::PrimKind::Polygon){
                    if(p.style.stroke.enabled&&p.style.stroke.rgba==studio_capture::blue&&p.style.fill.rgba==studio_capture::fill)hasStartRing=true;
                    if(!p.style.stroke.enabled&&p.style.fill.enabled&&p.style.fill.rgba==studio_capture::blue&&p.z==101)hasStartDot=true;
                    if(p.style.stroke.enabled&&p.style.stroke.rgba==studio_capture::freeEndpointStroke&&p.style.fill.rgba==studio_capture::freeEndpointFill)hasFreeRing=true;
                }
                require(hasStartRing&&hasStartDot&&hasFreeRing,"start anchor and free tip have distinct overlay markers");
            }
            screenshot(dir+"/capture-bond-draw-free.png",false,false);
            require(s.gesture(PointerPhase::Move,Vec2(26,0),0).ok(),"drag onto OH atom to trigger join");
            require(s.bondDrawing&&s.bondSnap.joined,"bond drag snaps to existing atom");
            {
                auto ov=s.overlay(true);
                bool hasStartRing=false,hasJoinedRing=false,hasJoinedInk=false;int joinedTicks=0;
                for(const auto& p:ov.scene().primitives())if(p.layer.value==900u){
                    if(p.kind==render::PrimKind::Polygon&&p.style.stroke.enabled&&p.style.stroke.rgba==studio_capture::blue&&p.style.fill.rgba==studio_capture::fill)hasStartRing=true;
                    if(p.kind==render::PrimKind::Polygon&&p.style.stroke.enabled&&p.style.stroke.rgba==studio_capture::joinedStroke&&p.style.fill.rgba==studio_capture::joinedFill)hasJoinedRing=true;
                    if(p.kind==render::PrimKind::Segment&&p.style.stroke.enabled&&p.style.stroke.rgba==studio_capture::joinedStroke&&p.z==101)++joinedTicks;
                    if(p.z==105&&p.kind==render::PrimKind::Polygon&&p.style.fill.enabled&&(p.style.fill.rgba&0xFFu)==0xFFu)hasJoinedInk=true;
                }
                require(hasStartRing&&hasJoinedRing&&joinedTicks==4,"joined target renders emerald-teal ring and 4 open-center reticle ticks");
                require(hasJoinedInk,"joined target preserves OH glyph ink above emerald-teal halo");
            }
            screenshot(dir+"/capture-bond-draw-joined.png",false,false);
            s.cancel();
            require(s.doc.digest()==beforeDigest,"cancelled bond endpoint check leaves document unchanged");
            s.activateCommand("chooseSelectionTool_Marquee");
        }
        // Verify red valence warnings retain their color, hollow outline and preserved warning geometry.
        {
            Session warn;
            ObjectId cBad=kInvalidObjectId,nBad=kInvalidObjectId;
            warn.doc.addAtom(Vec2(-40,0),6,&cBad);
            for(int i=0;i<5;++i){ObjectId leaf,b;double t=6.283185307*i/5.;warn.doc.addAtom(Vec2(-40+24*std::cos(t),24*std::sin(t)),6,&leaf);warn.doc.addBond(cBad,leaf,&b);}
            warn.doc.addAtom(Vec2(40,0),7,&nBad);
            for(int i=0;i<4;++i){ObjectId leaf,b;double t=6.283185307*i/4.;warn.doc.addAtom(Vec2(40+24*std::cos(t),24*std::sin(t)),6,&leaf);warn.doc.addBond(nBad,leaf,&b);}
            warn.refresh();
            auto ov=warn.overlay(false);
            int redWarnings=0;
            for(const auto& p:ov.scene().primitives())if(p.layer.value==950u&&p.z==200){
                require(p.style.stroke.enabled&&p.style.stroke.rgba==0xE02020FFu&&!p.style.fill.enabled,"valence warning stays hollow red");
                require(std::abs(p.style.strokeWidth/warn.view().docPerDevice()-studio_capture::warningStrokePx)<1e-4,"valence warning preserves outline stroke width");
                ++redWarnings;
            }
            require(redWarnings==2,"both unlabeled and labeled valence warnings emitted with preserved styling");
        }
        // Verify orange mechanism bond target is not recolored.
        {
            Session mech;
            ObjectId a=kInvalidObjectId,b=kInvalidObjectId,edge=kInvalidObjectId;
            mech.doc.addAtom(Vec2(-20,0),6,&a);mech.doc.addAtom(Vec2(20,0),6,&b);mech.doc.addBond(a,b,&edge);
            mech.refresh();
            require(mech.activateCommand("chooseArrowTool_90_CW"),"activate mechanism arrow tool");
            auto* tool=dynamic_cast<arrows::ArrowTool*>(mech.entries[mech.activeIndex].tool.get());
            require(tool!=nullptr,"mechanism arrow tool active");
            tool->hoverPreview(mech,Vec2(0,0),0);
            auto ov=mech.overlay(true);
            bool foundOrange=false;
            for(const auto& p:ov.scene().primitives())
                if(p.kind==render::PrimKind::Polygon&&p.style.stroke.enabled&&p.style.stroke.rgba==0xE67E00FFu&&
                   p.style.fill.enabled&&p.style.fill.rgba==0xE67E0080u)foundOrange=true;
            require(foundOrange,"orange mechanism bond target is preserved");
        }
        std::ofstream(dir+"/capture-feedback-checks.json")<<"{\"oh_pill\":true,\"oh_ink_preserved\":true,\"unlabeled_carbon_circle\":true,\"bond_sleeve\":true,\"bond_draw_start_free_joined\":true,\"zoom_scales\":[0.5,1,2,3],\"overlay_and_screenshots\":true,\"valence_warning_preserved\":true,\"mechanism_orange_preserved\":true}";
    };
    if(std::getenv("MOLECULE_STUDIO_TOOLBAR_UI_CHECK")){runToolbarUiChecks(*this,dir);s.dirty=false;PostQuitMessage(0);return;}
    if(std::getenv("MOLECULE_STUDIO_CAPTURE_CHECK")){checkCaptureFeedback();s.dirty=false;PostQuitMessage(0);return;}
    if(std::getenv("MOLECULE_STUDIO_CONTEXT_MENU_CHECK")){
        struct ContextDriverGuard {
            ~ContextDriverGuard(){contextmenu::popupTestDriver()=nullptr;}
        } guard;
        auto savePng=[&](Bitmap& bmp,const std::string& filename){
            UINT count=0,bytes=0;GetImageEncodersSize(&count,&bytes);std::vector<uint8_t> storage(bytes);
            auto encoders=(ImageCodecInfo*)storage.data();GetImageEncoders(count,bytes,encoders);
            for(UINT i=0;i<count;++i)if(wcscmp(encoders[i].MimeType,L"image/png")==0)
                bmp.Save(W(dir+"/"+filename).c_str(),&encoders[i].Clsid,0);
        };
        auto renderPopupShot=[&](const contextmenu::ContextMenuPopup& pop,const std::string& filename){
            const float pad=contextmenu::ContextMenuPopup::kShadowPad;
            const bool hasSub=pop.openSubRow>=0&&pop.sub.entries!=nullptr;
            const RECT rCard=pop.root.cardScreenRect(pop.scale);
            const RECT sCard=hasSub?pop.sub.cardScreenRect(pop.scale):rCard;
            const int minX=std::min(rCard.left,sCard.left)-int(std::ceil(pad*pop.scale));
            const int minY=std::min(rCard.top,sCard.top)-int(std::ceil(pad*pop.scale));
            const int maxX=std::max(rCard.right,sCard.right)+int(std::ceil(pad*pop.scale));
            const int maxY=std::max(rCard.bottom,sCard.bottom)+int(std::ceil(pad*pop.scale));
            Bitmap shot(std::max(1,maxX-minX),std::max(1,maxY-minY),PixelFormat32bppARGB);
            {
                Graphics g(&shot);g.SetPageUnit(UnitPixel);
                g.Clear(Color(255,244,246,249));
                auto drawPanel=[&](const contextmenu::ContextMenuPopup::Panel& p){
                    auto st=g.Save();
                    g.TranslateTransform(float(p.screenPos.x-minX),float(p.screenPos.y-minY));
                    g.ScaleTransform(pop.scale,pop.scale);
                    pop.paintPanelContent(g,p);
                    g.Restore(st);
                };
                drawPanel(pop.root);
                if(hasSub)drawPanel(pop.sub);
            }
            savePng(shot,filename);
        };

        // Ensure clean default menu preferences in recovery.ini for deterministic checks, restoring afterward.
        const std::wstring iniPath=apppaths::dataFile(L"recovery.ini");
        wchar_t prevPasteBuf[32]={},prevExportFoldBuf[32]={};
        const bool hadPaste=GetPrivateProfileStringW(L"Options",L"menu.paste",L"",prevPasteBuf,32,iniPath.c_str())>0;
        const bool hadExportFold=GetPrivateProfileStringW(L"Options",L"submenu.export",L"",prevExportFoldBuf,32,iniPath.c_str())>0;
        struct IniRestore {
            std::wstring path;bool hadPaste,hadExport;std::wstring pasteVal,exportVal;
            ~IniRestore(){
                WritePrivateProfileStringW(L"Options",L"menu.paste",hadPaste?pasteVal.c_str():nullptr,path.c_str());
                WritePrivateProfileStringW(L"Options",L"submenu.export",hadExport?exportVal.c_str():nullptr,path.c_str());
            }
        } iniRestore{iniPath,hadPaste,hadExportFold,prevPasteBuf,prevExportFoldBuf};
        WritePrivateProfileStringW(L"Options",L"menu.paste",nullptr,iniPath.c_str());
        WritePrivateProfileStringW(L"Options",L"submenu.export",nullptr,iniPath.c_str());

        // 1. Selection menu with valid benzene formula footer, disabled Paste, Export submenu & keyboard flow.
        demo();
        s.selected.clear();
        for(const auto& a:s.doc.atoms().records())if(a.isAlive())s.selected.emplace_back(ObjectKind::Atom,a.id);
        for(const auto& b:s.doc.bonds().records())if(b.isAlive())s.selected.emplace_back(ObjectKind::Bond,b.id);
        updateInfo();
        require(info.valid&&info.plain=="C6H6"&&info.averageMass>70.0,"valid benzene formula for context footer");

        auto buildSelectionMenu=[&](bool canPaste){
            HMENU menu=CreatePopupMenu();
            appendSelectionContextMenu(menu,true,true,false,false,canPaste);
            studio_i18n::appendMenu(menu,MF_STRING,181,L"3D 结构整理");
            studio_i18n::appendMenu(menu,MF_POPUP,UINT_PTR(inspectionMenu()),L"结构分析");
            studio_i18n::appendMenu(menu,MF_STRING,14,L"标注构型");
            return menu;
        };
        auto buildSelectionCtx=[&](){
            contextmenu::ShowContext ctx;
            ctx.shortcuts[1]=shortcutLabelFor("@copy");
            ctx.shortcuts[2]=shortcutLabelFor("@cut");
            ctx.shortcuts[contextmenu::selectionPaste]=shortcutLabelFor("@paste");
            ctx.shortcuts[3]=shortcutLabelFor("@delete");
            ctx.shortcuts[4]=shortcutLabelFor("@clean");
            ctx.shortcuts[181]=shortcutLabelFor("@clean3d");
            ctx.shortcuts[6]=shortcutLabelFor("@structureToName");
            ctx.shortcuts[185]=shortcutLabelFor("@copySMILES");
            ctx.footerFormula=W(displayFormula(info.plain));
            wchar_t massBuf[48]={};swprintf(massBuf,48,L"%.2f g/mol",info.averageMass);
            ctx.footerMass=massBuf;
            return ctx;
        };

        int selectionChoice=0;
        {
            HMENU menu=buildSelectionMenu(false);
            auto ctx=buildSelectionCtx();
            UINT expectedChildId=0;
            contextmenu::popupTestDriver()=[&](contextmenu::ContextMenuPopup& pop){
                require(pop.model.quick.size()==4,"selection quick strip has Copy/Cut/Paste/Delete");
                require(pop.model.quick[0].id==1&&pop.model.quick[1].id==2&&
                        pop.model.quick[2].id==contextmenu::selectionPaste&&pop.model.quick[3].id==3,
                        "quick strip order and distinct selectionPaste ID");
                require(!pop.model.quick[2].enabled,"Paste quick button is disabled when unavailable");
                require(pop.model.quick[3].destructive,"Delete quick button marked destructive");
                for(const auto& item:pop.model.items){
                    require(item.id!=1&&item.id!=2&&item.id!=contextmenu::selectionPaste&&item.id!=3,
                            "quick-strip commands are not repeated in vertical rows");
                }
                require(pop.model.hasFooter()&&pop.model.footerFormula.find(L"C")!=std::wstring::npos&&
                        pop.model.footerMass.find(L"g/mol")!=std::wstring::npos,
                        "valid molecular formula and g/mol footer shown for chemical selection");

                // Clicking disabled Paste must not dismiss or return a command.
                const auto& pasteRect=pop.model.quick[2].rect;
                LPARAM pastePt=MAKELPARAM(int((pasteRect.X+pasteRect.Width*0.5f)*pop.scale),
                                          int((pasteRect.Y+pasteRect.Height*0.5f)*pop.scale));
                SendMessageW(pop.root.hwnd,WM_LBUTTONUP,0,pastePt);
                require(!pop.finished&&pop.chosenId==0,"disabled Paste click is ignored");

                // Locate default-folded Export & Identifiers submenu.
                int exportRow=-1;
                for(size_t i=0;i<pop.model.items.size();++i){
                    const auto& it=pop.model.items[i];
                    if(it.isSubmenu&&!it.children.empty()&&it.children.front().id==8){exportRow=int(i);break;}
                }
                require(exportRow>=0,"export/identifier group is folded into a child submenu by default");
                expectedChildId=pop.model.items[size_t(exportRow)].children.front().id;

                // Open submenu, save screenshot of root + submenu, test Left return + Right + Enter.
                pop.root.focusRow=exportRow;
                pop.openSubmenuForRow(exportRow,true);
                require(pop.openSubRow==exportRow&&pop.sub.hwnd!=nullptr&&pop.subFocused,"submenu opens and focuses child");
                renderPopupShot(pop,"context-menu-selection-submenu.png");

                SendMessageW(pop.root.hwnd,WM_KEYDOWN,VK_LEFT,0);
                require(pop.openSubRow==-1&&!pop.subFocused,"Left arrow returns from submenu to parent");
                SendMessageW(pop.root.hwnd,WM_KEYDOWN,VK_RIGHT,0);
                require(pop.openSubRow==exportRow&&pop.subFocused,"Right arrow re-opens submenu");
                SendMessageW(pop.root.hwnd,WM_KEYDOWN,VK_RETURN,0);
                require(pop.finished&&pop.chosenId==int(expectedChildId),"Enter dispatches focused submenu command");
            };
            selectionChoice=contextmenu::show(contextmenu::Selection,menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,260,180,0,canvas,nullptr,&ctx);
            DestroyMenu(menu);
            require(selectionChoice==int(expectedChildId),"contextmenu::show returns submenu command ID");
        }

        // 2. Escape dismisses predictably with 0.
        {
            HMENU menu=buildSelectionMenu(true);
            auto ctx=buildSelectionCtx();
            contextmenu::popupTestDriver()=[&](contextmenu::ContextMenuPopup& pop){
                SendMessageW(pop.root.hwnd,WM_KEYDOWN,VK_ESCAPE,0);
                require(pop.finished&&pop.chosenId==0,"Escape dismisses menu with 0");
            };
            int escaped=contextmenu::show(contextmenu::Selection,menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,260,180,0,canvas,nullptr,&ctx);
            DestroyMenu(menu);
            require(escaped==0,"Escape returns 0");
        }

        // 3. Blank canvas menu: no dead Copy/Cut/Delete strip, no formula footer, disabled Paste ignored.
        {
            HMENU menu=CreatePopupMenu();
            studio_i18n::appendMenu(menu,MF_STRING|MF_GRAYED,1,L"粘贴\tCtrl+V");
            studio_i18n::appendMenu(menu,MF_STRING,204,L"粘贴 InChI 为结构");
            studio_i18n::appendMenu(menu,MF_STRING,206,L"导入 RXN 反应…");
            contextmenu::ShowContext ctx;
            ctx.shortcuts[1]=shortcutLabelFor("@paste");
            contextmenu::popupTestDriver()=[&](contextmenu::ContextMenuPopup& pop){
                require(pop.model.quick.empty(),"blank menu has no Copy/Cut/Delete quick strip");
                require(!pop.model.hasFooter(),"blank menu has no formula footer");
                require(!pop.model.items.empty()&&pop.model.items.front().id==1&&!pop.model.items.front().enabled,
                        "blank Paste row is disabled when clipboard unavailable");
                renderPopupShot(pop,"context-menu-blank.png");
                const auto& r=pop.model.items.front().rect;
                const float viewTop=contextmenu::ContextMenuPopup::kShadowPad+pop.root.fixedTop;
                LPARAM pt=MAKELPARAM(int((r.X+r.Width*0.5f)*pop.scale),int((viewTop+r.Y+r.Height*0.5f)*pop.scale));
                SendMessageW(pop.root.hwnd,WM_LBUTTONUP,0,pt);
                require(!pop.finished&&pop.chosenId==0,"disabled blank Paste click is ignored");
                SendMessageW(pop.root.hwnd,WM_KEYDOWN,VK_ESCAPE,0);
            };
            int blankChoice=contextmenu::show(contextmenu::Blank,menu,TPM_RETURNCMD|TPM_RIGHTBUTTON,260,180,0,canvas,nullptr,&ctx);
            DestroyMenu(menu);
            require(blankChoice==0,"blank menu closed cleanly");
        }

        // 4. Filtering (menu.paste=0 hides both Blank 1 and Selection 15) and group fold override (submenu.export=0 expands).
        {
            WritePrivateProfileStringW(L"Options",L"menu.paste",L"0",iniPath.c_str());
            WritePrivateProfileStringW(L"Options",L"submenu.export",L"0",iniPath.c_str());
            HMENU selMenu=buildSelectionMenu(true);
            auto ctx=buildSelectionCtx();
            contextmenu::popupTestDriver()=[&](contextmenu::ContextMenuPopup& pop){
                require(pop.model.quick.size()==3,"hiding menu.paste removes Paste from selection quick strip");
                for(const auto& q:pop.model.quick)require(q.id!=contextmenu::selectionPaste,"Paste hidden in selection");
                bool foundTopLevelSvg=false;
                for(const auto& it:pop.model.items)if(!it.isSubmenu&&it.id==201)foundTopLevelSvg=true;
                require(foundTopLevelSvg,"explicit submenu.export=0 expands export/identifier actions");
                SendMessageW(pop.root.hwnd,WM_KEYDOWN,VK_ESCAPE,0);
            };
            contextmenu::show(contextmenu::Selection,selMenu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,260,180,0,canvas,nullptr,&ctx);
            DestroyMenu(selMenu);

            HMENU blankMenu=CreatePopupMenu();
            studio_i18n::appendMenu(blankMenu,MF_STRING,1,L"粘贴\tCtrl+V");
            studio_i18n::appendMenu(blankMenu,MF_STRING,204,L"粘贴 InChI 为结构");
            contextmenu::popupTestDriver()=[&](contextmenu::ContextMenuPopup& pop){
                for(const auto& it:pop.model.items)require(it.id!=1,"hiding menu.paste hides Blank ID 1");
                SendMessageW(pop.root.hwnd,WM_KEYDOWN,VK_ESCAPE,0);
            };
            contextmenu::show(contextmenu::Blank,blankMenu,TPM_RETURNCMD|TPM_RIGHTBUTTON,260,180,0,canvas,nullptr);
            DestroyMenu(blankMenu);

            WritePrivateProfileStringW(L"Options",L"menu.paste",nullptr,iniPath.c_str());
            WritePrivateProfileStringW(L"Options",L"submenu.export",nullptr,iniPath.c_str());
        }

        // 5. Viewport clamping and short-height scrolling + child submenu left-flip.
        {
            HMENU menu=buildSelectionMenu(true);
            auto ctx=buildSelectionCtx();
            RECT tightWork={100,100,520,360};
            ctx.workAreaOverride=&tightWork;
            contextmenu::popupTestDriver()=[&](contextmenu::ContextMenuPopup& pop){
                const RECT card=pop.root.cardScreenRect(pop.scale);
                require(card.left>=tightWork.left&&card.right<=tightWork.right&&
                        card.top>=tightWork.top&&card.bottom<=tightWork.bottom,
                        "root menu clamps inside tight work area");
                require(pop.root.scrollable,"short viewport enables vertical scrolling");
                int exportRow=-1;
                for(size_t i=0;i<pop.model.items.size();++i)
                    if(pop.model.items[i].isSubmenu){exportRow=int(i);break;}
                if(exportRow>=0){
                    pop.openSubmenuForRow(exportRow,false);
                    const RECT subCard=pop.sub.cardScreenRect(pop.scale);
                    require(subCard.left>=tightWork.left&&subCard.right<=tightWork.right&&
                            subCard.top>=tightWork.top&&subCard.bottom<=tightWork.bottom,
                            "child submenu flips/clamps inside tight work area");
                }
                SendMessageW(pop.root.hwnd,WM_KEYDOWN,VK_ESCAPE,0);
            };
            contextmenu::show(contextmenu::Selection,menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,510,350,0,canvas,nullptr,&ctx);
            DestroyMenu(menu);
        }

        // 6. Specialized scope (Table) uses common renderer without quick strip or formula footer.
        {
            HMENU menu=CreatePopupMenu();
            studio_i18n::appendMenu(menu,MF_STRING,1,L"上方插入行");
            studio_i18n::appendMenu(menu,MF_STRING,3,L"删除行");
            studio_i18n::appendMenu(menu,MF_STRING,8,L"复制表格\tCtrl+C");
            contextmenu::popupTestDriver()=[&](contextmenu::ContextMenuPopup& pop){
                require(pop.model.quick.empty()&&!pop.model.hasFooter(),"table scope has no quick strip or formula footer");
                SendMessageW(pop.root.hwnd,WM_KEYDOWN,VK_ESCAPE,0);
            };
            contextmenu::show(contextmenu::Table,menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,260,180,0,h,nullptr);
            DestroyMenu(menu);
        }

        std::ofstream(dir+"/context-menu-checks.json")<<R"({"selection_quick_strip":true,"distinct_selection_paste":true,"disabled_paste_hit":true,"export_submenu_default":true,"keyboard_left_right_enter_esc":true,"blank_layout":true,"filtering_and_fold_override":true,"viewport_clamping_and_scroll":true,"valid_formula_footer":true,"specialized_table_scope":true})";
        s.dirty=false;PostQuitMessage(0);return;
    }
    if(std::getenv("MOLECULE_STUDIO_LEFT_TOOLBAR_CHECK")){
        ribbonCompact=false;ribbonPinned=true;ribbonVisible=true;
        SetWindowPos(h,nullptr,0,0,1150,860,SWP_NOMOVE|SWP_NOZORDER);
        layout();
        auto& rail=leftToolbar;
        RECT railRect={},canvasRect={};
        GetWindowRect(rail.hwnd,&railRect);GetWindowRect(canvas,&canvasRect);
        require(railRect.right<=canvasRect.left,"left toolbar leaves the drawing surface clear");
        const auto point=[&](const RectF& r){
            return MAKELPARAM(int((r.X+r.Width/2)*scale),int((r.Y+r.Height/2)*scale));
        };
        const auto slot=[&](const std::string& id)->LeftQuickToolbar::Slot&{
            for(auto& entry:rail.slots)if(entry.id==id)return entry;
            throw std::runtime_error("missing toolbar slot: "+id);
        };
        const auto click=[&](const std::string& id){
            LPARAM at=point(slot(id).rect);
            SendMessageW(rail.hwnd,WM_LBUTTONDOWN,MK_LBUTTON,at);
            SendMessageW(rail.hwnd,WM_LBUTTONUP,0,at);
        };
        const auto active=[&](const std::string& cmd){return s.entries[s.activeIndex].command==cmd;};
        UpdateWindow(rail.hwnd);
        {
            const int bonds = int(&slot("left.bonds") - rail.slots.data());
            const int wedges = int(&slot("left.wedges") - rail.slots.data());
            rail.executeFlyoutItem(bonds, 1);
            require(active("chooseMultipleBondsTool_DoubleBond") && rail.slots[bonds].current().icon=="double",
                    "double bond updates the rail icon");
            rail.executeFlyoutItem(wedges, 1);
            require(rail.slots[wedges].current().icon=="hashed", "wedge icon follows the flyout");
            rail.executeSlotDefault(bonds);
            require(active("chooseMultipleBondsTool_DoubleBond"), "bond button remembers double bond");
            auto pinned = rail.slots[bonds].items.at(5);
            pinned.id = "left.custom.0";
            rail.setCustomSidebarEntries({pinned});
            const int custom = int(rail.builtInSlotCount);
            rail.executeSlotDefault(custom);
            require(active(pinned.cmd) && rail.slotActive(custom,rail.cachedState) &&
                    !rail.slotActive(bonds,rail.cachedState) && rail.slots[bonds].current().icon=="double",
                    "pinned bond alone is selected and preserves the built-in default");
            rail.executeFlyoutItem(bonds, 5);
            require(rail.slotActive(bonds,rail.cachedState) && !rail.slotActive(custom,rail.cachedState) &&
                    rail.slots[bonds].current().icon==pinned.icon, "same command can return to built-in button");
            rail.executeFlyoutItem(bonds, 0);
            rail.executeFlyoutItem(wedges, 0);
            applyCustomToolbarConfig(false);
            std::ofstream(dir+"/bond-toolbar-ok.txt")<<"PASS";
        }
        click("left.lasso");require(active("chooseSelectionTool_Lasso"),"toolbar switches to free lasso");
        click("left.marquee");require(active("chooseSelectionTool_Marquee"),"toolbar switches to marquee");
        click("left.eraser");require(active("chooseEdittingTool_Eraser"),"toolbar switches to eraser");
        click("left.text");require(active("chooseEdittingTool_Text"),"toolbar switches to text");
        const auto graphics=point(slot("left.graphics").rect);
        SendMessageW(rail.hwnd,WM_RBUTTONUP,0,graphics);
        require(rail.flyoutOpen(),"right click opens graphics flyout");
        SendMessageW(rail.flyout,WM_KEYDOWN,VK_ESCAPE,0);
        require(!rail.flyoutOpen(),"Escape closes graphics flyout");
        SendMessageW(rail.hwnd,WM_LBUTTONDBLCLK,MK_LBUTTON,graphics);
        require(rail.flyoutOpen(),"double click opens graphics flyout");
        SendMessageW(rail.flyout,WM_KEYDOWN,VK_ESCAPE,0);
        SendMessageW(rail.hwnd,WM_LBUTTONDOWN,MK_LBUTTON,graphics);
        SendMessageW(rail.hwnd,WM_TIMER,LeftQuickToolbar::kHoldTimer,0);
        SendMessageW(rail.hwnd,WM_LBUTTONUP,0,graphics);
        require(rail.flyoutOpen(),"long press opens graphics flyout without dispatching the default");
        const auto& shapes=slot("left.graphics").items;
        const auto circle=std::find_if(shapes.begin(),shapes.end(),[](const LeftQuickToolbar::Entry& entry){return entry.id=="left.gfx.circle";});
        require(circle!=shapes.end(),"graphics flyout has a circle tool");
        SendMessageW(rail.flyout,WM_LBUTTONUP,0,point(rail.flyoutItemRects.at(size_t(circle-shapes.begin()))));
        require(!rail.flyoutOpen()&&active("chooseDrawingTool_Circle_Hollow"),"choosing a shape activates its existing drawing tool");
        SendMessageW(rail.hwnd,WM_RBUTTONUP,0,graphics);
        require(rail.flyoutOpen(),"graphics flyout reopens after selection");
        auto saveFlyoutPng=[&](const std::string& filename){
            Bitmap menu(int((rail.flyoutCardW+2*LeftQuickToolbar::flyoutShadowPad())*scale),
                        int((rail.flyoutCardH+2*LeftQuickToolbar::flyoutShadowPad())*scale),PixelFormat32bppARGB);
            {Graphics g(&menu);g.SetPageUnit(UnitPixel);g.ScaleTransform(scale,scale);rail.paintFlyoutContent(g);}
            UINT count=0,bytes=0;GetImageEncodersSize(&count,&bytes);std::vector<uint8_t> storage(bytes);
            auto encoders=(ImageCodecInfo*)storage.data();GetImageEncoders(count,bytes,encoders);
            for(UINT i=0;i<count;++i)if(wcscmp(encoders[i].MimeType,L"image/png")==0)
                menu.Save(W(dir+"/"+filename).c_str(),&encoders[i].Clsid,0);
        };
        saveFlyoutPng("graphics-flyout.png");
        SendMessageW(rail.flyout,WM_KEYDOWN,VK_ESCAPE,0);
        const auto slotIndex=[&](const std::string& id)->size_t{
            for(size_t i=0;i<rail.slots.size();++i)if(rail.slots[i].id==id)return i;
            throw std::runtime_error("missing toolbar slot index: "+id);
        };
        const size_t arrowIdx=slotIndex("left.arrows");
        const size_t graphicsIdx=slotIndex("left.graphics");
        click("left.arrows");
        require(rail.slotActive(arrowIdx,rail.cachedState)&&!rail.slotActive(graphicsIdx,rail.cachedState),"arrow tool is active before browsing graphics patterns");
        SendMessageW(rail.hwnd,WM_RBUTTONUP,0,graphics);
        require(rail.flyoutOpen()&&!rail.flyoutPatternMode,"graphics flyout opens on basic graphics page");
        require(rail.slotActive(arrowIdx,rail.cachedState),"browsing graphics flyout preserves arrow tool highlight");
        const auto shapesEntry=std::find_if(shapes.begin(),shapes.end(),[](const LeftQuickToolbar::Entry& entry){return entry.id=="left.gfx.shapes";});
        require(shapesEntry!=shapes.end(),"graphics flyout has insert-pattern entry");
        SendMessageW(rail.flyout,WM_LBUTTONUP,0,point(rail.flyoutItemRects.at(size_t(shapesEntry-shapes.begin()))));
        require(rail.flyoutOpen()&&rail.flyoutPatternMode,"insert-pattern continues inside the anchored graphics flyout");
        require(rail.slotActive(arrowIdx,rail.cachedState)&&!patternPlacing,"browsing pattern catalog keeps arrow highlight without activating placement");
        require(rail.patternCategories.size()==4,"pattern catalog keeps all four categories");
        size_t catalogCount=0;
        for(const auto& cat:rail.patternCategories)catalogCount+=cat.shapeIndices.size();
        require(catalogCount==presentationCatalog().size(),"pattern catalog preserves every presentation shape");
        auto checkAnchoredBounds=[&](const char* context){
            RECT rRect={},cRect={},hbRect={},winRect={};
            GetWindowRect(rail.hwnd,&rRect);GetWindowRect(canvas,&cRect);
            GetWindowRect(hbar,&hbRect);GetWindowRect(rail.flyout,&winRect);
            const RECT card=rail.flyoutCardScreenRect();
            const int cardH=card.bottom-card.top;
            const int padPx=int(std::round(LeftQuickToolbar::flyoutShadowPad()*scale));
            require(card.left>=rRect.right-2&&card.left<=rRect.right+int(24*scale),context);
            if(cRect.bottom-cRect.top>=cardH+padPx*2)require(card.top>=cRect.top,context);
            require(card.bottom<=cRect.bottom&&card.bottom<=hbRect.top,context);
            require(winRect.bottom<=hbRect.top,context);
        };
        checkAnchoredBounds("pattern flyout stays anchored to rail and clears horizontal scrollbar/footer");
        saveFlyoutPng("graphics-pattern-flyout.png");
        SendMessageW(rail.flyout,WM_LBUTTONUP,0,point(rail.flyoutBackRect));
        require(rail.flyoutOpen()&&!rail.flyoutPatternMode,"clicking Back returns to basic graphics flyout");
        require(rail.slotActive(arrowIdx,rail.cachedState),"Back keeps arrow highlight");
        SendMessageW(rail.flyout,WM_KEYDOWN,VK_RETURN,0);
        require(rail.flyoutOpen()&&rail.flyoutPatternMode,"keyboard Enter on focused insert-pattern re-enters pattern catalog");
        SendMessageW(rail.flyout,WM_KEYDOWN,VK_BACK,0);
        require(rail.flyoutOpen()&&!rail.flyoutPatternMode,"Backspace returns from pattern catalog to basic graphics");
        SendMessageW(rail.flyout,WM_KEYDOWN,VK_RETURN,0);
        require(rail.flyoutOpen()&&rail.flyoutPatternMode,"pattern catalog opens via keyboard");
        SendMessageW(rail.flyout,WM_KEYDOWN,VK_ESCAPE,0);
        require(!rail.flyoutOpen()&&!patternPlacing&&rail.slotActive(arrowIdx,rail.cachedState),"Escape dismisses pattern catalog while preserving arrow tool");
        SendMessageW(rail.hwnd,WM_RBUTTONUP,0,graphics);
        SendMessageW(rail.flyout,WM_LBUTTONUP,0,point(rail.flyoutItemRects.at(size_t(shapesEntry-shapes.begin()))));
        require(rail.flyoutPatternMode&&rail.flyoutCategoryRects.size()==4,"pattern catalog exposes all category tabs");
        SendMessageW(rail.flyout,WM_LBUTTONUP,0,point(rail.flyoutCategoryRects.at(2)));
        require(rail.flyoutPatternCategory==2&&!rail.flyoutPatternShapeIndices.empty(),"clicking category tab switches visible pattern category");
        const size_t expectedPattern=rail.flyoutPatternShapeIndices.front();
        SendMessageW(rail.flyout,WM_KEYDOWN,VK_RETURN,0);
        require(!rail.flyoutOpen()&&patternPlacing&&patternShape==int(expectedPattern),"activating a pattern enters pending placement without modal menu");
        require(rail.slotActive(graphicsIdx,rail.cachedState)&&!rail.slotActive(arrowIdx,rail.cachedState),"graphics rail slot reflects active pending pattern placement");
        SendMessageW(canvas,WM_KEYDOWN,VK_ESCAPE,0);
        require(!patternPlacing&&!rail.slotActive(graphicsIdx,rail.cachedState),"Escape cancels pending pattern placement and clears graphics feedback");
        SetWindowPos(h,nullptr,0,0,int(std::round(1150*scale)),int(std::round(620*scale)),SWP_NOMOVE|SWP_NOZORDER);
        layout();UpdateWindow(rail.hwnd);
        const auto compactGraphics=point(slot("left.graphics").rect);
        SendMessageW(rail.hwnd,WM_RBUTTONUP,0,compactGraphics);
        require(rail.flyoutOpen(),"graphics flyout opens in shorter window");
        checkAnchoredBounds("basic graphics flyout clears bottom controls in shorter window");
        SendMessageW(rail.flyout,WM_LBUTTONUP,0,point(rail.flyoutItemRects.at(size_t(shapesEntry-shapes.begin()))));
        require(rail.flyoutOpen()&&rail.flyoutPatternMode,"pattern catalog opens in shorter window");
        checkAnchoredBounds("pattern flyout clears bottom controls in shorter window");
        SendMessageW(rail.flyout,WM_KEYDOWN,VK_ESCAPE,0);
        SetWindowPos(h,nullptr,0,0,1150,860,SWP_NOMOVE|SWP_NOZORDER);
        layout();UpdateWindow(rail.hwnd);
        // Verify the left toolbar Color slot, unified swatch popover, custom HEX/RGB,
        // Escape/Cancel preservation, undoable selection coloring, default graphicsColor,
        // inline text preservation, shape fill/transparency, and chooseColor bridge.
        {
            struct DriverGuard {
                ~DriverGuard(){
                    studio_ui::colorPopoverTestDriver()=nullptr;
                    studio_ui::customColorTestDriver()=nullptr;
                }
            } driverGuard;
            auto savePng=[&](Bitmap& bmp,const std::string& filename){
                UINT count=0,bytes=0;GetImageEncodersSize(&count,&bytes);std::vector<uint8_t> storage(bytes);
                auto encoders=(ImageCodecInfo*)storage.data();GetImageEncoders(count,bytes,encoders);
                for(UINT i=0;i<count;++i)if(wcscmp(encoders[i].MimeType,L"image/png")==0)
                    bmp.Save(W(dir+"/"+filename).c_str(),&encoders[i].Clsid,0);
            };
            require(slot("left.color").isColorSlot&&slot("left.color").visible,"left toolbar exposes visible Color slot");
            // Check compact/short window fit and scroll reachability for Color slot.
            SetWindowPos(h,nullptr,0,0,int(std::round(1150*scale)),int(std::round(620*scale)),SWP_NOMOVE|SWP_NOZORDER);
            layout();UpdateWindow(rail.hwnd);
            require(slot("left.color").visible,"Color slot stays visible on 620px window");
            SetWindowPos(h,nullptr,0,0,int(std::round(1150*scale)),int(std::round(420*scale)),SWP_NOMOVE|SWP_NOZORDER);
            layout();UpdateWindow(rail.hwnd);
            if(rail.scrollable){
                rail.scrollOffset=rail.maxScrollOffset();
                RECT rrc={};GetClientRect(rail.hwnd,&rrc);
                rail.layoutRail(rrc.right/rail.scale,rrc.bottom/rail.scale);
            }
            require(slot("left.color").visible,"Color slot stays reachable via scroll on very short windows");
            rail.scrollOffset=0;
            SetWindowPos(h,nullptr,0,0,1150,860,SWP_NOMOVE|SWP_NOZORDER);
            layout();UpdateWindow(rail.hwnd);

            const uint32_t savedGraphicsColor=s.graphicsColor;
            s.selected.clear();
            s.graphicsColor=0x000000FFu;
            rail.syncFromHost(true);
            require(rail.cachedState.activeColor==0x000000FFu,"Color slot reflects initial graphicsColor");

            // 1. Click left Color slot with no selection -> verify anchor/clamp & 1-click Red preset.
            bool popoverChecked=false;
            studio_ui::colorPopoverTestDriver()=[&](studio_ui::ColorPopover& pop){
                popoverChecked=true;
                require(pop.primaryRects.size()==8,"color popover shows two 4-swatch prominent rows");
                RECT rRect={},cRect={},hbRect={};
                GetWindowRect(rail.hwnd,&rRect);GetWindowRect(canvas,&cRect);GetWindowRect(hbar,&hbRect);
                const RECT card=pop.cardScreenRect();
                require(card.left>=rRect.right-2&&card.left<=rRect.right+int(24*scale),"color popover anchors cleanly beside left toolbar");
                require(card.bottom<=cRect.bottom&&card.bottom<=hbRect.top,"color popover clears horizontal scrollbar and footer");
                int bw=int(std::ceil((pop.cardW+studio_ui::ColorPopover::shadowPad()*2.f)*pop.scale));
                int bh=int(std::ceil((pop.cardH+studio_ui::ColorPopover::shadowPad()*2.f)*pop.scale));
                Bitmap shot(bw,bh,PixelFormat32bppARGB);
                {Graphics g(&shot);g.SetPageUnit(UnitPixel);g.ScaleTransform(pop.scale,pop.scale);pop.paintContent(g);}
                savePng(shot,"color-popover.png");
                const RectF& redSwatch=pop.primaryRects[3]; // #DC2626
                LPARAM lp=MAKELPARAM(int((redSwatch.X+redSwatch.Width*0.5f)*pop.scale),int((redSwatch.Y+redSwatch.Height*0.5f)*pop.scale));
                SendMessageW(pop.hwnd,WM_LBUTTONUP,0,lp);
            };
            click("left.color");
            require(popoverChecked,"clicking left Color slot opened unified popover");
            require(s.graphicsColor==0xDC2626FFu,"no-selection Color slot click updates default graphicsColor");
            require(rail.cachedState.activeColor==0xDC2626FFu,"left Color slot active indicator tracks graphicsColor");

            // 2. Escape cancels popover leaving graphicsColor untouched.
            studio_ui::colorPopoverTestDriver()=[&](studio_ui::ColorPopover& pop){
                SendMessageW(pop.hwnd,WM_KEYDOWN,VK_ESCAPE,0);
            };
            click("left.color");
            require(s.graphicsColor==0xDC2626FFu,"Escape leaves graphicsColor unchanged");

            // 3. Selected object coloring via left Color slot with undo/redo.
            ObjectId cAtomA=kInvalidObjectId,cAtomB=kInvalidObjectId,cBond=kInvalidObjectId,cText=kInvalidObjectId;
            require(s.doc.addAtom(Vec2(0,0),6,&cAtomA).ok()&&s.doc.addAtom(Vec2(30,0),6,&cAtomB).ok()&&s.doc.addBond(cAtomA,cAtomB,&cBond).ok(),"color test bond fixture");
            require(s.doc.addText(Vec2(0,40),12,"ColorSlot",&cText).ok(),"color test text fixture");
            s.refresh();
            s.selected={ObjectRef(ObjectKind::Text,cText),ObjectRef(ObjectKind::Bond,cBond)};
            rail.syncFromHost(true);
            const auto beforeColorDigest=s.doc.digest();
            studio_ui::colorPopoverTestDriver()=[&](studio_ui::ColorPopover& pop){
                const RectF& blueSwatch=pop.primaryRects[1]; // #2563EB
                LPARAM lp=MAKELPARAM(int((blueSwatch.X+blueSwatch.Width*0.5f)*pop.scale),int((blueSwatch.Y+blueSwatch.Height*0.5f)*pop.scale));
                SendMessageW(pop.hwnd,WM_LBUTTONUP,0,lp);
            };
            click("left.color");
            require(s.doc.texts().get(cText)->format.colorRGBA==0x2563EBFFu,"left Color slot recolors selected text");
            auto bondColor=static_cast<const Document&>(s.doc).extensions(ObjectRef(ObjectKind::Bond,cBond)).findValue("studio.color.override");
            require(bondColor&&*bondColor==std::to_string(0x2563EBFFu),"left Color slot recolors selected bond");
            require(rail.cachedState.activeColor==0x2563EBFFu,"left Color slot tracks selected object color");
            require(s.undo().ok()&&s.doc.digest()==beforeColorDigest,"left Color slot object color is undoable");
            require(s.undo(true).ok()&&s.doc.texts().get(cText)->format.colorRGBA==0x2563EBFFu,"left Color slot object color is redoable");

            // 4. More Colors -> arbitrary HEX, arbitrary RGB, and Cancel/Escape.
            studio_ui::colorPopoverTestDriver()=[&](studio_ui::ColorPopover& pop){
                const RectF& mr=pop.moreRect;
                LPARAM lp=MAKELPARAM(int((mr.X+mr.Width*0.5f)*pop.scale),int((mr.Y+mr.Height*0.5f)*pop.scale));
                SendMessageW(pop.hwnd,WM_LBUTTONUP,0,lp);
            };
            studio_ui::customColorTestDriver()=[&](studio_ui::CustomColorDialog& dlg){
                int bw=int(std::ceil(dlg.cardW*dlg.scale));
                int bh=int(std::ceil(dlg.cardH*dlg.scale));
                Bitmap shot(bw,bh,PixelFormat32bppARGB);
                {Graphics g(&shot);g.SetPageUnit(UnitPixel);g.ScaleTransform(dlg.scale,dlg.scale);dlg.paintContent(g);}
                savePng(shot,"color-custom-dialog.png");
                SetWindowTextW(dlg.hexEdit,L"#3A7BD5");
                SendMessageW(dlg.hwnd,WM_COMMAND,IDOK,0);
            };
            click("left.color");
            require(s.doc.texts().get(cText)->format.colorRGBA==0x3A7BD5FFu,"More Colors applies exact arbitrary HEX");

            studio_ui::customColorTestDriver()=[&](studio_ui::CustomColorDialog& dlg){
                SetWindowTextW(dlg.rEdit,L"18");
                SetWindowTextW(dlg.gEdit,L"140");
                SetWindowTextW(dlg.bEdit,L"126");
                SendMessageW(dlg.hwnd,WM_COMMAND,IDOK,0);
            };
            click("left.color");
            require(s.doc.texts().get(cText)->format.colorRGBA==0x128C7EFFu,"More Colors applies exact arbitrary RGB");

            const auto beforeCustomCancel=s.doc.digest();
            studio_ui::customColorTestDriver()=[&](studio_ui::CustomColorDialog& dlg){
                SetWindowTextW(dlg.hexEdit,L"#FF00AA");
                SendMessageW(dlg.hwnd,WM_KEYDOWN,VK_ESCAPE,0);
            };
            click("left.color");
            require(s.doc.digest()==beforeCustomCancel&&s.doc.texts().get(cText)->format.colorRGBA==0x128C7EFFu,"Cancel/Escape in More Colors leaves state unchanged");
            studio_ui::customColorTestDriver()=nullptr;

            // 5. Active inline text preserves editing session on both apply and cancel.
            openText(cText);
            require(textEditor.active,"inline text editor opens for Color slot check");
            textEditor.select(0,5);
            studio_ui::colorPopoverTestDriver()=[&](studio_ui::ColorPopover& pop){
                const RectF& greenSwatch=pop.primaryRects[4]; // #16A34A
                LPARAM lp=MAKELPARAM(int((greenSwatch.X+greenSwatch.Width*0.5f)*pop.scale),int((greenSwatch.Y+greenSwatch.Height*0.5f)*pop.scale));
                SendMessageW(pop.hwnd,WM_LBUTTONUP,0,lp);
            };
            click("left.color");
            require(textEditor.active,"applying Color from left toolbar keeps inline text active");
            CHARFORMAT2W cf={};cf.cbSize=sizeof(cf);
            studio_i18n::sendMessage(edit,EM_GETCHARFORMAT,SCF_SELECTION,(LPARAM)&cf);
            require(GetRValue(cf.crTextColor)==0x16&&GetGValue(cf.crTextColor)==0xA3&&GetBValue(cf.crTextColor)==0x4A,"inline text selection receives exact color");
            studio_ui::colorPopoverTestDriver()=[&](studio_ui::ColorPopover& pop){
                SendMessageW(pop.hwnd,WM_KEYDOWN,VK_ESCAPE,0);
            };
            click("left.color");
            require(textEditor.active,"canceling Color keeps inline text active");
            require(finishText(false),"cancel temporary inline edit cleanly");

            // 6. Shape fill menu preserves no-fill, transparency alpha, and cancel.
            const uint32_t savedFill=shapeFill;
            const bool savedFillOn=shapeFillEnabled;
            s.selected.clear();
            studio_ui::colorPopoverTestDriver()=[&](studio_ui::ColorPopover& pop){
                require(pop.opts.showNoFill&&pop.opts.showTransparency&&!pop.extraRects.empty(),"shapeFillMenu exposes no-fill, transparency, and pastel presets");
                pop.transparencyPercent=40;
                pop.selectTarget(-3);
            };
            shapeFillMenu();
            require(shapeFillEnabled&&(shapeFill&255u)==153u,"shapeFillMenu applies exact 40% transparency alpha");
            studio_ui::colorPopoverTestDriver()=[&](studio_ui::ColorPopover& pop){
                const RectF& nf=pop.noFillRect;
                LPARAM lp=MAKELPARAM(int((nf.X+nf.Width*0.5f)*pop.scale),int((nf.Y+nf.Height*0.5f)*pop.scale));
                SendMessageW(pop.hwnd,WM_LBUTTONUP,0,lp);
            };
            shapeFillMenu();
            require(!shapeFillEnabled,"shapeFillMenu applies no-fill");
            studio_ui::colorPopoverTestDriver()=[&](studio_ui::ColorPopover& pop){
                SendMessageW(pop.hwnd,WM_KEYDOWN,VK_ESCAPE,0);
            };
            shapeFillMenu();
            require(!shapeFillEnabled,"shapeFillMenu cancel leaves state unchanged");
            shapeFill=savedFill;shapeFillEnabled=savedFillOn;

            // 7. Legacy studio_i18n::chooseColor routes through the unified picker bridge.
            CHOOSECOLORW cc={};static COLORREF custom[16]={};
            cc.lStructSize=sizeof(cc);cc.hwndOwner=h;cc.lpCustColors=custom;cc.rgbResult=RGB(10,20,30);cc.Flags=CC_FULLOPEN|CC_RGBINIT;
            studio_ui::colorPopoverTestDriver()=[&](studio_ui::ColorPopover& pop){
                const RectF& purpleSwatch=pop.primaryRects[2]; // #7C3AED
                LPARAM lp=MAKELPARAM(int((purpleSwatch.X+purpleSwatch.Width*0.5f)*pop.scale),int((purpleSwatch.Y+purpleSwatch.Height*0.5f)*pop.scale));
                SendMessageW(pop.hwnd,WM_LBUTTONUP,0,lp);
            };
            require(studio_i18n::chooseColor(&cc)&&cc.rgbResult==RGB(0x7C,0x3A,0xED),"chooseColor bridge routes to unified picker");
            studio_ui::colorPopoverTestDriver()=[&](studio_ui::ColorPopover& pop){
                SendMessageW(pop.hwnd,WM_KEYDOWN,VK_ESCAPE,0);
            };
            require(!studio_i18n::chooseColor(&cc)&&cc.rgbResult==RGB(0x7C,0x3A,0xED),"chooseColor bridge cancel preserves rgbResult");

            // Clean up fixture so toolbar.png stays clean.
            s.doc=Document();drawingSettings.apply(s.doc);s.history.clear();s.selected.clear();s.input.bindDocument(s.doc.id());s.refresh();
            s.graphicsColor=savedGraphicsColor;
            rail.syncFromHost(true);
        }
        click("left.marquee");
        screenshot(dir+"/toolbar.png");
        std::ofstream(dir+"/left-toolbar-checks.json")<<R"({"canvas_clear":true,"direct_tools":true,"right_click":true,"double_click":true,"long_press":true,"escape":true,"shape_dispatch":true,"pattern_flyout":true,"pattern_bounds_clear":true,"pattern_back":true,"pattern_activation":true,"pattern_active_feedback":true,"left_color_slot":true,"color_popover_bounds":true,"color_preset_and_custom":true,"color_cancel_escape":true,"color_undo_selection_default":true,"color_inline_text":true,"color_fill_transparency":true,"choose_color_bridge":true})";
        s.dirty=false;PostQuitMessage(0);return;
    }
    {
        Bitmap icons(310,102,PixelFormat32bppARGB);Graphics graphics(&icons);auto dc=graphics.GetHDC();
        const int ids[]={58,49,57};
        for(int i=0;i<3;++i){
            DRAWITEMSTRUCT item={};item.CtlType=ODT_MENU;item.hDC=dc;item.itemData=1000+ids[i];item.rcItem={0,i*34,310,(i+1)*34};
            require(drawArrowMenuItem(&item),"render arc and electron-flow menu icons");
        }
        graphics.ReleaseHDC(dc);
        UINT count=0,bytes=0;GetImageEncodersSize(&count,&bytes);std::vector<uint8_t> storage(bytes);
        auto encoders=(ImageCodecInfo*)storage.data();GetImageEncoders(count,bytes,encoders);
        for(UINT i=0;i<count;++i)if(wcscmp(encoders[i].MimeType,L"image/png")==0)
            icons.Save(W(dir+"/mechanism-menu-icons.png").c_str(),&encoders[i].Clsid,0);
    }
    if(std::getenv("MOLECULE_STUDIO_ARROW_ICONS_ONLY")){s.dirty=false;PostMessageW(h,WM_CLOSE,0,0);return;}
    if(std::getenv("MOLECULE_STUDIO_OCSR_MODELESS_CHECK")){
        demo();s.activateCommand("chooseSelectionTool_Marquee");s.selected.clear();s.refresh();
        auto findDialog=[&](){struct Search{HWND owner,result;};Search search={h,nullptr};EnumThreadWindows(GetCurrentThreadId(),[](HWND window,LPARAM value)->BOOL{auto* search=reinterpret_cast<Search*>(value);wchar_t name[128]={};GetClassNameW(window,name,128);if(wcscmp(name,L"MoleculeStudioOcsrDialog")==0&&GetWindow(window,GW_OWNER)==search->owner){search->result=window;return FALSE;}return TRUE;},reinterpret_cast<LPARAM>(&search));return search.result;};
        openImageToStructure(L"");HWND dialog=findDialog();
        require(IsWindow(dialog)&&IsWindowVisible(dialog),"recognition window opens");
        require(IsWindowEnabled(h)&&IsWindowEnabled(canvas),"recognition window keeps canvas enabled");
        auto atom=s.doc.atoms().records().front().id;auto point=s.view().toDevice(s.doc.atoms().get(atom)->position);
        SetFocus(canvas);SendMessageW(canvas,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(int(point.x),int(point.y)));SendMessageW(canvas,WM_LBUTTONUP,0,MAKELPARAM(int(point.x),int(point.y)));
        require(!s.selected.empty(),"canvas selection works with recognition window open");
        auto before=s.doc.digest();openText(kInvalidObjectId,atom);require(textEditor.active,"canvas inline editor opens with recognition window open");
        textEditor.select(0,-1);SendMessageW(edit,EM_REPLACESEL,TRUE,(LPARAM)L"NO2");require(finishText(true),"canvas edits commit while recognition window stays open");
        require(s.doc.atomLabel(atom)=="NO2"&&IsWindow(dialog),"recognition window survives canvas editing");
        require(s.undo().ok()&&s.doc.digest()==before,"canvas undo works with recognition window open");
        DestroyWindow(dialog);require(!IsWindow(dialog)&&IsWindowEnabled(h),"closing recognition leaves canvas enabled");
        openImageToStructure(L"");dialog=findDialog();require(IsWindow(dialog)&&IsWindowEnabled(h),"recognition window can reopen without locking canvas");DestroyWindow(dialog);
        std::ofstream(dir+"/modeless-check.json")<<"{\"window_open\":true,\"canvas_enabled\":true,\"native_canvas_selection\":true,\"inline_edit_commit\":true,\"undo\":true,\"close_and_reopen\":true}";
        s.dirty=false;PostMessageW(h,WM_CLOSE,0,0);return;
    }

    require(s.doc.defaultFont()=="Arial"&&textEditor.nextFamily=="Arial","new document and editor default to the ACS 1996 Arial preset");
    {Document explicitId(123);require(explicitId.defaultFont()=="Times New Roman","explicit-id Document keeps the engine default; the App applies the ACS preset");}
    {
        // ChemDraw's default is Arial 10. New captions (text tool and bond-end
        // labels) and files imported without font metadata must follow it.
        s.doc=Document();drawingSettings.apply(s.doc);s.history.clear();s.selected.clear();s.input.bindDocument(s.doc.id());s.refresh();
        require(s.doc.defaultFont()=="Arial"&&std::abs(s.doc.defaultTextSize()-10)<1e-6,"ACS preset is Arial 10");
        textEditor.begin(kInvalidObjectId,kInvalidObjectId,Vec2(0,0));
        SendMessageW(edit,EM_REPLACESEL,TRUE,(LPARAM)L"Default font");require(textEditor.finish(true).ok(),"create caption with the default format");
        ObjectId caption=kInvalidObjectId;for(const auto& record:s.doc.texts().records())if(record.isAlive())caption=record.id;
        require(caption!=kInvalidObjectId&&!s.doc.runs(caption).empty()&&s.doc.runs(caption).front().fontName=="Arial","new caption is Arial");
        require(std::abs(textBaseSize(s.doc,caption)-10)<1e-6,"new caption is 10 pt");
        ObjectId left,right,bond;
        require(s.doc.addAtom(Vec2(0,30),6,&left).ok()&&s.doc.addAtom(Vec2(30,30),6,&right).ok()&&s.doc.addBond(left,right,&bond).ok(),"label fixture");
        s.refresh();openText(kInvalidObjectId,right);
        require(textEditor.family=="Arial"&&std::abs(textEditor.size-10)<1e-6,"bond-end label editor uses Arial 10");
        SendMessageW(edit,EM_REPLACESEL,TRUE,(LPARAM)L"cn");require(finishText(true),"commit lower-case cyano");
        require(s.doc.atomLabel(right)=="CN","bond-end cn is auto-cased to CN");
        require(static_cast<const Document&>(s.doc).extensions(ObjectRef(ObjectKind::Atom,right)).findValue("studio.nickname.fragment")!=nullptr,"CN is recognised as a functional group");
        s.selected={ObjectRef(ObjectKind::Atom,right)};
        auto original=s.doc.digest();
        SetWindowTextW(fontBox,L"Courier New");styleFromBox(fontBox,false);
        require(studioatom::runs(s.doc,right).front().fontName=="Courier New","font dropdown formats the selected CN label");
        require(textEditor.nextFamily=="Arial","editing a label preserves caption defaults");
        require(s.save(dir+"/styled-cn.cdxml",true).ok(),"save selected label font");
        Session reopened;require(reopened.open(dir+"/styled-cn.cdxml").ok(),"open selected label font");
        bool foundCN=false;
        for(auto& a:reopened.doc.atoms().records())if(a.isAlive()&&reopened.doc.atomLabel(a.id)=="CN"){
            auto styled=studioatom::runs(reopened.doc,a.id);foundCN=!styled.empty()&&styled.front().fontName=="Courier New";
        }
        require(foundCN,"CN font survives CDXML roundtrip");
        require(s.undo().ok()&&s.doc.digest()==original,"undo CN font");
        auto custom=drawingSettings;custom.captionFontName=L"Microsoft YaHei";custom.captionFontSize=13;
        custom.apply(s.doc);textEditor.nextFamily=s.doc.defaultFont();textEditor.nextSize=s.doc.defaultTextSize();
        textEditor.begin(kInvalidObjectId,kInvalidObjectId,Vec2(35,60));
        for(auto ch:std::wstring(L"Sample 中文"))SendMessageW(edit,WM_CHAR,ch,1);
        require(textEditor.finish(true).ok(),"commit typed caption");
        auto typed=s.selected.front().id;
        require(s.doc.texts().alive(typed)&&s.doc.texts().alive(typed)->format.fontName=="Microsoft YaHei"&&std::all_of(s.doc.runs(typed).begin(),s.doc.runs(typed).end(),[](const TextRun& r){return r.fontName=="Microsoft YaHei";}),"typed caption retains configured face");
        applyDrawingDefaults();
        auto expansion=functional_groups::prepareExpansion(s.doc,right);
        require(expansion.anchor!=kInvalidObjectId&&expansion.graph&&expansion.graph->atoms().size()>=2,"cyano expands to a nitrile");
        const std::string bare="<CDXML><page id=\"1\"><fragment id=\"2\"><n id=\"3\" p=\"0 0\" Element=\"6\"/></fragment></page></CDXML>";
        Session imported;require(persistence::readCdxml(bare,imported.doc).ok(),"import CDXML without font metadata");
        require(imported.doc.defaultFont()=="Arial"&&std::abs(imported.doc.defaultTextSize()-10)<1e-6,"imported file without fonts follows the ChemDraw Arial 10 default");
        std::ofstream(dir+"/default-text-checks.json")<<"{\"caption_font\":\"Arial\",\"caption_size\":10,\"bond_end_font\":\"Arial\",\"bond_end_size\":10,\"cyano_auto_case\":true,\"import_default_font\":\"Arial\"}";
    }
    {
        // Formatting buttons act on the selected text object (and text inside a
        // selected group) without entering the inline editor; each click is one
        // undoable command.
        s.doc=Document();drawingSettings.apply(s.doc);s.history.clear();s.selected.clear();s.input.bindDocument(s.doc.id());s.refresh();
        ObjectId first,second,atom;
        require(s.doc.addText(Vec2(0,80),12,"Format me",&first).ok()&&s.doc.addText(Vec2(0,100),12,"And me",&second).ok(),"text format fixture");
        require(s.doc.addAtom(Vec2(0,120),6,&atom).ok(),"text group fixture atom");
        s.refresh();s.selected={ObjectRef(ObjectKind::Text,first)};
        auto before=s.doc.digest();
        execute(Button("","加粗","","@flag",kBold));
        require(!s.doc.runs(first).empty()&&(s.doc.runs(first).front().flags&kBold)!=0,"bold applies to the selected text object");
        require(s.undo().ok()&&s.doc.digest()==before,"selected text formatting undo");
        execute(Button("","斜体","","@flag",kItalic));require((s.doc.runs(first).front().flags&kItalic)!=0,"italic applies to the selected text object");
        execute(Button("","下划线","","@flag",kUnderline));require((s.doc.runs(first).front().flags&kUnderline)!=0,"underline applies to the selected text object");
        execute(Button("","下标","","@flag",kSubscript));require((s.doc.runs(first).front().flags&kSubscript)!=0,"subscript applies to the selected text object");
        execute(Button("","上标","","@flag",kSuperscript));require((s.doc.runs(first).front().flags&kSuperscript)!=0&&(s.doc.runs(first).front().flags&kSubscript)==0,"superscript replaces subscript");
        size_t history=s.history.entries();
        execute(Button("","增大字号","","@size",1));
        require(std::abs(textBaseSize(s.doc,first)-13)<1e-6,"size button grows the selected text from its inherited size");
        require(s.history.entries()==history+1,"size change is one undo step");
        execute(Button("","左对齐","","@textalign",1));
        require(s.doc.texts().get(first)->format.align==1,"alignment applies to the selected text object");
        require(applyTextColor(0xDC1E1EFFu).ok()&&s.doc.texts().get(first)->format.colorRGBA==0xDC1E1EFFu,"color applies to the selected text object");
        studio_i18n::setWindowText(fontBox,L"Times New Roman");styleFromBox(fontBox,false);
        require(s.doc.texts().get(first)->format.fontName=="Times New Roman"&&s.doc.runs(first).front().fontName=="Times New Roman","font dropdown applies to the selected text object");
        studio_i18n::setWindowText(sizeBox,L"14");styleFromBox(sizeBox,false);
        require(std::abs(textBaseSize(s.doc,first)-14)<1e-6,"size dropdown applies to the selected text object");
        s.selected={ObjectRef(ObjectKind::Text,first),ObjectRef(ObjectKind::Text,second)};execute(Button("","编组","","@group"));
        require(!s.doc.groups().records().empty(),"text fixture group created");
        ObjectId group=kInvalidObjectId;for(const auto& record:s.doc.groups().records())if(record.isAlive())group=record.id;
        s.selected={ObjectRef(ObjectKind::Group,group)};before=s.doc.digest();
        execute(Button("","加粗","","@flag",kBold));
        require((s.doc.runs(first).front().flags&kBold)!=0&&(s.doc.runs(second).front().flags&kBold)!=0,"formatting reaches every text inside a selected group");
        require(s.undo().ok()&&s.doc.digest()==before,"group text formatting undo");
        std::ofstream(dir+"/text-format-checks.json")<<"{\"object_bold\":true,\"object_italic\":true,\"object_underline\":true,\"object_subscript\":true,\"object_superscript\":true,\"object_size\":true,\"object_align\":true,\"object_color\":true,\"object_font_dropdown\":true,\"object_size_dropdown\":true,\"group_text\":true,\"undo\":true}";
    }
    // First run (no saved Ribbon keys) shows the expanded toolbar; a stored
    // Compact/Pinned preference is still honored.
    {
        std::wstring probe=W(dir+"/ribbon-default.ini");DeleteFileW(probe.c_str());
        loadRibbon(probe);require(!ribbonCompact&&ribbonPinned&&ribbonVisible,"first run opens the expanded toolbar");
        WritePrivateProfileStringW(L"Ribbon",L"Compact",L"1",probe.c_str());
        WritePrivateProfileStringW(L"Ribbon",L"Pinned",L"0",probe.c_str());
        loadRibbon(probe);require(ribbonCompact&&!ribbonPinned&&!ribbonVisible,"a saved compact preference is honored");
        DeleteFileW(probe.c_str());loadRibbon();
        std::ofstream(dir+"/ribbon-default-checks.json")<<"{\"first_run_expanded\":true,\"saved_preference_honored\":true}";
    }
    // The responsive-layout assertions below describe the expanded ribbon.
    ribbonCompact=false;ribbonVisible=true;layout();
    demo();
    {
        render();auto digest=s.doc.digest();auto before=resizeLayouts;
        SendMessageW(h,WM_ENTERSIZEMOVE,0,0);
        for(int i=0;i<60;++i)SendMessageW(h,WM_SIZE,SIZE_RESTORED,MAKELPARAM(width+i,height+i));
        require(resizeLayouts==before&&resizePending,"native resize burst coalesces without layout or rendering");
        SendMessageW(h,WM_TIMER,71,0);require(resizeLayouts==before+1&&!resizePending,"resize timer performs one layout");
        auto previews=resizePreviews;InvalidateRect(canvas,0,FALSE);UpdateWindow(canvas);
#ifdef MOLECULE_STUDIO_DX11
        require(resizePreviews>previews,"native resize uses last completed frame instead of GPU target rebuild");
#endif
        SendMessageW(h,WM_EXITSIZEMOVE,0,0);require(!liveSizing&&!resizePending&&resizeLayouts==before+2,"resize exit always flushes final exact layout");
        require(s.doc.digest()==digest,"resize preview preserves document");
        std::ofstream(dir+"/resize-coalescing.json")<<"{\"burst_messages\":60,\"burst_layouts\":0,\"timer_layouts\":1,\"cached_preview\":true,\"final_layout\":true,\"document_preserved\":true}";
    }
    if(GetEnvironmentVariableW(L"MOLECULE_STUDIO_RESIZE_CHECK_ONLY",nullptr,0)){s.dirty=false;PostMessageW(h,WM_CLOSE,0,0);return;}
    {
        const char* ids[]={"textalign0","textalign1","textalign2","textalign3","align0","align1","align2","align3","align4","align5","distH","distV","group","ungroup","merge","rotate","flipH","flipV","front","back","layerUp","layerDown","sizeUp","sizeDown"};
        const char* labels[]={"文字左对齐","文字居中","文字右对齐","两端对齐","左对齐","水平居中","右对齐","顶部对齐","垂直居中","底部对齐","水平分布","垂直分布","编组","解组","合并","旋转","水平翻转","垂直翻转","置于顶层","置于底层","前移一层","后移一层","增大字号","减小字号"};
        Bitmap sheet(720,240,PixelFormat32bppARGB);Graphics g(&sheet);g.Clear(white);g.SetSmoothingMode(SmoothingModeAntiAlias);g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
        for(int i=0;i<24;++i){float x=float(i%8)*90,y=float(i/8)*80;icon(g,ids[i],RectF(x+12,y+8,28,28),ink);icon(g,ids[i],RectF(x+54,y+14,17,17),ink);txt(g,labels[i],RectF(x,y+44,90,20),10,ink,false,true);}
        UINT count=0,bytes=0;GetImageEncodersSize(&count,&bytes);std::vector<uint8_t> storage(bytes);auto encoders=(ImageCodecInfo*)storage.data();GetImageEncoders(count,bytes,encoders);for(UINT i=0;i<count;++i)if(wcscmp(encoders[i].MimeType,L"image/png")==0)sheet.Save(W(dir+"/utility-icons.png").c_str(),&encoders[i].Clsid,0);
    }
    // Render actual owner-drawn menu rows off screen, covering every preset.
    int rows=int(arrows::arrowPresetCount());HDC screen=GetDC(h);HDC memory=CreateCompatibleDC(screen);
    HBITMAP surface=CreateCompatibleBitmap(screen,1040,((rows+2)/3+2)*36);HGDIOBJ old=SelectObject(memory,surface);
    RECT all={0,0,1040,((rows+2)/3+2)*36};FillRect(memory,&all,(HBRUSH)GetStockObject(WHITE_BRUSH));
    for(int i=0;i<4;++i){DRAWITEMSTRUCT item={};item.CtlType=ODT_MENU;item.hDC=memory;item.itemData=900+i;item.rcItem={i*260,0,(i+1)*260,34};require(drawArrowMenuItem(&item),"category preview");}
    // Use the actual popup to distinguish selectable presets from older file IDs.
    HMENU menu=createArrowMenu();std::set<UINT> choices;
    std::function<void(HMENU)> collect=[&](HMENU parent){
        for(int pos=0;pos<GetMenuItemCount(parent);++pos){
            if(auto child=GetSubMenu(parent,pos)){collect(child);continue;}
            UINT command=GetMenuItemID(parent,pos);
            if(command>=1000&&command<2000)choices.insert(command-1000);
        }
    };
    collect(menu);DestroyMenu(menu);
    require(choices==std::set<UINT>{8,9,10,11,12,13,14,15,32,38,39,40,49,57,58},"all arrow menu choices present");
    for(int i=0;i<rows;++i){auto& preset=arrows::arrowPresets()[i];DRAWITEMSTRUCT item={};item.CtlType=ODT_MENU;item.hDC=memory;item.itemData=1000+preset.presetId;int x=i%3*340,y=(i/3+1)*36;item.rcItem={x,y,x+330,y+34};require(drawArrowMenuItem(&item),"arrow preview row");
        if(preset.implemented){
            const bool legacyArc=!choices.count(preset.presetId)&&preset.family==arrows::ArrowFamily::Arc;
            const auto& expected=legacyArc?*arrows::presetById(58):preset;
            chooseArrowPreset(preset.presetId);invalidate(false);
            if(s.entries[s.activeIndex].command!=expected.sourceCommand)
                throw std::runtime_error("arrow preset "+std::to_string(preset.presetId)+" selected "+s.entries[s.activeIndex].command+"; expected "+expected.sourceCommand);
            bool matched=false;for(const auto& group:groups)for(const auto& b:group.items)if(b.id=="chooseArrowTool_Large_Solid")matched=b.cmd==expected.sourceCommand;require(matched&&arrowPreset==expected.presetId,"toolbar follows selected arrow");}}
    {Bitmap preview(surface,nullptr);UINT count=0,bytes=0;GetImageEncodersSize(&count,&bytes);std::vector<uint8_t> storage(bytes);auto encoders=(ImageCodecInfo*)storage.data();GetImageEncoders(count,bytes,encoders);for(UINT i=0;i<count;++i)if(wcscmp(encoders[i].MimeType,L"image/png")==0)preview.Save(W(dir+"/arrow-previews.png").c_str(),&encoders[i].Clsid,0);}
    SelectObject(memory,old);DeleteObject(surface);DeleteDC(memory);ReleaseDC(h,screen);
    for(int w:{800,1100,1500}){
        scale=1;SetWindowPos(h,0,0,0,w,900,SWP_NOMOVE|SWP_NOZORDER);layout();
        for(const auto& b:quick){if(b.r.X<-1000.f)continue;require(b.r.Y>=kTabRowY&&b.r.GetBottom()<=kTabRowY+kTabRowH,"file actions share the title row below the tab band");for(const auto& control:windowControls)require(!b.r.IntersectsWith(control.r),"file actions clear caption controls");}
        for(const auto& group:groups){for(const auto& b:group.items){if(b.r.X<-1000.f)continue;require(b.r.X>=0&&b.r.GetRight()<=width+1,"tools in client bounds");}for(const auto& b:chemistryQuick)require(!b.r.IntersectsWith(group.r),"chemistry actions clear groups");}
        POINT origin={0,0};ClientToScreen(h,&origin);auto hit=[&](int x,int y){return SendMessageW(h,WM_NCHITTEST,0,MAKELPARAM(origin.x+x,origin.y+y));};
        require(hit(50,16)==HTCAPTION,"custom title drags window");require(hit(2,height/2)==HTLEFT,"resize border retained");
        RectF action;for(const auto& b:quick)if(b.id=="fileMenu")action=b.r;require(hit(int(action.X+10),int(action.Y+10))==HTCLIENT,"file action remains clickable");
        screenshot(dir+"/shell-"+std::to_string(w)+".png");
    }
    scale=2;SetWindowPos(h,0,0,0,2600,1800,SWP_NOMOVE|SWP_NOZORDER);layout();screenshot(dir+"/shell-dpi200.png");
    require(quick.back().r.GetRight()<windowControls.front().r.X,"DPI-scaled caption clear");
    scale=1;ShowWindow(h,SW_MAXIMIZE);layout();RECT client;GetClientRect(h,&client);POINT origin={0,0};ClientToScreen(h,&origin);MONITORINFO monitor={};monitor.cbSize=sizeof(monitor);GetMonitorInfoW(MonitorFromWindow(h,MONITOR_DEFAULTTONEAREST),&monitor);
    {std::ofstream log(dir+"/maximize.txt");log<<origin.x<<","<<origin.y<<" client="<<client.right<<","<<client.bottom<<" work="<<monitor.rcWork.left<<","<<monitor.rcWork.top<<","<<monitor.rcWork.right<<","<<monitor.rcWork.bottom;}
    require(origin.x==monitor.rcWork.left&&origin.y==monitor.rcWork.top&&client.right==monitor.rcWork.right-monitor.rcWork.left&&client.bottom==monitor.rcWork.bottom-monitor.rcWork.top,"maximized window respects work area");
    screenshot(dir+"/shell-maximized.png");ShowWindow(h,SW_RESTORE);
    auto clickControl=[&](size_t i){auto r=windowControls[i].r;SendMessageW(h,WM_LBUTTONUP,0,MAKELPARAM(int((r.X+r.Width*.5f)*scale),int((r.Y+r.Height*.5f)*scale)));};
    layout();clickControl(1);require(IsZoomed(h),"custom maximize button");clickControl(1);require(!IsZoomed(h),"custom restore button");
    clickControl(0);require(IsIconic(h),"custom minimize button");ShowWindow(h,SW_RESTORE);
    auto clickTab=[&](int i){auto r=ribbonTabs[i].r;SendMessageW(h,WM_LBUTTONUP,0,MAKELPARAM(int((r.X+r.Width*.5f)*scale),int((r.Y+r.Height*.5f)*scale)));require(ribbonTab==i,"tab click changes ribbon");};
    auto digest=s.doc.digest();auto selection=s.selected;int tool=s.activeIndex;
    for(int dpi:{1,2})for(int width:{800,1100,1500}){
        scale=float(dpi);SetWindowPos(h,0,0,0,width*dpi,900*dpi,SWP_NOMOVE|SWP_NOZORDER);layout();
        for(int tab=0;tab<4;++tab){clickTab(tab);require(s.doc.digest()==digest&&s.selected==selection&&s.activeIndex==tool,"tab switch preserves document selection and tool");
            require(bool(GetWindowLongPtrW(fontBox,GWL_STYLE)&WS_VISIBLE)==(tab==2)&&bool(GetWindowLongPtrW(sizeBox,GWL_STYLE)&WS_VISIBLE)==(tab==2),"font and size controls appear only on text tab");
            if(tab==2){
                RECT field,swatch;GetWindowRect(fontBox,&field);GetWindowRect(colorBox,&swatch);
                MapWindowPoints(nullptr,h,(POINT*)&field,2);MapWindowPoints(nullptr,h,(POINT*)&swatch,2);
                require(swatch.right<=this->width&&field.left>this->width/2,"font controls dock at right");
                for(const auto& group:visibleGroups())for(const auto& button:group.items)
                    require(button.r.GetRight()*scale<=field.left+1||button.r.GetBottom()*scale<=field.top+1,"font controls clear text ribbon buttons");
            }
            for(const auto& group:visibleGroups())for(const auto& b:group.items){require(b.r.GetRight()*scale<=this->width+1&&b.r.GetBottom()*scale<top,"expanded ribbon stays inside window");if(b.cmd.compare(0,6,"choose")==0)require(b.enabled,"expanded tool is implemented");}
            if(dpi==1||width==1100)screenshot(dir+"/tab-"+std::to_string(tab)+"-"+std::to_string(width)+"-dpi"+std::to_string(dpi)+".png");
        }
    }
    scale=1;SetWindowPos(h,0,0,0,1100,900,SWP_NOMOVE|SWP_NOZORDER);layout();clickTab(1);
    int arrowCards=0,flatArrows=0,formatButtons=0;for(const auto& group:graphicsGroups)for(const auto& b:group.items){if(b.id=="graphics.arrowStyle"){++arrowCards;require(group.r.Width>=120&&group.r.Height>=96,"current-arrow preview has a full-size ribbon card");}if(b.id=="graphics.width"||b.id=="graphics.color")++formatButtons;if(arrows::presetByCommand(b.cmd))++flatArrows;}
    require(formatButtons==2,"independent width and color controls");
    require(arrowCards==1&&flatArrows==0,"graphics tab uses one arrow picker instead of flat style buttons");
    for(const char* command:{"chooseArrowTool_Medium_Equilibrium","chooseArrowTool_FreeArc"}){auto preset=arrows::presetByCommand(command);require(preset!=nullptr,"preview fixture preset");chooseArrowPreset(preset->presetId);invalidate(false);require(arrowPreset==preset->presetId,"large preview tracks chosen style");screenshot(dir+"/arrow-card-"+std::to_string(preset->presetId)+".png");}
    std::ofstream(dir+"/arrow-card-checks.json")<<"{\"single_picker\":true,\"no_flat_style_buttons\":true,\"large_preview\":true,\"style_sync\":true}";
    auto clickCommand=[&](const std::string& command,int arg=0){for(const auto& group:visibleGroups())for(const auto& b:group.items)if(b.cmd==command&&b.arg==arg){auto r=b.r;SendMessageW(h,WM_LBUTTONUP,0,MAKELPARAM(int((r.X+r.Width*.5f)*scale),int((r.Y+r.Height*.5f)*scale)));return;}require(false,"expanded command exists");};
    clickCommand("chooseDrawingTool_Rectangle_Hollow");require(s.entries[s.activeIndex].command=="chooseDrawingTool_Rectangle_Hollow","graphics tab dispatches drawing tool");
    ObjectId text;s.doc.addText(Vec2(0,100),12,"Ribbon text",&text);s.refresh();s.selected={ObjectRef(ObjectKind::Text,text)};digest=s.doc.digest();
    clickTab(2);clickCommand("@flag",kBold);require((s.doc.runs(text).front().flags&kBold)!=0,"text tab applies bold");require(s.undo().ok()&&s.doc.digest()==digest,"text ribbon format undo");
    openText(text);require(textEditor.active&&textEditor.family=="Arial","inline text uses new document default");clickTab(0);clickTab(2);require(!textEditor.active&&fullText(s.doc,text)=="Ribbon text","tab switch commits inline text without losing content");
    s.doc.setDefaultFont("Arial");s.refresh();openText(text);require(textEditor.family=="Arial","existing text inherits its original document font");finishText(false);s.doc.setDefaultFont("Times New Roman");s.refresh();
    require(s.save(dir+"/default-font.r62doc").ok(),"save font default");Session reloaded;require(reloaded.open(dir+"/default-font.r62doc").ok()&&reloaded.doc.defaultFont()=="Times New Roman","saved document retains font default");
    {Session imported;require(persistence::readCdxml(projectBenzeneXml(),imported.doc).ok()&&imported.doc.defaultFont()=="Arial","imported explicit font remains Arial");}
    textEditor.nextFamily="Arial";s.dirty=false;execute(Button("","新建","","@new"));require(s.doc.defaultFont()=="Arial"&&textEditor.nextFamily=="Arial","new command resets default font");
    std::ofstream(dir+"/font-checks.json")<<"{\"default_font\":\"Arial\",\"text_tab_only\":true,\"new_document_reset\":true,\"native_roundtrip\":true,\"existing_fonts_preserved\":true}";
    clickTab(0);
    graphicStyleCheck(dir);
    cdxmlColorCheck(dir);
    checkCaptureFeedback();
    std::ofstream(dir+"/tab-checks.json")<<"{\"tabs\":4,\"click_dispatch\":true,\"preserves_document_selection_tool\":true,\"all_tools_implemented\":true,\"responsive_and_dpi\":true,\"graphics_tool\":true,\"text_format_undo\":true,\"inline_editor_preserved\":true}";
    std::ofstream(dir+"/checks.json")<<"{\"arrow_previews\":true,\"arrow_toolbar_selection\":true,\"custom_caption\":true,\"caption_actions\":true,\"resize\":true,\"maximized_work_area\":true,\"responsive_layout\":true,\"dpi200\":true}";
    s.dirty=false;PostMessageW(h,WM_CLOSE,0,0);
}
