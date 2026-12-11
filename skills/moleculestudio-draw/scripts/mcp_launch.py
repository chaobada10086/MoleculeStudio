"""Resolve a MoleculeStudio installation for an external stdio client."""
import configparser
import hashlib
import os
from pathlib import Path
import re
import runpy
import shutil
import subprocess
import sys
import tempfile


def package_root(path):
    return next((p for p in path.parents if p.parent.name.lower() == 'windowsapps'), None)


def copy_path(path):
    # Native extension filenames can exceed MAX_PATH when nested under a package.
    value = str(path.absolute())
    if os.name != 'nt' or value.startswith('\\\\?\\'):
        return value
    return '\\\\?\\UNC\\' + value[2:] if value.startswith('\\\\') else '\\\\?\\' + value


def probe(python):
    try:
        subprocess.run([str(python), '-I', '-c', 'import rdkit.Chem, cv2'],
                       check=True, capture_output=True, timeout=30)
    except (OSError, subprocess.SubprocessError) as exc:
        details = (getattr(exc, 'stderr', b'') or b'').decode(errors='replace').strip()
        raise ValueError(f'化学运行时无法加载 RDKit 或 OpenCV：{python}\n{details or exc}') from exc


def chemistry_python(app):
    config = app / 'chemistry_backend.ini'
    candidates = []
    external = []
    if config.is_file():
        parser = configparser.ConfigParser(interpolation=None)
        raw = config.read_bytes()
        parser.read_string(raw.decode('utf-16' if raw.startswith((b'\xff\xfe', b'\xfe\xff')) else 'utf-8-sig'))
        for key in ('ChemistryPython', 'Python'):
            value = parser.get('Backend', key, fallback='')
            if value:
                configured = Path(value)
                if configured.is_absolute():
                    external.append(configured)
                else:
                    candidates.append(app / configured)
    candidates.extend([app / 'chemistry_python/python.exe', app / 'python/python.exe'])
    candidates.extend(external)
    source = next((p.resolve() for p in candidates if p.is_file()), None)
    if source is None:
        raise ValueError(f'安装目录缺少化学运行时：{app}')
    package = package_root(source)
    if package is None:
        return source

    # Copy the entire embedded distribution, including .pyd modules and nested DLLs.
    version_key = hashlib.sha256(str(source).casefold().encode()).hexdigest()[:16]
    cache = Path(os.environ['LOCALAPPDATA']) / 'MoleculeStudio/MCP/runtimes'
    destination = cache / version_key
    python = destination / source.name
    if python.is_file():
        return python
    cache.mkdir(parents=True, exist_ok=True)
    print('Preparing the chemistry runtime for this package version...', file=sys.stderr)
    staged = Path(tempfile.mkdtemp(dir=cache))
    try:
        shutil.copytree(copy_path(source.parent), copy_path(staged), dirs_exist_ok=True)
        probe(staged / source.name)
        try:
            staged.rename(destination)
        except OSError:
            if not python.is_file():  # Another client may have finished the same copy.
                raise
    finally:
        if staged.exists():
            shutil.rmtree(copy_path(staged))
    return python


def current_cli(cli):
    package = package_root(cli)
    app = cli.parents[3]
    if package:
        # A package full name ends in version_arch_resource_publisherId.
        name, _, _, _, publisher = package.name.rsplit('_', 4)
        script = ("[Console]::OutputEncoding=[Text.UTF8Encoding]::new($false);"
                  "Get-AppxPackage -Name $env:MS_MCP_PACKAGE | "
                  "Where-Object PackageFamilyName -eq $env:MS_MCP_FAMILY | "
                  "Select-Object -ExpandProperty InstallLocation -First 1")
        location = subprocess.check_output(
            ['powershell.exe', '-NoProfile', '-NonInteractive', '-Command', script],
            env=dict(os.environ, MS_MCP_PACKAGE=name, MS_MCP_FAMILY=name+'_'+publisher),
            encoding='utf-8', timeout=20).strip()
        if location:
            cli = Path(location) / cli.relative_to(package)
    elif app.parent == Path(os.environ['LOCALAPPDATA']) / 'Programs':
        pattern = re.compile(r'MoleculeStudio-(\d+\.\d+\.\d+\.\d+)', re.I)
        if pattern.fullmatch(app.name):
            versions = []
            for sibling in app.parent.glob('MoleculeStudio-*'):
                version = pattern.fullmatch(sibling.name)
                entry = sibling / cli.relative_to(app)
                if version and entry.is_file() and (sibling / 'MoleculeStudio.exe').is_file():
                    versions.append((tuple(map(int, version[1].split('.'))), entry))
            if versions:
                cli = max(versions)[1]
    if not cli.is_file():
        raise ValueError('找不到绘图脚本，请在当前安装的 MoleculeStudio 中重新复制 MCP 接入命令。')
    return cli


def configuration(server):
    cli = server.with_name('draw.py')
    if not cli.is_file():
        raise ValueError(f'找不到绘图脚本：{cli}')
    python = chemistry_python(cli.parents[3])
    probe(python)
    entry = server
    if os.name == 'nt':
        directory = Path(os.environ['LOCALAPPDATA']) / 'MoleculeStudio/MCP'
        directory.mkdir(parents=True, exist_ok=True)
        entry = directory / 'mcp_launch.py'
        data = Path(__file__).read_bytes()
        if not entry.is_file() or entry.read_bytes() != data:
            with tempfile.NamedTemporaryFile(dir=directory, delete=False) as f:
                tmp = Path(f.name)
                f.write(data)
            try:
                os.replace(tmp, entry)
            finally:
                tmp.unlink(missing_ok=True)
    return {'mcpServers': {'moleculestudio': {'command': sys.executable,
            'args': list(map(str, (entry, python, cli)))}}}


if __name__ == '__main__':
    if len(sys.argv) != 3:
        raise SystemExit('Use the complete command and args from connect-mcp.ps1.')
    _, configured_python, original_cli = sys.argv
    cli = current_cli(Path(original_cli))
    python = Path(configured_python)
    if cli != Path(original_cli) or not python.is_file():
        python = chemistry_python(cli.parents[3])
    server = cli.with_name('moleculestudio_mcp.py')
    sys.path.insert(0, str(cli.parent))
    sys.argv = list(map(str, (server, python, cli)))
    runpy.run_path(str(server), run_name='__main__')
