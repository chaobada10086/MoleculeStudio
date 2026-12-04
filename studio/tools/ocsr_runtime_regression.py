"""Portable OCSR startup, diagnostics and Molfile safety regressions."""
from pathlib import Path
import os
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import ai_ocsr_bridge as bridge
import ocsr_service as service
from rdkit import Chem

class OcsrRuntime(unittest.TestCase):
    def test_bundled_python_is_preferred_even_with_old_runtime_setting(self):
        with tempfile.TemporaryDirectory() as directory:
            base = Path(directory) / "portable 带空格"
            python = base / "chemistry_python" / "python.exe"
            python.parent.mkdir(parents=True)
            python.touch()
            (base / "ocsr_service.py").touch()
            with patch.dict(os.environ, {"MOLECULE_STUDIO_OCSR_RUNTIME": "obsolete"}):
                with patch.object(bridge.subprocess, "Popen", side_effect=OSError("test launch")) as launch:
                    with self.assertRaises(bridge.OcsrServiceError):
                        with bridge.service_session(base): pass
            args = launch.call_args.args[0]
            self.assertEqual(args[0], str(python))
            self.assertNotIn("--models", args)
            self.assertNotIn("PYTHONPATH", launch.call_args.kwargs["env"])

    def test_startup_exit_reports_real_stderr_and_code(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root/'ocsr_service.py').write_text('import sys\nsys.stderr.write("missing_test_dependency\\n")\nsys.exit(7)\n', encoding='utf-8')
            with self.assertRaises(bridge.OcsrServiceError) as error:
                with bridge.service_session(root): pass
            self.assertIn('missing_test_dependency', str(error.exception))
            self.assertEqual(error.exception.diagnostics['exit_code'], 7)
            self.assertEqual(error.exception.diagnostics['stage'], 'service_startup')
            self.assertIn('missing_test_dependency', (root/'OCSRCache/last-ai-service-error.log').read_text())

    def test_startup_handshake_and_python_environment_isolation(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)/'应用 带空格'; root.mkdir()
            (root/'ocsr_service.py').write_text('import sys,os,xml.etree.ElementTree as E\nassert not os.environ.get("PYTHONHOME")\nassert not os.environ.get("PYTHONPATH")\nfor line in sys.stdin:\n r=E.fromstring(line);print(E.tostring(E.Element("response",{"ok":"1","id":r.get("id",""),"pong":"1"}),encoding="unicode"),flush=True)\n', encoding='utf-8')
            with patch.dict(os.environ, {'PYTHONHOME':'C:\\wrong', 'PYTHONPATH':'C:\\wrong'}):
                with bridge.service_session(root) as request:
                    response = request({'op':'ping','id':'real-after-startup'})
                    self.assertEqual(response.get('id'), 'real-after-startup')

    def test_plain_v3000_conversion_preserves_stereo(self):
        for smiles in ('CCO', 'F/C=C/F', 'F/C=C\\F', 'C[C@H](O)/C=C/C'):
            mol = Chem.MolFromSmiles(smiles)
            parsed = service.parse_molblock(Chem.MolToMolBlock(mol, forceV3000=True))
            self.assertEqual(Chem.MolToSmiles(parsed['rdkit_mol'], isomericSmiles=True), Chem.MolToSmiles(mol, isomericSmiles=True))
            self.assertEqual(parsed['sanitize_error'], '')

    def test_v3000_coordination_is_not_flattened(self):
        mol = Chem.MolFromSmiles('[NH3]->[Cu+2]')
        parsed = service.parse_molblock(Chem.MolToMolBlock(mol, forceV3000=True))
        self.assertEqual(parsed['bonds'][0]['order'], 9)
        self.assertEqual(Chem.MolToSmiles(parsed['rdkit_mol']), Chem.MolToSmiles(mol))

    def test_invalid_valence_keeps_rejection_without_hydrogen_cache_crash(self):
        rw = Chem.RWMol(); rw.AddAtom(Chem.Atom(6))
        for _ in range(5):
            atom = rw.AddAtom(Chem.Atom(9)); rw.AddBond(0, atom, Chem.BondType.SINGLE)
        mol = rw.GetMol(); mol.UpdatePropertyCache(strict=False)
        parsed = service.parse_molblock(Chem.MolToMolBlock(mol))
        self.assertTrue(parsed['sanitize_error'])
        self.assertEqual(len(parsed['atoms']), 6)

if __name__ == '__main__': unittest.main(verbosity=2)
