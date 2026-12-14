#pragma once
static const double graphicWidths[]={0,.25,.5,.6,.75,1,1.5,2,3,4};

std::string graphicWidthText(double width){if(width<=0)return "自动（按样式）";std::ostringstream out;out<<width<<" 磅";return out.str();}
void App::paintGraphicFormatControl(Graphics& g,const Button& button){
    auto r=button.r;bool width=button.id=="graphics.width";
    if(hover==button.id)studio_ui::pointerTile(g,r);
    txt(g,button.label,RectF(r.X+3,r.Y+1,r.Width-6,16),10.5f,muted,false,true);
    RectF value(r.X+3,r.Y+19,r.Width-6,25);roundbox(g,value,3,white);Pen border(line,1);g.DrawRectangle(&border,value);
    Pen chevron(teal,1.3f);float cx=value.GetRight()-9,cy=value.Y+10.5f;g.DrawLine(&chevron,cx-3,cy,cx,cy+3);g.DrawLine(&chevron,cx,cy+3,cx+3,cy);
    uint32_t rgba=s.graphicsColor;Color current(BYTE(rgba),BYTE(rgba>>24),BYTE(rgba>>16),BYTE(rgba>>8));
    if(width){
        double amount=s.graphicsWidth;if(amount<=0){amount=s.doc.defaultLineWidth();if(auto preset=arrows::presetByCommand(s.entries[s.activeIndex].command)){auto params=arrows::resolvePreset(preset->presetId,Vec2(),Vec2(72,0),amount);amount=arrows::arrowStrokeWidth(params,amount);}}
        txt(g,graphicWidthText(amount),RectF(value.X+5,value.Y,value.Width-20,value.Height),11.5f,ink,false,true);
        Pen sample(current,float(std::max(.7,std::min(7.,amount*2))));g.DrawLine(&sample,r.X+16,r.Y+54,r.GetRight()-16,r.Y+54);
        if(s.graphicsWidth<=0)txt(g,"自动",RectF(r.X+3,r.Y+60,r.Width-6,12),8.5f,muted,false,true);
    }else{
        RectF sw(value.X+6,value.Y+4.5f,value.Width-23,16.f);
        GraphicsPath swp;studio_ui::roundPath(swp,sw,3.5f);
        SolidBrush swatch(current);g.FillPath(&swatch,&swp);
        Pen swBorder(Color(64,15,23,42),1.f);g.DrawPath(&swBorder,&swp);
        RectF bar(r.X+16,r.Y+53,r.Width-32,4);
        GraphicsPath bp;studio_ui::roundPath(bp,bar,2.f);g.FillPath(&swatch,&bp);
        if(studio_ui::colorLuminance(current)>0.75)g.DrawPath(&swBorder,&bp);
    }
}

Error App::applyTextColor(uint32_t color){
    if(textEditor.active){
        CHARFORMAT2W f={};f.cbSize=sizeof(f);f.dwMask=CFM_COLOR;
        f.crTextColor=RGB((color>>24)&255,(color>>16)&255,(color>>8)&255);
        studio_i18n::sendMessage(edit,EM_SETCHARFORMAT,SCF_SELECTION,(LPARAM)&f);
        if(textEditor.value().empty())textEditor.format.colorRGBA=color; textEditor.resize();SetFocus(edit);invalidate(false);return Error();
    }
    std::vector<ObjectRef> refs;for(auto ref:studioio::expanded(s.doc,s.selected))if(graphic_style::supported(ref.kind))refs.push_back(ref);
    if(refs.empty()){s.graphicsColor=color;invalidate();return Error();}
    auto e=s.submit(Command("对象颜色",kInvalidateAppearance,[refs,color](CommandContext& c){
        for(auto ref:refs){auto e=graphic_style::apply(c.document,ref,0,color,false,true);if(!e.ok())return CommandResult::fail(e.code,e.message);
            auto& bag=c.document.extensions(ref);bag.set("studio.color",std::to_string(color));bag.erase("studio.text.colors");bag.erase("studio.text.colors.edited");
            if(ref.kind==ObjectKind::Text){auto fmt=c.document.texts().get(ref.id)->format;fmt.colorRGBA=color;e=c.document.setTextFormat(ref.id,fmt);if(!e.ok())return CommandResult::fail(e.code,e.message);}
        }return CommandResult::success();}),"对象颜色");invalidate();return e;
}

Error App::applyGraphicsStyle(double width,uint32_t color,bool setWidth,bool setColor){
    if(textEditor.active&&setColor&&!setWidth)return applyTextColor(color);
    if(setWidth&&(!std::isfinite(width)||width<0||width>12))return Error(ErrorCode::InvalidArgument,"线宽须在 0 到 12 磅之间");
    std::vector<ObjectRef> refs;for(auto ref:studioio::expanded(s.doc,s.selected))if((setColor&&graphic_style::supported(ref.kind))||(setWidth&&graphic_style::supportsWidth(ref.kind)))refs.push_back(ref);
    if(!refs.empty()){
        auto result=s.submit(Command("线宽与颜色",kInvalidateGeometry|kInvalidateAppearance,[refs,width,color,setWidth,setColor](CommandContext& context){for(auto ref:refs){auto e=graphic_style::apply(context.document,ref,width,color,setWidth,setColor);if(!e.ok())return CommandResult::fail(e.code,e.message);}return CommandResult::success();}),"线宽与颜色");
        if(!result.ok())return result;
    }
    if(setWidth)s.graphicsWidth=width;if(setColor)s.graphicsColor=color;
    invalidate();return Error();
}
bool App::drawTextSwatch(DRAWITEMSTRUCT* item){
    if(!item||item->CtlType!=ODT_BUTTON||item->hwndItem!=colorBox)return false;
    Graphics g(item->hDC);g.SetSmoothingMode(SmoothingModeAntiAlias);
    auto theme=studio_ui::ColorPickerTheme::current();
    SolidBrush bg(studio_ui::skinColors().frame);
    g.FillRectangle(&bg,0,0,item->rcItem.right,item->rcItem.bottom);
    RectF area(0.f,0.f,float(item->rcItem.right),float(item->rcItem.bottom));
    float u=GetDpiForWindow(colorBox)/96.f;
    bool hot=studio_ui::pointerOver(colorBox)||(item->itemState&(ODS_FOCUS|ODS_SELECTED));
    GraphicsPath outline;studio_ui::roundPath(outline,RectF(u,u,area.Width-2*u,area.Height-2*u),5*u);
    SolidBrush surface(Color::White);g.FillPath(&surface,&outline);
    Pen edge(hot?studio_ui::accent():studio_ui::skinColors().border,u);g.DrawPath(&edge,&outline);
    txt(g,"A",RectF(0,0,area.Width,area.Height-5*u),13*u,studio_ui::ink(),true,true);
    RectF strip(6*u,area.Height-7*u,area.Width-12*u,4*u);
    studio_ui::round(g,strip,1.5f*u,studio_ui::rgbaToGdip(textSwatch));
    if(studio_ui::colorLuminance(studio_ui::rgbaToGdip(textSwatch))>.76){Pen e(studio_ui::muted(),u*.6f);g.DrawRectangle(&e,strip);}
    return true;
}
void App::pickTextColor(){
    RibbonPopupGuard popupGuard(this);
    syncTextControls();
    studio_ui::ColorPickerOptions opts;
    opts.owner=h;
    opts.title=L"颜色";
    opts.initialColor=currentColorSwatch();
    if(hasPendingColorAnchor){
        opts.hasAnchorRect=true;
        opts.anchorRect=pendingColorAnchor;
        opts.anchorRight=pendingColorAnchorRight;
        if(pendingColorHasClamp){
            opts.hasClampRect=true;
            opts.clampRect=pendingColorClamp;
        }
        hasPendingColorAnchor=false;
        pendingColorHasClamp=false;
    }else if(colorBox&&IsWindowVisible(colorBox)&&GetFocus()==colorBox){
        GetWindowRect(colorBox,&opts.anchorRect);
        opts.hasAnchorRect=true;
    }else{
        for(const auto& group:visibleGroups()){
            for(const auto& b:group.items){
                if(b.cmd=="@color"&&b.r.X>=0){
                    POINT tl={int(std::floor(b.r.X*scale)),int(std::floor(b.r.Y*scale))};
                    POINT br={int(std::ceil(b.r.GetRight()*scale)),int(std::ceil(b.r.GetBottom()*scale))};
                    ClientToScreen(h,&tl);ClientToScreen(h,&br);
                    opts.anchorRect={tl.x,tl.y,br.x,br.y};
                    opts.hasAnchorRect=true;
                    break;
                }
            }
            if(opts.hasAnchorRect)break;
        }
    }
    auto res=studio_ui::pickColor(opts);
    if(res.action==studio_ui::ColorPickerAction::ColorSelected){
        error(applyTextColor(res.color));
    }else if(textEditor.active&&edit&&IsWindow(edit)){
        SetFocus(edit);
    }
}
void App::graphicsStyleMenu(bool width){
    RibbonPopupGuard popupGuard(this);
    if(!width){
        studio_ui::ColorPickerOptions opts;
        opts.owner=h;
        opts.title=L"颜色";
        opts.initialColor=textEditor.active?currentColorSwatch():s.graphicsColor;
        for(const auto& group:graphicsGroups){
            for(const auto& b:group.items){
                if(b.id=="graphics.color"&&b.r.X>=0){
                    POINT tl={int(std::floor((b.r.X+3.f)*scale)),int(std::floor((b.r.Y+19.f)*scale))};
                    POINT br={int(std::ceil((b.r.GetRight()-3.f)*scale)),int(std::ceil((b.r.Y+44.f)*scale))};
                    if(ribbonCompact||ribbonIconsOnly||homeAutoCompact){
                        tl={int(std::floor(b.r.X*scale)),int(std::floor(b.r.Y*scale))};
                        br={int(std::ceil(b.r.GetRight()*scale)),int(std::ceil(b.r.GetBottom()*scale))};
                    }
                    ClientToScreen(h,&tl);ClientToScreen(h,&br);
                    opts.anchorRect={tl.x,tl.y,br.x,br.y};
                    opts.hasAnchorRect=true;
                    break;
                }
            }
            if(opts.hasAnchorRect)break;
        }
        auto res=studio_ui::pickColor(opts);
        if(res.action==studio_ui::ColorPickerAction::ColorSelected){
            error(applyGraphicsStyle(s.graphicsWidth,res.color,false,true));
        }else if(textEditor.active&&edit&&IsWindow(edit)){
            SetFocus(edit);
        }
        return;
    }
    HMENU menu=CreatePopupMenu();
    for(int i=0;i<10;++i)studio_i18n::appendMenu(menu,MF_OWNERDRAW,2000+i,(LPCWSTR)UINT_PTR(2000+i));
    studio_i18n::appendMenu(menu,MF_SEPARATOR,0,nullptr);
    studio_i18n::appendMenu(menu,MF_STRING,2100,L"自定义线宽…");
    POINT point;GetCursorPos(&point);
    for(const auto& group:graphicsGroups)for(const auto& b:group.items)if(b.id=="graphics.width"&&b.r.X>=0){point={int((b.r.X+3)*scale),int((b.r.Y+44)*scale)};ClientToScreen(h,&point);}
    int chosen=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_NONOTIFY,point.x,point.y,0,h,nullptr);DestroyMenu(menu);
    if(chosen>=2000&&chosen<2010)error(applyGraphicsStyle(graphicWidths[chosen-2000],s.graphicsColor,true,false));
    else if(chosen==2100){double nextWidth=s.graphicsWidth>0?s.graphicsWidth:s.doc.defaultLineWidth();if(NumberDialog::show(h,L"线宽",L"线宽（磅）",nextWidth,&nextWidth,.1,12))error(applyGraphicsStyle(nextWidth,s.graphicsColor,true,false));}
}
bool App::drawGraphicStyleItem(DRAWITEMSTRUCT* item){
    if(!item||item->CtlType!=ODT_MENU)return false;
    int data=int(item->itemData);
    if(data<2000||data>=2010)return false;
    Graphics g(item->hDC);g.SetSmoothingMode(SmoothingModeAntiAlias);g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);g.TranslateTransform(float(item->rcItem.left),float(item->rcItem.top));g.ScaleTransform(scale,scale);
    float w=(item->rcItem.right-item->rcItem.left)/scale,h=(item->rcItem.bottom-item->rcItem.top)/scale;SolidBrush bg(item->itemState&ODS_SELECTED?studio_ui::skinColors().selected:white);g.FillRectangle(&bg,0.f,0.f,w,h);
    bool checked=std::abs(s.graphicsWidth-graphicWidths[data-2000])<1e-8;
    if(checked){Pen tick(teal,1.7f);g.DrawLine(&tick,7.f,h*.5f,11.f,h*.5f+4);g.DrawLine(&tick,11.f,h*.5f+4,17.f,h*.5f-4);}
    double value=graphicWidths[data-2000];Pen stroke(ink,float(std::max(.65,value>0?value*2:1.2)));g.DrawLine(&stroke,28.f,h*.5f,94.f,h*.5f);std::ostringstream label;if(value>0)label<<value<<" 磅";else label<<"自动（按样式）";txt(g,label.str(),RectF(108,0,w-118,h),12,checked?studio_ui::skinColors().strong:ink,checked);
    return true;
}
