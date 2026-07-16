-- Telemetry persistence layer — views
--
-- view_status_frames decodes STATUS (type_code=2) payloads in SQL. This is
-- the same decode docs/protocol.md already documents in C:
--
--   uint32_t uptime = (p[0]<<24)|(p[1]<<16)|(p[2]<<8)|p[3];
--   uint16_t tx  = (p[4]<<8)|p[5];
--   uint16_t rx  = (p[6]<<8)|p[7];
--   uint16_t err = (p[8]<<8)|p[9];
--
-- ...expressed with Postgres's get_byte() instead of C pointer arithmetic.
-- The tradeoff worth knowing: decoding here means every query against this
-- view re-decodes the payload from raw bytes on the fly, rather than
-- storing already-decoded columns (see optimization_notes.md's discussion
-- of whether that ever needs to change).

CREATE VIEW view_status_frames AS
SELECT
    f.id,
    f.device_id,
    f.received_at,
    f.checksum_valid,
    (
        (get_byte(f.payload, 0)::BIGINT << 24) |
        (get_byte(f.payload, 1)::BIGINT << 16) |
        (get_byte(f.payload, 2)::BIGINT << 8)  |
         get_byte(f.payload, 3)::BIGINT
    ) AS uptime_ms,
    ((get_byte(f.payload, 4)::INT << 8) | get_byte(f.payload, 5)::INT) AS tx_frames,
    ((get_byte(f.payload, 6)::INT << 8) | get_byte(f.payload, 7)::INT) AS rx_frames,
    ((get_byte(f.payload, 8)::INT << 8) | get_byte(f.payload, 9)::INT) AS err_frames
FROM frames f
WHERE f.type_code = 2  -- STATUS
  AND f.len >= 10;
