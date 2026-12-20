"""Run the desktop interaction checks against one exact build, using isolated fixtures."""
import argparse
import math
import os
from pathlib import Path
import re
import subprocess
import tempfile

SCENARIOS = ("hover", "drag", "toolbar_hover_20", "text_buttons_60", "tabs_60")
RIBBON = SCENARIOS[2:]


def validate(report):
    rows = {}
    for line in report.splitlines():
        key, _, fields = line.partition(" ")
        if key in SCENARIOS or key == "deferred":
            rows[key] = dict(field.split("=", 1) for field in fields.split())
    failures = []
    if rows.get("deferred") != {"during": "0", "after": "1"}:
        failures.append("100 refresh requests must coalesce to one after motion")
    size = re.search(r"size=(\d+)x(\d+) dpi=([\d.]+)", report)
    if not size:
        return ["missing viewport metrics"]
    width, _, dpi = map(float, size.groups())
    for name in SCENARIOS:
        try:
            row = rows[name]
            count = int(row["samples"])
            if count != (20 if name == "toolbar_hover_20" else 60):
                raise ValueError("unexpected sample count")
            for metric in ("syncs", "rebuilds", "formulas", "changed"):
                if int(row[metric]):
                    failures.append(f"{name}: {metric}={row[metric]}")
            canvas = int(row["canvas_paints"])
            shell = int(row["shell_paints"])
            if name in RIBBON:
                if canvas:
                    failures.append(f"{name}: repainted canvas {canvas} times")
                if int(row["hover_changes"]) < count // 2 or shell < count // 2:
                    failures.append(f"{name}: too few real hover transitions")
                # At 100% DPI the expanded ribbon is over 100 logical pixels tall.
                if int(row["ribbon_pixels"]) >= count * width * 90 * dpi:
                    failures.append(f"{name}: repeated full-width ribbon painting")
            else:
                if shell:
                    failures.append(f"{name}: repainted shell {shell} times")
                if name == "drag" and int(row["backgrounds"]) > 1:
                    failures.append("drag: static background rebuilt more than once")
                if name == "drag" and int(row["previews"]) < count // 2:
                    failures.append("drag: marquee fast path was bypassed")
                if name == "drag" and canvas < count // 2:
                    failures.append("drag: missing preview frames")
            ms = float(row["total_ms"]) / count
            if not math.isfinite(ms) or ms < 0:
                raise ValueError("invalid duration")
            if ms > 16.67:
                print(f"Timing warning: {name} {ms:.2f} ms/sample; profile on an idle desktop.")
        except (KeyError, ValueError) as exc:
            failures.append(f"{name}: invalid metrics ({exc})")
    return failures


def launch(exe, mode, target, **settings):
    startup = subprocess.STARTUPINFO()
    startup.dwFlags |= subprocess.STARTF_USESHOWWINDOW
    startup.wShowWindow = subprocess.SW_HIDE
    env = {k: v for k, v in os.environ.items()
           if not (k.startswith("MOLECULE_STUDIO_") and k.endswith(("_CHECK", "_LEGACY", "_FILE")))}
    env.update(settings)
    result = subprocess.run([str(exe), mode, str(target)], cwd=exe.parent, env=env,
                            startupinfo=startup, timeout=180)
    if result.returncode:
        error = target / "failure.txt"
        if not error.exists():
            error = target / "error.txt"
        detail = error.read_text(encoding="utf8", errors="replace") if error.exists() else ""
        raise SystemExit(f"{mode} exited with {result.returncode}: {detail}")


def check(exe, extended=False):
    with tempfile.TemporaryDirectory(prefix="studio-motion-") as tmp:
        root = Path(tmp)
        report = root / "motion.txt"
        launch(exe, "--bench", report)
        text = report.read_text(encoding="utf8", errors="replace")
        print(text, end="")
        problems = validate(text)
        if problems:
            raise SystemExit("Interaction regression:\n" + "\n".join(problems))
        if extended:
            for label, mode, settings, marker in (
                ("move", "--text-wrap-check", {"MOLECULE_STUDIO_MOVE_CHECK": "1"}, "move-check.txt"),
                ("insert", "--text-wrap-check", {"MOLECULE_STUDIO_INSERT_CHECK": "1"}, "insertion-performance.txt"),
                ("text", "--text-extend-check", {}, "nitro-input-check.json"),
                ("preview", "--drag-preview-check", {}, None),
                ("fixed", "--fixed-drag-check", {}, None),
            ):
                folder = root / label
                folder.mkdir()
                launch(exe, mode, folder, **settings)
                if marker:
                    output = (folder / marker).read_text(encoding="utf8")
                    print(output)
                    if label in ("move", "insert") and not output.strip().endswith("passed"):
                        raise SystemExit(f"{label} did not finish")
                    if label == "text" and not (folder / "continuous-text.ok").exists():
                        raise SystemExit("missing continuous insertion result")
                print(f"{label} passed")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("exe", type=Path)
    parser.add_argument("--extended", action="store_true")
    args = parser.parse_args()
    check(args.exe.resolve(strict=True), args.extended)

