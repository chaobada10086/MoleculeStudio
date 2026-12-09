import io
import unittest
from xml.etree import ElementTree as ET

import chemistry_open as backend
from rdkit import Chem


def drawing(smiles):
    root = ET.fromstring(backend.to_cdxml(Chem.MolFromSmiles(smiles)))
    for obj in root.iter():
        if obj.tag in ('n','b'):
            obj.set('MoleculeStudioStereoOriginal',obj.get('id'))
    return root


def xml(root):
    return ET.tostring(root, encoding='unicode')


class StructureInspectionTests(unittest.TestCase):
    def test_stereo(self):
        check = lambda smi: backend.inspect_drawing(xml(drawing(smi)), 'stereo')
        self.assertIn('四面体构型未指定',check('CC(F)Cl'))
        self.assertEqual(check('C[C@H](F)Cl'),'')
        self.assertEqual(check('C/C=C/C'),'')
        root = drawing('C=C')
        next(root.iter('b')).set('Display','Wavy')
        self.assertIn('双键标记需要核对',backend.inspect_drawing(xml(root),'stereo'))
        root = drawing('CCC')
        next(root.iter('b')).set('Display','WedgeBegin')
        self.assertIn('楔键',backend.inspect_drawing(xml(root),'stereo'))

    def test_equivalence(self):
        for tag, n in [('n',6),('b',6)]:
            root=drawing('c1ccccc1')
            next(root.iter(tag)).set('MoleculeStudioInspectSeed','1')
            refs=backend.inspect_drawing(xml(root),'equivalent').split('\t')[1].split()
            self.assertEqual(len(refs), n)
        groups=backend.inspect_drawing(xml(drawing('c1ccccc1')), 'equivalent').splitlines()
        self.assertEqual(len(groups), 1)
        self.assertEqual(len(groups[0].split('\t')[1].split()), 6)
        self.assertEqual(backend.inspect_drawing(xml(drawing('CCO')), 'equivalent'), '')
        self.assertEqual(len(backend.inspect_drawing(xml(drawing('CC(C)C(C)C')), 'equivalent').splitlines()), 2)
        root=drawing('[13CH3]CC')
        next(root.iter('n')).set('MoleculeStudioInspectSeed','1')
        self.assertEqual(backend.inspect_drawing(xml(root),'equivalent').split('\t')[1],'a10')

    def test_regions(self):
        self.assertIn('互变区域',backend.inspect_drawing(xml(drawing('CC(=O)C')),'tautomer'))
        self.assertEqual(backend.inspect_drawing(xml(drawing('c1ccccc1')),'tautomer'),'')

    def test_tautomer_preview_identity_and_layout(self):
        import itertools
        import math
        source = drawing('CC(=O)CC(=O)c1ccccc1')
        keys = backend.tautomer_candidates(xml(source))
        self.assertEqual(len(keys), 4)
        self.assertNotIn(backend.identity(backend.one_molecule(xml(source))),keys)
        previews = backend.run('\n'.join(keys), 'text/plain', 'text/xml', 'tautomer-previews').split('\x1e')
        self.assertEqual([backend.identity(backend.one_molecule(p)) for p in previews], keys)
        for preview in previews:
            positions = [tuple(map(float,n.get('p').split())) for n in ET.fromstring(preview).iter('n')]
            self.assertGreater(min(math.dist(a,b) for a,b in itertools.combinations(positions,2)), 10)

    def test_tautomer_preview_matches_drawn_bond_length_and_ring_pose(self):
        import math
        source = drawing('O=CCc1ccccc1')
        for node in source.iter('n'):
            x, y = map(float, node.get('p').split())
            node.set('p', f'{.48*x:.9f} {.48*y:.9f}')
        key, = backend.tautomer_candidates(xml(source))
        result = backend.run(xml(source)+'\x1e'+key, 'text/plain', 'text/xml', 'tautomer-previews')
        self.assertEqual(result, backend.alternate_tautomer(xml(source)))
        self.assertEqual(backend.identity(backend.one_molecule(result)), key)
        product = ET.fromstring(result)
        self.assertAlmostEqual(float(product.get('BondLength')), 14.4)
        positions = [{node.get('id'): tuple(map(float,node.get('p').split())) for node in root.iter('n')}
                     for root in (source, product)]
        for edge in product.iter('b'):
            a, b = edge.get('B'), edge.get('E')
            self.assertAlmostEqual(math.dist(positions[1][a], positions[1][b]), 14.4, places=6)
            if int(a)>=13 and int(b)>=13:
                for axis in (0,1):
                    self.assertAlmostEqual(positions[0][b][axis]-positions[0][a][axis],
                                           positions[1][b][axis]-positions[1][a][axis], places=6)
        self.assertTrue(any(edge.get('MoleculeStudioUnspecifiedEZ')=='yes' for edge in product.iter('b')))

    def test_mixed_candidate_separators_preserve_group_names(self):
        self.assertEqual(backend.split_site_choices('cl，br ／ me；ET、f'), ['Cl','Br','Me','Et','F'])
        self.assertEqual(backend.split_site_choices('t-Bu；Ns(CAS),Me'), ['t-Bu','Ns(CAS)','Me'])

    def test_enumeration_preserves_scaffold_and_document_style(self):
        import math
        root = drawing('Fc1ccccc1')
        root.attrib.update(BondLength='18', LabelSize='14', LabelFont='7', LineWidth='1.25')
        root.find('fonttable/font').attrib.update(id='7', name='Times New Roman')
        positions = []
        for node in root.iter('n'):
            x, y = (float(v) for v in node.get('p').split())
            p = (0.6*x-0.8*y+300, 0.8*x+0.6*y+120)
            positions.append(p)
            node.set('p', ' '.join(map(str,p)))
        site = next(root.iter('n'))
        site.attrib.update(MoleculeStudioSiteName='R1', MoleculeStudioSiteChoices='Br,Cl,Ph')
        result = ET.fromstring(backend.enumeration_drawing(xml(root)))
        self.assertEqual(result.get('LineWidth'), '1.25')
        self.assertEqual(result.find("fonttable/font[@id='7']").get('name'), 'Times New Roman')
        fragments = result.findall('page/fragment')
        self.assertEqual(len(fragments), 3)
        for frag in fragments:
            atoms = {n.get('id'): tuple(map(float,n.get('p').split())) for n in frag.findall('n')}
            # Match each scaffold ring in cyclic order and compare all six oriented edge vectors.
            expected = [(round((b[0]-a[0])*0.6,3),round((b[1]-a[1])*0.6,3))
                        for a,b in zip(positions[1:],positions[2:]+positions[1:2])]
            vs = [(atoms[b.get('E')][0]-atoms[b.get('B')][0],atoms[b.get('E')][1]-atoms[b.get('B')][1]) for b in frag.findall('b')]
            for vx,vy in expected:
                self.assertTrue(any(math.hypot(vx-x,vy-y)<0.01 for x,y in vs))
            if frag is fragments[2]:
                self.assertEqual(len(atoms),12)
                continue
            halogen = next(n for n in frag.findall('n') if n.get('Element') in ('35','17'))
            run = halogen.find('t/s')
            self.assertEqual((run.get('font'), run.get('size')), ('7','14'))
            fix = next(b for b in frag.findall('b') if halogen.get('id') in (b.get('B'),b.get('E')))
            near = fix.get('B') if fix.get('E') == halogen.get('id') else fix.get('E')
            displacement = tuple(a-b for a,b in zip(atoms[halogen.get('id')],atoms[near]))
            for i in range(2):
                self.assertAlmostEqual(displacement[i], (positions[0][i]-positions[1][i])*0.6, places=4)

    def test_sdf(self):
        self.assertEqual(backend.split_site_choices(' BDPP(R,R)，PEG3(O,O) Me '), ['BDPP(R,R)','PEG3(O,O)','Me'])
        with self.assertRaises(ValueError): backend.split_site_choices('Me,BDPP(R,R')
        root=drawing('CCC')
        sites=list(root.iter('n'))[::2]
        for node,name,choices in zip(sites,['R1','R2'],['Me,Et,Ph','F,Cl']):
            node.set('MoleculeStudioSiteName',name)
            node.set('MoleculeStudioSiteChoices',choices)
        sdf=backend.enumerate_sdf(xml(root))
        records=list(Chem.ForwardSDMolSupplier(io.BytesIO(sdf.encode())))
        self.assertEqual(len(records),6)
        self.assertEqual(len({Chem.MolToSmiles(m) for m in records}),6)
        self.assertEqual({m.GetProp('R1') for m in records},{'Me','Et','Ph'})
        self.assertEqual({m.GetProp('R2') for m in records},{'Cl','F'})
        sites[1].set('MoleculeStudioSiteName','R1')
        with self.assertRaises(ValueError): backend.enumerate_sdf(xml(root))
        sites[1].set('MoleculeStudioSiteChoices','Me,Et,Ph')
        self.assertEqual(backend.enumerate_sdf(xml(root)).count('$$$$'),3)
        sites[0].set('MoleculeStudioSiteChoices','NoSuchGroup')
        with self.assertRaises(ValueError): backend.enumerate_sdf(xml(root))


if __name__=='__main__':
    unittest.main()
