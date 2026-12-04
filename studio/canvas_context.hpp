#pragma once
#include "app_paths.hpp"
namespace contextmenu {
enum Scope { Selection, Blank, Electron, Valence, Table, TableEditor, Tlc, TlcEditor };
struct Option { Scope scope; int command; const wchar_t* key; const wchar_t* category; const wchar_t* caption; bool initiallyVisible; };
inline const std::vector<Option>& options(){
    static const std::vector<Option> rows={
        {Selection,1,L"menu.copy",L"画布",L"复制",true},
        {Selection,2,L"menu.cut",L"画布",L"剪切",true},
        {Selection,3,L"menu.delete",L"画布",L"删除",true},
        {Selection,8,L"menu.copyPng",L"画布",L"复制为 PNG",true},
        {Selection,7,L"menu.tidyText",L"画布",L"文字整理",true},
        {Selection,12,L"menu.untidyText",L"画布",L"撤销文字整理",true},
        {Selection,4,L"menu.clean",L"画布",L"整理结构",true},
        {Selection,181,L"menu.clean3d",L"画布",L"3D 结构整理",true},
        {Selection,9,L"menu.expand",L"画布",L"展开官能团 / 化合物",true},
        {Selection,10,L"menu.collapse",L"画布",L"收起官能团 / 化合物",true},
        {Selection,11,L"contextMass",L"画布",L"分子式 / 分子量…",false},
        {Selection,185,L"contextSmiles",L"画布",L"结构转 SMILES",true},
        {Selection,5,L"menu.nmr",L"画布",L"预测核磁…",true},
        {Selection,6,L"menu.name",L"画布",L"结构转命名",true},
        {Selection,13,L"menu.branch",L"画布",L"换向",true},
        {Selection,14,L"menu.stereo",L"画布",L"标注构型",true},
        {Selection,186,L"menu.hideStereo",L"画布",L"收起构型标注",true},
        {Selection,187,L"menu.rename",L"画布",L"重新命名",true},
        {Selection,184,L"menu.ignoreName",L"画布",L"忽略本次结构变动",true},
        {Selection,183,L"menu.expandRepeat",L"画布",L"展开重复结构",true},
        {Selection,182,L"menu.editRepeat",L"画布",L"修改重复次数…",true},
        {Selection,80,L"menu.cycle",L"画布",L"添加催化循环路径…",true},
        {Blank,1,L"menu.paste",L"画布",L"粘贴",true},
        {Selection,79,L"menu.projections",L"转换立体投影",L"转换立体投影",true},
        {Selection,70,L"menu.fischer",L"转换立体投影",L"费歇尔投影",true},
        {Selection,71,L"menu.sawA",L"转换立体投影",L"锯架式 · 交叉",true},
        {Selection,72,L"menu.sawB",L"转换立体投影",L"锯架式 · 重叠",true},
        {Selection,73,L"menu.newmanA",L"转换立体投影",L"纽曼投影 · 交叉",true},
        {Selection,74,L"menu.newmanB",L"转换立体投影",L"纽曼投影 · 重叠",true},
        {Selection,48,L"menu.copyCenter",L"弧形箭头",L"复制圆心",true},
        {Selection,49,L"menu.pasteCenter",L"弧形箭头",L"粘贴圆心",true},
        {Selection,50,L"menu.copyRadius",L"弧形箭头",L"复制半径",true},
        {Selection,51,L"menu.pasteRadius",L"弧形箭头",L"粘贴半径",true},
        {Selection,40,L"menu.copyBend",L"弧形箭头",L"复制弧度",true},
        {Selection,41,L"menu.pasteBend",L"弧形箭头",L"粘贴弧度",true},
        {Selection,44,L"menu.copyCurvature",L"弧形箭头",L"复制曲率",true},
        {Selection,45,L"menu.pasteCurvature",L"弧形箭头",L"粘贴曲率",true},
        {Selection,52,L"menu.copyStart",L"弧形箭头",L"复制起始角度",true},
        {Selection,53,L"menu.pasteStart",L"弧形箭头",L"粘贴起始角度",true},
        {Selection,42,L"menu.lockBend",L"弧形箭头",L"锁定此弧度",true},
        {Selection,43,L"menu.unlockBend",L"弧形箭头",L"解锁弧度",true},
        {Selection,46,L"menu.lockCurve",L"弧形箭头",L"锁定此曲率",true},
        {Selection,47,L"menu.unlockCurve",L"弧形箭头",L"解锁曲率",true},
        {Electron,1,L"menu.removePair",L"电子状态",L"删除孤电子对并补氢",true},
        {Electron,2,L"menu.removeRadical",L"电子状态",L"删除自由基或卡宾并补氢",true},
        {Electron,3,L"menu.removeCharge",L"电子状态",L"删除电荷并补氢",true},
        {Valence,1,L"menu.ignoreValence",L"电子状态",L"忽略此原子的价态错误",true},
        {Valence,2,L"menu.checkValence",L"电子状态",L"恢复此原子的价态检查",true},
        {Table,1,L"menu.Table.1",L"表格",L"上方插入行",true},
        {Table,2,L"menu.Table.2",L"表格",L"下方插入行",true},
        {Table,3,L"menu.Table.3",L"表格",L"删除行",true},
        {Table,4,L"menu.Table.4",L"表格",L"左侧插入列",true},
        {Table,5,L"menu.Table.5",L"表格",L"右侧插入列",true},
        {Table,6,L"menu.Table.6",L"表格",L"删除列",true},
        {Table,7,L"menu.Table.7",L"表格",L"行间距…",true},
        {Table,8,L"menu.Table.8",L"表格",L"复制表格",true},
        {Table,9,L"menu.Table.9",L"表格",L"粘贴表格",true},
        {Table,10,L"menu.Table.10",L"表格",L"编辑表格…",true},
        {TableEditor,1,L"menu.TableEditor.1",L"表格编辑",L"上方插入行",true},
        {TableEditor,2,L"menu.TableEditor.2",L"表格编辑",L"下方插入行",true},
        {TableEditor,3,L"menu.TableEditor.3",L"表格编辑",L"删除所选行",true},
        {TableEditor,4,L"menu.TableEditor.4",L"表格编辑",L"左侧插入列",true},
        {TableEditor,5,L"menu.TableEditor.5",L"表格编辑",L"右侧插入列",true},
        {TableEditor,6,L"menu.TableEditor.6",L"表格编辑",L"删除所选列",true},
        {TableEditor,7,L"menu.TableEditor.7",L"表格编辑",L"行间距…",true},
        {TableEditor,8,L"menu.TableEditor.8",L"表格编辑",L"复制所选单元格",true},
        {TableEditor,9,L"menu.TableEditor.9",L"表格编辑",L"粘贴多行多列",true},
        {Tlc,1,L"menu.Tlc.1",L"薄层板",L"复制到左侧样品列",true},
        {Tlc,2,L"menu.Tlc.2",L"薄层板",L"复制到右侧样品列",true},
        {Tlc,3,L"menu.Tlc.3",L"薄层板",L"复制到全部样品列",true},
        {Tlc,4,L"menu.Tlc.4",L"薄层板",L"删除斑点",true},
        {Tlc,5,L"menu.Tlc.5",L"薄层板",L"编辑斑点…",true},
        {TlcEditor,1,L"menu.TlcEditor.1",L"薄层板点样设置",L"复制到左侧",true},
        {TlcEditor,2,L"menu.TlcEditor.2",L"薄层板点样设置",L"复制到右侧",true},
        {TlcEditor,3,L"menu.TlcEditor.3",L"薄层板点样设置",L"复制到全部样品列",true},
        {TlcEditor,4,L"menu.TlcEditor.4",L"薄层板点样设置",L"删除斑点",true},
    };return rows;
}
inline bool visible(const Option& row){
    return GetPrivateProfileIntW(L"Options",row.key,row.initiallyVisible,apppaths::dataFile(L"recovery.ini").c_str())!=0;
}
inline const Option* find(Scope scope,int command){
    for(const auto& row:options())if(row.scope==scope&&row.command==command)return &row;
    return nullptr;
}
inline void filter(HMENU menu,Scope scope){
    bool trailingSeparator=true;
    for(int i=GetMenuItemCount(menu)-1;i>=0;--i){
        if(auto sub=GetSubMenu(menu,i)){
            filter(sub,scope);
            if(!GetMenuItemCount(sub)){DeleteMenu(menu,i,MF_BYPOSITION);continue;}
        }else if(GetMenuState(menu,i,MF_BYPOSITION)&MF_SEPARATOR){
            if(trailingSeparator)DeleteMenu(menu,i,MF_BYPOSITION);
            trailingSeparator=true;continue;
        }else{
            const auto row=find(scope,int(GetMenuItemID(menu,i)));
            if(row&&!visible(*row)){DeleteMenu(menu,i,MF_BYPOSITION);continue;}
        }
        trailingSeparator=false;
    }
    if(GetMenuItemCount(menu)>0&&(GetMenuState(menu,0,MF_BYPOSITION)&MF_SEPARATOR))DeleteMenu(menu,0,MF_BYPOSITION);
}
inline int show(Scope scope,HMENU menu,UINT flags,int x,int y,int reserved,HWND owner,const RECT* bounds){
    filter(menu,scope);
    return GetMenuItemCount(menu)?TrackPopupMenu(menu,flags,x,y,reserved,owner,bounds):0;
}
}
