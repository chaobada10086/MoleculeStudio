"""Compile common inorganic formulas into editable 2D fragments.
Ion conventions: https://openstax.org/books/chemistry-2e/pages/2-7-chemical-nomenclature
Vanadium: https://www.chemguide.co.uk/inorganic/questions/a-transvanadium.pdf
SMILES describe formula units, not solid-state crystal structures.
"""
from pathlib import Path
import json, re, math
from rdkit import Chem
from rdkit.Chem import rdMolDescriptors
from build_nickname_catalog import fragment_xml
import xml.etree.ElementTree as ET

root=Path(__file__).resolve().parents[1]
existing=set()
for file in ('compound_catalog.hpp','reference_compounds.inc','polyatomic_ion_entries.hpp'):
    for aliases in re.findall(r'^\{"[^"]+","([^"]+)"', (root/file).read_text('utf8').split('struct Hydride')[0],re.M):
        existing.update(aliases.lower().split('|'))
rows=[]
def add(name,title,smiles,extra=''):
    if name.lower() in existing:return
    aliases=[name]+[v for v in extra.split('|') if v and v.lower() not in existing]
    existing.update(v.lower() for v in aliases)
    mol=Chem.MolFromSmiles(smiles)
    assert mol is not None,name
    formula=rdMolDescriptors.CalcMolFormula(mol)
    q=Chem.GetFormalCharge(mol)
    if q:
        assert name.endswith(('+' if q>0 else '-')+(str(abs(q)) if abs(q)>1 else '')),name
    else:
        assert not re.search(r'[+-]',formula)
    frag=ET.fromstring(fragment_xml(mol))
    for node in frag.findall('n'):
        node.set('p',' '.join('%.3f'%(float(v)*22/45) for v in node.get('p').split()))
    fields=[name,'|'.join(aliases),title,formula,Chem.MolToSmiles(mol)]
    rows.append('{'+','.join(json.dumps(v,ensure_ascii=False) for v in fields)+',R"CMP('+ET.tostring(frag,encoding='unicode')+')CMP"},')

for line in """V2O5 五氧化二钒 O=[V](=O)O[V](=O)=O
VO2 二氧化钒 O=[V]=O
V2O3 三氧化二钒 O=[V]O[V]=O
VO 氧化亚钒 [V+2].[O-2]
VO2+ 二氧钒(V)离子 O=[V+]=O VO2^+
VO+2 钒酰(IV)离子 O=[V+2] VO^2+|VO++
H3O+ 水合氢离子 [OH3+]
NH4+ 铵离子 [NH4+]
MnO4- 高锰酸根 O=[Mn](=O)(=O)[O-]
MnO4-2 锰酸根 O=[Mn](=O)([O-])[O-] MnO42-|MnO4^2-
CrO4-2 铬酸根 O=[Cr](=O)([O-])[O-] CrO42-|CrO4^2-
Cr2O7-2 重铬酸根 [O-][Cr](=O)(=O)O[Cr](=O)(=O)[O-] Cr2O72-|Cr2O7^2-
S2O3-2 硫代硫酸根 [S-]S(=O)(=O)[O-] S2O32-|S2O3^2-
S2O8-2 过二硫酸根 [O-]S(=O)(=O)OOS(=O)(=O)[O-] S2O82-|S2O8^2-
BrO3- 溴酸根 O=Br(=O)[O-]
IO3- 碘酸根 O=I(=O)[O-]
IO4- 高碘酸根 O=I(=O)(=O)[O-]
BO3-3 正硼酸根 [O-]B([O-])[O-] BO33-|BO3^3-
MoO4-2 钼酸根 O=[Mo](=O)([O-])[O-] MoO42-|MoO4^2-
WO4-2 钨酸根 O=[W](=O)([O-])[O-] WO42-|WO4^2-
VO3- 偏钒酸根 O=[V](=O)[O-]
VO4-3 正钒酸根 O=[V]([O-])([O-])[O-] VO43-|VO4^3-
C2O4-2 草酸根 [O-]C(=O)C(=O)[O-] C2O42-|C2O4^2-
O2-2 过氧根 [O-][O-] O2^2-
WO3 三氧化钨 O=[W](=O)=O
MoO3 三氧化钼 O=[Mo](=O)=O
CrO3 三氧化铬 O=[Cr](=O)=O
MnO2 二氧化锰 O=[Mn]=O
TiO2 二氧化钛 O=[Ti]=O
SiO2 二氧化硅 O=[Si]=O
SO3 三氧化硫 O=S(=O)=O
Cu2O 氧化亚铜 [Cu+].[Cu+].[O-2]
CuCl 氯化亚铜 [Cu+].[Cl-]
CuBr 溴化亚铜 [Cu+].[Br-]
CuI 碘化亚铜 [Cu+].[I-]
Fe3O4 四氧化三铁 [Fe+2].[Fe+3].[Fe+3].[O-2].[O-2].[O-2].[O-2]
VOSO4 硫酸氧钒 O=[V+2].[O-]S(=O)(=O)[O-]""".splitlines():
    add(*line.split())
anions={}
for line in """F 氟化 [F-]
Cl 氯化 [Cl-]
Br 溴化 [Br-]
I 碘化 [I-]
O 氧化 [O-2]
S 硫化 [S-2]
OH 氢氧化 [OH-]
NO3 硝酸 [O-][N+](=O)[O-]
NO2 亚硝酸 O=N[O-]
SO4 硫酸 [O-]S(=O)(=O)[O-]
SO3 亚硫酸 [O-]S(=O)[O-]
CO3 碳酸 [O-]C(=O)[O-]
HCO3 碳酸氢 OC(=O)[O-]
PO4 磷酸 O=P([O-])([O-])[O-]
HPO4 磷酸氢 OP(=O)([O-])[O-]
H2PO4 磷酸二氢 OP(=O)(O)[O-]
C2O4 草酸 [O-]C(=O)C(=O)[O-]
MnO4 高锰酸 O=[Mn](=O)(=O)[O-]
VO3 偏钒酸 O=[V](=O)[O-]
VO4 正钒酸 O=[V]([O-])([O-])[O-]
MoO4 钼酸 O=[Mo](=O)([O-])[O-]
WO4 钨酸 O=[W](=O)([O-])[O-]
CrO4 铬酸 O=[Cr](=O)([O-])[O-]
Cr2O7 重铬酸 [O-][Cr](=O)(=O)O[Cr](=O)(=O)[O-]
S2O8 过二硫酸 [O-]S(=O)(=O)OOS(=O)(=O)[O-]
S2O3 硫代硫酸 [S-]S(=O)(=O)[O-]""".splitlines():
    a,t,s=line.split()
    anions[a]=t,s,-Chem.GetFormalCharge(Chem.MolFromSmiles(s))
def part(a,n):
    if n==1:return a
    return ('('+a+')' if len(re.findall('[A-Z]',a))>1 else a)+str(n)
for line in """Li 锂 1 F Cl Br I O S OH NO3 SO4 CO3 PO4 H2PO4
Na 钠 1 *
K 钾 1 *
Rb 铷 1 F Cl Br I NO3 SO4 CO3
Cs 铯 1 F Cl Br I NO3 SO4 CO3
NH4 铵 1 F Cl Br I NO3 SO4 CO3 HCO3 HPO4 H2PO4 C2O4 VO3 Cr2O7 S2O8
Mg 镁 2 *
Ca 钙 2 *
Sr 锶 2 *
Ba 钡 2 *
Mn 锰 2 F Cl Br I O S OH NO3 SO4 CO3 PO4
Fe 亚铁 2 F Cl Br I O S OH SO4 CO3 PO4 C2O4
Fe 铁 3 F Cl Br O OH NO3 SO4 PO4
Al 铝 3 F Cl Br I O S OH NO3 SO4 PO4
Cr 铬 3 F Cl O OH NO3 SO4 PO4
Ni 镍 2 *
Co 钴 2 *
Zn 锌 2 *
Cu 铜 2 F Cl Br O S OH NO3 SO4 PO4 C2O4
Ag 银 1 F Cl Br I O S NO3 SO4 CO3 PO4 CrO4
Pb 铅 2 F Cl Br I O S OH NO3 SO4 CO3 PO4 CrO4
Cd 镉 2 F Cl Br I O S OH NO3 SO4 CO3
Sn 亚锡 2 F Cl Br I O S""".splitlines():
    c,title,q,*names=line.split()
    q=int(q)
    if names==['*']:
        names=list(anions) if c in ('Na','K') else 'F Cl Br I O S OH NO3 SO4 CO3 PO4 C2O4'.split()
    for a in names:
        name,s,b=anions[a]
        x,y=b//math.gcd(q,b),q//math.gcd(q,b)
        cat='['+c+'+'+str(q)+']'
        smi='.'.join([cat]*x+[s]*y)
        assert Chem.GetFormalCharge(Chem.MolFromSmiles(smi))==0
        add(part(c,x)+part(a,y),name+title,smi)
assert all(v in existing for v in ('na2cro4','k2cro4','na2s2o3','kvo3','na3vo4','vo2+','v2o5'))
(root/'inorganic_entries.inc').write_text('\n'.join(rows)+'\n',encoding='utf8')
print(len(rows),'additional compounds and ions')
