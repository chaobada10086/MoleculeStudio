"""Regression tests for ZIP, Store and offline runtime filtering."""
import hashlib
import json
from pathlib import Path
import tempfile
import unittest
import zipfile

from repack_portable import repack
from runtime_payload import development_file, redundant_files


class PayloadTests(unittest.TestCase):
    def setUp(self):
        self.site = "chemistry_python/Lib/site-packages/"
        self.nmr = "chemistry_runtime/nmr-ml-site/"
        self.files = {
            "chemistry_python/python310.dll", self.nmr + "csp5/api.py",
            self.nmr + "scipy/_lib/_ccallback_c.cp312-win_amd64.pyd",
            self.nmr + "scipy.libs/old.dll", self.nmr + "scipy-1.15.3.dist-info/LICENSE.txt",
            self.nmr + "csp5/models/CSP5q-13C/best_model.pt", "legal/Core/third-party-sources/archive.zip",
            self.nmr + "pyarrow/lib.cp312-win_amd64.pyd",
        }

    def test_require_matching_interpreter_and_replacement(self):
        omit = redundant_files(self.files)
        self.assertEqual(omit, {self.nmr + "pyarrow/lib.cp312-win_amd64.pyd"})
        self.files.add(self.site + "scipy/_lib/_ccallback_c.cp310-win_amd64.pyd")
        self.assertEqual(redundant_files(self.files) - omit, {
            self.nmr + "scipy/_lib/_ccallback_c.cp312-win_amd64.pyd", self.nmr + "scipy.libs/old.dll"})
        self.files.add("chemistry_python/python312.dll")
        self.assertFalse(redundant_files(self.files))

    def test_keep_mixed_abi_and_unique_modules(self):
        self.files.update({self.nmr + "pyarrow/lib.cp310-win_amd64.pyd", self.nmr + "sympy/__init__.py"})
        self.assertFalse(redundant_files(self.files))
        self.files.add(self.site + "sympy/__init__.py")
        self.assertEqual(redundant_files(self.files), {self.nmr + "sympy/__init__.py"})

    def test_scoped_build_artifacts(self):
        for name in ("symbols/abcd/MoleculeStudio.exe", "engine/file.cpp.o", "studio.o", "MoleculeStudio.exe.debug"):
            self.assertTrue(development_file(name.split("/")))
        for name in ("MoleculeStudio.exe", "legal/Core/engine/file.cpp.o", "chemistry_runtime/java/bin/java.exe"):
            self.assertFalse(development_file(name.split("/")))

    def test_offline_release_and_store(self):
        import importlib.util
        from package_release import package
        from package_store import stage_component
        spec = importlib.util.spec_from_file_location(
            "offline", Path(__file__).resolve().parents[1] / "installer/package_offline.py")
        offline = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(offline)
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            app = root / "Core/MoleculeStudio"
            files = self.files | {"MoleculeStudio.exe", "engine/main.o"}
            wanted = files - redundant_files(files) - {"engine/main.o"}
            for name in files:
                path = app / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(b"sample")
            stub = root / "stub.exe"
            stub.write_bytes(b"MZ")
            offline.package(stub, app, root / "setup.exe", "fixture")
            result = package(root, root, "fixture", "Core")
            for archive in (root / "setup.exe", root / result["file"]):
                with zipfile.ZipFile(archive) as z:
                    manifest = json.loads(z.read("MoleculeStudio/MANIFEST-Core.json"))
                    self.assertEqual(set(manifest["files"]), wanted)
                written, skipped = stage_component(archive, root / ("stage-" + archive.stem), "Core", [], False)
                self.assertEqual((written, skipped), (len(wanted), 0))

    def test_compact_manifest_and_overlay(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            exe = root / "MoleculeStudio.exe"
            exe.write_bytes(b"new exe")
            old, new = root / "old.zip", root / "new.zip"
            files = self.files | {"studio.o", exe.name, "ocsr_geometry.py", "ai_dsh.py"}
            manifest = {"version": "fixture", "package": "Core", "files": {}}
            with zipfile.ZipFile(old, "w") as z:
                for name in files:
                    z.writestr("MoleculeStudio/" + name, b"old")
                    manifest["files"][name] = {"bytes": 3, "sha256": hashlib.sha256(b"old").hexdigest()}
                z.writestr("MoleculeStudio/MANIFEST-Core.json", json.dumps(manifest))
            (root / "OcsrGeometry.dll").write_bytes(b"dll")
            with self.assertRaises(FileNotFoundError):
                repack(old, exe, new, compact=True)
            for name in ("ocsr_geometry.py", "ocsr_native.py"):
                (root / name).write_bytes(b"new")
            repack(old, exe, new, compact=True)
            with zipfile.ZipFile(new) as z:
                actual = json.loads(z.read("MoleculeStudio/MANIFEST-Core.json"))["files"]
                self.assertEqual(set(actual), (files - redundant_files(files) - {"studio.o"})
                                 | {"OcsrGeometry.dll", "ocsr_native.py"})
                self.assertEqual(z.read("MoleculeStudio/ocsr_geometry.py"), b"new")
                for name, info in actual.items():
                    data = z.read("MoleculeStudio/" + name)
                    self.assertEqual(info, {"bytes": len(data), "sha256": hashlib.sha256(data).hexdigest()})


if __name__ == "__main__":
    unittest.main()
