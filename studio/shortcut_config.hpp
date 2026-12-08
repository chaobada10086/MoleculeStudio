#ifndef STUDIO_SHORTCUT_CONFIG_HPP
#define STUDIO_SHORTCUT_CONFIG_HPP
#include "app_paths.hpp"
#include <functional>
#include <map>
#include <cwchar>
#include "shortcut_legacy.hpp"
struct ShortcutRow {
    std::string id,label,command;int arg=0,scope=0;UINT key=0,defaults=0;uint32_t modifiers=0,defaultModifiers=0;
    interaction::HotkeyBinding chemistry;
};
struct ShortcutConfig;
inline void loadDefaultShortcuts(ShortcutConfig&);
struct ShortcutConfig {
    std::vector<ShortcutRow> rows;interaction::Keymap chemistry;std::wstring path;uint64_t generation=0;
    static std::wstring chord(UINT key,uint32_t modifiers){if(!key)return L"未分配";std::wstring s;if(modifiers&kModControl)s+=L"Ctrl+";if(modifiers&kModAlt)s+=L"Alt+";if(modifiers&kModShift)s+=L"Shift+";if(key==VK_SPACE)return s+L"Space";if(key==VK_DELETE)return s+L"Delete";if(key==VK_BACK)return s+L"Backspace";if(key==VK_RETURN)return s+L"Enter";if(key==VK_ESCAPE)return s+L"Esc";wchar_t name[80]={};UINT scan=MapVirtualKeyW(key,MAPVK_VK_TO_VSC);GetKeyNameTextW(LONG(scan<<16),name,80);return s+name;}
    void add(std::string id,std::string label,std::string command,UINT key,uint32_t modifiers=0,int arg=0,int scope=0){ShortcutRow r;r.id=id;r.label=label;r.command=command;r.arg=arg;r.scope=scope;r.key=r.defaults=key;r.modifiers=r.defaultModifiers=modifiers;rows.push_back(r);}
    ShortcutConfig(){const uint32_t C=kModControl,S=kModShift,A=kModAlt;
        add("new","新建","@new",'N',C);add("open","打开","@open",'O',C);add("save","保存","@save",'S',C);add("saveas","另存为","@saveas",'S',C|S);add("page","页面设置","@page",'P',C|S);add("close","关闭文档","@close",'W',C);
        add("undo","撤销","@undo",'Z',C);add("redo","重做","@redo",'Z',C|S);add("redoY","重做 · Ctrl+Y","@redo",'Y',C);add("repeat","重复上一步","@repeat",0);add("cut","剪切","@cut",'X',C);add("copy","复制","@copy",'C',C);add("copyxml","复制为 CDXML","@copyxml",'D',C);add("paste","粘贴","@paste",'V',C);add("all","全选","@all",'A',C);add("delete","删除选中对象","@delete",VK_DELETE);add("backspace","删除选中对象","@delete",VK_BACK);
        add("actual","实际大小","@actual",VK_F5);add("fit","适合窗口","@fit",VK_F6);add("zoomIn","放大","@zoom",VK_F7,0,1);add("zoomOut","缩小","@zoom",VK_F8,0,-1);add("fixedLength","固定键长","@fixedLength",'L',C);add("fixedAngles","固定角度","@fixedAngles",'E',C);
        add("group","编组","@group",'G',C);add("ungroup","解组","@ungroup",'G',C|S);add("join","连接/合并","@merge",'J',C);add("flipH","水平翻转","@flip",'H',C|S,0);add("flipV","垂直翻转","@flip",'V',C|S,1);
        const char* labels[]={"左边缘对齐","水平居中对齐","右边缘对齐","顶部对齐","垂直居中对齐","底部对齐"};const char* ids[]={"alignL","alignC","alignR","alignT","alignM","alignB"};const char keys[]={'L','C','R','T','M','B'};for(int i=0;i<6;i++)add(ids[i],labels[i],"@align",keys[i],C|S|A,i);add("distH","水平分布","@distribute",'H',C|S|A,0);add("distV","垂直分布","@distribute",'V',C|S|A,1);
        add("bold","粗体","@flag",'B',C,kBold);add("italic","斜体","@flag",'I',C,kItalic);add("underline","下划线","@flag",'U',C,kUnderline);add("formula","化学式","@flag",'F',C,kFormula);add("plain","常规文字","@plain",'T',C);add("subscript","下标","@flag",VK_F9,0,kSubscript);add("superscript","上标","@flag",VK_F10,0,kSuperscript);
        add("textLeft","文字左对齐","@textalign",'L',C|S,0);add("textCenter","文字居中","@textalign",'C',C|S,1);add("textRight","文字右对齐","@textalign",'R',C|S,2);add("textJustify","文字两端对齐","@textalign",'J',C|S,3);
        for(int i=0;i<4;i++){UINT k=UINT(VK_LEFT+i);add("nudge"+std::to_string(i),"微移（1 磅）","@nudge",k,0,int(k));add("nudge10"+std::to_string(i),"微移（10 磅）","@nudge",k,S,int(k)+256);add("rotate"+std::to_string(i),"旋转（左右 1°，上下 15°）","@rotateStep",k,A,k==VK_LEFT?-1:k==VK_RIGHT?1:k==VK_UP?-15:15);}
        add("rotateDialog","旋转角度…","@rotateDialog",'R',C);add("scaleDialog","缩放对象…","@scaleDialog",'K',C);
        loadDefaultShortcuts(*this);
        path=apppaths::dataFile(L"shortcuts.ini");load();
    }
    void rebuild(){++generation;chemistry=interaction::Keymap();for(auto& r:rows)if(r.scope>=2&&r.key){auto b=r.chemistry;b.virtualKey=r.key;b.character=0;b.modifiers=r.modifiers;chemistry.add(b);}}
    void reset(){for(auto& r:rows){r.key=r.defaults;r.modifiers=r.defaultModifiers;}rebuild();}
    bool conflict(size_t index,UINT key,uint32_t modifiers)const{if(!key)return false;auto& a=rows[index];for(size_t i=0;i<rows.size();i++){auto& b=rows[i];if((a.command=="@delete"&&b.scope>=2)||(b.command=="@delete"&&a.scope>=2))continue;if(i!=index&&key==b.key&&modifiers==b.modifiers&&(a.scope==b.scope||a.scope==0||b.scope==0))return true;}return false;}
    void load(){
        struct IgnoreCase {
            bool operator()(const std::wstring& a,const std::wstring& b)const{return _wcsicmp(a.c_str(),b.c_str())<0;}
        };
        using Values=std::map<std::wstring,std::wstring,IgnoreCase>;
        auto readSection=[&](const wchar_t* section){
            Values values;
            std::vector<wchar_t> buffer(4096);
            while(GetPrivateProfileSectionW(section,buffer.data(),DWORD(buffer.size()),path.c_str())==buffer.size()-2)
                buffer.resize(buffer.size()*2);
            for(const wchar_t* row=buffer.data();*row;row+=wcslen(row)+1){
                const auto equal=wcschr(row,L'=');
                if(equal)values.emplace(std::wstring(row,size_t(equal-row)),equal+1);
            }
            return values;
        };
        const auto keys=readSection(L"Keys"),modifiers=readSection(L"Modifiers");
        auto read=[&](const Values& values,const wchar_t* section,const std::wstring& id,const std::wstring& legacy,UINT fallback){
            auto it=values.find(id);
            if(it==values.end())it=values.find(legacy);
            if(it==values.end())return fallback;
            const auto& text=it->second;
            // Our settings writer emits decimal bytes. Let Windows interpret
            // hand-edited entries (hexadecimal, quotes, invalid numbers, etc.).
            if(!text.empty()&&text.size()<=3&&(text.size()==1||text.front()!=L'0')&&
               text.find_first_not_of(L"0123456789")==std::wstring::npos)
                return UINT(wcstoul(text.c_str(),nullptr,10));
            if(id!=legacy)fallback=GetPrivateProfileIntW(section,legacy.c_str(),fallback,path.c_str());
            return GetPrivateProfileIntW(section,id.c_str(),fallback,path.c_str());
        };
        for(auto& r:rows){
            r.key=r.defaults;r.modifiers=r.defaultModifiers;
            if(!keys.empty()||!modifiers.empty()){
                auto id=W(r.id),legacy=W(legacyShortcutId(r.id));
                r.key=read(keys,L"Keys",id,legacy,r.key);
                r.modifiers=read(modifiers,L"Modifiers",id,legacy,r.modifiers);
            }
            if(r.key>255||r.modifiers>7){r.key=r.defaults;r.modifiers=r.defaultModifiers;}
            if(r.id=="repeat"&&r.key=='Y'&&r.modifiers==kModControl){r.key=0;r.modifiers=0;}
        }
        rebuild();
    }
    bool save()const{for(auto& r:rows){auto id=W(r.id),key=std::to_wstring(r.key),m=std::to_wstring(r.modifiers);if(!WritePrivateProfileStringW(L"Keys",id.c_str(),key.c_str(),path.c_str())||!WritePrivateProfileStringW(L"Modifiers",id.c_str(),m.c_str(),path.c_str()))return false;}return true;}
    const ShortcutRow* match(UINT key,uint32_t modifiers,int scope)const{for(auto& r:rows)if(r.scope==scope&&r.key&&r.key==key&&r.modifiers==modifiers)return &r;return nullptr;}
};
#include "shortcut_catalog.hpp"
#endif
