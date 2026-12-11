"""Regression checks for 2D NMR correlation_map marginal 1D traces and SVG export."""
import sys
import unittest
import xml.etree.ElementTree as ET
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import chemistry_open as backend
from rdkit import Chem


def _mock_ethyl_acetate_predict(calls):
    # Atom indices for SMILES 'CC(=O)OCC':
    # 0: CH3 (alpha to C=O), 1: C=O (quaternary!), 2: =O, 3: -O-, 4: OCH2, 5: CH3
    def _predict(mol, nucleus, solvent=None, salt=None):
        calls.append(nucleus)
        if nucleus == '1H':
            return '\n'.join([
                'NMR1H\t1',
                'formula\tC4H8O2',
                'solvent\t' + (solvent or 'cdcl3'),
                'peak\t4.1200\t2.0000\t5\tq（示意）\tCSP5q\tgood\t3\t1.260000',
                'peak\t2.0500\t3.0000\t1\ts（示意）\tCSP5q\tgood\t0\t0.000000',
                'peak\t1.2600\t3.0000\t6\tt（示意）\tCSP5q\tgood\t2\t4.120000',
            ]) + '\n'
        if nucleus == '13C':
            return '\n'.join([
                'NMR13C\t1',
                'formula\tC4H8O2',
                'solvent\t' + (solvent or 'cdcl3'),
                'peak\t171.1000\t1.0000\t2\t—\tCSP5q\tgood',
                'peak\t60.4000\t1.0000\t5\t—\tCSP5q\tgood',
                'peak\t21.0000\t1.0000\t1\t—\tCSP5q\tgood',
                'peak\t14.2000\t1.0000\t6\t—\tCSP5q\tgood',
            ]) + '\n'
        raise AssertionError('unexpected nucleus: ' + str(nucleus))
    return _predict


def _parse_structured(payload):
    lines = payload.strip().splitlines()
    assert lines[0] == 'NMR2D\t1'
    meta = {}
    x_peaks, y_peaks, points = [], [], []
    svg = ''
    for line in lines[1:]:
        if line.startswith('svg\t'):
            svg = line[4:]
            continue
        parts = line.split('\t')
        key = parts[0]
        if key == 'x_peak':
            x_peaks.append(tuple(parts[1:]))
        elif key == 'y_peak':
            y_peaks.append(tuple(parts[1:]))
        elif key == 'point':
            points.append((float(parts[1]), float(parts[2])))
        else:
            meta[key] = parts[1:]
    return meta, x_peaks, y_peaks, points, svg


def _parse_polyline_points(raw):
    pts = []
    for pair in raw.strip().split():
        x_str, y_str = pair.split(',')
        pts.append((float(x_str), float(y_str)))
    return pts


class Nmr2dTraceChecks(unittest.TestCase):
    def setUp(self):
        self.mol = Chem.MolFromSmiles('CC(=O)OCC')
        self.assertIsNotNone(self.mol)

    def test_all_five_modes_reuse_predictions_and_emit_traces(self):
        for exp in ('HSQC', 'HMQC', 'HMBC', 'COSY', 'NOESY'):
            hetero = exp in ('HSQC', 'HMQC', 'HMBC')
            calls = []
            with mock.patch.object(backend, 'predict_ml_nmr', side_effect=_mock_ethyl_acetate_predict(calls)):
                payload = backend.correlation_map(self.mol, exp, 'cdcl3', structured=True)
            with self.subTest(experiment=exp):
                self.assertEqual(calls, ['1H', '13C'] if hetero else ['1H'],
                                 'must not trigger redundant predict_ml_nmr calls')
                meta, x_peaks, y_peaks, points, svg = _parse_structured(payload)
                self.assertEqual(meta['experiment'][0], exp)
                self.assertEqual(meta['hetero'][0], '1' if hetero else '0')
                self.assertEqual(meta['x_axis'][0], '¹H')
                self.assertEqual(meta['y_axis'][0], '¹³C' if hetero else '¹H')
                self.assertIn('不表示实验峰强', meta['note'][0])
                # Full modeled 1D peak sets are preserved
                self.assertEqual(len(x_peaks), 3)
                if hetero:
                    self.assertEqual(len(y_peaks), 4)
                    y_shifts = [round(float(p[0]), 2) for p in y_peaks]
                    self.assertIn(171.10, y_shifts)
                else:
                    self.assertEqual(len(y_peaks), 3)
                if exp in ('HSQC', 'HMQC'):
                    # Quaternary carbonyl C=O at 171.10 ppm has no 1-bond H correlation point
                    point_ys = {round(y, 2) for _, y in points}
                    self.assertNotIn(171.10, point_ys)
                    self.assertEqual(len(points), 3)
                elif exp == 'HMBC':
                    # 2-bond / 3-bond correlations reach the carbonyl carbon
                    point_ys = {round(y, 2) for _, y in points}
                    self.assertIn(171.10, point_ys)
                # Embedded SVG parses and carries aligned traces with matching axes
                root = ET.fromstring(svg)
                ns = {'s': 'http://www.w3.org/2000/svg'}
                top = root.find(".//s:polyline[@data-trace='top']", ns)
                left = root.find(".//s:polyline[@data-trace='left']", ns)
                self.assertIsNotNone(top)
                self.assertIsNotNone(left)
                self.assertEqual(top.get('data-axis'), '¹H')
                self.assertEqual(left.get('data-axis'), '¹³C' if hetero else '¹H')

    def test_legacy_svg_export_and_trace_coordinate_alignment(self):
        calls = []
        with mock.patch.object(backend, 'predict_ml_nmr', side_effect=_mock_ethyl_acetate_predict(calls)):
            svg = backend.correlation_map(self.mol, 'HSQC', 'cdcl3', structured=False)
        self.assertEqual(calls, ['1H', '13C'])
        root = ET.fromstring(svg)
        ns = {'s': 'http://www.w3.org/2000/svg'}
        top = root.find(".//s:polyline[@data-trace='top']", ns)
        left = root.find(".//s:polyline[@data-trace='left']", ns)
        ellipses = root.findall('.//s:ellipse', ns)
        self.assertEqual(len(ellipses), 3)

        top_pts = _parse_polyline_points(top.get('points'))
        left_pts = _parse_polyline_points(left.get('points'))
        top_base_y = max(y for _, y in top_pts)
        left_base_x = max(x for x, _ in left_pts)

        # Every correlation ellipse aligns to an actual peak deflection on both SVG traces.
        for el in ellipses:
            cx = float(el.get('cx'))
            cy = float(el.get('cy'))
            near_top = [y for x, y in top_pts if abs(x - cx) <= 2.0]
            near_left = [x for x, y in left_pts if abs(y - cy) <= 2.0]
            self.assertTrue(near_top and min(near_top) < top_base_y - 8.0,
                            f'top trace missing aligned peak at cx={cx}')
            self.assertTrue(near_left and min(near_left) < left_base_x - 8.0,
                            f'left trace missing aligned peak at cy={cy}')

        # Verify carbonyl 13C at 171.10 ppm (outside HSQC cross-peaks) has a visible peak on left trace.
        ylo, yhi = 14.2 - 5.0, 171.1 + 5.0
        carbonyl_cy = 128.0 + 430.0 * (171.1 - ylo) / (yhi - ylo)
        near_carbonyl = [x for x, y in left_pts if abs(y - carbonyl_cy) <= 1.5]
        self.assertTrue(near_carbonyl and min(near_carbonyl) < left_base_x - 20.0,
                        'quaternary carbonyl 13C peak must appear in left HSQC SVG trace')


if __name__ == '__main__':
    unittest.main()
