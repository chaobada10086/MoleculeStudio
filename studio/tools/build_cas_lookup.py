"""Build the offline lookup from EPA's DSSTox 2021r1 CSV (CC0).

Source: https://doi.org/10.23645/epacomptox.5588566.v6
File: https://clowder.edap-cluster.com/files/616dd943e4b0a5ca8aeea69d
"""
import argparse
import csv
import re
import sqlite3
import tempfile
from contextlib import closing
from pathlib import Path


def records(source):
    with source.open(encoding='utf-8-sig', newline='') as stream:
        rows = csv.DictReader(stream)
        if not {'casrn', 'inchiKey', 'inchi'}.issubset(rows.fieldnames or ()):
            raise ValueError('Expected the EPA DSSTox CSV with casrn, inchiKey and inchi columns')
        for row in rows:
            cas, key, inchi = (row[field].strip() for field in ('casrn', 'inchiKey', 'inchi'))
            if not re.fullmatch(r'[0-9]{2,7}-[0-9]{2}-[0-9]', cas):
                continue
            digits = cas.replace('-', '')
            checksum = sum(i * int(digit) for i, digit in enumerate(digits[-2::-1], 1))
            if checksum % 10 != int(digits[-1]):
                continue
            if re.fullmatch(r'[A-Z]{14}-[A-Z]{10}-[A-Z]', key) and inchi.startswith('InChI='):
                yield cas, key, inchi


def build(source, output):
    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output.parent) as work:
        temporary = Path(work) / output.name
        with closing(sqlite3.connect(temporary)) as connection:
            connection.execute('create table lookup(cas text not null, inchikey text not null, inchi text not null)')
            with connection:
                inserted = connection.executemany('insert into lookup values (?,?,?)', records(source))
                if inserted.rowcount <= 0:
                    raise ValueError('No complete CAS/structure records found')
                connection.execute('create index by_cas on lookup(cas)')
                connection.execute('create index by_structure on lookup(inchikey)')
                connection.execute('create table provenance(source text, license text)')
                connection.execute('insert into provenance values (?,?)', (
                    'https://doi.org/10.23645/epacomptox.5588566.v6',
                    'https://creativecommons.org/publicdomain/zero/1.0/'))
            if connection.execute('pragma quick_check').fetchone() != ('ok',):
                raise ValueError('SQLite integrity check failed')
        temporary.replace(output)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path, help='DSSTox_Identifiers_and_CASRN_2021r1.csv')
    parser.add_argument('output', type=Path, help='build directory/chemistry_runtime/cas_lookup.sqlite3')
    args = parser.parse_args()
    build(args.source, args.output)
