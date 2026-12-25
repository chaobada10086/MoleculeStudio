#ifndef R62_T19_SESSION_HPP
#define R62_T19_SESSION_HPP
#include "next/core/tool_registry.hpp"
#include "next/persistence/persistence.hpp"
#include "next/render/scene_builder.hpp"
#include "next/interaction/input_state.hpp"
#include "next/bonds/adapters.hpp"
#include "next/bonds/edit.hpp"
#include "next/rings_chains/tool.hpp"
#include "next/arrows_curves/tools.hpp"
#include "next/graphics/tools.hpp"
#include "next/biodraw/tools.hpp"
#include "next/symbols_orbitals/tools.hpp"
#include "next/experimental/tools.hpp"
#include "next/text/render_bridge.hpp"
#include "next/selection/clipboard.hpp"
#include "next/selection/clipboard_win32.hpp"
#include "spatial_index.hpp"
#include <memory>
namespace r62 { namespace integration {
using namespace core;
struct Entry {
    std::string command, category, owner, limitation;
    std::unique_ptr<Tool> tool;
    uint32_t local;
    Entry():local(0){}
};
class Session;
namespace local_scene {
// Each document owns its painter-order metadata. Other tabs and previews must
// not evict it and force the next local edit through a full scene rebuild.
struct OrderCache {
    Session* owner=nullptr;DocumentId document=0;uint64_t generation=0;
    std::vector<uint64_t> keys;
    bool matches(const Session& s) const;
};
}
class Session : public ToolHost, public HitContext, public interaction::CandidateSink {
public:
    Session();
    Document doc;
    CommandLog history;
    ToolRegistry registry;
    PreviewScene ghost;
    render::Scene scene, gpuScene, dragScene;
    local_scene::OrderCache sceneOrderCache;
    const std::map<ObjectId,Box>& staleCaptionBounds();
    uint64_t moveGesture=0;
    const render::Scene& displayScene() const {return moving?dragScene:gpuScene;}
    // A rigid drag can reuse GPU triangles; boundary bonds keep the CPU path.
    bool rigidDragPreview(Vec2* delta,std::vector<uint64_t>* keys) const {
        if(!moving||dragBaseActive||movingBoundary||!deferredDragArrows.empty()||movingSlots.empty()||dragScene.size()!=gpuScene.size())return false;
        bool first=true;
        for(const auto& entry:movingSlots)for(size_t i:entry.second){
            if(i+2>=dragScene.size()||!scene.primitives()[i].cacheKey)return false;
            if(first){*delta=dragScene.primitives()[i+2].bounds.min-scene.primitives()[i].bounds.min;first=false;}
            if(!keys)return true; // The renderer already has the validated key list.
            keys->push_back(scene.primitives()[i].cacheKey);
        }
        return !first;
    }
    render::SceneBuilder builder;
    render::View renderView;
    interaction::InputStateMachine input;
    interaction::CommandRouter router;
    // T05 cut/copy/paste: the real Win32 transport. Session owns it so every
    // clipboard command in this process publishes and reads the same format.
    selection::Win32ClipboardTransport clipboard;
    std::vector<Entry> entries;
    std::vector<ObjectRef> selected;
    std::string status, sourcePath;
    bool dirty, fixedLen, fixedAngle, dragFixedLength; Document dragBase; bool dragBaseActive=false;
    bool arcBendLocked=false;double arcBendRatio=.2071067811865475;
    bool arcCurvatureLocked=false;double arcCurvature=0.;bool arcCurvatureMajor=false;
    int arrowHeadTier=3;
    double graphicsWidth=0;uint32_t graphicsColor=0x000000FFu;
    bool whiteCanvas;   // OLE editor: use a white full-canvas backdrop
    uint64_t serial, viewSerial;
    size_t activeIndex, rebuilds;
    std::unique_ptr<text::GlyphProvider> font;
    text::GlyphCache glyphs;
    std::unique_ptr<render::geom::TextMeasurer> measurer;
    Document& document() override {return doc;}
    const Document& document() const override {return doc;}
    CommandLog& log() override {return history;}
    PreviewScene& preview() override {return ghost;}
    // Hand an existing-board click back to the UI while it distinguishes a
    // single click from the first half of a double-click.
    bool deferTlcSpotClick(){bool pending=tlcSpotting;tlcSpotting=false;return pending;}
    const std::vector<ObjectRef>& selection() const override {return selected;}
    void setSelection(const std::vector<ObjectRef>& x) override {selected=x;}
    void addToSelection(const std::vector<ObjectRef>& x) override;
    void clearSelection() override {selected.clear();}
    const ViewTransform& view() const override {return renderView.transform;}
    void setView(const ViewTransform& x) override;
    bool fixedLength() const override {return fixedLen;}
    bool fixedAngles() const override {return fixedAngle;}
    double angleStepDegrees() const override {return 15;}
    double snapRadiusDevice() const override {
        const double dpd=view().docPerDevice();
        if(dpd<=1e-12)return 10.;
        const double bondPx=doc.defaultBondLength()/dpd;
        return std::max(4.5,bondPx*0.22);
    }
    double releaseRadiusDevice() const override {return snapRadiusDevice()*1.3;}
    Error submit(const Command& c,const std::string& tag) override;
    void setStatus(const std::string& x) override {status=x;}
    void reportUnsupported(const std::string& x) override {status="Unsupported: "+x;}
    ObjectId nearestAtom(const Vec2&,double) const override;
    ObjectId nearestBond(const Vec2&,double) const override;
    std::vector<spatial::Box> inkAlongGuide(const spatial::Box& b) const {
        std::vector<spatial::Box> hits;
        for(auto i:objectIndex.query(b))hits.push_back(objectIndex.indexedBounds(i));
        return hits;
    }
    std::vector<ObjectRef> objectsInBox(const Box&) const override;
    std::vector<ObjectRef> objectsInPolygon(const std::vector<Vec2>&) const override;
    void query(const Box&,std::vector<interaction::SnapCandidate>*,interaction::QueryStats*) override;
    size_t candidateCount() const override {return candidates.size();}
    uint64_t geometrySerial() const override {return serial;}
    void refresh(bool rebuildGeometry=true);
    void fit();
    bool activate(size_t index);
    void cancel();
    bool cadMarquee=false;
    bool directionalMarquee() const { return cadMarquee && entries[activeIndex].command=="chooseSelectionTool_Marquee"; }
    bool selectionDragActive() const { return selecting; }
    bool objectDragActive() const { return moving; }
    const std::vector<Vec2>& selectionDragPoints() const { return lasso; }
    Error gesture(PointerPhase phase,Vec2 p,uint32_t modifiers=0,ObjectId* createdBond=nullptr,ObjectId* editedBond=nullptr);
    Error move(const std::vector<ObjectRef>& refs,Vec2 delta);
    Error moveFixedLength(const std::vector<ObjectRef>& refs,Vec2 delta);
    Error undo(bool redo=false);
    static Error readOpenDocument(const std::string& path,Document& scratch,bool& repaired);
    void installOpenDocument(const std::string& path,Document&& scratch,bool repaired);
    Error open(const std::string& path);
    Error save(const std::string& path,bool cdxml=false);
    std::vector<ObjectRef> all() const;
    ObjectRef pick(Vec2 p) const;
    // A grouped object behaves as ONE object until it is ungrouped. These map a
    // raw pick (atom/bond/text/...) to the outermost group that owns it, and a
    // selection list to the distinct outermost groups it covers.
    ObjectRef topLevelRef(const ObjectRef& ref) const;
    std::vector<ObjectRef> topLevelSelection(const std::vector<ObjectRef>& refs) const;
    render::Primitive captureMarker(ObjectRef ref) const;
    render::OverlayScene overlay(bool showCapture=true);
    const std::map<ObjectId,Box>& valenceWarnings();
    bool activateCommand(const std::string&);
    ObjectId editAtom;
    // The text object created by the last T09 placement; the shell opens the
    // editor on it. Reset once consumed.
    ObjectId createdTextId;
    bonds::BondEndpoint bondOrigin;
    interaction::SnapResult bondSnap;
    bool bondDrawing;
    // UI sessions supply a profile counter. Preview and headless sessions stay deterministic.
    std::function<int(int axis,int delta)> bondDirectionBalance;
    rings_chains::SproutDirection autoBondDirection(ObjectId anchor,Vec2 point,int& side,const double* drawnAngle=nullptr);
    void rememberBondDirection(ObjectId bond,int side);
    const BondRecord* historyBond(bool redo) const {
        const auto& label=redo?history.redoLabel():history.undoLabel();
        if(label!="bond.addFromSnap"&&label!="添加单键")return nullptr;
        const auto& change=redo?history.nextChangeSet():history.lastChangeSet();
        for(const auto& run:change.forward.bondsAfter)
            for(const auto& bond:run.records)
                if(bond.isAlive()&&bond.id>=change.reverse.bondsSize)return &bond;
        return nullptr;
    }
private:
    struct DirectionVote {ObjectId bond,anchor,tip;Vec2 point;int side;bool present,retry;size_t created,removed;};
    std::vector<DirectionVote> directionVotes;
    DocumentId directionDocument=0;
    void syncBondDirections(bool restoring,size_t previousCursor);
private:
    DocumentId valenceWarningDocument=0;
    uint64_t valenceWarningSerial=0;
    std::map<ObjectId,Box> valenceWarningBounds;
    spatial::Index objectIndex, candidateIndex;
    std::vector<ObjectRef> objectRefs;
    std::vector<interaction::SnapCandidate> candidates;
    Vec2 press;
    ObjectId clickBond;
    interaction::HysteresisState bondHysteresis;
    bool selecting, moving;
    // True while a press started inside a T16 board, so the press becomes a spot
    // instead of a new plate drag.
    bool tlcSpotting;
    ObjectId tlcFigure;
    bool tlcSpotDragging=false;
    bool tlcSpotCopy=false;
    uint32_t tlcSpotId=0;
    experimental::Spot tlcSpotStart;
    bool arrowMiddleDragging=false;
    ObjectId arrowMiddleId=kInvalidObjectId;
    std::vector<Vec2> lasso;
    std::set<ObjectRef> movingRefs;
    DocumentId captionBoundsDocument=0;
    uint64_t captionBoundsSerial=0;
    std::map<ObjectId,Box> captionBounds;
    std::vector<Box> visibleBondInk;
    std::map<ObjectRef,std::vector<size_t>> movingSlots;
    bool movingBoundary=false;
    std::set<ObjectRef> deferredDragArrows;
    std::vector<size_t> deferredDragSlots;
    bool dragCatalytic=false;
    Error buildScene();
    static interaction::RouterOutcome action(void*,const interaction::ActionRequest&);
};
Error translateDocumentObjects(Document&,const std::vector<ObjectRef>&,Vec2);
Error saveSafeNative(const Document&,std::ostream&);
Error loadSafeNative(Document&,std::istream&);
int acceptance(const std::string& root,const std::string& out);
int usabilityAcceptance(const std::string& out);
interaction::RouterOutcome chemistryAction(Session&,const interaction::ActionRequest&);
int runWindow(Session&,const std::string& path,bool smoke=false,const std::string& screenshot="",int mode=0);
int dumpHotkeys(const std::string& path);
int dumpRibbon(const std::string& path);
} }
#endif
