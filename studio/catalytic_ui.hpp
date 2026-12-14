#pragma once
#include "engine/catalytic.hpp"
#include "catalytic_dialog.hpp"
#include "cycle_studio.hpp"
bool App::editCycleNode(ObjectRef ref){
    if(ref.kind==ObjectKind::Arrow){
        auto tag=s.doc.extensions(ref).findValue(studio::catalytic::key());
        if(!tag||*tag!="cycle")return false;
        auto previous=s.selected;s.selected={ref};catalyticAction(0);
        if(s.selected.size()==1&&s.selected.front()==ref)s.selected=previous;
        return true;
    }
    if(ref.kind==ObjectKind::Bond){auto b=s.doc.bonds().alive(ref.id);if(!b)return false;ref=cycle_editor::atom(b->beginAtom);}
    if(ref.kind!=ObjectKind::Atom||cycle_editor::Graph(s.doc).loop(ref.id).empty())return false;
    auto previous=s.selected;s.selected={ref};catalyticAction(0);
    if(s.selected.size()==1&&s.selected.front()==ref)s.selected=previous;
    return true;
}
void App::catalyticAction(int action){
    using namespace studio::catalytic;if(textEditor.active&&!finishText(true))return;
    auto refs=studioio::expanded(s.doc,s.selected);std::vector<ObjectId> nodes;std::set<ObjectId> visited;std::vector<ObjectId> arrowsSelected;
    for(auto ref:refs)if(ref.kind==ObjectKind::Atom&&!visited.count(ref.id)){auto part=component(s.doc,ref.id);for(auto x:part)if(x.kind==ObjectKind::Atom)visited.insert(x.id);nodes.push_back(ref.id);}else if(ref.kind==ObjectKind::Arrow)arrowsSelected.push_back(ref.id);
    if(action==0||action==1){
        try{
            cycle_editor::Editor editor(*this);auto& plan=editor.plan;
            cycle_editor::Graph graph(s.doc);
            std::vector<cycle_editor::Graph::Edge> loop;
            if(nodes.empty()&&arrowsSelected.size()==1)for(auto& pair:graph.cycle)if(pair.second.id==arrowsSelected.front()){nodes.push_back(pair.first);editor.edgeSelected=true;}
            for(auto id:nodes){
                loop=graph.loop(id);
                if(!loop.empty())break;
            }
            // Reopen the whole tree even when the double-click was in a child ring.
            std::set<ObjectId> seen;
            while(!loop.empty()&&seen.insert(loop.front().id).second){
                ObjectId parent=kInvalidObjectId;
                for(auto& branch:graph.branches)if(!branch.second.incoming)
                    for(auto edge:loop)if(branch.second.to==edge.from)parent=branch.first;
                if(parent==kInvalidObjectId)break;
                auto upper=std::find_if(graph.cycle.begin(),graph.cycle.end(),[&](const std::pair<const ObjectId,cycle_editor::Graph::Edge>& e){return e.second.id==parent;});
                if(upper==graph.cycle.end())break;
                loop=graph.loop(upper->first);
            }
            if(!loop.empty()){
                auto first=std::min_element(loop.begin(),loop.end(),[&](const cycle_editor::Graph::Edge& a,const cycle_editor::Graph::Edge& b){
                    return center(s.doc,a.from).y<center(s.doc,b.from).y;
                });
                std::rotate(loop.begin(),first,loop.end());
                plan.load(s.doc,graph,loop,0);
                if(nodes.size()==1)editor.index=std::max(0,plan.focusNode(graph.roots.at(nodes[0])));
            }else{
                if(nodes.size()>12)throw std::runtime_error("请选择不超过 12 个独立结构。");
                auto& ring=plan.rings[0];ring.cw=action==0;
                plan.origin=s.view().center;
                if(!nodes.empty()){
                    plan.origin=Vec2();for(auto id:nodes)plan.origin=plan.origin+center(s.doc,id);
                    plan.origin=plan.origin*(1./nodes.size());
                    auto angle=[&](ObjectId id){auto v=center(s.doc,id)-plan.origin;double x=std::atan2(v.y,v.x)+1.570796326794897;return x<0?x+6.283185307179586:x;};
                    std::sort(nodes.begin(),nodes.end(),[&](ObjectId a,ObjectId b){return angle(a)<angle(b);});
                    ring.steps.resize(std::max(size_t(3),nodes.size()));
                    for(size_t j=0;j<nodes.size();++j)ring.steps[j].core=cycle_editor::Item::capture(s.doc,nodes[j],true);
                }
            }
            graphics::ShapeParams frame;
            if(catalyticShape!=kInvalidObjectId&&catalyticEllipse(ObjectRef(ObjectKind::Arrow,catalyticShape),&frame)){
                auto& ring=plan.rings[0];ring.fixed=true;ring.rx=length(frame.frame.axisU);ring.ry=length(frame.frame.axisV);
                ring.rotation=std::atan2(frame.frame.axisU.y,frame.frame.axisU.x);
                plan.origin=frame.frame.centre;plan.shape=catalyticShape;
            }
            if(!editor.show())return;
            auto made=std::make_shared<std::vector<ObjectRef>>();
            auto e=s.submit(Command("编辑机理循环",kInvalidateStructure|kInvalidateGeometry|kInvalidateAppearance,[plan,made](CommandContext& c){
                try{
                    made->clear();plan.clean(c.document);plan.layout(c.document,0,plan.origin,*made);
                    return CommandResult::success();
                }catch(const std::exception& e){return CommandResult::fail(ErrorCode::InvalidArgument,e.what());}
            }),"编辑机理循环");
            if(e.ok()){s.selected=*made;s.activateCommand("chooseSelectionTool_Marquee");}
            status=e.ok()?"循环已应用。选择工具下双击中间体可继续编辑。":e.message;
        }catch(const std::exception& e){status=e.what();}
    }else if(action==2||action==3){
        if(arrowsSelected.size()!=1||nodes.size()>1){status="请选择一根循环箭头，可同时选中一个独立试剂结构；只选箭头时会插入 R 占位基团。";invalidate();return;}
        auto edge=arrowsSelected[0];if(!s.doc.extensions(ObjectRef(ObjectKind::Arrow,edge)).findValue(key())){status="请选择由催化循环工具生成的箭头。";invalidate();return;}
        arrows::ArrowParams p;bool valid=false;arrows::readArrow(s.doc,edge,&p,&valid);if(!valid)return;
        for(auto id:nodes)if(component(s.doc,id)==component(s.doc,p.electronSource.id)||component(s.doc,id)==component(s.doc,p.electronTarget.id)){status="请选择循环外独立的试剂或产物。";invalidate();return;}
        auto spot=point(s.doc,ObjectRef(ObjectKind::Arrow,edge));auto d=p.end-p.begin;auto normal=Vec2(d.y,-d.x)*(1/std::max(1.,length(d)));Vec2 place=spot+normal*(action==2?65:85);
        auto made=std::make_shared<ObjectId>(kInvalidObjectId);auto e=s.submit(Command(action==2?"加入循环试剂":"放出循环产物",kInvalidateStructure|kInvalidateGeometry,[nodes,edge,place,action,made](CommandContext& c){ObjectId atom=nodes.empty()?kInvalidObjectId:nodes.front();Error e;if(atom==kInvalidObjectId){e=c.document.addAtom(place,6,&atom);if(!e.ok())return CommandResult::fail(e.code,e.message);auto sem=c.document.atoms().alive(atom)->semantics;sem.nodeType=uint8_t(NodeType::Query);sem.showLabel=true;sem.implicitHydrogens=0;c.document.setAtomSemantics(atom,sem);c.document.setAtomLabel(atom,"R");}
            auto a=ObjectRef(ObjectKind::Atom,atom),b=ObjectRef(ObjectKind::Arrow,edge);e=link(c.document,action==2?a:b,action==2?b:a,action==2?"in":"out",action==2?.3:-.3,made.get());return e.ok()?CommandResult::success():CommandResult::fail(e.code,e.message);}),"循环支线");if(e.ok())s.selected={ObjectRef(ObjectKind::Arrow,*made)};status=e.ok()?"支线已连接；R 可用普通原子编辑修改。拖动试剂或循环中间体，连接自动跟随。":e.message;
    }else if(action==4){
        ObjectId selected=kInvalidObjectId;for(auto r:refs)if(r.kind==ObjectKind::Atom){auto a=s.doc.atoms().alive(r.id);if(a&&studio::metal_labels::find(s.doc.atomLabel(r.id).empty()?elementSymbol(a->element):s.doc.atomLabel(r.id)).valid()){if(selected!=kInvalidObjectId){status="请只选择一个金属中心。";invalidate();return;}selected=r.id;}}
        if(!refs.empty()&&selected==kInvalidObjectId){status="请选择一个金属原子，或清空选区插入新配合物。";invalidate();return;}
        CycleFields f;f.title=L"金属中心与配体";f.metal=CatalyticMetal::read(s.doc,selected);if(!f.show(h))return;
        auto made=std::make_shared<ObjectId>(selected);auto location=s.view().center;auto cfg=f.metal;
        auto e=s.submit(Command("编辑金属配体",kInvalidateStructure|kInvalidateGeometry|kInvalidateAppearance,[made,location,cfg](CommandContext& c){try{*made=cfg.apply(c.document,*made,location);return CommandResult::success();}catch(const std::exception& e){return CommandResult::fail(ErrorCode::InvalidArgument,e.what());}}),"金属配体");
        if(e.ok()){s.selected={ObjectRef(ObjectKind::Atom,*made)};s.activateCommand("chooseSelectionTool_Marquee");}status=e.ok()?"金属、配体与显示格式已更新；可右键收起或展开。":e.message;
    }updateInfo();invalidate();
}
bool App::catalyticEllipse(ObjectRef ref,graphics::ShapeParams* out){
    if(ref.kind!=ObjectKind::Arrow)return false;graphics::ShapeParams p;bool valid=false;auto e=graphics::readShape(s.doc,ref.id,&p,&valid);if(!e.ok()||!valid||(p.form!=graphics::ShapeForm::Circle&&p.form!=graphics::ShapeForm::Oval))return false;if(out)*out=p;return true;
}
bool App::catalyticFold(bool expand){
    auto refs=studioio::expanded(s.doc,s.selected);std::vector<ObjectId> ids;for(auto r:refs)if(r.kind==ObjectKind::Atom){auto& b=s.doc.extensions(r);if(b.findValue(CatalyticMetal::attr("Metal"))){bool compact=b.findValue("studio.compound.fragment")!=nullptr;if(compact==expand&&(!s.doc.incidentBonds(r.id).empty()||compact))ids.push_back(r.id);}}
    if(ids.empty())return false;
    auto e=s.submit(Command(expand?"展开金属配合物":"收起金属配合物",kInvalidateStructure|kInvalidateGeometry|kInvalidateAppearance,[ids,expand](CommandContext& c){try{for(auto id:ids)CatalyticMetal::fold(c.document,id,expand);return CommandResult::success();}catch(const std::exception& e){return CommandResult::fail(ErrorCode::InvalidArgument,e.what());}}),"配合物显示");
    if(e.ok()){s.selected.clear();for(auto id:ids)s.selected.emplace_back(ObjectKind::Atom,id);}status=e.ok()?(expand?"已展开真实配体结构":"已收起配合物；原结构和颜色保留，可右键展开"):e.message;updateInfo();invalidate();return true;
}
