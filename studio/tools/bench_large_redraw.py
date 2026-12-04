"""Separate diagnostic: clean redraw of large public structures, stereo removed."""
import os,sys,json,gzip
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parent))
from bench_public_ocsr import check,Chem
from rdkit.Chem import rdCoordGen
from rdkit.Chem.Draw import rdMolDraw2D
if os.getenv('ARROW_DIR'):sys.path.insert(0,os.environ['ARROW_DIR'])
import pyarrow.parquet as pq
folder=Path(sys.argv[1])
for split in sys.argv[2:]:
    with gzip.open(folder/(split+'-redraw.jsonl.gz'),'wt',encoding='utf8') as out:
        for batch in pq.ParquetFile(folder/(split+'.parquet')).iter_batches(columns=['image_id','SMILES']):
            for row in batch.to_pylist():
                if len(row['SMILES'] or '')<101:continue
                m=Chem.MolFromSmiles(row['SMILES'])
                if not m or m.GetNumHeavyAtoms()<=100:continue
                r=dict(n=m.GetNumHeavyAtoms(),id=row['image_id'],graph=False)
                try:
                    if r['n']>350:raise ValueError('too large to redraw')
                    Chem.RemoveStereochemistry(m)
                    rdCoordGen.AddCoords(m)
                    d=rdMolDraw2D.MolDraw2DCairo(3000,2300)
                    d.drawOptions().bondLineWidth=2.6
                    d.DrawMolecule(m);d.FinishDrawing()
                    row['image']={'bytes':d.GetDrawingText()}
                    r=check(row)
                except Exception as e:r['error']=str(e)
                out.write(json.dumps(r)+'\n');out.flush()
