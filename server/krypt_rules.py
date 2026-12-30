"""Правила по пакетам PS4 1.30. Булевы свойства ниже в представлении Reader."""
from collections import Counter

from .ag import Reader, Unsupported
from .inventory import CURRENCIES

MISC = "MK11KryptMiscSaveData"
METEOR = "mbRaidenMeteorDestroyed"
TOOLS = ("mbHammerUnlocked", "mbSpearUnlocked", "mbAmuletUnlocked", "mbBlindfoldUnlocked")
BALANCE_KEY = (60, 128)
BALANCE_DOOR = "Krypt_STI_CY_Design__MK11KryptStaticActor_166"
# actor -> (uniqueId, расходуемый бит, бит открытия). Пакеты 191, 193, 196.
DOORS = {BALANCE_DOOR: (2657871413, BALANCE_KEY, (60, 2048))}
COSTS = ("mKoinCost", "mSoulCost", "mHeartCost")


def properties(raw):
    if raw is None:
        return {}
    rows = Reader(raw).unpack()["dataStream"].get("propertiesArray", [])
    if not isinstance(rows, list):
        raise Unsupported("propertiesArray")
    return {k: v.get("value") for row in rows if isinstance(row, dict)
            for k, v in row.items() if isinstance(v, dict)}


def owns(db, key):
    return db.execute("SELECT 1 FROM krypt_unlocks WHERE page=? AND bit=?", key).fetchone()


def grant(tx, key, slug):
    item = dict(amount=1, itemType="GameUnlockableItem", slug=slug,
                source="KRYPT", source_detail="")
    return dict(game_unlockables=[dict(page_num=key[0], unlock_bit=key[1], item_data=None)],
                user_data=dict(transaction_id=tx, data=dict(unlockTracker=dict(items=[item]))))


def prepare(db, tx, records, reward):
    costs = Counter()
    activated = set()
    key_target = False
    was_intact = False
    meteor = False
    for name, raw in records.items():
        new = properties(raw)
        if name != MISC and "mNumTimesOpened" not in new:
            continue
        old = db.execute("SELECT raw FROM records WHERE name=?", (name,)).fetchone()
        prev = properties(old[0] if old else None)
        if name == MISC:
            # В пакетах 26, 144 и 193 активный флаг читается как False.
            for flag in (*TOOLS, METEOR):
                if prev.get(flag) is False and new.get(flag) is not False:
                    raise Unsupported("Krypt progression regression")
            was_intact = prev.get(METEOR) is True
            meteor = new.get(METEOR) is False and prev.get(METEOR) is not False
            continue
        count = new["mNumTimesOpened"]
        before = prev.get("mNumTimesOpened", 0)
        if type(count) is not int or type(before) is not int or count < 0:
            raise Unsupported("open count")
        if count <= before:
            if count < before and new.get("mNumTimesRespawned", 0) == prev.get("mNumTimesRespawned", 0):
                raise Unsupported("stale interactable")
            continue
        if name in DOORS:
            uid, _, _ = DOORS[name]
            if (before != 0 or count != 1 or
                    Reader(raw).unpack()["dataStream"].get("uniqueId") != uid):
                raise Unsupported("invalid door activation")
            activated.add(name)
        elif not any(new.get(f) for f in COSTS):
            key_target = True
        for slug, field in zip(CURRENCIES, COSTS):
            price = new.get(field, 0)
            if type(price) is not int or price < 0:
                raise Unsupported("object price")
            costs[slug] += price

    inv = reward or {}
    spent = Counter()
    for row in inv.get("inc_consumable", []):
        if not isinstance(row, dict) or type(row.get("inc_amount")) is not int:
            raise Unsupported("invalid debit")
        if not isinstance(row.get("item_slug"), str):
            raise Unsupported("invalid slug")
        if row["inc_amount"] < 0:
            spent[row.get("item_slug")] -= row["inc_amount"]
    if any(spent[k] < n for k, n in costs.items()):
        raise Unsupported("missing object payment")
    keys = [(r.get("page_num"), r.get("unlock_bit"))
            for r in inv.get("game_unlockables", []) if isinstance(r, dict)]
    if "SkeletonKey" in spent and (spent["SkeletonKey"] != 1 or not key_target):
        raise Unsupported("missing key interaction")
    if BALANCE_KEY in keys and not meteor:
        raise Unsupported("unexpected meteor key")
    if meteor:
        if owns(db, BALANCE_KEY) or owns(db, DOORS[BALANCE_DOOR][2]):
            raise Unsupported("meteor already claimed")
        if BALANCE_KEY not in keys:
            # Только отдельный пакет метеорита. Не теряем соседние операции.
            if not was_intact or len(records) != 1 or spent or keys or any(
                    rows for kind, rows in inv.items()
                    if kind not in ("inc_consumable", "user_data")):
                raise Unsupported("ambiguous meteor batch")
            return grant(tx, BALANCE_KEY, "KeyBalance2Unlock")
    # apply_batch запишет бит двери ниже в той же транзакции Store.
    for name, (_, key, unlocked) in DOORS.items():
        if name not in activated and unlocked not in keys:
            continue
        if name not in activated or keys.count(unlocked) != 1 or key in keys:
            raise Unsupported("door and unlock must match")
        if owns(db, unlocked) or not owns(db, key):
            raise Unsupported("missing key or already unlocked")
        db.execute("DELETE FROM krypt_unlocks WHERE page=? AND bit=?", key)
    return reward
