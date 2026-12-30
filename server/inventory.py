"""Inventory serialization and read-only projections of the wallet."""
from hashlib import blake2s

from .ag import ag_array, ag_map, encode_ag
from .starter_definitions import FIRST_DEFINITION, KRYPT_DEFINITIONS
from pathlib import Path as _Path
# GUID серии магазина → ItemDefinitionHandle уровня 1 из дампа PS4.
STORE_DEFINITIONS = {
    "E0682AD246D89985244757ABCCD5029F": "3EB3BA9D4CDF7082A30331A784868D21",  # BAR_Skin1_Palette3
    "60364A8D41F8041AAF63B1B4D949C591": "6A6510CB42B556830B596487485E1711",  # CAS_Skin1_Palette3
    "F653A8B946BF9E8E1787A0B9815357F6": "BD5EB461468ADB8F14786AAE9EDE778A",  # FRO_Skin1_Palette3
    "F3834598437B276B6E11CB9E887D7440": "A82B2F2C43AD64E8563E8382CC1EB3DB",  # JAD_Skin1_Palette3
    "00CEBE154D688A9025F8229528F39410": "B52E1CB742012FF3D380FB9CB227E276",  # JAX_Skin1_Palette3
    "4C7EB64D468D280438470688C73A8F96": "5C534194452CC4E2D4DA788EF763AED7",  # KAB_Skin1_Palette3
    "07E921FD47F519D12B83AA81387E1808": "EB8810524F259761200666B8606BD947",  # KAN_Skin1_Palette3
    "97C1FF4245611127C20ED3A7DB0EA6C3": "6A494EA84E5D9FA0030A0AA7DFCB70B7",  # KIT_Skin1_Palette3
    "C2945ABB48231963910882A035958BF5": "B81BC8524D4D52CDB915139CA8F97911",  # SCO_Skin1_Palette3
    "CC40B5FF44F4B0BC2FB1BCA8074664F7": "0580FBA14885FB89328CABBA7586F36E",  # SUB_Skin1_Palette3
}
R2_BLADES = "A221B0184D059BB4E4A37787BCEF0122"  # BAR_GearA4
ALL_SEQUENCES = {**STORE_DEFINITIONS, R2_BLADES: "6560FCAA493B7B8B3AD353AD3D3EAB4D"}
SEQUENCE_NAMES = {}
_seq_file = _Path(__file__).resolve().parent.parent / "logs" / "sequences" / "sequences.txt"
if _seq_file.exists():
    for _line in _seq_file.read_text(encoding="utf-8", errors="ignore").splitlines():
        _parts = _line.split("\t")
        if len(_parts) >= 2 and len(_parts[0]) == 32 and len(_parts[1]) == 32:
            ALL_SEQUENCES[_parts[0]] = _parts[1]
            if len(_parts) >= 3:
                SEQUENCE_NAMES[_parts[0]] = _parts[2]


CURRENCIES = ("Exp_Koins", "Exp_SoulFragments", "Exp_BrutalityHearts")
MAX_COUNT = 2**31 - 1


def encode_count(value):
    if not 0 <= value <= MAX_COUNT:
        raise ValueError("count overflow")
    if value <= 255:
        return b"\x11" + value.to_bytes(1, "big")
    if value <= 65535:
        return b"\x13" + value.to_bytes(2, "big")
    return b"\x15" + value.to_bytes(4, "big")


def with_item_data(item):
    """PS4 1.30, 0x1EDDCD0. Обработчик читает data из самой записи items."""
    if "data" in item or item.get("server_data", {}).get("type_class") != "unlockable":
        return item
    slug = item["item_slug"]
    handle = FIRST_DEFINITION.get(slug) or KRYPT_DEFINITIONS.get(slug) or ALL_SEQUENCES.get(slug)
    if handle is None:
        return item
    # В конструкторе PS4 InventoryVersion=6, ItemVersion=0, Flags=SocketOverrides=17.
    # Парсер обнуляет ItemLevel. Для стартового предмета оставляем уровень 1.
    # У копий одного item_slug разные id. Корневой id сохраняем для привязок.
    instance_id = blake2s(item["id"].encode("utf-8"), digest_size=16,
                          person=b"MK11gear").hexdigest().upper()
    return {**item, "data": {
        "InventoryVersion": 6, "ItemVersion": 0,
        "ItemDefinitionHandle": handle, "ItemLevel": 1,
        "RandomSeed": 0, "Power": 0, "InstanceID": instance_id,
        "Transmogrify": "", "LicenseId": item.get("user_data", {}).get("LicenseId", ""),
        "Items": [], "ReferencerCount": 0, "Flags": 17, "SocketOverrides": 17,
    }}


class _BitOr:
    def __init__(self):
        self.mask = 0

    def step(self, bit):
        self.mask |= bit

    def finalize(self):
        return self.mask


def unlock_snapshot(db):
    # Журналы остаются пооперационными. SQLite группирует все источники
    # в одну строку на страницу, включая повторные выдачи одного бита.
    sources = [f"SELECT page, bit FROM {table}"
               for table in ("match_unlocks", "krypt_unlocks", "krypt_recipes")
               if has_table(db, table)]
    if not sources:
        return []
    db.create_aggregate("krypt_bit_or", 1, _BitOr)
    query = ("SELECT page, krypt_bit_or(bit) FROM (" + " UNION ALL ".join(sources)
             + ") GROUP BY page ORDER BY page")
    return [dict(page_num=page, unlock_bit=mask) for page, mask in db.execute(query)]


def inventory(balances, equipment=(), starters=()):
    return ag_map({"items": inventory_items(balances, equipment, starters)})


def inventory_items(balances, equipment=(), starters=()):
    # Локальный стабильный id. Тип и поля сверены со статикой, значения проверяем на PS4.
    items = []
    for slug in (*CURRENCIES, *sorted(balances.keys() - set(CURRENCIES))):
        if slug not in balances:
            continue
        items.append(ag_map({
            "id": encode_ag("local_" + slug),
            "item_slug": encode_ag(slug),
            "count": encode_count(balances[slug]),
            "server_data": encode_ag({"name": slug, "type_class": "consumable"}),
            "user_data": encode_ag({}),
        }))
    items.extend(encode_ag(with_item_data(item)) for item in equipment_items(equipment))
    items.extend(encode_ag(with_item_data(item)) for item in starters)
    return ag_array(items)


def equipment_items(entries):
    for entry in entries:
        if isinstance(entry, tuple):
            slug, item_id = entry
        else:
            slug, item_id = entry, gear_id(entry, "local_" + entry)
        yield {
            "id": item_id, "item_slug": slug, "count": 1,
            "server_data": {"name": slug, "type_class": "unlockable"},
            "user_data": {"LicenseId": ""},
        }


def has_table(db, name):
    return db.execute("SELECT 1 FROM sqlite_master WHERE type='table' AND name=?", (name,)).fetchone()


def totals(db):
    # Каждая таблица — отдельный журнал. Сначала складываем все изменения
    # по slug, включая списания из Крипты и награды за матчи.
    sources = ["SELECT slug, amount FROM increments",
               "SELECT slug, amount FROM krypt_credits"]
    for table in ("krypt_materials", "krypt_deltas"):
        if has_table(db, table):
            sources.append(f"SELECT slug, amount FROM {table}")
    query = "SELECT slug, SUM(amount) FROM (" + " UNION ALL ".join(sources) + ") GROUP BY slug"
    balances = dict(db.execute(query))
    if has_table(db, "krypt_purchases"):
        spent, hearts = db.execute("SELECT SUM(cost), SUM(hearts) FROM krypt_purchases").fetchone()
        if spent:
            balances[CURRENCIES[0]] = balances.get(CURRENCIES[0], 0) - spent
            balances[CURRENCIES[2]] = balances.get(CURRENCIES[2], 0) + hearts
    if has_table(db, "krypt_recipes"):
        cost = db.execute("SELECT COALESCE(SUM(cost),0) FROM krypt_recipes").fetchone()[0]
        balances[CURRENCIES[0]] = balances.get(CURRENCIES[0], 0) - cost
    return balances


def gear_id(slug, key):
    # PS4 обрезает длинные ссылки в пресетах. Для разных экземпляров
    # одной награды сохраняем различие по транзакции и позиции.
    if slug in KRYPT_DEFINITIONS or slug in ALL_SEQUENCES:
        return blake2s(key.encode(), digest_size=12, person=b"MK11loot").hexdigest().upper()
    return key


def gear_entry(tx, position, slug):
    return slug, gear_id(slug, f"gear_{tx}_{position}")


def store_gear(db):
    # PS4 expects a sequence slug. The first level belongs in data.ItemDefinitionHandle.
    if not has_table(db, "store_sales"):
        return []
    return [gear_entry("store:" + tx, 0, slug) for tx, slug in db.execute(
        "SELECT tx, slug FROM store_sales ORDER BY rowid")]


def equipment(db):
    items = [row[0] for row in db.execute("SELECT slug FROM krypt_purchases ORDER BY rowid")]
    if has_table(db, "krypt_gear"):
        # Store sales also have a ledger entry in krypt_gear. Project each once.
        query = "SELECT tx, position, slug FROM krypt_gear"
        if has_table(db, "store_sales"):
            query += """ WHERE position != 0 OR tx NOT IN (
                SELECT 'store:' || tx FROM store_sales WHERE tx IS NOT NULL)"""
        items.extend(gear_entry(*row) for row in db.execute(query + " ORDER BY rowid"))
    items.extend(store_gear(db))
    return items
