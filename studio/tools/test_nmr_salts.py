"""NMR input selection for a single organic ion with counterions."""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import chemistry_open as backend
from rdkit import Chem
from rdkit.Chem import rdMolDescriptors


class NmrSalts(unittest.TestCase):
    def sample(self, smiles):
        return backend.nmr_sample(smiles, 'chemical/x-daylight-smiles')

    def test_phosphonium_bromide(self):
        main, salt = self.sample('[Br-].CCC(=O)c1cc(C(=O)c2ccccc2)ccc1[P+](c1ccccc1)(c1ccccc1)c1ccccc1')
        self.assertEqual(rdMolDescriptors.CalcMolFormula(salt), 'C34H28BrO2P')
        self.assertEqual(rdMolDescriptors.CalcMolFormula(main), 'C34H28O2P+')

    def test_charge_balance_and_covalent_halogen(self):
        main, _ = self.sample('[Br-].C[N+](C)(C)CC[N+](C)(C)C.[Br-]')
        self.assertEqual(Chem.GetFormalCharge(main), 2)
        main, _ = self.sample('[Ca+2].[O-]C(=O)CC(=O)[O-]')
        self.assertEqual(Chem.GetFormalCharge(main), -2)
        main, salt = self.sample('CCBr')
        self.assertIsNone(salt)
        self.assertEqual(backend.identity(main), 'CCBr')

    def test_mixtures_are_rejected(self):
        for smiles in ('CC.CCO', 'CC.[Br-]', 'CC(=O)[O-].[Na+].CO',
                       'C[N+](C)(C)C.[Br-].[Br-]', 'C[N+](C)(C)C.[Br-].[Na+].[Cl-]'):
            with self.subTest(smiles=smiles), self.assertRaisesRegex(ValueError, '多个组分'):
                self.sample(smiles)


if __name__ == '__main__':
    unittest.main()
