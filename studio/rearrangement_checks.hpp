#pragma once
// Independent atom-mapped expectations for a single drawn rearrangement step.
// Equal endpoint indices denote an atom, distinct indices denote its bond.
namespace rearrangement_checks {
using namespace r62; using namespace core;
using Bond = std::array<int,3>;
using Move = std::array<int,4>;
struct Atom { int element, hydrogens, charge; };
struct Case {
    const char* name;
    std::vector<Atom> atoms;
    std::vector<Bond> bonds;
    std::vector<Move> moves;
    std::vector<Bond> productEdits;
    std::vector<int> charges;
};
inline std::vector<Case> cases(){
    const Atom c={6,0,0},me={6,3,0},ch={6,1,0},ch2={6,2,0},o={8,0,0},oh={8,1,0},ox={8,0,-1},water={8,2,1};
    std::vector<Case> all={
        {"benzilic acid (Ph)",{c,c,o,ox,oh,c,c},{{0,1,1},{0,2,2},{1,3,1},{1,4,1},{0,5,1},{1,6,1}},
         {{3,3,1,3},{1,6,0,0},{0,2,2,2}},{{1,3,2},{1,6,0},{0,6,1},{0,2,1}},{0,0,-1,0,0,0,0}},
        {"Wagner-Meerwein",{c,{6,2,1},me,me,me},{{0,1,1},{0,2,1},{0,3,1},{0,4,1}},
         {{0,2,1,1}},{{0,2,0},{1,2,1}},{1,0,0,0,0}},
        {"1,2-hydride shift",{c,{6,2,1},{1,0,0},me,me},{{0,1,1},{0,2,1},{0,3,1},{0,4,1}},
         {{0,2,1,1}},{{0,2,0},{1,2,1}},{1,0,0,0,0}},
        {"pinacol",{c,c,me,me,oh,water,me,me},{{0,1,1},{0,2,1},{0,3,1},{0,4,1},{1,5,1},{1,6,1},{1,7,1}},
         {{4,4,0,4},{0,2,1,1},{1,5,5,5}},{{0,4,2},{0,2,0},{1,2,1},{1,5,0}},{0,0,0,0,1,0,0,0}},
        {"Beckmann",{c,{7,0,0},water,me,me},{{0,1,2},{1,2,1},{0,3,1},{0,4,1}},
         {{1,2,2,2},{0,3,1,1},{1,1,0,1}},{{0,3,0},{1,3,1},{1,2,0},{0,1,3}},{0,1,0,0,0}},
        {"Baeyer-Villiger",{c,oh,o,o,ch,o,me,me},{{0,1,1},{0,2,1},{2,3,1},{3,4,1},{4,5,2},{0,6,1},{0,7,1}},
         {{1,1,0,1},{0,6,2,2},{2,3,3,3}},{{0,1,2},{0,6,0},{2,6,1},{2,3,0}},{0,1,0,-1,0,0,0,0}},
        {"Favorskii (ring opening)",{c,ch2,ch2,ox,oh},{{0,1,1},{1,2,1},{2,0,1},{0,3,1},{0,4,1}},
         {{3,3,0,3},{0,1,1,1}},{{0,3,2},{0,1,0}},{0,-1,0,0,0}},
    };
    for(bool ether:{false,true}){
        all.push_back({ether?"Claisen":"Cope",{ch2,ch,ether?o:ch2,ch2,ch,ch2},{{0,1,2},{1,2,1},{2,3,1},{3,4,1},{4,5,2}},
            {{0,1,5,5},{4,5,3,4},{2,3,1,2}},{{0,1,1},{0,5,1},{4,5,1},{3,4,2},{2,3,0},{1,2,2}},{0,0,0,0,0,0}});
    }
    for(const char* name:{"Hofmann","Curtius","Lossen"}){
        Case example={name,{c,o,me,{7,0,-1},{35,0,0}},{{0,1,2},{0,2,1},{0,3,1},{3,4,1}},
            {{3,3,0,3},{0,2,3,3},{3,4,4,4}},{{0,2,0},{2,3,1},{0,3,2},{3,4,0}},{0,0,0,0,-1}};
        if(std::string(name)=="Curtius"){
            example.atoms[4]={7,0,1};example.atoms.push_back({7,0,0});example.bonds.push_back({4,5,3});
            example.charges[4]=0;example.charges.push_back(0);
        }else if(std::string(name)=="Lossen"){
            example.atoms[4]=o;example.atoms.insert(example.atoms.end(),{c,o,me});
            example.bonds.insert(example.bonds.end(),{{4,5,1},{5,6,2},{5,7,1}});
            example.charges.insert(example.charges.end(),{0,0,0});
        }
        all.push_back(example);
    }
    all.push_back({"Wolff (singlet carbene)",{c,o,me,ch},{{0,1,2},{0,2,1},{0,3,1}},
        {{3,3,0,3},{0,2,3,3}},{{0,3,2},{0,2,0},{2,3,1}},{0,0,0,0}});
    all.push_back({"Hock",{c,c,o,water,me,me},{{0,1,1},{0,2,1},{2,3,1},{0,4,1},{0,5,1}},
        {{0,1,2,2},{2,3,3,3},{2,2,0,2}},{{0,1,0},{1,2,1},{2,3,0},{0,2,2}},{0,0,1,0,0,0}});
    all.push_back({"semipinacol (halohydrin)",{c,c,me,me,oh,{35,0,0},me,me},{{0,1,1},{0,2,1},{0,3,1},{0,4,1},{1,5,1},{1,6,1},{1,7,1}},
        {{4,4,0,4},{0,2,1,1},{1,5,5,5}},{{0,4,2},{0,2,0},{1,2,1},{1,5,0}},{0,0,0,0,1,-1,0,0}});
    all.push_back({"oxy-Cope",{ch2,ch,ch,ch2,ch,ch2,oh},{{0,1,2},{1,2,1},{2,3,1},{3,4,1},{4,5,2},{2,6,1}},
        {{0,1,5,5},{4,5,3,4},{2,3,1,2}},{{0,1,1},{0,5,1},{4,5,1},{3,4,2},{2,3,0},{1,2,2}},{0,0,0,0,0,0,0}});
    return all;
}
using Replay = std::function<void(const Document&,const std::vector<arrows::ArrowParams>&,Document&,std::vector<ObjectRef>&)>;
inline void run(const std::string& folder,const Replay& replay={}){
    std::ofstream report(folder+"/rearrangements.txt");int failures=0;
    auto samples=cases();
    auto bridge=samples.front();bridge.name="benzilic acid (bound bridge)";samples.push_back(bridge);
    for(const auto& test:samples)for(bool reverse:{false,true})try{
        Document doc;doc.setDefaultBondLength(24);
        const bool bridgeTarget=std::string(test.name)=="benzilic acid (bound bridge)";
        const bool benzil=bridgeTarget||std::string(test.name)=="benzilic acid (Ph)";
        const Vec2 drawing[]={{0,0},{24,0},{-12,-21},{36,21},{48,0},{-12,21},{36,-21}};
        std::vector<ObjectId> ids;
        for(size_t i=0;i<test.atoms.size();++i){
            auto a=test.atoms[i];ObjectId id;
            Vec2 p=benzil?drawing[i]:core::direction(215.+i*360./test.atoms.size())*36;
            if((std::string(test.name)=="pinacol"||std::string(test.name)=="semipinacol (halohydrin)")){
                const Vec2 points[]={{0,0},{28,0},{0,-26},{-26,0},{0,26},{28,-26},{54,0},{28,26}};
                p=points[i];
            }
            if(reverse)p.x=-p.x;
            doc.addAtom(p,a.element,&id);ids.push_back(id);
            auto sem=doc.atoms().alive(id)->semantics;sem.implicitHydrogens=a.hydrogens;sem.charge=a.charge;
            if(std::string(test.name)=="Wolff (singlet carbene)"&&i==3)sem.radical=uint8_t(Radical::Singlet);
            doc.setAtomSemantics(id,sem);
        }
        for(auto e:test.bonds){ObjectId id;doc.addBond(ids[e[reverse?1:0]],ids[e[reverse?0:1]],&id);doc.setBondOrder(id,BondOrder(e[2]));}
        if(std::string(test.name)=="Hock")nicknames::apply(doc,ids[1],"Ph");
        if(benzil)for(int i:{5,6})nicknames::apply(doc,ids[i],"Ph");
        auto ref=[&](int a,int b){return a==b?ObjectRef(ObjectKind::Atom,ids[a]):ObjectRef(ObjectKind::Bond,doc.bondBetween(ids[a],ids[b]));};
        std::vector<arrows::ArrowParams> arrowsIn;
        for(auto move:test.moves){
            auto from=ref(move[0],move[1]),to=ref(move[2],move[3]);Vec2 start,end;
            arrows::mechanismAnchorPoint(doc,from,&start);arrows::mechanismAnchorPoint(doc,to,&end);
            if(benzil&&move[0]==1){end=doc.atoms().alive(ids[0])->position+Vec2(reverse?-2:2,-3.6);if(reverse)to=ref(0,1);}
            if(bridgeTarget&&move[0]==1){
                to=ref(0,1);
                // Both tips in the reported drawing were bound to the bridge:
                // one displayed near the carbonyl vertex, one near its midpoint.
                end=doc.atoms().alive(ids[0])->position+Vec2(reverse?-11.:1.,reverse?-2.3:-2.4);
            }
            auto p=arrows::resolvePreset(49,start,end,.6);p.mechanism=true;p.electronSource=from;p.electronTarget=to;arrowsIn.push_back(p);
        }
        if(reverse)std::reverse(arrowsIn.begin(),arrowsIn.end());
        studio_mechanism::resolveCarbonylContacts(doc,arrowsIn);
        Document product;std::vector<mechanism::ElectronMove> moves;std::vector<ObjectRef> made;
        auto err=studio_mechanism::prepareProduct(doc,{},arrowsIn,&product,&moves,&made);
        if(!err.ok()&&moves.empty()&&err.code!=ErrorCode::InvalidGeometry&&err.code!=ErrorCode::InvalidSemantics)
            err=studio_drawn_step::prepare(doc,{},arrowsIn,product,moves,made);
        if(!err.ok())throw std::runtime_error(err.message);
        if(benzil&&replay)replay(doc,arrowsIn,product,made);
        std::map<ObjectId,ObjectId> copied;
        for(auto r:made)if(r.kind==ObjectKind::Atom)copied[studio_mechanism_products::sourceAtom(product,r.id)]=r.id;
        std::map<std::pair<int,int>,int> expected;
        for(const auto& group:{test.bonds,test.productEdits})for(auto e:group)expected[std::minmax(e[0],e[1])]=e[2];
        for(int i=0;i<int(ids.size());++i){
            auto id=copied.at(ids[i]);auto atom=product.atoms().alive(id);
            if(atom->semantics.radical)throw std::runtime_error("unexpected product radical");
            if(atom->semantics.charge!=test.charges[i])throw std::runtime_error("incorrect charge at "+std::to_string(i));
            if(benzil&&i>=5&&product.atomLabel(id)!="Ph")throw std::runtime_error("phenyl label lost");
            for(int j=i+1;j<int(ids.size());++j){auto b=product.bonds().alive(product.bondBetween(id,copied.at(ids[j])));
                if((b?int(b->order):0)!=expected[{i,j}])throw std::runtime_error("incorrect bond "+std::to_string(i)+"-"+std::to_string(j));}
        }
        report<<"PASS "<<test.name<<" mirror="<<reverse<<std::endl;
    }catch(const std::exception& e){report<<"FAIL "<<test.name<<" mirror="<<reverse<<" "<<e.what()<<std::endl;++failures;}
    if(failures)throw std::runtime_error("rearrangement failures: "+std::to_string(failures));
}
}
