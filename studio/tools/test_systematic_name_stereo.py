"""Regression for stereo locants shared by a parent and a bracketed substituent."""
import sys
from pathlib import Path
import unittest
from unittest.mock import patch

studio = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(studio))
import chemistry_open as backend
from rdkit import Chem


class SystematicNameStereo(unittest.TestCase):
    def test_stereo_roundtrip(self):
        examples = [
            # Parent and substituent both have a centre numbered 2.
            ('C[C@H](O)CO[C@@H](C)[C@H](C)O', '3-(2-hydroxypropoxy)butan-2-ol'),
            # The drawing specifies only one of three possible centres.
            ('CC(O)COC(C)[C@H](C)O', '3-(2-hydroxypropoxy)butan-2-ol'),
            # The same parent has both tetrahedral and double-bond stereo.
            ('F/C=C/[C@H](O)C', '4-fluorobut-3-en-2-ol'),
        ]
        runtime = studio.parent / 'out/Studio/chemistry_runtime'
        with patch.object(backend, 'RUNTIME', runtime):
            for smiles, base in examples:
                with self.subTest(smiles=smiles):
                    mol = Chem.MolFromSmiles(smiles)
                    with patch.object(backend, 'systematic_name_candidates', return_value=[base]):
                        name = backend.systematic_name(mol)
                    self.assertEqual(backend.identity(backend.name_molecule(name)), backend.identity(mol))


if __name__ == '__main__':
    unittest.main()
