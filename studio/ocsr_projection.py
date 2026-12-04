"""Image evidence for projected bonds and local coordination recognition."""

from functools import lru_cache
from PIL import Image, ImageDraw, ImageFont
import numpy as np
import cv2
from rdkit import Chem


def _register(im, raw):

    gray = np.min(np.asarray(im.convert("RGB")), axis=2)
    x, y, width, height = cv2.boundingRect((gray < 255).astype("uint8"))
    l, t, r, b = x, y, x + width, y + height
    pad = raw.get("_projection_pad", 5)
    z = np.asarray(
        [
            [l - pad + a["x"] * (r - l + 2 * pad), t - pad + a["y"] * (b - t + 2 * pad)]
            for a in raw["atoms"]
        ]
    )
    if not raw["bonds"]:
        return z, None
    ends = np.asarray([a["endpoint_atoms"] for a in raw["bonds"]])
    a, c = z[ends[:, 0]], z[ends[:, 1]]
    length = np.linalg.norm(a - c, axis=1)
    L = np.median(length[length > 1.0])
    if not 5 < L < 180 or len(ends) < 4 or max(gray.shape) > 1800:
        return z, None
    focus = z.mean(axis=0)
    A, C = a - focus, c - focus
    ink = (255 - gray).astype("float32")
    level = max(30, np.percentile(ink[ink > 20], 75)) if (ink > 20).any() else 100
    dist = cv2.distanceTransform((ink < level * 0.53).astype("uint8"), cv2.DIST_L2, 3)
    safe = np.linspace(0.24, 0.76, 9)
    pts = (
        A[:, None, :] * (1 - safe[None, :, None]) + C[:, None, :] * safe[None, :, None]
    ).astype("float32")

    def mapped(v):
        dx, dy, sx, sy = v
        return pts * np.array([sx, sy]) + focus + L * np.array([dx, dy])

    def score(v):
        xy = mapped(v).astype("float32")
        dis = cv2.remap(
            dist,
            xy,
            None,
            cv2.INTER_LINEAR,
            borderMode=cv2.BORDER_CONSTANT,
            borderValue=L,
        )
        # Compare stroke support for the whole graph, tolerating a few broken/double lines.
        return np.mean(np.minimum(dis, 0.30 * L)) + 0.008 * L * (
            abs(v[2] - 1) + abs(v[3] - 1)
        )

    opt = []
    for scale in [0.76, 0.85, 0.94, 1.0, 1.08]:
        opt.append((score((0, 0, scale, scale)), scale))
    xs = min(opt)[1]
    v = np.array([0.0, 0.0, xs, xs])
    best = score(v)
    for step in (0.12, 0.055, 0.024, 0.011, 0.005):
        for _ in range(7):
            changed = False
            for j, mult in enumerate([1.9, 1.9, 1.0, 1.0]):
                direction = np.eye(4)[j] * step * mult
                trials = [
                    p
                    for p in (v - direction, v + direction)
                    if max(abs(p[:2])) <= 0.72
                    and min(p[2:]) >= 0.68
                    and max(p[2:]) <= 1.28
                ]
                for p in trials:
                    value = score(p)
                    if value + 1e-6 < best:
                        best = value
                        v = p
                        changed = True
            if not changed:
                break
    dx, dy, sx, sy = v
    return (z - focus) * np.array([sx, sy]) + focus + L * np.array([dx, dy]), (
        L,
        score((0, 0, 1, 1)),
        best,
    )


def _two_rails(im, z, a, c):
    vec = z[c] - z[a]
    len_ = np.linalg.norm(vec)
    if len_ < 7:
        return False
    normal = np.array([-vec[1], vec[0]]) / len_
    xy = (
        z[a]
        + np.linspace(0.27, 0.73, 15)[:, None, None] * vec
        + np.linspace(-0.34, 0.34, 69)[None, :, None] * len_ * normal
    )
    gray = 255 - np.min(np.asarray(im.convert("RGB")), axis=2)
    ink = cv2.remap(gray, xy.astype("float32"), None, cv2.INTER_LINEAR)
    profile = np.median(ink, axis=0)
    peaks = [
        i
        for i in range(2, 67)
        if profile[i] >= profile[i - 1]
        and profile[i] > profile[i + 1]
        and profile[i] > 24
    ]
    return any(
        6 <= b - a <= 28
        and min(profile[a], profile[b]) > max(25, profile[a : b + 1].min() * 1.5)
        for j, a in enumerate(peaks)
        for b in peaks[j + 1 :]
    )


def discard_repeated_fragment(raw):
    """Remove a second decoding of the same atoms at identical image positions."""
    atoms = raw.get("atoms", [])
    mid, odd = divmod(len(atoms), 2)
    if odd or mid < 3:
        return raw
    tokens = [(a["x"], a["y"], a["atom_symbol"]) for a in atoms]
    if any(first[2] != second[2] for first, second in zip(tokens, tokens[mid:])):
        return raw
    repeated = sum(first == second for first, second in zip(tokens, tokens[mid:]))
    # A second decoder pass can shift the last few tokens by a grid cell.
    if repeated < max(3, 0.85 * mid) or any(
        max(abs(first[k] - second[k]) for k in (0, 1)) > 0.065
        for first, second in zip(tokens, tokens[mid:])
    ):
        return raw
    mol = Chem.MolFromMolBlock(raw.get("molfile", ""), removeHs=False)
    if mol is None or mol.GetNumAtoms() != len(atoms):
        return raw
    if Chem.GetMolFrags(mol) != (tuple(range(mid)), tuple(range(mid, 2 * mid))):
        return raw
    if mol.GetStereoGroups() or Chem.GetMolSubstanceGroups(mol):
        return raw
    fragments = Chem.GetMolFrags(mol, asMols=True)

    # Model positions carry image registration. CTAB coordinates can differ by
    # layout, so compare chemical properties on the two fragments separately.
    def chemistry(fragment):
        copy = Chem.Mol(fragment)
        copy.RemoveAllConformers()
        return Chem.MolToCXSmiles(copy)

    if chemistry(fragments[0]) != chemistry(fragments[1]):
        return raw
    bonds = [b for b in raw["bonds"] if max(b["endpoint_atoms"]) < mid]

    def edges(rows, offset):
        return sorted(
            (a - offset, b - offset, row["bond_type"])
            for row in rows
            for a, b in [row["endpoint_atoms"]]
        )

    other = [b for b in raw["bonds"] if min(b["endpoint_atoms"]) >= mid]
    if len(bonds) + len(other) != len(raw["bonds"]) or edges(bonds, 0) != edges(
        other, mid
    ):
        return raw
    fragment = fragments[0]
    Chem.ReapplyMolBlockWedging(fragment)
    block = Chem.MolToMolBlock(fragment)
    confirmed = Chem.MolFromMolBlock(block, removeHs=False)
    if confirmed is None or chemistry(fragment) != chemistry(confirmed):
        return raw
    return dict(
        raw,
        atoms=atoms[:mid],
        bonds=bonds,
        molfile=block,
        smiles=Chem.MolToSmiles(confirmed),
    )


def merge_overlapping_predictions(raw, image):
    """Remove repeated carbon tokens in an otherwise invalid metal graph.

    Only identical image coordinates and a repeated neighbor support a merge.
    Valid graphs and stereochemically annotated centers keep their original tokens.
    """
    block = raw.get("molfile", "")
    if not block or len(raw["atoms"]) < 5:
        return raw
    atoms = raw["atoms"]
    coords = [(a["x"], a["y"], a["atom_symbol"]) for a in atoms]
    if len(set(coords)) == len(coords):
        return raw
    mol = Chem.MolFromMolBlock(
        block, sanitize=False, removeHs=False, strictParsing=False
    )
    if mol is None or mol.GetNumAtoms() != len(atoms) or not mol.GetNumConformers():
        return raw
    metals = {
        a.GetIdx()
        for a in mol.GetAtoms()
        if a.GetAtomicNum()
        in (
            12,
            22,
            23,
            24,
            25,
            26,
            27,
            28,
            29,
            30,
            40,
            42,
            44,
            45,
            46,
            47,
            48,
            74,
            76,
            77,
            78,
            79,
            80,
        )
    }
    if not metals or not Chem.DetectChemistryProblems(mol):
        return raw
    if mol.GetStereoGroups() or Chem.GetMolSubstanceGroups(mol):
        return raw
    if any(
        a.HasQuery()
        or a.GetAtomicNum() == 0
        or a.GetChiralTag() != Chem.ChiralType.CHI_UNSPECIFIED
        for a in mol.GetAtoms()
    ):
        return raw
    if any(
        b.GetBondDir() != Chem.BondDir.NONE
        or b.GetStereo() != Chem.BondStereo.STEREONONE
        or b.HasProp("_MolFileBondStereo")
        or b.HasProp("_MolFileBondCfg")
        for b in mol.GetBonds()
    ):
        return raw
    predicted = {tuple(sorted(b["endpoint_atoms"])) for b in raw["bonds"]}
    exported = {
        tuple(sorted((b.GetBeginAtomIdx(), b.GetEndAtomIdx()))) for b in mol.GetBonds()
    }
    if predicted != exported:
        return raw
    for atom, token in zip(mol.GetAtoms(), atoms):
        element = Chem.AtomFromSmiles(token["atom_symbol"])
        if element is None or element.GetAtomicNum() != atom.GetAtomicNum():
            return raw
    groups = {}
    for i, key in enumerate(coords):
        groups.setdefault(key, []).append(i)
    mapping = {}
    kept = []
    rw = Chem.RWMol()
    for members in groups.values():
        atom = mol.GetAtomWithIdx(members[0])
        if len(members) > 1 and any(
            mol.GetAtomWithIdx(i).GetAtomicNum() != 6
            or mol.GetAtomWithIdx(i).GetIsotope()
            or mol.GetAtomWithIdx(i).GetFormalCharge()
            or coords[i][2] != "C"
            for i in members
        ):
            return raw
        idx = rw.AddAtom(atom)
        kept.append(members[0])
        for i in members:
            mapping[i] = idx
    sets = {}
    datives = {}
    for bond in mol.GetBonds():
        a, c = mapping[bond.GetBeginAtomIdx()], mapping[bond.GetEndAtomIdx()]
        if a == c:
            continue
        pair = tuple(sorted((a, c)))
        if bond.GetBondType() == Chem.BondType.DATIVE:
            datives[pair] = (a, c)
        sets.setdefault(pair, []).append(bond.GetBondType())
    if not any(len(orders) > 1 for orders in sets.values()):
        return raw
    orders = {}
    xy = None
    for pair, votes in sets.items():
        choices = set(votes)
        if len(choices) == 1:
            orders[pair] = votes[0]
        elif choices == {Chem.BondType.SINGLE, Chem.BondType.DOUBLE}:
            if xy is None:
                xy, fit = _register(image, raw)
                if fit is None or fit[2] > 0.09 * fit[0]:
                    return raw
            if not _two_rails(image, xy, kept[pair[0]], kept[pair[1]]):
                return raw
            orders[pair] = Chem.BondType.DOUBLE
        else:
            return raw
    centers = {mapping[i] for i in metals}
    for (i, j), order in orders.items():
        a, b = i, j
        if order == Chem.BondType.DATIVE:
            a, b = datives[i, j]
        elif order == Chem.BondType.SINGLE and (a in centers) != (b in centers):
            acceptor = a if a in centers else b
            donor = a + b - acceptor
            atom = rw.GetAtomWithIdx(donor)
            valence = sum(
                float(o)
                for pair, o in orders.items()
                if donor in pair and not centers.intersection(pair)
            )
            if (
                atom.GetAtomicNum() in (7, 8)
                and not atom.GetFormalCharge()
                and valence == {7: 3, 8: 2}[atom.GetAtomicNum()]
            ):
                a, b, order = donor, acceptor, Chem.BondType.DATIVE
        rw.AddBond(a, b, order)
    conf = Chem.Conformer(len(kept))
    conf.Set3D(False)
    for i, idx in enumerate(kept):
        token = atoms[idx]
        conf.SetAtomPosition(
            i, (10 * token["x"] * image.width / image.height, 1 - 10 * token["y"], 0.0)
        )
    rw.AddConformer(conf)
    try:
        Chem.SanitizeMol(rw)
        repaired = Chem.MolToMolBlock(rw, kekulize=True)
        confirm = Chem.MolFromMolBlock(repaired, removeHs=False)
        if confirm is None or confirm.GetNumBonds() != rw.GetNumBonds():
            return raw
    except (ValueError, RuntimeError):
        return raw
    # Use the serialized bond order, because kekulization can change the
    # alternating assignment on a fused ring without changing its chemistry.
    parsed = Chem.MolFromMolBlock(repaired, sanitize=False, removeHs=False)
    kinds = {
        Chem.BondType.SINGLE: "single",
        Chem.BondType.DOUBLE: "double",
        Chem.BondType.TRIPLE: "triple",
        Chem.BondType.AROMATIC: "aromatic",
        Chem.BondType.DATIVE: "dative",
    }
    bonds = [
        dict(
            endpoint_atoms=[b.GetBeginAtomIdx(), b.GetEndAtomIdx()],
            bond_type=kinds[b.GetBondType()],
        )
        for b in parsed.GetBonds()
    ]
    return dict(
        raw,
        atoms=[atoms[i] for i in kept],
        bonds=bonds,
        molfile=repaired,
        smiles=Chem.MolToSmiles(confirm),
        _merged_image_positions=len(atoms) - len(kept),
    )


def _branch_formula(text):
    """Return a rooted group. Atom zero is the attachment in the printed formula."""
    import re
    from ocsr_geometry import _GROUPS, _EXTRA_GROUPS

    sides = {
        "Bu": "CCCC",
        "nBu": "CCCC",
        "Me": "C",
        "Et": "CC",
        "iPr": "C(C)C",
        "tBu": "C(C)(C)C",
        "Ph": "c1ccccc1",
        "Cy": "C1CCCCC1",
        "Bn": "Cc1ccccc1",
    }
    if text in sides:
        return sides[text]
    paired = re.fullmatch(r"N\(CH2CO2(Na|Li|K)\)2|\((Na|Li|K)O2CH2C\)2N", text)
    if paired:
        arm = "CC(=O)O[" + (paired[1] or paired[2]) + "]"
        return "N(" + arm + ")" + arm
    repeat = re.fullmatch(r"(?:Me\(CH2\)([1-9]\d?)|\(CH2\)([1-9]\d?)Me)", text)
    if repeat:
        count = int(repeat[1] or repeat[2])
        if 2 <= count <= 28:
            return "C" * (count + 1)
    saturated = re.fullmatch(r"(S?)C([1-9]\d?)H([1-9]\d?)", text)
    if saturated:
        carbons = int(saturated[2])
        if carbons <= 28 and int(saturated[3]) == 2 * carbons + 1:
            return saturated[1] + "C" * carbons
    numbered = re.fullmatch(r"(O|S)R([1-9]\d{0,2})|R([1-9]\d{0,2})(O|S)", text)
    if numbered:
        return (numbered[1] or numbered[4]) + "[" + (numbered[2] or numbered[3]) + "*]"
    charged = re.fullmatch(r"(?:CO2|COO)(Li|Na|K)\(([+-])\)", text)
    if charged:
        return "C(=O)O[" + charged[1] + charged[2] + "]"
    # Condensed terminal groups are printed in either reading direction.
    reverse = re.fullmatch(
        r"(n-?Bu|Bu|Me|Et|i-?Pr|t-?Bu|Ph|Cy|Bn)([2-4])(Sn|Si|P|B)", text
    )
    if reverse:
        side, count, atom = reverse.groups()
        text = atom + "(" + side + ")" + count
    match = re.fullmatch(
        r"(P|N|Si|Sn|C|B)(?:\((Me|Et|Bu|n-?Bu|i-?Pr|t-?Bu|Ph|Cy|Bn)\)|(Me|Et|Bu|nBu|iPr|tBu|Ph|Cy|Bn))([2-4])",
        text,
    )
    if match:
        center, paren, plain, count = match.groups()
        side = sides[(paren or plain).replace("-", "")]
        anchor = "[" + center + "]" if center in ("Sn", "Si") else center
        return anchor + ("(" + side + ")") * int(count)
    # Condensed organometallic/alkali formulas are often written with the
    # attachment atom at either end of the word. The full graph is checked
    # against the model's independently expanded output before acceptance.
    halide = re.fullmatch(r"(Mg|Zn)(Cl|Br|I)|(Cl|Br|I)(Mg|Zn)", text)
    if halide:
        metal, halogen = (halide[1], halide[2]) if halide[1] else (halide[4], halide[3])
        return "[" + metal + "]" + halogen
    for metal in ("Li", "Na", "K"):
        if text == "SO3" + metal:
            return "S(=O)(=O)O[" + metal + "]"
        if text in ("O" + metal, metal + "O"):
            return "O[" + metal + "]"
        if text in ("COO" + metal, metal + "OOC", "CO2" + metal, metal + "O2C"):
            return "C(=O)O[" + metal + "]"
    if text in ("CH2Li", "LiH2C", "CH2Na", "NaH2C"):
        return "C[Li]" if "Li" in text else "C[Na]"
    known = _GROUPS.get(text, ("", _EXTRA_GROUPS.get(text, "")))[1]
    if known and "." not in known:
        return known
    return None


def chelate_stereobonds(mol):
    """Double bonds whose geometry is constrained by a small coordination ring."""
    if not any(b.GetBondType() == Chem.BondType.DATIVE for b in mol.GetBonds()):
        return set()
    constrained = set()
    for cycle in Chem.GetSymmSSSR(mol, includeDativeBonds=True):
        nodes = list(cycle)
        if not 3 <= len(nodes) <= 7:
            continue
        bonds = [
            mol.GetBondBetweenAtoms(a, b) for a, b in zip(nodes, nodes[1:] + nodes[:1])
        ]
        if any(b.GetBondType() == Chem.BondType.DATIVE for b in bonds):
            constrained.update(
                b.GetIdx()
                for b in bonds
                if b.GetBondType() == Chem.BondType.DOUBLE
                and b.GetStereo() in (Chem.BondStereo.STEREOE, Chem.BondStereo.STEREOZ)
            )
    return constrained


def _ligand_signature(mol):
    compare = Chem.Mol(mol)
    for idx in chelate_stereobonds(compare):
        compare.GetBondWithIdx(idx).SetStereo(Chem.BondStereo.STEREONONE)
    return Chem.MolToSmiles(compare)


def expand_printed_branches(raw, image, *, confirmed_names=frozenset()):
    """Restore rooted groups using the expanded model graph or an exact terminal metal formula."""
    import re

    m = Chem.MolFromMolBlock(
        raw.get("molfile", ""), sanitize=False, removeHs=False, strictParsing=False
    )
    if m is None or not m.GetNumAtoms() or m.GetNumAtoms() != len(raw["atoms"]):
        return raw
    missing = [a.GetIdx() for a in m.GetAtoms() if not a.GetAtomicNum()]
    if not missing:
        return raw
    reference = Chem.MolFromSmiles(raw.get("smiles", ""))
    # The general model's free-text expansion can misparse a conventional
    # metal group. Use its printed formula only for a single attachment with
    # the identical CTAB alias. Explicitly drawn counterions stay separate.
    exact_labels = True
    has_metal_formula = False
    predicted = {tuple(sorted(b["endpoint_atoms"])) for b in raw["bonds"]}
    exported = {
        tuple(sorted((b.GetBeginAtomIdx(), b.GetEndAtomIdx()))) for b in m.GetBonds()
    }
    if predicted != exported or not predicted:
        return raw
    fragments = []
    for idx in missing:
        text = raw["atoms"][idx]["atom_symbol"].strip("[]")
        formula = _branch_formula(text)
        if not formula and re.fullmatch(r"S?C[1-9]\d?H[1-9]\d?\.", text):
            # Preserve the printed stop. This parse requires corroboration by
            # the independently decoded full molecular graph below.
            exact_labels = False
            formula = _branch_formula(text[:-1])
        if not formula:
            return raw
        local = Chem.MolFromSmiles(formula)
        if local is None or any(
            a.GetChiralTag() != Chem.ChiralType.CHI_UNSPECIFIED
            for a in local.GetAtoms()
        ):
            return raw
        anchor = m.GetAtomWithIdx(idx)
        exact_labels &= (
            anchor.GetDegree() == 1
            and anchor.HasProp("molFileAlias")
            and anchor.GetProp("molFileAlias") == text
            and anchor.GetBonds()[0].GetBondType() == Chem.BondType.SINGLE
        )
        has_metal_formula |= any(
            a.GetAtomicNum() in (3, 11, 12, 19, 30, 50) for a in local.GetAtoms()
        )
        fragments.append((idx, text, local))
    repeated_benzyl = [(idx, text) for idx, text, _ in fragments if "Bn" in text]
    if repeated_benzyl and exact_labels:
        pos, fit = _register(image, raw)
        if fit is not None:
            letters = _sequence_words(image)
            observed = {
                text
                for idx, text in repeated_benzyl
                if any(
                    t == text
                    and sc >= 0.88
                    and min(levels) >= 0.70
                    and l - 0.35 * fit[0] <= pos[idx, 0] <= r + 0.35 * fit[0]
                    and y - 0.4 * fit[0] <= pos[idx, 1] <= b + 0.4 * fit[0]
                    for t, sc, (l, y, r, b), levels in letters
                )
            }
            confirmed_names = set(confirmed_names) | observed
    from rdkit.Chem import rdDepictor

    rw = Chem.RWMol(m)
    ratio = image.width / image.height
    xy = np.array([(a["x"] * ratio, 1 - a["y"]) for a in raw["atoms"]])
    length = np.median([np.linalg.norm(xy[a] - xy[b]) for a, b in predicted])
    if not 0.001 < length < 1:
        return raw
    atoms = list(raw["atoms"])
    bonds = list(raw["bonds"])
    positions = list(xy)
    printed = []
    kinds = {
        Chem.BondType.SINGLE: "single",
        Chem.BondType.DOUBLE: "double",
        Chem.BondType.AROMATIC: "aromatic",
        Chem.BondType.TRIPLE: "triple",
    }
    for idx, text, local in fragments:
        root = Chem.Atom(local.GetAtomWithIdx(0))
        rw.ReplaceAtom(idx, root)
        ids = [idx] + [rw.AddAtom(a) for a in list(local.GetAtoms())[1:]]
        atoms[idx] = dict(atoms[idx], atom_symbol=root.GetSymbol())
        printed.append((text, ids))
        for bond in local.GetBonds():
            a, b = ids[bond.GetBeginAtomIdx()], ids[bond.GetEndAtomIdx()]
            rw.AddBond(a, b, bond.GetBondType())
            bonds.append(
                dict(endpoint_atoms=[a, b], bond_type=kinds[bond.GetBondType()])
            )
        if len(ids) == 1:
            continue
        rdDepictor.Compute2DCoords(local)
        layout = local.GetConformer().GetPositions()[:, :2]
        layout = (layout - layout[0]) * length / 1.5
        # Direct the expandable group away from its existing attachment.
        neighbors = [v for pair in predicted if idx in pair for v in pair if v != idx]
        away = xy[idx] - xy[neighbors].mean(axis=0)
        direction = layout[1:].mean(axis=0)
        if np.linalg.norm(away) > 1e-6 and np.linalg.norm(direction) > 1e-6:
            angle = np.arctan2(away[1], away[0]) - np.arctan2(
                direction[1], direction[0]
            )
            co, si = np.cos(angle), np.sin(angle)
            layout = layout @ np.array([[co, si], [-si, co]])
        for j, i in enumerate(ids[1:], 1):
            px, py = xy[idx] + layout[j]
            positions.append((px, py))
            atoms.append(
                dict(
                    atom_symbol=rw.GetAtomWithIdx(i).GetSymbol(), x=px / ratio, y=1 - py
                )
            )
    try:
        Chem.SanitizeMol(rw)
        signature = Chem.MolToSmiles(rw)
        if not (
            exact_labels
            and (
                has_metal_formula
                or all(name in confirmed_names for _, name, _ in fragments)
            )
        ) and (
            reference is None or _ligand_signature(rw) != _ligand_signature(reference)
        ):
            return raw
        conf = Chem.Conformer(len(positions))
        conf.Set3D(False)
        for i, (px, py) in enumerate(positions):
            conf.SetAtomPosition(i, (10 * px, 10 * py - 9, 0.0))
        rw.RemoveAllConformers()
        rw.AddConformer(conf)
        # Expanding a remote nickname keeps the source centre and wedge endpoint.
        # RDKit otherwise chooses a different neighbour when serializing a chiral centre.
        Chem.ReapplyMolBlockWedging(rw)
        block = Chem.MolToMolBlock(rw)
        reread = Chem.MolFromMolBlock(block, removeHs=False)
        if reread is None or Chem.MolToSmiles(reread) != signature:
            return raw
    except (ValueError, RuntimeError):
        return raw
    return dict(raw, molfile=block, atoms=atoms, bonds=bonds, _printed_groups=printed)


def _linear_alkyl_branch(center, first):
    branch = []
    previous, atom = center, first
    while len(branch) <= 5:
        bond = atom.GetOwningMol().GetBondBetweenAtoms(previous.GetIdx(), atom.GetIdx())
        if (
            atom.GetAtomicNum() != 6
            or atom.GetIsotope()
            or atom.GetFormalCharge()
            or atom.GetNumRadicalElectrons()
            or atom.GetIsAromatic()
            or atom.GetChiralTag() != Chem.ChiralType.CHI_UNSPECIFIED
            or atom.GetDegree() > 2
            or atom.IsInRing()
            or bond.GetBondType() != Chem.BondType.SINGLE
        ):
            return []
        branch.append(atom.GetIdx())
        rest = [n for n in atom.GetNeighbors() if n.GetIdx() != previous.GetIdx()]
        if not rest:
            return branch
        previous, atom = atom, rest[0]
    return []


def condense_printed_alkyltin(raw, image):
    """Reconcile three decoded carbon chains with a visible trialkyltin label."""
    from ocsr_service import crop_white_box, restore_model_pixel

    atoms = raw.get("atoms", ())
    tin = [i for i, a in enumerate(atoms) if a["atom_symbol"].strip("[]") == "Sn"]
    if len(tin) != 1 or raw.get("_printed_groups"):
        return raw
    m = Chem.MolFromMolBlock(raw["molfile"], removeHs=False)
    if m is None or m.GetNumAtoms() != len(atoms):
        return raw
    idx = tin[0]
    center = m.GetAtomWithIdx(idx)
    if (
        center.GetAtomicNum() != 50
        or center.GetDegree() != 4
        or center.GetFormalCharge()
        or center.GetIsotope()
        or center.GetChiralTag() != Chem.ChiralType.CHI_UNSPECIFIED
    ):
        return raw
    branches = [_linear_alkyl_branch(center, a) for a in center.GetNeighbors()]
    box = crop_white_box(image)
    pos = np.array(
        [restore_model_pixel(a, box, raw.get("_projection_pad", 5)) for a in atoms]
    )
    edges = np.array([b["endpoint_atoms"] for b in raw["bonds"]])
    drawn = {tuple(sorted(pair)) for pair in edges}
    if drawn != {
        tuple(sorted((b.GetBeginAtomIdx(), b.GetEndAtomIdx()))) for b in m.GetBonds()
    }:
        return raw
    length = np.median(np.linalg.norm(pos[edges[:, 0]] - pos[edges[:, 1]], axis=1))
    if not 5 < length < 140:
        return raw
    counts = {"SnBu3": 4, "Bu3Sn": 4, "n-Bu3Sn": 4, "SnEt3": 2, "SnMe3": 1, "Me3Sn": 1}
    matches = []
    for name, score, margin, (l, t, r, b), _ in _printed_label_readings(image):
        count = counts.get(name)
        if not count or score < 0.58 or margin < 0.075:
            continue
        near = [arm for arm in branches if arm and abs(len(arm) - count) <= 1]
        if len(near) != 3 or sum(len(arm) == count for arm in near) < 2:
            continue
        # A decoded condensed group can occupy several synthetic bond lengths.
        # Its label still has to lie close to the tin and on the side opposite
        # the substituent that stays connected to it.
        detached = {i for arm in near for i in arm}
        (neighbor,) = [
            n.GetIdx() for n in center.GetNeighbors() if n.GetIdx() not in detached
        ]
        target = np.array(
            [
                l + 0.25 * (r - l) if name.startswith("Sn") else r - 0.25 * (r - l),
                (t + b) / 2,
            ]
        )
        delta = target - pos[idx]
        if np.linalg.norm(delta) > 2.8 * length:
            continue
        if (
            np.linalg.norm(delta) > 0.55 * length
            and np.dot(delta, pos[idx] - pos[neighbor]) <= 0
        ):
            continue
        matches.append((name, detached))
    if len(matches) != 1:
        return raw
    name, detached = matches[0]
    if len(detached) == 3 * counts[name]:
        return dict(raw, _printed_groups=[(name, [idx] + sorted(detached))])
    rw = Chem.RWMol(m)
    alias = Chem.Atom(0)
    alias.SetProp("molFileAlias", name)
    rw.ReplaceAtom(idx, alias)
    for j in sorted(detached, reverse=True):
        rw.RemoveAtom(j)
    kept = [j for j in range(len(atoms)) if j not in detached]
    remap = {j: k for k, j in enumerate(kept)}
    bonds = [
        dict(b, endpoint_atoms=[remap[v] for v in b["endpoint_atoms"]])
        for b in raw["bonds"]
        if not any(v in detached for v in b["endpoint_atoms"])
    ]
    tokens = [
        dict(atoms[j], atom_symbol="[" + name + "]") if j == idx else atoms[j]
        for j in kept
    ]
    try:
        Chem.SanitizeMol(rw)
        Chem.ReapplyMolBlockWedging(rw)
        block = Chem.MolToMolBlock(rw)
        reread = Chem.MolFromMolBlock(block, removeHs=False)
        if reread is None or Chem.MolToSmiles(reread) != Chem.MolToSmiles(rw):
            return raw
        condensed = dict(raw, atoms=tokens, bonds=bonds, molfile=block)
        expanded = expand_printed_branches(condensed, image)
        if expanded.get("_printed_groups"):
            # Several different decodes can collapse onto the same formula.
            # Their agreement on the repaired group is not independent evidence
            # about other parts of the molecule.
            expanded["_view_signature"] = Chem.MolToSmiles(m)
            return expanded
    except (ValueError, RuntimeError):
        pass
    return raw


def restore_source_waves(raw, image):
    """A continuous wavy stroke at a stereocenter denotes unspecified configuration."""
    from ocsr_geometry import Bonds, wavy_single_bonds
    from ocsr_service import crop_white_box, restore_model_pixel

    tokens = raw.get("atoms", ())
    predicted = raw.get("bonds", ())
    directions = {
        frozenset(b["endpoint_atoms"])
        for b in predicted
        if b["bond_type"] in ("solid wedge", "dashed wedge")
    }
    if not directions:
        return raw
    lines = raw["molfile"].splitlines()
    if len(lines) < 4 or "V2000" not in lines[3]:
        return raw
    mol = Chem.MolFromMolBlock(raw["molfile"], removeHs=False)
    if mol is None or mol.GetNumAtoms() != len(tokens):
        return raw
    start = 4 + len(tokens)
    wedges = {}
    for j in range(mol.GetNumBonds()):
        row = lines[start + j]
        if row[6:9].strip() != "1" or row[9:12].strip() not in ("1", "6"):
            continue
        a, b = int(row[:3]) - 1, int(row[3:6]) - 1
        if frozenset((a, b)) not in directions or mol.GetAtomWithIdx(
            a
        ).GetChiralTag() not in (
            Chem.ChiralType.CHI_TETRAHEDRAL_CW,
            Chem.ChiralType.CHI_TETRAHEDRAL_CCW,
        ):
            continue
        if int(lines[4 + a][39:42].strip() or 0):
            continue
        wedges[(a, b)] = start + j
    if not wedges:
        return raw
    xy = np.array([(atom["x"], -atom["y"]) for atom in tokens])
    ct = mol.GetConformer().GetPositions()[:, :2]
    if min(np.ptp(xy, axis=0)) < 1e-5 or min(np.ptp(ct, axis=0)) < 1e-5:
        return raw
    if (
        np.max(
            abs(
                (xy - xy.min(axis=0)) / np.ptp(xy, axis=0)
                - (ct - ct.min(axis=0)) / np.ptp(ct, axis=0)
            )
        )
        > 0.025
    ):
        return raw
    box = crop_white_box(image)
    pos = np.array(
        [restore_model_pixel(t, box, raw.get("_projection_pad", 5)) for t in tokens]
    )
    ends = np.array([b["endpoint_atoms"] for b in predicted])
    length = np.median(np.linalg.norm(pos[ends[:, 0]] - pos[ends[:, 1]], axis=1))
    points = [(t["atom_symbol"], *p) for t, p in zip(tokens, pos)]
    edges = Bonds([(a, b, 1) for a, b in wedges], {})
    waves = wavy_single_bonds(image, (points, edges, length), collect=True)
    if not waves:
        return raw
    centers = {a for a, b in waves}
    for a, b in waves:
        j = wedges[(a, b)]
        lines[j] = lines[j][:9] + "  0" + lines[j][12:]
    block = "\n".join(lines) + "\n"
    checked = Chem.MolFromMolBlock(block, removeHs=False)
    if checked is None:
        return raw
    for a, b in zip(mol.GetAtoms(), checked.GetAtoms()):
        expected = (
            Chem.ChiralType.CHI_UNSPECIFIED
            if a.GetIdx() in centers
            else a.GetChiralTag()
        )
        if b.GetChiralTag() != expected:
            return raw
    if any(
        a.GetStereo() != b.GetStereo()
        for a, b in zip(mol.GetBonds(), checked.GetBonds())
    ):
        return raw
    pairs = {frozenset(pair) for pair in waves}
    bonds = [
        dict(b, bond_type="single") if frozenset(b["endpoint_atoms"]) in pairs else b
        for b in predicted
    ]
    return dict(
        raw,
        bonds=bonds,
        molfile=block,
        smiles=Chem.MolToSmiles(checked),
        _wavy_pairs=[*raw.get("_wavy_pairs", ()), *waves],
    )


def discard_isolated_punctuation(raw):
    """Drop detached OCR punctuation only when token and molfile alias agree."""
    atoms = raw.get("atoms") or []
    marks = {",", ".", "，", "。", ":"}
    suspect = {
        i for i, a in enumerate(atoms) if a.get("atom_symbol", "").strip("[]") in marks
    }
    if not suspect or not raw.get("bonds"):
        return raw
    mol = Chem.MolFromMolBlock(
        raw.get("molfile", ""), sanitize=False, removeHs=False, strictParsing=False
    )
    if mol is None or mol.GetNumAtoms() != len(atoms):
        return raw
    bonded = {i for bond in raw["bonds"] for i in bond["endpoint_atoms"]}
    remove = set()
    for i in suspect - bonded:
        a = mol.GetAtomWithIdx(i)
        if (
            not a.GetAtomicNum()
            and not a.GetDegree()
            and not a.GetIsotope()
            and not a.GetFormalCharge()
            and a.HasProp("molFileAlias")
            and a.GetProp("molFileAlias") == atoms[i]["atom_symbol"].strip("[]")
        ):
            remove.add(i)
    if not remove:
        return raw
    kept = [i for i in range(len(atoms)) if i not in remove]
    idx = {old: new for new, old in enumerate(kept)}
    filtered = Chem.RWMol(mol)
    for i in sorted(remove, reverse=True):
        filtered.RemoveAtom(i)
    try:
        Chem.SanitizeMol(filtered)
        Chem.ReapplyMolBlockWedging(filtered)
        block = Chem.MolToMolBlock(filtered)
        again = Chem.MolFromMolBlock(block, removeHs=False)
        if again is None or Chem.MolToSmiles(again) != Chem.MolToSmiles(filtered):
            return raw
    except (ValueError, RuntimeError):
        return raw
    bonds = [
        dict(b, endpoint_atoms=[idx[i] for i in b["endpoint_atoms"]])
        for b in raw["bonds"]
    ]
    return dict(
        raw,
        atoms=[atoms[i] for i in kept],
        bonds=bonds,
        molfile=block,
        smiles=Chem.MolToSmiles(again),
    )


@lru_cache(128)
def _element_typefaces(word):
    bank = []
    for name in (
        "times.ttf",
        "timesbd.ttf",
        "arial.ttf",
        "arialbd.ttf",
        "calibri.ttf",
        "calibrib.ttf",
    ):
        try:
            font = ImageFont.truetype(name, 42)
        except OSError:
            continue
        canvas = Image.new("L", (110, 85))
        ImageDraw.Draw(canvas).text((2, 0), word, font=font, fill=255)
        a = np.asarray(canvas)
        x, y, w, h = cv2.boundingRect((a > 75).astype("uint8"))
        sample = a[y : y + h, x : x + w]
        bank.append(sample)
    return bank


def _element_readings(im, x, y, length, words):
    # Search only within the predicted token center. Anti-aliased neighboring
    # bonds can touch a serif at its corner and merge all connected components.
    ink = 255 - np.asarray(im.convert("RGB")).min(axis=2)
    radius = max(8, min(int(length * 0.29), 18))
    rows = {}
    for word in words:
        score = 0
        for glyph in _element_typefaces(word):
            for h in range(
                max(6, int(0.32 * length)), min(48, int(0.92 * length)) + 1, 2
            ):
                w = max(2, round(h * glyph.shape[1] / glyph.shape[0]))
                templ = cv2.resize(glyph, (w, h), interpolation=cv2.INTER_AREA)
                l = max(0, round(x - w * 0.5 - radius))
                r = min(im.width, round(x + w * 0.5 + radius + 1))
                t = max(0, round(y - h * 0.5 - radius))
                b = min(im.height, round(y + h * 0.5 + radius + 1))
                if r - l < w or b - t < h:
                    continue
                match = cv2.matchTemplate(ink[t:b, l:r], templ, cv2.TM_CCOEFF_NORMED)
                _, val, _, (mx, my) = cv2.minMaxLoc(match)
                val -= (
                    0.07 * np.hypot(mx + l + w * 0.5 - x, my + t + h * 0.5 - y) / radius
                )
                score = max(val, score)
        rows[word] = round(float(score), 4)
    return sorted(rows.items(), key=lambda r: -r[1])


def check_element_letters(raw, image):
    """Resolve lookalike metallic element symbols against the original printed word."""
    alternatives = {
        "Ca": ("Ca", "Cu", "Co", "Cr", "Cd", "Cl", "Ce"),
        "Cu": ("Cu", "Ca", "Co", "Cr", "Cd", "Cl", "Ce"),
        "Ir": ("Ir", "In", "Ni", "Ii"),
        "In": ("In", "Ir", "Ni", "Ii"),
    }
    tokens = raw.get("atoms", [])
    suspects = [
        i
        for i, t in enumerate(tokens)
        if t.get("atom_symbol", "").strip("[]") in alternatives
    ]
    if not suspects or not raw.get("bonds") or max(image.size) > 1800:
        return raw
    graph = Chem.MolFromMolBlock(raw.get("molfile", ""), sanitize=False, removeHs=False)
    if graph is None or graph.GetNumAtoms() != len(tokens):
        return raw
    from ocsr_service import crop_white_box, restore_model_pixel

    box = crop_white_box(image)
    points = np.array(
        [restore_model_pixel(t, box, raw.get("_projection_pad", 5)) for t in tokens]
    )
    ends = np.array([b["endpoint_atoms"] for b in raw["bonds"]])
    length = np.median(np.linalg.norm(points[ends[:, 0]] - points[ends[:, 1]], axis=1))
    if not 12 <= length <= 110:
        return raw
    corrections = {}
    lines = None
    for i in suspects:
        atom = graph.GetAtomWithIdx(i)
        word = tokens[i]["atom_symbol"].strip("[]")
        if (
            word != atom.GetSymbol()
            or atom.HasQuery()
            or atom.GetIsotope()
            or atom.GetFormalCharge()
        ):
            continue
        readings = _element_readings(image, *points[i], length, alternatives[word])
        best, score = readings[0]
        if (
            best in alternatives
            and best != word
            and score >= 0.80
            and score - readings[1][1] >= 0.04
            and score - dict(readings)[word] >= 0.075
        ):
            corrections[i] = best
        elif score < 0.80:
            if lines is None:
                lines = _sequence_words(image)
            optical = _small_element_word(
                image, points[i], alternatives[word], word, lines
            )
            if optical in alternatives:
                corrections[i] = optical
    if not corrections:
        return raw
    # Change only the CTAB element column; preserve wedges, directional
    # coordination, charge fields, isotope labels, and the original layout.
    lines = raw["molfile"].splitlines()
    if "V3000" in lines[3]:
        begin = lines.index("M  V30 BEGIN ATOM") + 1
        for i, symbol in corrections.items():
            fields = lines[begin + i].split()
            if (
                len(fields) < 7
                or fields[2] != str(i + 1)
                or fields[3] != graph.GetAtomWithIdx(i).GetSymbol()
            ):
                return raw
            fields[3] = symbol
            lines[begin + i] = "M  V30 " + " ".join(fields[2:])
    else:
        for i, symbol in corrections.items():
            line = lines[4 + i]
            if line[31:34].strip() != graph.GetAtomWithIdx(i).GetSymbol():
                return raw
            lines[4 + i] = line[:31] + f"{symbol:<3}" + line[34:]
    block = "\n".join(lines) + "\n"
    restored = Chem.MolFromMolBlock(block, removeHs=False)
    if restored is None or restored.GetNumBonds() != graph.GetNumBonds():
        return raw
    atoms = list(tokens)
    for i, symbol in corrections.items():
        atoms[i] = dict(tokens[i], atom_symbol=symbol)
    return dict(raw, atoms=atoms, molfile=block, smiles=Chem.MolToSmiles(restored))


_METAL_LABELS = (
    "MgBr MgCl MgI ZnBr ZnCl MgF BrMg ClMg BrZn ClZn HgBr CH2Li LiH2C CH2Cl CH2Br CH2OH CH3Li CH2I CH3 CH2 CH3Cl EtLi "
    "SnMe3 SnMe2 SnMe SiMe3 SiMe2 SiMe SnEt3 SnBu3 Bu3Sn n-Bu3Sn t-Bu3Sn Me3Sn Me3Si Zn2+ Zn+ Zn Zn2- Mg2+ Cu2+ Fe2+ Fe3+ "
    "Mg Br Cl OEt OMe Et Me H2O NH2 CH2Ph CH2CH3 CO2H CO2Li CH2Na"
).split()


def _printed_label_image(word, face, mode):
    f = ImageFont.truetype(face, 44)
    small = ImageFont.truetype(face, 30 if mode else 44)
    canvas = Image.new("L", (230, 95))
    d = ImageDraw.Draw(canvas)
    x = 3
    for j, ch in enumerate(word):
        digit = ch.isdigit() or ch in "+-"
        # In an ionic formula the magnitude and sign share a superscript.
        raised = ch in "+-" and j > 0 or ch.isdigit() and word.endswith(("+", "-"))
        use = small if digit and mode else f
        baseline = 54 + ((-17 if raised else 9) if digit and mode else 0)
        d.text((x, baseline), ch, font=use, fill=255, anchor="ls")
        x += d.textlength(ch, font=use)
    a = np.asarray(canvas)
    x, y, ww, h = cv2.boundingRect((a > 68).astype("uint8"))
    return a[y : y + h, x : x + ww]


@lru_cache(1)
def _printed_label_bank():
    imgs = []
    aspects = []
    names = []
    for word in _METAL_LABELS:
        for f in (
            "arial.ttf",
            "arialbd.ttf",
            "times.ttf",
            "timesbd.ttf",
            "calibri.ttf",
            "calibrib.ttf",
        ):
            for mode in [0, 1] if any(c.isdigit() or c in "+-" for c in word) else [0]:
                try:
                    a = _printed_label_image(word, f, mode)
                except OSError:
                    continue
                h, ww = a.shape
                vec = (
                    cv2.resize(a, (52, 28), interpolation=cv2.INTER_AREA)
                    .ravel()
                    .astype("float32")
                )
                vec -= vec.mean()
                vec /= max(0.01, np.linalg.norm(vec))
                names.append(word)
                imgs.append(vec)
                aspects.append(ww / h)
    return names, np.array(imgs), np.log(aspects)


def _word_boxes(mask):
    n, _, stats, _ = cv2.connectedComponentsWithStats(mask)
    parts = sorted(
        (int(x), int(y), int(x + w), int(y + h))
        for x, y, w, h, area in stats[1:]
        if 2 <= h <= 75 and area >= 3 and w < 5.3 * h
    )
    groups = set(parts)
    for seed in parts:
        group = seed
        for _ in range(6):
            x, y, r, b = group
            h = b - y
            neighbors = [
                q
                for q in parts
                if r - 0.18 * h <= q[0] <= r + 0.55 * h
                and q[2] > r
                and q[1] <= b + 0.15 * h
                and q[3] >= y - 0.15 * h
                and q[3] - q[1] <= 1.9 * h
            ]
            if not neighbors:
                break
            a, c, e, f = min(
                neighbors,
                key=lambda z: max(0, z[0] - r) + 0.25 * abs(z[1] + z[3] - y - b),
            )
            group = (x, min(y, c), e, max(b, f))
            if group[2] - x > 5.5 * (group[3] - group[1]):
                break
            groups.add(group)
    # The last subscript can extend below the preceding glyph while ending at
    # the same column, particularly at a page edge.
    for x, y, r, b in list(groups):
        h = b - y
        if r - x < 1.6 * h:
            continue
        for a, c, e, f in parts:
            if (
                r - 0.70 * h <= a <= r + 0.12 * h
                and r - 0.12 * h <= e <= r + 0.35 * h
                and b - 0.18 * h <= c <= b + 0.12 * h
                and b < f <= b + 0.56 * h
            ):
                groups.add((x, y, max(r, e), f))
    return groups


def _printed_label_readings(im, minh=6, element_prefix=False):
    a = 255 - np.asarray(im.convert("RGB")).min(2)
    level = np.percentile(a[a > 30], 90) if (a > 30).any() else 255
    candidates = _word_boxes((a > max(50, 0.45 * level)).astype("uint8"))
    names, bankimgs, aspect = _printed_label_bank()
    patches = []
    bounds = []
    ratios = []
    for box in candidates:
        x, y, r, b = box
        if b - y < minh or not 0.85 < (r - x) / (b - y) < 5.4:
            continue
        patch = (
            cv2.resize(a[y:b, x:r], (52, 28), interpolation=cv2.INTER_AREA)
            .ravel()
            .astype("float32")
        )
        patch -= patch.mean()
        patch /= max(0.01, np.linalg.norm(patch))
        patches.append(patch)
        bounds.append(box)
        ratios.append(np.log((r - x) / (b - y)))
    if not bounds:
        return []
    scores = np.array(patches) @ bankimgs.T - 0.24 * abs(
        np.array(ratios)[:, None] - aspect
    )
    found = []
    for box, rank in zip(bounds, scores):
        order = np.argsort(rank)[::-1]
        best = names[order[0]]
        if element_prefix and best.startswith(("SnMe", "SiMe")):
            alternatives = [j for j in order if not names[j].startswith(best[:4])]
            second = alternatives[0]
            found.append(
                (
                    best[:4],
                    float(rank[order[0]]),
                    float(rank[order[0]] - rank[second]),
                    box,
                    names[second],
                )
            )
            continue
        other = next(
            i
            for i in order
            if names[i] != best and not (best == "CH2Li" and names[i] == "CH3Li")
        )
        value = rank[order[0]]
        margin = value - rank[other]
        if value > 0.53:
            found.append(
                (
                    best,
                    round(float(value), 3),
                    round(float(margin), 3),
                    box,
                    names[other],
                )
            )
    return sorted(found, key=lambda z: -z[1])


def _parenthesized_charges(image):
    """Read detached (+) and (−) as three ink components with opposed parentheses."""
    gray = np.asarray(image.convert("RGB")).min(axis=2)
    ink = gray < 178
    _, _, stats, _ = cv2.connectedComponentsWithStats(ink.astype("uint8"))
    parts = [
        (int(x), int(y), int(w), int(h))
        for x, y, w, h, n in stats[1:]
        if n >= 3 and h <= 60
    ]
    marks = []
    arcs = [(x, y, w, h) for x, y, w, h in parts if 7 <= h and 1 < w <= 0.45 * h]
    for x, y, w, h in arcs:
        for u, v, s, t in arcs:
            if (
                not 0.66 * h < u - x - w < 2.4 * h
                or abs(t - h) > 0.19 * h
                or abs(y - v) > 0.16 * h
            ):
                continue

            def curve(cx, cy, ww, hh):
                yy, xx = np.nonzero(ink[cy : cy + hh, cx : cx + ww])
                middle = xx[(yy > hh * 0.28) & (yy < hh * 0.72)]
                ends = xx[(yy < hh * 0.20) | (yy > hh * 0.78)]
                return middle.mean() - ends.mean() if len(middle) and len(ends) else 0

            if curve(x, y, w, h) > -0.38 or curve(u, v, s, t) < 0.38:
                continue
            inner = [
                p
                for p in parts
                if x + w <= p[0]
                and p[0] + p[2] <= u
                and abs(p[1] + 0.5 * p[3] - y - 0.5 * h) < 0.24 * h
            ]
            if len(inner) != 1:
                continue
            a, b, c, d = inner[0]
            if not 0.26 * h <= c <= 1.05 * h:
                continue
            charge = 0
            if d <= max(2, 0.20 * h) and c >= 2.5 * d:
                charge = -1
            elif 0.55 * c <= d <= 1.5 * c and min(c, d) >= 4:
                cross = ink[b : b + d, a : a + c]
                if (
                    cross[d // 2].mean() > 0.70
                    and cross[:, c // 2].mean() > 0.70
                    and cross.mean() < 0.69
                ):
                    charge = 1
            if charge:
                marks.append((x, y, u + s, max(y + h, v + t), charge))
    return marks


def verify_printed_metals(raw, image):
    """Check complete terminal labels and superscript metal charges against source ink."""
    import re
    from ocsr_service import crop_white_box, restore_model_pixel

    atoms = raw.get("atoms", [])
    if not raw.get("bonds") or len(atoms) > 150 or max(image.size) > 1800:
        return raw
    mol = Chem.MolFromMolBlock(
        raw.get("molfile", ""), sanitize=False, removeHs=False, strictParsing=False
    )
    if mol is None or mol.GetNumAtoms() != len(atoms):
        return raw
    box = crop_white_box(image)
    pos = np.array(
        [restore_model_pixel(t, box, raw.get("_projection_pad", 5)) for t in atoms]
    )
    edited = Chem.RWMol(mol)
    tokens = list(atoms)
    patched = set()
    readings = _printed_label_readings(image)
    for text, score, margin, (left, top, right, bottom), _ in readings:
        if score < 0.72 or margin < 0.06:
            continue
        h = bottom - top
        charge = re.fullmatch(r"(Zn|Mg|Fe|Cu)([23])([+-])", text)
        if charge:
            element, number, sign = charge.groups()
            possible = [
                i
                for i, a in enumerate(mol.GetAtoms())
                if a.GetSymbol() == element
                and left - h * 0.45 <= pos[i, 0] <= right + h * 0.45
                and top - h <= pos[i, 1] <= bottom + h
            ]
            if len(possible) == 1:
                i = possible[0]
                value = int(number) * (1 if sign == "+" else -1)
                if (
                    i not in patched
                    and mol.GetAtomWithIdx(i).GetFormalCharge() != value
                ):
                    edited.GetAtomWithIdx(i).SetFormalCharge(value)
                    tokens[i] = dict(atoms[i], atom_symbol=f"[{element}{sign}{number}]")
                    patched.add(i)
            continue
        if not re.fullmatch(
            r"(?:(?:Mg|Zn)(?:I|Br|Cl)|(?:I|Br|Cl)(?:Mg|Zn)|CH2(?:Li|Na)|(?:Li|Na)H2C|SnMe[23]|Me[23]Sn|(?:n-|t-)?Bu3Sn|SnBu3)",
            text,
        ):
            continue
        inside = [
            i
            for i, (x, y) in enumerate(pos)
            if left - 0.45 * h <= x <= right + 0.45 * h
            and top - 0.65 * h <= y <= bottom + 0.65 * h
        ]
        if any(i in patched for i in inside):
            continue
        if len(inside) == 2 and re.fullmatch(r"(Mg|Zn)(Br|Cl|I)", text):
            # Some decoders emit both the whole formula and its terminal halogen.
            metal, halogen = re.fullmatch(r"(Mg|Zn)(Br|Cl|I)", text).groups()
            for i, j in (inside, inside[::-1]):
                a, b = mol.GetAtomWithIdx(i), mol.GetAtomWithIdx(j)
                if (
                    b.GetSymbol() == halogen
                    and b.GetDegree() == 1
                    and mol.GetBondBetweenAtoms(i, j)
                    and a.GetDegree() == 2
                    and atoms[i]["atom_symbol"].strip("[]") == text
                    and not a.GetAtomicNum()
                ):
                    edited.ReplaceAtom(i, Chem.Atom(metal))
                    tokens[i] = dict(atoms[i], atom_symbol=metal)
                    patched.add(i)
            continue
        if len(inside) != 1:
            continue
        i = inside[0]
        atom = mol.GetAtomWithIdx(i)
        if (
            atom.GetDegree() != 1
            or atom.GetIsotope()
            or atom.GetFormalCharge()
            or atom.GetBonds()[0].GetBondType() != Chem.BondType.SINGLE
        ):
            continue
        other = atom.GetNeighbors()[0].GetIdx()
        if left <= pos[other, 0] <= right and top <= pos[other, 1] <= bottom:
            continue
        if atom.GetAtomicNum() not in (0, 6, 12, 14, 30, 50):
            continue
        if tokens[i]["atom_symbol"].strip("[]") == text:
            continue
        new = Chem.Atom(0)
        new.SetProp("molFileAlias", text)
        edited.ReplaceAtom(i, new)
        tokens[i] = dict(atoms[i], atom_symbol="[" + text + "]")
        patched.add(i)
    # A parenthesized charge printed immediately after an alkali carboxylate
    # belongs to that label. Require the visible word, an unambiguous adjoining
    # sign, and the corresponding terminal atom in the decoded graph.
    ionic_words = [
        item
        for item in readings
        if item[0] in ("CO2Li", "CO2Na", "CO2K") and item[1] >= 0.54 and item[2] >= 0.04
    ]
    if ionic_words:
        marks = _parenthesized_charges(image)
        for text, _, _, (l, t, r, b), _ in ionic_words:
            h = b - t
            sign = [
                charge
                for x, y, x2, y2, charge in marks
                if r - 0.35 * h <= x <= r + h
                and t - 1.8 * h <= y < t
                and t - 0.75 * h <= y2 <= t + 0.28 * h
            ]
            if len(sign) != 1:
                continue
            roots = []
            for atom in mol.GetAtoms():
                i = atom.GetIdx()
                if (
                    not atom.GetAtomicNum()
                    and atom.HasProp("molFileAlias")
                    and atom.GetProp("molFileAlias") == text
                    and atom.GetDegree() == 1
                    and l - h <= pos[i, 0] <= r + h
                    and t - 2 * h <= pos[i, 1] <= b + 2 * h
                ):
                    roots.append(i)
                    continue
                if (
                    atom.GetSymbol() != text[3:]
                    or atom.GetDegree() != 1
                    or atom.GetFormalCharge()
                    or i in patched
                ):
                    continue
                donor = atom.GetNeighbors()[0]
                if donor.GetSymbol() != "O" or not any(
                    n.GetSymbol() == "C"
                    and any(
                        b.GetBondType() == Chem.BondType.DOUBLE
                        and b.GetOtherAtom(n).GetSymbol() == "O"
                        for b in n.GetBonds()
                    )
                    for n in donor.GetNeighbors()
                ):
                    continue
                if (
                    r - 1.4 * h <= pos[i, 0] <= r + 4 * h
                    and t - 2 * h <= pos[i, 1] <= b + 2 * h
                ):
                    roots.append(i)
            if len(roots) == 1:
                i = roots[0]
                symbol = mol.GetAtomWithIdx(i).GetSymbol()
                marker = "+" if sign[0] > 0 else "-"
                if mol.GetAtomWithIdx(i).GetAtomicNum():
                    edited.GetAtomWithIdx(i).SetFormalCharge(sign[0])
                    tokens[i] = dict(tokens[i], atom_symbol=f"[{symbol}{marker}]")
                else:
                    label = text + "(" + marker + ")"
                    edited.GetAtomWithIdx(i).SetProp("molFileAlias", label)
                    tokens[i] = dict(tokens[i], atom_symbol="[" + label + "]")
                patched.add(i)
    if not patched:
        return raw
    try:
        Chem.SanitizeMol(edited)
        Chem.ReapplyMolBlockWedging(edited)
        block = Chem.MolToMolBlock(edited)
        restored = Chem.MolFromMolBlock(block, removeHs=False)
        if restored is None or Chem.MolToSmiles(restored) != Chem.MolToSmiles(edited):
            return raw
    except (ValueError, RuntimeError):
        return raw
    return dict(raw, atoms=tokens, molfile=block)


def verify_tetraalkyl_element(raw, image):
    """Use the visible metal prefix while retaining the independently traced substituents."""
    from ocsr_service import crop_white_box, restore_model_pixel

    groups = raw.get("_printed_groups", ())
    tetra = [
        (label, ids)
        for label, ids in groups
        if label in ("SnMe3", "SiMe3") and len(ids) == 4
    ]
    if not tetra:
        return raw
    readings = _printed_label_readings(image, element_prefix=True)
    if not readings:
        return raw
    mol = Chem.MolFromMolBlock(raw["molfile"], sanitize=False, removeHs=False)
    if (
        mol is None
        or len(raw["atoms"]) != mol.GetNumAtoms()
        or "V2000" not in raw["molfile"].splitlines()[3]
    ):
        return raw
    box = crop_white_box(image)
    tokens = list(raw["atoms"])
    lines = raw["molfile"].splitlines()
    updates = {}
    for label, ids in tetra:
        idx = ids[0]
        atom = mol.GetAtomWithIdx(idx)
        if (
            atom.GetSymbol() != label[:2]
            or atom.GetDegree() != 4
            or any(a.GetAtomicNum() != 6 for a in atom.GetNeighbors())
        ):
            continue
        x, y = restore_model_pixel(tokens[idx], box)
        possible = [
            (score, word[:2])
            for word, score, margin, (l, t, r, b), _ in readings
            if word in ("SnMe", "SiMe")
            and score >= 0.60
            and margin >= 0.20
            and l - 0.2 * (b - t) <= x <= l + 0.62 * (r - l)
            and t - 0.25 * (b - t) <= y <= b + 0.25 * (b - t)
        ]
        if not possible:
            continue
        symbol = max(possible)[1]
        if symbol == label[:2]:
            continue
        row = lines[4 + idx]
        if row[31:34].strip() != atom.GetSymbol():
            continue
        lines[4 + idx] = row[:31] + f"{symbol:<3}" + row[34:]
        tokens[idx] = dict(tokens[idx], atom_symbol=symbol)
        updates[idx] = symbol + "Me3"
    if not updates:
        return raw
    block = "\n".join(lines) + "\n"
    reread = Chem.MolFromMolBlock(block, removeHs=False)
    if reread is None:
        return raw
    return dict(
        raw,
        molfile=block,
        smiles=Chem.MolToSmiles(reread),
        atoms=tokens,
        _printed_groups=[(updates.get(ids[0], text), ids) for text, ids in groups],
    )


@lru_cache(1)
def _salt_word_reader():
    import json
    from pathlib import Path

    directory = Path(__file__).resolve().parent
    try:
        labels = json.loads((directory / "ocsr_salt_words.json").read_text("utf8"))
        net = cv2.dnn.readNetFromONNX(str(directory / "ocsr_salt_words.onnx"))
    except (OSError, ValueError, cv2.error):
        return None
    return net, labels


def _pack_salt_word(a):
    h, w = a.shape
    target_w = min(108, max(3, round(w * 22 / h)))
    img = cv2.resize(a, (target_w, 22), interpolation=cv2.INTER_CUBIC)
    canvas = np.zeros((28, 112), np.float32)
    canvas[3:25, 2 : 2 + target_w] = img.astype("float32") / max(20.0, float(img.max()))
    return canvas


def _salt_word_boxes(a):
    ranges = set()
    ink = a[a > 35]
    if not len(ink):
        return []
    maxink = np.percentile(ink, 95)
    for threshold in (0.22, 0.38, 0.55):
        mask = (a > max(25, threshold * maxink)).astype("uint8")
        ranges.update(_word_boxes(mask))
        for span in (2, 3):
            closed = cv2.morphologyEx(
                mask, cv2.MORPH_CLOSE, np.ones((1, span), np.uint8)
            )
            n, lab, st, cen = cv2.connectedComponentsWithStats(closed)
            for x, y, dx, dy, ar in st[1:]:
                if not 4 <= dy <= 50 or not 1.3 <= dx / dy <= 8.2:
                    continue
                mask2 = mask[y : y + dy, max(0, x - 1) : x + dx + 1]
                l, t, ww, hh = cv2.boundingRect(mask2)
                if ww and hh:
                    ranges.add(
                        (max(0, x - 1) + l, y + t, max(0, x - 1) + l + ww, y + t + hh)
                    )
    return [
        (x, y, r, b)
        for x, y, r, b in ranges
        if 4 <= b - y <= 50 and 1.1 <= (r - x) / (b - y) <= 8.2
    ]


def _read_salt_words(im):
    bundle = _salt_word_reader()
    if bundle is None:
        return []
    net, words = bundle
    a = 255 - np.min(np.asarray(im.convert("RGB")), axis=2)
    boxes = _salt_word_boxes(a)
    out = []
    for begin in range(0, len(boxes), 128):
        chosen = boxes[begin : begin + 128]
        batch = np.stack([_pack_salt_word(a[y:b, x:r]) for x, y, r, b in chosen])[
            :, None
        ]
        net.setInput(batch)
        log = net.forward()
        if log.ndim != 2 or log.shape[1] != len(words):
            return []
        prob = np.exp(log - log.max(axis=1, keepdims=True))
        prob /= prob.sum(axis=1, keepdims=True)
        for box, p in zip(chosen, prob):
            j = int(p.argmax())
            out.append((words[j], round(float(p[j]), 4), tuple(int(i) for i in box)))
    return sorted(out, key=lambda r: -r[1])


def restore_printed_phosphate(raw, image):
    """Recover the two distinct alkali-oxygen attachments in a printed disalt."""
    from ocsr_service import restore_model_pixel, crop_white_box

    tokens = raw.get("atoms", ())
    centers = [i for i, a in enumerate(tokens) if a["atom_symbol"].strip("[]") == "P"]
    if len(centers) != 1 or raw.get("_printed_groups"):
        return raw
    p = centers[0]
    if not any(t["atom_symbol"].strip("[]") in ("Na", "Li", "K") for t in tokens):
        return raw
    m = Chem.MolFromMolBlock(raw.get("molfile", ""), removeHs=False)
    if (
        not m
        or m.GetNumAtoms() != len(tokens)
        or m.GetAtomWithIdx(p).GetAtomicNum() != 15
    ):
        return raw
    center = m.GetAtomWithIdx(p)
    if center.GetDegree() != 4 or center.GetFormalCharge() or center.GetIsotope():
        return raw
    if Chem.GetMolSubstanceGroups(m) or m.GetStereoGroups():
        return raw
    drawing = {tuple(sorted(b["endpoint_atoms"])) for b in raw["bonds"]}
    if drawing != {
        tuple(sorted((e.GetBeginAtomIdx(), e.GetEndAtomIdx()))) for e in m.GetBonds()
    }:
        return raw
    oxo = []
    outside = []
    salt_arms = {}
    for atom in center.GetNeighbors():
        idx = atom.GetIdx()
        bond = m.GetBondBetweenAtoms(p, idx)
        if (
            atom.GetAtomicNum() == 8
            and not atom.GetFormalCharge()
            and not atom.GetIsotope()
        ):
            if bond.GetBondType() == Chem.BondType.DOUBLE and atom.GetDegree() == 1:
                oxo.append(idx)
                continue
            others = [n for n in atom.GetNeighbors() if n.GetIdx() != p]
            if bond.GetBondType() == Chem.BondType.SINGLE and all(
                n.GetSymbol() in ("Na", "Li", "K")
                and n.GetDegree() == 1
                and not n.GetIsotope()
                and not n.GetFormalCharge()
                for n in others
            ):
                salt_arms[idx] = [n.GetIdx() for n in others]
                continue
        outside.append(idx)
    if len(outside) != 1 or len(salt_arms) != 2 or len(oxo) != 1:
        return raw
    leaves = [v for a in salt_arms.values() for v in a]
    if not 2 <= len(leaves) <= 4:
        return raw
    elements = {m.GetAtomWithIdx(v).GetSymbol() for v in leaves}
    if len(elements) != 1:
        return raw
    metal = elements.pop()
    outside = outside[0]
    exterior = m.GetAtomWithIdx(outside)
    if exterior.GetDegree() < 2 or exterior.GetAtomicNum() not in (6, 7, 8):
        return raw
    label = "PO3" + metal + "2"
    reads = _read_salt_words(image)
    box = crop_white_box(image)
    xy = np.array(
        [restore_model_pixel(a, box, raw.get("_projection_pad", 5)) for a in tokens]
    )
    lengths = [np.linalg.norm(xy[a] - xy[b]) for a, b in drawing]
    valid = [v for v in lengths if v > 2]
    if not valid:
        return raw
    reach = np.median(valid)
    if not 4 < reach < 180:
        return raw
    matches = []
    for word, prob, (l, t, r, b) in reads:
        if word not in (label, "O" + label) or prob < 0.57:
            continue
        if word.startswith("OP") and exterior.GetAtomicNum() != 8:
            continue
        if (
            max(l - xy[p, 0], xy[p, 0] - r, t - xy[p, 1], xy[p, 1] - b, 0)
            > 1.25 * reach
        ):
            continue
        matches.append((word, prob, (l, t, r, b)))
    if not matches:
        return raw
    # Prefer the entire label, including ester oxygen, over a matching suffix.
    word, _, _ = max(matches, key=lambda v: (v[0].startswith("OP"), v[1]))
    a1, a2 = salt_arms
    members = [p, *oxo, a1, a2, *leaves]
    if word.startswith("OP"):
        members.insert(0, outside)
    if all(len(ids) == 1 for ids in salt_arms.values()):
        return dict(raw, _printed_groups=[(word, members)])
    rw = Chem.RWMol(m)
    hold = {}
    spare = []
    for a, ids in salt_arms.items():
        ids = sorted(
            ids,
            key=lambda idx: (
                m.GetBondBetweenAtoms(a, idx).GetBondType() != Chem.BondType.SINGLE
            ),
        )
        for idx in ids:
            rw.RemoveBond(a, idx)
        if ids:
            hold[a] = ids[0]
            spare.extend(ids[1:])
    for a in salt_arms:
        if a not in hold:
            hold[a] = spare.pop()
        rw.AddBond(a, hold[a], Chem.BondType.SINGLE)
    discard = set(spare)
    kept = [i for i in range(len(tokens)) if i not in discard]
    remap = {i: j for j, i in enumerate(kept)}
    for idx in sorted(discard, reverse=True):
        rw.RemoveAtom(idx)
    try:
        Chem.SanitizeMol(rw)
        Chem.ReapplyMolBlockWedging(rw)
        block = Chem.MolToMolBlock(rw)
        again = Chem.MolFromMolBlock(block, removeHs=False)
        if not again or Chem.MolToSmiles(rw) != Chem.MolToSmiles(again):
            return raw
    except (RuntimeError, ValueError):
        return raw
    bonds = [
        dict(b, endpoint_atoms=[remap[i] for i in b["endpoint_atoms"]])
        for b in raw["bonds"]
        if not set(b["endpoint_atoms"]).intersection(leaves)
    ]
    bonds.extend(
        dict(endpoint_atoms=[remap[a], remap[idx]], bond_type="single")
        for a, idx in hold.items()
    )
    return dict(
        raw,
        molfile=block,
        smiles=Chem.MolToSmiles(again),
        atoms=[tokens[i] for i in kept],
        bonds=bonds,
        _printed_groups=[(word, [remap[i] for i in members if i in remap])],
        _view_signature=Chem.MolToSmiles(m),
    )


_SEQUENCE_GLYPHS = ["?"] + list(
    "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz()+-•"
)


def _sequence_strip(a):
    h, w = a.shape
    ww = min(120, max(2, round(w * 24 / h)))
    data = np.zeros((32, 128), np.float32)
    pix = cv2.resize(a, (ww, 24), interpolation=cv2.INTER_CUBIC)
    data[3:27, 3 : 3 + ww] = pix.astype("float32") / max(27.0, float(pix.max()))
    return data


@lru_cache(1)
def _sequence_net():
    from pathlib import Path

    try:
        return cv2.dnn.readNetFromONNX(
            str(Path(__file__).resolve().with_name("ocsr_condensed_sequence.onnx"))
        )
    except cv2.error:
        return None


def _sequence_words(image):
    net = _sequence_net()
    if net is None:
        return []
    ink = 255 - np.asarray(image.convert("RGB")).min(axis=2)
    boxes = _salt_word_boxes(ink)
    lines = []
    for offset in range(0, len(boxes), 96):
        chunk = boxes[offset : offset + 96]
        net.setInput(
            np.stack([_sequence_strip(ink[t:b, l:r]) for l, t, r, b in chunk])[:, None]
        )
        pred = net.forward()
        for logits, box in zip(pred, chunk):
            logits = logits.reshape(len(_SEQUENCE_GLYPHS), -1)
            k = logits.argmax(axis=0)
            used = (k != 0) & (k != np.r_[0, k[:-1]])
            if not used.any():
                continue
            exp = np.exp(logits - logits.max(axis=0, keepdims=True))
            prob = exp / exp.sum(axis=0, keepdims=True)
            levels = prob[k[used], np.flatnonzero(used)]
            text = "".join(_SEQUENCE_GLYPHS[ch] for ch in k[used])
            lines.append(
                (
                    text,
                    float(np.exp(np.log(levels.clip(1e-7)).mean())),
                    box,
                    tuple(map(float, levels)),
                )
            )
    return lines


def _saturated_labels(lines):
    import re

    readings = []
    for word, score, box, _ in lines:
        hit = re.fullmatch(r"(S?C)([1-9]\d?)H([1-9]\d?)", word)
        if hit and int(hit[3]) == 2 * int(hit[2]) + 1 and score >= 0.72:
            readings.append((word, score, box))
    # Subscripts may be segmented more cleanly in overlapping windows. A
    # carbon-index reading and a hydrogen-index reading must agree in number
    # and share the H glyph at the same position.
    for word, score, b1, levels in lines:
        pre = re.fullmatch(r"(S?C)([1-9]\d?)H", word)
        if not pre or score < 0.79:
            continue
        for suffix, sq, b2, lev in lines:
            m = re.fullmatch(r"H([1-9]\d?)", suffix)
            if not m or sq < 0.79 or int(m[1]) != 2 * int(pre[2]) + 1:
                continue
            x, y, r, b = b1
            l, t, rr, bb = b2
            hh = max(b - y, bb - t)
            if (
                l <= x
                or rr <= r
                or not 0.12 * hh <= r - l <= 1.4 * hh
                or abs(y - t) > 0.36 * hh
                or abs(b - bb) > 0.4 * hh
            ):
                continue
            readings.append(
                (word + m[1], min(score, sq), (x, min(y, t), rr, max(b, bb)))
            )
    # Inner readouts of SC... must not be used as a second independent label.
    picked = []
    for word, score, box in sorted(readings, key=lambda row: (-row[1], -len(row[0]))):
        x, y, r, b = box
        overlaps = [
            t
            for t in picked
            if min(r, t[2][2]) - max(x, t[2][0]) > 0.45 * min(r - x, t[2][2] - t[2][0])
            and min(b, t[2][3]) > max(y, t[2][1])
        ]
        if not overlaps:
            picked.append((word, score, box))
    return picked


def _alkyl_chains(mol, tokens):
    ends = []
    for leaf in mol.GetAtoms():
        if leaf.GetAtomicNum() != 6 or leaf.GetDegree() != 1:
            continue
        prev = None
        now = leaf
        arm = []
        while (
            now.GetAtomicNum() == 6
            and now.GetDegree() <= 2
            and now.GetHybridization() == Chem.HybridizationType.SP3
            and not now.GetFormalCharge()
            and not now.GetIsotope()
            and not now.GetNumRadicalElectrons()
            and now.GetChiralTag() == Chem.ChiralType.CHI_UNSPECIFIED
            and not now.IsInRing()
            and tokens[now.GetIdx()]["atom_symbol"] == "C"
        ):
            arm.append(now.GetIdx())
            nxt = [a for a in now.GetNeighbors() if a.GetIdx() != prev]
            if len(nxt) != 1:
                break
            n = nxt[0]
            bond = mol.GetBondBetweenAtoms(now.GetIdx(), n.GetIdx())
            if bond.GetBondType() != Chem.BondType.SINGLE:
                break
            prev, now = now.GetIdx(), n
        if 4 <= len(arm) <= 40 and now.GetIdx() not in arm:
            ends.append((arm[::-1], now.GetIdx()))
    return ends


def restore_alkyl_labels(raw, image):
    import re
    from ocsr_service import crop_white_box, restore_model_pixel

    tokens = raw.get("atoms", [])
    if len(tokens) < 8 or sum(t.get("atom_symbol") == "C" for t in tokens) < 4:
        return raw
    symbols = {t["atom_symbol"].strip("[]") for t in tokens}
    if not symbols.intersection(
        {
            "Li",
            "Na",
            "Mg",
            "Al",
            "K",
            "Ca",
            "Fe",
            "Cu",
            "Zn",
            "Pd",
            "Rh",
            "Sn",
            "Ag",
            "Ru",
            "Pt",
            "Ir",
            "Au",
        }
    ):
        return raw
    m = Chem.MolFromMolBlock(raw.get("molfile", ""), removeHs=False)
    if not m or m.GetNumAtoms() != len(tokens):
        return raw
    existing = raw.get("_printed_groups", ())
    covered = {i for _, members in existing for i in members}
    chains = [
        (arm, a) for arm, a in _alkyl_chains(m, tokens) if not covered.intersection(arm)
    ]
    if not chains or m.GetStereoGroups() or Chem.GetMolSubstanceGroups(m):
        return raw
    pred = {tuple(sorted(b["endpoint_atoms"])) for b in raw["bonds"]}
    if pred != {
        tuple(sorted((b.GetBeginAtomIdx(), b.GetEndAtomIdx()))) for b in m.GetBonds()
    }:
        return raw
    lines = _sequence_words(image)
    labels = _saturated_labels(lines) + _terminal_methylene_labels(lines, image)
    if not labels:
        return raw
    box = crop_white_box(image)
    pad = raw.get("_projection_pad", 5)
    xy = np.array([restore_model_pixel(a, box, pad) for a in tokens])
    lengths = [np.linalg.norm(xy[a] - xy[b]) for a, b in pred]
    ls = [q for q in lengths if q > 2]
    if not ls:
        return raw
    L = np.median(ls)
    candidates = []
    for name, score, (l, t, r, b) in labels:
        count = re.search(r"C(\d+)", name)
        carbon = int(count[1]) if count else int(re.search(r"\)(\d+)", name)[1]) + 1
        sulfur = name.startswith("S")
        if not 3 <= carbon <= 28:
            continue
        center = np.array([(l + r) / 2, (t + b) / 2])
        for arm, attach in chains:
            external = m.GetAtomWithIdx(attach)
            if sulfur and (
                external.GetAtomicNum() != 16
                or external.GetDegree() != 2
                or external.GetFormalCharge()
                or external.GetIsotope()
            ):
                continue
            if (
                not sulfur
                and external.GetAtomicNum() == 16
                and any(q[0].startswith("SC") for q in labels)
            ):
                continue
            members = [attach] + arm if sulfur else arm
            distance = min(np.linalg.norm(xy[j] - center) for j in members)
            if distance > 2 * L:
                continue
            candidates.append((name, center, members, distance / L))
    chosen = []
    occupied = set()
    for name, center, members, distance in sorted(candidates, key=lambda t: t[3]):
        if occupied.intersection(members):
            continue
        if any(np.linalg.norm(center - old[1]) < 0.1 for old in chosen):
            continue
        if any(
            np.linalg.norm(center - c) < 0.1
            and mem != members
            and cost < distance + 0.75
            for _, c, mem, cost in candidates
        ):
            continue
        chosen.append((name, center, members))
        occupied.update(members)
    if not chosen:
        return raw
    # Keep all separately decoded aliases outside the substituted groups.
    if any(not a.GetAtomicNum() and a.GetIdx() not in occupied for a in m.GetAtoms()):
        return raw
    rw = Chem.RWMol(m)
    drop = set()
    new = list(tokens)
    for name, center, members in chosen:
        root = members[0]
        alias = Chem.Atom(0)
        alias.SetProp("molFileAlias", name)
        rw.ReplaceAtom(root, alias)
        l, t, r, b = box
        new[root] = dict(
            new[root],
            atom_symbol="[" + name + "]",
            x=(center[0] - l + pad) / (r - l + 2 * pad),
            y=(center[1] - t + pad) / (b - t + 2 * pad),
        )
        drop.update(members[1:])
    for i in sorted(drop, reverse=True):
        rw.RemoveAtom(i)
    keep = [i for i in range(len(tokens)) if i not in drop]
    idx = {old: new for new, old in enumerate(keep)}
    bs = [
        dict(e, endpoint_atoms=[idx[j] for j in e["endpoint_atoms"]])
        for e in raw["bonds"]
        if not drop.intersection(e["endpoint_atoms"])
    ]
    try:
        Chem.SanitizeMol(rw)
        Chem.ReapplyMolBlockWedging(rw)
        condensed = dict(
            raw, atoms=[new[i] for i in keep], bonds=bs, molfile=Chem.MolToMolBlock(rw)
        )
        expanded = expand_printed_branches(
            condensed, image, confirmed_names={q[0] for q in chosen}
        )
        if expanded.get("_printed_groups"):
            preserved = [
                (word, [idx[i] for i in members]) for word, members in existing
            ]
            return dict(
                expanded,
                _printed_groups=preserved + expanded["_printed_groups"],
                _view_signature=raw.get("_view_signature") or Chem.MolToSmiles(m),
            )
    except (ValueError, RuntimeError):
        pass
    return raw


def read_numbered_variable(raw, image):
    """Read a nearby printed R index independently of the structural decoder."""
    import re

    atoms = raw.get("atoms", ())
    sites = [
        (i, int(m[1]))
        for i, a in enumerate(atoms)
        if (m := re.fullmatch(r"\[(\d{2,3})\*\]", a["atom_symbol"]))
    ]
    if len(sites) != 1 or any(a["atom_symbol"] == "*" for a in atoms):
        return raw
    idx, predicted = sites[0]
    if not raw.get("bonds"):
        return raw
    pos, fit = _register(image, raw)
    if fit is None:
        return raw
    length = fit[0]
    best = {}
    for text, confidence, (l, t, r, b), levels in _sequence_words(image):
        m = re.fullmatch(r"R([1-9]\d{1,2})", text)
        if not m or confidence < 0.60 or min(levels) < 0.24:
            continue
        x, y = pos[idx]
        distance = np.hypot(max(l - x, x - r, 0), max(t - y, y - b, 0))
        if distance > max(0.8 * length, 1.3 * (b - t)):
            continue
        n = int(m[1])
        best[n] = max(best.get(n, 0.0), confidence)
    if not best:
        return raw
    ranked = sorted(best, key=best.get, reverse=True)
    if len(ranked) > 1 and best[ranked[0]] - best[ranked[1]] < 0.12:
        return raw
    number = ranked[0]
    return dict(
        raw,
        _printed_r_number=number,
        _printed_r_matches=number == predicted,
        _printed_r_sites=[
            (j, t) for j, t in raw.get("_printed_r_sites", ()) if j != idx
        ]
        + ([(idx, "R" + str(number))] if number == predicted else []),
    )


def _marker_picture(image, box, element, follow_stroke):
    """Replace a single printed word on a temporary image used for verification."""
    l, t, r, b = box
    scale = 3
    cx, cy = (l + r - 1) / 2, (t + b - 1) / 2
    height = b - t
    picture = image.copy()
    ImageDraw.Draw(picture).rectangle((l, t, r - 1, b - 1), fill="white")
    buf = picture.resize(
        (picture.width * scale, picture.height * scale), Image.Resampling.BICUBIC
    )
    draw = ImageDraw.Draw(buf)
    font = ImageFont.truetype("arial.ttf", round(height * 1.65 * scale))
    if not follow_stroke:
        draw.text(
            (round(cx * scale), round(cy * scale)),
            element,
            font=font,
            fill="black",
            anchor="mm",
        )
        return buf, scale
    # Locate the incident bond outside the label, including oblique strokes.
    ink = 255 - np.min(np.asarray(picture), axis=2)
    rays = []
    for theta in np.arange(0, 2 * np.pi, np.pi / 60):
        dx, dy = np.cos(theta), np.sin(theta)
        for offset in np.linspace(-0.3, 0.3, 5):
            ox, oy = cx - offset * dy * (r - l), cy + offset * dx * height
            tx = (
                (r - ox) / dx
                if dx > 0.0001
                else (l - 1 - ox) / dx
                if dx < -0.0001
                else 1e6
            )
            ty = (
                (b - oy) / dy
                if dy > 0.0001
                else (t - 1 - oy) / dy
                if dy < -0.0001
                else 1e6
            )
            step = min(tx, ty)
            px, py = ox + step * dx, oy + step * dy
            for gap in (0, 1, 2):
                u = np.arange(gap, gap + max(4, round(1.05 * height)))
                xx = np.float32(px + u * dx)[None, :]
                yy = np.float32(py + u * dy)[None, :]
                profile = cv2.remap(ink, xx, yy, cv2.INTER_LINEAR)[0]
                rays.append(
                    (float(np.mean(profile)) / 255 - 0.012 * gap, px, py, dx, dy)
                )
    confidence, px, py, dx, dy = max(rays)
    if confidence < 0.12:
        return None, scale
    # Anchor both marker spellings on the same measured contact.
    base = ImageFont.truetype("arial.ttf", round(height * 1.75 * scale))
    l0, t0, r0, b0 = draw.textbbox((0, 0), "Br", font=base)
    xf, yf = (
        scale * px - dx * ((r0 - l0) / 2 + 1.5 * scale),
        scale * py - dy * ((b0 - t0) / 2 + 1.5 * scale),
    )
    l0, t0, r0, b0 = draw.textbbox((0, 0), element, font=font)
    draw.text(
        (round(xf - (r0 - l0) / 2 - l0), round(yf - (b0 - t0) / 2 - t0)),
        element,
        font=font,
        fill="black",
    )
    return buf, scale


def _check_marker_pair(engine, image, box, follow_stroke, expected, cache):
    import tempfile
    from pathlib import Path
    from ocsr_service import crop_white_box, restore_model_pixel

    accepted = []
    with tempfile.TemporaryDirectory(prefix="ocsr-word-", dir=cache) as temp:
        for element in ("Cl", "Br"):
            test, scale = _marker_picture(image, box, element, follow_stroke)
            if test is None:
                return None
            filename = Path(temp) / (element + ".png")
            test.save(filename)
            candidate = engine.recognize(filename, return_atoms=True)
            mol = Chem.MolFromMolBlock(candidate.get("molfile", ""), removeHs=False)
            if mol is None or mol.GetNumAtoms() != len(candidate.get("atoms", ())):
                return None
            hits = []
            for atom in mol.GetAtoms():
                if (
                    atom.GetSymbol() != element
                    or atom.GetDegree() != 1
                    or atom.GetFormalCharge()
                ):
                    continue
                j = atom.GetIdx()
                if candidate["atoms"][j]["atom_symbol"].strip("[]") != element:
                    continue
                rw = Chem.RWMol(mol)
                rw.ReplaceAtom(j, Chem.Atom(0))
                Chem.SanitizeMol(rw)
                signature = Chem.MolToSmiles(rw)
                if signature in expected:
                    hits.append((signature, j))
            if len(hits) != 1:
                return None
            signature, j = hits[0]
            if accepted and accepted[0][0] != signature:
                return None
            bounds = crop_white_box(test)
            pixels = np.array(
                [restore_model_pixel(a, bounds, 5) for a in candidate["atoms"]]
            )
            accepted.append((signature, j, candidate, (pixels + 0.5) / scale - 0.5))
    return accepted[-1]


def _contract_printed_fragments(mol, root, remove, replace_by_carbon=None):
    rw = Chem.RWMol(mol)
    rw.ReplaceAtom(root, Chem.Atom(0))
    if replace_by_carbon is not None:
        rw.ReplaceAtom(replace_by_carbon, Chem.Atom(6))
    for i in sorted(remove, reverse=True):
        rw.RemoveAtom(i)
    Chem.SanitizeMol(rw)
    return Chem.MolToSmiles(rw)


def _candidate_marker_site(raw, mol):
    # A protection-group abbreviation can be decoded twice, once as a ring
    # and once as a detached isotope. A genuinely separate isotope is kept.
    frags = Chem.GetMolFrags(mol)
    if len(frags) == 2:
        tritium = [
            f[0]
            for f in frags
            if len(f) == 1
            and mol.GetAtomWithIdx(f[0]).GetAtomicNum() == 1
            and mol.GetAtomWithIdx(f[0]).GetIsotope() == 3
        ]
        pattern = Chem.MolFromSmarts(
            "[C;R1;D3]1[CH2;R1][CH2;R1][CH2;R1][CH2;R1][O;R1]1"
        )
        rings = mol.GetSubstructMatches(pattern)
        if len(tritium) == len(rings) == 1:
            ring = rings[0]
            if any(
                mol.GetAtomWithIdx(i).GetChiralTag() != Chem.ChiralType.CHI_UNSPECIFIED
                for i in ring
            ):
                return None
            expected = _contract_printed_fragments(
                mol, ring[0], set(ring[1:]) | set(tritium)
            )
            return "THP", {expected}, ring, tritium
    if len(frags) != 1 or raw.get("_printed_groups"):
        return None
    pattern = Chem.MolFromSmarts("[S;D4](=[O;D1])(=[O;D1])[O;D2][Na,K,Li;D1]")
    clusters = mol.GetSubstructMatches(pattern)
    if len(clusters) != 2:
        return None
    first, second = clusters
    neighbors = []
    for cluster in clusters:
        outside = [
            a.GetIdx()
            for a in mol.GetAtomWithIdx(cluster[0]).GetNeighbors()
            if a.GetIdx() not in cluster
        ]
        if len(outside) != 1:
            return None
        neighbors.append(outside[0])
    if (
        neighbors[0] != neighbors[1]
        or mol.GetAtomWithIdx(neighbors[0]).GetAtomicNum() != 6
    ):
        return None
    e = mol.GetAtomWithIdx(first[-1]).GetSymbol()
    if mol.GetAtomWithIdx(second[-1]).GetSymbol() != e:
        return None
    a, b = [raw["atoms"][c[0]] for c in clusters]
    if max(abs(a[k] - b[k]) for k in ("x", "y")) > 0.016:
        return None
    if any(
        mol.GetAtomWithIdx(i).GetIsotope() or mol.GetAtomWithIdx(i).GetFormalCharge()
        for i in (*first, *second)
    ):
        return None
    no_second = _contract_printed_fragments(mol, first[0], set(first[1:]) | set(second))
    methyl = _contract_printed_fragments(
        mol, first[0], set(first[1:]) | set(second[1:]), second[0]
    )
    return "SO3" + e, {no_second, methyl}, first, second


def verify_fragment_word(raw, image, engine, cache):
    from ocsr_service import crop_white_box

    if max(image.size) > 1200 or raw.get("_wavy_pairs"):
        return raw
    tokens = raw.get("atoms", ())
    words = [a["atom_symbol"].strip("[]") for a in tokens]
    if "3H" not in words and not (
        words.count("S") >= 2 and any(words.count(s) >= 2 for s in ("Na", "Li", "K"))
    ):
        return raw
    mol = Chem.MolFromMolBlock(raw.get("molfile", ""), removeHs=False)
    if (
        not mol
        or mol.GetNumAtoms() != len(tokens)
        or mol.GetStereoGroups()
        or Chem.GetMolSubstanceGroups(mol)
    ):
        return raw
    bonds = {tuple(sorted(b["endpoint_atoms"])) for b in raw["bonds"]}
    if bonds != {
        tuple(sorted((b.GetBeginAtomIdx(), b.GetEndAtomIdx()))) for b in mol.GetBonds()
    }:
        return raw
    site = _candidate_marker_site(raw, mol)
    if not site:
        return raw
    label, expected, group, extra = site
    readings = [
        (score, box)
        for word, score, box, _ in _sequence_words(image)
        if word == label and score > 0.83
    ]
    if not readings:
        return raw
    score, box = max(readings)
    if any(
        min(box[2], b[2]) <= max(box[0], b[0]) or min(box[3], b[3]) <= max(box[1], b[1])
        for _, b in readings
    ):
        return raw
    try:
        alternate = _check_marker_pair(
            engine, image, box, label == "THP", expected, cache
        )
    except (ValueError, RuntimeError, OSError, cv2.error):
        return raw
    if alternate is None:
        return raw
    if label == "THP":
        removed = extra[0]
        rw = Chem.RWMol(mol)
        rw.RemoveAtom(removed)
        Chem.SanitizeMol(rw)
        Chem.ReapplyMolBlockWedging(rw)
        block = Chem.MolToMolBlock(rw)
        confirm = Chem.MolFromMolBlock(block, removeHs=False)
        if confirm is None or Chem.MolToSmiles(confirm) != Chem.MolToSmiles(rw):
            return raw
        remap = lambda i: i - int(i > removed)
        existing = [
            (name, [remap(i) for i in ids])
            for name, ids in raw.get("_printed_groups", ())
        ]
        existing.append((label, [remap(i) for i in group]))
        return dict(
            raw,
            atoms=[a for i, a in enumerate(tokens) if i != removed],
            bonds=[
                dict(b, endpoint_atoms=[remap(i) for i in b["endpoint_atoms"]])
                for b in raw["bonds"]
            ],
            molfile=block,
            smiles=Chem.MolToSmiles(confirm),
            _printed_groups=existing,
            _marker_confirmed=True,
        )
    _, idx, candidate, pixels = alternate
    cm = Chem.MolFromMolBlock(candidate["molfile"], removeHs=False)
    rw = Chem.RWMol(cm)
    alias = Chem.Atom(0)
    alias.SetProp("molFileAlias", label)
    rw.ReplaceAtom(idx, alias)
    l, t, r, b = crop_white_box(image)
    pad = raw.get("_projection_pad", 5)
    pixels[idx] = [(box[0] + box[2]) / 2, (box[1] + box[3]) / 2]
    atoms = [
        dict(
            a,
            x=(p[0] - l + pad) / (r - l + 2 * pad),
            y=(p[1] - t + pad) / (b - t + 2 * pad),
        )
        for a, p in zip(candidate["atoms"], pixels)
    ]
    atoms[idx]["atom_symbol"] = "[" + label + "]"
    Chem.SanitizeMol(rw)
    Chem.ReapplyMolBlockWedging(rw)
    corrected = expand_printed_branches(
        dict(
            candidate, atoms=atoms, molfile=Chem.MolToMolBlock(rw), _projection_pad=pad
        ),
        image,
        confirmed_names={label},
    )
    if not corrected.get("_printed_groups"):
        return raw
    return dict(
        corrected, _view_signature=Chem.MolToSmiles(mol), _marker_confirmed=True
    )


def crossed_rails(image, xy, i, j):
    vec = xy[j] - xy[i]
    length = np.linalg.norm(vec)
    if not 15 <= length <= 240:
        return False
    off = np.linspace(-0.26, 0.26, 65)
    ts = np.linspace(0.12, 0.88, 39)
    normal = np.array([-vec[1], vec[0]]) / length
    sample = xy[i] + ts[:, None, None] * vec + off[None, :, None] * normal * length
    gray = 255 - np.min(np.asarray(image.convert("RGB")), axis=2)
    rows = cv2.remap(gray, sample.astype("float32"), None, cv2.INTER_LINEAR).astype(
        float
    )
    if np.quantile(rows.max(axis=1), 0.12) < 80:
        return False
    # Both arms must extend through the interior, merge at an actual crossing,
    # and separate again on the other side.
    widths = []
    middles = []
    for row in rows:
        peaks = (
            np.flatnonzero(
                (row[1:-1] >= row[:-2])
                & (row[1:-1] > row[2:])
                & (row[1:-1] > max(45, 0.50 * row.max()))
            )
            + 1
        )
        spans = [
            (off[b] - off[a], 0.5 * (off[a] + off[b]))
            for x, a in enumerate(peaks)
            for b in peaks[x + 1 :]
            if 0.04 < off[b] - off[a] < 0.30
            and min(row[a], row[b]) - row[a : b + 1].min() > 0.18 * row.max()
        ]
        if spans:
            width, mid = max(spans)
        else:
            width = 0.0
            mid = off[int(row.argmax())]
        widths.append(width)
        middles.append(mid)
    widths = np.asarray(widths)
    middles = np.asarray(middles)
    left = (ts >= 0.15) & (ts <= 0.31)
    right = (ts >= 0.69) & (ts <= 0.85)
    if min(np.mean(widths[left] > 0.05), np.mean(widths[right] > 0.05)) < 0.55:
        return False
    middle = (ts >= 0.36) & (ts <= 0.64)
    if np.mean(widths[middle] < 0.035) < 0.43:
        return False
    if max(np.std(middles[left]), np.std(middles[right])) > 0.035:
        return False
    if max(abs(np.mean(middles[left])), abs(np.mean(middles[right]))) > 0.13:
        return False
    return True


def count_crossed_rails(image, points, candidate, possible):
    confirmed = 0
    labels = None
    for edge in possible:
        i, j = edge["begin"], edge["end"]
        if crossed_rails(image, points, i, j):
            confirmed += 1
            continue
        symbols = [candidate["atoms"][k]["symbol"] for k in (i, j)]
        if sorted(symbols) != ["C", "N"]:
            continue
        # The visible bond begins at the boundary of a printed letter.
        # Locate that boundary on the image before sampling either rail.
        if labels is None:
            ink = 255 - np.min(np.asarray(image.convert("RGB")), axis=2)
            _, labels, stats, centers = cv2.connectedComponentsWithStats(
                (ink > 75).astype("uint8")
            )
        n, c = (i, j) if symbols[0] == "N" else (j, i)
        v = points[c] - points[n]
        length = np.linalg.norm(v)
        if not 15 <= length <= 240 or len(centers) < 2:
            continue
        label = 1 + int(np.argmin(np.linalg.norm(centers[1:] - points[n], axis=1)))
        x, y, width, height, _ = stats[label]
        if (
            not 0.12 * length < width < 0.68 * length
            or not 0.16 * length < height < 0.70 * length
            or np.linalg.norm(centers[label] - points[n]) > 0.12 * length
        ):
            continue
        yy, xx = np.nonzero(labels[y : y + height, x : x + width] == label)
        extent = ((np.column_stack((xx + x, yy + y)) - points[n]) @ v / length**2).max()
        if not 0.08 < extent < 0.38:
            continue
        clipped = points.copy()
        clipped[n] += extent * v
        if crossed_rails(image, clipped, i, j):
            confirmed += 1
    return confirmed


def terminal_arms_are_plain(mol):
    """Permit a ring-only bond-order decision with matching peripheral single bonds."""
    return all(
        b.IsInRing()
        or (
            b.GetBondType() == Chem.BondType.SINGLE
            and b.GetStereo() == Chem.BondStereo.STEREONONE
            and min(b.GetBeginAtom().GetDegree(), b.GetEndAtom().GetDegree()) == 1
        )
        for b in mol.GetBonds()
    ) and all(
        a.GetChiralTag() == Chem.ChiralType.CHI_UNSPECIFIED
        for a in mol.GetAtoms()
        if not a.IsInRing()
    )


def _visible_rail_count(im, xy, left, right):
    vec = xy[right] - xy[left]
    L = np.linalg.norm(vec)
    if L < 6:
        return None
    side = np.array([-vec[1], vec[0]]) / L
    off = np.linspace(-0.38, 0.38, 81)
    t = np.linspace(0.25, 0.75, 19)
    q = xy[left] + t[:, None, None] * vec + off[None, :, None] * L * side
    v = cv2.remap(
        255 - np.min(np.asarray(im), axis=2),
        q.astype("float32"),
        None,
        cv2.INTER_LINEAR,
    )
    profile = np.median(v, axis=0)
    peaks = [
        j
        for j in range(3, 78)
        if profile[j] >= profile[j - 1]
        and profile[j] > profile[j + 1]
        and profile[j] > 48
    ]
    if not peaks:
        return None
    strength = profile[peaks].max()
    if strength < 75:
        return None
    # Require a consistently resolved stroke in most longitudinal slices.
    p = max(peaks, key=lambda j: profile[j])
    rep = (v[:, max(0, p - 2) : p + 3].max(axis=1) > strength * 0.47).mean()
    if rep < 0.80:
        return None
    doubles = []
    for ia, a in enumerate(peaks):
        for b in peaks[ia + 1 :]:
            if not 0.065 * 80 / 0.76 < b - a < 0.29 * 80 / 0.76:
                continue
            vmin = profile[a : b + 1].min()
            lower = min(profile[a], profile[b])
            prom = (lower - vmin) / max(1.0, strength)
            if prom > 0.20 and lower > 0.43 * strength:
                doubles.append((round(float(prom), 2), a, b))
    if doubles:
        return 2
    strong = [i for i in peaks if profile[i] > 0.38 * strength]
    if (
        len(strong) == 1
        and abs(off[p]) < 0.15
        and np.median(v[:, [9, -10]], axis=0).max() < 0.22 * strength
        and np.count_nonzero(profile > 0.5 * strength) * 0.76 / 80 < 0.14
    ):
        return 1
    return None


def _bond_skeleton(mol):
    # Preserve elements, isotopes and charges when comparing alternative bond orders.
    rw = Chem.RWMol()
    for atom in mol.GetAtoms():
        a = Chem.Atom(atom.GetAtomicNum())
        a.SetFormalCharge(atom.GetFormalCharge())
        a.SetIsotope(atom.GetIsotope())
        a.SetNoImplicit(True)
        rw.AddAtom(a)
    for bond in mol.GetBonds():
        rw.AddBond(bond.GetBeginAtomIdx(), bond.GetEndAtomIdx(), Chem.BondType.SINGLE)
    return rw.GetMol()


def same_bond_skeleton(a, b):
    if a.GetNumAtoms() != b.GetNumAtoms() or a.GetNumBonds() != b.GetNumBonds():
        return False
    if any(
        atom.GetChiralTag() != Chem.ChiralType.CHI_UNSPECIFIED
        for m in (a, b)
        for atom in m.GetAtoms()
    ):
        return False
    return Chem.MolToSmiles(_bond_skeleton(a)) == Chem.MolToSmiles(_bond_skeleton(b))


def _registered_bond_view(option):
    import json
    from pathlib import Path

    _, _, reply, graph = option
    if not reply.get("record") or not reply.get("crop"):
        return None
    record = json.loads(Path(reply.get("record")).read_text("utf8"))
    raw = record["raw_model"]
    if len(raw["atoms"]) != graph.GetNumAtoms():
        return None
    raw["_projection_pad"] = raw["preprocess_pad"]
    ids = [int(a.GetProp("_CDX_ATOM_ID")) - 10 for a in graph.GetAtoms()]
    if sorted(ids) != list(range(len(ids))):
        return None
    with Image.open(reply.get("crop")) as source:
        im = source.convert("RGB")
    xy, fit = _register(im, raw)
    if fit is None or fit[2] > 0.08 * fit[0]:
        return None
    return im, xy[ids]


def choose_visible_bond_order(options):
    """Prefer the bond order seen from both registered views of the same cyclic skeleton."""
    representatives = {}
    for option in sorted(options, key=lambda o: -o[1]):
        mol = option[3]
        if mol.GetRingInfo().NumRings() < 2 or not 4 <= mol.GetNumAtoms() <= 180:
            return None
        representatives.setdefault(Chem.MolToSmiles(mol), option)
    if len(representatives) != 2:
        return None
    first, second = representatives.values()
    a, b = first[3], second[3]
    if not same_bond_skeleton(a, b):
        return None
    try:
        v1, v2 = _registered_bond_view(first), _registered_bond_view(second)
        if not v1 or not v2:
            return None
        image, x = v1
        im2, y = v2
        matches = _bond_skeleton(b).GetSubstructMatches(
            _bond_skeleton(a), uniquify=False, maxMatches=512
        )
        if not matches or len(matches) >= 512:
            return None
        mapping = min(
            matches, key=lambda ids: np.linalg.norm(y[list(ids)] - x, axis=1).sum()
        )
    except (AttributeError, KeyError, ValueError, OSError, RuntimeError):
        return None
    choices = []
    for edge in a.GetBonds():
        i, j = edge.GetBeginAtomIdx(), edge.GetEndAtomIdx()
        k, l = mapping[i], mapping[j]
        other = b.GetBondBetweenAtoms(k, l)
        if other is None:
            return None
        u, v = edge.GetBondTypeAsDouble(), other.GetBondTypeAsDouble()
        if u == v:
            if edge.GetStereo() != other.GetStereo():
                return None
            continue
        if (
            {u, v} != {1.0, 2.0}
            or not edge.IsInRing()
            or any(a.GetAtomWithIdx(n).GetAtomicNum() != 6 for n in (i, j))
        ):
            return None
        if max(
            np.linalg.norm(x[i] - y[k]), np.linalg.norm(x[j] - y[l])
        ) > 0.27 * np.linalg.norm(x[i] - x[j]):
            return None
        s1 = _visible_rail_count(image, x, i, j)
        s2 = _visible_rail_count(im2, y, k, l)
        if s1 is None or s1 != s2:
            return None
        choices.append(0 if s1 == u else 1)
        if len(choices) > 2:
            return None
    if not choices or len(set(choices)) != 1:
        return None
    return (first, second)[choices[0]]


def _terminal_wave(image, box, reverse=False):
    l, t, r, b = box
    height = b - t
    if not 4 <= height <= 65:
        return None
    x = r - 0.5 * height if reverse else l + 0.5 * height
    y = (t + b - 1) / 2
    gray = (255 - np.min(np.asarray(image.convert("RGB")), axis=2)).astype(np.float32)
    results = []
    # Two to five periods on a connected bond, independent of letter height.
    for theta in np.linspace(0, 2 * np.pi, 48, endpoint=False):
        d = np.array([np.cos(theta), np.sin(theta)])
        side = np.array([-d[1], d[0]])
        for offset in (-0.15, 0, 0.15):
            start = np.array([x, y]) + offset * height * side
            for fac in (2.25, 2.8, 3.4, 4.15):
                end = fac * height
                begin = 0.68 * height
                dist = np.linspace(begin, end, 41)
                step = dist[1] - dist[0]
                off = np.linspace(-max(2.1, 0.37 * height), max(2.1, 0.37 * height), 29)
                pts = start + dist[:, None, None] * d + off[None, :, None] * side
                band = cv2.remap(gray, pts.astype("float32"), None, cv2.INTER_LINEAR)
                peak = band.max(axis=1)
                if np.quantile(peak, 0.08) < 51:
                    continue
                if np.mean(band[:, [0, -1]] > 0.48 * peak[:, None]) > 0.09:
                    continue
                bright = band > 0.50 * peak[:, None]
                count = np.count_nonzero(bright[:, 1:] & ~bright[:, :-1], axis=1)
                if np.mean(count == 1) < 0.88:
                    continue
                mass = np.maximum(0, band - 0.20 * peak[:, None])
                center = (mass @ off) / np.maximum(1.0, mass.sum(axis=1))
                fit = np.polyfit(dist, center, 1)
                res = center - np.polyval(fit, dist)
                amp = np.std(res)
                span = dist[-1] - dist[0]
                if not max(0.48, 0.055 * height) < amp < 0.31 * height:
                    continue
                if max(abs(center[0]), abs(center[-1])) > 0.37 * height:
                    continue
                t0 = (dist - dist[0]) / span
                for cycles in np.arange(2.05, 4.56, 0.125):
                    period = span / cycles
                    if period < 2.65:
                        continue
                    phase = 2 * np.pi * cycles * t0
                    design = np.stack([np.cos(phase), np.sin(phase)], axis=1)
                    model = design @ np.linalg.lstsq(design, res, rcond=None)[0]
                    coherence = 1.0 - np.sum((model - res) ** 2) / np.sum(res**2)
                    if coherence < 0.78:
                        continue
                    results.append(
                        (
                            round(float(coherence), 3),
                            round(float(amp), 3),
                            round(float(period), 2),
                            round(float(theta), 3),
                            tuple(start + end * d),
                        )
                    )
    return max(results) if results else None


def restore_labeled_alkene_waves(raw, image):
    """Retain a wavy substituent and its unspecified alkene geometry."""
    labels = {"Na": "ONa", "Li": "OLi", "K": "OK"}
    tokens = raw.get("atoms", ())
    if not any(t["atom_symbol"].strip("[]") in labels for t in tokens):
        return raw
    block = raw.get("molfile", "")
    rows = block.splitlines()
    if len(rows) < 4 or "V2000" not in rows[3]:
        return raw
    mol = Chem.MolFromMolBlock(block, removeHs=False)
    if not mol or mol.GetNumAtoms() != len(tokens):
        return raw
    possible = {}
    for bond in mol.GetBonds():
        if bond.GetBondType() != Chem.BondType.DOUBLE or bond.IsInRing():
            continue
        for center, partner in (
            (bond.GetBeginAtom(), bond.GetEndAtom()),
            (bond.GetEndAtom(), bond.GetBeginAtom()),
        ):
            if center.GetAtomicNum() != 6 or partner.GetAtomicNum() != 6:
                continue
            for oxygen in center.GetNeighbors():
                if (
                    oxygen.GetAtomicNum() != 8
                    or oxygen.GetDegree() != 2
                    or oxygen.GetFormalCharge()
                ):
                    continue
                if (
                    mol.GetBondBetweenAtoms(
                        center.GetIdx(), oxygen.GetIdx()
                    ).GetBondType()
                    != Chem.BondType.SINGLE
                ):
                    continue
                for metal in oxygen.GetNeighbors():
                    label = labels.get(metal.GetSymbol())
                    if label and metal.GetDegree() == 1:
                        possible.setdefault(label, []).append(
                            (center.GetIdx(), oxygen.GetIdx(), bond.GetIdx())
                        )
    if not possible:
        return raw
    seen = _sequence_words(image)
    changes = {}
    for label, sites in possible.items():
        if len(sites) != 1:
            continue
        readings = [
            (score, box)
            for text, score, box, _ in seen
            if text == label and score >= 0.82
        ]
        if not readings:
            continue
        _, box = max(readings)
        if any(
            min(b[2], box[2]) <= max(b[0], box[0])
            or min(b[3], box[3]) <= max(b[1], box[1])
            for _, b in readings
        ):
            continue
        signal = _terminal_wave(image, box)
        if signal and signal[0] >= 0.90:
            c, o, j = sites[0]
            changes[j] = (c, o)
    if not changes:
        return raw
    marked = set(changes)
    double_pairs = []
    for j in marked:
        b = mol.GetBondWithIdx(j)
        i = 4 + len(tokens) + j
        if i >= len(rows) or rows[i][6:9].strip() != "2":
            return raw
        if {int(rows[i][:3]) - 1, int(rows[i][3:6]) - 1} != {
            b.GetBeginAtomIdx(),
            b.GetEndAtomIdx(),
        }:
            return raw
        rows[i] = rows[i][:9] + "  3" + rows[i][12:]
        double_pairs.append((b.GetBeginAtomIdx(), b.GetEndAtomIdx()))
    changed = "\n".join(rows) + "\n"
    check = Chem.MolFromMolBlock(changed, removeHs=False)
    if check is None or any(
        a.GetChiralTag() != b.GetChiralTag()
        for a, b in zip(mol.GetAtoms(), check.GetAtoms())
    ):
        return raw
    for original, other in zip(mol.GetBonds(), check.GetBonds()):
        if original.GetIdx() in marked:
            if other.GetStereo() != Chem.BondStereo.STEREOANY:
                return raw
        elif original.GetStereo() != other.GetStereo():
            return raw
    return dict(
        raw,
        molfile=changed,
        smiles=Chem.MolToSmiles(check),
        _wavy_pairs=[*raw.get("_wavy_pairs", ()), *changes.values()],
        _wave_adjacent_doubles=double_pairs,
    )


def printed_carboxyl_candidate(raw, image):
    """Check if one apparent acylperoxide is printed as a carboxylate word."""
    tokens = raw.get("atoms", ())
    metals = {
        "Li",
        "Na",
        "K",
        "Rb",
        "Cs",
        "Mg",
        "Ca",
        "Sr",
        "Ba",
        "Al",
        "Ga",
        "In",
        "Sn",
        "Pb",
        "Bi",
        "Y",
        "Zr",
        "La",
        "Ce",
        "Hf",
    }
    metals.update(Chem.GetPeriodicTable().GetElementSymbol(i) for i in range(21, 31))
    metals.update(Chem.GetPeriodicTable().GetElementSymbol(i) for i in range(40, 49))
    metals.update(Chem.GetPeriodicTable().GetElementSymbol(i) for i in range(72, 81))
    if not any(t["atom_symbol"].strip("[]") in metals for t in tokens):
        return raw
    mol = Chem.MolFromMolBlock(raw.get("molfile", ""), removeHs=False)
    if mol is None or mol.GetNumAtoms() != len(tokens):
        return raw
    query = Chem.MolFromSmarts("[#6X3](=[OX1])-[O;X2;+0]-[O;X2;+0]-[*]")
    sites = [
        (c, o1, o2, m)
        for c, _, o1, o2, m in mol.GetSubstructMatches(query)
        if mol.GetAtomWithIdx(m).GetSymbol() in metals
    ]
    if len(sites) != 1:
        return raw
    c, inner, outer, m = sites[0]
    if any(
        tokens[i]["atom_symbol"].strip("[]") != mol.GetAtomWithIdx(i).GetSymbol()
        for i in (c, inner, outer, m)
    ):
        return raw
    pos, fit = _register(image, raw)
    if fit is None:
        return raw
    # Anchor the C glyph at the model carbonyl and check which end faces the metal.
    length = fit[0]
    cx, cy = pos[c]
    mx, my = pos[m]
    words = _sequence_words(image)
    for word, score, (l, t, r, b), levels in words:
        if word not in ("OOC", "COO") or score < 0.86 or min(levels) < 0.68:
            continue
        carbon_x = r - (r - l) / 6 if word == "OOC" else l + (r - l) / 6
        if np.hypot(cx - carbon_x, cy - (b + t) / 2) > max(length * 0.42, b - t):
            continue
        if (word == "OOC") != (mx < cx) or abs(my - cy) > 0.65 * abs(mx - cx):
            continue
        # Reject a longer glyph run containing the same word or another printed oxygen
        # on the link to the metal. Both can describe a genuine peroxide.
        if any(
            text in ("OOOC", "COOO")
            and conf >= 0.52
            and a < r
            and d > l
            and y < b
            and z > t
            for text, conf, (a, y, d, z), _ in words
        ):
            continue
        if any(
            text == "O"
            and conf >= 0.69
            and min(mx, cx) < (a + d) / 2 < max(mx, cx)
            and abs((y + z) / 2 - (b + t) / 2) < max(b - t, length * 0.35)
            and (d <= l or a >= r)
            for text, conf, (a, y, d, z), _ in words
        ):
            continue
        reduced = Chem.RWMol(mol)
        reduced.RemoveBond(inner, outer)
        reduced.AddBond(inner, m, Chem.BondType.SINGLE)
        reduced.RemoveAtom(outer)
        try:
            Chem.SanitizeMol(reduced)
        except (RuntimeError, ValueError):
            continue
        return dict(raw, _printed_carboxyl_candidate=Chem.MolToSmiles(reduced))
    return raw


@lru_cache(maxsize=3)
def _small_element_bank(height, width, words):
    """Render candidate labels at the measured pixel size, including fractional-pixel offsets."""
    bank, symbols = [], []
    scale = 8
    canvas = (scale * width, scale * height)
    for word in words:
        for face in (
            "times.ttf",
            "timesbd.ttf",
            "arial.ttf",
            "arialbd.ttf",
            "calibri.ttf",
            "GARA.TTF",
            "arialn.ttf",
        ):
            try:
                glyph = _printed_label_image(word, face, False)
            except OSError:
                continue
            ratio = glyph.shape[1] / glyph.shape[0] / (width / height)
            if not 0.55 < ratio < 1.70:
                continue
            for horizontal in (0.73, 0.89, 1.02):
                for vertical in (0.75, 0.88, 1.01):
                    size = (
                        max(6, round(canvas[0] * horizontal)),
                        max(6, round(canvas[1] * vertical)),
                    )
                    resized = cv2.resize(glyph, size, interpolation=cv2.INTER_AREA)
                    for dx in (-0.38, 0.0, 0.38):
                        for dy in (-0.38, 0.0, 0.38):
                            shift = np.float32(
                                [
                                    [1, 0, (canvas[0] - size[0]) / 2 + dx * scale],
                                    [0, 1, (canvas[1] - size[1]) / 2 + dy * scale],
                                ]
                            )
                            placed = cv2.warpAffine(resized, shift, canvas)
                            patch = cv2.resize(
                                placed, (width, height), interpolation=cv2.INTER_AREA
                            )
                            bank.append(patch.ravel())
                            symbols.append(word)
    if not bank:
        return None, None
    matrix = np.asarray(bank, dtype=np.float32)
    matrix -= matrix.mean(axis=1, keepdims=True)
    matrix /= np.maximum(1e-5, np.linalg.norm(matrix, axis=1, keepdims=True))
    return matrix, np.asarray(symbols)


def _small_element_word(image, center, choices, original, lines):
    # Retain tiny element words only when segmentation, the character decoder,
    # and an independent rendered-font comparison give the same reading.
    x, y = center
    candidates = [
        (word, score, bounds)
        for word, score, bounds, levels in lines
        if word in choices
        and word != original
        and score >= 0.80
        and min(levels) >= 0.70
        and bounds[0] - 1 <= x <= bounds[2] + 1
        and bounds[1] - 1 <= y <= bounds[3] + 1
    ]
    if not candidates or len({word for word, _, _ in candidates}) != 1:
        return None
    word, _, (l, t, r, b) = max(candidates, key=lambda v: v[1])
    width, height = r - l, b - t
    if not 4 <= height <= 14 or not 4 <= width <= 24 or not width <= 3 * height:
        return None
    bank, labels = _small_element_bank(height, width, tuple(choices))
    if bank is None or set(choices) - set(labels):
        return None
    patch = (255 - np.asarray(image.convert("L"))[t:b, l:r]).ravel().astype("float32")
    patch -= patch.mean()
    patch /= max(1e-5, np.linalg.norm(patch))
    similarities = bank @ patch
    scores = {name: float(similarities[labels == name].max()) for name in choices}
    if (
        scores[word] >= 0.86
        and scores[word] - max(s for name, s in scores.items() if name != word) >= 0.04
    ):
        return word
    return None


def _terminal_methylene_labels(lines, image):
    """Read a parenthesized repeat and a separately bonded terminal Me."""
    import re

    methyls = [
        (box, score) for text, score, box, _ in lines if text == "Me" and score >= 0.80
    ]
    if not methyls:
        return []
    ink = (255 - np.asarray(image.convert("L"))).astype("float32")
    found = []
    for word, score, (l, t, r, b), levels in lines:
        hit = re.fullmatch(r"\(CH2\)([1-9]\d?)", word)
        if not hit or not 2 <= int(hit[1]) <= 28 or score < 0.90 or min(levels) < 0.72:
            continue
        h = b - t
        for (x, y, u, v), mq in methyls:
            right = x >= r
            gap = x - r if right else l - u
            if not 0.30 * h < gap <= 3.2 * h or abs((y + v - t - b) / 2) > 1.8 * h:
                continue
            start, end = (r, x) if right else (u, l)
            # Track the original inter-label line, allowing it to meet either
            # side of the glyph baseline. Reject separated words with blank space.
            visible = False
            for first in np.linspace(t + 0.25 * h, b - 0.5, 4):
                for last in np.linspace(y + 0.25 * (v - y), v - 0.5, 4):
                    ya, yb = (first, last) if right else (last, first)
                    xs = np.arange(start, end)
                    ys = ya + (yb - ya) * (xs - start + 0.5) / (end - start)
                    cy = np.rint(ys).astype(int).clip(1, ink.shape[0] - 2)
                    profile = np.maximum.reduce([ink[cy + k, xs] for k in (-1, 0, 1)])
                    if (
                        len(profile) >= 3
                        and np.mean(profile > 40) >= 0.72
                        and np.median(profile) > 65
                    ):
                        visible = True
                        break
                if visible:
                    break
            if visible:
                found.append(
                    (
                        word + "Me" if right else "Me" + word,
                        min(score, mq),
                        (l, t, r, b),
                    )
                )
    result = []
    for word, score, box in sorted(found, key=lambda v: -v[1]):
        if any(
            min(box[2], q[2]) > max(box[0], q[0])
            and min(box[3], q[3]) > max(box[1], q[1])
            for _, _, q in result
        ):
            continue
        result.append((word, score, box))
    return result


def _opposite_aminodiacetate_words(lines, metal):
    names = (f"({metal}O2CH2C)2N", f"N(CH2CO2{metal})2")
    labels = []
    for name in names:
        readings = [
            (score, box)
            for word, score, box, levels in lines
            if word == name and score >= 0.88 and min(levels) >= 0.65
        ]
        if not readings:
            return []
        _, box = max(readings)
        if any(
            min(box[2], b[2]) <= max(box[0], b[0])
            or min(box[3], b[3]) <= max(box[1], b[1])
            for _, b in readings
        ):
            return []
        labels.append((name, box))
    # In these spellings the N anchor is next to the core on both sides.
    return labels if labels[0][1][2] < labels[1][1][0] else []


def _mark_ligand_words(image, labels, elements):
    scale = 3
    picture = image.resize(
        (image.width * scale, image.height * scale), Image.Resampling.BICUBIC
    )
    draw = ImageDraw.Draw(picture)
    for (label, (l, t, r, b)), element in zip(labels, elements):
        draw.rectangle(
            (l * scale, t * scale, r * scale - 1, b * scale - 1), fill="white"
        )
        font = ImageFont.truetype("arial.ttf", max(6, round((b - t) * 1.45 * scale)))
        x0, y0, x1, y1 = draw.textbbox((0, 0), element, font=font)
        x = r * scale - (x1 - x0) if label.endswith("N") else l * scale
        draw.text(
            (x - x0, (b + t) * scale / 2 - (y1 - y0) / 2 - y0),
            element,
            font=font,
            fill="black",
        )
    return picture, scale


def _expand_verified_diamine(rw, atoms, bonds, lines):
    """Open an optically verified two-ended condensed NHCnH2nNH link."""
    import re

    dummies = [a for a in rw.GetAtoms() if not a.GetAtomicNum()]
    if not dummies:
        return True
    if len(dummies) != 1:
        return False
    center = dummies[0]
    idx = center.GetIdx()
    word = atoms[idx]["atom_symbol"].strip("[]")
    match = re.fullmatch(r"NHC([2-9])H([1-9]\d?)NH", word)
    if (
        not match
        or int(match[2]) != 2 * int(match[1])
        or center.GetDegree() != 2
        or not center.HasProp("molFileAlias")
        or center.GetProp("molFileAlias") != word
        or any(b.GetBondType() != Chem.BondType.SINGLE for b in center.GetBonds())
        or not any(
            t == word and conf >= 0.90 and min(levels) >= 0.68
            for t, conf, _, levels in lines
        )
    ):
        return False
    n = int(match[1])
    left, right = (a.GetIdx() for a in center.GetNeighbors())
    if (
        rw.GetAtomWithIdx(left).GetAtomicNum() != 6
        or rw.GetAtomWithIdx(right).GetAtomicNum() != 6
    ):
        return False
    original = next(e for e in bonds if set(e["endpoint_atoms"]) == {idx, right})
    points = np.array([[atoms[j]["x"], atoms[j]["y"]] for j in (left, idx, right)])
    direction = (points[2] - points[0]) * 0.24
    replace = [idx]
    rw.ReplaceAtom(idx, Chem.Atom(7))
    rw.RemoveBond(idx, right)
    for element in ["C"] * n + ["N"]:
        new = rw.AddAtom(Chem.Atom(element))
        rw.AddBond(replace[-1], new, Chem.BondType.SINGLE)
        bonds.append(dict(endpoint_atoms=[replace[-1], new], bond_type="single"))
        atoms.append(dict(atom_symbol=element))
        replace.append(new)
    rw.AddBond(replace[-1], right, Chem.BondType.SINGLE)
    original["endpoint_atoms"] = [replace[-1], right]
    for i, j in enumerate(replace):
        x, y = points[1] + (2 * i / (len(replace) - 1) - 1) * direction
        atoms[j] = dict(
            atoms[j],
            atom_symbol=rw.GetAtomWithIdx(j).GetSymbol(),
            x=float(x),
            y=float(y),
        )
    return True


def verify_paired_metal_ligands(raw, image, engine, cache):
    """Recover printed terminal ligands after two independent scaffold readbacks."""
    import tempfile
    from pathlib import Path
    from ocsr_service import crop_white_box, restore_model_pixel

    if max(image.size) > 1200 or raw.get("_printed_groups") or raw.get("_wavy_pairs"):
        return raw
    names = [a["atom_symbol"].strip("[]") for a in raw.get("atoms", ())]
    metals = [e for e in ("Na", "Li", "K") if names.count(e) >= 2]
    if len(metals) != 1 or names.count("N") < 2 or "Cl" in names or "Br" in names:
        return raw
    lines = _sequence_words(image)
    labels = _opposite_aminodiacetate_words(lines, metals[0])
    if not labels:
        return raw
    baseline = Chem.MolFromMolBlock(raw.get("molfile", ""), removeHs=False)
    if baseline is None or len(Chem.GetMolFrags(baseline)) != 1:
        return raw
    if any(
        a.GetChiralTag() != Chem.ChiralType.CHI_UNSPECIFIED for a in baseline.GetAtoms()
    ) or any(q.GetStereo() != Chem.BondStereo.STEREONONE for q in baseline.GetBonds()):
        return raw
    confirmed = None
    original_box = crop_white_box(image)
    pad = raw.get("_projection_pad", 5)
    l, t, r, b = original_box
    try:
        with tempfile.TemporaryDirectory(prefix="ocsr-ligands-", dir=cache) as temp:
            for elements in (("Cl", "Br"), ("Br", "Cl")):
                photo, scale = _mark_ligand_words(image, labels, elements)
                fp = Path(temp) / ("-".join(elements) + ".png")
                photo.save(fp)
                core = engine.recognize(fp, return_atoms=True)
                mol = Chem.MolFromMolBlock(core.get("molfile", ""), removeHs=False)
                if (
                    not mol
                    or mol.GetNumAtoms() != len(core.get("atoms", ()))
                    or len(Chem.GetMolFrags(mol)) != 1
                    or mol.GetStereoGroups()
                    or Chem.GetMolSubstanceGroups(mol)
                ):
                    return raw
                rw = Chem.RWMol(mol)
                atoms = [dict(a) for a in core["atoms"]]
                bonds = [dict(e) for e in core["bonds"]]
                if {tuple(sorted(e["endpoint_atoms"])) for e in bonds} != {
                    tuple(sorted((q.GetBeginAtomIdx(), q.GetEndAtomIdx())))
                    for q in mol.GetBonds()
                }:
                    return raw
                bounds = crop_white_box(photo)
                for a in atoms:
                    px, py = restore_model_pixel(a, bounds, 5)
                    a.update(
                        x=((px + 0.5) / scale - 0.5 - l + pad) / (r - l + 2 * pad),
                        y=((py + 0.5) / scale - 0.5 - t + pad) / (b - t + 2 * pad),
                    )
                if not _expand_verified_diamine(rw, atoms, bonds, lines):
                    return raw
                for (label, box), element in zip(labels, elements):
                    sites = [
                        a.GetIdx() for a in rw.GetAtoms() if a.GetSymbol() == element
                    ]
                    if len(sites) != 1:
                        return raw
                    idx = sites[0]
                    a = rw.GetAtomWithIdx(idx)
                    if (
                        a.GetDegree() != 1
                        or a.GetFormalCharge()
                        or a.GetBonds()[0].GetBondType() != Chem.BondType.SINGLE
                        or atoms[idx]["atom_symbol"].strip("[]") != element
                    ):
                        return raw
                    alias = Chem.Atom(0)
                    alias.SetProp("molFileAlias", label)
                    rw.ReplaceAtom(idx, alias)
                    atoms[idx].update(
                        atom_symbol="[" + label + "]",
                        x=((box[0] + box[2]) / 2 - l + pad) / (r - l + 2 * pad),
                        y=((box[1] + box[3]) / 2 - t + pad) / (b - t + 2 * pad),
                    )
                Chem.SanitizeMol(rw)
                Chem.ReapplyMolBlockWedging(rw)
                expanded = expand_printed_branches(
                    dict(
                        core,
                        atoms=atoms,
                        bonds=bonds,
                        molfile=Chem.MolToMolBlock(rw),
                        _projection_pad=pad,
                    ),
                    image,
                    confirmed_names={q[0] for q in labels},
                )
                if len(expanded.get("_printed_groups", ())) != len(labels):
                    return raw
                after = Chem.MolFromMolBlock(expanded["molfile"], removeHs=False)
                if not after:
                    return raw
                signature = Chem.MolToSmiles(after)
                if confirmed and confirmed != signature:
                    return raw
                confirmed = signature
        return dict(
            expanded,
            _view_signature=Chem.MolToSmiles(baseline),
            _marker_confirmed=True,
            smiles=confirmed,
        )
    except (ValueError, RuntimeError, OSError, cv2.error):
        return raw


def _arrow_profile(ink, start, end):
    """Compare a narrow shaft to the flared base and tapered point of an arrowhead."""
    vector = end - start
    length = np.linalg.norm(vector)
    if not 12 <= length <= 120:
        return 0.0
    normal = np.array([-vector[1], vector[0]]) / length
    ts = np.linspace(0, 1, 81)
    spread = max(4, 0.18 * length)
    offsets = np.arange(-spread, spread + 0.25, 0.4)
    xy = start + ts[:, None, None] * vector + offsets[None, :, None] * normal
    values = cv2.remap(ink, xy.astype("float32"), None, cv2.INTER_LINEAR)
    density = values.sum(axis=1) * 0.4
    k = round(1 + 0.9 / length * 80)
    strength = 0.0
    for i in range(32, 68):
        shaft = density[max(8, i - 20) : i - 2 * k]
        head = density[i + k : min(i + max(k + 2, 14) + 1, 77)]
        if len(shaft) < 4 or len(head) < 4:
            continue
        low = np.median(shaft)
        peak = density[i]
        if (
            low < 0.35
            or np.std(shaft) > low * 0.55
            or not 1.8 < peak / max(0.3, low) < 6
        ):
            continue
        rise = peak - np.min(density[i - 2 * k : i])
        fall = peak - np.min(head[-3:])
        if (
            rise < 0.5
            or fall < 0.6
            or density[i + 1] > 1.08 * peak
            or np.mean(np.diff(head) > 0.045) > 0.25
        ):
            continue
        strength = max(strength, min(rise, fall) / max(0.7, low))
    return float(strength)


def restore_drawn_coordination_arrow(raw, image):
    """Read the donor arrow when a single bond left an unpaired donor charge."""
    tokens = raw.get("atoms", ())
    marked = [i for i, t in enumerate(tokens) if t["atom_symbol"] in ("[N+]", "[O+]")]
    if len(marked) != 1:
        return raw
    mol = Chem.MolFromMolBlock(raw.get("molfile", ""), removeHs=False)
    if (
        not mol
        or mol.GetNumAtoms() != len(tokens)
        or len(Chem.GetMolFrags(mol)) != 1
        or sum(abs(a.GetFormalCharge()) for a in mol.GetAtoms()) != 1
        or mol.GetStereoGroups()
    ):
        return raw
    donor = mol.GetAtomWithIdx(marked[0])
    if donor.GetFormalCharge() != 1 or donor.GetAtomicNum() not in (7, 8):
        return raw
    metals = {3, 4, 11, 12, 13, 19, 20, *range(21, 31), *range(37, 51), *range(55, 81)}
    sites = [
        a.GetIdx()
        for a in donor.GetNeighbors()
        if a.GetAtomicNum() in metals
        and not a.GetFormalCharge()
        and mol.GetBondBetweenAtoms(marked[0], a.GetIdx()).GetBondType()
        == Chem.BondType.SINGLE
    ]
    if len(sites) != 1:
        return raw
    d, m = marked[0], sites[0]
    pos, fit = _register(image, raw)
    if fit is None:
        return raw
    ink = (255 - np.asarray(image.convert("RGB")).min(axis=2)).astype("float32")
    dark = ink[ink > 40]
    if not dark.size:
        return raw
    ink /= max(120, np.percentile(dark, 92))
    forward = _arrow_profile(ink, pos[d], pos[m])
    backward = _arrow_profile(ink, pos[m], pos[d])
    if forward < 1.80 or forward - backward < 0.80:
        return raw
    # A real printed donor charge belongs to its atom even in a coordination drawing.
    for word, score, (l, t, r, b), _ in _sequence_words(image):
        if (
            "+" in word
            and score >= 0.55
            and l - fit[0] * 0.22 <= pos[d, 0] <= r + fit[0] * 0.22
            and t - fit[0] * 0.25 <= pos[d, 1] <= b + fit[0] * 0.25
        ):
            return raw
    rw = Chem.RWMol(mol)
    rw.GetAtomWithIdx(d).SetFormalCharge(0)
    rw.RemoveBond(d, m)
    rw.AddBond(d, m, Chem.BondType.DATIVE)
    try:
        Chem.SanitizeMol(rw)
        Chem.ReapplyMolBlockWedging(rw)
        block = Chem.MolToMolBlock(rw)
        read = Chem.MolFromMolBlock(block, removeHs=False)
        if not read or Chem.MolToSmiles(rw) != Chem.MolToSmiles(read):
            return raw
    except (ValueError, RuntimeError):
        return raw
    atoms = list(tokens)
    atoms[d] = dict(atoms[d], atom_symbol=donor.GetSymbol())
    bonds = list(raw["bonds"])
    links = [i for i, e in enumerate(bonds) if set(e["endpoint_atoms"]) == {d, m}]
    if len(links) != 1:
        return raw
    bonds[links[0]] = dict(bonds[links[0]], endpoint_atoms=[d, m], bond_type="dative")
    return dict(
        raw, atoms=atoms, bonds=bonds, molfile=block, smiles=Chem.MolToSmiles(read)
    )


def _metal_ligand_parenthesis(ink, donor, metal, length):
    # A long printed parenthesis can touch the linking bond. Fit both limbs
    # around the donor-metal crossing instead of treating it as a new vertex.
    if not 10 < length < 145 or abs(metal[0] - donor[0]) < 0.30 * length:
        return None
    level = np.percentile(ink[ink > 25], 90) if np.any(ink > 25) else 0
    if level < 60:
        return None
    mask = (ink > max(30, level * 0.34)).astype("uint8")
    stats = cv2.connectedComponentsWithStats(mask)[2][1:]
    distance = cv2.distanceTransform(
        (ink < max(25, level * 0.26)).astype("uint8"), cv2.DIST_L2, 3
    )
    sign = 1 if metal[0] > donor[0] else -1
    best = None
    for x, y, width, height, area in stats:
        if (
            not 1.25 * length <= height <= 4.5 * length
            or not 0.08 * height <= width < 0.98 * height
            or not 0.045 < area / (height * width) < 0.46
        ):
            continue
        if (
            not y < (metal[1] + donor[1]) / 2 < y + height
            or min(metal[0], donor[0]) > x + width
            or max(metal[0], donor[0]) < x
        ):
            continue
        left = max(x, min(metal[0], donor[0]) - 0.22 * length)
        right = min(x + width, max(metal[0], donor[0]) + 0.22 * length)
        apex = np.arange(left, right, 0.65)
        if not len(apex):
            continue
        for span in range(height - 4, height):
            if span < 10:
                continue
            yy = np.linspace(y + 0.2, y + span, 47)
            for fraction in (0.43, 0.47, 0.50, 0.53, 0.57):
                center_y = y + span * fraction
                depth = np.linspace(0.07 * height, 0.27 * height, 12)
                bend = ((yy - center_y) / (0.5 * span)) ** 2
                xx = apex[:, None, None] - sign * depth[None, :, None] * bend
                xi = xx.round().astype(int)
                if xi.min() < 0 or xi.max() >= ink.shape[1]:
                    continue
                delta = distance[yy.round().astype(int), xi]
                score = (delta**2).mean(axis=-1) + 0.4 * (delta > 0.6).mean(axis=-1)
                score[
                    (delta.max(axis=-1) > 1.8) | ((delta < 0.8).mean(axis=-1) < 0.90)
                ] = np.inf
                ai, di = np.unravel_index(score.argmin(), score.shape)
                cost = score[ai, di]
                if not np.isfinite(cost) or (best and cost >= best[0]):
                    continue
                # Both atoms must be on opposite sides of the curve and the bond
                # must meet the interior of the bracket, well away from its tips.
                apex_x = apex[ai]
                amplitude = depth[di]

                def offset(point):
                    return (
                        sign * (point[0] - apex_x)
                        + amplitude * ((point[1] - center_y) / (0.5 * span)) ** 2
                    )

                if offset(metal) < 0.12 * length or offset(donor) > -0.10 * length:
                    continue
                crossing_line = np.linspace(donor, metal, 61)
                cross = min(crossing_line, key=lambda pt: abs(offset(pt)))
                if (
                    abs(cross[1] - center_y) > 0.35 * span
                    or distance[int(round(cross[1])), int(round(cross[0]))] > 1.5
                ):
                    continue
                best = (
                    float(cost),
                    float(apex_x),
                    float(center_y),
                    float(amplitude),
                    float(span),
                    float(y + 0.2),
                    float(y + span),
                    sign,
                )
    return best


def _read_ligand_count(ink, arc, length):
    from ocsr_geometry import formula_net, classify_formulas

    _, apex, center, depth, height, top, bottom, sign = arc
    foot = apex - sign * depth * ((bottom - center) / (0.5 * height)) ** 2
    x0 = max(0, int(foot - 0.65 * length))
    x1 = min(ink.shape[1], int(foot + 0.65 * length) + 1)
    y0 = max(0, int(bottom - 0.20 * length))
    y1 = min(ink.shape[0], int(bottom + 0.48 * length) + 1)
    if x1 <= x0 or y1 <= y0:
        return None
    yy, xx = np.mgrid[y0:y1, x0:x1]
    outside = sign * (
        xx - (apex - sign * depth * ((yy - center) / (0.5 * height)) ** 2)
    )
    region = ink[y0:y1, x0:x1].copy()
    region[(outside < max(0.75, 0.034 * length)) | (outside > 0.55 * length)] = 0
    minimum = max(18, round(0.16 * np.percentile(ink[ink > 25], 90)))
    stats = cv2.connectedComponentsWithStats((region > minimum).astype("uint8"))[2][1:]
    components = [
        s
        for s in stats
        if max(2, 0.07 * length) <= s[2] <= 0.48 * length
        and max(3, 0.10 * length) <= s[3] <= 0.53 * length
        and s[4] >= 4
    ]
    if len(components) != 1:
        return None
    x, y, w, h, _ = map(int, components[0])
    if (
        abs(x + x0 + w / 2 - foot) > 0.39 * length
        or abs(y + y0 + h / 2 - bottom) > 0.28 * length
    ):
        return None
    net = formula_net()
    ctc = _sequence_net()
    if net is None or ctc is None:
        return None
    boundaries = set()
    patch = region[y : y + h, x : x + w]
    for threshold in (minimum, 0.35 * patch.max(), 0.50 * patch.max()):
        rows, cols = np.where(patch >= threshold)
        if not len(rows):
            continue
        xlo, ylo = x + cols.min(), y + rows.min()
        xhi, yhi = x + cols.max() + 1, y + rows.max() + 1
        for a in (max(0, xlo - 1), xlo):
            for b in (max(0, ylo - 1), ylo):
                for c in (xhi, min(region.shape[1], xhi + 1)):
                    for d in (yhi, min(region.shape[0], yhi + 1)):
                        boundaries.add((a, b, c - a, d - b))
    boxes = sorted(boundaries)
    readings = classify_formulas(region, boxes, net)
    numbers = [
        int(t)
        for t, q, _ in readings
        if t in ("2", "3", "4", "5", "6", "7", "8", "9") and q > 0.72
    ]
    if len(numbers) < max(3, len(boxes) // 3) or len(set(numbers)) != 1:
        return None
    n = numbers[0]
    if max((q for t, q, _ in readings if t == str(n)), default=0) < 0.96:
        return None
    strips = np.stack(
        [
            _sequence_strip(ink[y0 + t : y0 + t + h, x0 + l : x0 + l + w])
            for l, t, w, h in boxes
        ]
    )[:, None]
    ctc.setInput(strips)
    rows = ctc.forward()
    votes = {}
    for row in rows:
        logits = row.reshape(len(_SEQUENCE_GLYPHS), -1)
        k = logits.argmax(axis=0)
        keep = (k != 0) & (k != np.r_[0, k[:-1]])
        if sum(keep) != 1:
            continue
        t = int(np.flatnonzero(keep)[0])
        symbol = _SEQUENCE_GLYPHS[k[t]]
        if symbol not in ("2", "3", "4", "5", "6", "7", "8", "9"):
            continue
        prob = 1 / np.exp(logits[:, t] - logits[k[t], t]).sum()
        votes[symbol] = max(votes.get(symbol, 0), float(prob))
    if (
        votes.get(str(n), 0) < 0.65
        or max((q for t, q in votes.items() if t != str(n)), default=0) > 0.84
    ):
        return None
    return n, (x + x0 + w / 2, y + y0 + h / 2)


def restore_counted_ligand(raw, image):
    """Fold additional copies under the metal label while retaining the printed bracket."""
    tokens = raw.get("atoms", ())
    allowed = {
        "Mg",
        "Ca",
        "Al",
        "Ti",
        "Zn",
        "Cu",
        "Ni",
        "Co",
        "Fe",
        "Mn",
        "Pd",
        "Pt",
        "Ag",
        "Cd",
        "Hg",
        "Pb",
        "Sn",
        "Ir",
        "Rh",
        "Ru",
    }
    sites = [i for i, t in enumerate(tokens) if t["atom_symbol"].strip("[]") in allowed]
    if (
        len(sites) != 1
        or not 4 <= len(tokens) <= 90
        or max(image.size) > 1800
        or raw.get("_printed_groups")
        or raw.get("_wavy_pairs")
        or raw.get("_ligand_bracket")
    ):
        return raw
    idx = sites[0]
    mol = Chem.MolFromMolBlock(raw.get("molfile", ""), removeHs=False)
    if not mol or mol.GetNumAtoms() != len(tokens) or len(Chem.GetMolFrags(mol)) != 1:
        return raw
    center = mol.GetAtomWithIdx(idx)
    if (
        center.GetDegree() != 1
        or center.GetFormalCharge()
        or center.GetIsotope()
        or center.GetBonds()[0].GetBondType() != Chem.BondType.SINGLE
    ):
        return raw
    donor = center.GetNeighbors()[0]
    if donor.GetAtomicNum() not in (7, 8, 15, 16) or donor.GetFormalCharge():
        return raw
    if any(
        a.GetChiralTag() != Chem.ChiralType.CHI_UNSPECIFIED for a in mol.GetAtoms()
    ) or any(b.GetStereo() != Chem.BondStereo.STEREONONE for b in mol.GetBonds()):
        return raw
    bonds = raw.get("bonds", ())
    if {tuple(sorted(b["endpoint_atoms"])) for b in bonds} != {
        tuple(sorted((b.GetBeginAtomIdx(), b.GetEndAtomIdx()))) for b in mol.GetBonds()
    }:
        return raw
    pos, fit = _register(image, raw)
    if fit is None:
        return raw
    left, right = pos[donor.GetIdx()], pos[idx]
    ink = 255 - np.asarray(image.convert("L"))
    arc = _metal_ligand_parenthesis(ink, left, right, fit[0])
    if arc is None:
        return raw
    symbol = center.GetSymbol()
    confirmed = any(
        t == symbol
        and sc >= 0.80
        and l - fit[0] * 0.25 <= right[0] <= r + fit[0] * 0.25
        and y - fit[0] * 0.25 <= right[1] <= b + fit[0] * 0.25
        for t, sc, (l, y, r, b), _ in _sequence_words(image)
    )
    if not confirmed:
        return raw
    repeat = _read_ligand_count(ink, arc, fit[0])
    if repeat is None:
        return dict(raw, _unclear_ligand_count=True)
    count, number = repeat
    if (len(tokens) - 1) * count + 1 > 300:
        return dict(raw, _unclear_ligand_count=True)
    # Only duplicate the connected ligand behind this one terminal metal bond.
    rw = Chem.RWMol(mol)
    new_atoms = list(tokens)
    new_bonds = list(bonds)
    aspect = image.width / image.height
    xy = np.asarray([(a["x"] * aspect, 1 - a["y"]) for a in tokens])
    positions = list(xy)
    hidden = [idx]
    printed_r = list(raw.get("_printed_r_sites", ()))
    for copy_id in range(1, count):
        angle = 2 * np.pi * copy_id / count
        co, si = np.cos(angle), np.sin(angle)
        rotation = np.array([[co, si], [-si, co]])
        mapping = {idx: idx}
        for a in mol.GetAtoms():
            i = a.GetIdx()
            if i == idx:
                continue
            j = rw.AddAtom(Chem.Atom(a))
            mapping[i] = j
            hidden.append(j)
            pt = xy[idx] + (xy[i] - xy[idx]) @ rotation
            positions.append(pt)
            new_atoms.append(
                dict(tokens[i], x=float(pt[0] / aspect), y=float(1 - pt[1]))
            )
        printed_r.extend(
            (mapping[i], label) for i, label in raw.get("_printed_r_sites", ())
        )
        for b in mol.GetBonds():
            rw.AddBond(
                mapping[b.GetBeginAtomIdx()],
                mapping[b.GetEndAtomIdx()],
                b.GetBondType(),
            )
        new_bonds.extend(
            dict(b, endpoint_atoms=[mapping[i] for i in b["endpoint_atoms"]])
            for b in bonds
        )
    try:
        Chem.SanitizeMol(rw)
        conf = Chem.Conformer(len(positions))
        conf.Set3D(False)
        for i, (x, y) in enumerate(positions):
            conf.SetAtomPosition(i, (10 * x, 10 * y - 9, 0))
        rw.RemoveAllConformers()
        rw.AddConformer(conf)
        block = Chem.MolToMolBlock(rw)
        check = Chem.MolFromMolBlock(block, removeHs=False)
        if not check or Chem.MolToSmiles(check) != Chem.MolToSmiles(rw):
            return raw
    except (ValueError, RuntimeError):
        return raw
    axis = right - left
    normal = np.asarray([-axis[1], axis[0]])
    den = float(axis @ axis)

    def local(point):
        step = np.asarray(point) - left
        return [float(step @ axis / den), float(step @ normal / den)]

    _, apex, cy, depth, height, top, bottom, sign = arc
    endpoints = [local((apex, top)), local((apex, bottom))]
    if sign < 0:
        endpoints.reverse()
    mark = dict(
        donor=donor.GetIdx(), metal=idx, count=count, ends=endpoints, text=local(number)
    )
    return dict(
        raw,
        atoms=new_atoms,
        bonds=new_bonds,
        molfile=block,
        smiles=Chem.MolToSmiles(check),
        _printed_groups=[(symbol, hidden)],
        _ligand_bracket=mark,
        _printed_r_sites=printed_r,
        _marker_confirmed=True,
        _view_signature=Chem.MolToSmiles(mol),
    )


def display_numbered_r_labels(raw, image):
    """Use the printed R spelling at an already confirmed isotope-coded wildcard."""
    import re

    tokens = raw.get("atoms", ())
    sites = [
        (i, "R" + hit[1])
        for i, a in enumerate(tokens)
        if (hit := re.fullmatch(r"\[([1-9]\d{0,2})\*\]", a["atom_symbol"]))
    ]
    if not sites or not raw.get("bonds") or max(image.size) > 1800:
        return raw
    pos, fit = _register(image, raw)
    if fit is None:
        return raw
    words = {q[1] for q in sites}
    lines = [
        (text, score, box)
        for text, score, box, levels in _sequence_words(image)
        if text in words and score >= 0.70 and min(levels) >= 0.50
    ]
    if not lines:
        return raw
    full = [
        (text, box)
        for text, score, box in _read_salt_words(image)
        if text in words and score >= 0.78
    ]
    chosen = dict(raw.get("_printed_r_sites", ()))
    for text, score, (l, t, r, b) in lines:
        if not any(
            word == text
            and min(r, x1) - max(l, x0) >= 0.65 * min(r - l, x1 - x0)
            and min(b, y1) - max(t, y0) >= 0.55 * min(b - t, y1 - y0)
            for word, (x0, y0, x1, y1) in full
        ):
            continue
        close = [
            i
            for i, label in sites
            if label == text
            and l - 0.21 * fit[0] <= pos[i, 0] <= r + 0.21 * fit[0]
            and t - 0.21 * fit[0] <= pos[i, 1] <= b + 0.21 * fit[0]
        ]
        if len(close) == 1:
            chosen[close[0]] = text
    return dict(raw, _printed_r_sites=list(chosen.items())) if chosen else raw


def _gapped_arm(image_distance, start, end):
    vec = end - start
    length = np.linalg.norm(vec)
    if length < 14:
        return False
    normal = np.array([-vec[1], vec[0]]) / length
    # Allow small registration errors by fitting the shaft away from the crossing.
    ts = np.linspace(0.015, 0.84, 63)
    offsets = np.linspace(-min(4.0, 0.08 * length), min(4.0, 0.08 * length), 11)
    xy = start + ts[:, None, None] * vec + offsets[None, :, None] * normal
    profiles = cv2.remap(image_distance, xy.astype("float32"), None, cv2.INTER_LINEAR)
    away = (ts >= 0.39) & (ts <= 0.81)
    index = np.argmin(np.mean(profiles[away] ** 2, axis=0))
    values = profiles[:, index]
    if np.quantile(values[away], 0.78) > max(1.25, 0.032 * length):
        return False
    near = ts < 0.25
    threshold = max(1.3, min(2.2, 0.022 * length))
    # Aspirational extrapolation alone is insufficient: the gap must have a
    # real width and there must be observed ink farther down the same limb.
    mask = near & (values > threshold)
    runs = np.flatnonzero(np.diff(np.r_[False, mask, False])).reshape(-1, 2)
    return any(
        (b - a) * (ts[1] - ts[0]) * length >= max(1.4, 0.025 * length) for a, b in runs
    )


def separate_overlaid_bridge_edges(raw, image):
    """Remove a shorter duplicate of a continuous foreground edge at a gapped crossing."""
    tokens = raw.get("atoms", ())
    if len(tokens) < 7 or not raw.get("bonds") or max(image.size) > 1800:
        return raw
    mol = Chem.MolFromMolBlock(raw.get("molfile", ""), removeHs=False)
    if not mol or mol.GetNumAtoms() != len(tokens) or mol.GetRingInfo().NumRings() < 2:
        return raw

    def plain(a):
        return (
            a.GetAtomicNum() == 6
            and a.IsInRing()
            and not a.GetIsAromatic()
            and not a.GetIsotope()
            and not a.GetFormalCharge()
            and tokens[a.GetIdx()]["atom_symbol"] == "C"
        )

    possible = []
    for center in mol.GetAtoms():
        if not plain(center) or center.GetDegree() < 3:
            continue
        links = [
            b.GetOtherAtom(center)
            for b in center.GetBonds()
            if b.IsInRing()
            and b.GetBondType() == Chem.BondType.SINGLE
            and plain(b.GetOtherAtom(center))
        ]
        for middle in links:
            if middle.GetDegree() != 3:
                continue
            arms = [a for a in middle.GetNeighbors() if a.GetIdx() != center.GetIdx()]
            if not all(plain(a) for a in arms):
                continue
            for tip in links:
                if tip.GetIdx() != middle.GetIdx() and tip.GetIdx() not in {
                    a.GetIdx() for a in arms
                }:
                    possible.append(
                        (
                            center.GetIdx(),
                            middle.GetIdx(),
                            tip.GetIdx(),
                            arms[0].GetIdx(),
                            arms[1].GetIdx(),
                        )
                    )
    if not possible:
        return raw
    # Quantized model coordinates provide a cheap collinearity prefilter.
    base = np.asarray([[a["x"] * image.width, a["y"] * image.height] for a in tokens])

    def overlap(xy, i, j, k):
        axis = xy[k] - xy[i]
        L = np.linalg.norm(axis)
        if L < 1e-5:
            return False
        part = xy[j] - xy[i]
        normal = np.array([-axis[1], axis[0]]) / L
        return 0.16 < part @ axis / (L * L) < 0.83 and abs(part @ normal) < 0.065 * L

    possible = [p for p in possible if overlap(base, *p[:3])]
    if not possible:
        return raw
    pos, fit = _register(image, raw)
    if fit is None:
        return raw
    gray = 255 - np.asarray(image.convert("L"))
    level = np.percentile(gray[gray > 30], 85) if np.any(gray > 30) else 0.0
    field = cv2.distanceTransform(
        (gray < max(38, 0.36 * level)).astype("uint8"), cv2.DIST_L2, 3
    )
    found = {}
    for i, j, k, a, b in possible:
        if not overlap(pos, i, j, k):
            continue
        axis = pos[k] - pos[i]
        L = np.linalg.norm(axis)
        if not 12 < L < 175:
            continue
        normal = np.array([-axis[1], axis[0]]) / L
        divergence = [float((pos[n] - pos[j]) @ normal) for n in (a, b)]
        if divergence[0] * divergence[1] >= 0 or min(map(abs, divergence)) < 0.18 * L:
            continue
        points = pos[i] + np.linspace(0.08, 0.92, 33)[:, None] * axis
        front = cv2.remap(
            field, points[None].astype("float32"), None, cv2.INTER_LINEAR
        ).ravel()
        if np.quantile(front, 0.92) > max(1.15, 0.029 * L):
            continue
        if not any(_gapped_arm(field, pos[j], pos[n]) for n in (a, b)):
            continue
        found[tuple(sorted((i, j)))] = [((i, k), (j, a)), ((i, k), (j, b))]
    if len(found) != 1:
        return raw
    pair, layers = next(iter(found.items()))
    if mol.GetBondBetweenAtoms(*pair).GetBondDir() != Chem.BondDir.NONE:
        return raw
    rw = Chem.RWMol(mol)
    rw.RemoveBond(*pair)
    try:
        Chem.SanitizeMol(rw)
        if len(Chem.GetMolFrags(rw)) != len(Chem.GetMolFrags(mol)):
            return raw
        Chem.ReapplyMolBlockWedging(rw)
        block = Chem.MolToMolBlock(rw)
        check = Chem.MolFromMolBlock(block, removeHs=False)
        if not check or Chem.MolToSmiles(check) != Chem.MolToSmiles(rw):
            return raw
    except (ValueError, RuntimeError):
        return raw
    bonds = [b for b in raw["bonds"] if tuple(sorted(b["endpoint_atoms"])) != pair]
    if len(bonds) != len(raw["bonds"]) - 1:
        return raw
    return dict(
        raw,
        bonds=bonds,
        molfile=block,
        smiles=Chem.MolToSmiles(check),
        _bridge_layers=[*raw.get("_bridge_layers", ()), *layers],
    )


def restore_repeated_free_words(raw, image):
    """Align separately printed, identical formula labels with model singleton fragments."""
    tokens = raw.get("atoms", ())
    if len(tokens) < 7 or len(tokens) > 350 or max(image.size) > 1800:
        return raw
    bonds = raw.get("bonds", ())
    joined = {i for e in bonds for i in e["endpoint_atoms"]}
    free = sorted(set(range(len(tokens))) - joined)
    if not 1 <= len(free) <= 24 or len(joined) < 6:
        return raw
    names = [tokens[i]["atom_symbol"].strip("[]") for i in free]
    rules = {
        "CH4": ("C", {"C", "Cl"}),
        "H2O": ("O", {"O", "C"}),
        "NH3": ("N", {"N", "C"}),
    }
    options = [
        (word, element)
        for word, (element, readable) in rules.items()
        if set(names) <= readable and (element in names or len(free) == 1)
    ]
    if not options:
        return raw
    mol = Chem.MolFromMolBlock(raw.get("molfile", ""), removeHs=False)
    if (
        not mol
        or mol.GetNumAtoms() != len(tokens)
        or len(Chem.GetMolFrags(mol)) != len(free) + 1
        or any(
            mol.GetAtomWithIdx(i).GetFormalCharge()
            or mol.GetAtomWithIdx(i).GetIsotope()
            for i in free
        )
    ):
        return raw
    lines = _sequence_words(image)
    ink = 255 - np.asarray(image.convert("RGB")).min(axis=2)
    for word, element in options:
        boxes = []
        for text, confidence, box, levels in sorted(lines, key=lambda z: -z[1]):
            l, t, r, b = map(int, box)
            h = b - t
            if text != word or confidence < 0.88 or min(levels) < 0.74 or h < 5:
                continue
            if any(
                min(r, q[2]) - max(l, q[0]) > 0.40 * min(r - l, q[2] - q[0])
                and min(b, q[3]) > max(t, q[1])
                for q in boxes
            ):
                continue
            pad = max(2, round(0.19 * h))
            l0 = max(0, l - pad)
            t0 = max(0, t - pad)
            r0 = min(image.width, r + pad)
            b0 = min(image.height, b + pad)
            outside = ink[t0:b0, l0:r0].copy()
            outside[t - t0 : b - t0, l - l0 : r - l0] = 0
            if np.count_nonzero(outside > 75) > max(1, round(0.06 * h)):
                continue
            boxes.append((l, t, r, b))
        if len(boxes) < 2 or len(boxes) not in (len(free), len(free) + 1):
            continue
        xy = np.array([((l + r) / 2, (t + b) / 2) for l, t, r, b in boxes])
        height = float(np.median([b - t for l, t, r, b in boxes]))
        pos, fit = _register(image, raw)
        if fit is None or fit[2] > 0.085 * fit[0]:
            continue
        # Each predicted singleton must fall on a different isolated printed
        # formula. A duplicate formula missed by the model also needs an
        # independently matching ink patch, far from the bonded structure.
        costs = np.linalg.norm(pos[free, None, :] - xy[None, :, :], axis=2)
        choices = costs.argmin(axis=1)
        if len(set(choices)) != len(free) or costs.min(axis=1).max() > max(
            0.70 * fit[0], 1.2 * height
        ):
            # A bounding box wider than the neural input may quantize several
            # formulae to one ordinate. A separate printed row still has a
            # definite order, provided its count, spacing and axis all agree.
            if len(boxes) != len(free) or len(free) < 3 or element not in names:
                continue
            spread = np.ptp(xy, axis=0)
            axis = int(np.argmax(spread))
            other = 1 - axis
            if (
                spread[other] > 0.55 * height
                or np.diff(np.sort(xy[:, axis])).min() < 1.12 * height
                or np.max(abs(pos[free, other] - xy[:, other].mean()))
                > max(1.2 * height, 0.70 * fit[0])
            ):
                continue
            choices = np.empty(len(free), dtype=int)
            choices[np.argsort(pos[free, axis], kind="stable")] = np.argsort(
                xy[:, axis]
            )
        missing = set(range(len(boxes))) - set(choices)
        if missing:
            k = missing.pop()
            l0, t0, r0, b0 = boxes[k]
            dist = np.maximum(
                np.maximum([l0, t0] - pos[list(joined)], pos[list(joined)] - [r0, b0]),
                0,
            )
            if np.linalg.norm(dist, axis=1).min() < 0.65 * fit[0]:
                continue

            def patch(box):
                l, t, r, b = box
                arr = (
                    cv2.resize(ink[t:b, l:r], (64, 36), interpolation=cv2.INTER_AREA)
                    .astype("float32")
                    .ravel()
                )
                arr -= arr.mean()
                return arr / max(1e-6, np.linalg.norm(arr))

            sample = patch(boxes[k])
            if not any(
                abs((r - l) / (b - t) - (r0 - l0) / (b0 - t0)) < 0.22
                and patch((l, t, r, b)) @ sample > 0.92
                for c in choices
                for l, t, r, b in [boxes[c]]
            ):
                continue
            remap = free + [len(tokens)]
            targets = xy[list(choices) + [k]]
        else:
            remap = free
            targets = xy[choices]
        from ocsr_service import crop_white_box

        l, t, r, b = crop_white_box(image)
        pad = raw.get("_projection_pad", 5)
        atoms = list(tokens)
        rw = Chem.RWMol(mol)
        if len(targets) > len(free):
            rw.AddAtom(Chem.Atom(element))
            atoms.append(dict(tokens[free[0]]))
        conf = rw.GetConformer()
        for i, (x, y) in zip(remap, targets):
            rw.ReplaceAtom(i, Chem.Atom(element))
            u = (x - l + pad) / (r - l + 2 * pad)
            v = (y - t + pad) / (b - t + 2 * pad)
            atoms[i] = dict(
                atoms[i],
                atom_symbol=element,
                x=float(u),
                y=float(v),
                printed_formula=word,
                printed_carbon=(element == "C"),
            )
            # MolScribe's CTAB spans ten units from left to right; estimate each
            # axis from the untouched core to place the isolated fragment there.
        for axis in ("x", "y"):
            norm = np.asarray([tokens[i][axis] for i in joined])
            src = np.asarray([getattr(conf.GetAtomPosition(i), axis) for i in joined])
            if np.ptp(norm) < 1e-6:
                return raw
            slope, offset = np.polyfit(norm, src, 1)
            for i in remap:
                point = conf.GetAtomPosition(i)
                setattr(point, axis, float(slope * atoms[i][axis] + offset))
                conf.SetAtomPosition(i, point)
        try:
            Chem.SanitizeMol(rw)
            Chem.ReapplyMolBlockWedging(rw)
            block = Chem.MolToMolBlock(rw)
            check = Chem.MolFromMolBlock(block, removeHs=False)
            if check is not None and Chem.MolToSmiles(rw) == Chem.MolToSmiles(check):
                return dict(
                    raw, atoms=atoms, molfile=block, smiles=Chem.MolToSmiles(check)
                )
        except (ValueError, RuntimeError):
            pass
    return raw


def trace_supported_by_ink(model, trace):
    """Distinguish a real bridge from a model bond spanning an empty patch of paper."""
    import json
    from pathlib import Path

    def load_record(response):
        return json.loads(Path(response.get("record")).read_text("utf8"))

    try:
        model_record = load_record(model)
        trace_record = load_record(trace)
        if (
            model_record["input_image"]["sha256"]
            != trace_record["input_image"]["sha256"]
        ):
            return False
        model_graph = model_record["candidate"]
        traced_graph = trace_record["candidate"]
        raw = model_record["raw_model"]
        atoms = model_graph["atoms"]
        vertices = traced_graph["atoms"]
        if (
            not 6 <= len(atoms) <= 180
            or abs(len(atoms) - len(vertices)) > 1
            or len(atoms) != len(raw["atoms"])
            or len(model_graph["bonds"]) <= len(atoms)
            or len(traced_graph["bonds"]) <= len(vertices)
        ):
            return False
        with Image.open(trace.get("crop")) as source:
            im = source.convert("RGB")
        raw["_projection_pad"] = raw["preprocess_pad"]
        xy, fit = _register(im, raw)
        if not fit or fit[2] > 0.055 * fit[0]:
            return False
        length = fit[0]
        xy = xy[[q["model_index"] for q in atoms]]
        traced_xy = np.array([(a["x_px"], a["y_px"]) for a in vertices])
        distances = np.linalg.norm(xy[:, None, :] - traced_xy, axis=2)

        def identity(atom):
            return atom["element"], atom["charge"], atom["isotope"]

        pairings = sorted(
            (distances[i, j], i, j)
            for i, j in zip(*np.where(distances < 0.36 * length))
            if identity(atoms[i]) == identity(vertices[j])
        )
        mapping = {}
        occupied = set()
        for _, i, j in pairings:
            if i not in mapping and j not in occupied:
                mapping[i] = j
                occupied.add(j)
        if max(len(atoms), len(vertices)) - len(mapping) > 1:
            return False
        for i in range(len(atoms)):
            mapping.setdefault(i, len(vertices) + i)

        def edges(graph, lookup):
            return {
                tuple(sorted((lookup[b["begin"]], lookup[b["end"]]))): b
                for b in graph["bonds"]
            }

        model_edges = edges(model_graph, mapping)
        traced_edges = edges(traced_graph, range(len(vertices)))
        excess = model_edges.keys() - traced_edges.keys()
        missing = traced_edges.keys() - model_edges.keys()
        if not 1 <= len(excess) <= 5 or not 2 <= len(missing) <= 5:
            return False
        for edge in model_edges.keys() & traced_edges.keys():
            a, b = model_edges[edge], traced_edges[edge]
            if (
                a["order"] != b["order"]
                or (a["stereo"] in (1, 6) or b["stereo"] in (1, 6))
                and a["stereo"] != b["stereo"]
            ):
                return False
        # A separate pair of rails or a dashed wedge can have a white center.
        # Search the whole bond width before declaring a model stroke absent.
        ink = (255 - np.min(np.asarray(im), axis=2)).astype("float32")
        points = {j: xy[i] for i, j in mapping.items()}
        points.update(enumerate(traced_xy))

        def coverage(edge, width):
            p, q = (points[i] for i in edge)
            v = q - p
            span = np.linalg.norm(v)
            if span < 0.4 * length:
                return None
            n = np.array([-v[1], v[0]]) / span
            grid = (
                p
                + np.linspace(0.20, 0.80, 31)[:, None, None] * v
                + np.linspace(-width, width, 21)[None, :, None] * n
            )
            signal = cv2.remap(ink, grid.astype("float32"), None, cv2.INTER_LINEAR).max(
                axis=1
            )
            return float(np.mean(signal > 60))

        for edge in missing:
            if traced_edges[edge]["order"] != 1 or traced_edges[edge]["stereo"] != 0:
                return False
            support = coverage(edge, max(1.3, 0.048 * length))
            if support is None or support < 0.90:
                return False
        for edge in excess:
            if model_edges[edge]["stereo"] not in (0, 3):
                continue
            support = coverage(edge, max(2.2, 0.17 * length))
            if support is not None and support < 0.20:
                return True
    except (KeyError, IndexError, TypeError, ValueError, OSError, cv2.error):
        return False
    return False


def trace_has_paired_wedges(reply, traced, model):
    """Two filled wedges meeting at their wide ends encode an intermediate carbon."""
    import json
    from pathlib import Path

    if (
        traced.GetNumAtoms() != model.GetNumAtoms() + 1
        or traced.GetNumBonds() != model.GetNumBonds() + 1
    ):
        return False
    if traced.GetRingInfo().NumRings() < 2 or traced.GetNumAtoms() > 180:
        return False
    record = json.loads(Path(reply.get("record")).read_text("utf8"))
    graph = record["candidate"]
    ends = {}
    for bond in graph["bonds"]:
        if bond["stereo"] == 1:
            ends.setdefault(bond["end"], []).append(bond["begin"])
    if not ends:
        return False
    by_id = {
        int(a.GetProp("_CDX_ATOM_ID")) - 10: a.GetIdx()
        for a in traced.GetAtoms()
        if a.HasProp("_CDX_ATOM_ID")
    }
    if len(by_id) != len(graph["atoms"]):
        return False
    target = Chem.Mol(model)
    Chem.RemoveStereochemistry(target)
    image = None
    for mid, tips in ends.items():
        if len(tips) != 2 or not all(i in by_id for i in [mid, *tips]):
            continue
        c = traced.GetAtomWithIdx(by_id[mid])
        if (
            c.GetAtomicNum() != 6
            or c.GetIsotope()
            or c.GetFormalCharge()
            or c.GetDegree() != 2
            or not c.IsInRing()
        ):
            continue
        i, k = (by_id[a] for a in tips)
        if traced.GetBondBetweenAtoms(i, k) or {
            a.GetIdx() for a in c.GetNeighbors()
        } != {i, k}:
            continue
        if any(
            traced.GetAtomWithIdx(t).GetAtomicNum() != 6
            or traced.GetAtomWithIdx(t).GetDegree() < 3
            for t in (i, k)
        ):
            continue
        shortened = Chem.RWMol(traced)
        shortened.AddBond(i, k, Chem.BondType.SINGLE)
        shortened.RemoveAtom(c.GetIdx())
        Chem.RemoveStereochemistry(shortened)
        Chem.SanitizeMol(shortened)
        if Chem.MolToSmiles(shortened) != Chem.MolToSmiles(target):
            continue
        xy = np.array([(a["x_px"], a["y_px"]) for a in graph["atoms"]])
        p, q = xy[tips]
        v = q - p
        length = np.linalg.norm(v)
        if not 18 < length < 260:
            continue
        normal = v[::-1] * [-1, 1] / length
        delta = xy[mid] - p
        if (
            not 0.37 < delta @ v / length**2 < 0.63
            or abs(delta @ normal) > 0.065 * length
        ):
            continue
        if image is None:
            with Image.open(reply.get("crop")) as source:
                image = 255 - np.min(np.asarray(source.convert("RGB")), axis=2)
        along = np.linspace(0.12, 0.88, 25)
        grid = (
            p
            + along[:, None, None] * v
            + np.linspace(-0.16, 0.16, 65)[None, :, None] * length * normal
        )
        ink = cv2.remap(image, grid.astype("float32"), None, cv2.INTER_LINEAR)
        filled = ink > max(65, 0.45 * float(ink.max()))
        if filled[:, [0, -1]].any() or not np.all(
            np.diff(filled, axis=1).sum(axis=1) == 2
        ):
            continue
        width = filled.sum(axis=1)
        center = np.median(width[10:15])
        if center < max(6, 1.55 * max(np.mean(width[:3]), np.mean(width[-3:]))):
            continue
        if (
            np.corrcoef(width[:12], along[:12])[0, 1] > 0.88
            and np.corrcoef(width[-12:], along[-12:])[0, 1] < -0.88
        ):
            return True
    return False


def trace_has_printed_cyano(reply, traced, model):
    """Resolve NC versus CN from the side on which the scaffold touches the printed word."""
    import json
    from pathlib import Path

    if (
        traced.GetNumAtoms() != model.GetNumAtoms()
        or traced.GetNumBonds() != model.GetNumBonds()
    ):
        return False
    target = Chem.MolToSmiles(model)
    for bond in traced.GetBonds():
        if bond.GetBondType() != Chem.BondType.TRIPLE:
            continue
        a, b = sorted(
            [bond.GetBeginAtom(), bond.GetEndAtom()], key=lambda q: q.GetDegree()
        )
        if (
            a.GetDegree() != 1
            or b.GetDegree() != 2
            or {a.GetSymbol(), b.GetSymbol()} != {"C", "N"}
        ):
            continue
        if (
            a.GetIsotope()
            or b.GetIsotope()
            or a.GetNumRadicalElectrons()
            or b.GetNumRadicalElectrons()
        ):
            continue
        iso = a.GetSymbol() == "C"
        if (a.GetFormalCharge(), b.GetFormalCharge()) != ((-1, 1) if iso else (0, 0)):
            continue
        hyp = Chem.RWMol(traced)
        end = hyp.GetAtomWithIdx(a.GetIdx())
        root = hyp.GetAtomWithIdx(b.GetIdx())
        end.SetAtomicNum(b.GetAtomicNum())
        root.SetAtomicNum(a.GetAtomicNum())
        end.SetFormalCharge(0 if iso else -1)
        root.SetFormalCharge(0 if iso else 1)
        Chem.SanitizeMol(hyp)
        if Chem.MolToSmiles(hyp) != target:
            continue
        core = next(n for n in b.GetNeighbors() if n.GetIdx() != a.GetIdx())
        if not all(v.HasProp("_CDX_ATOM_ID") for v in (b, core)):
            continue
        with Image.open(reply.get("crop")) as source:
            image = source.convert("RGB")
        record = json.loads(Path(reply.get("record")).read_text("utf8"))
        atoms = record["candidate"]["atoms"]

        def location(atom):
            node = atoms[int(atom.GetProp("_CDX_ATOM_ID")) - 10]
            return np.array([node["x_px"], node["y_px"]])

        tip = location(b)
        outside = location(core)
        ink = 255 - np.asarray(image.convert("L"))
        for text, confidence, box, levels in _sequence_words(image):
            if text not in ("NC", "CN") or confidence < 0.85 or min(levels) < 0.68:
                continue
            l, t, r, bt = map(int, box)
            h = bt - t
            if (
                h < 5
                or not l - h * 0.55 < tip[0] < r + h * 0.55
                or not t - 0.65 * h < tip[1] < bt + 0.65 * h
            ):
                continue
            side = (
                1
                if outside[0] > r + 0.30 * h
                else -1
                if outside[0] < l - 0.30 * h
                else 0
            )
            if not side or abs(outside[1] - (bt + t) / 2) > 1.25 * abs(
                outside[0] - (r + l) / 2
            ):
                continue
            if b.GetSymbol() != (text[-1] if side == 1 else text[0]):
                continue
            sample = ink[t:bt, l:r]
            if not sample.size:
                continue

            def normalize(img):
                v = (
                    cv2.resize(img, (48, 28), interpolation=cv2.INTER_AREA)
                    .astype("float32")
                    .ravel()
                )
                v -= v.mean()
                return v / max(1e-6, np.linalg.norm(v))

            obs = normalize(sample)
            scores = {}
            for word in ("NC", "CN", "NO", "ON"):
                vals = []
                for face in ("arial.ttf", "arialbd.ttf", "times.ttf", "timesbd.ttf"):
                    try:
                        vals.append(
                            float(
                                obs @ normalize(_printed_label_image(word, face, False))
                            )
                        )
                    except OSError:
                        pass
                scores[word] = max(vals, default=-1.0)
            if (
                scores[text] > 0.65
                and scores[text] - max(v for k, v in scores.items() if k != text)
                > 0.055
            ):
                return True
    return False


def open_triangle_interiors(image):
    """Find empty triangular interiors with three resolved sides on the input image."""
    if max(image.size) > 1800:
        return []
    ink = (np.min(np.asarray(image.convert("RGB")), axis=2) < 166).astype("uint8")
    curves, tree = cv2.findContours(ink, cv2.RETR_CCOMP, cv2.CHAIN_APPROX_SIMPLE)
    if tree is None:
        return []
    holes = []
    for contour, info in zip(curves, tree[0]):
        area = cv2.contourArea(contour)
        if info[3] < 0 or not 80 < area < 11000:
            continue
        poly = cv2.approxPolyDP(contour, 0.045 * cv2.arcLength(contour, True), True)[
            :, 0, :
        ]
        if len(poly) != 3:
            continue
        side = np.linalg.norm(poly - np.roll(poly, 1, axis=0), axis=1)
        if side.min() < 12 or side.min() < 0.63 * side.max():
            continue
        left, top, width, height = cv2.boundingRect(poly)
        mask = np.zeros((height + 4, width + 4), np.uint8)
        cv2.fillConvexPoly(mask, (poly - [left - 2, top - 2]).astype("int32"), 1)
        depth = cv2.distanceTransform(mask, cv2.DIST_L2, 3)[2:-2, 2:-2]
        interior = depth > max(1.2, 0.048 * side.mean())
        if (
            np.count_nonzero(interior) > 12
            and not ink[top : top + height, left : left + width][interior].any()
        ):
            holes.append((poly, area))
    return holes


def restore_empty_triangle(raw, image):
    """Read a model-predicted cyclopropene double bond against its triangular ink contour."""
    bonds = raw.get("bonds", ())
    symbols = raw.get("atoms", ())
    doubles = [
        b
        for b in bonds
        if b.get("bond_type") == "double"
        and all(symbols[i].get("atom_symbol") == "C" for i in b["endpoint_atoms"])
    ]
    if not doubles or len(symbols) > 200:
        return raw
    adjacency = [set() for _ in symbols]
    for b in bonds:
        i, j = b["endpoint_atoms"]
        adjacency[i].add(j)
        adjacency[j].add(i)
    possible = [
        (i, j, next(iter(adjacency[i] & adjacency[j])))
        for b in doubles
        for i, j in [b["endpoint_atoms"]]
        if len(adjacency[i] & adjacency[j]) == 1
        and len(adjacency[i]) == 2
        and len(adjacency[j]) == 2
    ]
    if not possible:
        return raw
    holes = open_triangle_interiors(image)
    if not holes:
        return raw
    mol = Chem.MolFromMolBlock(raw.get("molfile", ""), removeHs=False)
    if not mol or mol.GetNumAtoms() != len(symbols):
        return raw
    xy, fit = _register(image, raw)
    if not fit or fit[2] > 0.045 * fit[0]:
        return raw
    fixes = set()
    gray = 255 - np.min(np.asarray(image.convert("RGB")), axis=2)
    for i, j, k in possible:
        pts = xy[[i, j, k]]
        if any(
            mol.GetAtomWithIdx(a).GetAtomicNum() != 6
            or mol.GetAtomWithIdx(a).GetIsotope()
            or mol.GetAtomWithIdx(a).GetFormalCharge()
            or mol.GetAtomWithIdx(a).GetNumRadicalElectrons()
            for a in (i, j, k)
        ):
            continue
        bond = mol.GetBondBetweenAtoms(i, j)
        if (
            not bond
            or bond.GetBondType() != Chem.BondType.DOUBLE
            or bond.GetIsAromatic()
            or not bond.IsInRingSize(3)
        ):
            continue
        area = cv2.contourArea(pts.astype("float32"))
        length = np.linalg.norm(pts[1] - pts[0])
        if (
            not 18 < length < 155
            or area < 90
            or _visible_rail_count(image, xy, i, j) != 1
        ):
            continue
        matches = [
            poly
            for poly, hole_area in holes
            if 0.65 * area < hole_area < 1.18 * area
            and np.linalg.norm(pts[:, None, :] - poly, axis=2).min(axis=1).max()
            < 0.23 * length
        ]
        if len(matches) != 1:
            continue
        # Check outside as well: a genuine second stroke can be drawn outside the ring.
        poly = matches[0]
        pi, pj = (
            poly[np.linalg.norm(poly - t, axis=1).argmin()].astype("float32")
            for t in pts[:2]
        )
        v = pj - pi
        normal = v[::-1] * [-1, 1] / np.linalg.norm(v)
        if normal @ (pts[2] - pi) > 0:
            normal = -normal
        samples = (
            pi
            + np.linspace(0.32, 0.68, 17)[:, None, None] * v
            + np.linspace(0.125, 0.32, 25)[None, :, None] * length * normal
        )
        if (
            cv2.remap(gray, samples.astype("float32"), None, cv2.INTER_LINEAR) > 63
        ).mean(axis=0).max() > 0.25:
            continue
        fixes.add(tuple(sorted((i, j))))
    if not fixes:
        return raw
    for i, j in fixes:
        mol.GetBondBetweenAtoms(i, j).SetBondType(Chem.BondType.SINGLE)
        for q in (i, j):
            a = mol.GetAtomWithIdx(q)
            a.SetNoImplicit(False)
    try:
        Chem.SanitizeMol(mol)
        Chem.ReapplyMolBlockWedging(mol)
        block = Chem.MolToMolBlock(mol)
        read = Chem.MolFromMolBlock(block, removeHs=False)
        if not read or Chem.MolToSmiles(read) != Chem.MolToSmiles(mol):
            return raw
    except (ValueError, RuntimeError):
        return raw
    return dict(
        raw,
        molfile=block,
        smiles=Chem.MolToSmiles(mol),
        bonds=[
            dict(b, bond_type="single")
            if tuple(sorted(b["endpoint_atoms"])) in fixes
            else b
            for b in bonds
        ],
    )
