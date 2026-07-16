# Telemetry Persistence Layer

Everything upstream of this is unchanged: firmware, Renode, `tcp_bridge`,
`tcp_client` all work exactly as documented in the root `README.md` and
`docs/`. This just gives the byte stream `log_parser.exe` already knows how
to decode somewhere durable to land — a small Postgres database — instead
of only ever being printed to a terminal.

## What's here

```
docker-compose.yml     Postgres 16, one command to stand up
schema.sql              devices, packet_types (seeded from docs/protocol.md),
                         frames (raw captured frames, valid checksum or not)
triggers.sql             devices.first_seen_at / last_seen_at maintained
                         incrementally as frames land
views.sql                view_status_frames: decodes STATUS payloads in SQL
queries/                 5 queries: frame-type distribution, checksum
                         failure rate, uptime trend, reboot detection,
                         error-rate-over-time
scripts/run_integrity_tests.py   5 data-integrity checks
webapp/app.py             Live dashboard — Flask JSON API + a self-contained
                          polling frontend (see "Live dashboard" below)
requirements.txt         psycopg2-binary, Flask, for the ingester/webapp/test script
```

`host/ingest_telemetry.py` (in the existing `host/` directory, alongside
`tcp_bridge.c`/`tcp_client.c`/`log_parser.c`) is the other half of this: a
second, independent implementation of `log_parser.c`'s frame-parsing state
machine, in Python, that writes each frame to `frames` instead of (or
alongside) printing it.

## How it fits into the existing pipeline

The root README's "Watching the telemetry" section pipes the bridge's
output through `log_parser.exe`:

```bash
./tcp_client.exe 127.0.0.1 12346 | ./log_parser.exe
```

`ingest_telemetry.py` connects to the bridge **directly** instead of being
piped through `tcp_client.exe` — deliberately, not just for convenience.
From the repo root:

```bash
python host/ingest_telemetry.py            # defaults to 127.0.0.1 12346
python host/ingest_telemetry.py HOST PORT  # or specify explicitly
```

**Why not pipe through `tcp_client.exe` like `log_parser.exe` does:**
verified by actually running it — `tcp_client.exe`'s interactive mode only
calls `recv()` in response to a line typed on stdin (see `tcp_client.c`'s
`fgets()`-gated loop). With nothing typed — exactly the unattended
situation an ingester runs in — it never reads the socket at all, and the
automatic 5-second STATUS frames just sit unread; `total packets: 0`, no
error, nothing to indicate why. That's a pre-existing quirk in
`tcp_client.c` itself (fine for a human watching a terminal and typing
`status` now and then, wrong for anything unattended), not something this
persistence layer should route data through. `ingest_telemetry.py` opens
its own socket instead, with the same "retry every 2 seconds" reconnect
behavior `tcp_bridge.c` already uses against Renode, so it can be left
running as a long-lived background process the same way the bridge is.

## Running it

All commands below assume the repo root as the working directory.

```bash
# 1. Start Postgres 16 in Docker
docker compose -f db/docker-compose.yml up -d

# 2. Build the schema
docker compose -f db/docker-compose.yml exec -T postgres psql -U gateway -d telemetry_gateway < db/schema.sql
docker compose -f db/docker-compose.yml exec -T postgres psql -U gateway -d telemetry_gateway < db/triggers.sql
docker compose -f db/docker-compose.yml exec -T postgres psql -U gateway -d telemetry_gateway < db/views.sql

# 3. With Renode + tcp_bridge already running (see root README), ingest telemetry:
pip install -r db/requirements.txt
python host/ingest_telemetry.py

# 4. Let it run for a while (STATUS frames arrive periodically), then query it
docker compose -f db/docker-compose.yml exec -T postgres psql -U gateway -d telemetry_gateway < db/queries/03_status_uptime_trend.sql

# 5. (optional) verify the data is internally consistent
python db/scripts/run_integrity_tests.py

# 6. (optional) watch it live in a browser
python db/webapp/app.py
# then open http://localhost:5050
```

`DATABASE_URL` (both `ingest_telemetry.py` and `run_integrity_tests.py`)
defaults to `postgresql://gateway:gateway@localhost:5432/telemetry_gateway`,
matching `docker-compose.yml`.

**Port note:** this maps Postgres to `5432` on the host, the default. If
you're running another Postgres-in-Docker project at the same time (on
this machine, `qt/sql`'s fleet-telemetry project does exactly this), only
one can bind `5432` — stop the other one first, or change the port mapping
in `docker-compose.yml`.

## Why a separate schema instead of reusing `qt/sql`'s fleet database

`qt/sql` models a fleet of hundreds of *simulated* devices with synthetic
history (firmware OTA campaigns, maintenance tickets, regions) — none of
which this project has or needs. This gateway is one real (simulated
Cortex-M4) device emitting one real, fully-specified binary protocol.
Reusing the fleet schema here would mean forcing real data into tables
built for fictional data shaped nothing like it. The schema here is
purpose-built for what `docs/protocol.md` actually defines — same
`triggers.sql`/`views.sql`/tiered-`queries/`/integrity-test structure as
that project, applied to the real thing instead.

## Live dashboard

```bash
pip install -r db/requirements.txt
python db/webapp/app.py
# open http://localhost:5050
```

A small Flask app (`db/webapp/app.py`): one JSON endpoint (`/api/live`)
that the page polls every 2 seconds, and a self-contained frontend
(`db/webapp/templates/index.html` — no build step, no CDN, no JS
framework) that renders it. Shown live:

- connection status (green dot = a frame arrived in the last 15s)
- the latest decoded STATUS values as stat tiles (uptime, tx/rx/err frames)
- an uptime-trend line chart, hand-drawn SVG, decoded straight from
  `view_status_frames` — hover a point for its exact values
- reboots detected (same logic as `queries/04_reboot_detection.sql`)
- the 15 most recent frames, with checksum-valid/-invalid badges

It's read-only and safe to leave running alongside `ingest_telemetry.py` —
querying, not writing. `WEB_PORT` (default `5050`) and `DATABASE_URL`
are both overridable via environment variables.

## Checksum verified twice, independently

`checksum_computed` is computed by `ingest_telemetry.py` while parsing the
byte stream (the same running-sum algorithm as `packet.c`/`log_parser.c`).
`run_integrity_tests.py`'s second check recomputes it a *third* time,
straight from the stored `payload` bytes in SQL using `get_byte()` and
`generate_series()`, and confirms it agrees with `checksum_declared` and
`checksum_valid`. If the Python ingester and the SQL recomputation ever
disagreed, that would mean the stored payload itself is wrong — not just a
logic bug in one parser.
