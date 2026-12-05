#pragma once
inline void expandGroupCheck(App& a,const std::string& dir){
 auto check=[](bool b,const char* why){if(!b)throw std::runtime_error(why);};
 for(const std::string raw:{"coet","coEt","COet","etco"}){
    const auto* group=centerbranches::compactAcyl(raw);
    check(group&&group->spelling=="COEt"&&group->reversed=="EtCO"&&group->groups==std::vector<std::string>{"=O","Et"},
          "recognize a condensed propionyl group in either direction");
    check(chemcompletion::knownSpelling(raw)=="COEt","propionyl input completion");
 }
 for(const std::string raw:{"Co","CoEt","EtCo","CoCl2","Co2+","co"})
    check(!centerbranches::compactAcyl(raw),"preserve cobalt element, compounds and charges");
 check(chemcompletion::knownSpelling("ccl2br")=="CCl2Br"&&chemcompletion::knownSpelling("sicl2br")=="SiCl2Br",
       "lowercase mixed halides at a bond end");
 check(nicknameform::oriented("CCl2Br",true)=="BrCl2C"&&chemcompletion::knownSpelling("brcl2c")=="BrCl2C",
       "reverse tokens without reversing element symbols or separating counts");
 check(!condensed::terminalHalides("ccl4br").label.canOrient&&!condensed::terminalHalides("Bi").label.canOrient,
       "reject overfilled centers and preserve exact element symbols");
 {
    Document d;ObjectId center=kInvalidObjectId;
    check(carbonylinput::apply(d,center,Vec2(30,30)).ok(),"blank chemical site creates carbonyl");
    check(d.stats().aliveAtoms==2&&d.stats().aliveBonds==1,"one carbon and one oxygen");
    auto edge=d.incidentBonds(center).front();const auto* b=d.bonds().alive(edge);
    auto oxygen=b->beginAtom==center?b->endAtom:b->beginAtom;
    check(d.atoms().alive(oxygen)->element==8&&b->order==BondOrder::Double,"oxygen double bond");
    check(carbonylinput::apply(d,center,Vec2()).ok()&&d.stats().aliveAtoms==2,"reenter carbonyl");
    d.setBondOrder(edge,BondOrder::Single);auto site=oxygen;
    check(carbonylinput::apply(d,site,Vec2()).ok()&&d.bonds().alive(edge)->order==BondOrder::Double,"upgrade terminal oxygen");
    d.setBondOrder(edge,BondOrder::Single);
    for(int i=1;i<=2;++i){ObjectId substituent,link;d.addAtom(Vec2(i*30,60),6,&substituent);d.addBond(center,substituent,&link);}
    const auto before=d.digest();
    check(!carbonylinput::apply(d,center,Vec2()).ok()&&d.digest()==before,"three existing bonds leave no room for added oxo");
 }
 std::ofstream composedReport(dir+"/composed-roundtrips.tsv");
 for(const auto& label:{"PPh3Br","BrPh3P","P(Ph)2EtCl","N(Et)2MeI","SiMe2Ph","(CH2)3Ph","P(=O)(OEt)2",
                        "CCl2Br","SiCl2Br","GeCl2Br","BClBr","NClBr","PClBr","SBr","CCl2Me","GeCl2Et","Si(OMe)2Ph","COEt","C(=O)OMe","C(=O)OEt","C(=O)Ph","C(=O)NMe2","C(=O)Cl","C(=O)SMe","OC(=O)Me","SiMe2CF3","B(OMe)2"}){
    Document d;ObjectId host,tip,edge;d.addAtom(Vec2(-30,0),6,&host);d.addAtom(Vec2(),6,&tip);d.addBond(host,tip,&edge);
    d.setAtomLabel(tip,label); // A document from before structural definitions were stored.
    centerbranches::Branches acyl;const std::string expected=centerbranches::explicitAcyl(label,acyl)?acyl.spelling:label;
    auto plan=functional_groups::prepareExpansion(d,tip,false);std::vector<ObjectRef> made;
    functional_groups::applyExpansion(d,plan,made);
    Document saved;check(persistence::readCdxml(persistence::writeCdxmlToString(d),saved).ok(),"reopen composed structure");
    std::set<ObjectId> atoms;for(const auto& a:saved.atoms().records())if(a.isAlive())atoms.insert(a.id);
    auto matches=functional_groups::findMatches(saved,atoms);
    if(matches.empty()||matches.front().name!=expected)throw std::runtime_error(std::string("cannot refold ")+label);
    functional_groups::collapse(saved,matches.front());
    check(saved.stats().aliveAtoms==2&&saved.stats().aliveBonds==1,"restore just the composed group");
    Document reopened;check(persistence::readCdxml(persistence::writeCdxmlToString(saved),reopened).ok(),"read folded group");
    auto folded=std::find_if(reopened.atoms().records().begin(),reopened.atoms().records().end(),[&](const AtomRecord& a){return a.isAlive()&&reopened.atomLabel(a.id)==expected;});
    check(folded!=reopened.atoms().records().end(),"preserve condensed spelling");
    auto again=functional_groups::prepareExpansion(reopened,folded->id,false);
    check(again.graph->stats().aliveAtoms==plan.graph->stats().aliveAtoms,"preserve group and counterion on second expansion");
    auto savedTip=matches.front().anchor;
    auto repeated=functional_groups::prepareExpansion(saved,savedTip,false);made.clear();
    functional_groups::applyExpansion(saved,repeated,made);
    Document fromDisk;check(persistence::readCdxml(persistence::writeCdxmlToString(saved),fromDisk).ok(),"read twice-expanded group");
    check(fromDisk.stats().aliveBonds==saved.stats().aliveBonds&&fromDisk.stats().aliveAtoms==saved.stats().aliveAtoms,
          "preserve each branch bond after reusing imported atom and bond slots");
    composedReport<<label<<"\tOK\n";
 }
 composedReport.close();
 {
    Document d;ObjectId host,tip,edge;d.addAtom(Vec2(),6,&host);d.addAtom(Vec2(25,-10),6,&tip);d.addBond(host,tip,&edge);
    check(nicknames::apply(d,tip,"CO2Me").ok(),"methyl ester fixture");
    auto stage=functional_groups::prepareExpansion(d,tip,true);std::vector<ObjectRef> added;
    functional_groups::applyExpansion(d,stage,added);
    Document saved;check(persistence::readCdxml(persistence::writeCdxmlToString(d),saved).ok(),"reopen staged ester");
    std::set<ObjectId> parts;for(const auto& a:saved.atoms().records())if(a.isAlive())parts.insert(a.id);
    auto matches=functional_groups::findMatches(saved,parts);
    check(!matches.empty()&&matches.front().name=="CO2Me","refold staged ester after nested atom IDs change");
    check(!functional_groups::sameStagedDefinition(nickdata::find("OEt")->fragment,nickdata::find("OMe")->fragment),
          "different alkoxy graphs must remain distinct");
 }
 if(!studioions::find("MeS")||studioions::find("Mes")||studioions::find("MES")||chemcompletion::ambiguousGroups().at("mes").size()!=3)throw std::runtime_error("Mes spelling collision");
 for(const std::string label:{"MeS","Mes","legacy"}){
    Document d;ObjectId ring[6],left,right,b;
    for(int i=0;i<6;i++)d.addAtom(Vec2(std::cos(i*3.14159/3)*30,std::sin(i*3.14159/3)*30),6,&ring[i]);
    for(int i=0;i<6;i++){d.addBond(ring[i],ring[(i+1)%6],&b);if(i%2==0)d.setBondOrder(b,BondOrder::Double);}
    d.addAtom(Vec2(60,0),6,&left);d.addBond(ring[0],left,&b);d.addAtom(Vec2(-30,52),6,&right);d.addBond(ring[2],right,&b);
    functional_groups::checked(nicknames::apply(d,right,"Dipp"));
    if(label=="legacy"){
        functional_groups::checked(nicknames::apply(d,left,"MES"));
        functional_groups::checked(studioions::apply(d,left,*studioions::find("SMe"),0));
    }else functional_groups::checked(nicknames::apply(d,left,label));
    auto expected=label=="Mes"?"C27H32":"C19H24S";
    std::vector<ObjectRef> refs{ObjectRef(ObjectKind::Atom,ring[0])};
    check(studio::analyze(d,refs).plain==expected,"compact aryl formula");
    for(auto id:{left,right}){auto expansion=functional_groups::prepareExpansion(d,id);std::vector<ObjectRef> inserted;functional_groups::applyExpansion(d,expansion,inserted);}
    check(studio::analyze(d,refs).plain==expected&&studio::validation::overValentAtoms(d).empty(),"expanded aryl formula and valence");
 }
 {Document d;ObjectId atom,parent,edge;d.addAtom(Vec2(),6,&atom);functional_groups::checked(nicknames::apply(d,atom,"MES"));
  auto free=functional_groups::prepareExpansion(d,atom);check(free.graph->stats().aliveAtoms==12,"standalone MES heavy atoms");
  d.addAtom(Vec2(30,0),6,&parent);d.addBond(atom,parent,&edge);bool rejected=false;
  try{functional_groups::prepareExpansion(d,atom);}catch(const std::runtime_error&){rejected=true;}check(rejected,"attached MES has no defined port");}
 {
    a.s.doc=Document();a.s.history.clear();a.expandPending=false;
    ObjectId host,bond,buffer; a.s.doc.addAtom(Vec2(),6,&host);
    int i=0;for(const auto label:{"SMe","Mes","MES"}){
        ObjectId tip;a.s.doc.addAtom(direction(120.*i++)*30,6,&tip);a.s.doc.addBond(host,tip,&bond);
        functional_groups::checked(nicknames::apply(a.s.doc,tip,label));buffer=tip;
    }
    a.s.refresh();a.s.selected=a.s.all();a.execute(Button("","","","@expandGroups"));
    check(a.s.doc.stats().aliveAtoms==13&&a.s.doc.atomLabel(buffer)=="MES","mixed selection expands both groups while preserving attached buffer");
 }
 std::ofstream audit(dir+"/nickname-expansion.tsv");int failures=0;
 for(const auto& entry:nickdata::nicknames){
    try{
        Document d;ObjectId parent,group,bond;d.addAtom(Vec2(),6,&parent);d.addAtom(Vec2(30,0),6,&group);d.addBond(parent,group,&bond);
        functional_groups::checked(nicknames::apply(d,group,entry.name));
        auto formula=[&](){std::vector<ObjectRef> all;for(const auto& atom:d.atoms().records())if(atom.isAlive())all.emplace_back(ObjectKind::Atom,atom.id);return studio::analyze(d,all);};
        auto before=formula();
        auto expansion=functional_groups::prepareExpansion(d,group);
        std::vector<ObjectRef> inserted;functional_groups::applyExpansion(d,expansion,inserted);
        auto after=formula();
        bool ok=before.valid&&after.valid&&before.plain==after.plain&&studio::validation::overValentAtoms(d).empty();
        audit<<entry.name<<"\t"<<before.plain<<"\t"<<after.plain<<"\t"<<(ok?"OK":"FAIL")<<"\n";failures+=!ok;
    }catch(const std::exception& e){audit<<entry.name<<"\t"<<e.what()<<"\tFAIL\n";++failures;}
 }
 for(const auto& entry:bridgedata::entries){
    Document d;ObjectId l,g,r,b1,b2;d.addAtom(Vec2(0,0),6,&l);d.addAtom(Vec2(30,0),6,&g);d.addAtom(Vec2(60,0),6,&r);d.addBond(l,g,&b1);d.addBond(g,r,&b2);
    functional_groups::checked(nicknames::apply(d,g,entry.name));
    auto all=std::vector<ObjectRef>{ObjectRef(ObjectKind::Atom,l)};
    auto before=studio::analyze(d,all);auto plan=functional_groups::prepareExpansion(d,g);
    std::vector<ObjectRef> inserted;functional_groups::applyExpansion(d,plan,inserted);auto after=studio::analyze(d,all);
    bool ok=before.valid&&after.valid&&before.plain==after.plain&&d.bonds().alive(b2)->beginAtom!=g&&studio::validation::overValentAtoms(d).empty();
    audit<<entry.name<<"\t"<<before.plain<<"\t"<<after.plain<<"\t"<<(ok?"OK":"FAIL")<<"\n";failures+=!ok;
 }
 for(const auto& entry:compounddata::entries)if(entry.standalone){
    Document d;ObjectId id;d.addAtom(Vec2(),6,&id);
    auto result=nicknames::apply(d,id,entry.name);std::vector<ObjectRef> all{ObjectRef(ObjectKind::Atom,id)};
    auto before=studio::analyze(d,all);auto plan=functional_groups::prepareExpansion(d,id);std::vector<ObjectRef> inserted;
    functional_groups::applyExpansion(d,plan,inserted);auto after=studio::analyze(d,inserted);
    bool ok=result.ok()&&before.valid&&after.valid&&before.plain==after.plain;
    audit<<entry.name<<"\t"<<before.plain<<"\t"<<after.plain<<"\t"<<(ok?"OK":"FAIL")<<"\n";failures+=!ok;
 }
 audit.close();check(failures==0,"catalogue expansion audit failed; see nickname-expansion.tsv");
 // Exercise actual attachment/expansion, including disconnected counterions
 // and the charge-separated MIDA chelate; these cannot be checked by spelling alone.
 for(const char* label:{"Dipp","Tipp","Dep","Mes*","Tbt","PMP","PMBM","PBB","PCB","EE","TPS","SiPh3","Bhoc","NVOC","NPPOC","Dde","ivDde","Bcat","Bneop","Bdan","BMIDA","Baam","BF3K"}){
  Document d;ObjectId parent,group,bond;d.addAtom(Vec2(),7,&parent);d.addAtom(Vec2(30,0),6,&group);d.addBond(parent,group,&bond);
  check(nicknames::apply(d,group,label).ok(),"new nickname application");
  auto expansion=functional_groups::prepareExpansion(d,group);
  check(expansion.graph&&expansion.graph->atoms().alive(expansion.anchor),"new nickname attachment point");
  if(label[0]=='B'&&std::string(label)!="Bhoc")check(expansion.graph->atoms().alive(expansion.anchor)->element==5,"boron group attaches through boron");
  std::vector<ObjectRef> inserted;functional_groups::applyExpansion(d,expansion,inserted);
  check(!inserted.empty(),"new nickname expansion");
  check(d.incidentBonds(parent).size()==1,"parent connection preserved");
  check(studio::validation::overValentAtoms(d).empty(),"expanded new group valence");
  int charge=0,positive=0,negative=0;for(const auto& atom:d.atoms().records())if(atom.isAlive()){charge+=atom.semantics.charge;positive+=atom.semantics.charge>0;negative+=atom.semantics.charge<0;}
  check(charge==0,"expanded group total charge");
  if(std::string(label)=="BMIDA"||std::string(label)=="BF3K")check(positive==1&&negative==1,"boron charge pair retained");
 }
 for(const char* label:{"COOEt","CO2Et","COOMe","COOCH3","COOtBu"}){if(!nickdata::find(label))continue;a.s.doc=Document();a.s.history.clear();a.s.selected.clear();a.expandPending=false;ObjectId parent,group,bond;a.s.doc.addAtom(Vec2(0,0),6,&parent);a.s.doc.addAtom(Vec2(25,-20),6,&group);a.s.doc.addBond(parent,group,&bond);check(nicknames::apply(a.s.doc,group,label).ok(),"ester fixture");a.s.refresh();a.s.selected={{ObjectKind::Atom,group}};auto original=a.s.doc.digest();auto formula=studio::analyze(a.s.doc,a.s.all());a.expandGroups();int compact=0;for(const auto& atom:a.s.doc.atoms().records())if(atom.isAlive())compact+=!functional_groups::definition(a.s.doc,atom.id).empty();check(compact==1&&!a.expandPending&&a.s.doc.stats().aliveAtoms==4,"first ester expansion retains exactly one OR abbreviation");auto first=a.s.doc.digest();auto partial=studio::analyze(a.s.doc,a.s.all());check(formula.valid&&partial.valid&&formula.plain==partial.plain,"first ester formula");a.s.save(dir+"/ester-first-"+label+".cdxml",true);Session saved;check(saved.open(dir+"/ester-first-"+label+".cdxml").ok(),"first stage reopen");a.expandGroups();compact=0;for(const auto& atom:a.s.doc.atoms().records())if(atom.isAlive())compact+=!functional_groups::definition(a.s.doc,atom.id).empty();check(compact==0&&a.s.doc.stats().aliveAtoms>4,"second ester expansion exposes alkyl skeleton");auto full=studio::analyze(a.s.doc,a.s.all());check(full.valid&&full.plain==formula.plain,"second ester formula");a.s.save(dir+"/ester-second-"+label+".cdxml",true);check(a.s.undo().ok()&&a.s.doc.digest()==first&&a.s.undo().ok()&&a.s.doc.digest()==original,"ester steps undo independently");}
 {auto parts=chemcompletion::segments("N3-",true);std::string scripts;for(auto part:parts)for(char c:part.text)scripts+=part.script<0?'-':part.script>0?'+':'0';check(scripts=="0-+","azide count is subscript and charge superscript");auto iron=chemcompletion::segments("Fe3+",true);check(iron.back().script==1,"metal charge rule preserved");Document d;ObjectId n,c,o,r,b;d.addAtom(Vec2(0,0),6,&r);d.addAtom(Vec2(20,-20),7,&n);d.addAtom(Vec2(40,-20),6,&c);d.addAtom(Vec2(60,-10),8,&o);d.addBond(r,n,&b);d.addBond(n,c,&b);d.setBondOrder(b,BondOrder::Double);d.addBond(c,o,&b);d.setBondOrder(b,BondOrder::Double);check(studio_local_cleanup::straightenIsocyanates(d,{c,o}),"isocyanate straightening");auto axis=d.atoms().alive(n)->position-d.atoms().alive(r)->position;auto tail=d.atoms().alive(o)->position-d.atoms().alive(n)->position;check(std::abs(axis.x*tail.y-axis.y*tail.x)<1e-8&&dot(axis,tail)>0,"R N C O aligned");d.setAtomPosition(c,Vec2(40,-20));d.setAtomPosition(o,Vec2(60,-10));Document source;std::vector<ObjectRef> products;for(auto id:{r,n,c,o})products.emplace_back(ObjectKind::Atom,id);studio_local_cleanup::run(a.h,d,source,products);tail=d.atoms().alive(o)->position-d.atoms().alive(n)->position;check(std::abs(axis.x*tail.y-axis.y*tail.x)<1e-8,"generated isocyanate default layout");Session sample;sample.doc=d;sample.refresh();sample.save(dir+"/isocyanate-linear.cdxml",true);}
 {Document d;ObjectId r,g,b;d.addAtom(Vec2(),6,&r);d.addAtom(Vec2(20,0),6,&g);d.addBond(r,g,&b);nicknames::apply(d,g,"COOH");check(!functional_groups::prepareExpansion(d,g).intermediate,"carboxylic acid keeps ordinary expansion");}
 a.s.doc=Document();a.s.history.clear();a.s.selected.clear();a.expandPending=false;a.s.refresh();
 ObjectId n,ph,b;a.s.doc.addAtom(Vec2(),7,&n);a.s.doc.addAtom(Vec2(14.4,0),6,&ph);a.s.doc.addBond(n,ph,&b);nicknames::apply(a.s.doc,ph,"Ph");a.s.refresh();a.s.selected=a.s.all();auto before=a.s.doc.digest();
 a.execute(Button("","","","@expandGroups"));check(a.expandPending,"first click expands and arms cleanup");check(a.s.doc.stats().aliveAtoms==7,"Ph expands six ring atoms");auto expanded=a.s.doc.digest();check(a.s.undo().ok()&&a.s.doc.digest()==before,"expansion atomic undo");check(a.s.undo(true).ok()&&a.s.doc.digest()==expanded,"expansion redo");
 a.execute(Button("","","","@expandGroups"));check(!a.expandPending&&a.s.doc.stats().aliveAtoms==7,"second click cleans");a.s.save(dir+"/ph-expanded.cdxml",true);
 a.expandPending=true;a.expandDigest=a.s.doc.digest();a.expandDocument=a.s.doc.id();a.expandSelection=a.s.selected;a.execute(Button("","","","@fit"));check(!a.expandPending,"other action cancels pending");
 auto digest=a.s.doc.digest();a.s.selected.clear();a.expandPending=true;a.execute(Button("","","","@expandGroups"));check(!a.expandPending&&a.s.doc.digest()==digest,"empty selection preserves document");
 App bad;ObjectId x;bad.s.doc.addAtom(Vec2(),6,&x);auto sem=bad.s.doc.atoms().get(x)->semantics;sem.nodeType=uint8_t(NodeType::Nickname);bad.s.doc.setAtomSemantics(x,sem);bad.s.doc.setAtomLabel(x,"UnknownGroup");bad.s.refresh();bad.s.selected=bad.s.all();auto old=bad.s.doc.digest();bad.expandGroups();check(bad.s.doc.digest()==old&&!bad.expandPending,"unknown abbreviation atomic failure");
 std::ofstream(dir+"/expand-group-checks.json")<<"{\"passed\":true,\"button\":true,\"real_atoms\":true,\"undo_redo\":true,\"second_cleanup\":true,\"action_cancels\":true,\"empty_selection\":true,\"unknown_atomic\":true}";
}
