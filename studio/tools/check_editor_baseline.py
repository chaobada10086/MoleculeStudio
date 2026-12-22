"""Run the editor fixture against engine objects from a fresh DX11 build."""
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
    engine = args.build.resolve() / "engine"
    state = engine / "build_state.json"
    if not state.is_file():
        raise SystemExit("Missing build_state.json. Build MoleculeStudio first.")
    sources = json.loads(state.read_text(encoding="utf-8"))
    objects = [engine / (name.replace("/", "_") + ".o") for name in sources]
    if not objects or not all(obj.is_file() for obj in objects):
        raise SystemExit("Incomplete engine build. Rebuild before running the fixture.")
    libs = ("usp10 ws2_32 opengl32 glu32 gdiplus gdi32 user32 comdlg32 comctl32 "
            "shell32 ole32 oleaut32 uuid imm32 crypt32 version cabinet d3d11 dxgi d3dcompiler")
    with tempfile.TemporaryDirectory(prefix="ms-editor-") as tmp:
        exe = Path(tmp) / "fixture.exe"
        subprocess.run([args.compiler, "-std=c++11", "-static", "-I", root / "engine",
                        "-I", root / "studio", Path(__file__).with_name("editor_baseline.cpp").resolve(),
                        *objects, *("-l" + lib for lib in libs.split()), "-o", exe],
                       cwd=tmp, check=True)
        subprocess.run([exe], cwd=tmp, check=True, timeout=60)

if __name__ == "__main__":
    main()
