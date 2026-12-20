#include "cdxml_encoding.hpp"
#include "engine/cdxml_id_repair.hpp"
#include "rotation_glyph.hpp"
#ifndef STUDIO_INTEROP_HPP
#define STUDIO_INTEROP_HPP
#include "next/integration/session.hpp"
#include "next/arrows_curves/model.hpp"
#include "engine/table_layout.hpp"
#include "engine/atom_runs.hpp"
#include "engine/bond_hydrogens.hpp"
#include "engine/virtual_bonds.hpp"
#include "engine/electron_graphics.hpp"
#include "third_party/tinyxml2/tinyxml2.h"
#include <windows.h>
#include <functional>
#include <cctype>
#include "cdx_binary.hpp"
#include "page_defaults.hpp"
#include "engine/name_link.hpp"
#include "repeat_graph.hpp"
#include "clipboard_image.hpp"
namespace studioio {
using namespace r62; using namespace core;
// Only endpoints orphaned by the erased bonds belong to this edit.
inline std::vector<ObjectRef> eraserTargets(const Document& doc,std::vector<ObjectRef> targets){
    std::set<ObjectId> bonds,ends;
    auto includeBond=[&](ObjectId id){
        if(auto b=doc.bonds().alive(id)){bonds.insert(id);ends.insert(b->beginAtom);ends.insert(b->endAtom);}
    };
    for(auto ref:targets){
        if(ref.kind==ObjectKind::Bond)includeBond(ref.id);
        else if(ref.kind==ObjectKind::Atom&&doc.atoms().alive(ref.id))
            for(auto bond:doc.incidentBonds(ref.id))includeBond(bond);
    }
    for(auto id:ends){
        const auto& incident=doc.incidentBonds(id);
        if(std::all_of(incident.begin(),incident.end(),[&](ObjectId bond){return bonds.count(bond)!=0;})){
            ObjectRef atom(ObjectKind::Atom,id);
            if(std::find(targets.begin(),targets.end(),atom)==targets.end())targets.push_back(atom);
        }
    }
    return targets;
}
struct Page {
    double width=595.2756,height=841.8898,x=-297.6378,y=-420.9449; int across=1,down=1;
    // A document without its own studio.page (a fresh document) follows the
    // default chosen in 设置 · 页面与排版; the sheet stays centred on the origin.
    static Page get(const Document& d){
        Page p;auto v=d.documentExtensions().findValue("studio.page");
        if(v){std::istringstream in(*v);in>>p.width>>p.height>>p.across>>p.down;in>>p.x>>p.y;}
        else{const auto& defaults=pagedefaults::current();if(defaults.enabled){p.width=defaults.width;p.height=defaults.height;p.across=defaults.across;p.down=defaults.down;p.x=-p.width*.5;p.y=-p.height*.5;}}
        return p;
    }
    bool valid()const{return std::isfinite(width)&&std::isfinite(height)&&width>=72&&height>=72&&width<=14400&&height<=14400&&across>=1&&across<=pagedefaults::maxSheetsPerAxis&&down>=1&&down<=pagedefaults::maxSheetsPerAxis;}
    void store(Document& d)const{if(d.session())d.session()->noteExtensions(ObjectRef(),true);std::ostringstream o;o.precision(12);o<<width<<' '<<height<<' '<<across<<' '<<down<<' '<<x<<' '<<y;d.documentExtensions().set("studio.page",o.str());}
};
#include "arrow_interop.hpp"
inline void readPage(const std::string& bytes,Document& d){
    tinyxml2::XMLDocument x;if(x.Parse(bytes.c_str())!=tinyxml2::XML_SUCCESS)return;
    auto root=x.RootElement();auto e=root?root->FirstChildElement("page"):nullptr;if(!e)return;
    Page p;e->QueryIntAttribute("WidthPages",&p.across);e->QueryIntAttribute("HeightPages",&p.down);
    if(p.across<1)p.across=1;if(p.down<1)p.down=1;
    const char* space=e->Attribute("DrawingSpace");
    const bool poster=space&&std::string(space)=="poster";
    // A poster canvas stores the drawing area in Width/Height. Its BoundingBox is
    // the whole canvas, so dividing it by WidthPages/HeightPages would invent a
    // page size the file does not have. Prefer the application's per-page size
    // when present, then the poster extent, then the pages-mode BoundingBox.
    bool hasCanvas=false;double canvasWidth=0,canvasHeight=0;
    if(const char* w=e->Attribute("Width"))if(const char* h=e->Attribute("Height")){
        std::istringstream iw(w),ih(h);double vw=0,vh=0;
        if((iw>>vw)&&(ih>>vh)&&std::isfinite(vw)&&std::isfinite(vh)&&vw>0&&vh>0){canvasWidth=vw;canvasHeight=vh;hasCanvas=true;}
    }
    bool hasStudioPage=false;double studioWidth=0,studioHeight=0;
    if(const char* w=e->Attribute("MoleculeStudioPageWidth"))if(const char* h=e->Attribute("MoleculeStudioPageHeight")){
        double vw=std::atof(w),vh=std::atof(h);
        if(std::isfinite(vw)&&std::isfinite(vh)&&vw>0&&vh>0){studioWidth=vw;studioHeight=vh;hasStudioPage=true;}
    }
    if(hasStudioPage){p.width=studioWidth;p.height=studioHeight;p.x=0;p.y=0;}
    else if(poster&&hasCanvas){
        // ChemDraw rewrites WidthPages/HeightPages for its own paper but keeps
        // Width/Height. Use those counts so a re-saved poster still has a valid
        // page grid; divide the canvas, never the BoundingBox, which is the canvas.
        const int across=std::max(1,std::min(pagedefaults::maxSheetsPerAxis,p.across)),down=std::max(1,std::min(pagedefaults::maxSheetsPerAxis,p.down));
        const double pageWidth=canvasWidth/across,pageHeight=canvasHeight/down;
        if(pageWidth>=72&&pageWidth<=14400&&pageHeight>=72&&pageHeight<=14400){p.width=pageWidth;p.height=pageHeight;p.across=across;p.down=down;}
        else{p.width=canvasWidth;p.height=canvasHeight;p.across=1;p.down=1;}
        p.x=0;p.y=0;
    }
    else{const char* bb=e->Attribute("BoundingBox");double a,b,c,f;if(bb){std::istringstream in(bb);if(in>>a>>b>>c>>f){p.width=(c-a)/std::max(1,p.across);p.height=(f-b)/std::max(1,p.down);p.x=a;p.y=b;}}}
    if(p.valid())p.store(d);
}
inline Error exportXml(const Document& d,std::string* bytes){
    std::ostringstream out;auto e=persistence::writeCdxml(d,out);if(!e.ok())return e;
    tinyxml2::XMLDocument xml;if(xml.Parse(out.str().c_str())!=tinyxml2::XML_SUCCESS)return Error(ErrorCode::ParseError,std::string("无法生成 CDXML: ")+xml.ErrorStr());
    auto root=xml.RootElement();if(!root)return Error(ErrorCode::ParseError,"CDXML 根节点缺失");
    // Font attributes are table IDs in CDXML, never font family names.
    auto ft=root->FirstChildElement("fonttable");int font=3;
    if(ft&&ft->FirstChildElement("font"))font=ft->FirstChildElement("font")->IntAttribute("id",3);
    if(root->IntAttribute("CaptionFont",0)<=0)root->SetAttribute("CaptionFont",font);if(root->IntAttribute("LabelFont",0)<=0)root->SetAttribute("LabelFont",font);
    auto ensureFont=[&](const std::string& name){if(!ft){ft=xml.NewElement("fonttable");root->InsertFirstChild(ft);}int next=1;for(auto f=ft->FirstChildElement("font");f;f=f->NextSiblingElement("font")){int id=f->IntAttribute("id",0);next=std::max(next,id+1);if(f->Attribute("name")&&name==f->Attribute("name"))return id;}auto f=xml.NewElement("font");f->SetAttribute("id",next);f->SetAttribute("name",name.c_str());f->SetAttribute("charset","iso-8859-1");ft->InsertEndChild(f);return next;};
    root->SetAttribute("CaptionFont",ensureFont(d.defaultFont()));if(auto labelFont=d.documentExtensions().findValue("studio.style.LabelFontName"))root->SetAttribute("LabelFont",ensureFont(*labelFont));
    root->SetAttribute("BondLength",d.defaultBondLength());root->SetAttribute("LineWidth",d.defaultLineWidth());
    root->SetAttribute("CreationProgram","Molecule Studio");
    if(!root->Attribute("BondSpacing"))root->SetAttribute("BondSpacing",18);
    double labelSize=10;auto label=d.documentExtensions().findValue("studio.style.LabelSize");if(label){double n=std::atof(label->c_str());if(std::isfinite(n)&&n>0)labelSize=n;}
    root->SetAttribute("LabelSize",labelSize);root->SetAttribute("CaptionSize",d.defaultTextSize());
    for(const char* key:{"ChainAngle","BondSpacing","MarginWidth","LabelFace","BoldWidth","HashSpacing"})if(auto value=d.documentExtensions().findValue(std::string("studio.style.")+key))root->SetAttribute(key,value->c_str());
    if(ft)for(auto f=ft->FirstChildElement("font");f;f=f->NextSiblingElement("font"))f->SetAttribute("charset","iso-8859-1");
    Page p=Page::get(d);if(!p.valid())return Error(ErrorCode::InvalidArgument,"纸张设置无效");
    // ChemDraw's pages mode derives the canvas from its printer paper (540x720
    // when the file carries no print record) and ignores BoundingBox for the
    // extent. A file written with BoundingBox alone therefore opens at the wrong
    // size and the drawing looks offset. A poster canvas states the drawing area
    // with the public Width/Height attributes, which ChemDraw honours exactly.
    double ox=p.x,oy=p.y;
    const double canvasWidth=p.width*p.across,canvasHeight=p.height*p.down;
    auto numberText=[](double value){std::ostringstream text;text.precision(12);text<<value;return text.str();};
    const std::string canvasBox="0 0 "+numberText(canvasWidth)+' '+numberText(canvasHeight);
    root->SetAttribute("BoundingBox",canvasBox.c_str());root->DeleteAttribute("WindowPosition");root->DeleteAttribute("WindowSize");
    for(auto pg=root->FirstChildElement("page");pg;pg=pg->NextSiblingElement("page")){
        pg->SetAttribute("BoundingBox",canvasBox.c_str());
        pg->SetAttribute("Width",numberText(canvasWidth).c_str());pg->SetAttribute("Height",numberText(canvasHeight).c_str());
        pg->SetAttribute("DrawingSpace","poster");
        pg->SetAttribute("WidthPages",p.across);pg->SetAttribute("HeightPages",p.down);
        pg->SetAttribute("PageOverlap",0);pg->SetAttribute("HeaderPosition",36);pg->SetAttribute("FooterPosition",36);
        // ChemDraw recomputes WidthPages/HeightPages from its own paper but keeps
        // Width/Height, so the page grid the user chose is also recorded here.
        pg->SetAttribute("MoleculeStudioPageWidth",numberText(p.width).c_str());
        pg->SetAttribute("MoleculeStudioPageHeight",numberText(p.height).c_str());
        // Captions and graphics belong to the page, not to a molecule fragment.
        for(auto frag=pg->FirstChildElement("fragment");frag;frag=frag->NextSiblingElement("fragment")){
            for(auto child=frag->FirstChildElement();child;){auto next=child->NextSiblingElement();std::string n=child->Name();if(n!="n"&&n!="b"&&n!="fragment"&&n!="ColoredMolecularArea"){auto clone=child->DeepClone(&xml);pg->InsertEndChild(clone);frag->DeleteChild(child);}child=next;}
        }
        // Keep drawing coordinates as they are, but move the exported copy into
        // the canvas. ChemDraw reads them unchanged, so the translation must not
        // touch the live document.
        double minX=1e30,minY=1e30,maxX=-1e30,maxY=-1e30;bool offCanvasTlcX=false,offCanvasTlcY=false;
        std::function<void(tinyxml2::XMLElement*)> inspectTlc=[&](tinyxml2::XMLElement* node){for(auto e=node->FirstChildElement();e;e=e->NextSiblingElement()){if(std::string(e->Name())=="tlcplate")for(auto key:{"TopLeft","TopRight","BottomLeft","BottomRight"})if(auto value=e->Attribute(key)){double x=0,y=0;std::istringstream in(value);if(in>>x>>y){offCanvasTlcX|=x<ox;offCanvasTlcY|=y<oy;}}inspectTlc(e);}};inspectTlc(pg);
        std::function<void(tinyxml2::XMLElement*,bool,double,double)> walk;
        walk=[&](tinyxml2::XMLElement* node,bool move,double dx,double dy){
            for(auto e=node->FirstChildElement();e;e=e->NextSiblingElement()){
                // Unmodified imported elements may replay their original XML.
                // Repair the old private origin before measuring the page bounds.
                if(!move && e->Attribute("MoleculeStudioPath") && e->Attribute("CurvePoints")){
                    std::istringstream native(e->Attribute("CurvePoints")), vertices(e->Attribute("MoleculeStudioPath"));
                    double x,y,px,py;
                    if(native>>x>>y && vertices>>px>>py && (std::abs(x-px)>1e-6 || std::abs(y-py)>1e-6)){
                        const double shiftX=x-px,shiftY=y-py;
                        std::ostringstream fixed;fixed.precision(12);fixed<<x<<' '<<y;
                        while(vertices>>px>>py)fixed<<' '<<px+shiftX<<' '<<py+shiftY;
                        e->SetAttribute("MoleculeStudioPath",fixed.str().c_str());
                    }
                }
                for(const char* name:{"p","xyz","BoundingBox","CurvePoints","MoleculeStudioPath","Head3D","Tail3D","Center3D","MajorAxisEnd3D","MinorAxisEnd3D","TopLeft","TopRight","BottomLeft","BottomRight"})if(auto attr=e->Attribute(name)){
                    std::istringstream in(attr);std::vector<double> v;double n;while(in>>n)v.push_back(n);if(v.size()<2)continue;
                    const bool corners=std::string(name)=="BoundingBox"||std::string(name)=="CurvePoints"||std::string(name)=="MoleculeStudioPath";
                    if(!move){
                        minX=std::min(minX,v[0]);minY=std::min(minY,v[1]);maxX=std::max(maxX,v[0]);maxY=std::max(maxY,v[1]);
                        if(corners)for(size_t k=2;k+1<v.size();k+=2){minX=std::min(minX,v[k]);minY=std::min(minY,v[k+1]);maxX=std::max(maxX,v[k]);maxY=std::max(maxY,v[k+1]);}
                    }
                    else{v[0]+=dx;v[1]+=dy;if(corners)for(size_t k=2;k+1<v.size();k+=2){v[k]+=dx;v[k+1]+=dy;}std::ostringstream o;o.precision(12);for(size_t i=0;i<v.size();i++){if(i)o<<' ';o<<v[i];}e->SetAttribute(name,o.str().c_str());}
                }
                walk(e,move,dx,dy);
            }
        };
        walk(pg,false,0,0);
        // A fresh document keeps its sheet centred on the origin; moving it to the
        // canvas origin must not push edge objects under ChemDraw's clip margin.
        // A document read from a file already owns absolute coordinates, so it is
        // translated by the page origin only and its positions stay untouched.
        double dx=-ox,dy=-oy;
        if((p.x<0||offCanvasTlcX)&&minX<1e29&&minX+dx<24)dx+=24-minX-dx;
        if((p.y<0||offCanvasTlcY)&&minY<1e29&&minY+dy<24)dy+=24-minY-dy;
        walk(pg,true,dx,dy);
        // The root BoundingBox is the drawing's extent, as ChemDraw writes it,
        // not the page rectangle; the canvas size lives on the page element.
        if(minX<1e29&&maxX>-1e29){
            const std::string contentBox=numberText(minX+dx)+' '+numberText(minY+dy)+' '+numberText(maxX+dx)+' '+numberText(maxY+dy);
            root->SetAttribute("BoundingBox",contentBox.c_str());
        }
    }
    tinyxml2::XMLPrinter printer;xml.Print(&printer);*bytes=printer.CStr();return Error();
}
// Copy selected objects through the model API so every insertion is recorded by
// the caller's transaction. Source IDs are cleared to avoid cross-file collisions.
inline std::set<ObjectRef> expanded(const Document& doc,const std::vector<ObjectRef>& refs,bool copyDependencies=false){
    std::set<ObjectRef> chosen;
    std::vector<ObjectRef> pending;
    auto add=[&](ObjectRef r){if(chosen.insert(r).second)pending.push_back(r);};
    for(auto r:refs)add(r);
    bool atoms=false;
    while(!pending.empty()){
        auto r=pending.back();pending.pop_back();
        if(r.kind==ObjectKind::Atom)atoms=true;
        if(r.kind==ObjectKind::Group){auto g=doc.groups().alive(r.id);if(g)for(auto member:g->members)add(member);}
        if(r.kind==ObjectKind::Bond){auto b=doc.bonds().alive(r.id);if(b){add({ObjectKind::Atom,b->beginAtom});add({ObjectKind::Atom,b->endAtom});}}
        if(copyDependencies && r.kind==ObjectKind::Arrow){ObjectId a,b;if(virtual_bonds::endpoints(doc,r,a,b)){add({ObjectKind::Atom,a});add({ObjectKind::Atom,b});}}
        if(copyDependencies && r.kind==ObjectKind::Table){auto t=doc.tables().alive(r.id);if(t)for(auto id:t->cells)if(id!=kInvalidObjectId)add({ObjectKind::Text,id});}
    }
    if(atoms)for(const auto& b:doc.bonds().records())if(b.isAlive() && chosen.count({ObjectKind::Atom,b.beginAtom}) && chosen.count({ObjectKind::Atom,b.endAtom}))chosen.insert({ObjectKind::Bond,b.id});
    return chosen;
}
inline Box selectionBounds(integration::Session& s){
    // An empty selection has no bounds. Keep the last nonempty selection cached
    // instead of scanning the page and evicting it on every selection clear.
    if(s.selected.empty())return Box(Vec2(1,1),Vec2(-1,-1));
    static const integration::Session* owner=nullptr;static DocumentId document=0;static uint64_t serial=0;
    static std::vector<ObjectRef> selection;static Box cached;
    if(owner==&s&&document==s.doc.id()&&serial==s.serial&&selection==s.selected)return cached;
    auto refs=expanded(s.doc,s.selected);Box b(Vec2(1,1),Vec2(-1,-1));
    auto include=[&](Vec2 p){if(!p.finite())return;if(b.empty())b=Box(p,p);else b.add(p);};
    for(auto& p:s.scene.primitives())if(refs.count(p.source)&&!p.bounds.empty()){include(p.bounds.min);include(p.bounds.max);}
    for(auto r:refs)if(r.kind==ObjectKind::Atom&&s.doc.atoms().alive(r.id))include(s.doc.atoms().get(r.id)->position);
    owner=&s;document=s.doc.id();serial=s.serial;selection=s.selected;cached=b;return b;
}
inline bool inside(const Box& b,Vec2 p,double pad=0){return !b.empty()&&p.x>=b.min.x-pad&&p.x<=b.max.x+pad&&p.y>=b.min.y-pad&&p.y<=b.max.y+pad;}
inline Error append(const Document& src,Document& dst,const std::vector<ObjectRef>& refs,Vec2 delta,std::vector<ObjectRef>* inserted,std::map<ObjectRef,ObjectRef>* mapping=nullptr){
    auto chosen=expanded(src,refs,true);
    std::map<ObjectRef,ObjectRef> map;Error error;
    std::map<std::string,std::string> composedCopies;
    auto add=[&](ObjectRef old,ObjectId id,Error e){if(!e.ok()){error=e;return;}ObjectRef fresh(old.kind,id);map[old]=fresh;if(inserted)inserted->push_back(fresh);
        // Preserve non-source custom data; stale source snapshots must not be
        // re-emitted at their pre-paste coordinates on a later CDXML save.
        // A pasted copy gets fresh object ids, so a stored structure link would
        // point at unrelated objects; the copy starts unlinked instead.
        for(auto& v:src.extensions(old).entries())if((v.key.compare(0,4,"pst.")!=0||v.key.find("pst.attr.MoleculeStudioCatalytic")==0||v.key.compare(0,30,"pst.attr.MoleculeStudioProject")==0||v.key=="pst.attr.AtomMap"||v.key.find("pst.attr.MoleculeStudioRepeat")==0||v.key=="pst.attr.MoleculeStudioRole"||v.key=="pst.attr.MoleculeStudioLonePairs"||
            v.key=="pst.attr.MoleculeStudioRadicalPosition"||v.key=="pst.attr.MoleculeStudioChargePosition"||
            v.key=="pst.attr.MoleculeStudioLiteralLabel"||v.key=="pst.attr.MoleculeStudioLonePairColor"||v.key=="pst.attr.MoleculeStudioLonePairPositions"||
            v.key=="pst.attr.ShowPerspective"||v.key=="pst.attr.MoleculeStudioHaworthSide"||v.key=="pst.attr.MoleculeStudioHaworthPlain"||v.key=="pst.attr.MoleculeStudioChargeCircle"||v.key=="pst.attr.BoldWidth"||v.key=="pst.attr.IgnoreWarnings"||v.key=="pst.attr.InterpretChemically"||v.key=="pst.attr.Visible"||v.key=="pst.attr.ElementList"||v.key=="pst.attr.MoleculeStudioCandidates"||v.key=="pst.attr.GenericNickname"||
            v.key=="pst.attr.GenericList"||v.key=="pst.attr.SubstituentsUpTo"||v.key=="pst.attr.SubstituentsExactly"||
            v.key=="pst.attr.MoleculeStudioBranchTemplate"||v.key=="pst.attr.UnsaturatedBonds"||v.key=="pst.attr.RingBondCount")&&!namelink::isLinkKey(v.key)&&v.key!="studio.stereo.owner")dst.extensions(fresh).set(v.key,v.value);
        if(old.kind==ObjectKind::Atom)if(auto tag=src.extensions(old).findValue("pst.attr.MoleculeStudioComposedGroup")){
            auto& copy=composedCopies[*tag];
            if(copy.empty()){
                GUID guid;wchar_t text[40];
                if(FAILED(CoCreateGuid(&guid))||!StringFromGUID2(guid,text,40)){
                    error=Error(ErrorCode::InvalidArgument,"无法复制组合缩写");return;
                }
                copy=tag->substr(0,tag->find('|'))+"|"+std::string(text,text+wcslen(text));
            }
            dst.extensions(fresh).set("pst.attr.MoleculeStudioComposedGroup",copy);
        }
        if(old.kind==ObjectKind::Bond&&!dst.extensions(fresh).findValue("studio.graphics.width")){
            double width=src.defaultLineWidth();if(auto v=src.extensions(old).findValue("pst.attr.LineWidth"))width=std::atof(v->c_str());
            if(std::isfinite(width)&&width>0)dst.extensions(fresh).set("studio.graphics.width",std::to_string(width));
        }
        if(old.kind==ObjectKind::Atom){auto runs=studioatom::runs(src,old.id);double size=10;if(auto v=src.documentExtensions().findValue("studio.style.LabelSize"))size=std::atof(v->c_str());for(auto& run:runs){if(run.size<=0)run.size=size;if(run.fontName.empty())run.fontName=src.defaultFont();}if(!runs.empty())studioatom::set(dst,fresh.id,runs);}

    };
    for(auto r:chosen)if(r.kind==ObjectKind::Atom){auto a=src.atoms().alive(r.id);if(!a)continue;auto c=*a;c.sourceId=0;c.position=c.position+delta;ObjectId id;auto e=dst.addAtomRecord(c,&id);add(r,id,e);if(e.ok()){if(!src.atomLabel(r.id).empty())dst.setAtomLabel(id,src.atomLabel(r.id));}}
    for(auto r:chosen)if(r.kind==ObjectKind::Text){auto a=src.texts().alive(r.id);if(!a)continue;auto c=*a;c.sourceId=0;c.position=c.position+delta;if(c.size<=0)c.size=src.defaultTextSize();if(c.format.fontName.empty())c.format.fontName=src.defaultFont();ObjectId id;auto e=dst.addTextRecord(c,&id);add(r,id,e);if(e.ok())dst.setTextRuns(id,src.runs(r.id));}
    for(auto r:chosen)if(r.kind==ObjectKind::Bond){auto a=src.bonds().alive(r.id);if(!a)continue;auto c=*a;c.sourceId=0;auto b=map.find(ObjectRef(ObjectKind::Atom,c.beginAtom)),z=map.find(ObjectRef(ObjectKind::Atom,c.endAtom));if(b==map.end()||z==map.end())return Error(ErrorCode::NotFound,"复制的化学键缺少端点");c.beginAtom=b->second.id;c.endAtom=z->second.id;ObjectId id;auto e=dst.addBondRecord(c,&id);add(r,id,e);}
    for(auto r:chosen){ObjectId id=0;Error e;
        if(r.kind==ObjectKind::Path){auto a=src.paths().alive(r.id);if(!a)continue;auto c=*a;c.sourceId=0;for(auto& pt:c.points)pt=pt+delta;e=dst.addPath(c,&id);}
        else if(r.kind==ObjectKind::Table){auto a=src.tables().alive(r.id);if(!a)continue;auto c=*a;c.sourceId=0;c.frame.min=c.frame.min+delta;c.frame.max=c.frame.max+delta;for(auto& cell:c.cells){auto it=map.find(ObjectRef(ObjectKind::Text,cell));cell=it==map.end()?kInvalidObjectId:it->second.id;}e=dst.addTable(c,&id);}
        else {const ObjectSlab<AnnotationRecord>* slab=r.kind==ObjectKind::Arrow?&src.arrows():r.kind==ObjectKind::Bracket?&src.brackets():r.kind==ObjectKind::Orbital?&src.orbitals():r.kind==ObjectKind::Symbol?&src.symbols():r.kind==ObjectKind::BioShape?&src.bioShapes():nullptr;if(!slab)continue;auto a=slab->alive(r.id);if(!a)continue;auto c=*a;c.sourceId=0;for(auto& pt:c.geometry)pt=pt+delta;for(auto& anchor:c.anchors){auto it=map.find(ObjectRef(ObjectKind::Atom,anchor));anchor=it==map.end()?kInvalidObjectId:it->second.id;}e=dst.addAnnotation(r.kind,c,&id);}
        add(r,id,e);
        if(e.ok()&&r.kind==ObjectKind::Table){graphics::TableData data;bool used=false;e=graphics::readTable(src,r.id,&data,&used);if(!e.ok())return e;
            data.grid.frame.min=data.grid.frame.min+delta;data.grid.frame.max=data.grid.frame.max+delta;
            for(auto& cell:data.cells)if(cell.kind==graphics::CellKind::Text){auto found=map.find(ObjectRef(ObjectKind::Text,cell.text));if(found==map.end())return Error(ErrorCode::NotFound,"Table cell copy is missing");cell.text=found->second.id;}
            e=graphics::writeTable(dst,id,data);if(!e.ok())return e;
        }
    }
    for(const auto& entry:map)if(entry.first.kind==ObjectKind::Arrow){
        arrows::ArrowParams current;bool valid=false;
        auto read=arrows::readArrow(src,entry.first.id,&current,&valid);if(!read.ok())return read;
        if(!valid)continue;
        current.begin=current.begin+delta;current.end=current.end+delta;
        auto remap=[&](ObjectRef ref){auto found=map.find(ref);return found==map.end()?ObjectRef():found->second;};
        current.electronSource=remap(current.electronSource);current.electronTarget=remap(current.electronTarget);
        if(!current.electronSource.valid())current.sourceVisualAnchor=0;
        if(!current.electronTarget.valid())current.targetVisualAnchor=0;
        auto e=arrows::writeArrow(dst,entry.second.id,current,dst.defaultLineWidth());if(!e.ok())return e;
    }
    for(auto r:chosen)if(r.kind==ObjectKind::Group){auto a=src.groups().alive(r.id);if(!a)continue;auto c=*a;c.sourceId=0;c.members.clear();for(auto m:a->members){auto it=map.find(m);if(it!=map.end())c.members.push_back(it->second);}ObjectId id;auto e=dst.addGroup(c,&id);add(r,id,e);}
    // Ring areas reference local bond IDs. Remap at both clipboard hops.
    for(const auto& entry:map)if(entry.first.kind==ObjectKind::Path){
        auto ring=src.extensions(entry.first).findValue("studio.ring");if(!ring)continue;
        std::istringstream in(*ring);ObjectId id;std::set<ObjectId> links;
        while(in>>id){auto it=map.find(ObjectRef(ObjectKind::Bond,id));
            if(it==map.end()){links.clear();break;}links.insert(it->second.id);}
        auto& bag=dst.extensions(entry.second);bag.erase("studio.ring");
        if(!links.empty()){std::ostringstream key;for(auto link:links)key<<link<<' ';bag.set("studio.ring",key.str());}
    }
    for(const auto& entry:map)if(entry.first.kind==ObjectKind::Text){
        const auto* raw=src.extensions(entry.first).findValue("studio.stereo.owner");
        if(!raw)continue;
        const auto owners=namelink::decodeRefs(*raw);
        if(owners.size()!=1)continue;
        const auto found=map.find(owners.front());
        if(found!=map.end())dst.extensions(entry.second).set("studio.stereo.owner",namelink::encodeRefs({found->second}));
    }
    // Retarget a duplicated reaction table to the duplicated molecules. A table
    // copied by itself remains a usable snapshot of the displayed quantities.
    std::map<std::string,std::string> anchors;
    for(const auto& entry:map)if(entry.first.kind==ObjectKind::Table){
        auto old=src.extensions(entry.first).findValue("studio.chargeTable");if(!old)continue;
        std::istringstream in(*old);std::ostringstream out;std::string key;bool linked=false;
        while(in>>key){
            auto cached=anchors.find(key);
            if(cached==anchors.end()){
                std::string fresh="-";
                for(const auto& atom:map)if(atom.first.kind==ObjectKind::Atom||atom.first.kind==ObjectKind::Text){
                    auto tag=src.extensions(atom.first).findValue("pst.attr.MoleculeStudioChargeAnchor");
                    if(!tag||*tag!=key)continue;
                    GUID guid;wchar_t text[40]={};
                    if(FAILED(CoCreateGuid(&guid))||!StringFromGUID2(guid,text,40))
                        return Error(ErrorCode::IoError,"无法复制投料表关联");
                    fresh.assign(text,text+wcslen(text));
                    dst.extensions(atom.second).set("pst.attr.MoleculeStudioChargeAnchor",fresh);break;
                }
                cached=anchors.emplace(key,fresh).first;
            }
            linked|=cached->second!="-";out<<cached->second<<' ';
        }
        auto& bag=dst.extensions(entry.second);
        if(linked)bag.set("studio.chargeTable",out.str());else bag.erase("studio.chargeTable");
    }
    if(mapping)mapping->swap(map);
    return error;
}
// Chemical services need the full connectivity, unlike drawing copy/paste.
inline Error appendChemical(const Document& src,Document& dst,const std::vector<ObjectRef>& refs,
                            std::vector<ObjectRef>* inserted=nullptr){
    std::set<ObjectId> atoms;
    for(auto ref:refs)if(ref.kind==ObjectKind::Atom)atoms.insert(ref.id);
    auto groups=studio_repeat::affected(src,atoms);
    if(groups.empty())return append(src,dst,refs,Vec2(),inserted);
    try{
        Document expanded=src;
        studio_repeat::materialize(expanded,groups,atoms);
        std::vector<ObjectRef> scope;
        for(auto id:atoms)scope.emplace_back(ObjectKind::Atom,id);
        return append(expanded,dst,scope,Vec2(),inserted);
    }catch(const std::exception& e){return Error(ErrorCode::InvalidArgument,e.what());}
}
inline UINT nativeFormat(){return RegisterClipboardFormatW(L"MoleculeStudio.DocumentSelection.v2");}
// Host hook for OLE publishing. When set, copy() hands the selection to the
// OLE data object (Embed Source + EMF) instead of writing raw clipboard formats.
inline std::function<bool(const Document&,const std::string&,const std::string&)>& olePublisher(){static std::function<bool(const Document&,const std::string&,const std::string&)> fn;return fn;}
// ---------------------------------------------------------------------------
// Paste format confirmation (task 2)
// ---------------------------------------------------------------------------
// A structure pasted from another program carries that program's document
// defaults (CDXML BondLength / LineWidth / CaptionFont). When those differ from
// the current document, the user is asked whether to keep the source format.
// The default answer is the source format, and an empty canvas adopts it
// without asking because there is nothing the current defaults could protect.
struct DrawingFormat {
    double bondLength;
    double lineWidth;
    std::string font;
    DrawingFormat() : bondLength(14.4), lineWidth(0.6), font("Arial") {}
};

inline DrawingFormat drawingFormat(const Document& d) {
    DrawingFormat f;
    f.bondLength = d.defaultBondLength();
    f.lineWidth = d.defaultLineWidth();
    f.font = d.defaultFont().empty() ? std::string("Arial") : d.defaultFont();
    return f;
}

inline std::string normalizedFont(const std::string& font) {
    size_t begin = 0, end = font.size();
    while (begin < end && (font[begin] == ' ' || font[begin] == '\t')) ++begin;
    while (end > begin && (font[end - 1] == ' ' || font[end - 1] == '\t')) --end;
    std::string out = font.substr(begin, end - begin);
    for (size_t i = 0; i < out.size(); ++i) out[i] = char(std::tolower(static_cast<unsigned char>(out[i])));
    return out;
}

// Lengths are compared with a sub-visible tolerance so a printer/rounding
// difference (14.4 vs 14.40000000000001) never asks the user a pointless
// question. Font family comparison is case-insensitive, as CDXML font names are.
inline bool sameDrawingFormat(const DrawingFormat& a, const DrawingFormat& b) {
    return std::abs(a.bondLength - b.bondLength) <= 0.01 &&
           std::abs(a.lineWidth - b.lineWidth) <= 0.01 &&
           normalizedFont(a.font) == normalizedFont(b.font);
}

enum class PasteFormatMode { Same, AdoptSource, Ask };

// Pure decision: NO UI, NO document mutation. Tests assert this directly.
//  * internal (this program's own objects): never ask.
//  * same format within tolerance: keep today's behaviour.
//  * external + different: adopt silently on an empty canvas, otherwise ask.
inline PasteFormatMode pasteFormatDecision(const DrawingFormat& source, const DrawingFormat& target,
                                           bool canvasEmpty, bool externalSource) {
    if (!externalSource) return PasteFormatMode::Same;
    if (sameDrawingFormat(source, target)) return PasteFormatMode::Same;
    return canvasEmpty ? PasteFormatMode::AdoptSource : PasteFormatMode::Ask;
}

enum class PasteFormatAction { Default, AdoptSource, KeepTarget };

// "No drawable content": a blank canvas that has nothing to be consistent with.
inline bool documentEmpty(const Document& d) {
    for (const auto& atom : d.atoms().records()) if (atom.isAlive()) return false;
    for (const auto& bond : d.bonds().records()) if (bond.isAlive()) return false;
    for (const auto& text : d.texts().records()) if (text.isAlive()) return false;
    for (const auto& path : d.paths().records()) if (path.isAlive()) return false;
    for (const auto& table : d.tables().records()) if (table.isAlive()) return false;
    for (const auto& group : d.groups().records()) if (group.isAlive()) return false;
    for (int slab = 0; slab < 5; ++slab) {
        const ObjectSlab<AnnotationRecord>& records =
            slab == 0 ? d.arrows() : slab == 1 ? d.brackets() : slab == 2 ? d.orbitals()
            : slab == 3 ? d.symbols() : d.bioShapes();
        for (const auto& record : records.records()) if (record.isAlive()) return false;
    }
    return true;
}

// Adopting the source format means adopting it for the WHOLE document, not just
// for the pasted objects: the document defaults (bond length, line width, font)
// become the source's. Called inside the paste command so one Ctrl+Z restores
// both the defaults and the removed objects.
inline void adoptPasteFormat(Document& d, const DrawingFormat& source) {
    if (!(source.bondLength > 0) || !(source.lineWidth > 0) || source.font.empty()) return;
    d.noteTouchedDefaults();
    d.setDefaultBondLength(source.bondLength);
    d.setDefaultLineWidth(source.lineWidth);
    d.setDefaultFont(source.font);
}

// Keeping the current format means the pasted content is re-styled to the
// document defaults. Bond stroke width is not stored per bond (the renderer
// uses the document width), but text faces and graphic widths are.
inline void normalizePasteFormat(Document& d, const std::vector<ObjectRef>& inserted, const DrawingFormat& target) {
    if (target.font.empty()) return;
    for (size_t i = 0; i < inserted.size(); ++i) {
        const ObjectRef& ref = inserted[i];
        if (ref.kind == ObjectKind::Text && d.texts().alive(ref.id)) {
            TextFormat format = d.texts().get(ref.id)->format;
            if (format.fontName != target.font) { format.fontName = target.font; d.setTextFormat(ref.id, format); }
            std::vector<TextRun> runs = d.runs(ref.id);
            bool changed = false;
            for (size_t k = 0; k < runs.size(); ++k) if (runs[k].fontName != target.font) { runs[k].fontName = target.font; changed = true; }
            if (changed) d.setTextRuns(ref.id, runs);
        } else if (ref.kind == ObjectKind::Atom && d.atoms().alive(ref.id)) {
            std::vector<TextRun> runs = studioatom::runs(d, ref.id);
            if (runs.empty()) continue;
            bool changed = false;
            for (size_t k = 0; k < runs.size(); ++k) if (runs[k].fontName != target.font) { runs[k].fontName = target.font; changed = true; }
            if (changed) { studioatom::set(d, ref.id, runs); d.noteTouchedExtensions(ref, false); }
        } else if (ref.kind != ObjectKind::Bond) {
            std::ostringstream width;
            width.precision(12);
            width << target.lineWidth;
            d.extensions(ref).set("studio.graphics.width", width.str());
            d.noteTouchedExtensions(ref, false);
        }
    }
}

// Host hook for the modal question. studio.cpp installs the real dialog; every
// other caller (tests, OLE, a future headless importer) runs without UI.
inline std::function<bool(const DrawingFormat&, const DrawingFormat&, bool*)>& pasteFormatAsker() {
    static std::function<bool(const DrawingFormat&, const DrawingFormat&, bool*)> fn;
    return fn;
}

// MOLECULE_STUDIO_PASTE_FORMAT=source|target answers the question without a
// window, so the acceptance suite can drive both branches of a modal prompt.
inline bool resolvePasteFormatPrompt(const DrawingFormat& source, const DrawingFormat& target, bool* adoptSource) {
    const char* forced = std::getenv("MOLECULE_STUDIO_PASTE_FORMAT");
    if (forced && *forced) { *adoptSource = std::string(forced) != "target"; return true; }
    if (pasteFormatAsker()) return pasteFormatAsker()(source, target, adoptSource);
    return false;
}

inline std::string drawingFormatSummary(const DrawingFormat& format) {
    std::ostringstream out;
    out.precision(3);
    out << "键长 " << format.bondLength << " pt · 线宽 " << format.lineWidth << " pt · 字体 " << format.font;
    return out.str();
}

inline Error put(UINT fmt,const void* bytes,size_t size){HGLOBAL h=GlobalAlloc(GMEM_MOVEABLE|GMEM_ZEROINIT,size);if(!h)return Error(ErrorCode::IoError,"剪贴板内存不足");void* p=GlobalLock(h);if(!p){GlobalFree(h);return Error(ErrorCode::IoError,"剪贴板分配失败");}memcpy(p,bytes,size);GlobalUnlock(h);if(!SetClipboardData(fmt,h)){GlobalFree(h);return Error(ErrorCode::IoError,"剪贴板写入失败");}return Error();}
inline Error copy(integration::Session& s,HWND owner,bool cut){
    if(s.selected.empty())return Error(ErrorCode::InvalidArgument,"请先选择对象");
    Document subset;subset.setDefaultBondLength(s.doc.defaultBondLength());subset.setDefaultLineWidth(s.doc.defaultLineWidth());subset.setDefaultFont(s.doc.defaultFont());subset.setDefaultTextSize(s.doc.defaultTextSize());
    for(const auto& entry:s.doc.documentExtensions().entries())if(entry.key.compare(0,13,"studio.style.")==0||entry.key.compare(0,15,"studio.palette.")==0)subset.documentExtensions().set(entry.key,entry.value);
    auto e=append(s.doc,subset,s.selected,Vec2(),nullptr);if(!e.ok())return e;std::ostringstream out;e=integration::saveSafeNative(subset,out);if(!e.ok())return e;auto bytes=out.str();std::string xml;e=exportXml(subset,&xml); // Native clipboard remains usable for objects not exportable as CDXML.
    if(olePublisher()){
        if(!olePublisher()(subset,bytes,xml))return Error(ErrorCode::IoError,s.status.empty()?"无法复制可编辑的 OLE 对象，请重试":s.status);
        if(cut){e=s.submit(commands::deleteObjects(s.selected),"剪切");if(e.ok())s.selected.clear();}
        s.status=cut?"已剪切":"已复制";return e;
    }
    if(!clipboard_image::openClipboard(owner))return Error(ErrorCode::Locked,"剪贴板被占用，请重试");
    if(!EmptyClipboard()){CloseClipboard();return Error(ErrorCode::IoError,"无法清空剪贴板");}
    e=put(nativeFormat(),bytes.c_str(),bytes.size()+1);
    if(e.ok()&&!xml.empty()){put(RegisterClipboardFormatW(L"ChemDraw XML"),xml.c_str(),xml.size()+1);std::string cdx,why;if(cdxbinary::fromXml(xml,cdx,why))put(cdxbinary::format(),cdx.data(),cdx.size());int n=MultiByteToWideChar(CP_UTF8,0,xml.c_str(),-1,0,0);std::wstring wide(n,L'\0');MultiByteToWideChar(CP_UTF8,0,xml.c_str(),-1,&wide[0],n);put(CF_UNICODETEXT,wide.c_str(),wide.size()*sizeof(wchar_t));}
    CloseClipboard();if(!e.ok())return e;
    if(cut){e=s.submit(commands::deleteObjects(s.selected),"剪切");if(e.ok())s.selected.clear();}s.status=cut?"已剪切":"已复制";return e;
}
inline bool readOleClipboard(UINT& fmt,std::string& bytes){
    IDataObject* data=nullptr;if(FAILED(OleGetClipboard(&data))||!data)return false;
    struct Query{UINT cf;bool text;} queries[]={{nativeFormat(),false},{RegisterClipboardFormatW(L"ChemDraw XML"),false},{cdxbinary::format(),false},{CF_UNICODETEXT,true}};
    bool ok=false;
    for(const auto& q:queries){
        FORMATETC f={};f.cfFormat=CLIPFORMAT(q.cf);f.dwAspect=DVASPECT_CONTENT;f.lindex=-1;f.tymed=TYMED_HGLOBAL;
        STGMEDIUM m={};HRESULT hr=data->GetData(&f,&m);
        if(SUCCEEDED(hr)&&m.tymed==TYMED_HGLOBAL){
            size_t n=GlobalSize(m.hGlobal);auto p=GlobalLock(m.hGlobal);
            if(p&&n<=128*1024*1024){
                if(q.text){auto w=static_cast<const wchar_t*>(p);size_t len=0;while(len<n/2&&w[len])++len;int z=WideCharToMultiByte(CP_UTF8,0,w,int(len),0,0,0,0);bytes.resize(z);WideCharToMultiByte(CP_UTF8,0,w,int(len),&bytes[0],z,0,0);}
                else{auto c=static_cast<const char*>(p);bytes.assign(c,c+n);if(q.cf==nativeFormat())while(!bytes.empty()&&bytes.back()==0)bytes.pop_back();}
                ok=!bytes.empty();
            }
            if(p)GlobalUnlock(m.hGlobal);
            ReleaseStgMedium(&m);
            if(ok){fmt=q.cf;break;}
        }
    }
    data->Release();return ok;
}
// Normalize the original bytes before removing clipboard padding. Trimming
// lone zero bytes first can split a UTF-16 code unit at the end of the XML.
inline Error normalizeChemDrawXml(std::string& bytes){return cdxmlencoding::normalize(bytes,true);}
inline Error pastePayload(integration::Session& s,UINT fmt,std::string bytes,bool image){
    const bool chemXml=fmt==RegisterClipboardFormatW(L"ChemDraw XML");
    if(chemXml){auto err=normalizeChemDrawXml(bytes);if(!err.ok())return err;}
    if(bytes.empty())return Error(ErrorCode::NotFound,"剪贴板中没有可粘贴的内容");
    if(fmt==cdxbinary::format()){std::string xml,why;if(!cdxbinary::toXml(bytes,xml,why))return Error(ErrorCode::ParseError,"ChemDraw CDX: "+why);bytes=std::move(xml);}

    if(fmt==CF_UNICODETEXT){
        std::string clean;
        for(size_t i=0;i<bytes.size();++i){
            unsigned char c=bytes[i];
            if(c==13){clean+='\n';if(i+1<bytes.size()&&bytes[i+1]==10)++i;}
            else if(c==11||c==12)clean+='\n';
            else if(c==9||c==10||(c>=32&&c!=127))clean+=char(c);
        }
        bytes.swap(clean);
        if(bytes.empty())return Error(ErrorCode::InvalidText,"剪贴板中没有可显示的文字");
    }
    auto source=std::make_shared<integration::Session>();Error e;if(fmt==nativeFormat()){std::istringstream in(bytes);e=integration::loadSafeNative(source->doc,in);}else if(chemXml||bytes.find("<CDXML")!=std::string::npos){e=persistence::readCdxml(bytes,source->doc);if(e.ok())e=readArrows(bytes,source->doc);}else{ObjectId t;e=source->doc.addText(Vec2(),s.doc.defaultTextSize(),bytes,&t);}
    if(!e.ok())return e;
    bool repaired=false;
    e=studio::bond_hydrogens::repairCondensedHydroxyls(source->doc,repaired);
    if(!e.ok())return e;
    source->refresh();auto refs=source->all();if(refs.empty())return Error(ErrorCode::NotFound,"剪贴板中没有可编辑的对象");
    // External = not this program's own clipboard payload. Plain text carries no
    // document format at all, so it never prompts.
    const bool externalSource=!image&&fmt!=nativeFormat();
    const bool formatKnown=externalSource&&(fmt==RegisterClipboardFormatW(L"ChemDraw XML")||fmt==cdxbinary::format());
    const DrawingFormat sourceFormat=drawingFormat(source->doc);
    const DrawingFormat targetFormat=drawingFormat(s.doc);
    PasteFormatAction action=PasteFormatAction::Default;
    if(formatKnown){
        const PasteFormatMode mode=pasteFormatDecision(sourceFormat,targetFormat,documentEmpty(s.doc),true);
        if(mode==PasteFormatMode::AdoptSource)action=PasteFormatAction::AdoptSource;
        else if(mode==PasteFormatMode::Ask){
            // Default answer is the source format; a host without a dialog keeps
            // that default rather than silently dropping the pasted formatting.
            bool adoptSource=true;
            resolvePasteFormatPrompt(sourceFormat,targetFormat,&adoptSource);
            action=adoptSource?PasteFormatAction::AdoptSource:PasteFormatAction::KeepTarget;
        }
    }
    static std::string previous;static DocumentId document=0;static int count=0;if(previous==bytes&&document==s.doc.id())++count;else{count=1;previous=bytes;document=s.doc.id();}
    Vec2 delta(12*count,12*count);Box bounds;bool first=true;for(auto& p:source->scene.primitives()){if(first){bounds=p.bounds;first=false;}else{bounds.add(p.bounds.min);bounds.add(p.bounds.max);}}if(!first){auto center=(bounds.min+bounds.max)*.5;auto pixel=s.view().toDevice(center);if(pixel.x<0||pixel.y<0||pixel.x>s.renderView.widthPx||pixel.y>s.renderView.heightPx)delta=delta+s.view().center-center;}
    auto inserted=std::make_shared<std::vector<ObjectRef>>();s.cancel();e=s.submit(Command("粘贴",kInvalidateStructure|kInvalidateGeometry|kInvalidateAppearance,[source,refs,delta,inserted,action,sourceFormat,targetFormat](CommandContext& c){inserted->clear();if(action==PasteFormatAction::AdoptSource)adoptPasteFormat(c.document,sourceFormat);auto e=append(source->doc,c.document,refs,delta,inserted.get());if(e.ok()&&action==PasteFormatAction::KeepTarget)normalizePasteFormat(c.document,*inserted,targetFormat);return e.ok()?CommandResult::success():CommandResult::fail(e.code,e.message);}),"粘贴");
    if(e.ok()){
        s.selected=*inserted;s.activateCommand("chooseSelectionTool_Marquee");
        if(action==PasteFormatAction::AdoptSource)s.status="已粘贴 · 已整体采用复制源格式（"+drawingFormatSummary(sourceFormat)+"）";
        else if(action==PasteFormatAction::KeepTarget)s.status="已粘贴 · 保留当前文档格式（"+drawingFormatSummary(targetFormat)+"）";
        else s.status=image?"已粘贴图片 · 可移动、缩放和撤销":"已粘贴";
    }return e;
}
inline bool canPaste(){
    return IsClipboardFormatAvailable(nativeFormat())||
           IsClipboardFormatAvailable(RegisterClipboardFormatW(L"ChemDraw XML"))||
           IsClipboardFormatAvailable(cdxbinary::format())||
           IsClipboardFormatAvailable(CF_UNICODETEXT)||
           clipboard_image::available();
}
inline Error paste(integration::Session& s,HWND owner){
    UINT fmt=0;std::string bytes;
    // Chemical clipboard payloads remain editable. Otherwise prefer an actual
    // image to accompanying text/URLs (common in browser image copies).
    const bool chemical=IsClipboardFormatAvailable(nativeFormat())||IsClipboardFormatAvailable(RegisterClipboardFormatW(L"ChemDraw XML"))||IsClipboardFormatAvailable(cdxbinary::format());
    const bool image=!chemical&&clipboard_image::available();
    if(image){
        double width=s.view().deviceRadiusToDocument(std::max(100.,s.renderView.widthPx)*.7);
        double height=s.view().deviceRadiusToDocument(std::max(100.,s.renderView.heightPx)*.7);
        if(!clipboard_image::read(owner,width,height,s.view().center-Vec2(12,12),bytes))return Error(ErrorCode::ParseError,"无法读取剪贴板图片，请重新复制后再试");
    }
    else if(!readOleClipboard(fmt,bytes)){
        if(!clipboard_image::openClipboard(owner))return Error(ErrorCode::Locked,"剪贴板被占用，请重试");
        fmt=IsClipboardFormatAvailable(nativeFormat())?nativeFormat():IsClipboardFormatAvailable(RegisterClipboardFormatW(L"ChemDraw XML"))?RegisterClipboardFormatW(L"ChemDraw XML"):IsClipboardFormatAvailable(cdxbinary::format())?cdxbinary::format():CF_UNICODETEXT;
        HANDLE h=GetClipboardData(fmt);if(h){size_t n=GlobalSize(h);auto p=GlobalLock(h);if(p&&n<=128*1024*1024){if(fmt==CF_UNICODETEXT){auto w=static_cast<const wchar_t*>(p);size_t len=0;while(len<n/2&&w[len])++len;int z=WideCharToMultiByte(CP_UTF8,0,w,int(len),0,0,0,0);bytes.resize(z);WideCharToMultiByte(CP_UTF8,0,w,int(len),&bytes[0],z,0,0);}else{auto c=static_cast<const char*>(p);bytes.assign(c,c+n);if(fmt==nativeFormat())while(!bytes.empty()&&bytes.back()==0)bytes.pop_back();}}if(p)GlobalUnlock(h);}
        CloseClipboard();
    }
    return pastePayload(s,fmt,std::move(bytes),image);
}
inline void selectionOverlay(integration::Session& s,render::OverlayScene& out){
    using namespace render;auto v=s.view();double unit=v.deviceRadiusToDocument(v.dpiScale*.75);
    auto segment=[&](Vec2 a,Vec2 b,uint32_t color,double width){Primitive p;p.kind=PrimKind::Segment;p.points={a,b};p.layer=LayerId(900);p.z=100;p.style.stroke=Paint(color,true);p.style.strokeWidth=unit*width;p.style.fill.enabled=false;p.bounds=geom::computeBounds(p,.6);out.scene().add(p);};
    Page page=Page::get(s.doc);double x=page.x,y=page.y;
    // Page boundaries are overlays. Leave ink visible at every crossing.
    auto guide=[&](Vec2 a,Vec2 b,uint32_t color,double width){
        const bool vertical=a.x==b.x;
        double pad=unit*2,at=vertical?a.y:a.x,last=vertical?b.y:b.x;
        auto point=[&](double v){return vertical?Vec2(a.x,v):Vec2(v,a.y);};
        std::vector<std::pair<double,double>> cuts;
        for(auto box:s.inkAlongGuide({a.x-pad,a.y-pad,b.x+pad,b.y+pad}))
            cuts.emplace_back((vertical?box.y0:box.x0)-pad,(vertical?box.y1:box.x1)+pad);
        std::sort(cuts.begin(),cuts.end());
        for(auto cut:cuts){
            if(at<cut.first)segment(point(at),point(std::min(last,cut.first)),color,width);
            at=std::max(at,cut.second);
            if(at>=last)return;
        }
        if(at<last)segment(point(at),b,color,width);
    };
    for(int c=0;c<=page.across;c++)guide(Vec2(x+c*page.width,y),Vec2(x+c*page.width,y+page.down*page.height),0xD9DEE3FF,1);
    for(int r=0;r<=page.down;r++)guide(Vec2(x,y+r*page.height),Vec2(x+page.across*page.width,y+r*page.height),0xD9DEE3FF,1);
    // Arrow editing uses its geometric endpoints and bend/head handles rather
    // than unrelated rectangle corners. These are the same handles used by T10.
    for(auto r:s.selected)if(r.kind==ObjectKind::Arrow){arrows::ArrowParams params;bool ok=false;if(arrows::readArrow(s.doc,r.id,&params,&ok).ok()){for(auto h:arrows::arrowHandles(params,s.doc.defaultLineWidth(),arrows::Tessellation())){Primitive p;p.kind=PrimKind::Rect;p.points={h.point-Vec2(unit*2,unit*2),h.point+Vec2(unit*2,unit*2)};p.layer=LayerId(900);p.z=102;p.style.fill=Paint(0x7CB9E8FF,true);p.style.stroke.enabled=false;p.bounds=Box(p.points[0],p.points[1]);out.scene().add(p);}}}
    // One frame for the entire selection; hit testing uses the identical frame.
    std::map<ObjectRef,Box> boxes;auto selectedBounds=selectionBounds(s);
    if(!selectedBounds.empty()&&!s.selected.empty()&&!(s.selected.size()==1&&(s.selected[0].kind==ObjectKind::Arrow||s.selected[0].kind==ObjectKind::Table)))boxes[ObjectRef(ObjectKind::Atom,0)]=selectedBounds;
    for(auto kv:boxes){Box b=kv.second;double pad=unit*3;b.min=b.min-Vec2(pad,pad);b.max=b.max+Vec2(pad,pad);double cx=(b.min.x+b.max.x)*.5,cy=(b.min.y+b.max.y)*.5;uint32_t color=0x7CB9E8FF;
        segment(b.min,Vec2(b.max.x,b.min.y),color,1);segment(Vec2(b.max.x,b.min.y),b.max,color,1);segment(b.max,Vec2(b.min.x,b.max.y),color,1);segment(Vec2(b.min.x,b.max.y),b.min,color,1);
        std::vector<Vec2> handles={b.min,Vec2(cx,b.min.y),Vec2(b.max.x,b.min.y),Vec2(b.min.x,cy),Vec2(b.max.x,cy),Vec2(b.min.x,b.max.y),Vec2(cx,b.max.y),b.max};
        if(kv.first.kind!=ObjectKind::Text){segment(Vec2(cx-unit*3,cy),Vec2(cx+unit*3,cy),color,1);segment(Vec2(cx,cy-unit*3),Vec2(cx,cy+unit*3),color,1);}
        Vec2 rotation(cx,b.min.y-unit*12);segment(Vec2(cx,b.min.y),rotation+Vec2(0,unit*8),0x686868FF,1);
        auto rotationShape=[&](const std::vector<Vec2>& points,bool filled){Primitive p;p.kind=filled?PrimKind::Polygon:PrimKind::Polyline;for(auto pt:points)p.points.push_back(rotation+pt*unit);p.layer=LayerId(900);p.z=103;p.style.stroke=Paint(0x686868FF,!filled);p.style.strokeWidth=unit*1.8;p.style.fill=Paint(0x686868FF,filled);p.bounds=geom::computeBounds(p,p.style.strokeWidth);out.scene().add(p);};
        rotationShape(studio_rotation::arc(9),false);rotationShape(studio_rotation::arc(5),false);rotationShape(studio_rotation::arrow(),true);
        const bool singleBond=s.selected.size()==1&&s.selected.front().kind==ObjectKind::Bond;
        if(singleBond)continue;
        for(auto pt:handles){Primitive p;p.kind=PrimKind::Rect;p.points={pt-Vec2(unit*1.7,unit*1.7),pt+Vec2(unit*1.7,unit*1.7)};p.layer=LayerId(900);p.z=101;p.style.fill=Paint(color,true);p.style.stroke.enabled=false;p.bounds=Box(p.points[0],p.points[1]);out.scene().add(p);}
    }
}
}
#endif
