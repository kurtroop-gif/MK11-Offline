"""Per-profile statistics journal."""
import sqlite3
from contextlib import closing
from . import ag as krypt_batch

STATS = "/ssc/invoke/profile_update_stats"


class StatsReader(krypt_batch.Reader):
    def read(self, path=()):
        if (len(path) == 3 and path[0] == "operations" and path[2] == 2
                and self.raw[self.pos:self.pos+1] == b"\x16"):
            self.take(1)
            return self.take(8)  # Не интерпретируем значение. Храним исходный AG.
        return super().read(path)


def save_stats(filename, raw):
    body = StatsReader(raw).unpack()
    if (not isinstance(body, dict) or set(body) != {"_model_update", "operations"}
            or body["_model_update"] is not False or not isinstance(body["operations"], list)
            or not body["operations"]):
        raise krypt_batch.Unsupported("stats schema")
    for op in body["operations"]:
        if (not isinstance(op, list) or len(op) != 3 or op[0] != "set"
                or not isinstance(op[1], str) or not op[1].startswith("data.game.")):
            raise krypt_batch.Unsupported("stats operation")
    with closing(sqlite3.connect(filename)) as db, db:
        db.execute("CREATE TABLE IF NOT EXISTS stats_packets (raw BLOB NOT NULL UNIQUE)")
        inserted = db.execute("INSERT OR IGNORE INTO stats_packets VALUES (?)", (raw,)).rowcount
    return "stored" if inserted else "duplicate"
