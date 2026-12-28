#ifndef STUDIO_INLINE_TEXT_HPP
#define STUDIO_INLINE_TEXT_HPP
#include "chem_italic.hpp"
#include "carbonyl_input.hpp"
#include "chem_completion.hpp"
#include "engine/ion_labels.hpp"
#include "engine/bond_hydrogens.hpp"
#include "text_tidy_backup.hpp"
// Host callbacks for the inline text editor. They are injected at
// initialize() and required by begin(): a missing host throws immediately,
// so the silent "typing goes nowhere" failure mode of unwired callbacks
// cannot happen.
struct TextEditHost {
    virtual ~TextEditHost() {}
    virtual void textEditChanged() = 0;
    virtual void textEditSelectionChanged() = 0;
    virtual void textEditCompositionChanged(bool on) = 0;
    virtual void textEditFinishing() = 0;
};
// The in-place text editor is one borderless RichEdit placed at the text's
// document position. Caret, selection, IME composition and mouse handling are
// the control's own; the document is written exactly once, by the commit
// command in finish().
//
struct InlineTextEditor {
    std::function<bool(UINT,WPARAM)> shortcut;
    Session* session=nullptr;HWND owner=0,canvas=0,hwnd=0,acceptButton=0,cancelButton=0,help=0;WNDPROC original=nullptr;
    TextEditHost* host=nullptr;
    std::string pendingSiteChoices;
    HWND alternateView=nullptr;
    POINT alternatePoint={};
    void setAlternateView(HWND view,POINT point){if(active){alternateView=view;alternatePoint=point;position();}}
    std::function<void(const Error&,bool,ObjectId)> completed;
    ObjectId text=kInvalidObjectId,atom=kInvalidObjectId;Vec2 anchor;
    bool continuousText=false;
    bool active=false,loading=false,composing=false,closing=false,refreshPending=false,suppressReturnChar=false;double size=10,zoom=1;
    // Silence synthetic selections used when reading or applying rich formatting.
    struct QuietEdit {
        InlineTextEditor& editor; bool loading; LRESULT mask;
        QuietEdit(InlineTextEditor& e):editor(e),loading(e.loading){e.loading=true;mask=studio_i18n::sendMessage(e.hwnd,EM_SETEVENTMASK,0,0);}
        ~QuietEdit(){studio_i18n::sendMessage(editor.hwnd,EM_SETEVENTMASK,0,mask);editor.loading=loading;}
    };
    LONG appliedZoom=0,appliedZoomDenominator=0;int appliedWrap=-1;
    // Defaults follow the ChemDraw/ACS Document 1996 preset (Arial 10); the App
    // overwrites them from the document defaults as soon as one exists.
    double nextSize=10;std::string nextFamily="Arial";uint16_t nextFlags=0;
    std::string family="Arial";TextFormat format;std::vector<TextRun> initial;std::vector<uint32_t> initialColors,runColors;
    int contentWidth=12,contentHeight=20,ascent=15;double widthLimit=0,lineHeight=0;
    bool resizing=false;int resizeEdge=0;std::wstring spacingFace;
    std::vector<std::wstring> measuredStyles;
    std::wstring ascentKey;int lastX=0,lastY=0,lastW=0,lastH=0;
    void initialize(HWND parent,HWND surface,Session* s,TextEditHost* h){owner=parent;canvas=surface;session=s;host=h;nextSize=s->doc.defaultTextSize();nextFamily=s->doc.defaultFont().empty()?"Arial":s->doc.defaultFont();LoadLibraryW(L"Msftedit.dll");
        if(!host)throw std::runtime_error("文字编辑器缺少宿主回调");
        hwnd=studio_i18n::createWindowEx(0,L"RICHEDIT50W",L"",WS_CHILD|ES_MULTILINE|ES_NOHIDESEL|ES_WANTRETURN|ES_AUTOHSCROLL,0,0,12,20,parent,(HMENU)301,GetModuleHandleW(0),0);
        if(!hwnd)throw std::runtime_error("无法创建原位文字编辑器");SetWindowLongPtrW(hwnd,GWLP_USERDATA,(LONG_PTR)this);original=(WNDPROC)SetWindowLongPtrW(hwnd,GWLP_WNDPROC,(LONG_PTR)proc);
        studio_i18n::sendMessage(hwnd,EM_EXLIMITTEXT,0,65536);studio_i18n::sendMessage(hwnd,EM_SETBKGNDCOLOR,0,RGB(255,255,255));studio_i18n::sendMessage(hwnd,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,0);studio_i18n::sendMessage(hwnd,EM_SETEVENTMASK,0,ENM_CHANGE|ENM_SELCHANGE|ENM_REQUESTRESIZE);
        // Keep the native input context and Asian language defaults. A fresh HIMC
        // loses the user's conversion state; automatic keyboard switching can
        // silently select English when applying our Latin chemical fonts.
        HIMC context=ImmGetContext(hwnd);if(context)ImmReleaseContext(hwnd,context);else ImmAssociateContextEx(hwnd,nullptr,IACE_DEFAULT);
        auto language=studio_i18n::sendMessage(hwnd,EM_GETLANGOPTIONS,0,0);
        studio_i18n::sendMessage(hwnd,EM_SETLANGOPTIONS,0,(language|IMF_DUALFONT)&~(IMF_AUTOKEYBOARD|IMF_AUTOFONT));
        studio_i18n::sendMessage(hwnd,EM_SETEDITSTYLE,SES_USECTF,SES_USECTF|SES_NOIME);studio_i18n::sendMessage(hwnd,EM_SETTARGETDEVICE,0,1);
        acceptButton=studio_i18n::createWindow(L"BUTTON",L"保存",WS_CHILD|BS_PUSHBUTTON,0,0,1,1,owner,(HMENU)304,GetModuleHandleW(0),0);
        cancelButton=studio_i18n::createWindow(L"BUTTON",L"取消",WS_CHILD|BS_PUSHBUTTON,0,0,1,1,owner,(HMENU)305,GetModuleHandleW(0),0);
        help=studio_i18n::createWindow(L"STATIC",L"",WS_CHILD|SS_CENTERIMAGE,0,0,1,1,owner,(HMENU)306,GetModuleHandleW(0),0);
        for(auto control:{acceptButton,cancelButton,help})studio_i18n::sendMessage(control,WM_SETFONT,(WPARAM)GetStockObject(DEFAULT_GUI_FONT),TRUE);
    }
    ObjectRef editingObject()const{return atom!=kInvalidObjectId?ObjectRef(ObjectKind::Atom,atom):ObjectRef(ObjectKind::Text,text);}
    double pixelsPerUnit()const{return session->view().scale*session->view().dpiScale;}
    double currentWidth()const{double pp=pixelsPerUnit();return widthLimit>0?widthLimit:(pp>0?contentWidth/pp:0);}
    int edgeAt(int x)const{RECT rc;GetClientRect(hwnd,&rc);int hot=std::max(4,int(std::lround(5*session->view().dpiScale)));if(x<=hot)return 3;if(x>=rc.right-hot)return 4;return 0;}
    void beginResize(int edge){resizing=true;resizeEdge=edge;double width=std::max(2.0,currentWidth());widthLimit=width;session->input.setFocus(interaction::InputFocus::TextEntry);SetCapture(hwnd);resize();}
    void updateResize(int x,int y){if(!resizing)return;POINT point={x,y};MapWindowPoints(hwnd,canvas,&point,1);Vec2 at=session->view().toDocument(Vec2(point.x,point.y));double minimum=std::max(2.0,size*0.5);int align=format.align>2?0:int(format.align);double width=std::max(minimum,currentWidth());double left=anchor.x-(align==1?width*.5:align==2?width:0.0),right=left+width;if(resizeEdge==4)right=std::max(left+minimum,at.x);else left=std::min(right-minimum,at.x);double next=right-left;widthLimit=next;anchor.x=align==1?left+next*.5:align==2?right:left;resize();SetCursor(LoadCursorW(0,MAKEINTRESOURCEW(32644)));}
    void finishResize(){if(!resizing)return;resizing=false;if(GetCapture()==hwnd)ReleaseCapture();resize();SetFocus(hwnd);}
    static DWORD effects(uint16_t flags){return (flags&kBold?CFE_BOLD:0)|(flags&kItalic?CFE_ITALIC:0)|(flags&kUnderline?CFE_UNDERLINE:0)|(flags&kSubscript?CFE_SUBSCRIPT:0)|(flags&kSuperscript?CFE_SUPERSCRIPT:0);}
    CHARFORMAT2W style(const TextRun& r)const{CHARFORMAT2W c={};c.cbSize=sizeof(c);c.dwMask=CFM_FACE|CFM_SIZE|CFM_BOLD|CFM_ITALIC|CFM_UNDERLINE|CFM_SUBSCRIPT|CFM_SUPERSCRIPT|CFM_COLOR|CFM_CHARSET;c.dwEffects=effects(r.flags);auto color=format.colorRGBA;c.crTextColor=(color&255)?RGB((color>>24)&255,(color>>16)&255,(color>>8)&255):RGB(0,0,0);c.bCharSet=DEFAULT_CHARSET;c.yHeight=LONG(std::lround((r.size>0?r.size:size)*20));auto f=W(r.fontName.empty()?family:r.fontName);wcsncpy(c.szFaceName,f.c_str(),LF_FACESIZE-1);return c;}
    std::wstring value()const{GETTEXTLENGTHEX n={GTL_NUMCHARS|GTL_PRECISE,1200};LRESULT length=studio_i18n::sendMessage(hwnd,EM_GETTEXTLENGTHEX,(WPARAM)&n,0);std::wstring out(size_t(std::max<LRESULT>(0,length))+2,L'\0');GETTEXTEX get={};get.cb=DWORD(out.size()*sizeof(wchar_t));get.codepage=1200;auto got=studio_i18n::sendMessage(hwnd,EM_GETTEXTEX,(WPARAM)&get,(LPARAM)&out[0]);out.resize(size_t(std::max<LRESULT>(0,got)));return out;}
    void select(LONG a,LONG b){CHARRANGE r={a,b};studio_i18n::sendMessage(hwnd,EM_EXSETSEL,0,(LPARAM)&r);}
    void pointCaret(Vec2 pixel,bool word=false){POINT point={LONG(pixel.x),LONG(pixel.y)};MapWindowPoints(canvas,hwnd,&point,1);LONG index=LONG(studio_i18n::sendMessage(hwnd,EM_CHARFROMPOS,0,(LPARAM)&point));if(index<0)index=0;LONG start=index,end=index;if(word){start=LONG(studio_i18n::sendMessage(hwnd,EM_FINDWORDBREAK,WB_LEFT,index+1));end=LONG(studio_i18n::sendMessage(hwnd,EM_FINDWORDBREAK,WB_RIGHT,index));}select(start,end);SetFocus(hwnd);}
    // Line spacing equal to the canvas layout's. The layout advances every
    // line by the block-wide maximum ascent and descent over the runs' own
    // fonts and sizes (rich_text.cpp; no external leading, scripts shifted),
    // so the exact rule uses that same maximum. Metrics must come from the
    // runs actually in the control: text typed through an East Asian IME
    // carries the EA font, whose metrics differ from the latin default
    // family, and using the default alone left the editor's lines tighter
    // than the committed ones. bLineSpacingRule 3 is "at least" in RichEdit
    // and silently loses to the font's natural height; 4 is the fixed rule.
    void applyCanvasLineSpacing(const CHARFORMAT2W* inputStyle=nullptr){
        if(!session)return;
        QuietEdit quiet(*this);
        double maxAsc=0,maxDesc=0;
        std::vector<TextRun> current;
        if(inputStyle){TextRun r;r.fontName=U(inputStyle->szFaceName);r.size=inputStyle->yHeight/20.;r.flags=(inputStyle->dwEffects&CFE_BOLD?kBold:0)|(inputStyle->dwEffects&CFE_ITALIC?kItalic:0)|(inputStyle->dwEffects&CFE_SUPERSCRIPT?kSuperscript:0)|(inputStyle->dwEffects&CFE_SUBSCRIPT?kSubscript:0);current.push_back(r);}
        else current=runs();
        if(current.empty()){
            text::FontSpec spec(family,(format.flags&kBold)!=0,(format.flags&kItalic)!=0);
            text::LineMetrics m;if(session->glyphs.lineMetrics(spec,&m)){maxAsc=m.ascent*(size>0?size:10.0);maxDesc=m.descent*(size>0?size:10.0);}
        }else for(const auto& r:current){
            text::FontSpec spec(r.fontName.empty()?family:r.fontName,(r.flags&kBold)!=0,(r.flags&kItalic)!=0);
            text::LineMetrics m;if(!session->glyphs.lineMetrics(spec,&m))continue;
            double sz=(r.size>0?r.size:size);
            double asc=m.ascent*sz,desc=m.descent*sz;
            if(r.flags&kSuperscript){double s=sz*0.75;asc=s*0.36+m.ascent*s;desc=0;}
            if(r.flags&kSubscript){double s=sz*0.75;asc=0;desc=s*0.18+m.descent*s;}
            if(asc>maxAsc)maxAsc=asc;
            if(desc>maxDesc)maxDesc=desc;
        }
        double line=maxAsc+maxDesc;
        if(!(line>0))return;
        if(inputStyle)line=std::max(line,lineHeight);
        if(std::abs(line-lineHeight)<.025)return;
        lineHeight=line;
        CHARRANGE saved;studio_i18n::sendMessage(hwnd,EM_EXGETSEL,0,(LPARAM)&saved);
        select(0,-1);
        PARAFORMAT2 p={};p.cbSize=sizeof(p);p.dwMask=PFM_LINESPACING;p.bLineSpacingRule=4;p.dyLineSpacing=LONG(std::lround(line*20));
        studio_i18n::sendMessage(hwnd,EM_SETPARAFORMAT,0,(LPARAM)&p);
        studio_i18n::sendMessage(hwnd,EM_EXSETSEL,0,(LPARAM)&saved);
    }
    // A carbon that carries no user label is opened for typing EMPTY. Showing the
    // implicit "C" forced a delete before the first character, both when the label
    // was reached from a bond endpoint and from the text tool's type-to-label path.
    // Labels that really are text (nicknames, explicit text, manual hydrogens,
    // charges, isotopes, radicals) still open with their own runs.
    bool blankStart(ObjectId a)const{
        if(a==kInvalidObjectId||!session)return false;
        const auto* atom=session->doc.atoms().alive(a);if(!atom||atom->element!=6)return false;
        if(atom->semantics.charge||atom->semantics.isotope||atom->semantics.radical)return false;
        const auto& bag=static_cast<const Document&>(session->doc).extensions(ObjectRef(ObjectKind::Atom,a));
        if(bag.findValue("studio.nickname.fragment")||bag.findValue("studio.hydrogens.manual")||bag.findValue("studio.label.text")||bag.findValue("studio.atom.runs"))return false;
        auto label=session->doc.atomLabel(a);return label.empty()||label=="C";
    }
    bool manualCase=false;
    void removeInheritedChemicalItalics(){
        if(!chemcompletion::formulaLayout()||(format.flags&kItalic)||initial.empty())return;
        const auto& doc=static_cast<const Document&>(session->doc);
        const auto saved=doc.extensions(editingObject()).findValue(textbackup::key());
        if(!saved)return;
        tinyxml2::XMLDocument backup;
        if(backup.Parse(saved->c_str())!=tinyxml2::XML_SUCCESS||!backup.RootElement())return;
        const auto first=backup.RootElement()->FirstChildElement("s");
        if(!first)return;
        for(auto run=first;run;run=run->NextSiblingElement("s"))
            if(run->UnsignedAttribute("flags")&kItalic)return;

        std::wstring current;
        for(const auto& run:initial)current+=W(run.utf8);
        const auto mask=automaticItalics(current);
        if(mask.size()!=current.size()||!chemcompletion::savedFormat(U(current)).empty())return;
        // RichEdit uses the first run's style when its entire selection is
        // replaced. Load automatic italics as upright editing text and let the
        // chemical pass recalculate them for the newly committed spelling.
        size_t start=0;
        for(auto& run:initial){
            const size_t end=start+W(run.utf8).size();
            if(end>start&&(run.flags&kItalic)&&
               std::all_of(mask.begin()+start,mask.begin()+end,[](uint8_t italic){return italic!=0;}))
                run.flags&=~kItalic;
            start=end;
        }
    }
    void begin(ObjectId t,ObjectId a,Vec2 p,bool atEnd=true,double wrap=0){
        if(t!=kInvalidObjectId&&static_cast<const Document&>(session->doc).extensions({ObjectKind::Text,t}).findValue("pst.attr.MoleculeStudioLocked")){
            session->status="请先解锁选中的文字";return;
        }
        alternateView=nullptr;
        if(active&&!finish(true).ok())return;
        manualCase=false;ImmAssociateContextEx(canvas,nullptr,IACE_DEFAULT);session->cancel();resizing=false;text=t;atom=a;anchor=p;widthLimit=a==kInvalidObjectId?wrap:0;
        composing=false;spacingFace.clear();measuredStyles.clear();ascentKey.clear();lineHeight=0;format=TextFormat();format.colorRGBA=session->graphicsColor;size=nextSize;family=nextFamily;format.flags=nextFlags;initial.clear();initialColors.clear();
        if(a!=kInvalidObjectId){format.colorRGBA=0x000000FFu;size=10;if(auto v=session->doc.documentExtensions().findValue("studio.style.LabelSize"))size=std::atof(v->c_str());family=session->doc.defaultFont();if(auto f=session->doc.documentExtensions().findValue("studio.style.LabelFontName"))family=*f;anchor=session->doc.atoms().get(a)->position;TextRun r;r.fontName=family;r.size=size;r.utf8=session->doc.atomLabel(a);if(r.utf8.empty())r.utf8=core::elementSymbol(session->doc.atoms().get(a)->element);initial=studioatom::runs(session->doc,a);if(initial.empty())initial.push_back(r);auto shown=nicknameform::visibleChoice(r.utf8);if(shown!=r.utf8)nicknameform::trimChoiceRuns(initial,shown.size());if(blankStart(a))initial.clear();}
        else if(t!=kInvalidObjectId){auto r=session->doc.texts().get(t);anchor=r->position;size=r->size>0?r->size:size;format=r->format;family=format.fontName.empty()?session->doc.defaultFont():format.fontName;initial=session->doc.runs(t);}
        if(t!=kInvalidObjectId){const auto& bag=static_cast<const Document&>(session->doc).extensions(ObjectRef(ObjectKind::Text,t));if(auto width=bag.findValue("studio.text.width"))widthLimit=std::max(0.,std::atof(width->c_str()));}
        if(t!=kInvalidObjectId||a!=kInvalidObjectId){auto& bag=static_cast<const Document&>(session->doc).extensions(editingObject());if(auto colors=bag.findValue("studio.text.colors")){std::istringstream in(*colors);uint32_t c;while(in>>c)initialColors.push_back(c);}if(auto color=bag.findValue("studio.color"))format.colorRGBA=uint32_t(std::strtoull(color->c_str(),0,10));}
        if(t!=kInvalidObjectId||a!=kInvalidObjectId){const auto& bag=static_cast<const Document&>(session->doc).extensions(editingObject());if(auto color=bag.findValue("studio.color.override")){format.colorRGBA=uint32_t(std::strtoull(color->c_str(),0,10));initialColors.assign(initial.size(),format.colorRGBA);}}
        if(t!=kInvalidObjectId||a!=kInvalidObjectId)removeInheritedChemicalItalics();
        contentWidth=12;contentHeight=20;lastX=lastY=lastW=lastH=0;active=loading=true;session->selected.clear();studio_i18n::sendMessage(hwnd,WM_SETREDRAW,FALSE,0);studio_i18n::setWindowText(hwnd,L"");TextRun base;base.flags=format.flags;base.fontName=family;base.size=size;auto cf=style(base);studio_i18n::sendMessage(hwnd,EM_SETCHARFORMAT,SCF_DEFAULT,(LPARAM)&cf);studio_i18n::sendMessage(hwnd,EM_SETCHARFORMAT,SCF_ALL,(LPARAM)&cf);
        PARAFORMAT2 pf={};pf.cbSize=sizeof(pf);pf.dwMask=PFM_ALIGNMENT|PFM_SPACEBEFORE|PFM_SPACEAFTER|PFM_LINESPACING;pf.wAlignment=format.align==1?PFA_CENTER:format.align==2?PFA_RIGHT:format.align==3?PFA_JUSTIFY:PFA_LEFT;pf.bLineSpacingRule=0;pf.dyLineSpacing=0;studio_i18n::sendMessage(hwnd,EM_SETPARAFORMAT,0,(LPARAM)&pf);
        for(size_t ri=0;ri<initial.size();++ri){auto r=initial[ri];auto w=W(r.utf8);std::wstring normalized;for(auto c:w){if(c==L'\n')normalized+=L'\r';else if(c!=L'\r')normalized+=c;}LONG start=LONG(value().size());select(start,start);auto cs=style(r);if(ri<initialColors.size()){auto color=initialColors[ri];cs.crTextColor=RGB((color>>24)&255,(color>>16)&255,(color>>8)&255);}studio_i18n::sendMessage(hwnd,EM_SETCHARFORMAT,SCF_SELECTION,(LPARAM)&cs);studio_i18n::sendMessage(hwnd,EM_REPLACESEL,FALSE,(LPARAM)normalized.c_str());if(r.flags&kFormula){select(start,start+LONG(normalized.size()));toggle(kFormula);}}
        if(atom!=kInvalidObjectId)select(0,-1);else if(atEnd)select(LONG(value().size()),LONG(value().size()));else select(0,0);
        if(initial.empty())studio_i18n::sendMessage(hwnd,EM_SETCHARFORMAT,SCF_SELECTION,(LPARAM)&cf);
        studio_i18n::sendMessage(hwnd,EM_EMPTYUNDOBUFFER,0,0);studio_i18n::sendMessage(hwnd,WM_SETREDRAW,TRUE,0);loading=false;applyCanvasLineSpacing();session->input.setFocus(interaction::InputFocus::TextEntry);studio_i18n::setWindowText(help,a!=kInvalidObjectId?L"Enter 保存 · Esc 保存":L"Enter 保存 · Shift+Enter 换行 · Esc 保存");resize();ShowWindow(hwnd,SW_SHOW);for(auto control:{help,acceptButton,cancelButton})ShowWindow(control,chromeVisible()?SW_SHOW:SW_HIDE);SetFocus(hwnd);InvalidateRect(hwnd,0,TRUE);InvalidateRect(canvas,0,FALSE);
    }
    // First-line baseline distance from the editor's client top. The COM
    // measurement only depends on font, size, zoom and the current face, so it
    // is cached per that key: measuring per keystroke (CreateFont, text
    // metrics and an ITextDocument::GetPoint chain) is what made backspace
    // stutter. The key includes the face so an East Asian first line, whose
    // baseline sits differently inside the same box, re-measures on change.
    void metrics(){std::wstring key=W(family)+L"|"+std::to_wstring(size)+L"|"+std::to_wstring(zoom)+L"|"+spacingFace;
        if(key==ascentKey&&ascent>0)return;
        HDC dc=GetDC(hwnd);HFONT font=CreateFontW(-int(std::lround(size*session->view().scale*session->view().dpiScale)),0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,W(family).c_str());auto old=SelectObject(dc,font);TEXTMETRICW tm={};GetTextMetricsW(dc,&tm);ascent=tm.tmAscent;SelectObject(dc,old);DeleteObject(font);ReleaseDC(hwnd,dc);IUnknown* ole=nullptr;if(studio_i18n::sendMessage(hwnd,EM_GETOLEINTERFACE,0,(LPARAM)&ole)&&ole){ITextDocument* document=nullptr;const IID iid={0x8CC497C0,0xA1DF,0x11CE,{0x80,0x98,0x00,0xAA,0x00,0x47,0xBE,0x5D}};if(SUCCEEDED(ole->QueryInterface(iid,(void**)&document))){ITextRange* range=nullptr;if(SUCCEEDED(document->Range(0,0,&range))){LONG x=0,y=0;if(SUCCEEDED(range->GetPoint(tomStart|tomClientCoord|TA_BASELINE,&x,&y))&&y>0)ascent=int(y);range->Release();}document->Release();}ole->Release();}ascentKey=key;}
    bool chromeVisible()const{return atom!=kInvalidObjectId;}
    void position(){if(!active)return;metrics();HWND view=alternateView?alternateView:canvas;auto p=alternateView?Vec2(alternatePoint.x,alternatePoint.y):session->view().toDevice(anchor);POINT origin={0,0};MapWindowPoints(view,owner,&origin,1);int x=int(std::lround(p.x))+origin.x,y=int(std::lround(p.y))+origin.y-ascent;if(atom!=kInvalidObjectId){x-=contentWidth/2;y=int(std::lround(p.y))+origin.y-contentHeight/2;}else if(format.align==1)x-=contentWidth/2;else if(format.align==2)x-=contentWidth;
        int w=std::max(12,contentWidth),ht=std::max(8,contentHeight+2);
        if(atom==kInvalidObjectId&&widthLimit<=0){
            // The caption grows in document space; only the native editor's
            // viewport is bounded horizontally by the canvas. A huge window
            // would put the caret outside the app and hit Win32 size limits.
            RECT viewport;GetClientRect(view,&viewport);MapWindowPoints(view,owner,(POINT*)&viewport,2);
            x=std::max(int(viewport.left)+2,std::min(x,int(viewport.right)-20));
            w=std::min(w,std::max(12,int(viewport.right)-x-4));
        }
        if(x!=lastX||y!=lastY||w!=lastW||ht!=lastH){
            RECT oldRect={lastX,lastY,lastX+lastW,lastY+lastH};MapWindowPoints(owner,canvas,(POINT*)&oldRect,2);
            SetWindowPos(hwnd,HWND_TOP,x,y,w,ht,SWP_NOACTIVATE|SWP_NOREDRAW);
            if(w!=lastW||ht!=lastH){RECT rect={0,0,std::max(10,w),std::max(4,ht-1)};studio_i18n::sendMessage(hwnd,EM_SETRECTNP,0,(LPARAM)&rect);}
            if(lastW&&lastH){RECT newRect={x,y,x+w,y+ht};MapWindowPoints(owner,canvas,(POINT*)&newRect,2);
                HRGN exposed=CreateRectRgnIndirect(&oldRect),covered=CreateRectRgnIndirect(&newRect);
                if(CombineRgn(exposed,exposed,covered,RGN_DIFF)!=NULLREGION)InvalidateRgn(canvas,exposed,FALSE);
                DeleteObject(exposed);DeleteObject(covered);}
            lastX=x;lastY=y;lastW=w;lastH=ht;InvalidateRect(hwnd,0,FALSE);
        }
        if(!chromeVisible())return;
        double dpi=GetDpiForWindow(owner)/96.;int barWidth=int(360*dpi),barHeight=int(25*dpi);RECT client;GetClientRect(owner,&client);int left=std::max(4,std::min(x,int(client.right)-barWidth-4)),top=y+contentHeight+int(8*dpi);if(top+barHeight>client.bottom-24)top=std::max(4,y-barHeight-int(5*dpi));
        auto place=[&](HWND control,int x,int width){RECT old;GetWindowRect(control,&old);MapWindowPoints(0,owner,(POINT*)&old,2);if(old.left!=x||old.top!=top||old.right-old.left!=width||old.bottom-old.top!=barHeight)SetWindowPos(control,HWND_TOP,x,top,width,barHeight,SWP_NOACTIVATE);};
        place(help,left,int(240*dpi));place(acceptButton,left+int(244*dpi),int(54*dpi));place(cancelButton,left+int(302*dpi),int(54*dpi));
    }
    int fullTextHeight(){
        // Native resize notifications can arrive while the caret has scrolled
        // to the last paragraph. Use document-relative end position as a floor.
        GETTEXTLENGTHEX length={GTL_NUMCHARS|GTL_PRECISE,1200};
        LONG end=LONG(studio_i18n::sendMessage(hwnd,EM_GETTEXTLENGTHEX,(WPARAM)&length,0));
        POINTL point={};POINT scroll={};
        studio_i18n::sendMessage(hwnd,EM_POSFROMCHAR,(WPARAM)&point,end);
        studio_i18n::sendMessage(hwnd,EM_GETSCROLLPOS,0,(LPARAM)&scroll);
        return std::max(4,int(point.y+scroll.y+std::ceil(std::max(size,lineHeight)*pixelsPerUnit())+2));
    }
    void settleInput(){
        if(!active||loading||composing)return;
        loading=true;
        int fullHeight=fullTextHeight();
        if(fullHeight>contentHeight){contentHeight=fullHeight;position();}
        resetScroll();loading=false;
    }
    void resetScroll(){
        if(atom==kInvalidObjectId&&widthLimit<=0){
            studio_i18n::sendMessage(hwnd,EM_SCROLLCARET,0,0);
            // Keep short multiline captions fully visible, but retain the
            // horizontal offset needed to continue typing beyond the viewport.
            POINT scroll={};studio_i18n::sendMessage(hwnd,EM_GETSCROLLPOS,0,(LPARAM)&scroll);
            bool restore=false;
            if(contentWidth<=lastW&&scroll.x){scroll.x=0;restore=true;}
            if(contentHeight+2<=lastH&&scroll.y){scroll.y=0;restore=true;}
            if(restore)studio_i18n::sendMessage(hwnd,EM_SETSCROLLPOS,0,(LPARAM)&scroll);
            return;
        }
        POINT scroll={};studio_i18n::sendMessage(hwnd,EM_GETSCROLLPOS,0,(LPARAM)&scroll);if(scroll.x||scroll.y){POINT origin={};studio_i18n::sendMessage(hwnd,EM_SETSCROLLPOS,0,(LPARAM)&origin);}
    }
    void resize(){if(!active||loading)return;loading=true;double pp=pixelsPerUnit();
        // The RichEdit formats through GDI, whose LOGPIXELS is the system DPI
        // of the primary monitor, while the canvas maps document units with
        // the window's per-monitor DPI. On mixed-DPI setups the two differ and
        // the editor's text rendered larger or smaller than the committed
        // drawing (size and line spacing alike); the zoom ratio absorbs that
        // factor so both render at the same pixels per point.
        HDC dc=GetDC(hwnd);int logpix=GetDeviceCaps(dc,LOGPIXELSY);ReleaseDC(hwnd,dc);
        if(logpix<=0)logpix=96;
        zoom=std::max(1.0/63,std::min(63.0,session->view().scale*GetDpiForWindow(owner)/(double)logpix));
        // RichEdit rejects numerators/denominators above 65535, even
        // when their ratio is valid. Keep both bounded at high canvas zoom.
        LONG denominator=LONG(std::floor(60000.0/std::max(1.0,zoom)));
        LONG numerator=LONG(std::lround(zoom*denominator));
        if(numerator!=appliedZoom||denominator!=appliedZoomDenominator){
            if(studio_i18n::sendMessage(hwnd,EM_SETZOOM,numerator,denominator)){
                appliedZoom=numerator;appliedZoomDenominator=denominator;
            }else{loading=false;throw std::runtime_error("文字编辑缩放设置失败");}
        }
        auto nativeStyle=GetWindowLongPtrW(hwnd,GWL_STYLE);
        auto nextStyle=widthLimit>0?(nativeStyle&~LONG_PTR(ES_AUTOHSCROLL)):(nativeStyle|ES_AUTOHSCROLL);
        if(nextStyle!=nativeStyle)SetWindowLongPtrW(hwnd,GWL_STYLE,nextStyle);
        if(widthLimit>0){
            // A fixed text box wraps at the control width: the window is exactly
            // the box width, and (0,0) restores normal wrapping at that width. The
            // old twips target-device width silently DISABLED wrapping (verified
            // against RICHEDIT50W), which made long boxed text clip instead of wrap.
            contentWidth=std::max(12,int(std::lround(widthLimit*pp)));
            if(appliedWrap!=0){studio_i18n::sendMessage(hwnd,EM_SETTARGETDEVICE,0,0);appliedWrap=0;}
        }else if(appliedWrap!=1){studio_i18n::sendMessage(hwnd,EM_SETTARGETDEVICE,0,1);appliedWrap=1;}
        position();resetScroll();loading=false;studio_i18n::sendMessage(hwnd,EM_REQUESTRESIZE,0,0);}
    int caretLineWidth() const{
        CHARRANGE sel={};SendMessageW(hwnd,EM_EXGETSEL,0,(LPARAM)&sel);
        LONG line=LONG(SendMessageW(hwnd,EM_EXLINEFROMCHAR,0,sel.cpMax));
        LONG start=LONG(SendMessageW(hwnd,EM_LINEINDEX,line,0));
        POINTL first={},last={};
        SendMessageW(hwnd,EM_POSFROMCHAR,(WPARAM)&first,start);
        SendMessageW(hwnd,EM_POSFROMCHAR,(WPARAM)&last,sel.cpMax);
        return int(std::abs(last.x-first.x))+3;
    }
    bool notify(NMHDR* hdr){if(hdr->hwndFrom!=hwnd)return false;
        // EN_CHANGE arrives as WM_COMMAND on the parent (handled there);
        // EN_SELCHANGE and EN_REQUESTRESIZE arrive here as WM_NOTIFY.
        if(hdr->code==EN_SELCHANGE&&active&&!loading){if(host)host->textEditSelectionChanged();return true;}
        if(hdr->code==EN_REQUESTRESIZE&&active&&!loading){auto r=(REQRESIZE*)hdr;contentWidth=std::max(12,int(r->rc.right-r->rc.left));if(widthLimit<=0&&atom==kInvalidObjectId)contentWidth=std::max(contentWidth,caretLineWidth());contentHeight=std::max(fullTextHeight(),int(r->rc.bottom-r->rc.top));if(widthLimit>0)contentWidth=std::max(12,int(std::lround(widthLimit*session->view().scale*session->view().dpiScale)));loading=true;position();resetScroll();loading=false;InvalidateRect(hwnd,0,FALSE);}return true;}
    // Content changed (from the parent's EN_CHANGE): one coalesced re-layout
    // per pump cycle, however many input messages produced the change. The
    // heavy work — preview sync, re-wrap, scroll reset — runs in WM_APP+51.
    void noteContentChange(){if(active&&!loading&&!refreshPending){refreshPending=true;PostMessageW(hwnd,WM_APP+51,0,0);}}
    struct CaptionToken {size_t start,end;std::string spelling;};
    static std::vector<CaptionToken> captionTokens(const std::wstring& input){
        std::vector<CaptionToken> matches;
        auto match=[&](size_t start,size_t end){
            if(start==end||end-start>64)return false;
            if(end>=3&&input.compare(end-2,2,L"mg")==0){
                auto tail=U(input.substr(end>5?end-5:0,std::min<size_t>(5,end)));
                if(chemcompletion::milligramSuffix(tail,tail.size()))return false;
            }
            auto spelling=chemcompletion::chemicalToken(U(input.substr(start,end-start)));
            if(spelling.empty())return false;
            matches.push_back({start,end,chemcompletion::hyphenatedGroup(spelling)});return true;
        };
        for(size_t line=0;line<input.size();){
            auto limit=input.find_first_of(L"\r\n",line);
            if(limit==std::wstring::npos)limit=input.size();
            // A complete library name may itself contain spaces or a locant comma.
            if(!match(line,limit))for(size_t at=line;at<limit;){
                if(iswspace(input[at])){++at;continue;}
                size_t end=at+1;while(end<limit&&!iswspace(input[end]))++end;
                if(!match(at,end)){
                    for(size_t part=at;part<end;){
                        auto next=part;while(next<end&&input[next]!=L','&&input[next]!=L'，')++next;
                        match(part,next);part=next+1;
                    }
                }
                at=end;
            }
            line=limit+1;
        }
        return matches;
    }
    std::vector<uint8_t> automaticItalics(const std::wstring& value){
        if(!chemcompletion::formulaLayout())return {};
        auto mask=chemitalic::maskUtf16(value);
        for(size_t at=0;at<value.size();){
            if(iswspace(value[at])||value[at]==L';'||value[at]==L','||value[at]==L'，'){++at;continue;}
            size_t end=at;while(end<value.size()&&!iswspace(value[end])&&value[end]!=L';'&&value[end]!=L','&&value[end]!=L'，')++end;
            if(chemcompletion::knownSpelling(U(value.substr(at,end-at))).empty())
                for(size_t i=at;i<end&&i<mask.size();++i)mask[i]=0;
            at=end;
        }
        return mask;
    }
    std::vector<TextRun> runs(bool automatic=true){
        // TOM ranges inspect formatting without moving the live selection.
        // Per-character EM_EXSETSEL raised thousands of accessibility events
        // and repeatedly reformatted long captions, making commit appear hung.
        IUnknown* ole=nullptr;ITextDocument* document=nullptr;
        const IID iid={0x8CC497C0,0xA1DF,0x11CE,{0x80,0x98,0x00,0xAA,0x00,0x47,0xBE,0x5D}};
        if(studio_i18n::sendMessage(hwnd,EM_GETOLEINTERFACE,0,(LPARAM)&ole)&&ole){ole->QueryInterface(iid,(void**)&document);ole->Release();}
        if(!document)return runsBySelection(automatic);
        auto w=value();auto italic=automatic?automaticItalics(w):std::vector<uint8_t>();std::vector<TextRun> out;runColors.clear();bool failed=false;
        for(LONG at=0;at<LONG(w.size());){
            ITextRange* range=nullptr;ITextFont* font=nullptr;LONG delta=0,end=at+1;
            if(FAILED(document->Range(at,at+1,&range))||!range){failed=true;break;}
            if(FAILED(range->Expand(tomCharFormat,&delta))||FAILED(range->GetEnd(&end))||end<=at||FAILED(range->GetFont(&font))||!font){range->Release();failed=true;break;}
            end=std::min(end,LONG(w.size()));BSTR name=nullptr;float points=0;LONG bold=0,slant=0,underline=0,sub=0,super=0,color=0;
            font->GetName(&name);font->GetSize(&points);font->GetBold(&bold);font->GetItalic(&slant);font->GetUnderline(&underline);font->GetSubscript(&sub);font->GetSuperscript(&super);font->GetForeColor(&color);
            TextRun base;base.fontName=name?U(std::wstring(name,SysStringLen(name))):family;if(name)SysFreeString(name);
            base.size=std::abs(points-size)<.06?0:points;base.flags=(bold==tomTrue?kBold:0)|(slant==tomTrue?kItalic:0)|(underline>0?kUnderline:0)|(sub==tomTrue?kSubscript:0)|(super==tomTrue?kSuperscript:0);
            uint32_t rgba=color<0?format.colorRGBA:(uint32_t(GetRValue(color))<<24)|(uint32_t(GetGValue(color))<<16)|(uint32_t(GetBValue(color))<<8)|255;
            font->Release();range->Release();
            for(LONG i=at;i<end;){LONG count=(w[i]>=0xD800&&w[i]<=0xDBFF&&i+1<LONG(w.size()))?2:1;TextRun r=base;r.utf8=(w[i]==13||w[i]==11||w[i]==12)?"\n":((w[i]<32&&w[i]!=9&&w[i]!=10)||w[i]==127)?" ":U(w.substr(i,count));if(size_t(i)<italic.size()&&italic[i])r.flags|=kItalic;
                if(!out.empty()&&runColors.back()==rgba&&out.back().flags==r.flags&&out.back().fontName==r.fontName&&out.back().size==r.size)out.back().utf8+=r.utf8;else{out.push_back(r);runColors.push_back(rgba);}i+=count;
            }
            at=end;
        }
        document->Release();return failed?runsBySelection(automatic):out;
    }
    std::vector<TextRun> runsBySelection(bool automatic=true){QuietEdit quiet(*this);POINT savedScroll={};studio_i18n::sendMessage(hwnd,EM_GETSCROLLPOS,0,(LPARAM)&savedScroll);auto w=value();auto autoItalic=automatic?automaticItalics(w):std::vector<uint8_t>();std::vector<TextRun> out;runColors.clear();CHARRANGE saved;studio_i18n::sendMessage(hwnd,EM_EXGETSEL,0,(LPARAM)&saved);studio_i18n::sendMessage(hwnd,WM_SETREDRAW,FALSE,0);for(size_t i=0;i<w.size();){size_t n=(w[i]>=0xD800&&w[i]<=0xDBFF&&i+1<w.size())?2:1;select(LONG(i),LONG(i+n));CHARFORMAT2W c={};c.cbSize=sizeof(c);studio_i18n::sendMessage(hwnd,EM_GETCHARFORMAT,SCF_SELECTION,(LPARAM)&c);TextRun r;r.utf8=(w[i]==13||w[i]==11||w[i]==12)?"\n":((w[i]<32&&w[i]!=9&&w[i]!=10)||w[i]==127)?" ":U(w.substr(i,n));r.fontName=U(c.szFaceName);r.size=c.yHeight/20.0;if(std::abs(r.size-size)<.06)r.size=0;r.flags=(c.dwEffects&CFE_BOLD?kBold:0)|(c.dwEffects&CFE_ITALIC?kItalic:0)|(c.dwEffects&CFE_UNDERLINE?kUnderline:0)|(c.dwEffects&CFE_SUBSCRIPT?kSubscript:0)|(c.dwEffects&CFE_SUPERSCRIPT?kSuperscript:0);if(i<autoItalic.size()&&autoItalic[i])r.flags|=kItalic;uint32_t color=(uint32_t(GetRValue(c.crTextColor))<<24)|(uint32_t(GetGValue(c.crTextColor))<<16)|(uint32_t(GetBValue(c.crTextColor))<<8)|255;if(!out.empty()&&runColors.back()==color&&out.back().flags==r.flags&&out.back().fontName==r.fontName&&out.back().size==r.size)out.back().utf8+=r.utf8;else{out.push_back(r);runColors.push_back(color);}i+=n;}studio_i18n::sendMessage(hwnd,EM_EXSETSEL,0,(LPARAM)&saved);studio_i18n::sendMessage(hwnd,EM_SETSCROLLPOS,0,(LPARAM)&savedScroll);studio_i18n::sendMessage(hwnd,WM_SETREDRAW,TRUE,0);return out;}
    Error finish(bool accept){if(!active||closing)return Error();closing=true;if(resizing)finishResize();if(host)host->textEditFinishing();
        ObjectId captureAtom=kInvalidObjectId;
        const bool keepCase=manualCase&&atom==kInvalidObjectId;
        const bool autoLayout=chemcompletion::formulaLayout()&&!keepCase;
        const bool diagramCaption=keepCase||(text!=kInvalidObjectId&&session->doc.extensions(ObjectRef(ObjectKind::Text,text)).findValue("pst.attr.InterpretChemically")&&*session->doc.extensions(ObjectRef(ObjectKind::Text,text)).findValue("pst.attr.InterpretChemically")=="no");
        const std::string previousPlain=atom!=kInvalidObjectId?session->doc.atomLabel(atom):text!=kInvalidObjectId?session->doc.plainText(text):std::string();
        std::vector<TextRun> originalRuns;std::string originalPlain,originalColors;
        if(accept&&autoLayout){originalRuns=runs(false);for(const auto& run:originalRuns)originalPlain+=run.utf8;std::ostringstream colors;for(auto color:runColors)colors<<color<<' ';originalColors=colors.str();}
        std::string choice;
        auto typedLabel=U(value());
        if(accept&&atom!=kInvalidObjectId&&session->doc.incidentBonds(atom).size()==1&&nicknameform::acetylInput(typedLabel)){
            typedLabel="COMe";choice=typedLabel;
        }
        bool keepQuestionable=false;
        if(accept&&!diagramCaption&&atom!=kInvalidObjectId&&!studio::validation::ignored(session->doc,atom)){
            // Validate the spelling that automatic layout will commit (e.g. no2 -> NO2).
            const auto checkedLabel=autoLayout&&!chemcompletion::knownSpelling(typedLabel).empty()
                ?chemcompletion::normalize(typedLabel):typedLabel;
            const auto issue=studio::validation::attachedFormula(session->doc,atom,checkedLabel);
            if(issue.exceeded()){
                std::string detail=typedLabel+"：计入连接骨架的键后，"+elementSymbol(issue.element)+" 的键级总和是 "+
                    std::to_string(issue.used)+"，超过普通中性写法的 "+std::to_string(issue.limit)+"。";
                if(issue.element==14&&issue.used==5&&condensed::lower(typedLabel)=="sime3cl")
                    detail+="\n若要画三甲基硅基，请用 SiMe3；若要保留氯并连接骨架，可用 SiMe2Cl。";
                detail+="\n\n仍要保留这个标签吗？选择“否”可返回修改。";
                if(studio_i18n::messageBox(owner,W(detail).c_str(),L"键端结构式检查",MB_YESNO|MB_ICONWARNING|MB_DEFBUTTON2)!=IDYES){
                    closing=false;SetFocus(hwnd);return Error(ErrorCode::Unsupported,"请修改键端结构式");
                }
                keepQuestionable=true;
            }
        }
        std::string siteChoices,listCaption;
        if(accept&&!keepQuestionable&&choice.empty()&&atom!=kInvalidObjectId&&typedLabel!=previousPlain&&session->doc.incidentBonds(atom).size()==1){
            std::vector<std::string> tokens;std::string unknown;
            composedgroups::Branches singleGroup;
            if(!composedgroups::parse(typedLabel,singleGroup)&&enumchoices::split(value(),tokens,unknown)&&tokens.size()>1){
                if(!enumchoices::resolve(owner,tokens,siteChoices,listCaption)){
                    closing=false;SetFocus(hwnd);return Error(ErrorCode::Unsupported,"已取消候选选择");
                }
                select(0,LONG(value().size()));auto normalized=W(listCaption);
                studio_i18n::sendMessage(hwnd,EM_REPLACESEL,TRUE,(LPARAM)normalized.c_str());
                typedLabel=listCaption;
            }
        }
        const auto choiceKey=chemcompletion::foldCase(typedLabel);
        const auto family=chemcompletion::choiceFamily(typedLabel);
        // Exact element spelling always identifies the atom. For lowercase input
        // retain established group spellings such as cn -> CN.
        int typedElement=diagramCaption?0:elementNumber(typedLabel);
        if(!typedElement&&!diagramCaption&&chemcompletion::enabled()&&typedLabel==choiceKey&&typedLabel.size()<=2&&!typedLabel.empty()){
            auto symbol=choiceKey;
            if(symbol[0]>='a'&&symbol[0]<='z')symbol[0]-=32;
            auto known=chemcompletion::knownSpelling(typedLabel);
            if(known.empty()||known==symbol)typedElement=elementNumber(symbol);
        }
        if(typedElement&&!keepCase)choice=elementSymbol(typedElement);

        bool reuseChoice=atom!=kInvalidObjectId&&previousPlain!=typedLabel&&nicknameform::visibleChoice(previousPlain)==typedLabel;
        if(atom!=kInvalidObjectId&&typedLabel==previousPlain&&!family.empty()){
            const auto& attributes=session->doc.extensions(ObjectRef(ObjectKind::Atom,atom));
            reuseChoice=attributes.findValue("studio.nickname.fragment")||attributes.findValue("studio.compound.fragment");
        }
        if(reuseChoice){choice=previousPlain;typedElement=0;}
        if(accept&&siteChoices.empty()&&!reuseChoice&&!diagramCaption&&!family.empty()&&(atom!=kInvalidObjectId||chemcompletion::enabled())){
            choice=groupchoice::choose(owner,family,false,atom!=kInvalidObjectId&&!session->doc.incidentBonds(atom).empty());
            if(choice.empty()){closing=false;SetFocus(hwnd);return Error(ErrorCode::Unsupported,"已取消官能团选择");}
            typedElement=0;
            if(choice[0]=='#'){choice.erase(0,1);typedElement=elementNumber(choice);}
            }
        std::string branchTemplate;
        if(accept&&siteChoices.empty()&&choice.empty()&&atom!=kInvalidObjectId&&session->doc.incidentBonds(atom).size()==1){
            composedgroups::Branches spec;
            if(composedgroups::parse(typedLabel,spec)&&(spec.carbonyl||!nickdata::find(chemcompletion::normalize(typedLabel)))){
                if(spec.carbonyl&&!diagramCaption)choice=spec.spelling;
                if(previousPlain==typedLabel){
                    if(auto old=session->doc.extensions(ObjectRef(ObjectKind::Atom,atom)).findValue("studio.nickname.fragment"))branchTemplate=*old;
                }
                if(branchTemplate.empty()){
                    std::map<std::string,std::string> decisions;
                    for(auto& group:spec.groups){
                        auto key=chemcompletion::choiceFamily(group);
                        if(key.empty()||group=="H"||group=="F"||group=="Cl"||group=="Br"||group=="I"||group=="=O")continue;
                        auto& selected=decisions[key];
                        if(selected.empty())selected=groupchoice::choose(owner,key,false,true,false,true);
                        if(selected.empty()){closing=false;SetFocus(hwnd);return Error(ErrorCode::Unsupported,"已取消取代基选择");}
                        group=selected=="MeS"?"SMe":selected;
                        if(!nickdata::find(group))group=nicknameform::oriented(group,false);
                        if(!nickdata::find(group)){
                            closing=false;studio_i18n::setWindowText(help,L"该选项没有可连接的取代基结构");SetFocus(hwnd);
                            return Error(ErrorCode::Unsupported,"该选项没有可连接的取代基结构");
                        }
                    }
                    if(!decisions.empty())branchTemplate=composedgroups::fragment(spec);
                }
            }
        }
        if(accept&&!autoLayout&&!choice.empty()){select(0,LONG(value().size()));auto replacement=W(choice);studio_i18n::sendMessage(hwnd,EM_REPLACESEL,TRUE,(LPARAM)replacement.c_str());}
        bool matchedCaption=false;
        if(accept&&autoLayout){
            // Process matched ranges individually, keeping ordinary prose
            // and its formatting. Work backwards to keep earlier offsets valid.
            QuietEdit quiet(*this);
            CHARRANGE saved;studio_i18n::sendMessage(hwnd,EM_EXGETSEL,0,(LPARAM)&saved);
            studio_i18n::sendMessage(hwnd,WM_SETREDRAW,FALSE,0);
            const auto input=value();
            const bool atomLabel=atom!=kInvalidObjectId;
            std::vector<CaptionToken> tokens;
            if(!choice.empty())tokens.push_back({0,input.size(),choice});
            else if(atomLabel){
                if(!chemcompletion::knownSpelling(typedLabel).empty())
                    tokens.push_back({0,input.size(),chemcompletion::hyphenatedGroup(chemcompletion::normalize(typedLabel))});
            }else tokens=captionTokens(input);
            matchedCaption=!atomLabel&&!tokens.empty();
            for(auto it=tokens.rbegin();it!=tokens.rend();++it){
                auto start=it->start,end=it->end;
                auto typed=U(input.substr(start,end-start));
                const auto& canonical=it->spelling;
                if(!canonical.empty()){
                    if(canonical!=typed){
                        select(LONG(start),LONG(end));
                        auto replacement=W(canonical);
                        studio_i18n::sendMessage(hwnd,EM_REPLACESEL,TRUE,(LPARAM)replacement.c_str());
                    }
                    const auto customFormat=chemcompletion::savedFormat(canonical);
                    LONG at=LONG(start);
                    for(const auto& piece:chemcompletion::segments(canonical)){
                        const LONG length=LONG(W(piece.text).size());
                        if(length<=0)continue;
                        select(at,at+length);
                        CHARFORMAT2W effect={};effect.cbSize=sizeof(effect);
                        effect.dwMask=CFM_SUBSCRIPT|CFM_SUPERSCRIPT;
                        effect.dwEffects=piece.script<0?CFE_SUBSCRIPT:piece.script>0?CFE_SUPERSCRIPT:0;
                        const auto offset=size_t(at)-start;
                        if(customFormat.size()==canonical.size()&&offset<customFormat.size()){
                            effect.dwMask|=CFM_ITALIC;
                            if((customFormat[offset]-'0')&4)effect.dwEffects|=CFE_ITALIC;
                        }
                        studio_i18n::sendMessage(hwnd,EM_SETCHARFORMAT,SCF_SELECTION,(LPARAM)&effect);
                        at+=length;
                    }
                }
            }
            studio_i18n::sendMessage(hwnd,EM_EXSETSEL,0,(LPARAM)&saved);
            studio_i18n::sendMessage(hwnd,WM_SETREDRAW,TRUE,0);
            applyCanvasLineSpacing();resize();
        }
        auto r=runs();std::ostringstream colorsOut;for(auto color:runColors)colorsOut<<color<<' ';auto colors=colorsOut.str();std::string plain;for(auto& part:r)plain+=part.utf8;const bool automaticChanged=autoLayout&&(matchedCaption||!chemcompletion::knownSpelling(plain).empty())&&(plain!=originalPlain||!textbackup::sameRuns(originalRuns,r));auto t=text,a=atom;auto p=anchor;auto f=format;if(!r.empty())f.fontName=r.front().fontName.empty()?family:r.front().fontName;double sz=size,wrap=widthLimit;Error e;
        if(accept&&!typedElement&&a!=kInvalidObjectId&&!choice.empty()&&groupchoice::standaloneChoice(choice)&&!session->doc.incidentBonds(a).empty()){
            p=session->doc.atoms().alive(a)->position+Vec2(0,2*session->doc.defaultBondLength());a=kInvalidObjectId;
        }
        if(accept&&!diagramCaption&&(typedLabel=="=o"||typedLabel=="=O")&&(a!=kInvalidObjectId||t==kInvalidObjectId)){
            auto terminal=std::make_shared<ObjectId>(kInvalidObjectId);
            auto site=std::make_shared<ObjectId>(a);
            e=session->submit(Command("添加羰基",kInvalidateStructure|kInvalidateSemantics|kInvalidateAppearance|kInvalidateGeometry,[site,terminal,p](CommandContext& c){
                auto e=carbonylinput::apply(c.document,*site,p,terminal.get());
                return e.ok()?CommandResult::success():CommandResult::fail(e.code,e.message);
            }),"添加羰基");
            if(e.ok()){a=*site;captureAtom=*terminal;}
        }else if(accept&&siteChoices.empty()){if(a!=kInvalidObjectId){e=session->submit(Command("原位原子标签",kInvalidateStructure|kInvalidateAppearance|kInvalidateGeometry,[a,plain,r,colors,autoLayout,automaticChanged,originalPlain,originalRuns,originalColors,previousPlain,typedElement,branchTemplate](CommandContext& c){if(studio::diazo::requested(plain)&&studio::diazo::eligible(c.document,a)){auto e=studio::diazo::append(c.document,a,studio::diazo::axis(c.document,a),studio::diazo::externalValence(c.document,a));return e.ok()?CommandResult::success():CommandResult::fail(e.code,e.message);}const bool keepCompact=studioions::compact(c.document,a)&&c.document.atomLabel(a)==plain&&c.document.atoms().alive(a)->semantics.nodeType==uint8_t(NodeType::Nickname);auto outcome=typedElement?chemistry::setElementCommand(a,typedElement).execute(c):keepCompact?CommandResult::success():nicknames::labelCommand(a,plain).execute(c);auto e=outcome.error;if(e.ok()){c.document.setAtomLabel(a,plain);studioatom::set(c.document,a,r);auto& bag=c.document.extensions(ObjectRef(ObjectKind::Atom,a));if(!branchTemplate.empty())bag.set("studio.nickname.fragment",branchTemplate);if(previousPlain!=plain)bag.erase("pst.attr.MoleculeStudioCandidates");if(autoLayout&&!chemcompletion::knownSpelling(plain).empty())bag.erase("pst.attr.MoleculeStudioLiteralLabel");else bag.set("pst.attr.MoleculeStudioLiteralLabel","1");if(automaticChanged)textbackup::save(c.document,ObjectRef(ObjectKind::Atom,a),originalPlain,originalRuns,originalColors,true);else if(previousPlain!=plain)bag.erase(textbackup::key());bag.erase("studio.color.override");bag.set("studio.text.colors",colors);bag.set("studio.text.colors.edited","1");if(typedElement){
                    for(auto key:{"studio.nickname.fragment","studio.compound.fragment","studio.compound.saved","studio.compound.anchor","studio.mechanism.ion.base","studio.mechanism.compact.valence","studio.hydrogens.manual","studio.query.description"})bag.erase(key);
                    auto sem=c.document.atoms().alive(a)->semantics;sem.implicitHydrogens=-1;
                    e=c.document.setAtomSemantics(a,sem);
                }else if(autoLayout){int q=0;bool explicitQ=false;if(const auto* ion=studioions::find(plain,&q,&explicitQ)){e=studioions::apply(c.document,a,*ion,explicitQ?q:c.document.atoms().alive(a)->semantics.charge);if(e.ok()){auto count=c.document.atomLabel(a).size();std::vector<TextRun> kept;for(auto part:r){if(!count)break;part.utf8=part.utf8.substr(0,count);count-=part.utf8.size();kept.push_back(part);}studioatom::set(c.document,a,kept);}}else if(!keepCompact){bag.erase("studio.mechanism.ion.base");bag.erase("studio.mechanism.compact.valence");}}
                if(e.ok()&&autoLayout&&studio::compact_radicals::find(plain))e=studio::compact_radicals::apply(c.document,a,plain,r);
                if(keepCompact)bag.erase("pst.attr.MoleculeStudioLiteralLabel");
                if(e.ok()&&!typedElement&&autoLayout&&c.document.incidentBonds(a).empty())if(auto ion=compounddata::ion(plain))e=nicknames::applyWholeIon(c.document,a,*ion);
                bool repaired=false;
                if(e.ok())e=studio::bond_hydrogens::repairCondensedHydroxyl(c.document,a,repaired);
            }
            return e.ok()?CommandResult::success():CommandResult::fail(e.code,e.message);}),"原位原子标签");}
            else if(typedElement&&t==kInvalidObjectId){
                auto id=std::make_shared<ObjectId>(kInvalidObjectId);
                e=session->submit(Command("输入元素",kInvalidateStructure|kInvalidateAppearance,[id,p,sz,typedElement,plain,r](CommandContext& c){
                    auto e=c.document.addAtom(p+Vec2(sz*.35,-sz*.35),typedElement,id.get());
                    if(e.ok())e=c.document.setAtomLabel(*id,plain);
                    if(e.ok())studioatom::set(c.document,*id,r);
                    return e.ok()?CommandResult::success():CommandResult::fail(e.code,e.message);
                }),"输入元素");a=*id;
            }
            else if(!diagramCaption&&autoLayout&&compounddata::ion(plain)){
                auto id=std::make_shared<ObjectId>(kInvalidObjectId);const auto* ion=compounddata::ion(plain);
                e=session->submit(Command("输入多原子离子",kInvalidateStructure|kInvalidateSemantics|kInvalidateAppearance|kInvalidateGeometry,[id,p,sz,ion,t](CommandContext& c){
                    auto e=c.document.addAtom(p+Vec2(sz*.35,-sz*.35),6,id.get());
                    if(e.ok())e=nicknames::applyWholeIon(c.document,*id,*ion);
                    if(e.ok()&&t!=kInvalidObjectId)e=c.document.removeObject(ObjectRef(ObjectKind::Text,t));
                    return e.ok()?CommandResult::success():CommandResult::fail(e.code,e.message);
                }),"输入多原子离子");a=*id;t=kInvalidObjectId;
            }
            else if(!diagramCaption&&(((!choice.empty()||autoLayout)&&nicknameform::visibleChoice(plain)!=plain&&(nickdata::find(plain)||compounddata::find(plain)))||
                (autoLayout&&(bridgedata::find(plain)||compounddata::hydride(plain)||studio::compact_radicals::find(plain)||(chemcompletion::exactAmbiguous(plain)&&(nickdata::find(plain)||plain=="MeS")))))){
                auto id=std::make_shared<ObjectId>(kInvalidObjectId);
                e=session->submit(Command("输入可拉出氢的试剂",kInvalidateStructure|kInvalidateSemantics|kInvalidateAppearance|kInvalidateGeometry,[id,p,sz,plain,r,t,automaticChanged,originalPlain,originalRuns,originalColors](CommandContext& c){
                    auto e=c.document.addAtom(p+Vec2(sz*.35,-sz*.35),6,id.get());
                    if(e.ok())e=nicknames::apply(c.document,*id,plain);
                    if(e.ok()){if(studio::compact_radicals::find(plain))e=studio::compact_radicals::apply(c.document,*id,plain,r);else studioatom::set(c.document,*id,r);if(automaticChanged)textbackup::save(c.document,ObjectRef(ObjectKind::Atom,*id),originalPlain,originalRuns,originalColors,true);}
                    if(e.ok()&&t!=kInvalidObjectId)e=c.document.removeObject(ObjectRef(ObjectKind::Text,t));
                    return e.ok()?CommandResult::success():CommandResult::fail(e.code,e.message);
                }),"输入可拉出氢的试剂");a=*id;t=kInvalidObjectId;
            }
            else if(!diagramCaption&&autoLayout&&studioions::find(plain)&&!plain.empty()&&(studioions::ascii(plain).back()=='-'||studioions::ascii(plain).back()=='+')){
                auto id=std::make_shared<ObjectId>(kInvalidObjectId);int charge=0;const auto* ion=studioions::find(plain,&charge);
                e=session->submit(Command("输入可编辑离子",kInvalidateStructure|kInvalidateSemantics|kInvalidateAppearance|kInvalidateGeometry,[id,p,sz,ion,charge,t](CommandContext& c){
                    auto e=c.document.addAtom(p+Vec2(sz*.35,-sz*.35),ion->element,id.get());
                    if(e.ok())e=studioions::apply(c.document,*id,*ion,charge);
                    if(e.ok()&&t!=kInvalidObjectId)e=c.document.removeObject(ObjectRef(ObjectKind::Text,t));
                    return e.ok()?CommandResult::success():CommandResult::fail(e.code,e.message);
                }),"输入可编辑离子");a=*id;t=kInvalidObjectId;
            }
            else if(t!=kInvalidObjectId||!plain.empty()){
                auto id=std::make_shared<ObjectId>(t);e=session->submit(Command("原位文字",kInvalidateAppearance|kInvalidateGeometry|kInvalidateStructure,[id,p,f,sz,wrap,r,plain,colors,automaticChanged,originalPlain,originalRuns,originalColors,previousPlain](CommandContext& c){Error e;if(*id==kInvalidObjectId)e=c.document.addText(p,sz,"",id.get());if(!e.ok())return CommandResult::fail(e.code,e.message);if(plain.empty())e=c.document.removeObject(ObjectRef(ObjectKind::Text,*id));else{e=c.document.setTextRuns(*id,r);if(e.ok()&&automaticChanged)textbackup::save(c.document,ObjectRef(ObjectKind::Text,*id),originalPlain,originalRuns,originalColors,true);else if(e.ok()&&previousPlain!=plain)c.document.extensions(ObjectRef(ObjectKind::Text,*id)).erase(textbackup::key());if(e.ok()){auto& bag=c.document.extensions(ObjectRef(ObjectKind::Text,*id));bag.erase("studio.color.override");bag.set("studio.text.colors",colors);bag.set("studio.text.colors.edited","1");}if(e.ok())e=c.document.setTextFormat(*id,f);if(e.ok())e=c.document.setTextSize(*id,sz);if(e.ok())e=c.document.setTextPosition(*id,p);if(wrap>0)c.document.extensions(ObjectRef(ObjectKind::Text,*id)).set("studio.text.width",std::to_string(wrap));else c.document.extensions(ObjectRef(ObjectKind::Text,*id)).erase("studio.text.width");}return e.ok()?CommandResult::success():CommandResult::fail(e.code,e.message);}),"原位文字");t=*id;
            }
        }
        if(!e.ok()){closing=false;studio_i18n::setWindowText(help,W("未保存："+e.message).c_str());if(completed)completed(e,accept,kInvalidObjectId);SetFocus(hwnd);PostMessageW(owner,WM_APP+31,0,0);return e;}
        active=false;ImmAssociateContext(canvas,nullptr);ShowWindow(hwnd,SW_HIDE);for(auto control:{help,acceptButton,cancelButton})ShowWindow(control,SW_HIDE);session->input.setFocus(interaction::InputFocus::Canvas);bool textTool=session->entries[session->activeIndex].owner=="T09";if(textTool&&!continuousText)session->activateCommand("chooseSelectionTool_Marquee");session->selected.clear();if(a!=kInvalidObjectId&&session->doc.atoms().alive(a))session->selected.push_back(ObjectRef(ObjectKind::Atom,a));if(t!=kInvalidObjectId&&session->doc.texts().alive(t))session->selected.push_back(ObjectRef(ObjectKind::Text,t));SetFocus(canvas);InvalidateRect(canvas,0,FALSE);PostMessageW(owner,WM_APP+31,0,0);closing=false;if(completed)completed(e,accept,captureAtom==kInvalidObjectId?a:captureAtom);if(!siteChoices.empty()){pendingSiteChoices=std::move(siteChoices);PostMessageW(owner,WM_APP+185,WPARAM(a),0);}return e;
    }
    // Selecting a face/size for the text being edited must not change the default
    // for future captions: ChemDraw keeps the document's caption style as the
    // default and treats the edit as local formatting. Only choosing a format
    // with no editor open (style menu / combo box) updates nextFamily/nextSize.
    bool changeSelectionCase(){
        CHARRANGE selected={};SendMessageW(hwnd,EM_EXGETSEL,0,(LPARAM)&selected);
        if(selected.cpMin>=selected.cpMax)return false;
        IUnknown* ole=nullptr;
        if(!SendMessageW(hwnd,EM_GETOLEINTERFACE,0,(LPARAM)&ole)||!ole)return false;
        const IID iid={0x8CC497C0,0xA1DF,0x11CE,{0x80,0x98,0x00,0xAA,0x00,0x47,0xBE,0x5D}};
        ITextDocument* doc=nullptr;HRESULT result=ole->QueryInterface(iid,(void**)&doc);ole->Release();
        if(FAILED(result))return false;
        ITextRange* range=nullptr;result=doc->Range(selected.cpMin,selected.cpMax,&range);doc->Release();
        if(FAILED(result))return false;
        result=range->ChangeCase(tomToggleCase);range->Release();
        if(SUCCEEDED(result)){manualCase=true;noteContentChange();}
        return SUCCEEDED(result);
    }
    void setFont(const std::string& name,double points=0){if(!active){if(!name.empty())nextFamily=name;if(points>0)nextSize=points;return;}CHARFORMAT2W c={};c.cbSize=sizeof(c);if(!name.empty()){c.dwMask|=CFM_FACE;auto f=W(name);wcsncpy(c.szFaceName,f.c_str(),LF_FACESIZE-1);}if(points>0){c.dwMask|=CFM_SIZE;c.yHeight=LONG(std::lround(points*20));}studio_i18n::sendMessage(hwnd,EM_SETCHARFORMAT,SCF_SELECTION,(LPARAM)&c);applyCanvasLineSpacing();resize();if(host)host->textEditChanged();SetFocus(hwnd);}
    void toggle(int flag){if(!active)return;if(flag==kFormula){QuietEdit quiet(*this);CHARRANGE selection;studio_i18n::sendMessage(hwnd,EM_EXGETSEL,0,(LPARAM)&selection);auto text=value();LONG begin=selection.cpMin,end=selection.cpMax;if(begin==end){begin=0;end=LONG(text.size());}bool afterAtom=false;studio_i18n::sendMessage(hwnd,WM_SETREDRAW,FALSE,0);for(LONG i=begin;i<end&&i<LONG(text.size());i++){wchar_t ch=text[i];select(i,i+1);CHARFORMAT2W f={};f.cbSize=sizeof(f);f.dwMask=CFM_SUBSCRIPT|CFM_SUPERSCRIPT;LONG first=i;while(first>0&&text[first-1]>=L'0'&&text[first-1]<=L'9')--first;bool rIndex=first>0&&text[first-1]==L'R'&&(first<2||!iswalpha(text[first-2]));f.dwEffects=(ch>=L'0'&&ch<=L'9'&&afterAtom)?(rIndex?CFE_SUPERSCRIPT:CFE_SUBSCRIPT):0;studio_i18n::sendMessage(hwnd,EM_SETCHARFORMAT,SCF_SELECTION,(LPARAM)&f);if((ch>=L'A'&&ch<=L'Z')||(ch>=L'a'&&ch<=L'z')||ch==L')'||ch==L']')afterAtom=true;else if(!(ch>=L'0'&&ch<=L'9'))afterAtom=false;}studio_i18n::sendMessage(hwnd,EM_EXSETSEL,0,(LPARAM)&selection);studio_i18n::sendMessage(hwnd,WM_SETREDRAW,TRUE,0);resize();if(host)host->textEditChanged();SetFocus(hwnd);return;}CHARFORMAT2W c={};c.cbSize=sizeof(c);studio_i18n::sendMessage(hwnd,EM_GETCHARFORMAT,SCF_SELECTION,(LPARAM)&c);DWORD mask=flag==kBold?CFM_BOLD:flag==kItalic?CFM_ITALIC:flag==kUnderline?CFM_UNDERLINE:flag==kSubscript?CFM_SUBSCRIPT:CFM_SUPERSCRIPT;DWORD effect=flag==kBold?CFE_BOLD:flag==kItalic?CFE_ITALIC:flag==kUnderline?CFE_UNDERLINE:flag==kSubscript?CFE_SUBSCRIPT:CFE_SUPERSCRIPT;c.dwMask=mask;c.dwEffects=(c.dwEffects&effect)?0:effect;studio_i18n::sendMessage(hwnd,EM_SETCHARFORMAT,SCF_SELECTION,(LPARAM)&c);applyCanvasLineSpacing();resize();if(host)host->textEditChanged();SetFocus(hwnd);}
    void align(int value){
        if(!active){format.align=uint8_t(value);return;}
        // Alignment is a box property. Apply it to every paragraph, preserving
        // both the selection and the box's left edge when its anchor changes.
        double width=currentWidth();int old=format.align;anchor.x+=(value==1?width*.5:value==2?width:0)-(old==1?width*.5:old==2?width:0);
        format.align=uint8_t(value);{QuietEdit quiet(*this);CHARRANGE saved;studio_i18n::sendMessage(hwnd,EM_EXGETSEL,0,(LPARAM)&saved);select(0,-1);
        PARAFORMAT2 p={};p.cbSize=sizeof(p);p.dwMask=PFM_ALIGNMENT;p.wAlignment=value==1?PFA_CENTER:value==2?PFA_RIGHT:value==3?PFA_JUSTIFY:PFA_LEFT;
        studio_i18n::sendMessage(hwnd,EM_SETPARAFORMAT,0,(LPARAM)&p);studio_i18n::sendMessage(hwnd,EM_EXSETSEL,0,(LPARAM)&saved);}
        resize();if(host)host->textEditChanged();SetFocus(hwnd);
    }
    static void traceIme(HWND h,UINT m,WPARAM w){
        // Opt-in diagnostics for actual key/IME routing; never logs document text.
        static std::wstring path=[](){wchar_t file[32768]={};GetEnvironmentVariableW(L"MOLECULE_STUDIO_IME_TRACE",file,32768);return std::wstring(file);}();
        if(path.empty()||!(m==WM_SETFOCUS||m==WM_KILLFOCUS||m==WM_INPUTLANGCHANGE||m==WM_KEYDOWN||m==WM_IME_STARTCOMPOSITION||m==WM_IME_ENDCOMPOSITION||m==WM_IME_COMPOSITION))return;
        wchar_t focusClass[100]={};GetClassNameW(GetFocus(),focusClass,100);HIMC context=ImmGetContext(h);bool open=context&&ImmGetOpenStatus(context);if(context)ImmReleaseContext(h,context);
        std::ofstream log(U(path),std::ios::app);log<<"message="<<std::hex<<m<<" key="<<w<<" hkl="<<uintptr_t(GetKeyboardLayout(0))<<" focus="<<U(focusClass)<<" ime_open="<<open<<" ctf_open="<<studio_i18n::sendMessage(h,EM_GETCTFOPENSTATUS,0,0)<<" comp_mode="<<studio_i18n::sendMessage(h,EM_GETIMECOMPMODE,0,0)<<"\n";
    }
    static LRESULT CALLBACK proc(HWND h,UINT m,WPARAM w,LPARAM l){traceIme(h,m,w);auto self=(InlineTextEditor*)GetWindowLongPtrW(h,GWLP_USERDATA);if(!self)return DefWindowProcW(h,m,w,l);
        // Space is text, never a shortcut: with a caption open it must insert a
        // space and keep the editor alive even when a row binds VK_SPACE
        // (shortcut_config.hpp marquee / keymap_data.hpp Generic " ").
        if(m==WM_KEYDOWN&&w==VK_F3&&GetKeyState(VK_SHIFT)<0&&!self->composing&&self->changeSelectionCase())return 0;
        if((m==WM_KEYDOWN||m==WM_SYSKEYDOWN)&&w!=VK_SPACE&&w!=VK_PROCESSKEY&&w!=VK_SHIFT&&w!=VK_CONTROL&&w!=VK_MENU&&(GetKeyState(VK_CONTROL)<0||GetKeyState(VK_MENU)<0||(w>=VK_F1&&w<=VK_F24))&&!self->composing&&self->shortcut&&self->shortcut(m,w))return 0;
        // While typing, the left/right edge of the box resizes the wrap width,
        // exactly like dragging a text box in presentation software: the text
        // re-wraps live and the width is saved on commit.
        if(self->active&&self->atom==kInvalidObjectId){
            if(m==WM_SETCURSOR&&LOWORD(l)==HTCLIENT){POINT point;GetCursorPos(&point);ScreenToClient(h,&point);if(self->edgeAt(point.x)){SetCursor(LoadCursorW(0,MAKEINTRESOURCEW(32644)));return TRUE;}}
            if(m==WM_LBUTTONDOWN&&!self->resizing){int edge=self->edgeAt(GET_X_LPARAM(l));if(edge){self->beginResize(edge);return 0;}}
            if(m==WM_MOUSEMOVE&&self->resizing){self->updateResize(GET_X_LPARAM(l),GET_Y_LPARAM(l));return 0;}
            if(m==WM_LBUTTONUP&&self->resizing){self->finishResize();return 0;}
        }
        if(m==WM_CAPTURECHANGED&&self->resizing)self->resizing=false;
        if(m==WM_APP+51){self->refreshPending=false;if(self->active&&!self->composing){
            // Single coalesced re-layout per content change. The face at the
            // caret is checked here: the first East Asian character switches
            // the run font and with it the metrics the line spacing follows.
            CHARFORMAT2W cf={};cf.cbSize=sizeof(cf);studio_i18n::sendMessage(h,EM_GETCHARFORMAT,SCF_SELECTION,(LPARAM)&cf);
            std::wstring styleKey=std::wstring(cf.szFaceName)+std::to_wstring(cf.yHeight)+L"/"+std::to_wstring(cf.dwEffects);
            bool faceChanged=std::find(self->measuredStyles.begin(),self->measuredStyles.end(),styleKey)==self->measuredStyles.end();
            self->spacingFace=cf.szFaceName;
            if(faceChanged){self->measuredStyles.push_back(styleKey);self->applyCanvasLineSpacing(&cf);}
            self->resize();self->resetScroll();
            if(self->host)self->host->textEditChanged();
        }return 0;}
        if(m==WM_IME_STARTCOMPOSITION){self->composing=true;if(self->host)self->host->textEditCompositionChanged(true);}
        if(m==WM_IME_ENDCOMPOSITION){self->composing=false;self->noteContentChange();if(self->host)self->host->textEditCompositionChanged(false);}
        if(m==WM_CHAR&&!self->active)return 0;
        if(m==WM_CHAR&&w==L'\r'&&self->suppressReturnChar){self->suppressReturnChar=false;return 0;}
        if(m==WM_KEYDOWN&&!self->composing){self->suppressReturnChar=false;if(w==VK_ESCAPE){self->finish(true);return 0;}if(w==VK_RETURN){if(self->atom!=kInvalidObjectId||GetKeyState(VK_SHIFT)>=0||GetKeyState(VK_CONTROL)<0){self->suppressReturnChar=true;self->finish(true);}else{studio_i18n::sendMessage(h,EM_REPLACESEL,TRUE,(LPARAM)L"\r");self->suppressReturnChar=true;}return 0;}}
        // Content changes arrive as EN_CHANGE (one per change, coalesced in
        // notify()); the per-keystroke resize path that used to live here ran
        // twice per keystroke and made held-backspace stutter.
        // WM_SETTEXT resets RichEdit zoom internally, including when begin()
        // reloads an existing caption. Never reuse the previous zoom cache.
        if(m==WM_SETTEXT){self->appliedZoom=0;self->appliedZoomDenominator=0;}
        LRESULT result=CallWindowProcW(self->original,h,m,w,l);
        // RichEdit scrolls to the caret AFTER synchronous change/resize
        // notifications. Settle after native input, before the next paint;
        // waiting for WM_APP+51 leaves a frame showing only the last line.
        if(m==WM_CHAR||m==WM_KEYDOWN||m==WM_PASTE||m==WM_CUT||m==WM_IME_ENDCOMPOSITION)self->settleInput();
        return result;
    }
};
#endif
