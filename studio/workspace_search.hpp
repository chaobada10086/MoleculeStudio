#pragma once

#include "chem_completion.hpp"
#include "group_preview.hpp"

static std::wstring workspaceFold(std::wstring value){
    for(auto& c:value)c=std::towlower(c);
    return value;
}

static bool workspaceLooksLikeSmiles(const std::wstring& value){
    if(value.empty()||value.find_first_of(L" \t\r\n")!=std::wstring::npos)return false;
    for(size_t i=0;i<value.size();++i){
        wchar_t c=value[i];
        if(c==L'['){
            i=value.find(L']',i+1);
            if(i==std::wstring::npos)return false;
        }else if((c==L'C'&&i+1<value.size()&&value[i+1]==L'l')||
                 (c==L'B'&&i+1<value.size()&&value[i+1]==L'r'))++i;
        else if(!wcschr(L"BCNOPSFIbcnops0123456789-=#%()+./\\@",c))return false;
    }
    return value.find_first_of(L"BCNOPSFIbcnops[")!=std::wstring::npos;
}

static bool workspaceLooksLikeInchi(const std::wstring& value){
    const std::wstring folded=workspaceFold(structure_store::trimWide(value));
    return folded.compare(0,9,L"inchi=1s/")==0||folded.compare(0,8,L"inchi=1/")==0;
}

static std::wstring workspaceGroupTitle(const std::string& label){
    std::wstring title=W(label);
    for(const auto& info:groupreference::descriptions)
        if(label==info.key&&info.value&&*info.value){title+=L" · ";title+=W(info.value);break;}
    if(title==W(label)){
        if(auto entry=nickdata::find(label)){title+=L" · ";title+=W(std::string(entry->formula));}
    }
    return title;
}

static std::shared_ptr<Session> workspaceGroupSession(const std::string& label){
    const char* fragment=nullptr;
    if(auto custom=customgroups::find(label))fragment=custom->fragment.c_str();
    else if(auto entry=nickdata::find(label))fragment=entry->fragment;
    else if(auto bridge=bridgedata::find(label))fragment=bridge->fragment;
    else if(auto compound=compounddata::find(label))fragment=compound->fragment;
    if(!fragment)return {};
    try{
        auto session=std::shared_ptr<Session>(grouppreview::load(fragment).release());
        if(session){
            std::vector<double> lengths;
            for(const auto& b:session->doc.bonds().records())if(b.isAlive()){
                auto a=session->doc.atoms().alive(b.beginAtom),z=session->doc.atoms().alive(b.endAtom);
                if(a&&z){double n=core::length(z->position-a->position);if(std::isfinite(n)&&n>1e-6)lengths.push_back(n);}
            }
            if(!lengths.empty()){
                std::sort(lengths.begin(),lengths.end());
                double median=lengths[lengths.size()/2];
                if(std::isfinite(median)&&median>1.0)session->doc.setDefaultBondLength(median);
            }
        }
        return session;
    }catch(...){return {};}
}

static bool workspaceHasStructure(WorkspaceResult::Kind kind){
    return kind==WorkspaceResult::Ring||kind==WorkspaceResult::Bio||
           kind==WorkspaceResult::Reagent||kind==WorkspaceResult::Drug||
           kind==WorkspaceResult::UserTemplate||kind==WorkspaceResult::Resolved;
}

static const TemplateLibraryModel& workspaceBioCatalog(){
    static const TemplateLibraryModel model=bioLibraryModel();
    return model;
}

static void workspaceRoundPath(GraphicsPath& path,RectF r,float radius){
    const float maxR=std::min(r.Width,r.Height)*.5f;
    const float rad=std::max(0.f,std::min(radius,maxR));
    if(rad<.5f){path.AddRectangle(r);return;}
    studio_ui::roundPath(path,r,rad);
}

static void workspaceFillRound(Graphics& g,RectF r,float radius,Color fill){
    if(r.Width<=0.f||r.Height<=0.f)return;
    GraphicsPath path;workspaceRoundPath(path,r,radius);
    SolidBrush brush(fill);g.FillPath(&brush,&path);
}

static void workspaceStrokeRound(Graphics& g,RectF r,float radius,Color stroke,float width=1.f){
    if(r.Width<=0.f||r.Height<=0.f)return;
    GraphicsPath path;workspaceRoundPath(path,r,radius);
    Pen pen(stroke,width);pen.SetAlignment(PenAlignmentInset);g.DrawPath(&pen,&path);
}

static float workspaceMeasureWidth(Graphics& g,const std::wstring& text,float size,bool bold){
    if(text.empty())return 0.f;
    Font* f=studio_ui::cachedFont(size,bold);
    StringFormat format;format.SetFormatFlags(StringFormatFlagsNoWrap);
    RectF bounds;
    g.MeasureString(text.c_str(),int(text.size()),f,PointF(0,0),&format,&bounds);
    return bounds.Width;
}

static void workspaceDrawHighlightedText(Graphics& g,const std::wstring& text,const std::wstring& query,
                                         RectF rect,float size,Color normalCol,Color matchCol,bool bold){
    if(text.empty()||!g.IsVisible(rect))return;
    const bool rtl=studio_i18n::rtl();
    const std::wstring foldedText=workspaceFold(text);
    const std::wstring foldedQuery=workspaceFold(structure_store::trimWide(query));
    const size_t pos=(!rtl&&!foldedQuery.empty())?foldedText.find(foldedQuery):std::wstring::npos;
    if(pos==std::wstring::npos||pos+foldedQuery.size()>text.size()){
        studio_ui::label(g,text,rect,size,normalCol,bold,false,true);
        return;
    }
    const std::wstring before=text.substr(0,pos);
    const std::wstring hit=text.substr(pos,foldedQuery.size());
    const std::wstring after=text.substr(pos+foldedQuery.size());
    Font* fNormal=studio_ui::cachedFont(size,bold);
    Font* fHit=studio_ui::cachedFont(size,true);
    StringFormat fmt(StringFormat::GenericTypographic());
    fmt.SetFormatFlags(StringFormatFlagsNoWrap|StringFormatFlagsMeasureTrailingSpaces);
    fmt.SetLineAlignment(StringAlignmentCenter);
    fmt.SetAlignment(StringAlignmentNear);
    auto measurePart=[&](const std::wstring& part,Font* f){
        if(part.empty())return 0.f;
        RectF b;g.MeasureString(part.c_str(),int(part.size()),f,PointF(0,0),&fmt,&b);
        return b.Width;
    };
    const float wBefore=measurePart(before,fNormal);
    const float wHit=measurePart(hit,fHit);
    const float wAfter=measurePart(after,fNormal);
    if(wBefore+wHit+wAfter>rect.Width+1.f){
        studio_ui::label(g,text,rect,size,normalCol,bold,false,true);
        return;
    }
    float x=rect.X;
    auto saved=g.Save();
    g.SetClip(rect,CombineModeIntersect);
    if(!before.empty()){
        SolidBrush b(normalCol);
        g.DrawString(before.c_str(),int(before.size()),fNormal,RectF(x,rect.Y,wBefore+2.f,rect.Height),&fmt,&b);
        x+=wBefore;
    }
    if(!hit.empty()){
        SolidBrush b(matchCol);
        g.DrawString(hit.c_str(),int(hit.size()),fHit,RectF(x,rect.Y,wHit+2.f,rect.Height),&fmt,&b);
        x+=wHit;
    }
    if(!after.empty()){
        SolidBrush b(normalCol);
        g.DrawString(after.c_str(),int(after.size()),fNormal,RectF(x,rect.Y,std::max(1.f,rect.GetRight()-x),rect.Height),&fmt,&b);
    }
    g.Restore(saved);
}

static std::wstring workspaceBadgeText(const WorkspaceResult& result){
    return !result.badge.empty()?result.badge:result.detail;
}

static std::wstring workspaceActionText(const WorkspaceResult& result){
    if(result.casCandidate)return studio_i18n::tr(L"放置候选结构 · 请核对");
    switch(result.kind){
        case WorkspaceResult::Ring:
        case WorkspaceResult::Bio:
        case WorkspaceResult::Reagent:
        case WorkspaceResult::Drug:
        case WorkspaceResult::UserTemplate:
        case WorkspaceResult::Resolved:
            return studio_i18n::tr(L"插入画布");
        case WorkspaceResult::Command:
            return studio_i18n::tr(L"打开工具");
        case WorkspaceResult::Settings:
            return studio_i18n::tr(L"打开设置");
        case WorkspaceResult::History:
            return studio_i18n::tr(L"重搜");
        case WorkspaceResult::Smiles:
        case WorkspaceResult::Name:
        default:
            return studio_i18n::tr(L"解析结构");
    }
}

static std::wstring workspaceCountText(size_t count,bool historyMode){
    auto pattern=studio_i18n::tr(historyMode?L"共 %d 条近期搜索":L"共 %d 个结果");
    auto slot=pattern.find(L"%d");
    if(slot!=std::wstring::npos)pattern.replace(slot,2,std::to_wstring(count));
    return pattern;
}

static std::wstring workspaceJoinMeta(std::initializer_list<std::wstring> parts){
    std::wstring out;
    for(const auto& part:parts){
        if(part.empty())continue;
        if(!out.empty()){
            if(out==part||out.find(part)!=std::wstring::npos)continue;
            out+=L" · ";
        }
        out+=part;
    }
    return out;
}

static std::shared_ptr<Session> workspaceSourceForVariant(const WorkspaceResult& result,
                                                          const App::WorkspaceVariantOption* opt=nullptr,
                                                          const Document* styleDoc=nullptr){
    switch(result.kind){
        case WorkspaceResult::Ring:{
            int vi=(opt&&opt->variantIndex>=0)?opt->variantIndex:result.index;
            return ringLibraryModel().load(vi);
        }
        case WorkspaceResult::Bio:{
            if(opt&&opt->sugarIndex>=0){
                Session fallback;
                return stereo_projection::sugar(styleDoc?*styleDoc:fallback.doc,opt->sugarIndex,opt->sugarMirror);
            }
            int si=(opt&&opt->sourceIndex>=0)?opt->sourceIndex:result.index;
            if(si>=0&&size_t(si)<bioComponents().size())return readBioTemplate(size_t(si));
            if(result.variantIndex>=0&&size_t(result.variantIndex)<workspaceBioCatalog().variants.size()){
                const auto& v=workspaceBioCatalog().variants[size_t(result.variantIndex)];
                if(v.sugarIndex>=0){
                    Session fallback;
                    return stereo_projection::sugar(styleDoc?*styleDoc:fallback.doc,v.sugarIndex,v.sugarMirror);
                }
                if(v.sourceIndex>=0)return readBioTemplate(size_t(v.sourceIndex));
            }
            return {};
        }
        case WorkspaceResult::Reagent:return readReagentTemplate(result.index);
        case WorkspaceResult::Drug:
            if(result.index>=0&&size_t(result.index)<drug_library::entries().size())
                return drug_library::loadSession(size_t(result.index));
            return {};
        case WorkspaceResult::UserTemplate:return custom_templates::read(W(result.command));
        case WorkspaceResult::Resolved:return result.source;
        default:return {};
    }
}

static std::shared_ptr<Session> workspaceSource(const WorkspaceResult& result,const Document* styleDoc=nullptr){
    return workspaceSourceForVariant(result,nullptr,styleDoc);
}

static void workspaceSyncPreviewStyle(Session& copy,const Session& canvas,WorkspaceResult::Kind kind){
    fitInsertedStructure(copy,canvas.doc,false);
    const double width=canvas.graphicsWidth;
    const uint32_t color=canvas.graphicsColor;
    const bool forceCanvasColor=(kind==WorkspaceResult::Ring||kind==WorkspaceResult::Bio||
                                 kind==WorkspaceResult::Drug||kind==WorkspaceResult::Resolved);
    auto hasCustomColor=[&](const ObjectRef& ref){
        const auto& bag=static_cast<const Document&>(copy.doc).extensions(ref);
        for(const char* key:{"studio.color.override","studio.color"}){
            if(auto value=bag.findValue(key)){
                const uint32_t rgba=uint32_t(std::strtoull(value->c_str(),nullptr,10));
                if((rgba&0xFFFFFF00u)!=0u)return true;
            }
        }
        return false;
    };
    for(auto ref:copy.all()){
        const bool applyColor=forceCanvasColor||!hasCustomColor(ref);
        if(applyColor||width>0)studio::graphic_style::apply(copy.doc,ref,width,color,width>0,applyColor);
    }
    copy.graphicsWidth=width;
    copy.graphicsColor=color;
    copy.refresh();
}

static std::map<HWND,int>& workspaceListPressState(){
    static std::map<HWND,int> state;
    return state;
}

static int workspaceHeaderHeightPx(float scale){
    return int(std::lround(22.f*scale));
}

static int workspaceRowBaseHeightPx(float scale,bool historyMode){
    return historyMode?int(std::lround(36.f*scale)):int(std::lround(44.f*scale));
}

static int workspaceRowHeightPx(const App& app,size_t index){
    const bool hasHdr=(index<app.workspaceResults.size()&&!app.workspaceResults[index].groupHeader.empty());
    return std::max(28,workspaceRowBaseHeightPx(app.scale,app.workspaceHistoryMode)+(hasHdr?workspaceHeaderHeightPx(app.scale):0));
}

static int workspaceListHitRow(const App& app,int x,int y){
    if(!app.workspaceList||app.workspaceResults.empty())return -1;
    RECT client={};
    if(!GetClientRect(app.workspaceList,&client))return -1;
    if(x<client.left||x>=client.right||y<client.top||y>=client.bottom)return -1;
    int top=int(SendMessageW(app.workspaceList,LB_GETTOPINDEX,0,0));
    if(top<0)top=0;
    for(size_t i=size_t(top);i<app.workspaceResults.size();++i){
        RECT rc={};
        if(SendMessageW(app.workspaceList,LB_GETITEMRECT,WPARAM(i),LPARAM(&rc))==LB_ERR)break;
        if(rc.top>=client.bottom)break;
        if(y>=rc.top&&y<rc.bottom){
            if(!app.workspaceResults[i].groupHeader.empty()){
                const int headerBottom=rc.top+int(std::lround(23.f*app.scale));
                if(y<headerBottom)return -1;
            }
            return int(i);
        }
    }
    return -1;
}

static bool workspaceSelectRow(App& app,int index){
    if(!app.workspaceList||index<0||size_t(index)>=app.workspaceResults.size())return false;
    const int prev=int(SendMessageW(app.workspaceList,LB_GETCURSEL,0,0));
    if(prev!=index){
        SendMessageW(app.workspaceList,LB_SETCURSEL,WPARAM(index),0);
        app.previewWorkspaceResult();
        return true;
    }
    if(!app.workspaceHistoryMode&&workspaceHasStructure(app.workspaceResults[size_t(index)].kind)&&!app.workspaceThumbnail){
        app.previewWorkspaceResult();
    }
    return false;
}

static std::string workspaceThumbCacheKey(const WorkspaceResult& result){
    switch(result.kind){
        case WorkspaceResult::Ring:return "ring:"+std::to_string(result.variantIndex>=0?result.variantIndex:result.index);
        case WorkspaceResult::Bio:
            if(result.variantIndex>=0)return "biov:"+std::to_string(result.variantIndex);
            return "bio:"+std::to_string(result.index);
        case WorkspaceResult::Reagent:return "reag:"+std::to_string(result.index);
        case WorkspaceResult::Drug:return "drug:"+std::to_string(result.index);
        case WorkspaceResult::UserTemplate:return "usr:"+result.command;
        case WorkspaceResult::Resolved:return result.command.empty()?std::string():"res:"+result.command;
        default:return std::string();
    }
}

std::vector<WorkspaceResult> App::searchWorkspace(const std::wstring& input){
    const std::wstring query=structure_store::trimWide(input);
    if(query.empty())return {};
    const auto key=workspaceFold(query);
    std::vector<WorkspaceResult> results;
    auto chemical=[&](WorkspaceResult::Kind kind,const wchar_t* title,std::wstring value,int rank){
        const bool isCas=kind==WorkspaceResult::Name&&isCasText(U(value));
        results.emplace_back(kind,studio_i18n::tr(title),std::move(value),0,rank);
        auto& item=results.back();
        item.subtitle=item.detail;
        item.badge=kind==WorkspaceResult::Smiles?L"SMILES":(isCas?L"CAS":studio_i18n::tr(L"名称转结构"));
        item.sourceLabel=item.title;
        item.filterGroup="tool";
        item.displayTitle=item.title;
    };
    if(key.compare(0,7,L"smiles:")==0||key.compare(0,4,L"cas:")==0){
        const bool smiles=key[0]==L's';
        auto value=structure_store::trimWide(query.substr(smiles?7:4));
        if(!value.empty())chemical(smiles?WorkspaceResult::Smiles:WorkspaceResult::Name,
            smiles?L"SMILES 转结构":L"CAS 号转结构",value,0);
        return results;
    }
    if(isCasText(U(query))){chemical(WorkspaceResult::Name,L"CAS 号转结构",query,0);return results;}
    if(workspaceLooksLikeInchi(query)){
        chemical(WorkspaceResult::Smiles,L"InChI 转结构",query,0);
        auto& item=results.back();
        item.badge=L"InChI";
        item.subtitle=L"InChI=1S/ / InChI=1/ · 本地 RDKit 解析";
        item.displayTitle=item.title;
        return results;
    }

    // Exact abbreviation groups are structures themselves. They must lead the
    // list instead of the SMILES heuristic or a drug-name substring hit.
    const std::string labelQuery=U(query);
    const std::string foldedLabel=U(key);
    const auto& groupChoices=chemcompletion::ambiguousGroups();
    const auto ambiguity=groupChoices.find(foldedLabel);
    std::set<std::string> exactGroupLabels;
    if(ambiguity!=groupChoices.end())exactGroupLabels=ambiguity->second;
    if(auto custom=customgroups::find(labelQuery))exactGroupLabels.insert(custom->name);
    if(ambiguity==groupChoices.end()){
        const auto nickname=std::find_if(std::begin(nickdata::nicknames),std::end(nickdata::nicknames),
            [&](const nickdata::Entry& entry){return chemcompletion::foldCase(entry.name)==foldedLabel;});
        if(nickname!=std::end(nickdata::nicknames))exactGroupLabels.insert(nickname->name);
        else if(bridgedata::find(labelQuery)||compounddata::find(labelQuery))exactGroupLabels.insert(labelQuery);
    }
    if(!exactGroupLabels.empty()){
        int rank=-100;
        for(const auto& label:exactGroupLabels){
            if(label.empty()||label[0]=='#')continue;
            auto session=workspaceGroupSession(label);
            if(!session)continue;
            results.emplace_back(WorkspaceResult::Resolved,workspaceGroupTitle(label),L"",0,rank++);
            auto& item=results.back();
            item.badge=studio_i18n::tr(L"基团缩写");
            item.sourceLabel=studio_i18n::tr(L"基团缩写");
            item.groupHeader=item.sourceLabel;
            item.filterGroup="group";
            item.displayTitle=item.title;
            item.command="abbr:"+label;
            if(auto entry=nickdata::find(label))item.formulaHint=W(std::string(entry->formula));
            item.source=std::move(session);
        }
    }

    auto match=[&](WorkspaceResult::Kind kind,const std::wstring& title,const std::wstring& aliases,
                   const std::wstring& detail,int index,std::string command={}){
        const auto target=workspaceFold(title),other=workspaceFold(aliases);
        const auto pos=target.find(key),alias=other.find(key);
        if(pos==std::wstring::npos&&alias==std::wstring::npos)return false;
        int rank=target==key||other==key?0:pos==0?10:pos!=std::wstring::npos?20:alias==0?25:35;
        results.emplace_back(kind,title,detail,index,rank);
        results.back().command=std::move(command);
        results.back().badge=detail;
        results.back().displayTitle=title;
        return true;
    };

    // Biomolecules (linked to bioLibraryModel parents & real conformer variants)
    const auto bioLabel=studio_i18n::tr(L"生物分子");
    const auto& bioCatalog=workspaceBioCatalog();
    const bool queryMentionsFischer=(key.find(L"fischer")!=std::wstring::npos||key.find(L"费歇尔")!=std::wstring::npos);
    for(size_t pi=0;pi<bioCatalog.parents.size();++pi){
        const auto& parent=bioCatalog.parents[pi];
        const std::wstring parentTitle=studio_i18n::tr(W(parent.title));
        const std::wstring parentCat=studio_i18n::tr(W(parent.category));
        const bool multi=(parent.variantCount>1);
        for(int offset=0;offset<parent.variantCount;++offset){
            const int vi=parent.firstVariant+offset;
            const auto& v=bioCatalog.variants[size_t(vi)];
            // Include Fischer variant in list when explicitly queried or always attach it via parent variants on right.
            if(v.sugarIndex>=0&&!queryMentionsFischer)continue;
            const std::wstring formTitle=studio_i18n::tr(W(v.title));
            const std::wstring fullTitle=multi?(parentTitle+L" · "+formTitle):parentTitle;
            std::wstring aliases=W(parent.english+" "+parent.aliases+" "+v.formula+" "+v.title+" "+parent.title);
            if(v.sugarIndex>=0)aliases+=L" fischer 费歇尔投影";
            if(match(WorkspaceResult::Bio,fullTitle,aliases,bioLabel,v.sourceIndex)){
                auto& out=results.back();
                out.subtitle=W(parent.english);
                out.sourceLabel=parentCat;
                out.formulaHint=W(v.formula);
                out.stableKey=parent.stableKey;
                out.filterGroup="bio";
                out.parentIndex=int(pi);
                out.variantIndex=vi;
                out.multiVariant=multi;
                out.displayTitle=multi?formTitle:parentTitle;
                out.groupHeader=multi?parentTitle:parentCat;
            }
        }
    }

    // Ring library parents (each carries all real variants via parentIndex)
    const auto ringLabel=studio_i18n::tr(L"环模板");
    for(int pi=0;pi<ring_library::parentCount;++pi){
        const auto& parent=ring_library::parents[pi];
        if(match(WorkspaceResult::Ring,studio_i18n::tr(W(parent.title)),
                 W(std::string(parent.key)+" "+parent.english+" "+parent.aliases+" "+parent.title),
                 ringLabel,parent.firstVariant)){
            auto& item=results.back();
            item.subtitle=W(parent.english);
            item.sourceLabel=studio_i18n::tr(W(parent.category));
            item.stableKey=structure_store::ringKey(parent.key);
            item.filterGroup="ring";
            item.parentIndex=pi;
            item.variantIndex=parent.firstVariant;
            item.multiVariant=(parent.variantCount>1);
            item.groupHeader=ringLabel;
            if(parent.firstVariant>=0&&parent.firstVariant<ring_library::variantCount)
                item.formulaHint=W(ring_library::variants[parent.firstVariant].formula);
        }
    }

    // Reagents
    const auto reagentLabel=studio_i18n::tr(L"试剂");
    for(size_t i=0;i<reagentEntries().size();++i){
        const auto& item=reagentEntries()[i];
        if(match(WorkspaceResult::Reagent,studio_i18n::tr(W(item.title)),W(std::string(item.alias)+" "+item.title),reagentLabel,int(i))){
            auto& out=results.back();
            out.subtitle=W(item.alias);
            out.sourceLabel=studio_i18n::tr(W(item.category));
            out.stableKey=structure_store::reagentKey(item.file);
            out.filterGroup="reagent";
            out.groupHeader=reagentLabel;
        }
    }

    // Offline drug molecules (ChEMBL approved small-molecule library)
    const auto drugLabel=studio_i18n::tr(L"药物分子");
    const auto& drugs=drug_library::entries();
    const auto drugHits=drug_library::search(query,12);
    for(const auto& hit:drugHits){
        const auto& entry=drugs[hit.second];
        const std::wstring titleW=W(entry.title);
        results.emplace_back(WorkspaceResult::Drug,titleW,drugLabel,int(hit.second),hit.first);
        auto& out=results.back();
        out.badge=drugLabel;
        out.displayTitle=titleW;
        if(!entry.english.empty()&&entry.english!=entry.title)out.subtitle=W(entry.english);
        else if(!entry.formula.empty())out.subtitle=W(displayFormula(entry.formula));
        out.sourceLabel=studio_i18n::tr(W(entry.category));
        out.formulaHint=W(entry.formula);
        out.stableKey=structure_store::drugKey(entry.id);
        out.filterGroup="drug";
        out.groupHeader=drugLabel;
    }

    // Custom templates
    const auto myTemplateLabel=studio_i18n::tr(L"我的模板");
    for(const auto& item:workspaceCustomEntries){
        if(match(WorkspaceResult::UserTemplate,std::get<0>(item),std::get<1>(item),myTemplateLabel,0)){
            auto& out=results.back();
            out.command=U(std::get<2>(item));
            out.subtitle=std::get<1>(item);
            out.sourceLabel=std::get<1>(item).empty()?myTemplateLabel:std::get<1>(item);
            out.stableKey=structure_store::customKeyFromPath(std::get<2>(item));
            out.filterGroup="custom";
            out.groupHeader=myTemplateLabel;
        }
    }
    // Commands
    const auto commandLabel=studio_i18n::tr(L"工具");
    std::set<std::pair<std::string,int>> added;
    auto addCommand=[&](const Button& button,const std::wstring& groupTitle=L""){
        if(button.enabled&&!button.label.empty()&&!button.cmd.empty()&&added.emplace(button.cmd,button.arg).second){
            if(match(WorkspaceResult::Command,studio_i18n::tr(W(button.label)),W(button.label+" "+button.cmd),commandLabel,button.arg,button.cmd)){
                auto& item=results.back();
                item.iconName=button.icon;
                item.sourceLabel=groupTitle.empty()?commandLabel:groupTitle;
                std::wstring keyText=shortcutLabelFor(button.cmd);
                if(keyText.empty()){auto fallback=shortcutFor(button);if(!fallback.empty())keyText=studio_i18n::tr(W(fallback));}
                item.subtitle=!keyText.empty()?keyText:groupTitle;
                item.filterGroup="tool";
                item.groupHeader=commandLabel;
            }
        }
    };
    for(const auto* list:{&groups,&graphicsGroups,&textGroups,&tableGroups,&templateGroups,&mechanismGroups})
        for(const auto& group:*list){
            const auto groupTitle=group.name.empty()?std::wstring():studio_i18n::tr(W(group.name));
            for(const auto& button:group.items)addCommand(button,groupTitle);
        }
    for(const auto& button:chemistryQuick)addCommand(button);
    for(const auto& button:quick)if(button.cmd!="@settings")addCommand(button);
    addCommand(Button("","名称转结构","","@nameToStructure"));
    addCommand(Button("","结构式转 CAS 号","","@structureToCas"));
    addCommand(Button("","系统命名","","@structureToName"));
    addCommand(Button("","粘贴 SMILES","","@pasteSMILES"));

    // Settings
    const auto settings=studio_i18n::tr(L"设置");
    const std::pair<const wchar_t*,int> pages[]={{L"设置",0},{L"绘图样式",0},{L"AI 与 API",1},{L"页面与排版",2},
        {L"快捷键",3},{L"右键菜单",StudioSettingsWindow::kContext},{L"基团补齐",5},
        {L"自动保存",StudioSettingsWindow::kRecovery},{L"皮肤",StudioSettingsWindow::kSkin},{L"语言",7},{L"更新与关于",8}};
    for(auto entry:pages){
        if(match(WorkspaceResult::Settings,studio_i18n::tr(entry.first),std::wstring(entry.first)+L" settings",settings,entry.second)){
            results.back().sourceLabel=settings;
            results.back().filterGroup="tool";
            results.back().groupHeader=settings;
        }
    }

    if(workspaceLooksLikeSmiles(query))chemical(WorkspaceResult::Smiles,L"SMILES 转结构",query,15);
    chemical(WorkspaceResult::Name,L"名称转结构",query,45);

    std::stable_sort(results.begin(),results.end(),[](const WorkspaceResult& a,const WorkspaceResult& b){return a.rank<b.rank;});
    if(results.size()>24)results.erase(results.begin()+24,results.end());
    return results;
}

void App::hideWorkspaceResults(){
    stopCasPreview();
    if(workspaceList)workspaceListPressState()[workspaceList]=-1;
    if(workspacePanel&&IsWindowVisible(workspacePanel))ShowWindow(workspacePanel,SW_HIDE);
    workspaceThumbnail.reset();
    workspacePreviewFormula=Formula();
    workspacePreviewAtoms=0;
    workspacePreviewBonds=0;
    workspacePreviewVariants.clear();
    workspacePreviewVariantSel=0;
    workspaceVariantRects.clear();
    workspaceVariantTrackRect=RectF();
    workspaceFilterPills.clear();
    workspaceHoverIndex=-1;
    workspaceHoverFilter=-1;
    workspaceHoverVariant=-1;
    workspaceHoverButton=0;
    workspacePressedButton=0;
    workspaceActionHover=false;
    workspaceActionPressed=false;
    if(workspaceList)workspaceListPressState()[workspaceList]=-1;
    workspaceActionRect=RectF();
    workspaceCopySmilesRect=RectF();
    workspaceFavoriteRect=RectF();
    workspaceClearHistoryRect=RectF();
    if(h&&infoRect.Width>0){
        RECT r={int(infoRect.X*scale)-2,int(infoRect.Y*scale)-2,
                int(std::ceil(infoRect.GetRight()*scale))+2,int(std::ceil(infoRect.GetBottom()*scale))+2};
        InvalidateRect(h,&r,FALSE);
    }
    if(workspaceEdit&&IsWindowVisible(workspaceEdit))InvalidateRect(workspaceEdit,nullptr,TRUE);
}

void App::paintWorkspaceSearchBox(Graphics& g,RectF card){
    const auto p=studio_ui::skinColors();
    const HWND focus=GetFocus();
    const bool active=focus==workspaceEdit||focus==workspaceList||
        (workspacePanel&&IsWindowVisible(workspacePanel));
    const Color fill=active?Color::White:Color(255,248,250,253);
    const Color border=active?p.accent:p.border;
    if(active){
        workspaceFillRound(g,RectF(card.X-1.5f,card.Y-1.5f,card.Width+3.f,card.Height+3.f),9.5f,
                           Color(38,p.accent.GetR(),p.accent.GetG(),p.accent.GetB()));
    }
    workspaceFillRound(g,card,8.f,fill);
    workspaceStrokeRound(g,card,8.f,border,active?1.5f:1.f);

    // Magnifying glass on left
    studio_ui_icons::drawMagnifier(g,card.X+13.f,card.Y+card.Height*0.5f-0.8f,4.2f,active?p.accent:muted,1.35f);

    // Ctrl K shortcut hint pill on right
    if(card.Width>=248.f){
        RectF kbd(card.GetRight()-44.f,card.Y+5.f,38.f,card.Height-10.f);
        workspaceFillRound(g,kbd,4.f,Color(255,241,244,249));
        workspaceStrokeRound(g,kbd,4.f,studio_ui::mix(Color::White,p.border,0.75),1.f);
        studio_ui::label(g,L"Ctrl K",kbd,9.2f,muted,false,true,true);
    }

    // Clear button when query is non-empty
    if(workspaceClearRect.Width>0.f&&workspaceEdit&&!AiWindow::controlText(workspaceEdit).empty()){
        if(workspaceClearHover){
            workspaceFillRound(g,RectF(workspaceClearRect.X,workspaceClearRect.Y+1.f,
                                       workspaceClearRect.Width,workspaceClearRect.Height-2.f),
                               9.f,Color(255,235,239,245));
        }
        studio_ui_icons::drawClearX(g,workspaceClearRect.X+workspaceClearRect.Width*0.5f,
                                    workspaceClearRect.Y+workspaceClearRect.Height*0.5f,
                                    3.2f,workspaceClearHover?ink:muted,1.35f);
    }
}

void App::syncWorkspaceSearch(bool place){
    if(!h)return;
    const bool wanted=!reviewEditor&&!isNmrPage()&&s.selected.empty()&&
        (!modelPanel.hwnd||modelPanel.measurement().empty())&&infoRect.X>=12;
    if(!wanted){
        if(workspaceEdit&&IsWindowVisible(workspaceEdit))ShowWindow(workspaceEdit,SW_HIDE);
        workspaceClearRect=RectF();
        workspaceClearHover=false;
        hideWorkspaceResults();
        return;
    }
    if(!workspaceEdit){
        const auto instance=GetModuleHandleW(nullptr);
        static bool panelRegistered=false;
        if(!panelRegistered){
            WNDCLASSW wc={};
            wc.lpfnWndProc=workspacePanelProc;
            wc.hInstance=instance;
            wc.hCursor=LoadCursorW(nullptr,MAKEINTRESOURCEW(32512));
            wc.lpszClassName=L"MoleculeStudioWorkspaceSearchPanel";
            RegisterClassW(&wc);
            panelRegistered=true;
        }
        workspaceEdit=CreateWindowExW(0,L"EDIT",L"",WS_CHILD|WS_TABSTOP|ES_AUTOHSCROLL,0,0,0,0,h,(HMENU)460,instance,nullptr);
        workspacePanel=CreateWindowExW(0,L"MoleculeStudioWorkspaceSearchPanel",L"",WS_CHILD|WS_CLIPCHILDREN|WS_CLIPSIBLINGS,
                                       0,0,0,0,h,(HMENU)462,instance,this);
        workspaceList=CreateWindowExW(0,L"LISTBOX",L"",WS_CHILD|WS_VISIBLE|LBS_NOTIFY|LBS_NOINTEGRALHEIGHT|LBS_OWNERDRAWVARIABLE|LBS_HASSTRINGS|WS_VSCROLL,
                                      0,0,0,0,workspacePanel,(HMENU)461,instance,nullptr);
        for(auto window:{workspaceEdit,workspaceList})
            if(window)SetWindowSubclass(window,workspaceSearchProc,1,DWORD_PTR(this));
        SendMessageW(workspaceEdit,EM_SETLIMITTEXT,512,0);
        place=true;
    }
    if(!workspaceEdit)return;
    const int fontPixels=std::max(10,int(std::lround(12.5f*scale)));
    if(workspaceFontPixels!=fontPixels){
        workspaceFontPixels=fontPixels;
        HFONT font=CreateFontW(-fontPixels,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,
                               CLEARTYPE_QUALITY,0,L"Microsoft YaHei UI");
        for(auto window:{workspaceEdit,workspaceList})
            if(window)SendMessageW(window,WM_SETFONT,(WPARAM)(font?font:GetStockObject(DEFAULT_GUI_FONT)),TRUE);
        if(workspaceFont)DeleteObject(workspaceFont);
        workspaceFont=font;
        workspaceMiniThumbs.clear();
        SendMessageW(workspaceEdit,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,0);
        if(workspaceList&&!workspaceResults.empty()){
            for(size_t i=0;i<workspaceResults.size();++i){
                SendMessageW(workspaceList,LB_SETITEMHEIGHT,WPARAM(i),LPARAM(workspaceRowHeightPx(*this,i)));
            }
        }
    }
    const bool hasText=!AiWindow::controlText(workspaceEdit).empty();
    const bool showKbd=(infoRect.Width>=248.f);
    const float kbdReserve=showKbd?48.f:4.f;
    const float clearReserve=hasText?20.f:0.f;
    workspaceClearRect=hasText
        ?RectF(infoRect.GetRight()-kbdReserve-clearReserve,infoRect.Y+4.f,18.f,infoRect.Height-8.f)
        :RectF();
    if(!hasText)workspaceClearHover=false;

    if(place||!IsWindowVisible(workspaceEdit)||workspaceEditHasText!=hasText){
        workspaceEditHasText=hasText;
        auto px=[&](float value){return int(std::lround(value*scale));};
        const float editX=infoRect.X+26.f;
        const float editW=std::max(36.f,infoRect.Width-26.f-kbdReserve-clearReserve-6.f);
        SetWindowPos(workspaceEdit,HWND_TOP,px(editX),px(infoRect.Y+6.f),
                     px(editW),px(infoRect.Height-11.f),SWP_NOACTIVATE|SWP_SHOWWINDOW);
        SendMessageW(workspaceEdit,EM_SETCUEBANNER,TRUE,(LPARAM)studio_i18n::tr(infoRect.Width<248.f?L"搜索":L"搜索结构、模板、工具或设置").c_str());
        if(workspacePanel&&IsWindowVisible(workspacePanel))showWorkspaceResults();
    }
}

void App::focusWorkspaceSearch(){
    if(!h)return;
    syncWorkspaceSearch(true);
    if(!workspaceEdit||!IsWindowVisible(workspaceEdit))return;
    SetFocus(workspaceEdit);
    SendMessageW(workspaceEdit,EM_SETSEL,0,-1);
    updateWorkspaceResults(true);
}

void App::clearWorkspaceSearch(){
    if(!workspaceEdit)return;
    workspaceActiveFilter.clear();
    SetFocus(workspaceEdit);
    workspaceBusy=true;
    SetWindowTextW(workspaceEdit,L"");
    workspaceBusy=false;
    syncWorkspaceSearch(true);
    updateWorkspaceResults(true);
}

void App::loadWorkspacePreviewThumbnail(){
    workspaceThumbnail.reset();
    workspacePreviewFormula=Formula();
    workspacePreviewAtoms=0;
    workspacePreviewBonds=0;
    if(!workspaceList||workspaceHistoryMode)return;
    int selected=int(SendMessageW(workspaceList,LB_GETCURSEL,0,0));
    if(selected<0||size_t(selected)>=workspaceResults.size())return;
    const auto& result=workspaceResults[size_t(selected)];
    if(!workspaceHasStructure(result.kind))return;
    const WorkspaceVariantOption* opt=(workspacePreviewVariantSel>=0&&size_t(workspacePreviewVariantSel)<workspacePreviewVariants.size())
        ?&workspacePreviewVariants[size_t(workspacePreviewVariantSel)]:nullptr;
    try{
        if(auto source=workspaceSourceForVariant(result,opt,&s.doc)){
            auto copy=std::make_shared<Session>();
            copy->doc=source->doc;
            workspaceSyncPreviewStyle(*copy,s,result.kind);
            auto stats=copy->doc.stats();
            workspacePreviewAtoms=stats.aliveAtoms;
            workspacePreviewBonds=stats.aliveBonds;
            workspacePreviewFormula=analyze(copy->doc,copy->all());
            workspaceThumbnail=std::make_shared<TemplateThumbnail>(copy);
            workspaceThumbnail->maxBondPixels=36.0*double(scale);
            workspaceThumbnail->minStrokePixels=0.65;
        }
    }catch(const std::exception&){}
}

void App::layoutWorkspacePreviewControls(){
    workspaceVariantRects.clear();
    workspaceVariantTrackRect=RectF();
    workspaceActionRect=RectF();
    workspaceCopySmilesRect=RectF();
    workspaceFavoriteRect=RectF();
    if(!workspaceTwoColumn||workspaceHistoryMode||!workspaceList||workspaceResults.empty()||workspacePanelW<=0||workspacePanelH<=0)return;
    int selected=int(SendMessageW(workspaceList,LB_GETCURSEL,0,0));
    if(selected<0||size_t(selected)>=workspaceResults.size())selected=0;
    const auto& result=workspaceResults[size_t(selected)];

    const bool rtl=studio_i18n::rtl();
    const float footerH=float(int(std::lround(30.f*scale)));
    const float bodyH=std::max(1.f,float(workspacePanelH)-footerH);
    const float paneX=rtl?0.f:float(workspaceSplitX);
    const float paneW=float(workspacePanelW-workspaceSplitX);
    const float pad=15.f*scale;
    RectF area(paneX+pad,pad,std::max(40.f*scale,paneW-pad*2.f),std::max(60.f*scale,bodyH-pad*2.f));
    const float btnH=32.f*scale;

    if(!workspaceHasStructure(result.kind)){
        workspaceActionRect=RectF(area.X,area.GetBottom()-btnH,area.Width,btnH);
        return;
    }

    // Action row at bottom: [插入画布 ↵] [复制 SMILES] [☆ 收藏] (auto-wraps to 2 rows if narrow)
    const bool showFav=!result.stableKey.empty();
    const std::wstring primaryLabel=workspaceActionText(result)+L" ↵";
    const std::wstring smilesLabel=studio_i18n::tr(L"复制 SMILES");
    const bool isFav=showFav&&structure_store::isFavorite(result.stableKey);
    const std::wstring favLabel=studio_i18n::tr(isFav?L"已收藏":L"收藏");

    const float gap=6.f*scale;
    const float wPrimary=std::max(84.f*scale,studio_segmented::measureLabelWidth(primaryLabel,11.5f*scale,true)+20.f*scale);
    const float wSmiles=std::max(74.f*scale,studio_segmented::measureLabelWidth(smilesLabel,11.f*scale,false)+18.f*scale);
    const float wFav=showFav?std::max(58.f*scale,studio_segmented::measureLabelWidth(favLabel,11.f*scale,false)+30.f*scale):0.f;
    const float totalRowW=wPrimary+gap+wSmiles+(showFav?(gap+wFav):0.f);

    float actionsTop=area.GetBottom()-btnH;
    if(totalRowW<=area.Width+1.f){
        const float slack=std::max(0.f,area.Width-totalRowW);
        const float pW=wPrimary+slack*0.45f;
        const float sW=wSmiles+slack*(showFav?0.35f:0.55f);
        const float fW=showFav?std::max(wFav,area.Width-pW-sW-gap*2.f):0.f;
        if(rtl){
            float cx=area.GetRight();
            cx-=pW;workspaceActionRect=RectF(cx,actionsTop,pW,btnH);
            cx-=gap+sW;workspaceCopySmilesRect=RectF(cx,actionsTop,sW,btnH);
            if(showFav){cx-=gap+fW;workspaceFavoriteRect=RectF(cx,actionsTop,fW,btnH);}
        }else{
            float cx=area.X;
            workspaceActionRect=RectF(cx,actionsTop,pW,btnH);cx+=pW+gap;
            workspaceCopySmilesRect=RectF(cx,actionsTop,sW,btnH);cx+=sW+gap;
            if(showFav)workspaceFavoriteRect=RectF(cx,actionsTop,fW,btnH);
        }
    }else{
        const float row2Y=area.GetBottom()-btnH;
        const float row1Y=row2Y-gap-btnH;
        actionsTop=row1Y;
        workspaceActionRect=RectF(area.X,row1Y,area.Width,btnH);
        if(showFav){
            const float half=(area.Width-gap)*0.5f;
            workspaceCopySmilesRect=RectF(rtl?(area.X+half+gap):area.X,row2Y,half,btnH);
            workspaceFavoriteRect=RectF(rtl?area.X:(area.X+half+gap),row2Y,half,btnH);
        }else{
            workspaceCopySmilesRect=RectF(area.X,row2Y,area.Width,btnH);
        }
    }

    // Segmented variant control sits directly above the action buttons when >1 variants exist
    if(workspacePreviewVariants.size()>1){
        std::vector<std::wstring> labels;
        labels.reserve(workspacePreviewVariants.size());
        for(const auto& opt:workspacePreviewVariants)labels.push_back(opt.label);
        auto seg=studio_segmented::compute(labels,area.X,0.f,area.Width,scale);
        const float segY=actionsTop-10.f*scale-seg.trackRect.Height;
        seg=studio_segmented::compute(labels,area.X,segY,area.Width,scale);
        workspaceVariantTrackRect=seg.trackRect;
        workspaceVariantRects=std::move(seg.itemRects);
    }
}

void App::previewWorkspaceResult(){
    workspacePreviewVariants.clear();
    workspacePreviewVariantSel=0;
    workspaceHoverVariant=-1;
    if(!workspaceList||workspaceHistoryMode){
        workspaceThumbnail.reset();
        workspacePreviewFormula=Formula();
        workspacePreviewAtoms=0;
        workspacePreviewBonds=0;
        layoutWorkspacePreviewControls();
        if(workspacePanel&&IsWindowVisible(workspacePanel))InvalidateRect(workspacePanel,nullptr,FALSE);
        return;
    }
    int selected=int(SendMessageW(workspaceList,LB_GETCURSEL,0,0));
    if(selected>=0&&size_t(selected)<workspaceResults.size()){
        const auto& result=workspaceResults[size_t(selected)];
        if(result.kind==WorkspaceResult::Bio&&result.parentIndex>=0){
            const auto& catalog=workspaceBioCatalog();
            if(size_t(result.parentIndex)<catalog.parents.size()){
                const auto& parent=catalog.parents[size_t(result.parentIndex)];
                for(int k=0;k<parent.variantCount;++k){
                    const int vi=parent.firstVariant+k;
                    const auto& v=catalog.variants[size_t(vi)];
                    WorkspaceVariantOption opt;
                    opt.label=studio_i18n::tr(W(v.title));
                    opt.variantIndex=vi;
                    opt.sourceIndex=v.sourceIndex;
                    opt.sugarIndex=v.sugarIndex;
                    opt.sugarMirror=v.sugarMirror;
                    opt.formula=v.formula;
                    if(vi==result.variantIndex||(result.variantIndex<0&&v.sourceIndex==result.index))
                        workspacePreviewVariantSel=k;
                    workspacePreviewVariants.push_back(std::move(opt));
                }
            }
        }else if(result.kind==WorkspaceResult::Ring&&result.parentIndex>=0&&result.parentIndex<ring_library::parentCount){
            const auto& parent=ring_library::parents[result.parentIndex];
            for(int k=0;k<parent.variantCount;++k){
                const int vi=parent.firstVariant+k;
                const auto& v=ring_library::variants[vi];
                WorkspaceVariantOption opt;
                opt.label=studio_i18n::tr(W(v.title));
                opt.variantIndex=vi;
                opt.formula=v.formula?v.formula:"";
                opt.smiles=v.smiles?v.smiles:"";
                if(vi==(result.variantIndex>=0?result.variantIndex:result.index))
                    workspacePreviewVariantSel=k;
                workspacePreviewVariants.push_back(std::move(opt));
            }
        }
    }
    loadWorkspacePreviewThumbnail();
    layoutWorkspacePreviewControls();
    if(workspacePanel&&IsWindowVisible(workspacePanel))InvalidateRect(workspacePanel,nullptr,FALSE);
}

void App::selectWorkspaceVariant(int localIndex){
    if(workspaceHistoryMode||!workspaceList)return;
    if(localIndex<0||size_t(localIndex)>=workspacePreviewVariants.size())return;
    int selected=int(SendMessageW(workspaceList,LB_GETCURSEL,0,0));
    if(selected<0||size_t(selected)>=workspaceResults.size())return;
    workspacePreviewVariantSel=localIndex;
    auto& result=workspaceResults[size_t(selected)];
    const auto& opt=workspacePreviewVariants[size_t(localIndex)];
    result.variantIndex=opt.variantIndex;
    if(result.kind==WorkspaceResult::Ring){
        result.index=opt.variantIndex;
    }else if(result.kind==WorkspaceResult::Bio){
        result.index=opt.sourceIndex;
    }
    if(!opt.formula.empty())result.formulaHint=W(opt.formula);
    loadWorkspacePreviewThumbnail();
    layoutWorkspacePreviewControls();
    if(workspacePanel&&IsWindowVisible(workspacePanel))InvalidateRect(workspacePanel,nullptr,FALSE);
}

bool App::cycleWorkspaceTabKey(bool reverse){
    if(workspaceHistoryMode)return false;
    if(workspacePreviewVariants.size()>1){
        const int n=int(workspacePreviewVariants.size());
        const int next=(workspacePreviewVariantSel+(reverse?-1:1)+n)%n;
        selectWorkspaceVariant(next);
        return true;
    }
    if(workspaceFilterPills.size()>1){
        int cur=0;
        for(size_t i=0;i<workspaceFilterPills.size();++i)
            if(workspaceFilterPills[i].key==workspaceActiveFilter){cur=int(i);break;}
        const int n=int(workspaceFilterPills.size());
        const int next=(cur+(reverse?-1:1)+n)%n;
        applyWorkspaceFilter(workspaceFilterPills[size_t(next)].key);
        return true;
    }
    return false;
}

bool App::copyWorkspaceSmiles(){
    if(workspaceBusy||workspaceHistoryMode||!workspaceList)return false;
    int selected=int(SendMessageW(workspaceList,LB_GETCURSEL,0,0));
    if(selected<0||size_t(selected)>=workspaceResults.size())return false;
    const auto& result=workspaceResults[size_t(selected)];
    if(!workspaceHasStructure(result.kind))return false;
    const WorkspaceVariantOption* opt=(workspacePreviewVariantSel>=0&&size_t(workspacePreviewVariantSel)<workspacePreviewVariants.size())
        ?&workspacePreviewVariants[size_t(workspacePreviewVariantSel)]:nullptr;

    std::string smiles;
    if(result.kind==WorkspaceResult::Ring){
        int vi=(opt&&opt->variantIndex>=0)?opt->variantIndex:result.index;
        if(vi>=0&&vi<ring_library::variantCount&&ring_library::variants[vi].smiles)
            smiles=ring_library::variants[vi].smiles;
    }else if(result.kind==WorkspaceResult::Drug){
        if(result.index>=0&&size_t(result.index)<drug_library::entries().size())
            smiles=drug_library::entries()[size_t(result.index)].smiles;
    }
    if(smiles.empty()){
        try{
            auto source=workspaceSourceForVariant(result,opt);
            if(!source)return false;
            std::ostringstream xml;
            auto err=persistence::writeCdxml(source->doc,xml);
            if(!err.ok()){status=err.message;invalidate(false);return false;}
            workspaceBusy=true;
            std::string output;
            const bool ok=chemservice::runDrawing(h,xml.str(),"text/xml","chemical/x-daylight-smiles","convert",&output);
            workspaceBusy=false;
            if(!ok||output.empty()){
                status=output.empty()?"SMILES 生成失败":output;
                invalidate(false);
                return false;
            }
            smiles=output;
        }catch(const std::exception& e){
            workspaceBusy=false;
            status=e.what();
            invalidate(false);
            return false;
        }
    }
    auto first=smiles.find_first_not_of(" \t\r\n");
    if(first==std::string::npos)return false;
    smiles=smiles.substr(first,smiles.find_last_not_of(" \t\r\n")-first+1);
    const std::wstring wide=W(smiles);
    if(!OpenClipboard(canvas?canvas:h)){status="无法写入剪贴板";invalidate(false);return false;}
    auto err=EmptyClipboard()?studioio::put(CF_UNICODETEXT,wide.c_str(),(wide.size()+1)*sizeof(wchar_t))
                             :Error(ErrorCode::IoError,"无法清空剪贴板");
    const bool closed=CloseClipboard()!=FALSE;
    if(err.ok()&&closed){
        if(workspaceEdit)structure_store::recordSearchQuery(AiWindow::controlText(workspaceEdit));
        status=U(studio_i18n::tr(L"已复制 SMILES"))+" · "+smiles;
        showCopyNotice();
        invalidate(false);
        return true;
    }
    status=err.ok()?"无法完成剪贴板写入":err.message;
    invalidate(false);
    return false;
}

void App::toggleWorkspaceFavorite(){
    if(workspaceHistoryMode||!workspaceList)return;
    int selected=int(SendMessageW(workspaceList,LB_GETCURSEL,0,0));
    if(selected<0||size_t(selected)>=workspaceResults.size())return;
    const auto& result=workspaceResults[size_t(selected)];
    if(result.stableKey.empty())return;
    structure_store::toggleFavorite(result.stableKey);
    layoutWorkspacePreviewControls();
    if(workspacePanel&&IsWindowVisible(workspacePanel))InvalidateRect(workspacePanel,nullptr,FALSE);
}

void App::showWorkspaceResults(){
    if(!workspaceEdit||!IsWindowVisible(workspaceEdit)||!workspacePanel||!workspaceList){
        hideWorkspaceResults();
        return;
    }
    if(!workspaceHistoryMode&&workspaceResults.empty()&&workspaceAllResults.empty()){
        hideWorkspaceResults();
        return;
    }
    const int margin=std::max(8,int(std::lround(10.f*scale)));
    const int reserved=(ai.docked&&IsWindowVisible(ai.hwnd))?(ai.dockWidth(width,scale)+int(std::lround(12.f*scale))):0;
    const int availRight=(reserved>0&&width-reserved-margin>=int(std::lround(280.f*scale)))?(width-reserved-margin):(width-margin);
    const int availWidth=std::max(180,availRight-margin);
    const int twoColMin=int(std::lround(480.f*scale));
    workspaceTwoColumn=!workspaceHistoryMode&&availWidth>=twoColMin;

    const int minSingleW=std::max(int(std::lround(340.f*scale)),int(std::lround(infoRect.Width*scale)));
    const int desiredW=workspaceTwoColumn?int(std::lround(680.f*scale)):minSingleW;
    const int panelW=std::min(availWidth,desiredW);
    const int anchorRight=int(std::lround(infoRect.GetRight()*scale));
    const int panelRight=std::min(availRight,std::max(margin+panelW,anchorRight));
    const int x=std::max(margin,panelRight-panelW);
    const int y=int(std::lround(infoRect.GetBottom()*scale))+int(std::lround(6.f*scale));

    const int footerH=int(std::lround(30.f*scale));
    const int availH=std::max(int(std::lround(132.f*scale)),height-y-int(std::lround(footerHeight()*scale))-margin);
    const int splitX=workspaceTwoColumn?std::max(int(std::lround(240.f*scale)),int(std::lround(panelW*0.475f))):panelW;

    const int listPadX=int(std::lround(6.f*scale));
    const int listPadY=int(std::lround(6.f*scale));
    int topBandH=0;
    if(workspaceHistoryMode){
        topBandH=int(std::lround(34.f*scale));
    }else if(workspaceFilterPills.size()>1){
        // Layout category filter pills across left column
        const bool rtl=studio_i18n::rtl();
        const float paneLeft=rtl&&workspaceTwoColumn?float(panelW-splitX):0.f;
        const float pPad=10.f*scale,pGap=6.f*scale,pH=24.f*scale;
        float cx=paneLeft+pPad,cy=10.f*scale;
        const float maxX=paneLeft+float(splitX)-pPad;
        for(auto& pill:workspaceFilterPills){
            const float pw=std::min(float(splitX)-pPad*2.f,
                std::max(38.f*scale,studio_segmented::measureLabelWidth(pill.label,11.f*scale,pill.key==workspaceActiveFilter)+18.f*scale));
            if(cx>paneLeft+pPad&&cx+pw>maxX+0.5f){
                cx=paneLeft+pPad;
                cy+=pH+5.f*scale;
            }
            pill.rect=RectF(cx,cy,pw,pH);
            cx+=pw+pGap;
        }
        topBandH=int(std::ceil(cy+pH+10.f*scale));
    }

    int naturalListH=listPadY*2;
    if(workspaceHistoryMode&&workspaceResults.empty()){
        naturalListH=int(std::lround(74.f*scale));
    }else{
        for(size_t i=0;i<workspaceResults.size();++i){
            naturalListH+=workspaceRowHeightPx(*this,i);
        }
    }

    const int maxBodyH=std::max(int(std::lround(108.f*scale)),std::min(int(std::lround(448.f*scale)),availH-footerH));
    const int minBodyH=workspaceTwoColumn?std::min(maxBodyH,int(std::lround(372.f*scale)))
                                         :std::min(maxBodyH,topBandH+int(std::lround(72.f*scale)));
    const int bodyH=std::max(minBodyH,std::min(maxBodyH,topBandH+naturalListH));
    const int panelH=bodyH+footerH;

    const bool sizeChanged=(panelW!=workspacePanelW||panelH!=workspacePanelH);
    workspacePanelW=panelW;
    workspacePanelH=panelH;
    workspaceSplitX=splitX;
    workspaceTopBandH=topBandH;

    if(sizeChanged||!IsWindowVisible(workspacePanel)){
        const int corner=std::max(10,int(std::lround(20.f*scale)));
        HRGN region=CreateRoundRectRgn(0,0,panelW+1,panelH+1,corner,corner);
        if(region)SetWindowRgn(workspacePanel,region,TRUE);
    }
    SetWindowPos(workspacePanel,HWND_TOP,x,y,panelW,panelH,SWP_NOACTIVATE|SWP_SHOWWINDOW);

    const bool rtl=studio_i18n::rtl();
    const int listX=(rtl&&workspaceTwoColumn)?(panelW-splitX+listPadX):listPadX;
    const int listW=std::max(60,splitX-listPadX*2);
    const int listY=topBandH+listPadY;
    const int listH=std::max(32,bodyH-topBandH-listPadY*2);

    if(workspaceHistoryMode&&workspaceResults.empty()){
        ShowWindow(workspaceList,SW_HIDE);
    }else{
        SetWindowPos(workspaceList,HWND_TOP,listX,listY,listW,listH,SWP_NOACTIVATE|SWP_SHOWWINDOW);
    }
    layoutWorkspacePreviewControls();
    InvalidateRect(workspacePanel,nullptr,FALSE);
    InvalidateRect(workspaceList,nullptr,FALSE);
    if(h&&infoRect.Width>0){
        RECT r={int(infoRect.X*scale)-2,int(infoRect.Y*scale)-2,
                int(std::ceil(infoRect.GetRight()*scale))+2,int(std::ceil(infoRect.GetBottom()*scale))+2};
        InvalidateRect(h,&r,FALSE);
    }
    if(workspaceEdit&&IsWindowVisible(workspaceEdit))InvalidateRect(workspaceEdit,nullptr,TRUE);
}

bool App::paintWorkspaceRow(const DRAWITEMSTRUCT& item){
    if(item.hwndItem!=workspaceList||item.itemID>=workspaceResults.size())return false;
    const auto& result=workspaceResults[item.itemID];
    const auto p=studio_ui::dialogPalette();
    const Color ink=studio_ui::dialogInk(),muted=studio_ui::dialogMuted();
    const bool selected=(item.itemState&ODS_SELECTED)!=0;
    const bool hovered=!selected&&int(item.itemID)==workspaceHoverIndex;
    const auto& r=item.rcItem;
    const int rowW=std::max(1,int(r.right-r.left));
    const int rowH=std::max(1,int(r.bottom-r.top));

    Bitmap buffer(rowW,rowH,PixelFormat32bppARGB);
    Graphics g(&buffer);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);

    SolidBrush whiteBg(p.panel);
    g.FillRectangle(&whiteBg,0,0,rowW,rowH);

    const bool rtl=studio_i18n::rtl();
    const std::wstring query=workspaceEdit?structure_store::trimWide(AiWindow::controlText(workspaceEdit)):std::wstring();

    float cardTop=2.f*scale;
    if(!result.groupHeader.empty()){
        const float hdrH=22.f*scale;
        const RectF hdrRect(10.f*scale,2.f*scale,std::max(24.f*scale,float(rowW)-20.f*scale),hdrH-2.f*scale);
        workspaceDrawHighlightedText(g,result.groupHeader,query,hdrRect,10.5f*scale,muted,p.accent,false);
        cardTop=hdrH+1.f*scale;
    }

    const float padX=3.f*scale;
    const float padBottom=2.f*scale;
    RectF card(padX,cardTop,float(rowW)-padX*2.f,std::max(24.f*scale,float(rowH)-cardTop-padBottom));
    if(selected){
        workspaceFillRound(g,card,7.f*scale,studio_ui::mix(p.panel,p.accent,0.12));
    }else if(hovered){
        workspaceFillRound(g,card,7.f*scale,studio_ui::mix(p.panel,p.accent,0.055));
    }

    if(selected){
        const float barW=3.f*scale;
        const float barH=std::max(12.f*scale,card.Height-14.f*scale);
        const float barX=rtl?(card.GetRight()-barW-3.f*scale):(card.X+3.f*scale);
        workspaceFillRound(g,RectF(barX,card.Y+(card.Height-barH)*.5f,barW,barH),barW*.5f,p.accent);
    }

    // History row rendering
    if(result.kind==WorkspaceResult::History){
        const float iconCx=rtl?(card.GetRight()-18.f*scale):(card.X+18.f*scale);
        const float iconCy=card.Y+card.Height*0.5f;
        studio_ui_icons::drawClock(g,iconCx,iconCy,5.5f*scale,selected?p.accent:muted,1.3f*scale);
        const std::wstring hint=studio_i18n::tr(L"回车重搜");
        const float hintW=(selected||hovered)?(workspaceMeasureWidth(g,hint,9.5f*scale,false)+12.f*scale):0.f;
        const float textLeft=rtl?(card.X+10.f*scale+hintW):(card.X+34.f*scale);
        const float textRight=rtl?(card.GetRight()-34.f*scale):(card.GetRight()-10.f*scale-hintW);
        studio_ui::label(g,result.title,RectF(textLeft,card.Y,std::max(20.f*scale,textRight-textLeft),card.Height),
                         12.f*scale,selected?p.strong:ink,selected,false,true);
        if(hintW>0.f){
            const float hx=rtl?(card.X+8.f*scale):(card.GetRight()-hintW-6.f*scale);
            studio_ui::label(g,hint,RectF(hx,card.Y,hintW,card.Height),9.5f*scale,selected?p.accent:muted,false,true,true);
        }
        Graphics target(item.hDC);
        target.SetPageUnit(UnitPixel);
        target.DrawImage(&buffer,int(r.left),int(r.top),rowW,rowH);
        return true;
    }

    // Left mini structure thumbnail or tool icon
    const float thumbW=28.f*scale;
    const float thumbH=std::min(card.Height-8.f*scale,26.f*scale);
    const float thumbX=rtl?(card.GetRight()-10.f*scale-thumbW):(card.X+10.f*scale);
    const float thumbY=card.Y+(card.Height-thumbH)*0.5f;
    RectF thumbRect(thumbX,thumbY,thumbW,thumbH);
    if(workspaceHasStructure(result.kind)){
        std::string tkey=workspaceThumbCacheKey(result);
        if(tkey.empty()&&result.kind==WorkspaceResult::Resolved&&result.source)
            tkey="res:inline:"+std::to_string(uintptr_t(result.source.get()));
        std::shared_ptr<TemplateThumbnail> mini;
        if(!tkey.empty()){
            auto it=workspaceMiniThumbs.find(tkey);
            if(it!=workspaceMiniThumbs.end()){
                mini=it->second;
            }else if(!workspaceMiniThumbFailed.count(tkey)){
                try{
                    if(auto src=workspaceSource(result,&s.doc)){
                        if(workspaceMiniThumbs.size()>96)workspaceMiniThumbs.clear();
                        auto miniCopy=std::make_shared<Session>();
                        miniCopy->doc=src->doc;
                        mini=std::make_shared<TemplateThumbnail>(miniCopy);
                        mini->maxBondPixels=8.5*double(scale);
                        workspaceMiniThumbs[tkey]=mini;
                    }else workspaceMiniThumbFailed.insert(tkey);
                }catch(...){workspaceMiniThumbFailed.insert(tkey);}
            }
        }
        if(mini)mini->paint(g,thumbRect);
    }else if(result.kind==WorkspaceResult::Command&&!result.iconName.empty()){
        const float side=17.f*scale;
        icon(g,result.iconName,RectF(thumbRect.X+(thumbRect.Width-side)*0.5f,thumbRect.Y+(thumbRect.Height-side)*0.5f,side,side),
             selected?p.accent:muted);
    }else if(result.kind==WorkspaceResult::Settings){
        Pen gear(selected?p.accent:muted,1.4f*scale);
        const float cx=thumbRect.X+thumbRect.Width*0.5f,cy=thumbRect.Y+thumbRect.Height*0.5f;
        g.DrawEllipse(&gear,cx-5.5f*scale,cy-5.5f*scale,11.f*scale,11.f*scale);
        g.DrawEllipse(&gear,cx-2.2f*scale,cy-2.2f*scale,4.4f*scale,4.4f*scale);
    }else{
        studio_ui_icons::drawMagnifier(g,thumbRect.X+thumbRect.Width*0.44f,thumbRect.Y+thumbRect.Height*0.44f,
                                       4.8f*scale,selected?p.accent:muted,1.4f*scale);
    }

    // Right source badge pill
    const std::wstring badgeText=workspaceBadgeText(result);
    const float badgeFont=9.5f*scale;
    const float badgeMaxW=std::max(44.f*scale,card.Width*.30f);
    const float badgeTextW=workspaceMeasureWidth(g,badgeText,badgeFont,false);
    const float badgeW=std::min(badgeMaxW,std::max(34.f*scale,badgeTextW+14.f*scale));
    const float badgeH=std::min(card.Height-8.f*scale,20.f*scale);
    const float badgeX=rtl?(card.X+8.f*scale):(card.GetRight()-badgeW-8.f*scale);
    const float badgeY=card.Y+(card.Height-badgeH)*.5f;
    const Color pillFill=selected?studio_ui::mix(p.panel,p.accent,0.18):p.soft;
    const Color pillInk=selected?p.strong:muted;
    workspaceFillRound(g,RectF(badgeX,badgeY,badgeW,badgeH),badgeH*.5f,pillFill);
    studio_ui::label(g,badgeText,RectF(badgeX+4.f*scale,badgeY,badgeW-8.f*scale,badgeH),badgeFont,pillInk,false,true,true);

    const float textLeft=rtl?(badgeX+badgeW+8.f*scale):(thumbRect.GetRight()+8.f*scale);
    const float textRight=rtl?(thumbRect.X-8.f*scale):(badgeX-8.f*scale);
    const float textW=std::max(24.f*scale,textRight-textLeft);
    const std::wstring rowTitle=!result.displayTitle.empty()?result.displayTitle:result.title;
    const bool showSub=!result.multiVariant&&!result.subtitle.empty()&&result.subtitle!=rowTitle;
    if(showSub){
        const float titleH=card.Height*.54f;
        const float subH=card.Height*.40f;
        workspaceDrawHighlightedText(g,rowTitle,query,RectF(textLeft,card.Y+2.f*scale,textW,titleH),
                                     12.f*scale,selected?p.strong:ink,p.accent,selected);
        studio_ui::label(g,result.subtitle,RectF(textLeft,card.Y+titleH,textW,subH),
                         9.5f*scale,selected?studio_ui::mix(p.strong,muted,0.45):muted,false,false,true);
    }else{
        workspaceDrawHighlightedText(g,rowTitle,query,RectF(textLeft,card.Y,textW,card.Height),
                                     12.f*scale,selected?p.strong:ink,p.accent,selected);
    }

    Graphics target(item.hDC);
    target.SetPageUnit(UnitPixel);
    target.DrawImage(&buffer,int(r.left),int(r.top),rowW,rowH);
    return true;
}

void App::paintWorkspacePanel(Graphics& g,int panelW,int panelH){
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
    const auto p=studio_ui::dialogPalette();
    const Color ink=studio_ui::dialogInk(),muted=studio_ui::dialogMuted();
    const bool rtl=studio_i18n::rtl();
    const float w=float(panelW),hh=float(panelH);
    const float footerH=float(int(std::lround(30.f*scale)));
    const float bodyH=std::max(1.f,hh-footerH);
    const Color detailBg=studio_ui::mix(p.panel,p.frame,0.55);
    const Color footerBg=studio_ui::mix(p.panel,p.frame,0.82);
    const Color hairline=studio_ui::mix(p.panel,p.border,0.78);

    SolidBrush whiteBrush(p.panel);
    g.FillRectangle(&whiteBrush,0.f,0.f,w,bodyH);

    if(workspaceTwoColumn){
        const float split=rtl?float(panelW-workspaceSplitX):float(workspaceSplitX);
        SolidBrush detailBrush(detailBg);
        if(rtl)g.FillRectangle(&detailBrush,0.f,0.f,split,bodyH);
        else g.FillRectangle(&detailBrush,split,0.f,w-split,bodyH);
        Pen divider(hairline,1.f);
        g.DrawLine(&divider,split,0.f,split,bodyH);
    }

    // Left top band: History header OR Category filter pills
    workspaceClearHistoryRect=RectF();
    if(workspaceHistoryMode){
        const float hdrH=float(workspaceTopBandH);
        const std::wstring hdrTitle=studio_i18n::tr(L"近期搜索");
        studio_ui::label(g,hdrTitle,RectF(14.f*scale,0.f,w-110.f*scale,hdrH),11.5f*scale,muted,true,false,true);
        if(!workspaceResults.empty()){
            const std::wstring clrText=studio_i18n::tr(L"清空历史");
            const float cw=workspaceMeasureWidth(g,clrText,10.5f*scale,false)+14.f*scale;
            const float cx=rtl?(10.f*scale):(w-10.f*scale-cw);
            workspaceClearHistoryRect=RectF(cx,5.f*scale,cw,hdrH-10.f*scale);
            if(workspaceHoverButton==4)
                workspaceFillRound(g,workspaceClearHistoryRect,5.f*scale,p.hover);
            studio_ui::label(g,clrText,workspaceClearHistoryRect,10.5f*scale,
                             workspaceHoverButton==4?p.accent:muted,false,true,true);
        }
        Pen sep(hairline,1.f);
        g.DrawLine(&sep,0.f,hdrH-0.5f,w,hdrH-0.5f);
        if(workspaceResults.empty()){
            studio_ui::label(g,studio_i18n::tr(L"暂无近期搜索"),
                             RectF(16.f*scale,hdrH+14.f*scale,w-32.f*scale,22.f*scale),
                             12.5f*scale,ink,false,true,true);
            studio_ui::label(g,studio_i18n::tr(L"输入名称、分子式、SMILES、CAS 号或工具命令"),
                             RectF(16.f*scale,hdrH+38.f*scale,w-32.f*scale,20.f*scale),
                             10.5f*scale,muted,false,true,true);
        }
    }else if(workspaceFilterPills.size()>1){
        const float leftW=float(workspaceSplitX);
        const float leftX=rtl&&workspaceTwoColumn?float(panelW-workspaceSplitX):0.f;
        for(size_t i=0;i<workspaceFilterPills.size();++i){
            const auto& pill=workspaceFilterPills[i];
            const bool active=(pill.key==workspaceActiveFilter);
            const bool hot=(!active&&int(i)==workspaceHoverFilter);
            const Color fill=active?p.accent:(hot?studio_ui::mix(p.panel,p.accent,0.12):p.soft);
            const Color fg=active?Color::White:(hot?p.strong:ink);
            workspaceFillRound(g,pill.rect,pill.rect.Height*0.5f,fill);
            studio_ui::label(g,pill.label,pill.rect,11.f*scale,fg,active,true,true);
        }
        Pen sep(hairline,1.f);
        g.DrawLine(&sep,leftX,float(workspaceTopBandH)-0.5f,leftX+leftW,float(workspaceTopBandH)-0.5f);
    }

    SolidBrush footerBrush(footerBg);
    g.FillRectangle(&footerBrush,0.f,bodyH,w,footerH);
    Pen footerLine(hairline,1.f);
    g.DrawLine(&footerLine,0.f,bodyH,w,bodyH);

    // Right preview pane (2-column mode)
    layoutWorkspacePreviewControls();
    if(workspaceTwoColumn&&!workspaceHistoryMode&&workspaceList&&!workspaceResults.empty()){
        int selected=int(SendMessageW(workspaceList,LB_GETCURSEL,0,0));
        if(selected<0||size_t(selected)>=workspaceResults.size())selected=0;
        const auto& result=workspaceResults[size_t(selected)];
        const float paneX=rtl?0.f:float(workspaceSplitX);
        const float paneW=float(panelW-workspaceSplitX);
        const float pad=15.f*scale;
        RectF area(paneX+pad,pad,std::max(40.f*scale,paneW-pad*2.f),std::max(60.f*scale,bodyH-pad*2.f));

        if(workspaceHasStructure(result.kind)){
            const float bottomLimit=workspaceVariantTrackRect.Height>0.f
                ?(workspaceVariantTrackRect.Y-10.f*scale)
                :(workspaceActionRect.Y-10.f*scale);

            // Real available metadata pairs (2-column compact layout, no fabricated fields)
            std::vector<std::pair<std::wstring,std::wstring>> metaPairs;
            const std::string rawFormula=workspacePreviewFormula.valid?workspacePreviewFormula.plain:U(result.formulaHint);
            if(!rawFormula.empty())metaPairs.emplace_back(studio_i18n::tr(L"分子式"),W(displayFormula(rawFormula)));
            if(workspacePreviewFormula.valid&&workspacePreviewFormula.averageMass>0.){
                wchar_t mbuf[48]={};swprintf(mbuf,48,L"%.2f",workspacePreviewFormula.averageMass);
                metaPairs.emplace_back(studio_i18n::tr(L"分子量"),mbuf);
            }
            if(!result.sourceLabel.empty()&&result.sourceLabel!=workspaceBadgeText(result))
                metaPairs.emplace_back(studio_i18n::tr(L"分类"),result.sourceLabel);
            if(!workspaceBadgeText(result).empty())
                metaPairs.emplace_back(studio_i18n::tr(L"来源"),workspaceBadgeText(result));
            if(metaPairs.size()<4&&workspacePreviewAtoms>0)
                metaPairs.emplace_back(studio_i18n::tr(L"原子 / 键"),std::to_wstring(workspacePreviewAtoms)+L" / "+std::to_wstring(workspacePreviewBonds));
            if(metaPairs.size()>4)metaPairs.resize(4);

            const int metaRows=int((metaPairs.size()+1)/2);
            const float metaBlockH=float(metaRows)*20.f*scale;
            const float titleH=24.f*scale;
            const float textSectionH=titleH+(metaRows>0?(6.f*scale+metaBlockH):0.f);
            const float availForCard=bottomLimit-area.Y-textSectionH-10.f*scale;
            const float cardH=std::max(92.f*scale,availForCard);

            RectF previewCard(area.X,area.Y,area.Width,cardH);
            workspaceFillRound(g,previewCard,10.f*scale,Color::White);
            workspaceStrokeRound(g,previewCard,10.f*scale,studio_ui::mix(p.panel,p.border,0.88),1.f);

            const float inset=10.f*scale;
            RectF inner(previewCard.X+inset,previewCard.Y+inset,
                        std::max(16.f,previewCard.Width-inset*2.f),
                        std::max(16.f,previewCard.Height-inset*2.f));
            if(workspaceThumbnail){
                workspaceThumbnail->paint(g,inner);
            }else{
                studio_ui::label(g,studio_i18n::tr(L"模板无法读取"),inner,11.f*scale,muted,false,true,true);
            }

            float curY=previewCard.GetBottom()+10.f*scale;
            std::wstring fullHeading=result.title;
            if(workspacePreviewVariants.size()>1&&workspacePreviewVariantSel>=0&&
               size_t(workspacePreviewVariantSel)<workspacePreviewVariants.size()){
                std::wstring base=result.title;
                auto dotPos=base.find(L" · ");
                if(dotPos!=std::wstring::npos)base=base.substr(0,dotPos);
                fullHeading=base+L" · "+workspacePreviewVariants[size_t(workspacePreviewVariantSel)].label;
            }
            studio_ui::label(g,fullHeading,RectF(area.X,curY,area.Width,titleH),14.f*scale,ink,true,false,true);
            curY+=titleH+6.f*scale;

            if(metaRows>0&&curY+16.f*scale<=bottomLimit+2.f*scale){
                const float colGap=12.f*scale;
                const float colW=(area.Width-colGap)*0.5f;
                for(size_t i=0;i<metaPairs.size();++i){
                    const int row=int(i/2),col=int(i%2);
                    const float ry=curY+float(row)*20.f*scale;
                    if(ry+16.f*scale>bottomLimit+2.f*scale)break;
                    const float cx=area.X+float(col)*(colW+colGap);
                    const float lblW=std::min(colW*0.44f,workspaceMeasureWidth(g,metaPairs[i].first,10.5f*scale,false)+6.f*scale);
                    studio_ui::label(g,metaPairs[i].first,RectF(cx,ry,lblW,18.f*scale),10.5f*scale,muted,false,false,true);
                    StringFormat valFmt;
                    valFmt.SetFormatFlags(StringFormatFlagsNoWrap|(rtl?StringFormatFlagsDirectionRightToLeft:0));
                    valFmt.SetLineAlignment(StringAlignmentCenter);
                    valFmt.SetAlignment(rtl?StringAlignmentNear:StringAlignmentFar);
                    valFmt.SetTrimming(StringTrimmingEllipsisCharacter);
                    SolidBrush vb(ink);
                    g.DrawString(metaPairs[i].second.c_str(),int(metaPairs[i].second.size()),
                                 studio_ui::cachedFont(10.5f*scale,false),
                                 RectF(cx+lblW+2.f*scale,ry,std::max(10.f*scale,colW-lblW-2.f*scale),18.f*scale),&valFmt,&vb);
                }
            }

            // Segmented variant control
            if(workspacePreviewVariants.size()>1&&!workspaceVariantRects.empty()){
                std::vector<std::wstring> labels;
                labels.reserve(workspacePreviewVariants.size());
                for(const auto& opt:workspacePreviewVariants)labels.push_back(opt.label);
                studio_segmented::paint(g,{workspaceVariantTrackRect,workspaceVariantRects},labels,
                                        workspacePreviewVariantSel,workspaceHoverVariant,scale,
                                        p.accent,p.strong,ink,muted,p.border);
            }

            // Primary Insert button
            const Color btnFill=(workspacePressedButton==1)?p.strong
                :(workspaceHoverButton==1)?studio_ui::mix(p.accent,p.strong,0.45):p.accent;
            workspaceFillRound(g,workspaceActionRect,7.f*scale,btnFill);
            studio_ui::label(g,workspaceActionText(result)+L" ↵",workspaceActionRect,11.5f*scale,Color::White,true,true,true);

            // Secondary Copy SMILES button
            if(workspaceCopySmilesRect.Width>0.f){
                const Color smFill=(workspacePressedButton==2)?studio_ui::mix(p.panel,p.accent,0.14)
                    :(workspaceHoverButton==2)?p.hover:p.panel;
                const Color smBorder=(workspaceHoverButton==2||workspacePressedButton==2)?p.accent:p.border;
                workspaceFillRound(g,workspaceCopySmilesRect,7.f*scale,smFill);
                workspaceStrokeRound(g,workspaceCopySmilesRect,7.f*scale,smBorder,1.f);
                studio_ui::label(g,studio_i18n::tr(L"复制 SMILES"),workspaceCopySmilesRect,11.f*scale,ink,false,true,true);
            }

            // Star Favorite toggle button
            if(workspaceFavoriteRect.Width>0.f&&!result.stableKey.empty()){
                const bool isFav=structure_store::isFavorite(result.stableKey);
                const Color favFill=(workspacePressedButton==3)?Color(255,254,243,199)
                    :isFav?Color(255,255,250,235)
                    :(workspaceHoverButton==3)?p.hover:p.panel;
                const Color favBorder=isFav?Color(255,217,169,56)
                    :(workspaceHoverButton==3?p.accent:p.border);
                workspaceFillRound(g,workspaceFavoriteRect,7.f*scale,favFill);
                workspaceStrokeRound(g,workspaceFavoriteRect,7.f*scale,favBorder,1.f);
                const std::wstring favText=studio_i18n::tr(isFav?L"已收藏":L"收藏");
                const float starR=5.8f*scale;
                const float textW=workspaceMeasureWidth(g,favText,11.f*scale,isFav);
                const float totalW=starR*2.f+5.f*scale+textW;
                const float startX=workspaceFavoriteRect.X+std::max(6.f*scale,(workspaceFavoriteRect.Width-totalW)*0.5f);
                const float cy=workspaceFavoriteRect.Y+workspaceFavoriteRect.Height*0.5f;
                studio_ui_icons::drawStar(g,startX+starR,cy,starR,isFav,
                    Color(255,245,180,12),isFav?Color(255,202,138,4):(workspaceHoverButton==3?p.accent:muted),1.25f*scale);
                studio_ui::label(g,favText,RectF(startX+starR*2.f+5.f*scale,workspaceFavoriteRect.Y,
                                 std::max(16.f*scale,workspaceFavoriteRect.GetRight()-(startX+starR*2.f+5.f*scale)-4.f*scale),
                                 workspaceFavoriteRect.Height),
                                 11.f*scale,isFav?Color(255,146,92,10):ink,isFav,false,true);
            }
        }else{
            // Lightweight state for non-molecule results (tools, settings, SMILES/CAS/name lookup).
            const float tileSize=42.f*scale;
            const float tileX=rtl?(area.GetRight()-tileSize):area.X;
            RectF tile(tileX,area.Y+4.f*scale,tileSize,tileSize);
            workspaceFillRound(g,tile,10.f*scale,studio_ui::mix(p.panel,p.accent,0.11));
            workspaceStrokeRound(g,tile,10.f*scale,studio_ui::mix(p.panel,p.accent,0.22),1.f);
            if(result.kind==WorkspaceResult::Command&&!result.iconName.empty()){
                const float gSide=22.f*scale;
                icon(g,result.iconName,RectF(tile.X+(tile.Width-gSide)*.5f,tile.Y+(tile.Height-gSide)*.5f,gSide,gSide),p.accent);
            }else if(result.kind==WorkspaceResult::Settings){
                Pen gear(p.accent,1.6f*scale);
                const float cx=tile.X+tile.Width*.5f,cy=tile.Y+tile.Height*.5f;
                const float outer=8.f*scale,innerR=3.5f*scale;
                g.DrawEllipse(&gear,cx-outer,cy-outer,outer*2.f,outer*2.f);
                g.DrawEllipse(&gear,cx-innerR,cy-innerR,innerR*2.f,innerR*2.f);
            }else{
                studio_ui_icons::drawMagnifier(g,tile.X+tile.Width*.45f,tile.Y+tile.Height*.45f,6.5f*scale,p.accent,1.6f*scale);
            }

            const std::wstring badgeText=workspaceBadgeText(result);
            const float badgeFont=9.5f*scale;
            const float badgeW=std::min(area.Width-tileSize-12.f*scale,
                                        std::max(38.f*scale,workspaceMeasureWidth(g,badgeText,badgeFont,false)+16.f*scale));
            const float badgeH=20.f*scale;
            const float badgeX=rtl?(tile.X-10.f*scale-badgeW):(tile.GetRight()+10.f*scale);
            const float badgeY=tile.Y+(tile.Height-badgeH)*.5f;
            workspaceFillRound(g,RectF(badgeX,badgeY,badgeW,badgeH),badgeH*.5f,studio_ui::mix(Color::White,p.accent,0.14));
            studio_ui::label(g,badgeText,RectF(badgeX+4.f*scale,badgeY,badgeW-8.f*scale,badgeH),badgeFont,p.strong,false,true,true);

            float curY=tile.GetBottom()+16.f*scale;
            studio_ui::label(g,result.title,RectF(area.X,curY,area.Width,24.f*scale),
                             15.f*scale,ink,true,false,true);
            curY+=28.f*scale;

            if(result.kind==WorkspaceResult::Smiles||result.kind==WorkspaceResult::Name){
                RectF queryBox(area.X,curY,area.Width,34.f*scale);
                workspaceFillRound(g,queryBox,7.f*scale,p.panel);
                workspaceStrokeRound(g,queryBox,7.f*scale,hairline,1.f);
                studio_ui::label(g,result.detail,RectF(queryBox.X+10.f*scale,queryBox.Y,queryBox.Width-20.f*scale,queryBox.Height),
                                 12.f*scale,p.strong,true,false,true);
                curY=queryBox.GetBottom()+10.f*scale;
                studio_ui::label(g,studio_i18n::tr(casPreview?L"正在解析…":casFailed?L"未取得预览，按 Enter 重试":L"按 Enter 或点击下方按钮解析为结构"),
                                 RectF(area.X,curY,area.Width,22.f*scale),10.5f*scale,muted,false,false,true);
            }else if(result.kind==WorkspaceResult::Command){
                if(!result.sourceLabel.empty()){
                    studio_ui::label(g,result.sourceLabel,RectF(area.X,curY,area.Width,20.f*scale),
                                     11.f*scale,muted,false,false,true);
                    curY+=22.f*scale;
                }
                if(!result.subtitle.empty()&&result.subtitle!=result.sourceLabel){
                    const std::wstring keyLine=studio_i18n::tr(L"快捷键：")+result.subtitle;
                    RectF keyBox(area.X,curY,area.Width,28.f*scale);
                    workspaceFillRound(g,keyBox,6.f*scale,p.panel);
                    workspaceStrokeRound(g,keyBox,6.f*scale,hairline,1.f);
                    studio_ui::label(g,keyLine,RectF(keyBox.X+10.f*scale,keyBox.Y,keyBox.Width-20.f*scale,keyBox.Height),
                                     11.f*scale,ink,false,false,true);
                }
            }else if(result.kind==WorkspaceResult::Settings){
                studio_ui::label(g,result.detail,RectF(area.X,curY,area.Width,20.f*scale),
                                 11.f*scale,muted,false,false,true);
            }

            const Color btnFill=(workspacePressedButton==1)?p.strong
                :(workspaceHoverButton==1)?studio_ui::mix(p.accent,p.strong,0.45):p.accent;
            workspaceFillRound(g,workspaceActionRect,7.f*scale,btnFill);
            studio_ui::label(g,(casPreview?studio_i18n::tr(L"正在解析…"):workspaceActionText(result)+L" ↵"),workspaceActionRect,12.f*scale,Color::White,true,true,true);
        }
    }

    // Footer: actual keyboard hints on left, real result count on right
    const float fPad=12.f*scale;
    const std::wstring countStr=workspaceCountText(workspaceResults.size(),workspaceHistoryMode);
    const float countW=std::min(w*0.36f,workspaceMeasureWidth(g,countStr,9.8f*scale,false)+12.f*scale);
    const float countX=rtl?fPad:(w-fPad-countW);
    StringFormat countFmt;
    countFmt.SetFormatFlags(StringFormatFlagsNoWrap|(rtl?StringFormatFlagsDirectionRightToLeft:0));
    countFmt.SetLineAlignment(StringAlignmentCenter);
    countFmt.SetAlignment(rtl?StringAlignmentNear:StringAlignmentFar);
    SolidBrush countBrush(muted);
    g.DrawString(countStr.c_str(),int(countStr.size()),studio_ui::cachedFont(9.8f*scale,false),
                 RectF(countX,bodyH,countW,footerH),&countFmt,&countBrush);

    if(panelW>=int(std::lround(310.f*scale))){
        std::vector<std::pair<std::wstring,std::wstring>> hints;
        if(workspaceHistoryMode){
            if(!workspaceResults.empty()){
                hints.emplace_back(L"↑↓",studio_i18n::tr(L"选择"));
                hints.emplace_back(L"↵",studio_i18n::tr(L"重搜"));
            }
            hints.emplace_back(L"Esc",studio_i18n::tr(L"关闭"));
        }else{
            hints.emplace_back(L"↑↓",studio_i18n::tr(L"选择"));
            hints.emplace_back(L"↵",studio_i18n::tr(L"插入"));
            if(workspacePreviewVariants.size()>1)hints.emplace_back(L"Tab",studio_i18n::tr(L"切换构型"));
            else if(workspaceFilterPills.size()>1)hints.emplace_back(L"Tab",studio_i18n::tr(L"切换分类"));
            hints.emplace_back(L"Esc",studio_i18n::tr(L"关闭"));
        }
        float hx=fPad;
        const float maxHx=w-countW-fPad*2.f-6.f*scale;
        const float chipH=18.f*scale;
        const float chipY=bodyH+(footerH-chipH)*0.5f;
        for(const auto& hItem:hints){
            const float kw=std::max(20.f*scale,workspaceMeasureWidth(g,hItem.first,9.f*scale,false)+10.f*scale);
            const float lw=workspaceMeasureWidth(g,hItem.second,9.5f*scale,false)+4.f*scale;
            if(hx+kw+lw>maxHx)break;
            RectF chip(hx,chipY,kw,chipH);
            workspaceFillRound(g,chip,4.f*scale,p.panel);
            workspaceStrokeRound(g,chip,4.f*scale,hairline,1.f);
            studio_ui::label(g,hItem.first,chip,9.f*scale,ink,false,true,true);
            hx+=kw+4.f*scale;
            studio_ui::label(g,hItem.second,RectF(hx,bodyH,lw+2.f*scale,footerH),9.5f*scale,muted,false,false,true);
            hx+=lw+10.f*scale;
        }
    }

    workspaceStrokeRound(g,RectF(.5f,.5f,w-1.f,hh-1.f),10.f*scale,p.border,1.f);
}

void App::applyWorkspaceFilter(const std::string& filter){
    workspaceActiveFilter=filter;
    workspaceResults.clear();
    workspaceHoverIndex=-1;
    workspaceHoverButton=0;
    workspacePressedButton=0;
    if(workspaceList)workspaceListPressState()[workspaceList]=-1;
    for(const auto& item:workspaceAllResults){
        if(filter.empty()||(filter=="conformer"?item.multiVariant:(item.filterGroup==filter))){
            workspaceResults.push_back(item);
        }
    }
    // Assign group header ONLY on the first row of each consecutive group
    std::wstring lastGroup;
    for(auto& item:workspaceResults){
        if(item.groupHeader==lastGroup)item.groupHeader.clear();
        else lastGroup=item.groupHeader;
    }
    SendMessageW(workspaceList,LB_RESETCONTENT,0,0);
    for(const auto& candidate:workspaceResults){
        auto caption=candidate.title+L"  ·  "+workspaceBadgeText(candidate);
        SendMessageW(workspaceList,LB_ADDSTRING,0,(LPARAM)caption.c_str());
    }
    if(!workspaceResults.empty()){
        SendMessageW(workspaceList,LB_SETCURSEL,0,0);
    }
    previewWorkspaceResult();
    showWorkspaceResults();
}

void App::updateWorkspaceResults(bool force){
    if(workspaceBusy||workspaceComposing)return;
    if(!force&&GetFocus()!=workspaceEdit&&(!workspacePanel||!IsWindowVisible(workspacePanel)))return;
    const std::wstring text=AiWindow::controlText(workspaceEdit);
    const std::wstring trimmed=structure_store::trimWide(text);
    syncWorkspaceSearch(false);
    workspaceHoverIndex=-1;
    workspaceHoverFilter=-1;
    workspaceHoverVariant=-1;
    workspaceHoverButton=0;
    workspacePressedButton=0;
    workspaceActionHover=false;
    workspaceActionPressed=false;
    if(workspaceList)workspaceListPressState()[workspaceList]=-1;

    if(trimmed.empty()){
        workspaceHistoryMode=true;
        workspaceActiveFilter.clear();
        workspaceAllResults.clear();
        workspaceFilterPills.clear();
        workspaceResults.clear();
        for(const auto& q:structure_store::searchHistory()){
            workspaceResults.emplace_back(WorkspaceResult::History,q,L"",0,0);
            workspaceResults.back().displayTitle=q;
        }
        SendMessageW(workspaceList,LB_RESETCONTENT,0,0);
        for(const auto& item:workspaceResults)
            SendMessageW(workspaceList,LB_ADDSTRING,0,(LPARAM)item.title.c_str());
        if(!workspaceResults.empty())SendMessageW(workspaceList,LB_SETCURSEL,0,0);
        previewWorkspaceResult();
        showWorkspaceResults();
        return;
    }

    workspaceHistoryMode=false;
    if(trimmed!=casQuery)stopCasPreview();
    workspaceAllResults=searchWorkspace(trimmed);
    if(workspaceAllResults.empty()){
        workspaceResults.clear();
        workspaceFilterPills.clear();
        hideWorkspaceResults();
        return;
    }

    // Build dynamic real category filter pills
    workspaceFilterPills.clear();
    workspaceFilterPills.push_back({"",studio_i18n::tr(L"全部"),RectF()});
    bool hasMulti=false,hasSingle=false;
    std::set<std::string> presentGroups;
    for(const auto& item:workspaceAllResults){
        if(item.multiVariant)hasMulti=true;
        else hasSingle=true;
        if(!item.filterGroup.empty())presentGroups.insert(item.filterGroup);
    }
    if(hasMulti&&hasSingle)workspaceFilterPills.push_back({"conformer",studio_i18n::tr(L"构象"),RectF()});
    const std::pair<const char*,const wchar_t*> orderedBuckets[]={
        {"group",L"基团缩写"},{"bio",L"生物分子"},{"drug",L"药物分子"},{"ring",L"环模板"},{"reagent",L"试剂"},{"custom",L"我的模板"},{"tool",L"工具"}
    };
    for(const auto& b:orderedBuckets){
        if(presentGroups.count(b.first))
            workspaceFilterPills.push_back({b.first,studio_i18n::tr(b.second),RectF()});
    }
    // Preserve active filter only if it still exists
    bool keepFilter=false;
    for(const auto& pill:workspaceFilterPills)if(pill.key==workspaceActiveFilter){keepFilter=true;break;}
    if(!keepFilter)workspaceActiveFilter.clear();

    applyWorkspaceFilter(workspaceActiveFilter);
    if(isCasText(U(trimmed))&&!casPreview&&!workspaceResults.empty()&&workspaceResults.front().kind==WorkspaceResult::Name){
        int weight=1,sum=0;
        for(int i=int(trimmed.size())-2;i>=0;--i)if(trimmed[i]!=L'-')sum+=(trimmed[i]-L'0')*weight++;
        if(sum%10==trimmed.back()-L'0'){
            casFailed=false;casQuery=trimmed;
            casPreview=PendingChemistry::start(U(trimmed),"chemical/x-name","text/xml","ui-workspace-search");
            SetTimer(h,0x4CA5,40,nullptr);
            InvalidateRect(workspacePanel,nullptr,FALSE);
        }
    }
}

void App::pollCasPreview(){
    if(!casPreview||!workspaceEdit||!workspacePanel||!IsWindowVisible(workspacePanel)||
       structure_store::trimWide(AiWindow::controlText(workspaceEdit))!=casQuery||
       workspaceResults.empty()||workspaceResults.front().kind!=WorkspaceResult::Name||
       !s.selected.empty()){stopCasPreview();return;}
    if(!casPreview->done.load())return;
    KillTimer(h,0x4CA5);
    auto job=casPreview;casPreview.reset();
    auto source=std::make_shared<Session>();
    const bool candidate=job->ok&&takeCasCandidate(job->output);
    if(!job->ok||!persistence::readCdxml(job->output,source->doc).ok()){
        casFailed=true;InvalidateRect(workspacePanel,nullptr,FALSE);return;
    }
    fitInsertedStructure(*source,s.doc);
    auto result=workspaceResults.front();
    result.kind=WorkspaceResult::Resolved;result.source=source;
    result.title=result.displayTitle=casQuery;result.subtitle.clear();
    result.casCandidate=candidate;
    if(candidate)result.subtitle=studio_i18n::tr(L"扩展库 · 请核对结构");
    result.detail=result.badge=result.sourceLabel=studio_i18n::tr(L"放置结构");
    workspaceAllResults={result};
    applyWorkspaceFilter(workspaceActiveFilter);
}

void App::activateWorkspaceResult(){
    if(workspaceBusy||!workspaceList)return;
    const int index=int(SendMessageW(workspaceList,LB_GETCURSEL,0,0));
    if(index<0||size_t(index)>=workspaceResults.size())return;
    auto result=workspaceResults[size_t(index)];
    if(casPreview&&result.kind==WorkspaceResult::Name){pollCasPreview();return;}

    if(result.kind==WorkspaceResult::History){
        if(workspaceEdit){
            SetFocus(workspaceEdit);
            workspaceBusy=true;
            SetWindowTextW(workspaceEdit,result.title.c_str());
            const int len=int(result.title.size());
            SendMessageW(workspaceEdit,EM_SETSEL,len,len);
            workspaceBusy=false;
            updateWorkspaceResults(true);
        }
        return;
    }

    // Save only actually executed search queries
    if(workspaceEdit)structure_store::recordSearchQuery(AiWindow::controlText(workspaceEdit));

    const WorkspaceVariantOption activeOpt=(workspacePreviewVariantSel>=0&&size_t(workspacePreviewVariantSel)<workspacePreviewVariants.size())
        ?workspacePreviewVariants[size_t(workspacePreviewVariantSel)]:WorkspaceVariantOption();
    const bool hasActiveOpt=(workspacePreviewVariantSel>=0&&size_t(workspacePreviewVariantSel)<workspacePreviewVariants.size());

    hideWorkspaceResults();
    if(result.kind==WorkspaceResult::Name||result.kind==WorkspaceResult::Smiles){
        workspaceBusy=true;
        auto document=s.doc.id();
        std::string output;
        const char* mime=result.kind==WorkspaceResult::Smiles
            ?(workspaceLooksLikeInchi(result.detail)?"chemical/x-inchi":"chemical/x-daylight-smiles")
            :"chemical/x-name";
        const bool ok=chemservice::runDrawing(h,U(result.detail),mime,"text/xml","ui-workspace-search",&output);
        workspaceBusy=false;
        if(s.doc.id()!=document||!s.selected.empty())return;
        auto source=std::make_shared<Session>();
        result.casCandidate=ok&&takeCasCandidate(output);
        auto error=ok?persistence::readCdxml(output,source->doc):Error(ErrorCode::InvalidArgument,output);
        if(!error.ok()){status=error.message;invalidate(false);SetFocus(workspaceEdit);return;}
        fitInsertedStructure(*source,s.doc);
        result.kind=WorkspaceResult::Resolved;result.source=source;
        result.title=result.detail;result.displayTitle=result.detail;
        result.detail=studio_i18n::tr(L"放置结构");
        result.badge=result.detail;result.sourceLabel=result.detail;
        result.subtitle.clear();result.formulaHint.clear();result.stableKey.clear();
        if(result.casCandidate)result.subtitle=studio_i18n::tr(L"扩展库 · 请核对结构");
        result.groupHeader.clear();result.multiVariant=false;
        workspaceHistoryMode=false;
        workspaceFilterPills.clear();
        workspaceAllResults={result};
        workspaceResults={result};
        workspaceBusy=true;SetFocus(workspaceEdit);workspaceBusy=false;
        SendMessageW(workspaceList,LB_RESETCONTENT,0,0);
        auto row=result.title+L"  ·  "+result.detail;
        SendMessageW(workspaceList,LB_ADDSTRING,0,(LPARAM)row.c_str());
        SendMessageW(workspaceList,LB_SETCURSEL,0,0);
        previewWorkspaceResult();showWorkspaceResults();
        return;
    }
    SetFocus(canvas);
    workspaceBusy=true;
    SetWindowTextW(workspaceEdit,L"");
    workspaceBusy=false;
    syncWorkspaceSearch(true);
    if(result.kind==WorkspaceResult::Command){execute(Button("",U(result.title),"",result.command,result.index));return;}
    if(result.kind==WorkspaceResult::Settings){showSettings(result.index);return;}
    try{
        if(textEditor.active&&!finishText(true))return;
        if(bioPlacing)cancelBioPlacement();
        if(ringPlacing)cancelRingPlacement();
        if(result.kind==WorkspaceResult::Ring){
            const int chosenVariant=(hasActiveOpt&&activeOpt.variantIndex>=0)?activeOpt.variantIndex
                :(result.variantIndex>=0?result.variantIndex:result.index);
            ringVariant=chosenVariant;loadRingPreferences();ringVariant=chosenVariant;beginRingPlacement();return;
        }
        auto source=workspaceSourceForVariant(result,hasActiveOpt?&activeOpt:nullptr,&s.doc);
        if(!source)return;
        s.cancel();patternPlacing=ringPlacing=radicalPlacing=false;
        bioPlacing=true;bioSource=source;
        reagentPlacing=result.kind==WorkspaceResult::Reagent;
        const bool isBioFischer=(result.kind==WorkspaceResult::Bio&&hasActiveOpt&&activeOpt.sugarIndex>=0);
        customPlacement=result.kind==WorkspaceResult::Resolved||result.kind==WorkspaceResult::UserTemplate||result.kind==WorkspaceResult::Drug||isBioFischer;
        if(isBioFischer){
            std::wstring base=result.title;
            auto dot=base.find(L" · ");
            if(dot!=std::wstring::npos)base=base.substr(0,dot);
            customPlacementName=U(base)+" · 费歇尔投影";
            status=customPlacementName+": "+U(studio_i18n::tr(L"点击画布放置，Esc 取消"));
        }else if(customPlacement){
            customPlacementName=U(result.title);
            status=customPlacementName+": "+U(studio_i18n::tr(L"点击画布放置，Esc 取消"));
        }else if(reagentPlacing){
            reagentIndex=result.index;
            status=U(result.title)+": "+U(studio_i18n::tr(L"点击画布放置，Esc 取消"));
        }else{
            bioIndex=(hasActiveOpt&&activeOpt.sourceIndex>=0)?activeOpt.sourceIndex:result.index;
            status=bioComponents().at(size_t(bioIndex)).title+": "+U(studio_i18n::tr(L"点击画布放置，Esc 取消"));
        }
        updateCanvasCursor();invalidate(false);
    }catch(const std::exception& error){status=error.what();invalidate(false);}
}

LRESULT CALLBACK App::workspacePanelProc(HWND window,UINT message,WPARAM w,LPARAM l){
    auto* app=reinterpret_cast<App*>(GetWindowLongPtrW(window,GWLP_USERDATA));
    if(message==WM_NCCREATE){
        app=reinterpret_cast<App*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);
        SetWindowLongPtrW(window,GWLP_USERDATA,LONG_PTR(app));
    }
    if(!app)return DefWindowProcW(window,message,w,l);
    switch(message){
        case WM_ERASEBKGND:return 1;
        case WM_CTLCOLORLISTBOX:{
            auto dc=reinterpret_cast<HDC>(w);
            auto bg=studio_ui::nativeColor(studio_ui::dialogPalette().panel);
            SetBkColor(dc,bg);SetDCBrushColor(dc,bg);SetTextColor(dc,studio_ui::nativeColor(studio_ui::dialogInk()));
            return reinterpret_cast<LRESULT>(GetStockObject(DC_BRUSH));
        }
        case WM_MEASUREITEM:{
            auto* mis=reinterpret_cast<MEASUREITEMSTRUCT*>(l);
            if(mis&&mis->CtlID==461){
                mis->itemHeight=UINT(workspaceRowHeightPx(*app,size_t(mis->itemID)));
                return TRUE;
            }
            break;
        }
        case WM_DRAWITEM:
            if(app->paintWorkspaceRow(*reinterpret_cast<const DRAWITEMSTRUCT*>(l)))return TRUE;
            break;
        case WM_COMMAND:
            if(reinterpret_cast<HWND>(l)==app->workspaceList&&app->workspaceList){
                if(HIWORD(w)==LBN_SELCHANGE){app->previewWorkspaceResult();return 0;}
                if(HIWORD(w)==LBN_DBLCLK){app->activateWorkspaceResult();return 0;}
            }
            break;
        case WM_PAINT:
        case WM_PRINTCLIENT:{
            PAINTSTRUCT ps={};
            HDC dc=message==WM_PAINT?BeginPaint(window,&ps):reinterpret_cast<HDC>(w);
            RECT r={};GetClientRect(window,&r);
            const int rw=std::max(1,int(r.right-r.left)),rh=std::max(1,int(r.bottom-r.top));
            if(dc){
                Bitmap buffer(rw,rh,PixelFormat32bppARGB);
                {
                    Graphics g(&buffer);
                    app->paintWorkspacePanel(g,rw,rh);
                }
                Graphics dest(dc);
                dest.SetPageUnit(UnitPixel);
                dest.DrawImage(&buffer,0,0,rw,rh);
            }
            if(message==WM_PAINT)EndPaint(window,&ps);
            return 0;
        }
        case WM_SETCURSOR:{
            if(LOWORD(l)==HTCLIENT){
                POINT pt={};GetCursorPos(&pt);ScreenToClient(window,&pt);
                const float x=float(pt.x),y=float(pt.y);
                bool hand=app->workspaceActionRect.Contains(x,y)||
                          app->workspaceCopySmilesRect.Contains(x,y)||
                          app->workspaceFavoriteRect.Contains(x,y)||
                          app->workspaceClearHistoryRect.Contains(x,y);
                if(!hand)for(const auto& pill:app->workspaceFilterPills)if(pill.rect.Contains(x,y)){hand=true;break;}
                if(!hand)for(const auto& seg:app->workspaceVariantRects)if(seg.Contains(x,y)){hand=true;break;}
                if(hand){
                    SetCursor(LoadCursorW(nullptr,MAKEINTRESOURCEW(32649)));
                    return TRUE;
                }
            }
            break;
        }
        case WM_MOUSEMOVE:{
            TRACKMOUSEEVENT track={sizeof(track),TME_LEAVE,window,0};
            TrackMouseEvent(&track);
            const float x=float(GET_X_LPARAM(l)),y=float(GET_Y_LPARAM(l));
            int btn=0;
            if(app->workspaceActionRect.Contains(x,y))btn=1;
            else if(app->workspaceCopySmilesRect.Contains(x,y))btn=2;
            else if(app->workspaceFavoriteRect.Contains(x,y))btn=3;
            else if(app->workspaceClearHistoryRect.Contains(x,y))btn=4;
            int hovFilter=-1;
            for(size_t i=0;i<app->workspaceFilterPills.size();++i)
                if(app->workspaceFilterPills[i].rect.Contains(x,y)){hovFilter=int(i);break;}
            int hovVar=-1;
            for(size_t i=0;i<app->workspaceVariantRects.size();++i)
                if(app->workspaceVariantRects[i].Contains(x,y)){hovVar=int(i);break;}
            if(btn!=app->workspaceHoverButton||hovFilter!=app->workspaceHoverFilter||hovVar!=app->workspaceHoverVariant){
                app->workspaceHoverButton=btn;
                app->workspaceActionHover=(btn==1);
                app->workspaceHoverFilter=hovFilter;
                app->workspaceHoverVariant=hovVar;
                InvalidateRect(window,nullptr,FALSE);
            }
            return 0;
        }
        case WM_MOUSELEAVE:
            if(app->workspaceHoverButton||app->workspacePressedButton||app->workspaceHoverFilter>=0||app->workspaceHoverVariant>=0){
                app->workspaceHoverButton=0;
                app->workspacePressedButton=0;
                app->workspaceActionHover=false;
                app->workspaceActionPressed=false;
                app->workspaceHoverFilter=-1;
                app->workspaceHoverVariant=-1;
                InvalidateRect(window,nullptr,FALSE);
            }
            return 0;
        case WM_LBUTTONDOWN:{
            const float x=float(GET_X_LPARAM(l)),y=float(GET_Y_LPARAM(l));
            for(size_t i=0;i<app->workspaceFilterPills.size();++i){
                if(app->workspaceFilterPills[i].rect.Contains(x,y)){
                    app->applyWorkspaceFilter(app->workspaceFilterPills[i].key);
                    return 0;
                }
            }
            for(size_t i=0;i<app->workspaceVariantRects.size();++i){
                if(app->workspaceVariantRects[i].Contains(x,y)){
                    app->selectWorkspaceVariant(int(i));
                    return 0;
                }
            }
            int btn=0;
            if(app->workspaceActionRect.Contains(x,y))btn=1;
            else if(app->workspaceCopySmilesRect.Contains(x,y))btn=2;
            else if(app->workspaceFavoriteRect.Contains(x,y))btn=3;
            else if(app->workspaceClearHistoryRect.Contains(x,y))btn=4;
            if(btn){
                app->workspacePressedButton=btn;
                app->workspaceActionPressed=(btn==1);
                SetCapture(window);
                InvalidateRect(window,nullptr,FALSE);
            }
            return 0;
        }
        case WM_LBUTTONUP:{
            const int pressed=app->workspacePressedButton;
            app->workspacePressedButton=0;
            app->workspaceActionPressed=false;
            if(GetCapture()==window)ReleaseCapture();
            const float x=float(GET_X_LPARAM(l)),y=float(GET_Y_LPARAM(l));
            if(pressed){
                InvalidateRect(window,nullptr,FALSE);
                if(pressed==1&&app->workspaceActionRect.Contains(x,y))app->activateWorkspaceResult();
                else if(pressed==2&&app->workspaceCopySmilesRect.Contains(x,y))app->copyWorkspaceSmiles();
                else if(pressed==3&&app->workspaceFavoriteRect.Contains(x,y))app->toggleWorkspaceFavorite();
                else if(pressed==4&&app->workspaceClearHistoryRect.Contains(x,y)){
                    structure_store::clearSearchHistory();
                    app->updateWorkspaceResults(true);
                }
            }
            return 0;
        }
        case WM_CAPTURECHANGED:
            if(app->workspacePressedButton){
                app->workspacePressedButton=0;
                app->workspaceActionPressed=false;
                InvalidateRect(window,nullptr,FALSE);
            }
            return 0;
    }
    return DefWindowProcW(window,message,w,l);
}

LRESULT CALLBACK App::workspaceSearchProc(HWND window,UINT message,WPARAM w,LPARAM l,UINT_PTR id,DWORD_PTR data){
    auto& app=*reinterpret_cast<App*>(data);
    if(message==WM_NCDESTROY){
        workspaceListPressState().erase(window);
        RemoveWindowSubclass(window,workspaceSearchProc,id);
    }
    if(window==app.workspaceEdit||window==app.workspaceList){
        if(message==WM_SETFOCUS||message==WM_KILLFOCUS){
            RECT r={int(app.infoRect.X*app.scale)-2,int(app.infoRect.Y*app.scale)-2,
                    int(std::ceil(app.infoRect.GetRight()*app.scale))+2,int(std::ceil(app.infoRect.GetBottom()*app.scale))+2};
            InvalidateRect(app.h,&r,FALSE);
            if(app.workspaceEdit)InvalidateRect(app.workspaceEdit,nullptr,TRUE);
        }
        if(message==WM_KILLFOCUS&&!app.workspaceBusy){
            auto focus=reinterpret_cast<HWND>(w);
            if(focus!=app.workspaceEdit&&focus!=app.workspaceList&&focus!=app.workspacePanel)app.hideWorkspaceResults();
        }
        if(window==app.workspaceEdit){
            if(message==WM_IME_STARTCOMPOSITION)app.workspaceComposing=true;
            if(message==WM_IME_ENDCOMPOSITION){app.workspaceComposing=false;auto result=DefSubclassProc(window,message,w,l);app.updateWorkspaceResults();return result;}
            if(message==WM_SETFOCUS){
                auto result=DefSubclassProc(window,message,w,l);
                const HWND prev=reinterpret_cast<HWND>(w);
                const bool fromPopup=(prev==app.workspaceList||prev==app.workspacePanel);
                if(!app.workspaceBusy&&!fromPopup){
                    app.workspaceCustomEntries.clear();
                    for(const auto& item:custom_templates::entries())
                        app.workspaceCustomEntries.emplace_back(W(item.name),W(item.group),item.path);
                }
                if(!fromPopup||!app.workspacePanel||!IsWindowVisible(app.workspacePanel))
                    app.updateWorkspaceResults(true);
                return result;
            }
            if(message==WM_LBUTTONDOWN){
                auto result=DefSubclassProc(window,message,w,l);
                if(!app.workspacePanel||!IsWindowVisible(app.workspacePanel))app.updateWorkspaceResults(true);
                return result;
            }
            if(message==WM_MOUSEWHEEL&&app.workspacePanel&&IsWindowVisible(app.workspacePanel)&&
               app.workspaceList&&IsWindowVisible(app.workspaceList)){
                return SendMessageW(app.workspaceList,message,w,l);
            }
        }
        if(!app.workspaceComposing&&message==WM_KEYDOWN){
            if(w=='K'&&(GetKeyState(VK_CONTROL)<0)&&!(GetKeyState(VK_SHIFT)<0)&&!(GetKeyState(VK_MENU)<0)){
                app.focusWorkspaceSearch();
                return 0;
            }
            if(w==VK_ESCAPE){app.hideWorkspaceResults();SetFocus(app.canvas);return 0;}
            if(w==VK_TAB&&app.workspacePanel&&IsWindowVisible(app.workspacePanel)){
                app.cycleWorkspaceTabKey(GetKeyState(VK_SHIFT)<0);
                return 0;
            }
            if(w==VK_RETURN){if(app.workspacePanel&&IsWindowVisible(app.workspacePanel))app.activateWorkspaceResult();else app.updateWorkspaceResults(true);return 0;}
            if((w==VK_DOWN||w==VK_UP)&&app.workspacePanel&&IsWindowVisible(app.workspacePanel)&&!app.workspaceResults.empty()){
                int i=int(SendMessageW(app.workspaceList,LB_GETCURSEL,0,0));
                int last=int(app.workspaceResults.size()-1);
                int next=std::max(0,std::min(last,i+(w==VK_DOWN?1:-1)));
                workspaceSelectRow(app,next);
                return 0;
            }
        }
        if(!app.workspaceComposing&&message==WM_CHAR&&(w==VK_RETURN||w==VK_ESCAPE||w==VK_TAB))return 0;
        if(window==app.workspaceList&&message==WM_MOUSEMOVE){
            TRACKMOUSEEVENT track={sizeof(track),TME_LEAVE,window,0};
            TrackMouseEvent(&track);
            const int over=workspaceListHitRow(app,GET_X_LPARAM(l),GET_Y_LPARAM(l));
            if(over!=app.workspaceHoverIndex){
                const int old=app.workspaceHoverIndex;
                app.workspaceHoverIndex=over;
                for(int idx:{old,over})if(idx>=0){
                    RECT itemRect={};
                    if(SendMessageW(window,LB_GETITEMRECT,WPARAM(idx),LPARAM(&itemRect))!=LB_ERR)
                        InvalidateRect(window,&itemRect,FALSE);
                }
            }
        }
        if(window==app.workspaceList&&message==WM_MOUSELEAVE){
            if(app.workspaceHoverIndex>=0){
                const int old=app.workspaceHoverIndex;
                app.workspaceHoverIndex=-1;
                RECT itemRect={};
                if(SendMessageW(window,LB_GETITEMRECT,WPARAM(old),LPARAM(&itemRect))!=LB_ERR)
                    InvalidateRect(window,&itemRect,FALSE);
            }
        }
        if(window==app.workspaceList&&message==WM_LBUTTONDOWN){
            const int hit=workspaceListHitRow(app,GET_X_LPARAM(l),GET_Y_LPARAM(l));
            workspaceListPressState()[window]=hit;
            if(hit>=0)workspaceSelectRow(app,hit);
            return 0;
        }
        if(window==app.workspaceList&&message==WM_LBUTTONDBLCLK){
            const int hit=workspaceListHitRow(app,GET_X_LPARAM(l),GET_Y_LPARAM(l));
            workspaceListPressState()[window]=-2;
            if(hit>=0&&app.workspacePanel&&IsWindowVisible(app.workspacePanel)){
                workspaceSelectRow(app,hit);
                app.activateWorkspaceResult();
            }
            return 0;
        }
        if(window==app.workspaceList&&message==WM_LBUTTONUP){
            auto& pressMap=workspaceListPressState();
            auto it=pressMap.find(window);
            const int pressed=(it!=pressMap.end())?it->second:-1;
            pressMap[window]=-1;
            if(pressed==-2||!app.workspacePanel||!IsWindowVisible(app.workspacePanel))return 0;
            const int hit=workspaceListHitRow(app,GET_X_LPARAM(l),GET_Y_LPARAM(l));
            if(hit<0)return 0;
            if(app.workspaceHistoryMode||!app.workspaceTwoColumn){
                if(pressed<0)workspaceSelectRow(app,hit);
                if(pressed<0||pressed==hit)app.activateWorkspaceResult();
            }else if(pressed<0){
                workspaceSelectRow(app,hit);
            }
            return 0;
        }
    }
    return DefSubclassProc(window,message,w,l);
}
