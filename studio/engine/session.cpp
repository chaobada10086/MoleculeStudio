#include "group_attachment.hpp"
#include "engine/projection_export.hpp"
#include "projection_molecule.hpp"
#include "session.hpp"
#include "engine/single_bond_cycle.hpp"
#include "engine/projection_interop.hpp"
#include "interop.hpp"
#include "charge_table.hpp"
#include "ring_geometry.hpp"
#include "engine/molecular_render.hpp"
#include "engine/mechanism_electrons.hpp"
#include "engine/capture_marker.hpp"
#include "engine/mechanism_follow.hpp"
#include "engine/cdxml_graphics.hpp"
#include "source_tools.hpp"
#include "engine/local_scene_update.hpp"
#include "engine/valence_warnings.hpp"
#include "engine/bond_hydrogens.hpp"
#include "engine/electron_valence.hpp"
#include "engine/cumulene_layout.hpp"
#include "engine/diazo.hpp"
#include "engine/compact_radicals.hpp"
#include "engine/alcohol_labels.hpp"
#include "engine/name_link.hpp"
#include "engine/graphic_style.hpp"
#include "engine/curve_nodes.hpp"
#include "tlc_preferences.hpp"
#include "alkyne_sprout.hpp"
#include "engine/sprout_layout.hpp"
#include "reactive_centers.hpp"
#include "next/arrows_curves/render_bridge.hpp"
#include "next/graphics/render_bridge.hpp"
#include "next/biodraw/render_bridge.hpp"
#include "next/symbols_orbitals/render_bridge.hpp"
#include "next/experimental/render_bridge.hpp"
#include "next/experimental/model.hpp"
#include "next/render/geometry.hpp"
#include "next/selection/selection_set.hpp"
#include "next/selection/transform.hpp"
#include "next/chemistry/edit.hpp"
#include "next/advanced/perspective.hpp"
#include "next/advanced/fragments.hpp"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <set>
#include <unordered_map>
#include <queue>
#include <sstream>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include "../element_color_settings.hpp"
#include "../ring_area.hpp"
#include "compressed_document.hpp"
namespace r62 { namespace integration {
static double traceNow(){return std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();}
static bool traceOn(){static const bool on=std::getenv("MOLECULE_STUDIO_PERF_TRACE")!=nullptr;return on;}
static void checked(Error e) {if(!e.ok()) throw std::runtime_error(e.message);}
static Box box(Vec2 a,Vec2 b) {return Box(Vec2(std::min(a.x,b.x),std::min(a.y,b.y)),Vec2(std::max(a.x,b.x),std::max(a.y,b.y)));}
static spatial::Box sb(const Box& b){return spatial::Box{b.min.x,b.min.y,b.max.x,b.max.y};}
static double dist(Vec2 a,Vec2 b){return std::hypot(a.x-b.x,a.y-b.y);}
static double lineDist(Vec2 p,Vec2 a,Vec2 b){Vec2 v=b-a; double n=v.x*v.x+v.y*v.y; double t=n?((p.x-a.x)*v.x+(p.y-a.y)*v.y)/n:0; return dist(p,a+v*std::max(0.0,std::min(1.0,t)));}
// A perspective projection may show a rear bond interrupted by a foreground
// bridge. Split only the ink. The molecular graph still has one intact bond.
static void clipBridgeCrossing(const Document& doc,const BondRecord& rear,bonds::BondRenderData& data){
    const char* key="pst.attr.MoleculeStudioBridgeLayer";
    const auto* layer=doc.extensions(ObjectRef(ObjectKind::Bond,rear.id)).findValue(key);
    if(!layer||*layer!="back"||rear.order!=BondOrder::Single||rear.display!=BondDisplay::Normal||data.shapes.empty())return;
    auto& stroke=data.shapes.front();
    if(stroke.kind!=bonds::BondShapeKind::Stroke||stroke.points.size()!=2)return;
    const Vec2 start=stroke.points.front(),axis=stroke.points.back()-start;
    const double span=length(axis);
    if(span<1e-8)return;
    const auto cross=[](Vec2 a,Vec2 b){return a.x*b.y-a.y*b.x;};
    // A long bridge may span several ring bonds. Collect crossings within
    // this connected structure, including multiple gaps on one rear stroke.
    const double halfGap=std::max(doc.defaultBondLength()*.12,stroke.strokeWidth*1.5)/span;
    std::vector<double> gaps;
    std::vector<ObjectId> atoms{rear.beginAtom};
    std::set<ObjectId> visitedAtoms{rear.beginAtom},visitedBonds;
    for(size_t i=0;i<atoms.size();++i){
        for(auto id:doc.incidentBonds(atoms[i])){
            if(!visitedBonds.insert(id).second)continue;
            const auto* front=doc.bonds().alive(id);
            if(!front)continue;
            ObjectId next=front->beginAtom==atoms[i]?front->endAtom:front->beginAtom;
            if(visitedAtoms.insert(next).second)atoms.push_back(next);
            const auto* frontLayer=doc.extensions(ObjectRef(ObjectKind::Bond,id)).findValue(key);
            if(!frontLayer||*frontLayer!="front")continue;
            const auto* a=doc.atoms().alive(front->beginAtom);
            const auto* b=doc.atoms().alive(front->endAtom);
            if(!a||!b)continue;
            const Vec2 offset=a->position-start,across=b->position-a->position;
            const double det=cross(axis,across);
            if(std::abs(det)<1e-8)continue;
            const double t=cross(offset,across)/det,u=cross(offset,axis)/det;
            if(u>1e-6&&u<1-1e-6&&t>halfGap&&t<1-halfGap)gaps.push_back(t);
        }
    }
    if(gaps.empty())return;
    std::sort(gaps.begin(),gaps.end());
    auto piece=stroke;
    // Keep endpoint miter polygons from the ring renderer. Split only the shaft.
    data.shapes.erase(data.shapes.begin());
    double from=0.;
    for(double t:gaps){
        if(from<t-halfGap){
            piece.points={start+axis*from,start+axis*(t-halfGap)};
            data.shapes.push_back(piece);
        }
        from=std::max(from,t+halfGap);
    }
    piece.points={start+axis*from,start+axis};
    data.shapes.push_back(std::move(piece));
}
static Error unavailable(const std::string& x){return Error(ErrorCode::NotImplemented,x);}
// Work from the unmodified drag-start document for both preview and commit.
// Selected atoms are handles; bond lengths come from the existing drawing.
static Error fixedLengthDrag(Document& d,const std::vector<ObjectRef>& refs,Vec2 delta){
    auto expanded=studioio::expanded(d,refs);
    std::set<ObjectId> selectedAtoms;
    std::vector<ObjectRef> extras;
    for(auto r:expanded){
        if(r.kind==ObjectKind::Atom&&d.atoms().alive(r.id))selectedAtoms.insert(r.id);
        else if(r.kind!=ObjectKind::Atom&&r.kind!=ObjectKind::Bond&&r.kind!=ObjectKind::Group)extras.push_back(r);
    }
    if(selectedAtoms.empty())return translateDocumentObjects(d,refs,delta);
    struct Edge {ObjectId a,b;double length;};
    std::vector<Edge> allEdges;
    std::map<ObjectId,std::vector<ObjectId>> adjacency;
    for(const auto& b:d.bonds().records())if(b.isAlive()){
        auto a=d.atoms().alive(b.beginAtom),z=d.atoms().alive(b.endAtom);if(!a||!z)continue;
        allEdges.push_back({b.beginAtom,b.endAtom,dist(a->position,z->position)});
        adjacency[b.beginAtom].push_back(b.endAtom);adjacency[b.endAtom].push_back(b.beginAtom);
    }
    std::set<ObjectId> component=selectedAtoms;std::queue<ObjectId> queue;
    for(auto id:selectedAtoms)queue.push(id);
    while(!queue.empty()){auto id=queue.front();queue.pop();for(auto n:adjacency[id])if(component.insert(n).second)queue.push(n);}
    std::vector<Edge> edges,boundary;
    std::map<ObjectId,Vec2> original,pos;
    for(auto id:component)original[id]=pos[id]=d.atoms().alive(id)->position;
    for(auto e:allEdges)if(component.count(e.a)&&component.count(e.b)){
        edges.push_back(e);if(bool(selectedAtoms.count(e.a))!=bool(selectedAtoms.count(e.b)))boundary.push_back(e);
    }
    if(boundary.size()==1){
        // A freely rotating branch should leave its attachment atom stationary.
        auto e=boundary.front();auto inside=selectedAtoms.count(e.a)?e.a:e.b;auto outside=inside==e.a?e.b:e.a;
        Vec2 pivot=original[outside],v=original[inside]-pivot,target=v+delta;
        double angle=std::atan2(v.x*target.y-v.y*target.x,v.x*target.x+v.y*target.y);
        double c=std::cos(angle),s=std::sin(angle);
        for(auto id:selectedAtoms){Vec2 q=original[id]-pivot;pos[id]=pivot+Vec2(q.x*c-q.y*s,q.x*s+q.y*c);}
    }else if(boundary.empty()){
        return translateDocumentObjects(d,refs,delta);
    }else{
        // Multiple attachments, including rings: hold the dragged atoms at the
        // requested offset and relax connected atoms against every bond length.
        for(auto id:selectedAtoms)pos[id]=original[id]+delta;
        double scale=1;for(auto e:edges)scale=std::max(scale,e.length);
        const double tolerance=scale*1e-8;
        bool converged=false;
        for(int iteration=0;iteration<1200;++iteration){
            for(auto e:edges){
                bool pinA=selectedAtoms.count(e.a)!=0,pinB=selectedAtoms.count(e.b)!=0;
                if(pinA&&pinB)continue;
                Vec2 v=pos[e.b]-pos[e.a];double n=core::length(v);
                if(n<1e-14){v=original[e.b]-original[e.a];n=core::length(v);if(n<1e-14){v=Vec2(1,0);n=1;}}
                Vec2 correction=v*((core::length(pos[e.b]-pos[e.a])-e.length)/n);
                if(!pinA&&!pinB){pos[e.a]=pos[e.a]+correction*.5;pos[e.b]=pos[e.b]-correction*.5;}
                else if(!pinA)pos[e.a]=pos[e.a]+correction;
                else pos[e.b]=pos[e.b]-correction;
            }
            double worst=0;for(auto e:edges)worst=std::max(worst,std::abs(core::length(pos[e.b]-pos[e.a])-e.length));
            if(worst<=tolerance){converged=true;break;}
        }
        // Translation of the connected component is always a valid solution.
        // Never silently commit stretched bonds if relaxation cannot converge.
        if(!converged)for(auto id:component)pos[id]=original[id]+delta;
    }
    if(!extras.empty()){Error e=translateDocumentObjects(d,extras,delta);if(!e.ok())return e;}
    for(auto pair:pos)if(dist(pair.second,original[pair.first])>1e-12){Error e=d.setAtomPosition(pair.first,pair.second);if(!e.ok())return e;}
    return Error();
}
// The delete half of a cut. T05 publishes first and only then calls this, so a
// refused clipboard publish never reaches the document.
static Error cutDelete(void* userData,const std::vector<ObjectRef>& refs){
    Session& s=*static_cast<Session*>(userData);
    return s.submit(commands::deleteObjects(refs),"cut selection");
}
constexpr int kAtomLabelZ=10;
// Only complete chemical formulas are tokenized. Ordinary captions and names
// such as Boc and Dipp retain their lettering until expanded to real atoms.
static std::vector<uint32_t> formulaInks(const text::RichLayout& layout){
    const auto& palette=elementpalette::settings().colors;
    if(palette.empty())return {};
    std::vector<uint32_t> inks(layout.glyphs.size());
    // These catalog abbreviations spell sequences of element symbols by coincidence.
    std::string spelling;
    for(const auto& glyph:layout.glyphs)if(glyph.codepoint<128)spelling+=char(glyph.codepoint);
    static const std::set<std::string> abbreviations={"BOB","NPPOC","NVOC","PBB","PCB","PNB"};
    if(abbreviations.count(spelling))return {};
    uint32_t previous=0, hydrideInk=0;
    int heavyCount=0;
    for(size_t i=0;i<inks.size();){
        auto c=layout.glyphs[i].codepoint;
        if((c>='0'&&c<='9')||c=='+'||c=='-'||c=='('||c==')'||c=='='||c==0x2212||(c>=0x2080&&c<=0x2089)){inks[i++]=previous;continue;}
        if(c<'A'||c>'Z')return {};
        size_t start=i++;
        std::string symbol(1,char(c));
        if(i<inks.size()){auto next=layout.glyphs[i].codepoint;if(next>='a'&&next<='z'){symbol+=char(next);++i;}}
        int z=core::elementNumber(symbol);
        if(z<1)return {};
        auto found=palette.find(z);
        previous=found==palette.end()?0:found->second;
        if(z!=1){++heavyCount;hydrideInk=previous;}
        std::fill(inks.begin()+start,inks.begin()+i,previous);
    }
    // A hydride label (NH2 or H2N) follows its heavy atom unless H has a color.
    if(heavyCount==1&&hydrideInk&&!palette.count(1))
        std::fill(inks.begin(),inks.end(),hydrideInk);
    return inks;
}
static void appendRich(const text::RichLayout& layout,ObjectRef ref,uint32_t color,uint32_t layer,int z,std::vector<render::Primitive>* out,const std::vector<uint32_t>* colors=nullptr,bool chemical=false){
    render::Primitive p;p.kind=render::PrimKind::Polygon;p.source=ref;p.layer=render::LayerId(layer);p.z=z;
    p.style.fill=render::Paint(color,true);p.style.stroke.enabled=false;p.style.fillRule=render::FillRule::NonZero;
    // T03 v10000 expects one outer contour followed by its holes. Separate
    // disconnected glyph components (Latin letters / CJK strokes / dots), then
    // feed each containment group through the existing T03 triangulator.
    auto inks=chemical?formulaInks(layout):std::vector<uint32_t>{};
    size_t index=0;
    for(const auto& glyph:layout.glyphs){p.style.fill.rgba=colors&&glyph.runIndex<colors->size()?(*colors)[glyph.runIndex]:color;
        if(index<inks.size()&&inks[index])p.style.fill.rgba=inks[index];
        ++index;const auto& cs=glyph.contours;
        std::vector<double> area(cs.size());std::vector<int> parent(cs.size(),-1),depth(cs.size(),0);
        for(size_t i=0;i<cs.size();++i){double a=0;for(size_t j=0;j<cs[i].size();++j){auto x=cs[i][j],y=cs[i][(j+1)%cs[i].size()];a+=x.x*y.y-y.x*x.y;}area[i]=std::abs(a);}
        for(size_t i=0;i<cs.size();++i)for(size_t j=0;j<cs.size();++j)if(area[j]>area[i]&&!cs[i].empty()&&selection::polygonContainsPoint(cs[j],cs[i][0]))
            if(parent[i]<0||area[j]<area[size_t(parent[i])])parent[i]=int(j);
        for(size_t i=0;i<cs.size();++i)for(int j=parent[i];j>=0;j=parent[size_t(j)])++depth[i];
        for(size_t i=0;i<cs.size();++i)if(depth[i]%2==0){auto q=p;q.style.fillRule=render::FillRule::EvenOdd;
            for(size_t j=0;j<cs.size();++j)if(j==i||(parent[j]==int(i)&&depth[j]%2==1)){
                render::Subpath sub;sub.closed=true;for(auto v:cs[j])sub.points.push_back(v+layout.anchor);q.subpaths.push_back(sub);}
            q.bounds=render::geom::computeBounds(q,.6);out->push_back(q);
        }
    }
    for(const auto& d:layout.decorations){render::Primitive q;q.kind=render::PrimKind::Rect;q.source=ref;q.layer=render::LayerId(layer);q.z=z+1;
        q.style=p.style;q.points={Vec2(d.x0+layout.anchor.x,d.y+layout.anchor.y),Vec2(d.x1+layout.anchor.x,d.y+d.thickness+layout.anchor.y)};q.bounds=render::geom::computeBounds(q,.6);out->push_back(q);}
}
static uint64_t versionOf(const render::Primitive& p,DocumentId doc){
    uint64_t h=1469598103934665603ull^doc;
    auto add=[&h](const void* data,size_t n){const unsigned char* b=static_cast<const unsigned char*>(data);for(size_t i=0;i<n;++i){h^=b[i];h*=1099511628211ull;}};
    add(&p.kind,sizeof(p.kind));add(&p.source.kind,sizeof(p.source.kind));add(&p.source.id,sizeof(p.source.id));
    for(auto v:p.points){add(&v.x,8);add(&v.y,8);}
    for(const auto& sub:p.subpaths)for(auto v:sub.points){add(&v.x,8);add(&v.y,8);}
    add(&p.bounds.min.x,8);add(&p.bounds.min.y,8);add(&p.bounds.max.x,8);add(&p.bounds.max.y,8);
    add(&p.style.strokeWidth,8);add(&p.style.stroke.rgba,4);add(&p.style.fill.rgba,4);
    add(&p.style.dash.on,8);add(&p.style.dash.off,8);add(&p.arrow,sizeof(p.arrow));add(&p.size,8);
    add(&p.style.fill.enabled,sizeof(bool));add(&p.style.stroke.enabled,sizeof(bool));
    return h;
}
Session::Session():dirty(false),fixedLen(true),fixedAngle(true),dragFixedLength(false),whiteCanvas(false),serial(1),viewSerial(1),activeIndex(0),rebuilds(0),
    font(text::createGdiGlyphProvider("Arial","Microsoft YaHei")),glyphs(font.get()),
    measurer(text::createMeasurerAdapter(&glyphs,text::FontSpec())),editAtom(kInvalidObjectId),createdTextId(kInvalidObjectId),
    bondDrawing(false),clickBond(kInvalidObjectId),selecting(false),moving(false),tlcSpotting(false),tlcFigure(kInvalidObjectId) {
    selection::registerSelectionClipboardFormat();
    if(!requestCompatibility(1,0)||!render::requestRenderCompatibility(1,0)||!interaction::requestInteractionCompatibility(1,0))
        throw std::runtime_error("Interface version mismatch");
    renderView.widthPx=1000; renderView.heightPx=700;
    renderView.transform.viewportCenter=Vec2(500,350); renderView.transform.dpiScale=96.0/72;
    builder.setTextMeasurer(measurer.get());
    for(size_t i=0;i<sizeof(sourceTools)/sizeof(sourceTools[0]);++i){
        Entry e; e.command=sourceTools[i].command; e.category=sourceTools[i].category; e.owner="T19";
        const std::string& c=e.command;
        if(const bonds::BondPreset* p=bonds::presetForCommand(c)){e.owner="T07"; e.tool.reset(new bonds::BondStyleTool(*p));}
        else if(const rings_chains::RingPresetSpec* p=rings_chains::ringPresetForCommand(c)){
            e.owner="T08"; auto t=new rings_chains::RingTool();t->setPreset(p->id);e.tool.reset(t);
        } else if(const rings_chains::ChainPresetSpec* p=rings_chains::chainPresetForCommand(c)){
            e.owner="T08";auto t=new rings_chains::ChainTool();t->setPreset(p->id);e.tool.reset(t);
        } else if(const arrows::PresetSpec* p=arrows::presetByCommand(c)){e.owner="T10";e.tool.reset(new arrows::ArrowTool(p->presetId));}
        else if(const graphics::ShapePresetSpec* p=graphics::shapePresetByCommand(c)){
            e.owner="T11";auto t=new graphics::PlaceShapeTool();t->activatePreset(p->presetId);e.tool.reset(t);
        } else if(const graphics::BracketPresetSpec* p=graphics::bracketPresetByCommand(c)){
            e.owner="T11";auto t=new graphics::PlaceBracketTool();t->activatePreset(p->presetId);e.tool.reset(t);
        } else if(const biodraw::BioPresetSpec* p=biodraw::bioPresetByCommand(c)){
            e.owner="T14";auto t=new biodraw::BioDrawPlaceTool();t->activatePreset(p->presetId);e.tool.reset(t);
        } else if(const symbols::PushPresetSpec* p=symbols::pushPresetByCommand(c)){
            e.owner="T12";e.tool.reset(new symbols::PushTool(p->presetId));
        } else if(const symbols::SymbolPresetSpec* p=symbols::symbolPresetByCommand(c)){
            e.owner="T12";e.tool.reset(new symbols::SymbolTool(p->presetId));
        } else if(const symbols::OrbitalPresetSpec* p=symbols::orbitalPresetByCommand(c)){
            e.owner="T12";e.tool.reset(new symbols::OrbitalTool(p->presetId));
        } else if(const symbols::PushPresetSpec* p=symbols::pushPresetByCommand(c)){
            e.owner="T12";e.tool.reset(new symbols::PushTool(p->presetId));
        } else if(const experimental::PlatePresetSpec* p=experimental::platePresetByCommand(c)){
            e.owner="T16";auto t=new experimental::PlacePlateTool();t->activatePreset(p->presetId);e.tool.reset(t);
        } else if(c=="chooseFragmentTool_MassFragmentation"){
            auto tool=new advanced::FragmentTool();tool->setPreset(advanced::FragmentOperation::MassFragmentation);
            e.owner="T17";e.tool.reset(tool);
        } else if(c=="chooseTableTool"){e.owner="T11";e.tool.reset(new graphics::PlaceTableTool());}
        else if(c=="choosePenTool_DrawCurve"){e.owner="T10";e.tool.reset(new arrows::DrawCurveTool());}
        else if(c=="choosePenTool_EditCurve"){e.owner="T10";e.tool.reset(new arrows::CurveNodes());}
        else if(c.find("SelectionTool")!=std::string::npos||c.find("Eraser")!=std::string::npos){e.owner="T05";}
        else if(c.find("EdittingTool_Text")!=std::string::npos){e.owner="T09";}
        else {
            e.owner=c.find("Fragment")!=std::string::npos||c.find("Perspective")!=std::string::npos?"T17":"T13";
            e.limitation="Service delivered separately; interactive adapter not accepted in T19";
        }
        ToolPreset p;p.id="r62.integration.source."+std::to_string(i);p.sourceCommand=c;p.category=e.category;p.displayName=c;
        p.implemented=e.limitation.empty();p.behavior=e.tool?e.tool->behavior():ToolBehavior::Select;
        uint32_t id;checked(registry.registerPreset(p,&id));checked(registry.bindPlatformCommand(p.id,platform_command::ToolBand+id));
        entries.push_back(std::move(e));
    }
    {Entry e;e.command="chooseArrowTool_FreeArc";e.category="arrow";e.owner="T10";e.tool.reset(new arrows::ArrowTool(58));entries.push_back(std::move(e));}
    {Entry e;e.command="chooseArrowTool_MechanismFishhook";e.category="arrow";e.owner="T10";e.tool.reset(new arrows::ArrowTool(57));entries.push_back(std::move(e));}
    auto captureProfile=input.profile();
    // A narrower bond corridor and a larger target around each vertex.
    captureProfile.captureRadiusDevice=9.;
    captureProfile.releaseRadiusDevice=12.;
    captureProfile.atomHoverPaddingDevice=5.;
    input.setProfile(captureProfile);
    input.setRouter(&router);input.setKeymap(&interaction::Keymap::defaults());input.bindDocument(doc.id());setView(view());
    for(auto a:{interaction::HotkeyAction::Undo,interaction::HotkeyAction::Redo,interaction::HotkeyAction::RepeatLastAction,
      interaction::HotkeyAction::EditSelectAll,interaction::HotkeyAction::EditDelete,interaction::HotkeyAction::ActivateMarqueeTool,
      interaction::HotkeyAction::ActivateBondTool,interaction::HotkeyAction::ActivateTextTool,
      interaction::HotkeyAction::ActivateArrowTool,interaction::HotkeyAction::ZoomFit,
      interaction::HotkeyAction::ZoomActualSize,interaction::HotkeyAction::ZoomIn,interaction::HotkeyAction::ZoomOut})
        router.registerHandler(a,&Session::action,this);
    // Every cited action enters one router; unsupported actions remain explicit.
    for(const auto& binding:interaction::Keymap::defaults().bindings())
        router.registerHandler(binding.action,&Session::action,this);
    for(const auto& accel:interaction::defaultAccelerators())
        router.registerHandler(accel.action,&Session::action,this);
    refresh();activateCommand("chooseSelectionTool_Marquee");
}
void Session::addToSelection(const std::vector<ObjectRef>& x){for(auto r:x)if(std::find(selected.begin(),selected.end(),r)==selected.end())selected.push_back(r);}
void Session::setView(const ViewTransform& x){renderView.transform=x;++viewSerial;
    // T04 v10000 uses scale alone for pixel radii. Flatten DPI in its adapter
    // while preserving the identical document <-> device transform.
    auto inputView=x;inputView.scale*=x.dpiScale;inputView.dpiScale=1;
    auto captureProfile=input.profile();
    const double dpd=x.docPerDevice();
    const double bondPx=dpd>1e-12?(doc.defaultBondLength()/dpd):56.;
    const double s=std::max(0.32,bondPx/56.);
    captureProfile.captureRadiusDevice=9.*s;
    captureProfile.releaseRadiusDevice=12.*s;
    captureProfile.atomHoverPaddingDevice=5.*s;
    input.setProfile(captureProfile);
    input.setView(inputView);input.notifyViewChanged(viewSerial);}
void Session::syncBondDirections(bool restoring,size_t previousCursor){
    if(directionDocument!=doc.id()){directionVotes.clear();directionDocument=doc.id();}
    if(!bondDirectionBalance||previousCursor==history.cursor())return;
    for(auto& vote:directionVotes){
        // History edits can reuse both a bond ID and its endpoint IDs. Associate
        // each vote with its creation/deletion interval as well as its endpoints.
        if(!restoring){
            if(vote.created>previousCursor)vote.created=SIZE_MAX;
            if(vote.removed>previousCursor)vote.removed=0;
        }
        auto cursor=history.cursor();
        const auto* bond=doc.bonds().alive(vote.bond);
        bool present=cursor>=vote.created&&(!vote.removed||cursor<vote.removed)&&
                     bond&&bond->beginAtom==vote.anchor&&bond->endAtom==vote.tip;
        if(vote.present==present)continue;
        if(!present&&!restoring)vote.removed=cursor;
        vote.present=present;vote.retry=!present;
        int sign=vote.side>0?1:-1;
        bondDirectionBalance(std::abs(vote.side),present?sign:-sign);
    }
}

rings_chains::SproutDirection Session::autoBondDirection(ObjectId anchor,Vec2 point,int& side,const double* drawnAngle){
    side=0;
    const bool blank=anchor==kInvalidObjectId;
    rings_chains::SproutDirection result;
    if(blank){result.ok=true;result.directionDeg=-30.;}
    else result=sprout_layout::resolve(doc,anchor);
    if(!result.ok)return result;
    std::vector<double> neighbours;
    if(!blank)neighbours=rings_chains::buildSproutEnvironment(doc,anchor,25.).neighbourDirectionsDeg;
    // Change only the two ordinary zigzag choices (blank/isolated or terminal
    // atom). Preserve ring vertices, linear continuations, chair projections,
    // multi-bond junctions and obstacle-driven free angles.
    double first=-30.,second=30.;
    if(neighbours.size()==1){first=neighbours[0]-120.;second=neighbours[0]+120.;}
    else if(!neighbours.empty())return result;
    if(sprout_layout::gap(result.directionDeg,first)>1e-5&&sprout_layout::gap(result.directionDeg,second)>1e-5)return result;
    auto diff=core::direction(first)-core::direction(second);
    int axis=std::abs(diff.x)>std::abs(diff.y)?1:2;
    int firstSide=(axis==1?diff.x:diff.y)>0?axis:-axis;
    if(drawnAngle){
        // A drag is never redirected. Learn only an intentional, comparable zigzag.
        if(sprout_layout::gap(*drawnAngle,first)<=15.)side=firstSide;
        else if(sprout_layout::gap(*drawnAngle,second)<=15.)side=-firstSide;
        return result;
    }
    bool chooseFirst=sprout_layout::gap(result.directionDeg,first)<1e-5;
    auto trySide=[&](bool wantFirst){
        if(wantFirst==chooseFirst)return true;
        if(blank){chooseFirst=wantFirst;return true;}
        sprout_layout::Environment environment(doc,anchor,point);double score=0;
        if(environment.score(wantFirst?first:second,neighbours,&score)){chooseFirst=wantFirst;return true;}
        return false;
    };
    const auto* previous=historyBond(true);
    if(previous&&previous->order==BondOrder::Single){
        const auto& patch=history.nextChangeSet().forward;
        auto position=[&](ObjectId id,Vec2& out){
            for(const auto& run:patch.atomsAfter)for(const auto& atom:run.records)
                if(atom.id==id){out=atom.position;return true;}
            if(auto atom=doc.atoms().alive(id)){out=atom->position;return true;}
            return false;
        };
        Vec2 start,end;
        if(position(previous->beginAtom,start)&&position(previous->endAtom,end)&&
           (blank?length(start-point)<doc.defaultBondLength()*.2:previous->beginAtom==anchor)){
            double old=core::angleOf(end-start);
            if(sprout_layout::gap(old,first)<30.||sprout_layout::gap(old,second)<30.){
                bool wantFirst=sprout_layout::gap(old,second)<sprout_layout::gap(old,first);
                if(trySide(wantFirst)){
                    result.directionDeg=chooseFirst?first:second;
                    if(bondDirectionBalance)side=chooseFirst?firstSide:-firstSide;
                    return result;
                }
            }
        }
    }
    if(!bondDirectionBalance)return result;
    int preferred=bondDirectionBalance(axis,0);
    if(directionDocument==doc.id())for(auto it=directionVotes.rbegin();it!=directionVotes.rend();++it){
        if(it->retry&&std::abs(it->side)==axis&&
           ((!blank&&anchor==it->anchor)||(blank&&length(point-it->point)<doc.defaultBondLength()*.2))){
            preferred=-it->side;break;
        }
    }
    if(preferred!=0)trySide((preferred>0)==(firstSide>0));
    result.directionDeg=chooseFirst?first:second;side=chooseFirst?firstSide:-firstSide;
    return result;
}

void Session::rememberBondDirection(ObjectId id,int side){
    if(!side||!bondDirectionBalance)return;
    const auto* bond=doc.bonds().alive(id);if(!bond)return;
    if(directionDocument!=doc.id()){directionVotes.clear();directionDocument=doc.id();}
    auto point=doc.atoms().alive(bond->beginAtom)->position;
    for(auto& old:directionVotes)if(old.anchor==bond->beginAtom||length(point-old.point)<doc.defaultBondLength()*.2)old.retry=false;
    // Discard unreachable history after the next choice consumes its retry.
    directionVotes.erase(std::remove_if(directionVotes.begin(),directionVotes.end(),
        [](const DirectionVote& old){return old.created==SIZE_MAX&&!old.retry;}),directionVotes.end());
    directionVotes.push_back({id,bond->beginAtom,bond->endAtom,point,side,true,false,history.cursor(),0});
    bondDirectionBalance(std::abs(side),side>0?1:-1);
}
Error Session::submit(const Command& c,const std::string& tag){
    const bool orderOnly=tag=="堆叠顺序";
    std::map<ObjectRef,int> oldOrder;
    if(orderOnly)for(const auto& p:scene.primitives())if(p.source.valid()&&!oldOrder.count(p.source)){
        auto value=static_cast<const Document&>(doc).extensions(p.source).findValue("studio.z");oldOrder[p.source]=value?std::atoi(value->c_str()):0;
    }
    Command effective;const Command* command=&c;
    if(tag=="graphics.placeShape"||tag=="graphics.placeBracket"||tag=="graphics.placeTable"||tag=="arrows.add"||tag=="curves.draw"||tag=="experimental.placeFigure"||tag=="resolved bond"||tag=="bond.tool"||tag=="rings_chains.ring.create"||tag=="rings_chains.chain.create"||tag=="T09 text placement"||tag=="原位文字"||tag=="symbols.add"||tag=="orbitals.add"||tag=="push.add"||tag=="biodraw.place"||tag=="稠合环"||tag=="添加结构片段"||tag=="插入缩写"){
        const double width=graphicsWidth;const uint32_t color=graphicsColor;
        effective=Command(c.name(),c.invalidation(),[c,width,color](CommandContext& context){studio::graphic_style::Counts before(context.document);auto result=c.execute(context);if(!result.ok())return result;auto e=before.styleNew(context.document,width,color);return e.ok()?result:CommandResult::fail(e.code,e.message);});
        command=&effective;
    }
    if(studio::bond_hydrogens::editing(tag)){
        const Command base=*command;
        effective=Command(base.name(),base.invalidation()|kInvalidateSemantics|kInvalidateAppearance,[base](CommandContext& context){
            studio::bond_hydrogens::Before before(context.document);auto result=base.execute(context);if(!result.ok())return result;
            auto e=before.apply(context.document);return e.ok()?result:CommandResult::fail(e.code,e.message);
        });command=&effective;
    }
    {
        const Command base=*command;
        const bool infer=studio::bond_hydrogens::editing(tag)||tag=="原位文字"||tag=="原位原子标签"||tag=="官能团展开"||tag=="原子快捷键"||base.name()=="atoms.element"||tag=="循环氧氮氢数";
        effective=Command(base.name(),base.invalidation()|(infer?kInvalidateGeometry:0),[base,infer](CommandContext& context){
            studio::electron_valence::Before before(context.document);
            studio::cumulene_layout::Before geometry(context.document);
            studio::mechanism_follow::Before arrowsBefore(context.document);
            auto result=base.execute(context);if(!result.ok())return result;
            auto e=before.apply(context.document,infer);
            if(e.ok()&&infer)e=geometry.apply(context.document);
            if(e.ok()&&infer){bool changed=false;e=studio::diazo::normalize(context.document,changed);}
            if(e.ok())e=arrowsBefore.apply(context.document);
            return e.ok()?result:CommandResult::fail(e.code,e.message);
        });command=&effective;
    }
    if(!doc.tables().empty()){
        const Command base=*command;
        effective=Command(base.name(),base.invalidation(),[base](CommandContext& context){
            auto result=base.execute(context);if(!result.ok())return result;
            for(const auto& table:context.document.tables().records())if(table.isAlive()){
                auto e=chargegrid::recalculate(context.document,table.id);if(!e.ok())return CommandResult::fail(e.code,e.message);
            }
            return result;
        });command=&effective;
    }
    CommandContext ctx(doc);ctx.view=&renderView.transform;ctx.tag=tag;const size_t cursorBefore=history.cursor();const double tExec0=traceNow();Error e=history.execute(doc,*command,&ctx);const double tExec=traceNow()-tExec0;
    if(e.ok()){dirty=true;syncBondDirections(false,cursorBefore);
        if(orderOnly){
            local_scene::orderCache(*this).owner=nullptr;
            for(auto& p:scene.mutablePrimitives())if(p.source.valid()){
                auto value=static_cast<const Document&>(doc).extensions(p.source).findValue("studio.z");p.z+=(value?std::atoi(value->c_str()):0)-oldOrder[p.source];
            }
            std::stable_sort(scene.mutablePrimitives().begin(),scene.mutablePrimitives().end(),[](const render::Primitive& a,const render::Primitive& b){return a.layer.value!=b.layer.value?a.layer.value<b.layer.value:a.z<b.z;});
        }
        const double tRefresh0=traceNow();
        // A command that changed nothing (for example pressing the element key
        // that is already set) produces no patch.  The scene is untouched, so
        // rebuilding it here would only freeze the UI; skip it unless the
        // command claims it changed structure/geometry without a patch.
        // A no-op command does not create a history entry, so lastChangeSet()
        // still points at the previous edit. Compare the applied cursor so
        // replacing a redo entry at the same log length still refreshes.
        const ChangeSet& patch=history.lastChangeSet();
        const bool noop=history.cursor()==cursorBefore;
        const uint32_t invalidation=command->invalidation();
        if(orderOnly)refresh(false);
        else if(!(noop&&!(invalidation&(kInvalidateStructure|kInvalidateGeometry))))local_scene::refresh(*this,patch);
        if(traceOn())std::fprintf(stderr,"[submit] tag=%s exec=%.1f refresh=%.1f\n",tag.c_str(),tExec,traceNow()-tRefresh0);
    }else status=e.message;return e;
}
Error Session::undo(bool redo){
    cancel();
    // Undo moves the history cursor, so preserve the patch before moving it.
    ChangeSet change;if(!redo)change=history.lastChangeSet();
    auto previousCursor=history.cursor();Error e=redo?history.redo(doc):history.undo(doc);
    if(e.ok()){dirty=true;syncBondDirections(true,previousCursor);local_scene::refresh(*this,redo?history.lastChangeSet():change);
        if(auto nodes=dynamic_cast<arrows::CurveNodes*>(entries[activeIndex].tool.get()))nodes->historyChanged();}return e;
}
std::vector<ObjectRef> Session::all() const {
    std::vector<ObjectRef> r;
#define ADD(s,k) for(const auto& x:doc.s().records())if(x.isAlive())r.push_back(ObjectRef(ObjectKind::k,x.id));
    ADD(atoms,Atom) ADD(bonds,Bond) ADD(texts,Text) ADD(paths,Path) ADD(arrows,Arrow) ADD(brackets,Bracket)
    ADD(orbitals,Orbital) ADD(symbols,Symbol) ADD(bioShapes,BioShape) ADD(tables,Table) ADD(groups,Group)
#undef ADD
    // Select All means every OBJECT. A group is one object, so its members are
    // collapsed to the group; otherwise deleting "everything" would leave the
    // group holding dead member references.
    return topLevelSelection(r);
}
template<class T> static void captionKeyScalar(std::string& key,const T& value){key.append(reinterpret_cast<const char*>(&value),sizeof(value));}
Error Session::buildScene(){
    auto& orderCache=local_scene::orderCache(*this);
    const auto* update=local_scene::pending();
    const bool partial=update&& !std::any_of(doc.paths().records().begin(),doc.paths().records().end(),[&](const core::PathRecord& p){return p.isAlive()&&static_cast<const Document&>(doc).extensions(ObjectRef(ObjectKind::Path,p.id)).findValue("studio.ring");})&&update->owner==this&&orderCache.matches(*this);
    const Box noInk(Vec2(1,1),Vec2(-1,-1));
    if(partial){
        visibleBondInk.resize(doc.bonds().size(),noInk);
        for(auto id:update->bonds)if(id<visibleBondInk.size())visibleBondInk[id]=noInk;
    }else visibleBondInk.assign(doc.bonds().size(),noInk);
    std::vector<std::pair<uint64_t,render::Primitive>> ordered;
    if(partial){ordered.reserve(scene.size()+32);for(size_t i=0;i<scene.size();++i)
        if(!update->contains(scene.primitives()[i].source))ordered.emplace_back(orderCache.keys[i],std::move(scene.mutablePrimitives()[i]));}
    scene.clear();
    std::vector<render::Primitive> ps;
    std::vector<uint64_t> psOrder,sceneOrder,resolvedOrder;
    std::map<ObjectRef,uint32_t> graphicOrdinals;
    auto stamp=[&](uint64_t stage){while(psOrder.size()<ps.size()){size_t i=psOrder.size();auto ref=ps[i].source;
        uint64_t key=(stage<<56)|(uint64_t(ref.id)<<20);
        if(stage==4){uint64_t kind=ref.kind==ObjectKind::Text?0:ref.kind==ObjectKind::Arrow?1:ref.kind==ObjectKind::Path?2:ref.kind==ObjectKind::Bracket?3:ref.kind==ObjectKind::Orbital?4:ref.kind==ObjectKind::Symbol?5:6;key|=(kind<<52)|graphicOrdinals[ref]++;}
        psOrder.push_back(key);}};
    auto wanted=[&](ObjectKind kind,ObjectId id){return !partial||update->contains(ObjectRef(kind,id));};
    // Captions do not change when a bond or an unrelated atom is edited. Keep
    // their original contours, before visibility, rotation and camera passes.
    // An exact binary key avoids accepting a hash collision as a cache hit.
    struct CaptionCacheEntry {std::string key;std::vector<render::Primitive> primitives;};
    struct CaptionCache {const Session* owner=nullptr;DocumentId document=0;std::map<ObjectId,CaptionCacheEntry> entries;};
    static thread_local CaptionCache captions;
    if(captions.owner!=this||captions.document!=doc.id()){captions.entries.clear();captions.owner=this;captions.document=doc.id();}
    if(captions.entries.size()>doc.texts().size()+256)captions.entries.clear();
    auto colorsFor=[&](ObjectRef r){std::vector<uint32_t> colors;auto v=static_cast<const Document&>(doc).extensions(r).findValue("studio.text.colors");if(v){std::istringstream in(*v);uint32_t c;while(in>>c)colors.push_back(c);}return colors;};
    const double tScene0=traceNow();
    Document noMolecule;const bool graphicsOnly=partial&&update->atoms.empty()&&update->bonds.empty();
    RingGeometry rings(graphicsOnly?noMolecule:doc);
    const double tRings=traceNow()-tScene0;
    auto atomLabels=molecular::labels(doc,glyphs,rings,partial?&update->atoms:nullptr);
    const double tAtomLabels=traceNow()-tScene0;
    auto bondLabels=molecular::clippingLabels(doc,atomLabels);
    const double tLabels=traceNow()-tScene0;
    for(const auto& atom:doc.atoms().records())if(atom.isAlive()&&wanted(ObjectKind::Atom,atom.id)){
        ObjectRef ref(ObjectKind::Atom,atom.id);auto raw=static_cast<const Document&>(doc).extensions(ref).findValue("studio.atom.tags");
        if(!raw)continue;tinyxml2::XMLDocument tags;if(tags.Parse(raw->c_str())!=tinyxml2::XML_SUCCESS)continue;
        for(auto tag=tags.RootElement()->FirstChildElement("tag");tag;tag=tag->NextSiblingElement("tag")){
            std::vector<TextRun> runs;for(auto node=tag->FirstChildElement("s");node;node=node->NextSiblingElement("s")){
                TextRun run;run.utf8=node->GetText()?node->GetText():"";run.fontName=node->Attribute("font")?node->Attribute("font"):"Arial";
                run.size=node->DoubleAttribute("size");run.flags=node->UnsignedAttribute("flags");runs.push_back(run);
            }
            text::LayoutOptions options;options.triangulateGlyphs=false;options.defaultFont=doc.defaultFont();text::RichLayout measured,placed;
            checked(text::layoutRichText(runs,Vec2(),options,&glyphs,&measured));
            Vec2 baseline=atom.position+Vec2(tag->DoubleAttribute("dx"),tag->DoubleAttribute("dy"));
            checked(text::layoutRichText(runs,baseline-Vec2(0,measured.metrics.firstBaseline),options,&glyphs,&placed));
            auto name=tag->Attribute("name");if(name&&std::string(name).find("MoleculeStudio.NMR.")==0&&!runs.empty()&&runs.front().utf8.find("#")==0){
                auto ink=measured.metrics.inkBox;if(!ink.empty()){ink.min=ink.min+placed.anchor;ink.max=ink.max+placed.anchor;Vec2 endpoint(std::max(ink.min.x,std::min(atom.position.x,ink.max.x)),std::max(ink.min.y,std::min(atom.position.y,ink.max.y)));Vec2 direction=endpoint-atom.position;double distance=length(direction);if(distance>5){direction=direction*(1/distance);render::Primitive leader;leader.kind=render::PrimKind::Segment;leader.source=ref;leader.layer=render::LayerId(100);leader.z=9;leader.points={atom.position+direction*2,endpoint-direction*1.5};leader.style.stroke=render::Paint(0x89959dff,true);leader.style.strokeWidth=.35;leader.style.fill.enabled=false;ps.push_back(leader);}}
            }
            appendRich(placed,ref,tag->UnsignedAttribute("color",0x000000ff),100,11,&ps);
        }
    }
    stamp(0);
    for(const auto& label:atomLabels)if(wanted(ObjectKind::Atom,label.first)){ObjectRef ref(ObjectKind::Atom,label.first);auto colors=colorsFor(ref);uint32_t color=0x000000ff;if(auto value=static_cast<const Document&>(doc).extensions(ref).findValue("studio.color"))color=uint32_t(std::strtoull(value->c_str(),0,10));if(auto ink=static_cast<const Document&>(doc).extensions(ref).findValue("studio.color.override")){color=uint32_t(std::strtoul(ink->c_str(),nullptr,10));colors.clear();}appendRich(label.second.layout,ref,color,100,kAtomLabelZ,&ps,&colors,true);}
    // Radical electrons are geometry, not a text glyph: one filled dot for a
    // monoradical, two for a diradical. The dot is derived from atom semantics
    // every rebuild, so it follows the atom and cannot be left behind by a move.
    const double radicalEm=molecular::setting(doc,"LabelSize",10);

    for(const auto& atom:doc.atoms().records())if(atom.isAlive()&&mechanism::cumuleneCenter(doc,atom)&&wanted(ObjectKind::Atom,atom.id)){
        render::Primitive p;p.kind=render::PrimKind::Polygon;p.source=ObjectRef(ObjectKind::Atom,atom.id);
        p.layer=render::LayerId(100);p.z=12;p.style.fill=render::Paint(0x000000FF,true);p.style.stroke.enabled=false;
        for(int i=0;i<32;++i){double angle=6.283185307179586*i/32.;p.points.push_back(atom.position+Vec2(std::cos(angle),std::sin(angle))*std::max(.55,radicalEm*.11));}
        p.bounds=render::geom::computeBounds(p,.6);ps.push_back(p);
    }
    // Combined ChemDraw symbols already contain both the dot and sign.
    // Keep the atom semantics intact, including after the symbol is removed.
    std::set<int> explicitRadicals;
    for(const auto& symbol:doc.symbols().records())if(symbol.isAlive()){
        auto raw=static_cast<const Document&>(doc).extensions({ObjectKind::Symbol,symbol.id}).findValue("studio.cdxml.graphic");
        if(!raw || raw->find("Radical")==std::string::npos)continue;
        tinyxml2::XMLDocument xml;
        if(xml.Parse(raw->c_str())!=tinyxml2::XML_SUCCESS)continue;
        auto g=xml.RootElement();
        if(!g || !(g->Attribute("SymbolType","RadicalAnion")||g->Attribute("SymbolType","RadicalCation")))continue;
        for(auto rep=g->FirstChildElement("represent");rep;rep=rep->NextSiblingElement("represent"))
            if(rep->IntAttribute("object")>0)explicitRadicals.insert(rep->IntAttribute("object"));
    }
    for(const auto& atom:doc.atoms().records())if(atom.isAlive()&&atom.semantics.radical&&wanted(ObjectKind::Atom,atom.id)){
        if(explicitRadicals.count(atom.sourceId))continue;
        ObjectRef ref(ObjectKind::Atom,atom.id);
        uint32_t color=0x000000ff;if(auto value=static_cast<const Document&>(doc).extensions(ref).findValue("studio.color"))color=uint32_t(std::strtoull(value->c_str(),0,10));
        auto labelled=atomLabels.find(atom.id);
        const double radicalRadius=arrows::mechanismRadicalRadius(doc,atom.id);
        const auto dots=arrows::mechanismRadicalPositions(doc,atom,radicalEm,labelled==atomLabels.end()?nullptr:&labelled->second.layout);
        for(auto c:dots){
            render::Primitive p;p.kind=render::PrimKind::Polygon;p.source=ref;p.layer=render::LayerId(100);p.z=12;
            p.style.fill=render::Paint(color,true);p.style.stroke.enabled=false;
            for(int i=0;i<32;++i){double t=6.283185307179586*double(i)/32.0;p.points.push_back(c+Vec2(std::cos(t)*radicalRadius,std::sin(t)*radicalRadius));}
            p.bounds=render::geom::computeBounds(p,0.6);ps.push_back(p);
        }
    }
    for(const auto& atom:doc.atoms().records())if(atom.isAlive()&&wanted(ObjectKind::Atom,atom.id)){
        ObjectRef ref(ObjectKind::Atom,atom.id);uint32_t color=0x000000ff;if(auto value=static_cast<const Document&>(doc).extensions(ref).findValue("studio.color"))color=uint32_t(std::strtoull(value->c_str(),0,10));
        if(arrows::drawChargeMarker(doc,atom)){
            auto labelled=atomLabels.find(atom.id);
            Vec2 center=arrows::chargeMarkerCenter(doc,atom,radicalEm,labelled==atomLabels.end()?nullptr:&labelled->second.layout);double half=radicalEm*.19;
            for(int line=0;line<(atom.semantics.charge>0?2:1);++line){render::Primitive p;p.kind=render::PrimKind::Segment;p.source=ref;p.layer=render::LayerId(100);p.z=12;p.style.stroke=render::Paint(color,true);p.style.strokeWidth=std::max(.6,radicalEm*.08);p.style.fill.enabled=false;auto axis=line?Vec2(0,half):Vec2(half,0);p.points={center-axis,center+axis};p.bounds=render::geom::computeBounds(p,.6);ps.push_back(p);}
            if(molecular::circledElectronCharge(doc,atom.id)){
                render::Primitive circle;circle.kind=render::PrimKind::Polyline;circle.source=ref;circle.layer=render::LayerId(100);circle.z=12;
                circle.style.stroke=render::Paint(color,true);circle.style.strokeWidth=std::max(.6,radicalEm*.08);
                circle.style.fill.enabled=false;const double radius=molecular::electronChargeCircleRadius(radicalEm);
                for(int k=0;k<=48;++k){double angle=6.283185307179586*k/48;circle.points.push_back(center+Vec2(std::cos(angle),std::sin(angle))*radius);}
                circle.bounds=render::geom::computeBounds(circle,.6);ps.push_back(std::move(circle));
            }
        }
        if(mechanism::hasPrintedLonePair(doc,atom.id))continue;
        if(auto ink=static_cast<const Document&>(doc).extensions(ref).findValue("pst.attr.MoleculeStudioLonePairColor"))
            color=uint32_t(std::strtoull(ink->c_str(),nullptr,10));
        for(int pair=0;pair<mechanism::lonePairCount(doc,atom.id);++pair){double radius=mechanism::lonePairDotRadius(radicalEm);
            const auto label=atomLabels.find(atom.id);
            const auto* layout=label==atomLabels.end()?nullptr:&label->second.layout;
            for(auto c:mechanism::lonePairDots(doc,atom,pair,radicalEm,layout)){render::Primitive p;p.kind=render::PrimKind::Polygon;p.source=ref;p.layer=render::LayerId(100);p.z=12;p.style.fill=render::Paint(color,true);p.style.stroke.enabled=false;for(int k=0;k<24;++k){double t=6.283185307179586*k/24;p.points.push_back(c+Vec2(std::cos(t),std::sin(t))*radius);}p.bounds=render::geom::computeBounds(p,.6);ps.push_back(p);}
        }
    }

    for(const auto& atom:doc.atoms().records())if(atom.isAlive()&&projection_molecule::kind(doc,atom.id)==2&&wanted(ObjectKind::Atom,atom.id)){
        bool rear=projection_molecule::rear(doc,atom.id);double radius=rear?projection_molecule::radius(doc):std::max(doc.defaultLineWidth(),doc.defaultTextSize()*.055);
        render::Primitive circle;circle.source=ObjectRef(ObjectKind::Atom,atom.id);circle.kind=rear?render::PrimKind::Polyline:render::PrimKind::Polygon;circle.layer=render::LayerId(100);circle.z=12;circle.style.stroke=render::Paint(0x000000FF,true);circle.style.strokeWidth=doc.defaultLineWidth();circle.style.fill=render::Paint(0x000000FF,!rear);
        for(int i=0;i<=48;++i){double t=i*6.28318530718/48;circle.points.push_back(atom.position+Vec2(cos(t),sin(t))*radius);}circle.bounds=render::geom::computeBounds(circle,.6);ps.push_back(circle);
    }
    stamp(1);
    const double tAtomStage=traceNow()-tScene0;
    for(const auto& storedBond:doc.bonds().records())if(storedBond.isAlive()&&wanted(ObjectKind::Bond,storedBond.id)){
        auto b=storedBond;
        if(projection_molecule::axis(doc,b)&&projection_molecule::kind(doc,b.beginAtom)==2)continue;

        auto isBold=[&](const BondRecord& edge){return edge.display==BondDisplay::Bold||static_cast<const Document&>(doc).extensions(ObjectRef(ObjectKind::Bond,edge.id)).findValue("pst.attr.MoleculeStudioPerspectiveFront");};
        if(b.display==BondDisplay::Normal&&isBold(b))b.display=BondDisplay::Bold;
        const auto* a=doc.atoms().alive(b.beginAtom);const auto* z=doc.atoms().alive(b.endAtom);if(!a||!z)return unavailable("dangling bond");
        bonds::BondAxes axes;axes.order=b.order;axes.display=b.display;axes.semantics=b.semantics;axes.stereo=b.stereo;
        axes.side=bonds::sideOf(static_cast<const Document&>(doc).extensions(ObjectRef(ObjectKind::Bond,b.id)));
        // Standard CDXML Bold doubles retain their inner pi stroke.
        auto plain=b;if(plain.display==BondDisplay::Bold)plain.display=BondDisplay::Normal;
        auto data=rings.build(plain);
        molecular::clip(data,b,bondLabels,molecular::setting(doc,"MarginWidth",1.6));
        clipBridgeCrossing(doc,b,data);
        for(auto id:{b.beginAtom,b.endAtom})if(projection_molecule::rear(doc,id)){
            auto center=doc.atoms().alive(id)->position;double radius=projection_molecule::radius(doc);
            for(auto& shape:data.shapes)for(auto& point:shape.points)if(length(point-center)<radius){auto other=doc.atoms().alive(id==b.beginAtom?b.endAtom:b.beginAtom)->position;auto direction=other-center;double span=length(direction);if(span>1e-8)point=center+direction*(radius/span);}
        }

        auto widthOf=[&](const BondRecord& edge){const auto& bag=static_cast<const Document&>(doc).extensions(ObjectRef(ObjectKind::Bond,edge.id));auto value=bag.findValue("pst.attr.BoldWidth");return isBold(edge)?(value?std::atof(value->c_str()):(bag.findValue("pst.attr.MoleculeStudioPerspectiveFront")?doc.defaultLineWidth()*2.22:molecular::setting(doc,"BoldWidth",2))):doc.defaultLineWidth();};
        if(b.display==BondDisplay::Bold&&!data.shapes.empty())data.shapes.front().strokeWidth=widthOf(b);
        bonds::RenderAdapterOptions opts;opts.style.width=opts.viewDefaultWidth=doc.defaultLineWidth();
        if(auto c=static_cast<const Document&>(doc).extensions(ObjectRef(ObjectKind::Bond,b.id)).findValue("studio.color"))opts.color=uint32_t(std::strtoull(c->c_str(),0,10));
        const auto& displayDoc=static_cast<const Document&>(doc);
        const auto& appearance=displayDoc.extensions(ObjectRef(ObjectKind::Bond,b.id));
        if(auto overrideInk=appearance.findValue("studio.color.override"))
            opts.color=uint32_t(std::strtoull(overrideInk->c_str(),nullptr,10));
        std::vector<render::Primitive> bondPrimitives;
        bonds::toPrimitives(data,ObjectRef(ObjectKind::Bond,b.id),opts,&bondPrimitives);
        // Imported Z is absolute. The default +5 and per-stroke offsets can
        // otherwise lift a bond above a later shaded oval. Stable scene order
        // preserves the decoration sequence within the bond.
        if(appearance.findValue("studio.z"))
            for(auto& ink:bondPrimitives)ink.z=0;
        if(b.display==BondDisplay::Bold&&!bondPrimitives.empty()&&bondPrimitives.front().points.size()==2){
            auto& ink=bondPrimitives.front();Vec2 p=ink.points[0],q=ink.points[1];double half=widthOf(b)*.5;
            auto offset=[&](ObjectId id,ObjectId other,Vec2 origin,Vec2 toward){Vec2 u=toward-origin;double len=length(u);if(len<1e-8)return Vec2();u=u*(1/len);Vec2 n(-u.y,u.x),answer=n*half;
                for(auto bid:doc.incidentBonds(id)){const auto* edge=doc.bonds().alive(bid);if(edge->id==b.id||!isBold(*edge))continue;auto adjacent=edge->beginAtom==id?edge->endAtom:edge->beginAtom;Vec2 v=doc.atoms().alive(adjacent)->position-doc.atoms().alive(id)->position;double vl=length(v);if(vl<1e-8)continue;v=v*(1/vl);Vec2 m(-v.y,v.x);double det=n.x*m.y-n.y*m.x;if(std::abs(det)<.05)continue;double h2=-widthOf(*edge)*.5;Vec2 join((half*m.y-n.y*h2)/det,(n.x*h2-half*m.x)/det);if(length(join)<half*4)answer=join;break;}return answer;};
            auto l=offset(b.beginAtom,b.endAtom,p,q),r=offset(b.endAtom,b.beginAtom,q,p);
            ink.kind=render::PrimKind::Polygon;ink.points={p+l,q-r,q+r,p-l};ink.style.fill=ink.style.stroke;ink.style.stroke.enabled=false;ink.bounds=render::geom::computeBounds(ink,.6);
        }
        auto flag=appearance.findValue("pst.attr.ShowPerspective");
        visibleBondInk[b.id]=studio_capture::bondInkBounds(bondPrimitives,a->position,z->position);
        auto depthOf=[&](ObjectId id){const auto& bag=displayDoc.extensions(ObjectRef(ObjectKind::Atom,id));auto z=bag.findValue("studio.atom.z");if(!z)z=bag.findValue("pst.attr.MoleculeStudioDisplayZ");return z?z:bag.findValue("pst.attr.MoleculeStudioPerspectiveZ");};
        auto za=(!flag||*flag=="yes")?depthOf(b.beginAtom):nullptr;
        auto zb=za?depthOf(b.endAtom):nullptr;
        if(!zb){ps.insert(ps.end(),bondPrimitives.begin(),bondPrimitives.end());continue;}
        double front=std::atof(za->c_str()),back=std::atof(zb->c_str());
        Vec2 axis=z->position-a->position;
        auto fadeAt=[&](Vec2 point){
            Vec2 delta=point-a->position;
            double t=std::max(0.,std::min(1.,(delta.x*axis.x+delta.y*axis.y)/std::max(1e-12,axis.x*axis.x+axis.y*axis.y)));
            return .36+.36*std::tanh((front+(back-front)*t)/std::max(.01,doc.defaultBondLength()*.36));
        };
        auto tint=[](render::Paint& paint,double fade){
            auto c=paint.rgba;
            auto channel=[&](int shift){int v=(c>>shift)&255;return uint32_t(std::lround(v+(255-v)*fade))<<shift;};
            paint.rgba=channel(24)|channel(16)|channel(8)|(c&255);
        };
        for(auto& ink:bondPrimitives){
            if(ink.kind==render::PrimKind::Polyline&&ink.points.size()==2&&ink.style.dash.solid()&&ink.style.wavyAmplitude==0){
                Vec2 start=ink.points[0],span=ink.points[1]-start;
                int count=1+int(24*std::abs(fadeAt(start)-fadeAt(start+span)));
                for(int i=0;i<count;++i){
                    auto piece=ink;piece.points={start+span*(double(i)/count),start+span*(double(i+1)/count)};
                    tint(piece.style.stroke,fadeAt(start+span*((i+.5)/count)));
                    piece.bounds=render::geom::computeBounds(piece,.6);ps.push_back(std::move(piece));
                }
            }else{
                double fade=fadeAt((ink.bounds.min+ink.bounds.max)*.5);
                tint(ink.style.stroke,fade);tint(ink.style.fill,fade);ps.push_back(std::move(ink));
            }
        }
    }
    stamp(2);
    const double tBondStage=traceNow()-tScene0;
    // T09 emits real font contours including rich runs (the GL backend has no injected font API).
    text::LayoutOptions lo;
    for(const auto& a:doc.atoms().records())if(a.isAlive()&&wanted(ObjectKind::Atom,a.id)){
        auto label=static_cast<const Document&>(doc).extensions(ObjectRef(ObjectKind::Atom,a.id)).findValue("studio.atom.number");if(!label)continue;
        render::Primitive p;p.kind=render::PrimKind::Text;p.source=ObjectRef(ObjectKind::Atom,a.id);p.layer=render::LayerId(100);p.z=20;p.text=*label;p.textSize=8;p.fontName="Arial";p.points={a.position+Vec2(4,12)};p.style.fill=render::Paint(0x555555FF,true);p.style.stroke.enabled=false;ps.push_back(p);
    }
    stamp(3);
    std::set<ObjectId> squareBrackets;
    if(!partial)for(const auto& group:doc.groups().records()){
        if(!group.isAlive()||group.label!="Repeat unit")continue;
        int atoms=0;
        for(auto ref:group.members)if(ref.kind==ObjectKind::Atom)++atoms;
        if(atoms<2&&group.members.size()>=3&&doc.plainText(group.members[group.members.size()-3].id)=="(")continue;
        for(auto ref:group.members)if(ref.kind==ObjectKind::Text&&ref!=group.members.back())
            squareBrackets.insert(ref.id);
    }
    if(!partial)for(const auto& t:doc.texts().records())if(t.isAlive()){
        lo=text::LayoutOptions();lo.triangulateGlyphs=false;lo.defaultSize=t.size?t.size:doc.defaultTextSize();lo.defaultFont=t.format.fontName.empty()?doc.defaultFont():t.format.fontName;lo.defaultFlags=t.format.flags;lo.align=core::TextAlign(t.format.align>3?0:t.format.align);
        auto width=static_cast<const Document&>(doc).extensions(ObjectRef(ObjectKind::Text,t.id)).findValue("studio.text.width");if(width)lo.widthLimit=std::atof(width->c_str());
        auto lineHeight=static_cast<const Document&>(doc).extensions(ObjectRef(ObjectKind::Text,t.id)).findValue("studio.text.LineHeight");if(lineHeight&&std::atof(lineHeight->c_str())>1&&std::atof(lineHeight->c_str())<65535){lo.spacing=text::LineSpacing::Fixed;lo.fixedLineHeight=std::atof(lineHeight->c_str());}
        std::string key;
        auto string=[&](const std::string& value){size_t n=value.size();captionKeyScalar(key,n);key.append(value);};
        captionKeyScalar(key,t.position.x);captionKeyScalar(key,t.position.y);captionKeyScalar(key,t.format.align);captionKeyScalar(key,t.format.colorRGBA);
        captionKeyScalar(key,lo.defaultSize);string(lo.defaultFont);captionKeyScalar(key,lo.defaultFlags);captionKeyScalar(key,lo.widthLimit);captionKeyScalar(key,lo.spacing);captionKeyScalar(key,lo.fixedLineHeight);
        const auto& runs=doc.runs(t.id);captionKeyScalar(key,runs.size());
        for(const auto& run:runs){string(run.utf8);string(run.fontName);captionKeyScalar(key,run.size);captionKeyScalar(key,run.flags);}
        auto colors=colorsFor(ObjectRef(ObjectKind::Text,t.id));captionKeyScalar(key,colors.size());for(auto color:colors)captionKeyScalar(key,color);
        for(const auto& ink:elementpalette::settings().colors){captionKeyScalar(key,ink.first);captionKeyScalar(key,ink.second);}
        auto overrideInk=static_cast<const Document&>(doc).extensions(ObjectRef(ObjectKind::Text,t.id)).findValue("studio.color.override");
        string(overrideInk?*overrideInk:"");
        // Retain editable caption identities, including legacy '(' and ')'.
        // Draw the three segments at the same weight as the adjoining bonds.
        if(squareBrackets.count(t.id)&&runs.size()==1&&
           (runs.front().utf8=="("||runs.front().utf8==")"||runs.front().utf8=="["||runs.front().utf8=="]")){
            const bool opening=runs.front().utf8=="("||runs.front().utf8=="[";
            const double h=runs.front().size>0?runs.front().size:lo.defaultSize;
            Vec2 waist=t.position+Vec2(h*(opening?.065:.265),-h*.27);
            render::Primitive bracket;
            bracket.source=ObjectRef(ObjectKind::Text,t.id);bracket.layer=render::LayerId(100);bracket.z=10;
            bracket.kind=render::PrimKind::Polyline;bracket.style.fill.enabled=false;
            uint32_t ink=t.format.colorRGBA;
            if(!colors.empty()&&(colors.front()&255))ink=colors.front();
            if(overrideInk)ink=uint32_t(std::strtoull(overrideInk->c_str(),nullptr,10));
            bracket.style.stroke=render::Paint((ink&255)?ink:0x000000FFu,true);
            bracket.style.strokeWidth=doc.defaultLineWidth();
            const Vec2 arm((opening?1.:-1.)*.15*h,0),half(0,.47*h);
            bracket.points={waist-half+arm,waist-half,waist+half,waist+half+arm};
            bracket.bounds=render::geom::computeBounds(bracket,bracket.style.strokeWidth);
            ps.push_back(std::move(bracket));continue;
        }
        auto& cached=captions.entries[t.id];
        if(cached.key==key){ps.insert(ps.end(),cached.primitives.begin(),cached.primitives.end());continue;}
        text::RichLayout measured;checked(text::layoutRichText(doc.runs(t.id),Vec2(),lo,&glyphs,&measured));Vec2 baseline=t.position;baseline.y-=measured.metrics.firstBaseline;if(t.format.align==1)baseline.x-=measured.metrics.width*.5;else if(t.format.align==2)baseline.x-=measured.metrics.width;
        text::RichLayout layout=std::move(measured);layout.anchor=baseline;
        if(!layout.metrics.inkBox.empty()){layout.metrics.inkBox.min=layout.metrics.inkBox.min+baseline;layout.metrics.inkBox.max=layout.metrics.inkBox.max+baseline;}
        uint32_t color=t.format.colorRGBA;if((color&255)==0)color=0x000000FF;
        if(overrideInk){color=uint32_t(std::strtoull(overrideInk->c_str(),nullptr,10));colors.clear();}
        size_t start=ps.size();appendRich(layout,ObjectRef(ObjectKind::Text,t.id),color,100,10,&ps,&colors,true);
        // A caption with a fixed wrap width is a TEXT BOX: the whole frame,
        // including the empty part, is the object. An invisible rectangle carries
        // that frame into picking, marquee selection and the selection overlay
        // without adding a border to the drawing itself.
        if(lo.widthLimit>0.0&&!layout.metrics.inkBox.empty()){
            const Box& ink=layout.metrics.inkBox;
            const double left=t.position.x-(t.format.align==1?lo.widthLimit*.5:t.format.align==2?lo.widthLimit:0.0);
            const double inset=std::max(1.0,lo.defaultSize*0.12);
            render::Primitive frame;frame.kind=render::PrimKind::Rect;frame.source=ObjectRef(ObjectKind::Text,t.id);
            frame.layer=render::LayerId(100);frame.z=0;
            frame.points={Vec2(left,ink.min.y-inset),Vec2(left+lo.widthLimit,ink.max.y+inset)};
            frame.style.fill.enabled=false;frame.style.stroke.enabled=false;
            frame.bounds=render::geom::computeBounds(frame,0.0);
            ps.push_back(frame);
        }
        for(size_t j=start;j<ps.size();++j)ps[j].source=ObjectRef(ObjectKind::Text,t.id);
        cached.key=std::move(key);cached.primitives.assign(ps.begin()+start,ps.end());
    }
    // A single preserved object without recognised render parameters must not
    // blank the whole page. Unrenderable objects are skipped and counted; every
    // other object still draws.
    size_t skipped=0;
    for(const auto& a:doc.arrows().records())if(a.isAlive()&&wanted(ObjectKind::Arrow,a.id)){
        ObjectRef r(ObjectKind::Arrow,a.id);if(cdgraphics::append(doc,r,a.geometry[0],&ps))continue;const auto& ex=static_cast<const Document&>(doc).extensions(r);
        if(ex.find("gfx.shape.params.1")){Error e=graphics::appendShapePrimitivesFor(doc,a.id,100,10,&ps);if(!e.ok())++skipped;}
        else if(ex.find("so.push.params.1")){symbols::PushParams p;bool ok=false;checked(symbols::readPush(doc,a.id,&p,&ok));if(!ok){++skipped;continue;}Error e=symbols::appendPushPrimitives(p,.6,r,100,&ps);if(!e.ok())++skipped;}
        else {arrows::ArrowParams p;bool ok=false;checked(arrows::readArrow(doc,a.id,&p,&ok));if(!ok){++skipped;continue;}Error e=arrows::appendArrow(p,doc.defaultLineWidth(),arrows::Tessellation(),r,100,&ps);if(!e.ok())++skipped;}
    }
    for(const auto& p:doc.paths().records())if(p.isAlive()&&wanted(ObjectKind::Path,p.id)){
        if(cdgraphics::append(doc,ObjectRef(ObjectKind::Path,p.id),p.points.empty()?Vec2():p.points[0],&ps))continue;
        std::vector<Vec2> pts;std::vector<uint8_t> kinds;bool closed=false,ok=false;arrows::CurveStyleSpec style;
        checked(arrows::readCurve(doc,p.id,&pts,&kinds,&closed,&style,&ok));
        ObjectRef ref(ObjectKind::Path,p.id);
        if(!ok){
            // Imported ChemDraw paths (group borders, lines, arcs) carry their
            // geometry directly on the PathRecord and have no arrows-curves
            // extension bag. Draw that geometry instead of refusing the ENTIRE
            // document: one preserved path used to blank every other object.
            if(p.points.size()<2)continue;
            render::Primitive q;q.kind=p.closed?render::PrimKind::Polygon:render::PrimKind::Polyline;
            q.points=p.points;
            if(std::find(kinds.begin(),kinds.end(),1)!=kinds.end()){
                arrows::CurveGeometry geometry;
                const auto* plain=arrows::curveStyleByCommand("curveStyle_Plain");
                // A path with an explicit closing knot already contains its closing
                // segment. Preserve all lobes for polygon fill instead of taking
                // just the first contour after a self-intersection split.
                bool implicitClose=closed&&!(pts.size()>2&&pts.front().x==pts.back().x&&pts.front().y==pts.back().y);
                if(plain && arrows::buildCurveGeometry(pts,kinds,implicitClose,*plain,doc.defaultLineWidth(),arrows::Tessellation(),&geometry).ok()
                   && !geometry.contours.empty())q.points=geometry.contours.front();
            }
            q.source=ref;q.layer=render::LayerId(100);q.z=p.closed&&p.fillEnabled?5:10;
            q.style=render::styleFromLineStyle(p.style,doc.defaultLineWidth());
            q.style.fill.enabled=p.closed&&p.fillEnabled!=0;
            if(q.style.fill.enabled)q.style.fill=render::Paint(p.fillRGBA,true);
            const auto& bag=static_cast<const Document&>(doc).extensions(ref);
            if(q.style.fill.enabled&&bag.findValue("studio.brush.fillOnly"))q.style.stroke.enabled=false;
            if(bag.findValue("studio.z"))q.z=5;
            if(auto ring=bag.findValue("studio.ring")){
                if(!p.fillEnabled||!ringarea::polygon(doc,ringarea::parse(*ring),q.points))continue;
                q.layer=render::LayerId(90);q.z=0;q.style.stroke.enabled=false;
            }
            ps.push_back(q);
            continue;
        }
        checked(arrows::appendCurve(pts,kinds,closed,style,doc.defaultLineWidth(),arrows::Tessellation(),ref,100,&ps));
    }
    for(const auto& a:doc.brackets().records())if(a.isAlive()&&wanted(ObjectKind::Bracket,a.id)){if(cdgraphics::append(doc,ObjectRef(ObjectKind::Bracket,a.id),a.geometry[0],&ps))continue;Error e=graphics::appendBracketPrimitivesFor(doc,a.id,100,10,10,&ps);if(!e.ok())++skipped;}
    if(!partial)for(const auto& a:doc.orbitals().records())if(a.isAlive()){
        if(cdgraphics::append(doc,ObjectRef(ObjectKind::Orbital,a.id),a.geometry[0],&ps))continue;
        symbols::OrbitalParams p;bool ok=false;checked(symbols::readOrbital(doc,a.id,&p,&ok));if(!ok){++skipped;continue;}
        Error e=symbols::appendOrbital(p,.6,symbols::Tessellation(),ObjectRef(ObjectKind::Orbital,a.id),100,&ps);if(!e.ok())++skipped;
    }
    if(!partial)for(const auto& a:doc.symbols().records())if(a.isAlive()){
        ObjectRef r(ObjectKind::Symbol,a.id);
        if(cdgraphics::append(doc,r,a.geometry[0],&ps))continue;
        if(experimental::isFigureObject(doc,r)){Error e=experimental::appendFigurePrimitivesFor(doc,a.id,100,10,0,lo,&ps);if(!e.ok())++skipped;}
        else if(static_cast<const Document&>(doc).extensions(r).find("so.push.params.1")){
            symbols::PushParams p;bool ok=false;checked(symbols::readPush(doc,a.id,&p,&ok));if(!ok){++skipped;continue;}
            Error e=symbols::appendPushPrimitives(p,.6,r,100,&ps);if(!e.ok())++skipped;
        } else {symbols::SymbolParams p;bool ok=false;checked(symbols::readSymbol(doc,a.id,&p,&ok));if(!ok){++skipped;continue;}
            Error e=symbols::appendSymbol(p,.6,symbols::Tessellation(),r,100,&ps);if(!e.ok())++skipped;}
    }
    if(!partial)for(const auto& a:doc.tables().records())if(a.isAlive()){Error e=graphics::appendTablePrimitivesFor(doc,a.id,100,10,&ps);if(!e.ok())++skipped;}
    stamp(4);
    const double tOtherStage=traceNow()-tScene0;
    for(size_t i=0;i<ps.size();++i){auto& p=ps[i];const auto& bag=static_cast<const Document&>(doc).extensions(p.source);auto visible=bag.findValue("studio.visible"),tv=bag.findValue("studio.text.Visible");if((visible&&*visible=="no")||(tv&&*tv=="no"))continue;p.bounds=render::geom::computeBounds(p,.6);scene.add(p);sceneOrder.push_back(psOrder[i]);}
    if(!partial)for(const auto& a:doc.bioShapes().records())if(a.isAlive()){Error e=biodraw::appendBioPrimitivesFor(doc,a.id,&scene);if(!e.ok())++skipped;}
    while(sceneOrder.size()<scene.size())sceneOrder.push_back((uint64_t(5)<<56)|sceneOrder.size());
    // All remaining Text primitives (element labels and table labels) also use T09.
    render::Scene resolved;
    for(size_t i=0;i<scene.size();++i){const auto& p=scene.primitives()[i];
        if(p.kind!=render::PrimKind::Text){resolved.add(p);resolvedOrder.push_back(sceneOrder[i]);continue;}
        text::RichLayout l;text::LayoutOptions opt;opt.triangulateGlyphs=false;opt.defaultSize=p.textSize>0?p.textSize:10;
        opt.defaultFont=p.fontName;
        checked(text::layoutPlainText(p.text,p.points.empty()?Vec2():p.points[0],opt,&glyphs,&l));
        std::vector<render::Primitive> v;appendRich(l,p.source,p.style.fill.enabled?p.style.fill.rgba:p.style.stroke.rgba,p.layer.value,p.z,&v);
        for(auto& q:v){q.source=p.source;q.bounds=render::geom::computeBounds(q,.6);resolved.add(q);resolvedOrder.push_back(sceneOrder[i]);}
    }
    auto camera=advanced::readCamera(doc);
    for(auto& p:resolved.mutablePrimitives()){
        const bool shapeFill=p.source.kind==ObjectKind::Arrow && p.style.fill.enabled &&
            static_cast<const Document&>(doc).extensions(p.source).find("gfx.shape.params.1");
        if(p.source.kind==ObjectKind::Arrow){auto c=static_cast<const Document&>(doc).extensions(p.source).findValue("studio.color");if(c){uint32_t rgba=uint32_t(std::strtoull(c->c_str(),0,10));p.style.stroke.rgba=rgba;if(!shapeFill)p.style.fill.rgba=rgba;}}
        // Bond generation already applied the explicit ink before depth shading.
        // Replaying it here would flatten every shaded segment to the base color.
        const bool labelInk=(p.source.kind==ObjectKind::Atom&&p.z==kAtomLabelZ)||(p.source.kind==ObjectKind::Text&&p.z==10);
        if(p.source.kind!=ObjectKind::Bond&&(!labelInk||elementpalette::settings().colors.empty()))if(auto color=static_cast<const Document&>(doc).extensions(p.source).findValue("studio.color.override")){uint32_t value=uint32_t(std::strtoull(color->c_str(),0,10));p.style.stroke.rgba=value;if(!shapeFill&&p.source.kind!=ObjectKind::Path&&(p.source.kind!=ObjectKind::Symbol||(!experimental::isFigureObject(doc,p.source)&&p.style.fill.rgba!=0xFFFFFFFFu)))p.style.fill.rgba=value;}
        if(p.source.kind!=ObjectKind::Bond)if(auto width=static_cast<const Document&>(doc).extensions(p.source).findValue("studio.graphics.width")){double value=std::atof(width->c_str());if(value>0){p.style.strokeWidth=value;p.bounds=render::geom::computeBounds(p,value);}}
        auto z=static_cast<const Document&>(doc).extensions(p.source).findValue("studio.z");if(z)p.z+=std::atoi(z->c_str());
        auto rotation=static_cast<const Document&>(doc).extensions(p.source).findValue("studio.text.RotationAngle");
        if(rotation&&(p.source.kind==ObjectKind::Text||p.source.kind==ObjectKind::Atom)){
            Vec2 origin=p.source.kind==ObjectKind::Text?doc.texts().get(p.source.id)->position:doc.atoms().get(p.source.id)->position;double angle=std::atof(rotation->c_str())/65536.*3.141592653589793/180.;
            auto rotate=[&](Vec2 v){v=v-origin;return origin+Vec2(v.x*cos(angle)-v.y*sin(angle),v.x*sin(angle)+v.y*cos(angle));};for(auto& v:p.points)v=rotate(v);for(auto& sub:p.subpaths)for(auto& v:sub.points)v=rotate(v);p.bounds=render::geom::computeBounds(p,.6);
        }
        if(camera.enabled){double depth=advanced::readObjectDepth(doc,p.source);for(auto& pt:p.points)pt=advanced::projectPoint(pt,depth,camera,camera.pivot);for(auto& sub:p.subpaths)for(auto& pt:sub.points)pt=advanced::projectPoint(pt,depth,camera,camera.pivot);p.bounds=render::geom::computeBounds(p,.6);}
    }
    // Batcher preserves scene order; it does not sort by layer or source Z.
    // Emit the painter's order here so shaded regions do not erase labels.
    const size_t retainedCount=ordered.size();
    for(size_t i=0;i<resolved.size();++i){
        auto& p=resolved.mutablePrimitives()[i];
        auto end=static_cast<const Document&>(doc).extensions(p.source).findValue("studio.gradient");
        // Equal opaque stops produce a solid fill. Keep the gradient metadata editable,
        // but skip clipping and tessellating 128 identical bands on every rebuild.
        const uint32_t endColor=end?uint32_t(std::strtoull(end->c_str(),nullptr,10)):0;
        const bool uniformOpaque=(p.style.fill.rgba&255)==255 && p.style.fill.rgba==endColor;
        if(end&&!uniformOpaque&&p.kind==render::PrimKind::Polygon&&p.style.fill.enabled&&p.points.size()>=3){
            // Clip overlapping opaque bands to the original contour. Stable painter
            // order keeps a single outline above the fill on every export backend.
            double lo=p.points[0].x,hi=lo;
            for(auto pt:p.points){lo=std::min(lo,pt.x);hi=std::max(hi,pt.x);}
            uint32_t from=p.style.fill.rgba,to=endColor;
            auto clip=[](const std::vector<Vec2>& poly,double x,bool right){
                std::vector<Vec2> out;if(poly.empty())return out;
                Vec2 a=poly.back();
                for(auto b:poly){
                    bool ia=right?a.x>=x:a.x<=x,ib=right?b.x>=x:b.x<=x;
                    if(ia!=ib)out.push_back(a+(b-a)*((x-a.x)/(b.x-a.x)));
                    if(ib)out.push_back(b);a=b;
                }return out;
            };
            for(int j=0;j<128&&hi>lo;++j){
                auto band=p;band.style.stroke.enabled=false;
                band.points=clip(clip(p.points,lo+(hi-lo)*j/128,true),lo+(hi-lo)*std::min(j+3,128)/128,false);
                if(band.points.size()<3)continue;
                uint32_t ink=255;
                for(int shift:{8,16,24})ink|=((((from>>shift)&255)*(127-j)+((to>>shift)&255)*j+63)/127)<<shift;
                band.style.fill.rgba=ink;band.bounds=render::geom::computeBounds(band,.6);
                ordered.emplace_back(resolvedOrder[i],std::move(band));
            }
            p.style.fill.enabled=false;
        }
        ordered.emplace_back(resolvedOrder[i],std::move(p));
    }
    auto painterLess=[](const std::pair<uint64_t,render::Primitive>& a,const std::pair<uint64_t,render::Primitive>& b){
        if(a.second.layer.value!=b.second.layer.value)return a.second.layer.value<b.second.layer.value;
        if(a.second.z!=b.second.z)return a.second.z<b.second.z;
        return a.first<b.first;
    };
    // Retained primitives are already in painter order. Sort only the newly
    // generated portion and merge stably so equal keys preserve the old order.
    if(partial){
        auto middle=ordered.begin()+retainedCount;
        std::stable_sort(middle,ordered.end(),painterLess);
        std::inplace_merge(ordered.begin(),middle,ordered.end(),painterLess);
    }else std::stable_sort(ordered.begin(),ordered.end(),painterLess);
    scene.clear();scene.reserve(ordered.size());orderCache.keys.clear();orderCache.keys.reserve(ordered.size());
    for(auto& item:ordered){orderCache.keys.push_back(item.first);scene.mutablePrimitives().push_back(std::move(item.second));}
    scene.touch();orderCache.owner=this;orderCache.document=doc.id();orderCache.generation=scene.generation();
    if(traceOn())std::fprintf(stderr,"[scene] partial=%d rings=%.1f labels=%.1f clip=%.1f atoms=%.1f bonds=%.1f other=%.1f rest=%.1f total=%.1f\n",partial?1:0,tRings,tAtomLabels,tLabels,tAtomStage,tBondStage,tOtherStage,traceNow()-tScene0-tOtherStage,traceNow()-tScene0);
    if(skipped)status="Partial display: "+std::to_string(skipped)+" object(s) have no renderable geometry";
    return Error();
}
void Session::refresh(bool rebuildGeometry){
    ++serial;++rebuilds;input.notifyDocumentChanged(serial);
    const double tBuild0=traceNow();
    if(rebuildGeometry){Error e=buildScene();if(!e.ok())status="Partial display: "+e.message;}
    const double tBuild=traceNow()-tBuild0;
    // T03 v10000 keys all same-kind primitives of one ObjectRef as ordinal 0.
    // Expanded business objects need distinct cache slots. Preserve original refs
    // in scene for editing, and use anonymous ordinal primitives for GPU submission.
    // Only lookups are used; the counter iteration order never affects the
    // generated cache keys. Avoid a tree lookup per primitive on large pages.
    const double tKeys0=traceNow();
    std::unordered_map<uint64_t,uint32_t> cacheCounts;
    cacheCounts.reserve(scene.size());
    const auto* localUpdate=local_scene::pending();
    const bool reuseVersions=localUpdate&&localUpdate->owner==this&&local_scene::orderCache(*this).matches(*this);
    for(auto& p:scene.mutablePrimitives()){
        // Partial rebuilds preserve untouched primitives verbatim, including
        // their content hash. New or changed objects are always rehashed.
        if(!reuseVersions||localUpdate->contains(p.source)||!p.version)p.version=versionOf(p,doc.id());
        if(!p.source.valid()){p.cacheKey=0;continue;}
        uint64_t base=(uint64_t(p.source.kind)<<32)^p.source.id;
        uint32_t sub=cacheCounts[base]++;
        p.cacheKey=(base*0x9E3779B97F4A7C15ull)^(uint64_t(sub)+1);
    }
    const double tKeys=traceNow()-tKeys0;
    const double tGpu0=traceNow();
    // Rebuild the submission scene in place. Keeping the vector's elements alive
    // lets the copy p reuse each primitive's point/subpath capacity, which avoids
    // ~90k allocations per edit on a large document.
    {
        auto& dst=gpuScene.mutablePrimitives();
        dst.resize(scene.size()+2);
        auto paper=studioio::Page::get(doc);
        auto backdrop=[&](size_t at,Vec2 a,Vec2 z,uint32_t color,int order){render::Primitive p;p.kind=render::PrimKind::Rect;p.layer=render::LayerId(0);p.z=order;p.points={a,z};p.bounds=Box(a,z);p.style.fill=render::Paint(color,true);p.style.stroke.enabled=false;p.version=versionOf(p,doc.id());dst[at]=std::move(p);};
        backdrop(0,Vec2(-1e6,-1e6),Vec2(1e6,1e6),whiteCanvas?0xFFFFFFFFu:0xEEF0F2FFu,0);
        backdrop(1,Vec2(paper.x,paper.y),Vec2(paper.x+paper.width*paper.across,paper.y+paper.height*paper.down),0xFFFFFFFF,1);
        for(size_t i=0;i<scene.size();++i){dst[i+2]=scene.primitives()[i];dst[i+2].source=ObjectRef();}
        gpuScene.touch();
    }
    const double tGpu=traceNow()-tGpu0;
    const double tSpatial0=traceNow();
    std::vector<spatial::Box> ob,cb;objectRefs.clear();candidates.clear();
    std::unordered_map<ObjectId,Box> labelBounds;
    for(const auto& p:scene.primitives())if(p.source.valid()&&!p.bounds.empty()){
        ob.push_back(sb(p.bounds));objectRefs.push_back(p.source);
        // Only the atom label is a bond hotspot. Its annotations and electron
        // markers have separate draw orders in the atom's scene geometry.
        if(p.source.kind==ObjectKind::Atom&&p.layer.value==100&&p.z==kAtomLabelZ){
            auto label=labelBounds.emplace(p.source.id,p.bounds);
            if(!label.second){label.first->second.add(p.bounds.min);label.first->second.add(p.bounds.max);}
        }
    }
    for(const auto& a:doc.atoms().records())if(a.isAlive()){
        auto r=ObjectRef(ObjectKind::Atom,a.id);Box b(a.position,a.position);ob.push_back(sb(b));objectRefs.push_back(r);
        interaction::SnapCandidate candidate(r,a.position);
        const auto label=labelBounds.find(a.id);
        if(label!=labelBounds.end()){
            candidate.hasHitBox=true;candidate.hitBox=label->second;
            b.add(candidate.hitBox.min);b.add(candidate.hitBox.max);
        }
        candidates.push_back(candidate);cb.push_back(sb(b));
    }
    for(const auto& b:doc.bonds().records())if(b.isAlive()){
        auto a=doc.atoms().alive(b.beginAtom),z=doc.atoms().alive(b.endAtom);if(!a||!z)continue;
        Vec2 p=(a->position+z->position)*.5; candidates.push_back(interaction::SnapCandidate(ObjectRef(ObjectKind::Bond,b.id),p,interaction::CandidateKind::Bond));cb.push_back(sb(box(a->position,z->position)));
    }
    const double tOb=traceNow();objectIndex.build(ob);const double tOa=traceNow();candidateIndex.build(cb);const double tCa=traceNow();
    if(traceOn())std::fprintf(stderr,"[spatial] loop=%.1f object=%.1f candidate=%.1f\n",tOb-tSpatial0,tOa-tOb,tCa-tOa);
    if(traceOn())std::fprintf(stderr,"[refresh] build=%.1f keys=%.1f gpu=%.1f total=%.1f prims=%zu\n",tBuild,tKeys,tGpu,traceNow()-tBuild0,scene.size());
}
ObjectId Session::nearestAtom(const Vec2& p,double rad) const{
    double r=view().deviceRadiusToDocument(rad),best=r;ObjectId id=kInvalidObjectId;
    for(size_t k:candidateIndex.query(sb(Box(p-Vec2(r,r),p+Vec2(r,r))))){const auto& c=candidates[k];
        if(c.ref.kind!=ObjectKind::Atom)continue;
        const double distance=c.hitDistance(p);
        if(distance<best||(distance==best&&(id==kInvalidObjectId||
           dist(p,c.point)<dist(p,doc.atoms().alive(id)->position)))){best=distance;id=c.ref.id;}
    }
    return id;
}
ObjectId Session::nearestBond(const Vec2& p,double rad) const{
    double r=view().deviceRadiusToDocument(rad),best=r;ObjectId id=kInvalidObjectId;
    for(ObjectRef ref:objectsInBox(Box(p-Vec2(r,r),p+Vec2(r,r))))if(ref.kind==ObjectKind::Bond){
        const auto* b=doc.bonds().alive(ref.id);if(!b)continue;
        double d=lineDist(p,doc.atoms().get(b->beginAtom)->position,doc.atoms().get(b->endAtom)->position);
        if(d<=best){best=d;id=ref.id;}}
    return id;
}
// Test actual paths after the bounds check. A box in the empty corner of a
// diagonal line, or inside a hollow shape, must not count as a crossing.
static bool crossesMarquee(const render::Primitive& p,const Box& region){
    if(!render::geom::boxOverlaps(p.bounds,region))return false;
    const double half=p.style.stroke.enabled?std::max(0.,double(p.style.strokeWidth)*.5):0.;
    const Vec2 padding(half,half);
    const Box clip(region.min-padding,region.max+padding);
    bool filled=false;
    auto touches=[&](const std::vector<Vec2>& path,bool closed){
        if(path.empty())return false;
        for(size_t i=1;i<path.size();++i)
            if(render::geom::segmentIntersectsBox(path[i-1],path[i],clip))return true;
        if(closed&&render::geom::segmentIntersectsBox(path.back(),path.front(),clip))return true;
        if(p.style.fill.enabled&&selection::polygonContainsPoint(path,region.min))filled=!filled;
        return false;
    };
    if(!p.subpaths.empty()){
        for(const auto& sub:p.subpaths)if(touches(sub.points,sub.closed))return true;
        return filled;
    }
    std::vector<Vec2> path;bool closed=false;
    if(!render::geom::flattenPath(p,render::geom::FlattenOptions(),&path,&closed))
        return true; // Non-path objects use their measured visual extent.
    return touches(path,closed)||filled;
}

static bool arrowGeometryCrossesMarquee(const arrows::ArrowGeometry& g,const Box& region){
    if(!g.valid)return false;
    const double strokeW=g.strokeWidth>0.?g.strokeWidth:0.6;
    const double half=strokeW*.5;
    const Box strokeClip(region.min-Vec2(half,half),region.max+Vec2(half,half));
    for(const auto& shaft:g.shafts){
        for(size_t i=1;i<shaft.size();++i)
            if(render::geom::segmentIntersectsBox(shaft[i-1],shaft[i],strokeClip))return true;
    }
    for(const auto& head:g.heads){
        if(head.outline.size()>=3){
            const bool filled=head.filled&&!g.hollow;
            const Box& headClip=filled?region:strokeClip;
            for(size_t i=1;i<head.outline.size();++i)
                if(render::geom::segmentIntersectsBox(head.outline[i-1],head.outline[i],headClip))return true;
            if(render::geom::segmentIntersectsBox(head.outline.back(),head.outline.front(),headClip))return true;
            if(filled&&selection::polygonContainsPoint(head.outline,region.min))return true;
        }
        for(size_t k=0;k+1<head.strokes.size();k+=2)
            if(render::geom::segmentIntersectsBox(head.strokes[k],head.strokes[k+1],strokeClip))return true;
    }
    return false;
}

// Keep explicit groups intact. Only crossing selection expands to a whole
// molecule. A window can enclose a fragment of a larger structure.
// Build connectivity only on release, never in the pointer-move preview.
static std::vector<ObjectRef> cadSelection(const Session& s,const Box& region,bool crossing){
    std::map<ObjectRef,std::vector<ObjectRef>> links;
    auto link=[&](ObjectRef a,ObjectRef b){links[a].push_back(b);links[b].push_back(a);};
    std::set<ObjectRef> decisive;
    for(const auto& bond:s.doc.bonds().records())if(bond.isAlive()){
        ObjectRef edge(ObjectKind::Bond,bond.id);
        if(crossing){
            link(edge,ObjectRef(ObjectKind::Atom,bond.beginAtom));
            link(edge,ObjectRef(ObjectKind::Atom,bond.endAtom));
        }else{
            // Label clipping can put the visible stroke inside the window
            // while one of the two atoms is still outside it.
            const auto* a=s.doc.atoms().alive(bond.beginAtom);
            const auto* b=s.doc.atoms().alive(bond.endAtom);
            if(!a||!b||!region.contains(a->position)||!region.contains(b->position))
                decisive.insert(edge);
        }
    }
    for(const auto& group:s.doc.groups().records())if(group.isAlive())
        for(auto member:group.members)link(ObjectRef(ObjectKind::Group,group.id),member);
    // For window selection a single outside primitive disqualifies the component.
    // For crossing selection a single touched primitive qualifies it.
    for(const auto& atom:s.doc.atoms().records())if(atom.isAlive()&&region.contains(atom.position)==crossing)
        decisive.insert(ObjectRef(ObjectKind::Atom,atom.id));
    for(const auto& item:s.scene.primitives()){
        if(!item.source.valid()||item.bounds.empty())continue;
        if(crossing?crossesMarquee(item,region):
           (!region.contains(item.bounds.min)||!region.contains(item.bounds.max)))
            decisive.insert(item.source);
    }
    std::vector<ObjectRef> candidates=s.objectsInBox(region);
    if(crossing){
        const auto& docRef=static_cast<const Document&>(s.doc);
        auto checkPush=[&](ObjectRef ref){
            if(decisive.count(ref))return;
            if(!docRef.extensions(ref).find("so.push.params.1"))return;
            symbols::PushParams push;bool ok=false;
            if(!symbols::readPush(s.doc,ref.id,&push,&ok).ok()||!ok)return;
            arrows::ArrowGeometry g;
            if(arrows::buildArrowGeometry(symbols::pushToArrowParams(push,s.doc.defaultLineWidth()),s.doc.defaultLineWidth(),arrows::Tessellation(),&g).ok()&&
               arrowGeometryCrossesMarquee(g,region)){
                decisive.insert(ref);candidates.push_back(ref);
            }
        };
        for(const auto& arrow:s.doc.arrows().records())if(arrow.isAlive()){
            ObjectRef ref(ObjectKind::Arrow,arrow.id);
            if(decisive.count(ref))continue;
            const auto& ex=docRef.extensions(ref);
            if(ex.find("so.push.params.1")){checkPush(ref);continue;}
            if(ex.find("gfx.shape.params.1"))continue;
            arrows::ArrowParams params;bool ok=false;
            if(!arrows::readArrow(s.doc,arrow.id,&params,&ok).ok()||!ok)continue;
            if(!arrows::isMechanismArrow(params)||params.virtualBond)continue;
            arrows::ArrowGeometry g;
            if(arrows::buildArrowGeometry(params,s.doc.defaultLineWidth(),arrows::Tessellation(),&g).ok()&&
               arrowGeometryCrossesMarquee(g,region)){
                decisive.insert(ref);candidates.push_back(ref);
            }
        }
        for(const auto& sym:s.doc.symbols().records())if(sym.isAlive())
            checkPush(ObjectRef(ObjectKind::Symbol,sym.id));
    }
    std::set<ObjectRef> visited;
    std::vector<ObjectRef> chosen;
    for(auto ref:candidates){
        if(!visited.insert(ref).second)continue;
        std::vector<ObjectRef> component{ref};
        bool hit=false;
        for(size_t i=0;i<component.size();++i){
            hit=hit||decisive.count(component[i]);
            auto found=links.find(component[i]);
            if(found!=links.end())for(auto next:found->second)
                if(visited.insert(next).second)component.push_back(next);
        }
        if(hit==crossing)chosen.insert(chosen.end(),component.begin(),component.end());
    }
    return s.topLevelSelection(chosen);
}
std::vector<ObjectRef> Session::objectsInBox(const Box& b) const {std::set<ObjectRef> refs;for(size_t k:objectIndex.query(sb(b)))refs.insert(objectRefs[k]);return std::vector<ObjectRef>(refs.begin(),refs.end());}
std::vector<ObjectRef> Session::objectsInPolygon(const std::vector<Vec2>& pts) const {
    if(pts.empty()){return {};} Box b(pts[0],pts[0]);for(auto p:pts)b.add(p);auto refs=objectsInBox(b);std::vector<ObjectRef> out;
    // Each non-atom uses the centre of its first primitive, in painter order.
    // Resolve all requested centres in one pass instead of rescanning the
    // entire scene for every candidate in a large lasso.
    std::set<ObjectRef> pending;
    std::map<ObjectRef,Vec2> centers;
    for(auto r:refs)if(r.kind!=ObjectKind::Atom)pending.insert(r);
    if(!pending.empty())for(const auto& p:scene.primitives()){
        auto it=pending.find(p.source);if(it==pending.end())continue;
        centers.emplace(p.source,(p.bounds.min+p.bounds.max)*.5);pending.erase(it);
        if(pending.empty())break;
    }
    for(auto r:refs){Vec2 center;
        if(r.kind==ObjectKind::Atom)center=doc.atoms().get(r.id)->position;
        else {auto it=centers.find(r);if(it==centers.end())continue;center=it->second;}
        if(selection::polygonContainsPoint(pts,center))out.push_back(r);
    }return out;
}
// Keep a selectable middle on short bonds even where the two atom radii overlap.
static double endpointZone(double span,double radius,double pixel){
    // Reserve five device pixels for the bond body when zoomed out, up to half its length.
    const double middle=std::min(5*pixel,.5*span);
    return std::min(radius,std::min(.38*span,.5*(span-middle)));
}
void Session::query(const Box& b,std::vector<interaction::SnapCandidate>* out,interaction::QueryStats* qs){
    spatial::QueryStats s;Vec2 p=(b.min+b.max)*.5;
    auto nearby=candidateIndex.query(sb(b),&s);
    const double atomRadius=view().deviceRadiusToDocument(input.profile().atomHoverRadiusDevice());
    const double pixel=view().deviceRadiusToDocument(1);
    double nearestAtomDistance=std::numeric_limits<double>::infinity();
    for(size_t k:nearby)if(candidates[k].ref.kind==ObjectKind::Atom)
        nearestAtomDistance=std::min(nearestAtomDistance,candidates[k].hitDistance(p));
    for(size_t k:nearby){auto c=candidates[k];
        if(c.ref.kind==ObjectKind::Bond){auto bond=doc.bonds().alive(c.ref.id);if(!bond)continue;
            Vec2 a=doc.atoms().get(bond->beginAtom)->position,z=doc.atoms().get(bond->endAtom)->position,v=z-a;
            double n=v.x*v.x+v.y*v.y,t=n?((p.x-a.x)*v.x+(p.y-a.y)*v.y)/n:0;
            c.point=a+v*std::max(0.0,std::min(1.0,t));
            // Keep the middle of short on-screen bonds reachable even when both
            // endpoint radii overlap. A visible atom label directly under the pointer wins.
            if(nearestAtomDistance<=atomRadius){
                const double span=std::sqrt(n);
                if(n==0||std::min(t,1-t)*span<=endpointZone(span,atomRadius,pixel)||
                   length(p-c.point)+pixel>=nearestAtomDistance)continue;
            }
        }
        out->push_back(c);
    }if(qs){qs->nodesVisited+=s.visited_nodes;qs->candidatesTested+=s.tested_boxes;}
}
ObjectRef Session::topLevelRef(const ObjectRef& ref) const {
    if(!ref.valid())return ref;
    ObjectRef cursor=ref;std::set<ObjectId> visited;
    for(int depth=0;depth<128;++depth){
        ObjectId owner=kInvalidObjectId;
        for(const auto& group:doc.groups().records()){
            if(!group.isAlive())continue;
            if(std::find(group.members.begin(),group.members.end(),cursor)!=group.members.end()){owner=group.id;break;}
        }
        if(owner==kInvalidObjectId)break;
        if(!visited.insert(owner).second)break;
        cursor=ObjectRef(ObjectKind::Group,owner);
    }
    return cursor;
}
std::vector<ObjectRef> Session::topLevelSelection(const std::vector<ObjectRef>& refs) const {
    std::vector<ObjectRef> out;std::set<ObjectRef> seen;
    for(const auto& ref:refs){auto top=topLevelRef(ref);if(top.valid()&&seen.insert(top).second)out.push_back(top);}
    return out;
}
ObjectRef Session::pick(Vec2 p) const {
    const auto& tool=entries[activeIndex];
    const bool selecting=tool.owner=="T05"&&tool.command.find("Eraser")==std::string::npos;
    const double radius=selecting?input.profile().atomHoverRadiusDevice():9.;
    auto a=nearestAtom(p,radius);
    if(a!=kInvalidObjectId){
        if(selecting){
            // A short bond's middle can be inside both endpoint hit radii
            // at normal zoom. Give the middle of its ink to the bond.
            const auto* edge=doc.bonds().alive(nearestBond(p,1.5));
            if(edge&&(edge->beginAtom==a||edge->endAtom==a)){
                const auto start=doc.atoms().alive(edge->beginAtom)->position;
                const auto axis=doc.atoms().alive(edge->endAtom)->position-start;
                const double span=length(axis);
                if(span>1e-8){
                    const double along=dot(p-start,axis)/span;
                    const double endGuard=endpointZone(span,view().deviceRadiusToDocument(radius),view().deviceRadiusToDocument(1));
                    if(along>endGuard&&span-along>endGuard)
                        return topLevelRef(ObjectRef(ObjectKind::Bond,edge->id));
                }
            }
        }
        return topLevelRef(ObjectRef(ObjectKind::Atom,a));
    }
    auto b=nearestBond(p,6);if(b!=kInvalidObjectId)return topLevelRef(ObjectRef(ObjectKind::Bond,b));
    double r=view().deviceRadiusToDocument(6);auto refs=objectsInBox(Box(p-Vec2(r,r),p+Vec2(r,r)));
    // Atom/bond bounds are only a broad-phase box. A diagonal bond's empty
    // rectangle must not become a hit after the precise distance test failed.
    refs.erase(std::remove_if(refs.begin(),refs.end(),[](ObjectRef r){return r.kind==ObjectKind::Atom||r.kind==ObjectKind::Bond;}),refs.end());
    if(directionalMarquee()&&!refs.empty()){
        // Empty space inside a hollow outline is also a valid drag origin.
        const Box probe(p-Vec2(r,r),p+Vec2(r,r));
        for(auto it=refs.rbegin();it!=refs.rend();++it){
            if(it->kind!=ObjectKind::Path&&it->kind!=ObjectKind::Arrow)return topLevelRef(*it);
            for(const auto& primitive:scene.primitives())
                if(primitive.source==*it&&crossesMarquee(primitive,probe))return topLevelRef(*it);
        }
        return ObjectRef();
    }
    if(!refs.empty())return topLevelRef(refs.back());
    return ObjectRef();
}
void Session::fit(){auto b=scene.bounds();if(doc.atoms().size())for(const auto& a:doc.atoms().records())if(a.isAlive())b.add(a.position);
    ViewTransform v=view();v.center=(b.min+b.max)*.5;v.scale=std::min((renderView.widthPx-40)/std::max(20.0,b.width()),(renderView.heightPx-40)/std::max(20.0,b.height()))/v.dpiScale;setView(v);}
void Session::cancel(){if(activeIndex<entries.size()&&entries[activeIndex].tool)entries[activeIndex].tool->cancelGesture(*this);selecting=moving=bondDrawing=tlcSpotDragging=arrowMiddleDragging=false;arrowMiddleId=kInvalidObjectId;bondHysteresis.clear();ghost.clear();if(dragBaseActive){doc=dragBase;dragBaseActive=false;refresh();}input.unwind("T19 cancel");}
bool Session::activateCommand(const std::string& c){for(size_t i=0;i<entries.size();++i)if(entries[i].command==c)return activate(i);reportUnsupported(c);return false;}
bool Session::activate(size_t n){if(n>=entries.size())return false;cancel();activeIndex=n;auto& e=entries[n];input.notifyToolChanged(e.command);
    if(!e.limitation.empty()){reportUnsupported(e.command+": "+e.limitation);return false;}
    if(e.tool){e.tool->activate(*this);} status=e.command+" | standalone; host unbound";return true;}
Error Session::gesture(PointerPhase phase,Vec2 p,uint32_t mods,ObjectId* createdBond,ObjectId* editedBond){
    if(createdBond)*createdBond=kInvalidObjectId;
    if(editedBond)*editedBond=kInvalidObjectId;
    if(auto tool=dynamic_cast<arrows::ArrowTool*>(entries[activeIndex].tool.get())){tool->setStrokeWidth(graphicsWidth);tool->setHeadTier(arrowHeadTier);tool->setArcBendLock(arcBendLocked,arcBendRatio);tool->setArcCurvatureLock(arcCurvatureLocked,arcCurvature,arcCurvatureMajor);}
    Entry& e=entries[activeIndex];if(!e.limitation.empty())return unavailable(e.limitation);
    if(phase==PointerPhase::Down&&(e.owner=="T05"||e.command=="chooseTLCPlateTool")){
        auto hit=pick(p);if(experimental::isFigureObject(doc,hit)){
            experimental::PlateFigure plate;experimental::PlateFrame frame;
            if(experimental::readFigureAndFrame(doc,hit.id,&plate,&frame,0).ok()&&plate.kind==experimental::FigureKind::TlcPlate){
                auto element=experimental::pickElement(plate,frame,p,view().deviceRadiusToDocument(8));
                if(element.kind==experimental::ElementKind::Spot)if(auto spot=experimental::findSpot(plate,element.id)){
                    press=p;tlcFigure=hit.id;tlcSpotId=spot->id;tlcSpotStart=*spot;tlcSpotCopy=(mods&kModControl)!=0;tlcSpotDragging=true;
                    selected={hit};ghost.clear();return Error();
                }
            }
        }
    }
    if(tlcSpotDragging){
        experimental::PlateFigure plate;experimental::PlateFrame frame;
        if(!experimental::readFigureAndFrame(doc,tlcFigure,&plate,&frame,0).ok()){tlcSpotDragging=false;ghost.clear();return Error();}
        double startU=0,startV=0,endU=0,endV=0;
        if(!frame.relativeOf(press,&startU,&startV)||!frame.relativeOf(p,&endU,&endV)){tlcSpotDragging=false;ghost.clear();return Error();}
        double u=std::max(-1.+tlcSpotStart.radiusU,std::min(1.-tlcSpotStart.radiusU,tlcSpotStart.u+endU-startU));
        double v=std::max(plate.frontV,std::min(plate.originV,tlcSpotStart.v+endV-startV));
        auto targetLane=std::min_element(plate.lanes.begin(),plate.lanes.end(),[&](const experimental::Lane& a,const experimental::Lane& b){return std::abs(a.u-u)<std::abs(b.u-u);});
        if(targetLane==plate.lanes.end())return Error();u=targetLane->u;
        if(phase==PointerPhase::Move){ghost.clear();PreviewItem preview;preview.primitive=PreviewPrimitive::Circle;preview.points={frame.pointAt(u,v),Vec2(std::max(tlcSpotStart.radiusU*frame.halfWidth(),tlcSpotStart.radiusV*frame.halfHeight()),0)};preview.style.colorRGBA=0x16867CFFu;ghost.add(preview);return Error();}
        if(phase==PointerPhase::Up){tlcSpotDragging=false;ghost.clear();if(dist(p,press)<view().deviceRadiusToDocument(2))return Error();
            auto lane=std::min_element(plate.lanes.begin(),plate.lanes.end(),[&](const experimental::Lane& a,const experimental::Lane& b){return std::abs(a.u-u)<std::abs(b.u-u);});
            if(lane==plate.lanes.end())return Error();
            if(tlcSpotCopy){size_t count=0;for(const auto& item:plate.spots)if(item.laneId==lane->id)++count;if(count>=30)return unavailable("样品列最多容纳 30 个斑点");auto copy=tlcSpotStart;copy.id=experimental::allocateElementId(&plate);copy.laneId=lane->id;copy.u=u;copy.v=v;plate.spots.push_back(copy);}
            else if(auto spot=experimental::mutableSpot(&plate,tlcSpotId)){spot->laneId=lane->id;spot->u=u;spot->v=v;}
            ObjectId id=tlcFigure;return submit(Command(tlcSpotCopy?"复制薄层板斑点":"移动薄层板斑点",kInvalidateStructure|kInvalidateGeometry,[id,plate](CommandContext& context){auto result=experimental::writeFigure(context.document,id,plate);return result.ok()?CommandResult::success():CommandResult::fail(result.code,result.message);}),"薄层板斑点拖动");
        }
        return Error();
    }
    if(const bonds::BondPreset* preset=bonds::presetForCommand(e.command)){
        if(phase==PointerPhase::Down){
            press=p;bondDrawing=true;bondHysteresis.clear();bondOrigin=bonds::BondEndpoint();bondOrigin.point=p;
            const double radius=18.*view().dpiScale;
            auto id=nearestAtom(p,radius);
            const auto bond=nearestBond(p,14.*view().dpiScale);
            if(auto b=doc.bonds().alive(bond)){
                auto a=doc.atoms().alive(b->beginAtom)->position,v=doc.atoms().alive(b->endAtom)->position-a;
                const double span=length(v);
                const double along=dot(p-a,v)/std::max(1e-12,span);
                const double guard=endpointZone(span,view().deviceRadiusToDocument(radius),view().deviceRadiusToDocument(1));
                if((id==b->beginAtom||id==b->endAtom)&&std::min(along,span-along)>guard)id=kInvalidObjectId;
            }
            if(id!=kInvalidObjectId){bondOrigin.joined=true;bondOrigin.target=ObjectRef(ObjectKind::Atom,id);bondOrigin.point=doc.atoms().get(id)->position;}
            clickBond=bondOrigin.joined?kInvalidObjectId:bond;
        }
        if(!bondDrawing)return Error();
        bool click=dist(p,press)<view().deviceRadiusToDocument(4);
        if(click&&clickBond!=kInvalidObjectId){
            ghost.clear();
            if(phase!=PointerPhase::Up)return Error();
            bondDrawing=false;
            if(editedBond)*editedBond=clickBond;
            if(e.command=="chooseBondTool_Solid"){
                const auto& b=*doc.bonds().alive(clickBond);bonds::BondAxes axes;axes.order=b.order;axes.display=b.display;axes.semantics=b.semantics;axes.stereo=b.stereo;axes.side=bonds::sideOf(static_cast<const Document&>(doc).extensions(ObjectRef(ObjectKind::Bond,b.id)));
                const auto next=studio_bond_cycle::nextAxes(axes);
                if(studio_bond_cycle::sameAxes(axes,next))return Error();
                return submit(bonds::setBondAxesCommand({clickBond},next),"click bond");
            }
            return submit(bonds::applyBondPresetCommand({clickBond},e.command),"apply bond preset");
        }
        Vec2 target=p;int chosenSide=0;double chosenAngle=0;
        if(click){
            auto choice=autoBondDirection(bondOrigin.joined?bondOrigin.target.id:kInvalidObjectId,bondOrigin.point,chosenSide);
            if(!choice.ok){ghost.clear();status=choice.rejectReason;if(phase==PointerPhase::Up)bondDrawing=false;return unavailable(status);}
            double angle=chosenAngle=choice.directionDeg;
            if(bondOrigin.joined){
                const auto& links=doc.incidentBonds(bondOrigin.target.id);
                if((preset->axes.order==BondOrder::Double||preset->axes.order==BondOrder::Triple)&&links.size()==1){
                    const auto* old=doc.bonds().alive(links.front());
                    const auto* center=doc.atoms().alive(bondOrigin.target.id);
                    if(old&&((old->order==BondOrder::Double&&preset->axes.order==BondOrder::Double)||(old->order==BondOrder::Single&&preset->axes.order==BondOrder::Triple))&&center&&
                       (center->element==6||center->element==7)){
                        const auto other=old->beginAtom==bondOrigin.target.id?old->endAtom:old->beginAtom;
                        angle=core::angleOf(bondOrigin.point-doc.atoms().alive(other)->position);
                    }
                }
            }
            target=bondOrigin.point+core::direction(angle)*doc.defaultBondLength();
        }
        const bool singleDrag=!click&&e.command=="chooseBondTool_Solid";
        const bool freeDirection=singleDrag&&!(mods&kModShift);
        bool chairExact=false;
        if(bondOrigin.joined&&preset->axes.order==BondOrder::Single&&!(mods&kModAlt)&&(click||fixedAngle)){
            // Intentional atom joins retain normal capture. Otherwise use the
            // chair's two projected valences, without re-rounding to 15 degrees.
            auto hit=nearestAtom(p,snapRadiusDevice());
            if(click||hit==kInvalidObjectId||hit==bondOrigin.target.id){
                auto chair=chair_layout::target(doc,bondOrigin.target.id,p,click);
                if(chair.recognized&&chair.available&&(!freeDirection||
                    sprout_layout::gap(core::angleOf(p-bondOrigin.point),core::angleOf(chair.end-bondOrigin.point))<=2.)){
                    target=chair.end;chairExact=true;
                    if(!click&&!fixedLen){auto v=target-bondOrigin.point;target=bondOrigin.point+v*(length(p-bondOrigin.point)/length(v));}
                }
            }
        }
        bool linearDouble=false;
        if(bondOrigin.joined&&preset->axes.order==BondOrder::Double){
            const auto id=bondOrigin.target.id;const auto* center=doc.atoms().alive(id);const auto links=doc.incidentBonds(id);
            if(center&&(center->element==6||center->element==7)&&links.size()==1){
                const auto* b=doc.bonds().alive(links.front());
                if(b&&b->order==BondOrder::Double&&b->semantics==BondSemantics::Normal){
                    auto other=b->beginAtom==id?b->endAtom:b->beginAtom;
                    target=bondOrigin.point+(bondOrigin.point-doc.atoms().alive(other)->position);linearDouble=true;
                }
            }
        }
        auto profile=input.profile();profile.fixedLength=fixedLen;profile.fixedAngles=fixedAngle;
        if(singleDrag){
            // A deliberate sweep follows the pointer just like a newly placed ring.
            // Measure join intent at the pointer, not at the fixed-length tip.
            profile.fixedAngles=(mods&kModShift)!=0;
            const double dpi=view().dpiScale;
            const double bondPixels=doc.defaultBondLength()/view().docPerDevice();
            profile.captureRadiusDevice=std::max(2.5*dpi,std::min(6.*dpi,bondPixels*.20));
            profile.releaseRadiusDevice=profile.captureRadiusDevice+1.5*dpi;
            profile.snapConstrainedEndpoint=false;
        }else{
            profile.captureRadiusDevice=std::max(18.*view().dpiScale,profile.captureRadiusDevice);
            profile.releaseRadiusDevice=std::max(profile.captureRadiusDevice+3.0,profile.releaseRadiusDevice);
            profile.snapConstrainedEndpoint=!click&&!(mods&kModAlt)&&(fixedLen||fixedAngle);
        }
        // Automatic growth must not be rounded into an obstacle or snapped to
        // an unintended atom after the placement algorithm has checked it.
        if((click||linearDouble||chairExact)&&bondOrigin.joined){bondSnap=interaction::SnapResult();bondSnap.endpoint=target;}
        else bondSnap=interaction::SnapResolver::resolveBond(profile,bondOrigin.point,target,doc.defaultBondLength(),1/view().docPerDevice(),*this,mods,bondOrigin.target,bondHysteresis,0);
        if(bondOrigin.joined&&!click&&!bondSnap.joined){
            const auto origin=bondOrigin.target.id;
            const auto links=doc.incidentBonds(origin);
            const auto* center=doc.atoms().alive(origin);
            if(center&&center->element==6&&links.size()==1){
                const auto* previous=doc.bonds().alive(links.front());
                const auto order=preset->axes.order;
                if(previous&&previous->semantics==BondSemantics::Normal&&
                   ((previous->order==BondOrder::Triple&&order==BondOrder::Single)||
                    (previous->order==BondOrder::Single&&order==BondOrder::Triple))){
                    auto neighbor=previous->beginAtom==origin?previous->endAtom:previous->beginAtom;
                    auto axis=bondOrigin.point-doc.atoms().alive(neighbor)->position;
                    if(length(axis)>1e-8)bondSnap.endpoint=bondOrigin.point+axis*(length(bondSnap.endpoint-bondOrigin.point)/length(axis));
                }
            }
        }
        bondHysteresis.previous=bondSnap.target;bondHysteresis.previousKind=bondSnap.joined?interaction::HotspotKind::Atom:interaction::HotspotKind::None;
        bondHysteresis.documentId=doc.id();bondHysteresis.geometrySerial=serial;
        ghost.clear();
        bonds::BondGeometryOptions bondOptions;bondOptions.lineWidth=doc.defaultLineWidth();bondOptions.boldWidth=molecular::setting(doc,"BoldWidth",2);bondOptions.hashSpacing=molecular::setting(doc,"HashSpacing",2.5);
        auto data=bonds::buildBondGeometry(bondOrigin.point,bondSnap.endpoint,preset->axes,bondOptions);
        for(const auto& shape:data.shapes){PreviewItem q;q.points=shape.fill?shape.outline:shape.points;
            if(shape.wavyAmplitude>0)render::geom::applyWave(shape.points,false,shape.wavyAmplitude,shape.wavyWavelength,.1,&q.points);
            q.primitive=shape.fill?PreviewPrimitive::Polygon:PreviewPrimitive::Polyline;q.style.width=shape.strokeWidth;q.style.colorRGBA=graphicsColor;q.fillRGBA=graphicsColor;q.fillEnabled=shape.fill;ghost.add(q);}
        if(phase==PointerPhase::Up){bondDrawing=false;ghost.clear();
            if(!click&&bondDirectionBalance&&!bondSnap.joined&&!linearDouble&&!chairExact){
                chosenAngle=core::angleOf(bondSnap.endpoint-bondOrigin.point);
                autoBondDirection(bondOrigin.joined?bondOrigin.target.id:kInvalidObjectId,bondOrigin.point,chosenSide,&chosenAngle);
            }
            ObjectId addedBond=kInvalidObjectId;
            auto add=submit(bonds::addBondFromSnapCommand(bondOrigin,bondSnap,preset->axes,6,&addedBond),"resolved bond");
            if(add.ok()&&chosenSide&&!bondSnap.joined&&addedBond!=kInvalidObjectId&&
               sprout_layout::gap(core::angleOf(bondSnap.endpoint-bondOrigin.point),chosenAngle)<1e-4)
                rememberBondDirection(addedBond,chosenSide);
            if(add.ok()&&createdBond)*createdBond=addedBond;
            return add;
        }
        if(singleDrag&&!bondSnap.joined)status="拖动调整单键方向 · Shift 对齐角度 · Alt 自由键长";
        else status=bondSnap.joined?"Snap: exact atom join (green)":"Preview: fixed length / 15 degree angle; Alt releases constraints";
        return Error();
    }
    // T16 owns plate placement and spot placement. A press inside an existing
    // board deposits a spot at that relative coordinate; a press anywhere else
    // falls through to the plate tool so new boards can still be created.
    if(e.owner=="T16"){
        bool insideBoard=false;
        if(phase==PointerPhase::Down){
            ObjectRef hit=pick(p);
            if(hit.kind==ObjectKind::Symbol&&experimental::isFigureObject(doc,hit)){
                experimental::PlateFigure figure;experimental::PlateFrame frame;bool used=false;
                if(experimental::readFigureAndFrame(doc,hit.id,&figure,&frame,&used).ok())
                    insideBoard=experimental::boardHitTest(figure,frame,p,view().deviceRadiusToDocument(6));
            }
            tlcSpotting=insideBoard;
            if(!insideBoard)tlcFigure=kInvalidObjectId;else tlcFigure=hit.id;
        }
        if(tlcSpotting){
            if(phase==PointerPhase::Up){
                tlcSpotting=false;
                if(tlcFigure==kInvalidObjectId)return Error();
                experimental::PlateFigure figure;experimental::PlateFrame frame;
                if(!experimental::readFigureAndFrame(doc,tlcFigure,&figure,&frame,0).ok())return Error();
                double u=0,v=0;if(!frame.relativeOf(p,&u,&v))return Error();
                auto element=experimental::pickElement(figure,frame,p,view().deviceRadiusToDocument(6));
                uint32_t lane=element.kind==experimental::ElementKind::Lane?element.id:0u;
                if(!lane&&!figure.lanes.empty())lane=std::min_element(figure.lanes.begin(),figure.lanes.end(),[u](const experimental::Lane& a,const experimental::Lane& b){return std::abs(a.u-u)<std::abs(b.u-u);})->id;
                auto target=experimental::findLane(figure,lane);if(!target)return Error();u=target->u;
                v=std::max(figure.frontV,std::min(figure.originV,v));
                uint32_t spotId=0;auto added=experimental::figureAddSpot(&figure,lane,u,v,&spotId);if(!added.ok())return added;
                auto spot=experimental::mutableSpot(&figure,spotId);
                double diameter=studio_tlc::preferences().diameter;if(auto saved=static_cast<const Document&>(doc).extensions(experimental::figureRef(tlcFigure)).findValue("studio.tlc.spotDiameter"))diameter=std::atof(saved->c_str());
                if(figure.spots.size()>1){spot->radiusU=figure.spots.front().radiusU;spot->radiusV=figure.spots.front().radiusV;spot->fillRGBA=figure.spots.front().fillRGBA;spot->opacity=figure.spots.front().opacity;}else studio_tlc::resizeSpots(*spot,frame,diameter);
                ObjectId id=tlcFigure;return submit(Command("薄层板加点",kInvalidateStructure|kInvalidateGeometry,[id,figure](CommandContext& context){auto e=experimental::writeFigure(context.document,id,figure);return e.ok()?CommandResult::success():CommandResult::fail(e.code,e.message);}),"薄层板加点");
            }
            return Error();   // the drag is a spot, never a second board
        }
    }
    if(e.tool){PointerState s;s.position=p;s.rawPosition=view().toDevice(p);s.modifiers=mods;s.button=kButtonLeft;s.phase=phase;
        std::set<ObjectId> radicalBefore;
        if(phase==PointerPhase::Up&&e.command=="chooseSymbolTool_Radical")
            for(const auto& symbol:doc.symbols().records())if(symbol.isAlive())radicalBefore.insert(symbol.id);
        CommandResult r=phase==PointerPhase::Down?e.tool->beginGesture(*this,s,*this):phase==PointerPhase::Up?e.tool->endGesture(*this,s,*this):e.tool->updateGesture(*this,s,*this);
        // A radical dot is meant to be dragged like a text box. After placing
        // one, select it and hand control back to the selection tool so the very
        // next gesture moves the dot instead of dropping a second one. A dead
        // slot can be reused, so identify the dot by "alive now, not alive
        // before" rather than by the highest id.
        if(phase==PointerPhase::Up&&e.command=="chooseSymbolTool_Radical"&&r.error.ok()){
            ObjectId created=kInvalidObjectId;
            for(const auto& symbol:doc.symbols().records())
                if(symbol.isAlive()&&!radicalBefore.count(symbol.id)){created=symbol.id;break;}
            if(created!=kInvalidObjectId){
                selected={ObjectRef(ObjectKind::Symbol,created)};
                activateCommand("chooseSelectionTool_Marquee");
                status="自由基已放置，可直接拖动";
            }
        }
        if(phase!=PointerPhase::Up)if(auto ring=dynamic_cast<rings_chains::RingTool*>(e.tool.get())){
            const auto& plan=ring->pendingPlacement();
            if(plan.valid){
                // A six-atom scratch projection of the SAME immutable placement;
                // no public document mutation and no second placement resolver.
                Document projection;std::vector<ObjectId> ids;
                for(auto p:plan.worldPosition){ObjectId id;checked(projection.addAtom(p,6,&id));ids.push_back(id);}
                for(const auto& b:plan.geometry.bonds){ObjectId id;BondRecord rec;rec.beginAtom=ids[b.from];rec.endAtom=ids[b.to];rec.order=b.order;checked(projection.addBondRecord(rec,&id));}
                RingGeometry geometry(projection);ghost.clear();
                for(size_t i=0;i<plan.geometry.bonds.size();++i){if(plan.reuseBond[i]!=kInvalidObjectId)continue;
                    auto data=geometry.build(*projection.bonds().get(ObjectId(i)));
                    for(const auto& shape:data.shapes){PreviewItem q;q.primitive=PreviewPrimitive::Polyline;q.points=shape.points;q.style.width=doc.defaultLineWidth();q.style.colorRGBA=0x2563EBFF;ghost.add(q);}
                }
            }
        }
        if(!r.error.ok()){status=r.error.message;} return r.error;}
    if(e.owner=="T09"){
        if(phase!=PointerPhase::Up)return Error();
        ObjectId created=kInvalidObjectId;
        Error placed=submit(commands::addText(p,doc.defaultTextSize(),"",&created),"T09 text placement");
        if(placed.ok()){createdTextId=created;selected={ObjectRef(ObjectKind::Text,created)};refresh();}
        return placed;
    }
    if(e.owner!="T05")return unavailable(e.command);
    if(arrowMiddleDragging){
        arrows::ArrowParams arrow;bool valid=false;
        if(!arrows::readArrow(doc,arrowMiddleId,&arrow,&valid).ok()||!valid){arrowMiddleDragging=false;ghost.clear();return Error();}
        if(phase==PointerPhase::Move||phase==PointerPhase::Up){
            if(dist(p,press)<view().deviceRadiusToDocument(2)){if(phase==PointerPhase::Up){arrowMiddleDragging=false;ghost.clear();}return Error();}
            arrow.route.clear();arrow.arcSagitta=arrows::sagittaFromHandleDrag(arrow.begin,arrow.end,
                arrows::arcMidpoint(arrow.begin,arrow.end,arrow.arcSagitta)+p-press);
            arrow.family=std::abs(arrow.arcSagitta)>1e-7?arrows::ArrowFamily::Arc:arrows::ArrowFamily::Straight;
            arrow.sweep=arrow.family==arrows::ArrowFamily::Arc?arrows::ArcSweep::Free:arrows::ArcSweep::Straight;
            if(phase==PointerPhase::Move){ghost.clear();PreviewItem preview;preview.primitive=PreviewPrimitive::Polyline;arrows::flattenArc(arrow.begin,arrow.end,arrow.arcSagitta,arrows::Tessellation(),&preview.points);preview.style.width=std::max(.6,arrow.strokeWidth);preview.style.colorRGBA=0x16867CFFu;ghost.add(preview);return Error();}
            arrowMiddleDragging=false;ghost.clear();auto id=arrowMiddleId;arrowMiddleId=kInvalidObjectId;
            return submit(Command("调整箭头弧度",kInvalidateGeometry|kInvalidateAppearance,[id,arrow](CommandContext& context){auto result=arrows::writeArrow(context.document,id,arrow,context.document.defaultLineWidth());if(result.ok()){auto ref=ObjectRef(ObjectKind::Arrow,id);context.document.noteTouchedExtensions(ref,false);context.document.extensions(ref).erase("studio.cdxml.graphic");}return result.ok()?CommandResult::success():CommandResult::fail(result.code,result.message);}),"调整箭头弧度");
        }
    }
    if(e.command=="chooseEdittingTool_Eraser"){
        if(phase==PointerPhase::Down){press=p;lasso.assign(1,p);selecting=true;moving=false;ghost.clear();return Error();}
        if(!selecting)return Error();
        ghost.clear();
        if(phase==PointerPhase::Move){lasso.resize(2);lasso.back()=p;PreviewItem rect;rect.primitive=PreviewPrimitive::Rect;rect.points={press,p};ghost.add(rect);return Error();}
        selecting=false;
        std::vector<ObjectRef> targets;
        if(dist(p,press)<view().deviceRadiusToDocument(4*view().dpiScale)){
            auto hit=pick(press);if(hit.valid())targets.push_back(hit);
        }else{
            auto area=box(press,p);
            for(auto ref:objectsInBox(area)){
                if(ref.kind==ObjectKind::Atom&&!studioio::inside(area,doc.atoms().alive(ref.id)->position))continue;
                if(ref.kind==ObjectKind::Bond){
                    auto b=doc.bonds().alive(ref.id);
                    if(!studioio::inside(area,doc.atoms().alive(b->beginAtom)->position)&&
                       !studioio::inside(area,doc.atoms().alive(b->endAtom)->position)&&
                       !studioio::inside(area,(doc.atoms().alive(b->beginAtom)->position+doc.atoms().alive(b->endAtom)->position)*.5))continue;
                }
                targets.push_back(ref);
            }
        }
        targets=topLevelSelection(targets);
        if(targets.empty())return Error();
        auto result=submit(commands::deleteObjects(studioio::eraserTargets(doc,targets)),"erase");if(result.ok())selected.clear();return result;
    }
    if(phase==PointerPhase::Down){press=p;lasso.clear();lasso.push_back(p);ObjectRef hit=pick(p);
        if(hit.kind==ObjectKind::Arrow){arrows::ArrowParams arrow;bool valid=false;if(arrows::readArrow(doc,hit.id,&arrow,&valid).ok()&&valid&&!arrows::isMechanismArrow(arrow)&&!arrow.virtualBond){
            Vec2 middle=arrows::arcMidpoint(arrow.begin,arrow.end,arrow.arcSagitta);
            if(dist(p,middle)<=view().deviceRadiusToDocument(8)){arrowMiddleDragging=true;arrowMiddleId=hit.id;selected={hit};moving=selecting=false;ghost.clear();return Error();}
        }}
        // The interior of the visible selection frame is draggable, including
        // empty space between atoms. An outside hit still starts a new selection.
        Box selectedBox=studioio::selectionBounds(*this);bool within=!selected.empty()&&studioio::inside(selectedBox,p,view().deviceRadiusToDocument(3));
        moving=hit.valid()||(within&&!(mods&kModShift));selecting=!moving;
        if(moving&&hit.valid()&&!within&&std::find(selected.begin(),selected.end(),hit)==selected.end()){if(!(mods&kModShift))selected.clear();addToSelection({hit});}
        else if(selecting&&!(mods&kModShift))selected.clear();
        if(moving){++moveGesture;movingRefs=studioio::expanded(doc,selected);
            dragScene=gpuScene;deferredDragArrows.clear();dragCatalytic=false;
            movingSlots.clear();movingBoundary=false;
            std::set<ObjectId> movingAtoms;
            for(auto ref:movingRefs)if(ref.kind==ObjectKind::Atom)movingAtoms.insert(ref.id);
            // expanded() closes the selection over its bonds, so every bond that
            // is selected has both ends selected. The bond that leaves a dragged
            // fragment is therefore NOT selected, although one of its atoms is
            // moving: it has to be stretched during the drag, not left behind.
            for(const auto& b:doc.bonds().records())if(b.isAlive()&&
                bool(movingAtoms.count(b.beginAtom))!=bool(movingAtoms.count(b.endAtom))){movingBoundary=true;break;}
            auto movingEnds=[&](ObjectRef ref){
                if(ref.kind==ObjectKind::Atom)return movingAtoms.count(ref.id)?2:0;
                ObjectId a,b;
                if(auto edge=ref.kind==ObjectKind::Bond?doc.bonds().alive(ref.id):nullptr){a=edge->beginAtom;b=edge->endAtom;}
                else if(!virtual_bonds::endpoints(doc,ref,a,b))return 0;
                return int(movingAtoms.count(a)+movingAtoms.count(b));
            };
            for(const auto& record:doc.arrows().records())if(record.isAlive()){
                ObjectRef ref(ObjectKind::Arrow,record.id);
                dragCatalytic|=static_cast<const Document&>(doc).extensions(ref).findValue(studio::catalytic::key())!=nullptr;
                arrows::ArrowParams arrow;bool ok=false;arrows::readArrow(doc,record.id,&arrow,&ok);
                if(!ok||!arrow.mechanism)continue;
                int from=movingEnds(arrow.electronSource),to=movingEnds(arrow.electronTarget);
                if(from==2&&to==2)movingRefs.insert(ref);
                else if(from||to){deferredDragArrows.insert(ref);movingRefs.erase(ref);}
            }
            if((dragFixedLength&&movingBoundary)||dragCatalytic){dragBase=doc;dragBaseActive=true;}
            deferredDragSlots.clear();
            for(size_t i=0;i<scene.size();++i){
                const auto ref=scene.primitives()[i].source;
                if(movingRefs.count(ref))movingSlots[ref].push_back(i);
                else if(deferredDragArrows.count(ref))deferredDragSlots.push_back(i);
            }
        }
    } else if(phase==PointerPhase::Move){if(selecting){if(e.command.find("Lasso")==std::string::npos&&lasso.size()>1)lasso.back()=p;else lasso.push_back(p);}ghost.clear();
        if(selecting){PreviewItem x;x.primitive=PreviewPrimitive::Rect;x.points={press,p};
            if(directionalMarquee()){
                x.style.colorRGBA=p.x<press.x?0x00964AFFu:0x176AE6FFu;
                x.fillEnabled=true;x.fillRGBA=(x.style.colorRGBA&0xffffff00u)|32u;
            }
            ghost.add(x);}
        if(moving){Vec2 delta=p-press;if(mods&kModShift){if(std::abs(delta.x)>=std::abs(delta.y))delta.y=0;else delta.x=0;}
            if(dist(p,press)<view().deviceRadiusToDocument(2))delta=Vec2();
            if(dragBaseActive){
                doc=dragBase;
                Error result=dragFixedLength?fixedLengthDrag(doc,selected,delta):translateDocumentObjects(doc,selected,delta);
                if(result.ok()&&dragCatalytic)result=studio::catalytic::update(doc);
                if(!result.ok()){doc=dragBase;refresh();dragScene=gpuScene;return result;}
                // Constrained moves can also displace unselected neighbours.
                // Compare actual anchors; the routing solver runs only on commit.
                if(length(delta)>0)for(const auto& rec:dragBase.arrows().records())if(rec.isAlive()){
                    arrows::ArrowParams arrow;bool ok=false;arrows::readArrow(dragBase,rec.id,&arrow,&ok);
                    if(!ok||!arrow.mechanism)continue;
                    auto displacement=[&](ObjectRef ref){Vec2 a,b;
                        return arrows::mechanismAnchorPoint(dragBase,ref,&a)&&arrows::mechanismAnchorPoint(doc,ref,&b)?b-a:Vec2();};
                    Vec2 ds=displacement(arrow.electronSource),dt=displacement(arrow.electronTarget);
                    if(length(ds-dt)>1e-8)doc.removeObject(ObjectRef(ObjectKind::Arrow,rec.id));
                    else if(length(ds)>1e-8){arrow.begin=arrow.begin+ds;arrow.end=arrow.end+ds;arrows::writeArrow(doc,rec.id,arrow,doc.defaultLineWidth());}
                }
                refresh();dragScene=gpuScene;
                return Error();
            }
            auto maskDeferred=[&](){
                for(size_t i:deferredDragSlots){
                    auto& slot=dragScene.mutablePrimitives()[i+2];
                    if(length(delta)<1e-9)slot=gpuScene.primitives()[i+2];
                    else{slot.points.clear();slot.subpaths.clear();slot.style.stroke.enabled=false;slot.style.fill.enabled=false;slot.version=gpuScene.primitives()[i+2].version^0x80000000u;}
                }
            };
            std::set<ObjectRef> emitted;
            const bool boundary=movingBoundary;
            if(!boundary&&dragScene.size()==gpuScene.size()){
                // The stationary scene was copied once on mouse-down. Update only
                // moving primitives from their original coordinates, with no drift.
                for(const auto& entry:movingSlots)for(size_t i:entry.second){
                    const auto& original=scene.primitives()[i];
                    auto& q=dragScene.mutablePrimitives()[i+2];
                    q.points=original.points;
                    q.subpaths=original.subpaths;
                    for(auto& v:q.points)v=v+delta;
                    for(auto& sub:q.subpaths)for(auto& v:sub.points)v=v+delta;
                    q.bounds=original.bounds;
                    q.bounds.min=q.bounds.min+delta;q.bounds.max=q.bounds.max+delta;
                    uint64_t version=gpuScene.primitives()[i+2].version;
                    const unsigned char* bytes=reinterpret_cast<const unsigned char*>(&delta);
                    for(size_t k=0;k<sizeof(delta);++k)version=(version^bytes[k])*1099511628211ull;
                    q.version=version;q.source=ObjectRef();
                }
                maskDeferred();dragScene.touch();return Error();
            }
            static const Session* ringOwner=nullptr;static DocumentId ringDocument=0;static uint64_t ringSerial=0;
            static std::unique_ptr<RingGeometry> cachedRings;
            if(ringOwner!=this||ringDocument!=doc.id()||ringSerial!=serial){
                cachedRings.reset(new RingGeometry(doc));ringOwner=this;ringDocument=doc.id();ringSerial=serial;
            }
            RingGeometry& rings=*cachedRings;
            // Rigid translations (including images) reuse all existing glyphs
            // and bond geometry. Only a stretched boundary bond needs labels.
            static const Session* labelOwner=nullptr;static DocumentId labelDocument=0;static uint64_t labelSerial=0;static molecular::Labels atomLabels;
            if(boundary&&(labelOwner!=this||labelDocument!=doc.id()||labelSerial!=serial)){
                // Only the labels around the stretched (boundary) bonds are
                // consulted by clip().  Laying out every label in the document
                // cost ~0.5 s on the first move of each drag of a large file.
                std::vector<ObjectId> stationary;
                for(const auto& b:doc.bonds().records())if(b.isAlive()){
                    bool begin=movingRefs.count(ObjectRef(ObjectKind::Atom,b.beginAtom))!=0;
                    bool end=movingRefs.count(ObjectRef(ObjectKind::Atom,b.endAtom))!=0;
                    if(begin!=end)stationary.push_back(begin?b.endAtom:b.beginAtom);
                }
                std::set<ObjectId> local;
                if(stationary.size()>48){
                    atomLabels=molecular::clippingLabels(doc,molecular::labels(doc,glyphs,rings));
                }else{
                    double cell=std::max(8.,doc.defaultTextSize());double radius=cell*2.2;double radius2=radius*radius;
                    for(const auto& atom:doc.atoms().records())if(atom.isAlive()){
                        bool keep=movingRefs.count(ObjectRef(ObjectKind::Atom,atom.id))!=0;
                        for(size_t i=0;!keep&&i<stationary.size();++i){
                            const auto* end=doc.atoms().alive(stationary[i]);
                            if(!end)continue;
                            Vec2 d=atom.position-end->position;
                            keep=d.x*d.x+d.y*d.y<=radius2;
                        }
                        if(keep)local.insert(atom.id);
                    }
                    for(size_t i=0;i<stationary.size();++i)local.insert(stationary[i]);
                    atomLabels=molecular::clippingLabels(doc,molecular::labels(doc,glyphs,rings,&local));
                }
                labelOwner=this;labelDocument=doc.id();labelSerial=serial;
            }
            // Keep stationary primitives in place while stretching boundary bonds.
            // If a bond changes primitive count, fall back to the general builder.
            if(dragScene.size()==gpuScene.size()){
                // A previous general rebuild may have regrouped bond primitives.
                // Restore the original slots before resuming sparse updates.
                for(size_t i=0;i<scene.size();++i)if(dragScene.primitives()[i+2].cacheKey!=scene.primitives()[i].cacheKey){
                    dragScene=gpuScene;break;
                }
                // Boundary bonds are not part of the selection, so movingSlots
                // does not know their primitives. Collect their slots from the
                // untouched scene; the dragged end of each one is re-built below.
                std::map<ObjectRef,std::vector<size_t>> boundarySlots;
                for(size_t i=0;i<scene.size();++i){
                    const auto& ref=scene.primitives()[i].source;
                    if(ref.kind!=ObjectKind::Bond||movingSlots.count(ref))continue;
                    const auto* bond=doc.bonds().alive(ref.id);if(!bond)continue;
                    if(bool(movingRefs.count(ObjectRef(ObjectKind::Atom,bond->beginAtom)))!=
                       bool(movingRefs.count(ObjectRef(ObjectKind::Atom,bond->endAtom))))boundarySlots[ref].push_back(i);
                }
                std::map<ObjectRef,std::vector<render::Primitive>> replacements;bool sameLayout=true;
                for(const auto& entry:movingSlots)if(entry.first.kind==ObjectKind::Bond){
                    const auto* bond=doc.bonds().alive(entry.first.id);if(!bond){sameLayout=false;break;}
                    const auto& b=*bond;
                    if(bool(movingRefs.count(ObjectRef(ObjectKind::Atom,b.beginAtom)))==bool(movingRefs.count(ObjectRef(ObjectKind::Atom,b.endAtom))))continue;
                    auto data=rings.build(b,&movingRefs,delta);
                    molecular::clip(data,b,atomLabels,molecular::setting(doc,"MarginWidth",1.6),&movingRefs,delta);
                    auto& v=replacements[entry.first];bonds::toPrimitives(data,entry.first,bonds::RenderAdapterOptions(),&v);
                    if(v.size()!=entry.second.size()){sameLayout=false;break;}
                }
                for(const auto& entry:boundarySlots){
                    if(!sameLayout)break;
                    const auto* bond=doc.bonds().alive(entry.first.id);if(!bond){sameLayout=false;break;}
                    auto data=rings.build(*bond,&movingRefs,delta);
                    molecular::clip(data,*bond,atomLabels,molecular::setting(doc,"MarginWidth",1.6),&movingRefs,delta);
                    auto& v=replacements[entry.first];bonds::toPrimitives(data,entry.first,bonds::RenderAdapterOptions(),&v);
                    if(v.size()!=entry.second.size()){sameLayout=false;break;}
                }
                if(sameLayout){
                    auto write=[&](const std::map<ObjectRef,std::vector<size_t>>& slots){
                        for(const auto& entry:slots)for(size_t k=0;k<entry.second.size();++k){
                            size_t i=entry.second[k];auto found=replacements.find(entry.first);
                            auto q=found!=replacements.end()?found->second[k]:scene.primitives()[i];
                            if(found==replacements.end()){
                                for(auto& point:q.points)point=point+delta;
                                for(auto& sub:q.subpaths)for(auto& point:sub.points)point=point+delta;
                                q.bounds.min=q.bounds.min+delta;q.bounds.max=q.bounds.max+delta;
                            }
                            q.cacheKey=scene.primitives()[i].cacheKey;q.version=versionOf(q,doc.id());q.source=ObjectRef();
                            dragScene.mutablePrimitives()[i+2]=std::move(q);
                        }
                    };
                    write(movingSlots);write(boundarySlots);maskDeferred();
                    dragScene.touch();return Error();
                }
            }
            dragScene.clear();for(const auto& bg:gpuScene.primitives())if(bg.layer.value==0)dragScene.add(bg);
            for(size_t i=0;i<scene.size();++i){const auto& original=scene.primitives()[i];auto ref=original.source;
                if(deferredDragArrows.count(ref)&&length(delta)>0)continue;
                const BondRecord* bond=ref.kind==ObjectKind::Bond?doc.bonds().alive(ref.id):nullptr;
                if(bond&&bool(movingRefs.count(ObjectRef(ObjectKind::Atom,bond->beginAtom)))!=
                         bool(movingRefs.count(ObjectRef(ObjectKind::Atom,bond->endAtom)))){
                    if(!emitted.insert(ref).second)continue;
                    const auto& b=*bond;
                    bonds::BondAxes axes;axes.order=b.order;axes.display=b.display;axes.semantics=b.semantics;axes.stereo=b.stereo;axes.side=bonds::sideOf(static_cast<const Document&>(doc).extensions(ref));
                    auto data=rings.build(b,&movingRefs,delta);molecular::clip(data,b,atomLabels,molecular::setting(doc,"MarginWidth",1.6),&movingRefs,delta);std::vector<render::Primitive> v;
                    bonds::toPrimitives(data,ref,bonds::RenderAdapterOptions(),&v);
                    for(auto q:v){q.version=versionOf(q,doc.id());q.source=ObjectRef();dragScene.add(q);}
                }else {auto q=original;if(movingRefs.count(ref)){
                        for(auto& v:q.points)v=v+delta;
                        for(auto& sub:q.subpaths)for(auto& v:sub.points)v=v+delta;
                        q.bounds.min=q.bounds.min+delta;q.bounds.max=q.bounds.max+delta;
                    }q.version=movingRefs.count(ref)?versionOf(q,doc.id()):gpuScene.primitives()[i+2].version;q.source=ObjectRef();dragScene.add(q);}
            }
        }
    } else if(phase==PointerPhase::Up){
        bool m=moving;moving=selecting=false;ghost.clear();
        if(m){if(dragBaseActive){doc=dragBase;dragBaseActive=false;refresh();}Vec2 delta=p-press;if(mods&kModShift){if(std::abs(delta.x)>=std::abs(delta.y))delta.y=0;else delta.x=0;}if(dist(p,press)<view().deviceRadiusToDocument(2)){
            if(!(mods&(kModShift|kModControl))){
                const auto hit=pick(press);
                if(!hit.valid())selected.clear();
                else if(hit.kind==ObjectKind::Bond&&selected.size()>1)selected={hit};
            }
            return Error();
        }return dragFixedLength?moveFixedLength(selected,delta):move(selected,delta);}
        if(directionalMarquee()){
            if(p.x!=press.x||p.y!=press.y){
                // Round-tripping the fitted edge through device coordinates can
                // put an exactly enclosed object a few ulps outside the window.
                auto region=box(press,p);
                const double eps=32*std::numeric_limits<double>::epsilon()*
                    std::max({1.,std::abs(press.x),std::abs(press.y),std::abs(p.x),std::abs(p.y),region.width(),region.height()});
                region.min=region.min-Vec2(eps,eps);region.max=region.max+Vec2(eps,eps);
                addToSelection(cadSelection(*this,region,p.x<press.x));
            }
            return Error();
        }
        lasso.push_back(p);bool polygon=e.command.find("Lasso")!=std::string::npos&&lasso.size()>2;Box region=box(press,p);auto contains=[&](Vec2 pt){return polygon?selection::polygonContainsPoint(lasso,pt):studioio::inside(region,pt);};auto candidates=polygon?objectsInPolygon(lasso):objectsInBox(region);std::vector<ObjectRef> chosen;for(auto r:candidates){if(r.kind==ObjectKind::Atom){if(contains(doc.atoms().get(r.id)->position))chosen.push_back(r);}else if(r.kind==ObjectKind::Bond){auto b=doc.bonds().alive(r.id);if(b&&contains(doc.atoms().get(b->beginAtom)->position)&&contains(doc.atoms().get(b->endAtom)->position))chosen.push_back(r);}else chosen.push_back(r);}addToSelection(topLevelSelection(chosen));
    }return Error();
}
Error Session::move(const std::vector<ObjectRef>& refs,Vec2 delta){
    return submit(Command("T19 move",kInvalidateGeometry,[refs,delta](CommandContext& c){Error e=translateDocumentObjects(c.document,refs,delta);return e.ok()?CommandResult::success():CommandResult::fail(e.code,e.message);}),"unified move");
}
Error Session::moveFixedLength(const std::vector<ObjectRef>& refs,Vec2 delta){
    if(!dragFixedLength)return move(refs,delta);
    return submit(Command("锁定键长拖动",kInvalidateGeometry,[refs,delta](CommandContext& c){
        Error e=fixedLengthDrag(c.document,refs,delta);
        return e.ok()?CommandResult::success():CommandResult::fail(e.code,e.message);
    }),"锁定键长拖动");
}
const std::map<ObjectId,Box>& Session::valenceWarnings(){
    if(valenceWarningDocument==doc.id()&&valenceWarningSerial==serial)return valenceWarningBounds;
    valenceWarningBounds.clear();
    for(auto id:studio::validation::overValentAtoms(doc)){
        const Vec2 position=doc.atoms().alive(id)->position;
        valenceWarningBounds.emplace(id,Box(position,position));
    }
    if(!valenceWarningBounds.empty())for(const auto& primitive:scene.primitives()){
        if(primitive.source.kind!=ObjectKind::Atom||primitive.bounds.empty())continue;
        const auto found=valenceWarningBounds.find(primitive.source.id);
        if(found!=valenceWarningBounds.end()){
            found->second.add(primitive.bounds.min);
            found->second.add(primitive.bounds.max);
        }
    }
    valenceWarningDocument=doc.id();
    valenceWarningSerial=serial;
    return valenceWarningBounds;
}
render::Primitive Session::captureMarker(ObjectRef ref) const{
    if(ref.kind==ObjectKind::Atom){
        if(auto a=doc.atoms().alive(ref.id))return studio_capture::atomMarker(doc,view(),a->id,a->position);
    }else if(ref.kind==ObjectKind::Bond&&ref.id<visibleBondInk.size()){
        if(auto b=doc.bonds().alive(ref.id))return studio_capture::bondMarker(view(),
            doc.atoms().get(b->beginAtom)->position,doc.atoms().get(b->endAtom)->position,visibleBondInk[ref.id],doc.defaultBondLength());
    }
    return studio_capture::baseMarker(view(),studio_capture::blue,doc.defaultBondLength());
}
// The hover target and the red frame use the same document-space glyph bounds.
const std::map<ObjectId,Box>& Session::staleCaptionBounds(){
    if(captionBoundsDocument==doc.id()&&captionBoundsSerial==serial)return captionBounds;
    captionBounds.clear();
    for(auto id:namelink::staleTexts(doc))captionBounds.emplace(id,Box({1,1},{-1,-1}));
    if(!captionBounds.empty()){
        for(const auto& p:scene.primitives()){
            if(p.source.kind!=ObjectKind::Text||p.bounds.empty())continue;
            auto hit=captionBounds.find(p.source.id);if(hit==captionBounds.end())continue;
            if(hit->second.empty())hit->second=p.bounds;
            else{hit->second.add(p.bounds.min);hit->second.add(p.bounds.max);}
        }
        for(auto& entry:captionBounds)if(entry.second.empty()){
            const auto* t=doc.texts().alive(entry.first);
            if(t){double size=t->size>0?t->size:doc.defaultTextSize();
                entry.second=Box(t->position,t->position+Vec2(std::max(8.,size*2.),std::max(4.,size*1.2)));}
        }
    }
    captionBoundsDocument=doc.id();captionBoundsSerial=serial;
    return captionBounds;
}
render::OverlayScene Session::overlay(bool showCapture){
    render::OverlayScene o;auto nodes=dynamic_cast<arrows::CurveNodes*>(entries[activeIndex].tool.get());if(!moving&&!nodes)studioio::selectionOverlay(*this,o);size_t previewBegin=o.scene().size();
    core::PreviewScene drawingPreview,capturePreview;
    std::vector<ObjectRef> toolCaptureTargets;
    bool hasToolCapture=false;
    const bool mechanismTool=entries[activeIndex].command=="chooseArrowTool_90_CW"||entries[activeIndex].command=="chooseArrowTool_MechanismFishhook";
    for(const auto& item:ghost.items()){
        const bool molecular=item.subject.kind==ObjectKind::Atom||item.subject.kind==ObjectKind::Bond;
        if(molecular&&item.primitive==PreviewPrimitive::Highlight){
            auto marker=captureMarker(item.subject);
            if(!marker.points.empty()){
                capturePreview.add(studio_capture::previewMarker(item.subject,marker));
                toolCaptureTargets.push_back(item.subject);
                hasToolCapture=true;
            }
        }else if(item.subject.valid()&&((mechanismTool&&(molecular||virtual_bonds::isGuide(doc,item.subject)))||
                  (molecular&&item.primitive==PreviewPrimitive::Polygon&&studio_capture::isCaptureColor(item.style.colorRGBA)))){
            capturePreview.add(item);
            if(!mechanismTool&&molecular)toolCaptureTargets.push_back(item.subject);
            hasToolCapture=true;
        }else drawingPreview.add(item);
    }
    builder.buildPreview(drawingPreview,view(),&o);
    const auto& command=entries[activeIndex].command;
    bool graphic=command.find("chooseArrowTool_")==0||command.find("chooseDrawingTool_")==0||command.find("choosePenTool_")==0||command.find("chooseBracketTool_")==0||command=="chooseTableTool"||command=="chooseTLCPlateTool"||(!bondDrawing&&entries[activeIndex].owner!="T05"&&entries[activeIndex].owner!="T09");
    if(graphic)for(size_t i=previewBegin;i<o.scene().size();++i){auto& p=o.scene().mutablePrimitives()[i];if(p.style.stroke.rgba==virtual_bonds::color)continue;p.style.stroke.rgba=graphicsColor;if(command!="chooseTLCPlateTool"&&command.find("chooseDrawingTool_")!=0)p.style.fill.rgba=graphicsColor;if(graphicsWidth>0&&entries[activeIndex].owner!="T07"&&entries[activeIndex].owner!="T08")p.style.strokeWidth=graphicsWidth;p.bounds=render::geom::computeBounds(p,.6);}
    if(bondDrawing||command.find("chooseArrowTool_")==0)for(auto& p:o.scene().mutablePrimitives())if(p.kind==render::PrimKind::Polygon&&p.style.fill.enabled)p.style.stroke.enabled=false;
    if(nodes){core::PreviewScene handles;nodes->appendHandles(*this,handles);builder.buildPreview(handles,view(),&o);}
    // Re-emit captured label/bond ink above the translucent capture marker so
    // underlying glyphs and strokes keep full contrast across GL/DX11/GDI+.
    auto preserveCapturedInk=[&](ObjectRef target,bool includeIncidentBonds=false){
        if(target.kind!=ObjectKind::Atom&&target.kind!=ObjectKind::Bond)return;
        auto emitObject=[&](ObjectRef ref){
            bool emitted=false;
            for(const auto& p:scene.primitives()){
                if(p.source!=ref||p.layer.value!=100u)continue;
                auto ink=p;
                ink.layer=render::LayerId(900);
                ink.z=105;
                ink.cacheKey=0;
                o.scene().add(std::move(ink));
                emitted=true;
            }
            return emitted;
        };
        const bool emitted=emitObject(target);
        if(includeIncidentBonds&&!emitted&&target.kind==ObjectKind::Atom&&doc.atoms().alive(target.id)){
            for(auto bid:doc.incidentBonds(target.id))
                emitObject(ObjectRef(ObjectKind::Bond,bid));
        }
    };
    const size_t captureBegin=o.scene().size();
    builder.buildPreview(capturePreview,view(),&o);
    for(size_t i=captureBegin;i<o.scene().size();++i){
        auto& p=o.scene().mutablePrimitives()[i];
        if(p.kind==render::PrimKind::Text){
            p.textSize=view().deviceRadiusToDocument(14.);
            p.bounds=Box(p.points.front(),p.points.front()+Vec2(p.textSize*p.text.size(),p.textSize*1.2));
        }
    }
    for(auto target:toolCaptureTargets)preserveCapturedInk(target,false);
    const auto& hs=input.hotspot();
    if(showCapture&&hs.valid()&&!moving&&!selecting&&!mechanismTool&&!hasToolCapture){
        auto marker=captureMarker(hs.object);
        if(!marker.points.empty()){
            marker.bounds=render::geom::computeBounds(marker,.6);
            o.scene().add(marker);
            preserveCapturedInk(hs.object,true);
        }
    }
    if(bondDrawing&&!ghost.items().empty()){
        studio_capture::appendBondEndpoint(o.scene(),view(),bondOrigin.point,studio_capture::EndpointRole::Start,doc.defaultBondLength());
        studio_capture::appendBondEndpoint(o.scene(),view(),bondSnap.endpoint,
            bondSnap.joined?studio_capture::EndpointRole::Joined:studio_capture::EndpointRole::Free,doc.defaultBondLength());
        if(bondOrigin.joined)preserveCapturedInk(bondOrigin.target,false);
        if(bondSnap.joined)preserveCapturedInk(bondSnap.target,false);
    }
    for(const auto& warning:valenceWarnings()){
        const auto id=warning.first;
        const auto* a=doc.atoms().alive(id);
        if(!a)continue;
        const ObjectRef atom(ObjectKind::Atom,id);
        auto q=studio_capture::warningMarker(doc,view(),a->id,a->position);
        if(q.points.empty())continue;
        q.kind=render::PrimKind::Polyline;
        q.points.push_back(q.points.front());
        if(moving&&movingRefs.count(atom)&&!lasso.empty())
            for(auto& point:q.points)point=point+lasso.back()-press;
        q.style.fill.enabled=false;q.style.stroke=render::Paint(0xE02020FF,true);
        q.layer=render::LayerId(950);q.z=200;q.bounds=render::geom::computeBounds(q,q.style.strokeWidth);
        o.scene().add(q);
    }
    // A naming caption whose linked structure was edited shows a red frame
    // around the TEXT (in document space, so it follows zoom and pan). State is
    // re-derived only after a document edit, never on a mouse move or zoom.
    for(const auto& entry:staleCaptionBounds()){
        const double pad=std::max(.6,doc.defaultTextSize()*.08);
        Box b(entry.second.min-Vec2(pad,pad),entry.second.max+Vec2(pad,pad));
        render::Primitive q;q.kind=render::PrimKind::Polyline;
        q.points={b.min,Vec2(b.max.x,b.min.y),b.max,Vec2(b.min.x,b.max.y),b.min};
        q.style.fill.enabled=false;q.style.stroke=render::Paint(0xE02020FF,true);q.style.strokeWidth=.9;
        q.layer=render::LayerId(950);q.z=201;q.bounds=render::geom::computeBounds(q,q.style.strokeWidth);
        o.scene().add(q);
    }
    // Overlay cache has the same ordinal issue as content; geometry is the key.
    for(auto& q:o.scene().mutablePrimitives()){q.version=versionOf(q,doc.id());q.source=ObjectRef();}return o;
}
Error Session::readOpenDocument(const std::string& path,Document& scratch,bool& repaired){
    repaired=false;
    std::string bytes;Error e=persistence::readFileBytes(path,&bytes);if(!e.ok())return e;
    e=compressed_document::decode(bytes);if(!e.ok())return e;
    if(bytes.compare(0,8,"VjCD0100")==0){std::string xml,why;if(!cdxbinary::toXml(bytes,xml,why))return Error(ErrorCode::InvalidArgument,"ChemDraw CDX 解码失败："+why);bytes=std::move(xml);}
    if(bytes.size()>=2&&(bytes[0]=='<'||bytes[0]==0||(unsigned char)bytes[0]>=0xfe||bytes.compare(0,3,"\xef\xbb\xbf")==0)){
        e=cdxmlencoding::normalize(bytes);if(!e.ok())return e;
    }
    if(bytes.find("<CDXML")!=std::string::npos){
        if(bytes.find("MoleculeStudioProjection")!=std::string::npos||bytes.find("<group")!=std::string::npos)
            bytes=studio_projection_io::normalize(studio_projection_export::strip(bytes));
        const bool hasArrows=bytes.find("<arrow")!=std::string::npos;
        if(hasArrows)persistence::repairUnreferencedArrowIds(bytes);
        e=persistence::readCdxml(bytes,scratch);
        if(e.ok()){
            studioio::readPage(bytes,scratch);
            if(hasArrows||bytes.find("MoleculeStudioArrow")!=std::string::npos)e=studioio::readArrows(bytes,scratch);
            else studio_electron_graphics::importSymbols(scratch);
        }
    }
    else {std::istringstream in(bytes);e=loadSafeNative(scratch,in);}
    if(!e.ok())return e;
    // Older native flow diagrams stored roles but no selection group.
    std::set<ObjectId> groupedArrows;
    for(auto& group:scratch.groups().records())if(group.isAlive())
        for(auto member:group.members)if(member.kind==ObjectKind::Arrow)groupedArrows.insert(member.id);
    std::map<std::string,GroupRecord> legacyFlows;
    const auto& original=static_cast<const Document&>(scratch);
    for(auto& arrow:scratch.arrows().records())if(arrow.isAlive()&&!groupedArrows.count(arrow.id)){
        ObjectRef ref(ObjectKind::Arrow,arrow.id);
        auto name=original.extensions(ref).findValue("studio.flow.branch");
        if(name&&name->size()>1)legacyFlows[name->substr(1)].members.push_back(ref);
    }
    for(auto& entry:legacyFlows){
        auto& group=entry.second;int stems=0,bars=0,tips=0;
        for(auto ref:group.members){
            char role=original.extensions(ref).findValue("studio.flow.branch")->front();
            stems+=role=='S';bars+=role=='B';tips+=role=='A';
        }
        if(stems!=1||tips<1||bars!=(tips>1?1:0))continue;
        group.label="Joined arrows";ObjectId id;
        e=scratch.addGroup(group,&id);if(!e.ok())return e;
    }
    e=studio::bond_hydrogens::repairCondensedHydroxyls(scratch,repaired);
    if(!e.ok())return e;
    std::unique_ptr<text::GlyphProvider> font(text::createGdiGlyphProvider("Arial","Microsoft YaHei"));
    text::GlyphCache glyphs(font.get());
    e=studio::compact_radicals::upgrade(scratch,glyphs,repaired);if(!e.ok())return e;
    e=studio::alcohol_labels::upgrade(scratch,repaired);if(!e.ok())return e;
    e=studio::diazo::normalize(scratch,repaired);if(!e.ok())return e;
    return Error();
}
void Session::installOpenDocument(const std::string& path,Document&& scratch,bool repaired){
    cancel();doc=std::move(scratch);sourcePath=path;history.clear();selected.clear();dirty=repaired;
    input.bindDocument(doc.id());refresh();fit();
}
Error Session::open(const std::string& path){
    Document scratch;bool repaired=false;
    auto result=readOpenDocument(path,scratch,repaired);
    if(result.ok())installOpenDocument(path,std::move(scratch),repaired);
    return result;
}
Error Session::save(const std::string& path,bool cdxml){
    auto dot=path.find_last_of('.');auto extension=dot==std::string::npos?std::string():path.substr(dot);for(auto& c:extension)c=char(std::tolower(static_cast<unsigned char>(c)));
    if(extension==".cdxml")cdxml=true;
    std::ostringstream out;std::string xml;Error e;if(cdxml){e=studioio::exportXml(doc,&xml);out<<xml;}else e=saveSafeNative(doc,out);
    if(!e.ok()){return e;} persistence::AtomicWriteOptions opts;opts.sourcePath=sourcePath;
    auto bytes=out.str();if(!cdxml&&extension==".molstudio")compressed_document::encode(bytes);
    e=persistence::writeFileAtomic(path,bytes,opts);if(e.ok())dirty=false;return e;
}
interaction::RouterOutcome Session::action(void* v,const interaction::ActionRequest& req){
    Session& s=*static_cast<Session*>(v);using A=interaction::HotkeyAction;Error err;
    auto chemistry=chemistryAction(s,req);if(chemistry!=interaction::RouterOutcome::NotHandled)return chemistry;
    switch(req.action){
    case A::Undo:err=s.undo();break;case A::Redo:err=s.undo(true);break;
    case A::EditCopy:{
        if(s.selected.empty()){s.status="没有选中对象";return interaction::RouterOutcome::Rejected;}
        selection::PublishReport rep=selection::copySelection(s.doc,s.selected,s.clipboard,true);
        if(!rep.published){s.status=rep.why;return interaction::RouterOutcome::Rejected;}
        s.status="已复制 "+std::to_string(rep.objectsEncoded)+" 个对象";break;}
    case A::EditCut:{
        if(s.selected.empty()){s.status="没有选中对象";return interaction::RouterOutcome::Rejected;}
        // Publish first: a clipboard refusal must leave the document untouched.
        selection::CutReport rep=selection::cutSelection(s.doc,s.selected,s.clipboard,&cutDelete,&s,0);
        if(!rep.ok()){s.status=rep.why;return interaction::RouterOutcome::Rejected;}
        s.selected.clear();s.status="已剪切 "+std::to_string(rep.deletedObjects)+" 个对象";break;}
    case A::EditPaste:{
        selection::PasteReport rep=selection::pasteSelection(s.doc,s.clipboard,Vec2(12,-12));
        if(!rep.pasted){s.status=rep.why;return interaction::RouterOutcome::Rejected;}
        s.selected=rep.inserted;s.status="已粘贴 "+std::to_string(rep.objectsInserted)+" 个对象";break;}
    case A::RepeatLastAction:err=s.history.repeat(s.doc);if(err.ok()){s.dirty=true;s.refresh();}break;
    case A::EditSelectAll:s.selected=s.all();break;
    case A::EditDelete:err=s.submit(commands::deleteObjects(s.selected),"delete selection");break;
    case A::ZoomFit:s.fit();break;
    case A::ZoomActualSize:{auto v=s.view();v.scale=1;s.setView(v);break;}
    case A::ZoomIn:case A::ZoomOut:{auto v=s.view();v.scale*=req.action==A::ZoomIn?1.25:.8;s.setView(v);break;}
    case A::ActivateMarqueeTool:case A::ActivateBondTool:case A::ActivateTextTool:case A::ActivateArrowTool:{
        std::string c=req.action==A::ActivateMarqueeTool?"chooseSelectionTool_Marquee":req.action==A::ActivateBondTool?"chooseBondTool_Solid":req.action==A::ActivateTextTool?"chooseEdittingTool_Text":"chooseArrowTool_Large_Solid";
        bool found=false;for(size_t i=0;i<s.entries.size();++i)if(s.entries[i].command==c){s.activate(i);found=true;break;}
        if(!found){return interaction::RouterOutcome::Unsupported;} break;
    }
    default:return interaction::RouterOutcome::Unsupported;
    }
    if(!err.ok()){s.status=err.message;return interaction::RouterOutcome::Rejected;}return interaction::RouterOutcome::Handled;
}
} }
