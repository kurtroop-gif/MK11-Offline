"""Build schema and fixed response fragments without reading any user DB."""
import json
import sqlite3
from pathlib import Path
from tempfile import TemporaryDirectory
from server import krypt, wallet, ag, kore

with TemporaryDirectory() as tmp:
    db=Path(tmp)/"empty.db"
    krypt.Store(db)
    wallet.Wallet(db)
    con=sqlite3.connect(db)
    ddl=[row[0] for row in con.execute("SELECT sql FROM sqlite_master WHERE sql IS NOT NULL ORDER BY rowid")]
    con.close()
schema="BEGIN IMMEDIATE;"+';'.join(ddl)+";COMMIT;"
def fragment(name,raw):
    return 'static const unsigned char '+name+'[]={'+','.join(map(str,raw))+'};\n'
marker=b'\xf0\xf0\xf0\xf0'
start,end=kore.kore_response(marker).split(marker)
prefix=krypt.progress({"_":marker})
assert prefix.endswith(b'\x60\x01'+ag.encode_ag('_')+marker)
prefix=prefix[:-9]
Path('work/native/schema.h').write_text(
    "static const char schema[]="+json.dumps(schema)+";\n"+
    fragment("empty_island",krypt.progress({}))+fragment("island_prefix",prefix)+
    fragment("kore_start",start)+fragment("kore_end",end))

from server import handlers, customize
from types import SimpleNamespace
with TemporaryDirectory() as tmp:
    db=Path(tmp)/"empty.db"
    store=krypt.Store(db)
    w=wallet.Wallet(db)
    h=object.__new__(handlers.WithStats)
    h.server=SimpleNamespace(store=store,wallet=w)
    routes={k:v for k,v in h.routes.items() if v and k not in (handlers.KRYPT,handlers.ITEMS)}
    routes[handlers.LOADOUTS]=h.payload(handlers.LOADOUTS)
    seed=h.payload(handlers.ITEMS)
    items=ag.Reader(seed).unpack()['items']
    prefix=ag.header(0x60,1)+ag.encode_ag('items')+ag.header(0x50,len(items))
    assert seed.startswith(prefix)
    with sqlite3.connect(db) as con:
        for char in sorted(customize.STARTER_SLOTS):
            routes[handlers.INITIAL+'?character_key='+char]=h.initial_response(char,con)
    table=[]
    with Path("work/native/defaults.h").open('w') as f:
        f.write('enum { STARTERS=%d };\n'%len(items))
        f.write(fragment('starter_rows',seed[len(prefix):]))
        for i,(url,body) in enumerate(routes.items()):
            f.write(fragment(f'route_{i}',body))
            table.append('{%s,route_%d,sizeof route_%d}'%(json.dumps(url),i,i))
        f.write('static const struct fixed defaults[]={'+','.join(table)+'};\n')

from server import krypt_rules
grant_marker="TX_REPLACE"
grant=krypt_rules.grant(grant_marker,krypt_rules.BALANCE_KEY,"KeyBalance2Unlock")["user_data"]
first,last=ag.encode_ag(grant).split(ag.encode_ag(grant_marker))
with Path("work/native/schema.h").open('a') as out:
    out.write(fragment("grant_start",first)+fragment("grant_end",last))
