#include "ring_area.hpp"
static ringarea::Edges ringAt(const Document& doc,Vec2 point){
    ringarea::Edges best,edges;std::set<ObjectId> seen;double smallest=1e100;
    int budget=50000;
    std::function<void(ObjectId,ObjectId)> walk=[&](ObjectId first,ObjectId here){
        if(--budget<0)return;
        seen.insert(here);
        for(auto id:doc.incidentBonds(here)){
            auto b=doc.bonds().alive(id);
            auto next=b->beginAtom==here?b->endAtom:b->beginAtom;
            if(next<first||edges.count(id))continue;
            edges.insert(id);
            if(next==first&&edges.size()>=3){
                std::vector<Vec2> pts;
                if(ringarea::polygon(doc,edges,pts)){
                    bool inside=false;double area=0;auto a=pts.back()-point;
                    for(auto pt:pts){auto v=pt-point;
                        if((a.y>0)!=(v.y>0)&&a.x-a.y*(v.x-a.x)/(v.y-a.y)>0)inside=!inside;
                        area+=a.x*v.y-a.y*v.x;a=v;}
                    if(inside&&std::abs(area)<smallest){smallest=std::abs(area);best=edges;}
                }
            }else if(!seen.count(next)&&edges.size()<8)walk(first,next);
            edges.erase(id);
        }
        seen.erase(here);
    };
    for(auto& a:doc.atoms().records())if(a.isAlive()&&std::hypot(a.position.x-point.x,a.position.y-point.y)<5*doc.defaultBondLength())walk(a.id,a.id);
    return best;
}
void App::vectorFill(bool ring){
    if(!ring&&s.selected.empty()){MessageBoxW(h,L"请先选中闭合图案或曲线。给芳香环上色请选择「环填色」。",L"渐变色填充",MB_OK);return;}
    HMENU menu=CreatePopupMenu();POINT pos;GetCursorPos(&pos);
    if(ring)AppendMenuW(menu,MF_STRING,1,L"纯色…");
    AppendMenuW(menu,MF_STRING,2,L"自定义渐变（先选左色，再选右色）…");
    AppendMenuW(menu,MF_STRING,3,L"浅蓝 → 紫色");
    AppendMenuW(menu,MF_STRING,4,L"浅黄 → 珊瑚红");
    AppendMenuW(menu,MF_STRING,5,L"薄荷绿 → 湖蓝");
    AppendMenuW(menu,MF_STRING,6,L"移除填充");
    int choice=TrackPopupMenu(menu,TPM_RETURNCMD,pos.x,pos.y,0,h,nullptr);DestroyMenu(menu);if(!choice)return;
    uint32_t start=0xBDEBFFFF,end=0xA88AEFFF;
    RECT anchor={pos.x,pos.y,pos.x+1,pos.y+1};
    const char* cmdName=ring?"@ringFill":"@gradientFill";
    for(const auto& group:visibleGroups()){
        bool matched=false;
        for(const auto& b:group.items){
            if(b.cmd==cmdName&&b.r.X>=0){
                POINT tl={int(std::floor(b.r.X*scale)),int(std::floor(b.r.Y*scale))};
                POINT br={int(std::ceil(b.r.GetRight()*scale)),int(std::ceil(b.r.GetBottom()*scale))};
                ClientToScreen(h,&tl);ClientToScreen(h,&br);
                anchor={tl.x,tl.y,br.x,br.y};
                matched=true;break;
            }
        }
        if(matched)break;
    }
    auto pick=[&](uint32_t& ink,const wchar_t* caption){
        studio_ui::ColorPickerOptions opts;
        opts.owner=h;
        opts.title=caption;
        opts.initialColor=ink;
        opts.hasAnchorRect=true;
        opts.anchorRect=anchor;
        auto res=studio_ui::pickColor(opts);
        if(res.action!=studio_ui::ColorPickerAction::ColorSelected)return false;
        ink=(res.color&0xFFFFFF00u)|255u;
        return true;
    };
    if(choice==1){if(!pick(start,L"颜色"))return;end=0;}
    else if(choice==2){if(!pick(start,L"起点色"))return;if(!pick(end,L"终点色"))return;}
    if(choice==4){start=0xFFEDAAFF;end=0xFF847AFF;}
    if(choice==5){start=0xB8F4D4FF;end=0x50BDE5FF;}
    if(choice==6)start=end=0;
    if(ring){ringBrush=true;ringStart=start;ringEnd=end;SetFocus(canvas);status="单击环内填色 · 可连续填色 · Esc 或右键退出";invalidate();return;}
    gradientInk=end;applyShapeFill(start?start:shapeFill,start!=0);gradientInk=0;
}
