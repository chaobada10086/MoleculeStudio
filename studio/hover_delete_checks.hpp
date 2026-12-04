#pragma once
#include "locked_interaction_checks.hpp"
static void checkHoverDelete(App& app,const std::string& dir){
    if(std::getenv("MOLECULE_STUDIO_LOCK_CHECK")){checkLockedInteractions(app,dir);return;}
    auto& s=app.s;int cases=0;
    auto require=[](bool ok,const std::string& why){if(!ok)throw std::runtime_error("hover Delete: "+why);};
    auto reset=[&](const Document& doc){s.cancel();s.doc=doc;s.history.clear();s.selected.clear();s.input.bindDocument(s.doc.id());s.activateCommand("chooseSelectionTool_Marquee");app.rapidSprout.clear();app.selectedElectronMarker={};app.down=false;app.pointerOverCanvas=true;s.refresh();};
    auto hover=[&](Vec2 world){auto view=s.view();view.center=world;view.scale=4;view.dpiScale=1;s.setView(view);auto p=view.toDevice(world);SendMessageW(app.canvas,WM_MOUSEMOVE,0,MAKELPARAM(int(std::lround(p.x)),int(std::lround(p.y))));s.input.refreshHotspot(&s);};
    auto del=[&](){SendMessageW(app.canvas,WM_KEYDOWN,VK_DELETE,0);SendMessageW(app.canvas,WM_KEYUP,VK_DELETE,0);};
    auto undoRedo=[&](const Document& before){auto after=s.doc.digest();require(app.shortcut('Z',kModControl,false)&&s.doc.digest()==before.digest(),"Ctrl+Z restores exact document");require(app.shortcut('Y',kModControl,false)&&s.doc.digest()==after,"Ctrl+Y restores exact deletion");};
    Document chain;ObjectId a,b,c,ab,bc;chain.addAtom(Vec2(-32,0),6,&a);chain.addAtom(Vec2(),6,&b);chain.addAtom(Vec2(32,0),8,&c);chain.addBond(a,b,&ab);chain.addBond(b,c,&bc);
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
    for(auto target:{a,b,c}){reset(chain);hover(chain.atoms().alive(target)->position);require(s.input.hotspot().kind==interaction::HotspotKind::Atom&&s.input.hotspot().object.id==target,"real atom capture");del();require(!s.doc.atoms().alive(target)&&s.doc.stats().aliveAtoms==2,"delete atom, not its label or entire structure");for(auto id:{ab,bc}){auto bond=chain.bonds().alive(id);require(bool(s.doc.bonds().alive(id))==(bond->beginAtom!=target&&bond->endAtom!=target),"only incident bonds cascade");}undoRedo(chain);++cases;}
    reset(chain);hover(Vec2(-16,0));require(s.input.hotspot().kind==interaction::HotspotKind::Bond,"real bond capture");del();require(!s.doc.bonds().alive(ab)&&s.doc.bonds().alive(bc)&&s.doc.stats().aliveAtoms==3,"bond deletion preserves endpoint atoms");undoRedo(chain);++cases;
    {Document ring;std::vector<ObjectId> atoms;ObjectId first;for(int i=0;i<6;++i){ObjectId id;ring.addAtom(direction(i*60)*32,6,&id);atoms.push_back(id);}for(int i=0;i<6;++i){ObjectId id;ring.addBond(atoms[i],atoms[(i+1)%6],&id);if(!i)first=id;}reset(ring);hover((ring.atoms().alive(atoms[0])->position+ring.atoms().alive(atoms[1])->position)*.5);del();require(s.doc.stats().aliveAtoms==6&&s.doc.stats().aliveBonds==5&&!s.doc.bonds().alive(first),"ring bond opens ring without deleting atoms");undoRedo(ring);++cases;}
    for(auto kind:{ObjectKind::Atom,ObjectKind::Bond}){reset(chain);ObjectRef selected(kind,kind==ObjectKind::Atom?a:ab);s.selected={selected};hover(chain.atoms().alive(c)->position);del();require(s.doc.atoms().alive(c)&&(kind==ObjectKind::Atom?!s.doc.atoms().alive(a):!s.doc.bonds().alive(ab)),"explicit selection has priority over hover");undoRedo(chain);++cases;}
    reset(chain);hover(Vec2(180,140));del();require(s.doc.digest()==chain.digest()&&s.history.cursor()==0,"empty canvas has no deletion or undo step");hover(Vec2());app.pointerOverCanvas=false;del();require(s.doc.digest()==chain.digest()&&s.history.cursor()==0,"canvas leave cannot delete stale capture");++cases;
    reset(chain);hover(Vec2());app.down=true;require(app.shortcut(VK_DELETE,0,false)&&s.doc.digest()==chain.digest(),"active gesture is not interrupted by hover deletion");app.down=false;require(!app.shortcut(VK_DELETE,0,true)&&s.doc.digest()==chain.digest(),"editor shortcut does not delete geometry");++cases;
    reset(chain);hover(chain.atoms().alive(c)->position);app.openText(kInvalidObjectId,c);require(app.textEditor.active,"open native atom label editor");app.textEditor.select(0,-1);SendMessageW(app.edit,EM_REPLACESEL,TRUE,LPARAM(L"NH2"));app.textEditor.select(1,2);del();require(app.textEditor.active&&s.doc.digest()==chain.digest(),"Delete in text editor leaves geometry intact");auto length=GetWindowTextLengthW(app.edit);std::wstring text(size_t(length)+1,L'\0');GetWindowTextW(app.edit,&text[0],length+1);require(text.substr(0,size_t(length))==L"N2","native editor receives Delete");require(app.finishText(false),"cancel test text editor");++cases;
    reset(chain);require(s.submit(mechanism::setLonePairCommand({c}),"test lone pair").ok(),"create lone pair");const auto withPair=s.doc;const auto pairBox=arrows::mechanismVisualBoxes(s.doc).at(c).lonePairs.at(0);hover((pairBox.min+pairBox.max)*.5);require(app.electronMarkerAt(s.view().toDocument(app.pointerPixel),3,false,true).atom==c,"real printed lone-pair capture");del();require(s.doc.atoms().alive(c)&&mechanism::lonePairCount(s.doc,c)==0,"hovered electron marker deletes marker, not its atom");undoRedo(withPair);++cases;
    reset(chain);hover(Vec2());del();const auto digest=s.doc.digest();require(s.save(dir+"/hover-delete-result.r62doc",false).ok(),"save deletion");Session reopened;require(reopened.open(dir+"/hover-delete-result.r62doc").ok()&&reopened.doc.digest()==digest,"native deletion round trip");++cases;
    reset(chain);app.execute(Button("erase","橡皮","erase","chooseEdittingTool_Eraser"));
    auto mouse=[&](UINT message,Vec2 at){auto q=s.view().toDevice(at);SendMessageW(app.canvas,message,message==WM_LBUTTONUP?0:MK_LBUTTON,MAKELPARAM(int(q.x),int(q.y)));};
    mouse(WM_LBUTTONDOWN,Vec2(-42,-10));mouse(WM_MOUSEMOVE,Vec2(8,10));mouse(WM_LBUTTONUP,Vec2(8,10));
    require(!s.doc.atoms().alive(a)&&!s.doc.atoms().alive(b)&&s.doc.atoms().alive(c),"eraser marquee deletes enclosed atoms");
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
        pasteVisible=menu&&GetMenuItemID(menu,0)==1&&GetMenuItemCount(menu)==1;
        EndMenu();KillTimer(hwnd,id);
    });
    POINT at={180,150};ClientToScreen(app.canvas,&at);SendMessageW(app.canvas,WM_CONTEXTMENU,WPARAM(app.canvas),MAKELPARAM(at.x,at.y));
    KillTimer(app.canvas,7751);require(pasteVisible,"blank canvas opens paste menu");++cases;
    reset(Document());app.pointerOverCanvas=false;
    std::ofstream(dir+"/hover-delete-checks.json")<<"{\"cases\":"<<cases<<",\"native_Delete_key\":true,\"atoms_and_bonds\":true,\"incident_bonds_only\":true,\"ring_opening\":true,\"selection_priority\":true,\"stale_capture_safe\":true,\"text_editing\":true,\"electron_marker_priority\":true,\"undo_redo\":true,\"native_round_trip\":true}";
}
