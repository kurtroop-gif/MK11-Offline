"""Kore response envelopes and inventory notifications."""
from . import ag, inventory

def kore_response(payload: bytes, transaction=None) -> bytes:
    body = {"response": payload}
    if transaction is not None:
        body["transaction"] = transaction
    return ag.ag_map({
        "body": ag.ag_map(body),
        "metadata": ag.encode_ag({"msg": "ONLINE_RESULT_SUCCESS"}),
    })


def inventory_transaction(tx, balances, snapshot=None, account="1001"):
    event = ag.ag_map({
        "account_id": ag.encode_ag(account),  # Локальный account из /access
        "event_template": ag.encode_ag("inventory_update_event"),
        "payload": snapshot if snapshot is not None else inventory.inventory(balances),
    })
    return ag.ag_map({
        "transaction_id": ag.encode_ag(tx),
        "call_trace": ag.encode_ag([]),
        "kore_events": b"\x50\x01" + event,
    })
