import socket
import unittest
from http.server import ThreadingHTTPServer
from threading import Thread
from unittest.mock import patch

from server import transport as ws, frames


class KeepaliveTest(unittest.TestCase):
    def test_ping_after_first_frame(self):
        self.check_ping(False)

    def test_hydra_ping_after_first_frame(self):
        self.check_ping(True)

    def check_ping(self, probe):
        with patch.object(ws, "log"), ThreadingHTTPServer(("127.0.0.1", 0), ws.HydraHandler) as server:
            server.ws_ping_interval = 0.05
            server.realtime_ping_test = probe
            thread = Thread(target=server.serve_forever, args=(0.01,))
            thread.start()
            try:
                with socket.create_connection(server.server_address, timeout=2) as sock:
                    sock.sendall(b"GET / HTTP/1.1\r\nHost: localhost\r\nUpgrade: websocket\r\n"
                                 b"Connection: Upgrade\r\nSec-WebSocket-Version: 13\r\n"
                                 b"Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n\r\n")
                    header = b""
                    while not header.endswith(b"\r\n\r\n"):
                        header += frames.recv_exact(sock, 1)
                    self.assertIn(b" 101 ", header)
                    sock.sendall(b"\x82\x81abcd\x19")
                    self.assertEqual(frames.recv_ws_frame(sock)[0], 2)
                    for _ in range(2):
                        self.assertEqual(frames.recv_ws_frame(sock), (9, b""))
                        sock.sendall(b"\x8a\x80abcd")
                        if probe:
                            self.assertEqual(frames.recv_ws_frame(sock), (2, b"\x0c"))
                            sock.sendall(b"\x82\x81abcd\x6b")
                    sock.sendall(b"\x88\x80abcd")
                    self.assertEqual(frames.recv_ws_frame(sock), (8, b""))
            finally:
                server.shutdown()
                thread.join()
