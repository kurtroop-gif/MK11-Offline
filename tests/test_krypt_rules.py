import sqlite3
import tempfile
import unittest
from pathlib import Path
from types import SimpleNamespace

from server import handlers, krypt, purchases
from server.ag import Reader, Unsupported, encode_ag
from server.inventory import CURRENCIES
from server.krypt_rules import BALANCE_KEY, METEOR, MISC, TOOLS
from server.wallet import Wallet

KOINS, SOULS, HEARTS = CURRENCIES


class KryptRules(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.path = Path(tmp.name) / "profile.db"
        self.store = krypt.Store(self.path)
        self.wallet = Wallet(self.path)
        with sqlite3.connect(self.path) as db:
            db.executemany("INSERT INTO krypt_credits VALUES ('seed',?,?)",
                           [(k, 10000) for k in CURRENCIES] + [('SkeletonKey', 1), ('CopperPlating', 2)])

    def packet(self, tx, objects, amounts=(), tag="", gear=()):
        records = {k: dict(dataStream=dict(propertiesArray=[{p: dict(value=v)} for p, v in props.items()]))
                   for k, props in objects.items()}
        data = dict(unlockTracker=dict(items=[dict(source="KRYPT", source_detail=tag)]))
        inv = dict(user_data=dict(transaction_id=tx, data=data),
                   inc_consumable=[dict(item_slug=k, inc_amount=v) for k, v in amounts],
                   add_game_item=[dict(item_slug=k) for k in gear])
        return encode_ag(dict(bgnd_name=krypt.ISLAND, interactable_updates=records, inventory_update=inv))

    def save(self, *args):
        return self.store.save_with_rewards(self.packet(*args), purchases.apply_batch)[0]

    def keys(self):
        inv = Reader(Wallet(self.path).inventory_snapshot()).unpack()
        return [(r["page_num"], r["unlock_bit"]) for r in inv.get("game_unlockables", [])]

    def test_story(self):
        self.save("random", {MISC: {METEOR: True}}, [("CopperPlating", 1)])
        handler = object.__new__(handlers.WithCurrencyOnly)
        handler.server = SimpleNamespace(store=self.store, wallet=self.wallet, paid_chests=True,
                                         krypt_currency=True, krypt_rewards_test=True)
        raw = self.packet("story", {MISC: {METEOR: False}}, [("CopperPlating", 1)])
        response, _, event = handler.save_payload(handlers.BATCH, raw)
        self.assertIn(b"KeyBalance2Unlock", response)
        self.assertEqual(self.keys(), [BALANCE_KEY])
        self.assertIn("game_unlockables", Reader(event).unpack()["kore_events"][0]["payload"])
        self.store = krypt.Store(self.path)
        self.assertEqual(self.store.save_with_rewards(raw, purchases.apply_batch)[0], "duplicate")
        self.save("later", {MISC: {METEOR: False}}, [("CopperPlating", 1)])
        self.assertEqual(self.wallet.balances()["CopperPlating"], 4)
        actor = "Krypt_STI_CY_Design__MK11KryptStaticActor_166"
        self.save("proximity", {actor: dict(mNumTimesOpened=0)})
        with self.assertRaises(Unsupported):
            self.save("wrong-key", {actor: dict(mNumTimesOpened=1)}, [("SkeletonKey", -1)])
        with self.assertRaises(Unsupported):
            self.save("interaction", {actor: dict(mNumTimesOpened=1)})
        packet = Reader(self.packet("196", {actor: dict(mNumTimesOpened=1)})).unpack()
        stream = packet["interactable_updates"][actor]["dataStream"]
        stream["uniqueId"] = 2657871413
        inv = packet["inventory_update"]
        with self.assertRaises(Unsupported):
            self.store.save_with_rewards(encode_ag(packet), purchases.apply_batch)
        inv["game_unlockables"] = [dict(page_num=60, unlock_bit=2048)]
        packet["interactable_updates"]["other"] = packet["interactable_updates"].pop(actor)
        with self.assertRaises(Unsupported):
            self.store.save_with_rewards(encode_ag(packet), purchases.apply_batch)
        packet["interactable_updates"][actor] = packet["interactable_updates"].pop("other")
        inv["inc_consumable"] = [dict(item_slug=KOINS, inc_amount=-99999)]
        with self.assertRaises(Unsupported):
            self.store.save_with_rewards(encode_ag(packet), purchases.apply_batch)
        self.assertEqual(self.keys(), [BALANCE_KEY])
        inv["inc_consumable"] = []
        raw = encode_ag(packet)
        self.store.save_with_rewards(raw, purchases.apply_batch)
        self.assertEqual(krypt.Store(self.path).save_with_rewards(raw, purchases.apply_batch)[0], "duplicate")
        self.assertEqual(self.keys(), [(60, 2048)])
        with self.assertRaises(Unsupported):
            self.save("no-object", {}, [("SkeletonKey", -1)])
        with self.assertRaises(Unsupported):
            self.save("stale", {MISC: {METEOR: True}})

    def test_page_sync_after_gear(self):
        with sqlite3.connect(self.path) as db:
            db.execute("INSERT INTO match_unlocks VALUES ('other',60,32)")
        handler = object.__new__(handlers.WithCurrencyOnly)
        handler.server = SimpleNamespace(store=self.store, wallet=self.wallet, paid_chests=True,
                                         krypt_currency=True, chest_event_test=True, krypt_rewards_test=True)
        packet = Reader(self.packet("245", {MISC: {METEOR: False}})).unpack()
        delta = [dict(page_num=60, unlock_bit=128)]
        packet["inventory_update"]["game_unlockables"] = delta
        for raw in (encode_ag(packet), self.packet("246", {}, gear=["gear"])):
            response, detail, event = handler.save_payload(handlers.BATCH, raw)
            body = Reader(handlers.kore_response(response, event)).unpack()["body"]
            if raw == encode_ag(packet):
                self.assertIn("mask=160", detail)
                self.assertEqual(body["response"]["rewards"]["game_unlockables"], [dict(page_num=60, unlock_bit=160)])
            payload = body["transaction"]["kore_events"][0]["payload"]
            self.assertEqual(payload["game_unlockables"], [dict(page_num=60, unlock_bit=160)])
            self.assertEqual(self.keys(), [(60, 160)])

    def test_lever_and_multiple_pages(self):
        with sqlite3.connect(self.path) as db:
            for page, bit in [(60, 32), (60, 32), (85, 16), (99, 1)]:
                db.execute("INSERT INTO match_unlocks VALUES (hex(randomblob(8)),?,?)", (page, bit))
            db.execute("INSERT INTO krypt_unlocks VALUES ('meteor',60,128)")
        handler = object.__new__(handlers.WithCurrencyOnly)
        handler.server = SimpleNamespace(store=self.store, wallet=self.wallet, paid_chests=True,
                                         krypt_currency=True, chest_event_test=True, krypt_rewards_test=True)
        packet = Reader(self.packet("264", {})).unpack()
        packet["inventory_update"]["game_unlockables"] = [dict(page_num=60, unlock_bit=4)]
        response, _, event = handler.save_payload(handlers.BATCH, encode_ag(packet))
        self.assertEqual(Reader(response).unpack()["rewards"]["game_unlockables"],
                         [dict(page_num=60, unlock_bit=164)])
        handler.server.krypt_rewards_test = False
        packet = Reader(self.packet("gear", {}, gear=["gear"])).unpack()
        packet["inventory_update"]["game_unlockables"] = [
            dict(page_num=p, unlock_bit=b) for p, b in [(85, 2), (85, 4), (92, 8)]]
        response, _, event = handler.save_payload(handlers.BATCH, encode_ag(packet))
        changed = Reader(response).unpack()["rewards"]["game_unlockables"]
        self.assertEqual(changed, [dict(page_num=85, unlock_bit=22), dict(page_num=92, unlock_bit=8)])
        pages = Reader(event).unpack()["kore_events"][0]["payload"]["game_unlockables"]
        self.assertEqual(pages, [dict(page_num=60, unlock_bit=164), *changed, dict(page_num=99, unlock_bit=1)])
        self.assertEqual(self.keys(), [(60, 164), (85, 22), (92, 8), (99, 1)])

    def test_costs_and_tools(self):
        self.save("tools", {MISC: dict.fromkeys(TOOLS, False)})
        with self.assertRaises(Unsupported):
            self.save("lost", {MISC: dict.fromkeys(TOOLS, True)})
        for slug, field, prices in [(KOINS, "mKoinCost", [5000]), (HEARTS, "mHeartCost", [100, 250]),
                                    (SOULS, "mSoulCost", [100, 1000, 500, 2000])]:
            for price in prices:
                name = "KenshiVision" + slug + str(price)
                record = {name: {field: price, "mNumTimesOpened": 1}}
                with self.assertRaises(Unsupported):
                    self.save(name, record, [(slug, 1-price)])
                self.save(name, record, [(slug, -price)])
                self.assertIn(name.encode(), krypt.Store(self.path).load())
            self.assertEqual(self.wallet.balances()[slug], 10000-sum(prices))
        self.save("tick", {}, [(SOULS, -1)])
        self.assertEqual(self.wallet.balances()[SOULS], 6399)
        self.save("use", {"gate": dict(mNumTimesOpened=1)}, [("SkeletonKey", -1)])
        self.assertEqual(self.wallet.balances()["SkeletonKey"], 0)

    def test_trades(self):
        recipe = [(KOINS, -100), ("CopperPlating", -2), ("result", 1)]
        self.save("craft", {}, recipe, "KRYPT_FORGE")
        with self.assertRaises(Unsupported):
            self.save("empty", {}, recipe, "KRYPT_FORGE")
        self.assertEqual(self.wallet.balances()["result"], 1)
        offer = ({}, [(KOINS, -500)], "KRYPT_SHRINE", ["gear"])
        self.save("first", *offer)
        with self.assertRaises(Unsupported):
            self.save("again", *offer)
        self.assertEqual(self.wallet.balances()[KOINS], 9400)

    def test_failed_forge(self):
        def attempt(tx, changes, declared=None):
            obj = Reader(self.packet(tx, {}, changes)).unpack()
            user = obj["inventory_update"]["user_data"]
            user["data"] = {"Recipe": {"items": [
                dict(amount=n, slug=k, itemType="Currency", source="KRYPT", source_detail="KRYPT_FORGE")
                for k, n in (declared or changes)]}}
            return self.store.save_with_rewards(encode_ag(obj), purchases.apply_batch)[0]

        attempt("fee", [(KOINS, -1200)])
        self.assertEqual(attempt("fee", [(KOINS, -1200)]), "duplicate")
        attempt("mixed", [(KOINS, -800), (SOULS, -20)])
        for changes in ([(KOINS, -9000)], [("CopperPlating", -1)], [(KOINS, -1)] * 2):
            with self.assertRaises(Unsupported):
                attempt("invalid", changes)
        with self.assertRaises(Unsupported):
            attempt("mismatch", [(KOINS, -100)], [(KOINS, -1)])
        balances = self.wallet.balances()
        self.assertEqual((balances[KOINS], balances[SOULS], balances["CopperPlating"]), (8000, 9980, 2))
