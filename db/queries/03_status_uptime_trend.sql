-- Uptime as reported in each STATUS frame, in order. Decoded on the fly by
-- view_status_frames (see db/views.sql) straight from the raw payload
-- bytes -- nothing here was pre-decoded at ingest time.

SELECT
    received_at,
    uptime_ms,
    tx_frames,
    rx_frames,
    err_frames,
    checksum_valid
FROM view_status_frames
ORDER BY received_at;
