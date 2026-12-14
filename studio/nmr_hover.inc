// Transient signal assignments. Row identity, never rounded ppm, links each view.
struct HoverArea { int row; RectF bounds; std::string text; int sourceAtom; };
struct AssignmentBox { int row; Box ink; std::string text; int sourceAtom; Vec2 anchor; Box body; };
std::vector<HoverArea> chartHits,structureHits;
std::vector<AssignmentBox> assignmentBoxes;
// Keep the annotated session intact for reports. In the interactive view the
// labels and leaders are laid out together in screen coordinates.
std::shared_ptr<Session> bareStructure;
int hoverRow=-1;
HWND hoverSource=nullptr;

void resetHover(){
    hoverRow=-1;hoverSource=nullptr;chartHits.clear();structureHits.clear();
}
// Highlight spans past the final column. LVM_REDRAWITEMS only
// invalidates the columns, so explicitly repaint the whole row on leave.
void repaintHoverRow(int row){
    RECT line,client;
    if(row<0||!ListView_GetItemRect(list,row,&line,LVIR_BOUNDS))return;
    GetClientRect(list,&client);line.left=0;line.right=client.right;
    InvalidateRect(list,&line,TRUE);
}
void setHover(HWND from,int row){
    hoverSource=from;
    if(row==hoverRow)return;
    int old=hoverRow;hoverRow=row;
    if(list){
        repaintHoverRow(old);
        if(row>=0){
            if(from!=list)ListView_EnsureVisible(list,row,FALSE);
            repaintHoverRow(row);
        }
    }
    if(window){invalidatePreview(window,1);invalidatePreview(window,2);}
}
static int hitRow(const std::vector<HoverArea>& areas,PointF point){
    int row=-1;double best=1e30;
    for(const auto& area:areas)if(area.bounds.Contains(point)){
        double distance=std::abs(point.X-area.bounds.X-area.bounds.Width*.5);
        if(distance<best){best=distance;row=area.row;}
    }
    return row;
}
static void trackLeave(HWND h){
    TRACKMOUSEEVENT track={sizeof(track),TME_LEAVE,h,0};TrackMouseEvent(&track);
}
static LRESULT CALLBACK listHoverProc(HWND h,UINT msg,WPARAM w,LPARAM l,UINT_PTR id,DWORD_PTR ref){
    auto* d=reinterpret_cast<NmrDialog*>(ref);
    if(msg==WM_MOUSEMOVE){LVHITTESTINFO hit={};hit.pt={GET_X_LPARAM(l),GET_Y_LPARAM(l)};
        int row=ListView_SubItemHitTest(h,&hit);d->setHover(h,row);trackLeave(h);}
    if(msg==WM_MOUSELEAVE&&d->hoverSource==h)d->setHover(nullptr,-1);
    if(msg==WM_NCDESTROY)RemoveWindowSubclass(h,listHoverProc,id);
    return DefSubclassProc(h,msg,w,l);
}
LRESULT drawHoverRow(NMLVCUSTOMDRAW* cd){
    if(cd->nmcd.dwDrawStage==CDDS_PREPAINT)return CDRF_NOTIFYITEMDRAW;
    if(cd->nmcd.dwDrawStage!=CDDS_ITEMPREPAINT)return CDRF_DODEFAULT;
    const int itemRow=int(cd->nmcd.dwItemSpec);
    if(itemRow<0||size_t(itemRow)>=peaks.size())return CDRF_DODEFAULT;
    RECT row;if(!ListView_GetItemRect(list,itemRow,&row,LVIR_BOUNDS))return CDRF_DODEFAULT;
    RECT client;GetClientRect(list,&client);row.right=client.right;
    const bool selected=(ListView_GetItemState(list,itemRow,LVIS_SELECTED)&LVIS_SELECTED)!=0||itemRow==chartFocus;
    const bool hovered=itemRow==hoverRow;
    HDC dc=cd->nmcd.hdc;int state=SaveDC(dc);
    const Color acc=studio_ui::accent();
    const COLORREF bgColor=selected?RGB(228,239,255):hovered?RGB(240,246,255):RGB(255,255,255);
    SetDCBrushColor(dc,bgColor);FillRect(dc,&row,(HBRUSH)GetStockObject(DC_BRUSH));
    RECT sep=row;sep.top=std::max(row.top,row.bottom-1);
    SetDCBrushColor(dc,RGB(236,240,246));FillRect(dc,&sep,(HBRUSH)GetStockObject(DC_BRUSH));
    if(selected||hovered){
        RECT mark=row;mark.right=mark.left+px(3);
        SetDCBrushColor(dc,RGB(acc.GetR(),acc.GetG(),acc.GetB()));FillRect(dc,&mark,(HBRUSH)GetStockObject(DC_BRUSH));
    }
    SetBkMode(dc,TRANSPARENT);
    SetTextColor(dc,(selected||hovered)?RGB(22,45,86):RGB(34,48,59));
    SelectObject(dc,font);
    int count=Header_GetItemCount(ListView_GetHeader(list));
    for(int col=0;col<count;++col){
        RECT cell;ListView_GetSubItemRect(list,itemRow,col,LVIR_BOUNDS,&cell);
        if(col==0)cell.right=cell.left+ListView_GetColumnWidth(list,0);
        wchar_t buf[1024]={};LVITEMW item={};item.iSubItem=col;item.pszText=buf;item.cchTextMax=1024;
        SendMessageW(list,LVM_GETITEMTEXTW,itemRow,(LPARAM)&item);
        if(col==4){
            const auto& q=peaks[size_t(itemRow)].quality;
            Color pillFill=q=="good"?Color(255,220,252,231):q=="medium"?Color(255,254,243,199):Color(255,254,226,226);
            Color pillInk=q=="good"?Color(255,21,128,61):q=="medium"?Color(255,180,83,9):Color(255,185,28,28);
            Graphics g(dc);g.SetSmoothingMode(SmoothingModeAntiAlias);g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
            float scale=dpi/96.f;
            float pillH=std::min(float(cell.bottom-cell.top)-4*scale,20*scale);
            float pillY=cell.top+(cell.bottom-cell.top-pillH)*.5f;
            RectF measureBox;StringFormat sf;sf.SetFormatFlags(StringFormatFlagsNoWrap);
            Font* pf=studio_ui::cachedFont(11.f*scale,true);
            g.MeasureString(buf,-1,pf,PointF(0,0),&sf,&measureBox);
            float pillW=std::min(float(cell.right-cell.left)-8*scale,std::max(36*scale,measureBox.Width+14*scale));
            RectF pillRect(cell.left+4*scale,pillY,std::max(10.f,pillW),std::max(10.f,pillH));
            studio_ui::round(g,pillRect,pillH*.5f,pillFill);
            studio_ui::label(g,buf,pillRect,11.f*scale,pillInk,true,true,true);
            continue;
        }
        cell.left+=px(6);cell.right-=px(6);
        UINT align=(col==6)?DT_RIGHT:DT_LEFT;
        DrawTextW(dc,buf,-1,&cell,align|DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX);
    }
    RestoreDC(dc,state);return CDRF_SKIPDEFAULT;
}
static std::string formatAtomTagText(std::string raw){
    size_t pos=raw.find(": ");
    if(pos!=std::string::npos)raw.replace(pos,2," · ");
    return raw;
}
void collectAssignmentBoxes(){
    assignmentBoxes.clear();
    bareStructure.reset();
    if(!structure)return;
    auto bare=std::make_shared<Session>();
    bare->doc=structure->doc;
    const auto& bodies=r62::arrows::mechanismVisualBoxes(structure->doc);
    for(const auto& atom:structure->doc.atoms().records())if(atom.isAlive()){
        const auto* data=structure->doc.extensions(ObjectRef(ObjectKind::Atom,atom.id)).findValue("studio.atom.tags");
        if(!data)continue;
        tinyxml2::XMLDocument xml;if(xml.Parse(data->c_str())!=tinyxml2::XML_SUCCESS||!xml.RootElement())continue;
        std::vector<tinyxml2::XMLElement*> transient;
        for(auto tag=xml.RootElement()->FirstChildElement("tag");tag;tag=tag->NextSiblingElement("tag")){
            int row=tag->IntAttribute("predictionRow",-1);auto s=tag->FirstChildElement("s");
            if(row<0||size_t(row)>=peaks.size()||!s||!s->GetText())continue;
            TextRun run;run.utf8=s->GetText();run.size=s->DoubleAttribute("size");run.fontName=structure->doc.defaultFont();
            text::LayoutOptions options;options.defaultFont=run.fontName;options.triangulateGlyphs=false;text::RichLayout layout;
            if(!text::layoutRichText({run},Vec2(),options,&structure->glyphs,&layout).ok())continue;
            Box ink=layout.metrics.inkBox;if(ink.empty())continue;
            Vec2 offset=atom.position+Vec2(tag->DoubleAttribute("dx"),tag->DoubleAttribute("dy")-layout.metrics.firstBaseline);
            ink.min=ink.min+offset;ink.max=ink.max+offset;
            Box envelope(atom.position,atom.position);
            auto it=bodies.find(atom.id);
            if(it!=bodies.end()&&it->second.hasBody)envelope=r62::arrows::mechanismLabelEnvelope(it->second);
            assignmentBoxes.push_back({row,ink,formatAtomTagText(run.utf8),atom.sourceId,atom.position,envelope});
            transient.push_back(tag);
        }
        if(!transient.empty()){
            for(auto tag:transient)xml.RootElement()->DeleteChild(tag);
            tinyxml2::XMLPrinter out;xml.Print(&out);
            bare->doc.extensions(ObjectRef(ObjectKind::Atom,atom.id)).set("studio.atom.tags",out.CStr());
        }
    }
    if(!assignmentBoxes.empty()){bare->refresh();bareStructure=bare;}
}
void drawAtomPill(Graphics& g,RectF area,const std::string& text,bool active,bool coupled=false)const{
    float radius=std::min(8.5f,area.Height*.5f);
    Color fill=active?studio_ui::accent():Color(255,239,246,255);
    Color border=active?studio_ui::skinColors().strong:Color(255,191,219,254);
    Color inkColor=active?Color(255,255,255,255):Color(255,30,58,138);
    if(coupled){fill=Color(255,255,247,224);border=Color(255,202,138,4);inkColor=Color(255,133,77,14);}
    GraphicsPath path;studio_ui::roundPath(path,area,radius);
    SolidBrush brush(fill);g.FillPath(&brush,&path);
    Pen pen(border,1.f);g.DrawPath(&pen,&path);
    studio_ui::label(g,W(text),area,10.5f,inkColor,active,true,true);
}
void assignmentOverlay(Graphics& g,RectF rect,const r62::core::ViewTransform& transform){
    structureHits.clear();
    RectF body(rect.X+2,rect.Y+37,rect.Width-4,std::max(1.f,rect.Height-39));
    auto save=g.Save();g.SetClip(body,CombineModeIntersect);
    auto screen=[&](Box box){
        auto a=transform.toDevice(box.min),b=transform.toDevice(box.max);
        return RectF(body.X+float(a.x),body.Y+float(a.y),float(b.x-a.x),float(b.y-a.y));
    };
    std::vector<RectF> blocked;
    if(bareStructure)for(const auto& p:bareStructure->scene.primitives()){
        if(p.bounds.empty())continue;
        RectF obstacle=screen(p.bounds);
        obstacle.Inflate(5.f,5.f);
        if(body.IntersectsWith(obstacle))blocked.push_back(obstacle);
    }
    for(const auto& box:assignmentBoxes){
        RectF atom=screen(box.body);atom.Inflate(5.f,5.f);blocked.push_back(atom);
    }
    Pen leader(Color(255,136,151,173),1.f);
    for(const auto& box:assignmentBoxes){
        RectF preferred=screen(box.ink);
        RectF visible=preferred;
        if(!visible.Intersect(body))continue;
        RectF measured;
        StringFormat format;format.SetFormatFlags(StringFormatFlagsNoWrap);
        g.MeasureString(W(box.text).c_str(),-1,studio_ui::cachedFont(10.5f,true),PointF(0,0),&format,&measured);
        const float w=measured.Width+14.f,h=std::max(19.f,measured.Height+4.f);
        if(w+6>body.Width||h+6>body.Height)continue;
        auto pos=transform.toDevice(box.anchor);
        float x=body.X+float(pos.x),y=body.Y+float(pos.y);
        float cx=preferred.X+preferred.Width*.5f,cy=preferred.Y+preferred.Height*.5f;
        RectF area;
        float best=1.e30f;
        auto consider=[&](float u,float v){
            u=std::max(body.X+3.f,std::min(body.GetRight()-w-3.f,u-w*.5f));
            v=std::max(body.Y+3.f,std::min(body.GetBottom()-h-3.f,v-h*.5f));
            RectF candidate(u,v,w,h);
            float dx=u+w*.5f-cx,dy=v+h*.5f-cy;
            float ax=u+w*.5f-x,ay=v+h*.5f-y;
            float score=dx*dx+dy*dy+.3f*(ax*ax+ay*ay);
            if(score>=best)return;
            for(const auto& other:blocked)if(candidate.IntersectsWith(other))return;
            area=candidate;best=score;
        };
        consider(cx,cy);
        for(int ring=1;ring<=12&&best>0.f;++ring){
            float radius=ring*10.f;
            for(int k=0;k<24;++k){
                double angle=k*6.28318530718/24.;
                consider(cx+radius*float(cos(angle)),cy+radius*float(sin(angle)));
            }
            if(best<radius*radius)break;
        }
        if(best==1.e30f){
            // Dense layouts: use remaining free space, never paint over ink.
            for(float v=body.Y+h*.5f;v<body.GetBottom()+6;v+=6)
                for(float u=body.X+w*.5f;u<body.GetRight()+10;u+=10)consider(u,v);
        }
        if(best==1.e30f)continue;
        RectF reserved=area;reserved.Inflate(4.f,4.f);blocked.push_back(reserved);
        structureHits.push_back({box.row,area,box.text,box.sourceAtom});
        RectF atom=screen(box.body);atom.Inflate(3.f,3.f);
        float dx=area.X+w*.5f-x,dy=area.Y+h*.5f-y;
        auto fraction=[](float d,float extent){return std::abs(d)<.001f?1.e10f:extent/std::abs(d);};
        float start=std::min(fraction(dx,dx>0?atom.GetRight()-x:x-atom.X),
                             fraction(dy,dy>0?atom.GetBottom()-y:y-atom.Y));
        float end=1.f-std::min(fraction(dx,w*.5f),fraction(dy,h*.5f));
        if(start<end)g.DrawLine(&leader,x+dx*start,y+dy*start,x+dx*end,y+dy*end);
    }
    for(const auto& hit:structureHits)
        drawAtomPill(g,hit.bounds,hit.text,hit.row==chartFocus||(!paintingBase&&hit.row==hoverRow));
    g.Restore(save);
}
void collectChartLine(int row,float x,float top,float bottom,float left,float right){
    if(row<0||x<left||x>right||bottom<=top)return;
    float x1=std::max(left,x-5.f),x2=std::min(right,x+5.f);
    chartHits.push_back({row,RectF(x1,top,x2-x1,bottom-top),{},0});
}
RectF chartGroupFrame(float left,float top,float right,float bottom)const{
    RectF bounds;
    if(hoverRow<0||right-left<=2||bottom-top<=2)return bounds;
    for(const auto& hit:chartHits){
        if(hit.row!=hoverRow)continue;
        if(bounds.IsEmptyArea())bounds=hit.bounds;
        else{RectF joined;RectF::Union(joined,bounds,hit.bounds);bounds=joined;}
    }
    if(bounds.IsEmptyArea())return bounds;
    const float center=bounds.X+bounds.Width*.5f;
    const float half=std::max(20.f,bounds.Width*.5f+7.f);
    const float x1=std::max(left+1,center-half),x2=std::min(right-1,center+half);
    const float y=std::max(top+1,bounds.Y-5);
    return RectF(x1,y,x2-x1,bottom-y);
}
void drawChartGroupFrame(Graphics& g,float left,float top,float right,float bottom){
    if(paintingBase)return;
    const auto frame=chartGroupFrame(left,top,right,bottom);
    if(!frame.IsEmptyArea()){
        Color acc=studio_ui::accent();
        SolidBrush fill(Color(28,acc.GetR(),acc.GetG(),acc.GetB()));
        g.FillRectangle(&fill,frame);
        Pen border(acc,1.5f);g.DrawRectangle(&border,frame);
    }
}
