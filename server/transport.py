"""HTTP fallback routes and local profile bootstrap."""
import datetime
from http.server import BaseHTTPRequestHandler
from urllib.parse import urlsplit
from pathlib import Path

from .ag import decode_ag, encode_ag
from .realtime import RealtimeMixin

LOG_PATH = Path("logs/server.log")
KEEP_200 = {
    "/auth",
    "/access",
    "/ssc/invoke/get_gamedata_configuration",
    "/ssc/invoke/latest_tweakvar",
    "/ssc/invoke/download_legal_docs_map",
}


def log(msg: str) -> None:
    print(msg, flush=True)
    LOG_PATH.parent.mkdir(parents=True, exist_ok=True)
    with LOG_PATH.open("a", encoding="utf-8") as f:
        f.write(msg + "\n")


class HydraHandler(RealtimeMixin, BaseHTTPRequestHandler):
    realtime_url = "ws://127.0.0.1:8081/realtime"
    protocol_version = "HTTP/1.1"

    def log_message(self, fmt, *args):
        pass

    def parse_request(self):
        if not super().parse_request():
            return False
        if self.path.startswith(("http://", "https://")):
            parts = urlsplit(self.path)
            self.path = parts.path + (f"?{parts.query}" if parts.query else "")
        return True

    def do_any(self):
        if self.command == "GET" and (self.headers.get("Upgrade") or "").lower() == "websocket":
            self.handle_ws(log)
            return

        try:
            size = int(self.headers.get("Content-Length", "0"))
        except ValueError:
            self.send_error(400)
            return
        if "Transfer-Encoding" in self.headers or not 0 <= size <= 1024 * 1024:
            self.send_error(413)
            return
        if len(self.rfile.read(size)) != size:
            self.send_error(400)
            return
        path = urlsplit(self.path).path
        status = 200
        if self.command == "POST" and path == "/auth":
            ctype = "application/x-ag-binary"
            resp_body = encode_ag({"token": "offline-auth-token-1", "type": "ps4"})
        elif self.command == "POST" and path == "/access":
            ctype = "application/x-ag-binary"
            account = getattr(self.server, "account", "1001")
            resp_body = encode_ag({
                "token": "offline-access-token-1",
                "configuration": {
                    "realtime": {
                        "enabled": "true",
                        "servers": {
                            "default": {
                                "node1": {
                                    "ws": self.realtime_url
                                }
                            }
                        },
                    }
                },
                "account": {"id": account},
                "profile": {
                    "id": account,
                    "account_id": account,
                    "hid": account,
                },
            })
        elif "x-ag-binary" in (self.headers.get("Accept") or "").lower():
            ctype = "application/x-ag-binary"
            resp_body = encode_ag({})
        else:
            ctype = "application/json"
            resp_body = b"{}"

        if path not in KEEP_200 and not path.startswith("/profiles/"):
            status = 404

        log(
            f"=== {datetime.datetime.now().isoformat()} ===\n"
            f"{self.command} {path} -> {status} {ctype} ({len(resp_body)}b)\n"
        )

        self.send_response(status)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(resp_body)))
        self.end_headers()
        self.wfile.write(resp_body)

    do_GET = do_POST = do_PUT = do_DELETE = do_any
