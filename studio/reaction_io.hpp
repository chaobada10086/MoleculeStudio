#pragma once
static std::wstring exchangePath(HWND owner,bool save,const wchar_t* filters,const wchar_t* suffix,DWORD* type=nullptr){
    wchar_t path[32768]={};OPENFILENAMEW f={};f.lStructSize=sizeof(f);f.hwndOwner=owner;
    f.lpstrFile=path;f.nMaxFile=32768;f.lpstrFilter=filters;f.lpstrDefExt=suffix;f.nFilterIndex=1;
    f.Flags=OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR|(save?OFN_OVERWRITEPROMPT:OFN_FILEMUSTEXIST);
    if(!(save?studio_i18n::saveFileName(&f):studio_i18n::openFileName(&f)))return {};
    if(type)*type=f.nFilterIndex;
    return path;
}
static std::string selectionSvg(Session& s){
    auto refs=studioio::expanded(s.doc,s.selected,true);
    render::Scene scene;
    for(const auto& p:s.scene.primitives())if(refs.count(p.source)){
        if(p.text.compare(0,10,"CDXML-EMF:")==0)throw std::runtime_error("选区包含暂不支持的嵌入图像");
        scene.add(p);
    }
    if(scene.empty())throw std::runtime_error("选区没有可绘制的内容");
    auto b=scene.bounds();double w=std::max(1.,b.width()+4),h=std::max(1.,b.height()+4);
    auto view=s.renderView;view.clipEnabled=false;view.widthPx=w;view.heightPx=h;
    view.transform.center=b.min-Vec2(2,2);view.transform.viewportCenter=Vec2();view.transform.scale=view.transform.dpiScale=1;
    render::Batcher batcher;render::Batch batch;
    batcher.sync(scene,view,nullptr,nullptr,true);batcher.buildBatch(scene,view,true,&batch,nullptr,true,false);
    std::ostringstream out;out.imbue(std::locale::classic());out.precision(9);
    out<<"<svg xmlns=\"http://www.w3.org/2000/svg\" width=\""<<w<<"pt\" height=\""<<h<<"pt\" viewBox=\"0 0 "<<w<<" "<<h<<"\">\n";
    for(auto& run:batch.triangleRanges){
        auto& p=scene.primitives().at(run.primitiveIndex);auto color=render::resolvePaint(run.rgba);
        char rgb[8];std::snprintf(rgb,sizeof(rgb),"#%06x",unsigned(color>>8));
        bool contour=render::directContourPrimitive(p);
        out<<"<path fill=\""<<rgb<<"\" fill-opacity=\""<<double(color&255)/255<<"\" fill-rule=\""<<(contour?"evenodd":"nonzero")<<"\" d=\"";
        auto loop=[&](const std::vector<Vec2>& points){
            for(size_t i=0;i<points.size();++i){auto pt=view.transform.toDevice(points[i]);out<<(i?"L":"M")<<pt.x<<" "<<pt.y;}
            if(!points.empty())out<<"Z";
        };
        if(contour){if(p.subpaths.empty())loop(p.points);else for(auto& sub:p.subpaths)loop(sub.points);}
        else for(int i=0;i+2<run.count;i+=3){
            const auto* v=&batch.triangleVertices.at((run.first+i)*2);
            int j=((v[2]-v[0])*(v[5]-v[1])<(v[3]-v[1])*(v[4]-v[0]))?4:2;
            out<<"M"<<v[0]<<" "<<v[1]<<"L"<<v[j]<<" "<<v[j+1]<<"L"<<v[6-j]<<" "<<v[7-j]<<"Z";
        }
        out<<"\"/>\n";
    }
    out<<"</svg>";return out.str();
}
void App::exportSelectionSvg(){
    auto path=exchangePath(h,true,L"SVG (*.svg)\0*.svg\0",L"svg");if(path.empty())return;
    try{auto e=persistence::writeFileAtomic(U(path),selectionSvg(s));if(!e.ok())throw std::runtime_error(e.message);status="已导出选区 SVG";}
    catch(const std::exception& ex){studio_i18n::messageBox(h,W(ex.what()).c_str(),L"导出选区",MB_OK|MB_ICONWARNING);}
}
static std::vector<yieldcalc::Row> reactionRows(Session& s){
    auto chosen=s.selected;
    auto axis=[&](const std::vector<ObjectRef>& selection,arrows::ArrowParams& arrow){
        int count=0;for(auto ref:studioio::expanded(s.doc,selection))if(ref.kind==ObjectKind::Arrow){
            arrows::ArrowParams candidate;bool ok=false;
            if(arrows::readArrow(s.doc,ref.id,&candidate,&ok).ok()&&ok&&!arrows::isMechanismArrow(candidate)&&!candidate.virtualBond){arrow=candidate;++count;}
        }return count;
    };
    arrows::ArrowParams arrow;
    if(axis(chosen,arrow)!=1)throw std::runtime_error("请框选一步反应的结构和一支反应箭头");
    if(chosen.size()==1&&chosen.front().kind==ObjectKind::Arrow){
        chosen=s.all();
        if(axis(chosen,arrow)!=1)throw std::runtime_error("多步反应请框选本步所用的结构和反应箭头");
    }
    auto rows=yieldcalc::collect(s,chosen);
    rows.erase(std::remove_if(rows.begin(),rows.end(),[&](const yieldcalc::Row& row){
        if(row.refs.empty())return true;
        auto ref=row.refs.front();
        return ref.kind==ObjectKind::Text&&s.doc.texts().alive(ref.id)->role==TextRole::TableCell;
    }),rows.end());
    auto dir=arrow.end-arrow.begin;double squared=dot(dir,dir);
    if(squared<1e-8)throw std::runtime_error("箭头长度无效");
    for(auto& row:rows){
        double along=dot((row.bounds.min+row.bounds.max)*.5-arrow.begin,dir)/squared;
        if(arrow.head.atBegin&&!arrow.head.atEnd)along=1-along;
        row.role=along<=0?0:along>=1?2:1;
    }
    return rows;
}
static Error readReactionDocument(HWND owner,const std::string& path,Document& doc){
    try{std::string xml;
        if(!chemservice::run(owner,chemservice::read(W(path)),"chemical/x-mdl-rxnfile","text/xml","import-rxn",&xml))
            return Error(ErrorCode::ParseError,xml);
        Document imported;
        auto e=persistence::readCdxml(xml,imported);
        if(e.ok()){studioio::readPage(xml,imported);e=studioio::readArrows(xml,imported);}
        if(e.ok())doc=std::move(imported);
        return e;
    }catch(const std::exception& e){return Error(ErrorCode::IoError,e.what());}
}
void App::reactionFile(bool exporting){
    try{
        if(!exporting){
            auto path=exchangePath(h,false,L"MDL RXN (*.rxn)\0*.rxn\0",L"rxn");
            if(path.empty())return;
            if(host){host->newTab(U(path));return;}
            Session src;auto e=readReactionDocument(h,U(path),src.doc);if(!e.ok())throw std::runtime_error(e.message);
            src.refresh();e=s.submit(Command("导入 RXN",kInvalidateStructure|kInvalidateGeometry,[&](CommandContext& c){
                auto added=studioio::append(src.doc,c.document,src.all(),Vec2(),nullptr);
                return added.ok()?CommandResult::success():CommandResult::fail(added.code,added.message);
            }),"导入 RXN");if(!e.ok())throw std::runtime_error(e.message);s.fit();invalidate();return;
        }
        std::ostringstream input;input<<"<reaction>";
        for(auto& row:reactionRows(s)){
            if(row.refs.front().kind==ObjectKind::Text)
                throw std::runtime_error("RXN 需要明确的分子结构。请将选中的分子式文字转为结构，或仅框选所需结构和反应箭头。");
            std::string xml;auto e=studioio::exportXml(row.preview->doc,&xml);if(!e.ok())throw std::runtime_error(e.message);
            auto pos=xml.find("<CDXML");if(pos==std::string::npos)throw std::runtime_error("无法读取结构");
            input<<"<component role=\""<<row.role<<"\">"<<xml.substr(pos)<<"</component>";
        }
        input<<"</reaction>";DWORD type=1;
        auto path=exchangePath(h,true,L"RXN V3000 (*.rxn)\0*.rxn\0RXN V2000 (*.rxn)\0*.rxn\0",L"rxn",&type);if(path.empty())return;
        std::string result;if(!chemservice::run(h,input.str(),"text/xml","chemical/x-mdl-rxnfile",type==1?"export-rxn3000":"export-rxn2000",&result))throw std::runtime_error(result);
        auto e=persistence::writeFileAtomic(U(path),result);if(!e.ok())throw std::runtime_error(e.message);status="已导出反应";
    }catch(const std::exception& ex){studio_i18n::messageBox(h,W(ex.what()).c_str(),L"RXN 反应",MB_OK|MB_ICONWARNING);}
}

#include "charge_table.hpp"
static ObjectId insertChargeTable(Session& s,const std::vector<yieldcalc::Row>& rows,double base){
    ObjectId table=kInvalidObjectId;auto box=studioio::selectionBounds(s);
    for(const auto& row:rows){box.add(row.bounds.min);box.add(row.bounds.max);}
    auto e=s.submit(Command("插入投料表",kInvalidateStructure|kInvalidateGeometry,[&](CommandContext& ctx){
        auto& doc=ctx.document;r62::graphics::TableGrid grid;
        grid.rowHeights.assign(rows.size()+1,20);grid.columnWidths={64,100,80,55,80,120};
        auto at=Vec2(box.min.x,box.max.y+25);grid.frame=Box(at,at+Vec2(499,20*grid.rowHeights.size()));grid.borderWidth=.6;
        auto result=r62::graphics::createTable(doc,grid,&table);
        auto put=[&](int r,int c,const std::string& text){if(result.ok())result=r62::graphics::setCellText(doc,table,r,c,text,10);};
        const char* header[]={"角色","分子式","分子量","当量","用量 (mmol)","质量 / 理论量 (mg)"};
        for(int c=0;c<6;++c)put(0,c,header[c]);
        std::ostringstream links;
        for(size_t i=0;i<rows.size()&&result.ok();++i){
            auto& row=rows[i];auto& bag=doc.extensions(row.refs.front());
            auto guid=bag.findValue(chargegrid::anchor);
            if(!guid){
                GUID uuid;wchar_t buffer[40]={};
                if(FAILED(CoCreateGuid(&uuid))||!StringFromGUID2(uuid,buffer,40))return CommandResult::fail(ErrorCode::IoError,"无法生成结构关联");
                bag.set(chargegrid::anchor,U(buffer));guid=bag.findValue(chargegrid::anchor);
            }
            links<<*guid<<' ';put(i+1,0,row.role==0?"反应物":row.role==1?"试剂":"产物");
            put(i+1,3,chargegrid::number(row.coefficient));if(i==0)put(1,4,chargegrid::number(base));
        }
        if(result.ok()){doc.extensions({ObjectKind::Table,table}).set(chargegrid::links,links.str());result=chargegrid::recalculate(doc,table);}
        return result.ok()?CommandResult::success():CommandResult::fail(result.code,result.message);
    }),"插入投料表");
    if(!e.ok())throw std::runtime_error(e.message);
    return table;
}
void App::chargeTable(ObjectId existing){
    if(existing!=kInvalidObjectId){
        tableEditor.attach(&s,existing,1,4);tableEditor.show(h);return;
    }
    try{
        auto rows=reactionRows(s);
        std::stable_sort(rows.begin(),rows.end(),[](const yieldcalc::Row& a,const yieldcalc::Row& b){return a.role<b.role;});
        if(rows.empty()||rows.front().role!=0||rows.size()>99)throw std::runtime_error("请选择包含基准反应物的一步反应（最多 99 种物质）");
        double base=1;
        if(!NumberDialog::show(h,L"插入投料表",L"第一种反应物的用量（mmol）",1,&base,0.00000001,1e10))return;
        auto table=insertChargeTable(s,rows,base);
        s.selected={{ObjectKind::Table,table}};status="投料表已插入。修改第一种反应物的 mmol 或任一行的当量可重新计算。";invalidate();
    }catch(const std::exception& ex){studio_i18n::messageBox(h,W(ex.what()).c_str(),L"投料表",MB_OK|MB_ICONWARNING);}
}
