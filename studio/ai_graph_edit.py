"""Selection shortcuts and model-facing validation for native graph edits."""
import re
import xml.etree.ElementTree as ET

OPERATIONS = ("element","charge","isotope","sprout","delete_atom","order","wedge","hash",
              "plain","break","insert","connect","close_ring","open_ring")
BOND = {"order","wedge","hash","plain","break","insert","open_ring"}
PAIR = {"connect","close_ring"}
ELEMENTS = dict(zip("氢硼碳氮氧氟硅磷硫氯溴碘", "H B C N O F Si P S Cl Br I".split()))
SYMBOL = r"(?:[A-Z][a-z]?|" + "|".join(ELEMENTS) + ")"
SEL = r"(?:选中(?:的)?|所选(?:的)?)?"

def shortcut(prompt):
    s=re.sub(r"\s+","",prompt).strip("。！!")
    s=re.sub(r"^(?:请)?(?:帮我)?","",s)
    target=rf"(?:把|将)?{SEL}"
    rules=[
        (target+rf"(?:原子|元素)(?:替换|换|改|设)(?:为|成)({SYMBOL})(?:原子)?","element"),
        (rf"(?:在|给)?{SEL}(?:原子|位点)(?:上)?(?:接上|加上|接|加|添加|连接)(?:一个)?({SYMBOL})(?:原子)?","sprout"),
        (rf"(?:在)?{SEL}(?:的)?(?:单键|键)(?:上|中|中间)?插入(?:一个)?({SYMBOL})(?:原子)?","insert"),
        (target+r"(?:原子(?:的)?)?(?:形式)?电荷(?:改为|设为|改成|设成)([+−-]?\d+)","charge"),
        (target+r"(?:原子(?:的)?)?(?:同位素|质量数)(?:改为|设为|改成|设成)(\d+)","isotope"),
        (target+r"(?:键|单键|双键|三键)?(?:改为|设为|换成|改成)(单键|双键|三键|实楔键?|虚楔键?|普通单键)","bond_style"),
        (rf"(?:删除|移除){SEL}原子","delete_atom"),
        (rf"(?:断开|删除){SEL}(?:化学键|键)","break"),
        (rf"(?:沿)?{SEL}(?:环键|键)(?:断开|开环)|开环","open_ring"),
        (rf"(?:连接|连上){SEL}(?:的)?(?:两个|两端)?原子","connect"),
        (rf"(?:连接)?{SEL}(?:的)?(?:两个原子|两端原子)?(?:闭环|成环)","close_ring"),
    ]
    for pattern,operation in rules:
        match=re.fullmatch(pattern,s)
        if not match:continue
        arg=match.group(1) if match.groups() else ""
        if operation=="bond_style":
            if arg in ("单键","双键","三键"):
                return dict(operation="order",value=("单键","双键","三键").index(arg)+1)
            operation="wedge" if arg.startswith("实") else "hash" if arg.startswith("虚") else "plain"
        if operation in ("element","insert","sprout"):
            return dict(operation=operation,element=ELEMENTS.get(arg,arg))
        if operation in ("charge","isotope"):return dict(operation=operation,value=int(arg.replace("−","-")))
        return dict(operation=operation)
    return None

def plan(engine,operation,refs=None,element=None,value=None):
    from chemistry_open import Chem
    if operation not in OPERATIONS:raise ValueError("未知的结构编辑操作")
    kind="bond" if operation in BOND else "atom"
    objects={o["ref"]:o for o in engine.scene if o["kind"]==kind and re.fullmatch(r"(?:new:\d+/)?"+kind+r":\d+",o["ref"])}
    if refs is None:
        if not engine.selection_complete:raise ValueError("选区信息不完整，请缩小选区")
        refs=[key for key,o in objects.items() if o["selected"]]
        if not refs and kind=="bond":
            atoms={o["ref"] for o in engine.scene if o["kind"]=="atom" and o["selected"]}
            if len(atoms)==2:
                refs=[key for key,b in objects.items() if {b["begin"],b["end"]}==atoms]
    if not isinstance(refs,list) or not refs or len(refs)>500 or any(not isinstance(r,str) or r not in objects for r in refs):
        raise ValueError("请先选中目标"+("键" if kind=="bond" else "原子")+"，或使用当前画布的引用")
    if len(set(refs))!=len(refs) or (operation in PAIR and len(refs)!=2):
        raise ValueError("连接操作需要两个不同的原子，目标不能重复")
    if operation in {"element","insert","sprout"}:
        if not isinstance(element,str) or value is not None:raise ValueError("需要元素符号")
        table=Chem.GetPeriodicTable()
        symbols={table.GetElementSymbol(i):i for i in range(1,119)}
        if element not in symbols:raise ValueError("未知元素符号")
        value=symbols[element]
    elif operation in {"order","charge","isotope"}:
        limits={"order":(1,3),"charge":(-8,8),"isotope":(0,300)}
        lo,hi=limits[operation]
        if element is not None or type(value)!=int or not lo<=value<=hi:raise ValueError("数值超出操作范围")
    elif element is not None or value is not None:raise ValueError("该操作无需元素或数值")
    node=ET.Element("graph_edit",operation=operation,value=str(value or 0))
    for key in refs:ET.SubElement(node,"ref",id=key)
    engine.actions.append(node)
    return {"staged":True,"targets":len(refs),"operation":operation}

def attach(engine,smiles,refs=None):
    from ai_fragment_edit import template
    from chemistry_open import Chem,to_cdxml
    # Resolve the same explicit or selected atom scope as the one-atom sprout.
    plan(engine,"sprout",refs=refs,element="C")
    node=engine.actions.pop()
    fragment,marker,root=template(smiles)
    if fragment.GetAtomWithIdx(root).GetChiralTag()!=Chem.ChiralType.CHI_UNSPECIFIED:
        raise ValueError("接入片段的连接原子暂不支持指定手性")
    action=ET.Element("attach_fragment",marker=str(marker+10),root=str(root+10))
    action.text=to_cdxml(fragment,plain_unspecified_bonds=True)
    action.extend(list(node))
    engine.actions.append(action)
    return {"staged":True,"targets":len(action)}

def attachment_shortcut(prompt):
    from ai_fragment_edit import NAMES
    s=re.sub(r"\s+","",prompt).strip("。！!")
    names="|".join(sorted(NAMES,key=len,reverse=True))
    match=re.fullmatch(rf"(?:请)?(?:帮我)?(?:在|给)?{SEL}(?:原子|位点)(?:上)?(?:接上|加上|接|加|添加|连接)(?:一个)?({names})",s)
    return {"smiles":NAMES[match[1]]} if match else None

def layout_shortcut(prompt):
    """Use native selection transforms for explicit distances and angles."""
    s=re.sub(r"\s+","",prompt).strip("。！!")
    prefix=r"(?:请)?(?:帮我)?(?:把|将)?(?:选中(?:的)?|所选(?:的)?)(?:结构|对象|分子|部分)"
    amount=r"(\d+(?:\.\d+)?)"
    rotation=re.fullmatch(prefix+r"(顺时针|逆时针)旋转"+amount+r"(?:度|°)",s)
    if rotation:
        degrees=float(rotation[2])*(1 if rotation[1]=="顺时针" else -1)
        return "transform_objects",dict(target="selection",angle=degrees)
    scale=re.fullmatch(prefix+r"(?:缩放|放大|缩小)(?:到|至|为)"+amount+r"(倍|%)",s)
    if scale:
        factor=float(scale[1])/(100 if scale[2]=="%" else 1)
        return "transform_objects",dict(target="selection",scale=factor)
    move=re.fullmatch(prefix+r"(?:向|往)(左|右|上|下)(?:平移|移动|移)"+amount+r"(?:磅|pt)",s)
    if move:
        dx,dy={"左":(-1,0),"右":(1,0),"上":(0,-1),"下":(0,1)}[move[1]]
        return "move_objects",dict(target="selection",dx=dx*float(move[2]),dy=dy*float(move[2]))
    return None
