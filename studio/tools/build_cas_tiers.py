"""Combine strict and superset SQLite files into the Studio runtime database."""
import argparse
import sqlite3
from pathlib import Path
from tempfile import TemporaryDirectory


def build(strict, expanded, output):
    if output.resolve() in (strict.resolve(), expanded.resolve()):
        raise ValueError("Choose a new output path")
    output.parent.mkdir(exist_ok=True, parents=True)
    with TemporaryDirectory(dir=output.parent) as folder:
        stage = Path(folder) / output.name
        db = sqlite3.connect(stage, uri=True)
        try:
            source = sqlite3.connect(strict.resolve().as_uri() + '?mode=ro', uri=True)
            try:
                source.backup(db)
            finally:
                source.close()
            db.execute("attach database ? as ext", (expanded.resolve().as_uri() + '?mode=ro',))
            if db.execute("""select 1 from lookup a where not exists
                    (select 1 from ext.lookup b where b.cas=a.cas and
                     b.inchi=a.inchi and b.inchikey=a.inchikey) limit 1""").fetchone():
                raise ValueError("Expanded database does not include all strict entries")
            db.executescript("""
                create table candidates(cas text primary key, inchikey text not null,
                                        inchi text not null) without rowid;
                insert into candidates select b.cas,b.inchikey,b.inchi from ext.lookup b
                    where not exists (select 1 from lookup a where a.cas=b.cas);
                create index candidate_key on candidates(inchikey);
                insert into provenance select * from ext.provenance except select * from provenance;
            """)
            if db.execute("pragma main.integrity_check").fetchone() != ('ok',):
                raise ValueError("CAS database integrity check failed")
            print(db.execute("select (select count(*) from lookup),count(*) from candidates").fetchone())
        finally:
            db.close()
        stage.replace(output)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ('strict', 'expanded', 'output'):
        parser.add_argument(arg, type=Path)
    build(**vars(parser.parse_args()))
