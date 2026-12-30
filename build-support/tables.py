"""Generate T57 protocol tables locally. No saved profiles are read."""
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
with (out / 'owners47.inc').open('w') as f:
    for slug, (char, slot) in sorted(owners.items()):
        if slot in ('GearA', 'GearB', 'GearC', 'Skin'):
            print('{"%s","%s","%s"},' % (slug, char, slot), file=f)
