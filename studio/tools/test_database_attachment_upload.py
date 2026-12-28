"""Regression checks for file picker uploads, using temporary libraries only."""
import io
import json
import struct
import sys
import tempfile
import unittest
from contextlib import closing
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import database_service as ds


class AttachmentTest(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        cfg = self.root / 'databases.json'
        self.reg = ds.handle_request({'op': 'set_storage_dir', 'storage_dir': str(self.root / 'store')}, cfg)['registry']
        self.lib = ds._find_lib(self.reg, self.reg['active_reaction_lib_id'])
        self.rid = ds.handle_request({'op': 'upsert_reaction', 'lib_id': self.lib['id'],
                                      'data': {'title': '测试反应'}}, cfg)['item']['id']

    def upload(self, files, target_uuid=''):
        header = json.dumps([[k, len(v)] for k, v in files.items()]).encode()
        payload = struct.pack('>I', len(header)) + header + b''.join(files.values())
        result = ds._store_upload(io.BytesIO(payload), len(payload), self.reg, self.lib, 'reaction', self.rid, target_uuid)
        return ds._attachment_file(self.lib, 'reaction', result['attachment']['id'])

    def test_archive_preserves_folders_and_previous_versions(self):
        a = self.upload({'核磁 1/1/fid': b'old', '核磁 1/1/pdata/1/1r': b'spectrum'})
        b = self.upload({'核磁 1/1/fid': b'new'})
        self.assertNotEqual(a, b)
        self.assertTrue(a.is_relative_to(self.root / 'store'))
        self.assertEqual((a / '1/fid').read_bytes(), b'old')
        self.assertEqual((a / '1/pdata/1/1r').read_bytes(), b'spectrum')
        self.assertEqual((b / '1/fid').read_bytes(), b'new')
        self.assertEqual(self.upload({'点板.jpg': b'image'}).read_bytes(), b'image')

    def test_host_catalog_excludes_subscriptions(self):
        cfg = self.root / 'databases.json'
        reg = ds.load_registry(cfg)
        reg['libraries'].append(dict(id='RW', name='joined', mode='remote_web', kind='reaction',
                                     remote_web=dict(remote_lib_id='B', url='http://127.0.0.1:1')))
        reg['active_reaction_lib_id'] = 'RW'
        ds.save_registry(reg, cfg)

        def guest(op, **kw):
            return ds.handle_request(dict(op=op, **kw), cfg, lan_client=True)

        catalog = guest('get_registry')['registry']
        self.assertEqual(catalog['active_reaction_lib_id'], self.lib['id'])
        self.assertNotIn('RW', [l['id'] for l in catalog['libraries']])
        self.assertNotIn('db_path', json.dumps(catalog))
        self.assertEqual(ds._build_web_app_beacon(cfg, 18680)['library_count'], len(catalog['libraries']))
        guest('set_active_library', lib_id=self.lib['id'])
        self.assertEqual(ds.load_registry(cfg)['active_reaction_lib_id'], 'RW')
        with self.assertRaises(ValueError):
            guest('search_reactions', lib_id='RW')
        with self.assertRaises(ValueError):
            guest('reagent_linked_reactions', reaction_lib_id='RW')
        with self.assertRaises(ValueError):
            ds._web_library(reg, 'RW', False)

    def test_changed_record_rejects_upload(self):
        with self.assertRaisesRegex(ValueError, '目标记录'):
            self.upload({'folder/fid': b'wrong'}, 'stale-uuid')
        with closing(ds.open_db(Path(self.lib['db_path']), self.lib['id'])) as con:
            self.assertEqual(con.execute('SELECT count(*) FROM reaction_attachments').fetchone()[0], 0)

    def test_invalid_manifest_not_registered(self):
        for name in ('../bad', 'dir/../bad', '/invalid', 'folder/C:bad'):
            with self.assertRaises(ValueError):
                self.upload({name: b'bad'})
        with closing(ds.open_db(Path(self.lib['db_path']), self.lib['id'])) as con:
            self.assertEqual(con.execute('SELECT count(*) FROM reaction_attachments').fetchone()[0], 0)


if __name__ == '__main__':
    unittest.main()
