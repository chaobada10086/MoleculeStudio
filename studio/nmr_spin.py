"""Optional small-spin-system simulation using RDKit geometry and CSP5 chemical shifts."""
import math
from collections import defaultdict
import numpy as np
from rdkit import Chem
from rdkit.Chem import AllChem, rdDistGeom, rdMolTransforms


def _embed_conformer(work, seed=737, timeout_per_stage=4):
    ref = Chem.Mol(work)
    Chem.AssignStereochemistry(ref, cleanIt=False, force=True)
    expected_chiral = dict(Chem.FindMolChiralCenters(ref, includeUnassigned=False))
    expected_bonds = {
        b.GetIdx(): b.GetStereo()
        for b in ref.GetBonds()
        if b.GetBondType() == Chem.BondType.DOUBLE
        and b.GetStereo() in (
            Chem.BondStereo.STEREOE,
            Chem.BondStereo.STEREOZ,
            Chem.BondStereo.STEREOCIS,
            Chem.BondStereo.STEREOTRANS,
        )
    }

    def coords_valid(candidate):
        if not candidate.GetNumConformers():
            return False
        conf = candidate.GetConformer()
        for i in range(candidate.GetNumAtoms()):
            pos = conf.GetAtomPosition(i)
            if not (math.isfinite(pos.x) and math.isfinite(pos.y) and math.isfinite(pos.z)):
                return False
        return True

    def preserves_stereo(candidate):
        if not expected_chiral and not expected_bonds:
            return True
        check = Chem.Mol(candidate)
        Chem.AssignStereochemistryFrom3D(check)
        if expected_bonds:
            Chem.rdmolops.DetectBondStereochemistry(check, -1)
        Chem.AssignStereochemistry(check, cleanIt=False, force=True)
        if expected_chiral:
            got_chiral = dict(Chem.FindMolChiralCenters(check, includeUnassigned=False))
            for idx, label in expected_chiral.items():
                if got_chiral.get(idx) != label:
                    return False
        for bidx, stereo in expected_bonds.items():
            if check.GetBondWithIdx(bidx).GetStereo() != stereo:
                return False
        return True

    def relax(candidate, iters):
        if AllChem.MMFFHasAllMoleculeParams(candidate):
            AllChem.MMFFOptimizeMolecule(candidate, maxIters=iters)
        else:
            AllChem.UFFOptimizeMolecule(candidate, maxIters=iters)

    def make_params(use_random_coords=False, use_basic_knowledge=True):
        p = AllChem.ETKDGv3()
        p.randomSeed = seed
        p.enforceChirality = True
        p.useRandomCoords = use_random_coords
        p.useBasicKnowledge = use_basic_knowledge
        p.timeout = timeout_per_stage
        p.trackFailures = True
        return p

    work.RemoveAllConformers()
    primary = make_params(use_random_coords=False, use_basic_knowledge=True)
    if AllChem.EmbedMolecule(work, primary) >= 0:
        relax(work, 200)
        if coords_valid(work):
            return

    counts = primary.GetFailureCounts()
    etk_idx = int(rdDistGeom.EmbedFailureCauses.ETK_MINIMIZATION)
    etk_blocked = etk_idx < len(counts) and counts[etk_idx] > 0
    fallbacks = (
        [(False, False), (True, False), (True, True)]
        if etk_blocked
        else [(True, True), (False, False), (True, False)]
    )
    for use_rand, use_bk in fallbacks:
        work.RemoveAllConformers()
        params = make_params(use_random_coords=use_rand, use_basic_knowledge=use_bk)
        if AllChem.EmbedMolecule(work, params) < 0:
            continue
        relax(work, 500)
        if coords_valid(work) and preserves_stereo(work):
            return

    work.RemoveAllConformers()
    raise ValueError('无法建立用于估算 J 的三维构象')


def transitions(shifts, couplings, rows=None):
    """Isotropic spin-1/2 Hamiltonian and transverse transition intensities (Hz)."""
    n=len(shifts)
    size=1<<n
    basis=np.arange(size)
    h=np.zeros((size,size))
    detect=np.zeros_like(h)
    z=[.5-((basis>>i)&1) for i in range(n)]
    diagonal=sum(v*s for v,s in zip(shifts,z))
    for i in range(n):
        detect[basis,basis^(1<<i)]=.5
        for j in range(i):
            J=couplings[i,j]
            if not J: continue
            diagonal+=J*z[i]*z[j]
            states=basis[z[i]!=z[j]]
            h[states,states^(1<<i)^(1<<j)]+=J/2
    h[basis,basis]=diagonal
    energies,vectors=np.linalg.eigh(h)
    intensity=np.triu((vectors.T@detect@vectors)**2,1)
    a,b=np.where(intensity>1e-7)
    lines=list(zip(energies[b]-energies[a],intensity[a,b]*n/intensity.sum()))
    if rows is None:
        return lines
    # Resolve the transverse transition moment into the same signal groups as
    # the peak table. Mixed transitions can have comparable contributions.
    moments={}
    for spin,row in enumerate(rows):
        amplitude=(vectors.T@vectors[basis^(1<<spin),:])[a,b]*.5
        moments[row]=moments.get(row,0)+amplitude
    weights=np.array([v*v for v in moments.values()])
    dominant=weights>=.5*weights.max(axis=0)
    owners=list(moments)
    return [(f,w,tuple(owners[i] for i in sorted(np.flatnonzero(dominant[:,j]),
                                               key=lambda i: -weights[i,j])))
            for j,(f,w) in enumerate(lines)]


def spectrum(mol, solvent, mhz, flags, predictor):
    if not 40<=mhz<=1500: raise ValueError('仪器频率超出范围')
    tagged=Chem.Mol(mol)
    report=predictor(tagged,'1H',solvent)
    parent_index={a.GetIntProp('_STUDIO_CDX_ID') if a.HasProp('_STUDIO_CDX_ID') else a.GetIdx()+1:a.GetIdx()
                  for a in tagged.GetAtoms()}
    parent_shifts=defaultdict(list)
    for row,line in enumerate(line for line in report.splitlines() if line.startswith('peak\t')):
        fields=line.split('\t')
        for raw in fields[3].split(','):
            parent_shifts[parent_index[int(raw)]].append((float(fields[1]),row))
    work = None
    try:
        import chemistry_open as _co
        if hasattr(_co, 'get_cached_nmr_conformer'):
            work = _co.get_cached_nmr_conformer(tagged, error_message='无法建立用于估算 J 的三维构象')
    except Exception:
        work = None
    if work is None:
        work = Chem.AddHs(tagged)
        _embed_conformer(work, seed=737)
    conf=work.GetConformer()
    hs=[a for a in work.GetAtoms() if a.GetAtomicNum()==1 and a.GetIsotope() in (0,1) and a.GetDegree()==1]
    if not hs: raise ValueError('结构中没有可观察的氢')
    if len(hs)>160: raise ValueError('请选取不超过 160 个质子的结构')
    parents=[a.GetNeighbors()[0].GetIdx() for a in hs]
    counts=defaultdict(int);shifts=[];signal_rows=[]
    for p in parents:
        values=parent_shifts[p]
        if not values: raise ValueError('无法映射预测的质子位移')
        ppm,row=values[counts[p]%len(values)]
        shifts.append(ppm*mhz);signal_rows.append(row);counts[p]+=1
    m=len(hs);J=np.zeros((m,m));rows=[]
    long_range_partners = set()
    source_ids = {index: source for source, index in parent_index.items()}
    distances=Chem.GetDistanceMatrix(work)
    for i in range(m):
        for j in range(i):
            ai,aj=hs[i].GetIdx(),hs[j].GetIdx()
            d=distances[ai,aj]
            if d==2 and 'g' in flags: val=-12.
            elif d==3:
                phi=math.radians(rdMolTransforms.GetDihedralDeg(conf,ai,parents[i],parents[j],aj))
                cosine=math.cos(phi);val=8.5*cosine*cosine-cosine+.5
            elif d==4 and 'l' in flags and all(work.GetAtomWithIdx(k).GetIsAromatic() for k in Chem.GetShortestPath(work,ai,aj)[1:-1]):
                val=2.
                long_range_partners.add((signal_rows[i], source_ids[parents[j]]))
                long_range_partners.add((signal_rows[j], source_ids[parents[i]]))
            else: continue
            J[i,j]=J[j,i]=val
            rows.append((ai+1,aj+1,round(val,2)))
    unseen=set(range(m));lines=[];fallback=False
    while unseen:
        first=unseen.pop();group=[first]
        for a in group:
            candidates={int(x) for x in np.flatnonzero(J[a])}&unseen
            group.extend(sorted(candidates));unseen-=candidates
        exact='s' in flags and len(group)<=8
        isotope_near='i' in flags and any(any(n.GetIsotope() for n in work.GetAtomWithIdx(parents[i]).GetNeighbors()) or work.GetAtomWithIdx(parents[i]).GetIsotope() for i in group)
        if exact and not isotope_near:
            block=transitions(np.array(shifts)[group],J[np.ix_(group,group)],
                              [signal_rows[i] for i in group] if 'a' in flags else None)
            lines.extend(block);continue
        fallback|='s' in flags
        for i in group:
            patterns=[(abs(J[i,j]),2) for j in group if J[i,j] and abs(shifts[i]-shifts[j])>.001]
            parent=work.GetAtomWithIdx(parents[i])
            if 'i' in flags:
                if parent.GetAtomicNum()==6 and parent.GetIsotope()==13: patterns.append((160. if parent.GetIsAromatic() else 125.,2))
                for n in parent.GetNeighbors():
                    if n.GetAtomicNum()==1 and n.GetIsotope()==2: patterns.append((1.84,3))
            sticks={0.:1.}
            for spacing,k in patterns:
                new=defaultdict(float)
                for pos,w in sticks.items():
                    for branch in range(k):new[round((pos+(branch-(k-1)/2)*spacing)*10)/10]+=w/k
                sticks=new
            for pos,w in sticks.items():
                line=(shifts[i]+pos,w)
                lines.append(line+((signal_rows[i],),) if 'a' in flags else line)
    if 't' in flags:
        if 'a' in flags:
            output = [f'{f/mhz:.8f} {w:.9g} '+','.join(map(str,owners)) for f,w,owners in lines]
            output.extend(f'coupled {row} {atom}' for row, atom in sorted(long_range_partners))
            return '\n'.join(output)
        return '\n'.join(f'{f/mhz:.8f} {w:.9g}' for f,w in lines)
    freq,intensity=np.asarray(lines).T
    lo,hi=freq.min()-mhz*.25,freq.max()+mhz*.25
    axis=np.linspace(hi,lo,3500);signal=np.zeros_like(axis)
    for f,w in lines:signal+=w/(1+((axis-f)/.7)**2)
    path=' '.join(f'{x:.2f},{y:.2f}' for x,y in zip(np.linspace(60,850,len(axis)),275-205*signal/signal.max()))
    result=['<svg xmlns="http://www.w3.org/2000/svg" width="900" height="400"><rect width="100%" height="100%" fill="white"/>',
            f'<text x="60" y="32" font-size="20">¹H · {mhz:g} MHz · 耦合模拟</text><polyline points="{path}" fill="none" stroke="#195b79"/>']
    for i in range(7):result.append(f'<text x="{60+790*i/6:.1f}" y="300" text-anchor="middle">{(hi+(lo-hi)*i/6)/mhz:.2f}</text>')
    result.append('<text x="420" y="325">δ / ppm</text><text x="60" y="350">J 采用单构象二面角与经验常数估算，线宽 1.4 Hz。核磁预测仅供参考。</text>')
    if fallback:result.append('<text x="60" y="376">超过八个自旋或含显式异核裂分的子系统采用一阶近似。</text>')
    result.append('<desc>Estimated proton pairs and J (Hz): '+str(rows)+'</desc></svg>')
    return ''.join(result)
