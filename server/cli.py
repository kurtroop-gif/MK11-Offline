"""Локальный HTTP/WS-сервер для тестового профиля MK11."""
import argparse
import datetime
import os
from http.server import ThreadingHTTPServer
from pathlib import Path
from types import SimpleNamespace

from . import handlers, krypt, profiles as profile_router, transport as base
from .wallet import Wallet
from .towers import load_definitions
from .profile_store import ProfileStore


def parse_args(argv=None):
    parser = argparse.ArgumentParser(prog="python3 -m server", description=__doc__)
    parser.add_argument("--with-loadouts", action="store_true",
                        help="Также вернуть пустой список пресетов. Только для тестового профиля.")
    parser.add_argument("--with-krypt", action="store_true",
                        help="Добавить начальное состояние Крипты для тестового профиля.")
    parser.add_argument("--kore", action="store_true",
                        help="body.response и metadata.msg для запросов Kore.")
    parser.add_argument("--krypt-db", type=Path, help="SQLite для одного тестового профиля")
    parser.add_argument("--wallet", action="store_true",
                        help="записывать награды боя в ту же БД, что и Крипту.")
    parser.add_argument("--inventory-event", action="store_true",
                        help="обновлять инвентарь в ответе на новый бой с валютой.")
    parser.add_argument("--capture-rejected-batch", action="store_true",
                        help="Сохранить первый неподдерживаемый пакет Крипты рядом с БД.")
    parser.add_argument("--krypt-currency", action="store_true",
                        help="Сохранять валютные награды Крипты вместе с прогрессом.")
    parser.add_argument("--ws-ping", action="store_true",
                        help="Отправлять WebSocket Ping через 20 секунд без входящих кадров.")
    parser.add_argument("--paid-chests", action="store_true",
                        help="проверить сундук за монеты с экипировкой и сердцами.")
    parser.add_argument("--initial-inventory-test", action="store_true",
                        help="пустой items для наблюдавшихся запросов Customize.")
    parser.add_argument("--currency-only-test", action="store_true",
                        help="Временно не отправлять экипировку в Customize.")
    parser.add_argument("--sub-defaults-test", action="store_true",
                        help="инвентарь Customize с двумя базовыми пресетами.")
    parser.add_argument("--sub-updates-test", action="store_true",
                        help="сохранять присланные клиентом пресеты в профиле.")
    parser.add_argument("--character-defaults", action="store_true",
                        help="совместимость со старыми командами запуска, в --full базовые пресеты включены автоматически.")
    parser.add_argument("--stats-test", action="store_true",
                        help="сохранять пакеты статистики отдельно от профиля.")
    parser.add_argument("--realtime-ping-test", action="store_true",
                        help="добавить бинарный Hydra Ping к WebSocket Ping.")
    parser.add_argument("--profiles-ftp", metavar="PS4")
    parser.add_argument("--profiles-dir", type=Path, help="Отдельная база для каждого UID PS4.")
    parser.add_argument("--prune-profiles", action="store_true",
                        help="Удалять рабочие базы удалённых пользователей при следующем входе.")
    parser.add_argument("--first-db", type=Path)
    parser.add_argument("--chest-event-test", action="store_true",
                        help="предмет текущей покупки только в событии покупки.")
    parser.add_argument("--krypt-rewards-test", action="store_true",
                        help="rewards в ответе на новые награды Крипты.")
    parser.add_argument("--bind", default="127.0.0.1", help="Адрес прослушивания HTTP и WS.")
    parser.add_argument("--port", type=int, default=8081)
    parser.add_argument("--advertise", help="Адрес Linux, доступный клиенту по WS.")
    parser.add_argument("--account", default="1001", help="Account ID для ответа на /access (UID профиля PS4).")
    parser.add_argument("--log-dir", type=Path, default=Path("logs"))
    parser.add_argument("--profile-ids", nargs=2, metavar=("FIRST", "SECOND"),
                        help="Два десятичных UID из локальной конфигурации.")
    parser.add_argument("--full", action="store_true",
                        help="Включить обработчики Крипты, кошелька и пресетов клиента.")
    args = parser.parse_args(argv)
    if args.full:
        for key in ("with_loadouts", "with_krypt", "kore", "wallet", "inventory_event",
                    "krypt_currency", "paid_chests", "initial_inventory_test", "currency_only_test",
                    "sub_defaults_test", "sub_updates_test", "stats_test", "ws_ping"):
            setattr(args, key, True)
    if not 1 <= args.port <= 65535:
        parser.error("порт вне диапазона")
    if args.bind == "0.0.0.0" and not args.advertise:
        parser.error("для всех интерфейсов нужен --advertise")
    if args.prune_profiles and not args.profiles_dir:
        parser.error("--prune-profiles требует --profiles-dir")
    if args.profiles_dir:
        if not args.profiles_ftp or not args.wallet:
            parser.error("--profiles-dir требует --profiles-ftp и --wallet или --full")
        if args.profile_ids or args.first_db or args.krypt_db:
            parser.error("--profiles-dir не совмещается с фиксированными базами")
    elif args.profiles_ftp:
        if not args.profile_ids or len(set(args.profile_ids)) != 2 or not all(
                uid.isascii() and uid.isdecimal() and str(int(uid)) == uid for uid in args.profile_ids):
            parser.error("--profiles-ftp требует два разных --profile-ids")
    elif args.profile_ids:
        parser.error("--profile-ids требует --profiles-ftp")
    if args.krypt_rewards_test and not args.chest_event_test:
        parser.error("--krypt-rewards-test требует --chest-event-test")
    if args.chest_event_test and not args.currency_only_test:
        parser.error("--chest-event-test требует --currency-only-test")
    if not args.profiles_dir and (args.profiles_ftp or args.first_db):
        if not (args.profiles_ftp and args.first_db and args.krypt_db and args.wallet):
            parser.error("нужны --profiles-ftp, --first-db, --krypt-db и --wallet")
        if not all(p.is_file() for p in (args.first_db, args.krypt_db)) or args.first_db.samefile(args.krypt_db):
            parser.error("нужны две разные существующие базы")
    if args.realtime_ping_test and not args.ws_ping:
        parser.error("--realtime-ping-test требует --ws-ping")
    if args.character_defaults and not args.sub_updates_test:
        parser.error("--character-defaults требует --sub-updates-test")
    if args.stats_test and not args.sub_updates_test:
        parser.error("--stats-test требует --sub-updates-test")
    if args.sub_updates_test and not args.sub_defaults_test:
        parser.error("--sub-updates-test требует --sub-defaults-test")
    if args.sub_defaults_test and not args.currency_only_test:
        parser.error("--sub-defaults-test требует --currency-only-test")
    if args.currency_only_test and not (args.initial_inventory_test and args.paid_chests):
        parser.error("--currency-only-test требует --initial-inventory-test и --paid-chests")
    if args.initial_inventory_test and not args.inventory_event:
        parser.error("--initial-inventory-test требует --inventory-event")
    if args.paid_chests and not args.krypt_currency:
        parser.error("--paid-chests требует --krypt-currency")
    if args.krypt_currency and not args.inventory_event:
        parser.error("--krypt-currency требует --inventory-event")
    if args.capture_rejected_batch and not (args.krypt_db or args.profiles_dir):
        parser.error("--capture-rejected-batch требует --krypt-db")
    if args.inventory_event and not args.wallet:
        parser.error("--inventory-event требует --wallet")
    if args.wallet and not (args.krypt_db or args.profiles_dir):
        parser.error("--wallet требует --krypt-db")
    if (args.krypt_db or args.profiles_dir) and not args.kore:
        parser.error("--krypt-db требует --kore")
    if args.kore and not args.with_krypt:
        parser.error("--kore требует --with-krypt")
    if args.with_krypt and not args.with_loadouts:
        parser.error("--with-krypt требует --with-loadouts")
    if (args.first_db and args.first_db.with_suffix(".stats.sqlite").resolve()
            == args.krypt_db.with_suffix(".stats.sqlite").resolve()):
        parser.error("профили должны иметь разные базовые имена файлов")
    return args


def select_handler(args):
    levels = (
        (args.stats_test, handlers.WithStats),
        (args.sub_updates_test, handlers.WithSubUpdates),
        (args.sub_defaults_test, handlers.WithSubDefaults),
        (args.currency_only_test, handlers.WithCurrencyOnly),
        (args.initial_inventory_test, handlers.WithInitialInventory),
        (args.inventory_event, handlers.WithInventoryEvent),
        (args.wallet, handlers.WithWallet),
        (args.krypt_db, handlers.WithSaves),
        (args.kore, handlers.WithKore),
        (args.with_krypt, handlers.WithKrypt),
        (args.with_loadouts, handlers.WithLoadouts),
    )
    return next((cls for enabled, cls in levels if enabled), handlers.InventoryHandler)


def configure(server, db, args):
    if not args.profiles_ftp:
        server.chest_event_test = args.chest_event_test
        server.krypt_rewards_test = args.krypt_rewards_test
        server.account = args.account
    if args.stats_test:
        server.stats_log = db.with_suffix(".stats.sqlite")
    if args.sub_updates_test:
        server.sub_log = db.with_suffix(".sub.sqlite") if args.profiles_ftp else base.LOG_PATH.with_suffix(".sqlite")
    server.paid_chests = args.paid_chests
    server.ws_ping_interval = 20 if args.ws_ping else 0
    server.character_defaults = args.character_defaults
    server.realtime_ping_test = args.realtime_ping_test
    server.krypt_currency = args.krypt_currency
    if db:
        server.store = krypt.Store(db)
    if args.capture_rejected_batch:
        server.rejected_batch = db.with_suffix(".rejected.ag")
    if args.wallet:
        server.wallet = Wallet(db)


def create_server(args):
    stamp = datetime.datetime.now().strftime("%Y%m%d_%H%M%S_%f")
    base.LOG_PATH = args.log_dir / f"server_{stamp}.log"
    selected = select_handler(args)

    class Handler(selected):
        realtime_url = f"ws://{args.advertise or args.bind}:{args.port}/realtime"

    if args.profiles_dir:
        Handler.tower_definitions = load_definitions(args.profiles_dir.parent / "PortalDefinitions.mko", base.log)
    handler = Handler
    if args.profiles_ftp:
        def make_profile(uid, db, label="managed"):
            profile = SimpleNamespace(account=uid, label=label)
            profile.chest_event_test = args.chest_event_test and label != "second"
            profile.krypt_rewards_test = args.krypt_rewards_test and profile.chest_event_test
            configure(profile, db, args)
            return profile

        profiles = {}
        store = None
        if args.profiles_dir:
            store = ProfileStore(args.profiles_dir, args.profiles_ftp, make_profile,
                                 base.log, prune=args.prune_profiles)
        else:
            for uid, db, label in zip(args.profile_ids, (args.first_db, args.krypt_db), ("first", "second")):
                profiles[uid] = make_profile(uid, db, label)
        router = profile_router.Router(lambda: profile_router.read_boot(args.profiles_ftp),
                                       profiles, base.log, store=store)
        handler = profile_router.routed(handler, router)
    server = ThreadingHTTPServer((args.bind, args.port), handler)
    try:
        if not args.profiles_ftp:
            configure(server, args.krypt_db, args)
    except Exception:
        server.server_close()
        raise
    return server


def main():
    os.umask(0o077)
    args = parse_args()
    with create_server(args) as server:
        base.log(f"HTTP + WS {server.server_address}, {select_handler(args).__name__}")
        print(base.LOG_PATH, flush=True)
        server.serve_forever()
