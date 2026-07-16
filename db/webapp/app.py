#!/usr/bin/env python3
"""Live web dashboard for the telemetry database.

    python db/webapp/app.py
    open http://localhost:5050

A small Flask app: one JSON endpoint (/api/live) the frontend polls every
2 seconds, and a static page that renders it. No build step, no external
JS/CSS dependencies -- the point is a live view of what's actually in
Postgres right now, not a separate analytics product.
"""
import datetime
import os

import psycopg2
import psycopg2.extras
from flask import Flask, jsonify, render_template

DATABASE_URL = os.environ.get(
    "DATABASE_URL", "postgresql://gateway:gateway@localhost:5432/telemetry_gateway"
)
WEB_PORT = int(os.environ.get("WEB_PORT", "5050"))
STALE_AFTER_SECONDS = 15  # no frame in this long -> device shown as disconnected

app = Flask(__name__)


def get_connection():
    return psycopg2.connect(DATABASE_URL, cursor_factory=psycopg2.extras.RealDictCursor)


def jsonable(value):
    """Recursively convert psycopg2 RealDictRow / datetime values into
    plain JSON-serializable types. jsonify() doesn't take a `default=`
    hook the way json.dumps() does, so this runs before jsonify() instead."""
    if isinstance(value, dict):
        return {k: jsonable(v) for k, v in value.items()}
    if isinstance(value, list):
        return [jsonable(v) for v in value]
    if isinstance(value, (datetime.datetime, datetime.date)):
        return value.isoformat()
    return value


@app.route("/")
def index():
    return render_template("index.html")


@app.route("/api/live")
def live():
    conn = get_connection()
    try:
        with conn.cursor() as cur:
            cur.execute("SELECT id, label, first_seen_at, last_seen_at FROM devices ORDER BY id")
            devices = cur.fetchall()

            cur.execute("""
                SELECT pt.name AS frame_type, COUNT(*) AS frame_count
                FROM frames f JOIN packet_types pt ON pt.code = f.type_code
                GROUP BY pt.name ORDER BY frame_count DESC
            """)
            frame_types = cur.fetchall()

            cur.execute("SELECT COUNT(*) AS total, COUNT(*) FILTER (WHERE NOT checksum_valid) AS bad FROM frames")
            checksum_row = cur.fetchone()

            cur.execute("""
                SELECT id, device_id, received_at, uptime_ms, tx_frames, rx_frames, err_frames, checksum_valid
                FROM view_status_frames ORDER BY received_at DESC LIMIT 50
            """)
            status_history = cur.fetchall()

            cur.execute("""
                SELECT f.id, pt.name AS frame_type, f.len, f.checksum_valid, f.received_at
                FROM frames f JOIN packet_types pt ON pt.code = f.type_code
                ORDER BY f.received_at DESC LIMIT 15
            """)
            recent_frames = cur.fetchall()

            cur.execute("""
                WITH with_prior AS (
                    SELECT received_at, uptime_ms,
                           LAG(uptime_ms) OVER (ORDER BY received_at) AS prior_uptime_ms,
                           LAG(received_at) OVER (ORDER BY received_at) AS prior_received_at
                    FROM view_status_frames
                )
                SELECT received_at, uptime_ms, prior_uptime_ms, prior_received_at
                FROM with_prior
                WHERE uptime_ms < prior_uptime_ms
                ORDER BY received_at DESC
                LIMIT 10
            """)
            reboots = cur.fetchall()
    finally:
        conn.close()

    total = checksum_row["total"] or 0
    bad = checksum_row["bad"] or 0
    latest_status = status_history[0] if status_history else None
    device = devices[0] if devices else None

    connected = False
    if device and device["last_seen_at"]:
        now = datetime.datetime.now(datetime.timezone.utc)
        age = (now - device["last_seen_at"]).total_seconds()
        connected = age <= STALE_AFTER_SECONDS

    payload = {
        "device": device,
        "connected": connected,
        "totals": {
            "total_frames": total,
            "bad_checksums": bad,
            "checksum_failure_pct": round(100.0 * bad / total, 2) if total else 0,
        },
        "frame_types": frame_types,
        "latest_status": latest_status,
        "uptime_history": list(reversed(status_history)),
        "recent_frames": recent_frames,
        "reboots": reboots,
    }
    return jsonify(jsonable(payload))


if __name__ == "__main__":
    app.run(host="0.0.0.0", port=WEB_PORT, debug=False)
