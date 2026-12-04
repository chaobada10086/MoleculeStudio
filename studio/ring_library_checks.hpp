#pragma once
static bool ringCheckMenuSeen=false;
static void CALLBACK closeRingCheckMenu(HWND owner,UINT,UINT_PTR timer,DWORD){
    HWND dialog=FindWindowW(L"MoleculeStudioRingLibrary",nullptr);DWORD process=0;if(dialog)GetWindowThreadProcessId(dialog,&process);
    if(dialog&&process==GetCurrentProcessId()){ringCheckMenuSeen=true;KillTimer(owner,timer);PostMessageW(dialog,WM_COMMAND,IDCANCEL,0);}
}
void App::ringLibraryCheck(const std::string& dir){
    auto require=[](bool ok,const std::string& reason){if(!ok)throw std::runtime_error(reason);};
    for(int n:{3,4,5,6,8,12}){
        s.cancel();s.doc=Document();s.history.clear();s.selected.clear();s.input.bindDocument(s.doc.id());
        std::vector<ObjectId> ids;
        for(int i=0;i<n;++i){ObjectId id;auto pos=Vec2(70,70)+core::direction(i*360./n)*40;
            require(s.doc.addAtom(pos,6,&id).ok(),"create ring atom");ids.push_back(id);}
        for(int i=0;i<n;++i){ObjectId bond;require(s.doc.addBond(ids[i],ids[(i+1)%n],&bond).ok(),"create ring bond");}
        s.refresh();s.selected=s.all();Button button("@insetDash","离域虚线","insetDash","@insetDash");execute(button);
        auto verify=[&](const Document& doc){
            Vec2 center;for(const auto& a:doc.atoms().records())if(a.isAlive())center=center+a.position;center=center*(1./n);
            integration::RingGeometry ring(doc);for(const auto& bond:doc.bonds().records()){
                auto ink=ring.build(bond);int inner=0;
                for(auto& shape:ink.shapes)if(shape.points.size()==2&&shape.kind==bonds::BondShapeKind::Stroke){
                    auto m=(shape.points[0]+shape.points[1])*.5;
                    auto mid=(doc.atoms().alive(bond.beginAtom)->position+doc.atoms().alive(bond.endAtom)->position)*.5;
                    if(dot(m-mid,center-mid)>0.01)++inner;
                }require(inner>=2,"multiple inward dashes per edge");
            }};
        verify(s.doc);
        execute(button);
        s.selected={{ObjectKind::Bond,0},{ObjectKind::Bond,1}};
        execute(button);
        for(const auto& bond:s.doc.bonds().records()){
            auto mark=s.doc.extensions({ObjectKind::Bond,bond.id}).findValue("pst.attr.MoleculeStudioInsetDash");
            require(bool(mark)==(bond.id==0||bond.id==1),"only selected ring edges are marked");
        }
        // Compare the actual strokes against the unstyled molecule before
        // restoring the complete-ring fixture for the persistence checks.
        require(s.undo().ok(),"undo partial dashes");
        integration::RingGeometry plainGeometry(s.doc);
        std::map<ObjectId,size_t> plainCounts;for(const auto& bond:s.doc.bonds().records())plainCounts[bond.id]=plainGeometry.build(bond).shapes.size();
        require(s.undo(true).ok(),"redo partial dashes");
        for(const auto& bond:s.doc.bonds().records()){
            auto ink=integration::RingGeometry(s.doc).build(bond);

            if(bond.id>1){require(ink.shapes.size()==plainCounts.at(bond.id),"unselected ring bond retains its strokes");continue;}
            int inner=0;
            auto mid=(s.doc.atoms().alive(bond.beginAtom)->position+s.doc.atoms().alive(bond.endAtom)->position)*.5;
            for(const auto& shape:ink.shapes)if(shape.points.size()==2&&dot((shape.points[0]+shape.points[1])*.5-mid,Vec2(70,70)-mid)>.01)++inner;
            require(inner>=2,"partial ring dashes face inward");
        }
        s.selected={{ObjectKind::Bond,0},{ObjectKind::Bond,1}};execute(button);s.selected=s.all();execute(button);
        auto styled=s.doc.digest();std::string file=dir+"/inset-"+std::to_string(n)+".cdxml";
        require(s.save(file,true).ok(),"save decorated ring");Session reopened;require(reopened.open(file).ok(),"reopen decorated ring");verify(reopened.doc);
        execute(button);for(const auto& edge:s.doc.bonds().records())require(!s.doc.extensions(ObjectRef(ObjectKind::Bond,edge.id)).findValue("pst.attr.MoleculeStudioInsetDash"),"toggle off");
        require(s.undo().ok()&&s.doc.digest()==styled,"undo toggle");
    }
    for(int n:{5,6}){
        s.cancel();s.doc=Document();s.history.clear();s.selected.clear();s.input.bindDocument(s.doc.id());
        std::vector<ObjectId> ids;
        for(int i=0;i<n;++i){ObjectId id;s.doc.addAtom(Vec2(70,70)+core::direction(i*360./n)*20,6,&id);ids.push_back(id);}
        for(int i=0;i<n;++i){ObjectId id;s.doc.addBond(ids[i],ids[(i+1)%n],&id);if(i%2==1||n==6&&i==n-1)s.doc.setBondOrder(id,BondOrder::Double);}
        int sign=n==6?1:-1;
        if(n==6){auto sem=s.doc.atoms().alive(ids[0])->semantics;sem.aromatic=true;s.doc.setAtomSemantics(ids[0],sem);}
        s.refresh();s.selected={{ObjectKind::Atom,ids[0]}};
        execute(Button("","","",sign>0?"@mechanismPositive":"@mechanismNegative"));
        require(s.doc.atoms().alive(ids[0])->semantics.charge==sign,"ring atom accepts formal charge");
        auto outside=arrows::chargeMarkerCenter(s.doc,*s.doc.atoms().alive(ids[0]),10,nullptr);
        s.selected=s.all();Button dash("","","","@insetDash");execute(dash);
        require(length(arrows::chargeMarkerCenter(s.doc,*s.doc.atoms().alive(ids[0]),10,nullptr)-Vec2(70,70))<1e-6,"charge moved to ring centroid");
        auto file=dir+"/charged-"+std::to_string(n)+".cdxml";require(s.save(file,true).ok(),"save charged ring");
        Session back;require(back.open(file).ok(),"load charged ring");Vec2 sum;const AtomRecord* charged=nullptr;
        for(const auto& a:back.doc.atoms().records())if(a.isAlive()){sum=sum+a.position;if(a.semantics.charge==sign)charged=&a;}
        require(charged&&length(arrows::chargeMarkerCenter(back.doc,*charged,10,nullptr)-sum*(1./n))<1e-6,"charge centered after reopen");
        execute(dash);require(length(arrows::chargeMarkerCenter(s.doc,*s.doc.atoms().alive(ids[0]),10,nullptr)-outside)<1e-6,"toggle restores atom placement");
    }
    {
        s.cancel();s.doc=Document();s.history.clear();s.input.bindDocument(s.doc.id());
        ObjectId a,b,c,ab,bc;s.doc.addAtom(Vec2(0,0),6,&a);s.doc.addAtom(Vec2(0,15),6,&b);s.doc.addAtom(Vec2(15,23),6,&c);
        s.doc.addBond(a,b,&ab);s.doc.addBond(b,c,&bc);s.doc.setBondOrder(bc,BondOrder::Double);s.refresh();s.selected=s.all();
        auto before=s.doc.digest();execute(Button("","","","@insetDash"));
        require(s.doc.bonds().alive(bc)->order==BondOrder::Double&&integration::RingGeometry(s.doc).build(*s.doc.bonds().alive(bc)).shapes.size()>2,"acyclic dashed double");
        require(s.doc.extensions({ObjectKind::Bond,ab}).findValue("pst.attr.MoleculeStudioInsetDash")&&integration::RingGeometry(s.doc).build(*s.doc.bonds().alive(ab)).shapes.size()>2,"selected allylic single has companion dashes");
        require(s.save(dir+"/dashed-double.cdxml",true).ok(),"save dashed double");
        require(s.undo().ok()&&s.doc.digest()==before,"undo dashed double");
    }
    {
        s.cancel();s.doc=Document();s.history.clear();s.selected.clear();s.input.bindDocument(s.doc.id());
        std::vector<ObjectId> atoms;
        std::vector<ObjectRef> both;
        for(int charge:{1,-1}){
            s.activateCommand("chooseRingTool_Benzene");
            Vec2 at(charge*100.,0);
            s.gesture(PointerPhase::Down,at,0);s.gesture(PointerPhase::Up,at,0);
            ObjectId id=s.doc.atoms().records().back().id;
            s.selected={{ObjectKind::Atom,id}};
            execute(Button("","","",charge>0?"@mechanismPositive":"@mechanismNegative"));
            updateInfo();
            require(info.valid&&info.plain==(charge>0?"C6H5 (1+)":"C6H5 (1−)")&&info.mass=="77.1","charged benzene formula and mass: "+info.plain+" "+info.note);
            both.push_back({ObjectKind::Atom,id});
        }
        s.selected=both;updateInfo();
        require(info.valid&&info.components==2&&info.plain=="C12H10"&&info.mass=="154.2","both charged structures in selection card");
    }
    {
        s.cancel();s.doc=Document();s.history.clear();s.input.bindDocument(s.doc.id());
        std::vector<ObjectId> ids(6),ring(6);
        for(int i=0;i<6;++i)s.doc.addAtom(core::direction(i*60.)*30,6,&ids[i]);
        for(int i=0;i<6;++i)s.doc.addBond(ids[i],ids[(i+1)%6],&ring[i]);
        s.doc.setBondOrder(ring[1],BondOrder::Double);s.doc.setBondOrder(ring[4],BondOrder::Double);
        auto sem=s.doc.atoms().alive(ids[3])->semantics;sem.charge=1;s.doc.setAtomSemantics(ids[3],sem);
        s.refresh();s.selected=s.all();execute(Button("","","","@insetDash"));
        auto verify=[&](){
            integration::RingGeometry geometry(s.doc);
            for(int i=0;i<6;++i){
                int strokes=0;
                for(auto& shape:geometry.build(*s.doc.bonds().alive(ring[i])).shapes)
                    if(shape.kind==bonds::BondShapeKind::Stroke&&shape.points.size()==2)++strokes;
                require((i==0||i==5)?strokes==1:strokes>2,"only the two bonds at the saturated carbon omit their dashes");
            }
        };
        verify(); // CH2 between the two double bonds
        ObjectId methyl,h;s.doc.addAtom(Vec2(55,15),6,&methyl);s.doc.addBond(ids[0],methyl,nullptr);
        verify(); // implicit H and one substituent
        s.doc.addAtom(Vec2(55,-15),1,&h);s.doc.addBond(ids[0],h,nullptr);
        verify(); // explicit H and one substituent
    }
    {
        s.cancel();s.doc=Document();s.history.clear();s.input.bindDocument(s.doc.id());
        s.activateCommand("chooseRingTool_Benzene");
        s.gesture(PointerPhase::Down,Vec2(),0);s.gesture(PointerPhase::Up,Vec2(),0);
        Vec2 center;
        for(auto& a:s.doc.atoms().records())center=center+a.position;
        center=center*(1./6);
        auto root=s.doc.atoms().records().front().id;
        auto edge=s.doc.bonds().alive(s.doc.incidentBonds(root).front());
        auto owner=edge->beginAtom==root?edge->endAtom:edge->beginAtom;
        for(Vec2 at:{Vec2(-35,40),Vec2(0,45)}){
            ObjectId sub;s.doc.addAtom(at,6,&sub);s.doc.addBond(root,sub,nullptr);
        }
        s.selected={{ObjectKind::Atom,owner}};
        execute(Button("","","","@mechanismPositive"));
        s.refresh();s.selected=s.all();execute(Button("","","","@insetDash"));
        auto verifyIon=[&](Session& session){
            auto& doc=session.doc;
            ObjectId charge=kInvalidObjectId;
            for(auto& a:doc.atoms().records())if(a.isAlive()&&a.semantics.charge)charge=a.id;
            require(charge!=kInvalidObjectId,"ion retains charge");
            require(length(arrows::chargeMarkerCenter(doc,*doc.atoms().alive(charge),10,nullptr)-center)<.01,"charge centered in branched ring");
            auto f=studio::analyze(doc,session.all());
            require(f.valid&&f.plain=="C8H11 (1+)"&&f.mass=="107.2","branched dienyl ion: "+f.plain+" "+f.note);
        };
        verifyIon(s);updateInfo();require(info.valid&&info.mass=="107.2","selection card shows ion mass");
        require(s.save(dir+"/branched-ion.r62doc").ok(),"save branched ion");
        Session back;require(back.open(dir+"/branched-ion.r62doc").ok(),"reload branched ion");verifyIon(back);
        // The same image can be drawn by styling only the four visible edges.
        for(auto id:s.doc.incidentBonds(root)){
            auto ref=ObjectRef(ObjectKind::Bond,id);
            s.doc.extensions(ref).erase("pst.attr.MoleculeStudioInsetDash");
            s.doc.noteTouchedExtensions(ref,false);
        }
        s.refresh();verifyIon(s);
    }
    {
        s.cancel();s.doc=Document();s.history.clear();s.input.bindDocument(s.doc.id());
        std::vector<Vec2> points={{-19,-21},{-31,-4},{-20,17},{0,10},{0,-10},
                                  {19,-22},{39,-10},{43,8},{28,23},{11,23}};
        std::vector<ObjectId> ids;
        for(auto pos:points){ObjectId id;s.doc.addAtom(pos,6,&id);ids.push_back(id);}
        for(int i=0;i<5;++i)s.doc.addBond(ids[i],ids[(i+1)%5],nullptr);
        std::vector<int> seven={4,5,6,7,8,9,3};
        for(int i=1;i<7;++i)s.doc.addBond(ids[seven[i-1]],ids[seven[i]],nullptr);
        for(auto pair:std::vector<std::pair<int,int>>{{0,-1},{9,1}}){
            s.selected={{ObjectKind::Atom,ids[pair.first]}};
            execute(Button("","","",pair.second<0?"@mechanismNegative":"@mechanismPositive"));
        }
        s.refresh();s.selected=s.all();
        bool found=false;
        for(auto& group:makeMechanismTools())if(group.name=="机理辅助")for(auto& button:group.items)
            if(button.label=="离域虚线"&&button.cmd=="@insetDash"){execute(button);found=true;}
        require(found,"mechanism tab has delocalization tool");
        Vec2 fiveCenter,sevenCenter;
        for(int i=0;i<5;++i)fiveCenter=fiveCenter+points[i];
        for(int i:seven)sevenCenter=sevenCenter+points[i];
        require(length(arrows::chargeMarkerCenter(s.doc,*s.doc.atoms().alive(ids[0]),10,nullptr)-fiveCenter*(1./5))<1e-6,"negative charge centered in five-membered ring");
        require(length(arrows::chargeMarkerCenter(s.doc,*s.doc.atoms().alive(ids[9]),10,nullptr)-sevenCenter*(1./7))<1e-6,"positive charge centered in seven-membered ring");
    }
    if(std::getenv("MOLECULE_STUDIO_INSET_CHECK")){s.dirty=false;PostMessageW(h,WM_CLOSE,0,0);return;}
    require(ring_library::parentCount==129&&ring_library::variantCount==132,"complete parent and variant counts");std::map<std::string,int> counts;
    for(const auto& p:ring_library::parents){++counts[p.category];require(p.firstVariant>=0&&p.firstVariant+p.variantCount<=ring_library::variantCount,"parent variant range");}
    int expected[]={35,12,6,5,6,6,20,20};for(int i=0;i<8;++i)require(counts[ring_library::categories[i]]==expected[i],"category counts match reviewed list");
    {std::set<std::wstring> keys;for(int i=0;i<ring_library::variantCount;++i){auto key=ringVariantKey(i);require(keys.insert(key).second,"unique persistent choice keys");for(auto c:key)require(c<128,"persistent choice keys survive ANSI and Unicode INI files");}}
    std::ofstream manifest(dir+"/native-catalog.tsv");manifest<<"variant\tparent\tform\tformula\tatoms\tbonds\n";
    for(int i=0;i<ring_library::variantCount;++i){
        s.cancel();s.doc=Document();s.history.clear();s.selected.clear();s.input.bindDocument(s.doc.id());double L=i%2?22.5:14.4;s.doc.setDefaultBondLength(L);s.refresh();const auto& v=ring_library::variants[i];const auto& p=ring_library::parents[v.parent];
        auto before=s.doc.digest();ObjectId first=insertRingTemplate(i,Vec2(110,100));require(first!=kInvalidObjectId,std::string("insert ")+p.english);
        require(s.doc.stats().aliveAtoms==size_t(v.atomCount)&&s.doc.stats().aliveBonds==size_t(v.bondCount),std::string("graph size ")+p.english);
        auto f=studio::analyze(s.doc,s.selected);require(f.valid&&f.plain==v.formula,std::string("formula ")+p.english+": "+f.plain+" != "+v.formula+" "+f.note);
        for(int a=0;a<v.atomCount;++a){const auto& source=ring_library::atoms[v.firstAtom+a];auto atom=s.doc.atoms().get(ObjectId(a));require(length(atom->position-(Vec2(110,100)+Vec2(source.x,source.y)*L))<1e-7,"template coordinates and document bond length");for(int b=0;b<a;++b)require(length(atom->position-s.doc.atoms().get(ObjectId(b))->position)>.15*L,"distinct atom positions");}
        auto after=s.doc.digest();require(s.undo().ok()&&s.doc.digest()==before,"one undo removes whole ring");require(s.undo(true).ok()&&s.doc.digest()==after,"redo restores exact ring");
        std::ostringstream filename;filename<<dir<<"/catalog_"<<std::setw(3)<<std::setfill('0')<<i<<".cdxml";require(s.save(filename.str(),true).ok(),"export template");Session back;require(back.open(filename.str()).ok(),"reopen template");auto formula=studio::analyze(back.doc,back.all());require(formula.valid&&formula.plain==v.formula,"template formula survives export/import");
        if(std::string(v.title)=="透视投影"&&std::string(p.key)=="bicyclo[2.2.1]heptane"){
            require(p.variantCount==2&&v.atomCount==7&&v.bondCount==8,"norbornane has two views of the same seven-atom scaffold");
            for(const auto* drawing:{&s,&back}){
                int rearPieces=0,frontPieces=0;
                for(const auto& primitive:drawing->scene.primitives()){
                    if(primitive.source.kind!=ObjectKind::Bond||primitive.kind!=render::PrimKind::Polyline||primitive.points.size()!=2)continue;
                    const auto* layer=drawing->doc.extensions(primitive.source).findValue("pst.attr.MoleculeStudioBridgeLayer");
                    if(!layer)continue;
                    if(*layer=="back")++rearPieces;
                    if(*layer=="front")++frontPieces;
                }
                require(rearPieces==2&&frontPieces==1,"only the rear bridge ink has a gap, including after CDXML reload");
            }
        }
        manifest<<i<<'\t'<<p.english<<'\t'<<v.title<<'\t'<<v.formula<<'\t'<<v.atomCount<<'\t'<<v.bondCount<<'\n';
    }
    int crownCount=0;for(const auto& p:ring_library::parents)if(std::string(p.category)=="冠醚"){++crownCount;const auto& v=ring_library::variants[p.firstVariant];int count=0;for(int i=0;i<v.atomCount;++i)if(ring_library::atoms[v.firstAtom+i].element==8)++count;int n=count*3;auto point=[&](int i){auto a=ring_library::atoms[v.firstAtom+(i+n)%n];return Vec2(a.x,a.y);};for(int i=0;i<n;++i)if(i%3){auto a=point(i-1)-point(i),b=point(i+1)-point(i);require(std::abs(length(a)-1)<1e-5&&std::abs(length(b)-1)<1e-5&&std::abs(a.x*b.x+a.y*b.y+.5)<1e-5,"crown chain-carbon corners are 120-degree zigzags");}}require(crownCount==5,"all five non-benzannulated crowns redrawn");
    require(RingLibraryPicker::matches(35,L"BCP"),"English alias search");require(RingLibraryPicker::matches(2,L"萘"),"Chinese search");require(RingLibraryPicker::matches(19,L"TETRACENE"),"case insensitive English search");
    s.cancel();s.doc=Document();s.history.clear();s.selected.clear();s.input.bindDocument(s.doc.id());s.refresh();ringPreferencesLoaded=true;ringVariant=36;ringRecent.clear();auto before=s.doc.digest();
    beginRingPlacement();require(ringPlacing&&s.doc.digest()==before,"choosing a ring arms placement without document changes");SendMessageW(canvas,WM_KEYDOWN,VK_ESCAPE,0);require(!ringPlacing&&s.doc.digest()==before,"Escape cancels placement without changes");
    beginRingPlacement();auto point=s.view().toDevice(Vec2(100,100));SendMessageW(canvas,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(int(point.x),int(point.y)));SendMessageW(canvas,WM_LBUTTONUP,0,MAKELPARAM(int(point.x),int(point.y)));require(s.doc.stats().aliveAtoms==5&&s.doc.stats().aliveBonds==6,"real canvas click inserts BCP");require(!ringPlacing&&ringRecent.size()==1&&ringRecent[0]==36,"successful placement records most recent variant");
    require(s.undo().ok()&&s.doc.digest()==before,"canvas placement is one undo");
    switchTab(5);layout();Button ringButton("","","","");bool found=false;for(auto& g:visibleGroups())for(auto& b:g.items)if(b.cmd=="@otherRings"){ringButton=b;found=true;}require(found,"replacement toolbar button present");auto location=MAKELPARAM(int((ringButton.r.X+ringButton.r.Width*.5)*scale),int((ringButton.r.Y+ringButton.r.Height*.5)*scale));
    ringCheckMenuSeen=false;SetTimer(h,9,30,closeRingCheckMenu);SendMessageW(h,WM_LBUTTONDOWN,MK_LBUTTON,location);SendMessageW(h,WM_LBUTTONUP,0,location);KillTimer(h,9);require(ringCheckMenuSeen&&!ringPlacing&&s.doc.digest()==before&&IsWindowEnabled(GetAncestor(h,GA_ROOT)),"single click opens real modal menu and cancel preserves document");
    ringCheckMenuSeen=false;SetTimer(h,9,30,closeRingCheckMenu);SendMessageW(h,WM_RBUTTONUP,0,location);KillTimer(h,9);require(ringCheckMenuSeen&&!ringPlacing&&IsWindowEnabled(GetAncestor(h,GA_ROOT)),"right click opens real modal menu and cancel restores owner");
    ringCheckMenuSeen=false;SetTimer(h,9,30,closeRingCheckMenu);SendMessageW(h,WM_LBUTTONDOWN,MK_LBUTTON,location);require(ringHoldPending,"press starts long-press timer");SendMessageW(h,WM_TIMER,4,0);KillTimer(h,9);require(ringCheckMenuSeen,"long-press timer opens real menu");SendMessageW(h,WM_LBUTTONUP,0,location);require(!ringPlacing&&s.doc.digest()==before,"long-press release does not invoke short click after cancel");
    std::ofstream(dir+"/ring-library-checks.json")<<"{\"parents\":129,\"variants\":132,\"categories\":10,\"crown_zigzag_layouts\":5,\"norbornane_perspective\":true,\"all_formulas\":true,\"distinct_positions\":true,\"bond_length_scaling\":true,\"all_native_exports\":true,\"undo_redo\":true,\"canvas_click\":true,\"cancel\":true,\"recent_choice\":true,\"bilingual_alias_search\":true,\"single_click_modal\":true,\"right_click_modal\":true,\"long_press_timer_modal\":true,\"release_no_extra_click\":true}";
    s.dirty=false;PostMessageW(h,WM_CLOSE,0,0);
}

