#pragma once
#include "locked_interaction_checks.hpp"
static void checkHoverDelete(App& app,const std::string& dir){
    if(std::getenv("MOLECULE_STUDIO_LOCK_CHECK")){checkLockedInteractions(app,dir);return;}
    auto& s=app.s;int cases=0;
    auto require=[](bool ok,const std::string& why){if(!ok)throw std::runtime_error("hover Delete: "+why);};
    auto reset=[&](const Document& doc){s.cancel();s.doc=doc;s.history.clear();s.selected.clear();s.input.bindDocument(s.doc.id());s.activateCommand("chooseSelectionTool_Marquee");app.rapidSprout.clear();app.selectedElectronMarker={};app.down=false;app.pointerOverCanvas=true;s.refresh();};
    if(std::getenv("MOLECULE_STUDIO_CHECK_HOVER_LATENCY")){
        Document page;
        for(int row=0;row<16;++row){
            ObjectId previous=kInvalidObjectId;
            for(int col=0;col<30;++col){
                ObjectId id;page.addAtom(Vec2(col*20,row*34+(col%2)*8),6,&id);
                if(col)page.addBond(previous,id,nullptr);
                previous=id;
            }
        }
        std::ofstream report(dir+"/hover-latency.tsv");
        report<<"case\tfull_repaint_p95_ms\tcached_p95_ms\n";
        for(int mode=0;mode<3;++mode){
            if(mode==2){
                ObjectId root;page.addAtom(Vec2(10,-40),6,&root);
                for(int i=0;i<5;++i){ObjectId id;page.addAtom(Vec2(10,-40)+direction(i*72)*17,6,&id);page.addBond(root,id,nullptr);}
            }
            reset(page);s.fit();
            if(mode==0)s.selected={ObjectRef(ObjectKind::Atom,0)};
            app.rulers=mode==1;
            require(mode!=2||!s.valenceWarnings().empty(),"warning scenario contains a visible warning");
            auto benchmark=[&](bool cached){
                std::vector<double> elapsed;
                for(int i=0;i<31;++i){
                    auto pt=s.view().toDevice(s.doc.atoms().get(215+i%12)->position);
                    LPARAM at=MAKELPARAM(int(std::lround(pt.x)),int(std::lround(pt.y)));
                    app.pointerOverCanvas=true;app.pointerPixel=pt;
                    const double start=app.now();
                    app.route(interaction::InputKind::PointerMove,at);
                    require(s.input.hotspot().valid(),"benchmark hit");
                    if(cached)require(app.paintCaptureMove(),"fast redraw in benchmark scenario");
                    else app.render();
                    if(i)elapsed.push_back(app.now()-start);
                }
                std::sort(elapsed.begin(),elapsed.end());return elapsed[28];
            };
            UpdateWindow(app.h);UpdateWindow(app.canvas);
            double full=benchmark(false),fast=benchmark(true);
            report<<(mode==0?"selection":mode==1?"rulers":"valence")<<"\t"<<full<<"\t"<<fast<<"\n";
        }
        app.rulers=false;return;
    }
    auto hover=[&](Vec2 world){auto view=s.view();view.center=world;view.scale=4;view.dpiScale=1;s.setView(view);auto p=view.toDevice(world);SendMessageW(app.canvas,WM_MOUSEMOVE,0,MAKELPARAM(int(std::lround(p.x)),int(std::lround(p.y))));s.input.refreshHotspot(&s);};
    auto del=[&](){SendMessageW(app.canvas,WM_KEYDOWN,VK_DELETE,0);SendMessageW(app.canvas,WM_KEYUP,VK_DELETE,0);};
    auto undoRedo=[&](const Document& before){auto after=s.doc.digest();require(app.shortcut('Z',kModControl,false)&&s.doc.digest()==before.digest(),"Ctrl+Z restores exact document");require(app.shortcut('Y',kModControl,false)&&s.doc.digest()==after,"Ctrl+Y restores exact deletion");};
    Document chain;ObjectId a,b,c,ab,bc;chain.addAtom(Vec2(-32,0),6,&a);chain.addAtom(Vec2(),6,&b);chain.addAtom(Vec2(32,0),8,&c);chain.addBond(a,b,&ab);chain.addBond(b,c,&bc);
    {
        reset(chain);
        hover(Vec2());
        auto move=[&](Vec2 point){
            auto p=s.view().toDevice(point);
            SendMessageW(app.canvas,WM_MOUSEMOVE,0,MAKELPARAM(int(std::lround(p.x)),int(std::lround(p.y))));
        };
        auto key=[&](UINT vk){SendMessageW(app.canvas,WM_KEYDOWN,vk,0);SendMessageW(app.canvas,WM_KEYUP,vk,0);};
        move(Vec2(0,40));
        require(s.input.holdingHotspot()&&s.input.hotspot().object==ObjectRef(ObjectKind::Atom,b),"endpoint stays captured over blank space");
        auto deadline=app.captureUntil;
        require(deadline>GetTickCount64()+4500,"five second retention");
        move(Vec2(4,40));
        require(app.captureUntil==deadline,"blank movement does not prolong retention");
        key(VK_RIGHT);
        require(s.input.hotspot().object==ObjectRef(ObjectKind::Bond,bc),"right picks next bond");
        key(VK_RIGHT);
        require(s.input.hotspot().object==ObjectRef(ObjectKind::Atom,c),"right reaches endpoint");
        key(VK_LEFT);
        require(s.input.hotspot().object==ObjectRef(ObjectKind::Bond,bc),"left returns to bond");
        move(Vec2(-32,0));
        require(!s.input.holdingHotspot()&&s.input.hotspot().object==ObjectRef(ObjectKind::Atom,a),"fresh mouse hit wins");
        move(Vec2(-32,40));
        app.captureUntil=GetTickCount64();
        SendMessageW(app.canvas,WM_TIMER,App::captureTimer,0);
        require(!s.input.hotspot().valid()&&s.doc.digest()==chain.digest(),"expiry clears capture without editing");
        Document vertical;
        ObjectId lower,upper,link;
        vertical.addAtom(Vec2(),6,&lower);vertical.addAtom(Vec2(0,-32),8,&upper);
        vertical.addBond(lower,upper,&link);
        reset(vertical);hover(Vec2());key(VK_UP);
        require(s.input.hotspot().object==ObjectRef(ObjectKind::Bond,link),"up picks vertical bond");
        key(VK_UP);key(VK_DOWN);del();
        require(!s.doc.bonds().alive(link)&&s.doc.stats().aliveAtoms==0,"down then Delete removes isolated bond and its endpoints");
        // The left edge of a substituted benzene ring is vertical. A slight
        // tilt covers coordinates rounded during import.
        for(double tilt:{0.,.18,-.18}){
            Document ring;
            ObjectId atoms[6],edges[6],branch,nearby;
            const Vec2 points[]={{-26,-15},{-26+tilt,15},{0,30},{26,15},{26,-15},{0,-30}};
            for(int i=0;i<6;++i)ring.addAtom(points[i],6,&atoms[i]);
            for(int i=0;i<6;++i){
                ring.addBond(atoms[i],atoms[(i+1)%6],&edges[i]);
                if(i%2==0)ring.setBondOrder(edges[i],BondOrder::Double);
            }
            ring.addAtom(Vec2(52,-30),6,&branch);ring.addBond(atoms[4],branch,nullptr);
            ring.addAtom(Vec2(-47,-15),8,&nearby);
            reset(ring);hover(points[0]);s.selected={ObjectRef(ObjectKind::Atom,branch)};
            const auto digest=s.doc.digest();
            for(int i=0;i<6;++i){
                key(VK_LEFT);
                require(s.input.hotspot().object==ObjectRef(ObjectKind::Bond,edges[i]),"left follows the next ring bond through the corner");
                key(VK_LEFT);
                require(s.input.hotspot().object==ObjectRef(ObjectKind::Atom,atoms[(i+1)%6]),"repeated left reaches the next ring vertex");
            }
            key(VK_LEFT);key(VK_RIGHT);
            require(s.input.hotspot().object==ObjectRef(ObjectKind::Atom,atoms[0]),"right reverses left on the vertical bond");
            require(s.doc.digest()==digest&&s.selected==std::vector<ObjectRef>{ObjectRef(ObjectKind::Atom,branch)},"ring navigation preserves drawing and selection");
            ++cases;
        }
        Document angled;
        ObjectId start,end,diagonal;
        angled.addAtom(Vec2(),6,&start);angled.addAtom(Vec2(10,32),8,&end);
        angled.addBond(start,end,&diagonal);
        reset(angled);s.selected={ObjectRef(ObjectKind::Atom,start)};hover(Vec2());
        auto before=angled.digest();
        key(VK_RIGHT);UpdateWindow(app.canvas);
        require(s.input.hotspot().object==ObjectRef(ObjectKind::Bond,diagonal),"capture moves onto a steep bond with an existing selection");
        key(VK_RIGHT);UpdateWindow(app.canvas);
        require(s.input.hotspot().object==ObjectRef(ObjectKind::Atom,end)&&s.doc.digest()==before,"capture reaches the far endpoint without moving the selection");
        reset(chain);hover(Vec2());
        key(VK_RIGHT);key('2');UpdateWindow(app.canvas);
        auto target=ObjectRef(ObjectKind::Bond,bc);
        require(s.doc.bonds().alive(bc)->order==BondOrder::Double&&s.input.hotspot().object==target,"keyboard double bond retains navigated capture");
        key('3');key('1');
        require(s.doc.bonds().alive(bc)->order==BondOrder::Single&&s.input.hotspot().object==target,"further order changes use the same bond");
        require(app.shortcut('Z',kModControl,false)&&s.input.hotspot().object==target,"undo order change keeps bond capture");
        reset(chain);s.activateCommand("chooseBondTool_Solid");hover(Vec2(-16,0));
        auto middle=s.view().toDevice(Vec2(-16,0));
        LPARAM bondAt=MAKELPARAM(int(std::lround(middle.x)),int(std::lround(middle.y)));
        SendMessageW(app.canvas,WM_LBUTTONDOWN,MK_LBUTTON,bondAt);
        SendMessageW(app.canvas,WM_LBUTTONUP,0,bondAt);UpdateWindow(app.canvas);
        require(s.doc.bonds().alive(ab)->order==BondOrder::Double&&s.input.hotspot().object==ObjectRef(ObjectKind::Bond,ab),"click to double keeps the bond highlighted");
        key('3');
        require(s.doc.bonds().alive(ab)->order==BondOrder::Triple,"keyboard continues after a bond-tool click");
        reset(Document());
        require(s.activateCommand("chooseBondTool_Solid"),"activate bond drawing");
        hover(Vec2());
        auto pixel=s.view().toDevice(Vec2());
        LPARAM at=MAKELPARAM(int(std::lround(pixel.x)),int(std::lround(pixel.y)));
        SendMessageW(app.canvas,WM_LBUTTONDOWN,MK_LBUTTON,at);
        SendMessageW(app.canvas,WM_LBUTTONUP,0,at);
        auto tip=s.input.hotspot().object;
        require(s.doc.stats().aliveAtoms==2&&s.input.holdingHotspot()&&tip.kind==ObjectKind::Atom,"drawing hands capture to the far atom");
        for(int i=0;i<3;++i){
            auto before=s.doc.stats().aliveAtoms;
            key('1');UpdateWindow(app.canvas);
            auto next=s.input.hotspot().object;
            require(s.doc.stats().aliveAtoms==before+1&&next.kind==ObjectKind::Atom&&next!=tip&&
                    s.doc.bondBetween(tip.id,next.id)!=kInvalidObjectId&&s.doc.incidentBonds(next.id).size()==1,
                    "successive 1 keys extend the chain one tip at a time");
            tip=next;
        }
        auto lastBond=s.historyBond(false);
        require(lastBond&&lastBond->endAtom==tip.id,"latest edit records the bond endpoints");
        auto anchor=lastBond->beginAtom;
        auto oldEnd=s.doc.atoms().alive(tip.id)->position;
        auto original=s.doc.digest();
        require(app.shortcut('Z',kModControl,false)&&s.input.hotspot().object==ObjectRef(ObjectKind::Atom,anchor),"undo returns capture to the sprout origin");
        require(app.shortcut('Y',kModControl,false)&&s.doc.digest()==original&&s.input.hotspot().object==tip,"redo restores the exact bond and tip");
        require(app.shortcut('Z',kModControl,false),"undo before trying another direction");
        key('1');
        tip=s.input.hotspot().object;
        require(s.doc.bondBetween(anchor,tip.id)!=kInvalidObjectId&&length(s.doc.atoms().alive(tip.id)->position-oldEnd)>s.doc.defaultBondLength()*.45,"next single bond takes a different direction from the same origin");
        key('N');
        require(s.input.hotspot().object==tip&&s.doc.atoms().alive(tip.id)->element==7,"element input stays on the new tip");
        key('1');
        require(s.doc.bondBetween(tip.id,s.input.hotspot().object.id)!=kInvalidObjectId,"continue after typing an element");
        ++cases;
    }
    {
        Document pair;ObjectId left,tip,edge;
        pair.addAtom(Vec2(-32,0),6,&left);pair.addAtom(Vec2(),6,&tip);pair.addBond(left,tip,&edge);
        const ObjectRef anchor(ObjectKind::Atom,tip),link(ObjectKind::Bond,edge);
        auto start=[&]{reset(pair);hover(Vec2(-32,0));app.captureBondTip(tip);};
        auto key=[&](UINT vk){SendMessageW(app.canvas,WM_KEYDOWN,vk,0);SendMessageW(app.canvas,WM_KEYUP,vk,0);};
        for(size_t i=0;i<sizeof(keymap::hotkeys)/sizeof(keymap::hotkeys[0]);++i){
            const auto& binding=keymap::hotkeys[i];
            const std::string cmd=binding.command;
            if(cmd!="SPROUT"&&cmd!="LABELTEXT"&&cmd!="FUSERING"&&cmd!="BONDDISPLAY"&&cmd!="BONDDOUBLEPOSITION")continue;
            start();
            const bool onBond=std::string(binding.object)=="Bond";
            if(onBond)app.restoreBondCapture(edge);
            if(cmd=="SPROUT"&&std::string(binding.value)=="2")key('2');
            else app.editorHotkey(int(i));
            const std::string what=cmd+" "+binding.value;
            auto captured=s.input.hotspot().object;
            if(cmd=="SPROUT"&&s.doc.atoms().size()==3&&s.doc.bonds().size()==2){
                require(captured==ObjectRef(ObjectKind::Atom,2)&&s.doc.bondBetween(tip,2)!=kInvalidObjectId,what+" captures new tip");
                require(app.shortcut('Z',kModControl)&&s.input.hotspot().object==anchor,what+" undo restores start");
                require(app.shortcut('Y',kModControl)&&s.input.hotspot().object==captured,what+" redo restores tip");
            }else require(captured==(onBond?link:anchor),what+" retains attachment target");
            if(cmd=="SPROUT")require(s.doc.atoms().size()>2,what+" created a fragment");
            ++cases;
        }
        start();key('R');
        require(s.doc.atomLabel(tip)=="R"&&s.doc.atomLabel(left).empty()&&s.input.hotspot().object==anchor,"R group labels the keyboard target rather than the mouse position");
        ++cases;
        for(const wchar_t* value:{L"CHO",L"CF3",L"=O"}){
            start();
            key('T');require(app.textEditor.active&&app.textEditor.atom==tip,"text shortcut opens on the keyboard target");
            app.textEditor.select(0,-1);
            SendMessageW(app.edit,EM_REPLACESEL,TRUE,LPARAM(value));SendMessageW(app.edit,WM_KEYDOWN,VK_RETURN,0);
            const bool carbonyl=std::wstring(value)==L"=O";
            const ObjectRef expected=carbonyl?ObjectRef(ObjectKind::Atom,2):anchor;
            require(!app.textEditor.active&&s.input.hotspot().object==expected,"committing an atom formula restores its capture");
            if(carbonyl)require(s.doc.atoms().alive(2)->element==8,"typed carbonyl captures oxygen");
            else require(!s.doc.atomLabel(tip).empty(),"typed group is stored on the captured atom");
            key(VK_LEFT);require(s.input.hotspot().valid()&&s.input.hotspot().object!=expected,"arrows navigate immediately after text input");
            ++cases;
        }
        start();
        app.textEditor.begin(kInvalidObjectId,kInvalidObjectId,Vec2(80,40),true);
        SendMessageW(app.edit,EM_REPLACESEL,TRUE,LPARAM(L"sample note"));
        require(app.finishText(true)&&s.doc.stats().aliveTexts==1&&!s.input.hotspot().valid(),"free caption stays text without capturing a former atom");
        ++cases;
    }
    {
        Document shortBonds;ObjectId left,right,edge,lowerLeft,lowerRight,lower;
        shortBonds.addAtom(Vec2(-9,0),6,&left);shortBonds.addAtom(Vec2(9,0),6,&right);
        shortBonds.addBond(left,right,&edge);
        shortBonds.addAtom(Vec2(-9,7),6,&lowerLeft);shortBonds.addAtom(Vec2(9,7),6,&lowerRight);
        shortBonds.addBond(lowerLeft,lowerRight,&lower);
        reset(shortBonds);
        auto view=s.view();view.center=Vec2();view.scale=.5;view.dpiScale=2;s.setView(view);
        auto move=[&](Vec2 point,ObjectKind kind,ObjectId id){
            const auto p=view.toDevice(point);
            SendMessageW(app.canvas,WM_MOUSEMOVE,0,MAKELPARAM(int(std::lround(p.x)),int(std::lround(p.y))));
            require(s.input.hotspot().object==ObjectRef(kind,id),"short bonds and nearby parallel bonds follow the pointer");
        };
        move(Vec2(-9,0),ObjectKind::Atom,left);move(Vec2(),ObjectKind::Bond,edge);
        move(Vec2(-3,0),ObjectKind::Atom,left); // Six pixels along this 18 px bond.
        require(s.pick(Vec2(-3,0))==ObjectRef(ObjectKind::Atom,left),"click matches the enlarged left endpoint");
        move(Vec2(),ObjectKind::Bond,edge);move(Vec2(3,0),ObjectKind::Atom,right);
        require(s.pick(Vec2(3,0))==ObjectRef(ObjectKind::Atom,right),"click matches the enlarged right endpoint");
        move(Vec2(9,0),ObjectKind::Atom,right);move(Vec2(),ObjectKind::Bond,edge);
        move(Vec2(0,7),ObjectKind::Bond,lower);move(Vec2(),ObjectKind::Bond,edge);
        move(Vec2(-9,-11),ObjectKind::Atom,left);
        require(s.pick(Vec2(-9,-12))==ObjectRef(ObjectKind::Atom,left),"atom hover and click reach twelve device pixels");
        s.activateCommand("chooseBondTool_Solid");
        s.gesture(PointerPhase::Down,Vec2(-3,0),0);
        require(s.bondOrigin.joined&&s.bondOrigin.target==ObjectRef(ObjectKind::Atom,left),"bond tool starts at the highlighted endpoint");
        s.cancel();++cases;
    }
    for(int element:{7,8}){
        Document hydride;ObjectId host,carbon,h;
        hydride.addAtom(Vec2(),element,&host);hydride.addAtom(Vec2(-32,0),6,&carbon);hydride.addAtom(Vec2(32,0),1,&h);
        hydride.addBond(carbon,host,nullptr);hydride.addBond(host,h,nullptr);
        reset(hydride);hover(Vec2(32,0));del();
        require(!s.doc.atoms().alive(h)&&s.doc.atoms().alive(host)->semantics.charge==-1,"deleting bonded hydrogen deprotonates host");
        undoRedo(hydride);hover(Vec2());
        SendMessageW(app.canvas,WM_KEYDOWN,element==8?'O':'N',0);SendMessageW(app.canvas,WM_KEYUP,element==8?'O':'N',0);
        require(s.doc.atoms().alive(host)->semantics.charge==0&&s.doc.atoms().alive(host)->semantics.implicitHydrogens==(element==8?1:2),"element shortcut restores hydrogen and neutral charge");
        ++cases;
    }
    for(int element:{8,7}){
        Document d;ObjectId host,aryl;d.addAtom(Vec2(),element,&host);d.addAtom(Vec2(-32,0),6,&aryl);d.addBond(host,aryl,nullptr);
        auto sem=d.atoms().alive(host)->semantics;sem.implicitHydrogens=0;sem.charge=element==8?-1:-2;d.setAtomSemantics(host,sem);reset(d);
        for(int i=0;i<(element==8?1:2);++i){
            Document before=s.doc;
            auto e=s.submit(Command("添加结构片段",kInvalidateStructure,[host,i](CommandContext& c){
                ObjectId methyl;auto e=c.document.addAtom(Vec2(30,i*30),6,&methyl);
                if(e.ok())e=c.document.addBond(host,methyl,nullptr);
                return e.ok()?CommandResult::success():CommandResult::fail(e.code,e.message);
            }),"添加结构片段");
            require(e.ok()&&s.doc.atoms().alive(host)->semantics.charge==sem.charge+i+1&&s.doc.atoms().alive(host)->semantics.implicitHydrogens==0,"substituent attachment restores host charge");
            undoRedo(before);++cases;
        }
    }
    {
        Document source;ObjectId hydroxide,donor,h,c,b;
        source.addAtom(Vec2(0,-35),8,&hydroxide);studioions::apply(source,hydroxide,*studioions::find("OH"),-1);
        source.addAtom(Vec2(20,30),8,&donor);source.addAtom(Vec2(0,0),1,&h);source.addAtom(Vec2(50,30),6,&c);
        source.addBond(donor,h,&b);source.addBond(c,donor,nullptr);
        Document doc=source;std::vector<ObjectRef> made;
        auto atom=[](ObjectId id){return ObjectRef(ObjectKind::Atom,id);};
        auto step=mechanism::generateNextStep(doc,{{atom(hydroxide),atom(h)},{ObjectRef(ObjectKind::Bond,b),atom(donor)}},&made);
        require(step.ok(),"hydroxide abstracts explicit hydrogen: "+step.message);
        require(studio_mechanism_products::finish(doc,source,made,0).ok(),"finish hydroxide product");
        bool caption=false;for(auto ref:made)if(ref.kind==ObjectKind::Text)caption|=doc.plainText(ref.id)=="− H2O";
        require(caption,"new water appears over reaction arrow");++cases;
    }
    for(auto target:{a,b,c}){reset(chain);hover(chain.atoms().alive(target)->position);require(s.input.hotspot().kind==interaction::HotspotKind::Atom&&s.input.hotspot().object.id==target,"real atom capture");del();require(!s.doc.atoms().alive(target)&&s.doc.stats().aliveAtoms==(target==b?0:2),"delete atom and any newly orphaned endpoints");for(auto id:{ab,bc}){auto bond=chain.bonds().alive(id);require(bool(s.doc.bonds().alive(id))==(bond->beginAtom!=target&&bond->endAtom!=target),"only incident bonds cascade");}undoRedo(chain);++cases;}
    reset(chain);hover(Vec2(-16,0));require(s.input.hotspot().kind==interaction::HotspotKind::Bond,"real bond capture");del();require(!s.doc.bonds().alive(ab)&&s.doc.bonds().alive(bc)&&!s.doc.atoms().alive(a)&&s.doc.atoms().alive(b),"bond deletion removes only orphaned endpoint");undoRedo(chain);++cases;
    {Document ring;std::vector<ObjectId> atoms;ObjectId first;for(int i=0;i<6;++i){ObjectId id;ring.addAtom(direction(i*60)*32,6,&id);atoms.push_back(id);}for(int i=0;i<6;++i){ObjectId id;ring.addBond(atoms[i],atoms[(i+1)%6],&id);if(!i)first=id;}reset(ring);hover((ring.atoms().alive(atoms[0])->position+ring.atoms().alive(atoms[1])->position)*.5);del();require(s.doc.stats().aliveAtoms==6&&s.doc.stats().aliveBonds==5&&!s.doc.bonds().alive(first),"ring bond opens ring without deleting atoms");undoRedo(ring);++cases;}
    for(bool selected:{false,true})for(int element:{6,35}){
        Document fragment;ObjectId root,middle,tip,separate,branch;
        fragment.addAtom(Vec2(-32,0),6,&root);fragment.addAtom(Vec2(),6,&middle);
        fragment.addAtom(Vec2(32,0),element,&tip);fragment.addAtom(Vec2(0,80),8,&separate);
        fragment.addBond(root,middle,nullptr);fragment.addBond(middle,tip,&branch);
        reset(fragment);if(selected)s.selected={{ObjectKind::Bond,branch}};
        hover(selected?Vec2(-32,0):Vec2(16,0));del();
        require(!s.doc.atoms().alive(tip)&&s.doc.atoms().alive(separate)&&s.doc.stats().aliveBonds==1,
            "Delete terminal methyl or bromide preserves unrelated atoms");
        undoRedo(fragment);++cases;
    }
    for(auto kind:{ObjectKind::Atom,ObjectKind::Bond}){reset(chain);ObjectRef selected(kind,kind==ObjectKind::Atom?a:ab);s.selected={selected};hover(chain.atoms().alive(c)->position);del();require(s.doc.atoms().alive(c)&&(kind==ObjectKind::Atom?!s.doc.atoms().alive(a):!s.doc.bonds().alive(ab)),"explicit selection has priority over hover");undoRedo(chain);++cases;}
    reset(chain);hover(Vec2(180,140));del();require(s.doc.digest()==chain.digest()&&s.history.cursor()==0,"empty canvas has no deletion or undo step");hover(Vec2());app.pointerOverCanvas=false;del();require(s.doc.digest()==chain.digest()&&s.history.cursor()==0,"canvas leave cannot delete stale capture");++cases;
    reset(chain);hover(Vec2());app.down=true;require(app.shortcut(VK_DELETE,0,false)&&s.doc.digest()==chain.digest(),"active gesture is not interrupted by hover deletion");app.down=false;require(!app.shortcut(VK_DELETE,0,true)&&s.doc.digest()==chain.digest(),"editor shortcut does not delete geometry");++cases;
    reset(chain);hover(chain.atoms().alive(c)->position);app.openText(kInvalidObjectId,c);require(app.textEditor.active,"open native atom label editor");app.textEditor.select(0,-1);SendMessageW(app.edit,EM_REPLACESEL,TRUE,LPARAM(L"NH2"));app.textEditor.select(1,2);del();require(app.textEditor.active&&s.doc.digest()==chain.digest(),"Delete in text editor leaves geometry intact");auto length=GetWindowTextLengthW(app.edit);std::wstring text(size_t(length)+1,L'\0');GetWindowTextW(app.edit,&text[0],length+1);require(text.substr(0,size_t(length))==L"N2","native editor receives Delete");require(app.finishText(false),"cancel test text editor");++cases;
    reset(chain);require(s.submit(mechanism::setLonePairCommand({c}),"test lone pair").ok(),"create lone pair");const auto withPair=s.doc;const auto pairBox=arrows::mechanismVisualBoxes(s.doc).at(c).lonePairs.at(0);hover((pairBox.min+pairBox.max)*.5);require(app.electronMarkerAt(s.view().toDocument(app.pointerPixel),3,false,true).atom==c,"real printed lone-pair capture");del();require(s.doc.atoms().alive(c)&&mechanism::lonePairCount(s.doc,c)==0,"hovered electron marker deletes marker, not its atom");undoRedo(withPair);++cases;
    reset(chain);hover(Vec2());del();const auto digest=s.doc.digest();require(s.save(dir+"/hover-delete-result.r62doc",false).ok(),"save deletion");Session reopened;require(reopened.open(dir+"/hover-delete-result.r62doc").ok()&&reopened.doc.digest()==digest,"native deletion round trip");++cases;
    reset(chain);app.execute(Button("erase","橡皮","erase","chooseEdittingTool_Eraser"));
    auto mouse=[&](UINT message,Vec2 at){auto q=s.view().toDevice(at);SendMessageW(app.canvas,message,message==WM_LBUTTONUP?0:MK_LBUTTON,MAKELPARAM(int(q.x),int(q.y)));};
    mouse(WM_LBUTTONDOWN,Vec2(-42,-10));mouse(WM_MOUSEMOVE,Vec2(8,10));mouse(WM_LBUTTONUP,Vec2(8,10));
    require(!s.doc.atoms().alive(a)&&!s.doc.atoms().alive(b)&&!s.doc.atoms().alive(c),"eraser marquee clears newly orphaned endpoint");
    undoRedo(chain);++cases;
    reset(chain);s.selected={ObjectRef(ObjectKind::Atom,c)};
    app.execute(Button("erase","橡皮","erase","chooseEdittingTool_Eraser"));
    require(!s.doc.atoms().alive(c)&&s.doc.atoms().alive(a)&&s.doc.atoms().alive(b),"eraser ribbon deletes selection");undoRedo(chain);++cases;
    reset(Document());s.activateCommand("chooseAlkaneTool_Snaking_Chain");
    s.gesture(PointerPhase::Down,Vec2());s.gesture(PointerPhase::Move,Vec2(80,0));
    auto chainTool=dynamic_cast<rings_chains::ChainTool*>(s.entries[s.activeIndex].tool.get());
    require(chainTool&&chainTool->pendingPlan().valid,"chain preview valid");
    auto total=1+chainTool->pendingPlan().atoms.size();s.gesture(PointerPhase::Up,Vec2(80,0));
    require(total>2&&s.doc.stats().aliveAtoms==total,"chain count equals committed carbons");++cases;
    reset(chain);auto snapView=s.view();snapView.scale=4;s.setView(snapView);
    s.activateCommand("chooseBondTool_Solid");auto offset=s.view().deviceRadiusToDocument(14*s.view().dpiScale);
    auto start=chain.atoms().alive(a)->position+Vec2(0,offset);
    s.gesture(PointerPhase::Down,start);s.gesture(PointerPhase::Up,start);
    require(s.doc.incidentBonds(a).size()==2,"bond starts within text-tool endpoint tolerance");++cases;
    reset(chain);s.activateCommand("chooseMultipleBondsTool_TripleBond");Vec2 middle(-16,offset);
    s.gesture(PointerPhase::Down,middle);s.gesture(PointerPhase::Up,middle);
    require(s.doc.bonds().alive(ab)->order==BondOrder::Triple,"offset bond midpoint still picks bond");++cases;
    reset(Document());static bool pasteVisible;pasteVisible=false;
    SetTimer(app.canvas,7751,150,[](HWND hwnd,UINT,UINT_PTR id,DWORD){
        auto popup=FindWindowW(L"#32768",nullptr);
        auto menu=popup?reinterpret_cast<HMENU>(SendMessageW(popup,0x01E1,0,0)):nullptr;
        pasteVisible=menu&&GetMenuState(menu,1,MF_BYCOMMAND)!=UINT(-1)&&!GetSubMenu(menu,0);
        EndMenu();KillTimer(hwnd,id);
    });
    POINT at={180,150};ClientToScreen(app.canvas,&at);SendMessageW(app.canvas,WM_CONTEXTMENU,WPARAM(app.canvas),MAKELPARAM(at.x,at.y));
    KillTimer(app.canvas,7751);require(pasteVisible,"blank canvas opens paste menu");++cases;
    reset(Document());app.pointerOverCanvas=false;
    std::ofstream(dir+"/hover-delete-checks.json")<<"{\"cases\":"<<cases<<",\"native_Delete_key\":true,\"atoms_and_bonds\":true,\"incident_bonds_only\":true,\"ring_opening\":true,\"selection_priority\":true,\"stale_capture_safe\":true,\"text_editing\":true,\"electron_marker_priority\":true,\"undo_redo\":true,\"native_round_trip\":true}";
}
