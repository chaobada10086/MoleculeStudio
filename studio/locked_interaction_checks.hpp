#pragma once
static void checkLockedInteractions(App& app,const std::string& dir){
    auto& s=app.s;
    auto require=[](bool condition,const char* text){if(!condition)throw std::runtime_error(text);};
    auto prefs=app.interfacePath();
    wchar_t saved[8];GetPrivateProfileStringW(L"Canvas",L"HideLockedDeleteWarning",L"",saved,8,prefs.c_str());
    struct Restore{std::wstring path,value;~Restore(){WritePrivateProfileStringW(L"Canvas",L"HideLockedDeleteWarning",value.empty()?nullptr:value.c_str(),path.c_str());}} restore{prefs,saved};
    WritePrivateProfileStringW(L"Canvas",L"HideLockedDeleteWarning",L"0",prefs.c_str());
    s.cancel();s.doc=Document();ObjectId a,b,c,bond;
    s.doc.addAtom(Vec2(-30,0),6,&a);s.doc.addAtom(Vec2(),6,&b);s.doc.addAtom(Vec2(30,15),8,&c);
    s.doc.addBond(a,b,&bond);s.doc.addBond(b,c,&bond);s.refresh();
    ObjectRef locked(ObjectKind::Atom,a),free(ObjectKind::Atom,c);
    s.selected={locked};app.execute(Button("","","","@lockSelection"));
    auto digest=s.doc.digest();auto cursor=s.history.cursor();
    s.selected={locked,free};app.switchTab(2);app.ribbonCompact=true;app.layout();
    SetPropW(app.h,L"LockedPromptSeen",nullptr);
    SetTimer(app.h,477,30,[](HWND owner,UINT,UINT_PTR timer,DWORD){
        HWND dialog=GetLastActivePopup(GetAncestor(owner,GA_ROOT));
        if(!dialog||dialog==owner||dialog==GetAncestor(owner,GA_ROOT))return;
        wchar_t cls[64];GetClassNameW(dialog,cls,64);if(wcscmp(cls,L"#32770"))return;
        KillTimer(owner,timer);SetPropW(owner,L"LockedPromptSeen",(HANDLE)1);
        SendMessageW(dialog,TDM_CLICK_VERIFICATION,TRUE,0);PostMessageW(dialog,TDM_CLICK_BUTTON,IDOK,0);
    });
    SendMessageW(app.canvas,WM_KEYDOWN,VK_DELETE,0);
    KillTimer(app.h,477);require(RemovePropW(app.h,L"LockedPromptSeen")!=nullptr,"locked deletion prompt displayed");
    require(app.lockWarningHidden()&&app.ribbonTab==0&&app.ribbonVisible,"checkbox persisted and home visible");
    auto unchanged=[&](){require(s.doc.digest()==digest&&s.history.cursor()==cursor,"lock preserves document and history");};
    unchanged();require(s.selected==std::vector<ObjectRef>({locked,free}),"mixed selection preserved");
    bool shown=false;for(const auto& group:app.groups)for(const auto& item:group.items)if(item.cmd=="@unlockSelection")shown=item.r.X>=0&&item.r.GetRight()<=app.width/app.scale;
    require(shown&&app.unlockFlash==4,"unlock target visible and flashing");
    for(int i=0;i<4;++i)SendMessageW(app.h,WM_TIMER,412,0);require(!app.unlockFlash,"two flashes ended");
    app.execute(Button("ctxDelete","","","@delete"));unchanged();
    require(app.lockBadge&&IsWindowVisible(app.lockBadge),"suppressed delete shows lock badge");
    auto until=GetTickCount64()+1400;while(IsWindowVisible(app.lockBadge)&&GetTickCount64()<until){MSG m;while(PeekMessageW(&m,nullptr,0,0,PM_REMOVE)){TranslateMessage(&m);DispatchMessageW(&m);}Sleep(8);}
    require(!IsWindowVisible(app.lockBadge),"lock badge expired");
    app.execute(Button("","","","@nudge",VK_RIGHT));unchanged();require(IsWindowVisible(app.lockBadge),"keyboard move shows lock badge");
    app.execute(Button("","","","@cut"));unchanged();
    app.execute(Button("","","","chooseEdittingTool_Eraser"));unchanged();
    auto point=[&](Vec2 p){auto q=s.view().toDevice(p);return MAKELPARAM(int(std::lround(q.x)),int(std::lround(q.y)));};
    auto drag=[&](Vec2 from,Vec2 to){
        SendMessageW(app.canvas,WM_LBUTTONDOWN,MK_LBUTTON,point(from));
        SendMessageW(app.canvas,WM_MOUSEMOVE,MK_LBUTTON,point(to));
        require(!app.movePreviewPending&&!s.objectDragActive()&&!app.transformDragging,"locked mouse gesture has no moving preview");
        UpdateWindow(app.canvas);unchanged();SendMessageW(app.canvas,WM_LBUTTONUP,0,point(to));unchanged();
    };
    auto view=s.view();view.center=Vec2();view.scale=4;s.setView(view);s.activateCommand("chooseSelectionTool_Marquee");
    s.selected={locked};drag(Vec2(-30,0),Vec2(-16,14));require(s.selected==std::vector<ObjectRef>({locked}),"single drag preserves selection");
    s.selected={locked,free};drag(Vec2(30,15),Vec2(43,28));require(s.selected==std::vector<ObjectRef>({locked,free}),"mixed drag preserves selection");
    auto old=s.view();SendMessageW(app.canvas,WM_MBUTTONDOWN,MK_MBUTTON,MAKELPARAM(100,100));
    SendMessageW(app.canvas,WM_MOUSEMOVE,MK_MBUTTON,MAKELPARAM(130,120));SendMessageW(app.canvas,WM_MBUTTONUP,0,MAKELPARAM(130,120));
    require(length(s.view().center-old.center)>0,"panning works with locked selection");
    POINT screen={120,110};ClientToScreen(app.canvas,&screen);auto previousScale=s.view().scale;
    SendMessageW(app.canvas,WM_MOUSEWHEEL,MAKEWPARAM(0,WHEEL_DELTA),MAKELPARAM(screen.x,screen.y));
    require(s.view().scale!=previousScale,"zoom works with locked selection");unchanged();
    s.selected.clear();s.activateCommand("chooseEdittingTool_Eraser");
    SendMessageW(app.canvas,WM_LBUTTONDOWN,MK_LBUTTON,point(Vec2(-38,-8)));
    SendMessageW(app.canvas,WM_MOUSEMOVE,MK_LBUTTON,point(Vec2(38,23)));
    SendMessageW(app.canvas,WM_LBUTTONUP,0,point(Vec2(38,23)));unchanged();require(s.selected.empty(),"eraser marquee preserves empty selection");
    s.selected={locked,free};app.execute(Button("","","","@unlockSelection"));app.execute(Button("","","","@delete"));
    require(!s.doc.atoms().alive(a)&&!s.doc.atoms().alive(c),"unlocked selection deletes normally");
    // Atoms and standalone texts occupy independent ID spaces. Deleting from
    // either one must preserve the other, including rich runs through undo/redo.
    s.cancel();s.doc=Document();ObjectId atom,caption;
    s.doc.addAtom(Vec2(),6,&atom);s.doc.addText(Vec2(20,30),14,"caption",&caption);
    require(atom==caption,"distinct object types share fixture ID");
    auto runs=s.doc.runs(caption);runs[0].fontName="Arial";runs[0].flags=1;
    auto extra=runs[0];extra.utf8=" 正文";extra.flags=2;runs.push_back(extra);
    s.doc.setRuns(caption,runs);s.refresh();
    auto text=ObjectRef(ObjectKind::Text,caption);
    s.selected={{ObjectKind::Atom,atom}};app.execute(Button("","","","@delete"));
    require(!s.doc.atoms().alive(atom)&&s.doc.runs(caption)==runs,"structure deletion preserves rich caption");
    require(s.undo().ok()&&s.doc.atoms().alive(atom)&&s.doc.runs(caption)==runs,"undo structure deletion");
    require(s.undo(true).ok()&&!s.doc.atoms().alive(atom)&&s.doc.runs(caption)==runs,"redo structure deletion");
    s.selected={text};app.execute(Button("","","","@lockSelection"));
    require(!s.move({text},Vec2(1,0)).ok(),"locked text cannot move");
    require(!s.submit(commands::deleteObjects({text}),"delete").ok(),"locked text cannot be deleted");
    s.selected={text};app.execute(Button("","","","@unlockSelection"));app.execute(Button("","","","@delete"));
    require(!s.doc.texts().alive(caption)&&s.undo().ok()&&s.doc.runs(caption)==runs,"undo text deletion restores every run");
    std::ofstream(dir+"/lock-interactions.txt")<<"PASS: native warning, persistent checkbox, two pulses, temporary lock badge, guarded deletion and cut, keyboard move, exact and mixed drag without preview, pan, zoom, eraser marquee, unlock.";
}
