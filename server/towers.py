"""Статические вызовы PortalInit из локального PS4 PortalDefinitions.mko 1.30."""
from hashlib import sha256
from struct import unpack_from

DIGEST = "2067e04a2544c28930e0500950104c0a416a7dc265ff30f242263a86f80e0cae"
STAGE = 0x8D9FF798
EVENTS = {
    0xC54E5744: "MK11PortalLadderEvent",
    0xD7259FB9: "MK11PortalBossEvent",
    0x48485309: "MK11PortalGroupBattleEvent",
    0xF353D6AE: "MK11PortalAllForOneEvent",
}


def load_definitions(path, log):
    try:
        with path.open("rb") as stream:
            data = stream.read(2367456 + 1)
    except FileNotFoundError:
        return {}
    except OSError as error:
        log(f"ToT disabled: {error}")
        return {}
    if sha256(data).hexdigest() != DIGEST:
        log("ToT disabled: unknown PortalDefinitions.mko")
        return {}

    def word(pos):
        return unpack_from("<I", data, pos)[0]

    pool = data.index(b"__global__\0") - 9

    def string(pos):
        start = pool + word(pos)
        return data[start:data.index(0, start)].decode("ascii")

    portals = {}
    # Формат таблицы методов и байткода только для проверенного файла.
    for index in range(word(8) - 1):
        method = 0x1E2B98 + 112 * index
        name = string(method).removesuffix("_PortalInit")
        pos = 72 + word(method + 32)
        end = pos + word(method + 64)
        stages = []
        while pos + 8 < end:
            if word(pos) == 12:
                native = word(pos + 16)
                if native == STAGE:
                    stages.append([])
                elif native in EVENTS:
                    stages[-1].append((string(pos - 8), EVENTS[native]))
            pos += 16 + 8 * (word(pos + 12) & 0xffff)
        portals[name] = stages
    log(f"ToT loaded {len(portals)} PS4 portal definitions")
    return portals


def stage_data(stages):
    return {"stages": [{"events": [{"name": name, "type": kind, "requirements": {}, "data": {}}
                                    for name, kind in events]} for events in stages]}
