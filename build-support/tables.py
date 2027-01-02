"""Generate 1.1.5 protocol tables locally. No saved profiles are read."""
import json
from pathlib import Path
from server import ag, customize, towers

out = Path('work/native')
definitions = towers.load_definitions(Path('runtime/PortalDefinitions.mko'), print)
if not definitions:
    raise SystemExit('Expected CUSA11379 1.30 PortalDefinitions.mko')
with (out / 'stages.inc').open('w') as f:
    for name, stages in sorted(definitions.items()):
        raw = ag.encode_ag(towers.stage_data(stages)['stages'])
        data = ''.join('\\x%02x' % b for b in raw)
        print('{%s,"%s",%d},' % (json.dumps(name), data, len(raw)), file=f)
with (out / 'slots.inc').open('w') as f:
    for char in sorted(customize.STARTER_SLOTS):
        inv = customize._character_inventory(None, char)
        for slug, item in inv['slugs'].items():
            print('{'+','.join(json.dumps(x or '') for x in
                  (char, slug, item, inv['slots'][item]))+'},', file=f)
owners = {**customize.KRYPT_SLOT_OWNERS, **customize.PS4_EQUIPMENT_OWNERS}
# Derive equipment and augment tables from local inputs.
import hashlib
import re

icons = {}
items = {}
colors = ['Green', 'Orange', 'White', 'Blue', 'Red']
types = {}
for line in Path('logs/ps4_items.txt').read_text().splitlines():
    row = line.split('\t')
    if len(row) == 4 and re.fullmatch('[A-F0-9]{32}', row[0]):
        items[row[1]] = row[0]
        if re.fullmatch('[A-Z0-9]{3}', row[2]) and row[3].startswith('Slot_'+row[2]+'_Icon_Style'):
            icons[row[0]] = row[2]
        if row[3] in ['Socket_'+c for c in colors]:
            types[row[0]] = 1 + colors.index(row[3][7:])
seq = {}
catalog = {}
augments = {}
for line in Path('logs/sequences/sequences.txt').read_text().splitlines():
    slug, handle, name = line.split('\t')
    seq[slug] = name
    if handle in icons:
        owners[slug] = (icons[handle], 'Icon')
    if handle in types:
        catalog[slug] = types[handle]
        augments[name] = slug
with (out / 'owners47.inc').open('w') as f:
    for slug, (char, slot) in sorted(owners.items()):
        if slot in ('GearA', 'GearB', 'GearC', 'Skin', 'Icon'):
            print('{"%s","%s","%s"},' % (slug, char, slot), file=f)

with (out/'levels61.inc').open('w') as f:
    for char, slug, ident in re.findall(r'\{"([A-Z0-9]+)","([0-9A-F]{32})","([0-9A-F]{24})","Gear[ABC]"\}', (out/'slots.inc').read_text()):
        name = seq.get(slug, '')
        first, third = items.get(name+'_Level1'), items.get(name+'_Level3')
        if first and third:
            print('{"%s","%s","%s","%s","%s"},' % (ident,slug,first,third,char), file=f)
with (out/'socket_types63.inc').open('w') as f:
    for slug, kind in sorted(catalog.items()):
        print('{"%s",%d},' % (slug,kind), file=f)
# Only previously equipped sources are restored by inventory26.inc.
legacy = [('D62_GREEN','SoulWinBonus'), ('D63_ORANGE','GlobalDamage'),
          ('D63_WHITE','Health'), ('D63_BLUE','CriticalHit'),
          ('D63_RED','BloodToPhysicalConversion'), ('D64_GREEN','SoulMercyBonus'),
          ('D65_GREEN','KoinFirstHitBonus'), ('D66_GREEN','KoinKomboBonus')]
with (out/'legacy67.inc').open('w') as f:
    for label, name in legacy:
        slug = augments['AUG_GEN_'+name]
        ident = hashlib.blake2s(f'gear_{label}_CONTROL_0'.encode(), person=b'MK11loot', digest_size=12).hexdigest().upper()
        print('{"%s","%s",%d},' % (ident,slug,catalog[slug]), file=f)
