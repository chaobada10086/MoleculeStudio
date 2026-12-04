"""Offline naming and 1H shift backend using local open-source chemistry libraries."""
from pathlib import Path
import ast
import collections
import itertools
import math
import json
import tempfile
import re
import subprocess
import sys
import xml.etree.ElementTree as ET

BASE = Path(__file__).resolve().parent
sys.path.insert(0, str(BASE))
RUNTIME = BASE / 'chemistry_runtime'
sys.path.insert(0, str(RUNTIME / 'python-site'))
from rdkit import Chem
from rdkit.Chem import rdDepictor, rdMolDescriptors
from rdkit.Geometry import Point2D


def java(jar, args, text=None):
    result = subprocess.run(
        [str(RUNTIME / 'java/bin/java.exe'), '-Xmx512m', '-Dfile.encoding=UTF-8',
         '-jar', str(RUNTIME / jar), *args], input=text, text=True, encoding='utf-8',
        errors='replace', stdout=subprocess.PIPE, stderr=subprocess.PIPE,
        cwd=RUNTIME, timeout=24, creationflags=getattr(subprocess, 'CREATE_NO_WINDOW', 0))
    if result.returncode:
        raise ValueError('开源化学引擎执行失败：' + result.stderr.strip()[-800:])
    return result.stdout


def ring_name_stereo(name):
    """Resolve numbered tetrahedral descriptors using OPSIN's parent locants."""
    from rdkit.Chem import rdCIPLabeler

    match = re.fullmatch(r'\(([1-9]\d*[RSrs](?:,[1-9]\d*[RSrs]){0,7})\)-(.+)', name)
    if not match:
        return None
    descriptors, parent = match.groups()
    tagged = java('opsin.jar', ['-oextendedsmi'], parent + '\n').strip()
    if not tagged or '\n' in tagged:
        return None
    base = Chem.MolFromSmiles(tagged)
    if base is None or base.GetRingInfo().NumRings() != 1:
        return None

    centers = []
    for item in descriptors.split(','):
        locant, code = item[:-1], item[-1]
        atoms = [a for a in base.GetAtoms() if a.HasProp('molFileValue')
                 and a.GetProp('molFileValue') == locant]
        # OPSIN gives each alkyl branch its own local numbering (even methyl
        # has a '1'). Leading stereodescriptors of a cycloalkane parent refer
        # to the ring; nested substituent descriptors have their own scope.
        if len(atoms) > 1 and re.search(
                r'cyclo(?:prop|but|pent|hex|hept|oct|non|dec)ane(?:-\d+-carboxylic acid)?$',
                parent, re.IGNORECASE):
            atoms = [atom for atom in atoms if atom.IsInRing()]
        if len(atoms) != 1:
            return None
        atom = atoms[0]
        if (not atom.IsInRing() or atom.GetAtomicNum() != 6 or atom.GetTotalDegree() != 4
                or atom.GetChiralTag() != Chem.ChiralType.CHI_UNSPECIFIED):
            return None
        centers.append((atom.GetIdx(), code))
    if len({idx for idx, _ in centers}) != len(centers):
        return None

    result = None
    tags = (Chem.ChiralType.CHI_TETRAHEDRAL_CCW, Chem.ChiralType.CHI_TETRAHEDRAL_CW)
    for choices in itertools.product(tags, repeat=len(centers)):
        candidate = Chem.Mol(base)
        for (idx, _), tag in zip(centers, choices):
            candidate.GetAtomWithIdx(idx).SetChiralTag(tag)
        for atom in candidate.GetAtoms():
            atom.ClearProp('_CIPCode')
        rdCIPLabeler.AssignCIPLabels(candidate)
        if not all(candidate.GetAtomWithIdx(idx).HasProp('_CIPCode')
                   and candidate.GetAtomWithIdx(idx).GetProp('_CIPCode') == code
                   for idx, code in centers):
            continue
        if result is not None and identity(candidate) != identity(result):
            return None
        result = candidate
    return result


def name_or_smiles(value):
    value = value.strip()
    if value and len(value) <= 6000 and not any(c.isspace() for c in value):
        from rdkit import rdBase
        options = Chem.SmilesParserParams()
        options.parseName = False
        with rdBase.BlockLogs():
            molecule = Chem.MolFromSmiles(value, options)
        if molecule is not None and molecule.GetNumAtoms():
            return molecule
    return name_molecule(value)


def name_molecule(name, *, generated=False):
    if not name.strip() or (not generated and len(name) > 6000) or '\n' in name.strip() or '\r' in name.strip():
        raise ValueError('请输入单个英文系统名称或 OPSIN 支持的常用名称')
    output = java('opsin.jar', ['-osmi'], name.strip() + '\n')
    lines = [line.strip() for line in output.splitlines() if line.strip()]
    mol = Chem.MolFromSmiles(lines[0]) if len(lines) == 1 else None
    if mol is None:
        mol = ring_name_stereo(name.strip())
    if mol is None:
        raise ValueError('OPSIN 无法解析该名称，请检查英文命名、括号、位次和立体描述符')
    return mol


def formula_nicknames():
    # RDKit's public abbreviation patterns supplement the project nickname catalog.
    # Exact spelling is significant (for example CN and NC differ chemically).
    from rdkit.Chem import rdAbbreviations
    patterns={a.label:Chem.MolToSmiles(a.mol) for a in rdAbbreviations.GetDefaultAbbreviations()}
    patterns.update({'Me2N':'*N(C)C','NMe2':'*N(C)C','O2N':'*[N+](=O)[O-]',
                     'CO2Me':'*C(=O)OC','COOMe':'*C(=O)OC','MeO2C':'*C(=O)OC',
                     'NHMe':'*NC','MeNH':'*NC','Et2N':'*N(CC)CC','NEt2':'*N(CC)CC'})
    result={}
    for label,smiles in patterns.items():
        mol=Chem.MolFromSmiles(smiles);rdDepictor.Compute2DCoords(mol);Chem.Kekulize(mol,clearAromaticFlags=True)
        fragment=ET.Element('fragment',{'id':'1'})
        for a in mol.GetAtoms():
            pos=mol.GetConformer().GetAtomPosition(a.GetIdx());attrs={'id':str(a.GetIdx()+2),'p':f'{pos.x*20} {-pos.y*20}'}
            if not a.GetAtomicNum():attrs['NodeType']='ExternalConnectionPoint'
            else:
                attrs.update({'Element':str(a.GetAtomicNum()),'NumHydrogens':str(a.GetTotalNumHs())})
                if a.GetFormalCharge():attrs['Charge']=str(a.GetFormalCharge())
            ET.SubElement(fragment,'n',attrs)
        for b in mol.GetBonds():ET.SubElement(fragment,'b',{'id':str(mol.GetNumAtoms()+2+b.GetIdx()),'B':str(b.GetBeginAtomIdx()+2),'E':str(b.GetEndAtomIdx()+2),'Order':str(int(b.GetBondTypeAsDouble()))})
        result[label]=ET.tostring(fragment,encoding='unicode')
    return result


def expand_known_nicknames(root):
    """Fill omitted nickname definitions in a calculation-only XML copy."""
    catalog_path=BASE/'nicknames.json'
    if not catalog_path.exists(): raise ValueError('缺少本地缩写结构库，请修复程序安装')
    catalog=json.loads(catalog_path.read_text(encoding='utf-8'))
    formulas=formula_nicknames()
    for label,fragment in formulas.items():catalog.setdefault(label,fragment)
    used={int(e.get('id')) for e in root.iter() if e.get('id') and e.get('id').isdigit()}
    next_id=1
    def allocate():
        nonlocal next_id
        while next_id in used: next_id+=1
        used.add(next_id);return next_id
    for depth in range(20):
        changed=False
        for node in list(root.iter('n')):
            if node.find('fragment') is not None: continue
            label=''.join(s.text or '' for t in node.findall('t') for s in t.iter('s')).strip()
            if label not in catalog: continue
            if label not in formulas and node.get('NodeType','Element')=='Element' and int(node.get('Element','6')) not in (0,6): continue
            fragment=ET.fromstring(catalog[label]); ids={int(e.get('id')):allocate() for e in fragment.iter() if e.get('id')}
            for element in fragment.iter():
                for key in ('id','B','E','ConnectionOrder','BondOrdering','BondCircularOrdering','CrossingBonds','object'):
                    if key in element.attrib:
                        element.set(key,' '.join(str(ids.get(int(v),int(v))) for v in element.get(key).split()))
            definitions=list(fragment) if fragment.tag=='nickname' else [fragment]
            external=[e for e in fragment.iter('n') if e.get('NodeType')=='ExternalConnectionPoint']
            if len(external)==1 and node.get('p'):
                # The real attachment atom must occupy the original label's
                # position, or RDKit can invert a neighbouring stereocentre
                # when it perceives wedges after fusing the abbreviation.
                endpoint=external[0].get('id');connection=next((b for b in fragment.iter('b')if endpoint in (b.get('B'),b.get('E'))),None)
                if connection is not None:
                    anchor_id=connection.get('E') if connection.get('B')==endpoint else connection.get('B')
                    anchor=next((a for a in fragment.iter('n')if a.get('id')==anchor_id),None)
                    if anchor is not None and anchor.get('p'):
                        px,py=map(float,node.get('p').split());ax,ay=map(float,anchor.get('p').split())
                        scale=float(root.get('BondLength','30'))/30.
                        for a in fragment.iter('n'):
                            if a.get('p'):
                                x,y=map(float,a.get('p').split());a.set('p',f'{px+(x-ax)*scale:.10f} {py+(y-ay)*scale:.10f}');a.attrib.pop('xyz',None)
            if not external:
                # Complete reagents (S8, carbonate salts) have no attachment point.
                # Inline all of their components rather than retaining a dummy atom.
                incident=[b for b in root.iter('b') if node.get('id') in (b.get('B'),b.get('E'))]
                if incident: raise ValueError('缩写 '+label+' 表示完整试剂，没有可连接的取代基位点')
                parent=next(p for p in root.iter() if node in list(p));parent.remove(node)
                for definition in definitions:
                    for child in list(definition):parent.append(child)
            else:
                node.set('NodeType','Nickname');node.attrib.pop('NumHydrogens',None)
                for definition in definitions:node.append(definition)
            changed=True
        if not changed:return
    raise ValueError('缩写定义循环或嵌套过深，无法展开')


def expand_display(source):
    """Inline explicit nickname fragments without rebuilding the surrounding graph."""
    root=ET.fromstring(source)
    expand_known_nicknames(root)
    identity=Chem.MolToSmiles(one_molecule(source,allow_disconnected=True,max_atoms=10000),isomericSmiles=True)
    next_id=max([int(e.get('id')) for e in root.iter() if e.get('id','').isdigit()] or [0])+1
    for depth in range(1024):
        pairs=[(parent,n) for parent in root.iter('fragment') for n in parent.findall('n') if n.find('fragment') is not None]
        if not pairs: break
        # Innermost first so nested nicknames become ordinary nodes too.
        parent,node=pairs[-1]; fragment=node.find('fragment')
        external=[a for a in fragment.findall('n') if a.get('NodeType')=='ExternalConnectionPoint']
        if len(external)!=1: raise ValueError('该缩写需要恰好一个外部连接点，已保留原结构')
        ext=external[0]; connections=[b for b in fragment.findall('b') if ext.get('id') in (b.get('B'),b.get('E'))]
        if len(connections)!=1: raise ValueError('缩写连接点定义不完整')
        link=connections[0]; anchor_id=link.get('E') if link.get('B')==ext.get('id') else link.get('B')
        anchor=next((a for a in fragment.findall('n') if a.get('id')==anchor_id),None)
        if anchor is None: raise ValueError('缩写缺少连接原子')
        incident=[b for b in parent.findall('b') if node.get('id') in (b.get('B'),b.get('E'))]
        if len(incident)>1: raise ValueError('单连接点官能团不能连接多个外部化学键')
        origin=list(map(float,node.get('p','0 0').split())); ap=list(map(float,anchor.get('p','0 0').split()))
        ep=list(map(float,ext.get('p','0 0').split()))
        scale=1.;angle=0.
        lengths=[]
        nodes={a.get('id'):a for a in fragment.findall('n')}
        for b in fragment.findall('b'):
            if b.get('B') in nodes and b.get('E') in nodes:
                aa=list(map(float,nodes[b.get('B')].get('p','0 0').split()));bb=list(map(float,nodes[b.get('E')].get('p','0 0').split()))
                length=math.hypot(aa[0]-bb[0],aa[1]-bb[1])
                if length>1e-6:lengths.append(length)
        if lengths:scale=float(root.get('BondLength','14.4'))/sorted(lengths)[len(lengths)//2]
        if incident:
            b=incident[0];other=b.get('E') if b.get('B')==node.get('id') else b.get('B')
            neighbor=next((a for a in parent.findall('n') if a.get('id')==other),None)
            if neighbor is not None:
                np=list(map(float,neighbor.get('p','0 0').split()))
                angle=math.atan2(origin[1]-np[1],origin[0]-np[0])-math.atan2(ap[1]-ep[1],ap[0]-ep[0])
        mapping={anchor_id:node.get('id')}
        for a in fragment.iter():
            ident=a.get('id')
            if ident and ident not in mapping:
                mapping[ident]=str(next_id);next_id+=1
        if incident:mapping[link.get('id')]=incident[0].get('id')
        fragment.remove(ext);fragment.remove(link)
        for a in fragment.iter():
            for key in ('id','B','E','ConnectionOrder','BondOrdering','BondCircularOrdering','CrossingBonds','object'):
                if key in a.attrib:a.set(key,' '.join(mapping.get(v,v) for v in a.get(key).split()))
            if a.tag=='n' and a.get('p'):
                x,y=map(float,a.get('p').split());x=(x-ap[0])*scale;y=(y-ap[1])*scale
                a.set('p',f'{origin[0]+x*math.cos(angle)-y*math.sin(angle):.10f} {origin[1]+x*math.sin(angle)+y*math.cos(angle):.10f}')
                a.attrib.pop('xyz',None)
        parent.remove(node)
        for child in list(fragment):parent.append(child)
    else:raise ValueError('缩写嵌套过深')
    if any(n.get('NodeType') in ('Nickname','GenericNickname','ExternalConnectionPoint') for n in root.iter('n')):
        raise ValueError('选中结构包含未知缩写或未定义连接点')
    # Verify valence and stereochemistry are readable before returning anything.
    actual=Chem.MolToSmiles(one_molecule(ET.tostring(root,encoding='unicode'),allow_disconnected=True,max_atoms=10000),isomericSmiles=True)
    if identity!=actual:raise ValueError('展开会改变结构或立体化学，已保留原结构')
    return ET.tostring(root,encoding='unicode')


def one_molecule(source, mime='text/xml', allow_disconnected=False, allow_queries=False, max_atoms=200, preserve_hydrogens=False):
    if mime == 'chemical/x-daylight-smiles':
        mols = [Chem.MolFromSmiles(source.strip())]
    elif mime == 'chemical/x-helm':
        mols = [Chem.MolFromHELM(source.strip())]
    elif mime.startswith('chemical/x-mdl-molfile'):
        mols = [Chem.MolFromMolBlock(source, removeHs=False)]
    else:
        root = ET.fromstring(source)
        # Keep the editable drawing parallel; RDKit needs its own unknown-stereo
        # display hint to avoid inferring E/Z from these two-dimensional coordinates.
        for bond in root.iter('b'):
            if bond.get('Order') == '2' and bond.get('MoleculeStudioUnspecifiedEZ') == 'yes':
                bond.set('Display', 'Wavy')
        expand_known_nicknames(root)
        # Imported/previously expanded nicknames already have child coordinates.
        # Those are a local template frame, while the outer node may have moved
        # during a reaction. Put the attachment atom on its actual parent node
        # before RDKit interprets adjacent wedges; stale template coordinates
        # otherwise turn a true SN2 inversion into apparent retention.
        for node in list(root.iter('n')):
            fragment = node.find('fragment')
            if fragment is None or not node.get('p'): continue
            external = [n for n in fragment.findall('n') if n.get('NodeType') == 'ExternalConnectionPoint']
            if len(external) != 1: continue
            ident = external[0].get('id')
            links = [b for b in fragment.findall('b') if ident in (b.get('B'), b.get('E'))]
            if len(links) != 1: continue
            anchor_id = links[0].get('E') if links[0].get('B') == ident else links[0].get('B')
            anchor = next((n for n in fragment.findall('n') if n.get('id') == anchor_id), None)
            if anchor is None or not anchor.get('p'): continue
            px, py = map(float, node.get('p').split()[:2]); ax, ay = map(float, anchor.get('p').split()[:2])
            for child in fragment.iter('n'):
                if child.get('p'):
                    x, y = map(float, child.get('p').split()[:2]); child.set('p', f'{x+px-ax:.12g} {y+py-ay:.12g}')
        # A labelled R group must never be silently treated as a carbon atom.
        for node in root.iter('n'):
            kind = node.get('NodeType', '')
            if not allow_queries and kind in ('GenericNickname', 'Unspecified', 'VariableAttachment'):
                raise ValueError('结构包含未定义的 R 基团或连接点，请先补全结构')
        # RDKit clears its internal CDX atom IDs. Its supported reaction atom-map
        # parser retains an exact ID correspondence, even with coincident/rounded
        # coordinates and nested abbreviations. Add maps to this temporary XML
        # only; erase them from the molecule before any chemical calculations.
        for parent in root.iter():
            for child in list(parent):
                if child.tag == 'scheme': parent.remove(child)
        node_ids=[int(n.get('id')) for n in root.iter('n') if n.get('id')]
        if len(set(node_ids))!=len(node_ids): raise ValueError('结构包含重复原子编号，无法安全建立对应关系')
        page=root.find('page')
        if page is None: raise ValueError('结构文件缺少页面')
        object_ids=[int(e.get('id')) for e in root.iter() if e.get('id') and e.get('id').isdigit()]
        free_id=max(object_ids+[0])+1
        if free_id>2147483645: raise ValueError('结构对象编号超出可处理范围')
        scheme=ET.SubElement(page,'scheme',{'id':str(free_id)})
        ET.SubElement(scheme,'step',{'id':str(free_id+1),'ReactionStepAtomMap':' '.join(str(i) for node_id in node_ids for i in (node_id,node_id))})
        # The open RDKit reader resolves endpoints as it visits a fragment.
        # Our editor permits forward references and interleaves atom/bond rows.
        # Normalize only this temporary adapter input, retaining atom order/IDs.
        for fragment in root.iter('fragment'):
            for bond in list(fragment.findall('b')):
                fragment.remove(bond)
                fragment.append(bond)
        mols=list(Chem.MolsFromCDXML(ET.tostring(root,encoding='unicode'),removeHs=not preserve_hydrogens and not any('MoleculeStudioProjection' in n.attrib for n in root.iter('n'))))
        for parsed in mols:
            if parsed is None: continue
            for atom in parsed.GetAtoms():
                index=atom.GetAtomMapNum()-1
                if 0<=index<len(node_ids): atom.SetIntProp('_STUDIO_CDX_ID',node_ids[index])
                atom.SetAtomMapNum(0)
        from rdkit.Geometry import Point3D
        nodes={int(n.get('id')):n for n in root.iter('n') if n.get('id')}
        edges=list(root.iter('b'))
        def attachment(ident):
            # RDKit replaces a nickname wrapper by its real attachment atom.
            # Resolve that graph identity rather than falling back to coordinates.
            visited=set()
            while ident in nodes and ident not in visited:
                visited.add(ident);fragment=nodes[ident].find('fragment')
                if fragment is None: break
                external=[n.get('id') for n in fragment.findall('n') if n.get('NodeType')=='ExternalConnectionPoint']
                if len(external)!=1: break
                link=next((b for b in fragment.findall('b') if external[0] in (b.get('B'),b.get('E'))),None)
                if link is None: break
                ident=int(link.get('E') if link.get('B')==external[0] else link.get('B'))
            return ident
        for parsed in mols:
            if parsed is None: continue
            ids={a.GetIntProp('_STUDIO_CDX_ID'):a.GetIdx() for a in parsed.GetAtoms() if a.HasProp('_STUDIO_CDX_ID')}
            for ident,node in nodes.items():
                if 'MoleculeStudioProjection' not in node.attrib or ident not in ids: continue
                vectors={}
                for edge in edges:
                    begin,end=int(edge.get('B','0')),int(edge.get('E','0'))
                    key='MoleculeStudioProjectionBegin' if begin==ident else 'MoleculeStudioProjectionEnd' if end==ident else ''
                    other=attachment(end if begin==ident else begin)
                    if key and edge.get(key) and other in ids:vectors[ids[other]]=tuple(map(float,edge.get(key).split()))
                if len(vectors)!=4: continue
                trial=Chem.Mol(parsed);conf=Chem.Conformer(trial.GetNumAtoms());conf.Set3D(True)
                for j in range(trial.GetNumAtoms()):conf.SetAtomPosition(j,Point3D(0,0,0))
                for j,v in vectors.items():conf.SetAtomPosition(j,Point3D(*v))
                trial.RemoveAllConformers();trial.AddConformer(conf);Chem.AssignAtomChiralTagsFromStructure(trial,replaceExistingTags=True)
                parsed.GetAtomWithIdx(ids[ident]).SetChiralTag(trial.GetAtomWithIdx(ids[ident]).GetChiralTag())
    if not mols or any(m is None for m in mols):
        raise ValueError('无法读取完整的分子结构')
    if not allow_disconnected and (len(mols) != 1 or len(Chem.GetMolFrags(mols[0])) != 1):
        raise ValueError('请仅选中一个完整分子后重试；当前选区包含多个组分')
    combined = mols[0]
    for other in mols[1:]: combined = Chem.CombineMols(combined, other)
    mol = combined if preserve_hydrogens else Chem.RemoveHs(combined)
    if not mol.GetNumAtoms() or mol.GetNumAtoms() > max_atoms:
        raise ValueError(f'此功能支持 1–{max_atoms} 个重原子的完整分子')
    if not allow_queries and any(a.GetAtomicNum() == 0 for a in mol.GetAtoms()):
        raise ValueError('结构含未定义的原子或缩写，请先展开并补全结构')
    Chem.SanitizeMol(mol)
    Chem.AssignStereochemistry(mol, cleanIt=True, force=True)
    return mol


def identity(mol):
    return Chem.MolToSmiles(Chem.RemoveHs(mol), canonical=True, isomericSmiles=True)


def local_reference_name(mol):
    """Recover a catalog name only for an exact stereochemical identity."""
    target = identity(mol)
    for path in sorted((BASE / 'ai_plugins' / 'fixtures').glob('*.json')):
        try:
            data = json.loads(path.read_text(encoding='utf-8-sig'))
        except (OSError, ValueError):
            continue
        if not isinstance(data, dict) or not isinstance(data.get('matches'), list):
            continue
        for record in data['matches']:
            if not isinstance(record, dict):
                continue
            name, smiles = record.get('iupac'), record.get('smiles')
            if not isinstance(name, str) or not name.strip() or not isinstance(smiles, str):
                continue
            reference = Chem.MolFromSmiles(smiles)
            if reference is not None and identity(reference) == target:
                return name.strip()
    return None


def systematic_name_candidates(mol):
    """Try established names first, then run the pinned NISPO rules without a length ceiling."""
    from nispo import mol_to_iupac
    yield mol_to_iupac(mol)
    yield local_reference_name(mol)

    from nispo.parent_rules import parent_rules
    from nispo.naming_context import MoleculeContext
    from nispo.rule_engine import _prepare_candidates, _select_best_prepared_candidate

    probe = Chem.Mol(mol)
    rules = parent_rules(Chem)
    for fallback in (False, True):
        if fallback:
            probe.SetProp('_nispo_allow_fragment_substituent_fallback', '1')
            probe.SetProp('_nispo_enable_retained_partial_hydro_fallback', '1')
        prepared = _prepare_candidates(probe, Chem, MoleculeContext(probe, Chem),
                                       rules, max_length=sys.maxsize)
        if prepared:
            best = _select_best_prepared_candidate(prepared)
            yield best
            yield from (item.output_name for item in prepared)


# An absolute stereo prefix belongs to the parent or substituent that follows
# it. Leave relative descriptors and stereochemistry implied by names intact.
_ABSOLUTE_STEREO = re.compile(r"\((?:\d*[a-z']*[RSEZrs],)*\d*[a-z']*[RSEZrs]\)-")


def _stereo_sites(molecule):
    """CIP labels keyed by a single atom or the two ends of a double bond."""
    from rdkit.Chem import rdCIPLabeler

    mol = Chem.Mol(molecule)
    for item in itertools.chain(mol.GetAtoms(), mol.GetBonds()):
        if item.HasProp('_CIPCode'):
            item.ClearProp('_CIPCode')
    rdCIPLabeler.AssignCIPLabels(mol)
    sites = {(a.GetIdx(),): a.GetProp('_CIPCode') for a in mol.GetAtoms() if a.HasProp('_CIPCode')}
    for bond in mol.GetBonds():
        if bond.HasProp('_CIPCode'):
            ends = tuple(sorted((bond.GetBeginAtomIdx(), bond.GetEndAtomIdx())))
            sites[ends] = bond.GetProp('_CIPCode')
    return sites


def _mapped_stereo_sites(source, atom_map):
    return {tuple(sorted(atom_map[i] for i in site)): code for site, code in _stereo_sites(source).items()}


def _name_with_mapped_stereo(mol, base):
    """Determine which numbered positions each bracketed name can describe."""
    def locant_order(value):
        return int(re.match(r'\d+', value)[0]), value

    bare = java('opsin.jar', ['-oextendedsmi'], base + '\n').strip()
    template = Chem.MolFromSmiles(bare) if bare else None
    if template is None or template.GetNumAtoms() != mol.GetNumAtoms():
        return None
    source_to_template = template.GetSubstructMatch(mol, useChirality=False)
    if not source_to_template:
        return None
    wanted = _mapped_stereo_sites(mol, source_to_template)
    implicit = _stereo_sites(template)
    if wanted == implicit:
        return base

    labels = {}
    for atom in template.GetAtoms():
        if atom.HasProp('molFileValue'):
            for value in atom.GetProp('molFileValue').split(';'):
                if re.fullmatch(r"\d+[a-z']*", value):
                    labels[atom.GetIdx()] = value
                    break
    locants = {}
    for site in wanted:
        numbers = [labels[i] for i in site if i in labels]
        if numbers:
            locants[site] = min(numbers, key=locant_order)

    # Probe each scope independently. OPSIN may ignore inapplicable test
    # descriptors here; only the final strict, whole-molecule parse can pass.
    trial = {v + ('R' if len(site) == 1 else 'E') for site, v in locants.items()}
    if not trial:
        return None
    prefix = '(' + ','.join(sorted(trial, key=locant_order)) + ')-'
    scopes = [0] + [match.end() for match in re.finditer(r'[\[(]', base)]
    queries = [base[:pos] + prefix + base[pos:] for pos in scopes]
    rows = java('opsin.jar', ['-s', '-oextendedsmi'], '\n'.join(queries) + '\n').splitlines()
    if len(rows) != len(scopes):
        return None
    assignments = {}
    for pos, row in zip(scopes, rows):
        test = Chem.MolFromSmiles(row) if row else None
        if test is None or test.GetNumAtoms() != template.GetNumAtoms():
            continue
        mapping = template.GetSubstructMatch(test, useChirality=False)
        if not mapping:
            continue
        for site, observed in _mapped_stereo_sites(test, mapping).items():
            if site not in locants or observed == implicit.get(site):
                continue
            pair = ('R', 'S') if len(site) == 1 else ('E', 'Z')
            desired = wanted[site]
            if observed in pair and desired in pair:
                # A substituent's priority order can change upon attachment.
                descriptor = pair[0] if observed == desired else pair[1]
                assignments[site] = pos, locants[site] + descriptor

    if any(site not in assignments and implicit.get(site) != code for site, code in wanted.items()):
        return None
    groups = collections.defaultdict(list)
    for pos, descriptor in assignments.values():
        groups[pos].append(descriptor)
    for pos, descriptors in sorted(groups.items(), reverse=True):
        if len(set(descriptors)) != len(descriptors):
            return None
        prefix = '(' + ','.join(sorted(descriptors, key=locant_order)) + ')-'
        base = base[:pos] + prefix + base[pos:]
    return base


def systematic_name(mol):
    expected = identity(mol)
    def connectivity(molecule):
        copy = Chem.RemoveHs(molecule)
        Chem.RemoveStereochemistry(copy)
        return identity(copy)

    expected_graph = connectivity(mol)
    matched_graph = False
    repaired_bases = set()
    tried = set()
    for name in systematic_name_candidates(mol):
        if not name or name in tried:
            continue
        tried.add(name)
        try:
            recovered = name_molecule(name, generated=True)
        except ValueError:
            continue
        if identity(recovered) == expected:
            return name
        if connectivity(recovered) != expected_graph:
            continue
        matched_graph = True
        base = _ABSOLUTE_STEREO.sub('', name)
        if base in repaired_bases:
            continue
        repaired_bases.add(base)
        try:
            repaired = _name_with_mapped_stereo(mol, base)
            if repaired and repaired not in tried:
                tried.add(repaired)
                if identity(name_molecule(repaired, generated=True)) == expected:
                    return repaired
        except ValueError:
            continue
    if matched_graph:
        raise ValueError('候选名称回读后的原子连接与所选结构一致，但立体化学未能完全匹配，无法确认系统名称')
    if tried:
        raise ValueError('已生成候选系统名称，但没有一个能通过 OPSIN 回读还原为当前结构（含立体化学）')
    raise ValueError('本地命名规则未生成候选名称，参考库中也没有完全匹配的结构')


def face_site(mol, atom_number, side):
    """Rotate the depiction so the open sector of an atom faces its partner."""
    if not 1 <= atom_number <= mol.GetNumAtoms() or side not in ('left','right'):
        raise ValueError('face_site 需要有效的原子序号和 left/right')
    if not mol.GetNumBonds():
        return
    conf = mol.GetConformer()
    points = [conf.GetAtomPosition(i) for i in range(mol.GetNumAtoms())]
    origin = points[atom_number-1]
    samples = [(p.x,p.y) for i,p in enumerate(points) if i != atom_number-1]
    lengths = []
    for bond in mol.GetBonds():
        a,b = points[bond.GetBeginAtomIdx()],points[bond.GetEndAtomIdx()]
        lengths.append(math.hypot(a.x-b.x,a.y-b.y))
        samples.append(((a.x+b.x)/2,(a.y+b.y)/2))
    unit = max(.001, sorted(lengths)[len(lengths)//2])
    samples = [((x-origin.x)/unit,(y-origin.y)/unit) for x,y in samples]
    def cost(angle):
        dx,dy = math.cos(angle),math.sin(angle)
        penalty = 0.
        for x,y in samples:
            along = dx*x+dy*y
            if along>0:
                clearance = abs(dx*y-dy*x)
                penalty += max(0.,.8-clearance)**2 / (.4+along) + .002*along
        return penalty
    target = 0 if side=='right' else math.pi
    ray = min((target+k*math.pi/6 for k in range(12)),key=cost)
    cos,sin = math.cos(target-ray),math.sin(target-ray)
    for i,p in enumerate(points):
        conf.SetAtomPosition(i,(cos*p.x-sin*p.y,sin*p.x+cos*p.y,p.z))


def to_cdxml(mol, explicit_hydrogens=False, preserve_coordinates=False, plain_unspecified_bonds=False):
    # WedgeMolBonds replaces SMILES bond directions used by RemoveHs.
    # Compare the payload to the untouched input, never to the wedged copy.
    expected_identity = identity(mol)
    # A stereogenic alkene with unspecified E/Z must remain unspecified after
    # coordinate-based readers inspect its drawing.
    unspecified_double_bonds = {info.centeredOn for info in Chem.FindPotentialStereo(mol)
        if info.type == Chem.StereoType.Bond_Double and info.specified != Chem.StereoSpecified.Specified}
    work = Chem.Mol(mol)
    if not preserve_coordinates or not work.GetNumConformers():
        rdDepictor.Compute2DCoords(work)
        from branched_alkyl_layout import molecule as project_alkyl
        project_alkyl(work)
    Chem.WedgeMolBonds(work, work.GetConformer())
    kekule = Chem.Mol(work)
    Chem.Kekulize(kekule, clearAromaticFlags=True)
    conf = work.GetConformer()
    # RDKit normally uses 1.5-unit bonds, CoordGen uses 1.0 and database
    # coordinates may use another scale. Match the declared 30 pt bond length
    # while preserving all relative geometry and stereochemistry.
    lengths = sorted((conf.GetAtomPosition(b.GetBeginAtomIdx()) -
                      conf.GetAtomPosition(b.GetEndAtomIdx())).Length() for b in work.GetBonds())
    lengths = [v for v in lengths if math.isfinite(v) and v > 1e-8]
    median = (lengths[len(lengths)//2] + lengths[(len(lengths)-1)//2]) / 2 if lengths else 1.5
    coordinate_scale = 30.0 / median

    def build(y_sign, swap_wedges):
        root = ET.Element('CDXML', {'BondLength': '30', 'LabelFont': '3', 'LabelSize': '10',
                                   'LineWidth': '0.6', 'BondSpacing': '18'})
        fonts = ET.SubElement(root, 'fonttable')
        ET.SubElement(fonts, 'font', {'id': '3', 'charset': 'iso-8859-1', 'name': 'Arial'})
        page = ET.SubElement(root, 'page', {'id': '1'})
        frag = ET.SubElement(page, 'fragment', {'id': '2'})
        for atom in work.GetAtoms():
            point = conf.GetAtomPosition(atom.GetIdx())
            attrs = {'id': str(atom.GetIdx()+10), 'Element': str(atom.GetAtomicNum()),
                     'p': f'{point.x*coordinate_scale:.8f} {y_sign*point.y*coordinate_scale:.8f}'}
            if atom.GetFormalCharge(): attrs['Charge'] = str(atom.GetFormalCharge())
            if atom.GetIsotope(): attrs['Isotope'] = str(atom.GetIsotope())
            if explicit_hydrogens or atom.GetAtomicNum() not in (1, 6) or atom.GetNumExplicitHs():
                attrs['NumHydrogens'] = str(atom.GetTotalNumHs())
            if atom.GetAtomicNum() == 0:
                # CDXML represents this R group by node type and label alone.
                del attrs['Element']
                attrs['NodeType'] = 'GenericNickname'
            node = ET.SubElement(frag, 'n', attrs)
            if atom.GetAtomicNum() not in (1, 6):
                text = ET.SubElement(node, 't')
                hydrogens = atom.GetTotalNumHs()
                symbol = atom.GetSymbol() if atom.GetAtomicNum() else 'R'
                label = symbol + ('H' + (str(hydrogens) if hydrogens > 1 else '') if hydrogens else '')
                ET.SubElement(text, 's', {'font': '3', 'size': '10', 'face': '96'}).text = label
        for bond in work.GetBonds():
            direction = bond.GetBondDir()
            attrs = {'id': str(1000+bond.GetIdx()), 'B': str(10+bond.GetBeginAtomIdx()),
                     'E': str(10+bond.GetEndAtomIdx()), 'Order': format(kekule.GetBondWithIdx(bond.GetIdx()).GetBondTypeAsDouble(), 'g')}
            if direction == Chem.BondDir.BEGINWEDGE:
                attrs['Display'] = 'WedgedHashBegin' if swap_wedges else 'WedgeBegin'
            if direction == Chem.BondDir.BEGINDASH:
                attrs['Display'] = 'WedgeBegin' if swap_wedges else 'WedgedHashBegin'
            if bond.GetIdx() in unspecified_double_bonds:
                if plain_unspecified_bonds:
                    attrs['MoleculeStudioUnspecifiedEZ'] = 'yes'
                else:
                    attrs['Display'] = 'Wavy'
            ET.SubElement(frag, 'b', attrs)
        return ET.tostring(root, encoding='unicode')

    # A few readers disagree on whether CDXML's screen-down Y and wedge direction
    # already account for the reflection.  Try the two wedge polarities and the
    # two Y conventions, but accept ONLY a payload that round-trips to the input
    # stereochemistry.  This fixes false "stereo validation failed" errors on
    # crowded dienes/ring systems without ever accepting a different isomer.
    has_placeholders = any(atom.GetAtomicNum()==0 for atom in mol.GetAtoms())
    for y_sign, swap_wedges in ((-1, False), (-1, True), (1, False), (1, True)):
        output = build(y_sign, swap_wedges)
        try:
            has_h_nodes = any(atom.GetAtomicNum()==1 for atom in mol.GetAtoms())
            parsed = one_molecule(output, allow_disconnected=True, allow_queries=has_placeholders, max_atoms=400, preserve_hydrogens=has_h_nodes)
            if has_h_nodes and parsed.GetNumAtoms()!=mol.GetNumAtoms():
                raise ValueError("显式氢未通过 CDXML 往返校验")
            got = identity(parsed)
        except Exception:
            continue
        if got == expected_identity:
            return '<?xml version="1.0" encoding="UTF-8"?>\n' + output
    raise ValueError('结构绘图序列化未通过立体化学校验（已尝试 4 种楔形/坐标编码），已保留原文档')


def nmr_structure(mol):
    """An expanded display copy with the exact source IDs; never edits input XML."""
    root=ET.fromstring(to_cdxml(mol, explicit_hydrogens=True))
    ids={10+a.GetIdx():a.GetIntProp('_STUDIO_CDX_ID') for a in mol.GetAtoms()}
    used=set(ids.values()); next_id=1
    for element in root.iter():
        if element.tag=='n': element.set('id',str(ids[int(element.get('id'))]))
        elif element.tag in ('page','fragment','b'):
            while next_id in used: next_id+=1
            element.set('id',str(next_id));used.add(next_id);next_id+=1
        if element.tag=='b':
            element.set('B',str(ids[int(element.get('B'))]));element.set('E',str(ids[int(element.get('E'))]))
    return ET.tostring(root,encoding='unicode')


def simple_proton_splitting(mol, entries, per_parent, symmetry):
    """Topology-based n+1 approximation; all vicinal protons share assumed J."""
    parents = sorted({r['parent'] for r in entries})
    hints = []
    for parent in parents:
        atom = mol.GetAtomWithIdx(parent)
        if atom.GetAtomicNum() != 6:
            return None
        # H-F and other heteronuclear couplings are outside this simple model.
        if any(n.GetAtomicNum() in (9, 15) for n in atom.GetNeighbors()):
            return None
        coupled = []
        for neighbor in atom.GetNeighbors():
            j = neighbor.GetIdx()
            if neighbor.GetAtomicNum() != 6 or j not in per_parent or symmetry[j] == symmetry[parent]:
                continue
            bond = mol.GetBondBetweenAtoms(parent, j)
            if atom.GetIsAromatic():
                if not neighbor.GetIsAromatic() or not bond.GetIsAromatic():
                    return None
            elif (atom.GetHybridization() != Chem.HybridizationType.SP3 or
                  neighbor.GetHybridization() != Chem.HybridizationType.SP3 or
                  bond.GetBondType() != Chem.BondType.SINGLE):
                return None
            if any(n.GetAtomicNum() in (9, 15) for n in neighbor.GetNeighbors()):
                return None
            neighbor_rows = per_parent[j]
            coupled.extend(float(r['shift_ppm']) for r in neighbor_rows)
        if not coupled:
            # Long-range aromatic and other couplings cannot be inferred here.
            if atom.GetIsAromatic() or atom.GetHybridization() != Chem.HybridizationType.SP3:
                return None
            hints.append((0, 0.0))
        else:
            count = len(coupled)
            if count > 12:
                return None
            center = sum(float(r['shift_ppm']) for r in entries)/len(entries)
            hints.append((count, min(coupled, key=lambda shift: abs(shift-center))))
    if not hints or any(h[0] != hints[0][0] for h in hints):
        return None
    center = sum(float(r['shift_ppm']) for r in entries)/len(entries)
    return hints[0][0], min((h[1] for h in hints), key=lambda shift: abs(shift-center))


def predict_ml_nmr(mol, nucleus, solvent=None):
    if solvent in (None, "", "unknown"):
        solvent = "cdcl3"
    # Isolated, CPU-only Python runtime. Bundled checkpoints are verified by CSP5;
    # refuse missing checkpoints instead of letting the package fetch at runtime.
    import os
    target_number={'1H':1,'13C':6,'19F':9}[nucleus]
    target_count=sum(a.GetTotalNumHs() for a in mol.GetAtoms()) if nucleus=='1H' else sum(a.GetAtomicNum()==target_number for a in mol.GetAtoms())
    if not target_count: raise ValueError({'1H':'当前结构不含可预测的氢原子','13C':'当前结构不含碳原子','19F':'当前结构不含氟原子，无需预测氟谱'}[nucleus])
    os.environ.setdefault('OMP_NUM_THREADS', '2')
    os.environ.setdefault('MKL_NUM_THREADS', '2')
    # Prefer the interpreter's ABI-matched native packages; this directory
    # supplies CSP5 and its checkpoints when not installed in the runtime.
    sys.path.append(str(RUNTIME / 'nmr-ml-site'))
    import torch
    torch.set_num_threads(2)
    from csp5 import predict_mols
    from csp5.model_registry import get_model_spec
    from rdkit.Chem import AllChem
    atom_number = {'1H':1, '13C':6, '19F':9}[nucleus]
    explicit = Chem.AddHs(Chem.Mol(mol))
    target_count = sum(a.GetAtomicNum()==atom_number for a in explicit.GetAtoms())
    if not target_count: raise ValueError({'1H':'当前结构不含可预测的氢原子', '13C':'当前结构不含碳原子', '19F':'当前结构不含氟原子，无需预测氟谱'}[nucleus])
    # Preserve isotope identities for observability, and feed the shift model
    # its supported elemental representation without changing atom indices.
    isotope_mass={'1H':1,'13C':13,'19F':19}[nucleus]
    silent={a.GetIdx() for a in explicit.GetAtoms() if a.GetAtomicNum()==atom_number and a.GetIsotope() not in (0,isotope_mass)}
    for atom in explicit.GetAtoms(): atom.SetIsotope(0)
    if mol.GetNumAtoms()>120: raise ValueError('CSP5 本地预测支持最多 120 个重原子，请缩小选区')
    model = 'CSP5q-'+nucleus
    spec = get_model_spec(nucleus, model_name=model)
    if solvent is not None and solvent not in spec.solvent_vocab:
        raise ValueError('当前模型不支持所选溶剂：'+str(solvent))
    if not spec.weights_path.exists(): raise ValueError('缺少本地模型：'+model+'，请修复核磁运行时')
    explicit.RemoveAllConformers()
    params = AllChem.ETKDGv3(); params.randomSeed=20261020; params.numThreads=2
    if AllChem.EmbedMolecule(explicit, params) < 0: raise ValueError('无法为该分子生成有效的三维构象')
    if AllChem.MMFFHasAllMoleculeParams(explicit): AllChem.MMFFOptimizeMolecule(explicit,maxIters=200)
    else: AllChem.UFFOptimizeMolecule(explicit,maxIters=200)
    result = predict_mols([explicit], nucleus=nucleus, model_name=model, device='cpu', solvent=solvent)
    if solvent is not None and result.solvent_key != solvent:
        raise ValueError('预测模型未使用所选溶剂，已拒绝返回不匹配的结果')
    if result.predictions.empty or result.failures: raise ValueError('CSP5 无法预测该结构：'+'; '.join(map(str,result.failures)))
    rows = result.predictions.to_dict('records')
    if len(rows)!=target_count: raise ValueError('模型输出原子数不完整，已拒绝错标')
    rows=[row for row in rows if int(row['atom_index']) not in silent]
    target_count-=len(silent)
    if not rows: raise ValueError('所选结构没有该核种的可观察原子')
    symmetry = list(Chem.CanonicalRankAtoms(mol, breakTies=False))
    per_parent = collections.defaultdict(list)
    seen = set()
    for row in rows:
        index = int(row['atom_index'])
        if index in seen or not 0<=index<explicit.GetNumAtoms(): raise ValueError('模型返回无效原子映射')
        seen.add(index); atom=explicit.GetAtomWithIdx(index)
        if atom.GetAtomicNum()!=atom_number: raise ValueError('模型返回的核类型与原子不匹配')
        parent = atom.GetNeighbors()[0].GetIdx() if nucleus=='1H' else index
        if parent>=mol.GetNumAtoms(): raise ValueError('氢原子所属原子映射失败')
        row['parent']=parent
        for key in ['shift_ppm','shift_std_ppm','shift_q05_ppm','shift_q95_ppm']:
            if not math.isfinite(float(row[key])): raise ValueError('模型返回了非有限预测值')
        per_parent[parent].append(row)
    groups=collections.defaultdict(list)
    for parent, entries in per_parent.items():
        entries.sort(key=lambda r:r['shift_ppm'])
        # Methyl/heteroatom H are rotation-averaged; resolved methylene H remain
        # separate when the model predicts different environments.
        split = nucleus=='1H' and len(entries)==2 and mol.GetAtomWithIdx(parent).GetAtomicNum()==6 and abs(entries[0]['shift_ppm']-entries[1]['shift_ppm'])>.12
        for i,row in enumerate(entries): groups[(symmetry[parent], i if split else 0)].append(row)
    low,high={'1H':(.25,.6),'13C':(3.,8.),'19F':(5.,15.)}[nucleus]
    records=['NMR'+nucleus+'\t1', 'formula\t'+rdMolDescriptors.CalcMolFormula(mol), f'coverage\t{len(rows)}\t{target_count}', 'engine\t'+model+' 0.3.1 / CPU',
             'mapping\t'+str(int(all(a.HasProp('_STUDIO_CDX_ID') for a in mol.GetAtoms()))),
             'solvent\t'+(result.solvent_key or 'unknown'),
             'warning\t单个三维构象；'+('溶剂未指定' if solvent is None else '溶剂条件：'+solvent)+'；'+('一阶裂分示意：相邻氢统一假定 J=7 Hz，未预测真实耦合；不含偕偶合、长程耦合和强耦合。' if nucleus=='1H' else '仅显示化学位移，不模拟 J 耦合。'),
             'warning\tσ 来源于模型分位区间，不代表实验准确率；罕见或训练集之外的环境仍可能失准。']
    if solvent in ('d2o','cd3od'):
        records.append('warning\t未模拟 H/D 交换：OH/NH 等可交换氢的预测峰可能在该溶剂的实验谱中消失。')
    records.extend('warning\t'+str(w).replace('\t',' ').replace('\n',' ') for w in result.warnings)
    peaks=[]
    for entries in groups.values():
        ppm=sum(float(r['shift_ppm']) for r in entries)/len(entries)
        std=max(float(r['shift_std_ppm']) for r in entries)
        q05=min(float(r['shift_q05_ppm']) for r in entries); q95=max(float(r['shift_q95_ppm']) for r in entries)
        quality='good' if std<=low else 'medium' if std<=high else 'rough'
        ids=sorted({mol.GetAtomWithIdx(r['parent']).GetIntProp('_STUDIO_CDX_ID') if mol.GetAtomWithIdx(r['parent']).HasProp('_STUDIO_CDX_ID') else r['parent']+1 for r in entries})
        reason=f'CSP5q; σ={std:.3f} ppm; q05–q95={q05:.3f}–{q95:.3f} ppm'
        hint=simple_proton_splitting(mol,entries,per_parent,symmetry) if nucleus=='1H' else None
        mult=(('s','d','t','q','quint','sext','sept')[hint[0]] if hint[0]<=6 else 'm')+'（示意）' if hint else '—'
        extra=f"\t{hint[0]}\t{hint[1]:.6f}" if hint else ''
        peaks.append((ppm,f"peak\t{ppm:.4f}\t{len(entries):.4f}\t{','.join(map(str,ids))}\t{mult}\t{reason}\t{quality}{extra}"))
    records.extend(line for _,line in sorted(peaks,reverse=True))
    if all(a.HasProp('_STUDIO_CDX_ID') for a in mol.GetAtoms()):
        try: records.append('structure\t'+nmr_structure(mol))
        except ValueError: records.append('warning\t重新布局未通过立体化学校验，保留原绘图用于标注。')
    return '\n'.join(records)+'\n'



def gaussian_cartesian_molecule(source):
    from rdkit.Chem import rdDetermineBonds
    sections=re.split(r'\n\s*\n',source.replace('\r','').strip())
    if len(sections)<3:raise ValueError('Gaussian 文件缺少笛卡尔坐标。')
    route,title,geometry=sections[:3]
    rows=geometry.strip().splitlines()
    charge=int(rows.pop(0).split()[0])
    atoms=[]
    for row in rows:
        fields=row.replace(',',' ').split()
        if len(fields) not in (4,5):raise ValueError('请选择笛卡尔坐标形式的 Gaussian 输入文件。')
        sym=fields[0]
        if sym.isdigit():sym=Chem.GetPeriodicTable().GetElementSymbol(int(sym))
        xyz=[float(v.replace('D','E')) for v in fields[-3:]]
        if re.search(r'units\s*=\s*(bohr|au)',route,re.I):xyz=[v*.529177210903 for v in xyz]
        atoms.append(sym+' '+' '.join(map(str,xyz)))
    mol=Chem.MolFromXYZBlock(str(len(atoms))+'\n\n'+'\n'.join(atoms)+'\n')
    if mol is None:raise ValueError('Gaussian 原子坐标无效。')
    if 'connectivity' not in route.lower():
        rdDetermineBonds.DetermineBonds(mol,charge=charge)
        return mol
    if len(sections)<4:raise ValueError('Gaussian 文件缺少连接表。')
    editable=Chem.RWMol(mol)
    orders={1.:Chem.BondType.SINGLE,2.:Chem.BondType.DOUBLE,3.:Chem.BondType.TRIPLE,1.5:Chem.BondType.AROMATIC}
    for row in sections[3].splitlines():
        parts=row.split()
        for i in range(1,len(parts),2):
            editable.AddBond(int(parts[0])-1,int(parts[i])-1,orders[float(parts[i+1])])
    mol=editable.GetMol()
    if charge:rdDetermineBonds.DetermineBondOrders(mol,charge=charge)
    Chem.SanitizeMol(mol)
    return mol


def import_model(source, ext, planar=False):
    from rdkit.Chem import rdDetermineBonds
    import shlex, math, re
    ext = {'sd':'sdf','ent':'pdb','mdl':'mol','v3k':'mol','v3000':'mol','mcif':'cif','mmcif':'cif','com':'gjf'}.get(ext,ext)
    if ext in ('mol','sdf'):
        blocks = source.split('$$$$')
        mol = None
        for number, block in enumerate(blocks):
            if not block.strip(): continue
            if number: block = block.removeprefix('\n')
            part = Chem.MolFromMolBlock(block,removeHs=False,strictParsing=False)
            if part is None: raise ValueError('MOL/SDF 记录无效')
            mol = Chem.CombineMols(mol,part) if mol else part
    elif ext=='cml':
        runtime=str(BASE / 'property_runtime')
        if runtime not in sys.path:sys.path.insert(0,runtime)
        from indigo import Indigo
        reader=Indigo()
        mol=Chem.MolFromMolBlock(reader.loadMolecule(source).molfile(),removeHs=False)
    elif ext=='tpl':
        mol=Chem.MolFromTPLBlock(source)
    elif ext=='gjf':
        mol=gaussian_cartesian_molecule(source)
    elif ext=='mol2':
        mol=Chem.MolFromMol2Block(source,removeHs=False)
    elif ext=='pdb':
        mol=Chem.MolFromPDBBlock(source,removeHs=False)
    elif ext in ('xyz','cif'):
        bonds=[]
        if ext=='cif':
            # Atomic coordinate loops in small-molecule CIF and PDBx/mmCIF.
            tokens=[]
            multiline=False
            for line in source.splitlines():
                if line.startswith(';'):
                    multiline=not multiline
                    if multiline: tokens.append('?')
                elif not multiline:
                    tokens.extend(re.findall(r"""(?:'[^']*'|"[^"]*"|[^\s#]+)""",line.split('#')[0]))
            def key(x):return x.lower().replace('.','_')
            def value(x):return float(x.split('(')[0])
            rows=[];cell={};i=0
            while i<len(tokens):
                tag=key(tokens[i]);i+=1
                if tag.startswith('_cell_') and i<len(tokens):cell[tag]=tokens[i];i+=1
                if tag!='loop_':continue
                fields=[]
                while i<len(tokens) and tokens[i].startswith('_'):fields.append(key(tokens[i]));i+=1
                while fields and i+len(fields)<=len(tokens) and not tokens[i].lower().startswith(('_','loop_','data_','stop_')):
                    row=dict(zip(fields,[x.strip(chr(34)+chr(39)) for x in tokens[i:i+len(fields)]]));i+=len(fields)
                    if '_chem_comp_atom_type_symbol' in row:
                        atom={'_atom_site_type_symbol':row['_chem_comp_atom_type_symbol'],'_atom_site_label':row['_chem_comp_atom_atom_id'],
                              '_atom_site_charge':row.get('_chem_comp_atom_charge','0')}
                        prefix=next((p for p in ('_chem_comp_atom_model_cartn_', '_chem_comp_atom_pdbx_model_cartn_')
                                     if all(row.get(p+axis+('_ideal' if 'pdbx_' in p else ''),'?') not in ('?','.') for axis in 'xyz')),None)
                        if prefix:
                            for axis in 'xyz':atom['_atom_site_cartn_'+axis]=row[prefix+axis+('_ideal' if 'pdbx_' in prefix else '')]
                            rows.append(atom)
                    if '_chem_comp_bond_atom_id_1' in row:
                        bonds.append({'_geom_bond_atom_site_label_1':row['_chem_comp_bond_atom_id_1'],
                                      '_geom_bond_atom_site_label_2':row['_chem_comp_bond_atom_id_2'],
                                      '_geom_bond_type':row.get('_chem_comp_bond_value_order','SING')})
                    if '_atom_site_type_symbol' in row:rows.append(row)
                    if '_geom_bond_atom_site_label_1' in row:bonds.append(row)
            lines=[];labels={};charges=[]
            for row in rows:
                if row.get('_atom_site_pdbx_pdb_model_num','1')!='1':continue
                if '_atom_site_cartn_x' in row:
                    xyz=[value(row['_atom_site_cartn_'+axis]) for axis in 'xyz']
                else:
                    a,b,c=[value(cell['_cell_length_'+k]) for k in 'abc']
                    u,v,g=[math.radians(value(cell['_cell_angle_'+k])) for k in ('alpha','beta','gamma')]
                    x,y,z=[value(row['_atom_site_fract_'+axis]) for axis in 'xyz']
                    t=(math.cos(u)-math.cos(v)*math.cos(g))/math.sin(g)
                    xyz=[a*x+b*y*math.cos(g)+c*z*math.cos(v),b*y*math.sin(g)+c*z*t,c*z*math.sqrt(max(0,1-t*t-math.cos(v)**2))]
                labels[row.get('_atom_site_label',row.get('_atom_site_label_atom_id',''))]=len(lines)
                sym=re.match('[A-Za-z]+',row['_atom_site_type_symbol'])[0].title()
                lines.append(sym+' '+' '.join(map(str,xyz)))
                charge=row.get('_atom_site_charge',row.get('_atom_site_pdbx_formal_charge','0'))
                charges.append(0 if charge in ('.','?') else int(float(charge)))
            source=str(len(lines))+'\n\n'+'\n'.join(lines)+'\n'
        mol=Chem.MolFromXYZBlock(source)
        if mol and ext=='cif':
            for atom,charge in zip(mol.GetAtoms(),charges):atom.SetFormalCharge(charge)
        if mol and bonds:
            mol=Chem.RWMol(mol)
            for row in bonds:
                a,b=[labels[row['_geom_bond_atom_site_label_'+k]] for k in '12']
                order={'D':Chem.BondType.DOUBLE,'T':Chem.BondType.TRIPLE,'A':Chem.BondType.AROMATIC}.get(row.get('_geom_bond_type','S')[0].upper(),Chem.BondType.SINGLE)
                if a!=b and not mol.GetBondBetweenAtoms(a,b):mol.AddBond(a,b,order)
            mol=mol.GetMol()
            for a in mol.GetAtoms():a.SetNoImplicit(False)
            Chem.SanitizeMol(mol)
        elif mol:
            original=Chem.Mol(mol)
            try: rdDetermineBonds.DetermineBonds(mol)
            except Exception:
                mol=original;rdDetermineBonds.DetermineConnectivity(mol)
    else:raise ValueError('不支持的格式')
    if not mol or not mol.GetNumConformers() or not 0<mol.GetNumAtoms()<=1000:raise ValueError('需要可读取的坐标和 1–1000 个原子')
    Chem.Kekulize(mol,clearAromaticFlags=True)
    if mol.GetConformer().Is3D():Chem.AssignStereochemistryFrom3D(mol)
    if planar:
        from rdkit.Chem import rdDepictor
        original=list(mol.GetConformer().GetPositions())
        rdDepictor.Compute2DCoords(mol)
        Chem.WedgeMolBonds(mol,mol.GetConformer())
    root=ET.Element('CDXML',BondLength='14.4')
    page=ET.SubElement(root,'page',id='1');frag=ET.SubElement(page,'fragment',id='2')
    for a in mol.GetAtoms():
        x,y,z=mol.GetConformer().GetAtomPosition(a.GetIdx())
        point=f'{x*9.6:.8f} {-y*9.6:.8f}'
        n=ET.SubElement(frag,'n',id=str(a.GetIdx()+3),Element=str(a.GetAtomicNum()),p=point,xyz=f'{point} {z*9.6:.8f}')
        if planar:
            ox,oy,oz=original[a.GetIdx()]
            n.set('MoleculeStudioOriginalXYZ',f'{ox*9.6} {-oy*9.6} {oz*9.6}')
        if a.GetIsotope():n.set('Isotope',str(a.GetIsotope()))
        if a.GetFormalCharge():n.set('Charge',str(a.GetFormalCharge()))
    for b in mol.GetBonds():
        edge=ET.SubElement(frag,'b',id=str(2000+b.GetIdx()),B=str(3+b.GetBeginAtomIdx()),E=str(3+b.GetEndAtomIdx()),Order=str(int(b.GetBondTypeAsDouble())))
        if planar and b.GetBondDir() in (Chem.BondDir.BEGINWEDGE,Chem.BondDir.BEGINDASH):
            edge.set('Display','WedgeBegin' if b.GetBondDir()==Chem.BondDir.BEGINWEDGE else 'WedgedHashBegin')
    return ET.tostring(root,encoding='unicode')


def export_model(source, extension):
    root = ET.fromstring(source)
    nodes = {int(n.get('id')):n for n in root.iter('n') if n.get('id')}
    mol = one_molecule(source, allow_disconnected=True, preserve_hydrogens=True, max_atoms=1000)
    scale = 1.5 / float(root.get('BondLength', '14.4'))
    coords = Chem.Conformer(mol.GetNumAtoms())
    for atom in mol.GetAtoms():
        node = nodes[atom.GetIntProp('_STUDIO_CDX_ID')]
        values = list(map(float, node.get('xyz',node.get('p','')).split()))
        x,y = values[:2]
        z = values[2] if len(values)>2 else 0.
        coords.SetAtomPosition(atom.GetIdx(),(x*scale,-y*scale,z*scale))
    coords.Set3D(True)
    mol.RemoveAllConformers()
    mol.AddConformer(coords)
    if extension=='v3000':return Chem.MolToMolBlock(mol,forceV3000=True)
    if extension=='cml':return Chem.MolToCMLBlock(mol)
    if extension=='tpl':return Chem.MolToTPLBlock(mol)
    if extension in ('xyz','mol2','gjf'):
        # Coordinate and atom-typed files are routinely read with explicit H.
        mol=Chem.AddHs(mol,addCoords=True)
        coords=mol.GetConformer()
    if extension=='gjf':
        charge=Chem.GetFormalCharge(mol)
        multiplicity=1+sum(a.GetNumRadicalElectrons() for a in mol.GetAtoms())
        lines=['# geom=connectivity','','MoleculeStudio','',f'{charge} {multiplicity}']
        for atom in mol.GetAtoms():
            pos=coords.GetAtomPosition(atom.GetIdx())
            lines.append(f'{atom.GetSymbol()} {pos.x:.8f} {pos.y:.8f} {pos.z:.8f}')
        lines.append('')
        for atom in mol.GetAtoms():
            idx=atom.GetIdx()
            row=[str(idx+1)]
            for bond in atom.GetBonds():
                other=bond.GetOtherAtomIdx(idx)
                if other>idx:row.extend((str(other+1),str(bond.GetBondTypeAsDouble())))
            lines.append(' '.join(row))
        return '\n'.join(lines)+'\n\n'
    if extension=='hydrogens':
        augmented=Chem.AddHs(mol,addCoords=True);conf=augmented.GetConformer();rows=[]
        for i in range(mol.GetNumAtoms(),augmented.GetNumAtoms()):
            anchor=augmented.GetAtomWithIdx(i).GetNeighbors()[0].GetIdx()
            p=conf.GetAtomPosition(anchor);delta=conf.GetAtomPosition(i)-p
            rows.append(' '.join(str(v/scale) for v in (p.x,-p.y,p.z,delta.x,-delta.y,delta.z)))
        return '\n'.join(rows)+'\n'
    if extension in ('cif','mmcif','mol2'):
        atoms=[];bonds=[]
        if extension=='mol2':
            from rdkit.Chem import rdPartialCharges
            rdPartialCharges.ComputeGasteigerCharges(mol)
            charges=[a.GetDoubleProp('_GasteigerCharge') for a in mol.GetAtoms()]
            have_charges=all(math.isfinite(q) for q in charges)
            amides={b.GetIdx() for b in mol.GetBonds() if b.GetBondType()==Chem.BondType.SINGLE
                    and sorted((b.GetBeginAtom().GetAtomicNum(),b.GetEndAtom().GetAtomicNum()))==[6,7]
                    and any(n.GetBondType()==Chem.BondType.DOUBLE and n.GetOtherAtom(c).GetAtomicNum()==8
                            for c in (b.GetBeginAtom(),b.GetEndAtom()) if c.GetAtomicNum()==6 for n in c.GetBonds())}
        else:Chem.Kekulize(mol,clearAromaticFlags=True)
        def label(a):return a.GetSymbol()+str(a.GetIdx()+1)
        for a in mol.GetAtoms():
            pos=' '.join(f'{v:.6f}' for v in coords.GetAtomPosition(a.GetIdx()))
            sym=a.GetSymbol()
            if extension=='mol2':
                hyb={'SP':1,'SP2':2,'SP3':3}.get(str(a.GetHybridization()),3)
                typ=f'{sym}.{hyb}' if sym in ('C','N','O','S','P') else sym
                if a.GetIsAromatic() and sym in ('C','N'):typ=sym+'.ar'
                elif sym=='N' and a.GetDegree()==4:typ='N.4'
                elif sym=='N' and any(b.GetIdx() in amides for b in a.GetBonds()):typ='N.am'
                charge=charges[a.GetIdx()] if have_charges else 0.
                atoms.append(f'{a.GetIdx()+1} {label(a)} {pos} {typ} 1 MOL {charge:.6f}')
            elif extension=='mmcif':atoms.append(f'MOL {label(a)} {sym} {a.GetFormalCharge()} {pos}')
            else:atoms.append(f'{label(a)} {sym} {pos}')
        for b in mol.GetBonds():
            order=int(b.GetBondTypeAsDouble())
            if extension=='mol2':
                kind='ar' if b.GetIsAromatic() else 'am' if b.GetIdx() in amides else str(order)
                bonds.append(f'{b.GetIdx()+1} {b.GetBeginAtomIdx()+1} {b.GetEndAtomIdx()+1} {kind}')
            elif extension=='mmcif':bonds.append(f"MOL {label(b.GetBeginAtom())} {label(b.GetEndAtom())} {('','SING','DOUB','TRIP')[order]}")
            else:bonds.append(f"{label(b.GetBeginAtom())} {label(b.GetEndAtom())} {' SDT'[order]}")
        if extension=='mol2':
            head=['@<TRIPOS>MOLECULE','MoleculeStudio',f'{len(atoms)} {len(bonds)} 0 0 0','SMALL','GASTEIGER' if have_charges else 'NO_CHARGES','','@<TRIPOS>ATOM']
            middle=['@<TRIPOS>BOND']
        elif extension=='mmcif':
            head=['data_MOL','_chem_comp.id MOL','loop_']+['_chem_comp_atom.'+s for s in ('comp_id','atom_id','type_symbol','charge','model_Cartn_x','model_Cartn_y','model_Cartn_z')]
            middle=['loop_']+['_chem_comp_bond.'+s for s in ('comp_id','atom_id_1','atom_id_2','value_order')] if bonds else []
        else:
            head=['data_molecule','loop_']+['_atom_site_'+k for k in ('label','type_symbol','Cartn_x','Cartn_y','Cartn_z')]
            middle=['loop_','_geom_bond_atom_site_label_1','_geom_bond_atom_site_label_2','_geom_bond_type'] if bonds else []
        return '\n'.join(head+atoms+middle+bonds)+'\n'
    if extension in ('sdf','mol'):
        return Chem.MolToMolBlock(mol) + ('$$$$\n' if extension=='sdf' else '')
    if extension=='xyz':
        return Chem.MolToXYZBlock(mol)
    if extension=='pdb':
        return Chem.MolToPDBBlock(mol)
    raise ValueError('未知三维文件格式')


def correlation_map(mol, experiment, solvent):
    """Approximate correlation positions from predicted shifts and connectivity."""
    from rdkit.Chem import AllChem
    hetero = experiment in ('HSQC', 'HMQC', 'HMBC')
    if experiment not in ('HSQC', 'HMQC', 'HMBC', 'COSY', 'NOESY'):
        raise ValueError('未知二维谱类型')
    for atom in mol.GetAtoms():
        atom.SetIntProp('_STUDIO_CDX_ID', atom.GetIdx()+1)

    def shifts(nucleus):
        result = []
        for line in predict_ml_nmr(mol, nucleus, solvent).splitlines():
            if line.startswith('peak\t'):
                _, shift, _, ids, *_ = line.split('\t')
                result.extend((int(idx)-1, float(shift)) for idx in ids.split(','))
        return result

    proton = shifts('1H')
    partner = shifts('13C') if hetero else proton
    distances = Chem.GetDistanceMatrix(mol)
    contacts = set()
    if experiment == 'NOESY':
        explicit = Chem.AddHs(mol)
        params = AllChem.ETKDGv3()
        params.randomSeed = 42
        if AllChem.EmbedMolecule(explicit, params) < 0:
            raise ValueError('无法生成 NOESY 示意图所需构象')
        if AllChem.MMFFHasAllMoleculeParams(explicit):
            AllChem.MMFFOptimizeMolecule(explicit)
        coordinates = Chem.Get3DDistanceMatrix(explicit)
        hydrogen = [(a.GetIdx(), a.GetNeighbors()[0].GetIdx()) for a in explicit.GetAtoms() if a.GetAtomicNum()==1]
        contacts = {(a,b) for i,a in hydrogen for j,b in hydrogen if a!=b and coordinates[i,j]<3.5}

    points = set()
    for a,x in proton:
        for b,y in partner:
            d = distances[a,b]
            if ((experiment in ('HSQC','HMQC') and d==0) or
                (experiment=='HMBC' and d in (1,2)) or
                (experiment=='COSY' and d in (0,1)) or
                (experiment=='NOESY' and (a==b or (a,b) in contacts))):
                points.add((x,y))
    xlo,xhi = min(x for _,x in proton)-0.5,max(x for _,x in proton)+0.5
    pad = 5 if hetero else 0.5
    ylo,yhi = min(y for _,y in partner)-pad,max(y for _,y in partner)+pad
    elements = ['<svg xmlns="http://www.w3.org/2000/svg" width="800" height="620" viewBox="0 0 800 620">',
                '<rect width="100%" height="100%" fill="white"/>',
                f'<text x="70" y="30" font-size="22">{experiment} · 预测相关峰位置</text>',
                '<path d="M75 60V505H740" fill="none" stroke="black"/>']
    for tick in range(6):
        f = tick/5
        elements.append(f'<text x="{75+665*f}" y="528" text-anchor="middle">{xhi-(xhi-xlo)*f:.2f}</text>')
        elements.append(f'<text x="65" y="{65+440*f}" text-anchor="end">{ylo+(yhi-ylo)*f:.2f}</text>')
    for x,y in sorted(points):
        elements.append(f'<ellipse cx="{75+665*(xhi-x)/(xhi-xlo):.2f}" cy="{65+440*(y-ylo)/(yhi-ylo):.2f}" rx="4" ry="3" fill="#186984"><title>{x:.3f}, {y:.3f} ppm</title></ellipse>')
    axis = '¹³C' if hetero else '¹H'
    elements.append(f'<text x="395" y="552">¹H / ppm</text><text x="18" y="310" transform="rotate(-90 18 310)">{axis} / ppm</text>')
    note = '单一构象，质子间距离小于 3.5 Å 的候选接触。' if experiment=='NOESY' else '按键连关系推断候选相关峰。'
    elements.append(f'<text x="75" y="590">{note} 化学位移由 CSP5 预测，点大小不表示峰强。</text></svg>')
    return ''.join(elements)


def _clean_preserving_pose(mol, reference, fixed_ids, scale):
    """Depict each component in its original frame; selected atoms alone can move."""
    original={a.GetIdx():reference[a.GetIntProp('_STUDIO_CDX_ID')]
              for a in mol.GetAtoms()}
    original={i:(p[0]/scale,-p[1]/scale) for i,p in original.items()}
    mappings=[]
    parts=Chem.GetMolFrags(mol,asMols=True,sanitizeFrags=False,fragsMolAtomMapping=mappings)
    final=Chem.Conformer(mol.GetNumAtoms())
    for part,indices in zip(parts,mappings):
        locked={i:Point2D(*original[whole]) for i,whole in enumerate(indices)
                if part.GetAtomWithIdx(i).GetIntProp('_STUDIO_CDX_ID') in fixed_ids}
        # A singly attached selected branch keeps its original exit ray.
        # Constraining the fixed scaffold alone lets the depicter fold a COOH
        # stem into a ring despite leaving every unselected atom unmoved.
        moving=set(range(len(indices)))-set(locked);seen=set()
        for root in sorted(moving):
            if root in seen:continue
            branch=[root];seen.add(root);boundary=[]
            for i in branch:
                for neighbor in part.GetAtomWithIdx(i).GetNeighbors():
                    j=neighbor.GetIdx()
                    if j in locked:boundary.append((i,j))
                    elif j not in seen:seen.add(j);branch.append(j)
            if len(boundary)!=1 or len(branch)<2:continue
            tip,parent=boundary[0];x,y=original[indices[tip]];px,py=original[indices[parent]]
            span=math.hypot(x-px,y-py)
            if span>1e-8:locked[tip]=Point2D(px+(x-px)*1.5/span,py+(y-py)*1.5/span)
        rdDepictor.Compute2DCoords(part,canonOrient=False,clearConfs=True,coordMap=locked,
                                  forceRDKit=True,useRingTemplates=True)
        conf=part.GetConformer()
        points=[(conf.GetAtomPosition(i).x,conf.GetAtomPosition(i).y) for i in range(len(indices))]
        if not locked:
            # A ring system is the visual frame. Align atom identities within the
            # largest one, so changing a side chain cannot swing the ring around.
            rings={a.GetIdx() for a in part.GetAtoms() if a.IsInRing() and not a.HasProp("_STUDIO_LAYOUT_ABBREVIATION")};systems=[]
            while rings:
                system=[min(rings)];rings.remove(system[0])
                for i in system:
                    for a in part.GetAtomWithIdx(i).GetNeighbors():
                        j=a.GetIdx()
                        if j in rings and part.GetBondBetweenAtoms(i,j).IsInRing():rings.remove(j);system.append(j)
                systems.append(system)
            visible=[a.GetIdx() for a in part.GetAtoms() if not a.HasProp("_STUDIO_LAYOUT_ABBREVIATION")]
            frame=max(systems,key=lambda ids:sum(part.GetAtomWithIdx(i).GetMass() for i in ids)) if systems else (visible or list(range(len(indices))))
            old=[original[indices[i]] for i in frame];new=[points[i] for i in frame]
            target=tuple(sum(p[k] for p in old)/len(old) for k in (0,1))
            pivot=tuple(sum(p[k] for p in new)/len(new) for k in (0,1))
            best=None
            for reflect in (1.,-1.):
                dot=cross=0.
                for a,b in zip(new,old):
                    x,y=(a[0]-pivot[0])*reflect,a[1]-pivot[1];u,v=b[0]-target[0],b[1]-target[1]
                    dot+=x*u+y*v;cross+=x*v-y*u
                angle=math.atan2(cross,dot);c,s=math.cos(angle),math.sin(angle)
                trial=[(target[0]+(p[0]-pivot[0])*reflect*c-(p[1]-pivot[1])*s,
                        target[1]+(p[0]-pivot[0])*reflect*s+(p[1]-pivot[1])*c) for p in points]
                score=sum((trial[i][0]-original[indices[i]][0])**2+(trial[i][1]-original[indices[i]][1])**2 for i in frame)
                # Break symmetric-frame ties by the complete drawing's motion.
                score+=1e-7*sum((p[0]-original[indices[i]][0])**2+(p[1]-original[indices[i]][1])**2 for i,p in enumerate(trial))
                if best is None or score<best[0]:best=score,trial
            points=best[1]
            if systems:
                # Rebuild substituents from that aligned ring frame. Merely
                # rotating a canonical depiction can leave chains folded back.
                frame_map={i:Point2D(*points[i]) for i in frame}
                rdDepictor.Compute2DCoords(part,canonOrient=False,clearConfs=True,coordMap=frame_map,
                                          forceRDKit=True,useRingTemplates=True)
                conf=part.GetConformer()
                points=[(conf.GetAtomPosition(i).x,conf.GetAtomPosition(i).y) for i in range(len(indices))]
        for i,whole in enumerate(indices):
            point=(locked[i].x,locked[i].y) if i in locked else points[i]
            final.SetAtomPosition(whole,(point[0],point[1],0.))
    mol.RemoveAllConformers();mol.AddConformer(final,assignId=True)
    from branched_alkyl_layout import molecule as project_alkyl
    project_alkyl(mol,[a.GetIdx() for a in mol.GetAtoms() if a.GetIntProp('_STUDIO_CDX_ID') in fixed_ids])


def _normalize_visible_bonds(root, positions, fixed_ids, target):
    """Project visible bond lengths onto the document grid, keeping locked atoms fixed."""
    degree = collections.Counter()
    edges = []
    hidden = {fragment for node in root.iter('n') for fragment in node.iter('fragment')}
    for page in root.iter('page'):
        for fragment in page.iter('fragment'):
            if fragment in hidden:
                continue
            for bond in fragment.findall('b'):
                a, b = int(bond.get('B')), int(bond.get('E'))
                if a in positions and b in positions:
                    edges.append((a, b))
                    degree.update((a, b))

    constraints = []
    for a, b in edges:
        if a in fixed_ids and b in fixed_ids:
            continue
        # Extend a free terminal bond along its ray without moving its scaffold.
        if a in fixed_ids or (degree[b] == 1 and b not in fixed_ids):
            share = 0.
        elif b in fixed_ids or degree[a] == 1:
            share = 1.
        else:
            share = .5
        constraints.append((a, b, share))

    tolerance = target * 1e-6
    for _ in range(600):
        worst = 0.
        for a, b, share in constraints:
            ax, ay = positions[a]
            bx, by = positions[b]
            dx, dy = bx - ax, by - ay
            distance = math.hypot(dx, dy)
            error = distance - target
            worst = max(worst, abs(error))
            if abs(error) <= tolerance:
                continue
            ux, uy = (dx / distance, dy / distance) if distance else (1., 0.)
            positions[a] = (ax + share * error * ux, ay + share * error * uy)
            positions[b] = (bx - (1. - share) * error * ux, by - (1. - share) * error * uy)
        if worst <= tolerance:
            return
    raise ValueError('当前几何约束下无法统一键长，已保留原结构。可尝试选中整个分子再整理。')


def clean_structure(source):
    """RDKit 2D depiction, keeping the user's atom IDs and collapsed labels."""
    root=ET.fromstring(source)
    fixed_ids={int(i) for i in root.attrib.pop('MoleculeStudioCleanFixedAtoms','').split()}
    expand_known_nicknames(root)
    mol=one_molecule(ET.tostring(root,encoding='unicode'),allow_disconnected=True,allow_queries=True,preserve_hydrogens=True)
    before=identity(mol)
    id_to_index={a.GetIntProp('_STUDIO_CDX_ID'):a.GetIdx() for a in mol.GetAtoms() if a.HasProp('_STUDIO_CDX_ID')}
    if len(id_to_index)!=mol.GetNumAtoms():raise ValueError('开源整理无法建立完整原子映射，保留原结构')
    nodes={int(n.get('id')):n for n in root.iter('n') if n.get('id')}
    aliases={};ports={}
    for node_id,node in nodes.items():
        fragment=node.find('fragment')
        if fragment is None:continue
        endpoints=[n for n in fragment.findall('n') if n.get('NodeType')=='ExternalConnectionPoint']
        connection_order=fragment.get('ConnectionOrder','').split()
        if connection_order:endpoints.sort(key=lambda n:connection_order.index(n.get('id')) if n.get('id') in connection_order else len(connection_order))
        anchors=[]
        for endpoint in endpoints:
            ext=endpoint.get('id')
            bond=next((b for b in fragment.findall('b')if ext in (b.get('B'),b.get('E'))),None)
            if bond is not None:anchors.append(int(bond.get('E') if bond.get('B')==ext else bond.get('B')))
        aliases[node_id]=[int(n.get('id')) for n in fragment.iter('n') if int(n.get('id')) in id_to_index]
        outer=node.get('BondOrdering','').split() or [b.get('id')for b in root.iter('b')if str(node_id) in (b.get('B'),b.get('E'))]
        for bond_id,anchor in zip(outer,anchors):ports[(node_id,int(bond_id))]=anchor
    reference={i:tuple(map(float,n.get('p','0 0').split())) for i,n in nodes.items()}
    locked={i for i in fixed_ids if i in id_to_index}
    for parent,children in aliases.items():
        anchors=[anchor for (node,_),anchor in ports.items() if node==parent and anchor in reference]
        members=anchors or children
        if not members:continue
        centre=tuple(sum(reference[i][axis] for i in members)/len(members) for axis in (0,1))
        shift=tuple(reference[parent][axis]-centre[axis] for axis in (0,1))
        # Hidden fragment definitions use their own coordinates. Dock the real
        # connection atom at the visible abbreviation before constraining it.
        for node in nodes[parent].iter('n'):
            i=int(node.get('id'))
            if i!=parent:reference[i]=tuple(reference[i][axis]+shift[axis] for axis in (0,1))
        if parent in fixed_ids:locked.update(members)
    for children in aliases.values():
        for node_id in children:
            if node_id in id_to_index:mol.GetAtomWithIdx(id_to_index[node_id]).SetBoolProp('_STUDIO_LAYOUT_ABBREVIATION',True)
    scale=float(root.get('BondLength','30'))/1.5
    _clean_preserving_pose(mol,reference,locked,scale)
    for bond in mol.GetBonds():bond.SetBondDir(Chem.BondDir.NONE)
    Chem.WedgeMolBonds(mol,mol.GetConformer())
    conf=mol.GetConformer()
    # Drawing convention for terminal R-N=C=O: carry the substituent axis
    # straight through the heterocumulene, retaining both bond lengths.
    for n in mol.GetAtoms():
        if n.GetAtomicNum()!=7 or n.GetDegree()!=2 or n.GetFormalCharge():continue
        for b in n.GetBonds():
            c=b.GetOtherAtom(n)
            if b.GetBondType()!=Chem.BondType.DOUBLE or c.GetAtomicNum()!=6 or c.GetDegree()!=2:continue
            oxygen=[x.GetOtherAtom(c) for x in c.GetBonds() if x.GetBondType()==Chem.BondType.DOUBLE and x.GetOtherAtom(c).GetAtomicNum()==8 and x.GetOtherAtom(c).GetDegree()==1]
            if not oxygen:continue
            o=oxygen[0];r=next(x for x in n.GetNeighbors() if x.GetIdx()!=c.GetIdx())
            if any(x.GetIntProp('_STUDIO_CDX_ID') in locked or x.HasProp('_STUDIO_LAYOUT_ABBREVIATION') for x in (c,o)):continue
            origin=conf.GetAtomPosition(n.GetIdx());axis=origin-conf.GetAtomPosition(r.GetIdx())
            if axis.Length()<1e-8:continue
            axis/=axis.Length();cl=(conf.GetAtomPosition(c.GetIdx())-origin).Length();ol=(conf.GetAtomPosition(o.GetIdx())-conf.GetAtomPosition(c.GetIdx())).Length()
            conf.SetAtomPosition(c.GetIdx(),origin+axis*cl);conf.SetAtomPosition(o.GetIdx(),origin+axis*(cl+ol))
    positions={node_id:(conf.GetAtomPosition(i).x*scale,-conf.GetAtomPosition(i).y*scale)for node_id,i in id_to_index.items()}
    for node_id,children in aliases.items():
        anchors=[anchor for (parent,_),anchor in ports.items()if parent==node_id and anchor in positions]
        members=anchors or children
        if members:positions[node_id]=tuple(sum(positions[i][axis]for i in members)/len(members)for axis in (0,1))
    _normalize_visible_bonds(root, positions, fixed_ids, scale * 1.5)
    for node_id,point in positions.items():
        if node_id in nodes:nodes[node_id].set('p',f'{point[0]:.10f} {point[1]:.10f}');nodes[node_id].attrib.pop('xyz',None)
    directions={frozenset((a.GetIntProp('_STUDIO_CDX_ID'),b.GetIntProp('_STUDIO_CDX_ID'))):(a.GetIntProp('_STUDIO_CDX_ID'),bond.GetBondDir())for bond in mol.GetBonds()for a,b in [(bond.GetBeginAtom(),bond.GetEndAtom())]}
    for bond in root.iter('b'):
        start,end=int(bond.get('B')),int(bond.get('E'));bond_id=int(bond.get('id'))
        a=ports.get((start,bond_id),start);b=ports.get((end,bond_id),end)
        direction=directions.get(frozenset((a,b)))
        if direction and direction[1] in (Chem.BondDir.BEGINWEDGE,Chem.BondDir.BEGINDASH):
            if direction[0]!=a:bond.set('B',str(end));bond.set('E',str(start))
            bond.set('Display','WedgeBegin' if direction[1]==Chem.BondDir.BEGINWEDGE else 'WedgedHashBegin')
        elif bond.get('Display','') in ('WedgeBegin','WedgeEnd','WedgedHashBegin','WedgedHashEnd','HashBegin','HashEnd'):bond.attrib.pop('Display',None)
    output=ET.tostring(root,encoding='unicode')
    if identity(one_molecule(output,allow_disconnected=True,allow_queries=True))!=before:raise ValueError('RDKit 整理未通过连接关系和立体化学校验，已保留原结构')
    return output


def _segment_distance(point, start, end):
    ax, ay = start; bx, by = end; px, py = point
    dx, dy = bx - ax, by - ay
    length = dx * dx + dy * dy
    if length <= 1e-12: return math.hypot(px - ax, py - ay)
    t = max(0., min(1., ((px - ax) * dx + (py - ay) * dy) / length))
    return math.hypot(px - (ax + t * dx), py - (ay + t * dy))


# Label boxes are conservative: the drawn "(R)" is narrower than this.
LABEL_HALF_WIDTH = 9.0
LABEL_HALF_HEIGHT = 5.4
ATOM_CLEARANCE = 6.5
BOND_CLEARANCE = 5.5


def _label_clearance(point, atoms, segments, boxes, own_atom=None):
    """Smallest gap between the label box and any atom, bond or earlier label."""
    score = 1e9
    for node_id, xy in atoms.items():
        if node_id == own_atom: continue
        score = min(score, math.hypot(point[0] - xy[0], point[1] - xy[1]) - ATOM_CLEARANCE)
    for segment in segments:
        score = min(score, _segment_distance(point, segment[0], segment[1]) - BOND_CLEARANCE)
    for other in boxes:
        score = min(score, max(abs(point[0] - other[0]) - 2 * LABEL_HALF_WIDTH,
                               abs(point[1] - other[1]) - 2 * LABEL_HALF_HEIGHT))
    return score


def _place_label(direction, centre, reach, atoms, segments, boxes, own_atom=None, outward_only=False):
    """Pick the clearest direction around a centre, preferring the ring-outside one.

    Ring atoms and ring double bonds pass outward_only so the label can never
    slide back over the ring interior just because that spot is emptier."""
    if abs(direction[0]) < 1e-9 and abs(direction[1]) < 1e-9: direction = (1.0, 0.0)
    base = math.atan2(direction[1], direction[0])
    best = None
    for step in range(12):
        swing = step if step <= 6 else step - 12
        if outward_only and abs(swing) > 3: continue
        angle = base + step * math.pi / 6
        point = (centre[0] + reach * math.cos(angle), centre[1] + reach * math.sin(angle))
        score = _label_clearance(point, atoms, segments, boxes, own_atom) + 4.0 * math.cos(step * math.pi / 6)
        if best is None or score > best[0]: best = (score, point)
    return best[1]


def _near_atom_label(direction, centre, font_size, atoms, segments, boxes, owner, ring):
    # Try the nearest legible radius first. A diagonal of a Fischer cross
    # leaves room for the caption without leaving its own row.
    base = math.atan2(direction[1], direction[0])
    best_score, best_point = -math.inf, centre
    for radius in (1.25, 1.45, 1.65, 1.9, 2.2):
        candidates = []
        for step in range(-12, 12):
            angle = step * math.pi / 12
            if ring and abs(angle) > math.pi / 2:
                continue
            x = centre[0] + radius * font_size * math.cos(base + angle)
            y = centre[1] + radius * font_size * math.sin(base + angle)
            gap = min((math.hypot(x-a, y-b) - 1.02*font_size
                       for key,(a,b) in atoms.items() if key != owner), default=math.inf)
            for a,b in segments:
                gap = min(gap, _segment_distance((x,y), a, b) - .72*font_size)
            for a,b in boxes:
                gap = min(gap, max(abs(x-a)-1.85*font_size, abs(y-b)-1.12*font_size))
            score = gap + .08*font_size*math.cos(angle)
            if gap >= 0:
                candidates.append((score, (x,y)))
            if score > best_score:
                best_score, best_point = score, (x,y)
        if candidates:
            return max(candidates)[1]
    return best_point


def stereo_labels(source):
    """CIP labels computed by RDKit and placed beside each centre in document units."""
    root = ET.fromstring(source)
    from projection_stereo import labels as projection_labels
    projection_records, projection_skipped = projection_labels(root)
    if not list(root.iter('n')):
        return '\n'.join(['stereolabels\t1']+projection_records+['skipped\t%d'%projection_skipped])+'\n'
    mol = one_molecule(source, allow_disconnected=True)
    Chem.AssignStereochemistry(mol, cleanIt=True, force=True)
    from rdkit.Chem import rdCIPLabeler
    rdCIPLabeler.AssignCIPLabels(mol)
    original = {int(e.get('id')): int(e.get('MoleculeStudioStereoOriginal'))
                for e in root.iter() if e.tag in ('n','b') and e.get('MoleculeStudioStereoOriginal') is not None}
    points = {}
    for node in root.iter('n'):
        if node.get('id') and node.get('p'):
            x, y = node.get('p').split()[:2]
            points[int(node.get('id'))] = (float(x), float(y))
    by_index = {}
    for atom in mol.GetAtoms():
        if not atom.HasProp('_STUDIO_CDX_ID'): raise ValueError('开源立体化学服务无法建立完整原子映射')
        by_index[atom.GetIdx()] = atom.GetIntProp('_STUDIO_CDX_ID')
    if len(by_index) != mol.GetNumAtoms() or any(node_id not in points for node_id in by_index.values()):
        raise ValueError('开源立体化学服务无法建立完整原子映射')
    bond_ids = {}
    for bond in root.iter('b'):
        if bond.get('B') and bond.get('E') and bond.get('id'):
            bond_ids[frozenset((int(bond.get('B')), int(bond.get('E'))))] = int(bond.get('id'))
    rings = [tuple(by_index[i] for i in ring) for ring in mol.GetRingInfo().AtomRings()]
    ring_centroids = [(sum(points[i][0] for i in ring) / len(ring), sum(points[i][1] for i in ring) / len(ring)) for ring in rings]
    atoms = {by_index[i]: points[by_index[i]] for i in range(mol.GetNumAtoms())}
    segments = [(atoms[by_index[b.GetBeginAtomIdx()]], atoms[by_index[b.GetEndAtomIdx()]]) for b in mol.GetBonds()]
    lengths = sorted(math.hypot(s[1][0] - s[0][0], s[1][1] - s[0][1]) for s in segments)
    bond_length = lengths[len(lengths) // 2] if lengths else float(root.get('BondLength', '30'))
    boxes = []
    records = ['stereolabels\t1']
    skipped = projection_skipped
    for index, label in Chem.FindMolChiralCenters(mol, includeUnassigned=True, useLegacyImplementation=False):
        atom = mol.GetAtomWithIdx(index)
        label = atom.GetProp('_CIPCode') if atom.HasProp('_CIPCode') else label
        if label not in ('R', 'S', 'r', 's'):
            skipped += 1; continue
        node_id = by_index[index]
        own_rings = [c for c, ring in zip(ring_centroids, rings) if node_id in ring]
        origin = points[node_id]
        # Outward from the ring for ring atoms; away from the substituents otherwise.
        if own_rings:
            middle = (sum(c[0] for c in own_rings) / len(own_rings), sum(c[1] for c in own_rings) / len(own_rings))
            direction = (origin[0] - middle[0], origin[1] - middle[1])
        else:
            neighbours = [points[by_index[n.GetIdx()]] for n in mol.GetAtomWithIdx(index).GetNeighbors()]
            if neighbours:
                direction = (origin[0] - sum(p[0] for p in neighbours) / len(neighbours), origin[1] - sum(p[1] for p in neighbours) / len(neighbours))
            else: direction = (1.0, 0.0)
        point = _near_atom_label(direction, origin, float(root.get("CaptionSize", "10")), atoms, segments, boxes, node_id, bool(own_rings))
        boxes.append(point)
        records.append('atom\t%d\t%s\t%.4f\t%.4f' % (node_id, label, point[0], point[1]) + ('\t%d' % original[node_id] if node_id in original else ''))
    for info in Chem.FindPotentialStereo(mol):
        if info.type != Chem.StereoType.Bond_Double: continue
        if info.specified != Chem.StereoSpecified.Specified:
            skipped += 1; continue
        bond = mol.GetBondWithIdx(info.centeredOn)
        # StereoDescriptor (Bond_Trans / Bond_Cis) is not the BondStereo enum.
        label = bond.GetProp('_CIPCode') if bond.HasProp('_CIPCode') else ''
        if label not in ('E', 'Z'): skipped += 1; continue
        start, end = by_index[bond.GetBeginAtomIdx()], by_index[bond.GetEndAtomIdx()]
        bond_id = bond_ids.get(frozenset((start, end)))
        if bond_id is None: continue
        (ax, ay), (bx, by) = points[start], points[end]
        middle = ((ax + bx) / 2., (ay + by) / 2.)
        own_rings = [c for c, ring in zip(ring_centroids, rings) if start in ring and end in ring]
        if own_rings:
            direction = (middle[0] - sum(c[0] for c in own_rings) / len(own_rings), middle[1] - sum(c[1] for c in own_rings) / len(own_rings))
        else:
            direction = (by - ay, ax - bx)
        point = _place_label(direction, middle, bond_length * .5, atoms, segments, boxes, outward_only=bool(own_rings))
        boxes.append(point)
        records.append('bond\t%d\t%s\t%.4f\t%.4f' % (bond_id, label, point[0], point[1]) + ('\t%d' % original[bond_id] if bond_id in original else ''))
    records.extend(projection_records)
    records.append('skipped\t%d' % skipped)
    return '\n'.join(records) + '\n'

def convert_molecule(mol, out_mime):
    if out_mime == 'chemical/x-daylight-smiles':
        return Chem.MolToSmiles(mol, isomericSmiles=True)
    if out_mime == 'chemical/x-helm':
        text=Chem.MolToHELM(mol)
        if not text: raise ValueError('该结构无法导出为 HELM')
        return text
    if out_mime.startswith('chemical/x-mdl-molfile'):
        return Chem.MolToMolBlock(mol, forceV3000=out_mime.endswith('v3000'))
    if out_mime == 'text/xml':
        return to_cdxml(mol)
    raise ValueError('不支持的本地化学格式转换')


def run(source, in_mime, out_mime, action):
    # A chemical name is not CDXML: resolve it before every XML path. This used
    # to be checked after the generic "convert" branch, so a name was parsed as
    # CDXML and returned "syntax error" instead of a structure.
    if in_mime == 'chemical/x-name': return convert_molecule(name_or_smiles(source), out_mime)
    if action.startswith('properties;'):
        from physical_properties import predict
        conditions = [float(value) for value in action.split(';')[1:]]
        return predict(one_molecule(source, in_mime), *conditions)
    if action=='clean':return clean_structure(source)
    # Stereo annotation reads the drawn wedges/coordinates and returns R/S/E/Z
    # labels with the positions the app draws them at (document units).
    if action=='stereolabels':return stereo_labels(source)
    if action=='expand':return expand_display(source)
    if action=='convert':
        # Structure -> systematic name is a convert request too. It used to be
        # checked after this branch, which made "structureToName" fail with
        # "unsupported local chemical format conversion".
        if out_mime == 'chemical/x-name': return systematic_name(one_molecule(source, in_mime))
        mol = one_molecule(source, in_mime, allow_disconnected=True, allow_queries=True)
        return convert_molecule(mol, out_mime)
    if action.startswith('spin;'):
        from nmr_spin import spectrum
        _,solvent,mhz,flags=action.split(';')
        return spectrum(one_molecule(source,in_mime), solvent,float(mhz),flags,predict_ml_nmr)
    if action.startswith('import3d;'):
        return import_model(source,action.split(';')[1],';planar' in action)
    if action.startswith('export3d;'):
        return export_model(source,action.split(';')[1])
    if action.startswith('correlation;'):
        _,experiment,solvent=action.split(';')
        return correlation_map(one_molecule(source,in_mime),experiment,solvent)
    if action.split(';',1)[0] in ('nmr1h','nmr13c','nmr19f'):
        parts=action.split(';'); solvent='cdcl3'
        if len(parts)>2 or (len(parts)==2 and not parts[1].startswith('solvent=')):
            raise ValueError('无效的核磁预测条件')
        if len(parts)==2:
            solvent=parts[1][len('solvent='):]
            if solvent in ('', 'unknown'): solvent='cdcl3'
        mol=one_molecule(source,in_mime)
        return predict_ml_nmr(mol,{'nmr1h':'1H','nmr13c':'13C','nmr19f':'19F'}[parts[0]],solvent)
    raise ValueError('不支持的本地化学操作')


if __name__ == '__main__':
    try:
        text = run(Path(sys.argv[1]).read_text(encoding='utf-8-sig'), *sys.argv[3:6])
        code = 0
    except subprocess.TimeoutExpired:
        text, code = '开源化学计算超时，请缩小选区或简化结构', 2
    except Exception as exc:
        text, code = str(exc), 2
    Path(sys.argv[2]).write_text(text, encoding='utf-8')
    sys.exit(code)
