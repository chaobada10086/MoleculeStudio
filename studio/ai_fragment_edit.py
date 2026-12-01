"""Plan single-attachment edits against the canvas atom and bond graph."""
import re
import xml.etree.ElementTree as ET

# Names only translate natural language to fragments; matching and grafting are shared.
NAMES = {"甲基":"*C","乙基":"*CC","正丙基":"*CCC","异丙基":"*C(C)C","叔丁基":"*C(C)(C)C",
         "苯基":"*c1ccccc1","苄基":"*Cc1ccccc1","环己基":"*C1CCCCC1","羟基":"*O",
         "甲氧基":"*OC","乙氧基":"*OCC","氨基":"*N","氰基":"*C#N","硝基":"*[N+](=O)[O-]",
         "氟":"*F","氯":"*Cl","溴":"*Br","碘":"*I","苯乙基":"*CCc1ccccc1","乙酰基":"*C(C)=O"}
ANCHORS={"氮":"N","氧":"O","硫":"S","碳":"C"}

def quick_args(prompt):
    names="|".join(sorted(NAMES,key=len,reverse=True))
    pattern=(r"(?:请)?(?:帮我)?(?:把|将)?(?:(?:选中(?:的)?|所选)(?:支链|片段|取代基|基团)?)?"
             r"(?:(氮|氧|硫|碳|N|O|S|C)(?:原子)?上的?)?(所有|全部|每个)?"
             rf"({names})?(都|全部)?(?:替换|编辑|换|改|变)(?:成|为)({names})[。！!]?")
    m=re.fullmatch(pattern,re.sub(r"\s+","",prompt),re.I)
    if not m:return None
    anchor,all_before,old,all_after,new=m.groups()
    return dict(old=NAMES.get(old,""),new=NAMES[new],anchor=ANCHORS.get(anchor,(anchor or "").upper()),
                multiple=bool(all_before or all_after))

def template(smiles):
    from chemistry_open import Chem
    if not isinstance(smiles,str) or len(smiles)>3000:
        raise ValueError("片段 SMILES 过长或无效")
    mol=Chem.MolFromSmiles(smiles)
    if mol is None or not 2<=mol.GetNumAtoms()<=200 or len(Chem.GetMolFrags(mol))!=1:
        raise ValueError("片段需要 1–199 个原子和一个 * 连接标记")
    marks=[a for a in mol.GetAtoms() if a.GetAtomicNum()==0]
    if len(marks)!=1 or marks[0].GetDegree()!=1 or marks[0].GetBonds()[0].GetBondType()!=Chem.BondType.SINGLE:
        raise ValueError("用一个单键连接的 * 标记保留骨架的位置")
    return mol,marks[0].GetIdx(),marks[0].GetNeighbors()[0].GetIdx()

def plan(engine,old,new,anchor="",multiple=False,target="auto"):
    from chemistry_open import Chem,to_cdxml
    if not isinstance(multiple,bool):raise ValueError("multiple 必须是布尔值")
    if engine.scene_truncated:raise ValueError("画布结构清单不完整，请拆分后再发送")
    if engine.actions:raise ValueError("请在独立的编辑请求中执行片段替换")
    atoms=[a for a in engine.scene if a['kind']=='atom']
    idx={a['ref']:i for i,a in enumerate(atoms)}
    selected={i for i,a in enumerate(atoms) if a['selected']}
    if target=="auto":scope=selected or set(range(len(atoms)))
    elif target=="document":scope=set(range(len(atoms)))
    elif target=="selection":scope=selected
    else:scope={i for i,a in enumerate(atoms) if a.get("molecule")==target}
    edges=[]
    graph=Chem.RWMol()
    for a in atoms:
        symbol=a['element'] if a.get("is_element")=="true" else "*"
        atom=Chem.Atom(symbol)
        atom.SetFormalCharge(int(a.get("charge",0)))
        atom.SetIsotope(int(a.get("isotope",0)))
        graph.AddAtom(atom)
    orders={1:Chem.BondType.SINGLE,2:Chem.BondType.DOUBLE,3:Chem.BondType.TRIPLE,5:Chem.BondType.AROMATIC}
    for b in engine.scene:
        if b['kind']!='bond':continue
        i,j=idx[b['begin']],idx[b['end']]
        graph.AddBond(i,j,orders.get(int(b['order']),Chem.BondType.UNSPECIFIED))
        edges.append((i,j))
    graph.UpdatePropertyCache(strict=False)
    Chem.GetSymmSSSR(graph)
    Chem.SetAromaticity(graph)
    sites=[]
    if old:
        source,mark,root=template(old)
        # SMILES dummy atoms match the scaffold regardless of element.
        query=Chem.MolFromSmarts(Chem.MolToSmarts(source).replace("[#0]","[*]"))
        hits=graph.GetSubstructMatches(query,uniquify=False,maxMatches=20001,useChirality=True)
        if len(hits)>20000:raise ValueError("候选过多，请缩小结构范围")
        for match in hits:
            keep,first=match[mark],match[root]
            side=frozenset(match)-{keep}
            if first not in scope or (anchor and atoms[keep]['element']!=anchor):continue
            if any(graph.GetAtomWithIdx(match[a.GetIdx()]).GetDegree()!=a.GetDegree() or
                   int(atoms[match[a.GetIdx()]].get('radical',0)) or
                   int(atoms[match[a.GetIdx()]].get('isotope',0))!=a.GetIsotope() or
                   int(atoms[match[a.GetIdx()]].get('charge',0))!=a.GetFormalCharge()
                   for a in source.GetAtoms() if a.GetIdx()!=mark):continue
            hit=(keep,first,side)
            if hit not in sites:sites.append(hit)
    else:
        boundary=[(j,i) if i in selected else (i,j) for i,j in edges if (i in selected)!=(j in selected)]
        if len(boundary)!=1:raise ValueError("请选中要替换的支链（与骨架通过一根键相连），或写明原取代基名称")
        sites=[(*boundary[0],frozenset(selected))]
    if not sites:raise ValueError("当前范围没有匹配的取代基；缩写内部的位点请先展开")
    if len(sites)>1 and not multiple:raise ValueError(f"找到 {len(sites)} 个匹配位置，请选中目标或写明“全部”")
    occupied=set()
    keepers={k for k,_,_ in sites}
    fragment,marker,root=template(new)
    if fragment.GetAtomWithIdx(root).GetChiralTag()!=Chem.ChiralType.CHI_UNSPECIFIED:
        raise ValueError("暂不支持在新片段的手性中心直接接入，请将连接标记移到相邻的非手性原子")
    payload=to_cdxml(fragment,plain_unspecified_bonds=True)
    for k,f,side in sites:
        if occupied.intersection(side) or keepers.intersection(side):raise ValueError("替换范围重叠，请选中一侧支链")
        occupied.update(side)
        node=ET.Element('replace_fragment',keep=atoms[k]['ref'],first=atoms[f]['ref'],
                        marker=str(marker+10),root=str(root+10))
        node.text=payload
        for i in sorted(side):ET.SubElement(node,'ref',id=atoms[i]['ref'])
        engine.actions.append(node)
    return {"staged":True,"sites":len(sites)}
