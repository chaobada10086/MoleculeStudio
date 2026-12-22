"""Optional native OCSR geometry. Source checkouts can run without the DLL."""
import ctypes as ct
import os
from pathlib import Path
import numpy as np


def _load():
    if os.name != 'nt' or os.getenv('MOLECULE_STUDIO_OCSR_PYTHON') == '1':
        return None
    try:
        dll = ct.CDLL(str(Path(__file__).resolve().with_name('OcsrGeometry.dll')))
        fn = dll.ocsr_bonds_v1
        join = dll.ocsr_join_v1
    except (OSError, AttributeError):
        return None
    ptr, integer = ct.c_void_p, ct.c_int
    fn.argtypes = [ptr, ptr, ptr, integer, ptr, integer, integer, ct.c_double,
                   ptr, integer, ptr, ptr, ptr]
    fn.restype = integer
    join.argtypes = [ptr, ptr, integer, ct.c_double, ptr]
    join.restype = integer
    return fn, join


_bonds, _join = _load() or (None, None)


def native_join(lines, length, L):
    n = len(lines)
    if (_join is None or not 0 < n <= 8000 or lines.shape != (n,2,2)
            or length.shape != (n,) or lines.dtype != np.float64 or length.dtype != np.float64):
        return None
    # Own both writable buffers so a failed call cannot alter fallback inputs.
    lines, length = lines.copy(), length.copy()
    active = np.ones(n, dtype=np.uint8)
    if _join(lines.ctypes.data, length.ctypes.data, n, L, active.ctypes.data):
        return None
    keep = active.view(bool)
    return lines[keep], length[keep]


def native_bonds(lines, length, L, mask, labels):
    if _bonds is None:
        return None
    n, fixed = len(lines), len(labels)
    if not 0 < n <= 8000 or fixed > 32000 or lines.shape != (n, 2, 2) or length.shape != (n,):
        return None
    lines = np.ascontiguousarray(lines, dtype=np.float64)
    length = np.ascontiguousarray(length, dtype=np.float64)
    mask = np.ascontiguousarray(mask, dtype=np.uint8)
    h, w = mask.shape
    if not np.isfinite(lines).all() or np.max(np.abs(lines)) > max(h,w)+1:
        return None
    if not np.all((length > .31*L) & (length < 1.75*L)):
        return None
    rank = np.argsort(-length).astype(np.int32)
    rows = np.array([(p[0], p[1], size, ch in ('Cl','Br'))
                     for p,ch,size,_ in labels], dtype=np.float64)
    xy = np.empty((fixed+2*n, 2), np.float64)
    pairs = np.empty((n, 3), np.int32)
    vertices = ct.c_int()
    count = _bonds(lines.ctypes.data, length.ctypes.data, rank.ctypes.data, n,
                   mask.ctypes.data, w, h, L, rows.ctypes.data, fixed,
                   xy.ctypes.data, pairs.ctypes.data, ct.byref(vertices))
    if count < 0:
        return None
    if not count:
        raise ValueError('未找到可识别的化学键')
    coords = [row[0] for row in labels] + list(xy[fixed:vertices.value].copy())
    symbols = [row[1] for row in labels] + ['C']*(vertices.value-fixed)
    edges = {}
    for a,b,order in pairs[:count].tolist():
        if a != b:
            key = (min(a,b), max(a,b))
            edges[key] = max(order, edges.get(key,0))
    return coords, symbols, edges
