"""Exercise the local lookup tiers without network access or a full dataset."""
from pathlib import Path
import sqlite3
import sys
import tempfile
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import chemistry_open as backend


def test_cas_tiers():
    marker = 'MS-CAS-CANDIDATE\n'
    with tempfile.TemporaryDirectory() as tmp, patch.object(backend, 'RUNTIME', Path(tmp)), \
            patch('urllib.request.urlopen', side_effect=AssertionError('unexpected network')):
        db = sqlite3.connect(Path(tmp) / 'cas_lookup.sqlite3')
        try:
            db.execute('create table lookup(cas,inchikey,inchi)')
            ethanol = backend.Chem.MolFromSmiles('CCO')
            first = ('64-17-5', backend.Chem.MolToInchiKey(ethanol), backend.Chem.MolToInchi(ethanol))
            water = backend.Chem.MolFromSmiles('O')
            second = ('7732-18-5', backend.Chem.MolToInchiKey(water), backend.Chem.MolToInchi(water))
            db.execute('insert into lookup values(?,?,?)', first)
            db.commit()
            assert backend.cas_lookup(second[0]) == ([], False)
            db.execute('create table candidates(cas,inchikey,inchi)')
            db.executemany('insert into candidates values(?,?,?)', [
                second, (first[0], second[1], second[2]), ('alias', first[1], first[2])])
            db.commit()
            assert backend.cas_lookup(first[0]) == ([(first[2],)], False)
            assert backend.cas_lookup(first[1], reverse=True) == ([(first[0],)], False)
            for action in ('ui-convert', 'ui-workspace-search'):
                for number, expected in [(first[0], False), (second[0], True)]:
                    xml = backend.run(number, 'chemical/x-name', 'text/xml', action)
                    assert xml.startswith(marker) == expected
                    assert backend.ET.fromstring(xml.removeprefix(marker)).tag == 'CDXML'
            reverse = backend.run(second[2], 'chemical/x-inchi', 'text/plain', 'ui-structure-to-cas')
            assert reverse.startswith(marker) and second[0] in reverse
            assert backend.cas_lookup('not-found') == ([], False)
        finally:
            db.close()


if __name__ == '__main__':
    test_cas_tiers()
