"""End-to-end verification tests for MoleculeStudio database_service.py."""
from pathlib import Path
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import database_service as ds


def run_tests():
    # 1. U9 96-bit EPC encoding & validation
    epc, short_code = ds.make_u9_epc(0x0502, 42, 0x0001)
    assert len(epc) == 24, f'Expected 24 hex chars (96 bit), got {len(epc)}'
    assert short_code == 'MS-0502-000042'
    parsed = ds.parse_u9_epc(epc)
    assert parsed is not None and parsed['lab_id'] == 0x0502 and parsed['bottle_seq'] == 42
    # Corrupting 1 hex digit must fail CRC16
    bad_epc = epc[:-1] + ('0' if epc[-1] != '0' else '1')
    assert ds.parse_u9_epc(bad_epc) is None

    with tempfile.TemporaryDirectory() as tmp:
        tmp_dir = Path(tmp)
        cfg = tmp_dir / 'databases.json'

        # 2. First-run storage setup creates default personal reagent & reaction libraries
        res = ds.handle_request({'op': 'set_storage_dir', 'storage_dir': str(tmp_dir / 'store')}, cfg)
        assert res['ok']
        reg = res['registry']
        reag_id = reg['active_reagent_lib_id']
        rxn_id = reg['active_reaction_lib_id']
        assert reag_id and rxn_id

        # 3. Export all 4 templates & import X-MOL xlsx with CAS -> structure enrichment
        for kind, ext in (('xmol', '.xlsx'), ('cheminventory', '.xlsx'), ('csv', '.csv'), ('sdf', '.sdf')):
            tp = tmp_dir / f'tpl_{kind}{ext}'
            r = ds.handle_request({'op': 'export_template', 'template': kind, 'out_path': str(tp)}, cfg)
            assert r['ok'] and tp.is_file() and tp.stat().st_size > 0

        imp = ds.handle_request({'op': 'import_reagents', 'lib_id': reag_id, 'file_path': str(tmp_dir / 'tpl_xmol.xlsx')}, cfg)
        assert imp['ok'] and imp['added'] == 2, f'Import failed: {imp}'
        # Re-import same file should deduplicate
        imp2 = ds.handle_request({'op': 'import_reagents', 'lib_id': reag_id, 'file_path': str(tmp_dir / 'tpl_xmol.xlsx')}, cfg)
        assert imp2['ok'] and imp2['added'] == 0 and imp2['skipped'] == 2

        # 4. Text & substructure search + grouping
        sr = ds.handle_request({'op': 'search_reagents', 'lib_id': reag_id, 'text': 'Fridge-C8'}, cfg)
        assert sr['ok'] and sr['matched_count'] == 1
        item = sr['items'][0]
        assert item['cas'] == '4892-02-8'
        assert len(item['epc_hex']) == 24
        if ds.HAS_RDKIT and ds.find_cas_db():
            # Methyl thiosalicylate contains a benzene ring + thiol + ester
            sub = ds.handle_request({'op': 'search_reagents', 'lib_id': reag_id, 'query_smiles': 'c1ccccc1S'}, cfg)
            assert sub['ok'] and sub['matched_count'] == 1, f'Substructure search failed: {sub}'

        # 5. UHF inventory reconciliation (matched, misplaced, missing, unknown)
        all_items = ds.handle_request({'op': 'search_reagents', 'lib_id': reag_id}, cfg)['items']
        epc_c8 = next(x['epc_hex'] for x in all_items if x['location'] == 'Fridge-C8')
        epc_c4 = next(x['epc_hex'] for x in all_items if x['location'] == 'Cabinet-C4')
        unknown_epc, _ = ds.make_u9_epc(0x0502, 999, 0x0001)
        audit = ds.handle_request({
            'op': 'uhf_audit',
            'lib_id': reag_id,
            'target_location': 'Fridge-C8',
            'epcs': [epc_c8, epc_c4, unknown_epc],
        }, cfg)
        assert audit['ok']
        assert len(audit['matched']) == 1
        assert len(audit['misplaced']) == 1
        assert len(audit['missing']) == 0
        assert len(audit['unknown']) == 1

        # 6. Reaction upsert + substructure reaction search + NMR attachment inspection
        rxn = ds.handle_request({
            'op': 'upsert_reaction',
            'lib_id': rxn_id,
            'data': {
                'title': 'CO2 dicarboxylation test',
                'project_tag': 'CO2',
                'rxn_smiles': 'C=CCCCC(C#N)(c1ccccc1)c1ccccc1>>COC(=O)CC(C#N)CCCC(C(=O)OC)(c1ccccc1)c1ccccc1',
                'conditions_text': 'fac-Ir(ppy)3 (1 mol%), TBAO (2 equiv.), DMF 2 mL, 450-460 nm, r.t., 24 h, CO2 (1 atm)',
                'catalyst': 'fac-Ir(ppy)3 (1 mol%)',
                'solvent': 'DMF',
                'wavelength': '450-460 nm',
                'atmosphere': 'CO2 (1 atm)',
                'yield_pct': 17.0,
                'purification': '10mL 滴定管硅胶柱 20h',
            },
        }, cfg)
        assert rxn['ok'] and rxn['item']['yield_pct'] == 17.0
        if ds.HAS_RDKIT:
            r_hit = ds.handle_request({
                'op': 'search_reactions',
                'lib_id': rxn_id,
                'query_smiles': 'C=CC>>C#N',
                'min_yield': 10.0,
            }, cfg)
            assert r_hit['ok'] and r_hit['matched_count'] == 1

        # Test Bruker acqus parser if real sample exists on desktop
        bruker_dir = Path(r'c:\Users\ChaobaDa\Desktop\LZW-529-S1')
        if bruker_dir.is_dir():
            att_info = ds.inspect_attachment(bruker_dir)
            assert att_info['kind'] == 'bruker_nmr' and att_info['spectra'][0]['nucleus'] == '1H'
        mnova_file = Path(r'c:\Users\ChaobaDa\Desktop\(4)dimethyl 5-cyano-2-methyl-2-phenylheptanedioate.mnova')
        if mnova_file.is_file():
            att_info2 = ds.inspect_attachment(mnova_file)
            assert att_info2['kind'] == 'mnova' and len(att_info2['spectra']) >= 2

        # 6b. Non-standard reaction CDXML (arrow-top molecule, Pd(haha)2 5%, multi-condition single line, bare 90%, amounts)
        cdxml_sample = (
            '<?xml version="1.0" encoding="UTF-8"?>'
            '<CDXML><page id="1">'
            '<fragment id="10"><n id="1" p="50 100"/><n id="2" p="80 100" Element="8"/><b id="3" B="1" E="2" Order="1"/></fragment>'
            '<t p="60 140"><s>0.20 mmol, 52 mg</s></t>'
            '<arrow id="20" BoundingBox="150 100 320 100"/>'
            '<fragment id="30"><n id="31" p="200 70"/><n id="32" p="230 70"/><n id="33" p="260 70" Element="35"/>'
            '<b id="34" B="31" E="32" Order="2"/><b id="35" B="32" E="33" Order="1"/></fragment>'
            '<t p="220 40"><s>Pd(haha)2 5%</s></t>'
            '<t p="220 85"><s>K2CO3 2 equiv.</s></t>'
            '<t p="220 125"><s>DMSO, r.t. N2, 12 h, 450-460 nm</s></t>'
            '<fragment id="40"><n id="41" p="400 100"/><n id="42" p="430 100"/><n id="43" p="460 100" Element="8"/>'
            '<b id="44" B="41" E="42" Order="1"/><b id="45" B="42" E="43" Order="1"/></fragment>'
            '<t p="420 140"><s>0.58 g</s></t>'
            '<t p="420 160"><s>90%</s></t>'
            '</page></CDXML>'
        )
        parsed = ds.parse_reaction_cdxml(cdxml_sample)
        assert len(parsed['reactants']) == 1 and len(parsed['reagents']) == 1 and len(parsed['products']) == 1, parsed
        assert parsed['yield_pct'] == 90.0, parsed
        assert 'Pd(haha)2 5%' in parsed['catalyst'], parsed
        assert parsed['solvent'] == 'DMSO', parsed
        assert parsed['temperature'] == 'r.t.', parsed
        assert parsed['atmosphere'] == 'N2', parsed
        assert parsed['time_text'] == '12 h', parsed
        assert parsed['wavelength'] == '450-460 nm', parsed
        assert '0.20 mmol' in parsed['reactant_amount'], parsed
        assert '0.58 g' in parsed['product_amount'], parsed

        # 6c. Auto-yield calculation when explicit Yield is absent (5 mmol -> 3 mmol = 60.0%, and 5 mmol -> 138.21 mg ethanol MW 46.07 = 60.0%)
        cdxml_mmol = (
            '<?xml version="1.0" encoding="UTF-8"?><CDXML><page id="1">'
            '<fragment id="10"><n id="1" p="50 100"/><n id="2" p="80 100" Element="8"/><b id="3" B="1" E="2" Order="1"/></fragment>'
            '<t p="60 140"><s>5 mmol</s></t>'
            '<arrow id="20" BoundingBox="150 100 320 100"/>'
            '<fragment id="40"><n id="41" p="400 100"/><n id="42" p="430 100"/><n id="43" p="460 100" Element="8"/>'
            '<b id="44" B="41" E="42" Order="1"/><b id="45" B="42" E="43" Order="1"/></fragment>'
            '<t p="420 140"><s>3 mmol</s></t>'
            '</page></CDXML>'
        )
        p_mmol = ds.parse_reaction_cdxml(cdxml_mmol)
        assert p_mmol['yield_pct'] == 60.0, p_mmol

        cdxml_mass = cdxml_mmol.replace('3 mmol', '138.21 mg')
        p_mass = ds.parse_reaction_cdxml(cdxml_mass)
        assert p_mass['yield_pct'] == 60.0, p_mass

        # 7. LAN Host start + client join + incremental sync + auth check
        host = ds.handle_request({
            'op': 'start_share_host',
            'lib_id': reag_id,
            'group_name': 'D502-TEST',
            'edit_password': 'secret',
            'readonly_password': 'view',
            'port': 0,
        }, cfg)
        assert host['ok']
        port = host['host']['port']
        try:
            cfg_client = tmp_dir / 'client.json'
            joined = ds.handle_request({
                'op': 'join_shared_library',
                'url': f'http://127.0.0.1:{port}',
                'group_name': 'D502-TEST',
                'password': 'secret',
                'kind': 'reagent',
                'member_name': 'Alice',
            }, cfg_client)
            assert joined['ok'] and joined['sync']['synced_reagents'] == 2 and joined['sync']['can_edit'] is True
            client_lib_id = joined['library']['id']

            # Client pushes a new reagent -> host receives it -> client syncs
            pushed = ds.handle_request({
                'op': 'upsert_reagent',
                'lib_id': client_lib_id,
                'data': {'cas': '64-17-5', 'name_en': 'Ethanol', 'name_zh': '乙醇', 'location': 'Cabinet-L1-1', 'spec': '500mL'},
            }, cfg_client)
            assert pushed['ok']
            c_items = ds.handle_request({'op': 'search_reagents', 'lib_id': client_lib_id}, cfg_client)['items']
            assert len(c_items) == 3

            # Wrong password must fail
            try:
                ds.handle_request({
                    'op': 'join_shared_library',
                    'url': f'http://127.0.0.1:{port}',
                    'group_name': 'D502-TEST',
                    'password': 'wrong',
                    'kind': 'reagent',
                }, cfg_client)
                raise AssertionError('Expected wrong password to fail')
            except ValueError as e:
                assert '密码' in str(e)
        finally:
            ds.handle_request({'op': 'stop_share_host', 'lib_id': reag_id}, cfg)

    print('ALL DATABASE SERVICE TESTS PASSED!')


if __name__ == '__main__':
    run_tests()
