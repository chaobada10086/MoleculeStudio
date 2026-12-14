#pragma once
void App::clipboardCheck(const std::string& dir){
    auto require=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    // Keep the user's clipboard, including the original bitmap/metafile handles.
    struct Backup {
        std::vector<std::pair<UINT,HANDLE>> items;HWND owner;
        Backup(HWND h):owner(h){
            if(!clipboard_image::openClipboard(h))throw std::runtime_error("clipboard backup locked");
            for(UINT f=EnumClipboardFormats(0);f;f=EnumClipboardFormats(f)){
                HANDLE source=GetClipboardData(f),copy=nullptr;if(!source)continue;
                if(f==CF_BITMAP)copy=CopyImage(source,IMAGE_BITMAP,0,0,LR_CREATEDIBSECTION);
                else if(f==CF_ENHMETAFILE)copy=CopyEnhMetaFileW((HENHMETAFILE)source,nullptr);
                else if(f==CF_METAFILEPICT||f==CF_PALETTE||f==CF_OWNERDISPLAY){CloseClipboard();throw std::runtime_error("clipboard contains an unsupported backup handle");}
                else {auto n=GlobalSize(source);if(n){auto p=GlobalLock(source);if(p){copy=GlobalAlloc(GMEM_MOVEABLE,n);auto q=copy?GlobalLock(copy):nullptr;if(q){memcpy(q,p,n);GlobalUnlock(copy);}GlobalUnlock(source);}}}
                if(copy)items.push_back({f,copy});
            }CloseClipboard();
        }
        ~Backup(){if(clipboard_image::openClipboard(owner)){EmptyClipboard();for(auto& p:items)if(SetClipboardData(p.first,p.second))p.second=nullptr;CloseClipboard();}for(auto p:items)if(p.second){if(p.first==CF_BITMAP)DeleteObject(p.second);else if(p.first==CF_ENHMETAFILE)DeleteEnhMetaFile((HENHMETAFILE)p.second);else GlobalFree(p.second);}}
    } backup(canvas);
    auto put=[&](UINT format,const void* data,size_t bytes){require(clipboard_image::openClipboard(canvas),"open test clipboard");EmptyClipboard();auto result=studioio::put(format,data,bytes);CloseClipboard();require(result.ok(),"publish test image");};
    auto reset=[&](){s.cancel();s.doc=Document();s.history.clear();s.selected.clear();s.input.bindDocument(s.doc.id());s.refresh();};
    if(std::getenv("MOLECULE_STUDIO_CONVERSION_CLIPBOARD_CHECK")){
        reset();
        ObjectId a,b,oxygen,bond;
        s.doc.addAtom(Vec2(0,0),6,&a);
        s.doc.addAtom(Vec2(26,15),6,&b);
        s.doc.addAtom(Vec2(52,0),8,&oxygen);
        s.doc.addBond(a,b,&bond);
        s.doc.addBond(b,oxygen,&bond);
        s.refresh();
        auto structure=s.all();
        auto check=[&](const char* command,const wchar_t* expected){
            s.selected=structure;
            if(copyNotice)ShowWindow(copyNotice,SW_HIDE);
            require(chemistryAction(command,0),"dispatch conversion");
            require(clipboard_image::openClipboard(canvas),"read conversion result");
            auto handle=GetClipboardData(CF_UNICODETEXT);
            auto data=handle?static_cast<const wchar_t*>(GlobalLock(handle)):nullptr;
            std::wstring copied=data?data:L"";
            if(data)GlobalUnlock(handle);
            CloseClipboard();
            require(copied==expected,command);
            require(IsWindowVisible(copyNotice),"conversion copy notice");
        };
        check("structureToCas",L"64-17-5");
        check("structureToName",L"ethanol");
        check("copyInChI",L"InChI=1S/C2H6O/c1-2-3/h3H,2H2,1H3");
        reset();
        ObjectId label;
        s.doc.addText(Vec2(70,70),10,"HATU",&label);
        s.refresh();
        structure={ObjectRef(ObjectKind::Text,label)};
        require(canvasCompound(s.doc,structure.front())!=nullptr,"HATU catalog label");
        HMENU menu=CreatePopupMenu();
        appendSelectionContextMenu(menu,false,true,false,false,true,true);
        for(UINT id:{6u,185u,188u,202u,203u})
            require(GetMenuState(menu,id,MF_BYCOMMAND)!=UINT(-1),"catalog context command");
        require(GetMenuState(menu,4,MF_BYCOMMAND)==UINT(-1),"no cleanup on text");
        DestroyMenu(menu);
        check("structureToCas",L"148893-10-1");
        check("copySMILES",L"CN(C)C(n1n[n+]([O-])c2ncccc21)=[N+](C)C.F[P-](F)(F)(F)(F)F");
        check("copyInChIKey",L"FKBFHOSFPRWJNV-UHFFFAOYSA-N");
        check("copyInChI",L"InChI=1S/C10H15N6O.F6P/c1-13(2)10(14(3)4)15-8-6-5-7-11-9(8)16(17)12-15;1-7(2,3,4,5)6/h5-7H,1-4H3;/q+1;-1");
        check("structureToName",L"[dimethylamino-(3-oxidotriazolo[4,5-b]pyridin-3-ium-1-yl)methylidene]-dimethylazanium hexafluorophosphate");
        require(s.all().size()==1&&s.doc.plainText(label)=="HATU","preserve abbreviation");
        s.doc.setTextPlain(label,"HATU note");
        require(!canvasCompound(s.doc,structure.front()),"ignore arbitrary prose");
        std::ofstream(dir+"/conversion-clipboard.txt")<<"passed";
        PostQuitMessage(0);
        return;
    }
    shortcuts.reset();require(shortcuts.match('Y',kModControl,0)->command=="@redo","Ctrl+Y binding");require(shortcuts.match('Z',kModControl|kModShift,0)->command=="@redo","Ctrl+Shift+Z binding");
    auto pasteCheck=[&](const char* message){reset();auto before=s.doc.digest();require(shortcut('V',kModControl),"Ctrl+V dispatch");require(s.all().size()==1&&s.selected.size()==1&&s.selected[0].kind==ObjectKind::Path,message);auto after=s.doc.digest();require(shortcut('Z',kModControl)&&s.doc.digest()==before,"undo image paste");require(shortcut('Y',kModControl)&&s.doc.digest()==after,"Ctrl+Y restores image");};
    // A ChemDraw CDX text object may carry an ANSI fallback and Unicode
    // runs with different byte offsets. Exercise the normal Ctrl+V route.
    {
        std::string root="VjCD0100";cdxbinary::put(root,0x01020304,4);root.append(10,0);
        for(auto obj:{0x8000,0x8001,0x8006}){cdxbinary::put(root,obj,2);cdxbinary::put(root,obj,4);}
        std::string point(8,0);cdxbinary::field(root,0x200,point);
        std::string expected="苯乙烯 α → 한글 𠮷?";
        auto styled=[](const std::string& caption){
            std::string b;cdxbinary::put(b,2,2);
            for(int run=0;run<2;++run){
                cdxbinary::put(b,run?caption.size():0,2);cdxbinary::put(b,3,2);
                cdxbinary::put(b,run?32:0,2);cdxbinary::put(b,240,2);cdxbinary::put(b,0,2);
            }
            return b+caption+"2";
        };
        for(bool unicodeFirst:{false,true}){
            auto cdx=root;
            if(unicodeFirst)cdxbinary::field(cdx,0x709,styled(expected));
            cdxbinary::field(cdx,0x700,styled("???"));
            if(!unicodeFirst)cdxbinary::field(cdx,0x709,styled(expected));
            cdx.append(6,0);reset();put(cdxbinary::format(),cdx.data(),cdx.size());
            require(shortcut('V',kModControl)&&s.selected.size()==1,"paste external CDX text");
            auto runs=s.doc.runs(s.selected.front().id);
            require(runs.size()==2&&runs[0].utf8==expected&&runs[1].utf8=="2"&&(runs[1].flags&kSubscript),"CDX Unicode and byte-indexed subscript");
        }
    }
    // Switch face, size and script between adjacent multibyte runs. Verify
    // document runs on paste and after persistence in both editable formats.
    {
        const char* fonts[]={"宋体","Times New Roman","Arial","微软雅黑","Consolas","黑体"};
        struct Span {const char* text;int font,face,size;uint16_t flags;};
        const Span spans[]={
            {"硫酸根 SO",0,0,14,0},{"4",1,32,9,kSubscript},{"2−",2,64,11,kSuperscript},
            {" 与 ",3,0,13,0},{"13",4,65,10,kSuperscript|kBold},{"CH",5,2,16,kItalic},
            {"3",3,36,8,kSubscript|kUnderline},{"；Fe",1,0,12,0},{"3+",0,66,10,kSuperscript|kItalic}
        };
        std::ostringstream xml;xml<<"<CDXML><fonttable>";
        for(int i=0;i<6;++i)xml<<"<font id='"<<i+3<<"' charset='utf-8' name='"<<fonts[i]<<"'/>";
        xml<<"</fonttable><page id='1'><t id='2' p='60 70'>";
        for(const auto& span:spans)xml<<"<s font='"<<span.font+3<<"' face='"<<span.face<<"' size='"<<span.size<<"'>"<<span.text<<"</s>";
        xml<<"</t></page></CDXML>";
        std::string cdx,why;require(cdxbinary::fromXml(xml.str(),cdx,why),"encode mixed-font clipboard");
        reset();put(cdxbinary::format(),cdx.data(),cdx.size());
        require(shortcut('V',kModControl)&&s.selected.size()==1,"paste mixed-font CDX");
        auto checkSpans=[&](Session& doc){
            auto refs=doc.all();require(refs.size()==1&&refs.front().kind==ObjectKind::Text,"one editable mixed-font caption");
            const auto& runs=doc.doc.runs(refs.front().id);
            require(runs.size()==sizeof(spans)/sizeof(spans[0]),"retain all style boundaries");
            for(size_t i=0;i<runs.size();++i){
                const auto& span=spans[i];const auto& run=runs[i];
                require(run.utf8==span.text&&run.fontName==fonts[span.font]&&run.size==span.size&&run.flags==span.flags,"retain script, font and size on the correct characters");
            }
        };
        checkSpans(s);
        for(const char* name:{"/mixed-scripts.cdxml","/mixed-scripts.r62doc"}){
            std::string path=dir+name;require(s.save(path,path.find(".cdxml")!=std::string::npos).ok(),"save mixed-font caption");
            Session reopened;require(reopened.open(path).ok(),"reopen mixed-font caption");checkSpans(reopened);
        }
    }
    const int width=120,height=80;Bitmap sample(width,height,PixelFormat32bppARGB);
    {Graphics g(&sample);g.Clear(Color(0,0,0,0));SolidBrush fill(Color(255,30,150,210));g.FillRectangle(&fill,10,10,50,50);}
    UINT n=0,size=0;GetImageEncodersSize(&n,&size);std::vector<BYTE> codecs(size);auto enc=(ImageCodecInfo*)codecs.data();GetImageEncoders(n,size,enc);CLSID png={};bool found=false;for(UINT i=0;i<n;++i)if(wcscmp(enc[i].MimeType,L"image/png")==0){png=enc[i].Clsid;found=true;}require(found,"PNG encoder");
    clipboard_image::Stream stream;require(SUCCEEDED(CreateStreamOnHGlobal(nullptr,TRUE,&stream.value)),"PNG stream");require(sample.Save(stream.value,&png,nullptr)==Ok,"encode clipboard PNG");HGLOBAL memory=nullptr;GetHGlobalFromStream(stream.value,&memory);STATSTG stat={};stream.value->Stat(&stat,STATFLAG_NONAME);auto p=GlobalLock(memory);put(RegisterClipboardFormatW(L"PNG"),p,size_t(stat.cbSize.QuadPart));GlobalUnlock(memory);
    // A browser may publish a URL beside the picture: paste the picture.
    require(clipboard_image::openClipboard(canvas),"open mixed clipboard");const wchar_t url[]=L"https://example.invalid/image.png";studioio::put(CF_UNICODETEXT,url,sizeof(url));CloseClipboard();pasteCheck("PNG takes priority over its URL");
    s.selected=s.all();execute(Button("","","","@lockSelection"));
    require(!s.move(s.selected,Vec2(5,5)).ok(),"locked pasted image cannot move");
    require(s.save(dir+"/locked-image.cdxml",true).ok(),"export locked image");
    {Session opened;require(opened.open(dir+"/locked-image.cdxml").ok()&&opened.all().size()==1&&studio_lock::lockedTargets(opened.doc,opened.all(),true),"locked image reopens locked");}
    s.selected=s.all();execute(Button("","","","@unlockSelection"));
    auto refs=s.all();auto oldBounds=studioio::selectionBounds(s);auto beforeMove=s.doc.digest();require(s.move(refs,Vec2(32,18)).ok(),"move pasted image");s.selected=refs;auto bounds=studioio::selectionBounds(s);require(std::abs(bounds.min.x-oldBounds.min.x-32)<.01&&std::abs(bounds.min.y-oldBounds.min.y-18)<.01,"image movement matches gesture");auto moved=s.doc.digest();require(shortcut('Z',kModControl)&&s.doc.digest()==beforeMove,"undo move");require(shortcut('Y',kModControl)&&s.doc.digest()==moved,"redo move");
    auto matrix=selection::Affine2::scaling((bounds.min+bounds.max)*.5,1.4,1.4);
    require(s.submit(Command("图片缩放",kInvalidateGeometry,[refs,matrix](CommandContext& c){selection::transformObjects(c.document,refs,matrix,selection::TransformOptions());return CommandResult::success();}),"图片缩放").ok(),"resize pasted image");
    s.selected=refs;auto scaledBounds=studioio::selectionBounds(s);require(scaledBounds.max.x-scaledBounds.min.x>1.35*(bounds.max.x-bounds.min.x),"image rendering follows resize");
    const auto savedCorners=s.doc.paths().alive(refs[0].id)->points;
    require(s.save(dir+"/pasted-image.r62doc").ok(),"save native image");require(s.save(dir+"/pasted-image.cdxml",true).ok(),"save CDXML image");
    for(auto file:{"/pasted-image.r62doc","/pasted-image.cdxml"}){Session loaded;require(loaded.open(dir+file).ok()&&loaded.all().size()==1,"reopen embedded image");auto corners=loaded.doc.paths().alive(loaded.all()[0].id)->points;for(size_t i=0;i<4;++i)require(core::length(corners[i]-savedCorners[i])<.001,"resized image corners roundtrip");bool rendered=false;for(auto& primitive:loaded.scene.primitives())if(primitive.text.compare(0,10,"CDXML-EMF:")==0){auto image=embedded::metafile(primitive.text.substr(10));require(image!=nullptr,"reload image pixels");Bitmap preview(width,height,PixelFormat32bppARGB);Graphics g(&preview);g.Clear(Color(0,0,0,0));g.DrawImage(image,Rect(0,0,width,height));Color transparent,color;preview.GetPixel(100,65,&transparent);preview.GetPixel(25,25,&color);require(transparent.GetA()==0&&color.GetA()>240&&color.GetB()>150,"PNG colors and transparency roundtrip");rendered=true;}require(rendered,"embedded image scene");}
    s.selected.clear();s.fit();screenshot(dir+"/pasted-image.png",false,false);
    // Exercise both orientation conventions and the common opaque 32-bit DIB.
    for(int orientation:{1,-1}){std::vector<BYTE> dib(sizeof(BITMAPINFOHEADER)+width*height*4,0);BITMAPINFOHEADER header={};header.biSize=sizeof(header);header.biWidth=width;header.biHeight=height*orientation;header.biPlanes=1;header.biBitCount=32;memcpy(dib.data(),&header,sizeof(header));for(int y=0;y<height;++y)for(int x=0;x<width;++x){auto offset=sizeof(header)+(y*width+x)*4;dib[offset]=BYTE(y<height/2?200:30);dib[offset+2]=BYTE(y<height/2?30:200);}put(CF_DIB,dib.data(),dib.size());auto decoded=clipboard_image::decode(canvas);require(decoded!=nullptr,"DIB decoder");Color top;decoded->GetPixel(0,0,&top);require(top.GetA()==255&&top.GetB()==(orientation>0?30:200),"DIB orientation and reserved alpha");pasteCheck("paste DIB");}
    {std::vector<BYTE> dib(sizeof(BITMAPV5HEADER)+width*height*4,0);BITMAPV5HEADER header={};header.bV5Size=sizeof(header);header.bV5Width=width;header.bV5Height=-height;header.bV5Planes=1;header.bV5BitCount=32;header.bV5Compression=BI_BITFIELDS;header.bV5RedMask=0xff0000;header.bV5GreenMask=0xff00;header.bV5BlueMask=0xff;header.bV5AlphaMask=0xff000000;memcpy(dib.data(),&header,sizeof(header));dib[sizeof(header)]=200;dib[sizeof(header)+3]=128;put(CF_DIBV5,dib.data(),dib.size());auto decoded=clipboard_image::decode(canvas);Color color;require(decoded&&decoded->GetPixel(0,0,&color)==Ok&&color.GetA()==128,"DIBV5 alpha");pasteCheck("paste DIBV5");}
    {HBITMAP bitmap=nullptr;require(sample.GetHBITMAP(Color::White,&bitmap)==Ok,"HBITMAP fixture");require(clipboard_image::openClipboard(canvas),"bitmap clipboard");EmptyClipboard();require(SetClipboardData(CF_BITMAP,bitmap)!=nullptr,"publish HBITMAP");CloseClipboard();pasteCheck("paste HBITMAP");}
    // Our native clipboard wins over the image preview it may also contain.
    reset();ObjectId atom;s.doc.addAtom(Vec2(),8,&atom);s.refresh();s.selected=s.all();require(studioio::copy(s,canvas,false).ok(),"native clipboard copy");auto chemical=studioio::paste(s,canvas);require(chemical.ok()&&s.doc.stats().aliveAtoms==2&&s.doc.paths().size()==0,"chemical paste stays editable");
    std::ofstream(dir+"/clipboard-checks.json")<<"{\"passed\":true,\"ctrl_y_redo\":true,\"ctrl_shift_z\":true,\"png\":true,\"dib\":true,\"dib_v5_alpha\":true,\"bitmap\":true,\"image_move_undo_redo\":true,\"native_cdxml_roundtrip\":true,\"transparency\":true,\"chemical_priority\":true}";
    s.dirty=false;PostMessageW(h,WM_CLOSE,0,0);
}
