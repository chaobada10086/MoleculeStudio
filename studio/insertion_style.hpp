#pragma once
#include "haworth_style.hpp"
inline void scaleInsertedGeometry(Session& source,double bondLength){
    double factor=bondLength/source.doc.defaultBondLength();selection::TransformOptions options;options.textSizePolicy=selection::TextSizePolicy::ScaleWithGeometry;
    std::map<ObjectId,double> depth;
    for(const auto& atom:source.doc.atoms().records())if(atom.isAlive())if(auto z=source.doc.extensions(ObjectRef(ObjectKind::Atom,atom.id)).findValue("studio.atom.z"))depth[atom.id]=std::atof(z->c_str());
    selection::scaleObjects(source.doc,source.all(),Vec2(),factor,options);
    // XY setters invalidate component depth. Restore it only after all atoms
    // have moved, applying the same scale as the template geometry.
    for(const auto& entry:depth){std::ostringstream value;value<<std::setprecision(15)<<entry.second*factor;source.doc.extensions(ObjectRef(ObjectKind::Atom,entry.first)).set("studio.atom.z",value.str());}
    double labelSize=integration::molecular::setting(source.doc,"LabelSize",10);
    for(const auto& atom:source.doc.atoms().records())if(atom.isAlive()){
        auto runs=studioatom::runs(source.doc,atom.id);for(auto& run:runs)run.size=(run.size>0?run.size:labelSize)*factor;if(!runs.empty())studioatom::set(source.doc,atom.id,runs);
        auto& ext=source.doc.extensions(ObjectRef(ObjectKind::Atom,atom.id));
        for(auto key:{"studio.label.offset","studio.atom.source.xy"})if(auto value=ext.findValue(key)){std::istringstream input(*value);Vec2 point;if(input>>point.x>>point.y){std::ostringstream output;output<<std::setprecision(15)<<point.x*factor<<' '<<point.y*factor;ext.set(key,output.str());}}
    }
    source.doc.documentExtensions().set("studio.style.LabelSize",std::to_string(labelSize*factor));source.doc.setDefaultTextSize(source.doc.defaultTextSize()*factor);source.doc.setDefaultBondLength(bondLength);
}

inline void scaleBioTemplate(Session& source,double bondLength){
    scaleInsertedGeometry(source,bondLength);
    source.refresh();
}

inline void matchInsertedDocumentStyle(Document& source,const Document& canvas){
    const auto labelSize=integration::molecular::setting(canvas,"LabelSize",10);
    const auto oldLabelSize=integration::molecular::setting(source,"LabelSize",10);
    auto labelFont=canvas.defaultFont();
    if(auto value=canvas.documentExtensions().findValue("studio.style.LabelFontName"))labelFont=*value;
    for(const auto& atom:source.atoms().records())if(atom.isAlive()){
        auto runs=studioatom::runs(source,atom.id);
        for(auto& run:runs){
            run.fontName=labelFont;
            run.size=run.size>0&&oldLabelSize>0?run.size*labelSize/oldLabelSize:labelSize;
        }
        if(!runs.empty())studioatom::set(source,atom.id,runs);
    }
    for(const auto& text:source.texts().records())if(text.isAlive()){
        double oldSize=text.size>0?text.size:source.defaultTextSize();
        auto format=text.format;
        format.fontName=canvas.defaultFont();
        source.setTextFormat(text.id,format);
        auto runs=source.runs(text.id);
        for(auto& run:runs){
            run.fontName=canvas.defaultFont();
            run.size=run.size>0&&oldSize>0?run.size*canvas.defaultTextSize()/oldSize:canvas.defaultTextSize();
        }
        source.setTextRuns(text.id,runs);
        source.setTextSize(text.id,canvas.defaultTextSize());
    }
    for(const auto& bond:source.bonds().records())if(bond.isAlive()){
        auto& bag=source.extensions(ObjectRef(ObjectKind::Bond,bond.id));
        // Depth cues on projected rings use a narrower stroke than ordinary
        // bold bonds. Keep their ratio to the line width on the destination.
        const auto& doc=static_cast<const Document&>(source);
        const auto* width=bag.findValue("pst.attr.BoldWidth");
        if(width && bond.display==BondDisplay::Bold && source.defaultLineWidth()>0 &&
           doc.extensions(ObjectRef(ObjectKind::Atom,bond.beginAtom)).findValue("studio.atom.z") &&
           doc.extensions(ObjectRef(ObjectKind::Atom,bond.endAtom)).findValue("studio.atom.z")){
            double scaled=std::atof(width->c_str())*canvas.defaultLineWidth()/source.defaultLineWidth();
            if(std::isfinite(scaled)&&scaled>0){
                std::ostringstream value;value<<std::setprecision(15)<<scaled;
                bag.set("pst.attr.BoldWidth",value.str());
            }else bag.erase("pst.attr.BoldWidth");
        }else bag.erase("pst.attr.BoldWidth");
        for(const char* key:{"pst.attr.LineWidth","pst.attr.HashSpacing",
                             "pst.attr.DoubleBondSpacing","studio.graphics.width"})bag.erase(key);
    }
    auto& style=source.documentExtensions();
    for(const char* key:{"LabelSize","LabelFontName","LabelFace","BoldWidth","HashSpacing","BondSpacing","MarginWidth","ChainAngle"}){
        auto name=std::string("studio.style.")+key;
        if(auto value=canvas.documentExtensions().findValue(name))style.set(name,*value);
        else style.erase(name);
    }
    style.set("studio.style.LabelSize",std::to_string(labelSize));
    style.set("studio.style.LabelFontName",labelFont);
    source.setDefaultFont(canvas.defaultFont());
    source.setDefaultTextSize(canvas.defaultTextSize());
    source.setDefaultLineWidth(canvas.defaultLineWidth());
}

inline void fitInsertedStructure(Session& source,const Document& canvas,bool layoutSugars=false){
    if(source.doc.stats().aliveBonds){
        const auto from=source.doc.defaultBondLength(),to=canvas.defaultBondLength();
        if(std::isfinite(from)&&std::isfinite(to)&&from>0&&to>0&&std::abs(to-from)>1e-9)
            scaleInsertedGeometry(source,to);
    }
    if(layoutSugars)haworth_style::apply(source.doc);
    matchInsertedDocumentStyle(source.doc,canvas);
    source.refresh();
}
