"""Одна PS4, один запущенный экземпляр MK11. FTP читается только при входе."""
import ftplib
import re
import sqlite3
from collections import Counter
from threading import Lock

ROUTING_ERRORS = (ValueError, sqlite3.Error) + ftplib.all_errors
MARKER = b"mk11_offline loaded\n"
PUBLIC = {"/ssc/invoke/" + name for name in (
    "get_gamedata_configuration", "latest_tweakvar", "download_legal_docs_map")}


def read_boot(host):
    data = bytearray()
    with ftplib.FTP(timeout=3) as ftp:
        ftp.connect(host, 2121)
        ftp.login()
        ftp.retrbinary("RETR /data/mk11_offline/boot.log", data.extend)
    return bytes(data)


def current_uid(data, baseline):
    if not data.startswith(baseline) or MARKER not in data[len(baseline):]:
        raise ValueError("нет нового запуска после старта сервиса")
    lines = data.rsplit(MARKER, 1)[1].splitlines()
    states = [re.fullmatch(rb"diag_usr_state=(\d+) uid=(\d+)", line)
              for line in lines if line.startswith(b"diag_usr_state=")]
    if not states or not all(states) or states[-1][1] != b"3" or len({m[2] for m in states}) != 1:
        raise ValueError("UID отсутствует или неоднозначен")
    return states[-1][2].decode("ascii")


class Router:
    def __init__(self, read, profiles, log, *, store=None):
        self.store = store
        self.busy = Counter()
        self.read, self.profiles, self.log = read, profiles, log
        self.lock = Lock()
        self.active = None
        self.baseline = read()
        self.last_boot = self.baseline

    def select(self, method, path, *, lease=False):
        with self.lock:
            if method == "GET" and path in PUBLIC:
                if path.endswith("/get_gamedata_configuration"):
                    self.active = None
                    self.baseline = self.last_boot
                return None
            if method == "POST" and path == "/auth":
                self.active = None
                return None
            if method == "POST" and path == "/access":
                self.active = None
                boot = self.read()
                uid = current_uid(boot, self.baseline)
                if self.store is not None:
                    self.active = self.store.select(uid, self.busy)
                elif uid in self.profiles:
                    self.active = self.profiles[uid]
                else:
                    raise ValueError("неизвестный UID")
                self.last_boot = boot
                self.log(f"PROFILE selected {getattr(self.active, 'label', 'local')}\n")
            if self.active is None:
                raise ValueError("профиль не выбран")
            result = self.active
            if method == "DELETE" and path == "/access":
                self.active = None
            if lease and self.store is not None:
                self.busy[result.account] += 1
            return result

    def release(self, uid):
        with self.lock:
            self.busy[uid] -= 1
            if not self.busy[uid]:
                del self.busy[uid]


def routed(handler, router):
    class Routed(handler):
        def handle_one_request(self):
            original = self.server
            self.leased_uid = None
            try:
                return super().handle_one_request()
            finally:
                self.server = original
                if self.leased_uid is not None:
                    router.release(self.leased_uid)

        def parse_request(self):
            if not super().parse_request():
                return False
            try:
                # Realtime never accesses SQLite and can outlive a game session.
                ws = self.command == "GET" and self.headers.get("Upgrade", "").lower() == "websocket"
                profile = router.select(self.command, self.path.partition("?")[0], lease=not ws)
            except ROUTING_ERRORS as exc:
                router.log(f"PROFILE blocked {type(exc).__name__}: {exc}\n")
                self.send_error(503)
                return False
            if profile is not None:
                self.server = profile
                if router.store is not None and not ws:
                    self.leased_uid = profile.account
            return True
    return Routed
