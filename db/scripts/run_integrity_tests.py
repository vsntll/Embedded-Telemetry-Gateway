#!/usr/bin/env python3
"""Data-integrity checks for the telemetry persistence layer. Each check is
a query that returns the OFFENDING rows (empty result = pass). Run after
some frames have been ingested via host/ingest_telemetry.py.
"""
import os
import sys

import psycopg2

DATABASE_URL = os.environ.get(
    "DATABASE_URL", "postgresql://gateway:gateway@localhost:5432/telemetry_gateway"
)

CHECKS = [
    (
        "frames.len matches the actual stored payload length",
        "SELECT id FROM frames WHERE octet_length(payload) != len",
    ),
    (
        "frames.checksum_valid agrees with checksum_declared = checksum_computed "
        "(recomputed independently in SQL from the stored payload, not trusted "
        "from the ingester's own flag)",
        """
        SELECT id FROM frames
        WHERE checksum_valid != (
            checksum_declared = (
                (type_code + len + COALESCE((
                    SELECT SUM(get_byte(payload, i))
                    FROM generate_series(0, len - 1) AS i
                ), 0)) % 256
            )
        )
        """,
    ),
    (
        "STATUS frames (type_code=2) always carry exactly the documented "
        "10-byte payload",
        "SELECT id FROM frames WHERE type_code = 2 AND len != 10",
    ),
    (
        "devices.last_seen_at matches MAX(frames.received_at) "
        "(verifies trg_frame_touches_device)",
        """
        SELECT d.id
        FROM devices d
        LEFT JOIN (
            SELECT device_id, MAX(received_at) AS max_received_at
            FROM frames GROUP BY device_id
        ) f ON f.device_id = d.id
        WHERE d.last_seen_at IS DISTINCT FROM f.max_received_at
        """,
    ),
    (
        "every frame's type_code is a known packet type",
        "SELECT f.id FROM frames f LEFT JOIN packet_types pt ON pt.code = f.type_code "
        "WHERE pt.code IS NULL",
    ),
]


def main():
    conn = psycopg2.connect(DATABASE_URL)
    conn.set_session(readonly=True)
    failures = 0

    with conn.cursor() as cur:
        for name, query in CHECKS:
            cur.execute(query)
            rows = cur.fetchall()
            if rows:
                print(f"FAIL  {name}  ({len(rows)} offending row(s))")
                failures += 1
            else:
                print(f"PASS  {name}")

    conn.close()
    total = len(CHECKS)
    print(f"\n{total - failures}/{total} checks passed")
    sys.exit(1 if failures else 0)


if __name__ == "__main__":
    main()
