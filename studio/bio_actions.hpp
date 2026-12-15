#pragma once
#include "bio_library.hpp"
void App::bioMenu(bool openFavorites){
    if(textEditor.active&&!finishText(true))return;if(bioPlacing)cancelBioPlacement();loadBioPreferences();
    RingLibraryPicker picker;picker.model=bioLibraryModel();shareTemplateSearch(picker,1,openFavorites);
    int initial=0;std::vector<int> recent;for(size_t i=0;i<picker.model.variants.size();++i){int source=picker.model.variants[i].sourceIndex;if(source==bioIndex&&(!bioRecent.empty()||bioIndex!=0))initial=int(i);if(std::find(bioRecent.begin(),bioRecent.end(),source)!=bioRecent.end())recent.push_back(int(i));}
    int chosen=picker.show(h,initial,recent);
    if(chosen>=0)try{const auto& v=picker.model.variants.at(size_t(chosen));bioSource=picker.model.load(chosen);s.cancel();patternPlacing=false;ringPlacing=false;radicalPlacing=false;bioPlacing=true;customPlacement=v.sugarIndex>=0;if(customPlacement){customPlacementName=picker.model.parents[v.parent].title+" · 费歇尔投影";status=customPlacementName+"：点击画布放置，Esc 取消";}else{bioIndex=v.sourceIndex;status=bioComponents()[bioIndex].title+"：点击画布放置，Esc 取消";}SetFocus(canvas);updateCanvasCursor();}catch(const std::exception& e){status=e.what();}
    invalidate();
}
void App::insertBioComponent(size_t index){
    try{bioSource=readBioTemplate(index);bioIndex=int(index);placeBioComponent(s.view().center);}catch(const std::exception& e){status=e.what();invalidate();}
}
void App::placeBioComponent(Vec2 center){
    if(reagentPlacing){placeReagent(center);return;}
    if(customPlacement){placeCustomTemplate(center);return;}
    auto source=bioSource;bioPlacing=false;bioSource.reset();if(!source)return;
    const auto& entry=bioComponents().at(bioIndex);fitInsertedStructure(*source,s.doc);auto bounds=source->scene.bounds();auto delta=center-(bounds.min+bounds.max)*.5;
    auto created=std::make_shared<std::vector<ObjectRef>>();double width=s.graphicsWidth>0?s.graphicsWidth:s.doc.defaultLineWidth();auto color=s.graphicsColor;
    auto result=s.submit(Command("插入生物分子",kInvalidateStructure|kInvalidateGeometry|kInvalidateAppearance,[source,created,delta,width,color](CommandContext& c){auto e=studioio::append(source->doc,c.document,source->all(),delta,created.get());if(!e.ok())return CommandResult::fail(e.code,e.message);for(auto ref:*created){e=graphic_style::apply(c.document,ref,width,color,true,true);if(!e.ok())return CommandResult::fail(e.code,e.message);}return CommandResult::success();}),"插入生物分子");
    if(!result.ok()){error(result);updateCanvasCursor();return;}
    s.activateCommand("chooseSelectionTool_Marquee");s.selected=*created;rememberBio(bioIndex);status=entry.title+" · 可编辑原子与化学键";updateCanvasCursor();invalidate();
}
void App::clearTemplateDrag(){
    if(!placementPreview)return;
    placementPreview.reset();placementOutlines.clear();placementUpdatePending=false;s.ghost.clear();
    if(canvas&&GetCapture()==canvas)ReleaseCapture();
    if(canvas)InvalidateRect(canvas,nullptr,FALSE);
}
void App::startTemplateDrag(Vec2 point){
    try{
        if(ringPlacing){
            placementPreview=std::make_shared<Session>();
            auto refs=std::make_shared<std::vector<ObjectRef>>();
            auto e=placementPreview->submit(ringTemplateCommand(ringVariant,Vec2(),s.doc.defaultBondLength(),refs),"预览");
            if(!e.ok())throw std::runtime_error(e.message);
            placementPivot=Vec2();
        }else{
            if(!bioSource)return;
            placementPreview=bioSource;
            fitInsertedStructure(*placementPreview,s.doc);
            auto bounds=placementPreview->scene.bounds();placementPivot=(bounds.min+bounds.max)*.5;
        }
        placementOrigin=placementPointer=point;
        placementOutlines.clear();
        for(const auto& primitive:placementPreview->scene.primitives()){
            auto addOutline=[&](const std::vector<Vec2>& points,bool closed){
                if(points.size()<2)return;
                PreviewItem item;item.primitive=PreviewPrimitive::Polyline;
                item.style.width=primitive.style.strokeWidth>0?primitive.style.strokeWidth:s.doc.defaultLineWidth();
                item.style.colorRGBA=0x2563EBFF;item.points=points;
                if(closed)item.points.push_back(points.front());
                placementOutlines.push_back(std::move(item));
            };
            if(primitive.subpaths.empty()){
                std::vector<Vec2> points;bool closed=false;render::geom::FlattenOptions options;
                if(render::geom::flattenPath(primitive,options,&points,&closed))addOutline(points,closed);
            }else for(const auto& path:primitive.subpaths)addOutline(path.points,path.closed);
        }
        SetCapture(canvas);drawTemplateDrag(0);InvalidateRect(canvas,nullptr,FALSE);
    }catch(const std::exception& e){clearTemplateDrag();status=e.what();invalidate();}
}
double App::templateDragAngle(Vec2 point)const{
    auto delta=point-placementOrigin;
    return length(delta)<s.view().deviceRadiusToDocument(4*s.view().dpiScale)?0:angleOf(delta);
}
void App::drawTemplateDrag(double angle){
    placementPaintedAngle=angle;
    auto rotation=selection::Affine2::rotation(placementPivot,angle);
    auto offset=placementOrigin-placementPivot;
    s.ghost.clear();
    for(auto item:placementOutlines){
        for(auto& p:item.points)p=rotation.apply(p)+offset;
        s.ghost.add(item);
    }
}
void App::finishTemplateDrag(Vec2 point){
    auto source=placementPreview;if(!source)return;
    double angle=templateDragAngle(point);
    Vec2 offset=placementOrigin-placementPivot;
    clearTemplateDrag();
    if(ringPlacing){
        ringPlacing=false;insertRingTemplate(ringVariant,placementOrigin,angle);updateCanvasCursor();
    }else{
        if(angle!=0){
            selection::rotateObjects(source->doc,source->all(),placementPivot,angle,selection::TransformOptions());
            source->refresh();
        }
        auto b=source->scene.bounds();placeBioComponent((b.min+b.max)*.5+offset);
    }
}
void App::cancelBioPlacement(){clearTemplateDrag();customPlacement=false;bioPlacing=false;reagentPlacing=false;bioSource.reset();s.ghost.clear();status="已取消放置";updateCanvasCursor();invalidate();}
void App::loadBioPreferences(){
    if(bioPreferencesLoaded)return;bioPreferencesLoaded=true;auto path=interfacePath();wchar_t value[512]={};auto find=[&](){for(size_t i=0;i<bioComponents().size();++i)if(W(bioComponents()[i].file)==value)return int(i);return -1;};
    GetPrivateProfileStringW(L"BioLibrary",L"Last",L"",value,512,path.c_str());int last=find();if(last>=0)bioIndex=last;
    for(int n=0;n<12;++n){auto key=L"Recent"+std::to_wstring(n);GetPrivateProfileStringW(L"BioLibrary",key.c_str(),L"",value,512,path.c_str());int id=find();if(id>=0&&std::find(bioRecent.begin(),bioRecent.end(),id)==bioRecent.end())bioRecent.push_back(id);}
}
void App::rememberBio(int index){
    loadBioPreferences();bioIndex=index;bioRecent.erase(std::remove(bioRecent.begin(),bioRecent.end(),index),bioRecent.end());bioRecent.insert(bioRecent.begin(),index);if(bioRecent.size()>12)bioRecent.resize(12);if(testing)return;
    auto path=interfacePath();WritePrivateProfileStringW(L"BioLibrary",L"Last",W(bioComponents()[index].file).c_str(),path.c_str());
    for(int n=0;n<12;++n){auto key=L"Recent"+std::to_wstring(n);WritePrivateProfileStringW(L"BioLibrary",key.c_str(),n<int(bioRecent.size())?W(bioComponents()[bioRecent[n]].file).c_str():nullptr,path.c_str());}
}
