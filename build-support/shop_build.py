"""Freeze item pairs and AG fragments. Only the shuffled selection depends on the day."""
from pathlib import Path
from server import ag, purchases as p, customize
import json

# Reuse the CPython 3.11 MT implementation for identical daily permutations.
mt=Path('work/standalone/Python-3.11.11/Modules/_randommodule.c').read_text().splitlines(True)
assert 'Period parameters' in mt[78] and 'init_by_array' in mt[207]
Path('work/native/shuffle.h').write_text(''.join(mt[:67]+mt[78:85]+mt[103:109]+mt[121:156]+mt[182:233]).replace('PyObject_HEAD',''))
owned={x["item_slug"] for x in customize.starters(None)}
owned.update(p.ALL_SEQUENCES[k] for k in list(owned) if k in p.ALL_SEQUENCES)
chars=sorted(customize.STARTER_SLOTS)
groups=[p.ROTATION_POOL.get((char,slot),[]) for char in chars for slot in ("Skin","GearA","GearB","GearC")]
extras=list(p.R2_SPENDABLES.items())
assert len(extras)==10
day=20001
def product(entry):
    return ag.encode_ag(p.products_for([entry],day=day)['mTopSection'][0])
def bytes_decl(name,b):
    return 'static const unsigned char '+name+'[]={'+','.join(map(str,b))+'};\n'
def entry_c(name,entry):
    data=product(entry)
    i,j=[data.index(ag.encode_ag(ag.AGDate((day+x)*86400)))+1 for x in range(2)]
    off=data.index(entry[0].encode()) if entry[1] is None else 0
    return bytes_decl(name,data),f'{{{name},sizeof {name},{i},{j},{off}}}'
with Path('work/native/offers.h').open('w') as f:
    f.write(f'enum {{ CHARACTERS={len(chars)}, MAX_GROUP={max(map(len,groups))} }};\n')
    f.write('static const struct candidate equipment[]={\n')
    for group in groups:
        for key in group:
            first=p.ALL_SEQUENCES[key]
            assert len(key)==len(first)==32 and all(c in '0123456789ABCDEF' for c in key+first)
            f.write('{"%s","%s",%d},\n'%(key,first,int(key in owned or first in owned)))
    f.write('};\nstatic const unsigned offsets[]={0,')
    pos=0
    for g in groups:
        pos+=len(g)
        f.write(str(pos)+',')
    f.write('};\n')
    rows=[]
    for n,entry in enumerate(extras+[(next(iter(p.STORE_DEFINITIONS)),None)]):
        code,item=entry_c(f'offer_{n}',entry)
        f.write(code)
        rows.append(item)
    f.write('static const struct product forms[]={'+','.join(rows)+'};\n')
    f.write(bytes_decl('top',ag.header(0x60,2)+ag.encode_ag('mTopSection')+ag.header(0x50,9)))
    f.write(bytes_decl('bottom',ag.encode_ag('mBottomSection')+ag.header(0x50,1)))
from server import inventory as inv
with Path('work/native/definitions.h').open('w') as f:
    f.write('static const struct definition definitions[]={\n')
    for slug,handle in sorted({**inv.ALL_SEQUENCES,**inv.KRYPT_DEFINITIONS,**inv.FIRST_DEFINITION}.items()):
        assert len(slug)==len(handle)==32 and all(c in '0123456789ABCDEF' for c in slug+handle)
        f.write('{"%s","%s",%d,%d},\n'%(slug,handle,slug in inv.KRYPT_DEFINITIONS or slug in inv.ALL_SEQUENCES,slug in owned))
    f.write('};\n')
with Path('work/native/stock.h').open('w') as f:
    f.write('static const char *const extra_names[]={'+','.join(json.dumps(x) for x,_ in extras)+'};\n')
    f.write(f'enum {{ PRICE={p.PRICE} }};\n')
