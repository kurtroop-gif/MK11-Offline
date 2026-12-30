"""AG binary values and lossless field capture for Krypt batches."""
import struct
from dataclasses import dataclass


@dataclass(frozen=True)
class AGDate:
    """AG Datetime, секунды Unix. Отдельный тип сохраняет тег при round-trip."""
    seconds: int


def header(tag, size):
    width = 1 if size < 256 else 2 if size < 65536 else 4
    return bytes([tag + {1: 0, 2: 1, 4: 2}[width]]) + size.to_bytes(width, "big")


def ag_array(entries):
    return header(0x50, len(entries)) + b"".join(entries)


def encode_ag(v) -> bytes:
    if isinstance(v, AGDate):
        if type(v.seconds) is not int or not 0 <= v.seconds < 2**32:
            raise ValueError("invalid AG date")
        return b"\x40" + struct.pack("!I", v.seconds)
    if v is None:
        return b"\x01"
    if isinstance(v, bool):
        return b"\x03" if v else b"\x02"
    if isinstance(v, bytes):
        return header(0x33, len(v)) + v
    if isinstance(v, int):
        if 0 <= v < 2**32:
            width = 1 if v < 256 else 2 if v < 65536 else 4
            return bytes([{1: 0x11, 2: 0x13, 4: 0x15}[width]]) + v.to_bytes(width, "big")
        return b"\x16" + v.to_bytes(8, "big", signed=True)
    if isinstance(v, float):
        return b"\x21" + struct.pack("!d", v)
    if isinstance(v, str):
        raw = v.encode("utf-8")
        return header(0x30, len(raw)) + raw
    if isinstance(v, list):
        return ag_array([encode_ag(x) for x in v])
    if isinstance(v, dict):
        return ag_map({str(k): encode_ag(val) for k, val in v.items()})
    raise TypeError(f"Unsupported type: {type(v)}")


def decode_ag(buf: bytes, pos: int = 0):
    reader = Reader(buf)
    reader.pos = pos
    return reader.read(), reader.pos


class Unsupported(ValueError):
    pass


class Reader:
    """Чтение наблюдаемых тегов AG с сохранением исходных байтов записей."""
    def __init__(self, raw):
        self.raw = raw
        self.pos = 0
        self.records = {}
        self.inventory_user_data = None

    def take(self, n):
        end = self.pos + n
        if end > len(self.raw):
            raise ValueError("truncated AG")
        data = self.raw[self.pos:end]
        self.pos = end
        return data

    def read(self, path=()):
        if len(path) > 32:
            raise ValueError("AG nesting")
        tag = self.take(1)[0]
        if (tag == 0x16 and path[-2:] in (("mFirstTimeLootIndex", "value"),
                                          ("mLootID", "value"))):
            return self.take(8)  # Сохраняем байты без предположений о знаке.
        if tag == 0x40:
            return AGDate(struct.unpack("!I", self.take(4))[0])
        if tag == 0x16:
            return int.from_bytes(self.take(8), "big", signed=True)
        if tag in (1, 2, 3):
            return (None, False, True)[tag - 1]
        if tag in (0x11, 0x13, 0x15, 0x21):
            fmt = {0x11: "!B", 0x13: "!H", 0x15: "!I", 0x21: "!d"}[tag]
            return struct.unpack(fmt, self.take(struct.calcsize(fmt)))[0]
        if 0x33 <= tag <= 0x35:
            return self.take(int.from_bytes(self.take(1 << (tag - 0x33)), "big"))
        kind, width = tag & 0xf0, tag & 0x0f
        if kind not in (0x30, 0x50, 0x60) or width > 2:
            raise Unsupported(f"tag {tag:#x} at {self.pos-1}")
        n = int.from_bytes(self.take(1 << width), "big")
        if kind == 0x30:
            return self.take(n).decode("utf-8")
        if kind == 0x50:
            return [self.read(path + (i,)) for i in range(n)]
        obj = {}
        for _ in range(n):
            key = self.read(path + (None,))
            if not isinstance(key, str) or key in obj:
                raise ValueError("invalid AG key")
            start = self.pos
            obj[key] = self.read(path + (key,))
            if path == ("inventory_update",) and key == "user_data":
                self.inventory_user_data = self.raw[start:self.pos]
            if path == ("interactable_updates",):
                self.records[key] = self.raw[start:self.pos]
        return obj

    def unpack(self):
        obj = self.read()
        if self.pos != len(self.raw):
            raise ValueError("trailing AG data")
        return obj


def ag_map(entries):
    return header(0x60, len(entries)) + b"".join(encode_ag(k) + v for k, v in entries.items())
