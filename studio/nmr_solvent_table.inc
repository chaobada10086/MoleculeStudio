// Included in NmrDialog. The lookup never changes prediction settings.
static std::wstring solventSearchKey(std::wstring s){
    std::wstring out;
    for(wchar_t c:s){
        if(c==L' '||c==L'-')continue;
        if(c>=L'₀'&&c<=L'₉')c=L'0'+(c-L'₀');
        out+=wchar_t(towlower(c));
    }
    return out;
}
static INT_PTR CALLBACK solventTableProc(HWND h,UINT msg,WPARAM w,LPARAM l){
    static const wchar_t* media[]={
        L"CDCl3   氘代氯仿",L"DMSO-d6   氘代二甲基亚砜",L"CD3OD   氘代甲醇",
        L"Acetone-d6   氘代丙酮",L"CD2Cl2   氘代二氯甲烷",L"C6D6   氘代苯",
        L"CD3CN   氘代乙腈",L"D2O   重水",L"THF-d8   氘代四氢呋喃",
        L"Toluene-d8   氘代甲苯",L"C6D5Cl   氘代氯苯",L"TFE-d3   氘代三氟乙醇",L"DMF-d7   氘代二甲基甲酰胺"};
    struct Signal { int medium,carbon; const wchar_t *name,*alias,*ppm,*group,*mult,*source; };
    static const Signal rows[]={
        #include "nmr_solvent_data.inc"
    };
    HWND box=GetDlgItem(h,901),list=GetDlgItem(h,905);
    int medium=-1;
    if(msg==WM_INITDIALOG){
        for(auto name:media)SendMessageW(box,CB_ADDSTRING,0,LPARAM(name));
        medium=l==11?12:std::max(0,int(l)-1);
        SendMessageW(box,CB_SETCURSEL,medium,0);
        SendDlgItemMessageW(h,902,EM_SETCUEBANNER,TRUE,LPARAM(L"例如   乙酸乙酯、EtOAc、DCM、3.33"));
        ListView_SetExtendedListViewStyle(list,LVS_EX_FULLROWSELECT|LVS_EX_DOUBLEBUFFER|LVS_EX_GRIDLINES);
        const wchar_t* headers[]={L"物质 / 缩写",L"英文名",L"核种",L"δ (ppm)",L"基团",L"裂分 / J",L"来源"};
        int widths[]={24,24,7,13,13,12,7};
        RECT r;GetClientRect(list,&r);
        int usable=int(r.right)-GetSystemMetricsForDpi(SM_CXVSCROLL,GetDpiForWindow(h))-4;
        for(int i=0;i<7;++i){
            LVCOLUMNW col={};col.mask=LVCF_TEXT|LVCF_WIDTH;
            col.pszText=const_cast<wchar_t*>(headers[i]);col.cx=usable*widths[i]/100;
            SendMessageW(list,LVM_INSERTCOLUMNW,i,LPARAM(&col));
        }
    }else if(msg==WM_COMMAND){
        int id=LOWORD(w),event=HIWORD(w);
        if(id==IDCANCEL){EndDialog(h,0);return TRUE;}
        if(id==903){SetDlgItemTextW(h,902,L"");SetFocus(GetDlgItem(h,902));return TRUE;}
        if(id==901&&event==CBN_SELCHANGE)medium=int(SendMessageW(box,CB_GETCURSEL,0,0));
        else if(!(id==901&&event==CBN_EDITCHANGE)&&!(id==902&&event==EN_CHANGE))return FALSE;
    }else return FALSE;
    wchar_t text[256]={};GetWindowTextW(box,text,256);
    if(medium<0){
        auto key=solventSearchKey(text);
        for(int i=0;i<13&&!key.empty();++i){
            auto label=solventSearchKey(media[i]);
            if(label==key){medium=i;break;}
            if(label.find(key)!=std::wstring::npos)medium=medium==-1?i:-2;
        }
    }
    GetDlgItemTextW(h,902,text,256);
    auto query=solventSearchKey(text);
    SendMessageW(list,WM_SETREDRAW,FALSE,0);ListView_DeleteAllItems(list);
    int count=0,hits=0;
    for(const auto& row:rows){
        if(row.medium!=medium)continue;
        bool self=wcscmp(row.name,L"solvent")==0;
        if(!self&&!query.empty()&&solventSearchKey(std::wstring(row.alias)+L"/"+row.name+L"/"+row.ppm).find(query)==std::wstring::npos)continue;
        if(!self)++hits;
        const wchar_t* cells[]={self?L"溶剂自身峰":row.alias,self?media[medium]:row.name,row.carbon?L"¹³C":L"¹H",row.ppm,row.group,row.mult,row.source};
        LVITEMW item={};item.mask=LVIF_TEXT;item.iItem=count++;
        for(int i=0;i<7;++i){
            item.iSubItem=i;item.pszText=const_cast<wchar_t*>(cells[i]);
            SendMessageW(list,i?LVM_SETITEMTEXTW:LVM_INSERTITEMW,item.iItem,LPARAM(&item));
        }
    }
    SendMessageW(list,WM_SETREDRAW,TRUE,0);InvalidateRect(list,nullptr,TRUE);
    std::wstring info=medium<0?L"请从列表选择氘代溶剂，或输入完整名称。":
        std::wstring(media[medium])+L"     ·     "+(hits?std::to_wstring(hits)+L" 条匹配信号":L"该溶剂下未查到匹配数据")
        +(medium==12?L"     ·     仅收录溶剂自身峰和水峰":L"");
    SetDlgItemTextW(h,904,info.c_str());
    if(msg==WM_INITDIALOG){SetFocus(GetDlgItem(h,902));return FALSE;}
    return TRUE;
}
