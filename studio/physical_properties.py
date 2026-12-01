"""Offline descriptors and estimates for a single, sanitized RDKit molecule."""
import json
import math
import sys
from pathlib import Path

from rdkit import Chem
from rdkit.Chem import Descriptors as D, rdMolDescriptors

RUNTIME = Path(__file__).resolve().parent / "property_runtime"


def joback(mol):
    counts = [0] * mol.GetNumAtoms()
    boiling, melting = 198.2, 122.5  # Joback temperatures are in kelvin.
    hvap = 15.30  # kJ/mol at the normal boiling point
    tc_sum = pc_sum = 0.0
    for group in json.loads((RUNTIME / "joback.json").read_text(encoding="utf8")):
        matches = mol.GetSubstructMatches(Chem.MolFromSmarts(group["smarts"]))
        for match in matches:
            for index in match:
                counts[index] += 1
        if matches:
            tc_sum += len(matches) * (group["Tc"] if group["Tc"] is not None else math.nan)
            pc_sum += len(matches) * (group["Pc"] if group["Pc"] is not None else math.nan)
            boiling += len(matches) * (group["Tb"] if group["Tb"] is not None else math.nan)
            hvap += len(matches) * (group["Hvap"] if group["Hvap"] is not None else math.nan)
            melting += len(matches) * (group["Tm"] if group["Tm"] is not None else math.nan)
    if any(count != 1 for count in counts):
        return (None,) * 5
    pc_factor = 0.113 + 0.0032 * Chem.AddHs(mol).GetNumAtoms() - pc_sum
    pc = 100 / pc_factor**2 if pc_factor > 0 else None  # bar to kPa
    tc_factor = 0.584 + 0.965 * tc_sum - tc_sum**2
    tc = boiling / tc_factor if 0 < tc_factor < 1 else None
    return tuple(t - 273.15 if math.isfinite(t) and t > 0 else None for t in (melting, boiling)) + (hvap if math.isfinite(hvap) and hvap > 0 else None, tc, pc)


def indigo_pka(mol):
    if str(RUNTIME) not in sys.path:
        sys.path.insert(0, str(RUNTIME))
    try:
        from indigo import Indigo, IndigoException
    except (ImportError, OSError):
        return []
    try:
        engine = Indigo()
        model = engine.loadMolecule(Chem.MolToMolBlock(mol))
        values = [float(v) for v in model.pKaValues().split(",") if v.strip()]
        return [v for v in values if math.isfinite(v) and abs(v) < 99]
    except (IndigoException, OSError, RuntimeError, ValueError):
        return []


def predict(mol, ph, pressure=10.0):
    if not math.isfinite(pressure) or pressure <= 0:
        raise ValueError("P > 0")
    if not math.isfinite(ph) or not 0 <= ph <= 14:
        raise ValueError("pH must be between 0 and 14")
    mol = Chem.RemoveHs(mol)
    rows = []

    def add(label, value, unit=""):
        if isinstance(value, float):
            value = f"{value:.2f}"
        rows.append(f"{label}\t{value}{unit}" if value is not None else f"{label}\t—")

    add("分子式", rdMolDescriptors.CalcMolFormula(mol))
    add("平均分子量", D.MolWt(mol), " g/mol")
    add("精确质量", f"{D.ExactMolWt(mol):.5f}", " Da")
    add("TPSA", D.TPSA(mol), " Å²")
    add("HBD / HBA", f"{D.NumHDonors(mol)} / {D.NumHAcceptors(mol)}")
    add("可旋转键", D.NumRotatableBonds(mol))
    add("Fraction C(sp³)", D.FractionCSP3(mol))
    neutral = all(not (a.GetFormalCharge() or a.GetNumRadicalElectrons()) for a in mol.GetAtoms())
    organic = any(a.GetAtomicNum() == 6 for a in mol.GetAtoms()) and all(
        a.GetAtomicNum() in (1, 6, 7, 8, 9, 15, 16, 17, 35, 53) for a in mol.GetAtoms())
    logp = D.MolLogP(mol) if neutral and organic else None
    add("cLogP (Wildman–Crippen)", logp)
    add("摩尔折射率", D.MolMR(mol) if neutral and organic else None, " cm³/mol")
    pka = []
    logd = None
    if neutral and organic:
        # Use a monoprotic approximation only for a single identified acid or
        # base. Avoid treating the model's generic hydrocarbon fallback as pKa.
        acid = mol.GetSubstructMatches(Chem.MolFromSmarts("[O,S;H1]-[C,S,P](=[O,S])"))
        base = mol.GetSubstructMatches(Chem.MolFromSmarts("[$([N;X3;+0;!$(N-[C,S,P]=[O,S,N]);!$(N~[N,O])]),$([nH0;+0])]"))
        polar_h = mol.GetSubstructMatches(Chem.MolFromSmarts("[O,S;H1]"))
        if acid or base or polar_h or mol.HasSubstructMatch(Chem.MolFromSmarts("[nH]")):
            pka = indigo_pka(mol)
            acid_sites = {m[0] for m in acid} | {m[0] for m in polar_h}
            if len(pka) == 1 and len(acid_sites) + len(base) == 1:
                exponent = ph - pka[0] if acid_sites else pka[0] - ph
                logd = logp - math.log10(1 + 10 ** exponent)
        elif all(a.GetAtomicNum() in (1, 6, 9, 17, 35, 53) for a in mol.GetAtoms()):
            logd = logp
    add("pKa (Indigo)", ", ".join(f"{v:.2f}" for v in pka) or None)
    add(f"logD (pH {ph:g})", logd)
    tm, tb, hvap, tc, pc = joback(mol) if neutral and organic else (None,) * 5
    add("估算熔点 (Joback)", tm, " °C")
    add("估算常压沸点 (Joback)", tb, " °C")
    reduced = None
    if tb is not None and pressure == 101.325:
        reduced = tb
    elif tb is not None and hvap is not None and (pressure < 101.325 or (pc is not None and pressure < pc and tc is not None)):
        inverse_t = 1 / (tb + 273.15) - 0.008314462618 / hvap * (math.log(pressure) - math.log(101.325))
        if inverse_t > 0 and (tc is None or 1 / inverse_t < tc):
            reduced = 1 / inverse_t - 273.15
    if tm is not None and reduced is not None and reduced <= tm:
        reduced = None
    if pc is not None and pressure >= pc:
        add("指定压力沸点", "P ≥ Pc")
    else:
        add("指定压力沸点", reduced, " °C")
    return "\n".join(rows)
