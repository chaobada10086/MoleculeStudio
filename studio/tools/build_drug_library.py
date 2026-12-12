"""Build the offline MoleculeStudio small-molecule drug library from ChEMBL.

Data source:
    ChEMBL (EMBL-EBI) REST API - marketed / max_phase=4 small molecules.
    License: CC BY-SA 3.0 (https://chembl.github.io/chembl-licensing/)

Outputs (separate data asset directory, not source code):
    studio/drug_library/drugs_chembl.tsv
    studio/drug_library/ATTRIBUTION.md
    studio/drug_library/LICENSE-CC-BY-SA-3.0.txt
    studio/drug_library/manifest.json
"""
from pathlib import Path
import argparse
import datetime
import hashlib
import json
import math
import re
import sys
import time
import urllib.error
import urllib.request

STUDIO = Path(__file__).resolve().parents[1]
ROOT = STUDIO.parent
sys.path.insert(0, str(STUDIO))

from rdkit import Chem, rdBase
from rdkit.Chem import rdDepictor, rdMolDescriptors

import chemistry_open


CHEMBL_API_BASE = "https://www.ebi.ac.uk/chembl/api/data"
CHEMBL_STATUS_URL = f"{CHEMBL_API_BASE}/status.json"
CHEMBL_QUERY_URL = (
    f"{CHEMBL_API_BASE}/molecule.json"
    "?max_phase=4&molecule_type=Small%20molecule&limit=1000"
)
CHEMBL_OLIGO_URL = (
    f"{CHEMBL_API_BASE}/molecule.json"
    "?max_phase=4&molecule_type=Oligosaccharide&limit=200"
)
DEFAULT_CANDIDATES = None
OUT_DIR = STUDIO / "drug_library"

ATC_CATEGORY_MAP = {
    "C": "心血管系统",
    "N": "神经系统",
    "J": "抗感染药",
    "A": "消化与代谢",
    "M": "解热镇痛与骨骼肌",
    "L": "抗肿瘤与免疫调节",
    "R": "呼吸系统",
    "B": "血液与造血",
    "H": "激素与内分泌",
    "G": "泌尿生殖与性激素",
    "D": "皮肤用药",
    "S": "感觉器官用药",
    "P": "抗寄生虫药",
    "V": "其他药物",
}

# Prefer systemic therapeutic ATC classes over local/dental/dermatological codes
# when a drug carries multiple ATC codes (e.g. Aspirin has A01, B01, N02).
ATC_PRIORITY = {
    "J": 1, "L": 2, "C": 3, "N": 4, "M": 5, "B": 6,
    "R": 7, "H": 8, "G": 9, "A": 10, "P": 11, "D": 12, "S": 13, "V": 14,
}

# 89 verified Simplified Chinese generic-name entries curated from the
# DeepSeek V4.1 Flash Fast candidate list and strictly matched against ChEMBL 37
# single-molecule approved drugs (excluding gentamicin mixture, semaglutide
# protein biologic, and non-exact dabigatran metabolite/prodrug mismatch).
VERIFIED_DEEPSEEK_ZH_ALIASES = {
    "aspirin": ["阿司匹林"],
    "ibuprofen": ["布洛芬"],
    "paracetamol": ["对乙酰氨基酚", "扑热息痛"],
    "naproxen": ["萘普生"],
    "diclofenac": ["双氯芬酸"],
    "indometacin": ["吲哚美辛"],
    "celecoxib": ["塞来昔布"],
    "tramadol": ["曲马多"],
    "amoxicillin": ["阿莫西林"],
    "ampicillin": ["氨苄西林"],
    "cephalexin": ["头孢氨苄"],
    "cefuroxime": ["头孢呋辛"],
    "ceftriaxone": ["头孢曲松"],
    "azithromycin": ["阿奇霉素"],
    "clarithromycin": ["克拉霉素"],
    "doxycycline": ["多西环素"],
    "levofloxacin": ["左氧氟沙星"],
    "ciprofloxacin": ["环丙沙星"],
    "metronidazole": ["甲硝唑"],
    "clindamycin": ["克林霉素"],
    "isoniazid": ["异烟肼"],
    "rifampicin": ["利福平"],
    "amlodipine": ["氨氯地平"],
    "nifedipine": ["硝苯地平"],
    "verapamil": ["维拉帕米"],
    "metoprolol": ["美托洛尔"],
    "bisoprolol": ["比索洛尔"],
    "atenolol": ["阿替洛尔"],
    "propranolol": ["普萘洛尔"],
    "carvedilol": ["卡维地洛"],
    "enalapril": ["依那普利"],
    "lisinopril": ["赖诺普利"],
    "captopril": ["卡托普利"],
    "losartan": ["氯沙坦"],
    "valsartan": ["缬沙坦"],
    "irbesartan": ["厄贝沙坦"],
    "hydrochlorothiazide": ["氢氯噻嗪"],
    "furosemide": ["呋塞米"],
    "spironolactone": ["螺内酯"],
    "amiodarone": ["胺碘酮"],
    "atorvastatin": ["阿托伐他汀"],
    "rosuvastatin": ["瑞舒伐他汀"],
    "simvastatin": ["辛伐他汀"],
    "pravastatin": ["普伐他汀"],
    "lovastatin": ["洛伐他汀"],
    "warfarin": ["华法林"],
    "apixaban": ["阿哌沙班"],
    "rivaroxaban": ["利伐沙班"],
    "clopidogrel": ["氯吡格雷"],
    "ticagrelor": ["替格瑞洛"],
    "metformin": ["二甲双胍"],
    "gliclazide": ["格列齐特"],
    "glimepiride": ["格列美脲"],
    "glibenclamide": ["格列本脲"],
    "pioglitazone": ["吡格列酮"],
    "sitagliptin": ["西格列汀"],
    "empagliflozin": ["恩格列净"],
    "dapagliflozin": ["达格列净"],
    "acarbose": ["阿卡波糖"],
    "cetirizine": ["西替利嗪"],
    "loratadine": ["氯雷他定"],
    "fexofenadine": ["非索非那定"],
    "chlorphenamine": ["氯苯那敏"],
    "diphenhydramine": ["苯海拉明"],
    "promethazine": ["异丙嗪"],
    "omeprazole": ["奥美拉唑"],
    "lansoprazole": ["兰索拉唑"],
    "pantoprazole": ["泮托拉唑"],
    "famotidine": ["法莫替丁"],
    "domperidone": ["多潘立酮"],
    "metoclopramide": ["甲氧氯普胺"],
    "ondansetron": ["昂丹司琼"],
    "loperamide": ["洛哌丁胺"],
    "diazepam": ["地西泮"],
    "alprazolam": ["阿普唑仑"],
    "clonazepam": ["氯硝西泮"],
    "zolpidem": ["唑吡坦"],
    "carbamazepine": ["卡马西平"],
    "valproic acid": ["丙戊酸"],
    "lamotrigine": ["拉莫三嗪"],
    "levetiracetam": ["左乙拉西坦"],
    "gabapentin": ["加巴喷丁"],
    "pregabalin": ["普瑞巴林"],
    "haloperidol": ["氟哌啶醇"],
    "risperidone": ["利培酮"],
    "olanzapine": ["奥氮平"],
    "quetiapine": ["喹硫平"],
    "sertraline": ["舍曲林"],
    "fluoxetine": ["氟西汀"],
}

# Verified single-molecule generic English synonyms (INN/BAN/USAN/chemical generic)
# preserved explicitly in case a ChEMBL record lacks one under standardized types.
CURATED_GENERIC_EN_SYNONYMS = {
    "aspirin": ["Acetylsalicylic acid"],
    "acetaminophen": ["Paracetamol"],
    "albuterol": ["Salbutamol"],
    "epinephrine": ["Adrenaline"],
    "norepinephrine": ["Noradrenaline"],
    "lidocaine": ["Lignocaine"],
    "furosemide": ["Frusemide"],
    "glyburide": ["Glibenclamide"],
    "indomethacin": ["Indometacin"],
    "rifampin": ["Rifampicin"],
    "chlorpheniramine": ["Chlorphenamine"],
    "cephalexin": ["Cefalexin"],
    "cyclosporine": ["Ciclosporin"],
    "acyclovir": ["Aciclovir"],
    "valacyclovir": ["Valaciclovir"],
    "mesalamine": ["Mesalazine"],
    "ursodiol": ["Ursodeoxycholic acid"],
    "penicillin g": ["Benzylpenicillin"],
    "penicillin v": ["Phenoxymethylpenicillin"],
    "meperidine": ["Pethidine"],
    "amphetamine": ["Amfetamine"],
    "cromolyn": ["Cromoglicic acid"],
    "niacin": ["Nicotinic acid"],
    "niacinamide": ["Nicotinamide"],
    "ascorbic acid": ["Vitamin C"],
    "thiamine": ["Vitamin B1"],
    "riboflavin": ["Vitamin B2"],
    "pyridoxine": ["Vitamin B6"],
    "folic acid": ["Vitamin B9"],
    "cholecalciferol": ["Vitamin D3"],
    "retinol": ["Vitamin A"],
    "phytonadione": ["Phytomenadione", "Vitamin K1"],
    "levothyroxine": ["L-Thyroxine"],
}

# Curated verified Simplified Chinese INN/Chinese Pharmacopoeia generic names
# for additional high-frequency small-molecule medications (matched strictly
# against official ChEMBL pref_name / exact generic synonyms, never guessed).
CURATED_ZH_ALIASES = {
    # Analgesics / NSAIDs / Anesthetics / Gout
    "acetylsalicylic acid": ["阿司匹林", "乙酰水杨酸"],
    "acetaminophen": ["对乙酰氨基酚", "扑热息痛"],
    "meloxicam": ["美洛昔康"],
    "piroxicam": ["吡罗昔康"],
    "etoricoxib": ["依托考昔"],
    "loxoprofen": ["洛索洛芬"],
    "nabumetone": ["萘丁美酮"],
    "ketorolac": ["酮咯酸"],
    "ketoprofen": ["酮洛芬"],
    "flurbiprofen": ["氟比洛芬"],
    "mefenamic acid": ["甲芬那酸"],
    "morphine": ["吗啡"],
    "codeine": ["可待因"],
    "oxycodone": ["羟考酮"],
    "fentanyl": ["芬太尼"],
    "methadone": ["美沙酮"],
    "buprenorphine": ["丁丙诺啡"],
    "naloxone": ["纳洛酮"],
    "naltrexone": ["纳曲酮"],
    "lidocaine": ["利多卡因"],
    "bupivacaine": ["布比卡因"],
    "ropivacaine": ["罗哌卡因"],
    "procaine": ["普鲁卡因"],
    "benzocaine": ["苯佐卡因"],
    "propofol": ["丙泊酚"],
    "ketamine": ["氯胺酮"],
    "sevoflurane": ["七氟烷"],
    "isoflurane": ["异氟烷"],
    "allopurinol": ["别嘌醇"],
    "febuxostat": ["非布司他"],
    "colchicine": ["秋水仙碱"],
    "benzbromarone": ["苯溴马隆"],
    "probenecid": ["丙磺舒"],
    # Antiinfectives (antibiotics, antivirals, antifungals, antiparasitics)
    "penicillin g": ["青霉素G", "苄青霉素"],
    "benzylpenicillin": ["青霉素G", "苄青霉素"],
    "penicillin v": ["青霉素V"],
    "piperacillin": ["哌拉西林"],
    "oxacillin": ["苯唑西林"],
    "cloxacillin": ["氯唑西林"],
    "flucloxacillin": ["氟氯西林"],
    "clavulanic acid": ["克拉维酸"],
    "sulbactam": ["舒巴坦"],
    "tazobactam": ["他唑巴坦"],
    "cefazolin": ["头孢唑林"],
    "cefaclor": ["头孢克洛"],
    "cefixime": ["头孢克肟"],
    "ceftazidime": ["头孢他啶"],
    "cefepime": ["头孢吡肟"],
    "cefotaxime": ["头孢噻肟"],
    "cefradine": ["头孢拉定"],
    "cefadroxil": ["头孢羟氨苄"],
    "cefoperazone": ["头孢哌酮"],
    "cefdinir": ["头孢地尼"],
    "meropenem": ["美罗培南"],
    "imipenem": ["亚胺培南"],
    "ertapenem": ["厄他培南"],
    "aztreonam": ["氨曲南"],
    "erythromycin": ["红霉素"],
    "roxithromycin": ["罗红霉素"],
    "tetracycline": ["四环素"],
    "minocycline": ["米诺环素"],
    "tigecycline": ["替加环素"],
    "moxifloxacin": ["莫西沙星"],
    "ofloxacin": ["氧氟沙星"],
    "norfloxacin": ["诺氟沙星"],
    "amikacin": ["阿米卡星"],
    "streptomycin": ["链霉素"],
    "tobramycin": ["妥布霉素"],
    "neomycin": ["新霉素"],
    "vancomycin": ["万古霉素"],
    "linezolid": ["利奈唑胺"],
    "chloramphenicol": ["氯霉素"],
    "sulfamethoxazole": ["磺胺甲噁唑"],
    "trimethoprim": ["甲氧苄啶"],
    "nitrofurantoin": ["呋喃妥因"],
    "fosfomycin": ["磷霉素"],
    "tinidazole": ["替硝唑"],
    "ornidazole": ["奥硝唑"],
    "ethambutol": ["乙胺丁醇"],
    "pyrazinamide": ["吡嗪酰胺"],
    "rifabutin": ["利福布汀"],
    "dapsone": ["氨苯砜"],
    "fluconazole": ["氟康唑"],
    "itraconazole": ["伊曲康唑"],
    "voriconazole": ["伏立康唑"],
    "posaconazole": ["泊沙康唑"],
    "ketoconazole": ["酮康唑"],
    "clotrimazole": ["克霉唑"],
    "miconazole": ["咪康唑"],
    "terbinafine": ["特比萘芬"],
    "amphotericin b": ["两性霉素B"],
    "nystatin": ["制霉菌素"],
    "acyclovir": ["阿昔洛韦"],
    "valacyclovir": ["伐昔洛韦"],
    "ganciclovir": ["更昔洛韦"],
    "oseltamivir": ["奥司他韦"],
    "zanamivir": ["扎那米韦"],
    "ribavirin": ["利巴韦林"],
    "remdesivir": ["瑞德西韦"],
    "nirmatrelvir": ["奈玛特韦"],
    "molnupiravir": ["莫诺拉韦"],
    "ritonavir": ["利托那韦"],
    "lopinavir": ["洛匹那韦"],
    "zidovudine": ["齐多夫定"],
    "lamivudine": ["拉米夫定"],
    "emtricitabine": ["恩曲他滨"],
    "tenofovir": ["替诺福韦"],
    "entecavir": ["恩替卡韦"],
    "sofosbuvir": ["索磷布韦"],
    "abacavir": ["阿巴卡韦"],
    "efavirenz": ["依非韦伦"],
    "dolutegravir": ["多替拉韦"],
    "artemisinin": ["青蒿素"],
    "artemether": ["蒿甲醚"],
    "artesunate": ["青蒿琥酯"],
    "chloroquine": ["氯喹"],
    "hydroxychloroquine": ["羟氯喹"],
    "quinine": ["奎宁"],
    "albendazole": ["阿苯达唑"],
    "mebendazole": ["甲苯达唑"],
    "praziquantel": ["吡喹酮"],
    "ivermectin": ["伊维菌素"],
    # Cardiovascular & Hematology
    "felodipine": ["非洛地平"],
    "nicardipine": ["尼卡地平"],
    "nimodipine": ["尼莫地平"],
    "diltiazem": ["地尔硫卓"],
    "labetalol": ["拉贝洛尔"],
    "nebivolol": ["奈必洛尔"],
    "sotalol": ["索他洛尔"],
    "timolol": ["噻吗洛尔"],
    "esmolol": ["艾司洛尔"],
    "ramipril": ["雷米普利"],
    "perindopril": ["培哚普利"],
    "benazepril": ["贝那普利"],
    "fosinopril": ["福辛普利"],
    "quinapril": ["喹那普利"],
    "telmisartan": ["替米沙坦"],
    "candesartan": ["坎地沙坦"],
    "olmesartan": ["奥美沙坦"],
    "azilsartan": ["阿齐沙坦"],
    "sacubitril": ["沙库巴曲"],
    "chlorthalidone": ["氯噻酮"],
    "indapamide": ["吲达帕胺"],
    "torsemide": ["托拉塞米"],
    "bumetanide": ["布美他尼"],
    "acetazolamide": ["乙酰唑胺"],
    "eplerenone": ["依普利酮"],
    "prazosin": ["哌唑嗪"],
    "doxazosin": ["多沙唑嗪"],
    "terazosin": ["特拉唑嗪"],
    "clonidine": ["可乐定"],
    "methyldopa": ["甲基多巴"],
    "hydralazine": ["肼屈嗪"],
    "minoxidil": ["米诺地尔"],
    "nitroglycerin": ["硝酸甘油"],
    "isosorbide mononitrate": ["单硝酸异山梨酯"],
    "isosorbide dinitrate": ["硝酸异山梨酯"],
    "digoxin": ["地高辛"],
    "propafenone": ["普罗帕酮"],
    "flecainide": ["氟卡尼"],
    "quinidine": ["奎尼丁"],
    "mexiletine": ["美西律"],
    "ivabradine": ["伊伐布雷定"],
    "ranolazine": ["雷诺嗪"],
    "fluvastatin": ["氟伐他汀"],
    "pitavastatin": ["匹伐他汀"],
    "ezetimibe": ["依折麦布"],
    "fenofibrate": ["非诺贝特"],
    "gemfibrozil": ["吉非罗齐"],
    "bezafibrate": ["苯扎贝特"],
    "niacin": ["烟酸"],
    "prasugrel": ["普拉格雷"],
    "cilostazol": ["西洛他唑"],
    "dipyridamole": ["双嘧达莫"],
    "edoxaban": ["依度沙班"],
    "dabigatran etexilate": ["达比加群酯"],
    "fondaparinux": ["磺达肝癸"],
    "tranexamic acid": ["氨甲环酸"],
    "aminocaproic acid": ["氨基己酸"],
    "phytonadione": ["维生素K1"],
    # Antidiabetics & GI & Metabolism
    "glipizide": ["格列吡嗪"],
    "gliquidone": ["格列喹酮"],
    "repaglinide": ["瑞格列奈"],
    "nateglinide": ["那格列奈"],
    "rosiglitazone": ["罗格列酮"],
    "vildagliptin": ["维格列汀"],
    "linagliptin": ["利格列汀"],
    "saxagliptin": ["沙格列汀"],
    "alogliptin": ["阿格列汀"],
    "canagliflozin": ["卡格列净"],
    "ertugliflozin": ["埃格列净"],
    "voglibose": ["伏格列波糖"],
    "miglitol": ["米格列醇"],
    "esomeprazole": ["艾司奥美拉唑"],
    "rabeprazole": ["雷贝拉唑"],
    "dexlansoprazole": ["右兰索拉唑"],
    "vonoprazan": ["伏诺拉生"],
    "ranitidine": ["雷尼替丁"],
    "cimetidine": ["西咪替丁"],
    "nizatidine": ["尼扎替丁"],
    "misoprostol": ["米索前列醇"],
    "mosapride": ["莫沙必利"],
    "itopride": ["伊托必利"],
    "granisetron": ["格拉司琼"],
    "palonosetron": ["帕洛诺司琼"],
    "aprepitant": ["阿瑞匹坦"],
    "ursodiol": ["熊去氧胆酸"],
    "mesalamine": ["美沙拉嗪"],
    "sulfasalazine": ["柳氮磺吡啶"],
    "lactulose": ["乳果糖"],
    "bisacodyl": ["比沙可啶"],
    "orlistat": ["奥利司他"],
    "ascorbic acid": ["维生素C", "抗坏血酸"],
    "folic acid": ["叶酸"],
    "niacinamide": ["烟酰胺"],
    "pyridoxine": ["维生素B6", "吡哆醇"],
    "thiamine": ["维生素B1", "硫胺素"],
    "riboflavin": ["维生素B2", "核黄素"],
    "cholecalciferol": ["维生素D3", "胆骨化醇"],
    "calcitriol": ["骨化三醇"],
    "retinol": ["维生素A", "视黄醇"],
    "biotin": ["生物素"],
    # Respiratory & Allergy
    "albuterol": ["沙丁胺醇"],
    "salbutamol": ["沙丁胺醇"],
    "terbutaline": ["特布他林"],
    "salmeterol": ["沙美特罗"],
    "formoterol": ["福莫特罗"],
    "indacaterol": ["茚达特罗"],
    "ipratropium": ["异丙托溴铵"],
    "tiotropium": ["噻托溴铵"],
    "montelukast": ["孟鲁司特"],
    "zafirlukast": ["扎鲁司特"],
    "theophylline": ["茶碱"],
    "aminophylline": ["氨茶碱"],
    "budesonide": ["布地奈德"],
    "fluticasone": ["氟替卡松"],
    "beclomethasone": ["倍氯米松"],
    "mometasone": ["莫米松"],
    "ambroxol": ["氨溴索"],
    "bromhexine": ["溴己新"],
    "acetylcysteine": ["乙酰半胱氨酸"],
    "carbocisteine": ["羧甲司坦"],
    "dextromethorphan": ["右美沙芬"],
    "guaifenesin": ["愈创甘油醚"],
    "pseudoephedrine": ["伪麻黄碱"],
    "phenylephrine": ["去氧肾上腺素"],
    "oxymetazoline": ["羟甲唑啉"],
    "levocetirizine": ["左西替利嗪"],
    "desloratadine": ["地氯雷他定"],
    "ebastine": ["依巴斯汀"],
    "ketotifen": ["酮替芬"],
    "olopatadine": ["奥洛他定"],
    "azelastine": ["氮卓斯汀"],
    "hydroxyzine": ["羟嗪"],
    "cyproheptadine": ["赛庚啶"],
    "cromolyn": ["色甘酸"],
    # CNS / Psychiatry / Neurology
    "lorazepam": ["劳拉西泮"],
    "midazolam": ["咪达唑仑"],
    "estazolam": ["艾司唑仑"],
    "triazolam": ["三唑仑"],
    "oxazepam": ["奥沙西泮"],
    "temazepam": ["替马西泮"],
    "nitrazepam": ["硝西泮"],
    "zopiclone": ["佐匹克隆"],
    "eszopiclone": ["右佐匹克隆"],
    "zaleplon": ["扎来普隆"],
    "melatonin": ["褪黑素"],
    "ramelteon": ["雷美替胺"],
    "suvorexant": ["苏沃雷生"],
    "phenytoin": ["苯妥英"],
    "phenobarbital": ["苯巴比妥"],
    "oxcarbazepine": ["奥卡西平"],
    "topiramate": ["托吡酯"],
    "zonisamide": ["唑尼沙胺"],
    "lacosamide": ["拉科酰胺"],
    "ethosuximide": ["乙琥胺"],
    "clozapine": ["氯氮平"],
    "aripiprazole": ["阿立哌唑"],
    "ziprasidone": ["齐拉西酮"],
    "paliperidone": ["帕利哌酮"],
    "amisulpride": ["氨磺必利"],
    "chlorpromazine": ["氯丙嗪"],
    "sulpiride": ["舒必利"],
    "escitalopram": ["艾司西酞普兰"],
    "citalopram": ["西酞普兰"],
    "paroxetine": ["帕罗西汀"],
    "fluvoxamine": ["氟伏沙明"],
    "venlafaxine": ["文拉法辛"],
    "desvenlafaxine": ["去甲文拉法辛"],
    "duloxetine": ["度洛西汀"],
    "mirtazapine": ["米氮平"],
    "trazodone": ["曲唑酮"],
    "bupropion": ["安非他酮"],
    "amitriptyline": ["阿米替林"],
    "imipramine": ["丙米嗪"],
    "clomipramine": ["氯米帕明"],
    "nortriptyline": ["去甲替林"],
    "vortioxetine": ["伏硫西汀"],
    "agomelatine": ["阿戈美拉汀"],
    "buspirone": ["丁螺环酮"],
    "levodopa": ["左旋多巴"],
    "carbidopa": ["卡比多巴"],
    "pramipexole": ["普拉克索"],
    "ropinirole": ["罗匹尼罗"],
    "selegiline": ["司来吉兰"],
    "rasagiline": ["雷沙吉兰"],
    "entacapone": ["恩他卡朋"],
    "amantadine": ["金刚烷胺"],
    "trihexyphenidyl": ["苯海索"],
    "donepezil": ["多奈哌齐"],
    "rivastigmine": ["利斯的明"],
    "galantamine": ["加兰他敏"],
    "memantine": ["美金刚"],
    "sumatriptan": ["舒马普坦"],
    "zolmitriptan": ["佐米曲普坦"],
    "rizatriptan": ["利扎曲普坦"],
    "methylphenidate": ["哌甲酯"],
    "atomoxetine": ["托莫西汀"],
    "modafinil": ["莫达非尼"],
    "caffeine": ["咖啡因"],
    "nicotine": ["尼古丁"],
    "varenicline": ["伐尼克兰"],
    "baclofen": ["巴氯芬"],
    "tizanidine": ["替扎尼定"],
    "cyclobenzaprine": ["环苯扎林"],
    "atropine": ["阿托品"],
    "scopolamine": ["东莨菪碱"],
    "neostigmine": ["新斯的明"],
    "pyridostigmine": ["吡斯的明"],
    "pilocarpine": ["毛果芸香碱"],
    "epinephrine": ["肾上腺素"],
    "norepinephrine": ["去甲肾上腺素"],
    "dopamine": ["多巴胺"],
    "dobutamine": ["多巴酚丁胺"],
    "isoproterenol": ["异丙肾上腺素"],
    # Oncology & Immunomodulators
    "methotrexate": ["甲氨蝶呤"],
    "fluorouracil": ["氟尿嘧啶"],
    "capecitabine": ["卡培他滨"],
    "gemcitabine": ["吉西他滨"],
    "cytarabine": ["阿糖胞苷"],
    "mercaptopurine": ["巯嘌呤"],
    "azathioprine": ["硫唑嘌呤"],
    "cyclophosphamide": ["环磷酰胺"],
    "ifosfamide": ["异环磷酰胺"],
    "temozolomide": ["替莫唑胺"],
    "melphalan": ["美法仑"],
    "chlorambucil": ["苯丁酸氮芥"],
    "busulfan": ["白消安"],
    "cisplatin": ["顺铂"],
    "carboplatin": ["卡铂"],
    "oxaliplatin": ["奥沙利铂"],
    "doxorubicin": ["多柔比星", "阿霉素"],
    "epirubicin": ["表柔比星"],
    "daunorubicin": ["柔红霉素"],
    "paclitaxel": ["紫杉醇"],
    "docetaxel": ["多西他赛"],
    "vincristine": ["长春新碱"],
    "vinblastine": ["长春碱"],
    "vinorelbine": ["长春瑞滨"],
    "etoposide": ["依托泊苷"],
    "irinotecan": ["伊立替康"],
    "topotecan": ["拓扑替康"],
    "imatinib": ["伊马替尼"],
    "dasatinib": ["达沙替尼"],
    "nilotinib": ["尼洛替尼"],
    "gefitinib": ["吉非替尼"],
    "erlotinib": ["厄洛替尼"],
    "afatinib": ["阿法替尼"],
    "osimertinib": ["奥希替尼"],
    "crizotinib": ["克唑替尼"],
    "alectinib": ["阿来替尼"],
    "sorafenib": ["索拉非尼"],
    "sunitinib": ["舒尼替尼"],
    "lenvatinib": ["仑伐替尼"],
    "regorafenib": ["瑞戈非尼"],
    "pazopanib": ["帕唑帕尼"],
    "cabozantinib": ["卡博替尼"],
    "ibrutinib": ["伊布替尼"],
    "venetoclax": ["维奈克拉"],
    "palbociclib": ["哌柏西利"],
    "olaparib": ["奥拉帕利"],
    "ruxolitinib": ["芦可替尼"],
    "tofacitinib": ["托法替布"],
    "baricitinib": ["巴瑞替尼"],
    "upadacitinib": ["乌帕替尼"],
    "lenalidomide": ["来那度胺"],
    "thalidomide": ["沙利度胺"],
    "pomalidomide": ["泊马度胺"],
    "bortezomib": ["硼替佐米"],
    "tamoxifen": ["他莫昔芬"],
    "letrozole": ["来曲唑"],
    "anastrozole": ["阿那曲唑"],
    "exemestane": ["依西美坦"],
    "fulvestrant": ["氟维司群"],
    "bicalutamide": ["比卡鲁胺"],
    "enzalutamide": ["恩扎卢胺"],
    "abiraterone": ["阿比特龙"],
    "cyclosporine": ["环孢素"],
    "tacrolimus": ["他克莫司"],
    "sirolimus": ["西罗莫司", "雷帕霉素"],
    "everolimus": ["依维莫司"],
    "mycophenolic acid": ["麦考酚酸"],
    "leflunomide": ["来氟米特"],
    "hydroxyurea": ["羟基脲"],
    # Hormones, Steroids, Urology & Dermatology
    "dexamethasone": ["地塞米松"],
    "prednisone": ["泼尼松"],
    "prednisolone": ["泼尼松龙"],
    "methylprednisolone": ["甲泼尼龙"],
    "hydrocortisone": ["氢化可的松"],
    "betamethasone": ["倍他米松"],
    "triamcinolone": ["曲安西龙"],
    "triamcinolone acetonide": ["曲安奈德"],
    "fludrocortisone": ["氟氢可的松"],
    "clobetasol": ["氯倍他索"],
    "levothyroxine": ["左甲状腺素"],
    "liothyronine": ["碘塞罗宁"],
    "methimazole": ["甲巯咪唑"],
    "propylthiouracil": ["丙硫氧嘧啶"],
    "estradiol": ["雌二醇"],
    "ethinyl estradiol": ["炔雌醇"],
    "progesterone": ["黄体酮", "孕酮"],
    "levonorgestrel": ["左炔诺孕酮"],
    "medroxyprogesterone": ["甲羟孕酮"],
    "norethindrone": ["炔诺酮"],
    "mifepristone": ["米非司酮"],
    "testosterone": ["睾酮"],
    "finasteride": ["非那雄胺"],
    "dutasteride": ["度他雄胺"],
    "tamsulosin": ["坦索罗辛"],
    "alfuzosin": ["阿夫唑嗪"],
    "silodosin": ["西洛多辛"],
    "sildenafil": ["西地那非"],
    "tadalafil": ["他达拉非"],
    "vardenafil": ["伐地那非"],
    "oxybutynin": ["奥昔布宁"],
    "tolterodine": ["托特罗定"],
    "solifenacin": ["索利那新"],
    "mirabegron": ["米拉贝隆"],
    "tretinoin": ["维A酸"],
    "isotretinoin": ["异维A酸"],
    "adapalene": ["阿达帕林"],
    "alendronic acid": ["阿仑膦酸"],
    "zoledronic acid": ["唑来膦酸"],
    "raloxifene": ["雷洛昔芬"],
    "latanoprost": ["拉坦前列素"],
    "brimonidine": ["溴莫尼定"],
    "dorzolamide": ["多佐胺"],
}

# Patterns for noisy internal registry/lab codes, impurities, combinations,
# dosage forms, and multi-ingredient phrases that must never be exported as
# single-molecule drug aliases.
NOISY_SYN_PATTERNS = [
    re.compile(r"^(?:NSC|BRN|EINECS|UNII|CHEBI|CHEMBL|DRUGBANK|PUBCHEM|CAS|MLS|NCGC|HMS|CCG|SR-|SD-|WLN|HSDB|EPA|DTXSID|KEGG|ATC|WHO|FDA|EMA|USAN|INN|BAN|JAN|DCF|USP|NF)\b", re.IGNORECASE),
    re.compile(r"^[A-Z]{1,5}[- ]?\d{3,}[A-Z0-9-]*$"),
    re.compile(r"^\d+[- ]?\d+[- ]?\d+$"),
    re.compile(r"^[0-9\W]+$"),
    re.compile(r"\b(?:impurity|related compound|component of|combination|combinations|in combination|mixture|formulation|extended release|delayed release|sustained release|tablets?|capsules?|injection|solution|suspension|cream|ointment|drops|patch|spray|gel|powder|aerosol|inhaler|ophthalmic|topical|oral|intravenous|for injection|identity|system suitability|assay|diluted|reference standard|melting point|standard|resolution|peak identification|civ|ciii|cii|cv|rs|jp\d+)\b", re.IGNORECASE),
    re.compile(r"\b(?:and|with|plus)\b", re.IGNORECASE),
    re.compile(r"[/+]"),
]

# Counterion/hydrate/ester/prodrug derivative modifiers that indicate a distinct
# chemical entity when present in a synonym but absent from the parent pref_name.
DERIVATIVE_MODIFIER_RE = re.compile(
    r"\b(?:hydrochloride|hydrobromide|methanesulfonate|mesylate|besylate|tosylate|"
    r"fumarate|maleate|tartrate|citrate|sulfate|sulphate|phosphate|nitrate|chloride|bromide|iodide|"
    r"sodium|potassium|calcium|magnesium|zinc|lithium|aluminum|aluminium|meglumine|tromethamine|olamine|"
    r"hydrate|dihydrate|monohydrate|trihydrate|hemihydrate|sesquihydrate|anhydrous|"
    r"acetate|diacetate|propionate|dipropionate|butyrate|valerate|pivalate|benzoate|salicylate|"
    r"succinate|hemisuccinate|palmitate|stearate|laurate|oleate|decanoate|enanthate|cypionate|"
    r"undecanoate|hexanoate|furoate|farnesil|etexilate|mofetil|axetil|proxetil|pivoxil|"
    r"medoxomil|cilexetil|disoproxil|alafenamide|acetonide|gluconate|lactate|pamoate|embonate)\b",
    re.IGNORECASE,
)

# Gate exported English synonyms strictly to standardized generic nomenclature types.
# Exclude TRADE_NAME, OTHER, FDA, BNF, MERCK_INDEX so combination product brands
# (e.g. Ziac = bisoprolol + HCTZ) are never mapped onto a single constituent.
STANDARDIZED_GENERIC_SYN_TYPES = {"INN", "ATC", "USAN", "BAN", "USP", "JAN", "DCF", "WHO", "EMA"}


def http_json(url, retries=4):
    last_err = None
    for attempt in range(retries):
        try:
            req = urllib.request.Request(
                url,
                headers={
                    "User-Agent": "MoleculeStudio-DrugBuilder/1.0 (+https://github.com/MoleculeStudio)",
                    "Accept": "application/json",
                },
            )
            with urllib.request.urlopen(req, timeout=45) as resp:
                return json.loads(resp.read().decode("utf-8"))
        except (urllib.error.URLError, TimeoutError, json.JSONDecodeError) as exc:
            last_err = exc
            time.sleep(1.5 * (attempt + 1))
    raise RuntimeError(f"Failed to fetch {url}: {last_err}")


def fetch_chembl(cache_path=None):
    if cache_path and cache_path.is_file():
        cached = json.loads(cache_path.read_text(encoding="utf-8"))
        if cached.get("includes_oligosaccharide"):
            return cached["status"], cached["molecules"]

    status = http_json(CHEMBL_STATUS_URL)
    molecules = []
    seen_ids = set()
    for start_url in (CHEMBL_QUERY_URL, CHEMBL_OLIGO_URL):
        url = start_url
        page = 0
        while url:
            page += 1
            data = http_json(url)
            batch = data.get("molecules") or []
            for item in batch:
                cid = item.get("molecule_chembl_id")
                if cid and cid not in seen_ids:
                    seen_ids.add(cid)
                    molecules.append(item)
            next_rel = (data.get("page_meta") or {}).get("next")
            if next_rel:
                url = "https://www.ebi.ac.uk" + next_rel if next_rel.startswith("/") else next_rel
            else:
                url = None
            print(f"Fetched page {page}: {len(molecules)} total", flush=True)

    if cache_path:
        cache_path.parent.mkdir(parents=True, exist_ok=True)
        cache_path.write_text(
            json.dumps(
                {"status": status, "molecules": molecules, "includes_oligosaccharide": True},
                ensure_ascii=False,
            ),
            encoding="utf-8",
        )
    return status, molecules


def format_drug_name(raw):
    """Convert ChEMBL ALL-CAPS pref_name to clean standard medicinal Title Case."""
    s = re.sub(r"\s+", " ", (raw or "").strip())
    if not s:
        return ""
    if not s.isupper():
        return s

    lower_words = {"acid", "sodium", "potassium", "calcium", "magnesium", "chloride",
                   "hydrochloride", "sulfate", "phosphate", "acetate", "maleate",
                   "fumarate", "tartrate", "citrate", "mesylate", "besylate", "tosylate",
                   "bromide", "iodide", "nitrate", "oxide", "hydroxide", "carbonate",
                   "bicarbonate", "mononitrate", "dinitrate", "acetonide", "propionate",
                   "valerate", "butyrate", "benzoate", "salicylate", "succinate",
                   "gluconate", "lactate", "hydrate", "dihydrate", "anhydrous",
                   "and", "of", "in", "with", "ethyl", "methyl", "propyl", "butyl",
                   "ester", "dipropionate", "furoate", "disoproxil", "alafenamide",
                   "medoxomil", "cilexetil", "pivoxil", "axetil", "proxetil", "mofetil",
                   "tromethamine", "meglumine", "olamine", "pamoate", "embonate"}
    upper_tokens = {"II", "III", "IV", "VI", "VII", "VIII", "IX", "ATP", "AMP", "ADP",
                    "DNA", "RNA", "GABA", "L-DOPA", "DOPA", "EDTA", "DTPA", "DOTA",
                    "DMSO", "PEG", "HIV", "HCV", "HBV", "B1", "B2", "B3", "B5", "B6",
                    "B9", "B12", "D2", "D3", "K1", "K2", "K3", "K4", "A", "B", "C",
                    "D", "E", "G", "H", "K", "M", "N", "O", "P", "S", "V", "U", "L", "R"}

    words = s.split(" ")
    out_words = []
    for wi, word in enumerate(words):
        parts = word.split("-")
        out_parts = []
        for pi, part in enumerate(parts):
            if not part:
                out_parts.append("")
                continue
            if part in upper_tokens and (len(part) > 1 or pi == 0 or wi > 0):
                out_parts.append(part)
            elif re.fullmatch(r"\([RSDEZ±\d,]+\)", part):
                out_parts.append(part)
            elif re.fullmatch(r"\d+[A-Z]?", part):
                out_parts.append(part)
            else:
                low = part.lower()
                if wi > 0 and pi == 0 and low in lower_words:
                    out_parts.append(low)
                elif wi == 0 and pi == 0:
                    out_parts.append(low.capitalize())
                elif pi > 0 and len(parts[pi - 1]) <= 2 and parts[pi - 1] in {"L", "D", "DL", "N", "O", "S", "P", "R", "S", "E", "Z", "ALPHA", "BETA"}:
                    out_parts.append(low.capitalize() if wi == 0 else low)
                else:
                    out_parts.append(low)
        out_words.append("-".join(out_parts))
    return " ".join(out_words)


def clean_synonyms(mol_record, pref_clean, max_count=8):
    seen = {pref_clean.casefold()}
    raw_syns = mol_record.get("molecule_synonyms") or []
    type_rank = {
        "INN": 0, "ATC": 1, "USAN": 2, "BAN": 3, "USP": 4, "WHO": 5, "EMA": 6, "JAN": 7, "DCF": 8,
    }
    ordered = sorted(
        raw_syns,
        key=lambda x: (
            type_rank.get((x.get("syn_type") or "").upper(), 99),
            len(x.get("molecule_synonym") or ""),
        ),
    )
    result = []

    # Prepend verified single-molecule generic English synonyms if curated for this drug.
    for curated in CURATED_GENERIC_EN_SYNONYMS.get(pref_clean.casefold(), ()):
        folded = curated.casefold()
        if folded not in seen:
            seen.add(folded)
            result.append(curated)

    for item in ordered:
        syn_type = (item.get("syn_type") or "").upper()
        if syn_type not in STANDARDIZED_GENERIC_SYN_TYPES:
            continue
        raw = re.sub(r"\s+", " ", (item.get("molecule_synonym") or "").strip())
        if not raw or len(raw) < 3 or len(raw) > 48:
            continue
        if any(ch in raw for ch in ("\t", "\n", "\r", "|", ";")):
            continue
        if any(pat.search(raw) for pat in NOISY_SYN_PATTERNS):
            continue
        # Skip salt/hydrate/ester/prodrug derivative mismatches in either direction
        # (neither add an ester onto a base nor map a base name onto an ester prodrug).
        pref_mods = {m.group(0).lower() for m in DERIVATIVE_MODIFIER_RE.finditer(pref_clean)}
        syn_mods = {m.group(0).lower() for m in DERIVATIVE_MODIFIER_RE.finditer(raw)}
        if syn_mods != pref_mods:
            continue
        if raw.count("[") + raw.count("(") >= 3 or raw.count(",") >= 1:
            continue
        folded = raw.casefold()
        if folded in seen:
            continue
        seen.add(folded)
        result.append(format_drug_name(raw) if raw.isupper() else raw)
        if len(result) >= max_count:
            break
    return result


def pick_category(atc_codes):
    if not atc_codes:
        return "其他药物"
    best_code = None
    best_pri = 999
    for code in atc_codes:
        if not code:
            continue
        cu = code.upper()
        c0 = cu[0]
        pri = ATC_PRIORITY.get(c0, 50)
        # Deprioritize stomatological A01 or niche neonatal PDA codes (C01EB) when NSAID M01 exists.
        if cu.startswith("A01"):
            pri = 12
        elif cu.startswith("C01EB"):
            pri = 8
        elif cu.startswith("M01"):
            pri = 2
        if pri < best_pri:
            best_pri = pri
            best_code = c0
    return ATC_CATEGORY_MAP.get(best_code, "其他药物")


def layout_and_verify_2d(smiles):
    """Compute stereo-verified normalized 2D coordinates and bond displays.

    Returns (formula, canonical_isomeric_smiles, inchikey, atoms_spec, bonds_spec)
    or None if the structure cannot pass RDKit sanitization + CDXML stereo round-trip.
    """
    with rdBase.BlockLogs():
        mol = Chem.MolFromSmiles(smiles)
        if mol is None or mol.GetNumAtoms() < 4:
            return None
        try:
            Chem.SanitizeMol(mol)
        except Exception:
            return None

        # Reject query/dummy/radical or unsupported exotic atoms
        heavy = 0
        for atom in mol.GetAtoms():
            z = atom.GetAtomicNum()
            if z <= 0 or z > 92:
                return None
            if atom.GetNumRadicalElectrons() > 0:
                return None
            if z > 1:
                heavy += 1
        if heavy < 4 or heavy > 120:
            return None

        try:
            expected_id = chemistry_open.identity(mol)
        except Exception:
            return None

        canon_smi = Chem.MolToSmiles(mol, isomericSmiles=True, canonical=True)
        try:
            inchikey = Chem.MolToInchiKey(mol) or ""
        except Exception:
            inchikey = ""
        formula = rdMolDescriptors.CalcMolFormula(mol)

        unspecified_double = {
            info.centeredOn
            for info in Chem.FindPotentialStereo(mol)
            if info.type == Chem.StereoType.Bond_Double
            and info.specified != Chem.StereoSpecified.Specified
        }

        has_h_nodes = any(a.GetAtomicNum() == 1 for a in mol.GetAtoms())

        # Try CoordGen first (superior macrocycle/bridged/drug depiction),
        # then fall back to standard RDKit depictor if stereo round-trip fails.
        for prefer_coordgen in (True, False):
            rdDepictor.SetPreferCoordGen(prefer_coordgen)
            work = Chem.Mol(mol)
            try:
                rdDepictor.Compute2DCoords(work)
            except Exception:
                continue
            if not work.GetNumConformers():
                continue

            try:
                Chem.WedgeMolBonds(work, work.GetConformer())
                kekule = Chem.Mol(work)
                Chem.Kekulize(kekule, clearAromaticFlags=True)
            except Exception:
                continue

            conf = work.GetConformer()
            lengths = sorted(
                (
                    conf.GetAtomPosition(b.GetBeginAtomIdx())
                    - conf.GetAtomPosition(b.GetEndAtomIdx())
                ).Length()
                for b in work.GetBonds()
            )
            lengths = [v for v in lengths if math.isfinite(v) and v > 1e-6]
            if not lengths:
                continue
            median = (lengths[len(lengths) // 2] + lengths[(len(lengths) - 1) // 2]) / 2.0
            if not math.isfinite(median) or median <= 1e-6:
                continue

            # Center in normalized bond-length units
            xs = [conf.GetAtomPosition(i).x / median for i in range(work.GetNumAtoms())]
            ys = [conf.GetAtomPosition(i).y / median for i in range(work.GetNumAtoms())]
            if not all(math.isfinite(v) for v in xs) or not all(math.isfinite(v) for v in ys):
                continue
            cx = 0.5 * (min(xs) + max(xs))
            cy = 0.5 * (min(ys) + max(ys))
            xs = [x - cx for x in xs]
            ys = [y - cy for y in ys]

            # Verify exact stereochemical round-trip via chemistry_open's CDXML parser
            # using the exact 4 (y_sign, swap_wedges) encodings.
            verified_encoding = None
            for y_sign, swap_wedges in ((-1, False), (-1, True), (1, False), (1, True)):
                cdxml_lines = [
                    '<?xml version="1.0" encoding="UTF-8"?>',
                    '<CDXML BondLength="30" LabelFont="3" LabelSize="10" LineWidth="0.6" BondSpacing="18">',
                    '<fonttable><font id="3" charset="iso-8859-1" name="Arial"/></fonttable>',
                    '<page id="1"><fragment id="2">',
                ]
                for atom in work.GetAtoms():
                    idx = atom.GetIdx()
                    z = atom.GetAtomicNum()
                    q = atom.GetFormalCharge()
                    iso = atom.GetIsotope()
                    attrs = [
                        f'id="{idx + 10}"',
                        f'Element="{z}"',
                        f'p="{xs[idx] * 30.0:.6f} {y_sign * ys[idx] * 30.0:.6f}"',
                    ]
                    if q:
                        attrs.append(f'Charge="{q}"')
                    if iso:
                        attrs.append(f'Isotope="{iso}"')
                    if z not in (1, 6) or atom.GetNumExplicitHs():
                        attrs.append(f'NumHydrogens="{atom.GetTotalNumHs()}"')
                    cdxml_lines.append(f'<n {" ".join(attrs)}/>')
                for bond in work.GetBonds():
                    bidx = bond.GetIdx()
                    order_d = kekule.GetBondWithIdx(bidx).GetBondTypeAsDouble()
                    order_i = int(round(order_d))
                    if order_i not in (1, 2, 3):
                        order_i = 1
                    direction = bond.GetBondDir()
                    attrs = [
                        f'id="{1000 + bidx}"',
                        f'B="{10 + bond.GetBeginAtomIdx()}"',
                        f'E="{10 + bond.GetEndAtomIdx()}"',
                        f'Order="{order_i}"',
                    ]
                    if direction == Chem.BondDir.BEGINWEDGE:
                        attrs.append(f'Display="{"WedgedHashBegin" if swap_wedges else "WedgeBegin"}"')
                    elif direction == Chem.BondDir.BEGINDASH:
                        attrs.append(f'Display="{"WedgeBegin" if swap_wedges else "WedgedHashBegin"}"')
                    if bidx in unspecified_double:
                        attrs.append('MoleculeStudioUnspecifiedEZ="yes"')
                    cdxml_lines.append(f'<b {" ".join(attrs)}/>')
                cdxml_lines.append("</fragment></page></CDXML>")
                xml_text = "\n".join(cdxml_lines)
                try:
                    parsed = chemistry_open.one_molecule(
                        xml_text,
                        allow_disconnected=True,
                        allow_queries=False,
                        max_atoms=400,
                        preserve_hydrogens=has_h_nodes,
                    )
                    if has_h_nodes and parsed.GetNumAtoms() != mol.GetNumAtoms():
                        continue
                    if chemistry_open.identity(parsed) == expected_id:
                        verified_encoding = (y_sign, swap_wedges)
                        break
                except Exception:
                    continue

            if verified_encoding is None:
                continue

            y_sign, swap_wedges = verified_encoding
            atom_parts = []
            for atom in work.GetAtoms():
                idx = atom.GetIdx()
                z = atom.GetAtomicNum()
                x_val = round(xs[idx], 4)
                y_val = round(y_sign * ys[idx], 4)
                q = atom.GetFormalCharge()
                h = atom.GetTotalNumHs() if (z not in (1, 6) or atom.GetNumExplicitHs()) else -1
                iso = atom.GetIsotope()
                if iso:
                    atom_parts.append(f"{z},{x_val:g},{y_val:g},{q},{h},{iso}")
                elif h != -1:
                    atom_parts.append(f"{z},{x_val:g},{y_val:g},{q},{h}")
                elif q != 0:
                    atom_parts.append(f"{z},{x_val:g},{y_val:g},{q}")
                else:
                    atom_parts.append(f"{z},{x_val:g},{y_val:g}")

            bond_parts = []
            for bond in work.GetBonds():
                bidx = bond.GetIdx()
                a_i = bond.GetBeginAtomIdx()
                b_i = bond.GetEndAtomIdx()
                order_i = int(round(kekule.GetBondWithIdx(bidx).GetBondTypeAsDouble()))
                if order_i not in (1, 2, 3):
                    order_i = 1
                direction = bond.GetBondDir()
                disp = 0
                if direction == Chem.BondDir.BEGINWEDGE:
                    disp = 2 if swap_wedges else 1
                elif direction == Chem.BondDir.BEGINDASH:
                    disp = 1 if swap_wedges else 2
                elif bidx in unspecified_double:
                    disp = 4
                if disp:
                    bond_parts.append(f"{a_i},{b_i},{order_i},{disp}")
                else:
                    bond_parts.append(f"{a_i},{b_i},{order_i}")

            return formula, canon_smi, inchikey, ";".join(atom_parts), ";".join(bond_parts)

    return None


def load_zh_mappings(candidates_path=None):
    """Load repo-contained verified Chinese generic-name mappings (optionally merging an external file)."""
    merged = {}
    ds_keys = set()

    # Built-in repo-reproducible verified DeepSeek V4.1 Flash Fast entries first.
    for eng, zhs in VERIFIED_DEEPSEEK_ZH_ALIASES.items():
        key = re.sub(r"\s+", " ", eng.strip().lower())
        if not key or not zhs:
            continue
        ds_keys.add(key)
        merged[key] = list(zhs)

    # Optional external candidates JSON (skipping known non-exact prodrug/mixture/biologic mismatches).
    if candidates_path and candidates_path.is_file():
        ds_raw = json.loads(candidates_path.read_text(encoding="utf-8"))
        for eng, zhs in ds_raw.items():
            key = re.sub(r"\s+", " ", eng.strip().lower())
            if not key or not zhs or key in {"dabigatran", "gentamicin", "semaglutide"}:
                continue
            ds_keys.add(key)
            vals = merged.setdefault(key, [])
            for z in zhs:
                zc = z.strip()
                if zc and zc not in vals:
                    vals.append(zc)

    for eng, zhs in CURATED_ZH_ALIASES.items():
        key = re.sub(r"\s+", " ", eng.strip().lower())
        if key not in merged:
            merged[key] = list(zhs)
        else:
            for z in zhs:
                if z not in merged[key]:
                    merged[key].append(z)
    return merged, ds_keys


def match_zh_aliases(pref_name, synonyms_raw, zh_map, ds_keys):
    """Strictly match official ChEMBL pref_name or exact standardized generic synonym."""
    matched_zh = []
    matched_ds_keys = set()
    matched_curated_keys = set()

    pref_key = re.sub(r"\s+", " ", (pref_name or "").strip().lower())
    candidates = [pref_key] if pref_key else []
    for curated_en in CURATED_GENERIC_EN_SYNONYMS.get(pref_key, ()):
        c_low = curated_en.strip().lower()
        if c_low and c_low not in candidates:
            candidates.append(c_low)
    for syn in synonyms_raw or []:
        syn_type = (syn.get("syn_type") or "").upper()
        if syn_type in STANDARDIZED_GENERIC_SYN_TYPES:
            name = re.sub(r"\s+", " ", (syn.get("molecule_synonym") or "").strip().lower())
            if name and name not in candidates:
                candidates.append(name)

    for cand in candidates:
        if cand in zh_map:
            if cand in ds_keys:
                matched_ds_keys.add(cand)
            else:
                matched_curated_keys.add(cand)
            for z in zh_map[cand]:
                if z not in matched_zh:
                    matched_zh.append(z)
    return matched_zh, matched_ds_keys, matched_curated_keys


def build(cache_path=None, candidates_path=DEFAULT_CANDIDATES, out_dir=OUT_DIR):
    status, raw_molecules = fetch_chembl(cache_path)
    chembl_version = status.get("chembl_db_version", "ChEMBL_37")
    chembl_release_date = status.get("chembl_release_date", "unknown")
    build_date = datetime.date.today().isoformat()

    zh_map, ds_keys = load_zh_mappings(candidates_path)

    # Index parent entries first; keep parent compounds over salts so we don't duplicate
    # e.g. Metformin + Metformin hydrochloride + Metformin embonate.
    by_id = {m.get("molecule_chembl_id"): m for m in raw_molecules if m.get("molecule_chembl_id")}
    parent_ids_present = set()
    for m in raw_molecules:
        cid = m.get("molecule_chembl_id")
        hier = m.get("molecule_hierarchy") or {}
        pid = hier.get("parent_chembl_id") or cid
        if cid == pid and m.get("pref_name") and (m.get("molecule_structures") or {}).get("canonical_smiles"):
            parent_ids_present.add(cid)

    # Collect extra ATC codes and hydrate synonyms from child entries onto their parent.
    child_atc_by_parent = {}
    hydrate_syns_by_parent = {}
    parent_base_names = set()
    for m in raw_molecules:
        cid = m.get("molecule_chembl_id")
        hier = m.get("molecule_hierarchy") or {}
        pid = hier.get("parent_chembl_id") or cid
        pref = (m.get("pref_name") or "").strip()
        if cid == pid and pref and not pref.upper().endswith(" ANHYDROUS"):
            parent_base_names.add(pref.upper())
        if pid != cid:
            if m.get("atc_classifications"):
                child_atc_by_parent.setdefault(pid, []).extend(m.get("atc_classifications") or [])
            # If the child is simply a hydrate of the parent (e.g. LISINOPRIL -> LISINOPRIL ANHYDROUS),
            # inherit its generic synonyms so searches for "Lisinopril" / "Cephalexin" / "Levofloxacin" match.
            csmi = ((m.get("molecule_structures") or {}).get("canonical_smiles") or "").strip()
            parts = [p for p in csmi.split(".") if p and p != "O"]
            if len(parts) == 1 and "." in csmi:
                hydrate_syns_by_parent.setdefault(pid, []).extend(m.get("molecule_synonyms") or [])
                if pref:
                    hydrate_syns_by_parent.setdefault(pid, []).append(
                        {"molecule_synonym": pref, "syn_type": "INN"}
                    )

    selected_raw = []
    skipped_salts = 0
    skipped_missing_meta = 0
    skipped_polymer_or_inorg = 0
    for m in raw_molecules:
        cid = m.get("molecule_chembl_id")
        pref = (m.get("pref_name") or "").strip()
        smi = ((m.get("molecule_structures") or {}).get("canonical_smiles") or "").strip()
        if not cid or not pref or not smi:
            skipped_missing_meta += 1
            continue
        if m.get("polymer_flag") == 1 or m.get("inorganic_flag") == 1:
            skipped_polymer_or_inorg += 1
            continue
        hier = m.get("molecule_hierarchy") or {}
        pid = hier.get("parent_chembl_id") or cid
        if pid != cid and pid in parent_ids_present:
            skipped_salts += 1
            continue
        # If it is a salt without its parent in max_phase=4, still skip disconnected multi-component salts
        # if a clean single-component parent exists or keep single-component only?
        # Keep genuine single-component marketed drugs (no '.' salt mixtures) to guarantee clean drug structures.
        if "." in smi:
            skipped_salts += 1
            continue
        selected_raw.append(m)

    print(
        f"ChEMBL raw={len(raw_molecules)}, candidate parents={len(selected_raw)}, "
        f"skipped_salts/mixtures={skipped_salts}, skipped_missing={skipped_missing_meta}, "
        f"skipped_poly/inorg={skipped_polymer_or_inorg}",
        flush=True,
    )

    entries = []
    seen_inchikey = set()
    seen_smiles = set()
    seen_pref = set()
    all_matched_ds_keys = set()
    all_matched_curated_keys = set()
    failed_2d = 0
    deduped = 0

    for idx, m in enumerate(selected_raw):
        cid = m["molecule_chembl_id"]
        pref_raw = m["pref_name"].strip()
        smi_raw = m["molecule_structures"]["canonical_smiles"].strip()
        extra_syns = list(m.get("molecule_synonyms") or [])
        if cid in hydrate_syns_by_parent:
            extra_syns.extend(hydrate_syns_by_parent[cid])
        # Normalize "X ANHYDROUS" parent names to "X" when no distinct non-anhydrous parent exists.
        display_pref_raw = pref_raw
        if pref_raw.upper().endswith(" ANHYDROUS"):
            base_raw = pref_raw[:-len(" ANHYDROUS")].strip()
            if base_raw and base_raw.upper() not in parent_base_names:
                display_pref_raw = base_raw
                extra_syns.append({"molecule_synonym": pref_raw, "syn_type": "OTHER"})
        pref_clean = format_drug_name(display_pref_raw)
        if not pref_clean or pref_clean.casefold() in seen_pref:
            deduped += 1
            continue

        built = layout_and_verify_2d(smi_raw)
        if built is None:
            failed_2d += 1
            continue
        formula, canon_smi, inchikey, atoms_spec, bonds_spec = built

        if canon_smi in seen_smiles or (inchikey and inchikey in seen_inchikey):
            deduped += 1
            continue
        seen_smiles.add(canon_smi)
        if inchikey:
            seen_inchikey.add(inchikey)
        seen_pref.add(pref_clean.casefold())

        atc_codes = list(m.get("atc_classifications") or [])
        if not atc_codes and cid in child_atc_by_parent:
            atc_codes = list(child_atc_by_parent[cid])
        category = pick_category(atc_codes)

        zh_list, ds_hits, cur_hits = match_zh_aliases(
            display_pref_raw, extra_syns, zh_map, ds_keys
        )
        all_matched_ds_keys.update(ds_hits)
        all_matched_curated_keys.update(cur_hits)

        syn_holder = {"molecule_synonyms": extra_syns}
        syns = clean_synonyms(syn_holder, pref_clean, max_count=8)
        title = zh_list[0] if zh_list else pref_clean

        # Priority score for ordering: curated Chinese drugs first, then ATC+oral+synonym richness
        syn_total = len(m.get("molecule_synonyms") or [])
        has_zh = 1 if zh_list else 0
        has_ds = 1 if ds_hits else 0
        has_atc = 1 if atc_codes else 0
        is_oral = 1 if m.get("oral") else 0
        withdrawn = 1 if m.get("withdrawn_flag") else 0
        priority = (
            -has_ds * 10000
            - has_zh * 5000
            + withdrawn * 1000
            - has_atc * 500
            - is_oral * 100
            - min(syn_total, 80)
        )

        entries.append(
            {
                "priority": priority,
                "chembl_id": cid,
                "title": title,
                "english": pref_clean,
                "zh_aliases": "|".join(zh_list),
                "synonyms_list": syns,
                "category": category,
                "formula": formula,
                "smiles": canon_smi,
                "atoms": atoms_spec,
                "bonds": bonds_spec,
                "has_stereo": ("@" in canon_smi or "/" in canon_smi or "\\" in canon_smi),
                "has_zh": bool(zh_list),
            }
        )
        if (idx + 1) % 300 == 0:
            print(f"Processed {idx + 1}/{len(selected_raw)} -> kept {len(entries)} (failed_2d={failed_2d}, deduped={deduped})", flush=True)

    # Global ambiguity gate: drop any exported English synonym that collides with
    # another drug's preferred name or appears on >1 distinct molecule.
    pref_owners = {e["english"].casefold(): e["chembl_id"] for e in entries}
    syn_owners = {}
    for e in entries:
        for s in e["synonyms_list"]:
            syn_owners.setdefault(s.casefold(), set()).add(e["chembl_id"])
    ambiguous_dropped = 0
    total_exported_syns = 0
    for e in entries:
        filtered_syns = []
        for s in e["synonyms_list"]:
            sk = s.casefold()
            if len(syn_owners.get(sk, ())) > 1:
                ambiguous_dropped += 1
                continue
            owner = pref_owners.get(sk)
            if owner and owner != e["chembl_id"]:
                ambiguous_dropped += 1
                continue
            filtered_syns.append(s)
        e["synonyms"] = "|".join(filtered_syns)
        total_exported_syns += len(filtered_syns)

    entries.sort(key=lambda e: (e["priority"], e["english"].casefold(), e["chembl_id"]))

    out_dir.mkdir(parents=True, exist_ok=True)
    tsv_path = out_dir / "drugs_chembl.tsv"
    header = [
        "# MoleculeStudio Offline Small-Molecule Drug Library",
        f"# Source: {chembl_version} (release {chembl_release_date}) https://www.ebi.ac.uk/chembl/",
        f"# Built: {build_date}",
        "# License: CC BY-SA 3.0 (https://chembl.github.io/chembl-licensing/)",
        "# Attribution: drug_library/ATTRIBUTION.md",
        "# Columns: chembl_id\ttitle\tenglish\tzh_aliases\tsynonyms\tcategory\tformula\tsmiles\tatoms\tbonds",
    ]
    rows = []
    for e in entries:
        fields = [
            e["chembl_id"],
            e["title"],
            e["english"],
            e["zh_aliases"],
            e["synonyms"],
            e["category"],
            e["formula"],
            e["smiles"],
            e["atoms"],
            e["bonds"],
        ]
        assert all("\t" not in f and "\n" not in f and "\r" not in f for f in fields)
        rows.append("\t".join(fields))

    tsv_content = "\n".join(header + rows) + "\n"
    tsv_path.write_text(tsv_content, encoding="utf-8", newline="\n")
    tsv_sha256 = hashlib.sha256(tsv_path.read_bytes()).hexdigest()

    unmatched_ds = sorted(ds_keys - all_matched_ds_keys)
    cat_counts = {}
    for e in entries:
        cat_counts[e["category"]] = cat_counts.get(e["category"], 0) + 1
    stereo_count = sum(1 for e in entries if e["has_stereo"])
    zh_count = sum(1 for e in entries if e["has_zh"])

    attribution = f"""# MoleculeStudio Offline Drug Molecule Data Asset — Source & License Attribution

This directory (`drug_library/`) is a **separate data asset** bundled with MoleculeStudio for offline drug structure lookup, preview, and 2D editing. MoleculeStudio application source code remains under the repository's project license; the chemical structure and name data in `drugs_chembl.tsv` are derived from ChEMBL and are distributed under **Creative Commons Attribution-ShareAlike 3.0 Unported (CC BY-SA 3.0)**.

## Upstream Data Source

- **Database**: ChEMBL ({chembl_version})
- **Provider**: European Molecular Biology Laboratory – European Bioinformatics Institute (EMBL-EBI)
- **Release Date**: {chembl_release_date}
- **API Endpoint**: `{CHEMBL_QUERY_URL}`
- **Status Endpoint**: `{CHEMBL_STATUS_URL}`
- **Data Build Date**: {build_date}
- **Upstream Licensing Page**: https://chembl.github.io/chembl-licensing/
- **License**: Creative Commons Attribution-ShareAlike 3.0 Unported (CC BY-SA 3.0) — https://creativecommons.org/licenses/by-sa/3.0/

## Derivative Processing Summary

The file `drugs_chembl.tsv` is derived from `{chembl_version}` approved small-molecule records (`max_phase=4`, `molecule_type=Small molecule`) with the following deterministic transformations (`studio/tools/build_drug_library.py`):

1. Filtered to nameable single-component parent small-molecule drugs (excluding polymers, inorganics, multi-component salt mixtures, and duplicate stereochemical InChIKey / canonical isomeric SMILES records).
2. Preserved upstream ChEMBL isomeric SMILES stereochemistry (`@`/`@@`, `/`/`\\`), computed normalized 2D coordinates with RDKit (CoordGen / rdDepictor), and retained only entries passing strict stereochemical CDXML round-trip verification.
3. Mapped WHO ATC first-level classification codes from ChEMBL into therapeutic categories and gated exported English synonyms strictly to standardized single-molecule generic nomenclature (`INN`, `ATC`, `USAN`, `BAN`, `USP`, `JAN`, `DCF`, `WHO`, `EMA`) plus curated exact generic equivalents (such as `Paracetamol` and `Acetylsalicylic acid`), excluding trade names, combination-product names, impurity phrases, and globally ambiguous synonyms.
4. Added a repo-reproducible curated Simplified Chinese generic-name alias layer matched strictly against official ChEMBL preferred names and standardized generic synonyms (no guesses from molecular formulas, and prodrug names such as `达比加群酯` are kept distinct from active-metabolite names).

## Dataset Statistics

- **Distinct verified small-molecule drugs**: {len(entries)}
- **Drugs with explicit stereochemistry preserved**: {stereo_count}
- **Drugs with curated Simplified Chinese generic-name aliases**: {zh_count}
- **Verified standardized generic English synonyms exported**: {total_exported_syns} (ambiguous dropped: {ambiguous_dropped})
- **Verified DeepSeek V4.1 Flash Fast generic-name aliases matched**: {len(all_matched_ds_keys)} / {len(ds_keys)} (built-in curated subset of 92 original candidates)
- **File**: `drugs_chembl.tsv` ({tsv_path.stat().st_size:,} bytes, SHA-256 `{tsv_sha256}`)

## ShareAlike Notice

Any redistribution or adaptation of `drugs_chembl.tsv` must preserve this attribution notice and distribute derivatives of this data asset under CC BY-SA 3.0 (or a compatible ShareAlike license per CC BY-SA 3.0 terms).
"""
    (out_dir / "ATTRIBUTION.md").write_text(attribution, encoding="utf-8", newline="\n")

    license_notice = """Creative Commons Attribution-ShareAlike 3.0 Unported (CC BY-SA 3.0)
==================================================================

Applies exclusively to the ChEMBL-derived drug structure data asset in
`drug_library/drugs_chembl.tsv`.

Upstream source:
  ChEMBL database (EMBL-EBI), https://www.ebi.ac.uk/chembl/
  Licensing policy: https://chembl.github.io/chembl-licensing/

Full legal code:
  https://creativecommons.org/licenses/by-sa/3.0/legalcode

Summary of terms:
  - Attribution: You must give appropriate credit to ChEMBL (EMBL-EBI),
    provide a link to the license, and indicate if changes were made.
  - ShareAlike: If you remix, transform, or build upon the material,
    you must distribute your contributions under the same license as
    the original (CC BY-SA 3.0).
  - No additional restrictions: You may not apply legal terms or
    technological measures that legally restrict others from doing
    anything the license permits.
"""
    (out_dir / "LICENSE-CC-BY-SA-3.0.txt").write_text(license_notice, encoding="utf-8", newline="\n")

    manifest = {
        "schema_version": 1,
        "source": chembl_version,
        "source_release_date": chembl_release_date,
        "source_url": CHEMBL_QUERY_URL,
        "license": "CC-BY-SA-3.0",
        "license_url": "https://chembl.github.io/chembl-licensing/",
        "built_date": build_date,
        "raw_chembl_records": len(raw_molecules),
        "drug_count": len(entries),
        "stereo_drug_count": stereo_count,
        "zh_alias_drug_count": zh_count,
        "generic_en_synonym_count": total_exported_syns,
        "ambiguous_en_synonyms_dropped": ambiguous_dropped,
        "deepseek_candidates_total": len(ds_keys),
        "deepseek_candidates_matched": len(all_matched_ds_keys),
        "deepseek_candidates_unmatched": unmatched_ds,
        "failed_2d_or_stereo_count": failed_2d,
        "deduped_count": deduped,
        "categories": cat_counts,
        "tsv_bytes": tsv_path.stat().st_size,
        "tsv_sha256": tsv_sha256,
    }
    (out_dir / "manifest.json").write_text(
        json.dumps(manifest, ensure_ascii=False, indent=2) + "\n",
        encoding="utf-8",
        newline="\n",
    )
    print(json.dumps(manifest, ensure_ascii=False, indent=2))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cache", type=Path, default=None, help="Optional scratch cache path for raw ChEMBL JSON")
    parser.add_argument("--candidates", type=Path, default=DEFAULT_CANDIDATES, help="DeepSeek Chinese alias candidates JSON")
    parser.add_argument("--out", type=Path, default=OUT_DIR, help="Output drug_library directory")
    args = parser.parse_args()
    build(cache_path=args.cache, candidates_path=args.candidates, out_dir=args.out)
