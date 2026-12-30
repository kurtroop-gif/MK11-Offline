"""Parse match rewards without mutating the wallet."""
import re

from .ag import Reader, Unsupported
from .inventory import MAX_COUNT
from .krypt import OPS

class MatchReader(Reader):
    def read(self, path=()):
        # В userData наблюдалось восьмибайтовое значение. Для кошелька не используется.
        if path[:1] == ("userData",) and self.raw[self.pos:self.pos + 1] == b"\x16":
            self.take(1)
            return self.take(8)
        return super().read(path)


def slug_of(row):
    slug = row.get("item_slug")
    if not isinstance(slug, str) or not slug.isprintable() or not slug.strip():
        raise Unsupported("invalid item_slug")
    return slug


# Как в purchases.apply_batch, эти операции остаются в исходном matches.raw.
DEFERRED = OPS - {"inc_consumable", "game_unlockables", "add_game_item"}


def deferred_operations(rewards):
    return {key: rewards[key] for key in sorted(DEFERRED) if rewards.get(key)}


def reward_amounts(rewards):
    if not isinstance(rewards, dict):
        raise Unsupported("missing rewards")
    unknown = rewards.keys() - OPS - {"user_data"}
    if unknown:
        raise Unsupported(f"unknown reward operations: {sorted(unknown)!r}")
    user = rewards.get("user_data")
    tx = user.get("transaction_id") if isinstance(user, dict) else None
    if not isinstance(tx, str) or not re.fullmatch(r"[0-9a-fA-F]{32}", tx):
        raise ValueError("invalid transaction_id")
    for key in OPS:
        rows = rewards.get(key, [])
        if not isinstance(rows, list) or any(not isinstance(r, dict) for r in rows):
            raise ValueError("invalid " + key)
    amounts = {}
    for row in rewards.get("inc_consumable", []):
        slug, amount = slug_of(row), row.get("inc_amount")
        if type(amount) is not int or not 0 <= amount <= MAX_COUNT:
            raise ValueError("invalid increment")
        amounts[slug] = amounts.get(slug, 0) + amount
        if amounts[slug] > MAX_COUNT:
            raise ValueError("increment overflow")
    unlocks = set()
    for row in rewards.get("game_unlockables", []):
        page, bit = row.get("page_num"), row.get("unlock_bit")
        if any(type(n) is not int or not 0 <= n < 2**32 for n in (page, bit)):
            raise ValueError("invalid unlock")
        unlocks.add((page, bit))
    gear = []
    for row in rewards.get("add_game_item", []):
        data = row.get("item_data")
        if data is not None and not isinstance(data, dict):
            raise ValueError("invalid item_data")
        gear.append((slug_of(row), data))
    if not (amounts or unlocks or gear):
        raise Unsupported("empty rewards")
    return tx.upper(), amounts, unlocks, gear


def match_rewards(raw):
    obj = MatchReader(raw).unpack()
    if not isinstance(obj, dict) or not isinstance(obj.get("rewards"), dict):
        raise Unsupported("missing rewards")
    return obj["rewards"]


def increments(raw):
    return reward_amounts(match_rewards(raw))[:2]
