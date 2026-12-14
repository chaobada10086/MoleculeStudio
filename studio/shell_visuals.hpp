#pragma once

// Original utility glyphs on a 28-unit grid. Conventional alignment lines,
// object outlines and direction arrows remain readable at ribbon icon size.
bool utilityGlyph(Graphics& g,const std::string& id,Color color){
    Pen stroke(color,2.05f);stroke.SetStartCap(LineCapFlat);stroke.SetEndCap(LineCapFlat);stroke.SetLineJoin(LineJoinMiter);
    SolidBrush fill(color);Pen guide(color,1.55f);
    auto line=[&](float x,float y,float u,float v){g.DrawLine(&stroke,x,y,u,v);};
    if(id.compare(0,9,"textalign")==0){
        int n=atoi(id.substr(9).c_str());
        for(int i=0;i<4;++i){float width=n==3||i%2==0?21.f:12.f,x=n==1?14-width*.5f:n==2?24-width:4.f;line(x,5+i*6,x+width,5+i*6);}return true;
    }
    if(id.compare(0,5,"align")==0){
        int n=atoi(id.substr(5).c_str());if(n>=3){g.TranslateTransform(28,0);g.RotateTransform(90);n-=3;}
        float axis=n==0?3:n==1?14:25;g.DrawLine(&guide,axis,2.f,axis,26.f);
        for(int i=0;i<3;++i){float width=i==1?12.f:18.f,x=n==0?7:n==1?14-width*.5f:21-width;line(x,6+i*8,x+width,6+i*8);}return true;
    }
    if(id=="distH"||id=="distV"){
        if(id=="distV"){g.TranslateTransform(28,0);g.RotateTransform(90);}
        for(int i=0;i<3;++i)g.DrawRectangle(&stroke,float(3+i*9),i==1?8.f:5.f,4.f,i==1?12.f:18.f);return true;
    }
    if(id=="group"||id=="ungroup"){
        if(id=="group"){
            g.DrawRectangle(&guide,2,2,24,24);g.DrawRectangle(&stroke,6,6,9,9);g.DrawRectangle(&stroke,13,13,9,9);
        }else{
            g.DrawRectangle(&stroke,3,3,9,9);g.DrawRectangle(&stroke,16,16,9,9);
            line(16,10,23,3);line(18,3,23,3);line(23,3,23,8);
        }return true;
    }
    if(id=="merge"){
        PointF shape[]={{3,4},{17,4},{17,11},{25,11},{25,24},{11,24},{11,17},{3,17}};
        g.DrawPolygon(&stroke,shape,8);return true;
    }
    if(id=="modelBox"){
        Pen dashed(color,1.7f);dashed.SetDashStyle(DashStyleDash);g.DrawRectangle(&dashed,4,4,20,20);return true;
    }
    if(id=="modelFit"){
        line(4,10,4,4);line(4,4,10,4);line(18,4,24,4);line(24,4,24,10);
        line(24,18,24,24);line(24,24,18,24);line(10,24,4,24);line(4,24,4,18);
        g.DrawEllipse(&stroke,10,10,8,8);return true;
    }
    if(id=="modelAtom"){
        g.DrawEllipse(&stroke,7,7,14,14);g.FillEllipse(&fill,11,11,6,6);return true;
    }
    if(id=="modelBranch"||id=="modelMolecule"){
        line(5,19,13,8);line(13,8,22,15);g.FillEllipse(&fill,2,16,6,6);g.FillEllipse(&fill,10,5,6,6);g.FillEllipse(&fill,19,12,6,6);
        if(id=="modelBranch"){line(17,23,26,23);line(26,23,22,19);line(26,23,22,27);}return true;
    }
    if(id=="modelLength"){
        line(5,9,23,9);g.FillEllipse(&fill,2,6,6,6);g.FillEllipse(&fill,20,6,6,6);
        line(4,16,4,23);line(24,16,24,23);line(4,20,24,20);return true;
    }
    if(id=="modelAngle"||id=="modelTorsion"){
        line(4,21,13,6);line(13,6,23,20);
        if(id=="modelAngle")g.DrawArc(&stroke,6,0,14,19,53,77);
        else{line(4,21,17,22);Pen hidden(color,1.4f);hidden.SetDashStyle(DashStyleDash);g.DrawLine(&hidden,17,22,23,20);g.DrawLine(&hidden,13,6,17,22);}
        return true;
    }
    if(id=="modelApply"||id=="modelFinish"){
        if(id=="modelFinish")g.DrawEllipse(&stroke,3,3,22,22);
        line(6,14,11,19);line(11,19,22,8);return true;
    }
    if(id=="modelClear"){
        g.DrawEllipse(&stroke,4,4,10,10);line(12,12,24,24);line(17,24,24,17);return true;
    }
    if(id=="move"){
        line(3,14,25,14);line(14,3,14,25);
        line(3,14,7,10);line(3,14,7,18);line(25,14,21,10);line(25,14,21,18);
        line(14,3,10,7);line(14,3,18,7);line(14,25,10,21);line(14,25,18,21);return true;
    }
    if(id=="rotate"){
        g.DrawArc(&stroke,4,4,20,20,15,295);line(20,3,24,8);line(24,8,17,8);return true;
    }
    if(id=="flipH"||id=="flipV"){
        if(id=="flipV"){g.TranslateTransform(28,0);g.RotateTransform(90);}
        for(int y=3;y<26;y+=5)g.DrawLine(&guide,14.f,float(y),14.f,float(y+2));
        PointF left[]={{3,7},{10,14},{3,21}},right[]={{25,7},{18,14},{25,21}};
        g.DrawPolygon(&stroke,left,3);g.DrawPolygon(&stroke,right,3);return true;
    }
    if(id=="front"||id=="back"||id=="layerUp"||id=="layerDown"){
        if(id=="front"){g.DrawRectangle(&guide,3,3,14,14);g.FillRectangle(&fill,11,11,14,14);}
        else if(id=="back"){g.FillRectangle(&fill,3,3,14,14);g.DrawRectangle(&stroke,11,11,14,14);}
        else{g.DrawRectangle(&guide,2,3,12,12);g.DrawRectangle(&stroke,7,11,12,12);bool up=id=="layerUp";line(24,up?23:3,24,up?3:23);line(24,up?3:23,21,up?7:19);line(24,up?3:23,27,up?7:19);}return true;
    }
    if(id=="sizeUp"||id=="sizeDown"){
        line(4,22,10,6);line(10,6,16,22);line(6.5f,16,13.5f,16);
        line(19,11,26,11);if(id=="sizeUp")line(22.5f,7.5f,22.5f,14.5f);return true;
    }
    if(id=="windowMin"){line(8,18,20,18);return true;}
    if(id=="windowMax"){g.DrawRectangle(&stroke,7,7,14,14);return true;}
    if(id=="windowRestore"){g.DrawRectangle(&stroke,6,10,12,12);line(10,6,22,6);line(22,6,22,18);return true;}
    if(id=="windowClose"){line(8,8,20,20);line(20,8,8,20);return true;}
    return false;
}

void arrowPreview(Graphics& g,uint32_t presetId,RectF rect,Color color,double width=0,double baseWidth=.6){
    if(presetId==58||presetId==49||presetId==57){
        const bool paired=presetId==49;
        auto saved=g.Save();
        // Use the same visual weight as the neighbouring reaction arrows.
        const float scale=std::min({1.f,rect.Width/38.f,rect.Height/18.f});
        if(scale<=0){g.Restore(saved);return;}
        g.TranslateTransform(rect.X+(rect.Width-38*scale)*.5f,rect.Y+(rect.Height-18*scale)*.5f);
        g.ScaleTransform(scale,scale);g.SetSmoothingMode(SmoothingModeAntiAlias);
        Pen stroke(color,(rect.Width>100?1.25f:.9f)/scale);
        stroke.SetLineJoin(LineJoinRound);
        SolidBrush fill(color);
        if(presetId==58){
            // A shallow sweep with its tip aligned to the tangent of the curve.
            stroke.SetStartCap(LineCapRound);
            g.DrawBezier(&stroke,2.5f,7.f,11.f,16.f,24.f,16.f,32.f,7.5f);
            PointF head[]={PointF(35.f,4.3f),PointF(32.6f,11.f),PointF(31.5f,8.f),PointF(28.5f,7.1f)};
            g.FillPolygon(&fill,head,4);
            g.Restore(saved);return;
        }
        const float dot=std::max(2.2f,1.5f/scale);
        const auto electron=[&](float y){g.FillEllipse(&fill,3.f-dot*.5f,y-dot*.5f,dot,dot);};
        electron(paired?10.f:12.3f);
        if(paired)electron(14.6f);
        g.DrawBezier(&stroke,6.5f,12.3f,13.5f,1.5f,26.f,.5f,34.f,14.f);
        // The half-head retains only the outside wing of the complete head.
        PointF tip(34.4f,14.7f),outer(33.4f,8.3f);
        if(paired){
            PointF head[]={tip,outer,PointF(31.9f,10.5f),PointF(28.9f,11.f)};
            g.FillPolygon(&fill,head,4);
        }else{
            g.DrawLine(&stroke,34.f,14.f,tip.X,tip.Y);
            g.DrawLine(&stroke,tip,outer);
        }
        g.Restore(saved);return;
    }
    auto params=arrows::resolvePreset(presetId,Vec2(0,0),Vec2(72,0),baseWidth);params.strokeWidth=width;
    arrows::ArrowGeometry geometry;arrows::Tessellation tess;tess.tolerance=.15;
    if(!arrows::buildArrowGeometry(params,baseWidth,tess,&geometry).ok()||!geometry.valid)return;
    auto extent=geometry.bounds.max-geometry.bounds.min,center=(geometry.bounds.min+geometry.bounds.max)*.5;
    float factor=float(std::min((rect.Width-3)/std::max(1.,extent.x),(rect.Height-3)/std::max(1.,extent.y)));
    auto point=[&](Vec2 v){return PointF(rect.X+rect.Width*.5f+float(v.x-center.x)*factor,rect.Y+rect.Height*.5f+float(v.y-center.y)*factor);};
    bool large=rect.Width>100;Pen stroke(color,std::max(large?1.25f:.85f,float(geometry.strokeWidth)*factor));stroke.SetLineJoin(LineJoinRound);SolidBrush fill(color);
    auto contour=[&](const std::vector<Vec2>& line){std::vector<PointF> points;for(auto p:line)points.push_back(point(p));if(points.size()>1)g.DrawLines(&stroke,points.data(),int(points.size()));};
    if(geometry.dashOn>0){REAL dashes[]={float(geometry.dashOn/geometry.strokeWidth),float(geometry.dashOff/geometry.strokeWidth)};stroke.SetDashPattern(dashes,2);}
    for(const auto& shaft:geometry.shafts)contour(shaft);stroke.SetDashStyle(DashStyleSolid);
    // Keep arrowhead semantics readable in small toolbar/menu swatches.
    for(const auto& head:geometry.heads){float boost=std::max(1.f,(large?6.f:3.f)/std::max(.1f,float(params.head.length)*factor));auto hp=[&](Vec2 p){return point(head.tip+(p-head.tip)*boost);};
        std::vector<PointF> outline;for(auto p:head.outline)outline.push_back(hp(p));if(outline.size()>2){if(head.filled)g.FillPolygon(&fill,outline.data(),int(outline.size()));else g.DrawPolygon(&stroke,outline.data(),int(outline.size()));}
        for(size_t i=1;i<head.strokes.size();i+=2)g.DrawLine(&stroke,hp(head.strokes[i-1]),hp(head.strokes[i]));}
    for(const auto& marker:geometry.markers)contour(marker);
}
