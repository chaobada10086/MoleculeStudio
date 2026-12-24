"""Package four pre-audited staging directories into the published component ZIPs.

Staging layout (never package a live installation):

    staging/Core/MoleculeStudio/**
    staging/AIBasic/MoleculeStudio/**
    staging/AIAdvanced/MoleculeStudio/ai/** + ai_plugins/** + ai_dsh.py/dsh_proxy.py + legal/AI/**
    staging/OCSR/MoleculeStudio/**

Rules:
  * every ZIP keeps the single MoleculeStudio/ root and the same version string
  * AIAdvanced contains the DSH runtime, its launchers, drawing plugins and their legal/AI/** materials
  * AIBasic must not contain MoleculeStudio/ai/**, ai_plugins/** or the DSH launchers (use tools/split_ai_package.py)
  * known build-only PyTorch files and AI regression scripts are omitted
  * each package gets its own MANIFEST-<Component>.json regenerated from the files
  * sensitive/private file scan and per-file SHA-256 are unchanged
  * every output ZIP is re-opened and its CRC checked before reporting
"""
from pathlib import Path
import argparse
import concurrent.futures
import hashlib
import json
import zipfile
from audit_release import audit
from runtime_payload import development_file, redundant_files

COMPONENTS = ('Core', 'AIBasic', 'AIAdvanced', 'OCSR')
SUFFIX = {
    'Core': 'Core-win64',
    'AIBasic': 'AIBasic-addon-win64',
    'AIAdvanced': 'AIAdvanced-addon-win64',
    'OCSR': 'OCSR-addon-win64',
}
REQUIRES = {
    'Core': [],
    'AIBasic': ['Core'],
    'AIAdvanced': ['AIBasic'],
    'OCSR': ['Core'],
}


def digest(p):
    with p.open('rb') as f:
        if hasattr(hashlib, 'file_digest'):
            return hashlib.file_digest(f, 'sha256').hexdigest()
        h = hashlib.sha256()
        for chunk in iter(lambda: f.read(1024 * 1024), b''):
            h.update(chunk)
        return h.hexdigest()


def validate_layout(base, kind):
    if kind not in ('AIAdvanced', 'AIBasic'):
        return
    advanced_dirs = ('ai/', 'ai_plugins/')
    advanced_launchers = {'ai_dsh.py', 'dsh_proxy.py'}
    for path in base.rglob('*'):
        if not path.is_file():
            continue
        rel = path.relative_to(base).as_posix()
        advanced = rel.startswith(advanced_dirs) or rel in advanced_launchers
        if kind == 'AIAdvanced' and not (advanced or rel.startswith('legal/AI/') or rel == 'MANIFEST-AIAdvanced.json'):
            raise RuntimeError('AIAdvanced staging contains a file outside DSH/plugin scope: ' + rel)
        if kind == 'AIBasic' and advanced:
            raise RuntimeError('AIBasic staging contains DSH/plugin files; split the AI package first')


def package(staging, out, version, kind):
    base = staging / kind / 'MoleculeStudio'
    if not base.is_dir():
        raise RuntimeError('missing staging directory: ' + str(base))
    result = audit(base)
    if result['findings']:
        raise RuntimeError(json.dumps(result))
    validate_layout(base, kind)
    files = sorted(p for p in base.rglob('*') if p.is_file() and p.name != 'MANIFEST-' + kind + '.json'
                   and not development_file(p.relative_to(base).parts))
    omit = redundant_files(p.relative_to(base).as_posix() for p in files)
    files = [p for p in files if p.relative_to(base).as_posix() not in omit]
    manifest = {
        'version': version,
        'package': kind,
        'files': {p.relative_to(base).as_posix(): {'bytes': p.stat().st_size, 'sha256': digest(p)} for p in files},
    }
    mp = base / ('MANIFEST-' + kind + '.json')
    mp.write_text(json.dumps(manifest, ensure_ascii=False, indent=2), encoding='utf8')
    files.append(mp)
    target = out / ('MoleculeStudio-' + version + '-' + SUFFIX[kind] + '.zip')
    with zipfile.ZipFile(target, 'w', zipfile.ZIP_DEFLATED, compresslevel=6, allowZip64=True) as z:
        for p in files:
            stored = p.name.endswith(('.zip', '.gz', '.xz', '.bz2', '.7z'))
            z.write(p, 'MoleculeStudio/' + p.relative_to(base).as_posix(),
                    compress_type=zipfile.ZIP_STORED if stored else zipfile.ZIP_DEFLATED)
    with zipfile.ZipFile(target) as z:
        bad = z.testzip()
        if bad:
            raise RuntimeError('CRC failure: ' + bad)
        if len(z.namelist()) != len(files) or len(z.namelist()) != len(set(z.namelist())):
            raise RuntimeError('entry count/duplicate mismatch in ' + target.name)
    return {
        'component': kind,
        'version': version,
        'requires': REQUIRES[kind],
        'file': target.name,
        'bytes': target.stat().st_size,
        'sha256': digest(target),
        'entries': len(files),
    }


if __name__ == '__main__':
    a = argparse.ArgumentParser(description=__doc__)
    a.add_argument('--staging', type=Path, required=True)
    a.add_argument('--output', type=Path, required=True)
    a.add_argument('--version', default='0.95')
    a.add_argument('--components', default=','.join(COMPONENTS),
                   help='comma separated subset for partial rebuilds (default: all four)')
    args = a.parse_args()
    kinds = [k.strip() for k in args.components.split(',') if k.strip()]
    unknown = [k for k in kinds if k not in COMPONENTS]
    if unknown or not kinds:
        raise SystemExit('unknown components: ' + repr(unknown))
    args.output.mkdir(parents=True, exist_ok=True)
    with concurrent.futures.ThreadPoolExecutor(max_workers=len(kinds)) as pool:
        rows = list(pool.map(lambda k: package(args.staging, args.output, args.version, k), kinds))
    report = args.output.parent / 'RELEASE_CHECKSUMS.json'
    report.write_text(json.dumps(rows, ensure_ascii=False, indent=2), encoding='utf8')
    print(json.dumps(rows, ensure_ascii=False, indent=2))
