"""One SQLite transaction per Krypt batch."""
import sqlite3
from contextlib import closing

from . import inventory, krypt_rules
from .ag import Reader, Unsupported, ag_map, encode_ag

MAX_BODY = 1024 * 1024
ISLAND = "bgnd_krypt_shangtsungisland"
MISC = "MK11KryptMiscSaveData"
OPS = {"add_game_item", "create_instance", "game_unlockables", "inc_consumable",
       "lock_item", "unlock_item", "update_data"}


def batch(raw, allow_rewards=False):
    reader = Reader(raw)
    obj = reader.unpack()
    if not isinstance(obj, dict) or set(obj) != {"bgnd_name", "interactable_updates", "inventory_update"}:
        raise Unsupported("batch schema")
    if obj["bgnd_name"] != ISLAND:
        raise Unsupported("background")
    inv = obj["inventory_update"]
    if not isinstance(inv, dict) or "user_data" not in inv:
        raise Unsupported("inventory operations")
    operations = [rows for key, rows in inv.items() if key != "user_data"]
    if not all(isinstance(rows, list) for rows in operations):
        raise Unsupported("inventory operations")
    reward = any(operations)
    if reward and not allow_rewards:
        raise Unsupported("inventory operations")
    user = inv["user_data"]
    if not isinstance(user, dict) or "transaction_id" not in user:
        raise Unsupported("inventory user data")
    tx = user["transaction_id"]
    if not isinstance(tx, str) or not tx:
        raise ValueError("transaction_id")
    if not isinstance(obj["interactable_updates"], dict):
        raise Unsupported("interactable_updates")
    for name, record in obj["interactable_updates"].items():
        if not name or not isinstance(record, dict) or not isinstance(record.get("dataStream"), dict):
            raise Unsupported("interactable")
    return tx, reader.records, inv if reward else None


def progress(records):
    islands = {}
    if records:
        islands[ISLAND] = ag_map({"krypt_data": ag_map(records)})
    return ag_map({"data": ag_map({"fed_amount": b"\x11\0", "background_interacts": ag_map(islands)})})


class Store:
    def __init__(self, path):
        self.path = path
        with closing(sqlite3.connect(path)) as db:
            db.executescript("""
                CREATE TABLE IF NOT EXISTS batches (tx TEXT PRIMARY KEY, raw BLOB NOT NULL);
                CREATE TABLE IF NOT EXISTS records (name TEXT PRIMARY KEY, raw BLOB NOT NULL);
                CREATE TABLE IF NOT EXISTS krypt_deltas (
                    tx TEXT, slug TEXT, amount INTEGER NOT NULL, PRIMARY KEY(tx,slug));
                CREATE TABLE IF NOT EXISTS krypt_unlocks (
                    tx TEXT, page INTEGER, bit INTEGER, PRIMARY KEY(tx,page,bit));
                CREATE TABLE IF NOT EXISTS krypt_gear (
                    tx TEXT, position INTEGER, slug TEXT NOT NULL, PRIMARY KEY(tx,position));
                CREATE TABLE IF NOT EXISTS krypt_sequences (
                    slug TEXT PRIMARY KEY, first_slug TEXT NOT NULL);
                CREATE INDEX IF NOT EXISTS batches_tx_nocase ON batches(tx COLLATE NOCASE);
            """)

    def save(self, raw):
        return self.save_with_rewards(raw, None)[0]

    def save_with_rewards(self, raw, credit, *, corrected=None, page_state=None):
        tx, records, reward = batch(raw, credit is not None)
        with closing(sqlite3.connect(self.path)) as db, db:
            db.execute("BEGIN IMMEDIATE")
            old = db.execute("SELECT raw FROM batches WHERE tx=? COLLATE NOCASE", (tx,)).fetchone()
            if old:
                if old[0] != raw:
                    raise Unsupported("transaction conflict")
                return "duplicate", None
            if page_state is not None and credit is not None:
                before = {r["page_num"]: r["unlock_bit"] for r in inventory.unlock_snapshot(db)}
            if credit is not None:
                prepared = krypt_rules.prepare(db, tx, records, reward)
                if prepared is not reward and corrected is not None:
                    corrected.append(encode_ag(prepared["user_data"]))
                reward = prepared
            db.execute("INSERT INTO batches VALUES (?,?)", (tx, raw))
            db.executemany("INSERT OR REPLACE INTO records VALUES (?,?)", records.items())
            event = credit(db, tx, reward) if reward is not None else None
            if event is not None and page_state is not None:
                pages = inventory.unlock_snapshot(db)
                after = {r["page_num"]: r["unlock_bit"] for r in pages}
                touched = {r["page_num"] for r in reward.get("game_unlockables", [])}
                touched.update(p for p in before.keys() | after.keys() if before.get(p) != after.get(p))
                changed = [dict(page_num=p, unlock_bit=after.get(p, 0)) for p in sorted(touched)]
                pages.extend(r for r in changed if r["page_num"] not in after)
                page_state.update(pages=pages, changed=changed)
        return "stored", event

    def load(self):
        with closing(sqlite3.connect(self.path)) as db:
            return progress(dict(db.execute("SELECT name, raw FROM records ORDER BY name")))
