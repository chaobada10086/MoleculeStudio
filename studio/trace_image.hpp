Error App::traceImage(const std::string& file,bool mono){
    std::string result;status="正在提取矢量轮廓 · Esc 取消";invalidate(false);UpdateWindow(h);
    if(!chemservice::run(h,(mono?"mono\n":"color\n")+file,"text/plain","text/plain","trace_image",&result))
        return Error(ErrorCode::IoError,result);
    std::istringstream in(result);int count;double w,hgt;
    auto bad=Error(ErrorCode::ParseError,"描图数据无效");
    if(!(in>>count>>w>>hgt)||count<1||count>5000||!(w>0&&w<=500&&hgt>0&&hgt<=500))return bad;
    auto paths=std::make_shared<std::vector<PathRecord>>();size_t total=0;
    auto origin=s.view().center-Vec2(w/2,hgt/2);
    for(int i=0;i<count;++i){
        PathRecord p;int n;
        if(!(in>>p.fillRGBA>>n)||n<3||(total+=n)>200000)return bad;
        p.fillEnabled=true;p.closed=true;p.style.colorRGBA=p.fillRGBA;p.style.width=.06;
        for(int j=0;j<n;++j){
            double x,y;int k;
            if(!(in>>x>>y>>k)||!(std::abs(x)<2000&&std::abs(y)<2000)||k<0||k>1)return bad;
            p.points.push_back(origin+Vec2(x,y));p.pointKind.push_back(k);
        }
        paths->push_back(std::move(p));
    }
    auto refs=std::make_shared<std::vector<ObjectRef>>();
    auto e=s.submit(Command("矢量描图",kInvalidateGeometry|kInvalidateAppearance,[paths,refs](CommandContext& c){
        refs->clear();int z=1;
        for(auto& p:c.document.paths().records())if(p.isAlive())
            if(auto v=static_cast<const Document&>(c.document).extensions(ObjectRef(ObjectKind::Path,p.id)).findValue("studio.z"))z=std::max(z,std::min(1000000,std::atoi(v->c_str()))+1);
        for(auto& p:*paths){ObjectId id;auto e=c.document.addPath(p,&id);if(!e.ok())return CommandResult::fail(e.code,e.message);
            refs->emplace_back(ObjectKind::Path,id);c.document.extensions(refs->back()).set("studio.z",std::to_string(z++));}
        return CommandResult::success();
    }),"矢量描图");
    if(e.ok()){s.activateCommand("chooseSelectionTool_Marquee");s.selected=*refs;s.fit();auto caption=studio_i18n::tr(L"可编辑路径：%d · Ctrl+Z 撤销");auto marker=caption.find(L"%d");if(marker!=std::wstring::npos)caption.replace(marker,2,std::to_wstring(count));status=U(caption);invalidate();}
    return e;
}
void App::traceMenu(){
    HMENU menu=CreatePopupMenu();POINT pos;GetCursorPos(&pos);
    studio_i18n::appendMenu(menu,MF_STRING,1,L"彩色描图…");studio_i18n::appendMenu(menu,MF_STRING,2,L"黑白线稿…");
    int mode=TrackPopupMenu(menu,TPM_RETURNCMD,pos.x,pos.y,0,h,nullptr);DestroyMenu(menu);if(!mode)return;
    wchar_t name[32768]={};OPENFILENAMEW f={};f.lStructSize=sizeof(f);f.hwndOwner=h;f.lpstrFile=name;f.nMaxFile=32768;
    const auto title=studio_i18n::tr(L"矢量描图");f.lpstrTitle=title.c_str();f.lpstrFilter=L"图片\0*.png;*.jpg;*.jpeg;*.bmp;*.webp\0";f.Flags=OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR;
    if(studio_i18n::openFileName(&f)){auto e=traceImage(U(name),mode==2);if(!e.ok())studio_i18n::messageBox(h,W(e.message).c_str(),L"描图未完成",MB_OK);}
}
