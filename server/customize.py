"""Character defaults and profile-specific Customize state."""
from hashlib import blake2s
import re
from pathlib import Path

from .ag import Reader, Unsupported, encode_ag
from .inventory import ALL_SEQUENCES, CURRENCIES, equipment, gear_id, has_table
from .starter_definitions import FIRST_DEFINITION, KRYPT_DEFINITIONS, STARTER_SLOTS


DEFAULT_CHARACTER_ITEMS = {
    char: [slug for choices in slots.values() for slug in choices]
    for char, slots in STARTER_SLOTS.items()
}

STARTER_SLOT_BY_SLUG = {
    slug: (char, name)
    for char, slots in STARTER_SLOTS.items()
    for name, choices in slots.items()
    for slug in choices
}

# Владелец и слот награды Крипты. None — награда не привязана к слоту пресета.
KRYPT_SLOT_OWNERS = {
    "00D4479A46829AFCF9983F9476E44B49": ("CAS", "Skin"),
    "2500D7CF4805556244663B9ED405CA32": ("KIT", "Skin"),
    "3E617C06465425649D9110A66457082D": ("FRO", "Ability"),
    "48990B674A75DF021D79BEB3F7B01B7E": ("FRO", "Ability"),
    "571313414B9F5978FFF570A13D81371B": ("SKA", "Skin"),
    "61782B4F474FDE3CAC06AB975742C1A1": ("BAR", "GearA"),
    "68DFDBA244EC1739D7EF41A76D695498": ("JAD", "GearB"),
    "6DAAC9444164CBF34A8DECB2C4F5DAE5": ("CAS", "GearC"),
    "6DC8777B4061802A76DFF49B1C2C0854": ("CAS", None),
    "775750D04CC9B1D9B62E60A2CC8D2BD8": ("KUN", "Ability"),
    "8C35F5BF448B203713EF65B064B671B4": ("CAS", None),
    "93AE70714496CDBBA297788EE754FE02": ("CET", "Ability"),
    "9AA5D4FB401668A8AF63D2899898CD6E": ("KAB", "GearA"),
    "A668846840D22335E888AA9469FB6027": ("SON", "Ability"),
    "AAADDE684812D34717C1C6B9884F6193": ("ERR", "GearC"),
    "AE7B5A6E46A3AD9006ECA3980E9F3A1E": ("JAC", "Ability"),
    "C50F3CA34A595E4AFD646FAD5AEE53DB": ("FRO", "Skin"),
    "D3E8BCC74661CDA882E9FC89F3EF0CBD": ("DVO", "GearB"),
    "D4481D0F45195585BAED46A1F3253A49": ("SHA", "Ability"),
    "E52A7C324F5DC6FE512D14B1B1409AE1": ("JAD", "GearA"),
    "F16628C84231D83427B7F6B84812BFE1": ("KOL", "Skin"),
    "FC1EDFB6462B0A72027422988094AF7C": ("NOO", "GearB"),
}
assert set(KRYPT_SLOT_OWNERS) == set(KRYPT_DEFINITIONS)


def _equipment_owners(path, sequences):
    """Связь sequence → первое определение → слот из дампов PS4."""
    if not path.is_file():
        return {}
    owners = {}
    with path.open(encoding="utf-8") as rows:
        for row in rows:
            fields = row.rstrip("\r\n").split("\t")
            if len(fields) != 4:
                continue
            handle, _, char, slot = fields
            if not re.fullmatch(r"[A-Z0-9]{3}", char):
                continue
            prefix = f"Slot_{char}_"
            if slot.startswith(prefix) and slot[len(prefix):] in ("GearA", "GearB", "GearC", "Skin"):
                owners[handle] = (char, slot[len(prefix):])
    return {slug: owners[handle] for slug, handle in sequences.items() if handle in owners}


PS4_EQUIPMENT_OWNERS = _equipment_owners(
    Path(__file__).resolve().parent.parent / "logs" / "ps4_items.txt", ALL_SEQUENCES)

DELETE_LOADOUT = "/ssc/invoke/inventory_delete_loadout"
CREATE_LOADOUT = "/ssc/invoke/inventory_create_loadout"
UPDATE_INITIAL = "/ssc/invoke/inventory_update_initial_inventory"
UPDATE_LOADOUTS = "/ssc/invoke/inventory_update_loadouts"


def sub_slots(char="SUB"):
    names = ["GearA", "GearB", "GearC", "Icon", "Skin"]
    for kind, count in (("Ability", 3), ("Intro", 5), ("Victory", 5)):
        names.extend(f"{kind}_{i}" for i in range(1, count + 1))
    return {f"Slot_{char}_" + name: "" for name in names}


def character_key(obj):
    key = obj.get("character_key") if isinstance(obj, dict) else None
    if not (isinstance(key, str) and len(key) == 3 and key.isascii()
            and key.isalpha() and key.isupper()):
        raise Unsupported("unexpected character")
    return key


def initial_items(obj):
    char = character_key(obj)
    # В захватах PS4 пока только character_key. Формат items проверен на тестовых данных.
    if obj.keys() - {"character_key", "items"} or not isinstance(obj.get("items", []), list):
        raise Unsupported("initial inventory schema")
    items = []
    for entry in obj.get("items", []):
        if isinstance(entry, str):
            entry = {"item_slug": entry}
        if not isinstance(entry, dict):
            raise Unsupported("starter item")
        slug = entry.get("item_slug")
        if not isinstance(slug, str) or not slug or slug in CURRENCIES:
            raise Unsupported("starter slug")
        # PS4 возвращала только 31 символ длинных local_<GUID> в loadout_items.
        # Генерируем самостоятельный 24-символьный ключ, присланный id сохраняем.
        item_id = (blake2s(slug.encode(), digest_size=12, person=b"MK11slot").hexdigest().upper()
                   if slug in FIRST_DEFINITION else "local_" + slug)
        item = {"id": item_id, "count": 1,
                "server_data": {"name": slug, "type_class": "unlockable"},
                "user_data": {"LicenseId": ""}, **entry}
        if (not isinstance(item["id"], str) or not item["id"]
                or type(item["count"]) is not int or item["count"] != 1
                or not isinstance(item["server_data"], dict)
                or not isinstance(item["user_data"], dict)):
            raise Unsupported("starter fields")
        items.append(item)
    return char, items


def starters(db, char=None):
    items = {}
    if db is not None and has_table(db, "custom_starters"):
        sql = "SELECT item_id, item FROM custom_starters"
        rows = (db.execute(sql + " ORDER BY rowid") if char is None else
                db.execute(sql + " WHERE char=? ORDER BY rowid", (char,)))
        items = {key: Reader(raw).unpack() for key, raw in rows}
    slugs = {item["item_slug"] for item in items.values()}
    sequences = {}
    if db is not None and has_table(db, "krypt_sequences"):
        # Несколько последовательностей могут начинаться с одного определения.
        sequences = dict(db.execute("""
            SELECT first_slug, MIN(slug) FROM krypt_sequences
            GROUP BY first_slug HAVING COUNT(*) = 1
        """))
    for key, entries in DEFAULT_CHARACTER_ITEMS.items():
        if char is not None and key != char:
            continue
        # Сохранённые экземпляры профиля имеют приоритет над стартовыми.
        defaults = [sequences.get(slug, slug) for slug in entries if slug not in slugs]
        _, configured = initial_items({"character_key": key, "items": defaults})
        for item in configured:
            if item["item_slug"] not in slugs and item["id"] not in items:
                items[item["id"]] = item
                slugs.add(item["item_slug"])
    return list(items.values())


# PS4 учитывает два дополнительных варианта до первого входа в бойца.
# Порядок STARTER_SLOTS совпадает с выбором первого базового пресета.
INITIAL_SLUGS = frozenset(
    slug for slots in STARTER_SLOTS.values()
    for slot in ("GearA", "GearB", "GearC", "Skin")
    for slug in list(slots[slot])[1:]
)


def split_starters(db, char=None):
    """Разделить стартовые предметы между GET и INITIAL без состояния сессии."""
    items = starters(db, char)
    protected = {item_id for item_id, in db.execute("SELECT item_id FROM custom_starters")} \
        if has_table(db, "custom_starters") else set()
    earned = {entry[0] if isinstance(entry, tuple) else entry for entry in equipment(db)}
    preview, initial = [], []
    for item in items:
        slug = item["item_slug"]
        if slug in INITIAL_SLUGS and slug not in earned and item["id"] not in protected:
            initial.append(item)
        else:
            preview.append(item)
    return preview, initial


def save_initial(db, char, items):
    db.execute("""CREATE TABLE IF NOT EXISTS custom_starters (
        char TEXT, item_id TEXT, item BLOB, PRIMARY KEY(char, item_id))""")
    db.executemany("INSERT OR REPLACE INTO custom_starters VALUES (?, ?, ?)",
                   [(char, item["id"], encode_ag(item)) for item in items])


def _infer_slot(slug):
    match = re.search(r"(Gear[ABC]|Ability|Icon|Skin|Intro|Victory)", slug, re.I)
    if not match:
        return None
    token = match.group(1).lower()
    for name in ("GearA", "GearB", "GearC", "Ability", "Icon", "Skin", "Intro", "Victory"):
        if token == name.lower():
            return name
    return None


def _character_inventory(db, char):
    """id -> слот и slug -> id только для предметов этого бойца."""
    slots, slugs = {}, {}
    for item in starters(db, char):
        slug, item_id = item.get("item_slug"), item.get("id")
        if not isinstance(slug, str) or not isinstance(item_id, str) or not item_id:
            continue
        owner = STARTER_SLOT_BY_SLUG.get(slug) or KRYPT_SLOT_OWNERS.get(slug)
        if owner is not None:
            slot = owner[1] if owner[0] == char else None
        else:
            slot = _infer_slot(slug)
        slots.setdefault(item_id, slot)
        slugs.setdefault(slug, item_id)
    if db is not None and has_table(db, "krypt_purchases"):
        for entry in equipment(db):
            if isinstance(entry, tuple):
                slug, item_id = entry
            else:
                slug, item_id = entry, gear_id(entry, "local_" + entry)
            owner = STARTER_SLOT_BY_SLUG.get(slug) or KRYPT_SLOT_OWNERS.get(slug)
            owner = owner or PS4_EQUIPMENT_OWNERS.get(slug)
            if owner is None or owner[0] != char:
                continue
            slots.setdefault(item_id, owner[1])
            slugs.setdefault(slug, item_id)
    return {"slots": slots, "slugs": slugs}


def _slot_matches(expected, name):
    if expected is None or expected == name:
        return True
    return expected == "Ability" and re.fullmatch(r"Ability_[1-9][0-9]*", name) is not None


def canonical_loadout_ref(db, char, slot, value, inventory=None):
    """Канонический id слота либо пустая строка для чужих/неизвестных ссылок."""
    if not isinstance(value, str) or not value or slot not in sub_slots(char):
        return ""
    name = slot[len(f"Slot_{char}_"):]
    inv = inventory if inventory is not None else _character_inventory(db, char)
    if value.startswith("local_"):
        suffix = value[6:].upper()
        if not suffix:
            return ""
        matches = []
        for slug, item_id in inv["slugs"].items():
            if not slug.upper().startswith(suffix):
                continue
            if not _slot_matches(inv["slots"].get(item_id), name):
                continue
            matches.append(item_id)
        return matches[0] if len(matches) == 1 else ""
    if value not in inv["slots"]:
        return ""
    if not _slot_matches(inv["slots"][value], name):
        return ""
    return value


def _canonical_items(db, char, items, inventory=None):
    valid = sub_slots(char)
    inv = inventory if inventory is not None else _character_inventory(db, char)
    normalized, invalid = {}, False
    for slot, value in items.items():
        if slot not in valid:
            invalid = True
            continue
        if not isinstance(value, str):
            value, invalid = "", True
        canonical = canonical_loadout_ref(db, char, slot, value, inv)
        if value and not canonical:
            invalid = True
        normalized[slot] = canonical
    return normalized, invalid


def loadouts(db, char=None):
    if db is None or not has_table(db, "custom_loadouts"):
        return []
    sql = "SELECT value FROM custom_loadouts"
    rows = (db.execute(sql + " ORDER BY rowid") if char is None else
            db.execute(sql + " WHERE char=? ORDER BY rowid", (char,)))
    inventories = {}
    result = []
    for raw, in rows:
        row = Reader(raw).unpack()
        owner = row["char_key"]
        inv = inventories.get(owner)
        if inv is None:
            inv = inventories[owner] = _character_inventory(db, owner)
        slots, _ = _canonical_items(db, owner, row["items"], inv)
        row["items"] = slots
        # Прежний шаблон с пустыми слотами блокирует создание вариаций клиентом.
        if (row["loadout_key"] in (f"{owner}_DefaultLoadout1", f"{owner}_DefaultLoadout2")
                and not any(slots.values())):
            continue
        result.append(row)
    return result


def normalize_loadouts(db):
    """Нормализовать сохранённые ссылки в custom_loadouts. Возвращает число строк."""
    if db is None or not has_table(db, "custom_loadouts"):
        return 0
    inventories, changed = {}, 0
    rows = db.execute("SELECT rowid, char, value FROM custom_loadouts ORDER BY rowid").fetchall()
    for rowid, owner, raw in rows:
        value = Reader(raw).unpack()
        inv = inventories.get(owner)
        if inv is None:
            inv = inventories[owner] = _character_inventory(db, owner)
        items = value.get("items") if isinstance(value.get("items"), dict) else {}
        slots, _ = _canonical_items(db, owner, items, inv)
        if slots != value.get("items"):
            value["items"] = slots
            db.execute("UPDATE custom_loadouts SET value=? WHERE rowid=?",
                       (encode_ag(value), rowid))
            changed += 1
    return changed


def starter_slots(char, ids, index):
    slots = sub_slots(char)
    for name, choices in STARTER_SLOTS.get(char, {}).items():
        if name == "Ability":
            continue
        available = [ids[slug] for slug in choices if slug in ids]
        if available:
            slots[f"Slot_{char}_{name}"] = available[(index - 1) % len(available)]
    return slots


def character_loadouts(char, db):
    # INITIAL группирует пресеты по бойцу. GET выдаёт сохранённые записи.
    saved = {row["loadout_key"]: row for row in loadouts(db, char)}
    ids = {item["item_slug"]: item["id"] for item in starters(db, char)}
    variants = []
    for index, flags in ((1, 2), (2, 4)):
        key = f"{char}_DefaultLoadout{index}"
        row = saved.pop(key, {})
        slots = starter_slots(char, ids, index)
        # Явно очищенные клиентом слоты также имеют приоритет.
        slots.update(row.get("items", {}))
        data = {"LoadoutVersion": 5, "Flags": flags, **row.get("data", {})}
        variants.append({"loadout_key": key, "items": slots, "data": data})
    variants.extend({"loadout_key": key, "items": row["items"], "data": row["data"]}
                    for key, row in saved.items())
    return variants


def defaults_response(char, db, items=None):
    return encode_ag({"items": items or [], "data": {char: {"loadouts": character_loadouts(char, db)}}})


def delete_loadout(db, obj):
    # CUSA11379 1.30, 0x1d02dbd и 0x1d02dd7. Только явная пара полей.
    char = character_key(obj)
    key = obj.get("loadout_key")
    if (set(obj) != {"character_key", "loadout_key"} or not isinstance(key, str)
            or not re.fullmatch(char + r"_CustomLoadout[1-9][0-9]*", key)):
        raise Unsupported("delete loadout fields")
    if not has_table(db, "custom_loadouts"):
        return key, False
    row = db.execute("SELECT value FROM custom_loadouts WHERE char=? AND name=?",
                     (char, key)).fetchone()
    if not row:
        return key, False
    db.execute("""CREATE TABLE IF NOT EXISTS deleted_loadouts (
        char TEXT, name TEXT, value BLOB, deleted_at TEXT DEFAULT CURRENT_TIMESTAMP,
        active INTEGER NOT NULL DEFAULT 1)""")
    db.execute("INSERT INTO deleted_loadouts(char,name,value) VALUES (?,?,?)",
               (char, key, row[0]))
    db.execute("DELETE FROM custom_loadouts WHERE char=? AND name=?", (char, key))
    return key, True


def save_loadouts(db, rows):
    if not isinstance(rows, list) or not rows:
        raise Unsupported("unexpected loadout update")
    db.execute("""CREATE TABLE IF NOT EXISTS custom_loadouts (
        char TEXT, name TEXT, value BLOB, PRIMARY KEY(char, name))""")
    saved = {}
    inventories = {}
    archived = has_table(db, "deleted_loadouts")
    for row in rows:
        if not isinstance(row, dict):
            raise Unsupported("loadout row")
        char = character_key({"character_key": row.get("char_key")})
        key = row.get("loadout_key")
        slots, data = row.get("loadout_items"), row.get("loadout_data")
        if (not isinstance(key, str) or not key or (slots is None and data is None)
                or (data is not None and not isinstance(data, dict))
                or (slots is not None and (not isinstance(slots, dict)
                    or slots.keys() - sub_slots(char).keys()
                    or not all(isinstance(v, str) for v in slots.values())))):
            raise Unsupported("loadout fields")
        old = db.execute("SELECT value FROM custom_loadouts WHERE char=? AND name=?",
                         (char, key)).fetchone()
        if not old and archived and db.execute(
                "SELECT 1 FROM deleted_loadouts WHERE char=? AND name=? AND active=1",
                (char, key)).fetchone():
            # Запоздалый PUT не должен восстановить удалённый вариант.
            continue
        value = Reader(old[0]).unpack() if old else {
            "char_key": char, "loadout_key": key, "items": {}, "data": {}}
        inv = inventories.get(char)
        if inv is None:
            inv = inventories[char] = _character_inventory(db, char)
        current, _ = _canonical_items(db, char, value.get("items", {}), inv)
        incoming, _ = _canonical_items(db, char, slots or {}, inv)
        current.update(incoming)
        value["items"] = current
        value["data"].update(data or {})
        db.execute("""INSERT INTO custom_loadouts VALUES (?, ?, ?)
                      ON CONFLICT(char, name) DO UPDATE SET value=excluded.value""",
                   (char, key, encode_ag(value)))
        # Один PUT PS4 содержит отдельные строки для слотов и метаданных.
        # SetLoadoutSSCEvent (0x1cb193a) и обработчик 0x2b255a4 читают
        # response.<CHAR>.loadouts. Возвращаем итог каждой пары ровно раз.
        saved[char, key] = value
    response = {}
    for (char, key), value in saved.items():
        group = response.setdefault(char, {"loadouts": []})
        group["loadouts"].append({"loadout_key": key, "items": value["items"],
                                  "data": value["data"]})
    label = ", ".join(key for char, key in saved) or "ignored stale update"
    return label, response


def create_loadout(db, obj):
    # Формат CREATE пока предполагается по INITIAL и PUT. Не угадываем бойца.
    if not isinstance(obj, dict):
        raise Unsupported("create loadout object")
    char = character_key({"character_key": obj.get("character_key", obj.get("char_key"))})
    if obj.get("char_key", char) != char or char not in STARTER_SLOTS:
        raise Unsupported("loadout character")
    existing = {row["loadout_key"]: row for row in loadouts(db, char)}
    key = obj.get("loadout_key")
    if not key:
        index = 1
        while f"{char}_CustomLoadout{index}" in existing:
            index += 1
        key = f"{char}_CustomLoadout{index}"
    if (not isinstance(key, str) or key.startswith(f"{char}_DefaultLoadout")
            or (key[3:4] == "_" and key[:3] != char)):
        raise Unsupported("create loadout key")
    # Повтор с тем же ключом не должен сбрасывать изменения из PUT.
    if key in existing:
        return existing[key]
    ids = {item["item_slug"]: item["id"] for item in starters(db, char)}
    slots = starter_slots(char, ids, 1)
    source = obj.get("source_loadout_id", "")
    if not isinstance(source, str):
        raise Unsupported("source loadout")
    if source:
        base = next((row for row in character_loadouts(char, db)
                     if row["loadout_key"] == source), None)
        if base is None:
            raise Unsupported("unknown source loadout")
        slots.update(base["items"])
    supplied = obj.get("loadout_items", obj.get("items"))
    data = obj.get("loadout_data", obj.get("data"))
    if supplied is not None:
        if (not isinstance(supplied, dict)
                or supplied.keys() - sub_slots(char).keys()
                or not all(isinstance(v, str) for v in supplied.values())):
            raise Unsupported("create loadout items")
        slots.update(supplied)
    if data is not None and not isinstance(data, dict):
        raise Unsupported("create loadout data")
    data = {"LoadoutVersion": 5, "Flags": 0, **(data or {})}
    if "name_bytestream" in obj:
        if not isinstance(obj["name_bytestream"], bytes):
            raise Unsupported("loadout name")
        data["NameByteStream"] = obj["name_bytestream"]
    slots, _ = _canonical_items(db, char, slots)
    if has_table(db, "deleted_loadouts"):
        db.execute("UPDATE deleted_loadouts SET active=0 WHERE char=? AND name=? AND active=1",
                   (char, key))
    save_loadouts(db, [{"char_key": char, "loadout_key": key,
                        "loadout_items": slots, "loadout_data": data}])
    return {"char_key": char, "loadout_key": key, "items": slots, "data": data}
