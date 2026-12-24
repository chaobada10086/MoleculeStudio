"""Build and run the standalone formula check against engine objects, and compare with MoleculeStudio.exe --formula-check."""
import argparse
import json
from pathlib import Path
import subprocess
import tempfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path)
    parser.add_argument("--compiler", default="g++")
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[2]
    build_dir = args.build.resolve()
    engine = build_dir / "engine"
    state = engine / "build_state.json"
    if not state.is_file():
        raise SystemExit("Missing build_state.json. Build MoleculeStudio first.")
    sources = json.loads(state.read_text(encoding="utf-8"))
    objects = [engine / (name.replace("/", "_") + ".o") for name in sources]
    if not objects or not all(obj.is_file() for obj in objects):
        raise SystemExit("Incomplete engine build. Rebuild before running the check.")
    libs = (
        "usp10 ws2_32 opengl32 glu32 gdiplus gdi32 user32 comdlg32 comctl32 "
        "shell32 ole32 oleaut32 uuid imm32 crypt32 version cabinet d3d11 dxgi d3dcompiler"
    )
    with tempfile.TemporaryDirectory(prefix="ms-formula-") as tmp:
        tmp_path = Path(tmp)
        standalone = tmp_path / "check_formula.exe"
        subprocess.run(
            [
                args.compiler,
                "-std=c++11",
                "-static",
                "-I",
                root / "engine",
                "-I",
                root / "studio",
                Path(__file__).with_name("check_formula.cpp").resolve(),
                *objects,
                *("-l" + lib for lib in libs.split()),
                "-o",
                standalone,
            ],
            cwd=tmp,
            check=True,
        )
        rep_standalone = tmp_path / "standalone.txt"
        r1 = subprocess.run([standalone, str(rep_standalone)], cwd=tmp, check=True, timeout=60)
        text1 = rep_standalone.read_text(encoding="utf-8").strip()

        app_exe = build_dir / "MoleculeStudio.exe"
        if app_exe.is_file():
            rep_app = tmp_path / "app.txt"
            r2 = subprocess.run([app_exe, "--formula-check", str(rep_app)], cwd=tmp, check=True, timeout=60)
            text2 = rep_app.read_text(encoding="utf-8").strip()
            if r1.returncode != r2.returncode or text1 != text2:
                raise SystemExit(
                    f"Mismatch between standalone ({r1.returncode}, {text1!r}) and app ({r2.returncode}, {text2!r})"
                )
            print(f"PARITY PASS: {text1}")
        else:
            print(f"STANDALONE PASS: {text1}")


if __name__ == "__main__":
    main()
