# MoleculeStudio Offline Drug Molecule Data Asset — Source & License Attribution

This directory (`drug_library/`) is a **separate data asset** bundled with MoleculeStudio for offline drug structure lookup, preview, and 2D editing. MoleculeStudio application source code remains under the repository's project license; the chemical structure and name data in `drugs_chembl.tsv` are derived from ChEMBL and are distributed under **Creative Commons Attribution-ShareAlike 3.0 Unported (CC BY-SA 3.0)**.

## Upstream Data Source

- **Database**: ChEMBL (ChEMBL_37)
- **Provider**: European Molecular Biology Laboratory – European Bioinformatics Institute (EMBL-EBI)
- **Release Date**: 2026-05-01
- **API Endpoint**: `https://www.ebi.ac.uk/chembl/api/data/molecule.json?max_phase=4&molecule_type=Small%20molecule&limit=1000`
- **Status Endpoint**: `https://www.ebi.ac.uk/chembl/api/data/status.json`
- **Data Build Date**: 2026-12-11
- **Upstream Licensing Page**: https://chembl.github.io/chembl-licensing/
- **License**: Creative Commons Attribution-ShareAlike 3.0 Unported (CC BY-SA 3.0) — https://creativecommons.org/licenses/by-sa/3.0/

## Derivative Processing Summary

The file `drugs_chembl.tsv` is derived from `ChEMBL_37` approved small-molecule records (`max_phase=4`, `molecule_type=Small molecule`) with the following deterministic transformations (`studio/tools/build_drug_library.py`):

1. Filtered to nameable single-component parent small-molecule drugs (excluding polymers, inorganics, multi-component salt mixtures, and duplicate stereochemical InChIKey / canonical isomeric SMILES records).
2. Preserved upstream ChEMBL isomeric SMILES stereochemistry (`@`/`@@`, `/`/`\`), computed normalized 2D coordinates with RDKit (CoordGen / rdDepictor), and retained only entries passing strict stereochemical CDXML round-trip verification.
3. Mapped WHO ATC first-level classification codes from ChEMBL into therapeutic categories and gated exported English synonyms strictly to standardized single-molecule generic nomenclature (`INN`, `ATC`, `USAN`, `BAN`, `USP`, `JAN`, `DCF`, `WHO`, `EMA`) plus curated exact generic equivalents (such as `Paracetamol` and `Acetylsalicylic acid`), excluding trade names, combination-product names, impurity phrases, and globally ambiguous synonyms.
4. Added a repo-reproducible curated Simplified Chinese generic-name alias layer matched strictly against official ChEMBL preferred names and standardized generic synonyms (no guesses from molecular formulas, and prodrug names such as `达比加群酯` are kept distinct from active-metabolite names).

## Dataset Statistics

- **Distinct verified small-molecule drugs**: 2099
- **Drugs with explicit stereochemistry preserved**: 990
- **Drugs with curated Simplified Chinese generic-name aliases**: 504
- **Verified standardized generic English synonyms exported**: 237 (ambiguous dropped: 0)
- **Verified DeepSeek V4.1 Flash Fast generic-name aliases matched**: 89 / 89 (built-in curated subset of 92 original candidates)
- **File**: `drugs_chembl.tsv` (1,670,454 bytes, SHA-256 `b705283f80822bd86ed653b7b92b3525a99b6c586d0c9d7a86e2501f96a8737e`)

## ShareAlike Notice

Any redistribution or adaptation of `drugs_chembl.tsv` must preserve this attribution notice and distribute derivatives of this data asset under CC BY-SA 3.0 (or a compatible ShareAlike license per CC BY-SA 3.0 terms).
