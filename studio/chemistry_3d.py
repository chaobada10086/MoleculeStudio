"""Local 3D conformer backend using RDKit ETKDG/MMFF."""
import sys, math
from pathlib import Path
from time import monotonic

CONFORMER_SECONDS = 30.0


def minimize_conformers(work, ids, deadline):
    from rdkit.Chem import AllChem

    if AllChem.MMFFHasAllMoleculeParams(work):
        properties = AllChem.MMFFGetMoleculeProperties(work)
        fields = [(cid, AllChem.MMFFGetMoleculeForceField(work, properties, confId=cid)) for cid in ids]
    elif AllChem.UFFHasAllMoleculeParams(work):
        fields = [(cid, AllChem.UFFGetMoleculeForceField(work, confId=cid)) for cid in ids]
    else:
        raise ValueError("力场缺少该结构所需的参数")

    converged = []
    batch = 32
    while fields:
        pending = []
        for cid, field in fields:
            start = monotonic()
            remaining = deadline - start
            if remaining <= 0:
                if converged:
                    return min(converged)[1]
                raise ValueError("三维计算达到 30 秒时限，力场优化未收敛")
            status = field.Minimize(maxIts=batch)
            elapsed = max(monotonic() - start, 1e-6)
            # Keep native calls short enough to check the shared deadline.
            next_seconds = min(0.15, remaining - elapsed)
            batch = max(1, min(512, int(batch * next_seconds / elapsed)))
            energy = field.CalcEnergy()
            if math.isfinite(energy):
                if status == 0:
                    converged.append((energy, cid))
                elif status == 1:
                    pending.append((cid, field))
        if converged:
            return min(converged)[1]
        fields = pending
    raise ValueError("力场优化未收敛")


def run(source, deadline=None, notify_large=None):
    if deadline is None:
        deadline = monotonic() + CONFORMER_SECONDS
    import numpy as np
    from rdkit import Chem
    from rdkit.Chem import AllChem
    lines=source.splitlines()
    n, m = map(int, lines[0].split())
    flags = set(lines[2+n+m:])
    optimize = 'EMBED_ONLY' not in flags
    model_units = 'MODEL_UNITS' in flags
    if optimize and monotonic() >= deadline:
        raise ValueError("三维计算达到 30 秒时限")
    length=float(lines[1]); mol=Chem.RWMol(); positions=[]; depths=[]
    if not 1<=n<=1000: raise ValueError('三维整理支持 1–1000 个原子')
    for line in lines[2:2+n]:
        z,charge,isotope,hydrogens,x,y,*depth=map(float,line.split()); atom=Chem.Atom(int(z));atom.SetFormalCharge(int(charge));atom.SetIsotope(int(isotope))
        if hydrogens>=0: atom.SetNumExplicitHs(int(hydrogens));atom.SetNoImplicit(True)
        mol.AddAtom(atom);positions.append((x,y)); depths.append(depth[0] if depth else None)
    conformer=Chem.Conformer(n);conformer.Set3D(False)
    for i,(x,y) in enumerate(positions): conformer.SetAtomPosition(i,(x,-y,0))
    orders={1:Chem.BondType.SINGLE,2:Chem.BondType.DOUBLE,3:Chem.BondType.TRIPLE,4:Chem.BondType.AROMATIC}
    for line in lines[2+n:2+n+m]:
        a,b,order,wedge=map(int,line.split());mol.AddBond(a,b,orders[order]);bond=mol.GetBondBetweenAtoms(a,b)
        if order==4:
            mol.GetAtomWithIdx(a).SetIsAromatic(True);mol.GetAtomWithIdx(b).SetIsAromatic(True)
        if wedge: bond.SetBondDir(Chem.BondDir.BEGINWEDGE if wedge==1 else Chem.BondDir.BEGINDASH)
    mol.AddConformer(conformer);mol=mol.GetMol();Chem.SanitizeMol(mol)
    fragments = Chem.GetMolFrags(mol)
    if len(fragments) > 1:
        # Independent components have no interfragment force-field constraints.
        xy = np.array(positions)
        center = (xy.min(axis=0) + xy.max(axis=0)) / 2
        rows = [None] * n
        updates = [None] * m
        for fragment in fragments:
            local = {atom: i for i, atom in enumerate(fragment)}
            bonds = [b for b in mol.GetBonds() if b.GetBeginAtomIdx() in local]
            sub = [f'{len(fragment)} {len(bonds)}', str(length)]
            sub.extend(lines[2 + atom] for atom in fragment)
            for bond in bonds:
                a, b, order, wedge = map(int, lines[2+n+bond.GetIdx()].split())
                sub.append(f'{local[a]} {local[b]} {order} {wedge}')
            sub.extend(flags)
            result = run('\n'.join(sub), deadline, notify_large).splitlines()
            points = xy[list(fragment)]
            offset = (points.min(axis=0) + points.max(axis=0)) / 2 - center
            for i, atom in enumerate(fragment):
                x, y, z = map(float, result[2+i].split())
                rows[atom] = f'{x+offset[0]} {y+offset[1]} {z}'
            for i, bond in enumerate(bonds):
                _, a, b, code = map(int, result[4+len(fragment)+i].split())
                updates[bond.GetIdx()] = f'{bond.GetIdx()} {fragment[a]} {fragment[b]} {code}'
        return '\n'.join(['OK', str(n), *rows, 'BONDS', str(m), *updates, ''])
    Chem.AssignChiralTypesFromBondDirs(mol);Chem.AssignStereochemistry(mol,cleanIt=True,force=True)
    # Keep specified alkene geometry when generating the 3D conformer.
    for bond in mol.GetBonds():
        if bond.GetBondType()!=Chem.BondType.DOUBLE or bond.IsInRing(): continue
        a,b=bond.GetBeginAtomIdx(),bond.GetEndAtomIdx()
        left=[v.GetIdx() for v in mol.GetAtomWithIdx(a).GetNeighbors() if v.GetIdx()!=b]
        right=[v.GetIdx() for v in mol.GetAtomWithIdx(b).GetNeighbors() if v.GetIdx()!=a]
        if not left or not right: continue
        ax,ay=positions[a];bx,by=positions[b];lx,ly=positions[left[0]];rx,ry=positions[right[0]]
        sa=(bx-ax)*(ly-ay)-(by-ay)*(lx-ax);sb=(bx-ax)*(ry-by)-(by-ay)*(rx-bx)
        if abs(sa*sb)>1e-8:
            bond.SetStereoAtoms(left[0],right[0]);bond.SetStereo(Chem.BondStereo.STEREOCIS if sa*sb>0 else Chem.BondStereo.STEREOTRANS)
    target = np.array([(x, -y, z or 0.) for (x, y), z in zip(positions, depths)])
    target -= target.mean(axis=0)
    edges = [(b.GetBeginAtomIdx(), b.GetEndAtomIdx()) for b in mol.GetBonds()]
    def mean_length(coords):
        return np.mean([np.linalg.norm(coords[a] - coords[b]) for a, b in edges]) if edges else 1.
    refine = all(z is not None for z in depths) and mean_length(target) > 1e-8
    if refine:
        seed = mol.GetConformer()
        seed.Set3D(True)
        for i, point in enumerate(target * (1.5 / (length if model_units else mean_length(target)))):
            seed.SetAtomPosition(i, point)
    work = Chem.AddHs(mol, addCoords=bool(refine))
    if optimize and notify_large and work.GetNumAtoms() > 100:
        notify_large()
    if refine:
        ids = [0]
    else:
        from rdkit.Chem import rdDistGeom
        count = 6 if n <= 50 and mol.GetRingInfo().NumRings() else 1
        def make_embed_params(use_random_coords=False, use_basic_knowledge=True, stage_cap=6):
            p = AllChem.ETKDGv3()
            p.randomSeed = 0x52CD
            p.numThreads = 1
            p.enforceChirality = True
            p.useRandomCoords = use_random_coords
            p.useBasicKnowledge = use_basic_knowledge
            p.trackFailures = True
            if optimize:
                remaining = max(1, math.ceil(deadline - monotonic()))
                p.timeout = min(stage_cap, remaining)
            else:
                p.timeout = stage_cap
            return p

        params = make_embed_params(use_random_coords=False, use_basic_knowledge=True)
        ids = [cid for cid in AllChem.EmbedMultipleConfs(work, numConfs=count, params=params) if cid >= 0]
        if not ids and not (optimize and monotonic() >= deadline):
            counts = params.GetFailureCounts()
            etk_idx = int(rdDistGeom.EmbedFailureCauses.ETK_MINIMIZATION)
            etk_blocked = etk_idx < len(counts) and counts[etk_idx] > 0
            fallbacks = (
                [(False, False), (True, False), (True, True)]
                if etk_blocked
                else [(True, True), (False, False), (True, False)]
            )
            for use_rand, use_bk in fallbacks:
                if optimize and monotonic() >= deadline:
                    break
                work.RemoveAllConformers()
                fb = make_embed_params(use_random_coords=use_rand, use_basic_knowledge=use_bk)
                ids = [cid for cid in AllChem.EmbedMultipleConfs(work, numConfs=count, params=fb) if cid >= 0]
                if ids:
                    break
        if not ids:
            # Fallback for complex/strained polycycles where ETKDG fails or times out:
            # seed 3D coordinates from the drawn 2D layout + tiny deterministic z-jitter
            # to break exact planarity, then relax with MMFF/UFF.
            import random as _rnd
            rng = _rnd.Random(0x52CD)
            scale_2d = 1.5 / max(mean_length(target), 1e-8)
            seed_conf = Chem.Conformer(n)
            seed_conf.Set3D(True)
            for i in range(n):
                px, py, pz = target[i] * scale_2d
                seed_conf.SetAtomPosition(i, (float(px), float(py), float(pz) + rng.uniform(-0.25, 0.25)))
            mol.RemoveAllConformers()
            mol.AddConformer(seed_conf, assignId=True)
            work = Chem.AddHs(mol, addCoords=True)
            ids = [0]
        if not ids:
            if optimize and monotonic() >= deadline:
                raise ValueError("三维计算达到 30 秒时限")
            raise ValueError('无法为该结构生成三维构象')
    best_id = minimize_conformers(work, ids, deadline) if optimize else ids[0]
    xyz = work.GetConformer(best_id).GetPositions()[:n]
    xyz -= xyz.mean(axis=0)
    # Fit by a proper rotation so screen orientation is stable and chirality survives.
    u, _, vt = np.linalg.svd(xyz.T @ target)
    u[:, -1] *= np.linalg.det(u @ vt)
    xyz = xyz @ (u @ vt)
    measured = mean_length(xyz if refine else xyz[:, :2])
    desired = mean_length(target) if edges else length
    # A 3D model stores one angstrom as BondLength / 1.5 document units.
    # Only a 2D layout may rescale a projection to match drawn bonds.
    xyz *= length / 1.5 if model_units else desired / max(measured, 1e-8)
    rows = xyz * [1., -1., 1.]
    rows[:, :2] -= (rows[:, :2].min(axis=0) + rows[:, :2].max(axis=0)) / 2
    # Recompute the drawing's wedge placement for the new projection. Keeping
    # old wedge directions after moving neighbours can invert an absolute CIP label.
    drawing=Chem.Mol(mol);drawing.RemoveAllConformers();flat=Chem.Conformer(n);flat.Set3D(False)
    for i,(x,y,z) in enumerate(rows): flat.SetAtomPosition(i,(x,-y,0))
    drawing.AddConformer(flat)
    for bond in drawing.GetBonds(): bond.SetBondDir(Chem.BondDir.NONE)
    Chem.WedgeMolBonds(drawing,drawing.GetConformer())
    updates=[]
    for bond in drawing.GetBonds():
        a,b=bond.GetBeginAtomIdx(),bond.GetEndAtomIdx();direction=bond.GetBondDir()
        chiral=any(drawing.GetAtomWithIdx(i).GetChiralTag()!=Chem.ChiralType.CHI_UNSPECIFIED for i in (a,b))
        was_wedge=mol.GetBondWithIdx(bond.GetIdx()).GetBondDir() in (Chem.BondDir.BEGINWEDGE,Chem.BondDir.BEGINDASH)
        code=1 if direction==Chem.BondDir.BEGINWEDGE else 2 if direction==Chem.BondDir.BEGINDASH else 0 if chiral and was_wedge else -1
        updates.append((bond.GetIdx(),a,b,code))
    return 'OK\n'+str(n)+'\n'+'\n'.join(' '.join(format(float(v),'.12g') for v in row) for row in rows)+'\nBONDS\n'+str(m)+'\n'+'\n'.join(' '.join(map(str,row)) for row in updates)+'\n'
if __name__=='__main__':
    marker = Path(sys.argv[2] + '.large')
    try: result=run(Path(sys.argv[1]).read_text(encoding='utf-8'), notify_large=marker.touch);code=0
    except Exception as exc: result='三维整理失败：'+str(exc);code=2
    finally: marker.unlink(missing_ok=True)
    Path(sys.argv[2]).write_text(result,encoding='utf-8');sys.exit(code)
