"""Realtime transport. Does not persist raw client messages."""
import base64
import datetime
import hashlib
import select

from .frames import recv_ws_frame, send_ws_frame

WS_GUID = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"


class RealtimeMixin:
    def handle_ws(self, log):
        key = (self.headers.get("Sec-WebSocket-Key") or "").strip()
        proto = (self.headers.get("Sec-WebSocket-Protocol") or "").strip()
        accept = base64.b64encode(
            hashlib.sha1((key + WS_GUID).encode("ascii")).digest()
        ).decode("ascii")
        resp = (
            "HTTP/1.1 101 Switching Protocols\r\n"
            "Upgrade: websocket\r\n"
            "Connection: Upgrade\r\n"
            f"Sec-WebSocket-Accept: {accept}\r\n"
        )
        if proto:
            resp += "Sec-WebSocket-Protocol: hydra-realtime-protocol\r\n"
        resp += "\r\n"
        self.connection.sendall(resp.encode("ascii"))
        log(f"=== {datetime.datetime.now().isoformat()} ===\nWS UPGRADE / -> 101\n")

        ping_interval = getattr(self.server, "ws_ping_interval", 0)
        hydra_probe = getattr(self.server, "realtime_ping_test", False)
        auth_sent = False
        try:
            while True:
                if auth_sent and ping_interval:
                    ready, _, _ = select.select([self.connection], [], [], ping_interval)
                    if not ready:
                        send_ws_frame(self.connection, 0x9, b"")
                        log(f"=== {datetime.datetime.now().isoformat()} ===\nWS SEND Ping\n")
                        if hydra_probe:
                            send_ws_frame(self.connection, 0x2, b"\x0c")
                            log(f"=== {datetime.datetime.now().isoformat()} ===\nWS SEND Hydra Ping 0c\n")
                        continue
                opcode, payload = recv_ws_frame(self.connection)
                log(
                    f"=== {datetime.datetime.now().isoformat()} ===\n"
                    f"WS RECV opcode=0x{opcode:x} len={len(payload)}\n"
                )
                if opcode == 0x8:  # Close
                    send_ws_frame(self.connection, 0x8, b"")
                    break
                if opcode == 0x9:  # WS Ping
                    send_ws_frame(self.connection, 0xA, payload)
                    continue
                if opcode in (0x1, 0x2):
                    if not auth_sent:
                        auth_resp = b"\x09\x01\x00\x06local1\x00\x00"
                        send_ws_frame(self.connection, 0x2, auth_resp)
                        auth_sent = True
                        log(
                            f"=== {datetime.datetime.now().isoformat()} ===\n"
                            f"WS SEND AuthResponse len={len(auth_resp)}\n"
                        )
        except Exception as e:
            log(f"=== {datetime.datetime.now().isoformat()} ===\nWS CLOSED: {e!r}\n")
        self.close_connection = True
