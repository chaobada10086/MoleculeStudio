"""Rebuild a Windows portable ZIP from its runtime, a matching Studio build and the existing guides."""
import argparse
from pathlib import Path, PurePosixPath
import shutil
from tempfile import NamedTemporaryFile
import zipfile

from portable_payload import portable_launcher, retired_payload


def repack(previous, executable, output):
    prefix = "MoleculeStudio/"
    build = executable.parent
    with NamedTemporaryFile(dir=output.parent, delete=False, suffix=".zip") as tmp:
        temp = Path(tmp.name)
    try:
        with zipfile.ZipFile(previous) as old, zipfile.ZipFile(temp, "w", zipfile.ZIP_DEFLATED, compresslevel=6) as new:
            names = set(old.namelist())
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
                if retired_payload(name):
                    continue
                if shared_torch and name.startswith(("chemistry_runtime/nmr-ml-site/torch/", "chemistry_runtime/nmr-ml-site/torch-")):
                    continue
                launcher = portable_launcher(name)
                if launcher is not None:
                    new.writestr(item.filename, launcher)
                elif name == "MoleculeStudio.exe":
                    new.write(executable, item.filename)
                elif len(path.parts) == 1 and (path.suffix == ".py" or name == "AI 使用说明.md") and (build/name).is_file():
                    new.write(build/name, item.filename)
                else:
                    with old.open(item) as source, new.open(item.filename, "w", force_zip64=item.file_size >= 2**30) as target:
                        shutil.copyfileobj(source, target, 1024*1024)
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
    args = parser.parse_args()
    repack(args.previous, args.executable, args.output)
