#!/usr/bin/env python3
"""Send a forged v2 STATUS frame to the bridge's demo inject port.

The frame is well-formed (correct CCSDS header, length and CRC-16) but its HMAC
tag is computed with the wrong key, so the ground service must drop it and
count it under gateway.frames.rejected{reason=hmac}.

Usage: python scripts/forge_frame.py [host] [inject_port]   (default localhost 12348)
"""
import hashlib
import hmac
import socket
import struct
import sys


def crc16_ccitt(data: bytes) -> int:
    crc = 0xFFFF
    for b in data:
        crc ^= b << 8
        for _ in range(8):
            crc = ((crc << 1) ^ 0x1021) & 0xFFFF if crc & 0x8000 else (crc << 1) & 0xFFFF
    return crc


def forged_status(seq: int, key: bytes) -> bytes:
    data = struct.pack(">IHHH", 999_999_999, 1, 2, 3)  # a fake STATUS with an absurd uptime
    apid = 0x02
    header = struct.pack(">HHH", apid & 0x07FF, 0xC000 | (seq & 0x3FFF), len(data) + 16 - 1)
    tag = hmac.new(key, header + data, hashlib.sha256).digest()[:16]
    body = header + data + tag
    crc = crc16_ccitt(bytes([len(body)]) + body)
    return bytes([0x7E, len(body)]) + body + struct.pack(">H", crc) + bytes([0x7F])


def main() -> None:
    host = sys.argv[1] if len(sys.argv) > 1 else "localhost"
    port = int(sys.argv[2]) if len(sys.argv) > 2 else 12348
    frame = forged_status(seq=1000, key=b"attacker-guessed-key")
    with socket.create_connection((host, port), timeout=5) as s:
        s.sendall(frame)
    print(f"sent {len(frame)}-byte forged STATUS frame to {host}:{port}: {frame.hex()}")


if __name__ == "__main__":
    main()
