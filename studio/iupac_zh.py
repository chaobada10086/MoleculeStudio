"""Fast 100% local English IUPAC -> Chinese chemical name translator.

Zero network dependencies. Combines:
  1. Exact dictionary for ~220 common lab reagents, solvents, catalysts, salts
  2. Salt / ester / acyl-halide / ether word-order inversion rules
  3. Greedy longest-match IUPAC morpheme translation + Chinese nomenclature polish
"""
from __future__ import annotations

import functools
import re
from typing import Dict, List, Tuple

# ---------------------------------------------------------------------------
# 1. High-frequency exact dictionary (lowercase English -> Chinese)
# ---------------------------------------------------------------------------
EXACT_NAMES: Dict[str, str] = {
    # Common solvents
    'water': '水',
    'oxidane': '水',
    'methanol': '甲醇',
    'ethanol': '乙醇',
    '1-propanol': '正丙醇',
    'propan-1-ol': '正丙醇',
    '2-propanol': '异丙醇',
    'propan-2-ol': '异丙醇',
    'isopropanol': '异丙醇',
    'isopropyl alcohol': '异丙醇',
    '1-butanol': '正丁醇',
    'butan-1-ol': '正丁醇',
    'tert-butanol': '叔丁醇',
    '2-methylpropan-2-ol': '叔丁醇',
    'ethylene glycol': '乙二醇',
    'ethane-1,2-diol': '乙二醇',
    'glycerol': '甘油',
    'propane-1,2,3-triol': '甘油',
    'acetone': '丙酮',
    'propan-2-one': '丙酮',
    'propanone': '丙酮',
    'butan-2-one': '丁酮',
    '2-butanone': '丁酮',
    'acetonitrile': '乙腈',
    'ethanenitrile': '乙腈',
    'dimethyl sulfoxide': '二甲基亚砜',
    'methylsulfinylmethane': '二甲基亚砜',
    'methyl sulfoxide': '二甲基亚砜',
    'dmso': '二甲基亚砜',
    'dimethylformamide': 'N,N-二甲基甲酰胺',
    'n,n-dimethylformamide': 'N,N-二甲基甲酰胺',
    'dmf': 'N,N-二甲基甲酰胺',
    'dimethylacetamide': 'N,N-二甲基乙酰胺',
    'n,n-dimethylacetamide': 'N,N-二甲基乙酰胺',
    'n-methyl-2-pyrrolidone': 'N-甲基吡咯烷酮',
    '1-methylpyrrolidin-2-one': 'N-甲基吡咯烷酮',
    'tetrahydrofuran': '四氢呋喃',
    'oxolane': '四氢呋喃',
    'oxolan': '四氢呋喃',
    'dimethyl-lambda4-sulfanone': '二甲基亚砜',
    '2-(formyl)-2-azapropane': 'N,N-二甲基甲酰胺',
    '3-chloro-1-((hydroxy)oxycarbonyl)benzene': '间氯过氧苯甲酸',
    'thf': '四氢呋喃',
    '2-methyltetrahydrofuran': '2-甲基四氢呋喃',
    '1,4-dioxane': '1,4-二氧六环',
    'dioxane': '二氧六环',
    'diethyl ether': '乙醚',
    'ethoxyethane': '乙醚',
    'methyl tert-butyl ether': '甲基叔丁基醚',
    'tert-butyl methyl ether': '甲基叔丁基醚',
    '2-methoxy-2-methylpropane': '甲基叔丁基醚',
    '1,2-dimethoxyethane': '乙二醇二甲醚',
    'dichloromethane': '二氯甲烷',
    'methylene chloride': '二氯甲烷',
    'chloroform': '氯仿',
    'trichloromethane': '氯仿',
    'carbon tetrachloride': '四氯化碳',
    'tetrachloromethane': '四氯化碳',
    '1,2-dichloroethane': '1,2-二氯乙烷',
    'ethyl acetate': '乙酸乙酯',
    'methyl acetate': '乙酸甲酯',
    'n-hexane': '正己烷',
    'hexane': '正己烷',
    'heptane': '正庚烷',
    'pentane': '正戊烷',
    'cyclohexane': '环己烷',
    'benzene': '苯',
    'toluene': '甲苯',
    'methylbenzene': '甲苯',
    'o-xylene': '邻二甲苯',
    'm-xylene': '间二甲苯',
    'p-xylene': '对二甲苯',
    '1,2-xylene': '邻二甲苯',
    '1,3-xylene': '间二甲苯',
    '1,4-xylene': '对二甲苯',
    'chlorobenzene': '氯苯',
    'bromobenzene': '溴苯',
    'iodobenzene': '碘苯',
    'fluorobenzene': '氟苯',
    'nitrobenzene': '硝基苯',
    'anisole': '苯甲醚',
    'methoxybenzene': '苯甲醚',
    'pyridine': '吡啶',
    'triethylamine': '三乙胺',
    'n,n-diethylethanamine': '三乙胺',
    'diisopropylethylamine': 'N,N-二异丙基乙胺',
    'n,n-diisopropylethylamine': 'N,N-二异丙基乙胺',
    'n-ethyl-n-propan-2-ylpropan-2-amine': 'N,N-二异丙基乙胺',
    '4-dimethylaminopyridine': '4-二甲氨基吡啶',
    'n,n-dimethylpyridin-4-amine': '4-二甲氨基吡啶',
    'dmap': '4-二甲氨基吡啶',
    '1,8-diazabicyclo[5.4.0]undec-7-ene': '1,8-二氮杂双环[5.4.0]十一碳-7-烯 (DBU)',
    'dbu': 'DBU',
    'acetic acid': '乙酸',
    'ethanoic acid': '乙酸',
    'formic acid': '甲酸',
    'methanoic acid': '甲酸',
    'propionic acid': '丙酸',
    'propanoic acid': '丙酸',
    'trifluoroacetic acid': '三氟乙酸',
    '2,2,2-trifluoroacetic acid': '三氟乙酸',
    'acetic anhydride': '乙酸酐',
    'acetyl acetate': '乙酸酐',
    'benzoic acid': '苯甲酸',
    'o-toluic acid': '邻甲基苯甲酸',
    'm-toluic acid': '间甲基苯甲酸',
    'p-toluic acid': '对甲基苯甲酸',
    '2-methylbenzoic acid': '邻甲基苯甲酸',
    '3-methylbenzoic acid': '间甲基苯甲酸',
    '4-methylbenzoic acid': '对甲基苯甲酸',
    '3-chloroperoxybenzoic acid': '间氯过氧苯甲酸',
    '3-chlorobenzenecarboperoxoic acid': '间氯过氧苯甲酸',
    'm-chloroperoxybenzoic acid': '间氯过氧苯甲酸',
    'salicylic acid': '水杨酸',
    '2-hydroxybenzoic acid': '水杨酸',
    'phthalic acid': '邻苯二甲酸',
    'terephthalic acid': '对苯二甲酸',
    'oxalic acid': '草酸',
    'ethanedioic acid': '草酸',
    'citric acid': '柠檬酸',
    'phenol': '苯酚',
    'aniline': '苯胺',
    'benzaldehyde': '苯甲醛',
    'acetophenone': '苯乙酮',
    '1-phenylethan-1-one': '苯乙酮',
    '1-phenylethanone': '苯乙酮',
    'benzophenone': '二苯甲酮',
    'diphenylmethanone': '二苯甲酮',
    'styrene': '苯乙烯',
    'ethenylbenzene': '苯乙烯',
    'benzyl alcohol': '苯甲醇',
    'phenylmethanol': '苯甲醇',
    'benzyl bromide': '溴化苄',
    'bromomethylbenzene': '溴化苄',
    '(bromomethyl)benzene': '溴化苄',
    'benzyl chloride': '氯化苄',
    '(chloromethyl)benzene': '氯化苄',
    'benzoyl chloride': '苯甲酰氯',
    'acetyl chloride': '乙酰氯',
    'thionyl chloride': '氯化亚砜',
    'oxalyl chloride': '草酰氯',
    'methanesulfonyl chloride': '甲磺酰氯',
    'p-toluenesulfonyl chloride': '对甲苯磺酰氯',
    '4-methylbenzenesulfonyl chloride': '对甲苯磺酰氯',
    'p-toluenesulfonic acid': '对甲苯磺酸',
    '4-methylbenzenesulfonic acid': '对甲苯磺酸',
    'n-bromosuccinimide': 'N-溴代丁二酰亚胺 (NBS)',
    '1-bromopyrrolidine-2,5-dione': 'N-溴代丁二酰亚胺 (NBS)',
    'n-chlorosuccinimide': 'N-氯代丁二酰亚胺 (NCS)',
    '1-chloropyrrolidine-2,5-dione': 'N-氯代丁二酰亚胺 (NCS)',
    'n-iodosuccinimide': 'N-碘代丁二酰亚胺 (NIS)',
    'di-tert-butyl dicarbonate': '二碳酸二叔丁酯 (Boc2O)',
    'triphenylphosphine': '三苯基膦',
    'triphenylphosphane': '三苯基膦',
    'imidazole': '咪唑',
    '1h-imidazole': '咪唑',
    'indole': '吲哚',
    '1h-indole': '吲哚',
    'furan': '呋喃',
    'thiophene': '噻吩',
    'pyrrole': '吡咯',
    '1h-pyrrole': '吡咯',
    'quinoline': '喹啉',
    'isoquinoline': '异喹啉',
    'naphthalene': '萘',
    'anthracene': '蒽',
    'phenanthrene': '菲',
    'carbazole': '咔唑',
    'morpholine': '吗啉',
    'piperidine': '哌啶',
    'pyrrolidine': '吡咯烷',
    'piperazine': '哌嗪',
    'urea': '尿素',
    'thiourea': '硫脲',
    'aspirin': '阿司匹林',
    '2-acetyloxybenzoic acid': '阿司匹林',
    'caffeine': '咖啡因',
    'glucose': '葡萄糖',
    'sucrose': '蔗糖',
    # Common inorganic acids / bases / salts / oxidants / reductants
    'hydrochloric acid': '盐酸',
    'hydrogen chloride': '氯化氢',
    'sulfuric acid': '硫酸',
    'nitric acid': '硝酸',
    'phosphoric acid': '磷酸',
    'boric acid': '硼酸',
    'hydrofluoric acid': '氢氟酸',
    'hydrobromic acid': '氢溴酸',
    'ammonia': '氨',
    'azane': '氨',
    'hydrogen peroxide': '过氧化氢',
    'sodium hydroxide': '氢氧化钠',
    'potassium hydroxide': '氢氧化钾',
    'lithium hydroxide': '氢氧化锂',
    'sodium hydride': '氢化钠',
    'sodium borohydride': '硼氢化钠',
    'lithium aluminium hydride': '氢化铝锂',
    'lithium aluminum hydride': '氢化铝锂',
    'sodium chloride': '氯化钠',
    'potassium chloride': '氯化钾',
    'ammonium chloride': '氯化铵',
    'sodium bromide': '溴化钠',
    'potassium bromide': '溴化钾',
    'potassium iodide': '碘化钾',
    'sodium iodide': '碘化钠',
    'sodium carbonate': '碳酸钠',
    'potassium carbonate': '碳酸钾',
    'cesium carbonate': '碳酸铯',
    'caesium carbonate': '碳酸铯',
    'sodium bicarbonate': '碳酸氢钠',
    'sodium hydrogencarbonate': '碳酸氢钠',
    'potassium bicarbonate': '碳酸氢钾',
    'sodium sulfate': '硫酸钠',
    'magnesium sulfate': '硫酸镁',
    'calcium chloride': '氯化钙',
    'sodium thiosulfate': '硫代硫酸钠',
    'sodium sulfite': '亚硫酸钠',
    'sodium nitrite': '亚硝酸钠',
    'sodium nitrate': '硝酸钠',
    'potassium permanganate': '高锰酸钾',
    'potassium phosphate': '磷酸钾',
    'tripotassium phosphate': '磷酸钾',
    'potassium tert-butoxide': '叔丁醇钾',
    'sodium methoxide': '甲醇钠',
    'sodium ethoxide': '乙醇钠',
    'copper(i) iodide': '碘化亚铜',
    'copper(i) bromide': '溴化亚铜',
    'copper(i) chloride': '氯化亚铜',
    'copper(ii) sulfate': '硫酸铜',
    'copper(ii) acetate': '醋酸铜',
    'palladium(ii) acetate': '醋酸钯',
    'palladium(ii) chloride': '氯化钯',
    'tetrakis(triphenylphosphine)palladium(0)': '四(三苯基膦)钯',
    'iron(iii) chloride': '氯化铁',
    'aluminium chloride': '氯化铝',
    'aluminum chloride': '氯化铝',
    'zinc chloride': '氯化锌',
    'boron trifluoride': '三氟化硼',
    'silica': '二氧化硅',
    'silicon dioxide': '二氧化硅',
    'molecular iodine': '碘',
    'diiodine': '碘',
    'dibromine': '溴',
}

# Cations & anions for salt/ester reversal
CATIONS: Dict[str, str] = {
    'sodium': '钠', 'disodium': '二钠', 'trisodium': '三钠',
    'potassium': '钾', 'dipotassium': '二钾', 'tripotassium': '三钾',
    'lithium': '锂', 'cesium': '铯', 'caesium': '铯',
    'calcium': '钙', 'magnesium': '镁', 'barium': '钡',
    'aluminium': '铝', 'aluminum': '铝', 'zinc': '锌',
    'copper(i)': '亚铜', 'copper(ii)': '铜', 'copper': '铜',
    'iron(ii)': '亚铁', 'iron(iii)': '铁', 'iron': '铁',
    'silver': '银', 'nickel(ii)': '镍', 'nickel': '镍',
    'cobalt(ii)': '钴', 'cobalt': '钴', 'manganese(ii)': '锰',
    'palladium(ii)': '钯', 'palladium': '钯', 'platinum': '铂',
    'ammonium': '铵', 'tetrabutylammonium': '四丁基铵',
    'tetramethylammonium': '四甲基铵', 'tetraethylammonium': '四乙基铵',
}

ANIONS: Dict[str, str] = {
    'chloride': '氯化', 'bromide': '溴化', 'iodide': '碘化', 'fluoride': '氟化',
    'oxide': '氧化', 'hydroxide': '氢氧化', 'hydride': '氢化', 'sulfide': '硫化',
    'cyanide': '氰化', 'azide': '叠氮化', 'thiocyanate': '硫氰酸',
    'carbonate': '碳酸', 'bicarbonate': '碳酸氢', 'hydrogencarbonate': '碳酸氢',
    'sulfate': '硫酸', 'bisulfate': '硫酸氢', 'sulfite': '亚硫酸', 'thiosulfate': '硫代硫酸',
    'nitrate': '硝酸', 'nitrite': '亚硝酸',
    'phosphate': '磷酸', 'hydrogenphosphate': '磷酸氢', 'dihydrogenphosphate': '磷酸二氢',
    'acetate': '乙酸', 'formate': '甲酸', 'benzoate': '苯甲酸', 'oxalate': '草酸',
    'triflate': '三氟甲磺酸', 'trifluoromethanesulfonate': '三氟甲磺酸',
    'tetrafluoroborate': '四氟硼酸', 'hexafluorophosphate': '六氟磷酸',
    'perchlorate': '高氯酸', 'permanganate': '高锰酸', 'borohydride': '硼氢化',
    'methoxide': '甲醇', 'ethoxide': '乙醇', 'tert-butoxide': '叔丁醇',
}

# Alkyl ester prefixes for "[alkyl] [acid-ate]" -> "[acid][alkyl]酯"
ESTER_ALKYLS: Dict[str, str] = {
    'methyl': '甲', 'ethyl': '乙', 'propyl': '丙', 'isopropyl': '异丙', 'propan-2-yl': '异丙',
    'butyl': '丁', 'isobutyl': '异丁', 'sec-butyl': '仲丁', 'tert-butyl': '叔丁',
    'pentyl': '戊', 'hexyl': '己', 'octyl': '辛', 'cyclohexyl': '环己',
    'phenyl': '苯', 'benzyl': '苄', 'vinyl': '乙烯', 'allyl': '烯丙',
    'dimethyl': '二甲', 'diethyl': '二乙', 'diisopropyl': '二异丙', 'dibutyl': '二丁', 'di-tert-butyl': '二叔丁',
}

# ---------------------------------------------------------------------------
# 2. Morpheme table for greedy longest-match IUPAC translation
# ---------------------------------------------------------------------------
MORPHEMES: List[Tuple[str, str]] = [
    # Multi-word functional endings (longest first)
    ('benzenecarboperoxoic acid', '过氧苯甲酸'),
    ('peroxybenzoic acid', '过氧苯甲酸'),
    ('carboxylic acid', '羧酸'),
    ('carbaldehyde', '甲醛'),
    ('carbonitrile', '甲腈'),
    ('carboxamide', '甲酰胺'),
    ('carbonyl chloride', '碳酰氯'),
    ('benzenesulfonic acid', '苯磺酸'),
    ('benzenesulfonyl chloride', '苯磺酰氯'),
    ('sulfonic acid', '磺酸'),
    ('sulfonyl chloride', '磺酰氯'),
    ('boronic acid', '硼酸'),
    ('phosphonic acid', '膦酸'),
    ('benzoic acid', '苯甲酸'),
    ('benzaldehyde', '苯甲醛'),
    ('benzonitrile', '苯甲腈'),
    ('benzamide', '苯甲酰胺'),
    ('benzoyl chloride', '苯甲酰氯'),
    ('acetic acid', '乙酸'),
    ('propanoic acid', '丙酸'),
    ('propionic acid', '丙酸'),
    ('butanoic acid', '丁酸'),
    ('butyric acid', '丁酸'),
    ('pentanoic acid', '戊酸'),
    ('hexanoic acid', '己酸'),
    ('octanoic acid', '辛酸'),
    ('decanoic acid', '癸酸'),
    ('ethanoic acid', '乙酸'),
    ('methanoic acid', '甲酸'),
    ('dioic acid', '二酸'),
    ('oic acid', '酸'),
    ('ic acid', '酸'),
    ('oyl chloride', '酰氯'),
    ('oyl bromide', '酰溴'),
    ('anhydride', '酐'),

    # Stereo / positional prefixes
    ('tert-butyl', '叔丁基'),
    ('sec-butyl', '仲丁基'),
    ('isobutyl', '异丁基'),
    ('isopropyl', '异丙基'),
    ('tert-', '叔'),
    ('sec-', '仲'),
    ('iso-', '异'),
    ('neo-', '新'),
    ('cis-', '顺-'),
    ('trans-', '反-'),
    ('ortho-', '邻'),
    ('meta-', '间'),
    ('para-', '对'),

    # Complex substituents
    ('trifluoromethyl', '三氟甲基'),
    ('trifluoromethoxy', '三氟甲氧基'),
    ('trichloromethyl', '三氯甲基'),
    ('dimethylamino', '二甲氨基'),
    ('diethylamino', '二乙氨基'),
    ('methylamino', '甲氨基'),
    ('ethylamino', '乙氨基'),
    ('phenylamino', '苯氨基'),
    ('acetylamino', '乙酰氨基'),
    ('acetamido', '乙酰氨基'),
    ('acetoxy', '乙酰氧基'),
    ('acetyloxy', '乙酰氧基'),
    ('methoxycarbonyl', '甲氧羰基'),
    ('ethoxycarbonyl', '乙氧羰基'),
    ('oxycarbonyl', '氧羰基'),
    ('sulfanone', '亚砜'),
    ('aza', '氮杂'),
    ('oxa', '氧杂'),
    ('thia', '硫杂'),
    ('hydroxymethyl', '羟甲基'),
    ('aminomethyl', '氨甲基'),
    ('chloromethyl', '氯甲基'),
    ('bromomethyl', '溴甲基'),
    ('fluoromethyl', '氟甲基'),
    ('cyanomethyl', '氰甲基'),
    ('methoxymethyl', '甲氧甲基'),
    ('benzyloxy', '苄氧基'),
    ('phenoxy', '苯氧基'),
    ('methoxy', '甲氧基'),
    ('ethoxy', '乙氧基'),
    ('propoxy', '丙氧基'),
    ('butoxy', '丁氧基'),
    ('isopropoxy', '异丙氧基'),
    ('tert-butoxy', '叔丁氧基'),
    ('methylthio', '甲硫基'),
    ('methylsulfanyl', '甲硫基'),
    ('methylsulfonyl', '甲磺酰基'),
    ('methylsulfinyl', '甲亚磺酰基'),
    ('aminosulfonyl', '氨磺酰基'),
    ('sulfamoyl', '氨磺酰基'),
    ('carbamoyl', '氨基甲酰基'),
    ('formyl', '甲酰基'),
    ('acetyl', '乙酰基'),
    ('benzoyl', '苯甲酰基'),
    ('tosyl', '对甲苯磺酰基'),
    ('mesyl', '甲磺酰基'),
    ('triflyl', '三氟甲磺酰基'),
    ('peroxy', '过氧'),
    ('hydroperoxy', '过氧羟基'),

    # Common substituents
    ('chloro', '氯'),
    ('bromo', '溴'),
    ('fluoro', '氟'),
    ('iodo', '碘'),
    ('hydroxy', '羟基'),
    ('amino', '氨基'),
    ('nitroso', '亚硝基'),
    ('nitro', '硝基'),
    ('cyano', '氰基'),
    ('azido', '叠氮基'),
    ('mercapto', '巯基'),
    ('sulfanyl', '巯基'),
    ('carboxy', '羧基'),
    ('sulfo', '磺酸基'),
    ('oxo', '氧代'),
    ('thioxo', '硫代'),
    ('imino', '亚氨基'),
    ('phenyl', '苯基'),
    ('benzyl', '苄基'),
    ('vinyl', '乙烯基'),
    ('ethenyl', '乙烯基'),
    ('ethynyl', '乙炔基'),
    ('allyl', '烯丙基'),
    ('prop-2-enyl', '烯丙基'),
    ('naphthyl', '萘基'),
    ('pyridinyl', '吡啶基'),
    ('pyridyl', '吡啶基'),
    ('thienyl', '噻吩基'),
    ('furanyl', '呋喃基'),
    ('furyl', '呋喃基'),
    ('indolyl', '吲哚基'),
    ('cyclopropyl', '环丙基'),
    ('cyclobutyl', '环丁基'),
    ('cyclopentyl', '环戊基'),
    ('cyclohexyl', '环己基'),
    ('methyl', '甲基'),
    ('ethyl', '乙基'),
    ('propyl', '丙基'),
    ('butyl', '丁基'),
    ('pentyl', '戊基'),
    ('hexyl', '己基'),
    ('heptyl', '庚基'),
    ('octyl', '辛基'),
    ('nonyl', '壬基'),
    ('decyl', '癸基'),

    # Multipliers
    ('tetrakis', '四'),
    ('tris', '三'),
    ('bis', '双'),
    ('tetra', '四'),
    ('penta', '五'),
    ('hexa', '六'),
    ('hepta', '七'),
    ('octa', '八'),
    ('nona', '九'),
    ('deca', '十'),
    ('tri', '三'),
    ('di', '二'),

    # Parent heterocycles & aromatics
    ('benzimidazole', '苯并咪唑'),
    ('benzothiazole', '苯并噻唑'),
    ('benzoxazole', '苯并恶唑'),
    ('benzofuran', '苯并呋喃'),
    ('benzothiophene', '苯并噻吩'),
    ('quinazoline', '喹唑啉'),
    ('quinoxaline', '喹喔啉'),
    ('isoquinoline', '异喹啉'),
    ('quinoline', '喹啉'),
    ('naphthalene', '萘'),
    ('naphthalen', '萘'),
    ('anthracene', '蒽'),
    ('phenanthrene', '菲'),
    ('carbazole', '咔唑'),
    ('fluorene', '芴'),
    ('biphenyl', '联苯'),
    ('pyrimidine', '嘧啶'),
    ('pyrazine', '吡嗪'),
    ('pyridazine', '哒嗪'),
    ('triazole', '三唑'),
    ('tetrazole', '四唑'),
    ('imidazole', '咪唑'),
    ('pyrazole', '吡唑'),
    ('oxazole', '恶唑'),
    ('isoxazole', '异恶唑'),
    ('thiazole', '噻唑'),
    ('piperidine', '哌啶'),
    ('piperidin', '哌啶'),
    ('piperazine', '哌嗪'),
    ('piperazin', '哌嗪'),
    ('pyrrolidine', '吡咯烷'),
    ('pyrrolidin', '吡咯烷'),
    ('morpholine', '吗啉'),
    ('morpholin', '吗啉'),
    ('pyridine', '吡啶'),
    ('pyridin', '吡啶'),
    ('indole', '吲哚'),
    ('indol', '吲哚'),
    ('thiophene', '噻吩'),
    ('thiophen', '噻吩'),
    ('furan', '呋喃'),
    ('pyrrole', '吡咯'),
    ('dioxane', '二氧六环'),
    ('oxolane', '四氢呋喃'),
    ('oxane', '四氢吡喃'),
    ('oxirane', '环氧乙烷'),
    ('benzene', '苯'),
    ('benzen', '苯'),
    ('toluene', '甲苯'),
    ('xylene', '二甲苯'),
    ('phenol', '苯酚'),
    ('aniline', '苯胺'),
    ('anisole', '苯甲醚'),
    ('styrene', '苯乙烯'),
    ('cumene', '异丙苯'),
    ('catechol', '邻苯二酚'),
    ('resorcinol', '间苯二酚'),
    ('hydroquinone', '对苯二酚'),

    # Cycloalkanes & Alkanes / Alkenes / Alkynes
    ('cyclohexane', '环己烷'), ('cyclohexan', '环己'), ('cyclohexene', '环己烯'), ('cyclohex', '环己'),
    ('cyclopentane', '环戊烷'), ('cyclopentan', '环戊'), ('cyclopentene', '环戊烯'), ('cyclopent', '环戊'),
    ('cyclobutane', '环丁烷'), ('cyclobutan', '环丁'), ('cyclobut', '环丁'),
    ('cyclopropane', '环丙烷'), ('cyclopropan', '环丙'), ('cycloprop', '环丙'),
    ('cycloheptane', '环庚烷'), ('cyclooctane', '环辛烷'),
    ('methane', '甲烷'), ('methan', '甲'),
    ('ethane', '乙烷'), ('ethan', '乙'), ('ethene', '乙烯'), ('ethyne', '乙炔'),
    ('propane', '丙烷'), ('propan', '丙'), ('propene', '丙烯'), ('propyne', '丙炔'),
    ('butane', '丁烷'), ('butan', '丁'), ('butene', '丁烯'), ('butyne', '丁炔'),
    ('pentane', '戊烷'), ('pentan', '戊'), ('pentene', '戊烯'), ('pentyne', '戊炔'),
    ('hexane', '己烷'), ('hexan', '己'), ('hexene', '己烯'), ('hexyne', '己炔'),
    ('heptane', '庚烷'), ('heptan', '庚'), ('heptene', '庚烯'),
    ('octane', '辛烷'), ('octan', '辛'), ('octene', '辛烯'),
    ('nonane', '壬烷'), ('nonan', '壬'),
    ('decane', '癸烷'), ('decan', '癸'),
    ('undecane', '十一烷'), ('dodecane', '十二烷'),

    # Suffixes
    ('aldehyde', '醛'),
    ('ketone', '酮'),
    ('nitrile', '腈'),
    ('amide', '酰胺'),
    ('amine', '胺'),
    ('imine', '亚胺'),
    ('thiol', '硫醇'),
    ('dione', '二酮'),
    ('diol', '二醇'),
    ('triol', '三醇'),
    ('diamine', '二胺'),
    ('sulfoxide', '亚砜'),
    ('sulfone', '砜'),
    ('ether', '醚'),
    ('benzoate', '苯甲酸酯'),
    ('acetate', '乙酸酯'),
    ('propanoate', '丙酸酯'),
    ('butanoate', '丁酸酯'),
    ('carboxylate', '羧酸酯'),
    ('oate', '酸酯'),
    ('one', '酮'),
    ('al', '醛'),
    ('ol', '醇'),
    ('ene', '烯'),
    ('yne', '炔'),
    ('ane', '烷'),
]

# Sort longest-first once at import time and precompile a single regex
_SORTED_MORPHEMES = sorted(MORPHEMES, key=lambda kv: len(kv[0]), reverse=True)
_MORPHEME_MAP = dict(_SORTED_MORPHEMES)
_MORPHEME_RE = re.compile('|'.join(re.escape(k) for k, _ in _SORTED_MORPHEMES))


def _translate_organic_chunk(chunk: str) -> str:
    s = chunk.strip()
    if not s:
        return ''
    low = s.lower()
    if low in EXACT_NAMES:
        return EXACT_NAMES[low]

    # Leading o-/m-/p-/n- positional prefix
    s = re.sub(r'(?i)(^|[\s(\[])o-', r'\1邻', s)
    s = re.sub(r'(?i)(^|[\s(\[])m-', r'\1间', s)
    s = re.sub(r'(?i)(^|[\s(\[])p-', r'\1对', s)
    s = re.sub(r'(?i)(^|[\s(\[])n-', r'\1正', s)

    # Greedy morpheme replacement on lowercase tokens while preserving locants & stereo (R)/(S)/(E)/(Z)/N-
    out = []
    pos = 0
    low = s.lower()
    n = len(s)
    while pos < n:
        # Preserve stereochemistry tags like (R), (S), (E), (Z), (2R,3S) and N,N-
        m_stereo = re.match(r'\([0-9,RSEZ+-]+\)-?', s[pos:])
        if m_stereo:
            out.append(m_stereo.group(0))
            pos += len(m_stereo.group(0))
            continue
        m_nloc = re.match(r"(?:[NO](?:'*)?,)*[NO](?:'*)?-", s[pos:])
        if m_nloc:
            out.append(m_nloc.group(0))
            pos += len(m_nloc.group(0))
            continue
        m = _MORPHEME_RE.match(low, pos)
        if m:
            tok = m.group(0)
            # Avoid matching 2-letter suffix 'al'/'ol' inside an unknown English word
            if tok in ('al', 'ol') and pos + 2 < n and low[pos + 2].isalpha():
                out.append(s[pos])
                pos += 1
                continue
            out.append(_MORPHEME_MAP[tok])
            pos = m.end()
        else:
            out.append(s[pos])
            pos += 1

    res = ''.join(out)
    # Polish common Chinese nomenclature patterns:
    # e.g. "乙-1-醇" -> "1-乙醇", "丙-2-酮" -> "2-丙酮", "苯-1,4-二醇" -> "1,4-苯二醇"
    res = re.sub(r'([甲乙丙丁戊己庚辛壬癸苯萘])\-([0-9,]+)\-(醇|酮|醛|胺|烯|炔|二醇|二酮|二胺|硫醇)', r'\2-\1\3', res)
    # Remove awkward hyphens between two Chinese characters (keep hyphens next to digits/letters)
    res = re.sub(r'(?<=[\u4e00-\u9fff])-(?=[\u4e00-\u9fff])', '', res)
    res = re.sub(r'\s+', ' ', res).strip()
    return res


@functools.lru_cache(maxsize=2048)
def iupac_en_to_zh(en_name: str) -> str:
    """Translate an English IUPAC or common chemical name to Chinese locally (<0.1ms)."""
    raw = (en_name or '').strip()
    if not raw:
        return ''
    # Already contains Chinese characters
    if re.search(r'[\u4e00-\u9fff]', raw):
        return raw

    low = re.sub(r'\s+', ' ', raw).lower()
    if low in EXACT_NAMES:
        return EXACT_NAMES[low]

    # Handle hydrate suffix: "... monohydrate / dihydrate / hydrate"
    hydrate_suffix = ''
    m_hyd = re.search(r'\s+(mono|di|tri|tetra|penta|hexa|hepta|octa|nona|deca)?hydrate$', low)
    if m_hyd:
        mult = {'mono': '一', 'di': '二', 'tri': '三', 'tetra': '四', 'penta': '五',
                'hexa': '六', 'hepta': '七', 'octa': '八', 'nona': '九', 'deca': '十'}.get(m_hyd.group(1) or '', '')
        hydrate_suffix = f'{mult}水合物'
        raw = raw[:m_hyd.start()].strip()
        low = raw.lower()
        if low in EXACT_NAMES:
            return EXACT_NAMES[low] + hydrate_suffix

    # Handle hydrochloride / hydrobromide salt suffix
    salt_suffix = ''
    m_hcl = re.search(r'\s+(di|tri)?(hydrochloride|hydrobromide|hydroiodide|trifluoroacetate|mesylate|tosylate)$', low)
    if m_hcl:
        s_map = {'hydrochloride': '盐酸盐', 'hydrobromide': '氢溴酸盐', 'hydroiodide': '氢碘酸盐',
                 'trifluoroacetate': '三氟乙酸盐', 'mesylate': '甲磺酸盐', 'tosylate': '对甲苯磺酸盐'}
        salt_suffix = s_map.get(m_hcl.group(2), '')
        raw = raw[:m_hcl.start()].strip()
        low = raw.lower()
        if low in EXACT_NAMES:
            return EXACT_NAMES[low] + salt_suffix + hydrate_suffix

    parts = raw.split(' ')
    # 1. Inorganic/organic salt: "<cation> <anion>" -> "<anion><cation>"
    if len(parts) == 2:
        p0, p1 = parts[0].lower(), parts[1].lower()
        if p0 in CATIONS and p1 in ANIONS:
            return ANIONS[p1] + CATIONS[p0] + salt_suffix + hydrate_suffix
        # 2. Ester: "<alkyl> <acid-ate>" -> "<acid><alkyl>酯"
        if p0 in ESTER_ALKYLS and p1.endswith('ate'):
            acid_zh = _translate_organic_chunk(parts[1])
            if acid_zh.endswith('酯'):
                acid_zh = acid_zh[:-1]
            return f'{acid_zh}{ESTER_ALKYLS[p0]}酯' + salt_suffix + hydrate_suffix
        # 3. "<alkyl> <halide/alcohol/cyanide>"
        if p0 in ESTER_ALKYLS and p1 in ('chloride', 'bromide', 'iodide', 'fluoride'):
            h_map = {'chloride': '氯', 'bromide': '溴', 'iodide': '碘', 'fluoride': '氟'}
            return f'{h_map[p1]}化{ESTER_ALKYLS[p0]}' + salt_suffix + hydrate_suffix
        if p0 in ESTER_ALKYLS and p1 == 'alcohol':
            return f'{ESTER_ALKYLS[p0]}醇' + salt_suffix + hydrate_suffix

    # Multi-word ester like "methyl 4-bromobenzoate" or "ethyl 2-chloroacetate"
    if len(parts) >= 2 and parts[0].lower() in ESTER_ALKYLS and parts[-1].lower().endswith('ate'):
        rest = ' '.join(parts[1:])
        acid_zh = _translate_organic_chunk(rest)
        if acid_zh.endswith('酯'):
            acid_zh = acid_zh[:-1]
        return f'{acid_zh}{ESTER_ALKYLS[parts[0].lower()]}酯' + salt_suffix + hydrate_suffix

    # Default organic IUPAC chunk translation
    zh = _translate_organic_chunk(raw)
    return zh + salt_suffix + hydrate_suffix


# Fast 0.01ms exact lookup table by CAS for the most common lab solvents, acids, bases & reagents
EXACT_CAS: Dict[str, Tuple[str, str]] = {
    '7732-18-5': ('水', 'Water'),
    '67-56-1': ('甲醇', 'Methanol'),
    '64-17-5': ('乙醇', 'Ethanol'),
    '71-23-8': ('正丙醇', '1-Propanol'),
    '67-63-0': ('异丙醇', '2-Propanol'),
    '71-36-3': ('正丁醇', '1-Butanol'),
    '75-65-0': ('叔丁醇', 'tert-Butanol'),
    '107-21-1': ('乙二醇', 'Ethylene glycol'),
    '56-81-5': ('甘油', 'Glycerol'),
    '67-64-1': ('丙酮', 'Acetone'),
    '78-93-3': ('丁酮', '2-Butanone'),
    '75-05-8': ('乙腈', 'Acetonitrile'),
    '67-68-5': ('二甲基亚砜', 'Dimethyl sulfoxide'),
    '68-12-2': ('N,N-二甲基甲酰胺', 'N,N-Dimethylformamide'),
    '127-19-5': ('N,N-二甲基乙酰胺', 'N,N-Dimethylacetamide'),
    '872-50-4': ('N-甲基吡咯烷酮', 'N-Methyl-2-pyrrolidone'),
    '109-99-9': ('四氢呋喃', 'Tetrahydrofuran'),
    '96-47-9': ('2-甲基四氢呋喃', '2-Methyltetrahydrofuran'),
    '123-91-1': ('1,4-二氧六环', '1,4-Dioxane'),
    '60-29-7': ('乙醚', 'Diethyl ether'),
    '1634-04-4': ('甲基叔丁基醚', 'Methyl tert-butyl ether'),
    '110-71-4': ('乙二醇二甲醚', '1,2-Dimethoxyethane'),
    '75-09-2': ('二氯甲烷', 'Dichloromethane'),
    '67-66-3': ('氯仿', 'Chloroform'),
    '56-23-5': ('四氯化碳', 'Carbon tetrachloride'),
    '107-06-2': ('1,2-二氯乙烷', '1,2-Dichloroethane'),
    '141-78-6': ('乙酸乙酯', 'Ethyl acetate'),
    '79-20-9': ('乙酸甲酯', 'Methyl acetate'),
    '110-54-3': ('正己烷', 'n-Hexane'),
    '142-82-5': ('正庚烷', 'n-Heptane'),
    '109-66-0': ('正戊烷', 'n-Pentane'),
    '110-82-7': ('环己烷', 'Cyclohexane'),
    '71-43-2': ('苯', 'Benzene'),
    '108-88-3': ('甲苯', 'Toluene'),
    '95-47-6': ('邻二甲苯', 'o-Xylene'),
    '108-38-3': ('间二甲苯', 'm-Xylene'),
    '106-42-3': ('对二甲苯', 'p-Xylene'),
    '108-90-7': ('氯苯', 'Chlorobenzene'),
    '108-86-1': ('溴苯', 'Bromobenzene'),
    '591-50-4': ('碘苯', 'Iodobenzene'),
    '100-66-3': ('苯甲醚', 'Anisole'),
    '110-86-1': ('吡啶', 'Pyridine'),
    '121-44-8': ('三乙胺', 'Triethylamine'),
    '7087-68-5': ('N,N-二异丙基乙胺 (DIPEA)', 'N,N-Diisopropylethylamine'),
    '1122-58-3': ('4-二甲氨基吡啶 (DMAP)', '4-Dimethylaminopyridine'),
    '6674-22-2': ('DBU', '1,8-Diazabicyclo[5.4.0]undec-7-ene'),
    '64-19-7': ('乙酸', 'Acetic acid'),
    '64-18-6': ('甲酸', 'Formic acid'),
    '76-05-1': ('三氟乙酸', 'Trifluoroacetic acid'),
    '108-24-7': ('乙酸酐', 'Acetic anhydride'),
    '65-85-0': ('苯甲酸', 'Benzoic acid'),
    '118-90-1': ('邻甲基苯甲酸', '2-Methylbenzoic acid'),
    '99-04-7': ('间甲基苯甲酸', '3-Methylbenzoic acid'),
    '99-94-5': ('对甲基苯甲酸', '4-Methylbenzoic acid'),
    '937-14-4': ('间氯过氧苯甲酸 (mCPBA)', '3-Chloroperoxybenzoic acid'),
    '69-72-7': ('水杨酸', 'Salicylic acid'),
    '108-95-2': ('苯酚', 'Phenol'),
    '62-53-3': ('苯胺', 'Aniline'),
    '100-52-7': ('苯甲醛', 'Benzaldehyde'),
    '98-86-2': ('苯乙酮', 'Acetophenone'),
    '119-61-9': ('二苯甲酮', 'Benzophenone'),
    '100-51-6': ('苯甲醇', 'Benzyl alcohol'),
    '100-39-0': ('溴化苄', 'Benzyl bromide'),
    '100-44-7': ('氯化苄', 'Benzyl chloride'),
    '98-88-4': ('苯甲酰氯', 'Benzoyl chloride'),
    '75-36-5': ('乙酰氯', 'Acetyl chloride'),
    '7719-09-7': ('氯化亚砜', 'Thionyl chloride'),
    '79-37-8': ('草酰氯', 'Oxalyl chloride'),
    '124-63-0': ('甲磺酰氯', 'Methanesulfonyl chloride'),
    '98-59-9': ('对甲苯磺酰氯', 'p-Toluenesulfonyl chloride'),
    '104-15-4': ('对甲苯磺酸', 'p-Toluenesulfonic acid'),
    '128-08-5': ('N-溴代丁二酰亚胺 (NBS)', 'N-Bromosuccinimide'),
    '128-09-6': ('N-氯代丁二酰亚胺 (NCS)', 'N-Chlorosuccinimide'),
    '516-12-1': ('N-碘代丁二酰亚胺 (NIS)', 'N-Iodosuccinimide'),
    '24424-99-5': ('二碳酸二叔丁酯 (Boc2O)', 'Di-tert-butyl dicarbonate'),
    '603-35-0': ('三苯基膦', 'Triphenylphosphine'),
    '288-32-4': ('咪唑', 'Imidazole'),
    '120-72-9': ('吲哚', 'Indole'),
    '7647-01-0': ('盐酸', 'Hydrochloric acid'),
    '7664-93-9': ('硫酸', 'Sulfuric acid'),
    '7697-37-2': ('硝酸', 'Nitric acid'),
    '7664-38-2': ('磷酸', 'Phosphoric acid'),
    '1310-73-2': ('氢氧化钠', 'Sodium hydroxide'),
    '1310-58-3': ('氢氧化钾', 'Potassium hydroxide'),
    '7646-69-7': ('氢化钠', 'Sodium hydride'),
    '16940-66-2': ('硼氢化钠', 'Sodium borohydride'),
    '16853-85-3': ('氢化铝锂', 'Lithium aluminium hydride'),
    '7647-14-5': ('氯化钠', 'Sodium chloride'),
    '7447-40-7': ('氯化钾', 'Potassium chloride'),
    '12125-02-9': ('氯化铵', 'Ammonium chloride'),
    '497-19-8': ('碳酸钠', 'Sodium carbonate'),
    '584-08-7': ('碳酸钾', 'Potassium carbonate'),
    '534-17-8': ('碳酸铯', 'Cesium carbonate'),
    '144-55-8': ('碳酸氢钠', 'Sodium bicarbonate'),
    '7757-82-6': ('硫酸钠', 'Sodium sulfate'),
    '7487-88-9': ('硫酸镁', 'Magnesium sulfate'),
    '10043-52-4': ('氯化钙', 'Calcium chloride'),
    '7778-53-2': ('磷酸钾', 'Potassium phosphate'),
    '865-47-4': ('叔丁醇钾', 'Potassium tert-butoxide'),
    '7681-65-4': ('碘化亚铜', 'Copper(I) iodide'),
    '3375-31-3': ('醋酸钯', 'Palladium(II) acetate'),
    '14221-01-3': ('四(三苯基膦)钯', 'Tetrakis(triphenylphosphine)palladium(0)'),
    '7553-56-2': ('碘', 'Iodine'),
    '7727-54-0': ('过硫酸铵', 'Ammonium persulfate'),
    '7727-21-1': ('过硫酸钾', 'Potassium persulfate'),
    '7775-27-1': ('过硫酸钠', 'Sodium persulfate'),
    '7722-64-7': ('高锰酸钾', 'Potassium permanganate'),
    '7778-50-9': ('重铬酸钾', 'Potassium dichromate'),
    '7790-28-5': ('高碘酸钠', 'Sodium periodate'),
    '7783-20-2': ('硫酸铵', 'Ammonium sulfate'),
    '7757-83-7': ('亚硫酸钠', 'Sodium sulfite'),
    '7631-90-5': ('亚硫酸氢钠', 'Sodium bisulfite'),
    '7681-57-4': ('焦亚硫酸钠', 'Sodium metabisulfite'),
    '7772-98-7': ('硫代硫酸钠', 'Sodium thiosulfate'),
    '7632-00-0': ('亚硝酸钠', 'Sodium nitrite'),
    '7631-99-4': ('硝酸钠', 'Sodium nitrate'),
    '7757-79-1': ('硝酸钾', 'Potassium nitrate'),
    '7722-84-1': ('过氧化氢', 'Hydrogen peroxide'),
    '7681-11-0': ('碘化钾', 'Potassium iodide'),
    '7681-49-4': ('氟化钠', 'Sodium fluoride'),
    '7789-23-3': ('氟化钾', 'Potassium fluoride'),
    '13400-13-0': ('氟化铯', 'Cesium fluoride'),
    '7705-08-0': ('三氯化铁', 'Iron(III) chloride'),
    '7758-98-7': ('无水硫酸铜', 'Copper(II) sulfate'),
    '7758-99-8': ('五水硫酸铜', 'Copper(II) sulfate pentahydrate'),
    '7646-85-7': ('氯化锌', 'Zinc chloride'),
    '7446-70-0': ('三氯化铝', 'Aluminum chloride'),
    '10043-35-3': ('硼酸', 'Boric acid'),
    '7778-77-0': ('磷酸二氢钾', 'Potassium dihydrogen phosphate'),
    '7758-11-4': ('磷酸氢二钾', 'Dipotassium hydrogen phosphate'),
    '7558-79-4': ('磷酸氢二钠', 'Disodium hydrogen phosphate'),
    '7558-80-7': ('磷酸二氢钠', 'Sodium dihydrogen phosphate'),
    '10025-87-3': ('三氯氧磷', 'Phosphoryl chloride'),
    '7719-12-2': ('三氯化磷', 'Phosphorus trichloride'),
    '10026-13-8': ('五氯化磷', 'Phosphorus pentachloride'),
}


_EXT_CAS_ZH: Dict[str, Tuple[str, str]] | None = None


def _load_ext_cas_zh() -> Dict[str, Tuple[str, str]]:
    global _EXT_CAS_ZH
    if _EXT_CAS_ZH is not None:
        return _EXT_CAS_ZH
    _EXT_CAS_ZH = {}
    try:
        import os
        import sqlite3
        db_path = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'cas_zh_dict.sqlite')
        if os.path.isfile(db_path):
            con = sqlite3.connect(db_path)
            try:
                for cas, zh, en in con.execute('SELECT cas, name_zh, name_en FROM cas_zh'):
                    c = (cas or '').strip()
                    if c and zh:
                        _EXT_CAS_ZH[c] = ((zh or '').strip(), (en or '').strip())
            finally:
                con.close()
    except Exception:
        pass
    return _EXT_CAS_ZH


def lookup_exact_cas(cas: str) -> Tuple[str, str]:
    """Return (name_zh, name_en) from verified personal+Wikidata SQLite dict and EXACT_CAS, or ('', '')."""
    c = (cas or '').strip()
    if not c:
        return ('', '')
    ext = _load_ext_cas_zh()
    if c in ext:
        return ext[c]
    return EXACT_CAS.get(c, ('', ''))
