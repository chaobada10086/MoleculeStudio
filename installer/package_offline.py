"""Append a unified, integrity-checked application payload to the offline installer."""
import argparse
import hashlib
import json
import os
import shutil
import tempfile
import sys
from pathlib import Path
from zipfile import ZIP_DEFLATED, ZipFile


sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from runtime_payload import development_file, redundant_files


def package(stub, app, output, version):
    if output.exists():
        raise FileExistsError(output)
    if not (app / "MoleculeStudio.exe").is_file():
        raise ValueError("Application directory has no MoleculeStudio.exe")
    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output.parent) as tmp:
        archive = Path(tmp) / output.name
        shutil.copyfile(stub, archive)
        manifest = {"version": version, "package": "Core", "files": {}}
        with ZipFile(archive, "a", compression=ZIP_DEFLATED, compresslevel=6) as zip_file:
            files = sorted(p for p in app.rglob("*") if p.is_file())
            omit = redundant_files(p.relative_to(app).as_posix() for p in files)
            for path in files:
                name = path.relative_to(app).as_posix()
                if name == "MANIFEST-Core.json" or name in omit or development_file(path.relative_to(app).parts):
                    continue
                digest = hashlib.sha256()
                size = 0
                with path.open("rb") as source, zip_file.open("MoleculeStudio/" + name, "w") as dest:
                    for chunk in iter(lambda: source.read(1024 * 1024), b""):
                        digest.update(chunk)
                        dest.write(chunk)
                        size += len(chunk)
                manifest["files"][name] = {"bytes": size, "sha256": digest.hexdigest()}
            zip_file.writestr("MoleculeStudio/MANIFEST-Core.json", json.dumps(manifest, ensure_ascii=False))
        os.rename(archive, output)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--stub", required=True, type=Path)
    parser.add_argument("--app", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    parser.add_argument("--version", required=True)
    args = parser.parse_args()
    package(args.stub, args.app, args.output, args.version)
