"""Shared AI & MCP tools for MoleculeStudio's local database and offline naming.

Both the built-in AI assistant (studio/ai_assistant.py) and the external MCP
server / CLI (skills/moleculestudio-draw/scripts/moleculestudio_mcp.py & draw.py)
import schemas and handlers from this single module so their capabilities never
drift out of sync.
"""
from __future__ import annotations

from contextlib import closing
import os
from pathlib import Path
import re
import sys
from typing import Any, Dict, List, Optional


DATABASE_DIRECT_TOOL_NAMES = (
    'lookup_cas_offline',
    'translate_chemical_name',
    'db_manage_libraries',
    'db_search_reagents',
    'db_save_reagent',
    'db_import_export',
    'db_search_reactions',
    'db_save_reaction',
    'db_find_linked',
    'db_attachments',
)

DATABASE_CANVAS_TOOL_NAMES = (
    'db_draw_reagent',
    'db_draw_reaction',
)

DATABASE_TOOL_NAMES = frozenset(DATABASE_DIRECT_TOOL_NAMES + DATABASE_CANVAS_TOOL_NAMES)

DATABASE_GUIDE = """【本地数据库与离线命名工具】
1. 离线查 CAS 与中英文命名：lookup_cas_offline 100% 本地离线查询 CAS 号（本库历史→常用词典→114.8 万离线 CAS 库→RDKit/OPSIN→本地中文化学名），无需联网；translate_chemical_name 可离线完成 SMILES→中英文 IUPAC 命名、英文 IUPAC→中文名、英文 IUPAC→SMILES（OPSIN）。
2. 试剂库与反应库：先用 db_manage_libraries(action="list") 查看已注册的试剂库/反应库及当前激活库；db_search_reagents 与 db_search_reactions 支持关键词、多字段筛选以及基于 SMILES 的结构/子结构检索（精确匹配置顶）；db_save_reagent / db_save_reaction 支持新增、按 uuid 局部更新（未传字段自动保留原值）和软删除，入库仅填 CAS 时自动离线补全中英文名、SMILES、分子式、分子量与 128 位 RFID EPC；db_find_linked 支持试剂↔反应双向关联查询。
3. 数据库画布联动：db_draw_reagent 与 db_draw_reaction 可直接从本地试剂库/反应库调取结构或反应式绘制到当前可编辑画布（支持一次撤销）。
4. 附件与导入导出：db_attachments 可解析本地 Bruker/mnova/JCAMP 核磁元数据或将附件归档到指定试剂/反应记录；db_import_export 支持试剂表 Excel/CSV/SDF 导入、试剂/反应 Excel 导出、空白模板导出及 UHF/RFID 盘点。
5. 仅执行数据库查询、入库、修改或离线命名而无需修改画布时，直接返回清晰结果即可，不必强行绘图。
"""


def _cfg_path() -> Optional[Path]:
    override = (os.environ.get('MOLECULE_STUDIO_DB_CONFIG') or '').strip()
    return Path(override) if override else None


def _load_db_module(base_dir: Optional[Path] = None):
    if base_dir is not None:
        s = str(Path(base_dir).resolve())
        if s not in sys.path:
            sys.path.insert(0, s)
    import database_service as dbs
    return dbs


def _load_iupac_zh(base_dir: Optional[Path] = None):
    if base_dir is not None:
        s = str(Path(base_dir).resolve())
        if s not in sys.path:
            sys.path.insert(0, s)
    import iupac_zh
    return iupac_zh


def _load_chemistry_open(base_dir: Optional[Path] = None):
    if base_dir is not None:
        s = str(Path(base_dir).resolve())
        if s not in sys.path:
            sys.path.insert(0, s)
    import chemistry_open
    return chemistry_open


def _resolve_lib_id(dbs, reg: Dict[str, Any], lib_id: str, kind: str) -> str:
    lid = (lib_id or '').strip()
    if lid:
        return lid
    active_key = 'active_reagent_lib_id' if kind == 'reagent' else 'active_reaction_lib_id'
    lid = (reg.get(active_key) or '').strip()
    if lid:
        return lid
    for item in reg.get('libraries') or []:
        if item.get('kind') == kind and item.get('id'):
            return str(item['id'])
    label = '试剂库' if kind == 'reagent' else '反应库'
    raise ValueError(f'当前没有可用的本地{label}，请先调用 db_manage_libraries(action="create", kind="{kind}", name="...") 创建，或在数据库界面初始化。')


def _slim_reagent(item: Dict[str, Any]) -> Dict[str, Any]:
    out = dict(item)
    out.pop('fp_blob', None)
    return out


def _slim_reaction(item: Dict[str, Any], include_cdxml: bool = False) -> Dict[str, Any]:
    out = dict(item)
    out.pop('preview_png', None)
    if not include_cdxml:
        raw = out.pop('raw_cdxml', '')
        out['has_cdxml'] = bool(raw)
    return out


def database_tools(tool, STR, NUM, POS, STYLE):
    """Return OpenAI/MCP tool definitions for all database and offline-naming tools."""
    return [
        tool(
            'lookup_cas_offline',
            '100% 本地离线查询 CAS 号，依次检索本库历史、常用试剂词典、114.8 万离线 CAS 库及本地 OPSIN/RDKit，返回中英文名称、SMILES、分子式、分子量与 InChIKey。无需联网。',
            {
                'cas': {'type': 'string', 'description': 'CAS 登记号，如 98-59-9 或 67-68-5'},
                'lib_id': {'type': 'string', 'description': '可选，优先参考的本地试剂库 ID；省略使用当前激活试剂库'},
            },
            ['cas'],
        ),
        tool(
            'translate_chemical_name',
            '100% 本地离线化学命名与互译：传入 smiles 生成英文 IUPAC 名、中文化学名、分子式与分子量；传入 name_en 离线翻译为中文化学名并可选用本地 OPSIN 解析 SMILES。',
            {
                'smiles': {'type': 'string', 'description': '可选，待命名的 SMILES 字符串'},
                'name_en': {'type': 'string', 'description': '可选，待翻译或解析的英文 IUPAC/常用名'},
                'resolve_smiles': {'type': 'boolean', 'description': '仅传入 name_en 时是否同时用本地 OPSIN 解析 SMILES，默认 true'},
            },
            [],
        ),
        tool(
            'db_manage_libraries',
            '管理本地试剂库与反应库：list 列出全部库、当前激活库、回收站及离线 CAS 库状态；create 新建本地库；set_active 切换激活库；restore 从 30 天回收站恢复库。',
            {
                'action': {'type': 'string', 'enum': ['list', 'create', 'set_active', 'restore']},
                'name': {'type': 'string', 'description': 'action=create 时的库名称'},
                'kind': {'type': 'string', 'enum': ['reagent', 'reaction'], 'description': 'action=create 时的库类型，默认 reagent'},
                'lib_id': {'type': 'string', 'description': 'action=set_active/restore 时的库 ID'},
                'storage_dir': {'type': 'string', 'description': '可选，action=create 时的存放目录绝对路径'},
                'lab_code': {'type': 'string', 'description': '可选，4 位十六进制库编号，如 0501'},
            },
            ['action'],
        ),
        tool(
            'db_search_reagents',
            '检索本地试剂库库存。支持关键词（名称/CAS/瓶号/EPC）、多字段筛选（位置/状态/品牌/规格/纯度/供应商/类别）及基于 SMILES 的结构/子结构/精确匹配（100% 匹配自动置顶）。',
            {
                'lib_id': {'type': 'string', 'description': '可选，试剂库 ID；省略使用当前激活试剂库'},
                'text': {'type': 'string', 'description': '关键词，匹配中英文名、CAS、短码、EPC、货号、备注等'},
                'query_smiles': {'type': 'string', 'description': '可选，用于子结构或精确结构检索的 SMILES'},
                'exact_match': {'type': 'boolean', 'description': '搭配 query_smiles 使用，true 表示精确匹配，默认 false（子结构）'},
                'location': {'type': 'string', 'description': '存放位置模糊筛选，如 A柜'},
                'status': {'type': 'string', 'description': '状态筛选，如 在库、已用完、借出'},
                'brand': {'type': 'string', 'description': '品牌精确筛选'},
                'spec': {'type': 'string', 'description': '规格精确筛选'},
                'purity': {'type': 'string', 'description': '纯度精确筛选'},
                'supplier': {'type': 'string', 'description': '供应商精确筛选'},
                'category': {'type': 'string', 'description': '分类精确筛选'},
                'group_by_molecule': {'type': 'boolean', 'description': '是否按分子合并同结构多瓶记录，默认 false'},
                'sort_by': {'type': 'string', 'enum': ['created_date_desc', 'created_date_asc', 'updated_at_desc', 'name_asc', 'location_asc'], 'description': '排序方式，默认 created_date_desc（入库时间倒序）'},
                'limit': {'type': 'integer', 'minimum': 1, 'maximum': 200, 'description': '最多返回条数，默认 30'},
            },
            [],
        ),
        tool(
            'db_save_reagent',
            '向本地试剂库新增、更新或软删除试剂记录。新增时若仅填 CAS 会自动离线补全中英文名、SMILES、分子式与 128 位 RFID EPC；传入 uuid 更新时仅修改提供的字段，其余字段自动保留。',
            {
                'action': {'type': 'string', 'enum': ['upsert', 'delete'], 'description': '默认 upsert；delete 按 uuid 软删除'},
                'lib_id': {'type': 'string', 'description': '可选，试剂库 ID；省略使用当前激活试剂库'},
                'uuid': {'type': 'string', 'description': '更新或删除时必填；新增时省略'},
                'cas': STR,
                'name_zh': STR,
                'name_en': STR,
                'smiles': STR,
                'location': {'type': 'string', 'description': '存放位置，如 A柜/2层/左'},
                'spec': {'type': 'string', 'description': '规格，如 100g、500mL'},
                'quantity': {'type': 'string', 'description': '数量，如 1'},
                'brand': STR,
                'supplier': STR,
                'purity': STR,
                'category': STR,
                'status': {'type': 'string', 'description': '如 在库、已用完、借出'},
                'product_code': STR,
                'batch_no': STR,
                'price': STR,
                'barcode': STR,
                'expiry_date': STR,
                'created_date': {'type': 'string', 'description': '入库日期 YYYY-MM-DD'},
                'creator': STR,
                'notes': STR,
                'actor': {'type': 'string', 'description': '记录人名称'},
            },
            [],
        ),
        tool(
            'db_search_reactions',
            '检索本地反应库。支持关键词、课题标签、参与角色（反应物/试剂/产物）、基于 SMILES 的结构/子结构匹配及产率范围筛选。',
            {
                'lib_id': {'type': 'string', 'description': '可选，反应库 ID；省略使用当前激活反应库'},
                'text': {'type': 'string', 'description': '关键词，匹配标题、课题、条件、溶剂、催化剂、备注等'},
                'project_tag': {'type': 'string', 'description': '课题/项目标签筛选'},
                'role': {'type': 'string', 'enum': ['any', 'reactant', 'reagent', 'product'], 'description': '搭配 query_smiles 限定检索角色，默认 any'},
                'query_smiles': {'type': 'string', 'description': '可选，用于子结构检索的 SMILES'},
                'min_yield': {'type': 'number', 'minimum': 0, 'maximum': 100},
                'max_yield': {'type': 'number', 'minimum': 0, 'maximum': 100},
                'sort_by': {'type': 'string', 'enum': ['created_date_desc', 'created_date_asc', 'yield_desc', 'yield_asc', 'updated_at_desc'], 'description': '排序方式，默认 created_date_desc'},
                'limit': {'type': 'integer', 'minimum': 1, 'maximum': 100, 'description': '最多返回条数，默认 20'},
            },
            [],
        ),
        tool(
            'db_save_reaction',
            '向本地反应库新增、更新或软删除反应记录。支持反应 SMILES（A.B>reagent>C）或 CDXML，传入 uuid 更新时自动保留未修改字段与原有画布 CDXML。',
            {
                'action': {'type': 'string', 'enum': ['upsert', 'delete'], 'description': '默认 upsert；delete 按 uuid 软删除'},
                'lib_id': {'type': 'string', 'description': '可选，反应库 ID；省略使用当前激活反应库'},
                'uuid': {'type': 'string', 'description': '更新或删除时必填；新增时省略'},
                'title': STR,
                'project_tag': STR,
                'rxn_smiles': {'type': 'string', 'description': '反应 SMILES，格式如 reactants>reagents>products'},
                'conditions_text': STR,
                'catalyst': STR,
                'solvent': STR,
                'wavelength': STR,
                'temperature': STR,
                'time_text': STR,
                'atmosphere': STR,
                'yield_pct': {'type': 'number', 'minimum': 0, 'maximum': 100},
                'reactant_amount': STR,
                'product_amount': STR,
                'purification': STR,
                'notes': STR,
                'author': STR,
                'created_date': {'type': 'string', 'description': '实验日期 YYYY-MM-DD'},
                'raw_cdxml': {'type': 'string', 'description': '可选，原始 CDXML 文本'},
                'actor': STR,
            },
            [],
        ),
        tool(
            'db_find_linked',
            '试剂库与反应库双向关联查询：reagent_to_reactions 查某试剂（按 smiles/inchikey/cas）参与或生成的所有反应；reaction_to_reagents 查某反应（按 rxn_smiles）在库存中已有的匹配试剂及位置。',
            {
                'mode': {'type': 'string', 'enum': ['reagent_to_reactions', 'reaction_to_reagents']},
                'smiles': {'type': 'string', 'description': 'mode=reagent_to_reactions 时的分子 SMILES'},
                'inchikey': {'type': 'string', 'description': 'mode=reagent_to_reactions 时的 InChIKey'},
                'cas': {'type': 'string', 'description': '可选，mode=reagent_to_reactions 时若未给 SMILES 可按 CAS 自动解析'},
                'rxn_smiles': {'type': 'string', 'description': 'mode=reaction_to_reagents 时的反应 SMILES'},
                'reagent_lib_id': {'type': 'string', 'description': '可选，指定试剂库 ID'},
                'reaction_lib_id': {'type': 'string', 'description': '可选，指定反应库 ID'},
            },
            ['mode'],
        ),
        tool(
            'db_attachments',
            '解析或归档核磁（Bruker 目录 / .mnova / JCAMP-DX / .jdf 等）及其他表征附件。inspect 只读取核磁核素、频率、溶剂与脉冲序列等元数据；attach_reagent / attach_reaction 将文件关联到指定记录并自动分流归档。',
            {
                'action': {'type': 'string', 'enum': ['inspect', 'attach_reagent', 'attach_reaction']},
                'path': {'type': 'string', 'description': '本地文件或 Bruker 文件夹绝对路径'},
                'record_id': {'type': 'integer', 'minimum': 1, 'description': 'action=attach_* 时的数字记录 id'},
                'lib_id': {'type': 'string', 'description': '可选，库 ID；省略使用对应类型的当前激活库'},
                'copy': {'type': 'boolean', 'description': '归档时是否复制到库附件目录，默认 true'},
            },
            ['action', 'path'],
        ),
        tool(
            'db_import_export',
            '数据库批量导入、导出与 RFID 盘点：import_reagents 导入 Excel/CSV/SDF 试剂表；export_reagents / export_reactions 导出为 .xlsx；export_template 导出空白导入模板；uhf_audit 核对 RFID EPC 盘点清单。',
            {
                'action': {'type': 'string', 'enum': ['import_reagents', 'export_reagents', 'export_reactions', 'export_template', 'uhf_audit']},
                'lib_id': {'type': 'string', 'description': '可选，库 ID；省略使用对应类型的当前激活库'},
                'file_path': {'type': 'string', 'description': 'action=import_reagents 时的绝对路径（.xlsx/.xls/.csv/.sdf）'},
                'out_path': {'type': 'string', 'description': 'action=export_* 时的导出 .xlsx 绝对路径'},
                'template': {'type': 'string', 'enum': ['xmol', 'reagents', 'reactions'], 'description': 'action=export_template 时的模板类型，默认 xmol'},
                'dedupe': {'type': 'boolean', 'description': '导入时是否按 EPC/瓶号去重，默认 true'},
                'status': {'type': 'string', 'description': 'export_reagents 时的状态过滤'},
                'project_tag': {'type': 'string', 'description': 'export_reactions 时的课题过滤'},
                'epcs': {'type': 'array', 'items': STR, 'description': 'action=uhf_audit 时扫描到的 EPC 十六进制列表'},
                'target_location': {'type': 'string', 'description': 'action=uhf_audit 时的盘点目标位置'},
                'actor': STR,
            },
            ['action'],
        ),
        tool(
            'db_draw_reagent',
            '从本地试剂库检索并直接将指定试剂的二维结构绘制到可编辑画布，可附带名称/CAS/位置标注。按 uuid、short_code、cas 或 query 定位。',
            {
                'lib_id': {'type': 'string', 'description': '可选，试剂库 ID；省略使用当前激活试剂库'},
                'uuid': {'type': 'string', 'description': '精确指定试剂 uuid'},
                'short_code': {'type': 'string', 'description': '精确指定瓶号短码'},
                'cas': {'type': 'string', 'description': '按 CAS 号定位试剂'},
                'query': {'type': 'string', 'description': '按名称或关键词定位首个匹配试剂'},
                'include_label': {'type': 'boolean', 'description': '是否在结构下方自动添加名称/CAS/位置标签，默认 true'},
                **POS,
                **STYLE,
            },
            [],
        ),
        tool(
            'db_draw_reaction',
            '从本地反应库读取指定反应并直接绘制为可编辑反应式（含反应物、箭头、产物、条件与产率）。按 uuid、id 或 query 定位。',
            {
                'lib_id': {'type': 'string', 'description': '可选，反应库 ID；省略使用当前激活反应库'},
                'uuid': {'type': 'string', 'description': '精确指定反应 uuid'},
                'id': {'type': 'integer', 'minimum': 1, 'description': '精确指定反应数字 id'},
                'query': {'type': 'string', 'description': '按标题或关键词定位首个匹配反应'},
                **POS,
                **STYLE,
            },
            [],
        ),
    ]


def _translate_chemical_name(args: Dict[str, Any], base_dir: Optional[Path] = None) -> Dict[str, Any]:
    smiles_in = (args.get('smiles') or '').strip()
    name_in = (args.get('name_en') or '').strip()
    if not smiles_in and not name_in:
        raise ValueError('请至少提供 smiles 或 name_en 之一')
    iupac_zh = _load_iupac_zh(base_dir)
    result: Dict[str, Any] = {}

    if smiles_in:
        chem = _load_chemistry_open(base_dir)
        dbs = _load_db_module(base_dir)
        mol = chem.Chem.MolFromSmiles(smiles_in)
        if mol is None:
            raise ValueError('无法解析 SMILES：' + smiles_in[:120])
        canon = chem.Chem.MolToSmiles(mol, isomericSmiles=True)
        cdxml = chem.to_cdxml(mol)
        name_en = ''
        name_zh = ''
        try:
            name_en = (chem.run(cdxml, 'text/xml', 'chemical/x-name', 'convert') or '').strip()
        except Exception:
            name_en = dbs._fast_local_en_name(mol)
        try:
            name_zh = (chem.run(cdxml, 'text/xml', 'chemical/x-name-zh', 'convert') or '').strip()
        except Exception:
            name_zh = iupac_zh.iupac_en_to_zh(name_en) if name_en else ''
        feats = dbs.mol_features(mol)
        result.update({
            'smiles': canon,
            'name_en': name_en,
            'name_zh': name_zh,
            'formula': feats.get('formula', ''),
            'mw': feats.get('mw'),
            'inchikey': feats.get('inchikey', ''),
            'offline': True,
        })
        return result

    name_zh = iupac_zh.iupac_en_to_zh(name_in)
    result.update({'name_en': name_in, 'name_zh': name_zh, 'offline': True})
    if args.get('resolve_smiles', True):
        try:
            chem = _load_chemistry_open(base_dir)
            dbs = _load_db_module(base_dir)
            mol = chem.name_molecule(name_in)
            feats = dbs.mol_features(mol)
            result.update({
                'smiles': feats.get('smiles', ''),
                'formula': feats.get('formula', ''),
                'mw': feats.get('mw'),
                'inchikey': feats.get('inchikey', ''),
                'opsin_resolved': True,
            })
        except Exception as exc:
            result['opsin_resolved'] = False
            result['opsin_note'] = str(exc)[:200]
    return result


def call_standalone_tool(name: str, args: Dict[str, Any], base_dir: Optional[Path] = None) -> Dict[str, Any]:
    """Execute any non-canvas database or offline-naming tool directly."""
    if not isinstance(args, dict):
        raise ValueError('工具参数必须是对象')
    if name == 'translate_chemical_name':
        return _translate_chemical_name(args, base_dir)

    dbs = _load_db_module(base_dir)
    cfg = _cfg_path()

    if name == 'lookup_cas_offline':
        cas = (args.get('cas') or '').strip()
        if not cas:
            raise ValueError('请提供 CAS 号')
        res = dbs.handle_request({'op': 'lookup_cas', 'cas': cas, 'lib_id': args.get('lib_id', '')}, cfg)
        res.pop('ok', None)
        return res

    if name == 'db_manage_libraries':
        action = args.get('action')
        if action == 'list':
            reg_res = dbs.handle_request({'op': 'get_registry'}, cfg)
            ping_res = dbs.handle_request({'op': 'ping'}, cfg)
            reg = reg_res.get('registry') or {}
            return {
                'libraries': reg.get('libraries') or [],
                'active_reagent_lib_id': reg.get('active_reagent_lib_id') or '',
                'active_reaction_lib_id': reg.get('active_reaction_lib_id') or '',
                'default_storage_dir': reg.get('default_storage_dir') or '',
                'nmr_library_dir': reg.get('nmr_library_dir') or '',
                'attachments_dir': reg.get('attachments_dir') or '',
                'trashed_libraries': reg.get('trashed_libraries') or [],
                'hosts': reg_res.get('hosts') or {},
                'lan_ip': reg_res.get('lan_ip') or '',
                'rdkit': bool(ping_res.get('rdkit')),
                'cas_db_available': bool(ping_res.get('cas_db')),
            }
        if action == 'create':
            lib_name = (args.get('name') or '').strip()
            if not lib_name:
                raise ValueError('action=create 需要提供库名 name')
            req = {
                'op': 'create_library',
                'name': lib_name,
                'kind': args.get('kind', 'reagent'),
            }
            if args.get('storage_dir'):
                req['storage_dir'] = args['storage_dir']
            if args.get('lab_code'):
                req['lab_code'] = args['lab_code']
            res = dbs.handle_request(req, cfg)
            return {'created': True, 'library': res.get('library')}
        if action == 'set_active':
            lid = (args.get('lib_id') or '').strip()
            if not lid:
                raise ValueError('action=set_active 需要提供 lib_id')
            res = dbs.handle_request({'op': 'set_active_library', 'lib_id': lid}, cfg)
            reg = res.get('registry') or {}
            return {
                'updated': True,
                'active_reagent_lib_id': reg.get('active_reagent_lib_id') or '',
                'active_reaction_lib_id': reg.get('active_reaction_lib_id') or '',
            }
        if action == 'restore':
            lid = (args.get('lib_id') or '').strip()
            if not lid:
                raise ValueError('action=restore 需要提供 lib_id')
            res = dbs.handle_request({'op': 'restore_library', 'lib_id': lid}, cfg)
            return {'restored': True, 'library': res.get('library')}
        raise ValueError('不支持的库管理动作：' + str(action))

    reg = dbs.load_registry(cfg)

    if name == 'db_search_reagents':
        lib_id = _resolve_lib_id(dbs, reg, args.get('lib_id', ''), 'reagent')
        req = {
            'op': 'search_reagents',
            'lib_id': lib_id,
            'text': args.get('text', ''),
            'location': args.get('location', ''),
            'status': args.get('status', ''),
            'brand': args.get('brand', ''),
            'spec': args.get('spec', ''),
            'purity': args.get('purity', ''),
            'supplier': args.get('supplier', ''),
            'category': args.get('category', ''),
            'sort_by': args.get('sort_by', 'created_date_desc'),
            'query_smiles': args.get('query_smiles', ''),
            'exact_match': bool(args.get('exact_match', False)),
            'group_by_molecule': bool(args.get('group_by_molecule', False)),
            'limit': int(args.get('limit', 30)),
        }
        res = dbs.handle_request(req, cfg)
        items = [_slim_reagent(x) for x in (res.get('items') or [])]
        return {
            'lib_id': lib_id,
            'count': len(items),
            'matched_total': res.get('matched_total', len(items)),
            'total': res.get('total', len(items)),
            'items': items,
            'facets': {k: res[k] for k in ('locations', 'brands', 'specs', 'purities', 'suppliers', 'categories') if k in res},
        }

    if name == 'db_save_reagent':
        lib_id = _resolve_lib_id(dbs, reg, args.get('lib_id', ''), 'reagent')
        action = args.get('action', 'upsert')
        actor = (args.get('actor') or 'AI').strip()
        if action == 'delete':
            uid = (args.get('uuid') or '').strip()
            if not uid:
                raise ValueError('删除试剂需要提供 uuid')
            res = dbs.handle_request({'op': 'delete_reagent', 'lib_id': lib_id, 'uuid': uid, 'actor': actor}, cfg)
            return {'lib_id': lib_id, 'deleted': True, 'uuid': uid, **{k: v for k, v in res.items() if k != 'ok'}}
        reagent_fields = (
            'uuid', 'product_code', 'cas', 'name_en', 'name_zh', 'category', 'brand', 'supplier',
            'purity', 'spec', 'quantity', 'batch_no', 'location', 'price', 'barcode',
            'expiry_date', 'created_date', 'creator', 'notes', 'status', 'smiles',
        )
        data: Dict[str, Any] = {}
        uid = (args.get('uuid') or '').strip()
        if uid:
            lib = dbs._find_lib(reg, lib_id)
            with closing(dbs.open_db(Path(lib['db_path']), lib['id'])) as con:
                row = con.execute('SELECT * FROM reagents WHERE uuid = ?', (uid,)).fetchone()
                if row is not None:
                    data = dbs._row_to_reagent_dict(row)
        for key in reagent_fields:
            if key in args and args[key] is not None:
                data[key] = args[key]
        # Auto-enrich offline names/SMILES when creating with CAS only
        cas = (data.get('cas') or '').strip()
        if cas and not (data.get('name_zh') and data.get('name_en') and data.get('smiles')):
            try:
                lib = dbs._find_lib(reg, lib_id)
                looked = dbs.lookup_cas_names_and_structure(cas, db_path=Path(lib['db_path']))
                if not data.get('name_zh') and looked.get('name_zh'):
                    data['name_zh'] = looked['name_zh']
                if not data.get('name_en') and looked.get('name_en'):
                    data['name_en'] = looked['name_en']
                if not data.get('smiles') and looked.get('smiles'):
                    data['smiles'] = looked['smiles']
            except Exception:
                pass
        if not any(str(data.get(k) or '').strip() for k in ('cas', 'name_zh', 'name_en', 'smiles')):
            raise ValueError('新增或更新试剂至少需要提供 cas、name_zh、name_en 或 smiles 之一')
        res = dbs.handle_request({'op': 'upsert_reagent', 'lib_id': lib_id, 'data': data, 'actor': actor}, cfg)
        item = _slim_reagent(res.get('item') or {}) if res.get('item') else {}
        return {'lib_id': lib_id, 'saved': True, 'item': item}

    if name == 'db_search_reactions':
        lib_id = _resolve_lib_id(dbs, reg, args.get('lib_id', ''), 'reaction')
        req = {
            'op': 'search_reactions',
            'lib_id': lib_id,
            'text': args.get('text', ''),
            'project_tag': args.get('project_tag', ''),
            'role': args.get('role', 'any'),
            'query_smiles': args.get('query_smiles', ''),
            'min_yield': args.get('min_yield'),
            'max_yield': args.get('max_yield'),
            'sort_by': args.get('sort_by', 'created_date_desc'),
            'limit': int(args.get('limit', 20)),
        }
        res = dbs.handle_request(req, cfg)
        items = [_slim_reaction(x) for x in (res.get('items') or [])]
        return {
            'lib_id': lib_id,
            'count': len(items),
            'total': res.get('total', len(items)),
            'items': items,
            'project_tags': res.get('project_tags') or [],
        }

    if name == 'db_save_reaction':
        lib_id = _resolve_lib_id(dbs, reg, args.get('lib_id', ''), 'reaction')
        action = args.get('action', 'upsert')
        actor = (args.get('actor') or 'AI').strip()
        if action == 'delete':
            uid = (args.get('uuid') or '').strip()
            if not uid:
                raise ValueError('删除反应记录需要提供 uuid')
            dbs.handle_request({'op': 'delete_reaction', 'lib_id': lib_id, 'uuid': uid, 'actor': actor}, cfg)
            return {'lib_id': lib_id, 'deleted': True, 'uuid': uid}
        reaction_fields = (
            'uuid', 'title', 'project_tag', 'rxn_smiles', 'conditions_text', 'catalyst',
            'solvent', 'wavelength', 'temperature', 'time_text', 'atmosphere', 'yield_pct',
            'reactant_amount', 'product_amount', 'purification', 'notes', 'author',
            'created_date', 'raw_cdxml',
        )
        data = {}
        uid = (args.get('uuid') or '').strip()
        if uid:
            lib = dbs._find_lib(reg, lib_id)
            with closing(dbs.open_db(Path(lib['db_path']), lib['id'])) as con:
                row = con.execute('SELECT * FROM reactions WHERE uuid = ?', (uid,)).fetchone()
                if row is not None:
                    data = {k: row[k] for k in row.keys() if k not in ('preview_png',)}
                    data['keep_existing_cdxml'] = True
        for key in reaction_fields:
            if key in args and args[key] is not None:
                data[key] = args[key]
        if not any(str(data.get(k) or '').strip() for k in ('title', 'rxn_smiles', 'raw_cdxml')):
            raise ValueError('新增或更新反应记录至少需要提供 title、rxn_smiles 或 raw_cdxml 之一')
        res = dbs.handle_request({'op': 'upsert_reaction', 'lib_id': lib_id, 'data': data, 'actor': actor}, cfg)
        item = _slim_reaction(res.get('item') or {}) if res.get('item') else {}
        return {'lib_id': lib_id, 'saved': True, 'item': item}

    if name == 'db_find_linked':
        mode = args.get('mode')
        if mode == 'reagent_to_reactions':
            smiles = (args.get('smiles') or '').strip()
            inchikey = (args.get('inchikey') or '').strip()
            cas = (args.get('cas') or '').strip()
            if not smiles and not inchikey and cas:
                looked = dbs.lookup_cas_names_and_structure(cas)
                smiles = (looked.get('smiles') or '').strip()
                inchikey = (looked.get('inchikey') or '').strip()
            if not smiles and not inchikey:
                raise ValueError('reagent_to_reactions 需要提供 smiles、inchikey 或可解析的 cas')
            res = dbs.handle_request({
                'op': 'reagent_linked_reactions',
                'smiles': smiles,
                'inchikey': inchikey,
                'reaction_lib_id': args.get('reaction_lib_id', ''),
            }, cfg)
            items = [_slim_reaction(x) for x in (res.get('items') or [])]
            return {'mode': mode, 'count': len(items), 'items': items}
        if mode == 'reaction_to_reagents':
            rxn_smiles = (args.get('rxn_smiles') or '').strip()
            if not rxn_smiles:
                raise ValueError('reaction_to_reagents 需要提供 rxn_smiles')
            res = dbs.handle_request({
                'op': 'reaction_linked_reagents',
                'rxn_smiles': rxn_smiles,
                'reagent_lib_id': args.get('reagent_lib_id', ''),
            }, cfg)
            items = [_slim_reagent(x) for x in (res.get('items') or [])]
            return {'mode': mode, 'count': len(items), 'items': items}
        raise ValueError('不支持的关联查询模式：' + str(mode))

    if name == 'db_attachments':
        action = args.get('action')
        path_str = (args.get('path') or '').strip()
        if not path_str:
            raise ValueError('请提供附件绝对路径 path')
        p = Path(path_str)
        if not p.is_absolute() or not p.exists():
            raise ValueError('附件路径必须是已存在的本地绝对路径：' + path_str)
        if action == 'inspect':
            res = dbs.handle_request({'op': 'inspect_attachment', 'path': str(p)}, cfg)
            return {'path': str(p), 'info': res.get('info') or {}}
        if action in ('attach_reagent', 'attach_reaction'):
            rec_id = args.get('record_id')
            if not isinstance(rec_id, int) or rec_id < 1:
                raise ValueError(f'{action} 需要正整数 record_id')
            kind = 'reagent' if action == 'attach_reagent' else 'reaction'
            lib_id = _resolve_lib_id(dbs, reg, args.get('lib_id', ''), kind)
            req = {
                'op': 'add_reagent_attachment' if kind == 'reagent' else 'add_reaction_attachment',
                'lib_id': lib_id,
                'path': str(p),
                'copy': bool(args.get('copy', True)),
            }
            req['reagent_id' if kind == 'reagent' else 'reaction_id'] = rec_id
            res = dbs.handle_request(req, cfg)
            return {'lib_id': lib_id, 'attached': True, 'attachment': res.get('attachment')}
        raise ValueError('不支持的附件动作：' + str(action))

    if name == 'db_import_export':
        action = args.get('action')
        actor = (args.get('actor') or 'AI').strip()
        if action == 'export_template':
            out_path = (args.get('out_path') or '').strip()
            if not out_path or not Path(out_path).is_absolute():
                raise ValueError('export_template 需要绝对路径 out_path')
            res = dbs.handle_request({'op': 'export_template', 'template': args.get('template', 'xmol'), 'out_path': out_path}, cfg)
            res.pop('ok', None)
            return res
        if action == 'import_reagents':
            fp = (args.get('file_path') or '').strip()
            if not fp or not Path(fp).is_absolute() or not Path(fp).is_file():
                raise ValueError('import_reagents 需要已存在的绝对路径 file_path')
            lib_id = _resolve_lib_id(dbs, reg, args.get('lib_id', ''), 'reagent')
            res = dbs.handle_request({
                'op': 'import_reagents',
                'lib_id': lib_id,
                'file_path': fp,
                'dedupe': bool(args.get('dedupe', True)),
                'actor': actor,
            }, cfg)
            res.pop('ok', None)
            return {'lib_id': lib_id, **res}
        if action == 'export_reagents':
            out_path = (args.get('out_path') or '').strip()
            if not out_path or not Path(out_path).is_absolute():
                raise ValueError('export_reagents 需要绝对路径 out_path')
            lib_id = _resolve_lib_id(dbs, reg, args.get('lib_id', ''), 'reagent')
            res = dbs.handle_request({
                'op': 'export_reagents',
                'lib_id': lib_id,
                'out_path': out_path,
                'status': args.get('status', ''),
            }, cfg)
            res.pop('ok', None)
            return {'lib_id': lib_id, **res}
        if action == 'export_reactions':
            out_path = (args.get('out_path') or '').strip()
            if not out_path or not Path(out_path).is_absolute():
                raise ValueError('export_reactions 需要绝对路径 out_path')
            lib_id = _resolve_lib_id(dbs, reg, args.get('lib_id', ''), 'reaction')
            res = dbs.handle_request({
                'op': 'export_reactions_table',
                'lib_id': lib_id,
                'out_path': out_path,
                'project_tag': args.get('project_tag', ''),
            }, cfg)
            res.pop('ok', None)
            return {'lib_id': lib_id, **res}
        if action == 'uhf_audit':
            epcs = args.get('epcs')
            if not isinstance(epcs, list):
                raise ValueError('uhf_audit 需要 epcs 字符串数组')
            lib_id = _resolve_lib_id(dbs, reg, args.get('lib_id', ''), 'reagent')
            res = dbs.handle_request({
                'op': 'uhf_audit',
                'lib_id': lib_id,
                'epcs': [str(e) for e in epcs],
                'target_location': args.get('target_location', ''),
            }, cfg)
            res.pop('ok', None)
            return {'lib_id': lib_id, **res}
        raise ValueError('不支持的导入导出动作：' + str(action))

    raise ValueError('未知数据库工具：' + name)


def _find_reagent_record(dbs, reg: Dict[str, Any], args: Dict[str, Any]) -> Dict[str, Any]:
    lib_id = _resolve_lib_id(dbs, reg, args.get('lib_id', ''), 'reagent')
    lib = dbs._find_lib(reg, lib_id)
    uid = (args.get('uuid') or '').strip()
    short_code = (args.get('short_code') or '').strip()
    cas = (args.get('cas') or '').strip()
    query = (args.get('query') or '').strip()
    if not any((uid, short_code, cas, query)):
        raise ValueError('请提供 uuid、short_code、cas 或 query 中的至少一项以定位试剂')
    with closing(dbs.open_db(Path(lib['db_path']), lib['id'])) as con:
        row = None
        if uid:
            row = con.execute('SELECT * FROM reagents WHERE uuid = ? AND deleted = 0', (uid,)).fetchone()
        elif short_code:
            row = con.execute('SELECT * FROM reagents WHERE LOWER(short_code) = LOWER(?) AND deleted = 0', (short_code,)).fetchone()
        elif cas:
            row = con.execute('SELECT * FROM reagents WHERE cas = ? AND deleted = 0 ORDER BY id DESC LIMIT 1', (cas,)).fetchone()
        if row is not None:
            return {'lib_id': lib_id, 'record': dbs._row_to_reagent_dict(row)}
        res = dbs.search_reagents(con, text=cas or query or short_code, limit=5)
        items = res.get('items') or []
        if not items:
            raise ValueError('在试剂库中未找到匹配的试剂记录')
        return {'lib_id': lib_id, 'record': items[0]}


def _find_reaction_record(dbs, reg: Dict[str, Any], args: Dict[str, Any]) -> Dict[str, Any]:
    lib_id = _resolve_lib_id(dbs, reg, args.get('lib_id', ''), 'reaction')
    lib = dbs._find_lib(reg, lib_id)
    uid = (args.get('uuid') or '').strip()
    rec_id = args.get('id')
    query = (args.get('query') or '').strip()
    if not any((uid, rec_id, query)):
        raise ValueError('请提供 uuid、id 或 query 中的至少一项以定位反应记录')
    with closing(dbs.open_db(Path(lib['db_path']), lib['id'])) as con:
        row = None
        if uid:
            row = con.execute('SELECT * FROM reactions WHERE uuid = ? AND deleted = 0', (uid,)).fetchone()
        elif isinstance(rec_id, int):
            row = con.execute('SELECT * FROM reactions WHERE id = ? AND deleted = 0', (rec_id,)).fetchone()
        if row is not None:
            rec = {k: row[k] for k in row.keys() if k != 'preview_png'}
            return {'lib_id': lib_id, 'record': rec}
        res = dbs.search_reactions(con, text=query, limit=5)
        items = res.get('items') or []
        if not items:
            raise ValueError('在反应库中未找到匹配的反应记录')
        return {'lib_id': lib_id, 'record': items[0]}


def _draw_reagent_on_canvas(engine, args: Dict[str, Any], base_dir: Path) -> Dict[str, Any]:
    dbs = _load_db_module(base_dir)
    cfg = _cfg_path()
    reg = dbs.load_registry(cfg)
    found = _find_reagent_record(dbs, reg, args)
    rec = found['record']
    smiles = (rec.get('smiles') or '').strip()
    if not smiles and rec.get('cas'):
        looked = dbs.lookup_cas_names_and_structure(rec['cas'])
        smiles = (looked.get('smiles') or '').strip()
    if not smiles:
        raise ValueError(f"试剂「{rec.get('name_zh') or rec.get('name_en') or rec.get('cas') or rec.get('uuid')}」缺少 SMILES 结构，无法绘制")

    mol_args = {k: args[k] for k in ('x', 'y', 'color', 'width') if k in args}
    staged = engine.molecule(smiles, mol_args)
    label_ref = None
    if args.get('include_label', True):
        parts: List[str] = []
        primary = (rec.get('name_zh') or rec.get('name_en') or '').strip()
        if primary:
            parts.append(primary)
        meta: List[str] = []
        if rec.get('cas'):
            meta.append('CAS ' + str(rec['cas']))
        if rec.get('location'):
            meta.append(str(rec['location']))
        if rec.get('spec'):
            meta.append(str(rec['spec']))
        if meta:
            parts.append(' · '.join(meta))
        label_text = '\n'.join(parts)
        if label_text and staged.get('bounds'):
            b = staged['bounds']
            cx = (b[0] + b[2]) / 2.0
            ly = b[3] + 18.0
            txt = engine._call('add_text', {'text': label_text, 'x': cx, 'y': ly, 'centered': True})
            label_ref = txt.get('ref')
    return {
        **staged,
        'lib_id': found['lib_id'],
        'label_ref': label_ref,
        'reagent': {k: rec.get(k) for k in ('uuid', 'cas', 'name_zh', 'name_en', 'location', 'spec', 'brand', 'status', 'short_code')},
    }


def _split_rxn_smiles(rxn_smiles: str):
    parts = rxn_smiles.split('>')
    if len(parts) == 3:
        r_s, g_s, p_s = parts
    elif len(parts) == 2:
        r_s, g_s, p_s = parts[0], '', parts[1]
    else:
        return [], [], []
    split_side = lambda s: [x.strip() for x in s.split('.') if x.strip()]
    return split_side(r_s), split_side(g_s), split_side(p_s)


def _draw_reaction_on_canvas(engine, args: Dict[str, Any], base_dir: Path) -> Dict[str, Any]:
    dbs = _load_db_module(base_dir)
    cfg = _cfg_path()
    reg = dbs.load_registry(cfg)
    found = _find_reaction_record(dbs, reg, args)
    rec = found['record']
    rxn_smiles = (rec.get('rxn_smiles') or '').strip()
    if not rxn_smiles and rec.get('raw_cdxml'):
        parsed = dbs.parse_reaction_cdxml(rec['raw_cdxml'])
        rxn_smiles = (parsed.get('rxn_smiles') or '').strip()
    reactants, reagents, products = _split_rxn_smiles(rxn_smiles)
    if not reactants and not products:
        raise ValueError(f"反应「{rec.get('title') or rec.get('uuid')}」缺少有效的反应 SMILES，无法绘制")

    cond_top: List[str] = []
    if rec.get('conditions_text'):
        cond_top.append(str(rec['conditions_text']).strip())
    else:
        for k in ('catalyst', 'solvent', 'wavelength'):
            if rec.get(k):
                cond_top.append(str(rec[k]).strip())
    cond_bot: List[str] = []
    for k in ('temperature', 'time_text', 'atmosphere'):
        if rec.get(k):
            cond_bot.append(str(rec[k]).strip())
    if rec.get('yield_pct') not in (None, ''):
        cond_bot.append(f"Yield: {rec['yield_pct']}%")

    # Prefer the high-level draw_reaction plugin tool when registered for clean layout.
    has_draw_reaction = hasattr(engine, 'draw_reaction') or any(
        callable(getattr(engine, m, None)) for m in ('_plugin_draw_reaction',)
    )
    import ai_assistant as ai
    if any(t['function']['name'] == 'draw_reaction' for t in ai.TOOLS):
        rxn_args: Dict[str, Any] = {
            'reactants': ['smiles:' + s for s in reactants],
            'products': ['smiles:' + s for s in products],
        }
        if reagents:
            rxn_args['reagents'] = ['smiles:' + s for s in reagents]
        if cond_top:
            rxn_args['conditions'] = ', '.join(cond_top)
        if cond_bot:
            rxn_args['conditions_below'] = ', '.join(cond_bot)
        if rec.get('title'):
            rxn_args['title'] = str(rec['title'])
        for k in ('x', 'y', 'color', 'width'):
            if k in args:
                rxn_args[k] = args[k]
        staged = engine.call('draw_reaction', rxn_args)
        return {
            **staged,
            'lib_id': found['lib_id'],
            'reaction': {k: rec.get(k) for k in ('id', 'uuid', 'title', 'project_tag', 'yield_pct', 'conditions_text', 'rxn_smiles')},
        }

    # Fallback when draw_plugin is not loaded: place reactants -> arrow -> products cleanly.
    x_cursor = float(args.get('x', 0.0))
    y_center = float(args.get('y', 0.0))
    style_args = {k: args[k] for k in ('color', 'width') if k in args}
    r_refs, p_refs = [], []
    for i, smi in enumerate(reactants):
        if i > 0:
            engine._call('add_text', {'text': '+', 'x': x_cursor + 12, 'y': y_center + 4, 'centered': True})
            x_cursor += 30
        m = engine.molecule(smi, {'x': x_cursor + 55, 'y': y_center, **style_args})
        r_refs.append(m['ref'])
        x_cursor = (m['bounds'][2] + 24) if m.get('bounds') else (x_cursor + 120)
    arrow_x1 = x_cursor + 10
    arrow_x2 = arrow_x1 + 90
    arrow_res = engine._call('draw_arrow', {'style': 'forward', 'x': arrow_x1, 'y': y_center, 'x2': arrow_x2, 'y2': y_center, **style_args})
    if cond_top:
        engine._call('add_text', {'text': ', '.join(cond_top), 'x': (arrow_x1 + arrow_x2) / 2, 'y': y_center - 12, 'centered': True, 'size': 9})
    if cond_bot:
        engine._call('add_text', {'text': ', '.join(cond_bot), 'x': (arrow_x1 + arrow_x2) / 2, 'y': y_center + 18, 'centered': True, 'size': 9})
    x_cursor = arrow_x2 + 24
    for i, smi in enumerate(products):
        if i > 0:
            engine._call('add_text', {'text': '+', 'x': x_cursor + 12, 'y': y_center + 4, 'centered': True})
            x_cursor += 30
        m = engine.molecule(smi, {'x': x_cursor + 55, 'y': y_center, **style_args})
        p_refs.append(m['ref'])
        x_cursor = (m['bounds'][2] + 24) if m.get('bounds') else (x_cursor + 120)
    return {
        'staged': True,
        'lib_id': found['lib_id'],
        'reactants': r_refs,
        'products': p_refs,
        'arrow': arrow_res.get('ref'),
        'reaction': {k: rec.get(k) for k in ('id', 'uuid', 'title', 'project_tag', 'yield_pct', 'conditions_text', 'rxn_smiles')},
    }


def handle_database_tool(engine, name: str, args: Dict[str, Any], base_dir: Path) -> Dict[str, Any]:
    """Dispatch any database or offline-naming tool from DrawingTools._call."""
    if name in DATABASE_DIRECT_TOOL_NAMES:
        result = call_standalone_tool(name, args, base_dir)
        engine.db_operations = getattr(engine, 'db_operations', 0) + 1
        return result
    if name == 'db_draw_reagent':
        return _draw_reagent_on_canvas(engine, args, base_dir)
    if name == 'db_draw_reaction':
        return _draw_reaction_on_canvas(engine, args, base_dir)
    raise ValueError('未知数据库工具：' + name)


def _cli_main(argv: List[str]) -> int:
    import json
    if len(argv) >= 2 and argv[0] == '--mcp':
        tool_name = argv[1]
        base_dir = Path(__file__).resolve().parent
        try:
            raw = sys.stdin.buffer.read().decode('utf-8-sig').strip()
            args = json.loads(raw) if raw else {}
            out = call_standalone_tool(tool_name, args, base_dir)
            sys.stdout.write(json.dumps(out, ensure_ascii=False))
            return 0
        except Exception as exc:
            sys.stderr.write(str(exc))
            return 1
    sys.stderr.write('Usage: ai_database.py --mcp <tool_name>\n')
    return 2


if __name__ == '__main__':
    raise SystemExit(_cli_main(sys.argv[1:]))

