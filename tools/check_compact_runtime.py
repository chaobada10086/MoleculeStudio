"""Compare desktop Core naming and three NMR outputs using each package's own Python."""
import argparse
from pathlib import Path
import subprocess
import sys
import tempfile


def sample(output):
    import json
    import random
    sys.path.insert(0, str(Path.cwd()))
    import chemistry_open
    chemistry_open.check_core_runtime()
    import numpy
    import torch
    from rdkit import Chem

    random.seed(42)
    numpy.random.seed(42)
    torch.manual_seed(42)
    results = {n: chemistry_open.predict_ml_nmr(Chem.MolFromSmiles('CCF'), n)
               for n in ('1H', '13C', '19F')}
    output.write_text(json.dumps(results, ensure_ascii=False, sort_keys=True), encoding='utf8')


def compare(before, after):
    with tempfile.TemporaryDirectory() as temp:
        outputs = []
        for index, folder in enumerate((before, after)):
            target = Path(temp) / f"{index}.json"
            python = folder.resolve() / "chemistry_python/python.exe"
            subprocess.run([python, '-E', '-s', '-B', '-X', 'utf8', Path(__file__).resolve(),
                            '--sample', target], cwd=folder, check=True, timeout=240)
            outputs.append(target.read_bytes())
        if outputs[0] != outputs[1]:
            raise SystemExit("NMR result mismatch")
        print("Core checks and 1H/13C/19F comparison passed")


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "--sample":
        sample(Path(sys.argv[2]))
    else:
        parser = argparse.ArgumentParser(description=__doc__)
        parser.add_argument('before', type=Path)
        parser.add_argument('after', type=Path)
        args = parser.parse_args()
        compare(args.before, args.after)
