"""Check local model and dictionary inputs, optionally importing from another studio directory."""
import argparse
import hashlib
from pathlib import Path

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, help="directory containing trusted build inputs")
    args = parser.parse_args()
    studio = Path(__file__).resolve().parents[1]
    manifest = Path(__file__).with_name("build_inputs.sha256")
    pending = []
    errors = []
    for line in manifest.read_text(encoding="ascii").splitlines():
        digest, name = line.split("  ", 1)
        target = studio / name
        if not target.resolve().is_relative_to(studio):
            raise SystemExit(f"Invalid input path: {name}")
        source = args.source / name if args.source and not target.exists() else target
        data = source.read_bytes() if source.is_file() else None
        if data is None or hashlib.sha256(data).hexdigest() != digest:
            errors.append(f"Missing or mismatched: {source}")
        elif not target.exists():
            pending.append((data, target))
    if errors:
        raise SystemExit("\n".join(errors))
    for data, target in pending:
        target.parent.mkdir(parents=True, exist_ok=True)
        with target.open("xb") as out:
            out.write(data)
    print(f"Verified build inputs, imported {len(pending)} files.")

if __name__ == "__main__":
    main()
