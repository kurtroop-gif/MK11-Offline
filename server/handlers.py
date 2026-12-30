"""HTTP handlers composed by feature level in cli.py."""
import datetime
import os
import re
import sqlite3
import time
from urllib.parse import parse_qsl
from contextlib import closing, nullcontext

from . import krypt as krypt_batch, transport as base, inventory, purchases, matches
from . import customize
from .ag import AGDate
from .customize import CREATE_LOADOUT, DELETE_LOADOUT, UPDATE_INITIAL, UPDATE_LOADOUTS, sub_slots
from .kore import kore_response, inventory_transaction
from .stats import STATS, save_stats

ITEMS = "/ssc/invoke/inventory_fetch_items"
LOADOUTS = "/ssc/invoke/inventory_fetch_loadouts"
KRYPT = "/ssc/invoke/progression_get_krypt_data"
BATCH = "/ssc/invoke/krypt_batch_update"
AG = "application/x-ag-binary"

# Начальное состояние пустого профиля.
# 0x60 — объект с числом полей, 0x11 00 — uint8 со значением 0.
KRYPT_START = (
    b"\x60\x01" + base.encode_ag("data") + b"\x60\x02"
    + base.encode_ag("fed_amount") + b"\x11\x00"
    + base.encode_ag("background_interacts") + base.encode_ag({})
)


class InventoryHandler(base.HydraHandler):
    use_kore = False
    routes = {ITEMS: base.encode_ag({"items": []})}

    def do_GET(self):
        path = self.path.partition("?")[0]
        if path not in self.routes or AG not in self.headers.get("Accept", "").lower():
            return super().do_GET()
        if self.headers.get("Content-Length", "0") != "0" or "Transfer-Encoding" in self.headers:
            self.send_error(400)
            return

        try:
            body = self.payload(path)
        except (sqlite3.Error, ValueError) as exc:
            base.log(f"GET {path} -> 500 {exc}\n")
            self.send_error(500)
            return
        self.reply_ag(path, body)

    def payload(self, path):
        return self.routes[path]

    def reply_ag(self, path, body, detail="", transaction=None):
        kore = self.headers.get("X-NRS-Kore-Response", "").strip().lower() == "true"
        if self.use_kore and kore:
            body = kore_response(body, transaction)
        base.log(f"=== {datetime.datetime.now().isoformat()} ===\n"
                 f"{self.command} {path} -> 200 {AG} ({len(body)}b)\n"
                 f"X-HYDRA-COMPRESS-RESPONSE: {self.headers.get('X-HYDRA-COMPRESS-RESPONSE')}\n"
                 f"KORE_REQUESTED: {kore} KORE_SENT: {self.use_kore and kore}\n"
                 f"{detail}")
        self.send_response(200)
        self.send_header("Content-Type", AG)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)


class WithLoadouts(InventoryHandler):
    routes = {**InventoryHandler.routes, LOADOUTS: base.encode_ag({"loadouts": []})}


class WithKrypt(WithLoadouts):
    routes = {**WithLoadouts.routes, KRYPT: KRYPT_START}


class WithKore(WithKrypt):
    use_kore = True


class WithSaves(WithKore):
    post_routes = {BATCH}

    def payload(self, path):
        if path == KRYPT:
            return self.server.store.load()
        return super().payload(path)

    def save_payload(self, path, raw):
        try:
            if getattr(self.server, "krypt_currency", False):
                paid = getattr(self.server, "paid_chests", False)
                user_data = None
                if getattr(self.server, "krypt_rewards_test", False):
                    reader = krypt_batch.Reader(raw)
                    reader.unpack()
                    user_data = reader.inventory_user_data
                corrected = []
                page_state = {}
                result, event = self.server.store.save_with_rewards(
                    raw, purchases.apply_batch, corrected=corrected, page_state=page_state)
                if corrected and user_data is not None:
                    user_data = corrected[0]
                if event:
                    tx, balances, gear, deferred = event
                    detail = f"BATCH: {result} {len(raw)} bytes KRYPT_CURRENCY {balances}\n"
                    for kind, count in deferred.items():
                        detail += f"KRYPT_RAW {kind!r} entries={count} stored in batches.raw\n"
                    compact = gear and getattr(self.server, "chest_event_test", False)
                    pages, changed = page_state["pages"], page_state["changed"]
                    if compact or not paid:
                        fields = {"items": inventory.inventory_items(balances, gear if compact else ())}
                        if pages:
                            fields["game_unlockables"] = base.encode_ag(pages)
                        snapshot = krypt_batch.ag_map(fields)
                        if compact:
                            for slug, _ in gear:
                                detail += f"CHEST_EVENT item={slug} type_class=unlockable\n"
                    else:
                        snapshot = self.payload(ITEMS, pages=pages)
                    for page in changed:
                        detail += (f"KRYPT_PAGE tx={tx} page={page['page_num']} "
                                   f"mask={page['unlock_bit']} compact={bool(compact)}\n")
                    response = base.encode_ag({})
                    if user_data is not None or changed:
                        fields = {}
                        if user_data is not None:
                            fields.update(items=inventory.inventory_items({}, gear), user_data=user_data)
                            detail += f"KRYPT_REWARDS items={len(gear)} user_data={len(user_data)}B\n"
                        if changed:
                            fields["game_unlockables"] = base.encode_ag(changed)
                            detail += f"KRYPT_REWARD_BITS {changed}\n"
                        rewards = krypt_batch.ag_map(fields)
                        response = krypt_batch.ag_map({"rewards": rewards})
                    account = getattr(self.server, "account", "1001")
                    return response, detail, inventory_transaction(tx, balances, snapshot, account)
            else:
                result = self.server.store.save(raw)
        except krypt_batch.Unsupported:
            target = getattr(self.server, "rejected_batch", None)
            if target is not None:
                try:
                    with target.open("xb") as out:
                        out.write(raw)
                    base.log(f"REJECTED_BATCH: {len(raw)} bytes {target.name}\n")
                except FileExistsError:
                    pass
                except OSError as exc:
                    base.log(f"REJECTED_BATCH error: {exc}\n")
            raise
        return base.encode_ag({}), f"BATCH: {result} {len(raw)} bytes\n", None

    def do_POST(self):
        path = self.path.partition("?")[0]
        if path not in self.post_routes:
            return super().do_POST()
        self.handle_ag_write(path)

    def handle_ag_write(self, path):
        if ("Transfer-Encoding" in self.headers or self.headers.get_content_type() != AG
                or (path != DELETE_LOADOUT and
                    self.headers.get("X-NRS-Kore-Response", "").strip().lower() != "true")):
            self.send_error(415)
            return
        try:
            n = int(self.headers.get("Content-Length", "0"))
            if not 0 < n <= krypt_batch.MAX_BODY:
                self.send_error(413)
                return
            raw = self.rfile.read(n)
            if len(raw) != n:
                raise ValueError("short request")
            body, detail, transaction = self.save_payload(path, raw)
        except (ValueError, sqlite3.Error) as exc:
            code = 500 if isinstance(exc, sqlite3.Error) else 400
            if isinstance(exc, krypt_batch.Unsupported):
                code = 422
            base.log(f"=== {datetime.datetime.now().isoformat()} ===\n"
                     f"{self.command} {path} -> {code} {exc}\n")
            self.send_error(code)
            return
        self.reply_ag(path, body, detail, transaction)


# Путь из ELF PS4 1.30, метод GET ещё требует проверки.
STORE = "/ssc/invoke/premium_shop_products"
PURCHASE = "/ssc/invoke/inventory_update"
MATCH = "/ssc/invoke/match_completed"


PORTAL_GET = "/ssc/invoke/portal_get_data"
PORTAL_PERSISTENT = "/ssc/invoke/portal_get_persistent_event_data"
PORTAL_SEASON = "/ssc/invoke/portal_season_get_current"
# URL записи предполагаются по именам методов Switch до захвата PS4.
CALENDAR = "/objects/types/eventcalendardata/search_queries/versiontime/run"
MULTIPLE = "/ssc/invoke/portal_update_multiple"
PORTAL_UPDATES = {MULTIPLE, "/ssc/invoke/portal_quest_completed", "/ssc/invoke/portal_event_completed",
                  "/ssc/invoke/portal_update", "/ssc/invoke/portal_update_event"}


GAME_DATA = "/ssc/invoke/get_MK11game_data"
DIAGNOSTIC_PATHS = {"/ssc/invoke/portal_get_server_data",
                    "/ssc/invoke/trial_participate", GAME_DATA}


def entitlement_update(request):
    if not isinstance(request, dict) or request.get("inc_consumable", []) != []:
        return False
    unlocks = request.get("game_unlockables", [])
    items = request.get("add_game_item", [])
    if not isinstance(unlocks, list) or not isinstance(items, list):
        return False
    return bool(unlocks or items) and all(
        isinstance(row, dict) and isinstance(row.get("item_slug"), str)
        and row["item_slug"] not in purchases.OFFERS for row in items)


def matches_cached_portals(requested, returned=None):
    """PS4 1.30: 39 постоянных порталов и 5 временных, уже проверенных Wallet."""
    if not isinstance(requested, list) or len(requested) != 44 or not all(isinstance(item, dict) for item in requested):
        return False
    if not all(isinstance(item.get("name"), str) for item in requested):
        return False
    specs = {item.get("name"): item.get("endTimestamp") for item in requested}
    if len(specs) != 44 or not all(type(t) is int and 0 <= t < 2**32 for t in specs.values()):
        return False
    permanent = {name for name, end in specs.items() if end == 0}
    if len(permanent) != 39 or not {"KlassicTowers", "SandsOfTime"} <= permanent:
        return False
    if returned is None:
        return True
    # Истёкшие записи Wallet пропускает. Не дополняем их синтетическими сроками.
    live = {row["unique_key"]: row.get("expire_time") for row in returned}
    return "KlassicTowers" in live and all(live.get(n) == t for n, t in specs.items() if t)


def probe_premier_stage(records):
    """Только копия ответа. Порядок из PS4 PremierTag_RanSin_PortalInit."""
    for row in records:
        if (row["unique_key"] == "PremierTag_RanSin" and row["expire_time"].seconds
                and row["data"].get("stages") == []):
            events = [{"name": "PremierTag_RanSin_" + suffix,
                       "type": "MK11PortalBossEvent" if suffix == "3" else "MK11PortalLadderEvent",
                       "requirements": {}, "data": {}}
                      for suffix in ("Sindel", "Rain", "2", "3", "1")]
            row["data"]["stages"] = [{"events": events}]
            return True
    return False


def probe_portal_records(requested, returned):
    """Сопоставление по data.name и data.endTime для пробного ответа PS4."""
    records = {row["unique_key"]: row for row in returned}
    result = []
    for item in requested:
        name = item if isinstance(item, str) else item["name"]
        row = records.get(name)
        if row is None:
            if not isinstance(item, dict) or item.get("endTimestamp") != 0:
                continue
            row = {"id": "offline-" + name, "unique_key": name, "expire_time": None,
                   "data": {"name": name, "stages": []}}
        end = row.get("expire_time") or 0
        result.append({**row, "expire_time": AGDate(end),
                       "data": {**row["data"], "endTime": AGDate(end)}})
    return result


def portal_update(request, multiple):
    """Приводим portal_requests к формату Wallet без повторной выдачи unlocks."""
    if not isinstance(request, dict) or "request" not in request:
        return request
    kind = request["request"]
    if multiple and kind == "UpdateMultiplePortals":
        return request.get("extra")
    args = request.get("args")
    if (multiple or kind not in ("UpdatePortal", "UpdatePortalEvent")
            or not isinstance(args, list) or len(args) != 3):
        raise ValueError("invalid portal request")
    update = {"portalName": args[1] or args[0], "commands": request.get("commands", []),
              "extraData": request.get("extra")}
    if kind == "UpdatePortalEvent":
        update["eventName"] = args[2]
        # RecordRequest не пишет индексы, но иногда они есть в пути команды.
        commands = update["commands"]
        if not isinstance(commands, list):
            raise ValueError("invalid portal commands")
        indices = set()
        for cmd in commands:
            path = cmd.get("path") if isinstance(cmd, dict) else None
            if isinstance(path, str):
                match = re.match(r"data\.stages\.([0-9]{1,3})\.events\.([0-9]{1,3})(?:\.|$)", path)
                if match:
                    indices.add(tuple(map(int, match.groups())))
        if len(indices) == 1:
            stage, index = indices.pop()
            if request.get("stage", stage) == stage:
                update.update(stage=stage, eventIndex=index)
        for key in ("stage", "eventIndex"):
            if key in request:
                update[key] = request[key]
    return update


def r2_mode(wallet):
    profile = os.path.basename(os.path.dirname(wallet.path))
    marker = base.LOG_PATH.parent / f"{profile}.r2-spendables"
    try:
        return marker.read_bytes().strip()
    except FileNotFoundError:
        return None


def r2_offers(wallet, mode):
    if mode is None:
        return None
    if mode == b"skeleton":
        return [("SkeletonKey", purchases.R2_SPENDABLES["SkeletonKey"])] * 10
    offers = list(purchases.R2_SPENDABLES.items())
    gear = purchases.R2_PREVIEW_SKIN if mode == b"bar-preview" else purchases.R2_SALES.get(mode)
    if gear:
        with closing(sqlite3.connect(wallet.path)) as db:
            if gear in purchases.available(db):
                offers[1] = (gear, None)
    return offers


class WithWallet(WithSaves):
    inventory_event = False
    # Для локального профиля нет активного сезона Towers of Time.
    # Формат отсутствующего сезона пока не подтверждён ответом Hydra.
    # PS4 1.30: при отсутствии MK11GameData обработчик завершает разбор
    # без замены валют и словарей. Используем стандартную обёртку KORE.
    routes = {**WithSaves.routes, STORE: None, CALENDAR: None,
              GAME_DATA: base.encode_ag({}),
              "/accounts/me/notifications": base.encode_ag({"notifications": []}),
              "/ssc/invoke/daily_challenge_get": base.encode_ag({"challenges": []}),
              PORTAL_SEASON: base.encode_ag({"season": None})}
    post_routes = {BATCH, MATCH, PURCHASE, PORTAL_GET, PORTAL_PERSISTENT} | PORTAL_UPDATES

    def log_unknown_schema(self, path):
        # Без значений полей, выдачи наград и предположений о схеме ответа.
        self.close_connection = True
        query = self.path.partition("?")[2]
        keys = [key[:64] for key, _ in parse_qsl(query, keep_blank_values=True)[:32]]
        stamp = datetime.datetime.now().isoformat()
        fields = None
        size = None
        ag = self.headers.get_content_type() == AG
        kore = self.headers.get("X-NRS-Kore-Response", "").strip().lower() == "true"
        state = "invalid_length"
        try:
            size = int(self.headers.get("Content-Length", "0"))
            if "Transfer-Encoding" in self.headers:
                state = "transfer_encoding"
            elif size == 0:
                state = "empty"
            elif 0 < size <= krypt_batch.MAX_BODY:
                state = "other_content"
                if ag:
                    state = "invalid_ag"
                    obj = krypt_batch.Reader(self.rfile.read(size)).unpack()
                    state = type(obj).__name__
                    if isinstance(obj, dict):
                        fields = [key[:64] for key in obj if isinstance(key, str)][:32]
            elif size > krypt_batch.MAX_BODY:
                state = "oversize"
        except ValueError:
            pass  # state указывает, на каком этапе прервался разбор.
        base.log(f"=== {stamp} ===\n"
                 f"{self.command} {path} -> 404 query={keys!r} fields={fields!r} "
                 f"body={state} bytes={size} AG={ag} KORE_REQUESTED={kore}\n")
        self.send_error(404)

    def do_GET(self):
        path = self.path.partition("?")[0]
        if path in DIAGNOSTIC_PATHS and path != GAME_DATA:
            return self.log_unknown_schema(path)
        return super().do_GET()

    def do_POST(self):
        path = self.path.partition("?")[0]
        if path in DIAGNOSTIC_PATHS:
            return self.log_unknown_schema(path)
        return super().do_POST()

    def do_PUT(self):
        path = self.path.partition("?")[0]
        if path in DIAGNOSTIC_PATHS:
            return self.log_unknown_schema(path)
        if path in PORTAL_UPDATES:
            return self.handle_ag_write(path)
        return super().do_PUT()

    def payload(self, path, *, pages=None):
        if path == STORE:
            wallet = self.server.wallet
            mode = r2_mode(wallet)
            day = purchases.rotation_day() if mode == b"daily" else None
            if day is not None:
                with closing(sqlite3.connect(wallet.path)) as db:
                    db.execute("BEGIN")
                    offers = purchases.daily_offers(db, day)
            else:
                offers = r2_offers(wallet, mode)
            if offers is not None:
                body = base.encode_ag(purchases.products_for(offers, binary_dates=True, day=day))
                base.log(f"R2_DIAG catalogue dates=AGDate slots=9+1 ids={[n if n is not None else slug for slug, n in offers]} bytes={len(body)}\n")
                return body
            return wallet.catalogue()
        if path == CALENDAR:
            # Одноразовая проверка Hydra только для startup-запроса PS4.
            query = dict(parse_qsl(getattr(self, "path", "").partition("?")[2]))
            if query == {"limit": "25", "timestamp": "0", "uniquekey": "ps4events",
                         "fields": "data", "partial_response": "1"}:
                wallet = self.server.wallet
                profile = wallet.path.parent.name
                wallet.portal_array_probe = False
                wallet.cached_portals_probe = False
                wallet.premier_stage_probe = False
                try:
                    (base.LOG_PATH.parent / f"{profile}.calendar-once").unlink()
                except FileNotFoundError:
                    # PS4 повторила запрос 44 порталов даже при пустом календаре.
                    for probe in ("premier-stage", "portals"):
                        try:
                            (base.LOG_PATH.parent / f"{profile}.{probe}-once").unlink()
                        except FileNotFoundError:
                            continue
                        wallet.cached_portals_probe = True
                        wallet.premier_stage_probe = probe == "premier-stage"
                        base.log(f"PORTAL_DIAG consumed cached=1 calendar=empty probe={probe}")
                        break
                else:
                    now = int(time.time())
                    tower = {"Name": "HourlyAirStrike", "Type": "Hourly",
                             "StartTimestamp": now - 60, "EndTimestamp": now + 3540}
                    wallet = self.server.wallet
                    wallet.calendar_probes.add((wallet.path, tower["Name"]))
                    wallet.portal_array_probe = True
                    result = {"id": "offline-calendar", "object_type_slug": "eventcalendardata",
                              "unique_key": "ps4events", "data": {"timestamp": 0, "DailyPortals": [tower]}}
                    base.log(f"CALENDAR_DIAG consumed wrapper=1 tower={tower!r}")
                    return base.encode_ag({"cursor": "", "start": 0, "count": 1, "total": 1,
                                           "results": [{"score": 0.0, "result": result}]})
            if query.get("uniquekey") == "ps4events":
                # Записи portal_get_data не являются результатами поиска Hydra.
                now = int(time.time())
                return base.encode_ag({"results": [], "versiontime": now, "expire_time": now + 60})
            return self.server.wallet.calendar()
        if path == ITEMS:
            return self.server.wallet.inventory_snapshot(pages=pages)
        return super().payload(path)

    def save_payload(self, path, raw):
        if path in (PORTAL_GET, PORTAL_PERSISTENT) or path in PORTAL_UPDATES:
            request = krypt_batch.Reader(raw).unpack()
            if path == PORTAL_PERSISTENT:
                response, event = self.server.wallet.persistent_events(request), None
            else:
                payload = portal_update(request, path == MULTIPLE) if path in PORTAL_UPDATES else request
                wallet = self.server.wallet
                definitions = getattr(self, "tower_definitions", {})
                seeds = None
                if path == PORTAL_GET and definitions and not getattr(wallet, "cached_portals_probe", False):
                    entries = request.get("portals") if isinstance(request, dict) else None
                    wallet.portal_array_probe = False
                    if matches_cached_portals(entries) and all(
                            (e["name"] == "KlassicTowers" or e["name"] in definitions)
                            and (not e["endTimestamp"] or e["endTimestamp"] > time.time()) for e in entries):
                        seeds = definitions
                if path == "/ssc/invoke/portal_event_completed" and isinstance(payload, dict):
                    commands = payload.get("commands")
                    paths = [c.get("path") for c in commands[:12] if isinstance(c, dict)] if isinstance(commands, list) else []
                    base.log(f"PORTAL_COMPLETE fields={sorted(payload)} name={payload.get('portalName')!r} "
                             f"event={payload.get('eventName')!r} stage={payload.get('stage')!r} "
                             f"index={payload.get('eventIndex')!r} "
                             f"paths={paths!r}")
                response, event = wallet.portal(payload, path in PORTAL_UPDATES, path == MULTIPLE, seeds)

            omitted_klassic = 0
            if (path == PORTAL_GET
                    and os.environ.get("MK11_DIAG_OMIT_KLASSIC_TOWERS") == "1"):
                response_obj = krypt_batch.Reader(response).unpack()
                portals = response_obj.get("portals", [])
                if isinstance(portals, list):
                    kept = [row for row in portals
                            if not isinstance(row, dict)
                            or row.get("unique_key") != "KlassicTowers"]
                    omitted_klassic = len(portals) - len(kept)
                    response_obj["portals"] = kept
                    response = base.encode_ag(response_obj)
            detail = f"PORTAL: {path} fields={sorted(request)} {len(raw)} bytes\n"
            if path in (PORTAL_GET, PORTAL_PERSISTENT):
                # Для сверки структуры запросов PS4 без записи содержимого наград.
                for key, value in request.items():
                    sample = value[0] if isinstance(value, list) and value else value
                    fields = sorted(sample) if isinstance(sample, dict) else []
                    detail += (f"PORTAL_FIELD {key!r} type={type(value).__name__} "
                               f"sample={type(sample).__name__} keys={fields!r} "
                               f"klassic={'KlassicTowers' in repr(value)}\n")
                if path == PORTAL_GET:
                    requested = request.get("portals", [])
                    returned = krypt_batch.Reader(response).unpack().get("portals", [])
                    wallet = self.server.wallet
                    if seeds or getattr(wallet, "cached_portals_probe", False):
                        wallet.portal_array_probe = matches_cached_portals(requested, returned)
                        if not wallet.portal_array_probe:
                            detail += "PORTAL_DIAG cached list mismatch, using normal response\n"
                    if getattr(wallet, "portal_array_probe", False):
                        # PS4 MainDownloadStep читает массив непосредственно из body.response.
                        returned = probe_portal_records(requested, returned)
                        if getattr(wallet, "premier_stage_probe", False):
                            applied = probe_premier_stage(returned)
                            detail += f"PORTAL_DIAG PremierTag_RanSin stage_events={5 if applied else 0}\n"
                        response = base.encode_ag(returned)
                        detail += "PORTAL_DIAG response=array dates=AGDate\n"
                    request_specs = [(row, None) if isinstance(row, str)
                                     else (row.get("name"), row.get("endTimestamp"))
                                     for row in requested if isinstance(row, (str, dict))]
                    response_specs = [(row.get("unique_key"), row.get("expire_time"))
                                      for row in returned if isinstance(row, dict)]
                    detail += (f"PORTAL_DATA request_count={len(requested)} specs={request_specs!r} "
                               f"response_count={len(returned)} specs={response_specs!r}\n")
                    if os.environ.get("MK11_DIAG_OMIT_KLASSIC_TOWERS") == "1":
                        detail += f"PORTAL_DIAG omitted_klassic={omitted_klassic}\n"
                elif path == PORTAL_PERSISTENT:
                    returned = krypt_batch.Reader(response).unpack().get("persistentData", [])
                    if (getattr(self.server.wallet, "portal_array_probe", False)
                            and request.get("eventKeys") == [] and (not returned or getattr(self, "tower_definitions", {}))):
                        # PS4 1.30 читает eventObjects как map. Проверяем только пустой ответ.
                        response = base.encode_ag({"eventObjects": {}})
                        detail += "PORTAL_DIAG eventObjects=empty_map\n"
                    keys = [row.get("unique_key") for row in returned if isinstance(row, dict)]
                    detail += f"PORTAL_PERSISTENT response_count={len(returned)} keys={keys!r}\n"
        elif path == PURCHASE:
            request = krypt_batch.Reader(raw).unpack()
            if entitlement_update(request):
                return base.encode_ag({}), f"INVENTORY: ignored entitlement {len(raw)} bytes\n", None
            mode = r2_mode(self.server.wallet)
            offers = r2_offers(self.server.wallet, mode)
            if offers is not None and isinstance(request, dict):
                changes = request.get("inc_consumable", [])
                pairs = [(r.get("item_slug"), r.get("inc_amount")) for r in changes[:8]
                         if isinstance(r, dict)] if isinstance(changes, list) else []
                ops = {k:len(v) for k,v in request.items() if isinstance(v, list) and v}
                additions = request.get("add_game_item", [])
                gear = [r.get("item_slug") for r in additions[:2]
                        if isinstance(r, dict)] if isinstance(additions, list) else []
                base.log(f"R2_ORDER ops={ops!r} changes={pairs!r} gear={gear!r}"[:512] + "\n")
            response, event = self.server.wallet.purchase(
                raw, spendables={slug: n for slug, n in offers if n is not None}
                if offers is not None else None, equipment_offer=purchases.R2_SALES.get(mode), daily=mode == b"daily")
            detail = "STORE: stored\n" if event else "STORE: duplicate\n"
        elif path == MATCH:
            status, balances, response = self.server.wallet.complete(raw)
            detail = f"MATCH: {status} {len(raw)} bytes {balances}\n"
            rewards = matches.match_rewards(raw)
            for kind, rows in matches.deferred_operations(rewards).items():
                detail += f"MATCH_DEFERRED {kind} entries={len(rows)} stored in matches.raw\n"
            event = (rewards["user_data"]["transaction_id"].upper(), balances) if status == "stored" else None
        else:
            return super().save_payload(path, raw)
        transaction = None
        if self.inventory_event and event:
            tx, balances = event
            transaction = inventory_transaction(tx, balances, self.payload(ITEMS),
                                                getattr(self.server, "account", "1001"))
            detail += "KORE_EVENT: inventory_update_event\n"
        return response, detail, transaction



class WithInventoryEvent(WithWallet):
    inventory_event = True


INITIAL = "/ssc/invoke/inventory_create_initial_inventory"


class WithInitialInventory(WithInventoryEvent):
    post_routes = WithInventoryEvent.post_routes | {INITIAL}

    def profile_db(self):
        path = getattr(getattr(self.server, "wallet", None), "path", None)
        path = path or getattr(self.server, "sub_log", None)
        return closing(sqlite3.connect(path)) if path else nullcontext(None)

    def do_GET(self):
        path = self.path.partition("?")[0]
        if path == INITIAL:
            from urllib.parse import parse_qsl
            params = dict(parse_qsl(self.path.partition("?")[2] if "?" in self.path else ""))
            key = params.get("character_key")
            if key and len(key) == 3 and key.isascii() and key.isalpha() and key.isupper():
                with self.profile_db() as db:
                    body = self.initial_response(key, db)
                return self.reply_ag(path, body)
            return super().do_GET()
        return super().do_GET()

    def save_payload(self, path, raw):
        if path != INITIAL:
            return super().save_payload(path, raw)
        obj = krypt_batch.Reader(raw).unpack()
        key = customize.character_key(obj)
        if set(obj) != {"character_key"}:
            raise krypt_batch.Unsupported("initial inventory schema")
        with self.profile_db() as db:
            body = self.initial_response(key, db)
        return body, f"INITIAL: {key}\n", None

    def initial_response(self, key, db):
        return base.encode_ag({"items": customize.starters(db, key)})


class WithCurrencyOnly(WithInitialInventory):
    def payload(self, path, *, pages=None):
        if path == ITEMS:
            return self.server.wallet.inventory_snapshot(include_krypt=False, pages=pages)
        return super().payload(path)


class WithSubDefaults(WithCurrencyOnly):
    def initial_response(self, key, db):
        if getattr(self.server, "wallet", None) is None:
            return customize.defaults_response(key, db)
        from .wallet import restore_challenges
        _, items = customize.split_starters(db, key)
        return customize.defaults_response(key, db, restore_challenges(db, items))

    def payload(self, path, *, pages=None):
        if path == ITEMS:
            with self.profile_db() as db:
                items, _ = customize.split_starters(db)
            return self.server.wallet.inventory_snapshot(starters=items, pages=pages)
        if path == LOADOUTS:
            with self.profile_db() as db:
                return base.encode_ag({"loadouts": customize.loadouts(db)})
        return super().payload(path)


class WithSubUpdates(WithSubDefaults):
    post_routes = WithSubDefaults.post_routes | {UPDATE_INITIAL, CREATE_LOADOUT}

    def do_PUT(self):
        path = self.path.partition("?")[0]
        if path in (UPDATE_LOADOUTS, DELETE_LOADOUT):
            return self.handle_ag_write(path)
        return super().do_PUT()

    def save_payload(self, path, raw):
        if path not in (CREATE_LOADOUT, DELETE_LOADOUT, UPDATE_INITIAL, UPDATE_LOADOUTS):
            return super().save_payload(path, raw)
        obj = krypt_batch.Reader(raw).unpack()
        response = {"items": []}
        if path == CREATE_LOADOUT:
            fields = ({k: type(v).__name__ for k, v in obj.items()}
                      if isinstance(obj, dict) else type(obj).__name__)
            base.log(f"CREATE_LOADOUT: {len(raw)} bytes fields={fields!r}\n")
        with self.profile_db() as db, db:
            db.execute("BEGIN IMMEDIATE")
            if path == CREATE_LOADOUT:
                response = customize.create_loadout(db, obj)
                label = response["loadout_key"]
                if "name_bytestream" in obj or "source_loadout_id" in obj:
                    # 0x1ca63e2 и 0x1ca63f5 читают две карты одним парсером.
                    char = response["char_key"]
                    variants = customize.character_loadouts(char, db)
                    new = [row for row in variants if row["loadout_key"] == label]
                    response = {"items": [], "data": {char: {"loadouts": variants}},
                                "new_loadouts": {char: {"loadouts": new}}}
            elif path == DELETE_LOADOUT:
                key, removed = customize.delete_loadout(db, obj)
                label = f"delete {key} removed={int(removed)}"
                response = {}
            elif path == UPDATE_INITIAL:
                char, items = customize.initial_items(obj)
                customize.save_initial(db, char, items)
                label = f"{char} initial"
            else:
                label, response = customize.save_loadouts(db, obj)
        log_path = getattr(self.server, "sub_log", None)
        if log_path:
            with closing(sqlite3.connect(log_path)) as log, log:
                log.execute("CREATE TABLE IF NOT EXISTS requests (label TEXT, raw BLOB PRIMARY KEY)")
                log.execute("INSERT OR IGNORE INTO requests VALUES (?, ?)", (label, raw))
        return base.encode_ag(response), f"SUB_UPDATE: {label} {len(raw)} bytes\n", None


class WithStats(WithSubUpdates):
    def do_PUT(self):
        path = self.path.partition("?")[0]
        if path == STATS:
            return self.handle_ag_write(path)
        return super().do_PUT()

    def save_payload(self, path, raw):
        if path != STATS:
            return super().save_payload(path, raw)
        result = save_stats(self.server.stats_log, raw)
        return base.encode_ag({}), f"STATS: {result} {len(raw)} bytes\n", None
