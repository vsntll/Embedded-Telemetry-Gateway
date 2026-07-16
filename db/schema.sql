-- Telemetry persistence layer — schema
--
-- Everything upstream of this (firmware, tcp_bridge, tcp_client, log_parser)
-- is unchanged. This just gives the byte stream host/ingest_telemetry.py
-- already knows how to parse (see docs/protocol.md) somewhere durable to
-- land, instead of only ever being printed to a terminal by log_parser.exe.
--
-- Load order: schema.sql -> triggers.sql -> views.sql
-- (packet_types is real reference data straight out of docs/protocol.md's
-- Message Types table, seeded here — not generated/fake data, so it's
-- part of the schema file rather than a separate seed step.)

CREATE TABLE devices (
    id             SERIAL PRIMARY KEY,
    label          TEXT NOT NULL UNIQUE,
    first_seen_at  TIMESTAMPTZ,
    last_seen_at   TIMESTAMPTZ
);

CREATE TABLE packet_types (
    code         SMALLINT PRIMARY KEY,
    name         TEXT NOT NULL UNIQUE,
    direction    TEXT NOT NULL CHECK (direction IN ('host_to_device', 'device_to_host', 'both')),
    description  TEXT NOT NULL
);

INSERT INTO packet_types (code, name, direction, description) VALUES
    (1, 'PING',     'both',           'Heartbeat or round-trip test'),
    (2, 'STATUS',   'device_to_host', 'Uptime and frame counter snapshot'),
    (3, 'SPI_DATA', 'device_to_host', 'Raw bytes read from SPI flash'),
    (4, 'ERROR',    'device_to_host', 'Error condition notification'),
    (5, 'COMMAND',  'host_to_device', 'Generic command payload');

-- One row per frame the ingester observed on the wire, valid checksum or
-- not. Bad-checksum frames are logged rather than dropped, the same
-- philosophy log_parser.c already has (it prints "[FAIL]" instead of
-- discarding) — a checksum failure is itself a diagnostic signal.
CREATE TABLE frames (
    id                  BIGSERIAL PRIMARY KEY,
    device_id           INTEGER NOT NULL REFERENCES devices(id),
    received_at         TIMESTAMPTZ NOT NULL DEFAULT now(),
    type_code           SMALLINT NOT NULL REFERENCES packet_types(code),
    len                 SMALLINT NOT NULL CHECK (len BETWEEN 0 AND 64),
    payload             BYTEA NOT NULL,
    checksum_declared   SMALLINT NOT NULL,
    checksum_computed   SMALLINT NOT NULL,
    checksum_valid      BOOLEAN NOT NULL,
    CHECK (octet_length(payload) = len)
);

CREATE INDEX idx_frames_device_time ON frames(device_id, received_at);
CREATE INDEX idx_frames_type ON frames(type_code);
