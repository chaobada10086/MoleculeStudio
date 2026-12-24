"""End-to-end verification tests for MoleculeStudio database_service.py."""
from contextlib import closing, contextmanager
import threading
from unittest.mock import patch
from pathlib import Path
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import database_service as ds


@contextmanager
def isolated_backfill():
    # A live worker holds an SQLite handle, blocking Windows temp directory cleanup.
    existing = set(threading.enumerate())
    with patch.object(ds, "_online_lookup_cas_pubchem", return_value={}):
        try:
            yield
        finally:
            for worker in threading.enumerate():
                if worker not in existing and worker.name == "ms-auto-backfill":
                    worker.join(timeout=30)
                    if worker.is_alive():
                        raise RuntimeError("Test database backfill did not finish")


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

    with tempfile.TemporaryDirectory() as tmp, isolated_backfill():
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
            # Keep the sample inventory between the fixed March and December sort fixtures.
            from datetime import datetime
            with patch.object(ds, 'datetime', wraps=datetime) as clock:
                clock.now.return_value = datetime(2026, 12, 18, 12, 0)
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

        # Optional local fixtures for NMR readers
        bruker_dir = Path(__file__).parent / "fixtures" / "bruker"
        if bruker_dir.is_dir():
            att_info = ds.inspect_attachment(bruker_dir)
            assert att_info['kind'] == 'bruker_nmr' and att_info['spectra'][0]['nucleus'] == '1H'
        mnova_file = Path(__file__).parent / "fixtures" / "sample.mnova"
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
                'data': {'cas': '64-17-5', 'created_date': '2026-12-17', 'name_en': 'Ethanol', 'name_zh': '乙醇', 'location': 'Cabinet-L1-1', 'spec': '500mL'},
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

        # 8. Brand / spec / purity filters & default created_date DESC sorting
        for payload in (
            {'cas': '67-68-5', 'name_en': 'DMSO', 'name_zh': '二甲基亚砜', 'brand': '乐研', 'spec': '500 mL', 'purity': '99%', 'location': 'A柜/1层', 'created_date': '2026-3-5'},
            {'cas': '67-64-1', 'name_en': 'Acetone', 'name_zh': '丙酮', 'brand': '阿拉丁', 'spec': '100 mL', 'purity': 'AR', 'location': 'A柜/2层', 'created_date': '2026-12-19'},
            {'cas': '75-09-2', 'name_en': 'DCM', 'name_zh': '二氯甲烷', 'brand': '乐研', 'spec': '500 mL', 'purity': 'HPLC', 'location': '溶剂柜', 'created_date': '2026-12-19'},
        ):
            r = ds.handle_request({'op': 'upsert_reagent', 'lib_id': reag_id, 'data': payload}, cfg)
            assert r['ok'], r
        f_res = ds.handle_request({'op': 'search_reagents', 'lib_id': reag_id, 'brand': '乐研', 'spec': '500 mL'}, cfg)
        assert f_res['ok'] and f_res['matched_count'] == 2, f_res
        assert [x['cas'] for x in f_res['items']] == ['75-09-2', '67-68-5'], f_res['items']
        assert '乐研' in f_res['brands'] and '阿拉丁' in f_res['brands']
        assert '500 mL' in f_res['specs'] and '100 mL' in f_res['specs']
        assert 'HPLC' in f_res['purities']
        f_pur = ds.handle_request({'op': 'search_reagents', 'lib_id': reag_id, 'purity': 'AR'}, cfg)
        assert f_pur['matched_count'] == 1 and f_pur['items'][0]['cas'] == '67-64-1'
        s_asc = ds.handle_request({'op': 'search_reagents', 'lib_id': reag_id, 'brand': '乐研', 'sort_by': 'created_date_asc'}, cfg)
        assert [x['cas'] for x in s_asc['items']] == ['67-68-5', '4892-02-8', '75-09-2'], s_asc['items']
        s_desc_lim = ds.handle_request({'op': 'search_reagents', 'lib_id': reag_id, 'limit': 2}, cfg)
        # Same date 2026-12-19 tie-break by id DESC -> DCM (id 6) before Acetone (id 5)
        assert [x['cas'] for x in s_desc_lim['items']] == ['75-09-2', '67-64-1'], s_desc_lim['items']
        assert s_desc_lim['matched_total'] >= 5

        # 9. Member permission defaults (can_edit=False, can_export=True) + update + remove
        reg_m = ds.load_registry(cfg)
        m = ds._register_or_touch_member(reg_m, 'm_alice', 'Alice', '192.168.1.50', cfg)
        assert m['can_edit'] is False and m['can_export'] is True, m
        ml = ds.handle_request({'op': 'get_members'}, cfg)['members']
        assert len(ml) == 1 and ml[0]['id'] == 'm_alice'
        upd = ds.handle_request({'op': 'update_member_permission', 'member_id': 'm_alice', 'can_edit': True, 'can_export': False}, cfg)
        assert upd['member']['can_edit'] is True and upd['member']['can_export'] is False
        ds.handle_request({'op': 'remove_member', 'member_id': 'm_alice'}, cfg)
        assert ds.handle_request({'op': 'get_members'}, cfg)['members'] == []

        # 9b. 4-digit PIN validation, host viewing, and pending -> approve flow
        try:
            ds.handle_request({'op': 'set_web_settings', 'lan_password': '12'}, cfg)
            raise AssertionError('Expected non-4-digit PIN to fail')
        except ValueError as e:
            assert '4 位' in str(e)
        ws = ds.handle_request({'op': 'set_web_settings', 'lan_password': '5824'}, cfg)['web_access']
        assert ws['has_password'] is True and ws['join_pin'] == '5824'
        assert ds.handle_request({'op': 'get_web_settings'}, cfg)['web_access']['join_pin'] == '5824'
        reg_p = ds.load_registry(cfg)
        mp = ds._approve_or_touch_member(reg_p, 'm_bob', 'Bob', '192.168.1.60', cfg, status='pending')
        assert mp['status'] == 'pending'
        assert ds.handle_request({'op': 'get_members'}, cfg)['pending_count'] == 1
        app_res = ds.handle_request({'op': 'approve_member', 'member_id': 'm_bob'}, cfg)
        assert app_res['member']['status'] == 'approved' and app_res['member']['can_edit'] is False and app_res['member']['can_export'] is True
        assert app_res['pending_count'] == 0

        # 10. Database soft-delete requires exact confirm phrase, preserves disk file for 30 days, and restores cleanly
        try:
            ds.handle_request({'op': 'trash_library', 'lib_id': reag_id, 'confirm_text': '删除', 'lang': 'zh'}, cfg)
            raise AssertionError('Expected wrong confirm phrase to fail')
        except ValueError as e:
            assert '确认删除' in str(e)
        db_file = Path(next(x['db_path'] for x in ds.load_registry(cfg)['libraries'] if x['id'] == reag_id))
        tr = ds.handle_request({'op': 'trash_library', 'lib_id': reag_id, 'confirm_text': '确认删除', 'lang': 'zh'}, cfg)
        assert tr['ok'] and db_file.is_file(), 'Trashing must NEVER delete the .msdb file on disk'
        assert all(x['id'] != reag_id for x in tr['registry']['libraries'])
        assert any(x['id'] == reag_id for x in tr['registry']['trashed_libraries'])
        rs = ds.handle_request({'op': 'restore_library', 'lib_id': reag_id}, cfg)
        assert rs['ok'] and any(x['id'] == reag_id for x in rs['registry']['libraries'])
        assert rs['registry']['active_reagent_lib_id'] == reag_id
        # English phrase validation check
        tr_en = ds.handle_request({'op': 'trash_library', 'lib_id': reag_id, 'confirm_text': 'Confirm Delete', 'lang': 'en'}, cfg)
        assert tr_en['ok']
        ds.handle_request({'op': 'restore_library', 'lib_id': reag_id}, cfg)

        # 11. LAN discovery beacon & RPC (never leaks join_pin, owner-only op)
        beacon = ds._build_web_app_beacon(cfg, 18680)
        assert beacon['mode'] == 'web_app' and beacon['library_count'] >= 2
        assert beacon['has_pin'] is True and beacon['lan_enabled'] is True
        assert 'join_pin' not in beacon and 'lan_password_hash' not in beacon
        assert 'discover_lan' in ds._OWNER_ONLY_OPS
        disc = ds.handle_request({'op': 'discover_lan', 'timeout': 0.2, 'scan_subnet': False}, cfg)
        assert disc['ok'] is True and isinstance(disc['hosts'], list) and 'local_ip' in disc

        # 12. Batch import pre-warms OPSIN in a single call, handles non-numeric qty & U+FFFD, and dedupes cleanly
        import_xlsx = tmp_dir / 'batch_edge.xlsx'
        ds.write_xlsx(import_xlsx, ds.XMOL_COLUMNS, [
            ['', '999999-99-9', 'methyl (triphenylphosphoranylidene)acetate', '测试膦叶立德', '', '乐研', '', '98%', '5g', '3瓶', '', 'A柜', '', '', '', '2026-12-01', 'tester', '', '', '在库'],
            ['', '999999-99-8', 'iodine', '单质碘', '', '阿拉丁', '', 'AR', '100g', '两瓶', '', 'B柜', '', '', '', '2026-12-02', 'tester', '', '', '在库'],
            ['', '', '\ufffd-Ketoglutaric acid', '酮戊二酸', '', '麦克林', '', '99%', '1g+1g', '1g+1g', '', 'C柜', '', '', '', '2026-12-03', 'tester', '', '', '在库'],
            ['', '999999-99-8', 'iodine', '单质碘', '', '阿拉丁', '', 'AR', '100g', '两瓶', '', 'B柜', '', '', '', '2026-12-02', 'tester', '', '', '在库'],
        ], sheet_name='firstSheet')
        orig_opsin = ds.opsin_names_to_smiles
        opsin_calls = []

        def _spy_opsin(names, timeout=45):
            opsin_calls.append(list(names))
            return orig_opsin(names, timeout=timeout)

        ds.opsin_names_to_smiles = _spy_opsin
        try:
            imp_db_path = tmp_dir / 'imp_test.msdb'
            with closing(ds.open_db(imp_db_path, 'DE04')) as con:
                r1 = ds.import_reagents_file(con, import_xlsx, actor='tester', dedupe=True)
                assert r1['total_read'] == 4 and r1['added'] == 3 and r1['skipped'] == 1, r1
                assert len(opsin_calls) <= 1, f'Expected at most 1 batched OPSIN call, got {len(opsin_calls)}'
                assert r1['enriched'] >= 1, r1
                # Verify non-numeric quantity preserved verbatim
                qtys = {row[0] for row in con.execute('SELECT quantity FROM reagents WHERE deleted=0')}
                assert {'3瓶', '两瓶', '1g+1g'}.issubset(qtys), qtys
                # Re-import must skip all rows without invoking OPSIN
                opsin_calls.clear()
                r2 = ds.import_reagents_file(con, import_xlsx, actor='tester', dedupe=True)
                assert r2['added'] == 0 and r2['skipped'] == 4 and len(opsin_calls) == 0, (r2, opsin_calls)
        finally:
            ds.opsin_names_to_smiles = orig_opsin

        # 8b. Read-only search_reagents edge cases (R13): default params, empty result, missing/invalid lib_id
        default_res = ds.handle_request({'op': 'search_reagents', 'lib_id': reag_id}, cfg)
        assert default_res['ok'] is True and isinstance(default_res['items'], list) and default_res['matched_count'] >= 5, default_res
        empty_res = ds.handle_request({'op': 'search_reagents', 'lib_id': reag_id, 'text': '__NON_EXISTENT_REAGENT_9999__'}, cfg)
        assert empty_res['ok'] is True and empty_res['items'] == [] and empty_res['matched_count'] == 0, empty_res
        for bad_req in (
            {'op': 'search_reagents', 'lib_id': 'no-such-lib'},
            {'op': 'search_reagents', 'lib_id': ''},
        ):
            try:
                ds.handle_request(bad_req, cfg)
                raise AssertionError(f'Expected ValueError for {bad_req}')
            except ValueError as exc:
                assert '未找到数据库' in str(exc), str(exc)

        test_bottle_dedupe(tmp_dir)

    print('ALL DATABASE SERVICE TESTS PASSED!')


def test_bottle_dedupe(tmp_dir):
    path = tmp_dir / 'bottles.xlsx'
    a, b = [ds.make_u9_epc(0xABCD, i, 1)[0] for i in (1, 2)]
    def bottle(epc, location='A'):
        row = [''] * len(ds.XMOL_COLUMNS)
        row[1], row[3], row[11], row[18] = '64-17-5', '乙醇', location, epc
        return row

    with closing(ds.open_db(tmp_dir / 'bottles.msdb', 'DE04')) as con:
        ds.write_xlsx(path, ds.XMOL_COLUMNS, [bottle(a)])
        assert ds.import_reagents_file(con, path)['added'] == 1
        ds.write_xlsx(path, ds.XMOL_COLUMNS, [
            bottle(a, 'B'), bottle(b), bottle(b.lower(), 'C'),
            bottle(''), bottle('', 'D'), bottle('', 'D'),
        ])
        result = ds.import_reagents_file(con, path)
        assert (result['added'], result['skipped']) == (2, 4), result
        assert ds.import_reagents_file(con, path)['added'] == 0
        codes = {r[0] for r in con.execute('SELECT epc_hex FROM reagents')}
        assert len(codes) == 3 and {a, b} <= codes


if __name__ == '__main__':
    run_tests()
