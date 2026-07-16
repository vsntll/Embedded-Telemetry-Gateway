#!/usr/bin/env python3
"""Reads the same binary telemetry stream log_parser.exe does, and persists
every frame to Postgres instead of (or alongside) printing it:

    tcp_client.exe 127.0.0.1 12346 | python host/ingest_telemetry.py

Frame format and checksum algorithm are identical to packet.c / log_parser.c
-- see docs/protocol.md. This is a second, independent implementation of
the same state machine, in Python instead of C, so if the two ever
disagree about a frame it's worth finding out why rather than trusting
either one blindly.

Requires psycopg2 (pip install -r db/requirements.txt) and DATABASE_URL
(defaults to the value docker-compose.yml sets up).
"""
import os
import sys

import psycopg2

DATABASE_URL = os.environ.get(
    "DATABASE_URL", "postgresql://gateway:gateway@localhost:5432/telemetry_gateway"
)
DEVICE_LABEL = os.environ.get("DEVICE_LABEL", "renode-gateway-1")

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


def main():
    conn = psycopg2.connect(DATABASE_URL)
    device_id = get_or_create_device(conn, DEVICE_LABEL)
    print(f"ingest_telemetry: writing to {DATABASE_URL} as device "
          f"'{DEVICE_LABEL}' (id={device_id})", file=sys.stderr)

    state = STATE_SOF
    length = 0
    ptype = 0
    payload = bytearray()
    running_checksum = 0
    checksum_declared = 0
    total = 0
    bad = 0

    stdin = sys.stdin.buffer
    while True:
        chunk = stdin.read(1)
        if not chunk:
            break
        byte = chunk[0]

        if state == STATE_SOF:
            if byte == PACKET_SOF:
                length = 0
                ptype = 0
                payload = bytearray()
                running_checksum = 0
                state = STATE_LEN

        elif state == STATE_LEN:
            if byte <= MAX_PAYLOAD_SIZE:
                length = byte
                running_checksum = (running_checksum + byte) & 0xFF
                state = STATE_TYPE
            else:
                state = STATE_SOF

        elif state == STATE_TYPE:
            ptype = byte
            running_checksum = (running_checksum + byte) & 0xFF
            state = STATE_PAYLOAD if length > 0 else STATE_CHECKSUM

        elif state == STATE_PAYLOAD:
            payload.append(byte)
            running_checksum = (running_checksum + byte) & 0xFF
            if len(payload) >= length:
                state = STATE_CHECKSUM

        elif state == STATE_CHECKSUM:
            checksum_declared = byte
            state = STATE_EOF

        elif state == STATE_EOF:
            if byte == PACKET_EOF:
                total += 1
                valid = checksum_declared == running_checksum
                if not valid:
                    bad += 1
                insert_frame(conn, device_id, ptype, length, payload, checksum_declared, running_checksum)
                name = TYPE_NAMES.get(ptype, f"0x{ptype:02X}")
                print(f"  frame #{total}: type={name} len={length} "
                      f"checksum={'OK' if valid else 'FAIL'}", file=sys.stderr)
            state = STATE_SOF

    print(f"ingest_telemetry: {total} frames written, {bad} checksum failures", file=sys.stderr)
    conn.close()


if __name__ == "__main__":
    main()
