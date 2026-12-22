"""Rebuild a Windows portable ZIP from its runtime, a matching Studio build and the existing guides."""
import argparse
import hashlib
import json
from pathlib import Path, PurePosixPath
from tempfile import NamedTemporaryFile
import zipfile

from runtime_payload import development_file, redundant_files
from portable_payload import portable_launcher, retired_payload


def repack(previous, executable, output, *, compact=False):
    prefix = "MoleculeStudio/"
    if previous.resolve() == output.resolve():
        raise ValueError("Choose a new target, separate from the source archive")
    build = executable.parent
    native = ("ocsr_geometry.py", "ocsr_native.py", "OcsrGeometry.dll")
    overlay = {}
    if compact and (build / "OcsrGeometry.dll").is_file():
        # Never mix an old wrapper with a new native ABI.
        overlay = {name: (build / name).read_bytes() for name in native}
    with NamedTemporaryFile(dir=output.parent, delete=False, suffix=".zip") as tmp:
        temp = Path(tmp.name)
    try:
        with zipfile.ZipFile(previous) as old, zipfile.ZipFile(temp, "w", zipfile.ZIP_DEFLATED, compresslevel=6) as new:
            names = set(old.namelist())
            manifest_name = prefix + "MANIFEST-Core.json"
            manifest = json.loads(old.read(manifest_name)) if manifest_name in names else None
            if compact and not manifest:
                raise ValueError("Compact mode requires a verified Core manifest")
            expected = manifest["files"] if manifest else {}
            omit = redundant_files(n[len(prefix):] for n in names if n.startswith(prefix))
            written = {}
            # Core Python must supply the CPython 3.10 Torch used by the NMR backend.
            core_site = prefix + "chemistry_python/Lib/site-packages/torch/"
            shared_torch = all(core_site + file in names for file in ("_C.cp310-win_amd64.pyd", "lib/torch_cpu.dll"))
            for item in old.infolist():
                if item.is_dir():
                    continue
                if not item.filename.startswith(prefix):
                    raise ValueError("Unexpected portable archive layout")
                name = item.filename[len(prefix):]
                path = PurePosixPath(name)
                if path.is_absolute() or ".." in path.parts or "\\" in name:
                    raise ValueError("Invalid portable entry " + name)
                if item.filename == manifest_name:
                    continue
                if name in overlay or name in omit or development_file(path.parts):
                    continue
                if not compact:
                    if retired_payload(name):
                        continue
                    if shared_torch and name.startswith(("chemistry_runtime/nmr-ml-site/torch/", "chemistry_runtime/nmr-ml-site/torch-")):
                        continue
                launcher = None if compact else portable_launcher(name)
                replacement = None
                if name == "MoleculeStudio.exe":
                    replacement = executable
                elif (not compact and len(path.parts) == 1 and (path.suffix == ".py" or name == "AI 使用说明.md")
                      and (build/name).is_file()):
                    replacement = build/name
                if launcher is not None:
                    new.writestr(item.filename, launcher)
                    written[name] = {"bytes": len(launcher), "sha256": hashlib.sha256(launcher).hexdigest()}
                    continue
                digest = hashlib.sha256()
                size = 0
                source = replacement.open("rb") if replacement else old.open(item)
                with source, new.open(item.filename, "w", force_zip64=item.file_size >= 2**30) as target:
                    for block in iter(lambda: source.read(1024 * 1024), b""):
                        target.write(block)
                        size += len(block)
                        digest.update(block)
                written[name] = {"bytes": size, "sha256": digest.hexdigest()}
                if compact and not replacement and written[name] != expected.get(name):
                    raise ValueError("Input manifest mismatch: " + name)
            if compact and ("MoleculeStudio.exe" not in written or set(expected) != {
                    n[len(prefix):] for n in names if n != manifest_name and not n.endswith("/")}):
                raise ValueError("Input archive differs from its manifest")
            for name, data in overlay.items():
                new.writestr(prefix + name, data)
                written[name] = {"bytes": len(data), "sha256": hashlib.sha256(data).hexdigest()}
            if manifest:
                manifest["files"] = written
                new.writestr(manifest_name, json.dumps(manifest, ensure_ascii=False, separators=(",", ":")))
        with zipfile.ZipFile(temp) as new:
            names = new.namelist()
            if len({n.casefold() for n in names}) != len(names) or new.testzip() is not None:
                raise ValueError("Portable ZIP verification failed")
        temp.replace(output)
    finally:
        temp.unlink(missing_ok=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("previous", "executable", "output"):
        parser.add_argument(name, type=Path)
    parser.add_argument("--compact", action="store_true",
                        help="Keep the Core payload and launchers, refreshing the executable and available native OCSR group, omitting audited redundant files")
    args = parser.parse_args()
    repack(args.previous, args.executable, args.output, compact=args.compact)
