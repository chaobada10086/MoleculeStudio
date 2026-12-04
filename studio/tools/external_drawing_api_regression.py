"""Round-trip regression for the external drawing API. Run with the bundled Python."""
import argparse
import json
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET
from pathlib import Path


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--app', type=Path, default=Path(__file__).resolve().parents[2]/'out'/'Studio')
    cli = [sys.executable,str(parser.parse_args().app/'skills'/'moleculestudio-draw'/'scripts'/'draw.py')]

    def request(args, calls=None, expect_success=True):
        plan = json.dumps({'tools':calls}).encode() if calls is not None else None
        proc = subprocess.run(cli+args,input=plan,capture_output=True,timeout=120)
        assert (proc.returncode==0)==expect_success, (args,proc.stderr.decode('utf8','replace'))
        return json.loads(proc.stdout if expect_success else proc.stderr)

    def tool(tool_name, **args):
        return {'tool':tool_name,'args':args}

    with tempfile.TemporaryDirectory() as tmp:
        original, edited, reopened = [Path(tmp)/f'{n}.cdxml' for n in ('base','edited','reopened')]
        request(['--input','-','--output',str(original)],[
            tool('draw_smiles',smiles='C[C@H](O)C(=O)N',layout='rdkit'),
            tool('clean_structure'),tool('write_table',cells=[['Sample','Yield'],['A','68%']],x=0,y=90),
            tool('write_table',table='new:2',row=2,column=2,cells=[['94%']])])
        # Two columns must stay aligned after native serialization and reopening.
        sheet=Path(tmp)/'sheet.cdxml'
        row={'reactants':['smiles:CCO'],'products':['smiles:CC=O']}
        draw=request(['--input','-','--output',str(sheet)],[
            tool('set_page_layout',width_mm=251,height_mm=427),
            tool('draw_scheme',x=24,y=40,steps=[row,row]),
            tool('draw_scheme',x=330,y=40,steps=[row])])
        assert all(abs(result['bounds'][1]-40)<.01 for result in draw['results'][1:])
        inspection=request(['--input','-','--source',str(sheet)],[tool('inspect_document')])['results'][0]
        expected_box=list(map(float,ET.parse(sheet).getroot().get('BoundingBox').split()))
        assert inspection['objects'] and inspection['bounds']==expected_box
        png=Path(tmp)/'portrait.png'
        result=request(['--input','-','--source',str(sheet)],[
            tool('render_preview',width=2048,height=3480,path=str(png)),
            tool('export_document',path=str(Path(tmp)/'portrait.svg')),
            tool('export_document',path=str(Path(tmp)/'portrait.pdf'))])
        from PIL import Image,ImageChops
        with Image.open(png) as preview:
            assert preview.size==(2048,3480)
            rgb=preview.convert('RGB')
            assert rgb.getpixel((0,0))==(255,255,255)
            assert ImageChops.difference(rgb,Image.new('RGB',rgb.size,'white')).getbbox()
        assert 'url' not in result['results'][0]
        assert ET.parse(Path(tmp)/'portrait.svg').find('.//{http://www.w3.org/2000/svg}path') is not None
        assert (Path(tmp)/'portrait.pdf').read_bytes().startswith(b'%PDF')
        # ChemDraw interprets standalone captions as formulas and assigns
        # implicit Z by type. A filled card needs explicit layering on both objects.
        from rdkit import Chem
        printable=Path(tmp)/'captioned.cdxml'
        smiles='C[C@H](O)[C@H]([C@@H](F)Cl)[C@H](N)Br'
        request(['--input','-','--output',str(printable)],[
            tool('draw_smiles',smiles=smiles,layout='rdkit'),
            tool('draw_path',points=[[20,20],[80,20],[80,50],[20,50]],closed=True,fill='#EEEEEE'),
            tool('add_text',text='路线说明',x=30,y=35)])
        xml=ET.parse(printable)
        caption=next(e for e in xml.findall('.//page/t') if '路线说明' in ''.join(e.itertext()))
        card=xml.find('.//curve[@FillType="Solid"]')
        assert caption.get('InterpretChemically')=='no' and int(caption.get('Z'))>int(card.get('Z'))
        assert xml.find('.//n[@Element="1"]') is not None
        sys.path.insert(0,str(Path(cli[1]).resolve().parents[3]))
        from chemistry_open import one_molecule
        restored=one_molecule(printable.read_text(encoding='utf8'),preserve_hydrogens=True)
        assert Chem.MolToSmiles(Chem.RemoveHs(restored))==Chem.MolToSmiles(Chem.MolFromSmiles(smiles))
        # Two unlabelled methyl tips initially sit almost on the opposite
        # edges of a crowded six-membered ring (ChemDraw proximity warnings).
        import math
        coords=[(0,0),(5.51,13.30),(15.20,2.62),(11.25,-11.25),
                (-2.62,-15.20),(-13.30,-5.51),(4.29,-16.00),(16.00,-4.29)]
        ring=ET.Element('CDXML',BondLength='14.4')
        fragment=ET.SubElement(ET.SubElement(ring,'page',id='1',DrawingSpace='poster',Width='400',Height='400'),'fragment',id='2')
        for i,(x,y) in enumerate(coords,10):
            ET.SubElement(fragment,'n',id=str(i),p=f'{x+100} {y+100}')
        links=[(0,1),(1,2),(2,3),(3,4),(4,5),(5,0),(0,6),(0,7)]
        for i,(a,b) in enumerate(links,30):
            ET.SubElement(fragment,'b',id=str(i),B=str(a+10),E=str(b+10),Order='1')
        fixture,first,second=[Path(tmp)/(n+'.cdxml') for n in ('crowded','cleared','again')]
        ET.ElementTree(ring).write(fixture,encoding='utf-8',xml_declaration=True)
        def save(source,out):
            request(['--input','-','--source',str(source),'--output',str(out)],
                    [tool('add_text',x=200,y=200,text='check')])
            return [tuple(map(float,n.get('p').split())) for n in ET.parse(out).iter('n')]
        after=save(fixture,first)
        for i,pair in enumerate(coords):
            if i<6:assert math.dist(after[i],(pair[0]+100,pair[1]+100))<1e-6
            else:
                assert math.dist(after[i],(pair[0]+100,pair[1]+100))>1
                assert abs(math.dist(after[i],after[0])-math.hypot(*pair))<1e-6
        assert save(first,second)==after
        scene = request(['--inspect','--source',str(original)])['objects']
        atoms = [o['ref'] for o in scene if o['kind']=='atom']
        assert len(atoms)==6 and '94%' in str(scene)
        templates = request(['--input','-'],[tool('list_query_templates')])['results'][0]['templates']
        variants = [v['id'] for v in templates if int(v['attachments'])==1][:2]
        assert len(variants)==2
        args = ['--input','-','--source',str(original),'--output',str(edited)]
        request(args,[
            tool('set_structure_query',refs=[atoms[0]],mode='atom_map',value=19),
            tool('set_structure_query',refs=[atoms[0]],mode='free_sites',value=2),
            tool('set_structure_query',refs=[atoms[3]],mode='alternative_group',templates=variants,name='R1'),
            tool('set_structure_query',refs=[atoms[1]],mode='relative',x=25,y=50),
            tool('tilt_structure',target='document',yaw=12,pitch=8)])
        expected = edited.read_bytes()
        request(args+['--overwrite'],[tool('set_structure_query',refs=[atoms[0]],mode='free_sites',value=16)],False)
        assert edited.read_bytes()==expected
        gesture = tool('native_gesture',command='chooseBioTool_1SubstrateEnzyme',
                       points=[{'x':100,'y':10},{'x':140,'y':50}])
        request(['--input','-','--source',str(edited),'--output',str(reopened)],[gesture])
        objects = request(['--inspect','--source',str(reopened)])['objects']
        assert any(o['kind']=='bio' for o in objects)
        assert any(o.get('atom_map')=='19' and o.get('free_sites')=='2' for o in objects)
        assert all(any(v in o.get('alternative_group','') for o in objects) for v in variants)
        assert any('relative' in o.get('stereo_flag','') for o in objects)
        assert ET.parse(reopened).find('.//*[@MoleculeStudioBio]') is not None
        for mode in ('absolute','racemic'):
            request(args+['--overwrite'],[tool('set_structure_query',refs=[atoms[1]],mode=mode,x=20,y=40)])
            objects=request(['--inspect','--source',str(edited)])['objects']
            assert any(mode in o.get('stereo_flag','') for o in objects)
    print('PASS editable tables, queries, perspective, BioDraw persistence and batch rollback')


if __name__=='__main__':
    main()
