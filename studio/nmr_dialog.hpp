#include <thread>
#include <atomic>
#ifndef STUDIO_NMR_DIALOG_HPP
#define STUDIO_NMR_DIALOG_HPP
// Native result window. Proton multiplets use explicitly labelled assumptions.
struct NmrDialog {
    struct Peak {double ppm=0,h=0,partner=0;int splitN=-1;std::string atom,mult,reason,label,quality="rough";int predictionRow=-1;};
    std::vector<Peak> peaks;std::string formula,coverage,warning,engine="CSP5";bool fluorine=false,carbon=false,mapped=false,annotate=false;HWND owner=0,list=0;HFONT font=0;UINT dpi=96;
    HWND tabs=0,window=0;bool loading=false,embedded=false;int activeTab=0;
    std::function<void()> closePage;
    struct PredictionJob {std::atomic<bool> cancelled{false},finished{false};bool ok=false;int tab=0;std::string result;ULONGLONG start=GetTickCount64(),elapsed=0;uint64_t token=0;};
    std::shared_ptr<PredictionJob> predictionJobs[3];bool batchStarted=false;
    std::string failures[3],preparedWarnings[3];bool prepared[3]={false,false,false};
    std::shared_ptr<Session> cachedStructures[3];std::vector<Peak> cachedPeaks[3],cachedOriginalPeaks[3];
    void cancelPredictions(){for(auto& job:predictionJobs){if(job)job->cancelled=true;job.reset();}}
    bool pendingPredictions()const{for(const auto& job:predictionJobs)if(job)return true;return false;}
    std::function<bool(const std::string&,std::string*,const std::atomic<bool>*)> asyncPredictor;
    ~NmrDialog(){cancelPredictions();releaseSurface();if(font)DeleteObject(font);}
#ifdef MOLECULE_STUDIO_DX11
    std::unique_ptr<dx11::Renderer> structureRenderer;
#endif
    uint64_t structureFrames=0,chartFrames=0;bool legacyPreview=false;

    int solventIndex=1;double protonMHz=400;bool hzAxis=false;int chartFocus=-1;
    double chartZoom=1,chartCenter=0,structureZoom=1;Vec2 structurePan,panPress,panStart;double panChartCenter=0;int previewDrag=0;
    static const char* solventKey(int i){const char* keys[]={"unknown","cdcl3","dmso-d6","cd3od","acetone-d6","cd2cl2","c6d6","cd3cn","d2o","thf-d8","toluene-d8","dmf-d7"};return keys[std::max(0,std::min(11,i))];}
    static const wchar_t* solventName(int i){const wchar_t* names[]={L"未指定（默认 CDCl₃）",L"CDCl₃",L"DMSO-d₆",L"CD₃OD",L"Acetone-d₆",L"CD₂Cl₂",L"C₆D₆",L"CD₃CN",L"D₂O",L"THF-d₈",L"Toluene-d₈",L"DMF-d₇"};return names[std::max(0,std::min(11,i))];}
    double nucleusMHz()const{return protonMHz*(fluorine?.94094:carbon?.25145:1.);}
    std::string conditions()const{char text[180];snprintf(text,sizeof(text),"溶剂 %s · 仪器 ¹H %.2f MHz · 当前核约 %.2f MHz",U(solventName(solventIndex)).c_str(),protonMHz,nucleusMHz());return text;}
    void applyConditions(HWND h){
        wchar_t text[80]={};studio_i18n::getWindowText(GetDlgItem(h,734),text,80);wchar_t* end=0;double value=wcstod(text,&end);while(end&&iswspace(*end))++end;
        if(end==text||!end||*end||!std::isfinite(value)||value<40||value>1500){studio_i18n::setWindowText(GetDlgItem(h,737),L"请输入 40–1500 MHz 的仪器氢频率，再点应用条件。");SetFocus(GetDlgItem(h,734));return;}
        int selection=std::max(1,int(studio_i18n::sendMessage(GetDlgItem(h,732),CB_GETCURSEL,0,0)));studio_i18n::sendMessage(GetDlgItem(h,732),CB_SETCURSEL,selection,0);bool changed=selection!=solventIndex;solventIndex=selection;protonMHz=value;
        studio_i18n::setWindowText(GetDlgItem(h,737),L"鼠标移到谱图或结构上：滚轮缩放，拖动平移，双击复位。");
        if(changed){cancelPredictions();batchStarted=false;for(int i=0;i<3;++i){completed[i]=false;cached[i].clear();failures[i].clear();prepared[i]=false;cachedStructures[i].reset();cachedPeaks[i].clear();cachedOriginalPeaks[i].clear();preparedWarnings[i].clear();}loadTab(h,activeTab);}else refreshResults(h);
    }
    std::string source,errorMessage,reportStructure;std::string cached[3];bool completed[3]={false,false,false};
    std::function<bool(HWND,const std::string&,std::string*)> predictor;
    std::string nucleus()const{return fluorine?"¹⁹F":carbon?"¹³C":"¹H";}
    bool nonProton()const{return carbon||fluorine;}
    bool simulatedSplit(const Peak& p)const{return !nonProton()&&p.splitN>=0&&p.splitN<=12&&(p.splitN==0||std::abs(p.ppm-p.partner)*protonMHz>=70);}
    std::string displayedMultiplicity(const Peak& p)const{return p.splitN>0&&!simulatedSplit(p)?"—（可能强耦合）":p.mult;}
    struct SpectrumLine {
        double ppm,area;int row;
        std::vector<int> sharedRows;
        bool belongsTo(int id)const{return id==row||std::find(sharedRows.begin(),sharedRows.end(),id)!=sharedRows.end();}
    };
    bool simulate=false;
    std::vector<SpectrumLine> simulated;
    std::vector<SpectrumLine> spectrumLines()const{
        if(simulate&&!nonProton()&&!simulated.empty())return simulated;
        std::vector<SpectrumLine> lines;
        for(size_t i=0;i<peaks.size();++i){const auto& p=peaks[i];int n=simulatedSplit(p)?p.splitN:0;double coefficient=1,denominator=std::pow(2.,n);for(int k=0;k<=n;++k){lines.push_back({p.ppm+(k-n*.5)*7./protonMHz,p.h*coefficient/denominator,int(i)});if(k<n)coefficient=coefficient*(n-k)/(k+1);}}
        return lines;
    }
    ULONGLONG elapsed[3]={};
    int fractions[3]={550,500,500},divider=0;
    RECT guide={};
    static const wchar_t* dividerKey(int i){return i==0?L"Columns":i==1?L"Preview":L"Table";}
    float tableEnd(float ht)const{return ht-112;}
    double amplitude=1;
    enum { plotTop=68, dividerGap=5, listGap=14 };
    float plotHeight(float ht)const{return std::max(60.f,60+(tableEnd(ht)-plotTop-144)*fractions[1]/1000);}
    void panes(float w,float ht,RectF& chart,RectF& molecule)const{
        float x=w*fractions[0]/1000,ph=plotHeight(ht);
        chart=RectF(16,plotTop,x-47,ph);molecule=RectF(x+5,plotTop,w-x-21,ph);
    }
    void previewRects(HWND h,RectF* chart,RectF* molecule)const{
        RECT r;GetClientRect(h,&r);panes(r.right*96.f/dpi,r.bottom*96.f/dpi,*chart,*molecule);
    }
    RECT dividerRect(HWND h,int i)const{
        RECT r;GetClientRect(h,&r);float ht=r.bottom*96.f/dpi;
        int x=r.right*fractions[0]/1000, y=i==2?px(int(tableEnd(ht)+4)):px(int(plotTop+dividerGap+plotHeight(ht)));
        if(i==0)return RECT{x-px(3),px(plotTop),x+px(3),px(int(plotTop+plotHeight(ht)))};
        return RECT{px(16),y-px(3),r.right-px(16),y+px(3)};
    }
    void toggleGuide(HWND h){auto dc=GetDCEx(h,nullptr,DCX_CACHE);if(dc){DrawFocusRect(dc,&guide);ReleaseDC(h,dc);}}
    std::unique_ptr<Bitmap> paintBuffer,dragImage;
    static constexpr UINT_PTR chartWheelTimer=8301;
    bool wheelFramePending=false;
    void invalidatePreview(HWND h,int area){
        RectF chart,molecule;previewRects(h,&chart,&molecule);auto r=area==1?chart:molecule;
        const double scale=double(dpi)/96;
        RECT dirty={LONG(std::floor(r.X*scale)),LONG(std::floor(r.Y*scale)),LONG(std::ceil(r.GetRight()*scale)),LONG(std::ceil(r.GetBottom()*scale))};
        InvalidateRect(h,&dirty,FALSE);
    }
    static bool insidePreview(RectF rect,Vec2 p){return p.x>=rect.X&&p.x<=rect.GetRight()&&p.y>=rect.Y&&p.y<=rect.GetBottom();}
    void baseChartRange(bool useFocus,double* low,double* high)const{
        *high=fluorine?50:carbon?220:12;*low=fluorine?-250:0;
        for(const auto& p:peaks){*high=std::max(*high,std::ceil(p.ppm+1));*low=std::min(*low,std::floor(p.ppm-1));}
        if(useFocus&&chartFocus>=0&&size_t(chartFocus)<peaks.size()){
            const auto& p=peaks[size_t(chartFocus)];double radius=std::max(.15,simulatedSplit(p)?(p.splitN+1)*7.0/protonMHz*.65+.03:.15);
            *low=p.ppm-radius;*high=p.ppm+radius;
        }
    }
    void chartRange(bool interactive,double* low,double* high)const{
        baseChartRange(interactive,low,high);if(interactive&&chartZoom>1){double span=(*high-*low)/chartZoom;double center=std::max(*low+span*.5,std::min(*high-span*.5,chartCenter));*low=center-span*.5;*high=center+span*.5;}
    }
    void resetChart(){chartZoom=1;chartCenter=0;chartFocus=-1;}
    void zoomChart(RectF rect,double pointX,double amount){
        double low,high;chartRange(true,&low,&high);double baseLow,baseHigh;baseChartRange(true,&baseLow,&baseHigh);
        double fraction=std::max(0.,std::min(1.,(pointX-(rect.X+42))/std::max(1.f,rect.Width-62)));
        double anchor=high-fraction*(high-low),next=std::max(1.,std::min(4000.,chartZoom*amount));
        double span=(baseHigh-baseLow)/next;chartCenter=std::max(baseLow+span*.5,std::min(baseHigh-span*.5,anchor-(.5-fraction)*span));chartZoom=next;
    }
    void zoomStructure(RectF rect,Vec2 point,double amount){
        double next=std::max(.35,std::min(20.,structureZoom*amount)),ratio=next/structureZoom;
        Vec2 middle(rect.X+rect.Width*.5,rect.Y+22+(rect.Height-22)*.5);Vec2 anchor=point-middle;
        structurePan=anchor+(structurePan-anchor)*ratio;structureZoom=next;
    }
    std::shared_ptr<Session> structure;
    std::vector<Peak> originalPeaks;
    bool prepareStructure(const std::string& source){
        if(structure)return true;originalPeaks=peaks;auto fallback=[&](){if(reportStructure.empty()||source==reportStructure)return false;bool ok=prepareStructure(reportStructure);if(ok)warning="已展开缩写并重新布局预测结构；源文件不变。\r\n"+warning;return ok;};if(!mapped||source.empty())return fallback();
        auto candidate=std::make_shared<Session>();if(!persistence::readCdxml(source,candidate->doc).ok())return fallback();
        std::map<int,ObjectId> ids;std::map<int,int> numbers;int number=0;
        double factor=std::max(1.,32./std::max(.1,candidate->doc.defaultBondLength()));
        for(const auto& a:candidate->doc.atoms().records())if(a.isAlive()){ids[a.sourceId]=a.id;numbers[a.sourceId]=++number;}
        for(auto entry:ids){auto a=candidate->doc.atoms().get(entry.second);candidate->doc.setAtomPosition(entry.second,a->position*factor);auto& bag=candidate->doc.extensions(ObjectRef(ObjectKind::Atom,entry.second));bag.erase("studio.atom.number");if(auto raw=bag.findValue("studio.atom.tags")){tinyxml2::XMLDocument tags;if(tags.Parse(raw->c_str())==tinyxml2::XML_SUCCESS&&tags.RootElement()){auto root=tags.RootElement();for(auto tag=root->FirstChildElement("tag");tag;){auto next=tag->NextSiblingElement("tag");auto name=tag->Attribute("name");if(name&&std::string(name).find("MoleculeStudio.NMR.")==0)root->DeleteChild(tag);tag=next;}tinyxml2::XMLPrinter printer;tags.Print(&printer);bag.set("studio.atom.tags",printer.CStr());}}}
        candidate->doc.setDefaultBondLength(candidate->doc.defaultBondLength()*factor);
        std::vector<Peak> labels;auto numbered=peaks;
        for(size_t i=0;i<numbered.size();++i){std::istringstream in(numbered[i].atom);std::string token,shown;while(std::getline(in,token,',')){int fileId=atoi(token.c_str());if(!ids.count(fileId))return fallback();if(!shown.empty())shown+=",";shown+=std::to_string(numbers[fileId]);Peak label=peaks[i];label.atom=token;label.predictionRow=int(i);char shift[40];snprintf(shift,sizeof(shift),"%.2f",label.ppm);label.label="#"+std::to_string(numbers[fileId])+": "+shift;labels.push_back(label);}numbered[i].atom=shown;}
        applyAnnotations(candidate->doc,labels,ids,carbon,fluorine);candidate->refresh();peaks=numbered;structure=candidate;if(!nonProton())warning="氢谱序号指氢所连的重原子；同一原子可有多个位移。\r\n"+warning;return true;
    }
    int px(int n)const{return MulDiv(n,int(dpi),96);}
    void spaceCombo(HWND combo){HDC dc=GetDC(combo);auto old=SelectObject(dc,font);TEXTMETRICW metrics={};GetTextMetricsW(dc,&metrics);SelectObject(dc,old);ReleaseDC(combo,dc);int height=std::max(px(26),int(metrics.tmHeight+metrics.tmExternalLeading)+px(8));studio_i18n::sendMessage(combo,CB_SETITEMHEIGHT,0,height);studio_i18n::sendMessage(combo,CB_SETITEMHEIGHT,WPARAM(-1),height);studio_i18n::sendMessage(combo,CB_SETMINVISIBLE,10,0);}
    static std::vector<std::string> split(const std::string& line){std::vector<std::string> v;std::istringstream in(line);std::string cell;while(std::getline(in,cell,'\t'))v.push_back(cell);return v;}
    bool parse(const std::string& text){std::istringstream in(text);std::string line;if(!std::getline(in,line))return false;if(!line.empty()&&line.back()=='\r')line.pop_back();carbon=line=="NMR13C\t1";fluorine=line=="NMR19F\t1";if(!carbon&&!fluorine&&line!="NMR1H\t1")return false;
        while(std::getline(in,line)){if(!line.empty()&&line.back()=='\r')line.pop_back();auto c=split(line);if(c.empty())continue;if(c[0]=="formula"&&c.size()>1)formula=c[1];
            else if(c[0]=="engine"&&c.size()>1)engine=c[1];
            else if(c[0]=="mapping"&&c.size()>1)mapped=c[1]=="1";
            else if(c[0]=="structure"&&c.size()>1)reportStructure=c[1];
            else if(c[0]=="solvent"&&c.size()>1){int index=0;for(;index<12;++index)if(c[1]==solventKey(index))break;if(index==12)return false;solventIndex=std::max(1,index);}
            else if(c[0]=="coverage"&&c.size()>2)coverage=c[1]+"/"+c[2];
            else if(c[0]=="warning"&&c.size()>1){if(!warning.empty())warning+="\r\n";warning+=c[1];}
            else if(c[0]=="peak"&&c.size()>=6){Peak p;p.ppm=atof(c[1].c_str());p.h=atof(c[2].c_str());p.atom=c[3];p.mult=c[4];p.reason=c[5];if(c.size()>6)p.quality=c[6];if(c.size()>8){p.splitN=atoi(c[7].c_str());p.partner=atof(c[8].c_str());if(p.splitN<0||p.splitN>12||!std::isfinite(p.partner))return false;}if(!std::isfinite(p.ppm)||!std::isfinite(p.h)||p.h<=0)return false;peaks.push_back(p);}}
        return !peaks.empty();}
    void layout(HWND h){RECT r;GetClientRect(h,&r);int w=r.right,ht=r.bottom;
        if(embedded){UINT native=GetDpiForWindow(h);if(!native)native=96;UINT fitted=UINT(std::max(72,std::min(MulDiv(w,96,850),MulDiv(ht,96,610))));UINT next=std::min(native,fitted);if(next!=dpi){dpi=next;HFONT previous=font;font=CreateFontW(-MulDiv(10,dpi,72),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Microsoft YaHei UI");for(HWND child=GetWindow(h,GW_CHILD);child;child=GetWindow(child,GW_HWNDNEXT))studio_i18n::sendMessage(child,WM_SETFONT,WPARAM(font),TRUE);if(previous)DeleteObject(previous);}}
        int m=px(16),right=w-m;
        for(int id:{721,731,732,733,734,735,736,737,743})ShowWindow(GetDlgItem(h,id),SW_HIDE);
        auto action=[&](int id,int width){
            right-=px(width);MoveWindow(GetDlgItem(h,id),right,px(6),px(width),px(28),TRUE);right-=px(6);
        };
        action(740,72);action(742,88);action(738,92);
        MoveWindow(tabs,m,px(6),std::max(1,right-m),px(30),TRUE);
        MoveWindow(GetDlgItem(h,720),m,px(40),std::max(1,w-2*m-px(165)),px(22),TRUE);
        MoveWindow(GetDlgItem(h,739),w-m-px(160),px(40),px(160),px(22),TRUE);
        MoveWindow(GetDlgItem(h,744),w*fractions[0]/1000-px(29),px(plotTop),px(22),px(int(plotHeight(ht*96.f/dpi))),TRUE);
        int listTop=px(int(plotTop+listGap+plotHeight(ht*96.f/dpi)));MoveWindow(list,m,listTop,w-2*m,std::max(1,px(int(tableEnd(ht*96.f/dpi)))-listTop),TRUE);MoveWindow(GetDlgItem(h,722),m,ht-px(42),px(120),px(28),TRUE);MoveWindow(GetDlgItem(h,723),m+px(130),ht-px(42),px(120),px(28),TRUE);MoveWindow(GetDlgItem(h,725),m+px(260),ht-px(42),px(140),px(28),TRUE);MoveWindow(GetDlgItem(h,726),m+px(410),ht-px(42),px(120),px(28),TRUE);MoveWindow(GetDlgItem(h,IDCANCEL),w-m-px(90),ht-px(42),px(90),px(28),TRUE);InvalidateRect(h,0,TRUE);}
#include "nmr_hover.inc"
    void displayRange(bool allowFocus,double& low,double& high)const{
        chartRange(allowFocus,&low,&high);
        // Reveal an off-screen assignment while inspecting another pane. The
        // selected row, saved zoom and chart centre remain available on leave.
        if(allowFocus&&hoverRow>=0&&size_t(hoverRow)<peaks.size()){
            double shift=peaks[size_t(hoverRow)].ppm;
            if(simulate&&!nonProton()&&!simulated.empty()){
                double first=std::numeric_limits<double>::infinity(),last=-first;
                for(const auto& line:simulated)if(line.belongsTo(hoverRow)){
                    if(line.ppm>=low&&line.ppm<=high)return;
                    first=std::min(first,line.ppm);last=std::max(last,line.ppm);
                }
                if(first<=last){
                    const double span=std::max(high-low,(last-first)*1.1);
                    low=(first+last-span)*.5;high=low+span;
                }
                return;
            }
            if(shift<low||shift>high){double span=high-low;low=shift-span*.5;high=low+span;}
        }
    }
    void drawChart(Graphics& g,RectF rect,bool allowFocus=true){++chartFrames;if(allowFocus)chartHits.clear();
        float left=rect.X+42,right=rect.GetRight()-20,top=rect.Y+16,bottom=rect.GetBottom()-32;
        double high,low;displayRange(allowFocus,low,high);
        double maxH=1;for(auto& p:peaks)maxH=std::max(maxH,p.h);auto x=[&](double shift){return float(left+(high-shift)/(high-low)*(right-left));};
        if(!nonProton()){
            bool focus=allowFocus&&chartFocus>=0&&size_t(chartFocus)<peaks.size();
            Pen grid(Color(235,239,240),1),axis(Color(128,140,143),1),trace(Color(17,115,106),1.35f);
            Font tick(L"Arial",10,FontStyleRegular,UnitPixel),note(L"Microsoft YaHei UI",10,FontStyleRegular,UnitPixel);SolidBrush ink(Color(74,88,90)),muted(Color(105,120,121));
            double range=high-low,raw=range/6,mag=std::pow(10.,std::floor(std::log10(raw))),ratio=raw/mag;
            double step=(ratio<=1?1:ratio<=2?2:ratio<=5?5:10)*mag;
            for(double value=std::ceil((low-1e-10)/step)*step;value<=high+step*1e-8;value+=step){
                float at=x(value);g.DrawLine(&grid,at,top,at,bottom);wchar_t label[48];double shown=hzAxis?value*nucleusMHz():value;if(std::abs(shown)<1e-9)shown=0;swprintf(label,48,hzAxis?L"%.0f":step<.01?L"%.3f":step<1?L"%.2f":L"%.0f",shown);studio_i18n::drawString(g,label,-1,&tick,PointF(at-10,bottom+4),&ink);
            }
            g.DrawLine(&axis,left,bottom,right,bottom);studio_i18n::drawString(g,hzAxis?L"Δν / Hz":L"δ / ppm",-1,&tick,PointF(right-42,bottom+18),&ink);
            const wchar_t* caption=simulate&&!simulated.empty()?L"耦合模拟 · 线宽示意":!allowFocus?L"一阶裂分示意 · 假定 J = 7 Hz":focus?L"局部放大 · 假定 J = 7 Hz，线宽示意":L"一阶裂分示意 · 假定 J = 7 Hz · 选中峰表放大";
            studio_i18n::drawString(g,caption,-1,&note,PointF(left,rect.Y),&muted);
            // A minimum display width avoids losing a narrow line between screen
            // pixels. Focus mode uses a 1 Hz Lorentzian, not a predicted linewidth.
            const int samples=std::max(2,int((right-left)*(allowFocus?1:3)));double halfWidth=.5/nucleusMHz();
            auto lines=spectrumLines();
            // Include exact resonance positions so a narrow peak cannot fall
            // between pixels and change the vertical scale as the view moves.
            std::vector<double> positions;
            positions.reserve(samples+1+lines.size());
            for(int i=0;i<=samples;++i)positions.push_back(double(i)/samples);
            for(const auto& line:lines)if(line.ppm>low&&line.ppm<high)positions.push_back((high-line.ppm)/range);
            std::sort(positions.begin(),positions.end());
            std::vector<PointF> points;
            points.reserve(positions.size());
            double maximum=0;std::vector<double> heights;heights.reserve(lines.size());
            for(const auto& center:lines){
                double value=0;
                for(const auto& line:lines){double q=(center.ppm-line.ppm)/halfWidth;value+=line.area/(1+q*q);}
                maximum=std::max(maximum,value);heights.push_back(value);
            }
            for(double fraction:positions){
                double ppm=high-range*fraction,value=0;
                for(const auto& line:lines){double q=(ppm-line.ppm)/halfWidth;value+=line.area/(1+q*q);}
                points.emplace_back(float(left+(right-left)*fraction),float(value));
            }
            if(maximum>0){
                for(auto& point:points)point.Y=bottom-float((bottom-top-7)*point.Y/maximum*(allowFocus?amplitude:1.));
                auto saved=g.Save();g.SetClip(RectF(left,top,right-left,bottom-top+1),CombineModeIntersect);
                if(allowFocus)for(size_t i=0;i<lines.size();++i){
                    float tip=bottom-float((bottom-top-7)*heights[i]/maximum*amplitude);
                    collectChartLine(lines[i].row,x(lines[i].ppm),std::max(top,tip-2),bottom,left,right);
                    for(int row:lines[i].sharedRows)collectChartLine(row,x(lines[i].ppm),std::max(top,tip-2),bottom,left,right);
                }
                g.DrawLines(&trace,points.data(),INT(points.size()));g.Restore(saved);
                if(allowFocus)drawChartGroupFrame(g,left,top,right,bottom);
            }
            return;
        }
        Pen grid(Color(235,238,240),1),axis(Color(100,110,115),1),peakPen(Color(17,127,115),1.6f);Font tick(L"Arial",11,FontStyleRegular,UnitPixel);SolidBrush ink(Color(55,65,70));
        double raw=(high-low)/6,mag=std::pow(10.,std::floor(std::log10(raw))),ratio=raw/mag,step=(ratio<=1?1:ratio<=2?2:ratio<=5?5:10)*mag;
        for(double ppm=std::ceil((low-1e-10)/step)*step;ppm<=high+step*1e-8;ppm+=step){float at=x(ppm);g.DrawLine(&grid,at,top,at,bottom);wchar_t label[40];double shown=hzAxis?ppm*nucleusMHz():ppm;if(std::abs(shown)<1e-9)shown=0;swprintf(label,40,hzAxis?L"%.0f":step<.01?L"%.3f":step<1?L"%.2f":L"%.0f",shown);studio_i18n::drawString(g,label,-1,&tick,PointF(at-10,bottom+4),&ink);}g.DrawLine(&axis,left,bottom,right,bottom);studio_i18n::drawString(g,hzAxis?L"Δν / Hz":L"δ / ppm",-1,&tick,PointF(right-42,bottom+18),&ink);
        auto clip=g.Save();g.SetClip(RectF(left,top,right-left,bottom-top+1));for(auto& p:peaks)if(p.ppm>=low&&p.ppm<=high){float at=x(p.ppm),height=float((bottom-top-14)*p.h/maxH*(allowFocus?amplitude:1.));if(allowFocus)collectChartLine(int(&p-peaks.data()),at,std::max(top,bottom-height-2),bottom,left,right);g.DrawLine(&peakPen,at,bottom,at,bottom-height);}g.Restore(clip);
        if(allowFocus)drawChartGroupFrame(g,left,top,right,bottom);
    }
    void drawStructure(Graphics& g,RectF rect,bool interactive=true){++structureFrames;if(interactive)structureHits.clear();
        SolidBrush ink(Color(55,65,70));Font title(L"Microsoft YaHei UI",11,FontStyleRegular,UnitPixel);studio_i18n::drawString(g,L"原子标注：#序号：δ (ppm)，引线指向原子",-1,&title,PointF(rect.X+6,rect.Y),&ink);
        if(!structure){studio_i18n::drawString(g,L"无法建立原子对应关系，结构标注不可用",-1,&title,PointF(rect.X+6,rect.Y+30),&ink);return;}
        if(interactive&&previewDrag==2&&dragImage){
            auto state=g.Save();
            RectF body(rect.X,rect.Y+22,rect.Width,rect.Height-22);
            g.SetClip(body,CombineModeIntersect);
            body.X+=float(structurePan.x-panStart.x);body.Y+=float(structurePan.y-panStart.y);
            g.DrawImage(dragImage.get(),body);g.Restore(state);return;
        }
        auto bounds=structure->scene.bounds();if(bounds.empty())return;
        int width=std::max(1,int(rect.Width)),height=std::max(1,int(rect.Height-22));r62::render::View view;view.widthPx=width;view.heightPx=height;view.defaultStrokeWidth=structure->doc.defaultLineWidth();view.transform.center=(bounds.min+bounds.max)*.5;view.transform.scale=std::min((width-20)/std::max(1.,bounds.width()),(height-18)/std::max(1.,bounds.height()))*(interactive?structureZoom:1);view.transform.dpiScale=1;view.transform.viewportCenter=Vec2(width*.5,height*.5)+(interactive?structurePan:Vec2());
        const auto hoverTransform=view.transform;
#ifdef MOLECULE_STUDIO_DX11
        if(interactive&&!legacyPreview){
            if(!structureRenderer){auto candidate=std::unique_ptr<dx11::Renderer>(new dx11::Renderer());std::string why;if(candidate->initialize(&why))structureRenderer=std::move(candidate);}
            if(structureRenderer){
                double ratio=double(dpi)/96;view.widthPx=std::max(1,int(rect.Width*ratio));view.heightPx=std::max(1,int((rect.Height-22)*ratio));
                view.transform.dpiScale=ratio;view.transform.viewportCenter=(Vec2(width*.5,height*.5)+structurePan)*ratio;
                render::RenderStats stats;
                if(structureRenderer->draw(structure->scene,nullptr,view,&stats).ok()){
                    auto state=g.Save();g.SetClip(RectF(rect.X,rect.Y+22,rect.Width,rect.Height-22));
                    bool shown=structureRenderer->composite(g,RectF(rect.X,rect.Y+22,rect.Width,rect.Height-22));g.Restore(state);if(shown){assignmentOverlay(g,rect,hoverTransform);return;}
                }
            }
        }
#endif
        view.transform=hoverTransform;view.widthPx=width;view.heightPx=height;
        auto scene=structure->scene;for(auto& primitive:scene.mutablePrimitives())primitive.source=ObjectRef();r62::render::Batcher batcher;r62::render::BatchStats stats;r62::render::Batch batch;batcher.sync(scene,view,structure->measurer.get(),&stats);batcher.buildBatch(scene,view,false,&batch,&stats);
        auto saved=g.Save();g.SetClip(RectF(rect.X,rect.Y+22,rect.Width,rect.Height-22));g.TranslateTransform(rect.X,rect.Y+22);olepreview::fillBatch(g,batch,view.transform.scale*view.defaultStrokeWidth);g.Restore(saved);if(interactive)assignmentOverlay(g,rect,hoverTransform);
    }
    void drawConfidence(Graphics& g,float width,float y){
        Font font(L"Microsoft YaHei UI",11,FontStyleRegular,UnitPixel),note(L"Microsoft YaHei UI",10,FontStyleRegular,UnitPixel);
        std::wstring limits[3];if(fluorine){limits[0]=L"蓝色 较高：σ ≤ 5 ppm";limits[1]=L"紫色 中等：5 < σ ≤ 15 ppm";limits[2]=L"红色 较低：σ > 15 ppm";}
        else if(carbon){limits[0]=L"蓝色 较高：σ ≤ 3 ppm";limits[1]=L"紫色 中等：3 < σ ≤ 8 ppm";limits[2]=L"红色 较低：σ > 8 ppm";}
        else{limits[0]=L"蓝色 较高：σ ≤ 0.25 ppm";limits[1]=L"紫色 中等：0.25 < σ ≤ 0.6 ppm";limits[2]=L"红色 较低：σ > 0.6 ppm";}
        const Color colors[]={Color(0,0,255),Color(204,0,204),Color(221,34,34)};for(int i=0;i<3;++i){SolidBrush brush(colors[i]);studio_i18n::drawString(g,limits[i].c_str(),-1,&font,PointF(16+i*(width-32)/3,y),&brush);}
        SolidBrush ink(Color(70,80,85));studio_i18n::drawString(g,L"σ 是模型分位区间估计的不确定度；颜色不是实验准确率。罕见结构或环境可能超出模型适用范围。",-1,&note,RectF(16,y+22,width-32,34),0,&ink);
    }
    void paintContent(Graphics& g,int pixelWidth,int pixelHeight,const RECT* dirty=nullptr,bool keepChart=false,bool keepStructure=false){
        if(dirty)g.SetClip(Rect(dirty->left,dirty->top,dirty->right-dirty->left,dirty->bottom-dirty->top));const float factor=dpi/96.f;
        RectF chartRect,moleculeRect;panes(pixelWidth/factor,pixelHeight/factor,chartRect,moleculeRect);
        auto preserve=[&](RectF r){g.ExcludeClip(RectF(r.X*factor,r.Y*factor,r.Width*factor,r.Height*factor));};
        if(keepChart)preserve(chartRect);if(keepStructure)preserve(moleculeRect);
        SolidBrush background(Color::White);g.FillRectangle(&background,0,0,pixelWidth,pixelHeight);g.SetSmoothingMode(SmoothingModeAntiAlias);g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);auto saved=g.Save();g.ScaleTransform(float(dpi)/96,float(dpi)/96);float width=float(pixelWidth)*96/dpi,height=float(pixelHeight)*96/dpi;
        auto intersects=[&](RectF r){return !dirty||(r.X*dpi/96<dirty->right&&r.GetRight()*dpi/96>dirty->left&&r.Y*dpi/96<dirty->bottom&&r.GetBottom()*dpi/96>dirty->top);};
        if(!peaks.empty()){RectF chart,molecule;panes(width,height,chart,molecule);if(!keepChart&&intersects(chart))drawChart(g,chart);if(!keepStructure&&intersects(molecule))drawStructure(g,molecule);}
        else{Font font(L"Microsoft YaHei UI",14,FontStyleRegular,UnitPixel);SolidBrush ink(Color(70,80,85));auto message=W(loading?"正在进行本地核磁预测，请稍候…":errorMessage.empty()?"请选择谱种开始预测":errorMessage);studio_i18n::drawString(g,message.c_str(),-1,&font,RectF(35,160,width-70,100),0,&ink);}
        if(window){SolidBrush bar(Color(204,212,218));for(int i=0;i<2;++i){auto r=dividerRect(window,i);float f=96.f/dpi;g.FillRectangle(&bar,r.left*f,r.top*f,(r.right-r.left)*f,(r.bottom-r.top)*f);}}
        if(intersects(RectF(0,height-108,width,108))){
            drawConfidence(g,width,height-104);
            Font tiny(L"Microsoft YaHei UI",11,FontStyleRegular,UnitPixel);SolidBrush ink(Color(78,88,96));
            auto line=failures[activeTab].empty()?std::wstring(L"核磁预测仅供参考。"):W(failures[activeTab]);
            g.DrawString(line.c_str(),-1,&tiny,PointF(16,height-62),&ink);
        }g.Restore(saved);
    }
    // GDI+ paints directly into this top-down DIB. The screen receives only
    // the dirty rectangle; highlight outlines never enter the retained image.
    HDC surfaceDC=nullptr;HBITMAP surfaceBitmap=nullptr;HGDIOBJ previousBitmap=nullptr;
    unsigned char* pixels=nullptr;bool paintingBase=false;
    std::vector<double> chartKey,structureKey;
    std::vector<unsigned char> dragPixels;Rect dragCrop;
    void releaseSurface(){
        paintBuffer.reset();
        if(surfaceDC&&previousBitmap)SelectObject(surfaceDC,previousBitmap);
        if(surfaceBitmap)DeleteObject(surfaceBitmap);if(surfaceDC)DeleteDC(surfaceDC);
        pixels=nullptr;surfaceDC=nullptr;surfaceBitmap=nullptr;previousBitmap=nullptr;
        chartKey.clear();structureKey.clear();dragPixels.clear();
    }
    void createSurface(HDC dc,int width,int height){
        releaseSurface();BITMAPINFO info={};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth=width;info.bmiHeader.biHeight=-height;info.bmiHeader.biPlanes=1;
        info.bmiHeader.biBitCount=32;info.bmiHeader.biCompression=BI_RGB;
        surfaceDC=CreateCompatibleDC(dc);void* data=nullptr;
        if(surfaceDC)surfaceBitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&data,nullptr,0);
        if(data&&surfaceBitmap){
            previousBitmap=SelectObject(surfaceDC,surfaceBitmap);
            if(previousBitmap&&previousBitmap!=HGDI_ERROR){
                pixels=static_cast<unsigned char*>(data);
                paintBuffer.reset(new Bitmap(width,height,width*4,PixelFormat32bppRGB,pixels));
                if(paintBuffer->GetLastStatus()==Ok)return;
            }
        }
        releaseSurface();paintBuffer.reset(new Bitmap(width,height,PixelFormat32bppRGB));
    }
    void captureStructure(Rect crop){
        dragPixels.clear();
        if(!pixels||crop.X<0||crop.Y<0||crop.Width<1||crop.Height<1||
           crop.GetRight()>int(paintBuffer->GetWidth())||crop.GetBottom()>int(paintBuffer->GetHeight()))return;
        dragCrop=crop;dragPixels.resize(size_t(crop.Width)*crop.Height*4);
        GdiFlush();
        for(int y=0;y<crop.Height;++y)std::memcpy(&dragPixels[size_t(y)*crop.Width*4],
            pixels+(size_t(y+crop.Y)*paintBuffer->GetWidth()+crop.X)*4,size_t(crop.Width)*4);
    }
    void paintDrag(int width){
        const int dx=int(std::lround((structurePan.x-panStart.x)*dpi/96.)),dy=int(std::lround((structurePan.y-panStart.y)*dpi/96.));
        const int w=dragCrop.Width,x0=std::max(0,std::min(w,dx)),x1=std::max(x0,std::min(w,w+dx));
        for(int y=0;y<dragCrop.Height;++y){
            auto dest=pixels+(size_t(y+dragCrop.Y)*width+dragCrop.X)*4;
            int srcY=y-dy;
            if(srcY<0||srcY>=dragCrop.Height||x1==x0){std::memset(dest,255,size_t(w)*4);continue;}
            std::memset(dest,255,size_t(x0)*4);
            std::memcpy(dest+x0*4,&dragPixels[(size_t(srcY)*w+x0-dx)*4],size_t(x1-x0)*4);
            std::memset(dest+x1*4,255,size_t(w-x1)*4);
        }
    }
    void paint(HWND h,HDC dc,const RECT* dirty=nullptr){
        RECT client;GetClientRect(h,&client);int w=client.right,ht=client.bottom;if(w<=0||ht<=0)return;
        if(!paintBuffer||paintBuffer->GetWidth()!=UINT(w)||paintBuffer->GetHeight()!=UINT(ht)){createSurface(dc,w,ht);dirty=nullptr;}
        float factor=dpi/96.f;RectF chart,molecule;panes(w/factor,ht/factor,chart,molecule);
        auto touches=[&](RectF a){return !dirty||(a.X*factor<dirty->right&&a.GetRight()*factor>dirty->left&&a.Y*factor<dirty->bottom&&a.GetBottom()*factor>dirty->top);};
        double low,high;displayRange(true,low,high);
        std::vector<double> ck={chart.X,chart.Y,chart.Width,chart.Height,double(dpi),low,high,amplitude,protonMHz,double(hzAxis),double(chartFocus),double(activeTab)};
        std::vector<double> sk={molecule.X,molecule.Y,molecule.Width,molecule.Height,double(dpi),structureZoom,structurePan.x,structurePan.y,double(legacyPreview)};
        bool fastDrag=previewDrag==2&&!dragPixels.empty()&&pixels;
        bool sameC=dirty&&!peaks.empty()&&ck==chartKey,sameS=dirty&&structure&&sk==structureKey;
        // Rendering a bounding box spanning both panes used to redraw the
        // molecule, including a GPU readback, even for a hover-only change.
        if(pixels)GdiFlush();
        paintingBase=true;
        {Graphics frame(paintBuffer.get());paintContent(frame,w,ht,dirty,sameC,sameS||fastDrag);}
        paintingBase=false;
        if(touches(chart))chartKey=ck;
        if(touches(molecule)){
            if(fastDrag){paintDrag(w);structureKey.clear();structureHits.clear();}
            else structureKey=sk;
        }
        auto r=dirty?*dirty:client;
        if(surfaceDC)BitBlt(dc,r.left,r.top,r.right-r.left,r.bottom-r.top,surfaceDC,r.left,r.top,SRCCOPY);
        else{Graphics copy(dc);Rect area(r.left,r.top,r.right-r.left,r.bottom-r.top);copy.DrawImage(paintBuffer.get(),area,area.X,area.Y,area.Width,area.Height,UnitPixel);}
        if(hoverRow>=0){
            Graphics overlay(dc);overlay.SetClip(Rect(r.left,r.top,r.right-r.left,r.bottom-r.top));overlay.ScaleTransform(factor,factor);
            overlay.SetSmoothingMode(SmoothingModeAntiAlias);
            if(touches(chart))drawChartGroupFrame(overlay,chart.X+42,chart.Y+16,chart.GetRight()-20,chart.GetBottom()-32);
            if(touches(molecule)){Pen border(Color(220,32,122),1.6f);
                for(const auto& hit:structureHits)if(hit.row==hoverRow)overlay.DrawRectangle(&border,hit.bounds);}
        }
    }
    void refreshResults(HWND h){
        resetHover();collectAssignmentBoxes();chartKey.clear();structureKey.clear();
        refreshPredictionStatus(h);studio_i18n::setWindowText(GetDlgItem(h,721),failures[activeTab].empty()?L"核磁预测仅供参考。":W(failures[activeTab]).c_str());studio_i18n::setWindowText(GetDlgItem(h,737),W(conditions()+"；谱图 / 结构：滚轮缩放、拖动平移、双击复位").c_str());
        ListView_DeleteAllItems(list);LVCOLUMNW column={};column.mask=LVCF_TEXT;column.pszText=const_cast<wchar_t*>(fluorine?L"等价 F 数":carbon?L"等价 C 数":L"积分 (H)");studio_i18n::sendMessage(list,LVM_SETCOLUMNW,1,(LPARAM)&column);
        for(size_t i=0;i<peaks.size();++i){auto& p=peaks[i];wchar_t ppm[32],amount[32];swprintf(ppm,32,L"%.3f",p.ppm);swprintf(amount,32,L"%.2f",p.h);wchar_t hz[40];swprintf(hz,40,L"%.2f",p.ppm*nucleusMHz());std::wstring cells[]={ppm,amount,W(p.atom),W(displayedMultiplicity(p)),W(p.reason),hz};LVITEMW item={};item.mask=LVIF_TEXT;item.iItem=int(i);item.pszText=&cells[0][0];studio_i18n::sendMessage(list,LVM_INSERTITEMW,0,(LPARAM)&item);for(int col=1;col<6;++col){item.iSubItem=col;item.pszText=&cells[col][0];studio_i18n::sendMessage(list,LVM_SETITEMTEXTW,i,(LPARAM)&item);}}
        for(int id:{732,734,735})EnableWindow(GetDlgItem(h,id),TRUE);
        for(int id:{722,723,725,726})EnableWindow(GetDlgItem(h,id),!peaks.empty()&&!loading);InvalidateRect(h,0,TRUE);
    }
    static const char* predictionAction(int index){const char* actions[]={"nmr1h","nmr13c","nmr19f"};return actions[index];}
    static const char* predictionNucleus(int index){const char* names[]={"1H","13C","19F"};return names[index];}
    static bool absentNucleus(const std::string& error){return error=="当前结构不含可预测的氢原子"||error=="当前结构不含碳原子"||error=="当前结构不含氟原子，无需预测氟谱";}
    void refreshPredictionStatus(HWND h){
        int finished=0;const wchar_t* names[]={L"¹H 氢谱",L"¹³C 碳谱",L"¹⁹F 氟谱"};
        for(int i=0;i<3;++i){std::wstring label=names[i];if(batchStarted){if(predictionJobs[i])label+=L" · 计算中";else if(completed[i]){label+=L" · 已完成";++finished;}else if(!failures[i].empty()){label+=absentNucleus(failures[i])?L" · 不适用":L" · 未完成";++finished;}}TCITEMW item={};item.mask=TCIF_TEXT;item.pszText=const_cast<wchar_t*>(label.c_str());studio_i18n::sendMessage(tabs,TCM_SETITEMW,i,LPARAM(&item));}
        std::string progress=batchStarted?"   ·   后台处理 "+std::to_string(finished)+"/3":"";
        wchar_t timing[80]={};
        if(completed[activeTab])swprintf(timing,80,L"预测用时 %.2f 秒",elapsed[activeTab]/1000.);
        SetWindowTextW(GetDlgItem(h,739),timing);
        auto heading=W(nucleus()+" NMR 预测   ·   "+formula+"   ·   覆盖 "+coverage+"   ·   "+engine+"   ·   "+std::to_string(int(protonMHz))+" MHz (¹H)"+progress);studio_i18n::setWindowText(GetDlgItem(h,720),heading.c_str());
    }
    void startPredictions(HWND h){
        if(batchStarted||!asyncPredictor)return;batchStarted=true;
        for(int i=0;i<3;++i){
            if(completed[i]||!failures[i].empty())continue;
            auto job=std::make_shared<PredictionJob>();static std::atomic<uint64_t> next{1};job->token=next++;job->tab=i;predictionJobs[i]=job;
            std::string action=std::string(predictionAction(i))+";solvent="+solventKey(std::max(1,solventIndex));auto calculate=asyncPredictor;
            try{std::thread([job,calculate,action,h](){try{if(!job->cancelled)job->ok=calculate(action,&job->result,&job->cancelled);}catch(const std::exception& e){job->result=e.what();job->ok=false;}catch(...){job->result="核磁预测未完成";job->ok=false;}job->elapsed=GetTickCount64()-job->start;job->finished=true;if(!job->cancelled)PostMessageW(h,WM_APP+94,WPARAM(job->token),0);}).detach();}
            catch(const std::exception& e){failures[i]=std::string("无法启动核磁后台任务：")+e.what();predictionJobs[i].reset();}
        }
    }
    void finishPrediction(HWND h,uint64_t token){
        for(int i=0;i<3;++i){auto job=predictionJobs[i];if(!job||job->token!=token||!job->finished||job->cancelled)continue;
            predictionJobs[i].reset();
            if(job->ok&&job->result.find(std::string("NMR")+predictionNucleus(i)+"\t")==0){cached[i]=job->result;elapsed[i]=job->elapsed;completed[i]=true;}
            else failures[i]=job->ok?"模型返回的核类型与谱种不匹配":job->result.empty()?"核磁预测未完成":job->result;
            if(i==activeTab)loadTab(h,i);else refreshPredictionStatus(h);return;
        }
    }
    void loadTab(HWND h,int index){
        if(index<0||index>2)return;
#ifdef MOLECULE_STUDIO_DX11
        structureRenderer.reset();
#endif
        if(previewDrag&&GetCapture()==h)ReleaseCapture();loading=false;resetChart();structureZoom=1;structurePan=Vec2();activeTab=index;studio_i18n::sendMessage(tabs,TCM_SETCURSEL,index,0);peaks.clear();originalPeaks.clear();structure.reset();reportStructure.clear();formula.clear();coverage.clear();warning.clear();errorMessage.clear();engine="CSP5";carbon=index==1;fluorine=index==2;
        startPredictions(h);loading=bool(predictionJobs[index]);
        if(!asyncPredictor&&!completed[index]&&failures[index].empty()&&predictor){loading=true;refreshResults(h);UpdateWindow(h);std::string result;std::string action=std::string(predictionAction(index))+";solvent="+solventKey(std::max(1,solventIndex));auto start=GetTickCount64();bool ok=predictor(h,action,&result);loading=false;if(ok){elapsed[index]=GetTickCount64()-start;cached[index]=result;completed[index]=true;}else failures[index]=result;}
        if(completed[index]){
            if(!parse(cached[index])){errorMessage="无法读取核磁预测结果";failures[index]=errorMessage;completed[index]=false;}
            else if(prepared[index]){structure=cachedStructures[index];peaks=cachedPeaks[index];originalPeaks=cachedOriginalPeaks[index];warning=preparedWarnings[index];}
            else{prepareStructure(source);cachedStructures[index]=structure;cachedPeaks[index]=peaks;cachedOriginalPeaks[index]=originalPeaks;preparedWarnings[index]=warning;prepared[index]=true;}
        }else if(!failures[index].empty())errorMessage=failures[index];
        refreshResults(h);
    }
    std::unique_ptr<Bitmap> reportImage(){
        int tableHeight=0;for(const auto& p:peaks)tableHeight+=std::max(30,int(ceil(p.atom.size()/32.))*26);int height=1000+tableHeight;std::unique_ptr<Bitmap> bitmap(new Bitmap(1800,height,PixelFormat32bppARGB));Graphics g(bitmap.get());g.Clear(Color::White);g.SetSmoothingMode(SmoothingModeAntiAlias);g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
        Font heading(L"Microsoft YaHei UI",25,FontStyleBold,UnitPixel),font(L"Microsoft YaHei UI",20,FontStyleRegular,UnitPixel);SolidBrush ink(Color(35,45,50));auto name=W(nucleus()+" NMR   "+formula+"   |   "+engine+"   |   coverage "+coverage);studio_i18n::drawString(g,name.c_str(),-1,&heading,PointF(35,24),&ink);auto settings=W(conditions()+"；ppm 不随频率缩放，Hz = ppm × 当前核 MHz");studio_i18n::drawString(g,settings.c_str(),-1,&font,PointF(35,62),&ink);
        auto saved=g.Save();g.ScaleTransform(1.6f,1.6f);drawChart(g,RectF(15,65,630,290),false);drawStructure(g,RectF(665,65,445,290),false);g.Restore(saved);
        std::wstring legend=nonProton()?L"标注格式 #原子序号：化学位移（ppm）；峰表的序号与结构图一致。":L"标注格式 #原子序号：氢化学位移（ppm）；序号指氢所连的重原子，同一原子可有多个位移。";studio_i18n::drawString(g,legend.c_str(),-1,&font,PointF(35,590),&ink);
        int y=635;const wchar_t* headers[]={L"δ / ppm",fluorine?L"等价 F 数":carbon?L"等价 C 数":L"积分 H",L"原子序号",L"预测依据 / 模型不确定度"};const float columns[]={35,195,370,790};for(int i=0;i<4;++i)studio_i18n::drawString(g,headers[i],-1,&font,PointF(columns[i],float(y)),&ink);y+=35;
        Pen line(Color(215,220,223),1);for(const auto& p:peaks){int rowHeight=std::max(30,int(ceil(p.atom.size()/32.))*26);g.DrawLine(&line,35.f,float(y-3),1765.f,float(y-3));wchar_t ppm[40],amount[40];swprintf(ppm,40,L"%.3f",p.ppm);swprintf(amount,40,L"%.2f",p.h);studio_i18n::drawString(g,ppm,-1,&font,PointF(35,float(y)),&ink);studio_i18n::drawString(g,amount,-1,&font,PointF(195,float(y)),&ink);auto atom=W(p.atom);studio_i18n::drawString(g,atom.c_str(),-1,&font,RectF(370,float(y),400,float(rowHeight)),0,&ink);auto detail=W(p.reason);studio_i18n::drawString(g,detail.c_str(),-1,&font,RectF(790,float(y),975,30),0,&ink);y+=rowHeight;}
        auto savedLegend=g.Save();g.TranslateTransform(20,float(y+20));g.ScaleTransform(1.6f,1.6f);drawConfidence(g,1090,0);g.Restore(savedLegend);auto notice=W(warning);studio_i18n::drawString(g,notice.c_str(),-1,&font,RectF(35,float(y+110),1730,135),0,&ink);return bitmap;
    }
    bool writeReport(const std::wstring& file){auto bitmap=reportImage();UINT count=0,size=0;GetImageEncodersSize(&count,&size);std::vector<uint8_t> enc(size);auto codecs=reinterpret_cast<ImageCodecInfo*>(enc.data());GetImageEncoders(count,size,codecs);for(UINT i=0;i<count;++i)if(wcscmp(codecs[i].MimeType,L"image/png")==0)return bitmap->Save(file.c_str(),&codecs[i].Clsid,0)==Ok;return false;}
    void saveReport(HWND h){wchar_t file[32768]={};wcscpy(file,fluorine?L"19F-NMR-report.png":carbon?L"13C-NMR-report.png":L"1H-NMR-report.png");OPENFILENAMEW of={};of.lStructSize=sizeof(of);of.hwndOwner=h;of.lpstrFilter=L"谱图与标注结构 (PNG)\0*.png\0\0";of.lpstrFile=file;of.nMaxFile=32768;of.lpstrDefExt=L"png";of.Flags=OFN_OVERWRITEPROMPT|OFN_PATHMUSTEXIST;if(studio_i18n::saveFileName(&of)&&!writeReport(file))studio_i18n::messageBox(h,L"无法保存报告图",L"导出失败",MB_OK|MB_ICONERROR);}
    void copyReport(HWND h){auto bitmap=reportImage();Rect rect(0,0,bitmap->GetWidth(),bitmap->GetHeight());BitmapData pixels={};if(bitmap->LockBits(&rect,ImageLockModeRead,PixelFormat32bppARGB,&pixels)!=Ok)return;size_t row=size_t(rect.Width)*4,bytes=sizeof(BITMAPINFOHEADER)+row*rect.Height;HGLOBAL memory=GlobalAlloc(GMEM_MOVEABLE,bytes);if(memory){auto data=static_cast<uint8_t*>(GlobalLock(memory));if(data){BITMAPINFOHEADER header={};header.biSize=sizeof(header);header.biWidth=rect.Width;header.biHeight=-rect.Height;header.biPlanes=1;header.biBitCount=32;header.biCompression=BI_RGB;memcpy(data,&header,sizeof(header));for(int y=0;y<rect.Height;++y)memcpy(data+sizeof(header)+row*y,static_cast<uint8_t*>(pixels.Scan0)+pixels.Stride*y,row);GlobalUnlock(memory);if(OpenClipboard(h)){EmptyClipboard();if(SetClipboardData(CF_DIB,memory))memory=0;CloseClipboard();}}if(memory)GlobalFree(memory);}bitmap->UnlockBits(&pixels);}
    std::wstring csv()const{std::ostringstream out;out<<(fluorine?"delta_ppm,equivalent_F,atom_ids,multiplicity,assignment,solvent,instrument_1H_MHz,nucleus_MHz,delta_Hz":carbon?"delta_ppm,equivalent_C,atom_ids,multiplicity,assignment,solvent,instrument_1H_MHz,nucleus_MHz,delta_Hz":"delta_ppm,integral_H,atom_ids,multiplicity_estimate,assignment,solvent,instrument_1H_MHz,nucleus_MHz,delta_Hz");if(!nonProton())out<<",assumed_coupling_hz";out<<"\r\n";for(auto& p:peaks){auto quote=[](std::string s){size_t at=0;while((at=s.find('"',at))!=std::string::npos){s.insert(at,1,'"');at+=2;}return "\""+s+"\"";};out<<std::fixed<<std::setprecision(4)<<p.ppm<<','<<p.h<<','<<quote(p.atom)<<','<<quote(displayedMultiplicity(p))<<','<<quote(p.reason)<<','<<quote(solventKey(solventIndex))<<','<<protonMHz<<','<<nucleusMHz()<<','<<p.ppm*nucleusMHz();if(!nonProton()){out<<',';if(p.splitN>0&&simulatedSplit(p))out<<7.0;}out<<"\r\n";}return W(out.str());}
    void copy(HWND h){if(OpenClipboard(h)){EmptyClipboard();auto text=csv();HGLOBAL memory=GlobalAlloc(GMEM_MOVEABLE,(text.size()+1)*sizeof(wchar_t));if(memory){void* data=GlobalLock(memory);if(data){memcpy(data,text.c_str(),(text.size()+1)*sizeof(wchar_t));GlobalUnlock(memory);if(!SetClipboardData(CF_UNICODETEXT,memory))GlobalFree(memory);}else GlobalFree(memory);}CloseClipboard();}}
    bool geminal=false,longRange=false,strongCoupling=false,isotopeSplitting=false;
    static INT_PTR CALLBACK settingsProc(HWND box,UINT msg,WPARAM wp,LPARAM lp){
        auto d=(NmrDialog*)GetWindowLongPtrW(box,DWLP_USER);
        if(msg==WM_INITDIALOG){
            d=(NmrDialog*)lp;SetWindowLongPtrW(box,DWLP_USER,lp);
            for(int i=0;i<12;++i)SendDlgItemMessageW(box,732,CB_ADDSTRING,0,(LPARAM)solventName(i));
            SendDlgItemMessageW(box,732,CB_SETCURSEL,d->solventIndex,0);
            wchar_t mhz[32];swprintf(mhz,32,L"%g",d->protonMHz);SetDlgItemTextW(box,734,mhz);
            CheckDlgButton(box,736,d->hzAxis);CheckDlgButton(box,401,d->simulate);
            CheckDlgButton(box,402,d->geminal);CheckDlgButton(box,403,d->longRange);
            CheckDlgButton(box,404,d->strongCoupling);CheckDlgButton(box,405,d->isotopeSplitting);return TRUE;
        }
        if(msg!=WM_COMMAND||!d)return FALSE;
        int id=LOWORD(wp);
        if(id==IDCANCEL){EndDialog(box,id);return TRUE;}
        if(id>=402&&id<=405)CheckDlgButton(box,401,TRUE);
        if(id!=IDOK)return FALSE;
        wchar_t str[80],*end;GetDlgItemTextW(box,734,str,80);double v=wcstod(str,&end);
        if(*end||!std::isfinite(v)||v<40||v>1500){MessageBoxW(box,L"频率范围为 40–1500 MHz",L"核磁预测",MB_OK);return TRUE;}
        d->remember=IsDlgButtonChecked(box,406);d->hzAxis=IsDlgButtonChecked(box,736);d->simulate=IsDlgButtonChecked(box,401);
        d->geminal=IsDlgButtonChecked(box,402);d->longRange=IsDlgButtonChecked(box,403);
        d->strongCoupling=IsDlgButtonChecked(box,404);d->isotopeSplitting=IsDlgButtonChecked(box,405);
        SendDlgItemMessageW(d->settingsParent,732,CB_SETCURSEL,SendDlgItemMessageW(box,732,CB_GETCURSEL,0,0),0);
        SetDlgItemTextW(d->settingsParent,734,str);EndDialog(box,id);return TRUE;
    }
    bool remember=false;
    bool saveDefaults(const std::wstring& path)const{
        wchar_t value[120];
        swprintf(value,120,L"%d %.12g %d %d %d %d %d %d",solventIndex,protonMHz,hzAxis,simulate,geminal,longRange,strongCoupling,isotopeSplitting);
        return WritePrivateProfileStringW(L"NMR",L"Conditions",value,path.c_str())!=0;
    }
    void loadDefaults(const std::wstring& path){
        wchar_t value[120];GetPrivateProfileStringW(L"NMR",L"Conditions",L"",value,120,path.c_str());
        int solvent,hz,spin,g,l,strong,iso;double freq;
        if(swscanf(value,L"%d %lf %d %d %d %d %d %d",&solvent,&freq,&hz,&spin,&g,&l,&strong,&iso)!=8||
            solvent<1||solvent>=12||!std::isfinite(freq)||freq<40||freq>1500)return;
        solventIndex=solvent;protonMHz=freq;hzAxis=hz;simulate=spin;geminal=g;longRange=l;strongCoupling=strong;isotopeSplitting=iso;
    }
    HWND settingsParent=nullptr;
    void showSettings(HWND h){
        settingsParent=h;if(DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(872),h,settingsProc,(LPARAM)this)!=IDOK)return;
        simulated.clear();applyConditions(h);
        if(remember&&!saveDefaults(apppaths::dataFile(L"interface.ini")))MessageBoxW(h,L"无法保存默认设置",L"核磁预测",MB_OK);
        updateSimulation(h);
    }
    void updateSimulation(HWND h){
        chartKey.clear();
        simulated.clear();
        if(simulate){
            std::string flags="ta";if(geminal)flags+="g";if(longRange)flags+="l";if(strongCoupling)flags+="s";if(isotopeSplitting)flags+="i";
            std::string result,action="spin;"+std::string(solventKey(solventIndex))+";"+std::to_string(protonMHz)+";"+flags;
            if(chemservice::run(h,source,"text/xml","text/plain",action,&result)){
                std::istringstream stream(result);std::string record;
                while(std::getline(stream,record)){
                    std::istringstream fields(record);SpectrumLine line={};std::string owners;
                    if(!(fields>>line.ppm>>line.area>>owners))continue;
                    std::replace(owners.begin(),owners.end(),',',' ');
                    std::istringstream rows(owners);if(!(rows>>line.row)||line.row<0)continue;
                    int row;while(rows>>row)if(row>=0)line.sharedRows.push_back(row);
                    simulated.push_back(std::move(line));
                }
            }else{simulate=false;MessageBoxW(h,W(result).c_str(),L"耦合模拟",MB_OK);}
        }
        InvalidateRect(h,nullptr,TRUE);
    }
    void couplingSettings(HWND h){
        HMENU menu=CreatePopupMenu();
        const wchar_t* options[]={L"偕耦合",L"芳香长程耦合",L"强耦合",L"同位素裂分"};
        bool* switches[]={&geminal,&longRange,&strongCoupling,&isotopeSplitting};
        for(int i=0;i<4;++i)AppendMenuW(menu,MF_STRING|(*switches[i]?MF_CHECKED:0),i+1,options[i]);
        AppendMenuW(menu,MF_SEPARATOR,0,nullptr);AppendMenuW(menu,MF_STRING,5,L"计算并导出氢谱…");
        RECT r;GetWindowRect(GetDlgItem(h,743),&r);
        int id=TrackPopupMenu(menu,TPM_RETURNCMD,r.left,r.bottom,0,h,nullptr);DestroyMenu(menu);
        if(id>=1&&id<=4){*switches[id-1]=!*switches[id-1];return;}if(id!=5)return;
        wchar_t file[32768]=L"1H-coupling.svg";OPENFILENAMEW of={};of.lStructSize=sizeof(of);of.hwndOwner=h;
        of.lpstrFile=file;of.nMaxFile=32768;of.lpstrFilter=L"SVG (*.svg)\0*.svg\0\0";of.lpstrDefExt=L"svg";of.Flags=OFN_OVERWRITEPROMPT|OFN_PATHMUSTEXIST;
        if(!GetSaveFileNameW(&of))return;
        std::string flags;if(geminal)flags+="g";if(longRange)flags+="l";if(strongCoupling)flags+="s";if(isotopeSplitting)flags+="i";
        std::string result,action="spin;"+std::string(solventKey(solventIndex))+";"+std::to_string(protonMHz)+";"+flags;
        if(!chemservice::run(h,source,"text/xml","image/svg+xml",action,&result)){studio_i18n::messageBox(h,W(result).c_str(),L"氢谱",MB_OK);return;}
        try{chemservice::write(file,result);ShellExecuteW(h,L"open",file,nullptr,nullptr,SW_SHOWNORMAL);}
        catch(const std::exception& ex){studio_i18n::messageBox(h,W(ex.what()).c_str(),L"氢谱",MB_OK);}
    }
    void exportCorrelation(HWND h){
        const wchar_t* modes[]={L"COSY",L"HMQC",L"HMBC",L"NOESY",L"HSQC"};
        HMENU menu=CreatePopupMenu();
        for(int i=0;i<5;++i)AppendMenuW(menu,MF_STRING,i+1,modes[i]);
        RECT anchor;GetWindowRect(GetDlgItem(h,742),&anchor);
        int id=TrackPopupMenu(menu,TPM_RETURNCMD,anchor.left,anchor.bottom,0,h,nullptr);DestroyMenu(menu);
        if(!id)return;
        std::wstring mode=modes[id-1];wchar_t file[32768]={};wcscpy(file,(mode+L".svg").c_str());
        OPENFILENAMEW of={};of.lStructSize=sizeof(of);of.hwndOwner=h;of.lpstrFilter=L"SVG (*.svg)\0*.svg\0\0";of.lpstrFile=file;of.nMaxFile=32768;of.lpstrDefExt=L"svg";of.Flags=OFN_OVERWRITEPROMPT|OFN_PATHMUSTEXIST;
        if(!GetSaveFileNameW(&of))return;
        std::string svg;
        if(!chemservice::run(h,source,"text/xml","image/svg+xml","correlation;"+U(mode)+";"+solventKey(solventIndex),&svg)){
            studio_i18n::messageBox(h,W(svg).c_str(),L"二维谱",MB_OK|MB_ICONWARNING);return;
        }
        try{chemservice::write(file,svg);ShellExecuteW(h,L"open",file,nullptr,nullptr,SW_SHOWNORMAL);}
        catch(const std::exception& e){studio_i18n::messageBox(h,W(e.what()).c_str(),L"二维谱",MB_OK|MB_ICONWARNING);}
    }
    void saveCSV(HWND h){wchar_t file[32768]={};wcscpy(file,fluorine?L"19F-NMR-prediction.csv":carbon?L"13C-NMR-prediction.csv":L"1H-NMR-prediction.csv");OPENFILENAMEW of={};of.lStructSize=sizeof(of);of.hwndOwner=h;of.lpstrFilter=L"CSV 文件\0*.csv\0\0";of.lpstrFile=file;of.nMaxFile=32768;of.lpstrDefExt=L"csv";of.Flags=OFN_OVERWRITEPROMPT|OFN_PATHMUSTEXIST;if(studio_i18n::saveFileName(&of)){try{chemservice::write(file,"\xEF\xBB\xBF"+U(csv()));}catch(const std::exception& e){studio_i18n::messageBox(h,W(e.what()).c_str(),L"导出失败",MB_OK|MB_ICONERROR);}}}
    static LRESULT CALLBACK proc(HWND h,UINT msg,WPARAM w,LPARAM l){auto d=reinterpret_cast<NmrDialog*>(GetWindowLongPtrW(h,GWLP_USERDATA));
        if(msg==WM_NCCREATE){d=static_cast<NmrDialog*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);SetWindowLongPtrW(h,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(d));}
        if(!d)return DefWindowProcW(h,msg,w,l);
        if(msg==WM_APP+286){d->updateSimulation(h);return 0;}
        if(msg==WM_CREATE){d->window=h;if(!d->source.empty()){d->loadDefaults(apppaths::dataFile(L"interface.ini"));if(d->simulate)PostMessageW(h,WM_APP+286,0,0);}for(int i=0;i<3;++i)d->fractions[i]=std::max(150,std::min(850,int(GetPrivateProfileIntW(L"NMR",dividerKey(i),d->fractions[i],apppaths::dataFile(L"interface.ini").c_str()))));SetWindowLongPtrW(h,GWL_STYLE,GetWindowLongPtrW(h,GWL_STYLE)|WS_CLIPCHILDREN);d->dpi=GetDpiForWindow(h);if(!d->dpi)d->dpi=96;d->font=CreateFontW(-MulDiv(10,d->dpi,72),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Microsoft YaHei UI");
            auto child=[&](const wchar_t* kind,const wchar_t* text,DWORD style,int id){if(actionButton(id))style=(style&~BS_TYPEMASK)|BS_OWNERDRAW;HWND c=studio_i18n::createWindowEx(0,kind,text,WS_CHILD|WS_VISIBLE|style,0,0,10,10,h,(HMENU)(INT_PTR)id,GetModuleHandleW(0),0);if(actionButton(id))SetWindowSubclass(c,actionHover,1,reinterpret_cast<DWORD_PTR>(d));studio_i18n::sendMessage(c,WM_SETFONT,(WPARAM)d->font,TRUE);return c;};
            d->tabs=child(WC_TABCONTROLW,L"",WS_TABSTOP,730);const wchar_t* tabNames[]={L"¹H 氢谱",L"¹³C 碳谱",L"¹⁹F 氟谱"};for(int i=0;i<3;++i){TCITEMW item={};item.mask=TCIF_TEXT;item.pszText=const_cast<wchar_t*>(tabNames[i]);studio_i18n::sendMessage(d->tabs,TCM_INSERTITEMW,i,(LPARAM)&item);}auto heading=W(d->nucleus()+" NMR 预测");child(L"STATIC",heading.c_str(),0,720);child(L"STATIC",L"",SS_RIGHT,739);child(L"STATIC",L"核磁预测仅供参考。",0,721);child(L"BUTTON",L"设置",WS_TABSTOP,740);child(L"BUTTON",L"二维谱…",WS_TABSTOP,742);child(L"BUTTON",L"耦合模拟…",WS_TABSTOP,743);
            child(L"STATIC",L"溶剂",0,731);auto solvent=child(L"COMBOBOX",L"",WS_TABSTOP|CBS_DROPDOWNLIST|WS_VSCROLL,732);for(int i=0;i<12;++i)studio_i18n::sendMessage(solvent,CB_ADDSTRING,0,(LPARAM)solventName(i));studio_i18n::sendMessage(solvent,CB_SETCURSEL,d->solventIndex,0);
            child(L"STATIC",L"仪器 ¹H 频率 / MHz",0,733);auto frequency=child(L"COMBOBOX",L"",WS_TABSTOP|CBS_DROPDOWN|WS_VSCROLL,734);for(auto value:{60,100,200,300,400,500,600,700,800,900,1000,1200}){auto text=std::to_wstring(value);studio_i18n::sendMessage(frequency,CB_ADDSTRING,0,(LPARAM)text.c_str());}studio_i18n::setWindowText(frequency,std::to_wstring(d->protonMHz).c_str());
            d->spaceCombo(solvent);d->spaceCombo(frequency);
            child(L"BUTTON",L"应用条件",WS_TABSTOP,735);child(L"BUTTON",L"Hz 横轴",WS_TABSTOP|BS_AUTOCHECKBOX,736);child(L"STATIC",L"谱图 / 结构：滚轮缩放、拖动平移、双击复位",0,737);child(L"BUTTON",L"显示全谱",WS_TABSTOP,738);
            auto gain=child(TRACKBAR_CLASSW,L"峰高",WS_TABSTOP|TBS_VERT|TBS_NOTICKS,744);
            SendMessageW(gain,TBM_SETRANGE,TRUE,MAKELPARAM(0,100));SendMessageW(gain,TBM_SETPOS,TRUE,60);
            d->list=child(WC_LISTVIEWW,L"",WS_TABSTOP|LVS_REPORT|LVS_SINGLESEL|LVS_SHOWSELALWAYS,724);SetWindowSubclass(d->list,listHoverProc,1,reinterpret_cast<DWORD_PTR>(d));studio_i18n::sendMessage(d->list,LVM_SETEXTENDEDLISTVIEWSTYLE,0,LVS_EX_FULLROWSELECT|LVS_EX_DOUBLEBUFFER|LVS_EX_GRIDLINES);
            const wchar_t* titles[]={L"δ (ppm)",d->carbon?L"等价碳数":L"积分 (H)",L"原子序号",L"裂分（示意）",L"预测依据",L"Δν / Hz"};int widths[]={80,80,100,110,440,110};for(int i=0;i<6;++i){LVCOLUMNW col={};col.mask=LVCF_TEXT|LVCF_WIDTH;col.pszText=const_cast<wchar_t*>(titles[i]);col.cx=d->px(widths[i]);studio_i18n::sendMessage(d->list,LVM_INSERTCOLUMNW,i,(LPARAM)&col);}
            child(L"BUTTON",L"复制峰表",WS_TABSTOP,722);child(L"BUTTON",L"导出报告图…",WS_TABSTOP,723);child(L"BUTTON",L"复制报告图",WS_TABSTOP,725);child(L"BUTTON",L"导出 CSV…",WS_TABSTOP,726);child(L"BUTTON",L"关闭",WS_TABSTOP|BS_DEFPUSHBUTTON,IDCANCEL);d->layout(h);d->refreshResults(h);if(d->predictor||d->asyncPredictor)PostMessageW(h,WM_APP+93,0,0);return 0;}
        if(msg==WM_APP+93){d->loadTab(h,0);return 0;}if(msg==WM_APP+94){d->finishPrediction(h,uint64_t(w));return 0;}if(msg==WM_NOTIFY){auto header=reinterpret_cast<NMHDR*>(l);if(header->hwndFrom==d->list&&header->code==NM_CUSTOMDRAW)return d->drawHoverRow(reinterpret_cast<NMLVCUSTOMDRAW*>(l));if(header->hwndFrom==d->tabs&&header->code==TCN_SELCHANGE){d->loadTab(h,int(studio_i18n::sendMessage(d->tabs,TCM_GETCURSEL,0,0)));}else if(header->hwndFrom==d->list&&header->code==LVN_ITEMCHANGED){auto change=reinterpret_cast<NMLISTVIEW*>(l);if((change->uChanged&LVIF_STATE)&&(change->uNewState&LVIS_SELECTED)){d->chartFocus=change->iItem;d->chartZoom=1;d->invalidatePreview(h,1);}}return 0;}
        if(msg==WM_SETCURSOR||msg==WM_LBUTTONDOWN){
            POINT pt;GetCursorPos(&pt);ScreenToClient(h,&pt);
            if(msg==WM_LBUTTONDOWN)pt={GET_X_LPARAM(l),GET_Y_LPARAM(l)};
            for(int i=0;i<2;++i){auto r=d->dividerRect(h,i);if(PtInRect(&r,pt)){
                SetCursor(LoadCursorW(nullptr,MAKEINTRESOURCEW(i==0?32644:32645)));
                if(msg==WM_LBUTTONDOWN){d->divider=i+1;d->guide=r;SetCapture(h);d->toggleGuide(h);}return TRUE;
            }}
        }
        if(d->divider&&(msg==WM_MOUSEMOVE||msg==WM_LBUTTONUP||msg==WM_CAPTURECHANGED)){
            d->toggleGuide(h);int i=d->divider-1;
            RECT r;GetClientRect(h,&r);float ht=r.bottom*96.f/d->dpi,y=GET_Y_LPARAM(l)*96.f/d->dpi;
            if(msg==WM_CAPTURECHANGED){d->divider=0;return 0;}
            int value=i==0?1000*GET_X_LPARAM(l)/std::max(1L,r.right):i==1?int((y-plotTop-dividerGap-60)*1000/std::max(1.f,d->tableEnd(ht)-plotTop-144)):int((ht-136-y)*500/std::max(32.f,(ht-420)*.24f));
            int old=d->fractions[i];d->fractions[i]=std::max(150,std::min(850,value));
            if(msg==WM_MOUSEMOVE){d->guide=d->dividerRect(h,i);d->fractions[i]=old;d->toggleGuide(h);}
            else{d->divider=0;ReleaseCapture();WritePrivateProfileStringW(L"NMR",dividerKey(i),std::to_wstring(d->fractions[i]).c_str(),apppaths::dataFile(L"interface.ini").c_str());d->layout(h);}
            return 0;
        }
        if(msg==WM_TIMER&&w==chartWheelTimer){
            KillTimer(h,chartWheelTimer);
            d->wheelFramePending=false;
            d->invalidatePreview(h,1);
            return 0;
        }
        if(msg==WM_MOUSEWHEEL&&!d->peaks.empty()){
            d->setHover(nullptr,-1);POINT point={GET_X_LPARAM(l),GET_Y_LPARAM(l)};ScreenToClient(h,&point);Vec2 p(point.x*96.0/d->dpi,point.y*96.0/d->dpi);RectF chart,molecule;d->previewRects(h,&chart,&molecule);double factor=std::pow(1.25,double(GET_WHEEL_DELTA_WPARAM(w))/WHEEL_DELTA);
            if(insidePreview(chart,p)){
                double previous=d->chartZoom;
                d->zoomChart(chart,p.x,factor);
                if(previous!=d->chartZoom&&!d->wheelFramePending){
                    d->wheelFramePending=SetTimer(h,chartWheelTimer,16,nullptr)!=0;
                    if(!d->wheelFramePending)d->invalidatePreview(h,1);
                }
                return 0;
            }
            if(insidePreview(molecule,p)&&d->structure){d->zoomStructure(molecule,p,factor);d->invalidatePreview(h,2);return 0;}
        }
        if((msg==WM_LBUTTONDOWN||msg==WM_LBUTTONDBLCLK)&&!d->peaks.empty()){
            Vec2 p(GET_X_LPARAM(l)*96.0/d->dpi,GET_Y_LPARAM(l)*96.0/d->dpi);RectF chart,molecule;d->previewRects(h,&chart,&molecule);int area=insidePreview(chart,p)?1:insidePreview(molecule,p)&&d->structure?2:0;
            if(area){d->setHover(nullptr,-1);if(msg==WM_LBUTTONDBLCLK){if(area==1)d->resetChart();else{d->structureZoom=1;d->structurePan=Vec2();}d->previewDrag=0;if(GetCapture()==h)ReleaseCapture();d->invalidatePreview(h,area);return 0;}
                if(area==2&&d->paintBuffer){
                    UpdateWindow(h);
                    float scale=d->dpi/96.f;
                    Rect crop(int(molecule.X*scale),int((molecule.Y+22)*scale),int(molecule.Width*scale),int((molecule.Height-22)*scale));
                    d->captureStructure(crop);if(d->dragPixels.empty())d->dragImage.reset(d->paintBuffer->Clone(crop,PixelFormat32bppRGB));
                    if(d->dragImage&&d->dragImage->GetLastStatus()!=Ok)d->dragImage.reset();
                }
                d->previewDrag=area;d->panPress=p;d->panStart=d->structurePan;double low,high;d->chartRange(true,&low,&high);d->panChartCenter=(low+high)*.5;SetCapture(h);return 0;}
        }
        if(msg==WM_MOUSELEAVE&&d->hoverSource==h)d->setHover(nullptr,-1);
        if(msg==WM_MOUSEMOVE&&!d->previewDrag&&!d->divider){
            PointF point(GET_X_LPARAM(l)*96.f/d->dpi,GET_Y_LPARAM(l)*96.f/d->dpi);
            int row=hitRow(d->chartHits,point);
            d->setHover(h,row>=0?row:hitRow(d->structureHits,point));trackLeave(h);
        }
        if(msg==WM_MOUSEMOVE&&d->previewDrag){
            Vec2 p(GET_X_LPARAM(l)*96.0/d->dpi,GET_Y_LPARAM(l)*96.0/d->dpi),delta=p-d->panPress;RectF chart,molecule;d->previewRects(h,&chart,&molecule);
            if(d->previewDrag==2)d->structurePan=d->panStart+delta;
            else if(d->chartZoom>1){double low,high,baseLow,baseHigh;d->chartRange(true,&low,&high);d->baseChartRange(true,&baseLow,&baseHigh);double span=high-low;d->chartCenter=std::max(baseLow+span*.5,std::min(baseHigh-span*.5,d->panChartCenter+delta.x*span/std::max(1.f,chart.Width-62)));}
            if(d->previewDrag==2||d->chartZoom>1)d->invalidatePreview(h,d->previewDrag);return 0;
        }
        if((msg==WM_LBUTTONUP||msg==WM_CAPTURECHANGED)&&d->previewDrag){d->invalidatePreview(h,d->previewDrag);d->dragImage.reset();d->dragPixels.clear();d->structureKey.clear();d->previewDrag=0;if(GetCapture()==h)ReleaseCapture();return 0;}
        if(msg==WM_CAPTURECHANGED)d->previewDrag=0;
        if(msg==WM_DRAWITEM){
            auto item=reinterpret_cast<DRAWITEMSTRUCT*>(l);
            if(item&&item->CtlType==ODT_BUTTON&&actionButton(item->CtlID)){
                HIGHCONTRASTW contrast={sizeof(HIGHCONTRASTW)};
                SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof(contrast),&contrast,0);
                if(contrast.dwFlags&HCF_HIGHCONTRASTON){
                    RECT r=item->rcItem;auto dc=item->hDC;int saved=SaveDC(dc);
                    DrawFrameControl(dc,&r,DFC_BUTTON,DFCS_BUTTONPUSH|((item->itemState&ODS_SELECTED)?DFCS_PUSHED:0));
                    wchar_t caption[128]={};GetWindowTextW(item->hwndItem,caption,128);
                    SelectObject(dc,d->font);SetBkMode(dc,TRANSPARENT);SetTextColor(dc,GetSysColor(item->itemState&ODS_DISABLED?COLOR_GRAYTEXT:COLOR_BTNTEXT));
                    DrawTextW(dc,caption,-1,&r,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
                    if(item->itemState&ODS_FOCUS){InflateRect(&r,-3,-3);DrawFocusRect(dc,&r);}RestoreDC(dc,saved);
                }else studio_ui::button(item,false,item->hwndItem==d->hotAction&&!(item->itemState&ODS_DISABLED),d->dpi/96.f,true);
                return TRUE;
            }
        }
        if(msg==WM_ERASEBKGND)return 1;
        if(msg==WM_VSCROLL&&(HWND)l==GetDlgItem(h,744)){
            d->amplitude=pow(2.,(60.-SendMessageW((HWND)l,TBM_GETPOS,0,0))/15.);
            InvalidateRect(h,nullptr,FALSE);return 0;
        }
        if(msg==WM_SIZE){d->dragPixels.clear();d->layout(h);return 0;}if(msg==WM_PAINT){PAINTSTRUCT ps;auto dc=BeginPaint(h,&ps);d->paint(h,dc,&ps.rcPaint);EndPaint(h,&ps);return 0;}
        if(msg==WM_GETMINMAXINFO){auto m=(MINMAXINFO*)l;m->ptMinTrackSize={d->px(850),d->px(610)};return 0;}
        if(msg==WM_COMMAND){if(LOWORD(w)==743)d->couplingSettings(h);if(LOWORD(w)==742)d->exportCorrelation(h);if(LOWORD(w)==740){d->showSettings(h);}if(LOWORD(w)==735)d->applyConditions(h);if(LOWORD(w)==736){d->hzAxis=studio_i18n::sendMessage(GetDlgItem(h,736),BM_GETCHECK,0,0)==BST_CHECKED;d->invalidatePreview(h,1);}if(LOWORD(w)==738){d->resetChart();ListView_SetItemState(d->list,-1,0,LVIS_SELECTED);d->invalidatePreview(h,1);}if(LOWORD(w)==722)d->copy(h);if(LOWORD(w)==723)d->saveReport(h);if(LOWORD(w)==725)d->copyReport(h);if(LOWORD(w)==726)d->saveCSV(h);if(LOWORD(w)==IDCANCEL){if(d->closePage)d->closePage();else DestroyWindow(h);}return 0;}
        if(msg==WM_DESTROY){d->cancelPredictions();d->window=0;return 0;}if(msg==WM_CLOSE){if(d->closePage)d->closePage();else DestroyWindow(h);return 0;}return DefWindowProcW(h,msg,w,l);}
    static void applyAnnotations(Document& doc,const std::vector<Peak>& peaks,const std::map<int,ObjectId>& ids,bool carbon,bool fluorine=false){
        std::map<ObjectId,std::vector<Peak>> atoms;for(auto p:peaks){std::istringstream in(p.atom);std::string id;while(std::getline(in,id,',')){auto found=ids.find(atoi(id.c_str()));if(found!=ids.end())atoms[found->second].push_back(p);}}
        std::vector<Box> occupied;for(const auto& atom:doc.atoms().records())if(atom.isAlive()){double r=doc.atomLabel(atom.id).empty()?2:doc.defaultTextSize()*.65;occupied.push_back(Box(atom.position-Vec2(r,r),atom.position+Vec2(r,r)));}
        for(const auto& entry:atoms){auto ref=ObjectRef(ObjectKind::Atom,entry.first);const auto& atom=*doc.atoms().get(entry.first);auto& bag=doc.extensions(ref);tinyxml2::XMLDocument tags;
            if(auto raw=bag.findValue("studio.atom.tags"))tags.Parse(raw->c_str());if(!tags.RootElement())tags.InsertEndChild(tags.NewElement("tags"));auto root=tags.RootElement();
            for(auto t=root->FirstChildElement("tag");t;){auto next=t->NextSiblingElement("tag");auto name=t->Attribute("name");if(name&&std::string(name).find("MoleculeStudio.NMR.")==0)root->DeleteChild(t);t=next;}
            double size=std::max(6.,doc.defaultTextSize()*.8),w=0;std::vector<std::string> labels;
            for(auto p:entry.second){char label[32];snprintf(label,sizeof(label),"%.2f",p.ppm);labels.push_back(p.label.empty()?std::string(label):p.label);w=std::max(w,size*.56*labels.back().size());}
            double height=size*1.15*labels.size(),best=1e100;Vec2 offset;
            for(int step=0;step<32;++step){double angle=step*6.283185307179586/32;Vec2 dir(cos(angle),sin(angle));double radius=doc.defaultTextSize()*1.5+std::max(w,height)*.35;Vec2 center=atom.position+dir*radius;Box box(center-Vec2(w*.5,height*.5),center+Vec2(w*.5,height*.5));double score=0;
                for(auto b:occupied){double x=std::max(0.,std::min(box.max.x,b.max.x+2)-std::max(box.min.x,b.min.x-2)),y=std::max(0.,std::min(box.max.y,b.max.y+2)-std::max(box.min.y,b.min.y-2));score+=x*y*100;}
                for(const auto& b:doc.bonds().records())if(b.isAlive()&&(b.beginAtom==entry.first||b.endAtom==entry.first)){Vec2 v=doc.atoms().get(b.beginAtom==entry.first?b.endAtom:b.beginAtom)->position-atom.position;double l=length(v);if(l>0)score+=std::pow(std::max(0.,dot(dir,v*(1/l))),8)*100;}
                score+=step*.001;if(score<best){best=score;offset=box.min-atom.position+Vec2(0,size*.85);}}
            occupied.push_back(Box(atom.position+offset-Vec2(0,size*.85),atom.position+offset+Vec2(w,height-size*.85)));
            for(size_t i=0;i<labels.size();++i){auto t=tags.NewElement("tag");if(entry.second[i].predictionRow>=0)t->SetAttribute("predictionRow",entry.second[i].predictionRow);t->SetAttribute("name",fluorine?"MoleculeStudio.NMR.19F":carbon?"MoleculeStudio.NMR.13C":"MoleculeStudio.NMR.1H");t->SetAttribute("dx",offset.x);t->SetAttribute("dy",offset.y+size*1.15*i);auto quality=entry.second[i].quality;t->SetAttribute("color",quality=="good"?0x0000ffffu:quality=="medium"?0xcc00ccffu:0xdd2222ffu);auto r=tags.NewElement("s");r->SetAttribute("font",doc.defaultFont().c_str());r->SetAttribute("size",size);r->SetText(labels[i].c_str());t->InsertEndChild(r);root->InsertEndChild(t);}
            tinyxml2::XMLPrinter printer;tags.Print(&printer);bag.set("studio.atom.tags",printer.CStr());
        }
    }
    HWND hotAction=nullptr;
    static bool actionButton(int id){
        switch(id){case 722:case 723:case 725:case 726:case 738:case 740:case 742:return true;default:return false;}
    }
    static LRESULT CALLBACK actionHover(HWND h,UINT msg,WPARAM w,LPARAM l,UINT_PTR id,DWORD_PTR data){
        auto d=reinterpret_cast<NmrDialog*>(data);
        if(msg==WM_MOUSEMOVE&&d->hotAction!=h){
            HWND old=d->hotAction;d->hotAction=h;trackLeave(h);
            if(old)InvalidateRect(old,nullptr,FALSE);InvalidateRect(h,nullptr,FALSE);
        }else if(msg==WM_MOUSELEAVE&&d->hotAction==h){d->hotAction=nullptr;InvalidateRect(h,nullptr,FALSE);}
        else if(msg==WM_NCDESTROY){if(d->hotAction==h)d->hotAction=nullptr;RemoveWindowSubclass(h,actionHover,id);}
        return DefSubclassProc(h,msg,w,l);
    }
    HWND createEmbedded(HWND parent){
        embedded=true;WNDCLASSEXW wc={};wc.cbSize=sizeof(wc);wc.style=CS_DBLCLKS;wc.lpfnWndProc=proc;wc.hInstance=GetModuleHandleW(0);wc.hCursor=LoadCursorW(0,MAKEINTRESOURCEW(32512));wc.lpszClassName=L"MoleculeStudioNmrPage";RegisterClassExW(&wc);
        RECT r;GetClientRect(parent,&r);return studio_i18n::createWindowEx(WS_EX_CONTROLPARENT,wc.lpszClassName,L"核磁预测",WS_CHILD|WS_VISIBLE|WS_CLIPCHILDREN,0,40,std::max(1,int(r.right)),std::max(1,int(r.bottom)-40),parent,0,wc.hInstance,this);
    }
    static bool show(HWND owner,const std::string& result,std::vector<Peak>* assigned=0,const std::string& source="",std::shared_ptr<Session>* illustrated=0,bool interactive=false){NmrDialog d;d.owner=owner;d.source=source;if(interactive){d.asyncPredictor=[source](const std::string& action,std::string* result,const std::atomic<bool>* cancel){return chemservice::run(nullptr,source,"text/xml","text/x-moleculestudio-nmr",action,result,cancel);};}else{if(!d.parse(result))return false;if(!source.empty())d.prepareStructure(source);}WNDCLASSEXW wc={};wc.cbSize=sizeof(wc);wc.style=CS_DBLCLKS;wc.lpfnWndProc=proc;wc.hInstance=GetModuleHandleW(0);wc.hCursor=LoadCursorW(0,MAKEINTRESOURCEW(32512));wc.hbrBackground=nullptr;wc.lpszClassName=L"MoleculeStudioNmrResults";RegisterClassExW(&wc);
        UINT dpi=GetDpiForWindow(owner);if(!dpi)dpi=96;RECT parent;GetWindowRect(owner,&parent);int width=MulDiv(1100,dpi,96),height=MulDiv(720,dpi,96);MONITORINFO mi={};mi.cbSize=sizeof(mi);GetMonitorInfoW(MonitorFromWindow(owner,MONITOR_DEFAULTTONEAREST),&mi);width=std::min(width,int(mi.rcWork.right-mi.rcWork.left));height=std::min(height,int(mi.rcWork.bottom-mi.rcWork.top));
        HWND h=studio_i18n::createWindowEx(WS_EX_DLGMODALFRAME,wc.lpszClassName,L"预测核磁 — Molecule Studio",WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,(mi.rcWork.left+mi.rcWork.right-width)/2,(mi.rcWork.top+mi.rcWork.bottom-height)/2,width,height,owner,0,wc.hInstance,&d);if(!h)return false;
        EnableWindow(owner,FALSE);ShowWindow(h,SW_SHOW);MSG msg;while(IsWindow(h)&&GetMessageW(&msg,0,0,0)>0){if(!IsDialogMessageW(h,&msg)){TranslateMessage(&msg);DispatchMessageW(&msg);}}EnableWindow(owner,TRUE);SetForegroundWindow(owner);if(d.font){DeleteObject(d.font);d.font=0;}if(assigned&&d.annotate)*assigned=d.originalPeaks.empty()?d.peaks:d.originalPeaks;if(illustrated)*illustrated=d.structure;return true;}
};
#endif

