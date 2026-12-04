"""Run with chemistry Python, pyarrow, and the Keylab parquet splits."""
import sys,os,time,io,json,gzip
from pathlib import Path
from multiprocessing import Pool
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
os.environ['OPENBLAS_NUM_THREADS']='1'
from ocsr_geometry import graph,cv2,Image,Chem
from rdkit import RDLogger
RDLogger.DisableLog('rdApp.*')
cv2.setNumThreads(1)

def key(m):
    for a in m.GetAtoms():a.SetAtomMapNum(0)
    strict=Chem.MolToSmiles(m)
    Chem.RemoveStereochemistry(m)
    return strict,Chem.MolToSmiles(m)

def check(row):
    res=dict(id=row['image_id'],strict=False,graph=False,n=None)
    try:
        m=Chem.MolFromSmiles(row['SMILES'])
        if not m or not m.GetNumAtoms():raise ValueError('invalid reference')
        res['n']=m.GetNumHeavyAtoms()
        truth=key(m)
        res['stereo']=truth[0]!=truth[1]
        im=Image.open(io.BytesIO(row['image']['bytes'])).convert('RGBA')
        im=Image.alpha_composite(Image.new('RGBA',im.size,'white'),im)
        res['size']=im.size
        t=time.perf_counter()
        nodes,edges,L=graph(im)
        res.update(seconds=round(time.perf_counter()-t,4),length=round(L,1),atoms=len(nodes),bonds=len(edges))
        from ocsr_geometry import block
        pred=Chem.MolFromMolBlock(block(nodes,edges,L))
        if pred is None:raise ValueError("invalid predicted graph")
        result=key(pred)
        res.update(strict=result[0]==truth[0],graph=result[1]==truth[1],prediction=result[0])
    except Exception as e:res['error']=str(e)[:160]
    return res

if __name__=='__main__':
    if os.getenv('ARROW_DIR'):sys.path.insert(0,os.environ['ARROW_DIR'])
    import pyarrow.parquet as pq
    folder=Path(sys.argv[1])
    with Pool(8) as pool:
        for split in sys.argv[2:]:
            rows=pq.ParquetFile(folder/(split+'.parquet'))
            start=time.time();n=exact=nostereo=big=0
            with gzip.open(folder/(split+'-v2.jsonl.gz'),'wt',encoding='utf8') as out:
                for batch in rows.iter_batches(batch_size=512):
                    for r in pool.imap(check,batch.to_pylist(),chunksize=8):
                        n+=1;exact+=r['strict'];nostereo+=r['graph'];big+=int((r['n'] or 0)>100)
                        out.write(json.dumps(r,ensure_ascii=False)+'\n')
                    if n%4096==0 or n==512:print(split,n,exact,nostereo,big,round(time.time()-start),flush=True)
            print('DONE',split,n,exact,nostereo,big,round(time.time()-start),flush=True)
