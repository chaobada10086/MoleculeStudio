// Transient signal assignments. Row identity, never rounded ppm, links each view.
struct HoverArea { int row; RectF bounds; };
struct AssignmentBox { int row; Box ink; };
std::vector<HoverArea> chartHits,structureHits;
std::vector<AssignmentBox> assignmentBoxes;
int hoverRow=-1;
HWND hoverSource=nullptr;

void resetHover(){
    hoverRow=-1;hoverSource=nullptr;chartHits.clear();structureHits.clear();
}
// The pink band extends past the final column. LVM_REDRAWITEMS only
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
    if(cd->nmcd.dwDrawStage!=CDDS_ITEMPREPAINT||int(cd->nmcd.dwItemSpec)!=hoverRow)return CDRF_DODEFAULT;
    RECT row;ListView_GetItemRect(list,hoverRow,&row,LVIR_BOUNDS);RECT client;GetClientRect(list,&client);row.right=client.right;
    HDC dc=cd->nmcd.hdc;int state=SaveDC(dc);
    SetDCBrushColor(dc,RGB(255,198,226));FillRect(dc,&row,(HBRUSH)GetStockObject(DC_BRUSH));
    RECT mark=row;mark.right=mark.left+px(3);SetDCBrushColor(dc,RGB(193,19,103));FillRect(dc,&mark,(HBRUSH)GetStockObject(DC_BRUSH));
    SetBkMode(dc,TRANSPARENT);SetTextColor(dc,RGB(85,9,48));SelectObject(dc,font);
    int count=Header_GetItemCount(ListView_GetHeader(list));
    for(int col=0;col<count;++col){
        RECT cell;ListView_GetSubItemRect(list,hoverRow,col,LVIR_BOUNDS,&cell);
        if(col==0)cell.right=cell.left+ListView_GetColumnWidth(list,0);
        cell.left+=px(4);cell.right-=px(3);
        wchar_t buf[1024]={};LVITEMW item={};item.iSubItem=col;item.pszText=buf;item.cchTextMax=1024;
        SendMessageW(list,LVM_GETITEMTEXTW,hoverRow,(LPARAM)&item);
        DrawTextW(dc,buf,-1,&cell,DT_LEFT|DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX);
    }
    RestoreDC(dc,state);return CDRF_SKIPDEFAULT;
}
void collectAssignmentBoxes(){
    assignmentBoxes.clear();
    if(!structure)return;
    for(const auto& atom:structure->doc.atoms().records())if(atom.isAlive()){
        const auto* data=structure->doc.extensions(ObjectRef(ObjectKind::Atom,atom.id)).findValue("studio.atom.tags");
        if(!data)continue;
        tinyxml2::XMLDocument xml;if(xml.Parse(data->c_str())!=tinyxml2::XML_SUCCESS||!xml.RootElement())continue;
        for(auto tag=xml.RootElement()->FirstChildElement("tag");tag;tag=tag->NextSiblingElement("tag")){
            int row=tag->IntAttribute("predictionRow",-1);auto s=tag->FirstChildElement("s");
            if(row<0||size_t(row)>=peaks.size()||!s||!s->GetText())continue;
            TextRun run;run.utf8=s->GetText();run.size=s->DoubleAttribute("size");run.fontName=structure->doc.defaultFont();
            text::LayoutOptions options;options.defaultFont=run.fontName;options.triangulateGlyphs=false;text::RichLayout layout;
            if(!text::layoutRichText({run},Vec2(),options,&structure->glyphs,&layout).ok())continue;
            Box ink=layout.metrics.inkBox;if(ink.empty())continue;
            Vec2 offset=atom.position+Vec2(tag->DoubleAttribute("dx"),tag->DoubleAttribute("dy")-layout.metrics.firstBaseline);
            ink.min=ink.min+offset;ink.max=ink.max+offset;assignmentBoxes.push_back({row,ink});
        }
    }
}
void assignmentOverlay(Graphics& g,RectF rect,const r62::core::ViewTransform& transform){
    structureHits.clear();
    RectF body(rect.X,rect.Y+22,rect.Width,rect.Height-22);
    auto save=g.Save();g.SetClip(body,CombineModeIntersect);
    Pen border(Color(220,32,122),1.6f);
    for(const auto& box:assignmentBoxes){
        auto a=transform.toDevice(box.ink.min),b=transform.toDevice(box.ink.max);
        RectF area(body.X+float(a.x)-3,body.Y+float(a.y)-2,float(b.x-a.x)+6,float(b.y-a.y)+4);
        if(!area.Intersect(body))continue;
        structureHits.push_back({box.row,area});
        if(!paintingBase&&box.row==hoverRow)g.DrawRectangle(&border,area);
    }
    g.Restore(save);
}
void collectChartLine(int row,float x,float top,float bottom,float left,float right){
    if(row<0||x<left||x>right||bottom<=top)return;
    float x1=std::max(left,x-5.f),x2=std::min(right,x+5.f);
    chartHits.push_back({row,RectF(x1,top,x2-x1,bottom-top)});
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
        Pen border(Color(220,32,122),1.6f);g.DrawRectangle(&border,frame);
    }
}
