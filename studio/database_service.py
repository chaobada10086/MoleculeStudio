"""MoleculeStudio Database Service (SQLite + RDKit + Excel/SDF + U9 UHF + NMR + LAN Sync).

Runs either as:
  1. Persistent JSON-lines worker:  python database_service.py --worker
  2. Standalone LAN host daemon:    python database_service.py --serve <db_path> --port 18600 --group D502 --password ...
  3. One-shot CLI JSON request:     python database_service.py --call '<json>'
"""
from __future__ import annotations

import base64
import concurrent.futures
import csv
import functools
import hashlib
import hmac
import io
import http.client
import ipaddress
import json
import mimetypes
import os
import re
import secrets
import shutil
import socket
import sqlite3
import subprocess
import sys
import tempfile
import threading
import time
import urllib.error
import urllib.parse
import urllib.request
import xml.etree.ElementTree as ET
import zipfile
import struct
from html.parser import HTMLParser
from contextlib import closing
from datetime import datetime, timedelta
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from typing import Any, Dict, List, Optional, Tuple

SCRIPT_DIR = Path(__file__).resolve().parent
if str(SCRIPT_DIR) not in sys.path:
    sys.path.insert(0, str(SCRIPT_DIR))
_PY_SITE = SCRIPT_DIR / 'chemistry_runtime' / 'python-site'
if _PY_SITE.is_dir() and str(_PY_SITE) not in sys.path:
    sys.path.insert(0, str(_PY_SITE))

try:
    from rdkit import Chem, DataStructs, RDLogger
    from rdkit.Chem import Descriptors, rdMolDescriptors, rdChemReactions
    from rdkit.Chem.Draw import rdMolDraw2D
    RDLogger.DisableLog('rdApp.*')
    HAS_RDKIT = True
except Exception:
    Chem = DataStructs = Descriptors = rdMolDescriptors = rdChemReactions = rdMolDraw2D = None
    HAS_RDKIT = False

try:
    import chemistry_open as chem_open
except Exception:
    chem_open = None

try:
    import iupac_zh
except Exception:
    iupac_zh = None


# =============================================================================
# 1. Constants & Multi-Format Templates
# =============================================================================

XMOL_COLUMNS = [
    '产品编号', 'CAS号', '产品英文名称', '产品中文名称', '分类', '品牌', '供应商',
    '纯度', '包装规格', '库存量', '产品批次号', '库存地', '价格', '条码',
    '过期时间', '入库时间', '创建人', '备注', 'EPC编号', '库存状态',
]

CHEMINVENTORY_COLUMNS = [
    'Container Name', 'CAS Number', 'Molecular Formula', 'Location',
    'Size', 'Unit', 'Supplier', 'Catalog Number', 'Purity',
    'Barcode', 'Owner', 'Date Acquired', 'Comments', 'Status',
]

# Maps common Chinese/English column headers from X-MOL, ChemInventory, LabCollector, Excel -> internal DB columns
COLUMN_ALIASES: Dict[str, str] = {
    '产品编号': 'product_code', '货号': 'product_code', 'catalog number': 'product_code', 'catalog no': 'product_code', 'cat no': 'product_code',
    'cas号': 'cas', 'cas': 'cas', 'cas number': 'cas', 'cas no': 'cas', 'cas_no': 'cas', 'cas#': 'cas',
    '产品英文名称': 'name_en', '英文名': 'name_en', '英文名称': 'name_en', 'container name': 'name_en', 'chemical name': 'name_en', 'name': 'name_en', 'compound name': 'name_en',
    '产品中文名称': 'name_zh', '中文名': 'name_zh', '中文名称': 'name_zh', '试剂名称': 'name_zh', '名称': 'name_zh',
    '分类': 'category', '类别': 'category', 'category': 'category', 'class': 'category',
    '品牌': 'brand', 'brand': 'brand', 'manufacturer': 'brand',
    '供应商': 'supplier', 'supplier': 'supplier', 'vendor': 'supplier',
    '纯度': 'purity', 'purity': 'purity', 'grade': 'purity',
    '包装规格': 'spec', '规格': 'spec', 'size': 'spec', 'package': 'spec', 'amount': 'spec',
    '库存量': 'quantity', '数量': 'quantity', '库存': 'quantity', 'quantity': 'quantity', 'qty': 'quantity',
    '产品批次号': 'batch_no', '批次号': 'batch_no', '批号': 'batch_no', 'lot': 'batch_no', 'lot number': 'batch_no', 'batch': 'batch_no',
    '库存地': 'location', '位置': 'location', '存放位置': 'location', 'location': 'location', 'storage': 'location',
    '价格': 'price', 'price': 'price', 'cost': 'price',
    '条码': 'barcode', '条形码': 'barcode', 'barcode': 'barcode',
    '过期时间': 'expiry_date', '有效期': 'expiry_date', 'expiry': 'expiry_date', 'expiration': 'expiry_date',
    '入库时间': 'created_date', '入库日期': 'created_date', 'date acquired': 'created_date', 'date': 'created_date',
    '创建人': 'creator', '登记人': 'creator', '购买人': 'creator', 'owner': 'creator', 'user': 'creator',
    '备注': 'notes', '说明': 'notes', 'comments': 'notes', 'notes': 'notes', 'remark': 'notes',
    'epc编号': 'epc_hex', 'epc': 'epc_hex', 'uhf': 'epc_hex', 'rfid': 'epc_hex', 'epc_hex': 'epc_hex',
    '短编号': 'short_code', '瓶号': 'short_code', 'short_code': 'short_code',
    '库存状态': 'status', '状态': 'status', 'status': 'status',
    'smiles': 'smiles', '结构': 'smiles',
}

UDP_DISCOVERY_PORT = 18601
WEB_UDP_DISCOVERY_PORT = 18681
UDP_MAGIC = b'MSDB_DISCOVER_V1'
WEB_UDP_OFFER_PREFIX = b'MSDB_WEB_OFFER_V1:'


# =============================================================================
# 2. U9 96-bit EPC Encoding / Decoding
# =============================================================================

def crc16_ccitt(data: bytes) -> int:
    crc = 0xFFFF
    for b in data:
        crc ^= (b << 8)
        for _ in range(8):
            if crc & 0x8000:
                crc = ((crc << 1) ^ 0x1021) & 0xFFFF
            else:
                crc = (crc << 1) & 0xFFFF
    return crc


def make_u9_epc(lab_id: int, bottle_seq: int, flags: int = 0x0001) -> Tuple[str, str]:
    """Build a 96-bit (24-hex-char) EPC compatible with NXP UCODE 9 / Gen2 UHF chips.

    Layout (12 bytes = 96 bits):
      [0..1]   0x4D53 ('MS' magic header)
      [2..3]   lab_id (uint16)
      [4..7]   bottle_seq (uint32, up to 4.29 billion bottles)
      [8..9]   flags (uint16: bit0=solid, bit1=liquid, bit2=gas/soln, bit3=in-house, bit4=hazard)
      [10..11] CRC-16/CCITT-FALSE over bytes 0..9
    """
    lab_u16 = lab_id & 0xFFFF
    seq_u32 = bottle_seq & 0xFFFFFFFF
    flg_u16 = flags & 0xFFFF
    body = (
        b'MS'
        + lab_u16.to_bytes(2, 'big')
        + seq_u32.to_bytes(4, 'big')
        + flg_u16.to_bytes(2, 'big')
    )
    crc = crc16_ccitt(body)
    epc_hex = (body + crc.to_bytes(2, 'big')).hex().upper()
    short_code = f'MS-{lab_u16:04X}-{seq_u32:06d}'
    return epc_hex, short_code


def parse_u9_epc(epc_hex: str) -> Optional[Dict[str, Any]]:
    cleaned = re.sub(r'[\s\-:]', '', (epc_hex or '').strip()).upper()
    if len(cleaned) != 24 or not re.fullmatch(r'[0-9A-F]{24}', cleaned):
        return None
    raw = bytes.fromhex(cleaned)
    if raw[:2] != b'MS':
        return None
    expected_crc = crc16_ccitt(raw[:10])
    actual_crc = int.from_bytes(raw[10:12], 'big')
    if expected_crc != actual_crc:
        return None
    lab_id = int.from_bytes(raw[2:4], 'big')
    seq = int.from_bytes(raw[4:8], 'big')
    flags = int.from_bytes(raw[8:10], 'big')
    return {
        'epc_hex': cleaned,
        'lab_id': lab_id,
        'lab_hex': f'{lab_id:04X}',
        'bottle_seq': seq,
        'flags': flags,
        'short_code': f'MS-{lab_id:04X}-{seq:06d}',
    }


def normalize_epc(raw: str) -> str:
    return re.sub(r'[\s\-:]', '', (raw or '').strip()).upper()


# =============================================================================
# 2b. 128-bit Structured Chemical EPC (KU7 / 128-bit UHF Sticker)
# =============================================================================
# Layout (16 bytes = 128 bits = 32 hex chars):
#   [0..1]   0x4D53 ('MS' magic header)
#   [2..6]   cas_digits    (uint40, up to 10-digit CAS incl. check digit, 0 = none)
#   [7..8]   (brand_code: 12-bit 0..4095) << 4 | (unit_code: 4-bit 0..15)
#   [9..10]  location_code (uint16, 0..65535)
#   [11..12] spec_val_x10  (uint16, 0..65535 -> 0.0..6553.5)
#   [13]     bottle_seq    (uint8, 1..255 disambiguator for identical bottles)
#   [14..15] CRC-16/CCITT-FALSE over bytes 0..13

MS128_UNITS = ['', 'mg', 'g', 'kg', 'μL', 'mL', 'L', '支', '瓶', '盒', '套', '袋']
_MS128_UNIT_MAP = {
    'mg': 1, '毫克': 1,
    'g': 2, '克': 2,
    'kg': 3, '千克': 3, '公斤': 3,
    'μl': 4, 'ul': 4, '微升': 4,
    'ml': 5, '毫升': 5,
    'l': 6, '升': 6,
    '支': 7, '瓶': 8, '盒': 9, '套': 10, '袋': 11,
}


def parse_spec_for_epc(spec: str) -> Tuple[int, int]:
    """Parse spec string like '500 mL' or '2.5L' into (spec_val_x10, unit_code)."""
    s = (spec or '').strip()
    if not s:
        return 0, 0
    m = re.search(r'(\d+(?:\.\d+)?)\s*([a-zA-Zμµ\u4e00-\u9fff]+)?', s)
    if not m:
        return 0, 0
    try:
        val_x10 = int(round(float(m.group(1)) * 10.0))
    except Exception:
        val_x10 = 0
    val_x10 = max(0, min(65535, val_x10))
    unit_raw = (m.group(2) or '').strip().replace('µ', 'μ').lower()
    unit_code = _MS128_UNIT_MAP.get(unit_raw, 0)
    return val_x10, unit_code


def make_ms128_epc(
    cas: str,
    brand_code: int,
    location_code: int,
    spec: str,
    bottle_seq: int = 1,
) -> Tuple[str, str]:
    cas_digits_str = re.sub(r'\D', '', (cas or '').strip())[:10]
    cas_u40 = (int(cas_digits_str) if cas_digits_str else 0) & 0xFFFFFFFFFF
    val_x10, unit_code = parse_spec_for_epc(spec)
    brand_u12 = max(0, min(4095, int(brand_code or 0)))
    loc_u16 = max(0, min(65535, int(location_code or 0)))
    seq_u8 = max(1, min(255, int(bottle_seq or 1)))
    brand_unit_u16 = ((brand_u12 & 0x0FFF) << 4) | (unit_code & 0x0F)
    body = (
        b'MS'
        + cas_u40.to_bytes(5, 'big')
        + brand_unit_u16.to_bytes(2, 'big')
        + loc_u16.to_bytes(2, 'big')
        + val_x10.to_bytes(2, 'big')
        + bytes([seq_u8])
    )
    crc = crc16_ccitt(body)
    epc_hex = (body + crc.to_bytes(2, 'big')).hex().upper()
    short_code = f'B{brand_u12:03d}-L{loc_u16:03d}-{seq_u8:02d}'
    return epc_hex, short_code


def parse_ms128_epc(epc_hex: str) -> Optional[Dict[str, Any]]:
    cleaned = normalize_epc(epc_hex)
    if len(cleaned) != 32 or not re.fullmatch(r'[0-9A-F]{32}', cleaned):
        return None
    raw = bytes.fromhex(cleaned)
    if raw[:2] != b'MS':
        return None
    expected_crc = crc16_ccitt(raw[:14])
    actual_crc = int.from_bytes(raw[14:16], 'big')
    if expected_crc != actual_crc:
        return None
    cas_u40 = int.from_bytes(raw[2:7], 'big')
    cas_str = ''
    if cas_u40 > 0:
        d = str(cas_u40)
        cas_str = f'{d[:-3]}-{d[-3:-1]}-{d[-1]}' if len(d) >= 5 else d
    bu = int.from_bytes(raw[7:9], 'big')
    brand_code = (bu >> 4) & 0x0FFF
    unit_code = bu & 0x0F
    loc_code = int.from_bytes(raw[9:11], 'big')
    val_x10 = int.from_bytes(raw[11:13], 'big')
    seq = raw[13]
    unit_str = MS128_UNITS[unit_code] if unit_code < len(MS128_UNITS) else ''
    spec_str = ''
    if val_x10 > 0:
        spec_num = f'{val_x10 // 10}' if (val_x10 % 10 == 0) else f'{val_x10 / 10.0:.1f}'
        spec_str = f'{spec_num} {unit_str}'.strip()
    return {
        'format': 'MS128',
        'epc_hex': cleaned,
        'cas': cas_str,
        'brand_code': brand_code,
        'location_code': loc_code,
        'unit_code': unit_code,
        'spec_val_x10': val_x10,
        'spec': spec_str,
        'bottle_seq': seq,
        'short_code': f'B{brand_code:03d}-L{loc_code:03d}-{seq:02d}',
    }


def _ensure_rfid_codebooks(reg: Dict[str, Any]) -> Dict[str, Any]:
    cb = reg.get('rfid_codebooks')
    if not isinstance(cb, dict):
        cb = {}
        reg['rfid_codebooks'] = cb
    if not isinstance(cb.get('brands'), dict):
        cb['brands'] = {}
    if not isinstance(cb.get('locations'), dict):
        cb['locations'] = {}
    cb.setdefault('next_brand_code', max([0] + [int(v) for v in cb['brands'].values()]) + 1)
    cb.setdefault('next_location_code', max([0] + [int(v) for v in cb['locations'].values()]) + 1)
    return cb


def _get_or_alloc_codebook(reg: Dict[str, Any], kind: str, name: str) -> Tuple[int, bool]:
    clean = (name or '').strip()
    if not clean:
        return 0, False
    cb = _ensure_rfid_codebooks(reg)
    bucket_key = 'brands' if kind == 'brand' else 'locations'
    next_key = 'next_brand_code' if kind == 'brand' else 'next_location_code'
    max_val = 4095 if kind == 'brand' else 65535
    bucket = cb[bucket_key]
    if clean in bucket:
        return int(bucket[clean]), False
    code = int(cb.get(next_key, 1))
    used = set(int(v) for v in bucket.values())
    while code in used and code < max_val:
        code += 1
    if code > max_val:
        code = max_val
    bucket[clean] = code
    cb[next_key] = min(max_val, code + 1)
    return code, True


def allocate_rfid_128_epc(
    reg: Dict[str, Any],
    cfg_path: Optional[Path],
    con: Optional[sqlite3.Connection],
    cas: str,
    brand: str,
    location: str,
    spec: str,
) -> Dict[str, Any]:
    brand_code, c1 = _get_or_alloc_codebook(reg, 'brand', brand)
    loc_code, c2 = _get_or_alloc_codebook(reg, 'location', location)
    if c1 or c2:
        save_registry(reg, cfg_path)
    used_epcs = set()
    if con is not None:
        try:
            for row in con.execute("SELECT epc_hex FROM reagents WHERE deleted=0 AND epc_hex != ''"):
                used_epcs.add(normalize_epc(row[0]))
        except Exception:
            pass
    chosen_seq = 1
    epc_hex, short_code = make_ms128_epc(cas, brand_code, loc_code, spec, chosen_seq)
    while epc_hex in used_epcs and chosen_seq < 255:
        chosen_seq += 1
        epc_hex, short_code = make_ms128_epc(cas, brand_code, loc_code, spec, chosen_seq)
    return {
        'epc_hex': epc_hex,
        'short_code': short_code,
        'brand_code': brand_code,
        'location_code': loc_code,
        'bottle_seq': chosen_seq,
        'rfid_codebooks': _ensure_rfid_codebooks(reg),
    }


def guess_bottle_flags(spec: str, brand: str, category: str) -> int:
    text = f'{spec} {brand} {category}'.lower()
    flags = 0
    if any(k in text for k in ('ml', 'l ', 'in thf', 'in hexane', 'in water', 'in meoh', 'solution')):
        flags |= 0x0002
    else:
        flags |= 0x0001
    if any(k in text for k in ('自己合', '自制', 'in-house', '旋瓶', '样品瓶')):
        flags |= 0x0008
    return flags or 0x0001


# =============================================================================
# 3. Zero-Dependency Pure-Python .xlsx Reader & Writer
# =============================================================================

def _col_letter(idx: int) -> str:
    """0-based index -> Excel column letters (0->A, 25->Z, 26->AA)."""
    res = []
    n = idx + 1
    while n > 0:
        n, rem = divmod(n - 1, 26)
        res.append(chr(65 + rem))
    return ''.join(reversed(res))


def _col_index(ref: str) -> int:
    """Excel cell reference like 'AB12' -> 0-based column index."""
    m = re.match(r'^([A-Za-z]+)', ref or '')
    if not m:
        return 0
    val = 0
    for ch in m.group(1).upper():
        val = val * 26 + (ord(ch) - 64)
    return val - 1


def _xml_escape(text: str) -> str:
    s = str(text if text is not None else '')
    s = re.sub(r'[\x00-\x08\x0b\x0c\x0e-\x1f]', '', s)
    return (s.replace('&', '&amp;')
             .replace('<', '&lt;')
             .replace('>', '&gt;')
             .replace('"', '&quot;'))


def write_xlsx(path: Path, headers: List[str], rows: List[List[Any]], sheet_name: str = 'Reagents') -> None:
    """Write a clean standard OOXML .xlsx file without external dependencies."""
    sheet_name = re.sub(r'[\[\]\*\?/\\:]', '_', sheet_name)[:31] or 'Sheet1'
    all_rows = [headers] + rows
    sheet_xml_parts = [
        '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>',
        '<worksheet xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main">',
        '<sheetViews><sheetView workbookViewId="0"><pane ySplit="1" topLeftCell="A2" activePane="bottomLeft" state="frozen"/></sheetView></sheetViews>',
        '<sheetData>',
    ]
    for r_idx, row in enumerate(all_rows, start=1):
        cells = []
        style = ' s="1"' if r_idx == 1 else ''
        for c_idx, val in enumerate(row):
            if val is None or val == '':
                continue
            ref = f'{_col_letter(c_idx)}{r_idx}'
            if isinstance(val, (int, float)) and not isinstance(val, bool) and r_idx > 1:
                cells.append(f'<c r="{ref}"{style}><v>{val}</v></c>')
            else:
                cells.append(f'<c r="{ref}" t="inlineStr"{style}><is><t>{_xml_escape(str(val))}</t></is></c>')
        sheet_xml_parts.append(f'<row r="{r_idx}">{"".join(cells)}</row>')
    sheet_xml_parts.append('</sheetData></worksheet>')

    content_types = (
        '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
        '<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">'
        '<Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/>'
        '<Default Extension="xml" ContentType="application/xml"/>'
        '<Override PartName="/xl/workbook.xml" ContentType="application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml"/>'
        '<Override PartName="/xl/worksheets/sheet1.xml" ContentType="application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml"/>'
        '<Override PartName="/xl/styles.xml" ContentType="application/vnd.openxmlformats-officedocument.spreadsheetml.styles+xml"/>'
        '</Types>'
    )
    rels = (
        '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
        '<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">'
        '<Relationship Id="rId1" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument" Target="xl/workbook.xml"/>'
        '</Relationships>'
    )
    wb_xml = (
        '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
        '<workbook xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main" '
        'xmlns:r="http://schemas.openxmlformats.org/officeDocument/2006/relationships">'
        f'<sheets><sheet name="{_xml_escape(sheet_name)}" sheetId="1" r:id="rId1"/></sheets>'
        '</workbook>'
    )
    wb_rels = (
        '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
        '<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">'
        '<Relationship Id="rId1" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/worksheet" Target="worksheets/sheet1.xml"/>'
        '<Relationship Id="rId2" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/styles" Target="styles.xml"/>'
        '</Relationships>'
    )
    styles_xml = (
        '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
        '<styleSheet xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main">'
        '<fonts count="2">'
        '<font><sz val="11"/><name val="Microsoft YaHei UI"/></font>'
        '<font><b/><sz val="11"/><name val="Microsoft YaHei UI"/></font>'
        '</fonts>'
        '<fills count="3">'
        '<fill><patternFill patternType="none"/></fill>'
        '<fill><patternFill patternType="gray125"/></fill>'
        '<fill><patternFill patternType="solid"><fgColor rgb="FFE8F0FE"/></patternFill></fill>'
        '</fills>'
        '<borders count="1"><border><left/><right/><top/><bottom/><diagonal/></border></borders>'
        '<cellStyleXfs count="1"><xf numFmtId="0" fontId="0" fillId="0" borderId="0"/></cellStyleXfs>'
        '<cellXfs count="2">'
        '<xf numFmtId="0" fontId="0" fillId="0" borderId="0" xfId="0"/>'
        '<xf numFmtId="0" fontId="1" fillId="2" borderId="0" xfId="0" applyFont="1" applyFill="1"/>'
        '</cellXfs>'
        '</styleSheet>'
    )

    path.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(path, 'w', compression=zipfile.ZIP_DEFLATED) as zf:
        zf.writestr('[Content_Types].xml', content_types)
        zf.writestr('_rels/.rels', rels)
        zf.writestr('xl/workbook.xml', wb_xml)
        zf.writestr('xl/_rels/workbook.xml.rels', wb_rels)
        zf.writestr('xl/styles.xml', styles_xml)
        zf.writestr('xl/worksheets/sheet1.xml', ''.join(sheet_xml_parts))


def read_xlsx(path: Path) -> Tuple[List[str], List[List[str]]]:
    """Read first worksheet of an .xlsx file into (headers, rows) with zero external deps."""
    with zipfile.ZipFile(path, 'r') as zf:
        names = set(zf.namelist())
        shared: List[str] = []
        if 'xl/sharedStrings.xml' in names:
            root = ET.fromstring(zf.read('xl/sharedStrings.xml'))
            ns = {'s': 'http://schemas.openxmlformats.org/spreadsheetml/2006/main'}
            for si in root.findall('.//s:si', ns):
                parts = [t.text or '' for t in si.findall('.//s:t', ns)]
                shared.append(''.join(parts))

        sheet_file = None
        for cand in ('xl/worksheets/sheet1.xml', 'xl/worksheets/Sheet1.xml'):
            if cand in names:
                sheet_file = cand
                break
        if not sheet_file:
            sheets = sorted(n for n in names if n.startswith('xl/worksheets/sheet') and n.endswith('.xml'))
            if not sheets:
                raise ValueError('Excel 文件中未找到工作表')
            sheet_file = sheets[0]

        root = ET.fromstring(zf.read(sheet_file))
        ns_uri = 'http://schemas.openxmlformats.org/spreadsheetml/2006/main'
        ns = {'s': ns_uri}
        parsed_rows: List[List[str]] = []
        for row_el in root.findall('.//s:sheetData/s:row', ns):
            row_map: Dict[int, str] = {}
            max_c = -1
            for idx, c_el in enumerate(row_el.findall('s:c', ns)):
                ref = c_el.attrib.get('r')
                col = _col_index(ref) if ref else idx
                max_c = max(max_c, col)
                t = c_el.attrib.get('t', '')
                val = ''
                if t == 's':
                    v = c_el.find('s:v', ns)
                    if v is not None and v.text and v.text.isdigit():
                        si = int(v.text)
                        val = shared[si] if 0 <= si < len(shared) else ''
                elif t == 'inlineStr':
                    parts = [el.text or '' for el in c_el.findall('.//s:t', ns)]
                    val = ''.join(parts)
                elif t == 'str':
                    v = c_el.find('s:v', ns)
                    val = v.text if (v is not None and v.text) else ''
                else:
                    v = c_el.find('s:v', ns)
                    val = v.text if (v is not None and v.text) else ''
                    # Strip trailing .0 on integer-like numeric cells such as quantity=1.0
                    if val.endswith('.0') and re.fullmatch(r'-?\d+\.0', val):
                        val = val[:-2]
                row_map[col] = val.strip()
            if max_c >= 0:
                row_list = [row_map.get(i, '') for i in range(max_c + 1)]
                if any(cell != '' for cell in row_list):
                    parsed_rows.append(row_list)

    if not parsed_rows:
        return [], []
    headers = parsed_rows[0]
    width = len(headers)
    rows = [r + [''] * max(0, width - len(r)) for r in parsed_rows[1:]]
    return headers, rows


class _HtmlTableParser(HTMLParser):
    def __init__(self):
        super().__init__()
        self.rows: List[List[str]] = []
        self._in_cell = False
        self._cur_row: List[str] = []
        self._cur_cell: List[str] = []

    def handle_starttag(self, tag, attrs):
        t = tag.lower()
        if t == 'tr':
            self._cur_row = []
        elif t in ('td', 'th'):
            self._in_cell = True
            self._cur_cell = []

    def handle_endtag(self, tag):
        t = tag.lower()
        if t in ('td', 'th') and self._in_cell:
            self._cur_row.append(''.join(self._cur_cell).strip())
            self._in_cell = False
        elif t == 'tr' and self._cur_row:
            if any(c != '' for c in self._cur_row):
                self.rows.append(self._cur_row)
            self._cur_row = []

    def handle_data(self, data):
        if self._in_cell:
            self._cur_cell.append(data)


def _ole2_extract_workbook(raw: bytes) -> bytes:
    """Extract the 'Workbook' or 'Book' stream from an OLE2 Compound Binary File (.xls)."""
    if len(raw) < 512 or raw[:8] != b'\xd0\xcf\x11\xe0\xa1\xb1\x1a\xe1':
        raise ValueError('不是有效的 OLE2 .xls 文件')
    sec_shift = struct.unpack_from('<H', raw, 30)[0]
    mini_shift = struct.unpack_from('<H', raw, 32)[0]
    sec_size = 1 << sec_shift
    mini_size = 1 << mini_shift
    dir_start = struct.unpack_from('<i', raw, 48)[0]
    mini_cutoff = struct.unpack_from('<I', raw, 56)[0]
    minifat_start = struct.unpack_from('<i', raw, 60)[0]
    difat_start = struct.unpack_from('<i', raw, 68)[0]
    difat_count = struct.unpack_from('<I', raw, 72)[0]

    def read_sec(sid: int) -> bytes:
        off = 512 + sid * sec_size
        return raw[off:off + sec_size]

    # Build DIFAT -> FAT
    difat = list(struct.unpack_from('<109i', raw, 76))
    cur = difat_start
    for _ in range(difat_count):
        if cur < 0:
            break
        sdata = read_sec(cur)
        vals = struct.unpack_from(f'<{sec_size // 4}i', sdata, 0)
        difat.extend(vals[:-1])
        cur = vals[-1]

    fat: List[int] = []
    for fsid in difat:
        if fsid < 0:
            continue
        sdata = read_sec(fsid)
        fat.extend(struct.unpack_from(f'<{sec_size // 4}i', sdata, 0))

    def read_chain(start_sid: int, table: List[int], chunk_fn) -> bytes:
        out = bytearray()
        sid = start_sid
        seen = set()
        while sid >= 0 and sid < len(table) and sid not in seen:
            seen.add(sid)
            out.extend(chunk_fn(sid))
            sid = table[sid]
        return bytes(out)

    dir_bytes = read_chain(dir_start, fat, read_sec)
    root_start = -1
    target_start = -1
    target_size = 0
    for off in range(0, len(dir_bytes), 128):
        entry = dir_bytes[off:off + 128]
        if len(entry) < 128:
            break
        name_len = struct.unpack_from('<H', entry, 64)[0]
        if name_len < 2 or name_len > 64:
            continue
        name = entry[:name_len - 2].decode('utf-16-le', 'ignore')
        etype = entry[66]
        start_sid = struct.unpack_from('<i', entry, 116)[0]
        size = struct.unpack_from('<Q', entry, 120)[0] & 0xFFFFFFFF
        if etype == 5:
            root_start = start_sid
        elif name.lower() in ('workbook', 'book') and etype == 2:
            target_start = start_sid
            target_size = size

    if target_start < 0:
        raise ValueError('.xls 文件中未找到 Workbook 数据流')

    if target_size < mini_cutoff and root_start >= 0 and minifat_start >= 0:
        mini_stream = read_chain(root_start, fat, read_sec)
        minifat_bytes = read_chain(minifat_start, fat, read_sec)
        minifat = list(struct.unpack_from(f'<{len(minifat_bytes) // 4}i', minifat_bytes, 0))
        data = read_chain(target_start, minifat, lambda sid: mini_stream[sid * mini_size:(sid + 1) * mini_size])
        return data[:target_size]
    return read_chain(target_start, fat, read_sec)[:target_size]


def _decode_rk(rk: int) -> float:
    is_div100 = bool(rk & 1)
    is_int = bool(rk & 2)
    if is_int:
        val = float(rk >> 2)
    else:
        val = struct.unpack('<d', b'\x00\x00\x00\x00' + struct.pack('<I', rk & 0xFFFFFFFC))[0]
    return val / 100.0 if is_div100 else val


def _fmt_num(v: float) -> str:
    if abs(v - round(v)) < 1e-9 and abs(v) < 1e15:
        return str(int(round(v)))
    return f'{v:.10g}'


def _parse_biff8_first_sheet(wb: bytes) -> Tuple[List[str], List[List[str]]]:
    """Parse SST + first worksheet cells from a BIFF8 Workbook stream."""
    # Collect records (rec_id, payload)
    recs: List[Tuple[int, bytes]] = []
    pos = 0
    n = len(wb)
    while pos + 4 <= n:
        rid, rlen = struct.unpack_from('<HH', wb, pos)
        pos += 4
        if pos + rlen > n:
            break
        recs.append((rid, wb[pos:pos + rlen]))
        pos += rlen

    # 1. Parse SST (0x00FC) + following CONTINUE (0x003C) records
    sst: List[str] = []
    idx = 0
    while idx < len(recs):
        rid, data = recs[idx]
        if rid == 0x00FC and len(data) >= 8:
            chunks = [data[8:]]
            j = idx + 1
            while j < len(recs) and recs[j][0] == 0x003C:
                chunks.append(recs[j][1])
                j += 1
            unique_cnt = struct.unpack_from('<I', data, 4)[0]
            ci = 0
            cp = 0

            def read_raw(k: int) -> bytes:
                nonlocal ci, cp
                out = bytearray()
                while len(out) < k and ci < len(chunks):
                    avail = len(chunks[ci]) - cp
                    take = min(k - len(out), avail)
                    out.extend(chunks[ci][cp:cp + take])
                    cp += take
                    if cp >= len(chunks[ci]):
                        ci += 1
                        cp = 0
                return bytes(out)

            for _ in range(unique_cnt):
                if ci >= len(chunks):
                    break
                hdr = read_raw(3)
                if len(hdr) < 3:
                    break
                cch = struct.unpack_from('<H', hdr, 0)[0]
                flags = hdr[2]
                is_u16 = bool(flags & 0x01)
                has_ext = bool(flags & 0x04)
                has_rich = bool(flags & 0x08)
                rt_runs = struct.unpack('<H', read_raw(2))[0] if has_rich else 0
                ext_sz = struct.unpack('<I', read_raw(4))[0] if has_ext else 0

                chars_left = cch
                parts: List[str] = []
                while chars_left > 0 and ci < len(chunks):
                    if cp >= len(chunks[ci]):
                        ci += 1
                        cp = 0
                        if ci >= len(chunks):
                            break
                        # CONTINUE boundary has a 1-byte encoding flag
                        is_u16 = bool(chunks[ci][0] & 0x01)
                        cp = 1
                    bpc = 2 if is_u16 else 1
                    avail_chars = (len(chunks[ci]) - cp) // bpc
                    take_chars = min(chars_left, avail_chars)
                    seg = chunks[ci][cp:cp + take_chars * bpc]
                    cp += take_chars * bpc
                    parts.append(seg.decode('utf-16-le' if is_u16 else 'latin-1', 'ignore'))
                    chars_left -= take_chars
                    if cp >= len(chunks[ci]) and chars_left > 0:
                        ci += 1
                        cp = 0
                        if ci < len(chunks):
                            is_u16 = bool(chunks[ci][0] & 0x01)
                            cp = 1
                if rt_runs:
                    read_raw(rt_runs * 4)
                if ext_sz:
                    read_raw(ext_sz)
                sst.append(''.join(parts).strip())
            break
        idx += 1

    # 2. Locate first worksheet BOF (0x0809 with dt == 0x0010)
    sheet_start = -1
    for i, (rid, data) in enumerate(recs):
        if rid == 0x0809 and len(data) >= 4:
            dt = struct.unpack_from('<H', data, 2)[0]
            if dt == 0x0010:
                sheet_start = i + 1
                break
    if sheet_start < 0:
        raise ValueError('.xls 文件中未找到工作表')

    cells: Dict[int, Dict[int, str]] = {}
    last_formula_rc: Optional[Tuple[int, int]] = None
    for rid, data in recs[sheet_start:]:
        if rid == 0x000A:  # EOF
            break
        if rid == 0x00FD and len(data) >= 10:  # LABELSST
            r, c, _, sidx = struct.unpack_from('<HHHI', data, 0)
            if 0 <= sidx < len(sst):
                cells.setdefault(r, {})[c] = sst[sidx]
        elif rid == 0x0204 and len(data) >= 8:  # LABEL
            r, c, _, cch = struct.unpack_from('<HHHH', data, 0)
            if len(data) >= 9:
                fl = data[8]
                if fl & 1:
                    val = data[9:9 + cch * 2].decode('utf-16-le', 'ignore').strip()
                else:
                    val = data[9:9 + cch].decode('latin-1', 'ignore').strip()
                cells.setdefault(r, {})[c] = val
        elif rid == 0x0203 and len(data) >= 14:  # NUMBER
            r, c, _ = struct.unpack_from('<HHH', data, 0)
            num = struct.unpack_from('<d', data, 6)[0]
            cells.setdefault(r, {})[c] = _fmt_num(num)
        elif rid == 0x027E and len(data) >= 10:  # RK
            r, c, _, rk = struct.unpack_from('<HHHi', data, 0)
            cells.setdefault(r, {})[c] = _fmt_num(_decode_rk(rk))
        elif rid == 0x00BD and len(data) >= 10:  # MULRK
            r, c_first = struct.unpack_from('<HH', data, 0)
            c_last = struct.unpack_from('<H', data, len(data) - 2)[0]
            off = 4
            for col in range(c_first, c_last + 1):
                if off + 6 > len(data) - 2:
                    break
                _, rk = struct.unpack_from('<Hi', data, off)
                cells.setdefault(r, {})[col] = _fmt_num(_decode_rk(rk))
                off += 6
        elif rid == 0x0006 and len(data) >= 14:  # FORMULA
            r, c, _ = struct.unpack_from('<HHH', data, 0)
            last_formula_rc = (r, c)
            if data[12] == 0xFF and data[13] == 0xFF:
                if data[6] == 0:  # String result follows in STRING (0x0207)
                    continue
            else:
                num = struct.unpack_from('<d', data, 6)[0]
                cells.setdefault(r, {})[c] = _fmt_num(num)
        elif rid == 0x0207 and last_formula_rc is not None and len(data) >= 3:  # STRING
            cch = struct.unpack_from('<H', data, 0)[0]
            fl = data[2]
            val = data[3:3 + cch * 2].decode('utf-16-le', 'ignore') if (fl & 1) else data[3:3 + cch].decode('latin-1', 'ignore')
            cells.setdefault(last_formula_rc[0], {})[last_formula_rc[1]] = val.strip()
            last_formula_rc = None

    if not cells:
        return [], []
    row_nums = sorted(cells.keys())
    max_col = max((max(row.keys()) for row in cells.values() if row), default=0)
    parsed_rows = []
    for rn in row_nums:
        row_map = cells[rn]
        rl = [row_map.get(c, '') for c in range(max_col + 1)]
        if any(x != '' for x in rl):
            parsed_rows.append(rl)
    if not parsed_rows:
        return [], []
    headers = parsed_rows[0]
    width = len(headers)
    rows = [r + [''] * max(0, width - len(r)) for r in parsed_rows[1:]]
    return headers, rows


def read_xls(path: Path) -> Tuple[List[str], List[List[str]]]:
    """Read .xls files in any real-world format: BIFF8 binary, renamed .xlsx, HTML table, or XML 2003."""
    raw = path.read_bytes()
    # 1. Renamed .xlsx (ZIP header)
    if raw[:4] == b'PK\x03\x04':
        return read_xlsx(path)
    # 2. Binary OLE2 / BIFF8 .xls
    if raw[:8] == b'\xd0\xcf\x11\xe0\xa1\xb1\x1a\xe1':
        wb = _ole2_extract_workbook(raw)
        return _parse_biff8_first_sheet(wb)
    # 3. Text-based .xls (HTML table or SpreadsheetML 2003 XML exported by web platforms)
    text = ''
    for enc in ('utf-8-sig', 'gb18030', 'utf-16', 'latin-1'):
        try:
            text = raw.decode(enc)
            break
        except Exception:
            continue
    head = text[:512].lower()
    if '<workbook' in head or 'urn:schemas-microsoft-com:office:spreadsheet' in head:
        root = ET.fromstring(text)
        parsed_rows: List[List[str]] = []
        for row_el in root.iter():
            if row_el.tag.endswith('Row'):
                row_vals = []
                for cell in row_el:
                    if cell.tag.endswith('Cell'):
                        idx_attr = None
                        for k, v in cell.attrib.items():
                            if k.endswith('Index') and v.isdigit():
                                idx_attr = int(v) - 1
                        if idx_attr is not None:
                            while len(row_vals) < idx_attr:
                                row_vals.append('')
                        val = ''.join(el.text or '' for el in cell.iter() if el.tag.endswith('Data')).strip()
                        row_vals.append(val)
                if any(x != '' for x in row_vals):
                    parsed_rows.append(row_vals)
        if not parsed_rows:
            return [], []
        w = len(parsed_rows[0])
        return parsed_rows[0], [r + [''] * max(0, w - len(r)) for r in parsed_rows[1:]]
    if '<table' in text.lower() or '<tr' in text.lower():
        p = _HtmlTableParser()
        p.feed(text)
        if not p.rows:
            return [], []
        w = len(p.rows[0])
        return p.rows[0], [r + [''] * max(0, w - len(r)) for r in p.rows[1:]]
    raise ValueError('无法识别该 .xls 文件的内部格式，建议在 Excel 中另存为 .xlsx 后重试')


def export_template(template_kind: str, out_path: Path) -> Dict[str, Any]:
    kind = (template_kind or 'xmol').lower()
    if kind == 'xmol':
        epc1, _ = make_u9_epc(0x0502, 1, 0x0001)
        epc2, _ = make_u9_epc(0x0502, 2, 0x0002)
        sample = [
            ['', '4892-02-8', 'methyl thiosalicylate', '硫代水杨酸甲酯', '', '乐研', '', '98%', '5g', '1', '', 'Fridge-C8', '', '', '', datetime.now().strftime('%Y-%m-%d'), '示例用户', '', epc1, '在库'],
            ['', '109-65-9', 'n-Butyl bromide', '1-溴丁烷', '', '安耐吉', '', '99%', '100mL', '1', '', 'Cabinet-C4', '', '', '', datetime.now().strftime('%Y-%m-%d'), '示例用户', '', epc2, '在库'],
        ]
        write_xlsx(out_path, XMOL_COLUMNS, sample, sheet_name='X-MOL试剂库')
    elif kind == 'cheminventory':
        epc1, _ = make_u9_epc(0x0502, 1, 0x0001)
        sample = [
            ['4-Bromobenzonitrile', '623-00-7', 'C7H4BrN', 'Cabinet-C7-2', '25', 'g', 'Leyan', '', '98%', epc1, 'Lab', datetime.now().strftime('%Y-%m-%d'), '', '在库'],
        ]
        write_xlsx(out_path, CHEMINVENTORY_COLUMNS, sample, sheet_name='ChemInventory')
    elif kind == 'csv':
        epc1, _ = make_u9_epc(0x0502, 1, 0x0001)
        out_path.parent.mkdir(parents=True, exist_ok=True)
        with out_path.open('w', encoding='utf-8-sig', newline='') as f:
            w = csv.writer(f)
            w.writerow(XMOL_COLUMNS)
            w.writerow(['', '623-00-7', '4-Bromobenzonitrile', '4-溴苯腈', '', '乐研', '', '98%', '25g', '1', '', 'Cabinet-C7-2', '', '', '', datetime.now().strftime('%Y-%m-%d'), '示例用户', '', epc1, '在库'])
    elif kind == 'sdf':
        out_path.parent.mkdir(parents=True, exist_ok=True)
        if HAS_RDKIT:
            m = Chem.MolFromSmiles('N#Cc1ccc(Br)cc1')
            m.SetProp('_Name', '4-Bromobenzonitrile')
            m.SetProp('CAS', '623-00-7')
            m.SetProp('Name_ZH', '4-溴苯腈')
            m.SetProp('Brand', '乐研')
            m.SetProp('Spec', '25g')
            m.SetProp('Location', 'Cabinet-C7-2')
            m.SetProp('Status', '在库')
            w = Chem.SDWriter(str(out_path))
            w.write(m)
            w.close()
        else:
            out_path.write_text('', encoding='utf-8')
    else:
        raise ValueError(f'不支持的模板类型：{kind}')
    return {'path': str(out_path), 'template': kind}


# =============================================================================
# 4. Offline CAS Lookup & RDKit Chemistry Helpers
# =============================================================================

_CAS_CON_CACHE: Optional[sqlite3.Connection] = None
_CAS_DB_PATH_CACHE: Optional[Path] = None


def find_cas_db() -> Optional[Path]:
    global _CAS_DB_PATH_CACHE
    if _CAS_DB_PATH_CACHE and _CAS_DB_PATH_CACHE.is_file():
        return _CAS_DB_PATH_CACHE
    candidates = [
        SCRIPT_DIR / 'chemistry_runtime' / 'cas_lookup.sqlite3',
        SCRIPT_DIR.parent / 'out' / 'Studio-1.1.13.0' / 'chemistry_runtime' / 'cas_lookup.sqlite3',
        SCRIPT_DIR.parent / 'out' / 'Studio' / 'chemistry_runtime' / 'cas_lookup.sqlite3',
    ]
    for c in candidates:
        if c.is_file():
            _CAS_DB_PATH_CACHE = c
            return c
    return None


def _cas_conn() -> Optional[sqlite3.Connection]:
    global _CAS_CON_CACHE
    if _CAS_CON_CACHE is not None:
        return _CAS_CON_CACHE
    p = find_cas_db()
    if not p:
        return None
    _CAS_CON_CACHE = sqlite3.connect(p.as_uri() + '?mode=ro', uri=True, check_same_thread=False)
    return _CAS_CON_CACHE


def lookup_inchi_by_cas(cas: str) -> Optional[str]:
    cas = (cas or '').strip()
    if not re.fullmatch(r'\d{2,7}-\d{2}-\d', cas):
        return None
    con = _cas_conn()
    if not con:
        return None
    try:
        row = con.execute('SELECT inchi FROM lookup WHERE cas = ? LIMIT 1', (cas,)).fetchone()
        if row and row[0]:
            return row[0]
        row = con.execute('SELECT inchi FROM candidates WHERE cas = ? LIMIT 1', (cas,)).fetchone()
        if row and row[0]:
            return row[0]
    except sqlite3.Error:
        return None
    return None


def mol_features(mol) -> Dict[str, Any]:
    if not HAS_RDKIT or mol is None:
        return {'smiles': '', 'inchikey': '', 'formula': '', 'mw': 0.0, 'carbon_count': 0, 'fp_blob': b''}
    try:
        smiles = Chem.MolToSmiles(mol, isomericSmiles=True)
        try:
            inchikey = Chem.MolToInchiKey(mol) or ''
        except Exception:
            inchikey = ''
        formula = rdMolDescriptors.CalcMolFormula(mol)
        mw = round(float(Descriptors.MolWt(mol)), 2)
        carbon_count = sum(1 for a in mol.GetAtoms() if a.GetAtomicNum() == 6)
        fp = Chem.PatternFingerprint(mol, fpSize=512)
        fp_blob = DataStructs.BitVectToBinaryText(fp)
        return {
            'smiles': smiles,
            'inchikey': inchikey,
            'formula': formula,
            'mw': mw,
            'carbon_count': carbon_count,
            'fp_blob': fp_blob,
        }
    except Exception:
        return {'smiles': '', 'inchikey': '', 'formula': '', 'mw': 0.0, 'carbon_count': 0, 'fp_blob': b''}


_OPSIN_CACHE: Dict[str, str] = {}
_OPSIN_RUNTIME_CACHE: Optional[Tuple[Path, Path]] = None


def find_opsin_runtime() -> Optional[Tuple[Path, Path]]:
    """Locate bundled local Java + opsin.jar for 100% offline English name -> SMILES conversion."""
    global _OPSIN_RUNTIME_CACHE
    if _OPSIN_RUNTIME_CACHE and _OPSIN_RUNTIME_CACHE[0].is_file() and _OPSIN_RUNTIME_CACHE[1].is_file():
        return _OPSIN_RUNTIME_CACHE
    for rt in (
        SCRIPT_DIR / 'chemistry_runtime',
        SCRIPT_DIR.parent / 'out' / 'Studio-1.1.13.0' / 'chemistry_runtime',
        SCRIPT_DIR.parent / 'out' / 'Studio' / 'chemistry_runtime',
    ):
        jar = rt / 'opsin.jar'
        if jar.is_file():
            javas = sorted(rt.glob('java/**/java.exe')) or sorted(rt.glob('java/**/java'))
            if javas:
                _OPSIN_RUNTIME_CACHE = (javas[0], jar)
                return _OPSIN_RUNTIME_CACHE
    return None


def opsin_names_to_smiles(names: List[str], timeout: int = 45) -> Dict[str, str]:
    """Batch-resolve English chemical names to SMILES using bundled local OPSIN (100% offline)."""
    out: Dict[str, str] = {}
    todo: List[str] = []
    seen = set()
    for raw in names:
        nm = (raw or '').strip()
        if not nm or nm in seen:
            continue
        seen.add(nm)
        if nm in _OPSIN_CACHE:
            if _OPSIN_CACHE[nm]:
                out[nm] = _OPSIN_CACHE[nm]
            continue
        if nm.lower() == 'iodine':
            _OPSIN_CACHE[nm] = 'II'
            out[nm] = 'II'
            continue
        todo.append(re.sub(r'[\r\n]+', ' ', nm).strip())
    if not todo:
        return out
    rt = find_opsin_runtime()
    if not rt:
        return out
    java_exe, opsin_jar = rt
    try:
        proc = subprocess.run(
            [str(java_exe), '-jar', str(opsin_jar), '-osmi'],
            input=('\n'.join(todo) + '\n').encode('utf-8'),
            capture_output=True,
            cwd=str(opsin_jar.parent),
            timeout=timeout,
            creationflags=getattr(subprocess, 'CREATE_NO_WINDOW', 0),
        )
        lines = proc.stdout.decode('utf-8', errors='replace').splitlines()
        for nm, smi_raw in zip(todo, lines):
            smi = (smi_raw or '').strip()
            if smi and HAS_RDKIT and Chem.MolFromSmiles(smi) is not None:
                _OPSIN_CACHE[nm] = smi
                out[nm] = smi
            else:
                _OPSIN_CACHE[nm] = ''
    except Exception:
        return out
    return out


def enrich_molecule(cas: str = '', smiles: str = '', name_en: str = '', use_opsin: bool = True) -> Dict[str, Any]:
    if not HAS_RDKIT:
        return {'smiles': smiles or '', 'inchikey': '', 'formula': '', 'mw': 0.0, 'carbon_count': 0, 'fp_blob': b''}
    mol = None
    if smiles:
        mol = Chem.MolFromSmiles(smiles.strip())
    if mol is None and cas:
        inchi = lookup_inchi_by_cas(cas)
        if inchi:
            mol = Chem.MolFromInchi(inchi)
    if mol is None and use_opsin and name_en and name_en.strip():
        resolved = opsin_names_to_smiles([name_en.strip()]).get(name_en.strip(), '')
        if resolved:
            mol = Chem.MolFromSmiles(resolved)
    return mol_features(mol)


def render_smiles_png_b64(smiles: str, width: int = 240, height: int = 160) -> str:
    if not HAS_RDKIT or not smiles:
        return ''
    try:
        if '>' in smiles:
            rxn = rdChemReactions.ReactionFromSmarts(smiles, useSmiles=True)
            if rxn is None:
                return ''
            drawer = rdMolDraw2D.MolDraw2DCairo(width, height)
            drawer.DrawReaction(rxn)
            drawer.FinishDrawing()
            return base64.b64encode(drawer.GetDrawingText()).decode('ascii')
        mol = Chem.MolFromSmiles(smiles)
        if mol is None:
            return ''
        drawer = rdMolDraw2D.MolDraw2DCairo(width, height)
        drawer.DrawMolecule(mol)
        drawer.FinishDrawing()
        return base64.b64encode(drawer.GetDrawingText()).decode('ascii')
    except Exception:
        return ''


@functools.lru_cache(maxsize=512)
def render_smiles_svg(smiles: str, width: int = 340, height: int = 160, dark: bool = False) -> str:
    """Render a molecule or reaction SMILES to crisp transparent-background SVG via RDKit."""
    if not HAS_RDKIT or not smiles:
        return ''
    try:
        w = max(80, min(int(width), 1200))
        h = max(60, min(int(height), 800))
        drawer = rdMolDraw2D.MolDraw2DSVG(w, h)
        opts = drawer.drawOptions()
        opts.clearBackground = False
        try:
            opts.padding = 0.12
            opts.bondLineWidth = 1.6
        except Exception:
            pass
        if dark:
            try:
                opts.setBackgroundColour((0, 0, 0, 0))
                opts.updateAtomPalette({
                    0: (0.88, 0.91, 0.96),
                    6: (0.88, 0.91, 0.96),
                    7: (0.49, 0.72, 1.0),
                    8: (0.98, 0.45, 0.52),
                    9: (0.45, 0.92, 0.65),
                    15: (1.0, 0.68, 0.35),
                    16: (0.98, 0.82, 0.32),
                    17: (0.40, 0.88, 0.55),
                    35: (0.92, 0.55, 0.38),
                    53: (0.78, 0.56, 0.98),
                })
                opts.setSymbolColour((0.88, 0.91, 0.96))
            except Exception:
                pass
        if '>' in smiles:
            rxn = rdChemReactions.ReactionFromSmarts(smiles, useSmiles=True)
            if rxn is None:
                return ''
            drawer.DrawReaction(rxn)
        else:
            mol = Chem.MolFromSmiles(smiles)
            if mol is None:
                return ''
            n_atoms = mol.GetNumAtoms()
            try:
                if n_atoms > 60:
                    opts.bondLineWidth = 1.0
                    opts.padding = 0.14
                    opts.minFontSize = 6
                elif n_atoms > 35:
                    opts.bondLineWidth = 1.25
                    opts.padding = 0.13
                    opts.minFontSize = 7
            except Exception:
                pass
            drawer.DrawMolecule(mol)
        drawer.FinishDrawing()
        svg = drawer.GetDrawingText()
        # Ensure responsive sizing and remove opaque background rect if any
        svg = re.sub(r"<rect[^>]*style='opacity:1\.0;fill:#FFFFFF[^>]*/>", '', svg, flags=re.IGNORECASE)
        # Ensure large molecules always scale down to fit inside any preview container without clipping
        svg = re.sub(r"(<svg[^>]*?)\swidth=['\"][^'\"]*['\"]", r"\1 width='100%'", svg, count=1)
        svg = re.sub(r"(<svg[^>]*?)\sheight=['\"][^'\"]*['\"]", r"\1 height='100%'", svg, count=1)
        if 'preserveAspectRatio=' not in svg[:260]:
            svg = re.sub(r"(<svg\b)", r"\1 preserveAspectRatio='xMidYMid meet'", svg, count=1)
        if dark:
            svg = svg.replace('stroke:#000000', 'stroke:#e2e8f0').replace('fill:#000000', 'fill:#e2e8f0')
        return svg
    except Exception:
        return ''


def smiles_to_cdxml(smiles: str) -> str:
    if not HAS_RDKIT or not smiles:
        return ''
    mol = Chem.MolFromSmiles(smiles)
    if mol is None:
        return ''
    if chem_open is not None and hasattr(chem_open, 'to_cdxml'):
        try:
            return chem_open.to_cdxml(mol)
        except Exception:
            pass
    # Minimal fallback CDXML generator using RDKit 2D coords (14.4 pt ACS standard bond length)
    from rdkit.Chem import AllChem
    AllChem.Compute2DCoords(mol)
    conf = mol.GetConformer()
    scale = 14.4
    xs = [conf.GetAtomPosition(i).x * scale for i in range(mol.GetNumAtoms())]
    ys = [-conf.GetAtomPosition(i).y * scale for i in range(mol.GetNumAtoms())]
    min_x = min(xs) if xs else 0.0
    min_y = min(ys) if ys else 0.0
    nodes = []
    for i, atom in enumerate(mol.GetAtoms()):
        ax = xs[i] - min_x + 40.0
        ay = ys[i] - min_y + 40.0
        el = atom.GetAtomicNum()
        sym = atom.GetSymbol()
        extra = f' Element="{el}"' if el != 6 else ''
        chg = f' Charge="{atom.GetFormalCharge()}"' if atom.GetFormalCharge() else ''
        label = f'<t p="{ax:.2f} {ay:.2f}"><s font="3" size="10">{_xml_escape(sym)}</s></t>' if el != 6 else ''
        nodes.append(f'<n id="{i + 10}" p="{ax:.2f} {ay:.2f}"{extra}{chg}>{label}</n>')
    bonds = []
    for j, bond in enumerate(mol.GetBonds()):
        btype = bond.GetBondType()
        order = '2' if btype == Chem.BondType.DOUBLE else ('3' if btype == Chem.BondType.TRIPLE else ('1.5' if btype == Chem.BondType.AROMATIC else '1'))
        bonds.append(f'<b id="{j + 1000}" B="{bond.GetBeginAtomIdx() + 10}" E="{bond.GetEndAtomIdx() + 10}" Order="{order}"/>')
    return (
        '<?xml version="1.0" encoding="UTF-8"?>'
        '<CDXML><page id="1"><fragment id="2">'
        + ''.join(nodes) + ''.join(bonds)
        + '</fragment></page></CDXML>'
    )


def _fp_substructure_match(query_fp_bytes: bytes, target_fp_bytes: bytes) -> bool:
    if not query_fp_bytes or not target_fp_bytes or len(query_fp_bytes) != len(target_fp_bytes):
        return True
    # Fast byte-wise bitmask screen: (q & t) == q
    for qb, tb in zip(query_fp_bytes, target_fp_bytes):
        if (qb & tb) != qb:
            return False
    return True


def rxn_smiles_to_cdxml(rxn_smiles: str, conditions_text: str = '', yield_pct: Optional[float] = None) -> str:
    """Build a complete ChemDraw/MoleculeStudio CDXML reaction (reactants + <arrow> + conditions + products)."""
    if not HAS_RDKIT or not rxn_smiles:
        return ''
    if '>' not in rxn_smiles:
        return smiles_to_cdxml(rxn_smiles)
    parts = rxn_smiles.split('>')
    r_smis = [s.strip() for s in (parts[0] if len(parts) >= 1 else '').split('.') if s.strip()]
    a_smis = [s.strip() for s in (parts[1] if len(parts) == 3 else '').split('.') if s.strip()]
    p_smis = [s.strip() for s in (parts[-1] if len(parts) >= 2 else '').split('.') if s.strip()]
    from rdkit.Chem import AllChem
    scale = 14.4
    next_id = 10
    frags_xml: List[str] = []
    texts_xml: List[str] = []
    cy = 180.0
    cur_x = 40.0

    def _emit_mol(smi: str, x_start: float, y_center: float, mol_scale: float = scale) -> Tuple[float, float]:
        nonlocal next_id
        m = Chem.MolFromSmiles(smi)
        if m is None or m.GetNumAtoms() == 0:
            return x_start, x_start
        AllChem.Compute2DCoords(m)
        conf = m.GetConformer()
        xs = [conf.GetAtomPosition(i).x * mol_scale for i in range(m.GetNumAtoms())]
        ys = [-conf.GetAtomPosition(i).y * mol_scale for i in range(m.GetNumAtoms())]
        min_x, max_x = min(xs), max(xs)
        mid_y = (min(ys) + max(ys)) * 0.5
        atom_ids: List[int] = []
        nodes: List[str] = []
        for i, atom in enumerate(m.GetAtoms()):
            aid = next_id
            next_id += 1
            atom_ids.append(aid)
            ax = xs[i] - min_x + x_start
            ay = ys[i] - mid_y + y_center
            el = atom.GetAtomicNum()
            sym = atom.GetSymbol()
            extra = f' Element="{el}"' if el != 6 else ''
            chg = f' Charge="{atom.GetFormalCharge()}"' if atom.GetFormalCharge() else ''
            label = f'<t p="{ax:.2f} {ay:.2f}"><s font="3" size="10">{_xml_escape(sym)}</s></t>' if el != 6 else ''
            nodes.append(f'<n id="{aid}" p="{ax:.2f} {ay:.2f}"{extra}{chg}>{label}</n>')
        bonds: List[str] = []
        for bond in m.GetBonds():
            bid = next_id
            next_id += 1
            bt = bond.GetBondType()
            order = '2' if bt == Chem.BondType.DOUBLE else ('3' if bt == Chem.BondType.TRIPLE else ('1.5' if bt == Chem.BondType.AROMATIC else '1'))
            bonds.append(f'<b id="{bid}" B="{atom_ids[bond.GetBeginAtomIdx()]}" E="{atom_ids[bond.GetEndAtomIdx()]}" Order="{order}"/>')
        fid = next_id
        next_id += 1
        frags_xml.append(f'<fragment id="{fid}">{"".join(nodes)}{"".join(bonds)}</fragment>')
        return x_start, x_start + max(18.0, max_x - min_x)

    # Reactants
    for idx, smi in enumerate(r_smis):
        if idx > 0:
            tid = next_id
            next_id += 1
            texts_xml.append(f'<t id="{tid}" p="{cur_x + 8.0:.2f} {cy + 3.0:.2f}"><s font="3" size="12">+</s></t>')
            cur_x += 24.0
        _, end_x = _emit_mol(smi, cur_x, cy)
        cur_x = end_x + 18.0

    # Arrow in the middle
    arrow_x1 = cur_x + 6.0
    arrow_len = 86.0
    if conditions_text:
        longest_line = max((len(ln.strip()) for ln in conditions_text.splitlines() if ln.strip()), default=0)
        arrow_len = max(86.0, min(180.0, longest_line * 5.8 + 20.0))
    arrow_x2 = arrow_x1 + arrow_len
    arrow_mid = (arrow_x1 + arrow_x2) * 0.5
    arrow_id = next_id
    next_id += 1
    arrow_xml = (
        f'<arrow id="{arrow_id}" BoundingBox="{arrow_x1:.2f} {cy - 3.0:.2f} {arrow_x2:.2f} {cy + 3.0:.2f}" '
        f'Tail3D="{arrow_x1:.2f} {cy:.2f} 0" Head3D="{arrow_x2:.2f} {cy:.2f} 0" '
        f'LineWidth="0.60" FillType="None" ArrowheadType="Solid" ArrowheadHead="Full" '
        f'ArrowheadWidth="6" ArrowheadCenterSize="6" ArrowheadSize="8"/>'
    )

    # Reagents above arrow (small) & conditions text
    if a_smis:
        rx = arrow_x1 + 6.0
        for smi in a_smis:
            _, end_x = _emit_mol(smi, rx, cy - 34.0, mol_scale=11.0)
            rx = end_x + 12.0
    if conditions_text:
        cond_lines = [ln.strip() for ln in conditions_text.splitlines() if ln.strip()]
        if cond_lines:
            tid = next_id
            next_id += 1
            top_text = _xml_escape(cond_lines[0])
            texts_xml.append(f'<t id="{tid}" p="{arrow_mid:.2f} {cy - 12.0:.2f}" Justification="Center"><s font="3" size="10">{top_text}</s></t>')
        if len(cond_lines) > 1:
            tid = next_id
            next_id += 1
            bot_text = _xml_escape(' / '.join(cond_lines[1:]))
            texts_xml.append(f'<t id="{tid}" p="{arrow_mid:.2f} {cy + 18.0:.2f}" Justification="Center"><s font="3" size="10">{bot_text}</s></t>')

    # Products
    cur_x = arrow_x2 + 22.0
    prod_start_x = cur_x
    for idx, smi in enumerate(p_smis):
        if idx > 0:
            tid = next_id
            next_id += 1
            texts_xml.append(f'<t id="{tid}" p="{cur_x + 8.0:.2f} {cy + 3.0:.2f}"><s font="3" size="12">+</s></t>')
            cur_x += 24.0
        _, end_x = _emit_mol(smi, cur_x, cy)
        cur_x = end_x + 18.0
    if yield_pct is not None and p_smis:
        tid = next_id
        next_id += 1
        pmx = (prod_start_x + cur_x - 18.0) * 0.5
        texts_xml.append(f'<t id="{tid}" p="{pmx:.2f} {cy + 46.0:.2f}" Justification="Center"><s font="3" size="10">{yield_pct:g}%</s></t>')

    return (
        '<?xml version="1.0" encoding="UTF-8"?>\n'
        '<CDXML BondLength="14.40" LineWidth="0.60"><fonttable><font id="3" charset="iso-8859-1" name="Arial"/></fonttable>'
        f'<page id="1">{"".join(frags_xml)}{arrow_xml}{"".join(texts_xml)}</page></CDXML>'
    )


def _query_to_mol(query_smiles: str = '', query_cdxml: str = ''):
    if not HAS_RDKIT:
        return None
    if query_smiles:
        m = Chem.MolFromSmiles(query_smiles.strip())
        if m is not None:
            return m
        m = Chem.MolFromSmarts(query_smiles.strip())
        if m is not None:
            return m
    if query_cdxml:
        if chem_open is not None and hasattr(chem_open, 'one_molecule'):
            try:
                return chem_open.one_molecule(query_cdxml, 'text/xml', allow_disconnected=True)
            except Exception:
                pass
        frags = _extract_cdxml_fragments(query_cdxml)
        if frags:
            return frags[0]['mol']
    return None


# =============================================================================
# 5. CDXML Reaction Parser & NMR / Mnova Metadata Extractor
# =============================================================================

def _extract_cdxml_fragments(cdxml_text: str) -> List[Dict[str, Any]]:
    """Extract fragments (molecules) with their 2D center coordinates from CDXML."""
    if not HAS_RDKIT or not cdxml_text:
        return []
    try:
        root = ET.fromstring(cdxml_text)
    except Exception:
        return []
    frags: List[Dict[str, Any]] = []
    for frag in root.iter('fragment'):
        nodes: Dict[str, Tuple[int, float, float, int]] = {}
        xs: List[float] = []
        ys: List[float] = []
        for n in frag.findall('n'):
            nid = n.attrib.get('id')
            if not nid:
                continue
            ntype = n.attrib.get('NodeType', '')
            if ntype in ('Fragment', 'ExternalConnectionPoint'):
                continue
            el = int(n.attrib.get('Element', '6')) if n.attrib.get('Element', '6').isdigit() else 6
            chg = int(n.attrib.get('Charge', '0')) if re.fullmatch(r'-?\d+', n.attrib.get('Charge', '0')) else 0
            p = n.attrib.get('p', '0 0').split()
            x = float(p[0]) if len(p) >= 1 else 0.0
            y = float(p[1]) if len(p) >= 2 else 0.0
            xs.append(x)
            ys.append(y)
            nodes[nid] = (el, x, y, chg)
        if not nodes:
            continue
        rw = Chem.RWMol()
        id_to_idx: Dict[str, int] = {}
        atom_coords: List[Tuple[float, float]] = []
        for nid, (el, x, y, chg) in nodes.items():
            atom = Chem.Atom(el)
            if chg:
                atom.SetFormalCharge(chg)
            id_to_idx[nid] = rw.AddAtom(atom)
            atom_coords.append((x, y))
        for b in frag.findall('b'):
            b_id = b.attrib.get('B')
            e_id = b.attrib.get('E')
            if b_id not in id_to_idx or e_id not in id_to_idx or b_id == e_id:
                continue
            order = b.attrib.get('Order', '1')
            bt = Chem.BondType.SINGLE
            if order == '2':
                bt = Chem.BondType.DOUBLE
            elif order == '3':
                bt = Chem.BondType.TRIPLE
            elif order in ('1.5', 'dative'):
                bt = Chem.BondType.AROMATIC
            try:
                rw.AddBond(id_to_idx[b_id], id_to_idx[e_id], bt)
            except Exception:
                pass
        mol = rw.GetMol()
        # MoleculeStudio often stores all disconnected molecules in a single <fragment>.
        # Split into connected components so each molecule gets its own true 2D center (cx, cy).
        frag_maps: List[Tuple[int, ...]] = []
        try:
            sub_mols = Chem.GetMolFrags(mol, asMols=True, sanitizeFrags=False, fragsMolAtomMapping=frag_maps)
        except Exception:
            sub_mols = (mol,)
            frag_maps = [tuple(range(mol.GetNumAtoms()))]
        for sub_mol, idx_list in zip(sub_mols, frag_maps):
            try:
                Chem.SanitizeMol(sub_mol)
            except Exception:
                pass
            feat = mol_features(sub_mol)
            if feat['smiles'] and idx_list:
                c_xs = [atom_coords[i][0] for i in idx_list if i < len(atom_coords)]
                c_ys = [atom_coords[i][1] for i in idx_list if i < len(atom_coords)]
                if not c_xs:
                    c_xs, c_ys = xs, ys
                cx = (min(c_xs) + max(c_xs)) * 0.5
                cy = (min(c_ys) + max(c_ys)) * 0.5
                frags.append({'mol': sub_mol, 'cx': cx, 'cy': cy, 'min_x': min(c_xs), 'max_x': max(c_xs), **feat})
    return frags


def _element_xy(el: ET.Element) -> Tuple[Optional[float], Optional[float]]:
    bb = el.attrib.get('BoundingBox', '')
    nums = [float(v) for v in bb.split() if re.fullmatch(r'-?\d+(?:\.\d+)?', v)]
    if len(nums) == 4:
        return (nums[0] + nums[2]) * 0.5, (nums[1] + nums[3]) * 0.5
    p = el.attrib.get('p', '').split()
    if len(p) >= 2:
        try:
            return float(p[0]), float(p[1])
        except ValueError:
            pass
    return None, None


def _split_condition_chunks(text: str) -> List[str]:
    """Split multi-condition lines on commas/semicolons outside parentheses (preserving 1,4-dioxane, Pd(OAc)2, etc.)."""
    chunks: List[str] = []
    for raw_line in text.splitlines():
        line = raw_line.strip()
        if not line:
            continue
        buf: List[str] = []
        depth = 0
        i = 0
        n = len(line)
        while i < n:
            ch = line[i]
            if ch in '([{':
                depth += 1
                buf.append(ch)
            elif ch in ')]}':
                depth = max(0, depth - 1)
                buf.append(ch)
            elif depth == 0 and ch in ';；，':
                part = ''.join(buf).strip()
                if part:
                    chunks.append(part)
                buf = []
            elif depth == 0 and ch == ',':
                # Do NOT split chemical locants like "1,4-dioxane" or "2,6-lutidine"
                prev_d = i > 0 and line[i - 1].isdigit()
                next_d = i + 1 < n and line[i + 1].isdigit()
                if prev_d and next_d:
                    buf.append(ch)
                else:
                    part = ''.join(buf).strip()
                    if part:
                        chunks.append(part)
                    buf = []
            else:
                buf.append(ch)
            i += 1
        tail = ''.join(buf).strip()
        if tail:
            chunks.append(tail)
    return chunks


# Super-comprehensive chemical dictionaries for reaction condition extraction
_CATALYST_METAL_RE = re.compile(
    r'(?:^|[\s(\[\-+·])(?:'
    r'fac-|mer-|cis-|trans-|'
    r'Pd|Pt|Ni|Cu|Fe|Co|Rh|Ru|Ir|Au|Ag|Zn|Mn|Cr|Mo|Ti|Zr|Hf|Sc|La|Ce|Sm|Yb|In|Ga|Bi|Sn|Os|Re|AlCl|BF3|B\(C6F5\)3|TiCl|SnCl|ZnCl|ZnBr|FeCl|FeBr|CuCl|CuBr|CuI|CuOAc|Cu\(OAc\)|Cu\(OTf\)'
    r')(?:[A-Za-z0-9()\[\]{}\-·•\'\",+\s]*)'
)
_CATALYST_ORG_RE = re.compile(
    r'\b(?:'
    r'4CzIPN|3DPAFIPN|3DPA2FBN|4DPAIPN|Eosin\s*Y|Eosin\s*B|Rose\s*Bengal|Mes-?Acr|Acr\+|Riboflavin|TBADT|PTH|'
    r'ITX|TX|BP|DMAP|DABCO|DBU|DBN|TMG|BTMG|TBD|PPh3|PCy3|P\(t-?Bu\)3|BINAP|SEGPHOS|XPhos|SPhos|RuPhos|BrettPhos|'
    r'DavePhos|JohnPhos|Xantphos|dppf|dppp|dppe|dppb|dtbbpy|bpy|phen|neocuproine|bathophenanthroline|'
    r'Proline|L-Proline|D-Proline|TEMPO|NHPI|AIBN|BPO|NHC|IMes|IPr|cat\.?'
    r')\b',
    re.I,
)
_CATALYST_LOADING_RE = re.compile(r'(?:\d+(?:\.\d+)?\s*(?:mol\s*%|wt\s*%|%)|\bcat\.?\b)', re.I)
_BASE_OR_REAGENT_EXCLUDE_RE = re.compile(r'^(?:yield|产率|ee|dr|conv\.?|转化率)\b', re.I)

_SOLVENT_TOKENS = (
    r'1,4-dioxane|dioxane|2-MeTHF|MeTHF|THF|DMF|DMAc|DMA|DMSO|NMP|MeCN|CH3CN|ACN|HMPA|DMPU|DMI|'
    r'DCM|CH2Cl2|1,2-DCE|DCE|CHCl3|chloroform|CCl4|PhCl|chlorobenzene|o-DCB|PhCF3|TFT|HFIP|TFE|'
    r'MeOH|CH3OH|EtOH|i-?PrOH|IPA|n-?BuOH|t-?BuOH|tBuOH|ethylene\s+glycol|H2O|water|'
    r'Et2O|MTBE|TBME|DME|diglyme|CPME|anisole|PhOMe|'
    r'n-?hexane|hexane|pentane|heptane|cyclohexane|PE|petroleum\s+ether|toluene|PhMe|benzene|PhH|o-?xylene|m-?xylene|p-?xylene|xylene|mesitylene|'
    r'EtOAc|AcOEt|EA|acetone|MEK|AcOH|HOAc|TFA|HCOOH|pyridine|Py|Et3N|TEA|sulfolane|neat'
)
_SOLVENT_RE = re.compile(
    rf'(?<![A-Za-z0-9])(?:{_SOLVENT_TOKENS})(?:\s*/\s*(?:{_SOLVENT_TOKENS}))*(?![A-Za-z0-9])'
)
_WAVELENGTH_RE = re.compile(
    r'(\d{3}(?:\s*[-~–]\s*\d{3})?\s*nm|'
    r'(?:blue|purple|violet|cyan|green|white|red|uv)\s*LEDs?|'
    r'Kessil(?:\s*\d+\s*nm)?|CFL|\bUV\b|\bh[νv]\b|\bMW\b|microwave|微波|超声|ultrasound|\d+(?:\.\d+)?\s*mA)',
    re.I,
)
_TEMP_RE = re.compile(
    r'(-?\d+(?:\.\d+)?\s*(?:[-~–to]+\s*-?\d+(?:\.\d+)?\s*)?(?:°\s*C|℃|oC|K\b)|'
    r'\br\.?\s*t\.?(?![A-Za-z])|\bRT\b|room\s*temp\.?|\breflux\b|室温|回流|冰浴|加热)',
    re.I,
)
_TIME_RE = re.compile(
    r'(\d+(?:\.\d+)?\s*(?:[-~–]\s*\d+(?:\.\d+)?\s*)?(?:hrs?|hours?|h|mins?|minutes?|days?|d|小时|分钟|天)(?![A-Za-z])|'
    r'\bovernight\b|\bo\.?n\.?\b|过夜)',
    re.I,
)
_ATM_RE = re.compile(
    r'(?<![A-Za-z0-9])(CO2|CO|N2|Ar|O2|H2|air|氮气|氩气|空气|氧气|氢气|二氧化碳)(?![A-Za-z0-9])'
    r'(?:\s*\([^)]*\)|\s*(?:balloon|atm|\d+(?:\.\d+)?\s*(?:atm|bar|MPa)))?',
    re.I,
)
_AMOUNT_RE = re.compile(
    r'(\d+(?:\.\d+)?\s*(?:kg|mg|ug|μg|g|mmol|umol|μmol|mol|mL|ml|uL|μL|L|equiv\.?|eq\.?)(?![A-Za-z]))',
    re.I,
)


def _text_to_mmol(text: str, mw: float) -> Optional[float]:
    """Convert a mass (g/mg/kg/ug) or molar amount (mol/mmol/umol) string to mmol using MW."""
    if not text:
        return None
    # Prefer explicit molar units first (e.g. "0.20 mmol, 52 mg" -> 0.20 mmol directly)
    m_mol = re.search(r'(\d+(?:\.\d+)?)\s*(mmol|umol|μmol|mol)(?![A-Za-z])', text, re.I)
    if m_mol:
        val = float(m_mol.group(1))
        unit = m_mol.group(2).lower()
        if unit == 'mol':
            return val * 1000.0
        if unit in ('umol', 'μmol'):
            return val * 0.001
        return val
    # Otherwise convert mass to mmol via MW (g/mol == mg/mmol)
    if mw and mw > 0:
        m_mass = re.search(r'(\d+(?:\.\d+)?)\s*(kg|mg|ug|μg|g)(?![A-Za-z])', text, re.I)
        if m_mass:
            val = float(m_mass.group(1))
            unit = m_mass.group(2).lower()
            if unit == 'kg':
                grams = val * 1000.0
            elif unit == 'g':
                grams = val
            elif unit == 'mg':
                grams = val * 0.001
            else:
                grams = val * 1e-6
            return (grams / mw) * 1000.0
    return None


def parse_reaction_cdxml(cdxml_text: str) -> Dict[str, Any]:
    """Parse MoleculeStudio / ChemDraw reaction CDXML using 3-zone spatial layout (left=reactants, arrow=conditions/reagents, right=products/yield/mass)."""
    result: Dict[str, Any] = {
        'reactants': [],
        'reagents': [],
        'products': [],
        'rxn_smiles': '',
        'conditions_text': '',
        'catalyst': '',
        'solvent': '',
        'wavelength': '',
        'temperature': '',
        'time_text': '',
        'atmosphere': '',
        'yield_pct': None,
        'reactant_amount': '',
        'product_amount': '',
        'raw_cdxml': cdxml_text,
    }
    if not cdxml_text:
        return result
    try:
        root = ET.fromstring(cdxml_text)
    except Exception:
        return result

    # 1. Locate reaction arrow bounding box (prefer exact Head3D/Tail3D over BoundingBox)
    arrow_x_min, arrow_x_max, arrow_cy = None, None, None
    for el in root.iter():
        tag = el.tag.split('}')[-1]
        is_arrow = (tag == 'arrow') or (tag == 'graphic' and el.attrib.get('ArrowType'))
        if not is_arrow:
            continue
        head = el.attrib.get('Head3D', '').split()
        tail = el.attrib.get('Tail3D', '').split()
        if len(head) >= 2 and len(tail) >= 2:
            try:
                arrow_x_min = min(float(tail[0]), float(head[0]))
                arrow_x_max = max(float(tail[0]), float(head[0]))
                arrow_cy = (float(tail[1]) + float(head[1])) * 0.5
                break
            except ValueError:
                pass
        bb = el.attrib.get('BoundingBox', '')
        nums = [float(v) for v in bb.split() if re.fullmatch(r'-?\d+(?:\.\d+)?', v)]
        if len(nums) == 4:
            arrow_x_min = min(nums[0], nums[2])
            arrow_x_max = max(nums[0], nums[2])
            arrow_cy = (nums[1] + nums[3]) * 0.5
            break

    # 2. Extract molecule fragments & classify by 3-zone layout (left=reactant, over/under arrow=reagent, right=product)
    frags = _extract_cdxml_fragments(cdxml_text)
    if frags:
        if arrow_x_min is not None and arrow_x_max is not None:
            for f in frags:
                item = {k: f[k] for k in ('smiles', 'inchikey', 'formula', 'mw', 'carbon_count')}
                if f['cx'] < arrow_x_min:
                    result['reactants'].append(item)
                elif f['cx'] > arrow_x_max:
                    result['products'].append(item)
                else:
                    # Anything drawn above or below the arrow is ALWAYS a reagent/condition, never a product!
                    result['reagents'].append(item)
            # Fallback: if a wide arrow spans under all molecules leaving 0 reactants & 0 products,
            # classify by left-to-right x order so the reaction still has proper reactants & product.
            if not result['reactants'] and not result['products'] and len(frags) >= 2:
                result['reagents'].clear()
                ordered = sorted(frags, key=lambda d: d['cx'])
                for f in ordered[:-1]:
                    result['reactants'].append({k: f[k] for k in ('smiles', 'inchikey', 'formula', 'mw', 'carbon_count')})
                last = ordered[-1]
                result['products'].append({k: last[k] for k in ('smiles', 'inchikey', 'formula', 'mw', 'carbon_count')})
        else:
            if len(frags) >= 2:
                frags.sort(key=lambda d: d['cx'])
                for f in frags[:-1]:
                    result['reactants'].append({k: f[k] for k in ('smiles', 'inchikey', 'formula', 'mw', 'carbon_count')})
                last = frags[-1]
                result['products'].append({k: last[k] for k in ('smiles', 'inchikey', 'formula', 'mw', 'carbon_count')})
            else:
                only = frags[0]
                result['products'].append({k: only[k] for k in ('smiles', 'inchikey', 'formula', 'mw', 'carbon_count')})

    r_smi = '.'.join(x['smiles'] for x in result['reactants'])
    a_smi = '.'.join(x['smiles'] for x in result['reagents'])
    p_smi = '.'.join(x['smiles'] for x in result['products'])
    if r_smi or a_smi or p_smi:
        result['rxn_smiles'] = f'{r_smi}>{a_smi}>{p_smi}'

    # 3. Extract top-level text blocks (skipping atom labels inside <n>) with their 2D coordinates
    atom_text_ids = set()
    for n_el in root.iter('n'):
        for t_el in n_el.findall('t'):
            atom_text_ids.add(id(t_el))

    left_texts: List[str] = []
    arrow_texts: List[str] = []
    right_texts: List[str] = []

    arrow_pad = 12.0
    for t_el in root.iter('t'):
        if id(t_el) in atom_text_ids:
            continue
        content = ''.join((s.text or '') for s in t_el.findall('s')).strip()
        if not content:
            continue
        if len(content) <= 2 and re.fullmatch(r'[A-Z][a-z]?', content):
            continue
        tx, ty = _element_xy(t_el)
        if arrow_x_min is not None and arrow_x_max is not None and tx is not None:
            if tx < arrow_x_min - arrow_pad:
                left_texts.append(content)
            elif tx > arrow_x_max + arrow_pad:
                right_texts.append(content)
            else:
                arrow_texts.append(content)
        else:
            arrow_texts.append(content)

    # 4. Extract reactant amounts (below reactants) & product yield + amounts (below products)
    reactant_amts: List[str] = []
    for line in left_texts:
        amts = _AMOUNT_RE.findall(line)
        if amts:
            reactant_amts.append(line)
    if reactant_amts:
        result['reactant_amount'] = '; '.join(reactant_amts)

    product_amts: List[str] = []
    for line in right_texts:
        m_yield = re.search(r'(?:yield|产率)\s*[=:]?\s*(\d+(?:\.\d+)?)\s*%', line, re.I)
        if m_yield:
            try:
                result['yield_pct'] = float(m_yield.group(1))
            except ValueError:
                pass
            continue
        # Bare percentage in the product zone (e.g. "90%" right below product)
        m_bare_yield = re.fullmatch(r'\s*(\d+(?:\.\d+)?)\s*%\s*', line)
        if m_bare_yield and result['yield_pct'] is None:
            try:
                result['yield_pct'] = float(m_bare_yield.group(1))
            except ValueError:
                pass
            continue
        if _AMOUNT_RE.search(line):
            product_amts.append(line)
    if product_amts:
        result['product_amount'] = '; '.join(product_amts)

    # Auto-calculate yield from reactant & product mass/molar amounts whenever explicit yield is absent
    if result['yield_pct'] is None and result['reactant_amount'] and result['product_amount']:
        r_mws = [float(x.get('mw') or 0.0) for x in result['reactants']]
        p_mws = [float(x.get('mw') or 0.0) for x in result['products']]
        r_mmols = []
        for idx_l, line in enumerate(reactant_amts):
            mw = r_mws[idx_l] if idx_l < len(r_mws) else (r_mws[0] if r_mws else 0.0)
            mm = _text_to_mmol(line, mw)
            if mm and mm > 0:
                r_mmols.append(mm)
        p_mmols = []
        for idx_p, line in enumerate(product_amts):
            mw = p_mws[idx_p] if idx_p < len(p_mws) else (p_mws[0] if p_mws else 0.0)
            mm = _text_to_mmol(line, mw)
            if mm and mm > 0:
                p_mmols.append(mm)
        if r_mmols and p_mmols:
            limiting_r = min(r_mmols)
            calc_yield = round((p_mmols[0] / limiting_r) * 100.0, 1)
            if 0.0 <= calc_yield <= 200.0:
                result['yield_pct'] = calc_yield

    # Also check arrow_texts in case yield was placed near the arrow with explicit "Yield ="
    cond_lines: List[str] = []
    for line in arrow_texts:
        m_yield = re.search(r'(?:yield|产率)\s*[=:]?\s*(\d+(?:\.\d+)?)\s*%', line, re.I)
        if m_yield and result['yield_pct'] is None:
            try:
                result['yield_pct'] = float(m_yield.group(1))
            except ValueError:
                pass
            continue
        cond_lines.append(line)

    if result['reagents']:
        cond_lines.append('箭头试剂: ' + ', '.join(x['smiles'] for x in result['reagents']))
    cond_all = '\n'.join(cond_lines).strip()
    result['conditions_text'] = cond_all

    # 5. Parse multi-condition single lines & super-detailed chemical dictionary matching
    chunks = _split_condition_chunks(cond_all)
    catalysts: List[str] = []
    solvents: List[str] = []
    wavelengths: List[str] = []
    temps: List[str] = []
    times: List[str] = []
    atms: List[str] = []

    def add_unique(lst: List[str], val: str) -> None:
        v = val.strip()
        if v and v not in lst:
            lst.append(v)

    for chunk in chunks:
        # Solvent (can coexist with temp/atm on the same line, e.g. "DMSO, r.t. N2")
        for m in _SOLVENT_RE.finditer(chunk):
            add_unique(solvents, m.group(0))
        # Wavelength / light / energy
        for m in _WAVELENGTH_RE.finditer(chunk):
            add_unique(wavelengths, m.group(0))
        # Temperature
        for m in _TEMP_RE.finditer(chunk):
            add_unique(temps, m.group(0))
        # Time
        for m in _TIME_RE.finditer(chunk):
            add_unique(times, m.group(0))
        # Atmosphere
        for m in _ATM_RE.finditer(chunk):
            add_unique(atms, m.group(0))
        # Catalyst: matches metal complex, known organocatalyst/photocatalyst, OR any arrow-zone entry with mol% / % loading!
        if not _BASE_OR_REAGENT_EXCLUDE_RE.search(chunk) and not chunk.startswith('箭头试剂:'):
            if _CATALYST_METAL_RE.search(chunk) or _CATALYST_ORG_RE.search(chunk) or _CATALYST_LOADING_RE.search(chunk):
                # Strip trailing pure solvent/temp/atm fragments if everything was written on one space-separated line
                cat_clean = chunk
                add_unique(catalysts, cat_clean)

    result['catalyst'] = ', '.join(catalysts)
    result['solvent'] = ', '.join(solvents)
    result['wavelength'] = ', '.join(wavelengths)
    result['temperature'] = ', '.join(temps)
    result['time_text'] = ', '.join(times)
    result['atmosphere'] = ', '.join(atms)

    return result


def _classify_nmr_label(sp: Dict[str, Any]) -> str:
    """Return human-readable spectrum type such as '1H NMR', '13C NMR', 'HSQC', 'DEPT-135'."""
    pul = (sp.get('pulprog') or '').lower()
    exp = (sp.get('experiment') or '').lower()
    combo = f'{pul} {exp}'
    nuc1 = (sp.get('nucleus') or '').strip()
    nuc2 = (sp.get('nucleus2') or '').strip()
    for key, label in (
        ('hsqc', 'HSQC'), ('hmbc', 'HMBC'), ('cosy', 'COSY'), ('noesy', 'NOESY'),
        ('roesy', 'ROESY'), ('tocsy', 'TOCSY'), ('inadequate', 'INADEQUATE'),
        ('dept135', 'DEPT-135'), ('dept90', 'DEPT-90'), ('dept45', 'DEPT-45'), ('dept', 'DEPT'),
        ('jmod', 'APT'), ('apt', 'APT'),
    ):
        if key in combo:
            if sp.get('is_2d') and nuc1 and nuc2 and nuc2 != nuc1:
                return f'{label} ({nuc1}-{nuc2})'
            return label
    if sp.get('is_2d') and nuc1 and nuc2:
        return f'2D ({nuc1}-{nuc2})'
    if nuc1:
        return f'{nuc1} NMR' if 'nmr' not in nuc1.lower() else nuc1
    if exp:
        return sp.get('experiment', '').strip()
    return 'NMR'


def _format_spectrum_brief(sp: Dict[str, Any]) -> str:
    label = _classify_nmr_label(sp)
    details: List[str] = []
    if sp.get('solvent'):
        details.append(str(sp['solvent']))
    if sp.get('freq_mhz'):
        try:
            details.append(f'{int(round(float(sp["freq_mhz"])))}MHz')
        except Exception:
            pass
    if sp.get('scans') is not None:
        details.append(f'NS={sp["scans"]}')
    return f'{label} ({", ".join(details)})' if details else label


def parse_bruker_acqus(acqus_path: Path) -> Dict[str, Any]:
    """Read Bruker TopSpin acqus plain-text metadata in <0.2ms."""
    fields: Dict[str, str] = {}
    wanted = {'NUC1', 'NUC2', 'SOLVENT', 'NS', 'DS', 'BF1', 'PULPROG', 'EXP', 'TE', 'DATE'}
    with acqus_path.open('r', encoding='latin-1', errors='ignore') as f:
        for line in f:
            if not line.startswith('##$'):
                continue
            eq = line.find('=')
            if eq < 0:
                continue
            key = line[3:eq].strip()
            if key in wanted:
                val = line[eq + 1:].strip().strip('<>').strip()
                fields[key] = val
    is_2d = acqus_path.with_name('acqu2s').is_file()
    sp = {
        'expno': acqus_path.parent.name,
        'nucleus': fields.get('NUC1', ''),
        'nucleus2': fields.get('NUC2', '') if is_2d else '',
        'solvent': fields.get('SOLVENT', ''),
        'scans': int(fields['NS']) if fields.get('NS', '').isdigit() else None,
        'freq_mhz': round(float(fields['BF1']), 2) if re.fullmatch(r'\d+(?:\.\d+)?', fields.get('BF1', '')) else None,
        'pulprog': fields.get('PULPROG', ''),
        'experiment': fields.get('EXP', ''),
        'is_2d': is_2d,
    }
    sp['label'] = _classify_nmr_label(sp)
    return sp


def parse_mnova_metadata(mnova_path: Path) -> List[Dict[str, Any]]:
    """Extract per-spectrum nucleus, solvent, frequency, scans, experiment, pulse sequence from MestReNova .mnova."""
    data = mnova_path.read_bytes()
    strs = [m.group().decode('utf-16-be', 'ignore') for m in re.finditer(rb'(?:\x00[\x20-\x7e]){1,}', data)]
    spectra: List[Dict[str, Any]] = []
    cur: Dict[str, Any] = {}

    def flush():
        nonlocal cur
        if cur.get('nucleus') or cur.get('solvent') or cur.get('pulprog') or cur.get('experiment'):
            cur['label'] = _classify_nmr_label(cur)
            spectra.append(cur)
        cur = {}

    for i, s in enumerate(strs):
        if s == 'Origin' and i >= 1:
            val = strs[i - 1].strip()
            if val and not val.startswith('$') and len(val) <= 60:
                flush()
                cur = {'source': val}
        elif s == 'Solvent' and i >= 1:
            val = strs[i - 1].strip()
            if val and not val.startswith('$') and len(val) <= 32:
                cur['solvent'] = val
        elif s == 'Experiment' and i >= 1:
            val = strs[i - 1].strip()
            if val and not val.startswith('$') and len(val) <= 40:
                cur['experiment'] = val
                if any(k in val.lower() for k in ('2d', 'hsqc', 'hmbc', 'cosy', 'noesy', 'roesy', 'tocsy')):
                    cur['is_2d'] = True
        elif s == 'Pulse Sequence' and i >= 1:
            val = strs[i - 1].strip()
            if val and not val.startswith('$') and len(val) <= 48:
                cur['pulprog'] = val
        elif s == 'Spectrometer Frequency' and i >= 1:
            val = strs[i - 1].strip()
            m_f = re.match(r'^(\d+(?:\.\d+)?)', val)
            if m_f:
                try:
                    cur['freq_mhz'] = round(float(m_f.group(1)), 2)
                except ValueError:
                    pass
        elif s == 'Number of Scans' and i >= 1:
            val = strs[i - 1].strip()
            if val.isdigit():
                cur['scans'] = int(val)
        elif s == 'Nucleus' and i >= 1:
            val = strs[i - 1].strip()
            if re.fullmatch(r'\d+[A-Za-z]{1,2}(?:\s*,\s*\d+[A-Za-z]{1,2})?', val):
                if ',' in val:
                    n1, n2 = [x.strip() for x in val.split(',', 1)]
                    cur['nucleus'] = n1
                    cur['nucleus2'] = n2
                    cur['is_2d'] = True
                else:
                    cur['nucleus'] = val
                flush()
    flush()
    return spectra


def _parse_jcamp_metadata(jdx_path: Path) -> List[Dict[str, Any]]:
    fields: Dict[str, str] = {}
    try:
        with jdx_path.open('r', encoding='latin-1', errors='ignore') as f:
            for idx, line in enumerate(f):
                if idx > 150:
                    break
                if line.startswith('##'):
                    eq = line.find('=')
                    if eq > 2:
                        fields[line[2:eq].strip().upper()] = line[eq + 1:].strip()
    except Exception:
        return []
    nuc = fields.get('.OBSERVE NUCLEUS', '').lstrip('^').strip()
    solv = fields.get('.SOLVENT NAME', '').strip()
    freq = fields.get('.OBSERVE FREQUENCY', '').strip()
    if not (nuc or solv):
        return []
    sp: Dict[str, Any] = {'nucleus': nuc, 'solvent': solv}
    m_f = re.match(r'^(\d+(?:\.\d+)?)', freq)
    if m_f:
        sp['freq_mhz'] = round(float(m_f.group(1)), 2)
    sp['label'] = _classify_nmr_label(sp)
    return [sp]


def _attachment_path(value):
    raw = str(value).strip()
    if len(raw) >= 2 and raw[0] == raw[-1] == '"':
        raw = raw[1:-1].strip()
    if not raw or raw in ('.', '..'):
        raise ValueError('附件路径为空')
    target = Path(raw)
    if not (target.is_file() or target.is_dir()):
        raise FileNotFoundError(f'找不到附件，请检查原文件或重新绑定：{target}')
    return target.resolve()


def inspect_attachment(target_path: Path) -> Dict[str, Any]:
    """Inspect a file or folder (Bruker NMR dir, .mnova, JCAMP-DX, TLC photo, PDF) and summarize metadata."""
    info: Dict[str, Any] = {
        'path': str(target_path),
        'name': target_path.name,
        'kind': 'file',
        'spectra': [],
        'summary': '',
    }
    if target_path.is_dir():
        acqus_files: List[Path] = []
        if (target_path / 'acqus').is_file():
            acqus_files.append(target_path / 'acqus')
        else:
            def _sort_key(p: Path):
                return (0, int(p.name)) if p.name.isdigit() else (1, p.name.lower())
            for sub in sorted(target_path.iterdir(), key=_sort_key):
                if not sub.is_dir():
                    continue
                if (sub / 'acqus').is_file():
                    acqus_files.append(sub / 'acqus')
                else:
                    for sub2 in sorted(sub.iterdir(), key=_sort_key):
                        if sub2.is_dir() and (sub2 / 'acqus').is_file():
                            acqus_files.append(sub2 / 'acqus')
        if acqus_files:
            info['kind'] = 'bruker_nmr'
            for aq in acqus_files:
                info['spectra'].append(parse_bruker_acqus(aq))
            parts = [_format_spectrum_brief(sp) for sp in info['spectra']]
            info['summary'] = f'Bruker NMR [{len(parts)}张谱图]: ' + ' + '.join(parts)
            return info
        info['kind'] = 'folder'
        info['summary'] = f'文件夹 ({target_path.name})'
        return info

    ext = target_path.suffix.lower()
    if ext == '.mnova':
        info['kind'] = 'mnova'
        info['spectra'] = parse_mnova_metadata(target_path)
        parts = [_format_spectrum_brief(sp) for sp in info['spectra']]
        info['summary'] = (f'Mnova [{len(parts)}张谱图]: ' + ' + '.join(parts)) if parts else f'Mnova ({target_path.name})'
    elif ext in ('.jdx', '.dx', '.jcamp'):
        info['kind'] = 'jcamp_nmr'
        info['spectra'] = _parse_jcamp_metadata(target_path)
        parts = [_format_spectrum_brief(sp) for sp in info['spectra']]
        info['summary'] = ('JCAMP NMR: ' + ' + '.join(parts)) if parts else f'JCAMP ({target_path.name})'
    elif ext in ('.jdf', '.fid', '.nmrium', '.nmr', '.esp', '.mnp'):
        info['kind'] = 'nmr'
        info['summary'] = f'核磁文件 ({target_path.name})'
    elif ext in ('.png', '.jpg', '.jpeg', '.bmp', '.webp'):
        info['kind'] = 'tlc_photo'
        info['summary'] = f'图片/点板照片 ({target_path.name})'
    elif ext == '.pdf':
        info['kind'] = 'pdf'
        info['summary'] = f'PDF 文档 ({target_path.name})'
    else:
        info['kind'] = 'file'
        info['summary'] = target_path.name
    return info


# =============================================================================
# 6. SQLite Database Store (Reagents + Reactions + Attachments + Audit)
# =============================================================================

SCHEMA_SQL = """
PRAGMA journal_mode = WAL;
PRAGMA foreign_keys = ON;

CREATE TABLE IF NOT EXISTS meta (
    key   TEXT PRIMARY KEY,
    value TEXT NOT NULL
);

CREATE TABLE IF NOT EXISTS reagents (
    id            INTEGER PRIMARY KEY AUTOINCREMENT,
    uuid          TEXT UNIQUE NOT NULL,
    product_code  TEXT DEFAULT '',
    cas           TEXT DEFAULT '',
    name_en       TEXT DEFAULT '',
    name_zh       TEXT DEFAULT '',
    category      TEXT DEFAULT '',
    brand         TEXT DEFAULT '',
    supplier      TEXT DEFAULT '',
    purity        TEXT DEFAULT '',
    spec          TEXT DEFAULT '',
    quantity      TEXT DEFAULT '1',
    batch_no      TEXT DEFAULT '',
    location      TEXT DEFAULT '',
    price         TEXT DEFAULT '',
    barcode       TEXT DEFAULT '',
    expiry_date   TEXT DEFAULT '',
    created_date  TEXT DEFAULT '',
    creator       TEXT DEFAULT '',
    notes         TEXT DEFAULT '',
    epc_hex       TEXT DEFAULT '',
    short_code    TEXT DEFAULT '',
    tid_hex       TEXT DEFAULT '',
    status        TEXT DEFAULT '在库',
    smiles        TEXT DEFAULT '',
    inchikey      TEXT DEFAULT '',
    formula       TEXT DEFAULT '',
    mw            REAL DEFAULT 0.0,
    carbon_count  INTEGER DEFAULT 0,
    fp_blob       BLOB DEFAULT x'',
    rev           INTEGER NOT NULL DEFAULT 1,
    deleted       INTEGER NOT NULL DEFAULT 0,
    updated_at    TEXT DEFAULT '',
    updated_by    TEXT DEFAULT ''
);

CREATE INDEX IF NOT EXISTS idx_reagents_cas ON reagents(cas);
CREATE INDEX IF NOT EXISTS idx_reagents_inchikey ON reagents(inchikey);
CREATE INDEX IF NOT EXISTS idx_reagents_epc ON reagents(epc_hex);
CREATE INDEX IF NOT EXISTS idx_reagents_short ON reagents(short_code);
CREATE INDEX IF NOT EXISTS idx_reagents_loc ON reagents(location);
CREATE INDEX IF NOT EXISTS idx_reagents_rev ON reagents(rev);

CREATE TABLE IF NOT EXISTS reactions (
    id               INTEGER PRIMARY KEY AUTOINCREMENT,
    uuid             TEXT UNIQUE NOT NULL,
    title            TEXT DEFAULT '',
    project_tag      TEXT DEFAULT '',
    rxn_smiles       TEXT DEFAULT '',
    conditions_text  TEXT DEFAULT '',
    catalyst         TEXT DEFAULT '',
    solvent          TEXT DEFAULT '',
    wavelength       TEXT DEFAULT '',
    temperature      TEXT DEFAULT '',
    time_text        TEXT DEFAULT '',
    atmosphere       TEXT DEFAULT '',
    yield_pct        REAL,
    reactant_amount  TEXT DEFAULT '',
    product_amount   TEXT DEFAULT '',
    purification     TEXT DEFAULT '',
    notes            TEXT DEFAULT '',
    author           TEXT DEFAULT '',
    created_date     TEXT DEFAULT '',
    raw_cdxml        TEXT DEFAULT '',
    preview_png      BLOB DEFAULT NULL,
    preview_rev      INTEGER NOT NULL DEFAULT 0,
    rev              INTEGER NOT NULL DEFAULT 1,
    deleted          INTEGER NOT NULL DEFAULT 0,
    updated_at       TEXT DEFAULT '',
    updated_by       TEXT DEFAULT ''
);

CREATE INDEX IF NOT EXISTS idx_reactions_rev ON reactions(rev);
CREATE INDEX IF NOT EXISTS idx_reactions_proj ON reactions(project_tag);

CREATE TABLE IF NOT EXISTS reaction_participants (
    id          INTEGER PRIMARY KEY AUTOINCREMENT,
    reaction_id INTEGER NOT NULL REFERENCES reactions(id) ON DELETE CASCADE,
    role        TEXT NOT NULL,
    smiles      TEXT DEFAULT '',
    inchikey    TEXT DEFAULT '',
    formula     TEXT DEFAULT '',
    mw          REAL DEFAULT 0.0,
    fp_blob     BLOB DEFAULT x''
);

CREATE INDEX IF NOT EXISTS idx_rxn_part_rid ON reaction_participants(reaction_id);
CREATE INDEX IF NOT EXISTS idx_rxn_part_role ON reaction_participants(role);

CREATE TABLE IF NOT EXISTS reagent_attachments (
    id           INTEGER PRIMARY KEY AUTOINCREMENT,
    reagent_id   INTEGER NOT NULL REFERENCES reagents(id) ON DELETE CASCADE,
    kind         TEXT DEFAULT 'file',
    name         TEXT DEFAULT '',
    stored_path  TEXT DEFAULT '',
    summary      TEXT DEFAULT '',
    metadata_json TEXT DEFAULT '{}',
    created_at   TEXT DEFAULT ''
);

CREATE INDEX IF NOT EXISTS idx_reag_att_rid ON reagent_attachments(reagent_id);

CREATE TABLE IF NOT EXISTS reaction_attachments (
    id           INTEGER PRIMARY KEY AUTOINCREMENT,
    reaction_id  INTEGER NOT NULL REFERENCES reactions(id) ON DELETE CASCADE,
    kind         TEXT DEFAULT 'file',
    name         TEXT DEFAULT '',
    stored_path  TEXT DEFAULT '',
    summary      TEXT DEFAULT '',
    metadata_json TEXT DEFAULT '{}',
    created_at   TEXT DEFAULT ''
);

CREATE INDEX IF NOT EXISTS idx_rxn_att_rid ON reaction_attachments(reaction_id);

CREATE TABLE IF NOT EXISTS audit_log (
    id         INTEGER PRIMARY KEY AUTOINCREMENT,
    ts         TEXT NOT NULL,
    actor      TEXT DEFAULT '',
    action     TEXT NOT NULL,
    target     TEXT NOT NULL,
    detail     TEXT DEFAULT ''
);
"""


def now_iso() -> str:
    return datetime.now().strftime('%Y-%m-%d %H:%M:%S')


def open_db(db_path: Path, lab_id_hex: Optional[str] = None) -> sqlite3.Connection:
    db_path.parent.mkdir(parents=True, exist_ok=True)
    con = sqlite3.connect(str(db_path), timeout=15.0, check_same_thread=False)
    con.row_factory = sqlite3.Row
    con.executescript(SCHEMA_SQL)
    # Safe schema migration for existing .msdb files
    rxn_cols = {r[1] for r in con.execute('PRAGMA table_info(reactions)').fetchall()}
    if 'reactant_amount' not in rxn_cols:
        con.execute("ALTER TABLE reactions ADD COLUMN reactant_amount TEXT DEFAULT ''")
    if 'product_amount' not in rxn_cols:
        con.execute("ALTER TABLE reactions ADD COLUMN product_amount TEXT DEFAULT ''")
    if 'preview_png' not in rxn_cols:
        con.execute("ALTER TABLE reactions ADD COLUMN preview_png BLOB DEFAULT NULL")
    if 'preview_rev' not in rxn_cols:
        con.execute("ALTER TABLE reactions ADD COLUMN preview_rev INTEGER NOT NULL DEFAULT 0")
    cur_lab = con.execute("SELECT value FROM meta WHERE key='lab_id_hex'").fetchone()
    if not cur_lab:
        code = (lab_id_hex or secrets.token_hex(2)).upper()
        con.execute("INSERT OR REPLACE INTO meta(key,value) VALUES('lab_id_hex', ?)", (code,))
        con.execute("INSERT OR REPLACE INTO meta(key,value) VALUES('next_rev', '1')")
        con.execute("INSERT OR REPLACE INTO meta(key,value) VALUES('next_bottle_seq', '1')")
        con.commit()
    return con


def _next_counter(con: sqlite3.Connection, key: str) -> int:
    row = con.execute('SELECT value FROM meta WHERE key = ?', (key,)).fetchone()
    val = int(row[0]) if row else 1
    con.execute('INSERT OR REPLACE INTO meta(key, value) VALUES(?, ?)', (key, str(val + 1)))
    return val


def _get_lab_id_int(con: sqlite3.Connection) -> int:
    row = con.execute("SELECT value FROM meta WHERE key='lab_id_hex'").fetchone()
    if not row:
        return 0x0502
    try:
        return int(row[0], 16)
    except (ValueError, TypeError):
        return 0x0502


def _audit(con: sqlite3.Connection, actor: str, action: str, target: str, detail: str = '') -> None:
    con.execute(
        'INSERT INTO audit_log(ts, actor, action, target, detail) VALUES(?,?,?,?,?)',
        (now_iso(), actor or 'local', action, target, detail[:500]),
    )


def _row_to_reagent_dict(row: sqlite3.Row, include_fp: bool = False) -> Dict[str, Any]:
    d = dict(row)
    if not include_fp:
        d.pop('fp_blob', None)
    else:
        d['fp_b64'] = base64.b64encode(d.pop('fp_blob') or b'').decode('ascii')
    return d


def upsert_reagent(con: sqlite3.Connection, data: Dict[str, Any], actor: str = 'local') -> Dict[str, Any]:
    rec_uuid = (data.get('uuid') or '').strip() or secrets.token_hex(12)
    existing = con.execute('SELECT * FROM reagents WHERE uuid = ?', (rec_uuid,)).fetchone()
    if not existing and data.get('id'):
        existing = con.execute('SELECT * FROM reagents WHERE id = ?', (int(data['id']),)).fetchone()
        if existing:
            rec_uuid = existing['uuid']

    cas = (data.get('cas') or '').strip()
    smiles = (data.get('smiles') or '').strip()
    # Preserve existing enriched chemistry if unchanged
    if existing and not smiles and cas == (existing['cas'] or '') and existing['smiles']:
        chem = {
            'smiles': existing['smiles'],
            'inchikey': existing['inchikey'],
            'formula': existing['formula'],
            'mw': existing['mw'],
            'carbon_count': existing['carbon_count'],
            'fp_blob': existing['fp_blob'],
        }
    else:
        chem = enrich_molecule(cas=cas, smiles=smiles, name_en=(data.get('name_en') or '').strip())

    epc_hex = normalize_epc(data.get('epc_hex', ''))
    short_code = (data.get('short_code') or '').strip()
    if not epc_hex:
        if existing and existing['epc_hex']:
            epc_hex = existing['epc_hex']
            short_code = existing['short_code']
        else:
            seq = _next_counter(con, 'next_bottle_seq')
            flags = guess_bottle_flags(data.get('spec', ''), data.get('brand', ''), data.get('category', ''))
            epc_hex, short_code = make_u9_epc(_get_lab_id_int(con), seq, flags)
    elif not short_code:
        parsed128 = parse_ms128_epc(epc_hex)
        if parsed128:
            short_code = parsed128['short_code']
        else:
            parsed = parse_u9_epc(epc_hex)
            short_code = parsed['short_code'] if parsed else epc_hex[:12]

    rev = _next_counter(con, 'next_rev')
    ts = now_iso()
    created_date = (data.get('created_date') or '').strip() or (existing['created_date'] if existing else datetime.now().strftime('%Y-%m-%d'))
    status = (data.get('status') or '').strip() or (existing['status'] if existing else '在库')
    if '没了' in (data.get('spec') or '') or '用完' in (data.get('notes') or ''):
        if status == '在库':
            status = '已空瓶'

    name_en_val = (data.get('name_en') or '').strip()
    name_zh_val = (data.get('name_zh') or '').strip()
    # Auto-generate English & Chinese names 100% locally if user only provided CAS or SMILES
    if (not name_en_val or not name_zh_val) and (cas or chem.get('smiles')):
        auto_en, auto_zh = _local_names_for_cas_or_smiles(cas, chem.get('smiles', ''))
        if not name_en_val and auto_en:
            name_en_val = auto_en
        if not name_zh_val and auto_zh:
            name_zh_val = auto_zh

    fields = (
        rec_uuid,
        (data.get('product_code') or '').strip(),
        cas,
        name_en_val,
        name_zh_val,
        (data.get('category') or '').strip(),
        (data.get('brand') or '').strip(),
        (data.get('supplier') or '').strip(),
        (data.get('purity') or '').strip(),
        (data.get('spec') or '').strip(),
        str(data.get('quantity') if data.get('quantity') not in (None, '') else '1').strip(),
        (data.get('batch_no') or '').strip(),
        (data.get('location') or '').strip(),
        (data.get('price') or '').strip(),
        (data.get('barcode') or '').strip(),
        (data.get('expiry_date') or '').strip(),
        created_date,
        (data.get('creator') or '').strip(),
        (data.get('notes') or '').strip(),
        epc_hex,
        short_code,
        normalize_epc(data.get('tid_hex', '')),
        status,
        chem['smiles'],
        chem['inchikey'],
        chem['formula'],
        chem['mw'],
        chem['carbon_count'],
        chem['fp_blob'],
        rev,
        int(data.get('deleted', 0)),
        ts,
        actor or 'local',
    )

    if existing:
        con.execute(
            """UPDATE reagents SET
                product_code=?, cas=?, name_en=?, name_zh=?, category=?, brand=?, supplier=?,
                purity=?, spec=?, quantity=?, batch_no=?, location=?, price=?, barcode=?,
                expiry_date=?, created_date=?, creator=?, notes=?, epc_hex=?, short_code=?,
                tid_hex=?, status=?, smiles=?, inchikey=?, formula=?, mw=?, carbon_count=?,
                fp_blob=?, rev=?, deleted=?, updated_at=?, updated_by=?
               WHERE uuid=?""",
            fields[1:] + (rec_uuid,),
        )
        _audit(con, actor, 'update_reagent', rec_uuid, f'{cas} {data.get("name_zh","")} @ {data.get("location","")}')
    else:
        con.execute(
            """INSERT INTO reagents(
                uuid, product_code, cas, name_en, name_zh, category, brand, supplier,
                purity, spec, quantity, batch_no, location, price, barcode,
                expiry_date, created_date, creator, notes, epc_hex, short_code,
                tid_hex, status, smiles, inchikey, formula, mw, carbon_count,
                fp_blob, rev, deleted, updated_at, updated_by
            ) VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)""",
            fields,
        )
        _audit(con, actor, 'add_reagent', rec_uuid, f'{cas} {data.get("name_zh","")} @ {data.get("location","")}')
    con.commit()
    row = con.execute('SELECT * FROM reagents WHERE uuid = ?', (rec_uuid,)).fetchone()
    return _row_to_reagent_dict(row)


def soft_delete_reagent(con: sqlite3.Connection, rec_uuid: str, actor: str = 'local') -> Dict[str, Any]:
    rev = _next_counter(con, 'next_rev')
    con.execute(
        'UPDATE reagents SET deleted=1, rev=?, updated_at=?, updated_by=? WHERE uuid=?',
        (rev, now_iso(), actor or 'local', rec_uuid),
    )
    _audit(con, actor, 'delete_reagent', rec_uuid)
    con.commit()
    return {'uuid': rec_uuid, 'deleted': True, 'rev': rev}


def import_reagents_file(con: sqlite3.Connection, file_path: Path, actor: str = 'local', dedupe: bool = True) -> Dict[str, Any]:
    """Import reagents from .xlsx, .xls, .csv, .tsv, or .sdf with automatic CAS -> structure enrichment."""
    ext = file_path.suffix.lower()
    records: List[Dict[str, Any]] = []

    if ext in ('.xlsx', '.xls'):
        headers, rows = read_xlsx(file_path) if ext == '.xlsx' else read_xls(file_path)
        col_map = [COLUMN_ALIASES.get(h.strip().lower(), '') for h in headers]
        # Fallback for ChemInventory Size + Unit merge
        unit_idx = next((i for i, h in enumerate(headers) if h.strip().lower() == 'unit'), -1)
        for r in rows:
            item: Dict[str, Any] = {}
            for i, col_name in enumerate(col_map):
                if col_name and i < len(r) and r[i]:
                    item[col_name] = r[i]
            if unit_idx >= 0 and unit_idx < len(r) and r[unit_idx] and item.get('spec'):
                item['spec'] = f"{item['spec']}{r[unit_idx]}"
            if any(item.get(k) for k in ('cas', 'name_en', 'name_zh', 'smiles')):
                records.append(item)
    elif ext in ('.csv', '.tsv'):
        delim = '\t' if ext == '.tsv' else ','
        with file_path.open('r', encoding='utf-8-sig', errors='ignore', newline='') as f:
            reader = list(csv.reader(f, delimiter=delim))
        if reader:
            headers = reader[0]
            col_map = [COLUMN_ALIASES.get(h.strip().lower(), '') for h in headers]
            for r in reader[1:]:
                item = {}
                for i, col_name in enumerate(col_map):
                    if col_name and i < len(r) and r[i].strip():
                        item[col_name] = r[i].strip()
                if any(item.get(k) for k in ('cas', 'name_en', 'name_zh', 'smiles')):
                    records.append(item)
    elif ext == '.sdf':
        if not HAS_RDKIT:
            raise ValueError('当前环境未加载 RDKit，无法导入 SDF')
        suppl = Chem.SDMolSupplier(str(file_path))
        for mol in suppl:
            if mol is None:
                continue
            item = {'smiles': Chem.MolToSmiles(mol, isomericSmiles=True)}
            if mol.HasProp('_Name') and mol.GetProp('_Name').strip():
                item['name_en'] = mol.GetProp('_Name').strip()
            for prop in mol.GetPropNames():
                col_name = COLUMN_ALIASES.get(prop.strip().lower(), '')
                if col_name:
                    item[col_name] = mol.GetProp(prop).strip()
            records.append(item)
    else:
        raise ValueError(f'暂不支持导入该文件格式：{ext}')

    # Build dedupe signature set of existing active rows
    existing_sigs = set()
    existing_epcs = set()
    if dedupe:
        for row in con.execute('SELECT cas, name_en, name_zh, brand, spec, location, created_date, epc_hex FROM reagents WHERE deleted=0'):
            sig = (row[0].strip().lower(), row[1].strip().lower(), row[2].strip().lower(),
                   row[3].strip().lower(), row[4].strip().lower(), row[5].strip().lower(), row[6].strip())
            existing_sigs.add(sig)
            if row[7]:
                existing_epcs.add(normalize_epc(row[7]))

    t0 = time.perf_counter()
    added = 0
    skipped = 0
    enriched = 0
    lab_id = _get_lab_id_int(con)
    ts = now_iso()

    # Pre-filter duplicates and batch-resolve missing-CAS English names via a single OPSIN JVM call
    to_import: List[Dict[str, Any]] = []
    seen_sigs = set(existing_sigs)
    for item in records:
        cas = (item.get('cas') or '').strip()
        name_en = (item.get('name_en') or '').strip()
        name_zh = (item.get('name_zh') or '').strip()
        brand = (item.get('brand') or '').strip()
        spec = (item.get('spec') or '').strip()
        location = (item.get('location') or '').strip()
        created_date = (item.get('created_date') or '').strip() or datetime.now().strftime('%Y-%m-%d')
        epc_hex = normalize_epc(item.get('epc_hex', ''))
        if dedupe:
            sig = (cas.lower(), name_en.lower(), name_zh.lower(), brand.lower(), spec.lower(), location.lower(), created_date)
            # A supplied EPC identifies a bottle even when all descriptive fields match.
            duplicate = epc_hex in existing_epcs if epc_hex else sig in seen_sigs
            if duplicate:
                skipped += 1
                continue
            if epc_hex:
                existing_epcs.add(epc_hex)
            seen_sigs.add(sig)
        to_import.append(item)

    cas_inchi_cache: Dict[str, str] = {}
    opsin_map: Dict[str, str] = {}
    if HAS_RDKIT and to_import:
        opsin_todo: List[str] = []
        opsin_seen = set()
        for item in to_import:
            raw_smi = (item.get('smiles') or '').strip()
            if raw_smi and Chem.MolFromSmiles(raw_smi) is not None:
                continue
            cas = (item.get('cas') or '').strip()
            name_en = (item.get('name_en') or '').strip()
            if not name_en:
                continue
            if cas:
                if cas not in cas_inchi_cache:
                    cas_inchi_cache[cas] = lookup_inchi_by_cas(cas)
                inchi = cas_inchi_cache[cas]
                if inchi and Chem.MolFromInchi(inchi) is not None:
                    continue
            if name_en not in opsin_seen:
                opsin_seen.add(name_en)
                opsin_todo.append(name_en)
        if opsin_todo:
            opsin_map = opsin_names_to_smiles(opsin_todo, timeout=60)

    # Batch inside a single transaction for 100x SQLite write speed
    con.execute('BEGIN')
    try:
        seq_row = con.execute("SELECT value FROM meta WHERE key='next_bottle_seq'").fetchone()
        next_seq = int(seq_row[0]) if seq_row else 1
        rev_row = con.execute("SELECT value FROM meta WHERE key='next_rev'").fetchone()
        next_rev = int(rev_row[0]) if rev_row else 1

        chem_cache: Dict[str, Dict[str, Any]] = {}
        batch_rows = []

        for item in to_import:
            cas = (item.get('cas') or '').strip()
            name_en = (item.get('name_en') or '').strip()
            name_zh = (item.get('name_zh') or '').strip()
            brand = (item.get('brand') or '').strip()
            spec = (item.get('spec') or '').strip()
            location = (item.get('location') or '').strip()
            created_date = (item.get('created_date') or '').strip() or datetime.now().strftime('%Y-%m-%d')
            epc_hex = normalize_epc(item.get('epc_hex', ''))

            raw_smi = (item.get('smiles') or '').strip()
            cache_key = raw_smi or f'CAS:{cas}|EN:{name_en.lower()}'
            if cache_key in chem_cache:
                chem = chem_cache[cache_key]
            else:
                chem = enrich_molecule(
                    cas=cas,
                    smiles=raw_smi or opsin_map.get(name_en, ''),
                    name_en='',
                    use_opsin=False,
                )
                chem_cache[cache_key] = chem
            if chem['smiles']:
                enriched += 1

            short_code = (item.get('short_code') or '').strip()
            if not epc_hex:
                flags = guess_bottle_flags(spec, brand, item.get('category', ''))
                epc_hex, short_code = make_u9_epc(lab_id, next_seq, flags)
                next_seq += 1
            elif not short_code:
                parsed = parse_u9_epc(epc_hex)
                short_code = parsed['short_code'] if parsed else epc_hex[:12]

            status = (item.get('status') or '').strip() or '在库'
            if '没了' in spec or '用完' in (item.get('notes') or ''):
                if status == '在库':
                    status = '已空瓶'

            batch_rows.append((
                secrets.token_hex(12),
                (item.get('product_code') or '').strip(),
                cas, name_en, name_zh,
                (item.get('category') or '').strip(),
                brand,
                (item.get('supplier') or '').strip(),
                (item.get('purity') or '').strip(),
                spec,
                str(item.get('quantity') or '1').strip(),
                (item.get('batch_no') or '').strip(),
                location,
                (item.get('price') or '').strip(),
                (item.get('barcode') or '').strip(),
                (item.get('expiry_date') or '').strip(),
                created_date,
                (item.get('creator') or '').strip(),
                (item.get('notes') or '').strip(),
                epc_hex, short_code, '', status,
                chem['smiles'], chem['inchikey'], chem['formula'], chem['mw'], chem['carbon_count'], chem['fp_blob'],
                next_rev, 0, ts, actor or 'local',
            ))
            next_rev += 1
            added += 1

        if batch_rows:
            con.executemany(
                """INSERT INTO reagents(
                    uuid, product_code, cas, name_en, name_zh, category, brand, supplier,
                    purity, spec, quantity, batch_no, location, price, barcode,
                    expiry_date, created_date, creator, notes, epc_hex, short_code,
                    tid_hex, status, smiles, inchikey, formula, mw, carbon_count,
                    fp_blob, rev, deleted, updated_at, updated_by
                ) VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)""",
                batch_rows,
            )
        con.execute("INSERT OR REPLACE INTO meta(key,value) VALUES('next_bottle_seq', ?)", (str(next_seq),))
        con.execute("INSERT OR REPLACE INTO meta(key,value) VALUES('next_rev', ?)", (str(next_rev),))
        _audit(con, actor, 'import_reagents', file_path.name, f'added={added}, skipped={skipped}, enriched={enriched}')
        con.commit()
    except Exception:
        con.rollback()
        raise

    elapsed_ms = round((time.perf_counter() - t0) * 1000, 1)
    return {'added': added, 'skipped': skipped, 'enriched': enriched, 'total_read': len(records), 'elapsed_ms': elapsed_ms}


def export_reagents_xlsx(con: sqlite3.Connection, out_path: Path, status_filter: str = '') -> Dict[str, Any]:
    sql = 'SELECT * FROM reagents WHERE deleted=0'
    params: List[Any] = []
    if status_filter:
        sql += ' AND status = ?'
        params.append(status_filter)
    sql += ' ORDER BY id DESC'
    rows_out = []
    for r in con.execute(sql, params):
        rows_out.append([
            r['product_code'], r['cas'], r['name_en'], r['name_zh'], r['category'],
            r['brand'], r['supplier'], r['purity'], r['spec'], r['quantity'],
            r['batch_no'], r['location'], r['price'], r['barcode'], r['expiry_date'],
            r['created_date'], r['creator'], r['notes'], r['epc_hex'], r['status'],
        ])
    write_xlsx(out_path, XMOL_COLUMNS, rows_out, sheet_name='firstSheet')
    return {'path': str(out_path), 'count': len(rows_out)}


def parse_reagent_cdxml(cdxml_text: str) -> Dict[str, Any]:
    """Extract a single molecule from MoleculeStudio CDXML for 试剂入库, enriching from local CAS DB if available."""
    res: Dict[str, Any] = {
        'smiles': '', 'inchikey': '', 'formula': '', 'mw': 0.0, 'carbon_count': 0,
        'cas': '', 'name_en': '', 'name_zh': '', 'notes': '',
    }
    if not cdxml_text:
        return res
    frags = _extract_cdxml_fragments(cdxml_text)
    if frags:
        f = frags[0]
        for k in ('smiles', 'inchikey', 'formula', 'mw', 'carbon_count'):
            res[k] = f.get(k, res[k])
    else:
        q_mol = _query_to_mol('', cdxml_text)
        if q_mol is not None:
            feat = mol_features(q_mol)
            for k in ('smiles', 'inchikey', 'formula', 'mw', 'carbon_count'):
                res[k] = feat.get(k, res[k])
    # Try reverse lookup in offline CAS DB by InChI
    ccon = _cas_conn()
    if ccon is not None and HAS_RDKIT and res['smiles']:
        try:
            m_q = Chem.MolFromSmiles(res['smiles'])
            inchi_q = Chem.MolToInchi(m_q) if m_q is not None else ''
            if inchi_q:
                row = ccon.execute('SELECT cas FROM lookup WHERE inchi = ? LIMIT 1', (inchi_q,)).fetchone()
                if row and row[0]:
                    res['cas'] = row[0]
        except Exception:
            pass
    return res


_NMR_ATTACHMENT_KINDS = {'bruker_nmr', 'mnova', 'jcamp_nmr', 'nmr'}


def _resolve_attachment_base_root(
    kind: str,
    db_path: Path,
    nmr_library_dir: Optional[str] = None,
    attachments_dir: Optional[str] = None,
) -> Path:
    """Route NMR files to nmr_library_dir and all other attachments to attachments_dir."""
    if kind in _NMR_ATTACHMENT_KINDS:
        return Path(nmr_library_dir).resolve() if nmr_library_dir else (db_path.parent / '核磁库')
    return Path(attachments_dir).resolve() if attachments_dir else (db_path.parent / '其他附件')


def _archive_attachment(source, base_root, db_path, record):
    # One directory per upload keeps identically named spectra independent.
    parent = (base_root / db_path.stem / record).resolve()
    if source.is_dir() and parent.is_relative_to(source):
        raise ValueError('归档位置位于源文件夹内，请选择单独的谱图文件夹')
    parent.mkdir(parents=True, exist_ok=True)
    slot = Path(tempfile.mkdtemp(prefix='att_', dir=parent))
    dest = slot / source.name
    try:
        if source.is_dir():
            shutil.copytree(source, dest)
        else:
            shutil.copy2(source, dest)
        return dest
    except Exception:
        shutil.rmtree(slot, ignore_errors=True)
        raise


def add_reagent_attachment(
    con: sqlite3.Connection,
    db_path: Path,
    reagent_id: int,
    source_path: Path,
    copy_into_store: bool = True,
    nmr_library_dir: Optional[str] = None,
    attachments_dir: Optional[str] = None,
) -> Dict[str, Any]:
    source_path = _attachment_path(source_path)
    info = inspect_attachment(source_path)
    stored_path = str(source_path)
    if copy_into_store:
        row = con.execute('SELECT name_zh, name_en, cas FROM reagents WHERE id = ?', (reagent_id,)).fetchone()
        if not row:
            raise ValueError('目标记录不存在，无法保存附件')
        label = (row['name_zh'] or row['name_en'] or row['cas'] or '').strip()
        sub_name = f'试剂_{_safe_folder_name(label, f"reag_{reagent_id}")}_{reagent_id}'
        base_root = _resolve_attachment_base_root(info.get('kind', 'file'), db_path, nmr_library_dir, attachments_dir)
        stored_path = str(_archive_attachment(source_path, base_root, db_path, sub_name))
    cur = con.execute(
        'INSERT INTO reagent_attachments(reagent_id, kind, name, stored_path, summary, metadata_json, created_at) VALUES(?,?,?,?,?,?,?)',
        (reagent_id, info['kind'], info['name'], stored_path, info['summary'], json.dumps(info['spectra'], ensure_ascii=False), now_iso()),
    )
    rev = _next_counter(con, 'next_rev')
    con.execute('UPDATE reagents SET rev=?, updated_at=? WHERE id=?', (rev, now_iso(), reagent_id))
    con.commit()
    out = con.execute('SELECT * FROM reagent_attachments WHERE id = ?', (cur.lastrowid,)).fetchone()
    return dict(out)


def find_linked_reactions_for_reagent(rxn_con: sqlite3.Connection, smiles: str = '', inchikey: str = '') -> List[Dict[str, Any]]:
    """Find reactions in rxn_con that involve a reagent molecule (exact InChIKey or exact/substructure SMILES)."""
    hits: Dict[int, set] = {}
    ik = (inchikey or '').strip()
    smi = (smiles or '').strip()
    if ik:
        for rid, role in rxn_con.execute('SELECT reaction_id, role FROM reaction_participants WHERE inchikey = ?', (ik,)):
            hits.setdefault(rid, set()).add(role)
    if not hits and smi and HAS_RDKIT:
        q_mol = Chem.MolFromSmiles(smi)
        if q_mol is not None:
            can = Chem.MolToSmiles(q_mol, isomericSmiles=True)
            for rid, role, p_smi in rxn_con.execute('SELECT reaction_id, role, smiles FROM reaction_participants'):
                if p_smi == can or p_smi == smi:
                    hits.setdefault(rid, set()).add(role)
            if not hits:
                # Substructure fallback
                for rid in _match_rxn_participants(rxn_con, q_mol, 'any'):
                    hits.setdefault(rid, set()).add('match')
    if not hits:
        return []
    role_zh = {'reactant': '底物', 'reagent': '试剂/条件', 'product': '产物', 'match': '子结构匹配'}
    out: List[Dict[str, Any]] = []
    for rid in sorted(hits.keys(), reverse=True):
        row = rxn_con.execute(
            'SELECT id, uuid, title, project_tag, catalyst, solvent, yield_pct, created_date FROM reactions WHERE id = ? AND deleted = 0',
            (rid,),
        ).fetchone()
        if not row:
            continue
        d = dict(row)
        d['matched_roles'] = '/'.join(role_zh.get(r, r) for r in sorted(hits[rid]))
        out.append(d)
    return out


def find_linked_reagents_for_reaction(reag_con: sqlite3.Connection, rxn_smiles: str = '') -> List[Dict[str, Any]]:
    """Check inventory in reag_con for every participant molecule in rxn_smiles."""
    if not rxn_smiles:
        return []
    parts = rxn_smiles.split('>') if '>' in rxn_smiles else [rxn_smiles]
    groups: List[Tuple[str, str]] = []
    if len(parts) == 3:
        groups = [('底物', parts[0]), ('试剂/条件', parts[1]), ('产物', parts[2])]
    elif len(parts) == 2:
        groups = [('底物', parts[0]), ('产物', parts[1])]
    else:
        groups = [('分子', parts[0])]
    results: List[Dict[str, Any]] = []
    seen = set()
    for role_label, side in groups:
        for raw_smi in side.split('.'):
            smi = raw_smi.strip()
            if not smi or (role_label, smi) in seen:
                continue
            seen.add((role_label, smi))
            feat = enrich_molecule(smiles=smi)
            ik = feat.get('inchikey') or ''
            can = feat.get('smiles') or smi
            bottles: List[Dict[str, Any]] = []
            if ik:
                rows = reag_con.execute(
                    'SELECT id, name_zh, name_en, cas, location, status, quantity AS remaining, spec, short_code, smiles FROM reagents WHERE deleted=0 AND inchikey = ? ORDER BY id DESC',
                    (ik,),
                ).fetchall()
                bottles = [dict(r) for r in rows]
            if not bottles and can:
                rows = reag_con.execute(
                    'SELECT id, name_zh, name_en, cas, location, status, quantity AS remaining, spec, short_code, smiles FROM reagents WHERE deleted=0 AND (smiles = ? OR smiles = ?) ORDER BY id DESC',
                    (can, smi),
                ).fetchall()
                bottles = [dict(r) for r in rows]
            results.append({
                'role': role_label,
                'smiles': can,
                'formula': feat.get('formula') or '',
                'inchikey': ik,
                'bottle_count': len(bottles),
                'bottles': bottles,
            })
    return results


def _normalize_sort_date(raw: Any) -> str:
    """Normalize date strings like '2026-3-5', '2026/12/19 14:30', or ISO timestamps for reliable sorting."""
    s = str(raw or '').strip()
    if not s:
        return ''
    m = re.match(r'^(\d{4})[-/\.](\d{1,2})[-/\.](\d{1,2})(?:[ T](\d{1,2}):(\d{1,2})(?::(\d{1,2}))?)?', s)
    if not m:
        return s
    yyyy, mm, dd, hh, mi, ss = m.groups()
    base = f'{int(yyyy):04d}-{int(mm):02d}-{int(dd):02d}'
    if hh is not None:
        return f'{base} {int(hh):02d}:{int(mi or 0):02d}:{int(ss or 0):02d}'
    return base


def _sort_records(items: List[Dict[str, Any]], sort_by: str, is_reaction: bool = False) -> None:
    """In-place sort by created_date (default DESC, newest first, empty dates last) or chosen field."""
    key = (sort_by or 'created_date_desc').strip().lower()
    if key == 'created_date_asc':
        # Valid dates ascending first, empty dates last; tie-break id ASC
        items.sort(key=lambda it: (
            1 if not _normalize_sort_date(it.get('created_date')) else 0,
            _normalize_sort_date(it.get('created_date')),
            int(it.get('id') or 0),
        ))
    elif key == 'id_desc':
        items.sort(key=lambda it: int(it.get('id') or 0), reverse=True)
    elif key == 'id_asc':
        items.sort(key=lambda it: int(it.get('id') or 0))
    elif key == 'name_asc' and not is_reaction:
        items.sort(key=lambda it: ((it.get('name_zh') or it.get('name_en') or it.get('cas') or '').strip().lower(), int(it.get('id') or 0)))
    elif key == 'cas_asc' and not is_reaction:
        items.sort(key=lambda it: (
            1 if not (it.get('cas') or '').strip() else 0,
            (it.get('cas') or '').strip().lower(),
            int(it.get('id') or 0),
        ))
    else:
        # Default: created_date_desc — newest created_date on top, empty dates last, tie-break id DESC
        items.sort(
            key=lambda it: (
                1 if _normalize_sort_date(it.get('created_date')) else 0,
                _normalize_sort_date(it.get('created_date')),
                int(it.get('id') or 0),
            ),
            reverse=True,
        )


def search_reagents(
    con: sqlite3.Connection,
    text: str = '',
    location: str = '',
    status: str = '',
    brand: str = '',
    spec: str = '',
    purity: str = '',
    supplier: str = '',
    category: str = '',
    sort_by: str = 'created_date_desc',
    query_smiles: str = '',
    query_cdxml: str = '',
    exact_match: bool = False,
    group_by_molecule: bool = False,
    limit: int = 500,
) -> Dict[str, Any]:
    t0 = time.perf_counter()
    where = ['deleted = 0']
    params: List[Any] = []
    if status and status != '全部':
        where.append('status = ?')
        params.append(status)
    if location and location != '全部':
        where.append('LOWER(location) LIKE ?')
        params.append(f'%{location.strip().lower()}%')
    if brand and brand != '全部':
        where.append('LOWER(TRIM(brand)) = ?')
        params.append(brand.strip().lower())
    if spec and spec != '全部':
        where.append('LOWER(TRIM(spec)) = ?')
        params.append(spec.strip().lower())
    if purity and purity != '全部':
        where.append('LOWER(TRIM(purity)) = ?')
        params.append(purity.strip().lower())
    if supplier and supplier != '全部':
        where.append('LOWER(TRIM(supplier)) = ?')
        params.append(supplier.strip().lower())
    if category and category != '全部':
        where.append('LOWER(TRIM(category)) = ?')
        params.append(category.strip().lower())
    if text:
        q = text.strip()
        q_epc = normalize_epc(q)
        like = f'%{q.lower()}%'
        where.append(
            '(LOWER(cas) LIKE ? OR LOWER(name_en) LIKE ? OR LOWER(name_zh) LIKE ? '
            'OR LOWER(brand) LIKE ? OR LOWER(location) LIKE ? OR LOWER(creator) LIKE ? '
            'OR LOWER(notes) LIKE ? OR UPPER(epc_hex) LIKE ? OR UPPER(short_code) LIKE ? OR LOWER(formula) LIKE ?)'
        )
        params.extend([like, like, like, like, like, like, like, f'%{q_epc}%', f'%{q.upper()}%', like])

    q_mol = _query_to_mol(query_smiles, query_cdxml)
    q_fp = DataStructs.BitVectToBinaryText(Chem.PatternFingerprint(q_mol, fpSize=512)) if (HAS_RDKIT and q_mol is not None) else b''
    q_ik = ''
    q_can = ''
    if HAS_RDKIT and q_mol is not None:
        try:
            q_ik = Chem.MolToInchiKey(q_mol) or ''
        except Exception:
            q_ik = ''
        try:
            q_can = Chem.MolToSmiles(q_mol, isomericSmiles=True) or ''
        except Exception:
            q_can = ''

    q_text_low = (text or '').strip().lower()
    q_text_epc = normalize_epc(text or '')

    sql = f'SELECT * FROM reagents WHERE {" AND ".join(where)} ORDER BY id DESC'
    matched: List[Dict[str, Any]] = []
    mol_cache: Dict[str, Any] = {}

    for row in con.execute(sql, params):
        is_exact = False
        if q_mol is not None:
            row_ik = (row['inchikey'] or '').strip()
            row_smi = (row['smiles'] or '').strip()
            if q_ik and row_ik and row_ik == q_ik:
                is_exact = True
            elif q_can and row_smi and row_smi == q_can:
                is_exact = True
            if exact_match and q_ik:
                if not is_exact:
                    continue
            elif not is_exact:
                if not row_smi:
                    continue
                if q_fp and row['fp_blob'] and not _fp_substructure_match(q_fp, row['fp_blob']):
                    continue
                t_mol = mol_cache.get(row_smi)
                if t_mol is None:
                    t_mol = Chem.MolFromSmiles(row_smi)
                    mol_cache[row_smi] = t_mol
                if t_mol is None or not t_mol.HasSubstructMatch(q_mol):
                    continue
        elif q_text_low:
            if (
                (row['cas'] or '').strip().lower() == q_text_low
                or (row['name_zh'] or '').strip().lower() == q_text_low
                or (row['name_en'] or '').strip().lower() == q_text_low
                or (row['short_code'] or '').strip().lower() == q_text_low
                or (q_text_epc and normalize_epc(row['epc_hex'] or '') == q_text_epc)
            ):
                is_exact = True
        d = _row_to_reagent_dict(row)
        d['exact_match'] = is_exact
        att_rows = con.execute('SELECT id, kind, name, stored_path, summary FROM reagent_attachments WHERE reagent_id = ? ORDER BY id DESC', (row['id'],)).fetchall()
        d['attachments'] = [dict(a) for a in att_rows]
        d['attachment_summary'] = ' ; '.join(a['summary'] for a in att_rows[:3])
        matched.append(d)

    # Sort by requested order (default: created_date DESC, newest on top)
    _sort_records(matched, sort_by, is_reaction=False)
    # Pin 100% exact matches to the very top (preserving sort order within each tier)
    if q_mol is not None or q_text_low:
        matched.sort(key=lambda item: 0 if item.get('exact_match') else 1)
    matched_total = len(matched)
    if not group_by_molecule and len(matched) > limit:
        matched = matched[:limit]

    total_count = con.execute('SELECT COUNT(*) FROM reagents WHERE deleted=0').fetchone()[0]
    locations = [r[0] for r in con.execute("SELECT DISTINCT TRIM(location) FROM reagents WHERE deleted=0 AND TRIM(location) != '' ORDER BY TRIM(location)")][:200]
    brands = [r[0] for r in con.execute("SELECT DISTINCT TRIM(brand) FROM reagents WHERE deleted=0 AND TRIM(brand) != '' ORDER BY TRIM(brand)")][:200]
    specs = [r[0] for r in con.execute("SELECT DISTINCT TRIM(spec) FROM reagents WHERE deleted=0 AND TRIM(spec) != '' ORDER BY TRIM(spec)")][:200]
    purities = [r[0] for r in con.execute("SELECT DISTINCT TRIM(purity) FROM reagents WHERE deleted=0 AND TRIM(purity) != '' ORDER BY TRIM(purity)")][:200]
    suppliers = [r[0] for r in con.execute("SELECT DISTINCT TRIM(supplier) FROM reagents WHERE deleted=0 AND TRIM(supplier) != '' ORDER BY TRIM(supplier)")][:200]
    categories = [r[0] for r in con.execute("SELECT DISTINCT TRIM(category) FROM reagents WHERE deleted=0 AND TRIM(category) != '' ORDER BY TRIM(category)")][:200]

    if group_by_molecule:
        grouped: Dict[str, Dict[str, Any]] = {}
        for item in matched:
            gkey = item['inchikey'] or item['cas'] or item['name_en'] or item['name_zh'] or item['uuid']
            if gkey not in grouped:
                entry = dict(item)
                entry['bottle_count'] = 1
                entry['all_locations'] = [item['location']] if item['location'] else []
                entry['bottles'] = [item]
                grouped[gkey] = entry
            else:
                g = grouped[gkey]
                g['bottle_count'] += 1
                if item['location'] and item['location'] not in g['all_locations']:
                    g['all_locations'].append(item['location'])
                g['bottles'].append(item)
        out_items = list(grouped.values())
        matched_total = len(out_items)
        out_items = out_items[:limit]
        for g in out_items:
            g['location'] = f"[{g['bottle_count']}瓶] " + ', '.join(g['all_locations'][:4])
    else:
        out_items = matched

    return {
        'items': out_items,
        'matched_count': len(out_items),
        'matched_total': matched_total,
        'total_count': total_count,
        'locations': locations,
        'brands': brands,
        'specs': specs,
        'purities': purities,
        'suppliers': suppliers,
        'categories': categories,
        'elapsed_ms': round((time.perf_counter() - t0) * 1000, 2),
    }


def uhf_audit(con: sqlite3.Connection, scanned_epcs: List[str], target_location: str = '') -> Dict[str, Any]:
    """Reconcile scanned UHF EPCs (from HID scanner or CSV/TXT batch) against database inventory."""
    scanned_set = {normalize_epc(e) for e in scanned_epcs if normalize_epc(e)}
    loc_norm = target_location.strip().lower()

    epc_to_row: Dict[str, Dict[str, Any]] = {}
    short_to_row: Dict[str, Dict[str, Any]] = {}
    expected_here: Dict[str, Dict[str, Any]] = {}

    def _loc_matches(item_loc: str, target_norm: str) -> bool:
        if not target_norm:
            return True
        r = (item_loc or '').strip().lower()
        return r == target_norm or r.startswith(target_norm + '/')

    for row in con.execute('SELECT * FROM reagents WHERE deleted=0'):
        d = _row_to_reagent_dict(row)
        epc = normalize_epc(d.get('epc_hex', ''))
        sc = normalize_epc(d.get('short_code', ''))
        tid = normalize_epc(d.get('tid_hex', ''))
        if epc:
            epc_to_row[epc] = d
        if sc:
            short_to_row[sc] = d
        if tid:
            epc_to_row[tid] = d
        if d.get('status') == '在库':
            if _loc_matches(d.get('location', ''), loc_norm):
                if epc:
                    expected_here[epc] = d

    matched = []
    misplaced = []
    unknown = []
    seen_expected = set()

    for code in sorted(scanned_set):
        rec = epc_to_row.get(code) or short_to_row.get(code)
        if not rec:
            parsed = parse_u9_epc(code)
            unknown.append({'epc_hex': code, 'parsed': parsed})
            continue
        rec_epc = normalize_epc(rec.get('epc_hex', ''))
        if loc_norm and not _loc_matches(rec.get('location', ''), loc_norm):
            misplaced.append(rec)
        else:
            matched.append(rec)
            seen_expected.add(rec_epc)

    missing = [rec for epc, rec in expected_here.items() if epc not in seen_expected]
    return {
        'target_location': target_location,
        'scanned_count': len(scanned_set),
        'matched': matched,
        'missing': missing,
        'misplaced': misplaced,
        'unknown': unknown,
    }


# =============================================================================
# 7. Reaction Library CRUD & Search
# =============================================================================

def find_studio_exe() -> Optional[Path]:
    """Locate MoleculeStudio.exe for native exact-drawing rendering and OLE-like editing."""
    for c in (
        SCRIPT_DIR / 'MoleculeStudio.exe',
        SCRIPT_DIR.parent / 'out' / 'Studio' / 'MoleculeStudio.exe',
        SCRIPT_DIR.parent / 'out' / 'Studio-1.1.13.0' / 'MoleculeStudio.exe',
    ):
        if c.is_file():
            return c
    return None


def render_cdxml_to_png_bytes(cdxml: str, timeout: int = 25) -> bytes:
    """Render CDXML via MoleculeStudio.exe --render-cdxml for 100% canvas-identical preview PNG."""
    xml = (cdxml or '').strip()
    if not xml:
        return b''
    exe = find_studio_exe()
    if not exe:
        return b''
    try:
        with tempfile.TemporaryDirectory(prefix='msdb_rpng_') as td:
            in_p = Path(td) / 'in.cdxml'
            out_p = Path(td) / 'out.png'
            in_p.write_text(xml, encoding='utf-8')
            proc = subprocess.run(
                [str(exe), '--render-cdxml', str(in_p), str(out_p)],
                capture_output=True,
                timeout=timeout,
                creationflags=getattr(subprocess, 'CREATE_NO_WINDOW', 0),
            )
            if proc.returncode == 0 and out_p.is_file():
                raw = out_p.read_bytes()
                if len(raw) >= 8 and raw[:4] == b'\x89PNG':
                    return raw
    except Exception:
        return b''
    return b''


def upsert_reaction(con: sqlite3.Connection, data: Dict[str, Any], actor: str = 'local') -> Dict[str, Any]:
    rec_uuid = (data.get('uuid') or '').strip() or secrets.token_hex(12)
    existing = con.execute('SELECT * FROM reactions WHERE uuid = ?', (rec_uuid,)).fetchone()
    if not existing and data.get('id'):
        existing = con.execute('SELECT * FROM reactions WHERE id = ?', (int(data['id']),)).fetchone()
        if existing:
            rec_uuid = existing['uuid']

    raw_cdxml = data.get('raw_cdxml', '')
    if not raw_cdxml and existing and data.get('keep_existing_cdxml'):
        raw_cdxml = existing['raw_cdxml'] or ''
    parsed = parse_reaction_cdxml(raw_cdxml) if (raw_cdxml and not data.get('rxn_smiles')) else {}

    rxn_smiles = (data.get('rxn_smiles') or parsed.get('rxn_smiles') or '').strip()
    conditions_text = data.get('conditions_text') if data.get('conditions_text') is not None else parsed.get('conditions_text', '')
    catalyst = (data.get('catalyst') or parsed.get('catalyst') or '').strip()
    solvent = (data.get('solvent') or parsed.get('solvent') or '').strip()
    wavelength = (data.get('wavelength') or parsed.get('wavelength') or '').strip()
    temperature = (data.get('temperature') or parsed.get('temperature') or '').strip()
    time_text = (data.get('time_text') or parsed.get('time_text') or '').strip()
    atmosphere = (data.get('atmosphere') or parsed.get('atmosphere') or '').strip()
    yield_pct = data.get('yield_pct')
    if yield_pct in ('', None):
        yield_pct = parsed.get('yield_pct')
    else:
        try:
            yield_pct = float(yield_pct)
        except ValueError:
            yield_pct = None

    reactant_amount = (data.get('reactant_amount') or parsed.get('reactant_amount') or '').strip()
    product_amount = (data.get('product_amount') or parsed.get('product_amount') or '').strip()

    # Ensure every saved reaction has a full CDXML including the reaction <arrow>
    if not raw_cdxml and rxn_smiles:
        raw_cdxml = rxn_smiles_to_cdxml(rxn_smiles, conditions_text, yield_pct)
    elif raw_cdxml and '<arrow' not in raw_cdxml.lower() and 'arrowtype=' not in raw_cdxml.lower() and '>' in rxn_smiles:
        # User selected molecules without selecting the arrow: synthesize a clean reaction CDXML with arrow
        gen_xml = rxn_smiles_to_cdxml(rxn_smiles, conditions_text, yield_pct)
        if gen_xml:
            raw_cdxml = gen_xml

    # Resolve exact user-drawn preview PNG (explicit bytes/b64 -> keep existing if unchanged -> render via MoleculeStudio.exe)
    existing_png = existing['preview_png'] if (existing and 'preview_png' in existing.keys()) else None
    existing_prev_rev = int(existing['preview_rev'] or 0) if (existing and 'preview_rev' in existing.keys()) else 0
    preview_png = existing_png
    preview_rev = existing_prev_rev

    raw_png_bytes = data.get('preview_png_bytes')
    if not raw_png_bytes and data.get('preview_png_b64'):
        try:
            b64_str = str(data.get('preview_png_b64')).strip()
            if b64_str.startswith('data:'):
                b64_str = b64_str.split(',', 1)[-1]
            decoded = base64.b64decode(b64_str)
            if len(decoded) >= 8 and decoded[:4] == b'\x89PNG':
                raw_png_bytes = decoded
        except Exception:
            raw_png_bytes = None

    if raw_png_bytes and len(raw_png_bytes) >= 8 and raw_png_bytes[:4] == b'\x89PNG':
        preview_png = raw_png_bytes
        preview_rev = existing_prev_rev + 1
    else:
        cdxml_changed = (not existing) or ((raw_cdxml or '').strip() != (existing['raw_cdxml'] or '').strip())
        if raw_cdxml and (cdxml_changed or not existing_png) and data.get('auto_render_preview', True):
            rendered = render_cdxml_to_png_bytes(raw_cdxml)
            if rendered:
                preview_png = rendered
                preview_rev = existing_prev_rev + 1

    rev = _next_counter(con, 'next_rev')
    ts = now_iso()
    created_date = (data.get('created_date') or '').strip() or (existing['created_date'] if existing else datetime.now().strftime('%Y-%m-%d'))
    title = (data.get('title') or '').strip() or f'反应记录 {created_date}'

    vals = (
        rec_uuid, title, (data.get('project_tag') or '').strip(), rxn_smiles,
        conditions_text, catalyst, solvent, wavelength, temperature, time_text, atmosphere,
        yield_pct, reactant_amount, product_amount,
        (data.get('purification') or '').strip(), (data.get('notes') or '').strip(),
        (data.get('author') or actor or '').strip(), created_date, raw_cdxml,
        preview_png, preview_rev,
        rev, int(data.get('deleted', 0)), ts, actor or 'local',
    )

    if existing:
        rid = existing['id']
        con.execute(
            """UPDATE reactions SET
                title=?, project_tag=?, rxn_smiles=?, conditions_text=?, catalyst=?, solvent=?,
                wavelength=?, temperature=?, time_text=?, atmosphere=?, yield_pct=?,
                reactant_amount=?, product_amount=?,
                purification=?, notes=?, author=?, created_date=?, raw_cdxml=?,
                preview_png=?, preview_rev=?,
                rev=?, deleted=?, updated_at=?, updated_by=?
               WHERE id=?""",
            vals[1:] + (rid,),
        )
        con.execute('DELETE FROM reaction_participants WHERE reaction_id = ?', (rid,))
    else:
        cur = con.execute(
            """INSERT INTO reactions(
                uuid, title, project_tag, rxn_smiles, conditions_text, catalyst, solvent,
                wavelength, temperature, time_text, atmosphere, yield_pct,
                reactant_amount, product_amount,
                purification, notes, author, created_date, raw_cdxml,
                preview_png, preview_rev,
                rev, deleted, updated_at, updated_by
            ) VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)""",
            vals,
        )
        rid = cur.lastrowid

    # Rebuild participants from 3-part (R>A>P) or 2-part (R>>P) rxn_smiles
    if '>' in rxn_smiles:
        parts = rxn_smiles.split('>')
        left = parts[0] if len(parts) >= 1 else ''
        mid = parts[1] if len(parts) == 3 else ''
        right = parts[-1] if len(parts) >= 2 else ''
        for role, side in (('reactant', left), ('reagent', mid), ('product', right)):
            for smi in side.split('.'):
                smi = smi.strip()
                if not smi:
                    continue
                feat = enrich_molecule(smiles=smi)
                con.execute(
                    'INSERT INTO reaction_participants(reaction_id, role, smiles, inchikey, formula, mw, fp_blob) VALUES(?,?,?,?,?,?,?)',
                    (rid, role, feat['smiles'] or smi, feat['inchikey'], feat['formula'], feat['mw'], feat['fp_blob']),
                )

    _audit(con, actor, 'upsert_reaction', rec_uuid, f'{title} yield={yield_pct}')
    con.commit()
    return get_reaction_detail(con, rid)


def get_reaction_detail(con: sqlite3.Connection, reaction_id: int) -> Dict[str, Any]:
    row = con.execute('SELECT * FROM reactions WHERE id = ?', (reaction_id,)).fetchone()
    if not row:
        raise ValueError('反应记录不存在')
    d = dict(row)
    raw_png = d.pop('preview_png', None)
    d['has_preview'] = bool(raw_png)
    d['preview_rev'] = int(d.get('preview_rev') or 0)
    d['participants'] = [
        {k: r[k] for k in ('role', 'smiles', 'inchikey', 'formula', 'mw')}
        for r in con.execute('SELECT role, smiles, inchikey, formula, mw FROM reaction_participants WHERE reaction_id = ?', (reaction_id,))
    ]
    d['attachments'] = [
        dict(r) for r in con.execute('SELECT * FROM reaction_attachments WHERE reaction_id = ? ORDER BY id DESC', (reaction_id,))
    ]
    return d


def _safe_folder_name(name: str, fallback: str) -> str:
    cleaned = re.sub(r'[\\/:*?"<>|]+', '_', (name or '').strip()).strip(' .')
    return (cleaned[:60] if cleaned else fallback)


def add_reaction_attachment(
    con: sqlite3.Connection,
    db_path: Path,
    reaction_id: int,
    source_path: Path,
    copy_into_store: bool = True,
    nmr_library_dir: Optional[str] = None,
    attachments_dir: Optional[str] = None,
) -> Dict[str, Any]:
    source_path = _attachment_path(source_path)
    info = inspect_attachment(source_path)
    stored_path = str(source_path)
    if copy_into_store:
        rxn_row = con.execute('SELECT title FROM reactions WHERE id = ?', (reaction_id,)).fetchone()
        if not rxn_row:
            raise ValueError('目标记录不存在，无法保存附件')
        rxn_title = rxn_row['title']
        sub_name = f'{_safe_folder_name(rxn_title, f"rxn_{reaction_id}")}_{reaction_id}'
        base_root = _resolve_attachment_base_root(info.get('kind', 'file'), db_path, nmr_library_dir, attachments_dir)
        stored_path = str(_archive_attachment(source_path, base_root, db_path, sub_name))
    cur = con.execute(
        'INSERT INTO reaction_attachments(reaction_id, kind, name, stored_path, summary, metadata_json, created_at) VALUES(?,?,?,?,?,?,?)',
        (reaction_id, info['kind'], info['name'], stored_path, info['summary'], json.dumps(info['spectra'], ensure_ascii=False), now_iso()),
    )
    rev = _next_counter(con, 'next_rev')
    con.execute('UPDATE reactions SET rev=?, updated_at=? WHERE id=?', (rev, now_iso(), reaction_id))
    con.commit()
    row = con.execute('SELECT * FROM reaction_attachments WHERE id = ?', (cur.lastrowid,)).fetchone()
    return dict(row)


def search_reactions(
    con: sqlite3.Connection,
    text: str = '',
    project_tag: str = '',
    role: str = 'any',
    query_smiles: str = '',
    query_cdxml: str = '',
    min_yield: Optional[float] = None,
    max_yield: Optional[float] = None,
    sort_by: str = 'created_date_desc',
    limit: int = 300,
) -> Dict[str, Any]:
    t0 = time.perf_counter()
    where = ['deleted = 0']
    params: List[Any] = []
    if project_tag and project_tag != '全部':
        where.append('project_tag = ?')
        params.append(project_tag)
    if min_yield is not None:
        where.append('yield_pct >= ?')
        params.append(float(min_yield))
    if max_yield is not None:
        where.append('yield_pct <= ?')
        params.append(float(max_yield))
    if text:
        like = f'%{text.strip().lower()}%'
        where.append(
            '(LOWER(title) LIKE ? OR LOWER(project_tag) LIKE ? OR LOWER(conditions_text) LIKE ? '
            'OR LOWER(catalyst) LIKE ? OR LOWER(solvent) LIKE ? OR LOWER(wavelength) LIKE ? '
            'OR LOWER(atmosphere) LIKE ? OR LOWER(purification) LIKE ? OR LOWER(notes) LIKE ? OR LOWER(author) LIKE ?)'
        )
        params.extend([like] * 10)

    # Optional chemical substructure filter (reactant, product, any, or reaction A>>B / A>M>B / canvas CDXML)
    allowed_ids: Optional[set] = None
    query_summary = ''
    if HAS_RDKIT and (query_smiles or query_cdxml):
        q_smi = (query_smiles or '').strip()
        if q_smi and '>' in q_smi:
            parts = q_smi.split('>')
            l_smi = parts[0].strip() if len(parts) >= 1 else ''
            r_smi = parts[-1].strip() if len(parts) >= 2 else ''
            query_summary = q_smi
            l_ids: Optional[set] = None
            r_ids: Optional[set] = None
            for s in [x.strip() for x in l_smi.split('.') if x.strip()]:
                m = _query_to_mol(s)
                if m is not None:
                    h = _match_rxn_participants(con, m, 'reactant')
                    l_ids = h if l_ids is None else (l_ids & h)
            for s in [x.strip() for x in r_smi.split('.') if x.strip()]:
                m = _query_to_mol(s)
                if m is not None:
                    h = _match_rxn_participants(con, m, 'product')
                    r_ids = h if r_ids is None else (r_ids & h)
            if l_ids is not None and r_ids is not None:
                allowed_ids = l_ids & r_ids
            else:
                allowed_ids = l_ids if l_ids is not None else r_ids
        elif q_smi:
            query_summary = q_smi
            mols = [_query_to_mol(s.strip()) for s in q_smi.split('.') if s.strip()]
            mols = [m for m in mols if m is not None]
            for m in mols:
                h = _match_rxn_participants(con, m, role)
                allowed_ids = h if allowed_ids is None else (allowed_ids & h)
        elif query_cdxml:
            has_arrow = ('<arrow' in query_cdxml.lower()) or ('arrowtype=' in query_cdxml.lower())
            if has_arrow:
                parsed_q = parse_reaction_cdxml(query_cdxml)
                query_summary = parsed_q.get('rxn_smiles') or ''
                r_list = [x['smiles'] for x in parsed_q.get('reactants', []) if x.get('smiles')]
                p_list = [x['smiles'] for x in parsed_q.get('products', []) if x.get('smiles')]
                strict_ids: Optional[set] = None
                if role in ('any', 'reactant'):
                    for s in r_list:
                        m = _query_to_mol(s)
                        if m is not None:
                            h = _match_rxn_participants(con, m, 'reactant')
                            strict_ids = h if strict_ids is None else (strict_ids & h)
                if role in ('any', 'product'):
                    for s in p_list:
                        m = _query_to_mol(s)
                        if m is not None:
                            h = _match_rxn_participants(con, m, 'product')
                            strict_ids = h if strict_ids is None else (strict_ids & h)
                # Fallback: if strict reactant/product role matching yields 0 hits (e.g., legacy records with
                # participants stored as reagents), retry matching all extracted fragments with role='any'.
                if strict_ids:
                    allowed_ids = strict_ids
                else:
                    all_frags = _extract_cdxml_fragments(query_cdxml)
                    if all_frags:
                        if not query_summary:
                            query_summary = '.'.join(f['smiles'] for f in all_frags if f.get('smiles'))
                        for f in all_frags:
                            if f.get('mol') is not None:
                                h = _match_rxn_participants(con, f['mol'], 'any' if role == 'any' else role)
                                allowed_ids = h if allowed_ids is None else (allowed_ids & h)
                    elif strict_ids is not None:
                        allowed_ids = strict_ids
            else:
                frags = _extract_cdxml_fragments(query_cdxml)
                if frags:
                    query_summary = '.'.join(f['smiles'] for f in frags if f.get('smiles'))
                    for f in frags:
                        if f.get('mol') is not None:
                            h = _match_rxn_participants(con, f['mol'], role)
                            allowed_ids = h if allowed_ids is None else (allowed_ids & h)
                else:
                    q_mol = _query_to_mol('', query_cdxml)
                    if q_mol is not None:
                        try:
                            query_summary = Chem.MolToSmiles(q_mol, isomericSmiles=True)
                        except Exception:
                            query_summary = ''
                        allowed_ids = _match_rxn_participants(con, q_mol, role)

    sql = f'SELECT * FROM reactions WHERE {" AND ".join(where)} ORDER BY id DESC'
    items = []
    for row in con.execute(sql, params):
        if allowed_ids is not None and row['id'] not in allowed_ids:
            continue
        d = dict(row)
        raw_png = d.pop('preview_png', None)
        d['has_preview'] = bool(raw_png)
        d['preview_rev'] = int(d.get('preview_rev') or 0)
        att_rows = con.execute('SELECT id, kind, name, stored_path, summary FROM reaction_attachments WHERE reaction_id = ?', (row['id'],)).fetchall()
        d['attachments'] = [dict(a) for a in att_rows]
        d['attachment_summary'] = ' ; '.join(a['summary'] for a in att_rows[:3])
        items.append(d)

    _sort_records(items, sort_by, is_reaction=True)
    matched_total = len(items)
    if len(items) > limit:
        items = items[:limit]

    projects = [r[0] for r in con.execute("SELECT DISTINCT project_tag FROM reactions WHERE deleted=0 AND project_tag != '' ORDER BY project_tag")]
    total_count = con.execute('SELECT COUNT(*) FROM reactions WHERE deleted=0').fetchone()[0]
    return {
        'items': items,
        'matched_count': len(items),
        'matched_total': matched_total,
        'total_count': total_count,
        'projects': projects,
        'query_summary': query_summary,
        'elapsed_ms': round((time.perf_counter() - t0) * 1000, 2),
    }


def _match_rxn_participants(con: sqlite3.Connection, q_mol, role: str) -> set:
    q_fp = DataStructs.BitVectToBinaryText(Chem.PatternFingerprint(q_mol, fpSize=512))
    sql = 'SELECT reaction_id, smiles, fp_blob FROM reaction_participants'
    params: List[Any] = []
    if role in ('reactant', 'product'):
        sql += ' WHERE role = ?'
        params.append(role)
    hits = set()
    for rid, smi, fp_blob in con.execute(sql, params):
        if rid in hits or not smi:
            continue
        if q_fp and fp_blob and not _fp_substructure_match(q_fp, fp_blob):
            continue
        t_mol = Chem.MolFromSmiles(smi)
        if t_mol is not None and t_mol.HasSubstructMatch(q_mol):
            hits.add(rid)
    return hits


def export_reactions_table_xlsx(con: sqlite3.Connection, out_path: Path, project_tag: str = '') -> Dict[str, Any]:
    sql = 'SELECT * FROM reactions WHERE deleted=0'
    params: List[Any] = []
    if project_tag and project_tag != '全部':
        sql += ' AND project_tag = ?'
        params.append(project_tag)
    sql += ' ORDER BY yield_pct DESC, id DESC'
    headers = ['Entry', '标题', '项目', '反应SMILES', '底物用量', '催化剂', '溶剂', '光源/波长', '温度', '时间', '气氛', '产物质量/量', '产率(%)', '条件全文', '纯化笔记', '记录人', '日期', '备注']
    rows_out = []
    for idx, r in enumerate(con.execute(sql, params), start=1):
        rows_out.append([
            idx, r['title'], r['project_tag'], r['rxn_smiles'], r['reactant_amount'], r['catalyst'], r['solvent'],
            r['wavelength'], r['temperature'], r['time_text'], r['atmosphere'], r['product_amount'],
            r['yield_pct'] if r['yield_pct'] is not None else '',
            r['conditions_text'], r['purification'], r['author'], r['created_date'], r['notes'],
        ])
    write_xlsx(out_path, headers, rows_out, sheet_name='Reactions')
    return {'path': str(out_path), 'count': len(rows_out)}


# =============================================================================
# 8. Multi-Library Registry & LAN Share Host / Client Sync
# =============================================================================

def default_config_path() -> Path:
    base = Path(os.environ.get('APPDATA') or Path.home()) / 'MoleculeStudio'
    base.mkdir(parents=True, exist_ok=True)
    return base / 'databases.json'


def load_registry(cfg_path: Optional[Path] = None) -> Dict[str, Any]:
    p = cfg_path or default_config_path()
    if p.is_file():
        try:
            data = json.loads(p.read_text(encoding='utf-8'))
            data.setdefault('default_storage_dir', '')
            data.setdefault('nmr_library_dir', '')
            data.setdefault('attachments_dir', '')
            data.setdefault('libraries', [])
            data.setdefault('active_reagent_lib_id', '')
            data.setdefault('active_reaction_lib_id', '')
            return data
        except Exception:
            pass
    return {
        'default_storage_dir': '',
        'active_reagent_lib_id': '',
        'active_reaction_lib_id': '',
        'libraries': [],
    }


def save_registry(reg: Dict[str, Any], cfg_path: Optional[Path] = None) -> None:
    p = cfg_path or default_config_path()
    p.parent.mkdir(parents=True, exist_ok=True)
    tmp = p.with_suffix(p.suffix + f'.{threading.get_ident()}.tmp')
    tmp.write_text(json.dumps(reg, ensure_ascii=False, indent=2), encoding='utf-8')
    os.replace(tmp, p)


def hash_password(pw: str) -> str:
    return hashlib.sha256(('MSDB_V1:' + (pw or '')).encode('utf-8')).hexdigest()


def get_local_lan_ip() -> str:
    try:
        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        s.connect(('8.8.8.8', 80))
        ip = s.getsockname()[0]
        s.close()
        return ip
    except Exception:
        return '127.0.0.1'


class LanHostManager:
    """Hosts one or more local .msdb libraries over LAN HTTP + UDP discovery."""

    def __init__(self) -> None:
        self._servers: Dict[str, Dict[str, Any]] = {}
        self._lock = threading.Lock()

    def status(self) -> List[Dict[str, Any]]:
        with self._lock:
            return [
                {
                    'lib_id': lid,
                    'group_name': info['group_name'],
                    'port': info['port'],
                    'url': f"http://{get_local_lan_ip()}:{info['port']}",
                    'db_path': str(info['db_path']),
                }
                for lid, info in self._servers.items()
            ]

    def stop(self, lib_id: str) -> Dict[str, Any]:
        with self._lock:
            info = self._servers.pop(lib_id, None)
        if info:
            info['stop_event'].set()
            try:
                info['httpd'].shutdown()
                info['httpd'].server_close()
            except Exception:
                pass
        return {'stopped': True, 'lib_id': lib_id}

    def start(self, lib_id: str, db_path: Path, group_name: str, edit_password: str, readonly_password: str = '', port: int = 18600) -> Dict[str, Any]:
        self.stop(lib_id)
        edit_hash = hash_password(edit_password)
        ro_hash = hash_password(readonly_password) if readonly_password else ''
        stop_event = threading.Event()
        db_lock = threading.Lock()

        class Handler(BaseHTTPRequestHandler):
            def log_message(self, fmt, *args):
                pass

            def _send_json(self, code: int, payload: Any):
                body = json.dumps(payload, ensure_ascii=False).encode('utf-8')
                self.send_response(code)
                self.send_header('Content-Type', 'application/json; charset=utf-8')
                self.send_header('Content-Length', str(len(body)))
                self.end_headers()
                self.wfile.write(body)

            def _auth(self) -> Optional[str]:
                g = urllib.parse.unquote(self.headers.get('X-MS-Group', ''))
                pw = urllib.parse.unquote(self.headers.get('X-MS-Password', ''))
                if g != group_name:
                    return None
                h = hash_password(pw)
                if hmac.compare_digest(h, edit_hash):
                    return 'edit'
                if ro_hash and hmac.compare_digest(h, ro_hash):
                    return 'readonly'
                return None

            def do_GET(self):
                parsed = urllib.parse.urlparse(self.path)
                if parsed.path == '/':
                    # Lightweight mobile-friendly LAN web UI
                    html = _LAN_MOBILE_HTML.replace('__GROUP_NAME__', _xml_escape(group_name))
                    raw = html.encode('utf-8')
                    self.send_response(200)
                    self.send_header('Content-Type', 'text/html; charset=utf-8')
                    self.send_header('Content-Length', str(len(raw)))
                    self.end_headers()
                    self.wfile.write(raw)
                    return

                if parsed.path == '/api/info':
                    self._send_json(200, {'group_name': group_name, 'server': 'MoleculeStudio-DB', 'version': 1})
                    return

                role = self._auth()
                if not role:
                    self._send_json(401, {'error': '库名或密码错误'})
                    return

                qs = urllib.parse.parse_qs(parsed.query)
                if parsed.path == '/api/sync':
                    since = int(qs.get('since', ['0'])[0])
                    with db_lock, closing(open_db(db_path)) as con:
                        reag = [_row_to_reagent_dict(r, include_fp=True) for r in con.execute('SELECT * FROM reagents WHERE rev > ? ORDER BY rev ASC', (since,))]
                        rxns = [dict(r) for r in con.execute('SELECT * FROM reactions WHERE rev > ? ORDER BY rev ASC', (since,))]
                        cur_rev_row = con.execute("SELECT value FROM meta WHERE key='next_rev'").fetchone()
                        cur_rev = int(cur_rev_row[0]) - 1 if cur_rev_row else 0
                    self._send_json(200, {'role': role, 'rev': cur_rev, 'reagents': reag, 'reactions': rxns})
                    return

                if parsed.path == '/api/web/search':
                    q = qs.get('q', [''])[0]
                    with db_lock, closing(open_db(db_path)) as con:
                        res = search_reagents(con, text=q, limit=100)
                    self._send_json(200, res)
                    return

                self._send_json(404, {'error': 'not found'})

            def do_POST(self):
                role = self._auth()
                if not role:
                    self._send_json(401, {'error': '库名或密码错误'})
                    return
                if role != 'edit':
                    self._send_json(403, {'error': '当前为只读权限，无权修改'})
                    return
                length = int(self.headers.get('Content-Length', '0'))
                body = json.loads(self.rfile.read(length).decode('utf-8')) if length > 0 else {}
                actor = urllib.parse.unquote(self.headers.get('X-MS-Actor', 'lan_user'))
                parsed = urllib.parse.urlparse(self.path)
                with db_lock, closing(open_db(db_path)) as con:
                    if parsed.path == '/api/reagents/upsert':
                        rec = upsert_reagent(con, body, actor=actor)
                        self._send_json(200, {'item': rec})
                        return
                    if parsed.path == '/api/reagents/delete':
                        res = soft_delete_reagent(con, body.get('uuid', ''), actor=actor)
                        self._send_json(200, res)
                        return
                    if parsed.path == '/api/reactions/upsert':
                        rec = upsert_reaction(con, body, actor=actor)
                        self._send_json(200, {'item': rec})
                        return
                self._send_json(404, {'error': 'not found'})

        httpd = ThreadingHTTPServer(('0.0.0.0', int(port)), Handler)
        actual_port = httpd.server_address[1]
        t_http = threading.Thread(target=httpd.serve_forever, daemon=True)
        t_http.start()

        # UDP LAN discovery responder
        def udp_loop():
            try:
                sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
                sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
                sock.bind(('0.0.0.0', UDP_DISCOVERY_PORT))
                sock.settimeout(0.6)
                while not stop_event.is_set():
                    try:
                        pkt, addr = sock.recvfrom(512)
                        if pkt.startswith(UDP_MAGIC):
                            reply = json.dumps({
                                'group_name': group_name,
                                'port': actual_port,
                                'ip': get_local_lan_ip(),
                            }, ensure_ascii=False).encode('utf-8')
                            sock.sendto(b'MSDB_OFFER_V1:' + reply, addr)
                    except socket.timeout:
                        continue
                    except Exception:
                        break
                sock.close()
            except Exception:
                pass

        t_udp = threading.Thread(target=udp_loop, daemon=True)
        t_udp.start()

        with self._lock:
            self._servers[lib_id] = {
                'httpd': httpd,
                'stop_event': stop_event,
                'group_name': group_name,
                'port': actual_port,
                'db_path': db_path,
            }
        return {
            'lib_id': lib_id,
            'group_name': group_name,
            'port': actual_port,
            'url': f'http://{get_local_lan_ip()}:{actual_port}',
        }


def _get_local_ipv4_addresses() -> List[str]:
    """Return distinct non-loopback IPv4 addresses on this machine."""
    ips: List[str] = []
    primary = get_local_lan_ip()
    if primary and not primary.startswith('127.'):
        ips.append(primary)
    try:
        for fam, _, _, _, sockaddr in socket.getaddrinfo(socket.gethostname(), None, socket.AF_INET):
            ip = sockaddr[0]
            if ip and not ip.startswith('127.') and not ip.startswith('169.254.') and ip not in ips:
                ips.append(ip)
    except Exception:
        pass
    return ips


def _get_broadcast_targets() -> List[str]:
    """Return UDP broadcast targets: global 255.255.255.255 + per-interface /24 directed broadcasts."""
    targets = ['255.255.255.255']
    for ip in _get_local_ipv4_addresses():
        try:
            net = ipaddress.IPv4Network(f'{ip}/24', strict=False)
            bcast = str(net.broadcast_address)
            if bcast not in targets:
                targets.append(bcast)
        except Exception:
            pass
    return targets


def _host_catalog(reg):
    """LAN clients see this host's libraries, never its outbound subscriptions."""
    libs = [{key: lib[key] for key in ('id', 'kind', 'name', 'mode', 'base_name') if key in lib}
            for lib in reg.get('libraries', []) if lib.get('mode', 'local') == 'local']
    catalog = {'libraries': libs, 'ui_settings': reg.get('ui_settings', {})}
    for kind in ('reaction', 'reagent'):
        key = 'active_' + kind + '_lib_id'
        ids = [lib['id'] for lib in libs if lib['kind'] == kind]
        catalog[key] = reg.get(key) if reg.get(key) in ids else next(iter(ids), '')
    return catalog


def _web_library(reg, lib_id, desktop):
    lib = _find_lib(reg, lib_id)
    if not desktop and lib.get('mode', 'local') != 'local':
        raise ValueError('该库不属于当前主机，请刷新库列表或直接访问库所在的主机')
    return lib


def _build_web_app_beacon(cfg_path: Optional[Path], actual_port: int) -> Dict[str, Any]:
    """Build non-sensitive host metadata for /api/health and UDP LAN discovery."""
    reg = load_registry(cfg_path)
    wa = reg.get('web_access') or {}
    libs = _host_catalog(reg)['libraries']
    lib_names = [str(l.get('name') or '').strip() for l in libs if str(l.get('name') or '').strip()][:4]
    return {
        'mode': 'web_app',
        'service': 'MoleculeStudio-Database-Web',
        'ip': get_local_lan_ip(),
        'port': int(actual_port),
        'hostname': socket.gethostname(),
        'owner': os.environ.get('USERNAME') or os.environ.get('USER') or 'Researcher',
        'lan_enabled': bool(wa.get('lan_enabled', True)),
        'has_pin': bool(wa.get('lan_password_hash', '')),
        'library_count': len(libs),
        'library_names': lib_names,
    }


def _probe_lan_web_host(ip: str, port: int, tcp_timeout: float = 0.22, http_timeout: float = 0.8) -> Optional[Dict[str, Any]]:
    """Fast TCP check followed by /api/health probe for a single LAN IP."""
    try:
        with socket.create_connection((ip, port), timeout=tcp_timeout):
            pass
    except Exception:
        return None
    try:
        req = urllib.request.Request(f'http://{ip}:{port}/api/health')
        with urllib.request.urlopen(req, timeout=http_timeout) as resp:
            info = json.loads(resp.read().decode('utf-8'))
            if info.get('service') != 'MoleculeStudio-Database-Web':
                return None
            if info.get('lan_enabled') is False:
                return None
            if 'library_count' in info and int(info.get('library_count') or 0) <= 0:
                return None
            return {
                'mode': 'web_app',
                'url': f'http://{ip}:{port}',
                'ip': ip,
                'port': int(info.get('port') or port),
                'hostname': str(info.get('hostname') or ''),
                'owner': str(info.get('user') or info.get('owner') or ''),
                'group_name': '',
                'library_count': int(info.get('library_count') or 0),
                'library_names': list(info.get('library_names') or [])[:4],
                'has_pin': bool(info.get('has_pin', False)),
                'via': 'scan',
            }
    except Exception:
        return None


def discover_lan_hosts(
    timeout: float = 0.7,
    scan_subnet: bool = True,
    default_web_port: int = 18680,
    exclude_self: bool = True,
    self_port: Optional[int] = None,
) -> List[Dict[str, Any]]:
    """Discover MoleculeStudio LAN hosts via UDP broadcast (web_app + sync_host) + fast /24 subnet scan fallback."""
    timeout = max(0.15, min(float(timeout), 3.0))
    local_ips = set(_get_local_ipv4_addresses())
    local_ips.add('127.0.0.1')
    found: Dict[str, Dict[str, Any]] = {}

    def _is_self(ip: str, port: int) -> bool:
        if not exclude_self:
            return False
        if ip not in local_ips:
            return False
        if self_port is not None:
            return int(port) == int(self_port)
        return True

    # 1. Fast UDP broadcast discovery (both Web App port 18681 and legacy P2P port 18601)
    try:
        sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        sock.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
        sock.settimeout(0.2)
        for target in _get_broadcast_targets():
            for dport in (WEB_UDP_DISCOVERY_PORT, UDP_DISCOVERY_PORT):
                try:
                    sock.sendto(UDP_MAGIC, (target, dport))
                except Exception:
                    pass
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            remaining = max(0.02, deadline - time.monotonic())
            sock.settimeout(min(0.2, remaining))
            try:
                pkt, addr = sock.recvfrom(2048)
                if pkt.startswith(WEB_UDP_OFFER_PREFIX):
                    info = json.loads(pkt[len(WEB_UDP_OFFER_PREFIX):].decode('utf-8'))
                    # Always prefer the actual UDP sender IP (addr[0]) over self-reported IP,
                    # which may belong to a virtual/WSL/TUN adapter (e.g. 172.x) unreachable on LAN.
                    ip = str(addr[0] or info.get('ip') or '')
                    port = int(info.get('port') or default_web_port)
                    if _is_self(ip, port):
                        continue
                    if info.get('lan_enabled') is False:
                        continue
                    if 'library_count' in info and int(info.get('library_count') or 0) <= 0:
                        continue
                    url = f'http://{ip}:{port}'
                    found[f'web_app|{url}'] = {
                        'mode': 'web_app',
                        'url': url,
                        'ip': ip,
                        'port': port,
                        'hostname': str(info.get('hostname') or ''),
                        'owner': str(info.get('owner') or ''),
                        'group_name': '',
                        'library_count': int(info.get('library_count') or 0),
                        'library_names': list(info.get('library_names') or [])[:4],
                        'has_pin': bool(info.get('has_pin', False)),
                        'via': 'udp',
                    }
                elif pkt.startswith(b'MSDB_OFFER_V1:'):
                    info = json.loads(pkt[len(b'MSDB_OFFER_V1:'):].decode('utf-8'))
                    ip = str(addr[0] or info.get('ip') or '')
                    port = int(info.get('port') or 18600)
                    if _is_self(ip, port):
                        continue
                    gname = str(info.get('group_name') or '')
                    url = f'http://{ip}:{port}'
                    found[f'sync_host|{url}|{gname}'] = {
                        'mode': 'sync_host',
                        'group_name': gname,
                        'url': url,
                        'ip': ip,
                        'port': port,
                        'hostname': '',
                        'owner': '',
                        'library_count': 1,
                        'library_names': [gname] if gname else [],
                        'has_pin': True,
                        'via': 'udp',
                    }
            except socket.timeout:
                continue
            except Exception:
                continue
        sock.close()
    except Exception:
        pass

    # 2. Fallback: fast concurrent /24 subnet TCP + /api/health scan on default_web_port
    if scan_subnet and default_web_port > 0:
        primary = get_local_lan_ip()
        try:
            ip_obj = ipaddress.IPv4Address(primary)
            if ip_obj.is_private and not ip_obj.is_loopback:
                net = ipaddress.IPv4Network(f'{primary}/24', strict=False)
                already_web_ips = {v['ip'] for v in found.values() if v.get('mode') == 'web_app' and int(v.get('port', 0)) == int(default_web_port)}
                candidates = [
                    str(h) for h in net.hosts()
                    if str(h) not in already_web_ips and not _is_self(str(h), default_web_port)
                ]
                if candidates:
                    with concurrent.futures.ThreadPoolExecutor(max_workers=64) as ex:
                        futs = [ex.submit(_probe_lan_web_host, ip, default_web_port) for ip in candidates]
                        for fut in concurrent.futures.as_completed(futs):
                            try:
                                item = fut.result()
                                if item:
                                    found.setdefault(f"web_app|{item['url']}", item)
                            except Exception:
                                pass
        except Exception:
            pass

    res = list(found.values())
    res.sort(key=lambda x: (0 if x.get('mode') == 'web_app' else 1, x.get('hostname') or '', x.get('ip') or ''))
    return res


def sync_from_remote(lib_entry: Dict[str, Any]) -> Dict[str, Any]:
    """Pull incremental changes (since last_rev) from a LAN shared host into local SQLite mirror."""
    remote = lib_entry.get('remote') or {}
    url = remote.get('url', '').rstrip('/')
    group_name = remote.get('group_name', '')
    password = remote.get('password', '')
    since = int(remote.get('last_rev', 0))
    req = urllib.request.Request(
        f'{url}/api/sync?since={since}',
        headers={
            'X-MS-Group': urllib.parse.quote(group_name),
            'X-MS-Password': urllib.parse.quote(password),
        },
    )
    try:
        with urllib.request.urlopen(req, timeout=6) as resp:
            payload = json.loads(resp.read().decode('utf-8'))
    except urllib.error.HTTPError as e:
        if e.code == 401:
            raise ValueError('局域网共享库名或密码错误')
        raise ValueError(f'同步失败 (HTTP {e.code})')
    except Exception as e:
        raise ValueError(f'无法连接到局域网主机（已保持离线缓存可用）：{e}')

    db_path = Path(lib_entry['db_path'])
    reag_changes = payload.get('reagents', [])
    rxn_changes = payload.get('reactions', [])
    with closing(open_db(db_path, lib_entry.get('id'))) as con:
        con.execute('BEGIN')
        for r in reag_changes:
            fp_blob = base64.b64decode(r.get('fp_b64', '')) if r.get('fp_b64') else b''
            con.execute(
                """INSERT INTO reagents(
                    uuid, product_code, cas, name_en, name_zh, category, brand, supplier,
                    purity, spec, quantity, batch_no, location, price, barcode,
                    expiry_date, created_date, creator, notes, epc_hex, short_code,
                    tid_hex, status, smiles, inchikey, formula, mw, carbon_count,
                    fp_blob, rev, deleted, updated_at, updated_by
                ) VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)
                ON CONFLICT(uuid) DO UPDATE SET
                    product_code=excluded.product_code, cas=excluded.cas, name_en=excluded.name_en,
                    name_zh=excluded.name_zh, category=excluded.category, brand=excluded.brand,
                    supplier=excluded.supplier, purity=excluded.purity, spec=excluded.spec,
                    quantity=excluded.quantity, batch_no=excluded.batch_no, location=excluded.location,
                    price=excluded.price, barcode=excluded.barcode, expiry_date=excluded.expiry_date,
                    created_date=excluded.created_date, creator=excluded.creator, notes=excluded.notes,
                    epc_hex=excluded.epc_hex, short_code=excluded.short_code, tid_hex=excluded.tid_hex,
                    status=excluded.status, smiles=excluded.smiles, inchikey=excluded.inchikey,
                    formula=excluded.formula, mw=excluded.mw, carbon_count=excluded.carbon_count,
                    fp_blob=excluded.fp_blob, rev=excluded.rev, deleted=excluded.deleted,
                    updated_at=excluded.updated_at, updated_by=excluded.updated_by""",
                (
                    r['uuid'], r.get('product_code', ''), r.get('cas', ''), r.get('name_en', ''), r.get('name_zh', ''),
                    r.get('category', ''), r.get('brand', ''), r.get('supplier', ''), r.get('purity', ''), r.get('spec', ''),
                    r.get('quantity', '1'), r.get('batch_no', ''), r.get('location', ''), r.get('price', ''), r.get('barcode', ''),
                    r.get('expiry_date', ''), r.get('created_date', ''), r.get('creator', ''), r.get('notes', ''),
                    r.get('epc_hex', ''), r.get('short_code', ''), r.get('tid_hex', ''), r.get('status', '在库'),
                    r.get('smiles', ''), r.get('inchikey', ''), r.get('formula', ''), float(r.get('mw') or 0.0),
                    int(r.get('carbon_count') or 0), fp_blob, int(r.get('rev') or 1), int(r.get('deleted') or 0),
                    r.get('updated_at', ''), r.get('updated_by', ''),
                ),
            )
        for rx in rxn_changes:
            con.execute(
                """INSERT INTO reactions(
                    uuid, title, project_tag, rxn_smiles, conditions_text, catalyst, solvent,
                    wavelength, temperature, time_text, atmosphere, yield_pct,
                    purification, notes, author, created_date, raw_cdxml,
                    rev, deleted, updated_at, updated_by
                ) VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)
                ON CONFLICT(uuid) DO UPDATE SET
                    title=excluded.title, project_tag=excluded.project_tag, rxn_smiles=excluded.rxn_smiles,
                    conditions_text=excluded.conditions_text, catalyst=excluded.catalyst, solvent=excluded.solvent,
                    wavelength=excluded.wavelength, temperature=excluded.temperature, time_text=excluded.time_text,
                    atmosphere=excluded.atmosphere, yield_pct=excluded.yield_pct, purification=excluded.purification,
                    notes=excluded.notes, author=excluded.author, created_date=excluded.created_date,
                    raw_cdxml=excluded.raw_cdxml, rev=excluded.rev, deleted=excluded.deleted,
                    updated_at=excluded.updated_at, updated_by=excluded.updated_by""",
                (
                    rx['uuid'], rx.get('title', ''), rx.get('project_tag', ''), rx.get('rxn_smiles', ''),
                    rx.get('conditions_text', ''), rx.get('catalyst', ''), rx.get('solvent', ''),
                    rx.get('wavelength', ''), rx.get('temperature', ''), rx.get('time_text', ''),
                    rx.get('atmosphere', ''), rx.get('yield_pct'), rx.get('purification', ''),
                    rx.get('notes', ''), rx.get('author', ''), rx.get('created_date', ''),
                    rx.get('raw_cdxml', ''), int(rx.get('rev') or 1), int(rx.get('deleted') or 0),
                    rx.get('updated_at', ''), rx.get('updated_by', ''),
                ),
            )
            # Rebuild participant index for synced reactions
            row_id = con.execute('SELECT id FROM reactions WHERE uuid=?', (rx['uuid'],)).fetchone()[0]
            con.execute('DELETE FROM reaction_participants WHERE reaction_id=?', (row_id,))
            smi_all = rx.get('rxn_smiles', '')
            if '>>' in smi_all:
                l_part, r_part = smi_all.split('>>', 1)
                for role_name, side in (('reactant', l_part), ('product', r_part)):
                    for smi in side.split('.'):
                        if smi.strip():
                            feat = enrich_molecule(smiles=smi.strip())
                            con.execute(
                                'INSERT INTO reaction_participants(reaction_id, role, smiles, inchikey, formula, mw, fp_blob) VALUES(?,?,?,?,?,?,?)',
                                (row_id, role_name, feat['smiles'] or smi.strip(), feat['inchikey'], feat['formula'], feat['mw'], feat['fp_blob']),
                            )
        con.commit()

    remote['last_rev'] = int(payload.get('rev', since))
    remote['can_edit'] = payload.get('role') == 'edit'
    return {
        'synced_reagents': len(reag_changes),
        'synced_reactions': len(rxn_changes),
        'rev': remote['last_rev'],
        'can_edit': remote['can_edit'],
    }


def push_remote_post(lib_entry: Dict[str, Any], endpoint: str, body: Dict[str, Any]) -> Dict[str, Any]:
    remote = lib_entry.get('remote') or {}
    url = remote.get('url', '').rstrip('/') + endpoint
    raw = json.dumps(body, ensure_ascii=False).encode('utf-8')
    req = urllib.request.Request(
        url,
        data=raw,
        method='POST',
        headers={
            'Content-Type': 'application/json; charset=utf-8',
            'X-MS-Group': urllib.parse.quote(remote.get('group_name', '')),
            'X-MS-Password': urllib.parse.quote(remote.get('password', '')),
            'X-MS-Actor': urllib.parse.quote(remote.get('member_name', 'member')),
        },
    )
    try:
        with urllib.request.urlopen(req, timeout=8) as resp:
            return json.loads(resp.read().decode('utf-8'))
    except urllib.error.HTTPError as e:
        msg = e.read().decode('utf-8', 'ignore')
        raise ValueError(f'远程写入失败 ({e.code})：{msg}')


_LAN_MOBILE_HTML = """<!doctype html>
<html lang="zh-CN"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>__GROUP_NAME__ - MoleculeStudio 局域网试剂库</title>
<style>
body{font-family:-apple-system,"Microsoft YaHei",sans-serif;margin:0;background:#f5f7fb;color:#1f2937}
.top{background:#1d4ed8;color:#fff;padding:14px 16px;font-weight:600;font-size:16px}
.box{padding:12px;max-width:760px;margin:auto}
input,button{font-size:15px;padding:9px 11px;border-radius:8px;border:1px solid #cbd5e1}
.row{display:flex;gap:8px;margin-bottom:10px}
.row input{flex:1}
button{background:#2563eb;color:#fff;border:none;cursor:pointer}
.card{background:#fff;border-radius:10px;padding:12px;margin-bottom:10px;box-shadow:0 1px 3px rgba(0,0,0,.08)}
.loc{display:inline-block;background:#dbeafe;color:#1e40af;padding:2px 8px;border-radius:6px;font-weight:600;font-size:13px}
.meta{color:#64748b;font-size:13px;margin-top:4px}
</style></head><body>
<div class="top">__GROUP_NAME__ · 局域网试剂库</div>
<div class="box">
  <div class="row"><input id="pw" type="password" placeholder="输入课题组密码"><button onclick="doSearch()">连接/查询</button></div>
  <div class="row"><input id="q" placeholder="搜索 CAS / 中英文名 / 位置 / EPC..." onkeydown="if(event.key==='Enter')doSearch()"></div>
  <div id="list"></div>
</div>
<script>
const G="__GROUP_NAME__";
async function doSearch(){
  const pw=document.getElementById('pw').value, q=document.getElementById('q').value;
  const r=await fetch('/api/web/search?q='+encodeURIComponent(q),{headers:{'X-MS-Group':encodeURIComponent(G),'X-MS-Password':encodeURIComponent(pw)}});
  const el=document.getElementById('list');
  if(!r.ok){el.innerHTML='<div class="card">密码错误或未授权</div>';return;}
  const d=await r.json();
  el.innerHTML=d.items.map(x=>`<div class="card"><b>${x.name_zh||x.name_en||x.cas}</b> <span class="loc">${x.location||'未填位置'}</span>
    <div class="meta">CAS: ${x.cas||'-'} | 英文: ${x.name_en||'-'} | 品牌: ${x.brand||'-'} | 规格: ${x.spec||'-'} | 状态: ${x.status} | 编号: ${x.short_code||x.epc_hex}</div></div>`).join('')||'<div class="card">未找到匹配试剂</div>';
}
</script></body></html>
"""


# =============================================================================
# 9. Unified JSON-RPC Dispatcher
# =============================================================================

HOST_MANAGER = LanHostManager()


def _pair_base_name(name: str) -> str:
    """Normalize a library name to its base name so reagent <-> reaction pairs match."""
    s = str(name or '').strip()
    # Strip trailing host/shared decorations like " @ HOST" or " (共享)"
    s = re.sub(r'\s*@\s*[^@]+$', '', s).strip()
    s = re.sub(r'\s*[\(（]共享[\)）]\s*$', '', s).strip()
    # Strip reagent/reaction kind suffixes
    s = re.sub(r'\s*[\(（](?:试剂|反應|反应|reagent|reaction)[\)）]\s*$', '', s, flags=re.IGNORECASE).strip()
    s = re.sub(r'(?:试剂库|試劑庫|反应库|反應庫|_reagents|_reactions|\s+reagents?|\s+reactions?)$', '', s, flags=re.IGNORECASE).strip()
    return s.casefold()


def _remote_web_headers(rw: Dict[str, Any]) -> Dict[str, str]:
    headers: Dict[str, str] = {}
    pw = str(rw.get('password') or '').strip()
    mid = str(rw.get('member_id') or '').strip()
    mname = str(rw.get('member_name') or '').strip()
    if pw:
        headers['X-MS-Web-Password'] = urllib.parse.quote(pw)
    if mid:
        headers['X-MS-Member-Id'] = urllib.parse.quote(mid)
    if mname:
        headers['X-MS-Member-Name'] = urllib.parse.quote(mname)
    return headers


_LAN_OPENER = urllib.request.build_opener(urllib.request.ProxyHandler({}))


def _remote_web_call(rw: Dict[str, Any], path: str, payload: Optional[Dict[str, Any]] = None, timeout: float = 8.0) -> Dict[str, Any]:
    base = str(rw.get('url') or '').strip().rstrip('/')
    if not base:
        raise ValueError('远程数据库地址为空')
    headers = _remote_web_headers(rw)
    data = None
    method = 'GET'
    if payload is not None:
        method = 'POST'
        headers['Content-Type'] = 'application/json; charset=utf-8'
        data = json.dumps(payload, ensure_ascii=False).encode('utf-8')
    req = urllib.request.Request(f'{base}{path}', data=data, method=method, headers=headers)
    try:
        with _LAN_OPENER.open(req, timeout=timeout) as resp:
            return json.loads(resp.read().decode('utf-8'))
    except urllib.error.HTTPError as e:
        raw = e.read().decode('utf-8', 'ignore')
        try:
            err_obj = json.loads(raw)
            msg = err_obj.get('error') or raw or f'HTTP {e.code}'
        except Exception:
            msg = raw or f'HTTP {e.code}'
        if e.code == 401:
            raise ValueError(f'远程主机拒绝访问（需要 4 位密码或主机同意）：{msg}')
        if e.code == 403:
            raise ValueError(f'远程主机权限不足：{msg}')
        raise ValueError(f'远程数据库请求失败 ({e.code})：{msg}')
    except Exception as e:
        raise ValueError(f'无法连接远程局域网数据库 ({base})：{e}')


def _probe_remote_web_online(url: str, timeout: float = 0.85) -> bool:
    base = str(url or '').strip().rstrip('/')
    if not base:
        return False
    try:
        req = urllib.request.Request(f'{base}/api/health')
        with _LAN_OPENER.open(req, timeout=timeout) as resp:
            if resp.status != 200:
                return False
            info = json.loads(resp.read().decode('utf-8'))
            return info.get('service') == 'MoleculeStudio-Database-Web'
    except Exception:
        return False


def _annotate_registry_online(reg: Dict[str, Any]) -> Dict[str, Any]:
    """Return a view of registry with live `online` flags for all libraries (fast parallel probe)."""
    libs = list(reg.get('libraries') or [])
    urls = sorted({
        str((l.get('remote_web') or {}).get('url') or '').strip().rstrip('/')
        for l in libs
        if l.get('mode') == 'remote_web' and (l.get('remote_web') or {}).get('url')
    })
    online_map: Dict[str, bool] = {}
    if urls:
        from concurrent.futures import ThreadPoolExecutor
        with ThreadPoolExecutor(max_workers=min(8, len(urls))) as pool:
            futs = {u: pool.submit(_probe_remote_web_online, u) for u in urls}
            for u, fut in futs.items():
                try:
                    online_map[u] = bool(fut.result())
                except Exception:
                    online_map[u] = False
    out_libs = []
    for l in libs:
        item = dict(l)
        if item.get('mode') == 'remote_web':
            u = str((item.get('remote_web') or {}).get('url') or '').strip().rstrip('/')
            item['online'] = bool(online_map.get(u, False))
        else:
            item['online'] = True
        out_libs.append(item)
    out = dict(reg)
    out['libraries'] = out_libs
    return out


def _join_web_host_libraries(
    reg: Dict[str, Any],
    cfg_path: Optional[Path],
    raw_url: str,
    password: str = '',
    member_id: str = '',
    member_name: str = '',
    remote_lib_id: str = '',
) -> Dict[str, Any]:
    """Join a LAN Web App host and persist its libraries (auto-pairing reagent <-> reaction)."""
    probe = _probe_share_url(raw_url)
    if probe.get('mode') != 'web_app':
        raise ValueError('该地址不是 MoleculeStudio 网页共享主机')
    base = probe['url'].rstrip('/')
    hostname = probe.get('hostname') or urllib.parse.urlparse(base).hostname or base
    pw = (password or probe.get('pw_hint') or '').strip()
    mid = _clean_member_id(member_id) or f'm_{secrets.token_hex(6)}'
    mname = (member_name or os.environ.get('USERNAME') or 'member').strip()
    rw_ctx = {'url': base, 'password': pw, 'member_id': mid, 'member_name': mname}

    remote_reg_res = _remote_web_call(rw_ctx, '/api/rpc', {'op': 'get_registry'}, timeout=5.0)
    remote_libs = list((remote_reg_res.get('registry') or {}).get('libraries') or [])
    # Only import the host's actual libraries (avoid re-chaining remote_web hops)
    remote_libs = [l for l in remote_libs if l.get('mode', 'local') == 'local']
    if not remote_libs:
        raise ValueError(f'远程主机 {hostname} 当前还没有可共享的数据库')

    selected: List[Dict[str, Any]] = []
    req_rid = (remote_lib_id or '').strip()
    if req_rid:
        primary = next((l for l in remote_libs if l.get('id') == req_rid), None)
        if not primary:
            raise ValueError(f'远程主机未找到数据库：{req_rid}')
        selected.append(primary)
        # Auto-pair opposite kind with the same base name (reagent <-> reaction)
        p_base = _pair_base_name(primary.get('name', ''))
        opp_kind = 'reaction' if primary.get('kind') == 'reagent' else 'reagent'
        paired = [
            l for l in remote_libs
            if l.get('kind') == opp_kind and _pair_base_name(l.get('name', '')) == p_base
        ]
        if not paired and len([l for l in remote_libs if l.get('kind') == opp_kind]) == 1:
            paired = [l for l in remote_libs if l.get('kind') == opp_kind]
        selected.extend(paired)
    else:
        selected = remote_libs

    joined_entries: List[Dict[str, Any]] = []
    existing_libs = reg.setdefault('libraries', [])
    for rl in selected:
        rid = str(rl.get('id') or '').strip()
        rkind = rl.get('kind') or 'reagent'
        rname = str(rl.get('name') or rid).strip()
        display_name = f'{rname} @ {hostname}'
        existing = next(
            (
                x for x in existing_libs
                if x.get('mode') == 'remote_web'
                and str((x.get('remote_web') or {}).get('url') or '').rstrip('/') == base
                and str((x.get('remote_web') or {}).get('remote_lib_id') or '') == rid
            ),
            None,
        )
        rw_meta = {
            'url': base,
            'remote_lib_id': rid,
            'hostname': hostname,
            'password': pw,
            'member_id': mid,
            'member_name': mname,
        }
        if existing is not None:
            existing['name'] = display_name
            existing['base_name'] = rname
            existing['kind'] = rkind
            existing['remote_web'] = rw_meta
            joined_entries.append(existing)
        else:
            local_id = 'RW_' + hashlib.sha1(f'{base}|{rid}'.encode('utf-8')).hexdigest()[:6].upper()
            while any(x.get('id') == local_id for x in existing_libs):
                local_id = 'RW_' + secrets.token_hex(3).upper()
            entry = {
                'id': local_id,
                'name': display_name,
                'base_name': rname,
                'kind': rkind,
                'mode': 'remote_web',
                'db_path': '',
                'remote_web': rw_meta,
            }
            existing_libs.append(entry)
            joined_entries.append(entry)

    # Activate the newly joined reagent & reaction libraries
    first_reag = next((e for e in joined_entries if e.get('kind') == 'reagent'), None)
    first_rxn = next((e for e in joined_entries if e.get('kind') == 'reaction'), None)
    if first_reag:
        reg['active_reagent_lib_id'] = first_reag['id']
    if first_rxn:
        reg['active_reaction_lib_id'] = first_rxn['id']
    save_registry(reg, cfg_path)
    return {
        'ok': True,
        'hostname': hostname,
        'url': base,
        'joined': joined_entries,
        'registry': _annotate_registry_online(reg),
    }


def _find_lib(reg: Dict[str, Any], lib_id: str) -> Dict[str, Any]:
    for lib in reg.get('libraries', []):
        if lib['id'] == lib_id:
            return lib
    raise ValueError(f'未找到数据库：{lib_id}')


def _handle_search_reagents_op(req: Dict[str, Any], db_path: Path, lib: Dict[str, Any]) -> Dict[str, Any]:
    """Read-only search_reagents handler extracted from handle_request."""
    schedule_auto_backfill(db_path)
    with closing(open_db(db_path, lib['id'])) as con:
        res = search_reagents(
            con,
            text=req.get('text', ''),
            location=req.get('location', ''),
            status=req.get('status', ''),
            brand=req.get('brand', ''),
            spec=req.get('spec', ''),
            purity=req.get('purity', ''),
            supplier=req.get('supplier', ''),
            category=req.get('category', ''),
            sort_by=req.get('sort_by', 'created_date_desc'),
            query_smiles=req.get('query_smiles', ''),
            query_cdxml=req.get('query_cdxml', ''),
            exact_match=bool(req.get('exact_match', False)),
            group_by_molecule=bool(req.get('group_by_molecule', False)),
            limit=int(req.get('limit', 500)),
        )
    return {'ok': True, **res}


def handle_request(req: Dict[str, Any], cfg_path: Optional[Path] = None, *, lan_client=False) -> Dict[str, Any]:
    op = req.get('op', '')
    reg = load_registry(cfg_path)

    if lan_client:
        catalog = _host_catalog(reg)
        if op in _OWNER_ONLY_OPS:
            raise ValueError('仅限库所有者')
        if op == 'get_registry':
            return {'ok': True, 'registry': catalog, 'hosts': {}, 'lan_ip': get_local_lan_ip()}
        if op in ('reaction_linked_reagents', 'reagent_linked_reactions', 'allocate_rfid_128_epc', 'lookup_cas'):
            key = {'reaction_linked_reagents': 'reagent_lib_id',
                   'reagent_linked_reactions': 'reaction_lib_id'}.get(op, 'lib_id')
            kind = 'reaction' if key == 'reaction_lib_id' else 'reagent'
            target = (req.get(key) or '').strip() or catalog['active_' + kind + '_lib_id']
            if not target:
                if key != 'lib_id':
                    return {'ok': True, 'items': []}
                raise ValueError('当前主机没有试剂库')
            req = {**req, key: target}
        for key in ('lib_id', 'reaction_lib_id', 'reagent_lib_id'):
            if key in req:
                _web_library(reg, req[key], False)
        if op == 'set_active_library':
            lib = _web_library(reg, req['lib_id'], False)
            catalog['active_' + lib['kind'] + '_lib_id'] = lib['id']
            return {'ok': True, 'registry': catalog}

    if op == 'ping':
        return {'ok': True, 'rdkit': HAS_RDKIT, 'cas_db': str(find_cas_db() or '')}

    if op == 'get_registry':
        if _prune_expired_trash(reg):
            save_registry(reg, cfg_path)
        return {'ok': True, 'registry': _annotate_registry_online(reg), 'hosts': HOST_MANAGER.status(), 'lan_ip': get_local_lan_ip()}

    if op == 'get_members':
        members = [m for m in _get_members_map(reg).values() if isinstance(m, dict) and not str(m.get('id', '')).startswith('ip_')]
        for m in members:
            m.setdefault('status', 'approved')
        members.sort(key=lambda m: (0 if m.get('status') == 'pending' else 1, str(m.get('last_seen') or '')), reverse=False)
        pending_count = sum(1 for m in members if m.get('status') == 'pending')
        wa = reg.get('web_access') or {}
        return {'ok': True, 'members': members, 'pending_count': pending_count, 'has_pin': bool(wa.get('lan_password_hash', '')), 'join_pin': str(wa.get('join_pin') or '')}

    if op == 'approve_member':
        mid = _clean_member_id(req.get('member_id') or '')
        if not mid:
            raise ValueError('缺少成员 ID')
        members = _get_members_map(reg)
        if mid not in members:
            raise ValueError('未找到该申请记录')
        members[mid]['status'] = 'approved'
        members[mid].setdefault('can_edit', False)
        members[mid].setdefault('can_export', True)
        save_registry(reg, cfg_path)
        out = [m for m in members.values() if isinstance(m, dict) and not str(m.get('id', '')).startswith('ip_')]
        pending_count = sum(1 for m in out if m.get('status') == 'pending')
        return {'ok': True, 'member': members[mid], 'members': out, 'pending_count': pending_count}

    if op == 'update_member_permission':
        mid = (req.get('member_id') or '').strip()
        if not mid:
            raise ValueError('缺少成员 ID')
        members = _get_members_map(reg)
        if mid not in members:
            raise ValueError('未找到该成员记录')
        if 'can_edit' in req:
            members[mid]['can_edit'] = bool(req['can_edit'])
        if 'can_export' in req:
            members[mid]['can_export'] = bool(req['can_export'])
        save_registry(reg, cfg_path)
        out = list(members.values())
        out.sort(key=lambda m: str(m.get('last_seen') or ''), reverse=True)
        return {'ok': True, 'member': members[mid], 'members': out}

    if op == 'remove_member':
        mid = (req.get('member_id') or '').strip()
        members = _get_members_map(reg)
        if mid in members:
            del members[mid]
            save_registry(reg, cfg_path)
        out = list(members.values())
        out.sort(key=lambda m: str(m.get('last_seen') or ''), reverse=True)
        return {'ok': True, 'members': out}

    if op == 'probe_share_url':
        return _probe_share_url(req.get('url', ''))

    if op == 'trash_library':
        lib_id = (req.get('lib_id') or '').strip()
        lang = (req.get('lang') or 'zh').strip().lower()
        confirm_text = (req.get('confirm_text') or '').strip()
        expected = _CONFIRM_DELETE_PHRASES.get(lang) or _CONFIRM_DELETE_PHRASES.get(lang.split('-')[0]) or '确认删除'
        if confirm_text != expected:
            raise ValueError(f'请输入「{expected}」以确认删除该数据库')
        target = next((x for x in reg['libraries'] if x['id'] == lib_id), None)
        if not target:
            raise ValueError('未找到要删除的数据库')
        HOST_MANAGER.stop(lib_id)
        reg['libraries'] = [x for x in reg['libraries'] if x['id'] != lib_id]
        if reg.get('active_reagent_lib_id') == lib_id:
            reg['active_reagent_lib_id'] = next((x['id'] for x in reg['libraries'] if x['kind'] == 'reagent'), '')
        if reg.get('active_reaction_lib_id') == lib_id:
            reg['active_reaction_lib_id'] = next((x['id'] for x in reg['libraries'] if x['kind'] == 'reaction'), '')
        now_dt = datetime.now()
        trashed = reg.setdefault('trashed_libraries', [])
        trashed_entry = dict(target)
        trashed_entry['deleted_at'] = now_dt.strftime('%Y-%m-%d %H:%M:%S')
        trashed_entry['expires_at'] = (now_dt + timedelta(days=30)).strftime('%Y-%m-%d %H:%M:%S')
        trashed_entry['deleted_by'] = (req.get('actor') or os.environ.get('USERNAME') or 'local')
        trashed.insert(0, trashed_entry)
        save_registry(reg, cfg_path)
        return {'ok': True, 'trashed': trashed_entry, 'registry': reg}

    if op == 'restore_library':
        lib_id = (req.get('lib_id') or '').strip()
        trashed = reg.get('trashed_libraries') or []
        target = next((x for x in trashed if x['id'] == lib_id), None)
        if not target:
            raise ValueError('回收站中未找到该数据库')
        reg['trashed_libraries'] = [x for x in trashed if x['id'] != lib_id]
        restored = {k: v for k, v in target.items() if k not in ('deleted_at', 'expires_at', 'deleted_by')}
        if not any(x['id'] == restored['id'] for x in reg['libraries']):
            reg['libraries'].append(restored)
        if restored.get('kind') == 'reagent' and not reg.get('active_reagent_lib_id'):
            reg['active_reagent_lib_id'] = restored['id']
        elif restored.get('kind') == 'reaction' and not reg.get('active_reaction_lib_id'):
            reg['active_reaction_lib_id'] = restored['id']
        save_registry(reg, cfg_path)
        return {'ok': True, 'library': restored, 'registry': reg}

    if op == 'get_web_settings':
        wa = reg.get('web_access') or {}
        return {
            'ok': True,
            'web_access': {
                'lan_enabled': bool(wa.get('lan_enabled', True)),
                'lan_readonly': bool(wa.get('lan_readonly', False)),
                'has_password': bool(wa.get('lan_password_hash', '')),
                'join_pin': str(wa.get('join_pin') or ''),
                'port': int(wa.get('port', 18680)),
            },
            'lan_ip': get_local_lan_ip(),
        }

    if op == 'set_web_settings':
        wa = reg.get('web_access') or {}
        if 'lan_enabled' in req:
            wa['lan_enabled'] = bool(req['lan_enabled'])
        if 'lan_readonly' in req:
            wa['lan_readonly'] = bool(req['lan_readonly'])
        if 'lan_password' in req:
            pw = (req.get('lan_password') or '').strip()
            if pw:
                pw = _validate_pin4(pw)
                wa['lan_password_hash'] = hash_password(pw)
                wa['join_pin'] = pw
            else:
                wa['lan_password_hash'] = ''
                wa['join_pin'] = ''
        if 'port' in req:
            wa['port'] = int(req.get('port') or 18680)
        reg['web_access'] = wa
        save_registry(reg, cfg_path)
        return {
            'ok': True,
            'web_access': {
                'lan_enabled': bool(wa.get('lan_enabled', True)),
                'lan_readonly': bool(wa.get('lan_readonly', False)),
                'has_password': bool(wa.get('lan_password_hash', '')),
                'join_pin': str(wa.get('join_pin') or ''),
                'port': int(wa.get('port', 18680)),
            },
        }

    if op == 'get_ui_settings':
        return {
            'ok': True,
            'ui_settings': reg.get('ui_settings') or {},
            'rfid_codebooks': _ensure_rfid_codebooks(reg),
        }

    if op == 'get_rfid_codebooks':
        return {'ok': True, 'rfid_codebooks': _ensure_rfid_codebooks(reg)}

    if op == 'set_rfid_codebooks':
        incoming = req.get('rfid_codebooks')
        if not isinstance(incoming, dict):
            raise ValueError('rfid_codebooks 必须是对象')
        cb = _ensure_rfid_codebooks(reg)
        for bucket_key, next_key, max_val in (
            ('brands', 'next_brand_code', 4095),
            ('locations', 'next_location_code', 65535),
        ):
            if isinstance(incoming.get(bucket_key), dict):
                cleaned: Dict[str, int] = {}
                for k, v in incoming[bucket_key].items():
                    name = str(k or '').strip()
                    if not name:
                        continue
                    try:
                        code = int(v)
                    except Exception:
                        continue
                    if 1 <= code <= max_val:
                        cleaned[name] = code
                cb[bucket_key] = cleaned
                cb[next_key] = min(max_val, max([0] + list(cleaned.values())) + 1)
        reg['rfid_codebooks'] = cb
        save_registry(reg, cfg_path)
        return {'ok': True, 'rfid_codebooks': cb}

    if op == 'allocate_rfid_128_epc':
        lib_id = (req.get('lib_id') or reg.get('active_reagent_lib_id') or '').strip()
        con_ctx = None
        if lib_id:
            try:
                lib_obj = _find_lib(reg, lib_id)
                con_ctx = open_db(Path(lib_obj['db_path']), lib_obj['id'])
            except Exception:
                con_ctx = None
        try:
            res = allocate_rfid_128_epc(
                reg, cfg_path, con_ctx,
                cas=req.get('cas', ''),
                brand=req.get('brand', ''),
                location=req.get('location', ''),
                spec=req.get('spec', ''),
            )
            return {'ok': True, **res}
        finally:
            if con_ctx is not None:
                con_ctx.close()

    if op == 'set_ui_settings':
        cur = reg.get('ui_settings') or {}
        if isinstance(req.get('ui_settings'), dict):
            cur.update(req['ui_settings'])
        reg['ui_settings'] = cur
        save_registry(reg, cfg_path)
        return {'ok': True, 'ui_settings': cur}

    if op == 'lookup_cas':
        cas = (req.get('cas') or '').strip()
        lib_id = (req.get('lib_id') or reg.get('active_reagent_lib_id') or '').strip()
        db_p = None
        if lib_id:
            try:
                lib_obj = _find_lib(reg, lib_id)
                if lib_obj.get('mode') != 'remote_web' and lib_obj.get('db_path'):
                    db_p = Path(lib_obj['db_path'])
            except Exception:
                db_p = None
        info = lookup_cas_names_and_structure(cas, db_path=db_p)
        return {'ok': True, **info}

    if op == 'get_autostart':
        return {'ok': True, 'enabled': _get_windows_autostart(), 'supported': (os.name == 'nt')}

    if op == 'set_autostart':
        enabled = bool(req.get('enabled', False))
        _set_windows_autostart(enabled)
        return {'ok': True, 'enabled': _get_windows_autostart()}

    if op == 'set_nmr_library_dir':
        nmr_dir = Path(req['nmr_library_dir']).resolve()
        nmr_dir.mkdir(parents=True, exist_ok=True)
        reg['nmr_library_dir'] = str(nmr_dir)
        save_registry(reg, cfg_path)
        return {'ok': True, 'nmr_library_dir': str(nmr_dir), 'registry': reg}

    if op == 'set_attachments_dir':
        att_dir = Path(req['attachments_dir']).resolve()
        att_dir.mkdir(parents=True, exist_ok=True)
        reg['attachments_dir'] = str(att_dir)
        save_registry(reg, cfg_path)
        return {'ok': True, 'attachments_dir': str(att_dir), 'registry': reg}

    if op == 'set_storage_dir':
        storage_dir = Path(req['storage_dir']).resolve()
        join_pin = (req.get('join_pin') or '').strip()
        db_name = (req.get('db_name') or '').strip()
        if join_pin:
            pin = _validate_pin4(join_pin)
            wa = reg.setdefault('web_access', {})
            wa['lan_password_hash'] = hash_password(pin)
            wa['join_pin'] = pin
        storage_dir.mkdir(parents=True, exist_ok=True)
        reg['default_storage_dir'] = str(storage_dir)
        # Auto-create default reagent & reaction library if none exist yet
        if not reg['libraries']:
            base_name = re.sub(r'数据库$', '', db_name).strip()
            if not base_name:
                reag_name = '个人试剂库'
                rxn_name = '个人反应库'
                reag_fname = 'personal_reagents.msdb'
                rxn_fname = 'personal_reactions.msdb'
            else:
                if base_name.endswith('库'):
                    reag_name = f'{base_name}（试剂）'
                    rxn_name = f'{base_name}（反应）'
                else:
                    reag_name = f'{base_name}试剂库'
                    rxn_name = f'{base_name}反应库'
                safe_base = re.sub(r'[\\/:*?"<>|\s]+', '_', base_name).strip('_') or 'local'
                reag_fname = f'{safe_base}_reagents.msdb'
                rxn_fname = f'{safe_base}_reactions.msdb'

            used_ids = {
                (x.get('id') or '').upper()
                for x in (reg.get('libraries') or []) + (reg.get('trashed_libraries') or [])
            }
            reag_id = '0501' if '0501' not in used_ids else secrets.token_hex(2).upper()[:4]
            used_ids.add(reag_id)
            rxn_id = '0601' if '0601' not in used_ids else secrets.token_hex(2).upper()[:4]

            reag_path = storage_dir / reag_fname
            with closing(open_db(reag_path, reag_id)):
                pass
            reg['libraries'].append({
                'id': reag_id,
                'name': reag_name,
                'kind': 'reagent',
                'mode': 'local',
                'db_path': str(reag_path),
            })
            reg['active_reagent_lib_id'] = reag_id

            rxn_path = storage_dir / rxn_fname
            with closing(open_db(rxn_path, rxn_id)):
                pass
            reg['libraries'].append({
                'id': rxn_id,
                'name': rxn_name,
                'kind': 'reaction',
                'mode': 'local',
                'db_path': str(rxn_path),
            })
            reg['active_reaction_lib_id'] = rxn_id
        save_registry(reg, cfg_path)
        return {'ok': True, 'registry': reg}

    if op == 'create_library':
        name = (req.get('name') or '').strip()
        if not name:
            raise ValueError('库名不能为空')
        kind = req.get('kind', 'reagent')
        storage_dir = Path(req.get('storage_dir') or reg.get('default_storage_dir') or (default_config_path().parent / 'Libraries'))
        storage_dir.mkdir(parents=True, exist_ok=True)
        if not reg.get('default_storage_dir'):
            reg['default_storage_dir'] = str(storage_dir)
        lib_id = (req.get('lab_code') or secrets.token_hex(2)).upper()[:4]
        if kind not in ('reagent', 'reaction'):
            raise ValueError('请选择试剂库或反应库')
        used = {entry['id'] for entry in reg['libraries']}
        while lib_id in used:
            if req.get('lab_code'):
                raise ValueError('库编号已存在')
            lib_id = secrets.token_hex(2).upper()
        safe_name = re.sub(r'[\\/:*?"<>|\s]+', '_', name)
        db_path = storage_dir / f'{safe_name}_{lib_id}.msdb'
        with closing(open_db(db_path, lib_id)):
            pass
        entry = {'id': lib_id, 'name': name, 'kind': kind, 'mode': 'local', 'db_path': str(db_path)}
        reg['libraries'].append(entry)
        if kind == 'reagent':
            reg['active_reagent_lib_id'] = lib_id
        else:
            reg['active_reaction_lib_id'] = lib_id
        save_registry(reg, cfg_path)
        return {'ok': True, 'library': entry, 'registry': reg}

    if op == 'remove_library':
        lib_id = req['lib_id']
        HOST_MANAGER.stop(lib_id)
        reg['libraries'] = [x for x in reg['libraries'] if x['id'] != lib_id]
        if reg.get('active_reagent_lib_id') == lib_id:
            reg['active_reagent_lib_id'] = next((x['id'] for x in reg['libraries'] if x['kind'] == 'reagent'), '')
        if reg.get('active_reaction_lib_id') == lib_id:
            reg['active_reaction_lib_id'] = next((x['id'] for x in reg['libraries'] if x['kind'] == 'reaction'), '')
        save_registry(reg, cfg_path)
        return {'ok': True, 'registry': reg}

    if op == 'set_active_library':
        lib = _find_lib(reg, req['lib_id'])
        if lib['kind'] == 'reagent':
            reg['active_reagent_lib_id'] = lib['id']
        else:
            reg['active_reaction_lib_id'] = lib['id']
        save_registry(reg, cfg_path)
        return {'ok': True, 'registry': reg}

    if op == 'discover_lan':
        return {
            'ok': True,
            'hosts': discover_lan_hosts(
                timeout=float(req.get('timeout', 0.7)),
                scan_subnet=bool(req.get('scan_subnet', True)),
                default_web_port=int(req.get('port', 18680)),
                exclude_self=bool(req.get('exclude_self', True)),
            ),
            'local_ip': get_local_lan_ip(),
        }

    if op == 'start_share_host':
        lib = _find_lib(reg, req['lib_id'])
        res = HOST_MANAGER.start(
            lib['id'],
            Path(lib['db_path']),
            req['group_name'].strip(),
            req['edit_password'],
            req.get('readonly_password', ''),
            int(req.get('port', 18600)),
        )
        lib['share_host'] = {'group_name': res['group_name'], 'port': res['port'], 'url': res['url']}
        save_registry(reg, cfg_path)
        return {'ok': True, 'host': res, 'hosts': HOST_MANAGER.status()}

    if op == 'stop_share_host':
        res = HOST_MANAGER.stop(req['lib_id'])
        return {'ok': True, **res, 'hosts': HOST_MANAGER.status()}

    if op == 'join_web_host':
        return _join_web_host_libraries(
            reg,
            cfg_path,
            raw_url=req.get('url', ''),
            password=req.get('password', ''),
            member_id=req.get('member_id', ''),
            member_name=req.get('member_name', ''),
            remote_lib_id=req.get('remote_lib_id', ''),
        )

    if op == 'join_shared_library':
        url = req['url'].strip().rstrip('/')
        if not url.startswith('http://') and not url.startswith('https://'):
            url = 'http://' + url
        group_name = req['group_name'].strip()
        password = req['password']
        kind = req.get('kind', 'reagent')
        member_name = (req.get('member_name') or os.environ.get('USERNAME') or 'member').strip()
        storage_dir = Path(reg.get('default_storage_dir') or (default_config_path().parent / 'Libraries'))
        storage_dir.mkdir(parents=True, exist_ok=True)
        lib_id = secrets.token_hex(2).upper()
        safe_g = re.sub(r'[\\/:*?"<>|\s]+', '_', group_name)
        cache_path = storage_dir / f'shared_{safe_g}_{lib_id}.msdb'
        entry = {
            'id': lib_id,
            'name': f'{group_name} (共享)',
            'kind': kind,
            'mode': 'remote',
            'db_path': str(cache_path),
            'remote': {
                'url': url,
                'group_name': group_name,
                'password': password,
                'member_name': member_name,
                'last_rev': 0,
                'can_edit': False,
            },
        }
        sync_res = sync_from_remote(entry)
        reg['libraries'].append(entry)
        if kind == 'reagent':
            reg['active_reagent_lib_id'] = lib_id
        else:
            reg['active_reaction_lib_id'] = lib_id
        paired_entry = None
        if req.get('auto_pair', True):
            # Auto-join same-base-name opposite-kind shared library on LAN if online
            opp_kind = 'reaction' if kind == 'reagent' else 'reagent'
            base_key = _pair_base_name(group_name)
            host_ip = urllib.parse.urlparse(url).hostname or ''
            try:
                lan_hosts = discover_lan_hosts(timeout=0.35, scan_subnet=False, exclude_self=False)
                for h in lan_hosts:
                    if h.get('mode') == 'web_app':
                        continue
                    h_url = str(h.get('url') or '').rstrip('/')
                    h_group = str(h.get('group_name') or '').strip()
                    h_kind = h.get('kind') or 'reagent'
                    if not h_url or h_url == url or h_kind != opp_kind:
                        continue
                    if host_ip and (urllib.parse.urlparse(h_url).hostname or '') != host_ip:
                        continue
                    if _pair_base_name(h_group) != base_key:
                        continue
                    p_id = secrets.token_hex(2).upper()
                    p_safe = re.sub(r'[\\/:*?"<>|\s]+', '_', h_group)
                    p_entry = {
                        'id': p_id,
                        'name': f'{h_group} (共享)',
                        'kind': opp_kind,
                        'mode': 'remote',
                        'db_path': str(storage_dir / f'shared_{p_safe}_{p_id}.msdb'),
                        'remote': {
                            'url': h_url,
                            'group_name': h_group,
                            'password': password,
                            'member_name': member_name,
                            'last_rev': 0,
                            'can_edit': False,
                        },
                    }
                    try:
                        sync_from_remote(p_entry)
                        reg['libraries'].append(p_entry)
                        if opp_kind == 'reagent':
                            reg['active_reagent_lib_id'] = p_id
                        else:
                            reg['active_reaction_lib_id'] = p_id
                        paired_entry = p_entry
                        break
                    except Exception:
                        pass
            except Exception:
                pass
        save_registry(reg, cfg_path)
        return {'ok': True, 'library': entry, 'paired_library': paired_entry, 'sync': sync_res, 'registry': _annotate_registry_online(reg)}

    if op == 'sync_library':
        lib = _find_lib(reg, req['lib_id'])
        if lib.get('mode') != 'remote':
            return {'ok': True, 'skipped': True, 'message': '本地库无需远程同步'}
        sync_res = sync_from_remote(lib)
        save_registry(reg, cfg_path)
        return {'ok': True, 'sync': sync_res, 'library': lib}

    if op == 'export_template':
        res = export_template(req.get('template', 'xmol'), Path(req['out_path']))
        return {'ok': True, **res}

    if op == 'render_png':
        b64 = render_smiles_png_b64(req.get('smiles', ''), int(req.get('width', 240)), int(req.get('height', 160)))
        return {'ok': True, 'png_b64': b64}

    if op == 'smiles_to_cdxml':
        return {'ok': True, 'cdxml': smiles_to_cdxml(req.get('smiles', ''))}

    if op == 'rxn_smiles_to_cdxml':
        return {
            'ok': True,
            'cdxml': rxn_smiles_to_cdxml(
                req.get('rxn_smiles', ''),
                req.get('conditions_text', ''),
                req.get('yield_pct'),
            ),
        }

    if op == 'parse_reaction_cdxml':
        return {'ok': True, 'parsed': parse_reaction_cdxml(req.get('cdxml', ''))}

    if op == 'parse_reagent_cdxml':
        return {'ok': True, 'parsed': parse_reagent_cdxml(req.get('cdxml', ''))}

    if op == 'reagent_linked_reactions':
        rxn_lib_id = (req.get('reaction_lib_id') or reg.get('active_reaction_lib_id') or '').strip()
        if not rxn_lib_id:
            return {'ok': True, 'items': []}
        try:
            rxn_lib = _find_lib(reg, rxn_lib_id)
        except Exception:
            return {'ok': True, 'items': []}
        if rxn_lib.get('mode') == 'remote_web':
            rw = rxn_lib['remote_web']
            return _remote_web_call(rw, '/api/rpc', {**req, 'reaction_lib_id': rw['remote_lib_id']})
        with closing(open_db(Path(rxn_lib['db_path']), rxn_lib['id'])) as rcon:
            items = find_linked_reactions_for_reagent(rcon, req.get('smiles', ''), req.get('inchikey', ''))
        return {'ok': True, 'items': items}

    if op == 'reaction_linked_reagents':
        reag_lib_id = (req.get('reagent_lib_id') or reg.get('active_reagent_lib_id') or '').strip()
        if not reag_lib_id:
            return {'ok': True, 'items': []}
        try:
            reag_lib = _find_lib(reg, reag_lib_id)
        except Exception:
            return {'ok': True, 'items': []}
        if reag_lib.get('mode') == 'remote_web':
            rw = reag_lib['remote_web']
            return _remote_web_call(rw, '/api/rpc', {**req, 'reagent_lib_id': rw['remote_lib_id']})
        with closing(open_db(Path(reag_lib['db_path']), reag_lib['id'])) as rcon:
            items = find_linked_reagents_for_reaction(rcon, req.get('rxn_smiles', ''))
        return {'ok': True, 'items': items}

    if op == 'inspect_attachment':
        return {'ok': True, 'info': inspect_attachment(Path(req['path']))}

    # --- Operations requiring a specific library ---
    lib = _find_lib(reg, req['lib_id'])
    if lib.get('mode') == 'remote_web':
        rw = lib.get('remote_web') or {}
        forwarded = dict(req)
        forwarded['lib_id'] = rw.get('remote_lib_id', '')
        if not forwarded.get('actor'):
            forwarded['actor'] = rw.get('member_name') or os.environ.get('USERNAME') or 'local'
        if op in ('add_reaction_attachment', 'add_reagent_attachment'):
            raise ValueError('请在共享库附件区选择文件或文件夹上传，不能绑定客户端路径')
        return _remote_web_call(rw, '/api/rpc', forwarded, timeout=15.0)
    db_path = Path(lib['db_path'])
    actor = (req.get('actor') or (lib.get('remote') or {}).get('member_name') or os.environ.get('USERNAME') or 'local')

    if op == 'search_reagents':
        return _handle_search_reagents_op(req, db_path, lib)

    if op == 'upsert_reagent':
        data = dict(req['data'] or {})
        if lib.get('mode') == 'remote':
            push_remote_post(lib, '/api/reagents/upsert', data)
            sync_from_remote(lib)
            save_registry(reg, cfg_path)
            return {'ok': True, 'synced': True}
        with closing(open_db(db_path, lib['id'])) as con:
            # Auto-register brand/location codebook IDs and generate 128-bit structured EPC when creating a new bottle
            if not normalize_epc(data.get('epc_hex', '')) and not data.get('uuid'):
                alloc = allocate_rfid_128_epc(
                    reg, cfg_path, con,
                    cas=data.get('cas', ''),
                    brand=data.get('brand', ''),
                    location=data.get('location', ''),
                    spec=data.get('spec', ''),
                )
                data['epc_hex'] = alloc['epc_hex']
                data['short_code'] = alloc['short_code']
            else:
                # Sync locally-generated MS128 brand/location codes back into server codebook if present
                parsed_in = parse_ms128_epc(data.get('epc_hex', ''))
                cb = _ensure_rfid_codebooks(reg)
                changed_cb = False
                b_name = (data.get('brand') or '').strip()
                l_name = (data.get('location') or '').strip()
                if parsed_in:
                    if b_name and parsed_in['brand_code'] > 0 and b_name not in cb['brands']:
                        cb['brands'][b_name] = int(parsed_in['brand_code'])
                        cb['next_brand_code'] = max(int(cb.get('next_brand_code', 1)), int(parsed_in['brand_code']) + 1)
                        changed_cb = True
                    if l_name and parsed_in['location_code'] > 0 and l_name not in cb['locations']:
                        cb['locations'][l_name] = int(parsed_in['location_code'])
                        cb['next_location_code'] = max(int(cb.get('next_location_code', 1)), int(parsed_in['location_code']) + 1)
                        changed_cb = True
                _, c1 = _get_or_alloc_codebook(reg, 'brand', b_name)
                _, c2 = _get_or_alloc_codebook(reg, 'location', l_name)
                if changed_cb or c1 or c2:
                    save_registry(reg, cfg_path)
            rec = upsert_reagent(con, data, actor=actor)
        return {'ok': True, 'item': rec, 'rfid_codebooks': _ensure_rfid_codebooks(reg)}

    if op == 'delete_reagent':
        if lib.get('mode') == 'remote':
            push_remote_post(lib, '/api/reagents/delete', {'uuid': req['uuid']})
            sync_from_remote(lib)
            save_registry(reg, cfg_path)
            return {'ok': True, 'synced': True}
        with closing(open_db(db_path, lib['id'])) as con:
            res = soft_delete_reagent(con, req['uuid'], actor=actor)
        return {'ok': True, **res}

    if op == 'import_reagents':
        with closing(open_db(db_path, lib['id'])) as con:
            res = import_reagents_file(con, Path(req['file_path']), actor=actor, dedupe=bool(req.get('dedupe', True)))
        return {'ok': True, **res}

    if op == 'export_reagents':
        with closing(open_db(db_path, lib['id'])) as con:
            res = export_reagents_xlsx(con, Path(req['out_path']), status_filter=req.get('status', ''))
        return {'ok': True, **res}

    if op == 'uhf_audit':
        with closing(open_db(db_path, lib['id'])) as con:
            res = uhf_audit(con, req.get('epcs', []), req.get('target_location', ''))
        return {'ok': True, **res}

    if op == 'uhf_fix_locations':
        uuids = req.get('uuids', [])
        new_loc = (req.get('location') or '').strip()
        with closing(open_db(db_path, lib['id'])) as con:
            for u in uuids:
                row = con.execute('SELECT * FROM reagents WHERE uuid=?', (u,)).fetchone()
                if row:
                    d = _row_to_reagent_dict(row)
                    d['location'] = new_loc
                    upsert_reagent(con, d, actor=actor)
        return {'ok': True, 'updated': len(uuids)}

    if op == 'search_reactions':
        with closing(open_db(db_path, lib['id'])) as con:
            res = search_reactions(
                con,
                text=req.get('text', ''),
                project_tag=req.get('project_tag', ''),
                role=req.get('role', 'any'),
                query_smiles=req.get('query_smiles', ''),
                query_cdxml=req.get('query_cdxml', ''),
                min_yield=req.get('min_yield'),
                max_yield=req.get('max_yield'),
                sort_by=req.get('sort_by', 'created_date_desc'),
                limit=int(req.get('limit', 300)),
            )
        return {'ok': True, **res}

    if op == 'upsert_reaction':
        if lib.get('mode') == 'remote':
            push_remote_post(lib, '/api/reactions/upsert', req['data'])
            sync_from_remote(lib)
            save_registry(reg, cfg_path)
            return {'ok': True, 'synced': True}
        with closing(open_db(db_path, lib['id'])) as con:
            rec = upsert_reaction(con, req['data'], actor=actor)
        return {'ok': True, 'item': rec}

    if op == 'delete_reaction':
        with closing(open_db(db_path, lib['id'])) as con:
            rev = _next_counter(con, 'next_rev')
            con.execute('UPDATE reactions SET deleted=1, rev=?, updated_at=?, updated_by=? WHERE uuid=?', (rev, now_iso(), actor, req['uuid']))
            con.commit()
        return {'ok': True, 'deleted': True}

    if op == 'add_reaction_attachment':
        nmr_dir = (req.get('nmr_library_dir') or reg.get('nmr_library_dir') or '').strip()
        att_dir = (req.get('attachments_dir') or reg.get('attachments_dir') or '').strip()
        with closing(open_db(db_path, lib['id'])) as con:
            att = add_reaction_attachment(
                con, db_path, int(req['reaction_id']), Path(req['path']),
                bool(req.get('copy', True)), nmr_library_dir=nmr_dir or None,
                attachments_dir=att_dir or None,
            )
        return {'ok': True, 'attachment': att}

    if op == 'add_reagent_attachment':
        nmr_dir = (req.get('nmr_library_dir') or reg.get('nmr_library_dir') or '').strip()
        att_dir = (req.get('attachments_dir') or reg.get('attachments_dir') or '').strip()
        with closing(open_db(db_path, lib['id'])) as con:
            att = add_reagent_attachment(
                con, db_path, int(req['reagent_id']), Path(req['path']),
                bool(req.get('copy', True)), nmr_library_dir=nmr_dir or None,
                attachments_dir=att_dir or None,
            )
        return {'ok': True, 'attachment': att}

    if op == 'export_reactions_table':
        with closing(open_db(db_path, lib['id'])) as con:
            res = export_reactions_table_xlsx(con, Path(req['out_path']), project_tag=req.get('project_tag', ''))
        return {'ok': True, **res}

    raise ValueError(f'未知数据库操作：{op}')


# =============================================================================
# 10. Unified Web App Server (Desktop Browser + Mobile / LAN Browser)
# =============================================================================

_WRITE_OPS = {
    'set_nmr_library_dir', 'set_attachments_dir', 'set_storage_dir', 'create_library', 'remove_library',
    'trash_library', 'restore_library', 'approve_member', 'update_member_permission', 'remove_member',
    'set_active_library', 'start_share_host', 'stop_share_host', 'join_shared_library', 'join_web_host',
    'set_web_settings', 'set_ui_settings', 'set_autostart', 'upsert_reagent', 'delete_reagent', 'import_reagents',
    'allocate_rfid_128_epc', 'set_rfid_codebooks',
    'uhf_fix_locations', 'upsert_reaction', 'delete_reaction',
    'add_reaction_attachment', 'add_reagent_attachment',
}

# Owner/local-only operations (LAN members can never delete/restore whole DBs or edit ACLs)
_OWNER_ONLY_OPS = {
    'trash_library', 'restore_library', 'remove_library',
    'get_members', 'approve_member', 'update_member_permission', 'remove_member',
    'get_web_settings', 'set_web_settings', 'set_autostart', 'set_nmr_library_dir', 'set_attachments_dir', 'set_storage_dir',
    'join_web_host', 'join_shared_library', 'start_share_host', 'stop_share_host', 'sync_library',
    'discover_lan', 'create_library', 'add_reaction_attachment', 'add_reagent_attachment',
}


def _fast_local_en_name(mol) -> str:
    """Fast 100% offline English name from RDKit Mol: local_reference_name (~0.5ms) -> nispo (~5ms)."""
    if mol is None:
        return ''
    if chem_open is not None and hasattr(chem_open, 'local_reference_name'):
        try:
            ref = chem_open.local_reference_name(mol)
            if ref:
                return str(ref).strip()
        except Exception:
            pass
    try:
        from nispo import mol_to_iupac
        en = mol_to_iupac(mol)
        if en:
            return str(en).strip()
    except Exception:
        pass
    return ''


def _local_names_for_cas_or_smiles(cas: str, smiles: str = '') -> Tuple[str, str]:
    """Return (name_en, name_zh) 100% locally with zero network calls."""
    cas = (cas or '').strip()
    if cas and iupac_zh is not None:
        ex_zh, ex_en = iupac_zh.lookup_exact_cas(cas)
        if ex_zh or ex_en:
            return ex_en, ex_zh
    mol = None
    if HAS_RDKIT:
        if smiles:
            try:
                mol = Chem.MolFromSmiles(smiles)
            except Exception:
                mol = None
        if mol is None and cas:
            inchi = lookup_inchi_by_cas(cas)
            if inchi:
                try:
                    mol = Chem.MolFromInchi(inchi)
                except Exception:
                    mol = None
    en = _fast_local_en_name(mol) if mol is not None else ''
    # Strict mode: do NOT fabricate Chinese via heuristic morpheme translation if not in verified CAS dict
    return en, ''


_CAS_ONLINE_CACHE: Dict[str, Dict[str, Any]] = {}


def _online_lookup_cas_pubchem(cas: str, timeout: float = 2.5) -> Dict[str, Any]:
    """CAS-first online lookup via PubChem PUG-REST (cached in memory, fast timeout, offline-safe)."""
    c = (cas or '').strip()
    if not c or not re.fullmatch(r'\d{2,7}-\d{2}-\d', c):
        return {}
    if c in _CAS_ONLINE_CACHE:
        return dict(_CAS_ONLINE_CACHE[c])
    url = (
        'https://pubchem.ncbi.nlm.nih.gov/rest/pug/compound/name/'
        + urllib.parse.quote(c)
        + '/property/Title,MolecularFormula,ConnectivitySMILES/JSON'
    )
    try:
        req = urllib.request.Request(url, headers={'User-Agent': 'MoleculeStudio/1.0'})
        with urllib.request.urlopen(req, timeout=timeout) as resp:
            payload = json.loads(resp.read().decode('utf-8'))
        props = (payload.get('PropertyTable') or {}).get('Properties') or []
        if props:
            p0 = props[0]
            res = {
                'name_en': str(p0.get('Title') or '').strip(),
                'smiles': str(p0.get('ConnectivitySMILES') or p0.get('CanonicalSMILES') or '').strip(),
                'formula': str(p0.get('MolecularFormula') or '').strip(),
            }
            if len(_CAS_ONLINE_CACHE) > 2000:
                _CAS_ONLINE_CACHE.clear()
            _CAS_ONLINE_CACHE[c] = res
            return dict(res)
    except Exception:
        pass
    return {}


def lookup_cas_names_and_structure(cas: str, db_path: Optional[Path] = None) -> Dict[str, Any]:
    """CAS-first lookup: 1) local DB history -> 2) exact CAS dict -> 3) PubChem online by CAS -> 4) offline 1.14M CAS SQLite + NISPO fallback."""
    cas = (cas or '').strip()
    name_zh = ''
    name_en = ''
    source = 'local_offline'

    # 1. Check existing reagent library first (instant & matches lab naming habits)
    db_smiles = ''
    if cas and db_path and db_path.is_file():
        try:
            with closing(open_db(db_path)) as con:
                row = con.execute(
                    "SELECT name_zh, name_en, smiles FROM reagents WHERE deleted=0 AND cas=? AND (name_zh!='' OR name_en!='' OR smiles!='') ORDER BY (CASE WHEN TRIM(smiles)!='' THEN 0 ELSE 1 END), id DESC LIMIT 1",
                    (cas,),
                ).fetchone()
                if row:
                    name_zh = (row['name_zh'] or '').strip()
                    name_en = (row['name_en'] or '').strip()
                    db_smiles = (row['smiles'] or '').strip()
                    source = 'local_db'
        except Exception:
            pass

    # 2. Exact curated CAS dictionary (instant 0.01ms, accurate for common organics & inorganics)
    if cas and (not name_zh or not name_en) and iupac_zh is not None:
        ex_zh, ex_en = iupac_zh.lookup_exact_cas(cas)
        if not name_zh and ex_zh:
            name_zh = ex_zh
            source = 'exact_cas'
        if not name_en and ex_en:
            name_en = ex_en
            if source == 'local_offline':
                source = 'exact_cas'

    # 3. CAS-first online standard name lookup (PubChem by exact CAS, before falling back to NISPO)
    online_smiles = ''
    if cas and (not name_en or not db_smiles):
        if not name_en:
            pub = _online_lookup_cas_pubchem(cas)
            if pub.get('name_en'):
                name_en = pub['name_en']
                source = 'pubchem_cas'
            if pub.get('smiles'):
                online_smiles = pub['smiles']

    # 4. Offline 1.14M CAS -> InChI -> RDKit SMILES/formula/MW (fallback: local DB / PubChem SMILES / OPSIN)
    feat = enrich_molecule(cas=cas, smiles=(db_smiles or online_smiles), name_en=name_en)
    smiles = feat.get('smiles', '') or online_smiles

    # 5. Only fall back to local NISPO for English name; never fabricate garbled Chinese when CAS is absent from verified dict
    if cas and not name_en:
        loc_en, loc_zh = _local_names_for_cas_or_smiles(cas, smiles)
        if not name_en and loc_en:
            name_en = loc_en
        if not name_zh and loc_zh:
            name_zh = loc_zh

    return {
        'cas': cas,
        'name_zh': name_zh,
        'name_en': name_en,
        'smiles': smiles,
        'formula': feat.get('formula', ''),
        'mw': feat.get('mw', 0.0),
        'source': source,
    }


_AUTO_BACKFILL_LAST: Dict[str, float] = {}
_AUTO_BACKFILL_LOCK = threading.Lock()


def schedule_auto_backfill(db_path: Path) -> None:
    """Background daemon that auto-fills missing name_en / verified name_zh / structure for rows with CAS."""
    if not db_path or not db_path.is_file():
        return
    key = str(db_path.resolve())
    now = time.time()
    with _AUTO_BACKFILL_LOCK:
        if now - _AUTO_BACKFILL_LAST.get(key, 0.0) < 15.0:
            return
        _AUTO_BACKFILL_LAST[key] = now

    def _worker() -> None:
        try:
            with closing(open_db(db_path)) as con:
                rows = con.execute(
                    "SELECT id, cas, name_zh, name_en, smiles, formula, mw FROM reagents "
                    "WHERE deleted=0 AND TRIM(IFNULL(cas,'')) != '' "
                    "AND (TRIM(IFNULL(name_en,''))='' OR TRIM(IFNULL(name_zh,''))='' OR TRIM(IFNULL(smiles,''))='') "
                    "ORDER BY id DESC LIMIT 30"
                ).fetchall()
                if not rows:
                    return
                changed = False
                for r in rows:
                    cas = (r['cas'] or '').strip()
                    if not re.fullmatch(r'\d{2,7}-\d{2}-\d', cas):
                        continue
                    old_zh = (r['name_zh'] or '').strip()
                    old_en = (r['name_en'] or '').strip()
                    old_smi = (r['smiles'] or '').strip()
                    old_fm = (r['formula'] or '').strip()
                    old_mw = float(r['mw'] or 0.0)
                    info = lookup_cas_names_and_structure(cas, db_path=None)
                    new_zh = old_zh or (info.get('name_zh') or '').strip()
                    new_en = old_en or (info.get('name_en') or '').strip()
                    new_smi = old_smi or (info.get('smiles') or '').strip()
                    new_fm = old_fm or (info.get('formula') or '').strip()
                    new_mw = old_mw if old_mw > 0 else float(info.get('mw') or 0.0)
                    if (new_zh != old_zh) or (new_en != old_en) or (new_smi != old_smi) or (new_fm != old_fm) or (new_mw != old_mw):
                        con.execute(
                            "UPDATE reagents SET name_zh=?, name_en=?, smiles=?, formula=?, mw=?, updated_at=? WHERE id=?",
                            (new_zh, new_en, new_smi, new_fm, new_mw, now_iso(), r['id']),
                        )
                        changed = True
                if changed:
                    con.commit()
        except Exception:
            pass

    threading.Thread(target=_worker, name='ms-auto-backfill', daemon=True).start()


_CONFIRM_DELETE_PHRASES = {
    'zh': '确认删除',
    'zh-cn': '确认删除',
    'zh-tw': '確認刪除',
    'en': 'Confirm Delete',
    'ja': '削除を確認',
    'ko': '삭제 확인',
    'fr': 'Confirmer la suppression',
    'de': 'Löschen bestätigen',
    'es': 'Confirmar eliminación',
    'ru': 'Подтвердить удаление',
    'pt': 'Confirmar exclusão',
    'it': 'Conferma eliminazione',
    'ar': 'تأكيد الحذف',
    'hi': 'हटाने की पुष्टि करें',
    'id': 'Konfirmasi penghapusan',
    'vi': 'Xác nhận xóa',
}


def _prune_expired_trash(reg: Dict[str, Any]) -> bool:
    """Remove recycle-bin metadata entries older than 30 days (never silently deletes disk files)."""
    trashed = reg.get('trashed_libraries')
    if not isinstance(trashed, list) or not trashed:
        return False
    now_dt = datetime.now()
    kept = []
    changed = False
    for entry in trashed:
        exp_raw = str(entry.get('expires_at') or '').strip()
        if exp_raw:
            try:
                if datetime.strptime(exp_raw[:19], '%Y-%m-%d %H:%M:%S') <= now_dt:
                    changed = True
                    continue
            except Exception:
                pass
        kept.append(entry)
    if changed:
        reg['trashed_libraries'] = kept
    return changed


def _get_members_map(reg: Dict[str, Any]) -> Dict[str, Dict[str, Any]]:
    wa = reg.setdefault('web_access', {})
    members = wa.get('members')
    if not isinstance(members, dict):
        members = {}
        wa['members'] = members
    return members


def _clean_member_id(raw_id: str) -> str:
    mid = re.sub(r'[^a-zA-Z0-9_\-]', '', (raw_id or '').strip())[:64]
    if mid.startswith('ip_'):
        return ''
    return mid


def _validate_pin4(pin: str) -> str:
    p = (pin or '').strip()
    if not re.fullmatch(r'\d{4}', p):
        raise ValueError('访问密码必须是 4 位数字（例如：1234）')
    return p


def _approve_or_touch_member(
    reg: Dict[str, Any],
    member_id: str,
    name: str,
    ip: str,
    cfg_path: Optional[Path] = None,
    status: str = 'approved',
) -> Optional[Dict[str, Any]]:
    """Create or update a real member entry (never creates ip_* ghosts)."""
    mid = _clean_member_id(member_id)
    if not mid:
        return None
    members = _get_members_map(reg)
    now = now_iso()
    clean_name = (name or '').strip()[:48]
    changed = False
    m = members.get(mid)
    if not isinstance(m, dict):
        m = {
            'id': mid,
            'name': clean_name or f'访客 ({ip})',
            'ip': ip or '',
            'status': status,
            'first_seen': now,
            'last_seen': now,
            'can_edit': False,   # Default: read-only
            'can_export': True,  # Default: allowed to export
        }
        members[mid] = m
        changed = True
    else:
        if status == 'approved' and m.get('status') != 'approved':
            m['status'] = 'approved'
            changed = True
        if clean_name and m.get('name') != clean_name:
            m['name'] = clean_name
            changed = True
        if ip and m.get('ip') != ip:
            m['ip'] = ip
            changed = True
        prev = str(m.get('last_seen') or '')
        if not prev or prev[:16] != now[:16]:
            m['last_seen'] = now
            changed = True
        if 'status' not in m:
            m['status'] = 'approved'
            changed = True
        if 'can_edit' not in m:
            m['can_edit'] = False
            changed = True
        if 'can_export' not in m:
            m['can_export'] = True
            changed = True
    if changed:
        save_registry(reg, cfg_path)
    return m


def _register_or_touch_member(
    reg: Dict[str, Any],
    member_id: str,
    name: str,
    ip: str,
    cfg_path: Optional[Path] = None,
) -> Dict[str, Any]:
    """Backwards-compatible wrapper used by tests; creates approved member with default perms."""
    return _approve_or_touch_member(reg, member_id, name, ip, cfg_path, status='approved') or {}


def _probe_share_url(raw_url: str) -> Dict[str, Any]:
    """Server-side probe of a pasted share link (avoids browser CORS issues)."""
    url = (raw_url or '').strip().rstrip('/')
    if not url:
        raise ValueError('请输入分享链接')
    if not re.match(r'^https?://', url, re.IGNORECASE):
        url = 'http://' + url
    # Strip query/hash for base probe while keeping optional ?pw=
    parsed = urllib.parse.urlparse(url)
    base = f'{parsed.scheme}://{parsed.netloc}'
    qs = urllib.parse.parse_qs(parsed.query)
    pw_hint = (qs.get('pw', [''])[0] or '').strip()

    # 1. Check MoleculeStudio Web App health (/api/health)
    try:
        req = urllib.request.Request(f'{base}/api/health')
        with _LAN_OPENER.open(req, timeout=2.5) as resp:
            info = json.loads(resp.read().decode('utf-8'))
            if info.get('service') == 'MoleculeStudio-Database-Web':
                return {
                    'ok': True,
                    'mode': 'web_app',
                    'url': base,
                    'hostname': info.get('hostname', ''),
                    'owner': info.get('user', ''),
                    'pw_hint': pw_hint,
                }
    except Exception:
        pass

    # 2. Check P2P shared library host (/api/sync/info)
    try:
        req = urllib.request.Request(f'{base}/api/sync/info')
        with _LAN_OPENER.open(req, timeout=2.5) as resp:
            info = json.loads(resp.read().decode('utf-8'))
            return {
                'ok': True,
                'mode': 'sync_host',
                'url': base,
                'group_name': info.get('group_name', ''),
                'kind': info.get('kind', 'reagent'),
            }
    except Exception:
        pass

    raise ValueError(f'无法连接到 {base}，请检查链接地址、对方是否开启共享以及是否在同一局域网')


def _default_documents_db_dir() -> str:
    home = Path.home()
    docs = home / 'Documents'
    base = docs if docs.is_dir() else home
    return str(base / 'MoleculeStudio_DB')


_AUTOSTART_REG_KEY = r'Software\Microsoft\Windows\CurrentVersion\Run'
_AUTOSTART_REG_NAME = 'MoleculeStudioDatabaseWeb'


def _get_windows_autostart() -> bool:
    if os.name != 'nt':
        return False
    try:
        import winreg
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER, _AUTOSTART_REG_KEY, 0, winreg.KEY_READ) as k:
            val, _ = winreg.QueryValueEx(k, _AUTOSTART_REG_NAME)
            return bool(str(val or '').strip())
    except Exception:
        return False


def _set_windows_autostart(enabled: bool) -> None:
    if os.name != 'nt':
        raise ValueError('仅 Windows 支持开机自启设置')
    import winreg
    launcher = SCRIPT_DIR / 'DatabaseWorkspace.exe'
    if launcher.is_file():
        cmd = f'"{launcher}" --daemon-only'
    else:
        py_exe = Path(sys.executable)
        pyw = py_exe.with_name('pythonw.exe')
        runner = pyw if pyw.is_file() else py_exe
        cmd = f'"{runner}" -X utf8 "{SCRIPT_DIR / "database_service.py"}" --web-app --host 0.0.0.0 --port 18680'
    with winreg.OpenKey(winreg.HKEY_CURRENT_USER, _AUTOSTART_REG_KEY, 0, winreg.KEY_SET_VALUE) as k:
        if enabled:
            winreg.SetValueEx(k, _AUTOSTART_REG_NAME, 0, winreg.REG_SZ, cmd)
        else:
            try:
                winreg.DeleteValue(k, _AUTOSTART_REG_NAME)
            except FileNotFoundError:
                pass


def _attachment_file(lib, kind, att_id):
    table = {'reaction': 'reaction_attachments', 'reagent': 'reagent_attachments'}[kind]
    with closing(open_db(Path(lib['db_path']), lib['id'])) as con:
        row = con.execute(f'SELECT stored_path FROM {table} WHERE id = ?', (att_id,)).fetchone()
    if not row:
        raise FileNotFoundError('未找到附件记录')
    return _attachment_path(row['stored_path'])


def _remote_attachment(lib, kind, att_id, download):
    rw = lib['remote_web']
    query = urllib.parse.urlencode(dict(lib_id=rw['remote_lib_id'], kind=kind,
                                        att_id=att_id, download=int(download)))
    url = rw['url'].rstrip('/') + '/api/attachment/file?' + query
    req = urllib.request.Request(url, headers=_remote_web_headers(rw))
    try:
        return _LAN_OPENER.open(req, timeout=120)
    except urllib.error.HTTPError as exc:
        with exc:
            if exc.code == 404:
                raise FileNotFoundError('数据库主机找不到附件，请在主机上检查原文件及绑定路径（去掉双引号）')
            raise ValueError(f'主机读取附件失败 HTTP {exc.code}，请检查访问权限') from exc


def _save_download(src, name, expected=None):
    import winreg
    folder = Path.home() / 'Downloads'
    try:
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER, r'Software\Microsoft\Windows\CurrentVersion\Explorer\User Shell Folders') as key:
            folder = Path(os.path.expandvars(winreg.QueryValueEx(key, '{374DE290-123F-4565-9164-39C4925E467B}')[0]))
    except OSError:
        pass
    folder.mkdir(parents=True, exist_ok=True)
    name = re.sub(r'[<>:"/\\|?*\x00-\x1f]', '_', name).strip(' .')
    if not name or Path(name).is_reserved():
        raise ValueError('附件文件名无效')
    dest = folder / name
    for n in range(10000):
        candidate = dest if not n else dest.with_name(f'{dest.stem} ({n}){dest.suffix}')
        try:
            out = candidate.open('xb')
        except FileExistsError:
            continue
        try:
            with out:
                shutil.copyfileobj(src, out, 256 * 1024)
                if expected is not None and out.tell() != int(expected):
                    raise IOError('附件传输中断，请重试')
            return candidate
        except Exception:
            candidate.unlink(missing_ok=True)
            raise
    raise ValueError('下载目录同名文件过多')


def _zip_attachment(target, buf):
    with zipfile.ZipFile(buf, 'w', zipfile.ZIP_DEFLATED) as zf:
        zf.write(target, target.name)
        for entry in target.rglob('*'):
            if not entry.is_symlink() and entry.resolve().is_relative_to(target):
                zf.write(entry, entry.relative_to(target.parent))
    size = buf.tell()
    buf.seek(0)
    return size


def _desktop_attachment(lib, kind, att_id, save):
    if lib.get('mode') == 'remote_web':
        with _remote_attachment(lib, kind, att_id, True) as response:
            disp = response.headers.get('Content-Disposition', '')
            match = re.search(r"filename\*=UTF-8''([^;]+)", disp, re.I)
            name = urllib.parse.unquote(match[1]) if match else 'attachment.bin'
            return _save_download(response, name, response.headers.get('Content-Length'))
    target = _attachment_file(lib, kind, att_id)
    if not save:
        return target
    if target.is_dir():
        with tempfile.TemporaryFile() as buf:
            size = _zip_attachment(target, buf)
            return _save_download(buf, target.name + '.zip', size)
    with target.open('rb') as src:
        return _save_download(src, target.name, os.fstat(src.fileno()).st_size)


def _reveal_attachment(target):
    if target.is_dir():
        os.startfile(str(target))
    else:
        subprocess.Popen(['explorer.exe', '/select,', str(target)])


def _upload_chunks(stream, length):
    while length:
        data = stream.read(min(length, 256 * 1024))
        if not data:
            raise ValueError('附件传输中断，请重试')
        length -= len(data)
        yield data


def _store_upload(stream, length, reg, lib, kind, target_id, target_uuid=''):
    # Network byte order manifest length, UTF-8 JSON, then sequential file bytes.
    if length < 4 or length > 8 * 1024 ** 3:
        raise ValueError('附件为空或超过 8 GB')
    if kind not in ('reagent', 'reaction') or target_id <= 0:
        raise ValueError('附件目标无效')
    if lib.get('kind', kind) != kind:
        raise ValueError('记录类型与当前库不匹配，请重新选择记录')
    if lib.get('mode') == 'remote_web':
        rw = lib['remote_web']
        query = urllib.parse.urlencode(dict(lib_id=rw['remote_lib_id'], target_kind=kind, target_id=target_id, target_uuid=target_uuid))
        url = rw['url'].rstrip('/') + '/api/attachment/upload?' + query
        headers = _remote_web_headers(rw)
        headers.update({'Content-Type': 'application/octet-stream', 'Content-Length': str(length)})
        req = urllib.request.Request(url, data=_upload_chunks(stream, length), headers=headers)
        try:
            with _LAN_OPENER.open(req, timeout=300) as response:
                return json.load(response)
        except urllib.error.HTTPError as exc:
            with exc:
                if exc.code == 403:
                    raise ValueError('共享库没有写入权限，请联系库所有者')
                if exc.code == 401:
                    raise ValueError('请重新加入共享库')
                detail = exc.read(4096).decode('utf8', 'replace')
                if exc.code == 404 or 'JSON 解析失败' in detail:
                    raise ValueError('请先更新库所有者电脑上的数据库服务，再上传附件')
                raise ValueError('主机保存附件失败：' + detail)
    header_size = struct.unpack('>I', stream.read(4))[0]
    if not 0 < header_size <= min(8 * 1024 ** 2, length - 4):
        raise ValueError('附件清单长度无效')
    entries = json.loads(stream.read(header_size).decode('utf8'))
    if not isinstance(entries, list) or not 1 <= len(entries) <= 50000:
        raise ValueError('请选择包含文件的文件夹，最多 50000 个文件')
    remaining = length - 4 - header_size
    with tempfile.TemporaryDirectory(prefix='msdb_import_') as temp:
        root = None
        for path, size in entries:
            parts = path.split('/')
            if any(not part or part.endswith((' ', '.')) or Path(part).is_reserved()
                   or re.search(r'[\\:*?"<>|\x00-\x1f]', part) for part in parts):
                raise ValueError('附件文件名或相对路径无效')
            if root is None:
                root = parts[0]
            if parts[0] != root or not isinstance(size, int) or not 0 <= size <= remaining:
                raise ValueError('附件目录或大小无效')
            dest = Path(temp).joinpath(*parts)
            dest.parent.mkdir(parents=True, exist_ok=True)
            with dest.open('xb') as out:
                for chunk in _upload_chunks(stream, size):
                    out.write(chunk)
            remaining -= size
        if remaining:
            raise ValueError('附件大小不匹配')
        db = Path(lib['db_path'])
        store = add_reaction_attachment if kind == 'reaction' else add_reagent_attachment
        with closing(open_db(db, lib['id'])) as con:
            if target_uuid:
                table = 'reactions' if kind == 'reaction' else 'reagents'
                if not con.execute(f'SELECT 1 FROM {table} WHERE id=? AND uuid=?', (target_id, target_uuid)).fetchone():
                    raise ValueError('目标记录已改变，请重新选择后上传')
            att = store(con, db, target_id, Path(temp) / root, copy_into_store=True,
                        nmr_library_dir=reg.get('nmr_library_dir') or None,
                        attachments_dir=reg.get('attachments_dir') or None)
        return {'ok': True, 'attachment': att}


def run_web_app(host: str = '0.0.0.0', port: int = 18680, cfg_path: Optional[Path] = None) -> int:
    """Serve the modern MoleculeStudio Database Web UI on localhost and LAN."""
    cfg_path = cfg_path or default_config_path()
    web_html_path = SCRIPT_DIR / 'database_web.html'
    web_format_js_path = SCRIPT_DIR / 'database_web_format.js'
    web_css_path = SCRIPT_DIR / 'database_web.css'
    state_lock = threading.Lock()
    state: Dict[str, Any] = {
        'bridge_file': '',
        'intents': {},
        'edit_sessions': {},
    }

    def _is_local_addr(addr: str) -> bool:
        return addr in ('127.0.0.1', '::1', '::ffff:127.0.0.1', 'localhost')

    class WebAppHandler(BaseHTTPRequestHandler):
        protocol_version = 'HTTP/1.1'

        def log_message(self, fmt, *args):
            pass

        def _client_ip(self) -> str:
            return (self.client_address[0] or '') if self.client_address else ''

        def _is_local(self) -> bool:
            return _is_local_addr(self._client_ip())

        def _send_bytes(self, code: int, content_type: str, data: bytes, extra_headers: Optional[Dict[str, str]] = None) -> None:
            self.send_response(code)
            self.send_header('Content-Type', content_type)
            self.send_header('Content-Length', str(len(data)))
            self.send_header('Cache-Control', 'no-store')
            if extra_headers:
                for k, v in extra_headers.items():
                    self.send_header(k, v)
            self.end_headers()
            try:
                self.wfile.write(data)
            except Exception:
                pass

        def _send_json(self, code: int, payload: Any) -> None:
            raw = json.dumps(payload, ensure_ascii=False).encode('utf-8')
            self._send_bytes(code, 'application/json; charset=utf-8', raw)

        def _stream_attachment(self, src, ctype, disp, size):
            self.send_response(200)
            self.send_header('Content-Type', ctype)
            self.send_header('Content-Disposition', disp)
            self.send_header('X-Content-Type-Options', 'nosniff')
            self.send_header('Cache-Control', 'no-store')
            if size is not None:
                self.send_header('Content-Length', str(int(size)))
            else:
                self.close_connection = True
            self.end_headers()
            try:
                shutil.copyfileobj(src, self.wfile, 256 * 1024)
            except (OSError, http.client.IncompleteRead):
                self.close_connection = True

        def _read_json(self) -> Dict[str, Any]:
            length = int(self.headers.get('Content-Length', '0') or '0')
            if length <= 0:
                return {}
            if length > 80 * 1024 * 1024:
                raise ValueError('请求体过大（超过 80 MB）')
            raw = self.rfile.read(length)
            return json.loads(raw.decode('utf-8'))

        def _get_member_id(self, qs: Optional[Dict[str, List[str]]] = None) -> str:
            mid = urllib.parse.unquote(self.headers.get('X-MS-Member-Id', '') or '').strip()
            if not mid and qs and 'mid' in qs:
                mid = (qs['mid'][0] or '').strip()
            return mid

        def _get_member_name(self, qs: Optional[Dict[str, List[str]]] = None) -> str:
            nm = urllib.parse.unquote(self.headers.get('X-MS-Member-Name', '') or '').strip()
            if not nm and qs and 'mname' in qs:
                nm = (qs['mname'][0] or '').strip()
            return nm

        def _check_web_auth(self, qs: Optional[Dict[str, List[str]]] = None) -> Tuple[bool, bool, bool, str]:
            """Returns (authorized, can_edit, can_export, error_msg). Never silently auto-creates guests."""
            if self._is_local():
                return True, True, True, ''
            reg = load_registry(cfg_path)
            wa = reg.get('web_access') or {}
            if not bool(wa.get('lan_enabled', True)):
                return False, False, False, '主机已关闭局域网/手机网页访问'
            ip = self.client_address[0]
            mid = _clean_member_id(self._get_member_id(qs))
            mname = self._get_member_name(qs)
            members = _get_members_map(reg)

            # 1. Valid 4-digit PIN grants immediate approved membership (default read-only + exportable)
            pw_hash = wa.get('lan_password_hash', '')
            pw = urllib.parse.unquote(self.headers.get('X-MS-Web-Password', '') or '')
            if not pw and qs and 'pw' in qs:
                pw = qs['pw'][0]
            if pw and pw_hash and hmac.compare_digest(hash_password(pw.strip()), pw_hash):
                m = _approve_or_touch_member(reg, mid, mname, ip, cfg_path, status='approved') if mid else None
                can_edit = False if bool(wa.get('lan_readonly', False)) else bool((m or {}).get('can_edit', False))
                can_export = bool((m or {}).get('can_export', True))
                return True, can_edit, can_export, ''

            # 2. Existing approved member (by persistent member_id)
            if mid and mid in members:
                m = members[mid]
                status = m.get('status', 'approved')
                if status == 'approved':
                    _approve_or_touch_member(reg, mid, mname, ip, cfg_path, status='approved')
                    can_edit = False if bool(wa.get('lan_readonly', False)) else bool(m.get('can_edit', False))
                    can_export = bool(m.get('can_export', True))
                    return True, can_edit, can_export, ''
                if status == 'pending':
                    return False, False, False, 'PENDING_APPROVAL'

            # 3. Unverified or previously removed member -> require 4-digit PIN or owner approval
            return False, False, False, 'JOIN_REQUIRED'

        def do_GET(self):
            parsed = urllib.parse.urlparse(self.path)
            path = parsed.path
            qs = urllib.parse.parse_qs(parsed.query)

            if path == '/api/health':
                beacon = _build_web_app_beacon(cfg_path, actual_port)
                self._send_json(200, {
                    'ok': True,
                    'service': 'MoleculeStudio-Database-Web',
                    'pid': os.getpid(),
                    'port': actual_port,
                    'lan_ip': beacon['ip'],
                    'hostname': beacon['hostname'],
                    'user': beacon['owner'],
                    'lan_enabled': beacon['lan_enabled'],
                    'has_pin': beacon['has_pin'],
                    'library_count': beacon['library_count'],
                    'library_names': beacon['library_names'],
                })
                return

            if path == '/api/client_info':
                is_local = self._is_local()
                reg = load_registry(cfg_path)
                wa = reg.get('web_access') or {}
                authorized, can_edit, can_export, err = self._check_web_auth(qs)
                with state_lock:
                    has_bridge = bool(state.get('bridge_file'))
                lan_ip = get_local_lan_ip()
                m_status = 'owner' if is_local else ('approved' if authorized else ('pending' if err == 'PENDING_APPROVAL' else 'unverified'))
                self._send_json(200, {
                    'ok': True,
                    'is_local': is_local,
                    'authorized': authorized,
                    'member_status': m_status,
                    'can_edit': can_edit,
                    'can_export': can_export,
                    'auth_required': (not is_local) and (not authorized),
                    'has_pin': bool(wa.get('lan_password_hash', '')),
                    'lan_enabled': bool(wa.get('lan_enabled', True)),
                    'lan_readonly': bool(wa.get('lan_readonly', False)),
                    'error': err,
                    'lan_ip': lan_ip,
                    'port': actual_port,
                    'lan_url': f'http://{lan_ip}:{actual_port}',
                    'local_url': f'http://127.0.0.1:{actual_port}',
                    'username': os.environ.get('USERNAME') or os.environ.get('USER') or 'Researcher',
                    'default_db_dir': _default_documents_db_dir(),
                    'has_bridge': is_local and has_bridge,
                    'attachment_upload_version': 1,
                    'host_catalog_version': 1,
                    'rdkit': HAS_RDKIT,
                })
                return

            if path in ('/', '/index.html'):
                if not web_html_path.is_file():
                    self._send_bytes(500, 'text/plain; charset=utf-8', f'Missing {web_html_path}'.encode('utf-8'))
                    return
                self._send_bytes(200, 'text/html; charset=utf-8', web_html_path.read_bytes())
                return

            if path == '/database_web_format.js':
                if not web_format_js_path.is_file():
                    self._send_bytes(404, 'text/plain; charset=utf-8', f'Missing {web_format_js_path}'.encode('utf-8'))
                    return
                self._send_bytes(200, 'application/javascript; charset=utf-8', web_format_js_path.read_bytes())
                return

            if path == '/database_web.css':
                if not web_css_path.is_file():
                    self._send_bytes(404, 'text/plain; charset=utf-8', f'Missing {web_css_path}'.encode('utf-8'))
                    return
                self._send_bytes(200, 'text/css; charset=utf-8', web_css_path.read_bytes())
                return

            authorized, _, can_export, err = self._check_web_auth(qs)
            if not authorized:
                self._send_json(401, {'ok': False, 'error': err, 'auth_required': True})
                return

            if path == '/api/attachment/check':
                try:
                    lib = _web_library(load_registry(cfg_path), qs['lib_id'][0], self._is_local())
                    if lib.get('mode') == 'remote_web':
                        info = _remote_web_call(lib['remote_web'], '/api/client_info')
                        if not info.get('attachment_upload_version'):
                            raise ValueError('请先在库所有者的电脑上更新数据库服务，原文件未上传')
                        if not info.get('can_edit'):
                            raise ValueError('共享库为只读，请联系库所有者开通编辑权限')
                    self._send_json(200, {'ok': True})
                except Exception as exc:
                    self._send_json(400, {'ok': False, 'error': str(exc)})
                return

            if path == '/api/render.svg':
                smi = (qs.get('smiles', [''])[0] or '').strip()
                w = int(qs.get('w', ['340'])[0] or '340')
                h = int(qs.get('h', ['150'])[0] or '150')
                dark = (qs.get('dark', ['0'])[0] in ('1', 'true', 'yes'))
                svg = render_smiles_svg(smi, w, h, dark)
                if not svg:
                    svg = (
                        f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {w} {h}">'
                        f'<text x="50%" y="50%" dominant-baseline="middle" text-anchor="middle" '
                        f'fill="#94a3b8" font-size="12" font-family="sans-serif">暂无结构预览</text></svg>'
                    )
                self._send_bytes(
                    200,
                    'image/svg+xml; charset=utf-8',
                    svg.encode('utf-8'),
                    {'Cache-Control': 'public, max-age=3600'},
                )
                return

            if path == '/api/reaction_preview.png':
                lib_id = (qs.get('lib_id', [''])[0] or '').strip()
                rxn_uuid = (qs.get('uuid', [''])[0] or '').strip()
                rxn_id = int(qs.get('id', ['0'])[0] or '0')
                try:
                    reg = load_registry(cfg_path)
                    lib = _web_library(reg, lib_id, self._is_local())
                    if lib.get('mode') == 'remote_web':
                        rw = lib.get('remote_web') or {}
                        r_base = str(rw.get('url') or '').rstrip('/')
                        r_qs = urllib.parse.urlencode({
                            'lib_id': rw.get('remote_lib_id', ''),
                            'uuid': rxn_uuid,
                            'id': rxn_id or '',
                            'mid': rw.get('member_id', ''),
                            'pw': rw.get('password', ''),
                        })
                        r_req = urllib.request.Request(f'{r_base}/api/reaction_preview.png?{r_qs}', headers=_remote_web_headers(rw))
                        with _LAN_OPENER.open(r_req, timeout=6) as r_resp:
                            self._send_bytes(200, 'image/png', r_resp.read(), {'Cache-Control': 'public, max-age=3600'})
                        return
                    with closing(open_db(Path(lib['db_path']), lib['id'])) as con:
                        row = None
                        if rxn_uuid:
                            row = con.execute('SELECT id, preview_png, raw_cdxml, preview_rev FROM reactions WHERE uuid = ?', (rxn_uuid,)).fetchone()
                        elif rxn_id:
                            row = con.execute('SELECT id, preview_png, raw_cdxml, preview_rev FROM reactions WHERE id = ?', (rxn_id,)).fetchone()
                        if not row:
                            self._send_json(404, {'ok': False, 'error': '反应不存在'})
                            return
                        png = row['preview_png']
                        if not png and (row['raw_cdxml'] or '').strip():
                            png = render_cdxml_to_png_bytes(row['raw_cdxml'])
                            if png:
                                new_rev = int(row['preview_rev'] or 0) + 1
                                con.execute('UPDATE reactions SET preview_png=?, preview_rev=? WHERE id=?', (png, new_rev, row['id']))
                                con.commit()
                    if not png:
                        self._send_json(404, {'ok': False, 'error': '暂无原图预览'})
                        return
                    self._send_bytes(200, 'image/png', bytes(png), {'Cache-Control': 'public, max-age=3600'})
                except Exception as exc:
                    self._send_json(400, {'ok': False, 'error': str(exc)})
                return

            if path.startswith('/api/desktop/edit_reaction_status/'):
                if not self._is_local():
                    self._send_json(403, {'ok': False, 'error': '仅限本机桌面调用'})
                    return
                sid = path.rsplit('/', 1)[-1]
                with state_lock:
                    sess = state['edit_sessions'].get(sid)
                    snap = dict(sess) if sess else None
                if not snap:
                    self._send_json(404, {'ok': False, 'error': 'edit session not found'})
                    return
                self._send_json(200, {'ok': True, **snap})
                return

            if path.startswith('/api/desktop/intent/'):
                if not self._is_local():
                    self._send_json(403, {'ok': False, 'error': '仅限本机桌面调用'})
                    return
                intent_id = path.rsplit('/', 1)[-1]
                with state_lock:
                    intent = state['intents'].pop(intent_id, None)
                if not intent:
                    self._send_json(404, {'ok': False, 'error': 'intent not found'})
                    return
                self._send_json(200, {'ok': True, 'intent': intent})
                return

            if path in ('/api/export/reagents.xlsx', '/api/export/reactions.xlsx'):
                if not can_export:
                    self._send_json(403, {'ok': False, 'error': '暂无导出权限，请联系主机管理员开启'})
                    return
                lib_id = (qs.get('lib_id', [''])[0] or '').strip()
                try:
                    reg = load_registry(cfg_path)
                    lib = _web_library(reg, lib_id, self._is_local())
                    with tempfile.TemporaryDirectory(prefix='msdb_exp_') as td:
                        out_p = Path(td) / ('reagents.xlsx' if 'reagents' in path else 'reactions.xlsx')
                        with closing(open_db(Path(lib['db_path']), lib['id'])) as con:
                            if 'reagents' in path:
                                export_reagents_xlsx(con, out_p, status_filter=(qs.get('status', [''])[0] or ''))
                            else:
                                export_reactions_table_xlsx(con, out_p, project_tag=(qs.get('project_tag', [''])[0] or ''))
                        raw = out_p.read_bytes()
                    safe_name = re.sub(r'[\\/:*?"<>|]+', '_', lib.get('name', 'export'))
                    fname = f'{safe_name}_{datetime.now().strftime("%Y%m%d")}.xlsx'
                    disp = f"attachment; filename=\"export.xlsx\"; filename*=UTF-8''{urllib.parse.quote(fname)}"
                    self._send_bytes(
                        200,
                        'application/vnd.openxmlformats-officedocument.spreadsheetml.sheet',
                        raw,
                        {'Content-Disposition': disp},
                    )
                except Exception as exc:
                    self._send_json(400, {'ok': False, 'error': str(exc)})
                return

            if path == '/api/attachment/file':
                try:
                    lib = _web_library(load_registry(cfg_path), qs['lib_id'][0], self._is_local())
                    kind = qs['kind'][0]
                    att_id = int(qs['att_id'][0])
                    download = qs.get('download', ['0'])[0] == '1'
                    if not can_export:
                        self._send_json(403, {'ok': False, 'error': '当前账号禁止导出附件'})
                        return
                    if lib.get('mode') == 'remote_web':
                        with _remote_attachment(lib, kind, att_id, download) as response:
                            self._stream_attachment(response, response.headers.get_content_type(),
                                                    response.headers.get('Content-Disposition', 'attachment'),
                                                    response.headers.get('Content-Length'))
                        return
                    target = _attachment_file(lib, kind, att_id)
                    if target.is_dir():
                        with tempfile.TemporaryFile() as buf:
                            size = _zip_attachment(target, buf)
                            disp = "attachment; filename=archive.zip; filename*=UTF-8''" + urllib.parse.quote(target.name + '.zip')
                            self._stream_attachment(buf, 'application/zip', disp, size)
                        return
                    ctype = mimetypes.guess_type(str(target))[0] or 'application/octet-stream'
                    mode = 'inline' if not download and ctype in ('image/jpeg', 'image/png', 'image/gif', 'image/webp', 'image/bmp') else 'attachment'
                    disp = mode + "; filename=file; filename*=UTF-8''" + urllib.parse.quote(target.name)
                    with target.open('rb') as src:
                        self._stream_attachment(src, ctype, disp, os.fstat(src.fileno()).st_size)
                except FileNotFoundError as exc:
                    self._send_json(404, {'ok': False, 'error': str(exc)})
                except Exception as exc:
                    self._send_json(400, {'ok': False, 'error': str(exc)})
                return

            self._send_json(404, {'ok': False, 'error': 'not found'})

        def do_POST(self):
            parsed = urllib.parse.urlparse(self.path)
            path = parsed.path
            qs = urllib.parse.parse_qs(parsed.query)

            if path == '/api/attachment/upload':
                self.close_connection = True
                authorized, can_edit, _, err = self._check_web_auth(qs)
                if not authorized or not can_edit:
                    self._send_json(403 if authorized else 401, {'ok': False, 'error': err or '共享库为只读'})
                    return
                try:
                    if self.headers.get_content_type() != 'application/octet-stream':
                        raise ValueError('附件格式无效')
                    reg = load_registry(cfg_path)
                    lib = _web_library(reg, qs['lib_id'][0], self._is_local())
                    result = _store_upload(self.rfile, int(self.headers['Content-Length']), reg, lib,
                                           qs['target_kind'][0], int(qs['target_id'][0]),
                                           qs.get('target_uuid', [''])[0])
                    self._send_json(200, result)
                except Exception as exc:
                    self._send_json(400, {'ok': False, 'error': str(exc)})
                return

            try:
                body = self._read_json()
            except Exception as exc:
                self._send_json(400, {'ok': False, 'error': f'JSON 解析失败：{exc}'})
                return

            # Desktop-only endpoints (localhost)
            if path == '/api/desktop/intent':
                if not self._is_local():
                    self._send_json(403, {'ok': False, 'error': 'forbidden'})
                    return
                intent_id = secrets.token_hex(6)
                bridge = (body.get('insert_bridge') or '').strip()
                with state_lock:
                    if bridge:
                        state['bridge_file'] = bridge
                    if len(state['intents']) > 50:
                        state['intents'].clear()
                    state['intents'][intent_id] = {
                        'tab': body.get('tab', 'reactions'),
                        'action': body.get('action', 'open'),
                        'cdxml': body.get('cdxml', ''),
                        'preview_png_b64': body.get('preview_png_b64', ''),
                        'insert_bridge': bridge,
                        'ts': time.time(),
                    }
                self._send_json(200, {'ok': True, 'intent_id': intent_id})
                return

            if path == '/api/desktop/edit_reaction':
                if not self._is_local():
                    self._send_json(403, {'ok': False, 'error': '仅限本机桌面编辑反应式'})
                    return
                exe = find_studio_exe()
                if not exe:
                    self._send_json(400, {'ok': False, 'error': '未找到 MoleculeStudio.exe'})
                    return
                lib_id = (body.get('lib_id') or '').strip()
                rxn_uuid = (body.get('uuid') or '').strip()
                rxn_id = int(body.get('id') or 0)
                title = (body.get('title') or '反应式').strip()
                actor = (body.get('actor') or os.environ.get('USERNAME') or 'local').strip()
                try:
                    reg = load_registry(cfg_path)
                    lib = _web_library(reg, lib_id, self._is_local())
                    db_path = Path(lib['db_path'])
                    existing_row = None
                    if rxn_uuid or rxn_id:
                        with closing(open_db(db_path, lib['id'])) as con:
                            if rxn_uuid:
                                existing_row = con.execute('SELECT * FROM reactions WHERE uuid=?', (rxn_uuid,)).fetchone()
                            elif rxn_id:
                                existing_row = con.execute('SELECT * FROM reactions WHERE id=?', (rxn_id,)).fetchone()
                    cdxml = (body.get('raw_cdxml') or '').strip()
                    if not cdxml and existing_row:
                        cdxml = (existing_row['raw_cdxml'] or '').strip()
                    if not cdxml:
                        smi = (body.get('rxn_smiles') or (existing_row['rxn_smiles'] if existing_row else '') or '').strip()
                        cond = (body.get('conditions_text') or (existing_row['conditions_text'] if existing_row else '') or '').strip()
                        yp = body.get('yield_pct') if body.get('yield_pct') not in (None, '') else (existing_row['yield_pct'] if existing_row else None)
                        if smi:
                            cdxml = rxn_smiles_to_cdxml(smi, cond, yp)
                    if not cdxml:
                        cdxml = '<?xml version="1.0" encoding="UTF-8"?><CDXML><page id="1"></page></CDXML>'

                    sid = secrets.token_hex(6)
                    td = Path(tempfile.mkdtemp(prefix='msdb_edit_'))
                    in_cdxml = td / 'in.cdxml'
                    out_cdxml = td / 'out.cdxml'
                    out_png = td / 'out.png'
                    in_cdxml.write_text(cdxml, encoding='utf-8')
                    proc = subprocess.Popen(
                        [str(exe), '--db-edit-reaction', str(in_cdxml), str(out_cdxml), str(out_png), title[:48]],
                    )
                    with state_lock:
                        if len(state['edit_sessions']) > 40:
                            state['edit_sessions'].clear()
                        state['edit_sessions'][sid] = {
                            'session_id': sid,
                            'status': 'editing',
                            'lib_id': lib['id'],
                            'uuid': rxn_uuid or (existing_row['uuid'] if existing_row else ''),
                            'id': rxn_id or (existing_row['id'] if existing_row else 0),
                            'error': '',
                            'item': None,
                            'raw_cdxml': '',
                            'preview_png_b64': '',
                        }

                    def _watch_edit():
                        try:
                            proc.wait()
                            if not out_cdxml.is_file():
                                with state_lock:
                                    state['edit_sessions'][sid].update({'status': 'cancelled', 'error': '未收到画布输出'})
                                return
                            new_cdxml = out_cdxml.read_text(encoding='utf-8', errors='replace').strip()
                            new_png = out_png.read_bytes() if out_png.is_file() else b''
                            if new_cdxml and not (len(new_png) >= 8 and new_png[:4] == b'\x89PNG'):
                                new_png = render_cdxml_to_png_bytes(new_cdxml)
                            parsed_new = parse_reaction_cdxml(new_cdxml) if new_cdxml else {}
                            new_smi = (parsed_new.get('rxn_smiles') or '').strip()
                            new_png_b64 = base64.b64encode(new_png).decode('ascii') if new_png else ''
                            saved_item = None
                            if rxn_uuid or rxn_id or existing_row:
                                with closing(open_db(db_path, lib['id'])) as con:
                                    cur = None
                                    if rxn_uuid:
                                        cur = con.execute('SELECT * FROM reactions WHERE uuid=?', (rxn_uuid,)).fetchone()
                                    elif rxn_id:
                                        cur = con.execute('SELECT * FROM reactions WHERE id=?', (rxn_id,)).fetchone()
                                    if cur:
                                        cur_d = dict(cur)
                                        cur_d['raw_cdxml'] = new_cdxml
                                        if new_smi:
                                            cur_d['rxn_smiles'] = new_smi
                                        if new_png:
                                            cur_d['preview_png_bytes'] = new_png
                                        cur_d['auto_render_preview'] = False
                                        saved_item = upsert_reaction(con, cur_d, actor=actor)
                            with state_lock:
                                state['edit_sessions'][sid].update({
                                    'status': 'done',
                                    'item': saved_item,
                                    'raw_cdxml': new_cdxml,
                                    'rxn_smiles': new_smi,
                                    'preview_png_b64': new_png_b64,
                                    'error': '',
                                })
                        except Exception as exc:
                            with state_lock:
                                state['edit_sessions'][sid].update({'status': 'error', 'error': str(exc)})
                        finally:
                            shutil.rmtree(td, ignore_errors=True)

                    threading.Thread(target=_watch_edit, daemon=True).start()
                    self._send_json(200, {'ok': True, 'session_id': sid})
                except Exception as exc:
                    self._send_json(400, {'ok': False, 'error': str(exc)})
                return

            if path == '/api/desktop/insert_canvas':
                if not self._is_local():
                    self._send_json(403, {'ok': False, 'error': '仅本机 MoleculeStudio 客户端支持一键插入画布'})
                    return
                with state_lock:
                    bridge = (body.get('bridge_file') or state.get('bridge_file') or '').strip()
                if not bridge:
                    self._send_json(400, {'ok': False, 'error': '未检测到 MoleculeStudio 画布连接，请从 MoleculeStudio 的「数据库」选项卡打开一次'})
                    return
                cdxml = (body.get('cdxml') or '').strip()
                if not cdxml:
                    rxn_smi = (body.get('rxn_smiles') or '').strip()
                    smi = (body.get('smiles') or '').strip()
                    if rxn_smi:
                        cdxml = rxn_smiles_to_cdxml(rxn_smi, body.get('conditions_text', ''), body.get('yield_pct'))
                    elif smi:
                        cdxml = smiles_to_cdxml(smi)
                if not cdxml:
                    self._send_json(400, {'ok': False, 'error': '该记录没有可插入的结构数据'})
                    return
                try:
                    tmp_path = Path(bridge + '.tmp')
                    tmp_path.write_text(cdxml, encoding='utf-8')
                    os.replace(str(tmp_path), bridge)
                    self._send_json(200, {'ok': True, 'message': '已发送到 MoleculeStudio 画布'})
                except Exception as exc:
                    self._send_json(500, {'ok': False, 'error': f'写入画布桥接文件失败：{exc}'})
                return

            if path == '/api/desktop/attachment_location':
                if not self._is_local():
                    self._send_json(403, {'ok': False, 'error': '仅限本机桌面操作'})
                    return
                try:
                    lib = _find_lib(load_registry(cfg_path), body['lib_id'])
                    save = bool(body.get('save')) or lib.get('mode') == 'remote_web'
                    target = _desktop_attachment(lib, body['kind'], int(body['att_id']), save)
                    if body.get('reveal'):
                        _reveal_attachment(target)
                    self._send_json(200, {'ok': True, 'saved': save, 'path': str(target)})
                except Exception as exc:
                    self._send_json(400, {'ok': False, 'error': str(exc)})
                return

            if path in ('/api/desktop/reveal_path', '/api/desktop/open_path'):
                if not self._is_local():
                    self._send_json(403, {'ok': False, 'error': '仅限本机桌面操作'})
                    return
                target_str = (body.get('path') or '').strip()
                if not target_str:
                    self._send_json(400, {'ok': False, 'error': '路径为空'})
                    return
                target = Path(target_str)
                if not target.exists():
                    self._send_json(404, {'ok': False, 'error': f'路径不存在：{target}'})
                    return
                try:
                    if path == '/api/desktop/reveal_path':
                        if target.is_dir():
                            subprocess.Popen(['explorer.exe', str(target)])
                        else:
                            _reveal_attachment(target)
                    else:
                        if hasattr(os, 'startfile'):
                            os.startfile(str(target))
                        else:
                            subprocess.Popen(['explorer.exe', str(target)])
                    self._send_json(200, {'ok': True})
                except Exception as exc:
                    self._send_json(500, {'ok': False, 'error': str(exc)})
                return

            # Public join endpoints (4-digit PIN or owner approval request)
            if path == '/api/join_with_pin':
                try:
                    reg = load_registry(cfg_path)
                    wa = reg.get('web_access') or {}
                    if not bool(wa.get('lan_enabled', True)):
                        self._send_json(403, {'ok': False, 'error': '主机已关闭局域网访问'})
                        return
                    pw_hash = wa.get('lan_password_hash', '')
                    if not pw_hash:
                        self._send_json(400, {'ok': False, 'error': '主机尚未设置 4 位访问密码，请点击「申请主机同意」'})
                        return
                    pin = str(body.get('pin') or '').strip()
                    if not re.fullmatch(r'\d{4}', pin):
                        self._send_json(400, {'ok': False, 'error': '请输入 4 位数字密码'})
                        return
                    if not hmac.compare_digest(hash_password(pin), pw_hash):
                        self._send_json(401, {'ok': False, 'error': '4 位密码不正确，请重试或申请主机同意'})
                        return
                    mid = _clean_member_id(body.get('member_id') or self._get_member_id(qs))
                    if not mid:
                        self._send_json(400, {'ok': False, 'error': '缺少设备标识，请刷新页面重试'})
                        return
                    mname = str(body.get('member_name') or self._get_member_name(qs) or '').strip()
                    m = _approve_or_touch_member(reg, mid, mname, self.client_address[0], cfg_path, status='approved')
                    self._send_json(200, {'ok': True, 'status': 'approved', 'member': m})
                except Exception as exc:
                    self._send_json(400, {'ok': False, 'error': str(exc)})
                return

            if path == '/api/join_request':
                try:
                    reg = load_registry(cfg_path)
                    wa = reg.get('web_access') or {}
                    if not bool(wa.get('lan_enabled', True)):
                        self._send_json(403, {'ok': False, 'error': '主机已关闭局域网访问'})
                        return
                    mid = _clean_member_id(body.get('member_id') or self._get_member_id(qs))
                    if not mid:
                        self._send_json(400, {'ok': False, 'error': '缺少设备标识，请刷新页面重试'})
                        return
                    mname = str(body.get('member_name') or self._get_member_name(qs) or '').strip()
                    existing_m = _get_members_map(reg).get(mid)
                    if existing_m and existing_m.get('status', 'approved') == 'approved':
                        self._send_json(200, {'ok': True, 'status': 'approved', 'member': existing_m})
                        return
                    m = _approve_or_touch_member(reg, mid, mname, self.client_address[0], cfg_path, status='pending')
                    self._send_json(200, {'ok': True, 'status': 'pending', 'member': m})
                except Exception as exc:
                    self._send_json(400, {'ok': False, 'error': str(exc)})
                return

            # Auth check for all general API endpoints
            authorized, can_edit, can_export, err = self._check_web_auth(qs)
            if not authorized:
                self._send_json(401, {'ok': False, 'error': err, 'auth_required': True})
                return

            if path == '/api/rpc':
                op = (body.get('op') or '').strip()
                if op in _OWNER_ONLY_OPS and not self._is_local():
                    self._send_json(403, {'ok': False, 'error': '此操作仅限主机本机管理员执行'})
                    return
                if op in _WRITE_OPS and not can_edit:
                    self._send_json(403, {'ok': False, 'error': '当前账号为只读权限（可导出，不可修改），请联系主机管理员开启修改权限'})
                    return
                # Keep member display name synced from RPC actor on non-local calls
                if not self._is_local() and (body.get('actor') or '').strip():
                    reg_tmp = load_registry(cfg_path)
                    _register_or_touch_member(reg_tmp, self._get_member_id(qs), str(body.get('actor')).strip(), self.client_address[0], cfg_path)
                try:
                    resp = handle_request(body, cfg_path, lan_client=not self._is_local())
                    self._send_json(200, resp)
                except Exception as exc:
                    self._send_json(400, {'ok': False, 'error': str(exc)})
                return

            if path == '/api/upload_attachment':
                if not can_edit:
                    self._send_json(403, {'ok': False, 'error': '当前为只读模式，无法上传附件'})
                    return
                try:
                    lib_id = body['lib_id']
                    target_kind = body.get('target_kind', 'reaction')
                    target_id = int(body['target_id'])
                    filename = Path(body.get('filename') or 'attachment.bin').name
                    data_b64 = body.get('data_b64', '')
                    raw = base64.b64decode(data_b64)
                    reg = load_registry(cfg_path)
                    lib = _web_library(reg, lib_id, self._is_local())
                    if lib.get('mode') == 'remote_web':
                        rw = lib['remote_web']
                        result = _remote_web_call(rw, '/api/upload_attachment',
                                                  {**body, 'lib_id': rw['remote_lib_id']}, timeout=120)
                        self._send_json(200, result)
                        return
                    nmr_dir = (reg.get('nmr_library_dir') or '').strip() or None
                    att_dir = (reg.get('attachments_dir') or '').strip() or None
                    with tempfile.TemporaryDirectory(prefix='msdb_up_') as td:
                        tmp_f = Path(td) / filename
                        tmp_f.write_bytes(raw)
                        with closing(open_db(Path(lib['db_path']), lib['id'])) as con:
                            if target_kind == 'reagent':
                                att = add_reagent_attachment(con, Path(lib['db_path']), target_id, tmp_f, copy_into_store=True, nmr_library_dir=nmr_dir, attachments_dir=att_dir)
                            else:
                                att = add_reaction_attachment(con, Path(lib['db_path']), target_id, tmp_f, copy_into_store=True, nmr_library_dir=nmr_dir, attachments_dir=att_dir)
                    self._send_json(200, {'ok': True, 'attachment': att})
                except Exception as exc:
                    self._send_json(400, {'ok': False, 'error': str(exc)})
                return

            if path == '/api/import_upload':
                if not can_edit:
                    self._send_json(403, {'ok': False, 'error': '当前为只读模式，无法导入'})
                    return
                try:
                    lib_id = body['lib_id']
                    filename = Path(body.get('filename') or 'import.xlsx').name
                    raw = base64.b64decode(body.get('data_b64', ''))
                    dedupe = bool(body.get('dedupe', True))
                    reg = load_registry(cfg_path)
                    lib = _web_library(reg, lib_id, self._is_local())
                    actor = os.environ.get('USERNAME') or 'web'
                    with tempfile.TemporaryDirectory(prefix='msdb_imp_') as td:
                        tmp_f = Path(td) / filename
                        tmp_f.write_bytes(raw)
                        with closing(open_db(Path(lib['db_path']), lib['id'])) as con:
                            res = import_reagents_file(con, tmp_f, actor=actor, dedupe=dedupe)
                    self._send_json(200, {'ok': True, **res})
                except Exception as exc:
                    self._send_json(400, {'ok': False, 'error': str(exc)})
                return

            self._send_json(404, {'ok': False, 'error': 'not found'})

    class ReusableThreadingHTTPServer(ThreadingHTTPServer):
        allow_reuse_address = True
        daemon_threads = True

    httpd = ReusableThreadingHTTPServer((host, int(port)), WebAppHandler)
    actual_port = httpd.server_address[1]
    udp_stop = threading.Event()

    def _web_udp_responder() -> None:
        sock = None
        try:
            sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
            sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
            sock.bind(('0.0.0.0', WEB_UDP_DISCOVERY_PORT))
            sock.settimeout(0.6)
            while not udp_stop.is_set():
                try:
                    pkt, addr = sock.recvfrom(512)
                    if pkt.startswith(UDP_MAGIC):
                        beacon = _build_web_app_beacon(cfg_path, actual_port)
                        if beacon.get('lan_enabled') and int(beacon.get('library_count') or 0) > 0:
                            payload = json.dumps(beacon, ensure_ascii=False).encode('utf-8')
                            sock.sendto(WEB_UDP_OFFER_PREFIX + payload, addr)
                except socket.timeout:
                    continue
                except Exception:
                    break
        except Exception:
            pass
        finally:
            if sock is not None:
                try:
                    sock.close()
                except Exception:
                    pass

    if not _is_local_addr(host):
        threading.Thread(target=_web_udp_responder, daemon=True).start()

    print(json.dumps({
        'ok': True,
        'mode': 'web_app',
        'port': actual_port,
        'local_url': f'http://127.0.0.1:{actual_port}',
        'lan_url': f'http://{get_local_lan_ip()}:{actual_port}',
    }, ensure_ascii=False), flush=True)
    try:
        httpd.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        udp_stop.set()
        httpd.server_close()
    return 0


def run_worker(cfg_path: Optional[Path] = None) -> None:
    """Persistent JSON-lines stdin/stdout worker for DatabaseWorkspace.exe."""
    for raw_line in sys.stdin:
        line = raw_line.strip()
        if not line:
            continue
        try:
            req = json.loads(line)
            if req.get('op') == 'quit':
                sys.stdout.write(json.dumps({'ok': True}) + '\n')
                sys.stdout.flush()
                break
            resp = handle_request(req, cfg_path)
        except Exception as exc:
            resp = {'ok': False, 'error': str(exc)}
        sys.stdout.write(json.dumps(resp, ensure_ascii=False) + '\n')
        sys.stdout.flush()


def main(argv: List[str]) -> int:
    cfg = None
    if '--config' in argv:
        cfg = Path(argv[argv.index('--config') + 1])
    if '--worker' in argv:
        run_worker(cfg)
        return 0
    if '--web-app' in argv:
        host = argv[argv.index('--host') + 1] if '--host' in argv else '0.0.0.0'
        port = int(argv[argv.index('--port') + 1]) if '--port' in argv else 18680
        return run_web_app(host=host, port=port, cfg_path=cfg)
    if '--call' in argv:
        req = json.loads(argv[argv.index('--call') + 1])
        try:
            resp = handle_request(req, cfg)
        except Exception as exc:
            resp = {'ok': False, 'error': str(exc)}
        sys.stdout.write(json.dumps(resp, ensure_ascii=False))
        return 0 if resp.get('ok') else 1
    if '--serve' in argv:
        db_p = Path(argv[argv.index('--serve') + 1])
        port = int(argv[argv.index('--port') + 1]) if '--port' in argv else 18600
        group = argv[argv.index('--group') + 1] if '--group' in argv else 'MoleculeStudio'
        pw = argv[argv.index('--password') + 1] if '--password' in argv else '123456'
        ro_pw = argv[argv.index('--readonly-password') + 1] if '--readonly-password' in argv else ''
        info = HOST_MANAGER.start('cli', db_p, group, pw, ro_pw, port)
        print(json.dumps(info, ensure_ascii=False), flush=True)
        try:
            while True:
                time.sleep(1)
        except KeyboardInterrupt:
            HOST_MANAGER.stop('cli')
        return 0
    print('Usage: database_service.py --worker | --web-app [--port 18680] | --call <json> | --serve <db_path>')
    return 2


if __name__ == '__main__':
    raise SystemExit(main(sys.argv[1:]))
