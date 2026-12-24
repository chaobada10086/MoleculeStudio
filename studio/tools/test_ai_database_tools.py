"""End-to-end tests for shared built-in AI and MCP database & offline naming tools."""
from __future__ import annotations

import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET


REPO = Path(__file__).resolve().parents[2]
APP_DIR = Path(sys.argv[sys.argv.index('--app') + 1]).resolve() if '--app' in sys.argv else (REPO / 'studio')
SKILL_SCRIPTS = (APP_DIR / 'skills' / 'moleculestudio-draw' / 'scripts') if (APP_DIR / 'skills' / 'moleculestudio-draw' / 'scripts').is_dir() else (REPO / 'skills' / 'moleculestudio-draw' / 'scripts')
sys.path.insert(0, str(APP_DIR))
sys.path.insert(0, str(SKILL_SCRIPTS))


def main() -> int:
    import ai_assistant as ai
    import ai_database as aidb
    import draw as draw_cli
    saved_argv = list(sys.argv)
    sys.argv = [saved_argv[0], sys.executable, str(SKILL_SCRIPTS / 'draw.py')]
    try:
        import moleculestudio_mcp as mcp_srv
    finally:
        sys.argv = saved_argv

    with tempfile.TemporaryDirectory(prefix='ms_ai_db_test_') as tmp:
        tmp_dir = Path(tmp)
        cfg_file = tmp_dir / 'databases.json'
        os.environ['MOLECULE_STUDIO_DB_CONFIG'] = str(cfg_file)
        try:
            # 1. Verify all 12 tools are registered in built-in AI catalog and MCP sets
            catalog_names = {t['function']['name'] for t in ai.drawing_tool_catalog(True)}
            for name in aidb.DATABASE_TOOL_NAMES:
                assert name in catalog_names, f'Missing in built-in AI catalog: {name}'
            assert set(aidb.DATABASE_DIRECT_TOOL_NAMES) == set(mcp_srv.DB_STANDALONE)
            for name in aidb.DATABASE_CANVAS_TOOL_NAMES:
                assert name in mcp_srv.DIRECT, f'Missing in MCP DIRECT: {name}'
            assert 'name_zh' in draw_cli.FORMATS

            engine = ai.DrawingTools({'font': 'Times New Roman', 'text_size': '10'})

            # 2. Offline CAS lookup & chemical name translation
            cas_res = engine.call('lookup_cas_offline', {'cas': '67-68-5'})
            assert cas_res.get('name_zh'), f'Expected Chinese name for DMSO: {cas_res}'
            assert cas_res.get('smiles'), f'Expected SMILES for DMSO: {cas_res}'

            tr1 = engine.call('translate_chemical_name', {'smiles': 'CCO'})
            assert tr1.get('name_zh') and tr1.get('formula') == 'C2H6O', tr1

            tr2 = engine.call('translate_chemical_name', {'name_en': 'acetic acid'})
            assert tr2.get('name_zh') == '乙酸', tr2
            assert tr2.get('smiles'), tr2

            # 3. Create reagent & reaction libraries
            r_lib = engine.call('db_manage_libraries', {
                'action': 'create', 'name': '测试试剂库', 'kind': 'reagent',
                'storage_dir': str(tmp_dir / 'libs'), 'lab_code': '0A01',
            })
            assert r_lib['created'] and r_lib['library']['id'] == '0A01'

            rxn_lib = engine.call('db_manage_libraries', {
                'action': 'create', 'name': '测试反应库', 'kind': 'reaction',
                'storage_dir': str(tmp_dir / 'libs'), 'lab_code': '0B01',
            })
            assert rxn_lib['created'] and rxn_lib['library']['id'] == '0B01'

            listed = engine.call('db_manage_libraries', {'action': 'list'})
            assert len(listed['libraries']) == 2
            assert listed['active_reagent_lib_id'] == '0A01'
            assert listed['active_reaction_lib_id'] == '0B01'

            # 4. Save, partial-update, and search reagents (including substructure search)
            saved_r = engine.call('db_save_reagent', {
                'cas': '98-59-9', 'location': 'A柜/2层', 'spec': '100g', 'brand': 'Energy',
            })
            assert saved_r['saved']
            item = saved_r['item']
            assert item['uuid'] and item['epc_hex'] and item['smiles'], item
            uid = item['uuid']

            # Partial update must preserve brand/spec/cas
            upd_r = engine.call('db_save_reagent', {'uuid': uid, 'location': 'B柜/1层'})
            assert upd_r['item']['location'] == 'B柜/1层'
            assert upd_r['item']['brand'] == 'Energy'
            assert upd_r['item']['cas'] == '98-59-9'

            sr = engine.call('db_search_reagents', {'query_smiles': 'c1ccccc1', 'brand': 'Energy'})
            assert sr['count'] >= 1 and sr['items'][0]['uuid'] == uid, sr

            # 5. Save, search, and cross-link reactions
            saved_rxn = engine.call('db_save_reaction', {
                'title': 'TsCl 磺酰化测试',
                'project_tag': '磺酰化',
                'rxn_smiles': f"{item['smiles']}.CCO>>CCOC(=O)C",
                'conditions_text': 'Et3N, DCM, rt',
                'yield_pct': 86.5,
            })
            assert saved_rxn['saved'] and saved_rxn['item']['uuid']
            rxn_uid = saved_rxn['item']['uuid']

            srxn = engine.call('db_search_reactions', {'project_tag': '磺酰化', 'min_yield': 80})
            assert srxn['count'] == 1 and srxn['items'][0]['uuid'] == rxn_uid

            linked_rxns = engine.call('db_find_linked', {'mode': 'reagent_to_reactions', 'cas': '98-59-9'})
            assert linked_rxns['count'] >= 1, linked_rxns

            linked_reags = engine.call('db_find_linked', {
                'mode': 'reaction_to_reagents',
                'rxn_smiles': f"{item['smiles']}.CCO>>CCOC(=O)C",
            })
            assert linked_reags['count'] >= 1, linked_reags

            # 6. Export xlsx & template & UHF audit
            tpl_path = tmp_dir / 'tpl.xlsx'
            exp_r = tmp_dir / 'reagents.xlsx'
            exp_x = tmp_dir / 'reactions.xlsx'
            assert engine.call('db_import_export', {'action': 'export_template', 'template': 'xmol', 'out_path': str(tpl_path)})
            assert tpl_path.is_file()
            assert engine.call('db_import_export', {'action': 'export_reagents', 'out_path': str(exp_r)})
            assert exp_r.is_file()
            assert engine.call('db_import_export', {'action': 'export_reactions', 'out_path': str(exp_x)})
            assert exp_x.is_file()
            audit = engine.call('db_import_export', {'action': 'uhf_audit', 'epcs': [item['epc_hex']], 'target_location': 'B柜/1层'})
            assert len(audit.get('matched', [])) == 1, audit

            # 7. Attachment inspect & attach
            jdx = tmp_dir / 'sample.jdx'
            jdx.write_text('##TITLE=Test 1H\n##.OBSERVE NUCLEUS=^1H\n##.OBSERVE FREQUENCY=400.13\n##.SOLVENT NAME=CDCl3\n##END=\n', encoding='utf-8')
            insp = engine.call('db_attachments', {'action': 'inspect', 'path': str(jdx)})
            assert insp['info'].get('kind') == 'jcamp_nmr' and insp['info'].get('spectra'), insp
            att = engine.call('db_attachments', {'action': 'attach_reaction', 'record_id': saved_rxn['item']['id'], 'path': str(jdx)})
            assert att['attached'], att

            # 8. Verify canvas_reply allows pure DB replies without marking partial
            res_el = ET.Element('result', ok='true')
            reply = ai.canvas_reply(res_el, engine.actions, '已添加到试剂库。', '', drawing=True, db_operations=engine.db_operations)
            assert reply == '已添加到试剂库。' and res_el.get('partial') is None

            # 9. Database -> Canvas bridge (both db_draw_reagent & db_draw_reaction)
            drawn_reag = engine.call('db_draw_reagent', {'uuid': uid, 'x': 0, 'y': 0, 'include_label': True})
            assert drawn_reag['staged'] and drawn_reag.get('ref') and drawn_reag.get('label_ref')

            drawn_rxn = engine.call('db_draw_reaction', {'uuid': rxn_uid, 'x': 0, 'y': 140})
            assert drawn_rxn['staged']
            ai.validate_native_actions(engine.actions)

            # 10. Verify MCP standalone CLI dispatch (ai_database.py --mcp)
            proc = subprocess.run(
                [sys.executable, '-X', 'utf8', str(APP_DIR / 'ai_database.py'), '--mcp', 'db_search_reagents'],
                input=json.dumps({'text': '98-59-9'}).encode('utf-8'),
                capture_output=True,
                timeout=30,
                env=dict(os.environ, MOLECULE_STUDIO_DB_CONFIG=str(cfg_file)),
            )
            assert proc.returncode == 0, proc.stderr.decode('utf-8', 'replace')
            mcp_out = json.loads(proc.stdout.decode('utf-8'))
            assert mcp_out['count'] == 1 and mcp_out['items'][0]['uuid'] == uid

            # 11. Soft delete reagent & reaction
            del_r = engine.call('db_save_reagent', {'action': 'delete', 'uuid': uid})
            assert del_r['deleted']
            del_x = engine.call('db_save_reaction', {'action': 'delete', 'uuid': rxn_uid})
            assert del_x['deleted']

            print('ALL 11 AI/MCP DATABASE & OFFLINE NAMING TESTS PASSED!')
            return 0
        finally:
            os.environ.pop('MOLECULE_STUDIO_DB_CONFIG', None)


if __name__ == '__main__':
    raise SystemExit(main())
