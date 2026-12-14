#pragma once
#include "calculator_checks.hpp"
#include "mechanism_color_checks.hpp"
#include "sharp_arrow_checks.hpp"
#include "catalytic_checks.hpp"
#include "catalytic_v2_checks.hpp"
#include "alkoxide_current_checks.hpp"
#include "metal_expansion_checks.hpp"
#include "native_compat_checks.hpp"
#include "chair_layout_checks.hpp"
#include "projection_checks.hpp"
#include "projection_mechanism_checks.hpp"
#include "live_arc_drag_checks.hpp"
#include "grouped_save_checks.hpp"
#include "engine/molecular_render.hpp"
static void checkMetalLabels(App& app,const std::string& dir){
    auto require=[](bool ok,const std::string& why){if(!ok)throw std::runtime_error("metal labels: "+why);};auto& s=app.s;
    s.cancel();s.doc=Document();s.history.clear();s.selected.clear();s.input.bindDocument(s.doc.id());s.doc.setDefaultBondLength(22.);
    int cases=0;std::vector<ObjectId> metals;
    for(const char* label:{"LnRu","RuLn","LnPd","PdCl2","(PPh3)2PdCl2","IrLn","LnFe","Ni(CO)4"})for(int side:{-1,1}){
        ObjectId host,metal,bond;Vec2 position(side<0?140:350,30+cases/2*55);s.doc.addAtom(position-Vec2(side*22.,0),6,&host);s.doc.addAtom(position,6,&metal);s.doc.addBond(host,metal,&bond);s.doc.setAtomLabel(metal,label);auto sem=s.doc.atoms().alive(metal)->semantics;sem.nodeType=uint8_t(NodeType::Query);sem.showLabel=true;sem.implicitHydrogens=0;s.doc.setAtomSemantics(metal,sem);
        TextRun run;run.utf8=label;run.fontName="Arial";run.size=10;run.flags=kFormula;studioatom::set(s.doc,metal,{run});metals.push_back(metal);++cases;
    }
    auto verify=[&](Session& session){integration::RingGeometry rings(session.doc);auto labels=integration::molecular::labels(session.doc,session.glyphs,rings);
        for(const auto& atom:session.doc.atoms().records())if(atom.isAlive()&&studio::metal_labels::active(session.doc,atom.id)){
            auto span=studio::metal_labels::find(session.doc.atomLabel(atom.id));auto placed=labels.at(atom.id);Box ink;bool first=true;size_t start=span.start;
            for(size_t i=start;i<start+span.size;++i)for(const auto& contour:placed.layout.glyphs.at(i).contours)for(auto p:contour){p=p+placed.layout.anchor;if(first){ink=Box(p,p);first=false;}else ink.add(p);}
            require(!first&&length((ink.min+ink.max)*.5-atom.position)<1e-6,"metal glyph centred on bond endpoint");
            bool right=studio::metal_labels::bondOnRight(session.doc,atom.id);for(size_t i=0;i<placed.layout.glyphs.size();++i)if(i<start||i>=start+span.size){auto g=placed.layout.glyphs[i];require(right?g.x<placed.layout.glyphs[start].x:g.x>=placed.layout.glyphs[start+span.size-1].x,"ligands extend away from bond");}
        }
    };
    s.refresh();verify(s);require(s.save(dir+"/metal-labels.cdxml",true).ok(),"export labels");Session back;require(back.open(dir+"/metal-labels.cdxml").ok(),"reopen labels");verify(back);
    std::string xml;persistence::readFileBytes(dir+"/metal-labels.cdxml",&xml);require(xml.find("LabelAlignment=\"Right\"")!=std::string::npos&&xml.find("LabelAlignment=\"Left\"")!=std::string::npos,"standard connection-order alignment");
    for(auto plain:{"CO2Me","Boc","CN","PPh3","NMe2"})require(!studio::metal_labels::find(plain).valid(),"ordinary groups unchanged");
    s.selected.clear();s.fit();app.screenshot(dir+"/metal-labels.png",false,false);
    int expanded=0;
    for(const char* label:{"PdCl2","RuLn","LnPd","NiCl2(PPh3)2","(PPh3)2PdCl2"}){
        s.cancel();s.doc=Document();s.history.clear();s.selected.clear();s.input.bindDocument(s.doc.id());ObjectId host,metal,bond;s.doc.addAtom(Vec2(-22,0),6,&host);s.doc.addAtom(Vec2(),6,&metal);s.doc.addBond(host,metal,&bond);s.doc.setAtomLabel(metal,label);auto sem=s.doc.atoms().alive(metal)->semantics;sem.nodeType=uint8_t(NodeType::Query);sem.showLabel=true;s.doc.setAtomSemantics(metal,sem);s.refresh();
        auto complex=metal_complexes::parse(label);require(complex.valid(),"recognized composition");auto plan=functional_groups::prepareExpansion(s.doc,metal);auto original=s.doc.digest();
        require(s.submit(Command("展开配体",kInvalidateStructure|kInvalidateGeometry,[plan](CommandContext& c){std::vector<ObjectRef> made;functional_groups::applyExpansion(c.document,plan,made);return CommandResult::success();}),"官能团展开").ok(),"expand ligands");
        require(s.doc.atoms().alive(metal)->element==complex.element&&s.doc.bondBetween(host,metal)==bond,"actual metal retains existing bond");require(s.doc.stats().aliveAtoms==2+complex.ligands.size()&&s.doc.incidentBonds(metal).size()==1+complex.ligands.size(),"all ligand counts expanded");
        auto after=s.doc.digest();require(s.undo().ok()&&s.doc.digest()==original&&s.undo(true).ok()&&s.doc.digest()==after,"expansion undo/redo");
        if(std::string(label)=="PdCl2"){s.selected.clear();s.fit();s.save(dir+"/expanded-pdcl2.cdxml",true);app.screenshot(dir+"/expanded-pdcl2.png",false,false);}
        ++expanded;
    }
    // Drive the real right-click action path, including its automatic cleanup.
    s.cancel();s.doc=Document();s.history.clear();s.selected.clear();s.input.bindDocument(s.doc.id());ObjectId metal;s.doc.addAtom(Vec2(),6,&metal);s.doc.setAtomLabel(metal,"PdCl2");auto sem=s.doc.atoms().alive(metal)->semantics;sem.nodeType=uint8_t(NodeType::Query);sem.showLabel=true;s.doc.setAtomSemantics(metal,sem);s.refresh();s.selected={ObjectRef(ObjectKind::Atom,metal)};auto before=s.doc.digest();app.expandPending=false;app.execute(Button("","展开官能团","","@expandGroups"));require(s.doc.stats().aliveAtoms==3&&s.doc.atoms().alive(metal)->element==46,"right-click expansion action");require(s.undo().ok()&&s.doc.digest()==before,"right-click expansion single undo");
    std::ofstream(dir+"/metal-label-checks.json")<<"{\"oriented_labels\":"<<cases<<",\"standard_cdxml\":true,\"ligand_expansions\":"<<expanded<<",\"right_click_action\":true,\"undo_redo\":true}";
}
static void checkCurrentCarbene(App& app,const std::string& dir){
    auto require=[](bool ok,const std::string& why){if(!ok)throw std::runtime_error("carbene fixes: "+why);};auto& s=app.s;int cases=0;
    {
        s.cancel();s.doc=Document();s.history.clear();s.selected.clear();s.input.bindDocument(s.doc.id());
        auto atom=[&](Vec2 p,int z){ObjectId id;s.doc.addAtom(p,z,&id);return id;};
        auto bond=[&](ObjectId a,ObjectId b){ObjectId id;s.doc.addBond(a,b,&id);return id;};
        auto base=atom(Vec2(0,0),6),h=atom(Vec2(30,30),1),c=atom(Vec2(30,52),6);
        auto legacy=s.doc.atoms().alive(c)->semantics;legacy.nodeType=uint8_t(NodeType::Query);s.doc.setAtomSemantics(c,legacy);
        mechanism::setGenericRole(s.doc,base,"base");
        auto ch=bond(c,h),x=atom(Vec2(50,64),17),cx=bond(c,x);
        auto left=bond(c,atom(Vec2(10,64),17)),down=bond(c,atom(Vec2(30,77),17));
        for(auto move:std::vector<mechanism::ElectronMove>{
            {{ObjectKind::Atom,base},{ObjectKind::Atom,h}},
            {{ObjectKind::Bond,ch},{ObjectKind::Atom,c}},
            {{ObjectKind::Bond,cx},{ObjectKind::Atom,x}}}){
            Vec2 from,to;arrows::mechanismAnchorPoint(s.doc,move.source,&from);arrows::mechanismAnchorPoint(s.doc,move.target,&to);
            auto arrow=arrows::resolvePreset(49,from,to,.6);arrow.mechanism=true;
            arrow.electronSource=move.source;arrow.electronTarget=move.target;
            arrows::routeMechanism(s.doc,arrow);arrows::addArrow(s.doc,arrow,.6,nullptr);
        }
        s.refresh();s.selected=s.all();app.generateMechanismStep();
        ObjectId product=kInvalidObjectId;
        for(auto ref:s.selected)if(ref.kind==ObjectKind::Atom&&studio_mechanism_products::sourceAtom(s.doc,ref.id)==c)product=ref.id;
        require(product!=kInvalidObjectId,"generate chloroform elimination: "+app.status);
        const auto& state=s.doc.atoms().alive(product)->semantics;
        require(!state.charge&&state.radical==uint8_t(Radical::Singlet)&&state.implicitHydrogens==0,"one-step dichlorocarbene state");
        int dots=0;
        for(const auto& p:s.scene.primitives())if(p.source==ObjectRef(ObjectKind::Atom,product)&&p.z==12&&p.points.size()==32)++dots;
        require(dots==2,"one-step dichlorocarbene has two visible dots");
        s.doc.removeObject(ObjectRef(ObjectKind::Bond,ch));
        integration::RingGeometry geometry(s.doc);
        for(auto id:{left,down,cx}){
            auto data=geometry.build(*s.doc.bonds().alive(id));
            int joins=0;for(const auto& shape:data.shapes)joins+=shape.kind==bonds::BondShapeKind::FilledPolygon;
            require(joins==(id==down?0:1),"only outer C-Cl bonds form the exposed corner");
        }
        ++cases;
    }
    {
        Document doc;
        auto atom=[&](Vec2 pos,int z){ObjectId id;doc.addAtom(pos,z,&id);return id;};
        auto bond=[&](ObjectId a,ObjectId b,BondOrder order){ObjectId id;doc.addBond(a,b,&id);doc.setBondOrder(id,order);return id;};
        auto A=[](ObjectId id){return ObjectRef(ObjectKind::Atom,id);};
        auto B=[](ObjectId id){return ObjectRef(ObjectKind::Bond,id);};
        std::array<ObjectId,6> ring,links;
        for(int i=0;i<6;++i)ring[i]=atom(direction(i*60)*30,6);
        for(int i=0;i<6;++i)links[i]=bond(ring[i],ring[(i+1)%6],i%2?BondOrder::Single:BondOrder::Double);
        auto oxygen=atom(Vec2(58,0),8),co=bond(oxygen,ring[0],BondOrder::Single);
        auto sem=doc.atoms().alive(oxygen)->semantics;sem.charge=-1;doc.setAtomSemantics(oxygen,sem);
        auto carbene=atom(Vec2(85,75),6);
        for(auto pos:{Vec2(105,55),Vec2(105,95)})bond(carbene,atom(pos,17),BondOrder::Single);
        sem=doc.atoms().alive(carbene)->semantics;sem.radical=uint8_t(Radical::Singlet);sem.implicitHydrogens=2;
        doc.setAtomSemantics(carbene,sem);
        std::vector<ObjectRef> made;
        auto product=[&](ObjectId old){for(auto r:made)if(r.kind==ObjectKind::Atom&&studio_mechanism_products::sourceAtom(doc,r.id)==old)return r.id;return kInvalidObjectId;};
        auto e=mechanism::generateNextStep(doc,{{A(oxygen),B(co)},{B(links[0]),A(carbene)}},&made);
        require(e.ok(),"phenoxide adds to dichlorocarbene: "+e.message);
        auto c=product(carbene);auto attached=doc.atoms().alive(c);
        require(attached && attached->semantics.charge==-1 && !attached->semantics.radical && !attached->semantics.implicitHydrogens && doc.incidentBonds(c).size()==3,"C step retains three bonds and forms carbanion");
        auto water=atom(Vec2(250,10),8),h=atom(Vec2(230,10),1),oh=bond(water,h,BondOrder::Single);
        made.clear();e=mechanism::generateNextStep(doc,{{A(c),A(h)},{B(oh),A(water)}},&made);
        require(e.ok(),"carbanion takes proton from water: "+e.message);
        auto neutral=product(c);require(doc.bondBetween(neutral,product(h))!=kInvalidObjectId && !doc.atoms().alive(neutral)->semantics.charge && doc.atoms().alive(product(water))->semantics.charge==-1,"D step yields dichloromethyl and hydroxide");
        ++cases;
    }
    for(int site:{1,4}){
        s.cancel();s.doc=Document();s.history.clear();s.selected.clear();s.input.bindDocument(s.doc.id());s.doc.setDefaultBondLength(22);std::vector<ObjectId> ring;
        const double radius=22/(2*std::sin(3.141592653589793/5));for(int i=0;i<5;++i){ObjectId id;s.doc.addAtom(Vec2(std::cos(i*6.283185307179586/5),std::sin(i*6.283185307179586/5))*radius,6,&id);ring.push_back(id);}for(int i=0;i<5;++i)s.doc.addBond(ring[i],ring[(i+1)%5],nullptr);
        auto sem=s.doc.atoms().alive(ring[0])->semantics;sem.radical=uint8_t(Radical::Singlet);sem.implicitHydrogens=0;s.doc.setAtomSemantics(ring[0],sem);
        ObjectId a,b,pi;s.doc.addAtom(Vec2(85,-15),6,&a);s.doc.addAtom(Vec2(110,20),6,&b);s.doc.addBond(a,b,&pi);s.doc.setBondOrder(pi,BondOrder::Double);s.refresh();
        auto make=[&](ObjectRef from,ObjectRef to){Vec2 x,y;arrows::mechanismAnchorPoint(s.doc,from,&x);arrows::mechanismAnchorPoint(s.doc,to,&y);auto p=arrows::resolvePreset(49,x,y,.6);p.mechanism=true;p.electronSource=from;p.electronTarget=to;p.sourceVisualAnchor=from.kind==ObjectKind::Atom?site:5;p.targetVisualAnchor=to.kind==ObjectKind::Atom?site:5;
            if(site==4){auto points=arrows::mechanismRadicalPoints(s.doc,ring[0]);if(from.kind==ObjectKind::Atom)x=points.front();else y=points.front();p.begin=x;p.end=y;}arrows::routeMechanism(s.doc,p,true);return p;};
        auto first=make(ObjectRef(ObjectKind::Atom,ring[0]),ObjectRef(ObjectKind::Bond,pi));auto second=make(ObjectRef(ObjectKind::Bond,pi),ObjectRef(ObjectKind::Atom,ring[0]));
        auto draw=[&](const arrows::ArrowParams& p){Vec2 x,y;arrows::mechanismAnchorPoint(s.doc,p.electronSource,&x);arrows::mechanismAnchorPoint(s.doc,p.electronTarget,&y);if(site==4){auto points=arrows::mechanismRadicalPoints(s.doc,ring[0]);if(p.electronSource.kind==ObjectKind::Atom)x=points.front();else y=points.front();}s.activateCommand(arrows::presetById(49)->sourceCommand);return s.gesture(PointerPhase::Down,x).ok()&&s.gesture(PointerPhase::Move,(x+y)*.5+Vec2(0,12)).ok()&&s.gesture(PointerPhase::Up,y).ok();};
        require(draw(first)&&draw(second),"draw directed arrows");int arrowsAlive=0;std::vector<arrows::ArrowParams> inputs;for(const auto& record:s.doc.arrows().records())if(record.isAlive()){++arrowsAlive;arrows::ArrowParams p;bool ok=false;arrows::readArrow(s.doc,record.id,&p,&ok);require(ok&&!p.head.atBegin&&p.head.atEnd,"each arrow is single-headed");inputs.push_back(p);}require(arrowsAlive==2,"carbene arrows never merge");
        std::vector<mechanism::ElectronMove> moves;auto inferred=mechanism::inferElectronMoves(s.doc,inputs,&moves);require(inferred.ok(),"atom and dot anchors both calculate: "+inferred.message);
        auto source=s.doc;s.selected=s.all();auto before=s.doc.digest();app.generateMechanismStep();require(s.doc.digest()!=before,"generate cyclopropane: "+app.status);
        std::map<ObjectId,ObjectId> product;for(auto ref:s.selected)if(ref.kind==ObjectKind::Atom)product[studio_mechanism_products::sourceAtom(s.doc,ref.id)]=ref.id;
        require(product.count(a)&&product.count(b)&&product.count(ring[0]),"product maps all cycloaddition atoms");auto c=product[ring[0]],pa=product[a],pb=product[b];require(!s.doc.atoms().alive(c)->semantics.radical&&s.doc.bondBetween(c,pa)!=kInvalidObjectId&&s.doc.bondBetween(c,pb)!=kInvalidObjectId,"carbene consumed and triangle formed");
        for(auto edge:std::vector<std::pair<ObjectId,ObjectId>>{{c,pa},{c,pb},{pa,pb}})require(std::abs(length(s.doc.atoms().alive(edge.first)->position-s.doc.atoms().alive(edge.second)->position)-22)<.15,"regular equilateral small ring");
        auto after=s.doc.digest();require(s.undo().ok()&&s.doc.digest()==before&&s.undo(true).ok()&&s.doc.digest()==after,"whole generated step undoes");
        if(site==1){s.selected.clear();s.fit();s.save(dir+"/carbene-cyclopropane.cdxml",true);app.screenshot(dir+"/carbene-cyclopropane.png",false,false);}++cases;
    }
    Document source;source.setDefaultBondLength(22);ObjectId a,b,bond;source.addAtom(Vec2(),7,&a);source.addAtom(Vec2(60,0),7,&b);source.addBond(a,b,&bond);Document product=source;product.setBondOrder(bond,BondOrder::Triple);for(auto id:{a,b})product.extensions(ObjectRef(ObjectKind::Atom,id)).set("studio.mechanism.source.atom",std::to_string(id));std::vector<ObjectRef> made{ObjectRef(ObjectKind::Atom,a),ObjectRef(ObjectKind::Atom,b)};
    auto report=studio_local_cleanup::run(app.h,product,source,made);require(report.changed&&std::abs(length(product.atoms().alive(a)->position-product.atoms().alive(b)->position)-22)<1e-7,"two-atom byproduct is cleaned");
    std::ofstream(dir+"/carbene-current-checks.json")<<"{\"atom_and_symbol_cases\":"<<cases<<",\"two_distinct_arrows\":true,\"equilateral_product\":true,\"small_byproduct_cleanup\":true,\"undo_redo\":true}";
}
static void checkOwnedElectronEndpoints(const std::string& dir){
    auto require=[](bool ok,const std::string& why){if(!ok)throw std::runtime_error("electron ownership: "+why);};int cases=0;
    for(bool radical:{false,true}){Document doc;doc.setDefaultBondLength(22);ObjectId from,to,methyl;doc.addAtom(Vec2(0,0),radical?6:8,&from);doc.addAtom(Vec2(70,0),6,&to);
        auto sem=doc.atoms().alive(from)->semantics;sem.charge=radical?0:-1;sem.radical=radical?uint8_t(Radical::Doublet):0;sem.implicitHydrogens=radical?3:0;doc.setAtomSemantics(from,sem);
        sem=doc.atoms().alive(to)->semantics;sem.charge=radical?0:1;sem.radical=radical?uint8_t(Radical::Doublet):0;sem.implicitHydrogens=3;doc.setAtomSemantics(to,sem);
        if(!radical){doc.addAtom(Vec2(-22,0),6,&methyl);doc.addBond(methyl,from,nullptr);}
        const auto& boxes=arrows::mechanismVisualBoxes(doc);std::string expected;
        auto point=[&](ObjectId id,bool marker){if(!marker)return doc.atoms().alive(id)->position;const auto& box=boxes.at(id);return radical?box.radicalPoints.front():(box.charge.min+box.charge.max)*.5;};
        for(bool sourceMarker:{false,true})for(bool targetMarker:{false,true}){
            auto p=arrows::resolvePreset(radical?57:49,point(from,sourceMarker),point(to,targetMarker),.6);p.mechanism=true;p.electronSource=ObjectRef(ObjectKind::Atom,from);p.electronTarget=ObjectRef(ObjectKind::Atom,to);p.sourceVisualAnchor=sourceMarker?(radical?4:2):1;p.targetVisualAnchor=targetMarker?(radical?4:2):1;
            std::vector<arrows::ArrowParams> params{p};if(radical)params.push_back(arrows::reversedArrow(p));std::vector<mechanism::ElectronMove> moves;auto e=mechanism::inferElectronMoves(doc,params,&moves);require(e.ok(),"body and marker calculate: "+e.message);
            Document product=doc;std::vector<ObjectRef> made;e=mechanism::generateNextStep(product,moves,&made);require(e.ok(),"generate equivalent product");auto key=mechanism::infer_detail::resultKey(product,made);if(expected.empty())expected=key;else require(key==expected,"same chemistry for body and marker endpoints");++cases;
        }
        if(!radical){AnnotationRecord marker;marker.anchors[0]=from;marker.geometry[0]=point(from,true);ObjectId symbol;doc.addAnnotation(ObjectKind::Symbol,marker,&symbol);auto p=arrows::resolvePreset(49,point(from,true),point(to,false),.6);p.mechanism=true;p.electronSource=ObjectRef(ObjectKind::Symbol,symbol);p.electronTarget=ObjectRef(ObjectKind::Atom,to);std::vector<mechanism::ElectronMove> moves;auto e=mechanism::inferElectronMoves(doc,{p},&moves);require(e.ok()&&!moves.empty()&&moves.front().source==ObjectRef(ObjectKind::Atom,from),"owned symbol resolves to its atom");++cases;}
    }
    std::ofstream(dir+"/electron-owner-checks.json")<<"{\"cases\":"<<cases<<",\"positive_negative_radical\":true,\"body_marker_equivalence\":true,\"owned_symbols\":true}";
}
void App::currentFixesCheck(const std::string& dir){
    if(GetFileAttributesW(W(dir+"/carbene-fill-check").c_str())!=INVALID_FILE_ATTRIBUTES){
        if(GetFileAttributesW(W(dir+"/haloform-input.cdxml").c_str())!=INVALID_FILE_ATTRIBUTES){
            auto e=s.open(dir+"/haloform-input.cdxml");if(!e.ok())throw std::runtime_error(e.message);
            ObjectId carbon=kInvalidObjectId;
            for(const auto& atom:s.doc.atoms().records())if(atom.isAlive()&&atom.element==6){
                int cl=0,h=0;for(auto id:s.doc.neighbours(atom.id)){int z=s.doc.atoms().alive(id)->element;cl+=z==17;h+=z==1;}
                if(cl==3&&h==1)carbon=atom.id;
            }
            if(carbon==kInvalidObjectId)throw std::runtime_error("missing haloform fixture");
            s.selected.clear();const auto center=s.doc.atoms().alive(carbon)->position;
            for(const auto& record:s.doc.arrows().records())if(record.isAlive()){
                arrows::ArrowParams p;bool ok=false;arrows::readArrow(s.doc,record.id,&p,&ok);
                if(ok&&p.mechanism&&length(p.end-center)<3*s.doc.defaultBondLength())s.selected.emplace_back(ObjectKind::Arrow,record.id);
            }
            if(s.selected.size()!=3)throw std::runtime_error("expected three haloform arrows");
            generateMechanismStep();int dots=0;
            for(auto ref:s.selected)if(ref.kind==ObjectKind::Atom&&studio_mechanism_products::sourceAtom(s.doc,ref.id)==carbon){
                if(!mechanism::singletCarbene(*s.doc.atoms().alive(ref.id)))throw std::runtime_error("product missing singlet");
                for(const auto& p:s.scene.primitives())if(p.source==ref&&p.z==12&&p.points.size()==32)++dots;
            }
            if(dots!=2)throw std::runtime_error("expected two carbene dots: "+status);
            s.selected.clear();s.fit();s.save(dir+"/haloform-result.cdxml",true);screenshot(dir+"/haloform-result.png");
        }
        checkCurrentCarbene(*this,dir);
        checkChairLayout(*this,dir);
        s.cancel();s.doc=Document();s.history.clear();s.selected.clear();
        PathRecord path;path.closed=true;path.points={Vec2(0,0),Vec2(30,0),Vec2(30,30),Vec2(0,30)};
        ObjectId id;s.doc.addPath(path,&id);s.refresh();s.selected={ObjectRef(ObjectKind::Path,id)};
        uint32_t color=0x1969caff;applyShapeFill(color,true);
        bool painted=false;for(const auto& prim:s.scene.primitives())if(prim.source==s.selected.front()&&prim.style.fill.enabled&&prim.style.fill.rgba==color)painted=true;
        if(!painted)throw std::runtime_error("pattern fill missing from scene");
        if(!s.save(dir+"/filled.cdxml",true).ok())throw std::runtime_error("save filled pattern");
        Session back;if(!back.open(dir+"/filled.cdxml").ok()||back.doc.paths().records().empty()||
            !back.doc.paths().records().front().fillEnabled||back.doc.paths().records().front().fillRGBA!=color)throw std::runtime_error("reopen filled pattern");
        bool reopenedFill=false;
        for(const auto& prim:back.scene.primitives())if(prim.source.kind==ObjectKind::Path && prim.style.fill.enabled && prim.style.fill.rgba==color)reopenedFill=true;
        if(!reopenedFill)throw std::runtime_error("reopened path fill missing from scene");
        graphics::ShapeParams circle;circle.form=graphics::ShapeForm::Circle;
        circle.frame.centre=Vec2(80,80);circle.frame.axisU=Vec2(30,0);circle.frame.axisV=Vec2(0,30);
        ObjectId circleId;graphics::addShape(s.doc,circle,.6,&circleId);
        s.selected={ObjectRef(ObjectKind::Arrow,circleId)};s.refresh();
        applyGraphicsStyle(0,0xcc2244ff,false,true);applyShapeFill(color,true);
        bool circleFill=false;
        for(const auto& prim:s.scene.primitives())if(prim.source==s.selected.front() && prim.style.fill.enabled && prim.style.fill.rgba==color)circleFill=true;
        if(!circleFill)throw std::runtime_error("circle fill was replaced by outline color");
        int pullCases=0;
        for(const auto& item:compounddata::index()){
            const auto* compound=item.second.entry;if(!compound)continue;
            const auto label=item.second.spelling;
            const auto* preset=compounddata::hydride(label);
            const auto* donor=mechanism::compactLonePairGroup(label);
            if(!preset&&(!donor||!donor->hydrogens))continue;
            const int count=preset?1:donor->hydrogens;
            for(int charge=0;charge<=((donor&&donor->hydrogens)?1:0);++charge){
                Document d;ObjectId host;d.addAtom(Vec2(0,0),6,&host);
                d.setAtomLabel(host,label);
                auto state=d.atoms().alive(host)->semantics;state.charge=charge;state.nodeType=uint8_t(NodeType::Nickname);d.setAtomSemantics(host,state);
                if(charge){ObjectId methyl;d.addAtom(Vec2(-30,0),6,&methyl);d.addBond(host,methyl,nullptr);}
                for(int n=0;n<count;++n){
                    ObjectId h;auto err=exposeAttachedProton(d,host,Vec2(30,n*25),&h,label.front()=='H');
                    auto f=studio::analyze(d,{ObjectRef(ObjectKind::Atom,host)});
                    if(!err.ok()||d.atoms().alive(host)->semantics.charge!=charge||d.bondBetween(host,h)==kInvalidObjectId||
                       !f.valid||(!charge && f.plain!=compound->formula))throw std::runtime_error("hydrogen extraction "+label+" "+f.plain+" expected "+compound->formula+" "+f.note+" "+err.message);
                    ++pullCases;
                }
            }
        }
        for(const char* name:{"COOH","SO3H","OH","HO","NH2","H2N","SH","CH3","SiH3"}){
            Document d;ObjectId host,carbon,h;
            d.addAtom(Vec2(0,0),6,&host);d.addAtom(Vec2(-30,0),6,&carbon);d.addBond(host,carbon,nullptr);
            if(std::string(name)=="COOH"||std::string(name)=="SO3H")nicknames::apply(d,host,name);
            else {int z=6;for(int el=2;el<=118;++el)if(studio::hydride_labels::count(el,name)>0){z=el;break;}d.setElement(host,z);d.setAtomLabel(host,name);}
            auto before=studio::analyze(d,{ObjectRef(ObjectKind::Atom,host)});
            auto e=exposeAttachedProton(d,host,Vec2(30,0),&h,name[0]=='H');
            auto after=studio::analyze(d,{ObjectRef(ObjectKind::Atom,host)});
            if(!e.ok()||!before.valid||!after.valid||before.plain!=after.plain)throw std::runtime_error(std::string("attached ")+name+" "+e.message+" "+before.plain+" -> "+after.plain+" "+after.note);
            ++pullCases;
        }
        for(const char* name:{"iPr3SiH","PhSiH3","HBpin","NaBH4","9-BBN-H","DIBAL-H","TIPS-H","Hacac","acacH","HFIP","HMDS","PhCCH","C6H6","nHexH","cHexH","HCHO","HNO3","H2SO4","NH2NH2","HOCH2CH2OH","HCOOH","HO2CCO2H"}){
            for(bool front:{false,true}){
                if(front&&name[0]!='H')continue;
                Document d;ObjectId host,h=kInvalidObjectId;d.addAtom(Vec2(0,0),6,&host);
                nicknames::apply(d,host,name);auto before=studio::analyze(d,{ObjectRef(ObjectKind::Atom,host)});
                auto e=exposeAttachedProton(d,host,Vec2(30,0),&h,front);
                std::vector<ObjectRef> all;for(const auto& atom:d.atoms().records())if(atom.isAlive())all.emplace_back(ObjectKind::Atom,atom.id);
                auto after=studio::analyze(d,all);
                if(!e.ok()||!after.valid||after.plain!=before.plain||h==kInvalidObjectId||d.incidentBonds(h).size()!=1)throw std::runtime_error(std::string("structural H ")+name+" "+e.message+" "+before.plain+" -> "+after.plain+" "+after.note);
                ++pullCases;
            }
        }
        std::ofstream(dir+"/hydrogen-extractions.txt")<<pullCases;
        Document oxide;ObjectId ethyl,methyl,hydrogen;
        oxide.addAtom(Vec2(0,0),6,&ethyl);oxide.addAtom(Vec2(30,0),6,&methyl);
        nicknames::apply(oxide,ethyl,"EtOH");
        auto sem=oxide.atoms().alive(ethyl)->semantics;sem.charge=1;oxide.setAtomSemantics(ethyl,sem);
        oxide.addBond(ethyl,methyl,nullptr);
        auto e=exposeAttachedProton(oxide,ethyl,Vec2(0,30),&hydrogen);
        if(!e.ok()||oxide.atoms().alive(ethyl)->semantics.charge!=1)throw std::runtime_error("pulling oxonium H loses charge");
        auto formula=studio::analyze(oxide,{ObjectRef(ObjectKind::Atom,ethyl)});
        if(!formula.valid||formula.plain!="C3H9O (1+)")throw std::runtime_error("explicit oxonium formula: "+formula.plain+" "+formula.note);
        e=studio_mechanism_products::changeHydrogen(oxide,ethyl);
        if(!e.ok()||oxide.atoms().alive(ethyl)->semantics.charge||oxide.atoms().alive(hydrogen))throw std::runtime_error("remove explicit oxonium H");
        std::ofstream(dir+"/fill-passed.txt")<<"passed";
        s.dirty=false;PostMessageW(h,WM_CLOSE,0,0);return;
    }
    if(GetFileAttributesW(W(dir+"/flow-check").c_str())!=INVALID_FILE_ATTRIBUTES){
        auto check=[](bool b,std::string t){if(!b)throw std::runtime_error(t);};
        s.cancel();s.doc=Document();s.history.clear();s.selected.clear();s.input.bindDocument(s.doc.id());s.refresh();
        for(int n:{1,7,12}){
            auto before=s.doc.digest();
            branchFlow(n);
            branch_flow::Model made;
            check(selectedFlow(made)&&int(made.tips.size())==n,"grouped branch count "+status);
            auto id=made.tips.back().id;auto saved=s.doc.digest();
            check(branch_flow::tag(s.doc,id).size()>1,"branch tag");
            arrows::ArrowParams p;bool valid=false;
            check(arrows::readArrow(s.doc,id,&p,&valid).ok()&&valid&&arcContextTarget((p.begin+p.end)*.5)==id,"arrow context");
            branchFlow(1,id);
            branch_flow::Model added;
            check(s.doc.digest()!=saved&&selectedFlow(added)&&added.tips.size()==size_t(n+1),"append "+status);
            auto after=s.doc.digest();
            branchFlow(-1,id);
            branch_flow::Model fewer;
            check(selectedFlow(fewer)&&fewer.tips.size()==size_t(n)&&!s.doc.arrows().alive(id),"remove specific tip "+status);
            check(s.undo().ok()&&s.doc.digest()==after,"undo removal");
            check(s.undo().ok()&&s.doc.digest()==saved,"undo append");
            check(s.undo().ok()&&s.doc.digest()==before,"undo flow");
        }
        showFlowPicker();
        auto picker=FindWindowW(L"MoleculeStudioBranchPicker",nullptr);
        check(picker&&IsWindowVisible(picker),"picker visible");
        auto cell=MAKELPARAM(int((12+26*6+8)*scale),int(48*scale));
        SendMessageW(picker,WM_MOUSEMOVE,0,cell);
        SendMessageW(picker,WM_LBUTTONUP,0,cell);
        branch_flow::Model flow;
        check(selectedFlow(flow)&&flow.tips.size()==7,"picker inserts seven");
        auto id=flow.tips.back().id;
        check(s.pick((flow.tips.back().p.begin+flow.tips.back().p.end)*.5)==s.selected.front(),"whole group pick");
        s.fit();
        auto dragHandle=[&](Vec2 pt,Vec2 delta,bool single){
            auto pixel=s.view().toDevice(pt);
            check(beginFlowDrag(pixel),"drag start");
            updateFlowDrag(pixel+delta,single,true);
            flow=branch_flow::Model();
            check(selectedFlow(flow),"selection after drag");
        };
        auto original=flow.tips.front().p;
        dragHandle(original.end,Vec2(0,38),false);
        check(flow.tips.front().p.end.y>original.end.y&&std::abs(flow.tips.back().p.end.y-flow.tips.front().p.end.y)<1e-5,"all lengths");
        dragHandle(flow.tips.front().p.end,Vec2(0,20),true);
        check(flow.tips.front().p.end.y>flow.tips.back().p.end.y,"independent length");
        auto span=length(flow.step);
        dragHandle(flow.bar.p.end,Vec2(45,0),false);
        check(length(flow.step)>span,"horizontal spacing");
        auto startY=flow.stem.p.begin.y;
        dragHandle(flow.stem.p.begin,Vec2(0,-25),false);
        check(flow.stem.p.begin.y<startY,"stem length");
        std::string flowXml;
        check(studioio::exportXml(s.doc,&flowXml).ok()&&persistence::writeFileAtomic(dir+"/flow.cdxml",flowXml).ok(),"export flow");
        Session reopened;auto openStatus=reopened.open(dir+"/flow.cdxml");
        check(openStatus.ok(),"open flow "+openStatus.message);
        bool editable=false;
        for(auto& rec:reopened.doc.arrows().records())if(rec.isAlive()){
            branch_flow::Model saved;
            if(saved.read(reopened.doc,rec.id)&&saved.tips.size()==7&&saved.owner!=kInvalidObjectId)editable=true;
        }
        check(editable,"CDXML editable flow");
        check(recovery::snapshot(s,W(dir+"/flow.molstudio")),"draft");
        Session restored;check(restored.open(dir+"/flow.molstudio").ok()&&!branch_flow::tag(restored.doc,id).empty(),"native flow reload");
        const std::string xml=R"(<CDXML><page id="1"><t id="2" p="50 50" LineHeight="1"><s size="12">First&#13;</s><s size="14" face="1">Second&#10;Third</s></t><t id="3" p="50 150" LineHeight="2" LineStarts="0 4"><s size="12">TestLine</s></t></page></CDXML>)";
        std::string binary,reason;
        check(cdxbinary::fromXml(xml,binary,reason),"CDX encode "+reason);
        for(bool cdx:{false,true}){
            auto file=dir+(cdx?"/multi.cdx":"/multi.cdxml");
            check(persistence::writeFileAtomic(file,cdx?binary:xml).ok(),"write");
            Session captions;auto e=captions.open(file);check(e.ok(),"caption open "+e.message);
            int rows=0;
            for(auto& t:captions.doc.texts().records())if(t.isAlive()){
                auto value=captions.doc.plainText(t.id);
                check(value=="First\nSecond\nThird"||value=="Test\nLine","line breaks "+value);
                Box box;
                for(auto& p:captions.scene.primitives())if(p.source==ObjectRef(ObjectKind::Text,t.id)&&!p.bounds.empty()){box.add(p.bounds.min);box.add(p.bounds.max);}
                check(box.height()>(value=="Test\nLine"?14:25),"overlap "+std::to_string(box.height()));
                ++rows;
            }
            check(rows==2,"caption count");
        }
        Session cross;
        studioio::Page page;page.x=-100;page.y=-100;page.width=100;page.height=200;page.across=2;
        page.store(cross.doc);
        ObjectId carbon,tip,bond;
        cross.doc.addAtom(Vec2(-4,-2),6,&carbon);cross.doc.addAtom(Vec2(20,10),6,&tip);
        cross.doc.addBond(carbon,tip,&bond);cross.doc.setBondOrder(bond,BondOrder::Double);
        cross.refresh();
        auto overlay=cross.overlay(false);
        int segments=0;
        for(auto& p:overlay.scene().primitives())if(p.points.size()==2&&p.points[0].x==0&&p.points[1].x==0){
            ++segments;check(p.points[1].y<0||p.points[0].y>0,"page line covers bond");
        }
        check(segments>=2,"split page guide");
        s.dirty=true;
        recoveryTick();lastEditAt=GetTickCount64()-2000;recoveryTick();
        check(recoveryJob.valid(),"background snapshot started");
        recoveryJob.wait();recoveryTick();
        check(draftWritten&&savedRecoverySerial==s.serial,"background snapshot completed");
        auto path=draft.path;clearDraft();
        check(GetFileAttributesW(path.c_str())==INVALID_FILE_ATTRIBUTES,"draft cleanup");
        std::ofstream(dir+"/flow-ok.txt")<<"passed";
        s.dirty=false;PostMessageW(h,WM_CLOSE,0,0);return;
    }
    if(GetFileAttributesW(W(dir+"/repeat-layout-check").c_str())!=INVALID_FILE_ATTRIBUTES){
        auto require=[](bool ok,const std::string& msg){if(!ok)throw std::runtime_error(msg);};
        s.cancel();s.doc=Document();s.history.clear();s.selected.clear();s.input.bindDocument(s.doc.id());
        auto& doc=s.doc;doc.setDefaultBondLength(24);
        std::vector<ObjectId> chain;
        for(int i=0;i<12;++i){
            ObjectId id,edge;doc.addAtom(Vec2(80+i*20.78460969,180+(i%2)*12),6,&id);
            if(i){
                doc.addBond(chain.back(),id,&edge);
                if(i==3||i==9)doc.setBondOrder(edge,BondOrder::Double);
            }
            chain.push_back(id);
        }
        auto keep=repeat_chain::collapse(doc,{chain[2],chain[3]});
        auto expandId=repeat_chain::collapse(doc,{chain[7],chain[8],chain[9],chain[10]});
        auto labels=doc.groups().alive(keep)->members;
        auto number=labels.back().id;
        doc.setTextPlain(number,"10");
        doc.setTextPlain(doc.groups().alive(expandId)->members.back().id,"2");
        doc.setAtomPosition(chain[11],doc.atoms().alive(chain[10])->position+Vec2(48,-24));
        s.refresh();s.selected={{ObjectKind::Group,expandId}};
        auto frame=selectionHandlePoints();
        require(frame.size()>=8,"repeat selection frame");
        auto hit=[&](Vec2 p){return repeatContextAt(p,s.pick(p));};
        ObjectRef expected(ObjectKind::Group,expandId);
        for(double x:{.02,.5,.98})for(double y:{.02,.5,.98}){
            Vec2 p(frame[0].x+(frame[7].x-frame[0].x)*x,frame[0].y+(frame[7].y-frame[0].y)*y);
            require(hit(p)==expected,"repeat frame context");
        }
        s.selected.clear();
        require(hit((frame[0]+frame[7])*.5)==expected,"unselected repeat interior");
        require(hit(doc.atoms().alive(chain[8])->position)==expected,"repeat atom context");
        require(hit((doc.atoms().alive(chain[8])->position+doc.atoms().alive(chain[9])->position)*.5)==expected,"repeat bond context");
        require(hit(doc.atoms().alive(chain[2])->position)==ObjectRef(ObjectKind::Group,keep),"other repeat");
        require(!hit(Vec2(-500,-500)).valid(),"outside repeat frame");
        s.selected={expected};
        auto before=doc.digest();
        collapseRepeat();
        require(!doc.groups().alive(expandId)&&doc.groups().alive(keep)&&doc.stats().aliveAtoms==16,"expand one of two units: "+status);
        auto checkBonds=[&](){
            for(auto& b:doc.bonds().records())if(b.isAlive()){
                double span=length(doc.atoms().alive(b.beginAtom)->position-doc.atoms().alive(b.endAtom)->position);
                require(std::abs(span-24)<1.0,"irregular expanded bond: "+std::to_string(span)+" "+status);
            }
        };
        checkBonds();
        require(s.undo().ok()&&doc.digest()==before,"one undo restores both repeats");
        s.selected={{ObjectKind::Group,expandId}};collapseRepeat();
        for(auto ref:labels)if(ref.kind==ObjectKind::Text)doc.setTextPosition(ref.id,Vec2(500,760));
        s.selected.clear();s.refresh();
        execute(Button("ctxClean","整理结构","","@clean"));
        require(doc.groups().alive(keep)&&doc.plainText(number)=="10","retain folded count");
        for(auto ref:labels)if(ref.kind==ObjectKind::Text)
            require(length(doc.texts().alive(ref.id)->position-doc.atoms().alive(chain[2])->position)<65,"manual cleanup leaves a stranded caption: "+status);
        require(s.save(dir+"/repeat-clean.cdxml",true).ok(),"save cleaned repeat");
        std::ofstream(dir+"/repeat-layout-ok.txt")<<"passed";
        s.dirty=false;PostMessageW(h,WM_CLOSE,0,0);return;
    }
    if(GetFileAttributesW(W(dir+"/skin-check").c_str())!=INVALID_FILE_ATTRIBUTES){
        auto require=[](bool valid,const char* message){if(!valid)throw std::runtime_error(message);};
        chooseArrowPreset(58);
        ribbonPinned=true;
        ribbonVisible=true;
        ribbonTab=1;
        SetWindowPos(h,nullptr,0,0,int(1500*scale),int(820*scale),SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
        for(bool compact:{false,true}){
            ribbonCompact=compact;
            layout();
            require(arrowToolPreview.Width>0,"arrow preview is laid out");
            if(!compact&&!ribbonIconsOnly)require(arrowToolPreview.Height==54,"expanded arrow preview is the large card");
            s.activateCommand("chooseSelectionTool_Marquee");
            auto digest=s.doc.digest();
            auto point=MAKELPARAM(int((arrowToolPreview.X+arrowToolPreview.Width/2)*scale),
                                  int((arrowToolPreview.Y+arrowToolPreview.Height/2)*scale));
            SendMessageW(h,WM_LBUTTONDOWN,MK_LBUTTON,point);
            SendMessageW(h,WM_LBUTTONUP,0,point);
            require(s.entries[s.activeIndex].command==arrowCommand(),"arrow card activates its drawing tool");
            require(digest==s.doc.digest(),"tool activation leaves document content intact");
        }
        ribbonCompact=false;
        layout();
        showSettings(StudioSettingsWindow::kSkin);
        auto& sw=settingsWindow;
        sw.skinPath=W(dir+"/skin.ini");
        sw.skinDraft=studio_ui::SkinSettings();
        sw.syncSkin();
        for(int id:{StudioSettingsWindow::kThemeChoose,StudioSettingsWindow::kSkinChoose}){
            auto field=GetDlgItem(sw.hwnd,id);
            require(IsWindowVisible(field)&&sw.font&&(HFONT)SendMessageW(field,WM_GETFONT,0,0)==sw.font,"visible skin color button");
        }
        auto select=[&](int index){sw.skinDraft.selected=index;sw.changedSkin();};
        SendMessageW(sw.hwnd,WM_VSCROLL,SB_BOTTOM,0);
        RedrawWindow(sw.hwnd,nullptr,nullptr,RDW_INVALIDATE|RDW_UPDATENOW|RDW_ALLCHILDREN);
        auto clickStyle=[&](int tile){
            RECT cell=sw.styleChoices[tile];
            require(!IsRectEmpty(&cell),"skin tile laid out");
            SendMessageW(sw.hwnd,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM((cell.left+cell.right)/2,(cell.top+cell.bottom)/2));
        };
        select(2);clickStyle(5);
        require(sw.skinDraft.selected==9,"last style tile");
        clickStyle(0);
        require(sw.skinDraft.selected==2,"classic tile restores chosen color");
        select(0);
        SendMessageW(sw.hwnd,WM_VSCROLL,SB_TOP,0);
        require(sw.scrollY==0,"skin scroll back to top");
        sw.skinDraft.colors[0]=RGB(57,90,153);
        sw.skinDraft.themes[0]=RGB(230,240,211);
        select(1);
        sw.skinDraft.colors[1]=RGB(34,107,84);
        sw.skinDraft.themes[1]=RGB(242,221,216);
        sw.changedSkin();
        require(sw.save(),"save custom colors");
        auto reloaded=studio_ui::SkinSettings::load(sw.skinPath);
        require(reloaded.themes==sw.skinDraft.themes&&studio_ui::nativeColor(studio_ui::skinColors().frame)==RGB(242,221,216),"independent theme colors persist");
        require(reloaded.selected==1&&reloaded.colors[0]==RGB(57,90,153)&&reloaded.colors[1]==RGB(34,107,84),"two preset overrides persist independently");
        require(teal.GetValue()==studio_ui::SkinColors(RGB(34,107,84)).accent.GetValue(),"saved accent reaches the main window");
        screenshot(dir+"/graphics-green.png");
        select(0);
        SendMessageW(sw.hwnd,WM_COMMAND,MAKEWPARAM(StudioSettingsWindow::kSkinReset,BN_CLICKED),0);
        require(sw.save(),"reset current preset");
        reloaded=studio_ui::SkinSettings::load(sw.skinPath);
        require(reloaded.themes[0]==CLR_INVALID&&reloaded.themes[1]==RGB(242,221,216)&&reloaded.selected==0&&reloaded.colors[0]==studio_ui::skinPresets()[0].color&&reloaded.colors[1]==RGB(34,107,84),"reset affects only the current preset");
        screenshot(dir+"/graphics-blue.png");
        SendMessageW(sw.hwnd,WM_COMMAND,MAKEWPARAM(StudioSettingsWindow::kSkinDefaults,BN_CLICKED),0);
        require(sw.skinDraft.themes==studio_ui::SkinSettings().themes&&sw.skinDraft.colors==studio_ui::SkinSettings().colors&&sw.skinDirty,"reset all colors as a draft");
        require(studio_ui::SkinSettings::load(sw.skinPath).colors[1]==RGB(34,107,84),"defaults wait for save");
        require(sw.save()&&studio_ui::SkinSettings::load(sw.skinPath).colors==studio_ui::SkinSettings().colors,"default palette persisted");
        if(GetFileAttributesW(W(dir+"/cad-check").c_str())!=INVALID_FILE_ATTRIBUTES){
            auto original=studio_ui::currentSkin(),dark=original;
            dark.selected=5;studio_ui::applySkin(dark);
            sw.skinDraft=dark;sw.syncSkin();
            ShowWindow(sw.hwnd,SW_SHOWNOACTIVATE);
            auto capture=[&](const char* name){RedrawWindow(sw.hwnd,nullptr,nullptr,RDW_INVALIDATE|RDW_UPDATENOW|RDW_ALLCHILDREN);RECT r;GetWindowRect(sw.hwnd,&r);HDC dc=GetDC(sw.hwnd),mem=CreateCompatibleDC(dc);auto bmp=CreateCompatibleBitmap(dc,r.right-r.left,r.bottom-r.top);auto old=SelectObject(mem,bmp);PrintWindow(sw.hwnd,mem,2);SelectObject(mem,old);Bitmap image(bmp,nullptr);UINT n=0,bytes=0;GetImageEncodersSize(&n,&bytes);std::vector<BYTE> data(bytes);auto codecs=(ImageCodecInfo*)data.data();GetImageEncoders(n,bytes,codecs);for(UINT i=0;i<n;++i)if(wcscmp(codecs[i].MimeType,L"image/png")==0)image.Save(W(dir+"/"+name+".png").c_str(),&codecs[i].Clsid,0);DeleteObject(bmp);DeleteDC(mem);ReleaseDC(sw.hwnd,dc);};
            for(int page:{0,1,2,3,4,5,7,8,9,10,11}){
                sw.select(page);
                if(page==9)capture("skin-colors");
                capture(("cad-"+std::to_string(page)).c_str());
            }
            sw.select(5);
            require(ListView_GetBkColor(GetDlgItem(sw.hwnd,961))==studio_ui::nativeColor(studio_ui::dialogPalette().panel),"CAD completion list color");
            studio_ui::applySkin(original);
        }
        std::ofstream(dir+"/skin-checks.json")<<"{\"arrow_preview\":true,\"compact_arrow_preview\":true,\"skin_overrides\":true,\"skin_reset\":true}";
        s.dirty=false;
        PostMessageW(h,WM_CLOSE,0,0);
        return;
    }

    if(GetFileAttributesW(W(dir+"/catalytic-v2-check").c_str())!=INVALID_FILE_ATTRIBUTES){checkCatalyticV2(*this,dir);s.dirty=false;PostMessageW(h,WM_CLOSE,0,0);return;}
    if(GetFileAttributesW(W(dir+"/catalytic-check").c_str())!=INVALID_FILE_ATTRIBUTES){checkCatalytic(*this,dir);s.dirty=false;PostMessageW(h,WM_CLOSE,0,0);return;}
    if(GetFileAttributesW(W(dir+"/sharp-arrow-check").c_str())!=INVALID_FILE_ATTRIBUTES){checkSharpArrows(*this,dir);s.dirty=false;PostMessageW(h,WM_CLOSE,0,0);return;}
    if(GetFileAttributesW(W(dir+"/mechanism-color-check").c_str())!=INVALID_FILE_ATTRIBUTES){checkMechanismColors(*this,dir);s.dirty=false;PostMessageW(h,WM_CLOSE,0,0);return;}
    if(GetFileAttributesW(W(dir+"/calculator-check").c_str())!=INVALID_FILE_ATTRIBUTES){checkCalculator(*this,dir);s.dirty=false;PostMessageW(h,WM_CLOSE,0,0);return;}
    if(projectionChecking){checkProjectionTemplates(*this,dir);checkProjectionMechanisms(*this,dir);s.dirty=false;PostMessageW(h,WM_CLOSE,0,0);return;}
    ribbonVisible=true;ribbonCompact=false;
    // Check the actual Win32 layout at a narrow but ordinary desktop width.
    RECT originalWindow;GetWindowRect(h,&originalWindow);const int originalTab=ribbonTab;
    SetWindowPos(h,nullptr,0,0,int(900*scale),int(800*scale),SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
    auto checkCompact=[&](int tab){ribbonTab=tab;layout();if(visibleGroups().empty()||visibleGroups().front().r.Y!=kGroupsTop)throw std::runtime_error("responsive ribbon has no first row");for(const auto& group:visibleGroups())if(group.r.X>=0&&group.r.Y>kGroupsTop)throw std::runtime_error("responsive ribbon wraps at 900 logical pixels");};
    checkCompact(0);if(!homeAutoCompact)throw std::runtime_error("home ribbon not compact at 900 logical pixels");
    float tabEnd=0;for(size_t i=0;i<ribbonTabs.size();++i)if(i!=3)tabEnd=std::max(tabEnd,ribbonTabs[i].r.GetRight());
    for(const auto& b:quick)if(b.r.X>=0&&b.id!="fileMenu"&&b.r.X<tabEnd+8.f)throw std::runtime_error("quick control overlaps a tab");
    int previousVisible=0;bool savedCompact=ribbonCompact;ribbonCompact=false;
    for(int logicalWidth:{900,1100,1300,1500}){
        SetWindowPos(h,nullptr,0,0,int(logicalWidth*scale),int(800*scale),SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);ribbonTab=0;layout();int shown=0;
        for(const auto& group:groups){if(group.r.X<0||group.r.Y!=kGroupsTop)throw std::runtime_error("home group hidden or wrapped");for(const auto& button:group.items)if(button.r.X>=0){++shown;if(button.r.GetBottom()>group.r.GetBottom()-19)throw std::runtime_error("home icon overlaps group caption");}for(const auto& button:chemistryQuick)if(button.r.X>=0&&button.r.IntersectsWith(group.r))throw std::runtime_error("home tool overlaps quick action");}
        if(shown<=18||shown<previousVisible)throw std::runtime_error("home does not progressively expand");previousVisible=shown;
        screenshot(dir+"/ribbon-home-"+std::to_string(logicalWidth)+".png");
    }
    ribbonCompact=savedCompact;SetWindowPos(h,nullptr,0,0,int(900*scale),int(800*scale),SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
    checkCompact(1);if(!graphicsAutoCompact)throw std::runtime_error("graphics ribbon not compact at 900 logical pixels");
    checkCompact(5);if(ribbonIconsOnly)throw std::runtime_error("template ribbon compressed despite fitting one row at 900px");
    // At smaller widths captions give way to complete grids of icon buttons.
    for(int logicalWidth:{640,900,1100,1500})for(int tab:{1,2,4,5,6}){
        SetWindowPos(h,nullptr,0,0,int(logicalWidth*scale),int(800*scale),SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);ribbonTab=tab;ribbonCompact=false;layout();
        if(tab==5&&logicalWidth>=900&&ribbonIconsOnly)throw std::runtime_error("template captions hidden while one row fits");
        for(const auto& group:visibleGroups()){
            if(group.r.Y!=kGroupsTop||group.r.GetRight()>width/scale)throw std::runtime_error("icon ribbon wraps or clips");
            for(const auto& button:group.items)if(button.r.X>=0){if(button.r.GetRight()>group.r.GetRight()||button.r.GetBottom()>group.r.GetBottom()-19)throw std::runtime_error("icon button outside group");if(logicalWidth==900&&tab!=6&&ribbonIconsOnly&&(button.r.Width>24||button.r.Height>22))throw std::runtime_error("narrow button retains caption width");}
            if(logicalWidth==900)for(const auto& button:group.items)if(button.r.X<0)throw std::runtime_error("900px icon layout hides a tool");
            if(tab==6&&group.name=="生成产物"){if(group.items.size()!=3||group.r.Width>142)throw std::runtime_error("generation buttons not one column");for(size_t j=0;j<3;++j){auto r=group.items[j].r;if(r.X!=group.items[0].r.X||r.Height>22||(j&&r.Y<=group.items[j-1].r.Y))throw std::runtime_error("generation buttons not stacked rectangles");}}
        }
        if(logicalWidth==900||logicalWidth==1500)screenshot(dir+"/ribbon-tab-"+std::to_string(tab)+"-"+std::to_string(logicalWidth)+".png");
    }
    std::ofstream(dir+"/responsive-icons-checks.json")<<"{\"widths\":[640,900,1100,1500],\"tabs\":[1,2,4,5,6],\"icon_grid\":true,\"stacked_generation_buttons\":true}";
    auto originalArrow=arrowPreset;chooseArrowPreset(25);
    if(arrowPreset!=58||arrowPresetName().find("270")!=std::string::npos||arrowCommand()!=arrows::presetById(58)->sourceCommand)throw std::runtime_error("retired fixed-angle preset returns to toolbar");
    chooseArrowPreset(originalArrow);ribbonTab=6;layout();
    for(const auto& group:mechanismGroups)for(const auto& button:group.items)if(button.id=="mechanism.positive"){
        hover=button.id;showToolTip();LOGFONTW font={};auto handle=(HFONT)SendMessageW(toolTip,WM_GETFONT,0,0);
        if(!handle||!GetObjectW(handle,sizeof(font),&font)||std::abs(font.lfHeight)!=toolTipBaseHeight+MulDiv(2,toolTipFontDpi,72))throw std::runtime_error("tooltip did not grow two points");
        hideToolTip();hover.clear();
    }
    ribbonCompact=savedCompact;
    SetWindowPos(h,nullptr,0,0,originalWindow.right-originalWindow.left,originalWindow.bottom-originalWindow.top,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);ribbonTab=originalTab;layout();
    checkMetalExpansionLayout(*this,dir);arrowSizePreviewCheck(*this,dir);checkCurrentAlkoxides(*this,dir);checkMetalLabels(*this,dir);checkCurrentCarbene(*this,dir);checkOwnedElectronEndpoints(dir);checkBaseByproduct(*this,dir);checkMultilineByproducts(*this,dir);checkReciprocalArrows(*this,dir);
    int typographyCases=0;for(const char* font:{"Times New Roman","Arial"})for(double size:{8.,14.,10.}){checkBaseByproduct(*this,dir,font,size);++typographyCases;}std::ofstream(dir+"/bh-typography-checks.json")<<"{\"font_size_cases\":"<<typographyCases<<",\"matches_single_run_BH\":true,\"baseline\":true,\"editable_atoms\":true}";
    // Validate standard electron-state properties without private attributes.
    Document states;ObjectId id;for(int state=0;state<4;++state){states.addAtom(Vec2(state*40.,0),6,&id);auto sem=states.atoms().alive(id)->semantics;sem.implicitHydrogens=state==0?2:3;sem.radical=state==0?uint8_t(Radical::Singlet):state==1?uint8_t(Radical::Doublet):0;sem.charge=state==2?1:state==3?-1:0;states.setAtomSemantics(id,sem);}
    auto xml=persistence::writeCdxmlToString(states);if(xml.find("Radical=\"Singlet\"")==std::string::npos||xml.find("Radical=\"Doublet\"")==std::string::npos||xml.find("Charge=\"-1\"")==std::string::npos||xml.find("Charge=\"1\"")==std::string::npos)throw std::runtime_error("standard electron properties");Document reloaded;auto e=persistence::readCdxml(xml,reloaded);if(!e.ok()||reloaded.atoms().alive(0)->semantics.radical!=uint8_t(Radical::Singlet)||reloaded.atoms().alive(1)->semantics.radical!=uint8_t(Radical::Doublet))throw std::runtime_error("standard electron reload");std::ofstream(dir+"/electron-states-standard.cdxml")<<xml;
    if(xml.find("<represent")==std::string::npos||xml.find("SymbolType=\"Electron\"")==std::string::npos)throw std::runtime_error("standard editable electron symbols");
    Session nativeBack;if(!nativeBack.open(dir+"/electron-states-standard.cdxml").ok())throw std::runtime_error("standard symbols reopen");for(const auto& symbol:nativeBack.doc.symbols().records())if(symbol.isAlive())throw std::runtime_error("attached symbols must be promoted to their atoms");
    std::string binary,decoded,reason;if(!cdxbinary::fromXml(xml,binary,reason)||!cdxbinary::toXml(binary,decoded,reason))throw std::runtime_error("electron CDX conversion: "+reason);
    std::ofstream(dir+"/electron-states-standard.cdx",std::ios::binary).write(binary.data(),binary.size());
    if(decoded.find("<represent")==std::string::npos)throw std::runtime_error("CDX electron ownership lost");
    Session binaryBack;if(!binaryBack.open(dir+"/electron-states-standard.cdx").ok())throw std::runtime_error("CDX states reopen");for(const auto& symbol:binaryBack.doc.symbols().records())if(symbol.isAlive())throw std::runtime_error("CDX electron symbols duplicated");
    std::ofstream(dir+"/current-fixes-checks.json")<<"{\"arrow_sizes_preview\":true,\"metal_labels_and_expansion\":true,\"carbene_atom_symbol_equivalence\":true,\"small_products\":true,\"bh_layout\":true,\"standard_electron_properties\":true}";
    checkProjectionTemplates(*this,dir);checkProjectionMechanisms(*this,dir);checkLiveArcDrag(*this,dir);checkGroupedSave(*this,dir);checkChairLayout(*this,dir);checkNativeCompatibility(*this,dir);s.dirty=false;PostMessageW(h,WM_CLOSE,0,0);
}
