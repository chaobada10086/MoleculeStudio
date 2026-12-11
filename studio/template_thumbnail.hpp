#pragma once
#include <functional>
// Build previews through Session, RingGeometry, glyph clipping and the canvas
// batcher. The picker never approximates chemical bonds with its own strokes.
struct TemplateThumbnail {
    std::shared_ptr<Session> source;
    render::Scene scene;render::View view;render::Batch batch;
    int width=0,height=0;double originalWidth=.6,maxBondPixels=23.,minStrokePixels=.85;std::map<ObjectRef,double> originalBondWidths;
    explicit TemplateThumbnail(std::shared_ptr<Session> value):source(value),originalWidth(value->doc.defaultLineWidth()){
        for(const auto& bond:source->doc.bonds().records())if(bond.isAlive()){auto ref=ObjectRef(ObjectKind::Bond,bond.id);if(auto width=source->doc.extensions(ref).findValue("studio.graphics.width"))originalBondWidths[ref]=std::atof(width->c_str());}
    }
    void prepare(int w,int h){
        if(width==w&&height==h)return;width=w;height=h;
        view=render::View();view.widthPx=w;view.heightPx=h;
        view.transform.dpiScale=1;view.transform.scale=1;
        view.transform.viewportCenter=Vec2(w*.5,h*.5);
        source->renderView=view;source->refresh();
        Box bounds=source->scene.bounds();
        if(bounds.empty()){scene.clear();batch=render::Batch();return;}
        view.transform.center=(bounds.min+bounds.max)*.5;
        view.transform.scale=std::min({(w-12)/std::max(1.,bounds.width()),(h-10)/std::max(1.,bounds.height()),maxBondPixels/source->doc.defaultBondLength()});
        // Imported biomolecule templates use a longer source bond length. Keep
        // their thin strokes legible after fitting a thumbnail, with the same
        // native stroke geometry and clipping as the canvas.
        const double floorWidth=minStrokePixels>0.?(minStrokePixels/view.transform.scale):0.;
        source->doc.setDefaultLineWidth(std::max(originalWidth,floorWidth));
        for(auto width:originalBondWidths)source->doc.extensions(width.first).set("studio.graphics.width",std::to_string(std::max(width.second,floorWidth)));
        view.defaultStrokeWidth=source->doc.defaultLineWidth();view.defaultTextSize=source->doc.defaultTextSize();
        source->renderView=view;source->refresh();scene=source->scene;
        // Expanded atoms/bonds share source IDs; each contour needs its own key.
        for(auto& primitive:scene.mutablePrimitives())primitive.source=ObjectRef();
        render::Batcher batcher;render::BatchStats stats;
        batcher.sync(scene,view,source->measurer.get(),&stats,true);
        batcher.buildBatch(scene,view,false,&batch,&stats,true);
    }
    void paint(Graphics& g,RectF rect){
        prepare(std::max(16,int(rect.Width)),std::max(16,int(rect.Height)));
        auto saved=g.Save();g.SetClip(rect,CombineModeIntersect);g.TranslateTransform(rect.X,rect.Y);
        olepreview::fillBatch(g,batch,view.defaultStrokeWidth*view.transform.scale,&scene,&view);g.Restore(saved);
    }
};
struct TemplateMeta {
    bool loaded=false,validFormula=false;
    std::string formula;
    double mass=0;
    size_t atoms=0,bonds=0;
};
struct TemplateLibraryParent {std::string title,english,aliases,category,stableKey;int firstVariant=0,variantCount=0;TemplateLibraryParent(std::string t,std::string e,std::string a,std::string c,int f,int n,std::string k=""):title(t),english(e),aliases(a),category(c),stableKey(std::move(k)),firstVariant(f),variantCount(n){}};
struct TemplateLibraryVariant {int parent=0;std::string title,formula;int sourceIndex=-1,sugarIndex=-1;bool sugarMirror=false;TemplateLibraryVariant(int p,std::string t,std::string f):parent(p),title(t),formula(f){}};
struct TemplateLibraryModel {
    std::string title="其他环",noun="母体",cue="搜索中文名、英文名、BCP、DABCO…";
    const wchar_t* windowClass=L"MoleculeStudioRingLibrary";int cardHeight=137,thumbnailHeight=77;
    std::vector<std::string> categories;
    std::vector<TemplateLibraryParent> parents;std::vector<TemplateLibraryVariant> variants;
    std::function<std::shared_ptr<Session>(int)> load;
    std::function<int(int,const std::wstring&)> matchRank;
    std::map<int,std::shared_ptr<TemplateThumbnail>> thumbnails;
    std::map<int,std::shared_ptr<TemplateThumbnail>> largeThumbnails;
    std::map<int,TemplateMeta> metaCache;
    std::map<int,std::string> failures;
    bool matches(int parent,const std::wstring& query)const{
        if(query.empty())return true;
        if(matchRank)return matchRank(parent,query)>=0;
        const auto& p=parents.at(parent);auto lower=[](std::wstring t){for(auto& c:t)c=std::towlower(c);return t;};
        return lower(W(p.title+" "+p.english+" "+p.aliases)).find(lower(query))!=std::wstring::npos;
    }
    void recordMeta(int index,const std::shared_ptr<Session>& session){
        if(!session||metaCache.count(index))return;
        TemplateMeta m;m.loaded=true;
        auto stats=session->doc.stats();
        m.atoms=stats.aliveAtoms;m.bonds=stats.aliveBonds;
        auto analyzed=studio::analyze(session->doc,session->all());
        m.validFormula=analyzed.valid;
        if(analyzed.valid){
            m.formula=analyzed.plain;
            m.mass=analyzed.averageMass;
            if(index>=0&&index<int(variants.size())&&variants[index].formula.empty())
                variants[index].formula=analyzed.plain;
        }
        metaCache[index]=std::move(m);
    }
    TemplateMeta metadata(int index){
        if(index<0||index>=int(variants.size()))return {};
        auto it=metaCache.find(index);
        if(it!=metaCache.end())return it->second;
        auto thumb=thumbnails.find(index);
        if(thumb!=thumbnails.end()&&thumb->second&&thumb->second->source){
            recordMeta(index,thumb->second->source);
            return metaCache[index];
        }
        if(!failures.count(index)&&load)try{
            auto session=load(index);
            if(session){
                recordMeta(index,session);
                thumbnails[index]=std::make_shared<TemplateThumbnail>(session);
                return metaCache[index];
            }
        }catch(const std::exception& e){failures[index]=e.what();}
        return {};
    }
    void paint(Graphics& g,int index,RectF rect){
        if(!thumbnails.count(index)&&!failures.count(index))try{auto session=load(index);if(!session)throw std::runtime_error("无法读取模板");recordMeta(index,session);if(thumbnails.size()>160)thumbnails.clear();thumbnails[index]=std::make_shared<TemplateThumbnail>(session);}catch(const std::exception& e){failures[index]=e.what();}
        auto found=thumbnails.find(index);if(found!=thumbnails.end())found->second->paint(g,rect);else txt(g,"模板无法读取",rect,11,muted,false,true);
    }
    void paintLarge(Graphics& g,int index,RectF rect){
        if(!largeThumbnails.count(index)&&!failures.count(index))try{
            auto session=load(index);if(!session)throw std::runtime_error("无法读取模板");
            recordMeta(index,session);
            auto thumb=std::make_shared<TemplateThumbnail>(session);
            thumb->maxBondPixels=36.;
            if(largeThumbnails.size()>48)largeThumbnails.clear();
            largeThumbnails[index]=std::move(thumb);
        }catch(const std::exception& e){failures[index]=e.what();}
        auto found=largeThumbnails.find(index);
        if(found!=largeThumbnails.end())found->second->paint(g,rect);
        else txt(g,"模板无法读取",rect,12,muted,false,true);
    }
};
