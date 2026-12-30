"""Операции Крипты выполняются внутри транзакции Store.save_with_rewards."""
from collections import Counter, defaultdict
from random import Random
import re
from . import customize
from time import time

from .ag import AGDate, Unsupported
from .inventory import (ALL_SEQUENCES, SEQUENCE_NAMES, CURRENCIES, MAX_COUNT, R2_BLADES,
                        STORE_DEFINITIONS, gear_entry, totals, has_table)

PREMIUM = "Exp_PremiumCurrency"
PRICE = 10

OFFERS = {**STORE_DEFINITIONS, R2_BLADES: ALL_SEQUENCES[R2_BLADES]}


def item_slug(row):
    slug = row.get("item_slug")
    if not isinstance(slug, str) or not slug:
        raise Unsupported("item_slug")
    return slug


def resolve_item(db, slug):
    # В отличие от Switch, сервер не имеет доступа к InventoryManager.
    definition = db.execute(
        "SELECT first_slug FROM krypt_sequences WHERE slug=?", (slug,)
    ).fetchone()
    return definition[0] if definition else slug


def chest_spend(reward):
    data = reward.get("user_data", {}).get("data", {})
    if not isinstance(data, dict):
        return False
    spent = {row["item_slug"] for row in reward.get("inc_consumable", [])
             if row["inc_amount"] < 0 and row["item_slug"] in CURRENCIES}
    found = False
    for group in data.values():
        rows = group.get("items") if isinstance(group, dict) else None
        if not isinstance(rows, list):
            continue
        for row in rows:
            if not isinstance(row, dict):
                continue
            if str(row.get("source_detail", "")).startswith("KRYPT_"):
                return False
            if row.get("source") == "KRYPT" and str(row.get("slug")) in spent:
                found = True
    return found


def owned_items(db):
    owned = {row[0] for row in db.execute(
        "SELECT slug FROM match_gear UNION SELECT slug FROM krypt_purchases")}
    if has_table(db, "krypt_gear"):
        owned.update(row[0] for row in db.execute("SELECT slug FROM krypt_gear"))
    if has_table(db, "store_sales"):
        for slug, first in db.execute("SELECT slug, granted FROM store_sales"):
            owned.update((slug, first))
    return owned


def available(db):
    owned = owned_items(db)
    return {slug: n for n, (slug, first) in enumerate(OFFERS.items(), 1)
            if slug not in owned and first not in owned}


# PS4 CUSA11379 1.30, /data/mk11_offline/spendables.txt.
R2_SPENDABLES = {
    "PortalKoins1Key": 1200, "PortalSouls1Key": 1213, "PortalHearts1Key": 1202,
    "PortalXP1Key": 1204, "PortalForgeMatsKey": 1211, "PortalKollectorKey": 1212,
    "PortalFireKey": 1210, "Armor": 302, "SkipFight": 0, "SkeletonKey": 702,
}


def catalogue(db):
    return products_for((s, n) for s, n in available(db).items() if s in STORE_DEFINITIONS)


R2_PREVIEW_SKIN = "E0682AD246D89985244757ABCCD5029F"  # BAR_Skin1_Palette3
R2_SALES = {b"bar-sale": R2_PREVIEW_SKIN, b"bar-blades": R2_BLADES}


def rotation_pool():
    pool = defaultdict(list)
    for slug, (char, slot) in customize.PS4_EQUIPMENT_OWNERS.items():
        suffix = r"Skin[0-9]+_Palette[0-9]+" if slot == "Skin" else slot + r"[0-9]+"
        if char in customize.STARTER_SLOTS and re.fullmatch(char + "_" + suffix, SEQUENCE_NAMES.get(slug, "")):
            pool[char, slot].append(slug)
    return {key: sorted(rows) for key, rows in pool.items()}


ROTATION_POOL = rotation_pool()


def rotation_day():
    return int(time()) // 86400


def daily_offers(db, day):
    owned = owned_items(db)
    owned.update(item["item_slug"] for item in customize.starters(db))
    owned.update(ALL_SEQUENCES[s] for s in tuple(owned) if s in ALL_SEQUENCES)
    chars = sorted(customize.STARTER_SLOTS)
    extras = list(R2_SPENDABLES.items())
    Random(day).shuffle(extras)
    result = []
    for pos in range(8):
        char = chars[(8 * day + pos) % len(chars)]
        slot = "Skin" if pos % 2 == 0 else "Gear" + "ABC"[(day + pos // 2) % 3]
        candidates = list(ROTATION_POOL.get((char, slot), ()))
        Random(day * 8 + pos).shuffle(candidates)
        slug = next((s for s in candidates if s not in owned and ALL_SEQUENCES[s] not in owned), None)
        if slug:
            result.append((slug, None))
            owned.add(ALL_SEQUENCES[slug])
        else:
            result.append(extras[pos])
    return result + extras[8:]


def products_for(offers, *, binary_dates=False, day=None):
    start, end = "2020-01-01T00:00:00+0000", "2099-01-01T00:00:00+0000"
    if day is not None:
        start, end = AGDate(day * 86400), AGDate((day + 1) * 86400)
    elif binary_dates:
        # PS4 проверяет знак оставшихся секунд в int32. Обновляем срок в полночь UTC.
        midnight = int(time()) // 86400 * 86400
        start, end = AGDate(1577836800), AGDate(midnight + 2 * 86400)
    products = []
    for slug, number in offers:
        if number is None and slug in ALL_SEQUENCES:
            # PS4 resolves the sequence to its first state before rendering.
            item = {"LootItemType": "EquipmentItem", "equipmentId": slug,
                    "level": 1, "seed": 0, "isUniqueToPlayersInventory": True,
                    "dropWeight": 1, "dropFlags": 1, "premiumCurrencyPrice": PRICE}
        else:
            item = {"LootItemType": "SpendableItemLootItem", "dropWeight": 1,
                    "id": number, "item_slug": slug, "amount": 1, "premiumCurrencyPrice": PRICE}
        products.append({"mAvailabilities": [{
            "mReward": {"name": "OfflineStore", "dropCount": 1, "items": [item]},
            "mStartTime": start, "mEndTime": end,
        }]})
    return {"mTopSection": products[:9], "mBottomSection": products[9:]}


def transaction_id(request):
    if not isinstance(request, dict) or not isinstance(request.get("user_data"), dict):
        raise Unsupported("store user_data")
    tx = request["user_data"].get("transaction_id")
    if not isinstance(tx, str) or not tx.strip():
        raise Unsupported("store transaction_id")
    return tx


def purchase_order(request, spendables=None, *, equipment_offers=()):
    tx = transaction_id(request)
    for key, rows in request.items():
        if key == "user_data":
            continue
        if key not in ("inc_consumable", "add_game_item"):
            if rows != []:
                raise Unsupported("extra store operation")
    if spendables is not None and not (equipment_offers and request.get("add_game_item")):
        rows = request.get("inc_consumable")
        if request.get("add_game_item", []) != [] or not isinstance(rows, list) or len(rows) != 2:
            raise Unsupported("store spendable operations")
        changes = {}
        for row in rows:
            if not isinstance(row, dict) or type(row.get("inc_amount")) is not int:
                raise Unsupported("store spendable row")
            changes[item_slug(row)] = row["inc_amount"]
        if changes.pop(PREMIUM, None) != -PRICE or len(changes) != 1:
            raise Unsupported("store spendable price")
        slug, amount = next(iter(changes.items()))
        if slug not in spendables or amount != 1:
            raise Unsupported("store spendable grant")
        return tx, slug

    def single(key):
        rows = request.get(key)
        if not isinstance(rows, list) or len(rows) != 1 or not isinstance(rows[0], dict):
            raise Unsupported("store " + key)
        return rows[0]

    cost = single("inc_consumable")
    amount = cost.get("inc_amount")
    if item_slug(cost) != PREMIUM or type(amount) is not int or amount != -PRICE:
        raise Unsupported("store price")
    slug = item_slug(single("add_game_item"))
    if spendables is not None:
        slug = next((s for s in equipment_offers if slug in (s, ALL_SEQUENCES[s])), None)
        if slug is None:
            raise Unsupported("equipment not offered")
    elif slug not in STORE_DEFINITIONS:
        raise Unsupported("unknown offer")
    return tx, slug


def apply_batch(db, tx, reward):
    # Исходный AG всех секций, включая неприменённые, уже записан в batches.raw.
    deltas = Counter()
    unlocks = set()
    gear = []
    deferred = {}
    for kind, rows in reward.items():
        if kind == "user_data" or not rows:
            continue
        if kind not in ("inc_consumable", "game_unlockables", "add_game_item"):
            deferred[kind] = len(rows)
            continue
        for row in rows:
            if not isinstance(row, dict):
                raise Unsupported("invalid inventory row")
            if kind == "inc_consumable":
                amount = row.get("inc_amount")
                if type(amount) is not int:
                    raise Unsupported("inc_amount")
                deltas[item_slug(row)] += amount
            elif kind == "game_unlockables":
                page, bit = row.get("page_num"), row.get("unlock_bit")
                if type(page) is not int or type(bit) is not int:
                    raise Unsupported("invalid unlock")
                unlocks.add((page, bit))
            else:
                gear.append(resolve_item(db, item_slug(row)))

    if chest_spend(reward):
        deltas[PREMIUM] += 10

    balances = totals(db)
    validate_trade(db, reward, balances, gear, unlocks)
    for slug, delta in deltas.items():
        value = balances.get(slug, 0) + delta
        if value < 0:
            raise Unsupported("insufficient balance")
        if value > MAX_COUNT:
            raise Unsupported("count overflow")
        balances[slug] = value

    db.executemany("INSERT INTO krypt_deltas VALUES (?,?,?)",
                   ((tx, slug, delta) for slug, delta in deltas.items()))
    db.executemany("INSERT INTO krypt_unlocks VALUES (?,?,?)",
                   ((tx, page, bit) for page, bit in unlocks))
    db.executemany("INSERT INTO krypt_gear VALUES (?,?,?)",
                   ((tx, i, slug) for i, slug in enumerate(gear)))
    return tx, balances, [gear_entry(tx, i, slug) for i, slug in enumerate(gear)], deferred


def validate_trade(db, reward, balances, gear, unlocks):
    data = reward.get("user_data", {}).get("data")
    if not isinstance(data, dict):
        return
    tags = {str(row.get("source_detail")) for group in data.values()
            if isinstance(group, dict) and isinstance(group.get("items"), list)
            for row in group["items"] if isinstance(row, dict)}
    # PS4 sends a failed craft as matching currency debits without unlockTracker.
    actions = tags & {"KRYPT_FORGE", "KRYPT_SHRINE"}
    if not actions:
        return
    if len(actions) != 1:
        raise Unsupported("mixed trade")
    costs = Counter()
    outputs = set()
    for row in reward.get("inc_consumable", []):
        slug, n = item_slug(row), row["inc_amount"]
        if n < 0:
            costs[slug] -= n
        elif n > 0:
            outputs.add(slug)
    if any(balances.get(k, 0) < n for k, n in costs.items()):
        raise Unsupported("insufficient trade inputs")
    if not (outputs or gear or unlocks):
        rows = reward.get("inc_consumable", [])
        recipe = data.get("Recipe")
        if (actions == {"KRYPT_FORGE"} and set(data) == {"Recipe"}
                and isinstance(recipe, dict) and set(recipe) == {"items"}
                and 0 < len(rows) == len(costs) <= len(CURRENCIES)
                and set(costs) <= set(CURRENCIES)
                and all(not v for k, v in reward.items() if k not in ("user_data", "inc_consumable"))):
            fees = recipe["items"]
            if len(fees) == len(rows) and all(
                    isinstance(fee, dict) and fee.get("source") == "KRYPT"
                    and fee.get("source_detail") == "KRYPT_FORGE" and fee.get("itemType") == "Currency"
                    and fee.get("slug") == item_slug(row) and type(fee.get("amount")) is int
                    and fee["amount"] == row["inc_amount"] for fee, row in zip(fees, rows)):
                return
        raise Unsupported("missing trade result")
    if "KRYPT_FORGE" in actions:
        # TODO сверить состав, цену и результат с таблицей рецептов PS4.
        if not costs.keys() & set(CURRENCIES) or not costs.keys() - set(CURRENCIES) - {PREMIUM}:
            raise Unsupported("missing forge inputs")
        return
    if set(costs) != {CURRENCIES[0]}:
        raise Unsupported("invalid shrine offering")
    owned = {resolve_item(db, slug) for slug, in db.execute(
        "SELECT slug FROM match_gear UNION SELECT slug FROM krypt_purchases UNION SELECT slug FROM krypt_gear")}
    if owned.intersection(gear) or len(set(gear)) != len(gear):
        raise Unsupported("duplicate shrine gear")
    if len(unlocks) != len(reward.get("game_unlockables", [])):
        raise Unsupported("duplicate shrine unlock")
    for table in ("match_unlocks", "krypt_unlocks", "krypt_recipes"):
        if has_table(db, table) and any(db.execute(
                f"SELECT 1 FROM {table} WHERE page=? AND bit=?", pair).fetchone() for pair in unlocks):
            raise Unsupported("owned shrine unlock")
