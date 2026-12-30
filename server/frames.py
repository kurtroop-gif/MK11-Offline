"""WebSocket frame I/O."""
import struct

def recv_exact(sock, n: int) -> bytes:
    out = bytearray()
    while len(out) < n:
        chunk = sock.recv(n - len(out))
        if not chunk:
            raise EOFError("socket closed")
        out += chunk
    return bytes(out)


def recv_ws_frame(sock):
    b1, b2 = recv_exact(sock, 2)
    opcode = b1 & 0x0F
    masked = bool(b2 & 0x80)
    length = b2 & 0x7F
    if length == 126:
        length = struct.unpack("!H", recv_exact(sock, 2))[0]
    elif length == 127:
        length = struct.unpack("!Q", recv_exact(sock, 8))[0]
    if length > 1024 * 1024:
        raise ValueError("oversized WebSocket frame")
    mask = recv_exact(sock, 4) if masked else b""
    payload = recv_exact(sock, length) if length else b""
    if masked and payload:
        payload = bytes(b ^ mask[i & 3] for i, b in enumerate(payload))
    return opcode, payload


def send_ws_frame(sock, opcode: int, payload: bytes) -> None:
    b1 = 0x80 | (opcode & 0x0F)
    n = len(payload)
    if n < 126:
        hdr = bytes([b1, n])
    elif n < 65536:
        hdr = bytes([b1, 126]) + struct.pack("!H", n)
    else:
        hdr = bytes([b1, 127]) + struct.pack("!Q", n)
    sock.sendall(hdr + payload)
