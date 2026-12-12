#pragma once
namespace pagebrush {
inline int exportPainting(const wchar_t* source,const wchar_t* target){
    try{
        FILE* input=_wfopen(source,L"rb");if(!input)throw std::runtime_error("Cannot open brush input");
        tinyxml2::XMLDocument plan;auto status=plan.LoadFile(input);fclose(input);
        auto root=plan.FirstChildElement("painting");if(status!=tinyxml2::XML_SUCCESS||!root)throw std::runtime_error("Invalid brush painting");
        int w=root->IntAttribute("width"),h=root->IntAttribute("height");
        if(w<1||h<1||w>4096||h>4096)throw std::runtime_error("Invalid brush canvas");
        tinyxml2::XMLDocument out;auto doc=out.NewElement("CDXML");out.InsertEndChild(doc);
        auto colors=out.NewElement("colortable");doc->InsertEndChild(colors);std::map<uint32_t,int> indexes;
        auto color=[&](uint32_t c){c>>=8;auto it=indexes.find(c);if(it!=indexes.end())return it->second;
            auto e=out.NewElement("color");e->SetAttribute("r",double(c>>16)/255);e->SetAttribute("g",double((c>>8)&255)/255);e->SetAttribute("b",double(c&255)/255);colors->InsertEndChild(e);
            int index=2+int(indexes.size());indexes[c]=index;return index;};
        color(0xffffffff);color(0xff);
        auto page=out.NewElement("page");doc->InsertEndChild(page);page->SetAttribute("Width",w);page->SetAttribute("Height",h);
        page->SetAttribute("BoundingBox",("0 0 "+std::to_string(w)+" "+std::to_string(h)).c_str());
        int id=1;
        auto parent=page;
        auto append=[&](const PathRecord& p,uint32_t end){
            if(p.points.empty())return;auto e=out.NewElement("curve");parent->InsertEndChild(e);
            e->SetAttribute("id",++id);e->SetAttribute("Closed","yes");e->SetAttribute("CurveType",129);
            e->SetAttribute("LineWidth",.1);e->SetAttribute("FillType","Solid");e->SetAttribute("MoleculeStudioFill",p.fillRGBA);
            e->SetAttribute("MoleculeStudioBrushFillOnly","yes");
            e->SetAttribute("color",color(p.fillRGBA));e->SetAttribute("FillColor",color(p.fillRGBA));if(end)e->SetAttribute("MoleculeStudioGradient",end);
            std::string vertices,controls;char buf[96];for(auto pt:p.points){snprintf(buf,sizeof(buf),"%.3f %.3f ",pt.x,pt.y);vertices+=buf;for(int j=0;j<3;j++)controls+=buf;}
            e->SetAttribute("MoleculeStudioPath",vertices.c_str());e->SetAttribute("CurvePoints",controls.c_str());
        };
        if(root->Attribute("background")&&strcmp(root->Attribute("background"),"transparent")){
            Tip bg;bg.ink=Tip::color(root->Attribute("background"),0xffffffff);
            append(outline({Vec2(0,0),Vec2(w,0),Vec2(w,h),Vec2(0,h)},bg,true,0),0);
        }
        for(auto m=root->FirstChildElement("mark");m;m=m->NextSiblingElement("mark")){
            Tip tip;tip.read(m);bool region=m->BoolAttribute("region");std::vector<Vec2> pts;
            std::istringstream coords(m->GetText()?m->GetText():"");double x,y;while(coords>>x>>y){Vec2 pt(x,y);if(pts.empty()||length(pt-pts.back())>.001)pts.push_back(pt);}
            auto paths=stroke(pts,tip,region,m->UnsignedAttribute("seed"));parent=page;
            if(paths.size()>1){parent=out.NewElement("group");parent->SetAttribute("Name","Brush stroke");parent->SetAttribute("id",++id);page->InsertEndChild(parent);}
            for(const auto& p:paths)append(p,region?tip.end:0);
        }
        FILE* output=_wfopen(target,L"wb");if(!output)throw std::runtime_error("Cannot create CDXML");
        auto saved=out.SaveFile(output,true);int closed=fclose(output);return saved==tinyxml2::XML_SUCCESS&&!closed?0:1;
    }catch(const std::exception& err){fprintf(stderr,"%s\n",err.what());return 1;}
}
}
