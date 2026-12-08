#pragma once
static void checkStructurePerspective(App& app,const std::string& dir){
    auto& s=app.s;auto require=[](bool ok,const char* why){if(!ok)throw std::runtime_error(std::string("structure perspective: ")+why);};
    Document d;std::vector<ObjectId> ids;std::vector<ObjectId> bonds;
    for(int i=0;i<6;++i){ObjectId id;d.addAtom(direction(i*60)*32,6,&id);ids.push_back(id);}
    for(int i=0;i<6;++i){ObjectId id;d.addBond(ids[i],ids[(i+1)%6],&id);if(i%2==0)d.setBondOrder(id,BondOrder::Double);bonds.push_back(id);}
    ObjectId other;d.addAtom(Vec2(140,80),8,&other);
    s.cancel();s.doc=d;s.history.clear();s.selected.clear();s.input.bindDocument(s.doc.id());s.refresh();s.fit();
    app.execute(Button("test.perspective","结构透视","perspective","@perspective"));require(app.perspectiveTool,"toolbar activation");
    for(auto id:ids)s.selected.push_back(ObjectRef(ObjectKind::Atom,id));
    auto p=s.view().toDevice(d.atoms().alive(ids[0])->position);auto target=p+Vec2(0,1.05/(.020*s.view().docPerDevice()));
    auto send=[&](UINT m,Vec2 v,WPARAM mod=0){SendMessageW(app.canvas,m,mod,MAKELPARAM(int(std::lround(v.x)),int(std::lround(v.y))));};
    auto before=s.doc.digest();send(WM_LBUTTONDOWN,p);require(app.perspectiveDragging&&app.perspectiveAtoms.size()==6,"pick expands just the connected ring");send(WM_MOUSEMOVE,target,MK_LBUTTON|MK_SHIFT);
    require(s.doc.digest()==before&&s.history.cursor()==0,"preview leaves live model and history unchanged");require(app.perspectiveYaw==0,"Shift locks axis");
    app.perspectiveScene();
    Document expected=s.doc;require(structure_perspective::tilt(expected,app.perspectiveAtoms,app.perspectivePivot,app.perspectiveYaw,app.perspectivePitch).ok(),"reference tilt");
    for(const auto& point:app.perspectivePreview->atoms)if(point.selected){
        bool matched=false;for(auto id:ids)if(length(expected.atoms().alive(id)->position-point.projected)<1e-8)matched=true;
        require(matched,"interactive projection agrees with committed coordinates");
    }
    const auto preview=expected.digest();send(WM_LBUTTONUP,target,MK_SHIFT);require(!app.transformDragging&&s.doc.digest()==preview&&s.history.cursor()==1,"preview equals one atomic commit");
    require(s.doc.atoms().alive(other)->position==d.atoms().alive(other)->position,"unselected molecule stays fixed");
    double minY=1e9,maxY=-1e9;int bold=0,doubles=0;
    for(auto id:ids){auto a=s.doc.atoms().alive(id);minY=std::min(minY,a->position.y);maxY=std::max(maxY,a->position.y);}
    for(auto id:bonds){auto b=s.doc.bonds().alive(id);doubles+=b->order==BondOrder::Double;bold+=b->display==BondDisplay::Bold;}
    require(maxY-minY<40&&bold>=1&&bold<=3&&doubles==3,"flattening, near-side bold and double bonds");
    int boldInk=0;for(const auto& ink:s.scene.primitives())if(ink.source.kind==ObjectKind::Bond&&ink.style.strokeWidth>d.defaultLineWidth()*1.5)++boldInk;require(boldInk>=bold,"bold metadata reaches actual rendered strokes");
    auto reversed=s.doc;std::set<ObjectId> ringIds(ids.begin(),ids.end());require(structure_perspective::tilt(reversed,ringIds,app.perspectivePivot,0,-app.perspectivePitch).ok(),"reverse tilt");for(auto id:ids)require(length(reversed.atoms().alive(id)->position-d.atoms().alive(id)->position)<1e-8,"depth preserves reversibility across gestures");
    for(auto id:ids)require(s.doc.extensions(ObjectRef(ObjectKind::Atom,id)).findValue("studio.atom.z")!=nullptr,"standard xyz depth");
    require(app.canvasCursorId(s.view().toDevice(Vec2(500,500)))==32512,"arrow outside selection");
    require(app.canvasCursorId(s.view().toDevice(app.perspectivePivot))==32649,"hand inside selection");
    auto after=s.doc.digest();require(s.undo().ok()&&s.doc.digest()==before,"undo exact source");require(s.undo(true).ok()&&s.doc.digest()==after,"redo exact result");
    require(s.save(dir+"/structure-perspective.r62doc",false).ok(),"native save");Session reopen;require(reopen.open(dir+"/structure-perspective.r62doc").ok()&&reopen.doc.digest()==after,"native persistence including depth and bold");
    require(s.save(dir+"/structure-perspective.cdxml",true).ok(),"CDXML export");Session xml;require(xml.open(dir+"/structure-perspective.cdxml").ok(),"CDXML reopen");int xmlBold=0;for(auto& b:xml.doc.bonds().records())if(b.isAlive())xmlBold+=b.display==BondDisplay::Bold;require(xmlBold==bold,"CDXML drawing metadata round trip");
    p=s.view().toDevice(s.doc.atoms().alive(ids[0])->position);send(WM_LBUTTONDOWN,p);send(WM_MOUSEMOVE,p+Vec2(28,22),MK_LBUTTON);SendMessageW(app.canvas,WM_KEYDOWN,VK_ESCAPE,0);require(!app.transformDragging&&s.doc.digest()==after,"Esc cancels without changes");
    for(auto key:{VK_ESCAPE,VK_SPACE})for(bool drag:{false,true}){
        app.execute(Button("test.perspective","结构透视","perspective","@perspective"));
        s.selected.clear();for(auto id:ids)s.selected.emplace_back(ObjectKind::Atom,id);
        if(drag){send(WM_LBUTTONDOWN,p);send(WM_MOUSEMOVE,p+Vec2(18,12),MK_LBUTTON);require(app.perspectiveDragging,"perspective gesture before keyboard exit");}
        SendMessageW(app.canvas,WM_KEYDOWN,key,0);
        require(!app.perspectiveTool&&!app.perspectiveDragging&&!app.transformDragging&&GetCapture()!=app.canvas&&s.entries[s.activeIndex].command=="chooseSelectionTool_Marquee","Space and Escape return to marquee");
        require(s.doc.digest()==after,"keyboard exit leaves committed drawing intact");
    }
    // Standard native file produced by the installed ChemDraw, including xyz.
    if(const char* sample=std::getenv("MOLECULE_STUDIO_NATIVE_PERSPECTIVE")){Session native;require(native.open(sample).ok(),"open actual ChemDraw perspective");require(native.save(dir+"/native-roundtrip.cdxml",true).ok(),"write actual ChemDraw perspective back");}
    if(const char* sample=std::getenv("MOLECULE_STUDIO_CLEANUP_SAMPLE")){
        Session input;require(input.open(sample).ok(),"open 2D cleanup fixture");
        s.doc=input.doc;s.history.clear();s.selected=s.all();s.refresh();
        auto bounds=studioio::selectionBounds(s);
        auto before=s.doc.digest();
        app.conformer3D();require(s.doc.digest()!=before,app.status.c_str());
        require(app.perspectiveTool,"cleanup activates rotation");
        Document copy;require(studioio::append(s.doc,copy,s.all(),Vec2(45,20),nullptr).ok(),"copy cleanup for clipboard");
        for(const auto& bond:copy.bonds().records())if(bond.isAlive()){
            auto flag=copy.extensions(ObjectRef(ObjectKind::Bond,bond.id)).findValue("pst.attr.ShowPerspective");
            require(flag&&*flag=="yes","copied bonds retain depth shading");
        }
        if(std::getenv("MOLECULE_STUDIO_EDIT_SHADE")){
            auto original=s.doc;auto atom=s.doc.atoms().records().front().id;
            s.doc.setAtomPosition(atom,s.doc.atoms().alive(atom)->position+Vec2(4,7));s.refresh();s.fit();
            std::set<uint32_t> colors;
            for(auto& ink:s.scene.primitives())if(ink.source.kind==ObjectKind::Bond&&ink.style.stroke.enabled)colors.insert(ink.style.stroke.rgba);
            require(colors.size()>1,"partially edited conformer retains distinct depth shades");
            s.selected=s.all();app.screenshot(dir+"/edited-five-rings.png");
            require(s.save(dir+"/edited-depth.cdxml",true).ok(),"save edited shading");
            Session loaded;require(loaded.open(dir+"/edited-depth.cdxml").ok(),"open edited shading");
            require(loaded.doc.extensions(ObjectRef(ObjectKind::Atom,loaded.doc.atoms().records().front().id)).findValue("pst.attr.MoleculeStudioDisplayZ"),"restore the display depth");
            s.doc=original;s.refresh();
        }
        {
            Session explicitBlack;explicitBlack.doc=s.doc;
            for(const auto& b:explicitBlack.doc.bonds().records())if(b.isAlive())
                explicitBlack.doc.extensions(ObjectRef(ObjectKind::Bond,b.id)).set("studio.color.override","255");
            explicitBlack.refresh();
            std::set<uint32_t> shades;
            for(const auto& p:explicitBlack.scene.primitives())if(p.source.kind==ObjectKind::Bond&&p.style.stroke.enabled)shades.insert(p.style.stroke.rgba);
            require(shades.size()>1,"explicit black ink retains depth shading");
        }
        auto geometry=s.doc.digest();
        require(s.move(s.all(),Vec2(25,10)).ok(),"translate the cleaned molecule");
        for(const auto& atom:s.doc.atoms().records())if(atom.isAlive())
            require(s.doc.extensions(ObjectRef(ObjectKind::Atom,atom.id)).findValue("studio.atom.z"),"whole-molecule translation preserves Z");
        std::set<uint32_t> shades;
        for(const auto& ink:s.scene.primitives())if(ink.source.kind==ObjectKind::Bond && ink.style.stroke.enabled)
            shades.insert(ink.style.stroke.rgba);
        require(shades.size()>1,"translated 3D bonds retain distinct shades");
        if(std::getenv("MOLECULE_STUDIO_VERIFY_DEPTH_PNG")){
            s.selected=s.all();require(app.copySelectionPng().ok(),"copy shaded structure as PNG");
            require(OpenClipboard(app.h),"read copied PNG");
            auto memory=GetClipboardData(RegisterClipboardFormatW(L"PNG"));
            auto bytes=memory?GlobalLock(memory):nullptr;
            if(bytes){std::ofstream out(dir+"/clipboard.png",std::ios::binary);out.write(static_cast<const char*>(bytes),GlobalSize(memory));GlobalUnlock(memory);}
            CloseClipboard();require(bytes!=nullptr,"PNG clipboard payload");
        }
        require(s.undo().ok()&&s.doc.digest()==geometry,"undo rigid translation");
        auto after=studioio::selectionBounds(s);
        require(length(bounds.min+bounds.max-after.min-after.max)<2,"cleanup stays in place");
        require(s.save(dir+"/cleaned.cdxml",true).ok(),"export cleaned 3D structure");
        Session restored;require(restored.open(dir+"/cleaned.cdxml").ok(),"read exported cleanup");
        for(const auto& b:restored.doc.bonds().records())if(b.isAlive()){
            auto flag=restored.doc.extensions(ObjectRef(ObjectKind::Bond,b.id)).findValue("pst.attr.ShowPerspective");
            require(flag&&*flag=="yes","depth shading survives export");
        }
        require(s.undo().ok()&&s.doc.digest()==before,"undo cleanup exactly");
        require(s.undo(true).ok(),"redo cleanup");
        app.conformer3D();
        require(length(studioio::selectionBounds(s).min-after.min)<1,"repeated cleanup retains view");
    }
    app.perspectiveTool=false;s.selected.clear();s.fit();app.screenshot(dir+"/structure-perspective.png");
    if(const char* fixture=std::getenv("MOLECULE_STUDIO_THREE_DRAG")){
        require(s.open(fixture).ok(),"open three molecule fixture");s.selected.clear();s.fit();
        std::vector<std::vector<ObjectId>> parts;std::set<ObjectId> seen;
        for(const auto& atom:s.doc.atoms().records())if(atom.isAlive()&&seen.insert(atom.id).second){
            std::vector<ObjectId> part{atom.id};
            for(size_t i=0;i<part.size();++i)for(auto bid:s.doc.incidentBonds(part[i])){
                auto b=s.doc.bonds().alive(bid);auto id=b->beginAtom==part[i]?b->endAtom:b->beginAtom;
                if(seen.insert(id).second)part.push_back(id);
            }
            parts.push_back(part);
        }
        auto bounds=[&](const std::vector<ObjectId>& part){auto pt=s.doc.atoms().alive(part.front())->position;Box box(pt,pt);for(auto id:part)box.add(s.doc.atoms().alive(id)->position);return box;};
        std::sort(parts.begin(),parts.end(),[&](const std::vector<ObjectId>& a,const std::vector<ObjectId>& b){return bounds(a).min.x<bounds(b).min.x;});
        require(parts.size()==3,"three independent molecules");
        auto counts=[&](){
            app.render();int width=int(s.renderView.widthPx),height=int(s.renderView.heightPx);
            std::vector<uint8_t> pixels;require(app.gl->readPixels(0,0,width,height,&pixels).ok(),"read actual drag frame");
            std::vector<int> result;
            for(size_t side:{size_t(0),size_t(2)}){auto box=bounds(parts[side]);auto lo=s.view().toDevice(box.min),hi=s.view().toDevice(box.max);int count=0;
                for(int y=std::max(0,int(lo.y)-3);y<std::min(height,int(hi.y)+4);++y)for(int x=std::max(0,int(lo.x)-3);x<std::min(width,int(hi.x)+4);++x){
                    size_t pos=4*(size_t(height-1-y)*width+x);if(pixels[pos]<190&&pixels[pos+1]<190&&pixels[pos+2]<190)++count;
                }
                result.push_back(count);
            }return result;
        };
        for(bool tilt:{false,true}){
            app.perspectiveTool=tilt;s.selected.clear();for(auto id:parts[1])s.selected.push_back(ObjectRef(ObjectKind::Atom,id));
            auto xy=bounds(parts[1]);auto center=s.view().toDevice((xy.min+xy.max)*.5);auto baseline=counts();
            require(baseline[0]>150&&baseline[1]>150,"both neighbours visible before drag");
            send(WM_LBUTTONDOWN,center);require(tilt?app.perspectiveDragging:s.objectDragActive(),"middle drag started");
            for(int step=1;step<=8;++step){send(WM_MOUSEMOVE,center+Vec2(step*2,step*3),MK_LBUTTON);require(counts()==baseline,"stationary molecules retain all ink during drag");}
            send(WM_LBUTTONUP,center+Vec2(16,24));require(counts()==baseline,"stationary molecules retain all ink after release");
        }
        app.perspectiveTool=false;
    }
    if(std::getenv("MOLECULE_STUDIO_TILT_TIMING")){
        const Document original=s.doc;
        std::ofstream times(dir+"/tilt-times.csv");times<<"mode,atoms,previous_preview_ms,new_preview_ms\n";
        for(int copies:{1,8})for(bool spatial:{false,true}){
            s.doc=Document();Session source;source.doc=original;
            if(!spatial)for(auto& atom:source.doc.atoms().records())if(atom.isAlive()){
                auto& bag=source.doc.extensions(ObjectRef(ObjectKind::Atom,atom.id));
                bag.erase("studio.atom.z");bag.erase("pst.attr.xyz");
            }
            if(!spatial)for(auto& b:source.doc.bonds().records())if(b.isAlive())
                source.doc.extensions(ObjectRef(ObjectKind::Bond,b.id)).erase("pst.attr.ShowPerspective");
            for(int i=0;i<copies;++i)require(studioio::append(source.doc,s.doc,source.all(),Vec2(165*(i%4),140*(i/4)),nullptr).ok(),"populate timing fixture");
            s.refresh();s.selected=s.all();s.fit();app.perspectiveTool=true;
            auto box=studioio::selectionBounds(s);auto press=s.view().toDevice((box.min+box.max)*.5);
            require(app.beginStructurePerspective(press),"begin timing gesture");
            Session old;double oldMs=0,newMs=0;
            for(int i=0;i<18;++i){
                auto pixel=press+Vec2(i*2,i);app.updateStructurePerspective(pixel,0);
                auto t=App::now();old.doc=s.doc;structure_perspective::tilt(old.doc,app.perspectiveAtoms,app.perspectivePivot,app.perspectiveYaw,app.perspectivePitch);old.refresh();
                oldMs+=App::now()-t;t=App::now();app.perspectiveScene();newMs+=App::now()-t;
            }
            times<<(spatial?"3D":"2D")<<','<<app.perspectiveAtoms.size()<<','<<oldMs/18<<','<<newMs/18<<'\n';
            app.cancelSelectionTransform();
        }
        app.perspectiveTool=false;
    }
    if(std::getenv("MOLECULE_STUDIO_RECOVERY_CHECK")&&std::getenv("MOLECULE_STUDIO_DATA_DIR")){
        require(GetFileAttributesW(recovery::folder().c_str())==INVALID_FILE_ATTRIBUTES,"isolated recovery directory");
        recovery::put(L"count",1);auto original=s.doc.digest();
        require(recovery::snapshot(s)&&recovery::snapshot(s),"write timestamped recovery files");
        recovery::prune();WIN32_FIND_DATAW entry;auto dir=recovery::folder()+L"\\";
        HANDLE scan=FindFirstFileW((dir+L"*.molstudio").c_str(),&entry);
        require(scan!=INVALID_HANDLE_VALUE,"find recovery copy");auto file=dir+entry.cFileName;
        bool extra=FindNextFileW(scan,&entry);FindClose(scan);require(!extra,"enforce recovery count");
        Session reopened;require(reopened.open(U(file)).ok()&&reopened.doc.stats().aliveAtoms==s.doc.stats().aliveAtoms&&s.doc.digest()==original,"reopen native recovery document");
        const auto legacy=file.substr(0,file.find_last_of(L'.'))+L".r62doc";
        require(MoveFileW(file.c_str(),legacy.c_str())!=0,"prepare legacy snapshot");
        file=legacy;
        HANDLE aged=CreateFileW(file.c_str(),FILE_WRITE_ATTRIBUTES,0,nullptr,OPEN_EXISTING,0,nullptr);
        require(aged!=INVALID_HANDLE_VALUE,"open snapshot timestamp");FILETIME ft;GetSystemTimeAsFileTime(&ft);
        auto past=recovery::ticks(ft)-2ULL*864000000000ULL;ft.dwLowDateTime=DWORD(past);ft.dwHighDateTime=DWORD(past>>32);
        bool dated=SetFileTime(aged,nullptr,nullptr,&ft);CloseHandle(aged);require(dated,"age snapshot");
        recovery::put(L"days",0);recovery::prune();require(GetFileAttributesW(file.c_str())!=INVALID_FILE_ATTRIBUTES,"unlimited age");
        recovery::put(L"days",1);recovery::prune();require(GetFileAttributesW(file.c_str())==INVALID_FILE_ATTRIBUTES,"expired snapshot removed");
        HANDLE large=CreateFileW(file.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,0,nullptr);require(large!=INVALID_HANDLE_VALUE,"create size fixture");
        SetFilePointer(large,1048577,nullptr,FILE_BEGIN);bool sized=SetEndOfFile(large);CloseHandle(large);require(sized,"size fixture");
        recovery::put(L"mb",1);recovery::prune();require(GetFileAttributesW(file.c_str())==INVALID_FILE_ATTRIBUTES,"enforce space limit");
    }
    bool cut=false,tool=false;for(auto& b:app.groups[0].items){cut|=b.cmd=="@cut";tool|=b.cmd=="@perspective";}require(!cut&&tool,"home perspective replaces cut button");
    s.doc=Document();s.history.clear();s.selected.clear();s.refresh();s.activateCommand("chooseSelectionTool_Marquee");
    {
        ObjectId inside,outside;
        s.doc.addAtom(Vec2(0,0),6,&inside);s.doc.addAtom(Vec2(24,24),6,&outside);
        s.refresh();s.fit();SetFocus(app.canvas);
        auto key=[&](UINT message){SendMessageW(app.canvas,message,VK_MENU,0);};
        auto active=[&](){return s.entries[s.activeIndex].command;};
        key(WM_SYSKEYDOWN);require(active()=="chooseSelectionTool_Lasso","Alt engages lasso");
        auto pos=[&](double x,double y){return s.view().toDevice(Vec2(x,y));};
        send(WM_LBUTTONDOWN,pos(-8,-8));send(WM_MOUSEMOVE,pos(34,-8),MK_LBUTTON);
        key(WM_SYSKEYUP);require(active()=="chooseSelectionTool_Lasso","release during drag keeps lasso");
        send(WM_MOUSEMOVE,pos(-8,34),MK_LBUTTON);send(WM_LBUTTONUP,pos(-8,-8));
        require(active()=="chooseSelectionTool_Marquee","drag completion restores marquee");
        require(s.selected.size()==1&&s.selected.front()==ObjectRef(ObjectKind::Atom,inside),"Alt lasso selects polygon interior");
        key(WM_SYSKEYDOWN);key(WM_SYSKEYUP);require(active()=="chooseSelectionTool_Marquee","Alt tap restores marquee");
        key(WM_SYSKEYDOWN);SendMessageW(app.canvas,WM_KILLFOCUS,0,0);require(active()=="chooseSelectionTool_Marquee","focus loss restores marquee");
    }
    if(std::getenv("MOLECULE_STUDIO_CHECK_EDITED_3D")){
        s.doc=Document();s.selected.clear();s.history.clear();
        ObjectId a,b,c,other,bond;s.doc.addAtom(Vec2(0,0),6,&a);s.doc.addAtom(Vec2(20,0),6,&b);
        s.doc.addAtom(Vec2(32,16),8,&c);s.doc.addBond(a,b,&bond);s.doc.addBond(b,c,&bond);
        s.doc.addAtom(Vec2(160,100),8,&other);s.selected={ObjectRef(ObjectKind::Atom,a)};s.refresh();s.fit();
        app.conformer3D();require(app.perspectiveTool,"manual 3D setup succeeds");
        app.execute(Button("bond","单键","bond","chooseBondTool_Solid"));
        auto edit=[&](){s.doc.setAtomPosition(c,s.doc.atoms().alive(c)->position+Vec2(4,7));s.refresh();};
        auto z=[&](){return s.doc.extensions(ObjectRef(ObjectKind::Atom,c)).findValue("studio.atom.z")!=nullptr;};
        auto history=s.history.cursor();edit();app.checkEdited3D(a);require(!z()&&s.history.cursor()==history,"continuous edit deferred");
        app.execute(Button("select","框选","select","chooseSelectionTool_Marquee"));
        require(z()&&s.history.cursor()==history+1&&!app.perspectiveTool,"tool change cleans only once");
        edit();app.edit3DTarget=other;SendMessageW(app.canvas,WM_APP+387,0,0);
        require(z()&&s.history.cursor()==history+2,"other molecule triggers cleanup");
        app.checkEdited3D(other);require(s.history.cursor()==history+2&&!s.doc.extensions(ObjectRef(ObjectKind::Atom,other)).findValue("studio.atom.z"),"unrelated molecule untouched");
    }
    if(std::getenv("MS_TRACE_CHECK")){
        s.cancel();s.doc=Document();s.history.clear();s.selected.clear();s.input.bindDocument(s.doc.id());s.refresh();
        auto e=app.traceImage(dir+"/original.png",false);require(e.ok(),e.message.c_str());
        auto n=s.selected.size();require(n>10&&s.undo().ok()&&s.all().empty()&&s.undo(true).ok(),"trace one-step undo redo");
        require(app.saveToPath(dir+"/trace.molstudio").ok()&&s.open(dir+"/trace.molstudio").ok()&&s.all().size()==n,"trace native reload");
        require(app.saveToPath(dir+"/trace.png").ok(),"trace PNG");
        std::ofstream(dir+"/trace-pass.txt")<<n;
    }
    if(std::getenv("MS_GEOMETRY_CHECK")){
        require(ocsrRuntimeAvailable(),"geometry available without model directory");
        ocsr::ServiceClient client;wchar_t python[32768]={};std::wstring why,base=executableDirectory();
        chemservice::chemistryPython(apppaths::settingsFile(L"chemistry_backend.ini"),python,32768);
        require(client.start(chemservice::relativeTo(base,python),base+L"\\ocsr_service.py",W(dir),W(dir+"/records"),why),"start core OCSR");
        auto response=client.request("<request id='3' op='recognize' backend='geometry' page_image='"+dir+"/big2/0.png' crop_w='4400' crop_h='3200'/>",60000);
        tinyxml2::XMLDocument reply;reply.Parse(response.c_str());auto root=reply.RootElement();
        require(root&&root->IntAttribute("atoms")==235&&root->IntAttribute("bonds")==252&&root->Attribute("cdxml"),"geometry worker graph");
        require(s.open(root->Attribute("cdxml")).ok()&&s.doc.stats().aliveAtoms==235&&s.doc.stats().aliveBonds==252,"geometry import");
        std::ofstream(dir+"/geometry-pass.txt")<<"PASS";
    }
    if(std::getenv("MS_NATIVE_CHECK")){
        require(app.legacyNative("A.R62DOC")&&!app.legacyNative("a.molstudio"),"legacy extension");
        require(s.open(dir+"/asdf.r62doc").ok(),"legacy open");
        auto digest=s.doc.digest();
        require(app.saveToPath(dir+"/asdf.molstudio").ok()&&s.open(dir+"/asdf.molstudio").ok()&&s.doc.digest()==digest,"native migration");
        require(app.saveToPath(dir+"/legacy-export.cdxml").ok()&&s.open(dir+"/legacy-export.cdxml").ok(),"legacy export");
        s.selected={s.all().front()};auto oldSelection=s.selected;auto oldPath=s.sourcePath;s.dirty=true;
        require(app.saveToPath(dir+"/whole.png").ok()&&s.selected==oldSelection&&s.dirty&&s.sourcePath==oldPath,"PNG preserves document and partial selection");
        s.selected=s.all();std::string expected=dir+"/all.png";
        require(app.copySelectionPng(&expected).ok(),"explicit all PNG");
        s.dirty=false;
        std::ofstream(dir+"/native-pass.txt")<<"PASS";
    }
    if(std::getenv("MS_VECTOR_CHECK")){
        require(s.open(dir+"/rings.cdxml").ok(),"open rings");
        auto areas=[&](){int n=0;for(auto& p:s.doc.paths().records())if(p.isAlive()&&s.doc.extensions(ObjectRef(ObjectKind::Path,p.id)).findValue("studio.ring"))++n;return n;};
        require(areas()==4,"four imported areas");
        app.switchTab(1);app.layout();
        app.screenshot(dir+"/graphics-ribbon.png",true,false);
        app.switchTab(0);app.layout();
        auto path=s.doc.paths().records().back();Vec2 center(0,0);
        for(auto v:path.points)center=center+v;
        auto edges=ringAt(s.doc,center*(1./path.points.size()));
        require(edges.size()==6,"ring brush hit");
        require(s.submit(Command("fill",kInvalidateAppearance,[=](CommandContext& c){
            ringarea::paint(c.document,edges,0xFFE4A1FF,0xED88C8FF);return CommandResult::success();
        }),"fill").ok(),"paint ring");
        auto bands=[&](){int n=0;for(auto& q:s.scene.primitives())if(q.source.kind==ObjectKind::Path&&q.style.fill.enabled)++n;return n;};
        require(bands()>=128,"gradient scene");
        require(s.undo().ok()&&bands()==4&&s.undo(true).ok()&&bands()>=128,"gradient undo redo");
        require(s.save(dir+"/colored.cdxml",true).ok()&&s.open(dir+"/colored.cdxml").ok()&&areas()==4&&bands()>=128,"ring CDXML round trip");
        require(s.open(dir+"/cat.cdxml").ok()&&s.save(dir+"/cat-out.cdxml",true).ok(),"cat round trip");
        require(s.open(dir+"/cat-out.cdxml").ok()&&s.doc.paths().records().size()==40,"merge ChemDraw outlines");
        app.aiContext();
        app.applyAI("<result ok='true'><actions><draw_path closed='true' fill='#ABCDEF' gradient_end='#223355'><point x='0' y='0'/><point x='50' y='10' control='true'/><point x='60' y='40'/><point x='0' y='40'/></draw_path></actions></result>");
        require(bands()>=128,"AI gradient path");
        require(s.save(dir+"/ai-path.cdxml",true).ok()&&s.open(dir+"/ai-path.cdxml").ok()&&bands()>=128,"AI gradient reload");
        std::ofstream(dir+"/vector-pass.txt")<<"PASS";
    }
    std::ofstream(dir+"/structure-perspective-checks.json")<<"{\"real_window_drag\":true,\"preview_no_mutation\":true,\"one_undo_step\":true,\"shift_axis\":true,\"near_bonds_bold\":true,\"double_bonds_preserved\":true,\"unselected_structure_fixed\":true,\"undo_redo\":true,\"native_and_cdxml_round_trip\":true,\"escape_cancel\":true,\"home_cut_removed\":true}";
}

