#pragma once
bool App::beginStructurePerspective(Vec2 pixel){
    if(!perspectiveTool)return false;
    if(textEditor.active&&!finishText(true))return true;
    auto refs=studioio::expanded(s.doc,s.selected);perspectiveAtoms.clear();
    for(auto r:refs)if(r.kind==ObjectKind::Atom)perspectiveAtoms.insert(r.id);
    // Like the native tool, the first gesture makes a selection. Rotation
    // starts only inside that selection; outside gestures remain marquee input.
    if(perspectiveAtoms.size()<3)return false;
    if(!studioio::inside(studioio::selectionBounds(s),s.view().toDocument(pixel),s.view().deviceRadiusToDocument(4)))return false;
    auto first=s.doc.atoms().alive(*perspectiveAtoms.begin())->position;Box bounds(first,first);for(auto id:perspectiveAtoms)bounds.add(s.doc.atoms().alive(id)->position);
    perspectivePivot=(bounds.min+bounds.max)*.5;perspectivePress=pixel;perspectiveYaw=perspectivePitch=0;
    perspectiveDocument=s.doc.id();perspectiveRevision=s.doc.revision();perspectivePreview.reset(new TiltPreview());
    auto& preview=*perspectivePreview;preview.scene=s.gpuScene;
    const auto& doc=static_cast<const Document&>(s.doc);
    std::map<ObjectId,size_t> indices;
    auto index=[&](ObjectId id){
        auto found=indices.find(id);if(found!=indices.end())return found->second;
        auto xy=doc.atoms().alive(id)->position;double z=structure_perspective::depth(doc,id);
        size_t slot=preview.atoms.size();indices[id]=slot;
        preview.atoms.push_back({xy,xy,z,z,perspectiveAtoms.count(id)!=0});return slot;
    };
    for(auto id:perspectiveAtoms){auto slot=index(id);preview.centerZ+=preview.atoms[slot].z;}
    preview.centerZ/=perspectiveAtoms.size();
    const auto& primitives=s.scene.primitives();
    for(size_t i=0;i<primitives.size();++i){
        auto ref=primitives[i].source;
        if(ref.kind==ObjectKind::Atom&&perspectiveAtoms.count(ref.id)){
            auto slot=index(ref.id);preview.ink.push_back({i,slot,slot,0,false});
        }else if(ref.kind==ObjectKind::Bond){
            auto b=doc.bonds().alive(ref.id);
            if(!b||(!perspectiveAtoms.count(b->beginAtom)&&!perspectiveAtoms.count(b->endAtom)))continue;
            const auto& bag=doc.extensions(ref);auto value=bag.findValue("studio.color.override");
            if(!value)value=bag.findValue("studio.color");
            uint32_t color=value?uint32_t(std::strtoull(value->c_str(),nullptr,10)):0x000000ff;
            auto flag=bag.findValue("pst.attr.ShowPerspective");
            preview.ink.push_back({i,index(b->beginAtom),index(b->endAtom),color,!flag||*flag=="yes"});
        }
    }
#ifdef MOLECULE_STUDIO_DX11
    rotationGpuEligible=false;
#endif
    s.cancel();s.selected.clear();for(auto id:perspectiveAtoms)s.selected.push_back(ObjectRef(ObjectKind::Atom,id));
    perspectiveDragging=transformDragging=true;transformHandle=-1;SetFocus(canvas);SetCapture(canvas);status="结构透视：拖动调整倾角 · Shift 限制单轴 · Esc 取消";invalidate();return true;
}
void App::updateStructurePerspective(Vec2 pixel,uint32_t modifiers){
    Vec2 delta=(pixel-perspectivePress)*s.view().docPerDevice();if(modifiers&kModShift){if(std::abs(delta.x)>std::abs(delta.y))delta.y=0;else delta.x=0;}
    perspectiveYaw=-delta.x*.020;perspectivePitch=delta.y*.020;
    perspectivePreview->dirty=true;InvalidateRect(canvas,nullptr,FALSE);
}
const render::Scene& App::perspectiveScene(){
    auto& preview=*perspectivePreview;
    if(!preview.dirty)return preview.scene;
    preview.dirty=false;++perspectiveFrame;
    double cy=std::cos(perspectiveYaw),sy=std::sin(perspectiveYaw),cx=std::cos(perspectivePitch),sx=std::sin(perspectivePitch);
    for(auto& atom:preview.atoms)if(atom.selected){
        Vec2 p=atom.xy-perspectivePivot;double z=atom.z-preview.centerZ,tilted=p.y*sx+z*cx;
        atom.projected=perspectivePivot+Vec2(p.x*cy+tilted*sy,p.y*cx-z*sx);
        atom.projectedZ=preview.centerZ-p.x*sy+tilted*cy;
    }
    const size_t offset=s.gpuScene.size()-s.scene.size();
    for(const auto& item:preview.ink){
        const auto& a=preview.atoms[item.a];const auto& b=preview.atoms[item.b];
        auto& ink=preview.scene.mutablePrimitives()[offset+item.slot];
        const auto& source=s.gpuScene.primitives()[offset+item.slot];ink=source;
        Vec2 axis=b.xy-a.xy,next=b.projected-a.projected;
        double len=length(axis),newLen=length(next);
        auto fraction=[&](Vec2 d){return len>1e-8?(d.x*axis.x+d.y*axis.y)/(len*len):0.;};
        auto project=[&](Vec2 p){
            if(item.a==item.b||len<1e-8)return p+(a.projected-a.xy);
            Vec2 d=p-a.xy;
            double side=(axis.x*d.y-axis.y*d.x)/len;
            return a.projected+next*fraction(d)+Vec2(-next.y,next.x)*(side/std::max(1e-8,newLen));
        };
        if(item.shade){
            double t=std::max(0.,std::min(1.,fraction((ink.bounds.min+ink.bounds.max)*.5-a.xy)));
            double z=a.projectedZ+(b.projectedZ-a.projectedZ)*t;
            double fade=.36+.36*std::tanh(z/std::max(.01,s.doc.defaultBondLength()*.36));
            auto channel=[&](int shift){int c=(item.color>>shift)&255;return uint32_t(std::lround(c+(255-c)*fade))<<shift;};
            ink.style.stroke.rgba=ink.style.fill.rgba=channel(24)|channel(16)|channel(8)|(item.color&255);
        }
        for(auto& point:ink.points)point=project(point);
        for(auto& path:ink.subpaths)for(auto& point:path.points)point=project(point);
        ink.bounds=render::geom::computeBounds(ink,.6);
        ink.version=source.version^(perspectiveFrame*0x9e3779b97f4a7c15ull);
    }
    preview.scene.touch();return preview.scene;
}
void App::finishStructurePerspective(Vec2 pixel,uint32_t modifiers){
    updateStructurePerspective(pixel,modifiers);perspectiveDragging=transformDragging=false;if(GetCapture()==canvas)ReleaseCapture();
    if(std::abs(perspectiveYaw)+std::abs(perspectivePitch)>1e-7)error(s.submit(structure_perspective::command(perspectiveAtoms,perspectivePivot,perspectiveYaw,perspectivePitch,perspectiveDocument,perspectiveRevision),"结构透视"));
    checkEdited3D(kInvalidObjectId,true);
    perspectivePreview.reset();status="结构透视已调整 · Ctrl+Z 撤销 · 空格返回选择工具";updateCanvasCursor();invalidate();
}
