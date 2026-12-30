"""SQLite wallet schema and atomic match completion."""
from contextlib import closing
import sqlite3
import time

from . import krypt, purchases, towers
from .ag import Reader, Unsupported, ag_map, encode_ag
from .inventory import (CURRENCIES, MAX_COUNT, equipment, equipment_items, store_gear,
                        inventory_items, totals, unlock_snapshot, with_item_data)
from .matches import deferred_operations, match_rewards, reward_amounts

class Wallet:
    calendar_probes = set()  # Сохраняем исключение при повторном /access до рестарта сервера.

    def __init__(self, path):
        self.path = path
        with closing(sqlite3.connect(path)) as db:
            db.executescript("""
                BEGIN IMMEDIATE;
                CREATE TABLE IF NOT EXISTS krypt_purchases (
                    tx TEXT PRIMARY KEY, slug TEXT NOT NULL UNIQUE,
                    cost INTEGER NOT NULL CHECK(cost > 0), hearts INTEGER NOT NULL CHECK(hearts >= 0)
                );
                CREATE TABLE IF NOT EXISTS krypt_credits (
                    tx TEXT NOT NULL, slug TEXT NOT NULL, amount INTEGER NOT NULL CHECK(amount > 0),
                    PRIMARY KEY(tx, slug)
                );
                CREATE TABLE IF NOT EXISTS match_unlocks (
                    tx TEXT, page INTEGER, bit INTEGER, PRIMARY KEY(tx,page,bit));
                CREATE TABLE IF NOT EXISTS match_gear (
                    tx TEXT, position INTEGER, slug TEXT, data BLOB, PRIMARY KEY(tx,position));
                CREATE TABLE IF NOT EXISTS store_sales (
                    tx TEXT PRIMARY KEY COLLATE NOCASE, slug TEXT UNIQUE NOT NULL, granted TEXT NOT NULL, raw BLOB NOT NULL);
                CREATE TABLE IF NOT EXISTS portal_updates (tx TEXT PRIMARY KEY, request BLOB NOT NULL);
                CREATE TABLE IF NOT EXISTS portals (name TEXT PRIMARY KEY, record BLOB NOT NULL);
                CREATE TABLE IF NOT EXISTS matches (
                    tx TEXT PRIMARY KEY, raw BLOB NOT NULL,
                    source TEXT NOT NULL, created_at TEXT DEFAULT CURRENT_TIMESTAMP
                );
                CREATE TABLE IF NOT EXISTS increments (
                    tx TEXT NOT NULL REFERENCES matches(tx), slug TEXT NOT NULL,
                    amount INTEGER NOT NULL CHECK(amount >= 0), PRIMARY KEY(tx, slug)
                );
            """)

            schema = db.execute("SELECT sql FROM sqlite_master WHERE name='krypt_purchases'").fetchone()[0]
            if "CHECK(hearts > 0)" in schema:
                db.execute("ALTER TABLE krypt_purchases RENAME TO purchases_old")
                db.execute(schema.replace("CHECK(hearts > 0)", "CHECK(hearts >= 0)"))
                db.execute("INSERT INTO krypt_purchases SELECT * FROM purchases_old ORDER BY rowid")
                db.execute("DROP TABLE purchases_old")
            db.commit()

    def inventory_snapshot(self, include_krypt=True, starters=(), *, pages=None):
        with closing(sqlite3.connect(self.path)) as db:
            db.execute("BEGIN")
            # В GET убираем исчерпанные расходники. Нулевой баланс валюты
            # и обнуление в ответах на операции по-прежнему передаём.
            balances = {slug: n for slug, n in totals(db).items() if n or slug in CURRENCIES or slug == purchases.PREMIUM}
            gear = equipment(db) if include_krypt else store_gear(db)
            if include_krypt and starters:
                # Сохраняем ID стартовых слотов. Не схлопываем разные экземпляры
                # купленного снаряжения между собой.
                starter_slugs = {item["item_slug"] for item in starters}
                earned = [item for item in equipment_items(gear)
                          if item["item_slug"] not in starter_slugs]
                starters = restore_challenges(db, [*earned, *starters])
                gear = ()
            return snapshot(db, balances, gear, starters, pages=pages)

    def catalogue(self):
        with closing(sqlite3.connect(self.path)) as db:
            db.execute("BEGIN")
            return encode_ag(purchases.catalogue(db))

    def purchase(self, raw, *, spendables=None, equipment_offer=None, daily=False):
        request = Reader(raw).unpack()
        tx = purchases.transaction_id(request)
        krypt.Store(self.path)  # Создаёт таблицы apply_batch для отдельного Wallet.
        with closing(sqlite3.connect(self.path)) as db, db:
            db.execute("BEGIN IMMEDIATE")
            db.execute("""CREATE TABLE IF NOT EXISTS store_spendables (
                tx TEXT PRIMARY KEY COLLATE NOCASE, slug TEXT NOT NULL, raw BLOB NOT NULL)""")
            old = db.execute("SELECT raw FROM store_sales WHERE tx=? UNION ALL "
                             "SELECT raw FROM store_spendables WHERE tx=?", (tx, tx)).fetchone()
            event = None
            if not old:
                gear_offers = [equipment_offer] if equipment_offer else []
                if daily:
                    offers = purchases.daily_offers(db, purchases.rotation_day())
                    gear_offers = [s for s, n in offers if n is None]
                    spendables = {s: n for s, n in offers if n is not None}
                _, slug = purchases.purchase_order(request, spendables, equipment_offers=gear_offers)
            if old:
                if old[0] != raw:
                    raise Unsupported("store transaction conflict")
                balances = totals(db)
            elif spendables is not None and slug in spendables:
                # Только проверенные изменения. Метаданные клиента не дают бонус сундука.
                _, balances, _, _ = purchases.apply_batch(
                    db, "store:" + tx, {"inc_consumable": request["inc_consumable"]})
                db.execute("INSERT INTO store_spendables VALUES (?,?,?)", (tx, slug, raw))
                event = (tx, balances)
            else:
                if not daily and slug not in purchases.available(db):
                    raise Unsupported("already owned")
                # Store GUIDs come from the PS4 sequence dump even when the
                # Krypt sequence table is incomplete. Ignore client bonus tags.
                first = purchases.ALL_SEQUENCES[slug]
                _, balances, gear, _ = purchases.apply_batch(db, "store:" + tx, {
                    "inc_consumable": request["inc_consumable"],
                    "add_game_item": [{"item_slug": first}],
                })
                if gear[0][0] != first:
                    raise Unsupported("store definition mismatch")
                db.execute("INSERT INTO store_sales VALUES (?,?,?,?)", (tx, slug, gear[0][0], raw))
                event = (tx, balances)
            body = snapshot(db, balances, store_gear(db), user=request["user_data"])
            return ag_map({"rewards": body}), event

    def balances(self):
        with closing(sqlite3.connect(self.path)) as db:
            db.execute("BEGIN")
            return totals(db)

    def complete(self, raw, source="http"):
        rewards = match_rewards(raw)
        with closing(sqlite3.connect(self.path)) as db, db:
            db.execute("BEGIN IMMEDIATE")
            status, balances, body = apply_rewards(db, rewards, raw, source)
            return status, balances, ag_map({"rewards": body})

    def persistent_events(self, request):
        if not isinstance(request, dict):
            raise ValueError("invalid persistent event request")
        keys = request.get("eventKeys", [])
        if not isinstance(keys, list) or not all(isinstance(k, str) for k in keys):
            raise ValueError("invalid event keys")
        scores = {}
        with closing(sqlite3.connect(self.path)) as db:
            for (raw,) in db.execute("SELECT record FROM portals"):
                scores.update(Reader(raw).unpack().get("bestScores", {}))
        events = [{"id": "offline-" + key, "unique_key": key, "data": score}
                  for key, score in sorted(scores.items()) if not keys or key in keys]
        return encode_ag({"persistentData": events})

    def calendar(self):
        now = int(time.time())
        with closing(sqlite3.connect(self.path)) as db, db:
            db.execute("BEGIN IMMEDIATE")
            rows = db.execute("SELECT name, record FROM portals WHERE name != ? ORDER BY name", (KLASSIC,)).fetchall()

            active = []
            for tname, raw in rows:
                r = Reader(raw).unpack()
                if r["expire_time"] == 0:
                    continue
                if r["expire_time"] <= now and tname in ("Rapid", "Tag"):
                    r = load_portal(db, tname, now, {"name": tname, "endTimestamp": now + 3600})
                    normalize_portal(r, None)
                    save_portal(db, r)
                if r["expire_time"] > now:
                    active.append(public_record(r))
        return encode_ag({"results": active, "versiontime": now,
                          "expire_time": min((r["expire_time"] for r in active), default=now + 60)})

    def portal(self, request, update, multiple=False, definitions=None):
        if not isinstance(request, dict):
            raise ValueError("invalid portal request")
        with closing(sqlite3.connect(self.path)) as db, db:
            db.execute("BEGIN IMMEDIATE")
            now = int(time.time())
            if multiple:
                records = []
                for name, commands in request.items():
                    record = load_portal(db, name, now)
                    update_record(record, {"commands": commands}, {})
                    save_portal(db, record)
                    records.append(public_record(record))
                return encode_ag({"portals": records}), None
            name = request.get("unique_key", request.get("portalName", KLASSIC))
            if not update:
                entries = request.get("portals", [dict(request, name=name)])
                if not isinstance(entries, list):
                    raise ValueError("invalid portals")
                records = []
                for entry in entries:
                    if isinstance(entry, str):
                        entry = {"name": entry}
                    if not isinstance(entry, dict):
                        raise ValueError("invalid portal")
                    name = entry.get("name")
                    stages = definitions.get(name) if definitions else None
                    record = load_portal(db, name, now, entry, permanent=bool(stages and entry["endTimestamp"] == 0))
                    if record is None:
                        continue
                    normalize_portal(record, entry.get("data", request.get("data")))
                    if stages and not record["data"]["stages"]:
                        normalize_portal(record, towers.stage_data(stages))
                    # Тестовый портал не должен попасть в следующий startup calendar.
                    if (self.path, record["unique_key"]) not in self.calendar_probes:
                        save_portal(db, record)
                    records.append(public_record(record))
                return encode_ag({"portals": records}), None
            record = load_portal(db, name, now)
            normalize_portal(record, request.get("data"))
            return self.update_portal(db, record, request)

    def update_portal(self, db, record, request):
        if not any(k in request for k in ("commands", "extraData", "data")):
            raise Unsupported("missing portal update")
        extra = request.get("extraData") or {}
        if not isinstance(extra, dict):
            raise ValueError("invalid extraData")
        if record["unique_key"] != KLASSIC and request.get("eventName") and record["data"]["stages"]:
            positions = [(i, j) for i, stage in enumerate(record["data"]["stages"])
                         for j, event in enumerate((stage or {}).get("events", []))
                         if event and event.get("name") == request["eventName"]
                         and request.get("stage", i) == i and request.get("eventIndex", j) == j]
            if len(positions) == 1:
                stage, index = positions[0]
                request = dict(request, stage=stage, eventIndex=index)
            elif "score" in extra:
                raise ValueError("unknown or ambiguous portal event")
        event = None
        response = {}
        batch = extra.get("unlocks")
        duplicate = False
        if batch:
            raw = encode_ag({"rewards": batch})
            status, balances, response["rewards"] = apply_rewards(db, batch, raw, "portal")
            tx = batch["user_data"]["transaction_id"].upper()
            # match_completed может прийти раньше команды с той же наградой.
            prior = db.execute("SELECT request FROM portal_updates WHERE tx=?", (tx,)).fetchone()
            duplicate = prior is not None
            changes = {k: v for k, v in request.items() if k != "extraData"}
            changes["extraData"] = {k: v for k, v in extra.items() if k != "unlocks"}
            if prior and Reader(prior[0]).unpack() != changes:
                raise Unsupported("conflicting portal update")
            if not prior:
                db.execute("INSERT INTO portal_updates VALUES (?,?)", (tx, encode_ag(changes)))
            if status == "stored":
                event = tx, balances
        if not duplicate:
            update_record(record, request, extra)
        save_portal(db, record)
        response.update({k: encode_ag(v) for k, v in public_record(record).items()})
        return ag_map(response), event


def public_record(record):
    return {k: v for k, v in record.items() if k != "bestScores"}


def save_portal(db, record):
    encoded = encode_ag(record)
    if len(encoded) > 1024 * 1024:
        raise ValueError("portal too large")
    db.execute("INSERT INTO portals VALUES (?,?) ON CONFLICT(name) DO UPDATE "
               "SET record=excluded.record WHERE record != excluded.record",
               (record["unique_key"], encoded))


def load_portal(db, name, now, entry=None, permanent=False):
    if not isinstance(name, str) or not name or len(name) > 256:
        raise ValueError("invalid portal name")
    row = db.execute("SELECT record FROM portals WHERE name=?", (name,)).fetchone()
    record = Reader(row[0]).unpack() if row else {}
    if name == KLASSIC:
        record.setdefault("unique_key", name)
        normalize_portal(record, None)
        return record
    end = record.get("expire_time", 0)
    if permanent and not record:
        return {"unique_key": name, "expire_time": 0, "bestScores": {}}
    if record and end == 0 and (entry is None or permanent):
        return record
    if entry is None:
        if end <= now:
            raise Unsupported("unknown or expired portal")
        return record
    stamp = entry.get("endTimestamp", end)
    if type(stamp) is not int:
        raise ValueError("invalid endTimestamp")
    if stamp >= 10**12:
        stamp //= 1000
    if stamp <= now:
        return None
    if end > now:
        if stamp != end:
            raise Unsupported("conflicting portal expiration")
        return record
    # Новый цикл сбрасывает цели, но сохраняет рекорды игрока.
    return {"unique_key": name, "id": f"offline-{name}-{stamp}", "expire_time": stamp,
            "data": {"name": name, "endTime": stamp}, "bestScores": record.get("bestScores", {})}


# Единственный подтверждённый счётчик опыта в update_data CUSA11379.
ITEM_XP = "F96728394C6F53A7F19FA8AEC6D837B0"


def restore_challenges(db, items):
    """Восстановление из уникальных транзакций. Не изменяем профиль при GET."""
    items = [with_item_data(item) for item in items]
    by_id = {}
    for item in items:
        key = item["id"]
        by_id[key] = item if key not in by_id else None

    # В шести боях значение равно Exp_ItemProgression за один бой.
    # Не переносим пустой InstanceID, нулевой уровень и остальные поля клиента.
    points = {}
    rows = db.execute("""
        SELECT m.raw, i.amount FROM matches m JOIN increments i ON i.tx=m.tx
        WHERE m.source='http' AND i.slug='Exp_ItemProgression' AND i.amount>0
        ORDER BY m.rowid
    """)
    for raw, amount in rows:
        try:
            updates = match_rewards(raw).get("update_data", [])
        except ValueError:
            continue  # Старый пакет не должен блокировать загрузку инвентаря.
        if not isinstance(updates, list):
            continue
        seen = set()
        for row in updates:
            if not isinstance(row, dict):
                continue
            key, data = row.get("hydra_id"), row.get("item_data")
            if not isinstance(key, str) or key in seen or not isinstance(data, dict):
                continue
            item = by_id.get(key)
            target = item.get("data") if item else None
            if not isinstance(target, dict) or not target.get("ItemDefinitionHandle"):
                continue
            if data.get("ItemDefinitionHandle") != target["ItemDefinitionHandle"]:
                continue
            challenge = data.get("ChallengeUserData")
            value = challenge.get(ITEM_XP) if isinstance(challenge, dict) else None
            if type(value) is not int:
                continue
            previous = points.get(key, 0)
            # После выдачи восстановленного прогресса клиент может прислать итог.
            if value in (amount, previous + amount) and previous + amount <= MAX_COUNT:
                points[key] = previous + amount
                seen.add(key)
    for index, item in enumerate(items):
        key = item["id"]
        if key in points:
            data = item["data"]
            challenges = data.get("ChallengeUserData", {})
            if isinstance(challenges, dict) and ITEM_XP not in challenges:
                data = {**data, "ChallengeUserData": {**challenges, ITEM_XP: points[key]}}
                items[index] = {**item, "data": data}
    return items


def snapshot(db, balances, krypt=(), starters=(), user=None, *, pages=None):
    items = list(starters)
    for tx, pos, slug, data in db.execute("SELECT * FROM match_gear ORDER BY rowid"):
        item = {"id": f"match_{tx}_{pos}", "item_slug": slug, "count": 1,
                "server_data": {"name": slug, "type_class": "unlockable"},
                "user_data": {"LicenseId": ""}}
        if data is not None:
            item["data"] = Reader(data).unpack()
        items.append(item)
    result = {"items": inventory_items(balances, krypt, items)}
    unlocks = unlock_snapshot(db) if pages is None else pages
    if unlocks:
        result["game_unlockables"] = encode_ag(unlocks)
    if user is not None:
        result["user_data"] = encode_ag(user)
    return ag_map(result)


def apply_rewards(db, rewards, raw, source):
    tx, amounts, unlocks, gear = reward_amounts(rewards)
    old = db.execute("SELECT raw FROM matches WHERE tx=?", (tx,)).fetchone()
    if old:
        previous = match_rewards(old[0])
        if (reward_amounts(previous) != (tx, amounts, unlocks, gear)
                or deferred_operations(previous) != deferred_operations(rewards)):
            raise Unsupported("conflicting rewards for transaction")
    else:
        db.execute("INSERT INTO matches(tx,raw,source) VALUES (?,?,?)", (tx, raw, source))
        db.executemany("INSERT INTO increments VALUES (?,?,?)",
                       ((tx, slug, amount) for slug, amount in amounts.items()))
        db.executemany("INSERT INTO match_unlocks VALUES (?,?,?)",
                       ((tx, p, b) for p, b in unlocks))
        db.executemany("INSERT INTO match_gear VALUES (?,?,?,?)",
                       ((tx, i, slug, encode_ag(data) if data is not None else None)
                        for i, (slug, data) in enumerate(gear)))
    balances = totals(db)
    return ("duplicate" if old else "stored"), balances, snapshot(db, balances, user=rewards["user_data"])


KLASSIC = "KlassicTowers"


def normalize_portal(record, seed):
    """Дополняем старые записи при чтении, сохраняя прогресс и поля клиента."""
    name = record["unique_key"]
    record.setdefault("id", "offline-" + name)
    # KlassicTowers бессрочна. В отличие от временных башен не задаём endTime.
    record.setdefault("expire_time", None)
    data = record.setdefault("data", {})
    if not isinstance(data, dict) or data.get("name", name) != name:
        raise ValueError("invalid portal record")
    data.setdefault("name", name)
    stages = data.setdefault("stages", [])
    if not isinstance(stages, list):
        raise ValueError("invalid stages")
    if seed is not None:
        if (not isinstance(seed, dict) or seed.get("name", name) != name
                or not isinstance(seed.get("stages", []), list)):
            raise ValueError("invalid portal data")
        # GenerateServerData выполняется в игре. Не подменяем имена событий
        # локализованными названиями башен из меню.
        for key, value in seed.items():
            data.setdefault(key, value)
        if not stages and seed.get("stages"):
            data["stages"] = seed["stages"]
            update_record(record, {}, {})


def apply_command(record, command):
    if not isinstance(command, dict) or "value" not in command:
        raise ValueError("invalid command")
    op, path, value = command.get("updateType"), command.get("path"), command["value"]
    parts = path.split(".") if isinstance(path, str) else []
    if (not 3 <= len(parts) <= 24 or not all(parts) or parts[0] != "data"
            or parts[1] not in ("stages", "challengeData", "objectives")):
        raise Unsupported("invalid stage path")
    node = record
    for i, key in enumerate(parts):
        if isinstance(node, list):
            if not key.isdecimal() or len(key) > 3 or int(key) > 255:
                raise ValueError("invalid stage index")
            key = int(key)
            node.extend([None] * (key + 1 - len(node)))
        elif isinstance(node, dict):
            node.setdefault(key, None)
        else:
            raise ValueError("invalid stage structure")
        if i + 1 < len(parts):
            if node[key] is None:
                node[key] = [] if parts[i+1].isdecimal() else {}
            node = node[key]
    old = node[key]
    if op in ("max", "inc") or key == "score":
        if type(value) is not int or (old is not None and type(old) is not int):
            raise ValueError("invalid numeric update")
        if op == "inc":
            value += old or 0
        if old is not None and (op == "max" or key == "score"):
            value = max(old, value)
        if not -(2**63) <= value < 2**63:
            raise ValueError("portal overflow")
    if op not in ("set", "max", "inc"):
        raise Unsupported("invalid updateType")
    node[key] = value


def update_record(record, request, extra):
    commands = request.get("commands", [])
    if not isinstance(commands, list) or len(commands) > 1024:
        raise ValueError("invalid portal commands")
    for command in commands:
        apply_command(record, command)
    stages = record["data"]["stages"]
    if not isinstance(stages, list):
        raise ValueError("invalid stages")
    if "score" in extra:
        stage, index = request.get("stage"), request.get("eventIndex", 0)
        if type(stage) is not int or type(index) is not int:
            raise ValueError("invalid event")
        prefix = f"data.stages.{stage}.events.{index}."
        for field, value in (("name", request.get("eventName")), ("data.score", extra["score"])):
            if value is not None:
                apply_command(record, {"updateType": "set", "path": prefix + field, "value": value})
    for st, stage in enumerate(stages):
        if stage is None:
            continue
        if not isinstance(stage, dict) or not isinstance(stage.get("events", []), list):
            raise ValueError("invalid stage")
        for idx, event in enumerate(stage.get("events", [])):
            if event is None:
                continue
            if not isinstance(event, dict) or not isinstance(event.get("data", {}), dict):
                raise ValueError("invalid event")
            data = event.get("data", {})
            name, score = event.get("name"), data.get("score")
            if not isinstance(name, str) or type(score) is not int:
                continue
            key = f"P{record['unique_key']}_{st}_{name}"
            best = record.setdefault("bestScores", {})
            current = st == request.get("stage") and idx == request.get("eventIndex", 0)
            improved = key not in best or score > best[key]["score"]
            if improved:
                rank = data.get("completionRank", 0)
                if current:
                    rank = extra.get("completionRank", rank)
                best[key] = {"score": score, "completionRank": rank}
            data.update(best[key])
            if current or (improved and "stage" not in request):
                record["persistentData"] = {"id": "offline-" + key, "unique_key": key,
                                            "data": best[key]}
