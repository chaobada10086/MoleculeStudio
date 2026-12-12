#pragma once
#include "engine/table_layout.hpp"
struct StudioTableEditor {
    enum ControlId : int {
        kGrid = 1,
        kCommitBtn = 2,
        kPasteBtn = 3,
        kDoneBtn = 4,
        kEdit = 6,
        kAddRowBtn = 7,
        kDelRowBtn = 8,
        kAddColBtn = 9,
        kDelColBtn = 10,
        kRowSpaceBtn = 11,
        kInsertRowBtn = 12,
        kInsertColBtn = 13,
        kMergeBtn = 14,
        kAlignLeftBtn = 15,
        kAlignCenterBtn = 16,
        kAlignRightBtn = 17,
        kHeaderToggleBtn = 18,
        kCancelBtn = 19,
    };
    static constexpr double kDefaultRowHeight = 24.0;
    static constexpr float columnScale = 1.65f, rowScale = 1.45f;
    static constexpr float kRowHeaderW = 40.f, kColHeaderH = 32.f;

    HWND hwnd=0,grid=0,edit=0,owner=0,addRowBtn=0,delRowBtn=0,addColBtn=0,delColBtn=0,rowSpaceBtn=0;
    HWND insertRowBtn=0,insertColBtn=0,mergeBtn=0,alignLeftBtn=0,alignCenterBtn=0,alignRightBtn=0,headerToggleBtn=0,pasteBtn=0,commitBtn=0,cancelBtn=0,doneBtn=0;
    HFONT font=0;
    Session* session=nullptr;DocumentId document=0;ObjectId table=kInvalidObjectId;
    uint32_t r0=0,c0=0,r1=0,c1=0;int scrollX=0,scrollY=0;float scale=1;
    bool dragging=false,loading=false,imeComposing=false,editFocused=false;
    HWND hoveredBtn=nullptr;
    std::wstring errorNotice;
    std::map<std::pair<uint32_t,uint32_t>,uint8_t> pendingAlign;
    bool compactToolbar=false;
    int toolbarBottomY=96;
    SizeF gridContent;
    RectF addressRect,formulaBoxRect,alignLabelRect,alignTrackRect,headerLabelRect,footerTextRect,gridFrameRect;
    float sep1X=0,sep2X=0;
    std::function<void()> changed;

    ~StudioTableEditor(){if(IsWindow(hwnd))DestroyWindow(hwnd);if(font)DeleteObject(font);}
    bool data(r62::graphics::TableData* out)const{bool used=false;return session&&session->doc.id()==document&&r62::graphics::readTable(session->doc,table,out,&used).ok();}
    bool valid()const{r62::graphics::TableData d;return data(&d);}
    bool isLinkedChargeTable()const{return session&&session->doc.id()==document&&static_cast<const Document&>(session->doc).extensions({ObjectKind::Table,table}).findValue("studio.chargeTable")!=nullptr;}
    bool isLockedTable()const{return session&&session->doc.id()==document&&static_cast<const Document&>(session->doc).extensions({ObjectKind::Table,table}).findValue("pst.attr.MoleculeStudioLocked")!=nullptr;}
    bool isHeaderRowEnabled()const{return session&&session->doc.id()==document&&r62::graphics::tableHeaderRow(session->doc,table);}
    void bounds(uint32_t& top,uint32_t& left,uint32_t& bottom,uint32_t& right)const{top=std::min(r0,r1);left=std::min(c0,c1);bottom=std::max(r0,r1);right=std::max(c0,c1);}

    static std::string colName(uint32_t col){
        std::string out;uint32_t n=col+1;
        while(n>0){--n;out.insert(out.begin(),char('A'+(n%26)));n/=26;}
        return out;
    }
    static std::string cellAddress(uint32_t row,uint32_t col){return colName(col)+std::to_string(row+1);}
    static std::string toEditNewlines(const std::string& s){
        std::string out;out.reserve(s.size());
        for(size_t i=0;i<s.size();++i){if(s[i]=='\r')continue;if(s[i]=='\n')out+="\r\n";else out+=s[i];}
        return out;
    }
    static std::string fromEditNewlines(const std::string& s){
        std::string out;out.reserve(s.size());
        for(char ch:s)if(ch!='\r')out+=ch;
        return out;
    }
    static std::wstring formatOneDecimal(double v){
        int tenths=int(std::lround(v*10.0));
        return std::to_wstring(tenths/10)+L"."+std::to_wstring(std::abs(tenths%10));
    }
    double currentRowSpacingMultiplier(const r62::graphics::TableData& d)const{
        uint32_t top,left,bottom,right;bounds(top,left,bottom,right);
        double h=top<d.grid.rowHeights.size()?d.grid.rowHeights[top]:kDefaultRowHeight;
        return std::max(0.5,h/kDefaultRowHeight);
    }
    uint8_t currentCellAlign(const r62::graphics::TableData& d)const{
        uint32_t rr=r1,cc=c1;
        for(const auto& m:d.grid.merged)if(rr>=m.row&&rr<m.row+m.rowSpan&&cc>=m.column&&cc<m.column+m.columnSpan){rr=m.row;cc=m.column;break;}
        if(auto cell=d.at(rr,cc)){
            if(cell->kind==r62::graphics::CellKind::Text)if(auto t=session->doc.texts().alive(cell->text))return t->format.align;
        }
        auto it=pendingAlign.find({rr,cc});
        return it!=pendingAlign.end()?it->second:0;
    }
    bool activeCellMerged(const r62::graphics::TableData& d)const{
        uint32_t top,left,bottom,right;bounds(top,left,bottom,right);
        for(const auto& m:d.grid.merged){
            if(r1>=m.row&&r1<m.row+m.rowSpan&&c1>=m.column&&c1<m.column+m.columnSpan){
                bool exactOrSingle=(top==bottom&&left==right)||
                    (top==m.row&&left==m.column&&bottom==m.row+m.rowSpan-1&&right==m.column+m.columnSpan-1);
                if(exactOrSingle)return true;
            }
        }
        return false;
    }
    bool canMergeSelection(const r62::graphics::TableData& d)const{
        uint32_t top,left,bottom,right;bounds(top,left,bottom,right);
        if(top==bottom&&left==right)return false;
        for(const auto& m:d.grid.merged){
            if(top<m.row+m.rowSpan&&bottom+1>m.row&&left<m.column+m.columnSpan&&right+1>m.column)return false;
        }
        return true;
    }
    bool cellEditable(uint32_t row,uint32_t col)const{
        if(isLockedTable())return false;
        if(!isLinkedChargeTable())return true;
        return row>0&&(col==0||col==3||(row==1&&col==4));
    }

    void refresh(){
        r62::graphics::TableData d;
        if(!data(&d)){if(IsWindow(hwnd))ShowWindow(hwnd,SW_HIDE);return;}
        r0=std::min(r0,d.grid.rows()-1);r1=std::min(r1,d.grid.rows()-1);
        c0=std::min(c0,d.grid.columns()-1);c1=std::min(c1,d.grid.columns()-1);
        if(IsWindow(hwnd)){
            const SizeF nextSize(columnEdges(d,false).back(),rowEdges(d).back());
            if(!gridContent.Equals(nextSize)){gridContent=nextSize;layout();}
            loading=true;
            const bool linked=isLinkedChargeTable();
            const bool locked=isLockedTable();
            const bool canStruct=!linked&&!locked;
            const bool editable=cellEditable(r1,c1);
            uint32_t top,left,bottom,right;bounds(top,left,bottom,right);
            const bool isMerged=activeCellMerged(d);
            const bool canMerge=canMergeSelection(d);

            SendMessageW(edit,EM_SETREADONLY,!editable,0);
            EnableWindow(insertRowBtn,canStruct&&d.grid.rows()<100);
            EnableWindow(addRowBtn,canStruct&&d.grid.rows()<100);
            EnableWindow(insertColBtn,canStruct&&d.grid.columns()<30);
            EnableWindow(addColBtn,canStruct&&d.grid.columns()<30);
            EnableWindow(delRowBtn,canStruct&&(bottom-top+1)<d.grid.rows());
            EnableWindow(delColBtn,canStruct&&(right-left+1)<d.grid.columns());
            EnableWindow(mergeBtn,canStruct&&(isMerged||canMerge));
            EnableWindow(alignLeftBtn,!locked);
            EnableWindow(alignCenterBtn,!locked);
            EnableWindow(alignRightBtn,!locked);
            EnableWindow(rowSpaceBtn,!locked);
            EnableWindow(headerToggleBtn,canStruct);
            EnableWindow(pasteBtn,canStruct);
            EnableWindow(commitBtn,editable);

            studio_i18n::setWindowText(mergeBtn,isMerged?L"拆分单元格":L"合并单元格");
            studio_i18n::setWindowText(rowSpaceBtn,(L"行间距 "+formatOneDecimal(currentRowSpacingMultiplier(d))).c_str());

            std::string text;r62::graphics::cellText(session->doc,table,r1,c1,&text,nullptr);
            studio_i18n::setWindowText(edit,W(toEditNewlines(text)).c_str());
            loading=false;

            std::wstring title=L"表格编辑 · "+std::to_wstring(d.grid.rows())+L" 行 × "+std::to_wstring(d.grid.columns())+L" 列";
            studio_i18n::setWindowText(hwnd,title.c_str());

            InvalidateRect(hwnd,nullptr,FALSE);
            for(HWND b:{insertRowBtn,insertColBtn,delRowBtn,delColBtn,mergeBtn,alignLeftBtn,alignCenterBtn,alignRightBtn,rowSpaceBtn,headerToggleBtn,pasteBtn,commitBtn,addColBtn,addRowBtn,cancelBtn,doneBtn})
                if(b)InvalidateRect(b,nullptr,FALSE);
            InvalidateRect(grid,nullptr,FALSE);
        }
        if(changed)changed();
    }

    template<class F> bool submit(const std::string& title,F fn){
        if(!valid())return false;
        auto id=table;
        auto e=session->submit(Command(title,kInvalidateStructure|kInvalidateGeometry|kInvalidateAppearance,[id,fn](CommandContext& ctx){
            auto error=fn(ctx.document,id);
            return error.ok()?CommandResult::success():CommandResult::fail(error.code,error.message);
        }),title);
        if(!e.ok()){
            errorNotice=W(e.message);
            session->status=e.message;
            if(IsWindow(hwnd))InvalidateRect(hwnd,nullptr,FALSE);
            return false;
        }
        errorNotice.clear();
        refresh();
        return true;
    }

    void attach(Session* value,ObjectId id,uint32_t row=0,uint32_t column=0){
        if(session!=value||!value||document!=value->doc.id()||table!=id){pendingAlign.clear();errorNotice.clear();}
        session=value;document=value?value->doc.id():0;table=id;r0=r1=row;c0=c1=column;scrollX=scrollY=0;refresh();
    }

    bool commit(){
        if(!IsWindow(edit)||!valid())return false;
        if(!cellEditable(r1,c1))return true;
        auto value=fromEditNewlines(U(AiWindow::controlText(edit)));
        std::string old;r62::graphics::cellText(session->doc,table,r1,c1,&old,nullptr);
        if(old==value)return true;
        auto row=r1,column=c1;
        r62::graphics::TableData d;data(&d);
        auto cell=d.at(row,column);
        double size=cell&&cell->kind==r62::graphics::CellKind::Text?session->doc.texts().get(cell->text)->size:10;
        int pending=-1;
        auto it=pendingAlign.find({row,column});
        if(it!=pendingAlign.end())pending=int(it->second);
        bool ok=submit("编辑单元格",[value,row,column,size,pending](Document& doc,ObjectId id)->Error{
            auto e=r62::graphics::setCellText(doc,id,row,column,value,size);
            if(!e.ok())return e;
            if(pending>=0){
                r62::graphics::TableData updated;bool used=false;
                if(r62::graphics::readTable(doc,id,&updated,&used).ok()){
                    auto c=updated.at(row,column);
                    if(c&&c->kind==r62::graphics::CellKind::Text){
                        auto fmt=doc.texts().get(c->text)->format;
                        fmt.align=uint8_t(pending);
                        e=doc.setTextFormat(c->text,fmt);
                        if(!e.ok())return e;
                    }
                }
            }
            return Error();
        });
        if(ok&&pending>=0)pendingAlign.erase({row,column});
        return ok;
    }

    void discardEdit(){errorNotice.clear();refresh();}

    void ensureVisible(uint32_t row,uint32_t col){
        if(!IsWindow(grid))return;
        r62::graphics::TableData d;if(!data(&d))return;
        row=std::min(row,d.grid.rows()-1);col=std::min(col,d.grid.columns()-1);
        auto xs=columnEdges(d),ys=rowEdges(d);
        RECT rc;GetClientRect(grid,&rc);
        float vw=rc.right/scale,vh=rc.bottom/scale;
        float x0=xs[col],x1=xs[col+1],y0=ys[row],y1=ys[row+1];
        if(x0-scrollX<kRowHeaderW)scrollX=std::max(0,int(x0-kRowHeaderW));
        else if(x1-scrollX>vw)scrollX=std::max(0,int(x1-vw+8));
        if(y0-scrollY<kColHeaderH)scrollY=std::max(0,int(y0-kColHeaderH));
        else if(y1-scrollY>vh)scrollY=std::max(0,int(y1-vh+8));
    }

    void navigate(int dx,int dy,bool extend=false){
        if(IsWindowVisible(hwnd)&&!commit())return;
        r62::graphics::TableData d;if(!data(&d))return;
        int row=int(r1)+dy,column=int(c1)+dx;
        if(!extend){
            if(column>=int(d.grid.columns())){column=0;++row;}
            if(column<0){column=int(d.grid.columns())-1;--row;}
        }
        r1=uint32_t(std::max(0,std::min(int(d.grid.rows())-1,row)));
        c1=uint32_t(std::max(0,std::min(int(d.grid.columns())-1,column)));
        if(!extend){r0=r1;c0=c1;}
        ensureVisible(r1,c1);
        refresh();
    }

    bool apply(const std::string& op,double value=0,double innerWidth=0){
        if(IsWindowVisible(hwnd)&&!commit())return false;
        r62::graphics::TableData d;if(!data(&d))return false;
        uint32_t top,left,bottom,right;bounds(top,left,bottom,right);
        if(op=="left"||op=="center"||op=="right"){
            uint8_t alignVal=op=="left"?0:op=="center"?1:2;
            bool hasText=false;
            for(uint32_t row=top;row<=bottom;++row)for(uint32_t col=left;col<=right;++col){
                if(r62::graphics::coveredCell(d.grid,row,col))continue;
                auto cell=d.at(row,col);
                if(cell&&cell->kind==r62::graphics::CellKind::Text)hasText=true;
                else pendingAlign[{row,col}]=alignVal;
            }
            if(!hasText){errorNotice.clear();refresh();return true;}
        }
        bool structural=(op=="rowAbove"||op=="rowBelow"||op=="colLeft"||op=="colRight"||op=="deleteRows"||op=="deleteCols"||op=="merge"||op=="split"||op=="deleteTable");
        bool applied=submit("表格："+op,[=](Document& doc,ObjectId id)->Error{using namespace r62::graphics;TableData current;bool used=false;auto e=readTable(doc,id,&current,&used);if(!e.ok())return e;
            if(op=="rowAbove"||op=="rowBelow")return insertRow(doc,id,op=="rowAbove"?top:bottom+1,current.grid.rowHeights[top]);
            if(op=="colLeft"||op=="colRight")return insertColumn(doc,id,op=="colLeft"?left:right+1,current.grid.columnWidths[left]);
            if(op=="deleteRows"){if(bottom-top+1>=current.grid.rows())return Error(ErrorCode::InvalidArgument,"请使用删除表格，至少保留一行");for(int row=int(bottom);row>=int(top);--row){e=deleteRow(doc,id,uint32_t(row));if(!e.ok())return e;}return Error();}
            if(op=="deleteCols"){if(right-left+1>=current.grid.columns())return Error(ErrorCode::InvalidArgument,"请使用删除表格，至少保留一列");for(int col=int(right);col>=int(left);--col){e=deleteColumn(doc,id,uint32_t(col));if(!e.ok())return e;}return Error();}
            if(op=="deleteTable"){for(auto cell:current.cells)if(cell.kind==CellKind::Text&&doc.texts().alive(cell.text)){e=doc.removeObject(ObjectRef(ObjectKind::Text,cell.text));if(!e.ok())return e;}return doc.removeObject(ObjectRef(ObjectKind::Table,id));}
            if(op=="merge")return mergeCells(doc,id,top,left,bottom-top+1,right-left+1);
            if(op=="split")return splitCell(doc,id,r1,c1);
            if(op=="headerRow"){
                doc.noteTouchedExtensions(ObjectRef(ObjectKind::Table,id),false);
                doc.extensions(ObjectRef(ObjectKind::Table,id)).set("studio.table.headerRow",value>0.5?"1":"0");
                return Error();
            }
            if(op=="rowHeight"||op=="equalRows"){double height=value;if(op=="equalRows"){height=0;for(uint32_t row=top;row<=bottom;++row)height+=current.grid.rowHeights[row];height/=bottom-top+1;}for(uint32_t row=top;row<=bottom;++row)current.grid.rowHeights[row]=height;current.grid.frame.max.y=current.grid.frame.min.y+current.grid.totalHeight();return writeTable(doc,id,current);}
            if(op=="colWidth"||op=="equalCols"){double width=value;if(op=="equalCols"){width=0;for(uint32_t col=left;col<=right;++col)width+=current.grid.columnWidths[col];width/=right-left+1;}for(uint32_t col=left;col<=right;++col)current.grid.columnWidths[col]=width;current.grid.frame.max.x=current.grid.frame.min.x+current.grid.totalWidth();return writeTable(doc,id,current);}
            if(op=="grid"||op=="three"||op=="outer"||op=="none"||op=="horizontal"){
                doc.noteTouchedExtensions(ObjectRef(ObjectKind::Table,id),false);doc.extensions(ObjectRef(ObjectKind::Table,id)).set("studio.table.style",op);current.grid.borders.outer=op=="none"?TableBorderStyle::None:TableBorderStyle::Thin;current.grid.borders.inner=(op=="none"||op=="outer")?TableBorderStyle::None:TableBorderStyle::Thin;
                if(op=="three"&&current.grid.rows()<2)return Error(ErrorCode::InvalidArgument,"三线表需要至少两行：表头和数据行");
                if(op=="three")for(uint32_t col=0;col<current.grid.columns();++col){auto cell=current.at(0,col);if(cell->kind==CellKind::Text){auto fmt=doc.texts().get(cell->text)->format;fmt.flags|=kBold;e=doc.setTextFormat(cell->text,fmt);if(!e.ok())return e;}}
                return writeTable(doc,id,current);
            }
            if(op=="threeWidths"){current.grid.threeOuterWidth=value;current.grid.borderWidth=innerWidth;return writeTable(doc,id,current);}
            if(op=="borderWidth")return setTableBorderWidth(doc,id,value);
            if(op=="autoFit"){
                for(uint32_t col=0;col<current.grid.columns();++col){double width=36;for(uint32_t row=0;row<current.grid.rows();++row){auto cell=current.at(row,col);if(cell->kind!=CellKind::Text||coveredCell(current.grid,row,col))continue;bool merged=false;for(auto m:current.grid.merged)if(m.row==row&&m.column==col&&m.columnSpan>1)merged=true;if(merged)continue;auto text=doc.plainText(cell->text);double units=0,line=0;for(unsigned char c:text){if(c=='\n'){units=std::max(units,line);line=0;}else if((c&0xc0)!=0x80)line+=c>=0xe0?1.0:.65;}units=std::max(units,line);width=std::max(width,units*doc.texts().get(cell->text)->size+10);}current.grid.columnWidths[col]=std::min(400.,width);}
                for(uint32_t row=0;row<current.grid.rows();++row){double height=22;for(uint32_t col=0;col<current.grid.columns();++col){auto cell=current.at(row,col);if(cell->kind==CellKind::Text){auto text=doc.plainText(cell->text);height=std::max(height,doc.texts().get(cell->text)->size*(1+1.25*std::count(text.begin(),text.end(),'\n'))+8);}}current.grid.rowHeights[row]=height;}
                current.grid.frame.max=current.grid.frame.min+Vec2(current.grid.totalWidth(),current.grid.totalHeight());return writeTable(doc,id,current);
            }
            for(uint32_t row=top;row<=bottom;++row)for(uint32_t col=left;col<=right;++col){auto cell=current.at(row,col);if(coveredCell(current.grid,row,col))continue;
                if(op=="clear"){e=clearCell(doc,id,row,col);if(!e.ok())return e;continue;}if(cell->kind!=CellKind::Text)continue;
                if(op=="fontSize"){e=doc.setTextSize(cell->text,value);if(!e.ok())return e;}
                else if(op=="left"||op=="center"||op=="right"||op=="bold"){auto fmt=doc.texts().get(cell->text)->format;if(op=="bold")fmt.flags^=kBold;else{fmt.align=op=="left"?0:op=="center"?1:2;cell->textOffset.x=0;}e=doc.setTextFormat(cell->text,fmt);if(!e.ok())return e;}
                else if(op=="top"||op=="middle"||op=="bottom"){doc.noteTouchedExtensions(ObjectRef(ObjectKind::Text,cell->text),false);doc.extensions(ObjectRef(ObjectKind::Text,cell->text)).set("studio.cell.valign",op);cell->textOffset.y=0;}
            }if(op=="clear")return Error();return writeTable(doc,id,current);
        });
        if(applied&&structural)pendingAlign.clear();
        return applied;
    }

    bool applyRowSpacingPreset(double multiplier){
        double target=std::max(12.0,std::min(240.0,kDefaultRowHeight*multiplier));
        return apply("rowHeight",target);
    }
    bool toggleHeaderRow(){
        if(!valid()||isLinkedChargeTable()||isLockedTable())return false;
        return apply("headerRow",isHeaderRowEnabled()?0.0:1.0);
    }
    bool toggleMergeSplit(){
        r62::graphics::TableData d;if(!data(&d))return false;
        return apply(activeCellMerged(d)?"split":"merge");
    }

    bool paste(const std::wstring& value){
        if(isLinkedChargeTable()||isLockedTable()){
            errorNotice=isLockedTable()?L"表格已锁定，请先解锁":L"投料表结构与关联结构绑定，不能多行粘贴";
            if(IsWindow(hwnd))InvalidateRect(hwnd,nullptr,FALSE);
            return false;
        }
        if(value.size()>100000)return false;std::vector<std::vector<std::string>> rows(1);std::wstring cell;
        for(size_t i=0;i<=value.size();++i){wchar_t ch=i==value.size()?L'\n':value[i];if(ch==L'\r')continue;if(ch==L'\t'||ch==L'\n'){rows.back().push_back(U(cell));cell.clear();if(ch==L'\n'&&i<value.size()-1)rows.push_back({});}else cell+=ch;}
        while(!rows.empty()&&rows.back().empty())rows.pop_back();if(rows.empty())return false;size_t cols=0;for(auto& row:rows)cols=std::max(cols,row.size());auto row=r1,col=c1;
        if(row+rows.size()>100||col+cols>30){errorNotice=L"粘贴范围最多 100 行、30 列";if(IsWindow(hwnd))InvalidateRect(hwnd,nullptr,FALSE);return false;}
        return submit("粘贴表格内容",[rows,cols,row,col](Document& doc,ObjectId id)->Error{using namespace r62::graphics;TableData data;bool used=false;auto e=readTable(doc,id,&data,&used);if(!e.ok())return e;
            for(auto m:data.grid.merged)if(row<m.row+m.rowSpan&&row+rows.size()>m.row&&col<m.column+m.columnSpan&&col+cols>m.column)return Error(ErrorCode::InvalidArgument,"粘贴区域含合并单元格，请先拆分");
            while(data.grid.rows()<row+rows.size()){e=insertRow(doc,id,data.grid.rows(),kDefaultRowHeight);if(!e.ok())return e;readTable(doc,id,&data,&used);}
            while(data.grid.columns()<col+cols){e=insertColumn(doc,id,data.grid.columns(),64);if(!e.ok())return e;readTable(doc,id,&data,&used);}
            for(size_t r=0;r<rows.size();++r)for(size_t c=0;c<rows[r].size();++c){e=setCellText(doc,id,row+uint32_t(r),col+uint32_t(c),rows[r][c],10);if(!e.ok())return e;}return Error();
        });
    }
    void pasteClipboard(){
        if(!OpenClipboard(hwnd))return;
        std::wstring value;
        if(auto memory=GetClipboardData(CF_UNICODETEXT)){auto text=(const wchar_t*)GlobalLock(memory);if(text){value=text;GlobalUnlock(memory);}}
        CloseClipboard();
        if(!value.empty())paste(value);
    }
    void selectAll(){
        if(IsWindowVisible(hwnd)&&!commit())return;
        r62::graphics::TableData d;
        if(data(&d)){r0=c0=0;r1=d.grid.rows()-1;c1=d.grid.columns()-1;refresh();}
    }
    void addRowAtBottom(){
        if(IsWindowVisible(hwnd)&&!commit())return;
        r62::graphics::TableData d;if(!data(&d))return;
        uint32_t prevRows=d.grid.rows();
        r0=r1=prevRows-1;
        if(apply("rowBelow")){r0=r1=prevRows;ensureVisible(r1,c1);refresh();}
    }
    void deleteSelectedRows(){apply("deleteRows");}
    void addColumnAtRight(){
        if(IsWindowVisible(hwnd)&&!commit())return;
        r62::graphics::TableData d;if(!data(&d))return;
        uint32_t prevCols=d.grid.columns();
        c0=c1=prevCols-1;
        if(apply("colRight")){c0=c1=prevCols;ensureVisible(r1,c1);refresh();}
    }
    void deleteSelectedColumns(){apply("deleteCols");}
    void threeWidthsDialog(HWND parent){
        r62::graphics::TableData d;if(!data(&d))return;
        double inner=d.grid.borderWidth>0?d.grid.borderWidth:.6;
        double outer=d.grid.threeOuterWidth>0?d.grid.threeOuterWidth:2*inner;
        if(NumberDialog::show(parent,L"三线表",L"顶线与底线宽度 (pt)",outer,&outer,.1,12)&&
           NumberDialog::show(parent,L"三线表",L"表头分隔线宽度 (pt)",inner,&inner,.1,6))apply("threeWidths",outer,inner);
    }
    void rowSpacingDialog(){
        if(IsWindowVisible(hwnd)&&!commit())return;
        r62::graphics::TableData d;if(!data(&d))return;
        uint32_t top,left,bottom,right;bounds(top,left,bottom,right);
        double value=d.grid.rowHeights[top];
        if(NumberDialog::show(hwnd,L"行间距",L"行高（pt）",value,&value,12,240))apply("rowHeight",value);
    }
    void showInsertRowMenu(){
        if(!IsWindowEnabled(insertRowBtn))return;
        if(!commit())return;
        HMENU menu=CreatePopupMenu();
        studio_i18n::appendMenu(menu,MF_STRING,1,L"上方插入行");
        studio_i18n::appendMenu(menu,MF_STRING,2,L"下方插入行");
        RECT rc;GetWindowRect(insertRowBtn,&rc);
        int choice=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_LEFTALIGN|TPM_TOPALIGN,rc.left,rc.bottom+2,0,hwnd,nullptr);
        DestroyMenu(menu);
        if(choice==1)apply("rowAbove");else if(choice==2)apply("rowBelow");
    }
    void showInsertColMenu(){
        if(!IsWindowEnabled(insertColBtn))return;
        if(!commit())return;
        HMENU menu=CreatePopupMenu();
        studio_i18n::appendMenu(menu,MF_STRING,1,L"左侧插入列");
        studio_i18n::appendMenu(menu,MF_STRING,2,L"右侧插入列");
        RECT rc;GetWindowRect(insertColBtn,&rc);
        int choice=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_LEFTALIGN|TPM_TOPALIGN,rc.left,rc.bottom+2,0,hwnd,nullptr);
        DestroyMenu(menu);
        if(choice==1)apply("colLeft");else if(choice==2)apply("colRight");
    }
    void showRowSpacingMenu(){
        if(!IsWindowEnabled(rowSpaceBtn))return;
        if(!commit())return;
        r62::graphics::TableData d;if(!data(&d))return;
        double mult=currentRowSpacingMultiplier(d);
        HMENU menu=CreatePopupMenu();
        const double presets[4]={1.0,1.2,1.5,2.0};
        const wchar_t* labels[4]={L"1.0 倍（24 pt）",L"1.2 倍（28.8 pt）",L"1.5 倍（36 pt）",L"2.0 倍（48 pt）"};
        for(int i=0;i<4;++i){
            UINT flags=MF_STRING|(std::abs(mult-presets[i])<0.05?MF_CHECKED:0);
            studio_i18n::appendMenu(menu,flags,UINT_PTR(i+1),labels[i]);
        }
        studio_i18n::appendMenu(menu,MF_SEPARATOR,0,0);
        studio_i18n::appendMenu(menu,MF_STRING,10,L"自定义行高…");
        RECT rc;GetWindowRect(rowSpaceBtn,&rc);
        int choice=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_LEFTALIGN|TPM_TOPALIGN,rc.left,rc.bottom+2,0,hwnd,nullptr);
        DestroyMenu(menu);
        if(choice>=1&&choice<=4)applyRowSpacingPreset(presets[choice-1]);
        else if(choice==10)rowSpacingDialog();
    }
    void copySelection(){
        r62::graphics::TableData d;if(!data(&d))return;uint32_t top,left,bottom,right;bounds(top,left,bottom,right);std::wstring out;
        for(uint32_t row=top;row<=bottom;++row){for(uint32_t col=left;col<=right;++col){std::string text;r62::graphics::cellText(session->doc,table,row,col,&text,nullptr);if(col>left)out+=L'\t';out+=W(text);}if(row<bottom)out+=L"\r\n";}
        if(!OpenClipboard(hwnd))return;EmptyClipboard();size_t bytes=(out.size()+1)*sizeof(wchar_t);HGLOBAL memory=GlobalAlloc(GMEM_MOVEABLE,bytes);if(memory){void* p=GlobalLock(memory);if(p){memcpy(p,out.c_str(),bytes);GlobalUnlock(memory);SetClipboardData(CF_UNICODETEXT,memory);}}CloseClipboard();
    }
    bool isThreeLine() const {return r62::graphics::tableStyle(session->doc,table)=="three";}
    void appendStyleConversion(HMENU menu) const {
        r62::graphics::TableData current;
        if(!data(&current))return;
        const bool three=isThreeLine();
        const auto& tableInfo=static_cast<const Document&>(session->doc).extensions({ObjectKind::Table,table});
        const bool enabled=(three||current.grid.rows()>=2)&&!tableInfo.findValue("pst.attr.MoleculeStudioLocked");
        studio_i18n::appendMenu(menu,MF_STRING|(enabled?MF_ENABLED:MF_GRAYED),contextmenu::convertTableStyle,
            three?L"转换为普通表格":L"转换为三线表");
    }
    bool toggleStyle(){return valid()&&apply(isThreeLine()?"grid":"three");}
    void contextMenu(POINT screen){
        if(!commit())return;r62::graphics::TableData d;if(!data(&d))return;
        HMENU menu=CreatePopupMenu();
        const bool canStruct=!isLinkedChargeTable()&&!isLockedTable();
        uint32_t top,left,bottom,right;bounds(top,left,bottom,right);
        studio_i18n::appendMenu(menu,MF_STRING|(canStruct&&d.grid.rows()<100?0:MF_GRAYED),1,L"上方插入行");
        studio_i18n::appendMenu(menu,MF_STRING|(canStruct&&d.grid.rows()<100?0:MF_GRAYED),2,L"下方插入行");
        studio_i18n::appendMenu(menu,MF_STRING|(canStruct&&(bottom-top+1)<d.grid.rows()?0:MF_GRAYED),3,L"删除所选行");
        studio_i18n::appendMenu(menu,MF_SEPARATOR,0,0);
        studio_i18n::appendMenu(menu,MF_STRING|(canStruct&&d.grid.columns()<30?0:MF_GRAYED),4,L"左侧插入列");
        studio_i18n::appendMenu(menu,MF_STRING|(canStruct&&d.grid.columns()<30?0:MF_GRAYED),5,L"右侧插入列");
        studio_i18n::appendMenu(menu,MF_STRING|(canStruct&&(right-left+1)<d.grid.columns()?0:MF_GRAYED),6,L"删除所选列");
        studio_i18n::appendMenu(menu,MF_SEPARATOR,0,0);
        const bool isMerged=activeCellMerged(d);
        studio_i18n::appendMenu(menu,MF_STRING|(canStruct&&(isMerged||canMergeSelection(d))?0:MF_GRAYED),10,isMerged?L"拆分单元格":L"合并单元格");
        studio_i18n::appendMenu(menu,MF_STRING|(!isLockedTable()?0:MF_GRAYED),7,L"行间距…");
        studio_i18n::appendMenu(menu,MF_STRING,8,L"复制所选单元格");
        studio_i18n::appendMenu(menu,MF_STRING|(canStruct?0:MF_GRAYED),9,L"粘贴多行多列");
        appendStyleConversion(menu);
        int choice=contextmenu::show(contextmenu::TableEditor,menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,screen.x,screen.y,0,hwnd,0);DestroyMenu(menu);
        if(choice==1)apply("rowAbove");else if(choice==2)apply("rowBelow");else if(choice==3)apply("deleteRows");
        else if(choice==4)apply("colLeft");else if(choice==5)apply("colRight");else if(choice==6)apply("deleteCols");
        else if(choice==7)rowSpacingDialog();else if(choice==8)copySelection();else if(choice==9)pasteClipboard();
        else if(choice==10)toggleMergeSplit();else if(choice==contextmenu::convertTableStyle)toggleStyle();
    }

    void updateFont(){
        HFONT previous=font;
        font=CreateFontW(-int(14.5f*scale),0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Microsoft YaHei UI");
        if(edit)studio_i18n::sendMessage(edit,WM_SETFONT,(WPARAM)font,TRUE);
        if(previous)DeleteObject(previous);
    }

    void layout(){
        RECT rc;GetClientRect(hwnd,&rc);
        int w=int(rc.right/scale),h=int(rc.bottom/scale);
        auto move=[&](HWND c,float x,float y,float width,float height){
            if(c)MoveWindow(c,int(std::lround(x*scale)),int(std::lround(y*scale)),int(std::lround(width*scale)),int(std::lround(height*scale)),TRUE);
        };

        const float headerH=48.f;
        compactToolbar=w<930;
        const float row1Y=headerH+9.f,btnH=30.f;
        float x=16.f;
        move(insertRowBtn,x,row1Y,80.f,btnH);x+=80.f;
        move(insertColBtn,x,row1Y,80.f,btnH);x+=80.f;
        move(delRowBtn,x,row1Y,68.f,btnH);x+=68.f;
        move(delColBtn,x,row1Y,68.f,btnH);x+=68.f;

        sep1X=x+8.f;x+=17.f;
        move(mergeBtn,x,row1Y,96.f,btnH);x+=96.f+10.f;
        alignLabelRect=RectF(x,row1Y,30.f,btnH);x+=32.f;
        alignTrackRect=RectF(x,row1Y,88.f,btnH);
        move(alignLeftBtn,x+2.f,row1Y+2.f,28.f,btnH-4.f);
        move(alignCenterBtn,x+30.f,row1Y+2.f,28.f,btnH-4.f);
        move(alignRightBtn,x+58.f,row1Y+2.f,28.f,btnH-4.f);
        x+=88.f;

        float row2Y=compactToolbar?(row1Y+btnH+8.f):row1Y;
        float x2=compactToolbar?16.f:(x+17.f);
        sep2X=compactToolbar?0.f:(x+8.f);

        move(rowSpaceBtn,x2,row2Y,92.f,btnH);x2+=92.f+12.f;
        headerLabelRect=RectF(x2,row2Y,32.f,btnH);x2+=34.f;
        move(headerToggleBtn,x2,row2Y+4.f,38.f,22.f);x2+=38.f;

        const float pasteW=152.f;
        float pasteX=std::max(x2+10.f,float(w)-16.f-pasteW);
        move(pasteBtn,pasteX,row2Y,pasteW,btnH);

        toolbarBottomY=int(row2Y+btnH+10.f);

        const float formulaY=float(toolbarBottomY)+12.f,formulaH=40.f;
        addressRect=RectF(16.f,formulaY,56.f,formulaH);
        formulaBoxRect=RectF(82.f,formulaY,std::max(160.f,float(w)-98.f),formulaH);
        const float commitW=92.f;
        move(edit,formulaBoxRect.X+10.f,formulaBoxRect.Y+8.f,std::max(60.f,formulaBoxRect.Width-commitW-18.f),formulaH-16.f);
        move(commitBtn,formulaBoxRect.GetRight()-commitW-6.f,formulaBoxRect.Y+6.f,commitW,formulaH-12.f);

        const float footerH=54.f;
        const float footerY=float(h)-footerH;
        const float gridY=formulaY+formulaH+12.f;
        const float addColW=46.f,addColGap=10.f;
        const float addRowH=34.f,addRowGap=10.f;
        const float gridW=std::max(220.f,float(w)-32.f-addColW-addColGap);
        const float maxGridH=std::max(96.f,footerY-12.f-gridY-addRowH-addRowGap);
        const float horizontalBar=gridContent.Width>gridW-2.f
            ? GetSystemMetricsForDpi(SM_CYHSCROLL,UINT(std::lround(scale*96.f)))/scale : 0.f;
        const float gridH=gridContent.Height>0.f
            ? std::min(maxGridH,std::max(96.f,gridContent.Height+horizontalBar+3.f)) : maxGridH;
        gridFrameRect=RectF(16.f,gridY,gridW,gridH);
        move(grid,gridFrameRect.X+1.f,gridFrameRect.Y+1.f,gridFrameRect.Width-2.f,gridFrameRect.Height-2.f);

        move(addColBtn,gridFrameRect.GetRight()+addColGap,gridFrameRect.Y+kColHeaderH,addColW,std::max(44.f,gridFrameRect.Height-kColHeaderH));
        move(addRowBtn,gridFrameRect.X+kRowHeaderW,gridFrameRect.GetBottom()+addRowGap,std::max(120.f,gridFrameRect.Width-kRowHeaderW),addRowH);

        const float doneW=74.f,cancelW=74.f,btnY=footerY+11.f;
        move(doneBtn,float(w)-16.f-doneW,btnY,doneW,32.f);
        move(cancelBtn,float(w)-16.f-doneW-10.f-cancelW,btnY,cancelW,32.f);
        footerTextRect=RectF(18.f,footerY,std::max(120.f,float(w)-16.f-doneW-10.f-cancelW-28.f),footerH);
        InvalidateRect(hwnd,nullptr,FALSE);
    }

    void show(HWND parent){
        if(valid()&&isLockedTable()){session->status="请先解锁选中的表格";return;}
        owner=parent;
        if(!IsWindow(hwnd)){
            scale=GetDpiForWindow(parent)/96.f;
            WNDCLASSW wc={};wc.lpfnWndProc=proc;wc.hInstance=GetModuleHandleW(0);wc.hCursor=LoadCursorW(0,MAKEINTRESOURCEW(32512));wc.lpszClassName=L"MoleculeStudioTableEditor";RegisterClassW(&wc);
            wc.style=CS_DBLCLKS;wc.lpfnWndProc=gridProc;wc.lpszClassName=L"MoleculeStudioTableGrid";RegisterClassW(&wc);
            hwnd=studio_i18n::createWindowEx(WS_EX_TOOLWINDOW,L"MoleculeStudioTableEditor",L"表格编辑",WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,CW_USEDEFAULT,CW_USEDEFAULT,int(960*scale),int(620*scale),parent,0,GetModuleHandleW(0),this);
            grid=studio_i18n::createWindowEx(0,L"MoleculeStudioTableGrid",L"",WS_CHILD|WS_VISIBLE|WS_TABSTOP|WS_HSCROLL|WS_VSCROLL,0,0,10,10,hwnd,(HMENU)kGrid,GetModuleHandleW(0),this);
            edit=studio_i18n::createWindowEx(0,L"EDIT",L"",WS_CHILD|WS_VISIBLE|WS_TABSTOP|ES_MULTILINE|ES_AUTOVSCROLL|ES_WANTRETURN,0,0,10,10,hwnd,(HMENU)kEdit,GetModuleHandleW(0),0);
            studio_i18n::sendMessage(edit,EM_SETLIMITTEXT,10000,0);
            SetWindowSubclass(edit,entryProc,1,(DWORD_PTR)this);

            auto makeBtn=[&](int id,const wchar_t* label){
                HWND b=studio_i18n::createWindowEx(0,L"BUTTON",label,WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_OWNERDRAW,0,0,10,10,hwnd,(HMENU)INT_PTR(id),GetModuleHandleW(0),0);
                SetWindowSubclass(b,btnHoverProc,1,(DWORD_PTR)this);
                return b;
            };
            insertRowBtn=makeBtn(kInsertRowBtn,L"插入行");
            insertColBtn=makeBtn(kInsertColBtn,L"插入列");
            delRowBtn=makeBtn(kDelRowBtn,L"删除行");
            delColBtn=makeBtn(kDelColBtn,L"删除列");
            mergeBtn=makeBtn(kMergeBtn,L"合并单元格");
            alignLeftBtn=makeBtn(kAlignLeftBtn,L"左对齐");
            alignCenterBtn=makeBtn(kAlignCenterBtn,L"居中对齐");
            alignRightBtn=makeBtn(kAlignRightBtn,L"右对齐");
            rowSpaceBtn=makeBtn(kRowSpaceBtn,L"行间距 1.0");
            headerToggleBtn=makeBtn(kHeaderToggleBtn,L"表头");
            pasteBtn=makeBtn(kPasteBtn,L"粘贴多行多列");
            commitBtn=makeBtn(kCommitBtn,L"应用文字");
            addColBtn=makeBtn(kAddColBtn,L"+ 列");
            addRowBtn=makeBtn(kAddRowBtn,L"+ 添加行");
            cancelBtn=makeBtn(kCancelBtn,L"取消");
            doneBtn=makeBtn(kDoneBtn,L"完成");

            updateFont();
            layout();
        }
        errorNotice.clear();
        refresh();
        if(!IsWindowVisible(hwnd)){
            MONITORINFO mi={sizeof(mi)};RECT r;GetWindowRect(hwnd,&r);
            if(GetMonitorInfoW(MonitorFromWindow(parent,MONITOR_DEFAULTTONEAREST),&mi))
                SetWindowPos(hwnd,0,(mi.rcWork.left+mi.rcWork.right-r.right+r.left)/2,(mi.rcWork.top+mi.rcWork.bottom-r.bottom+r.top)/2,0,0,SWP_NOSIZE|SWP_NOZORDER);
        }
        ShowWindow(hwnd,SW_SHOWNORMAL);SetForegroundWindow(hwnd);SetFocus(grid);
    }

    static LRESULT CALLBACK btnHoverProc(HWND h,UINT m,WPARAM wp,LPARAM lp,UINT_PTR,DWORD_PTR value){
        auto a=(StudioTableEditor*)value;
        if(m==WM_MOUSEMOVE&&a->hoveredBtn!=h){
            a->hoveredBtn=h;
            TRACKMOUSEEVENT tme={sizeof(tme),TME_LEAVE,h,0};TrackMouseEvent(&tme);
            InvalidateRect(h,nullptr,FALSE);
        }else if(m==WM_MOUSELEAVE&&a->hoveredBtn==h){
            a->hoveredBtn=nullptr;
            InvalidateRect(h,nullptr,FALSE);
        }
        return DefSubclassProc(h,m,wp,lp);
    }

    static LRESULT CALLBACK entryProc(HWND h,UINT m,WPARAM wp,LPARAM lp,UINT_PTR,DWORD_PTR value){
        auto a=(StudioTableEditor*)value;
        if(m==WM_GETDLGCODE)return DLGC_WANTTAB|DLGC_WANTCHARS|DLGC_WANTMESSAGE;
        if(m==WM_IME_STARTCOMPOSITION){a->imeComposing=true;}
        if(m==WM_IME_ENDCOMPOSITION){a->imeComposing=false;}
        if(!a->imeComposing){
            if(m==WM_KEYDOWN&&wp==VK_TAB){a->navigate(GetKeyState(VK_SHIFT)<0?-1:1,0);SetFocus(a->grid);return 0;}
            if(m==WM_KEYDOWN&&wp==VK_RETURN&&GetKeyState(VK_CONTROL)<0){a->commit();SetFocus(a->grid);return 0;}
            if(m==WM_CHAR&&wp==0x0A&&GetKeyState(VK_CONTROL)<0)return 0;
            if(m==WM_KEYDOWN&&wp==VK_ESCAPE){a->discardEdit();SetFocus(a->grid);return 0;}
            if(m==WM_KEYDOWN&&wp=='A'&&GetKeyState(VK_CONTROL)<0){SendMessageW(h,EM_SETSEL,0,-1);return 0;}
        }
        return DefSubclassProc(h,m,wp,lp);
    }

    static void addPartialRoundPath(GraphicsPath& p,RectF r,float rad,bool tl,bool tr,bool br,bool bl){
        float d=rad*2.f;
        if(tl)p.AddArc(r.X,r.Y,d,d,180,90);else p.AddLine(r.X,r.Y,r.X,r.Y);
        if(tr)p.AddArc(r.GetRight()-d,r.Y,d,d,270,90);else p.AddLine(r.GetRight(),r.Y,r.GetRight(),r.Y);
        if(br)p.AddArc(r.GetRight()-d,r.GetBottom()-d,d,d,0,90);else p.AddLine(r.GetRight(),r.GetBottom(),r.GetRight(),r.GetBottom());
        if(bl)p.AddArc(r.X,r.GetBottom()-d,d,d,90,90);else p.AddLine(r.X,r.GetBottom(),r.X,r.GetBottom());
        p.CloseFigure();
    }

    void drawToolbarIcon(Graphics& g,int id,float x,float y,Color c)const{
        Pen p(c,1.35f);p.SetLineJoin(LineJoinRound);p.SetStartCap(LineCapRound);p.SetEndCap(LineCapRound);
        SolidBrush b(c);
        if(id==kInsertRowBtn){
            g.DrawLine(&p,x+1,y+3,x+11,y+3);g.DrawLine(&p,x+1,y+7.5f,x+11,y+7.5f);g.DrawLine(&p,x+1,y+12,x+8,y+12);
            g.DrawLine(&p,x+11.5f,y+10,x+11.5f,y+14);g.DrawLine(&p,x+9.5f,y+12,x+13.5f,y+12);
        }else if(id==kInsertColBtn){
            g.DrawLine(&p,x+3,y+1,x+3,y+12);g.DrawLine(&p,x+7.5f,y+1,x+7.5f,y+12);g.DrawLine(&p,x+12,y+1,x+12,y+8);
            g.DrawLine(&p,x+11.5f,y+10,x+11.5f,y+14);g.DrawLine(&p,x+9.5f,y+12,x+13.5f,y+12);
        }else if(id==kDelRowBtn){
            g.DrawLine(&p,x+1,y+3,x+11,y+3);g.DrawLine(&p,x+1,y+7.5f,x+11,y+7.5f);g.DrawLine(&p,x+1,y+12,x+7,y+12);
            g.DrawLine(&p,x+9.5f,y+10,x+13,y+13.5f);g.DrawLine(&p,x+13,y+10,x+9.5f,y+13.5f);
        }else if(id==kDelColBtn){
            g.DrawLine(&p,x+3,y+1,x+3,y+12);g.DrawLine(&p,x+7.5f,y+1,x+7.5f,y+12);g.DrawLine(&p,x+12,y+1,x+12,y+7);
            g.DrawLine(&p,x+9.5f,y+10,x+13,y+13.5f);g.DrawLine(&p,x+13,y+10,x+9.5f,y+13.5f);
        }else if(id==kMergeBtn){
            g.DrawRectangle(&p,x+1.f,y+2.f,12.f,10.f);
            g.DrawLine(&p,x+4,y+7,x+10,y+7);
            g.DrawLine(&p,x+5.5f,y+5.2f,x+4,y+7);g.DrawLine(&p,x+5.5f,y+8.8f,x+4,y+7);
            g.DrawLine(&p,x+8.5f,y+5.2f,x+10,y+7);g.DrawLine(&p,x+8.5f,y+8.8f,x+10,y+7);
        }else if(id==kPasteBtn){
            g.DrawRectangle(&p,x+2.f,y+3.f,10.f,11.f);
            g.DrawRectangle(&p,x+4.5f,y+1.f,5.f,3.f);
            g.DrawLine(&p,x+4.5f,y+7.5f,x+9.5f,y+7.5f);
            g.DrawLine(&p,x+4.5f,y+10.5f,x+8.5f,y+10.5f);
        }
    }

    void drawChevron(Graphics& g,float cx,float cy,Color c)const{
        SolidBrush b(c);
        PointF pts[3]={{cx-3.f,cy-1.5f},{cx+3.f,cy-1.5f},{cx,cy+2.f}};
        g.FillPolygon(&b,pts,3);
    }

    void paintButton(DRAWITEMSTRUCT* item)const{
        if(!item||item->CtlType!=ODT_BUTTON)return;
        const int id=int(item->CtlID);
        const bool disabled=(item->itemState&ODS_DISABLED)!=0;
        const bool pressed=(item->itemState&ODS_SELECTED)!=0;
        const bool hovered=(!disabled&&hoveredBtn==item->hwndItem);
        const float w=item->rcItem.right/scale,h=item->rcItem.bottom/scale;
        Bitmap buffer(std::max(1,int(item->rcItem.right)),std::max(1,int(item->rcItem.bottom)),PixelFormat32bppARGB);
        {
            Graphics g(&buffer);
            g.ScaleTransform(scale,scale);
            g.SetSmoothingMode(SmoothingModeAntiAlias);
            g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);

            const Color bgToolbar(255,250,251,252),bgWork(255,248,250,252),bgWhite(255,255,255,255);
            const Color blue(255,37,99,235),blueHover(255,29,78,216),blueSoft(255,239,246,255),blueBorder(255,147,197,253);
            const Color border(255,216,222,232),inkText(255,30,41,59),mutedText(255,100,116,139),disabledText(255,156,163,175);

            if(id==kDoneBtn){
                g.Clear(bgWhite);
                Color fill=disabled?Color(255,191,219,254):pressed?Color(255,30,64,175):hovered?blueHover:blue;
                roundbox(g,RectF(0.5f,0.5f,w-1.f,h-1.f),6.f,fill);
                txt(g,"完成",RectF(0,0,w,h),12.5f,bgWhite,true,true);
            }else if(id==kCancelBtn){
                g.Clear(bgWhite);
                Color fill=pressed?Color(255,226,232,240):hovered?Color(255,241,245,249):bgWhite;
                GraphicsPath p;studio_ui::roundPath(p,RectF(0.5f,0.5f,w-1.f,h-1.f),6.f);
                SolidBrush br(fill);g.FillPath(&br,&p);
                Pen pen(hovered?Color(255,180,192,208):border,1.f);g.DrawPath(&pen,&p);
                txt(g,"取消",RectF(0,0,w,h),12.5f,inkText,false,true);
            }else if(id==kAddRowBtn||id==kAddColBtn){
                g.Clear(bgWork);
                Color fill=disabled?Color(255,248,250,252):pressed?Color(255,219,234,254):hovered?blueSoft:bgWhite;
                Color dashColor=disabled?Color(255,220,226,234):hovered?blue:Color(255,196,204,216);
                Color fg=disabled?disabledText:hovered?blue:mutedText;
                GraphicsPath p;studio_ui::roundPath(p,RectF(1.f,1.f,w-2.f,h-2.f),7.f);
                SolidBrush br(fill);g.FillPath(&br,&p);
                Pen pen(dashColor,1.2f);pen.SetDashStyle(DashStyleDash);g.DrawPath(&pen,&p);
                if(id==kAddRowBtn){
                    txt(g,"+  添加行",RectF(0,0,w,h),12.5f,fg,false,true);
                }else{
                    float cy=h*0.5f;
                    txt(g,"+",RectF(0,cy-18.f,w,20.f),17.f,fg,false,true);
                    txt(g,"添加列",RectF(0,cy+2.f,w,16.f),10.f,fg,false,true);
                }
            }else if(id==kHeaderToggleBtn){
                g.Clear(bgToolbar);
                bool on=isHeaderRowEnabled();
                Color track=disabled?Color(255,226,232,240):on?(hovered?blueHover:blue):(hovered?Color(255,148,163,184):Color(255,203,213,225));
                roundbox(g,RectF(0.5f,0.5f,w-1.f,h-1.f),(h-1.f)*0.5f,track);
                float knob=h-5.f;
                float kx=on?(w-knob-2.5f):2.5f;
                SolidBrush kb(bgWhite);
                g.FillEllipse(&kb,kx,2.5f,knob,knob);
            }else if(id==kAlignLeftBtn||id==kAlignCenterBtn||id==kAlignRightBtn){
                g.Clear(Color(255,241,245,249));
                r62::graphics::TableData d;
                uint8_t cur=data(&d)?currentCellAlign(d):0;
                int mine=id==kAlignLeftBtn?0:id==kAlignCenterBtn?1:2;
                bool active=(cur==mine);
                if(active){
                    GraphicsPath p;studio_ui::roundPath(p,RectF(0.5f,0.5f,w-1.f,h-1.f),5.f);
                    SolidBrush br(bgWhite);g.FillPath(&br,&p);
                    Pen pen(Color(255,214,221,232),1.f);g.DrawPath(&pen,&p);
                }else if(hovered){
                    roundbox(g,RectF(0.5f,0.5f,w-1.f,h-1.f),5.f,Color(255,229,235,243));
                }
                Color ic=disabled?disabledText:active?inkText:mutedText;
                Pen pen(ic,1.5f);pen.SetStartCap(LineCapRound);pen.SetEndCap(LineCapRound);
                float cx=w*0.5f,cy=h*0.5f;
                auto drawBar=[&](float dy,float len){
                    float x0=mine==0?(cx-6.5f):mine==1?(cx-len*0.5f):(cx+6.5f-len);
                    g.DrawLine(&pen,x0,cy+dy,x0+len,cy+dy);
                };
                drawBar(-4.f,13.f);drawBar(0.f,9.f);drawBar(4.f,12.f);
            }else if(id==kCommitBtn){
                g.Clear(bgWhite);
                if(hovered||pressed)roundbox(g,RectF(0.5f,0.5f,w-1.f,h-1.f),5.f,pressed?Color(255,226,232,240):Color(255,241,245,249));
                Color ck=disabled?disabledText:hovered?blue:mutedText;
                Pen cp(ck,1.6f);cp.SetStartCap(LineCapRound);cp.SetEndCap(LineCapRound);cp.SetLineJoin(LineJoinRound);
                PointF pts[3]={{7.f,h*0.5f+0.5f},{11.f,h*0.5f+4.f},{18.f,h*0.5f-4.f}};
                g.DrawLines(&cp,pts,3);
                RectF cap(25.f,3.f,w-27.f,h-6.f);
                roundbox(g,cap,4.f,Color(255,241,245,249));
                txt(g,"Ctrl+Enter",cap,10.f,disabled?disabledText:mutedText,false,true);
            }else if(id==kInsertRowBtn||id==kInsertColBtn||id==kDelRowBtn||id==kDelColBtn){
                g.Clear(bgToolbar);
                bool leftEnd=(id==kInsertRowBtn),rightEnd=(id==kDelColBtn);
                Color fill=disabled?Color(255,248,250,252):pressed?Color(255,226,232,240):hovered?Color(255,241,245,249):bgWhite;
                Color fg=disabled?disabledText:inkText;
                GraphicsPath p;addPartialRoundPath(p,RectF(0.5f,0.5f,w-(rightEnd?1.f:0.f),h-1.f),6.f,leftEnd,rightEnd,rightEnd,leftEnd);
                SolidBrush br(fill);g.FillPath(&br,&p);
                Pen pen(border,1.f);g.DrawPath(&pen,&p);
                drawToolbarIcon(g,id,7.f,(h-14.f)*0.5f,disabled?disabledText:mutedText);
                const char* label=id==kInsertRowBtn?"插入行":id==kInsertColBtn?"插入列":id==kDelRowBtn?"删除行":"删除列";
                bool hasArrow=(id==kInsertRowBtn||id==kInsertColBtn);
                txt(g,label,RectF(23.f,0,w-(hasArrow?36.f:26.f),h),12.f,fg,false,false);
                if(hasArrow)drawChevron(g,w-10.f,h*0.5f,disabled?disabledText:mutedText);
            }else if(id==kMergeBtn){
                g.Clear(bgToolbar);
                r62::graphics::TableData d;bool isMerged=data(&d)&&activeCellMerged(d);
                Color fill=disabled?Color(255,248,250,252):pressed?Color(255,219,234,254):isMerged?blueSoft:hovered?Color(255,241,245,249):bgWhite;
                Color bdr=disabled?Color(255,226,232,240):isMerged?blueBorder:border;
                Color fg=disabled?disabledText:isMerged?blue:inkText;
                GraphicsPath p;studio_ui::roundPath(p,RectF(0.5f,0.5f,w-1.f,h-1.f),6.f);
                SolidBrush br(fill);g.FillPath(&br,&p);
                Pen pen(bdr,1.f);g.DrawPath(&pen,&p);
                drawToolbarIcon(g,kMergeBtn,8.f,(h-14.f)*0.5f,disabled?disabledText:isMerged?blue:mutedText);
                txt(g,isMerged?"拆分单元格":"合并单元格",RectF(25.f,0,w-28.f,h),12.f,fg,false,false);
            }else if(id==kRowSpaceBtn){
                g.Clear(bgToolbar);
                Color fill=disabled?Color(255,248,250,252):pressed?Color(255,226,232,240):hovered?Color(255,241,245,249):bgWhite;
                Color fg=disabled?disabledText:inkText;
                GraphicsPath p;studio_ui::roundPath(p,RectF(0.5f,0.5f,w-1.f,h-1.f),6.f);
                SolidBrush br(fill);g.FillPath(&br,&p);
                Pen pen(border,1.f);g.DrawPath(&pen,&p);
                r62::graphics::TableData d;
                std::string label="行间距 "+U(formatOneDecimal(data(&d)?currentRowSpacingMultiplier(d):1.0));
                txt(g,label,RectF(9.f,0,w-22.f,h),12.f,fg,false,false);
                drawChevron(g,w-11.f,h*0.5f,disabled?disabledText:mutedText);
            }else if(id==kPasteBtn){
                g.Clear(bgToolbar);
                Color fill=disabled?Color(255,248,250,252):pressed?Color(255,226,232,240):hovered?Color(255,241,245,249):bgWhite;
                Color fg=disabled?disabledText:inkText;
                GraphicsPath p;studio_ui::roundPath(p,RectF(0.5f,0.5f,w-1.f,h-1.f),6.f);
                SolidBrush br(fill);g.FillPath(&br,&p);
                Pen pen(border,1.f);g.DrawPath(&pen,&p);
                drawToolbarIcon(g,kPasteBtn,8.f,(h-14.f)*0.5f,disabled?disabledText:mutedText);
                txt(g,"粘贴多行多列",RectF(25.f,0,w-72.f,h),11.8f,fg,false,false);
                RectF cap(w-46.f,5.f,40.f,h-10.f);
                roundbox(g,cap,4.f,Color(255,241,245,249));
                txt(g,"Ctrl+V",cap,9.5f,disabled?disabledText:mutedText,false,true);
            }
        }
        Graphics out(item->hDC);out.DrawImage(&buffer,Rect(0,0,item->rcItem.right,item->rcItem.bottom),0,0,item->rcItem.right,item->rcItem.bottom,UnitPixel);
    }

    void paintWindow(HDC dc){
        RECT rc;GetClientRect(hwnd,&rc);
        int pw=std::max(1,int(rc.right)),ph=std::max(1,int(rc.bottom));
        float w=pw/scale,h=ph/scale;
        Bitmap buffer(pw,ph,PixelFormat32bppARGB);
        {
            Graphics g(&buffer);
            g.ScaleTransform(scale,scale);
            g.SetSmoothingMode(SmoothingModeAntiAlias);
            g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);

            const Color bgWork(255,248,250,252),bgWhite(255,255,255,255),bgToolbar(255,250,251,252);
            const Color hairline(255,226,232,240),blue(255,37,99,235),blueSoft(255,239,246,255),blueBorder(255,191,219,254);
            const Color inkText(255,30,41,59),mutedText(255,100,116,139);

            g.Clear(bgWork);
            SolidBrush whiteBr(bgWhite),tbBr(bgToolbar);
            Pen linePen(hairline,1.f);

            // Header bar
            g.FillRectangle(&whiteBr,0.f,0.f,w,48.f);
            g.DrawLine(&linePen,0.f,47.5f,w,47.5f);
            // Small blue table icon
            RectF iconBox(16.f,13.f,22.f,22.f);
            roundbox(g,iconBox,5.f,blueSoft);
            Pen iconPen(blue,1.4f);
            g.DrawRectangle(&iconPen,20.5f,17.5f,13.f,13.f);
            g.DrawLine(&iconPen,20.5f,22.f,33.5f,22.f);
            g.DrawLine(&iconPen,26.f,22.f,26.f,30.5f);
            txt(g,"表格编辑",RectF(45.f,0.f,90.f,48.f),15.f,inkText,true,false);

            r62::graphics::TableData d;
            if(data(&d)){
                std::string dims=std::to_string(d.grid.rows())+" 行 × "+std::to_string(d.grid.columns())+" 列";
                float badgeW=std::max(72.f,uiTextWidth(dims,11.5f)+18.f);
                RectF badge(120.f,13.f,badgeW,22.f);
                roundbox(g,badge,6.f,Color(255,241,245,249));
                txt(g,dims,badge,11.5f,mutedText,false,true);
            }

            // Toolbar background & subtle dividers/labels
            g.FillRectangle(&tbBr,0.f,48.f,w,float(toolbarBottomY)-48.f);
            g.DrawLine(&linePen,0.f,float(toolbarBottomY)-0.5f,w,float(toolbarBottomY)-0.5f);
            if(sep1X>0)g.DrawLine(&linePen,sep1X,59.f,sep1X,83.f);
            if(sep2X>0)g.DrawLine(&linePen,sep2X,59.f,sep2X,83.f);
            txt(g,"对齐",alignLabelRect,12.f,mutedText,false,true);
            roundbox(g,alignTrackRect,6.f,Color(255,241,245,249));
            txt(g,"表头",headerLabelRect,12.f,mutedText,false,true);

            // Address pill (A1..AD100)
            {
                GraphicsPath p;studio_ui::roundPath(p,addressRect,7.f);
                SolidBrush br(blueSoft);g.FillPath(&br,&p);
                Pen pen(blueBorder,1.f);g.DrawPath(&pen,&p);
                rawTxt(g,cellAddress(r1,c1),addressRect,13.f,blue,true,true);
            }

            // Formula / content input bar frame
            {
                if(editFocused){
                    GraphicsPath halo;studio_ui::roundPath(halo,RectF(formulaBoxRect.X-2.f,formulaBoxRect.Y-2.f,formulaBoxRect.Width+4.f,formulaBoxRect.Height+4.f),9.f);
                    Pen hp(Color(110,147,197,253),3.f);g.DrawPath(&hp,&halo);
                }
                GraphicsPath p;studio_ui::roundPath(p,formulaBoxRect,8.f);
                g.FillPath(&whiteBr,&p);
                Pen pen(editFocused?blue:Color(255,203,213,225),editFocused?1.5f:1.f);
                g.DrawPath(&pen,&p);
            }

            // Grid outer frame
            {
                GraphicsPath p;studio_ui::roundPath(p,gridFrameRect,6.f);
                g.FillPath(&whiteBr,&p);
                Pen pen(Color(255,216,222,232),1.f);g.DrawPath(&pen,&p);
            }

            // Footer bar
            const float footerY=h-54.f;
            g.FillRectangle(&whiteBr,0.f,footerY,w,54.f);
            g.DrawLine(&linePen,0.f,footerY+0.5f,w,footerY+0.5f);
            if(!errorNotice.empty()){
                txt(g,U(errorNotice),footerTextRect,11.5f,Color(255,190,42,42),false,false);
            }else{
                std::string hint="拖动选择范围 · Ctrl+V 粘贴多行多列 · Ctrl+Enter 应用";
                if(isLinkedChargeTable())hint="投料表 · 仅名称、当量与基准用量可编辑 · Ctrl+Enter 应用";
                txt(g,hint,footerTextRect,11.5f,mutedText,false,false);
            }
        }
        Graphics out(dc);out.DrawImage(&buffer,Rect(0,0,pw,ph),0,0,pw,ph,UnitPixel);
    }

    static LRESULT CALLBACK proc(HWND h,UINT m,WPARAM wp,LPARAM lp){
        auto a=(StudioTableEditor*)GetWindowLongPtrW(h,GWLP_USERDATA);
        if(m==WM_NCCREATE){a=(StudioTableEditor*)((CREATESTRUCTW*)lp)->lpCreateParams;SetWindowLongPtrW(h,GWLP_USERDATA,(LONG_PTR)a);a->hwnd=h;}
        if(!a)return DefWindowProcW(h,m,wp,lp);
        switch(m){
        case WM_DPICHANGED:{
            a->scale=HIWORD(wp)/96.f;auto r=(RECT*)lp;
            SetWindowPos(h,0,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOZORDER|SWP_NOACTIVATE);
            a->updateFont();a->layout();InvalidateRect(h,nullptr,FALSE);InvalidateRect(a->grid,0,FALSE);return 0;
        }
        case WM_SIZE:if(a->grid)a->layout();return 0;
        case WM_GETMINMAXINFO:((MINMAXINFO*)lp)->ptMinTrackSize={int(680*a->scale),int(440*a->scale)};return 0;
        case WM_ERASEBKGND:return 1;
        case WM_PAINT:{PAINTSTRUCT ps;HDC dc=BeginPaint(h,&ps);a->paintWindow(dc);EndPaint(h,&ps);return 0;}
        case WM_DRAWITEM:a->paintButton((DRAWITEMSTRUCT*)lp);return TRUE;
        case WM_CTLCOLOREDIT:{
            HDC dc=(HDC)wp;SetBkColor(dc,RGB(255,255,255));SetTextColor(dc,RGB(30,41,59));
            return (LRESULT)GetStockObject(WHITE_BRUSH);
        }
        case WM_CTLCOLORSTATIC:{
            if((HWND)lp==a->edit){HDC dc=(HDC)wp;SetBkColor(dc,RGB(255,255,255));SetTextColor(dc,RGB(100,116,139));return (LRESULT)GetStockObject(WHITE_BRUSH);}
            break;
        }
        case WM_COMMAND:{
            int id=LOWORD(wp),code=HIWORD(wp);
            if(id==kEdit&&(code==EN_SETFOCUS||code==EN_KILLFOCUS)){a->editFocused=(code==EN_SETFOCUS);InvalidateRect(h,nullptr,FALSE);return 0;}
            if(id==kCommitBtn)a->commit();
            else if(id==kPasteBtn)a->pasteClipboard();
            else if(id==kDoneBtn){if(a->commit())ShowWindow(h,SW_HIDE);}
            else if(id==kCancelBtn){a->discardEdit();ShowWindow(h,SW_HIDE);}
            else if(id==kAddRowBtn)a->addRowAtBottom();
            else if(id==kDelRowBtn)a->deleteSelectedRows();
            else if(id==kAddColBtn)a->addColumnAtRight();
            else if(id==kDelColBtn)a->deleteSelectedColumns();
            else if(id==kRowSpaceBtn)a->showRowSpacingMenu();
            else if(id==kInsertRowBtn)a->showInsertRowMenu();
            else if(id==kInsertColBtn)a->showInsertColMenu();
            else if(id==kMergeBtn)a->toggleMergeSplit();
            else if(id==kAlignLeftBtn)a->apply("left");
            else if(id==kAlignCenterBtn)a->apply("center");
            else if(id==kAlignRightBtn)a->apply("right");
            else if(id==kHeaderToggleBtn)a->toggleHeaderRow();
            return 0;
        }
        case WM_CLOSE:if(a->commit())ShowWindow(h,SW_HIDE);return 0;
        }
        return DefWindowProcW(h,m,wp,lp);
    }

    std::vector<float> columnEdges(const r62::graphics::TableData& d,bool fit=true)const{
        std::vector<float> edges(1,kRowHeaderW);
        for(float width:d.grid.columnWidths)edges.push_back(edges.back()+std::max(48.f,width*columnScale));
        RECT client={};
        if(fit&&edges.size()>1&&GetClientRect(grid,&client)){
            const float viewport=client.right/scale-1.f;
            if(viewport>edges.back()){
                const float ratio=(viewport-kRowHeaderW)/(edges.back()-kRowHeaderW);
                for(size_t i=1;i<edges.size();++i)edges[i]=kRowHeaderW+(edges[i]-kRowHeaderW)*ratio;
            }
        }
        return edges;
    }
    std::vector<float> rowEdges(const r62::graphics::TableData& d)const{
        std::vector<float> edges(1,kColHeaderH);
        for(float height:d.grid.rowHeights)edges.push_back(edges.back()+std::max(24.f,height*rowScale));
        return edges;
    }

    void hit(int x,int y,bool extend){
        r62::graphics::TableData d;if(!data(&d))return;
        float lx=x/scale,ly=y/scale;
        auto xs=columnEdges(d),ys=rowEdges(d);
        if(!extend&&lx<kRowHeaderW&&ly<kColHeaderH){
            r0=0;c0=0;r1=d.grid.rows()-1;c1=d.grid.columns()-1;refresh();return;
        }
        float cx=lx+scrollX,cy=ly+scrollY;
        uint32_t row=0,col=0;
        while(row+2<ys.size()&&cy>=ys[row+1])++row;
        while(col+2<xs.size()&&cx>=xs[col+1])++col;
        row=std::min(row,d.grid.rows()-1);col=std::min(col,d.grid.columns()-1);
        if(!extend&&ly<kColHeaderH&&lx>=kRowHeaderW){
            r0=0;r1=d.grid.rows()-1;c0=c1=col;refresh();return;
        }
        if(!extend&&lx<kRowHeaderW&&ly>=kColHeaderH){
            c0=0;c1=d.grid.columns()-1;r0=r1=row;refresh();return;
        }
        for(auto m:d.grid.merged)if(row>=m.row&&row<m.row+m.rowSpan&&col>=m.column&&col<m.column+m.columnSpan){row=m.row;col=m.column;}
        r1=row;c1=col;if(!extend){r0=row;c0=col;}refresh();
    }

    static LRESULT CALLBACK gridProc(HWND h,UINT m,WPARAM wp,LPARAM lp){
        auto a=(StudioTableEditor*)GetWindowLongPtrW(h,GWLP_USERDATA);
        if(m==WM_NCCREATE){a=(StudioTableEditor*)((CREATESTRUCTW*)lp)->lpCreateParams;SetWindowLongPtrW(h,GWLP_USERDATA,(LONG_PTR)a);}
        if(!a)return DefWindowProcW(h,m,wp,lp);
        switch(m){
        case WM_GETDLGCODE:return DLGC_WANTARROWS|DLGC_WANTTAB|DLGC_WANTCHARS;
        case WM_LBUTTONDOWN:
            if(!a->commit())return 0;
            SetFocus(h);
            a->hit(GET_X_LPARAM(lp),GET_Y_LPARAM(lp),GetKeyState(VK_SHIFT)<0);
            a->dragging=true;SetCapture(h);return 0;
        case WM_CONTEXTMENU:{
            POINT screen={GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
            if(screen.x==-1&&screen.y==-1)GetCursorPos(&screen);
            POINT client=screen;ScreenToClient(h,&client);
            if(!a->commit())return 0;
            a->hit(client.x,client.y,false);
            a->contextMenu(screen);return 0;
        }
        case WM_MOUSEMOVE:if(a->dragging)a->hit(GET_X_LPARAM(lp),GET_Y_LPARAM(lp),true);return 0;
        case WM_LBUTTONUP:if(a->dragging){a->dragging=false;if(GetCapture()==h)ReleaseCapture();}return 0;
        case WM_LBUTTONDBLCLK:
            if(a->cellEditable(a->r1,a->c1)){SetFocus(a->edit);studio_i18n::sendMessage(a->edit,EM_SETSEL,0,-1);}
            return 0;
        case WM_KEYDOWN:
            if(GetKeyState(VK_CONTROL)<0&&(wp=='Z'||wp=='Y')){a->session->undo(wp=='Y'||GetKeyState(VK_SHIFT)<0);a->refresh();return 0;}
            if(GetKeyState(VK_CONTROL)<0&&wp=='C'){a->copySelection();return 0;}
            if(GetKeyState(VK_CONTROL)<0&&wp=='V'){a->pasteClipboard();return 0;}
            if(GetKeyState(VK_CONTROL)<0&&wp=='A'){a->selectAll();return 0;}
            if(wp==VK_RETURN&&GetKeyState(VK_CONTROL)<0){a->commit();return 0;}
            if(wp==VK_ESCAPE){a->discardEdit();ShowWindow(a->hwnd,SW_HIDE);return 0;}
            if(wp==VK_DELETE){a->apply("clear");return 0;}
            if(wp==VK_RETURN||wp==VK_F2){if(a->cellEditable(a->r1,a->c1)){SetFocus(a->edit);studio_i18n::sendMessage(a->edit,EM_SETSEL,0,-1);}return 0;}
            if(wp==VK_TAB){a->navigate(GetKeyState(VK_SHIFT)<0?-1:1,0,false);return 0;}
            if(wp>=VK_LEFT&&wp<=VK_DOWN){a->navigate(wp==VK_LEFT?-1:wp==VK_RIGHT?1:0,wp==VK_UP?-1:wp==VK_DOWN?1:0,GetKeyState(VK_SHIFT)<0);return 0;}
            break;
        case WM_CHAR:
            if(wp>=32&&GetKeyState(VK_CONTROL)>=0&&a->cellEditable(a->r1,a->c1)){
                SetFocus(a->edit);studio_i18n::sendMessage(a->edit,EM_SETSEL,0,-1);studio_i18n::sendMessage(a->edit,WM_CHAR,wp,lp);return 0;
            }break;
        case WM_MOUSEWHEEL:a->scrollY=std::max(0,a->scrollY-GET_WHEEL_DELTA_WPARAM(wp)/WHEEL_DELTA*72);InvalidateRect(h,nullptr,FALSE);return 0;
        case WM_VSCROLL:case WM_HSCROLL:{
            int& offset=m==WM_VSCROLL?a->scrollY:a->scrollX;
            SCROLLINFO info={sizeof(info),SIF_ALL};GetScrollInfo(h,m==WM_VSCROLL?SB_VERT:SB_HORZ,&info);
            int code=LOWORD(wp);
            if(code==SB_THUMBTRACK)offset=info.nTrackPos;
            else offset+=code==SB_LINEUP?-36:code==SB_LINEDOWN?36:code==SB_PAGEUP?-200:code==SB_PAGEDOWN?200:0;
            offset=std::max(0,offset);InvalidateRect(h,nullptr,FALSE);return 0;
        }
        case WM_ERASEBKGND:return 1;
        case WM_PAINT:{
            PAINTSTRUCT ps;HDC dc=BeginPaint(h,&ps);RECT rc;GetClientRect(h,&rc);
            int pw=std::max(1,int(rc.right)),ph=std::max(1,int(rc.bottom));
            float vw=pw/a->scale,vh=ph/a->scale;
            Bitmap buffer(pw,ph,PixelFormat32bppARGB);
            {
                Graphics g(&buffer);
                g.ScaleTransform(a->scale,a->scale);
                g.Clear(Color(255,255,255,255));
                g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
                r62::graphics::TableData d;
                if(a->data(&d)){
                    uint32_t top,left,bottom,right;a->bounds(top,left,bottom,right);
                    const bool headerOn=a->isHeaderRowEnabled();
                    auto xs=a->columnEdges(d),ys=a->rowEdges(d);
                    int totalW=int(xs.back()),totalH=int(ys.back());
                    int maxX=std::max(0,totalW-int(vw)),maxY=std::max(0,totalH-int(vh));
                    a->scrollX=std::min(a->scrollX,maxX);a->scrollY=std::min(a->scrollY,maxY);
                    SCROLLINFO sx={sizeof(sx),SIF_RANGE|SIF_PAGE|SIF_POS,0,totalW,UINT(vw),a->scrollX};
                    SCROLLINFO sy={sizeof(sy),SIF_RANGE|SIF_PAGE|SIF_POS,0,totalH,UINT(vh),a->scrollY};
                    SetScrollInfo(h,SB_HORZ,&sx,TRUE);SetScrollInfo(h,SB_VERT,&sy,TRUE);

                    SolidBrush headBg(Color(255,248,250,252)),headHi(Color(255,238,244,255));
                    SolidBrush headerRowBg(Color(255,244,246,250)),selectedBg(Color(255,239,246,255));
                    Pen gridLine(Color(255,229,233,240),1.f),headerSep(Color(255,209,217,228),1.f);
                    Pen activePen(Color(255,37,99,235),2.f);

                    // Top & left header base fills
                    g.FillRectangle(&headBg,0.f,0.f,vw,kColHeaderH);
                    g.FillRectangle(&headBg,0.f,0.f,kRowHeaderW,vh);

                    // Cells
                    RectF activeRect;bool hasActive=false;
                    {
                        auto clipState=g.Save();
                        g.SetClip(RectF(kRowHeaderW,kColHeaderH,std::max(0.f,vw-kRowHeaderW),std::max(0.f,vh-kColHeaderH)));
                        for(uint32_t row=0;row<d.grid.rows();++row)for(uint32_t col=0;col<d.grid.columns();++col){
                            if(r62::graphics::coveredCell(d.grid,row,col))continue;
                            int rs=1,cs=1;
                            for(auto merge:d.grid.merged)if(merge.row==row&&merge.column==col){rs=int(merge.rowSpan);cs=int(merge.columnSpan);}
                            RectF b(xs[col]-a->scrollX,ys[row]-a->scrollY,xs[col+cs]-xs[col],ys[row+rs]-ys[row]);
                            if(b.GetRight()<kRowHeaderW||b.GetBottom()<kColHeaderH||b.X>vw||b.Y>vh)continue;
                            const bool inSel=(row<=bottom&&row+uint32_t(rs)>top&&col<=right&&col+uint32_t(cs)>left);
                            const bool isHeader=(headerOn&&row==0);
                            if(inSel)g.FillRectangle(&selectedBg,b);
                            else if(isHeader)g.FillRectangle(&headerRowBg,b);
                            g.DrawRectangle(&gridLine,b);
                            if(isHeader)g.DrawLine(&headerSep,b.X,b.GetBottom(),b.GetRight(),b.GetBottom());

                            std::string text;r62::graphics::cellText(a->session->doc,a->table,row,col,&text,nullptr);
                            bool bold=isHeader;
                            uint8_t align=0;
                            if(auto cell=d.at(row,col)){
                                if(cell->kind==r62::graphics::CellKind::Text){
                                    if(auto t=a->session->doc.texts().alive(cell->text)){
                                        if(t->format.flags&kBold)bold=true;
                                        align=t->format.align;
                                    }
                                }else{
                                    auto it=a->pendingAlign.find({row,col});
                                    if(it!=a->pendingAlign.end())align=it->second;
                                }
                            }
                            if(!text.empty()){
                                Font f(L"Microsoft YaHei UI",12.5f,bold?FontStyleBold:FontStyleRegular,UnitPixel);
                                SolidBrush tb(Color(255,30,41,59));
                                StringFormat fmt;
                                fmt.SetLineAlignment(StringAlignmentCenter);
                                fmt.SetAlignment(align==1?StringAlignmentCenter:align==2?StringAlignmentFar:StringAlignmentNear);
                                fmt.SetTrimming(StringTrimmingEllipsisCharacter);
                                auto wt=W(text);
                                g.DrawString(wt.c_str(),int(wt.size()),&f,RectF(b.X+10.f,b.Y+4.f,std::max(0.f,b.Width-20.f),std::max(0.f,b.Height-8.f)),&fmt,&tb);
                            }
                            if(a->r1>=row&&a->r1<row+uint32_t(rs)&&a->c1>=col&&a->c1<col+uint32_t(cs)){activeRect=b;hasActive=true;}
                        }
                        if(hasActive){
                            RectF frame(activeRect.X+0.5f,activeRect.Y+0.5f,std::max(1.f,activeRect.Width-1.f),std::max(1.f,activeRect.Height-1.f));
                            g.DrawRectangle(&activePen,frame);
                            // Active-cell corner marker (visual indicator only)
                            RectF handle(frame.GetRight()-3.5f,frame.GetBottom()-3.5f,7.f,7.f);
                            SolidBrush hb(Color(255,37,99,235));
                            Pen hw(Color(255,255,255,255),1.f);
                            g.FillRectangle(&hb,handle);
                            g.DrawRectangle(&hw,handle);
                        }
                        g.Restore(clipState);
                    }

                    // Row headers (1..N)
                    for(uint32_t row=0;row<d.grid.rows();++row){
                        float y=ys[row]-a->scrollY,height=ys[row+1]-ys[row];
                        if(y+height<kColHeaderH||y>vh)continue;
                        bool hi=(row>=top&&row<=bottom);
                        RectF r(0.f,y,kRowHeaderW,height);
                        auto st=g.Save();g.SetClip(RectF(0.f,kColHeaderH,kRowHeaderW,std::max(0.f,vh-kColHeaderH)));
                        if(hi)g.FillRectangle(&headHi,r);
                        g.DrawLine(&gridLine,0.f,r.GetBottom(),kRowHeaderW,r.GetBottom());
                        rawTxt(g,std::to_string(row+1),r,11.5f,hi?Color(255,37,99,235):Color(255,100,116,139),hi,true);
                        g.Restore(st);
                    }
                    // Column headers (A..AD)
                    for(uint32_t col=0;col<d.grid.columns();++col){
                        float x=xs[col]-a->scrollX,width=xs[col+1]-xs[col];
                        if(x+width<kRowHeaderW||x>vw)continue;
                        bool hi=(col>=left&&col<=right);
                        RectF r(x,0.f,width,kColHeaderH);
                        auto st=g.Save();g.SetClip(RectF(kRowHeaderW,0.f,std::max(0.f,vw-kRowHeaderW),kColHeaderH));
                        if(hi)g.FillRectangle(&headHi,r);
                        g.DrawLine(&gridLine,r.GetRight(),0.f,r.GetRight(),kColHeaderH);
                        rawTxt(g,colName(col),r,12.f,hi?Color(255,37,99,235):Color(255,100,116,139),hi,true);
                        g.Restore(st);
                    }
                    // Corner cell & header dividers
                    g.FillRectangle(&headBg,0.f,0.f,kRowHeaderW,kColHeaderH);
                    g.DrawLine(&gridLine,0.f,kColHeaderH,vw,kColHeaderH);
                    g.DrawLine(&gridLine,kRowHeaderW,0.f,kRowHeaderW,vh);
                }
            }
            Graphics out(dc);out.DrawImage(&buffer,Rect(0,0,pw,ph),0,0,pw,ph,UnitPixel);out.Flush();EndPaint(h,&ps);return 0;
        }
        }
        return DefWindowProcW(h,m,wp,lp);
    }
};
