#!/usr/bin/env python3
"""Connects directly to tcp_bridge.exe and persists every telemetry frame
to Postgres:

    python host/ingest_telemetry.py [host] [port]
    python host/ingest_telemetry.py                 # defaults to 127.0.0.1 12346

Frame format and checksum algorithm are identical to packet.c / log_parser.c
-- see docs/protocol.md. This is a second, independent implementation of
the same state machine, in Python instead of C, so if the two ever
disagree about a frame it's worth finding out why rather than trusting
either one blindly.

Note on why this connects directly instead of piping through
tcp_client.exe (tcp_client.exe 127.0.0.1 12346 | ingest_telemetry.py, which
is how log_parser.exe is normally driven): tcp_client.exe's interactive
mode only reads from its socket in response to a line typed on stdin (see
tcp_client.c's fgets()-gated loop) -- with no human typing into it, it
never calls recv() at all, and the automatic 5-second STATUS frames just
sit unread. That's fine for a human watching a terminal, but wrong for an
unattended ingester meant to run continuously in the background, so this
talks to the bridge itself instead. It also means unattended background
retries are built in, matching tcp_bridge.c's own "retry every 2 seconds"
behavior against Renode.

Requires psycopg2 (pip install -r db/requirements.txt) and DATABASE_URL
(defaults to the value docker-compose.yml sets up).
"""
import socket
import sys
import time
import os

import psycopg2

DATABASE_URL = os.environ.get(
    "DATABASE_URL", "postgresql://gateway:gateway@localhost:5432/telemetry_gateway"
)
DEVICE_LABEL = os.environ.get("DEVICE_LABEL", "renode-gateway-1")

DEFAULT_HOST = "127.0.0.1"
DEFAULT_PORT = 12346
RECONNECT_DELAY_SECONDS = 2

PACKET_SOF = 0x7E
PACKET_EOF = 0x7F
MAX_PAYLOAD_SIZE = 64
TYPE_NAMES = {1: "PING", 2: "STATUS", 3: "SPI_DATA", 4: "ERROR", 5: "COMMAND"}

STATE_SOF, STATE_LEN, STATE_TYPE, STATE_PAYLOAD, STATE_CHECKSUM, STATE_EOF = range(6)


def get_or_create_device(conn, label):
    with conn.cursor() as cur:
        cur.execute("SELECT id FROM devices WHERE label = %s", (label,))
        row = cur.fetchone()
        if row:
            return row[0]
        cur.execute("INSERT INTO devices (label) VALUES (%s) RETURNING id", (label,))
        device_id = cur.fetchone()[0]
    conn.commit()
    return device_id


def insert_frame(conn, device_id, type_code, length, payload, checksum_declared, checksum_computed):
    with conn.cursor() as cur:
        cur.execute(
            """
            INSERT INTO frames (device_id, type_code, len, payload, checksum_declared,
                                 checksum_computed, checksum_valid)
            VALUES (%s, %s, %s, %s, %s, %s, %s)
            """,
            (device_id, type_code, length, psycopg2.Binary(bytes(payload)),
             checksum_declared, checksum_computed, checksum_declared == checksum_computed),
        )
    conn.commit()


class FrameParser:
    """The same SOF/LEN/TYPE/PAYLOAD/CHECKSUM/EOF state machine as
    log_parser.c and packet.c, fed one byte at a time. feed() returns a
    completed (type, length, payload, checksum_declared, checksum_computed)
    tuple once a full frame has been received, or None otherwise -- so the
    caller doesn't care whether bytes are arriving from stdin, a socket, or
    anywhere else."""

    def __init__(self):
        self.state = STATE_SOF
        self.length = 0
        self.ptype = 0
        self.payload = bytearray()
        self.running_checksum = 0
        self.checksum_declared = 0

    def feed(self, byte):
        if self.state == STATE_SOF:
            if byte == PACKET_SOF:
                self.length = 0
                self.ptype = 0
                self.payload = bytearray()
                self.running_checksum = 0
                self.state = STATE_LEN

        elif self.state == STATE_LEN:
            if byte <= MAX_PAYLOAD_SIZE:
                self.length = byte
                self.running_checksum = (self.running_checksum + byte) & 0xFF
                self.state = STATE_TYPE
            else:
                self.state = STATE_SOF

        elif self.state == STATE_TYPE:
            self.ptype = byte
            self.running_checksum = (self.running_checksum + byte) & 0xFF
            self.state = STATE_PAYLOAD if self.length > 0 else STATE_CHECKSUM

        elif self.state == STATE_PAYLOAD:
            self.payload.append(byte)
            self.running_checksum = (self.running_checksum + byte) & 0xFF
            if len(self.payload) >= self.length:
                self.state = STATE_CHECKSUM

        elif self.state == STATE_CHECKSUM:
            self.checksum_declared = byte
            self.state = STATE_EOF

        elif self.state == STATE_EOF:
            self.state = STATE_SOF
            if byte == PACKET_EOF:
                return (self.ptype, self.length, bytes(self.payload),
                        self.checksum_declared, self.running_checksum)
        return None


def run_connection(sock, conn, device_id, counters):
    parser = FrameParser()
    sock.settimeout(1.0)
    while True:
        try:
            chunk = sock.recv(4096)
        except socket.timeout:
            continue
        if not chunk:
            print("ingest_telemetry: bridge closed the connection", file=sys.stderr)
            return
        for byte in chunk:
            frame = parser.feed(byte)
            if frame is None:
                continue
            ptype, length, payload, declared, computed = frame
            counters["total"] += 1
            valid = declared == computed
            if not valid:
                counters["bad"] += 1
            insert_frame(conn, device_id, ptype, length, payload, declared, computed)
            name = TYPE_NAMES.get(ptype, f"0x{ptype:02X}")
            print(f"  frame #{counters['total']}: type={name} len={length} "
                  f"checksum={'OK' if valid else 'FAIL'}", file=sys.stderr)


def main():
    host = sys.argv[1] if len(sys.argv) >= 2 else DEFAULT_HOST
    port = int(sys.argv[2]) if len(sys.argv) >= 3 else DEFAULT_PORT

    conn = psycopg2.connect(DATABASE_URL)
    device_id = get_or_create_device(conn, DEVICE_LABEL)
    print(f"ingest_telemetry: writing to {DATABASE_URL} as device "
          f"'{DEVICE_LABEL}' (id={device_id})", file=sys.stderr)

    counters = {"total": 0, "bad": 0}
    try:
        while True:
            print(f"ingest_telemetry: connecting to {host}:{port} ...", file=sys.stderr)
            try:
                with socket.create_connection((host, port), timeout=5) as sock:
                    print(f"ingest_telemetry: connected to {host}:{port}", file=sys.stderr)
                    run_connection(sock, conn, device_id, counters)
            except (ConnectionRefusedError, OSError) as exc:
                print(f"ingest_telemetry: connection failed ({exc}), "
                      f"retrying in {RECONNECT_DELAY_SECONDS}s", file=sys.stderr)
            time.sleep(RECONNECT_DELAY_SECONDS)
    except KeyboardInterrupt:
        pass
    finally:
        print(f"ingest_telemetry: {counters['total']} frames written, "
              f"{counters['bad']} checksum failures", file=sys.stderr)
        conn.close()


if __name__ == "__main__":
    main()
