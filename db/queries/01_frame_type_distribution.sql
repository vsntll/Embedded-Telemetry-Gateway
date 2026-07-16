-- What kinds of frames has the gateway actually sent, and how many of
-- each? STATUS should dominate (automatic every 5s); anything else came
-- from a manual `send_frame` in the UART shell.

SELECT
    pt.name AS frame_type,
    COUNT(*) AS frame_count,
    MIN(f.received_at) AS first_seen,
    MAX(f.received_at) AS last_seen
FROM frames f
JOIN packet_types pt ON pt.code = f.type_code
GROUP BY pt.name
ORDER BY frame_count DESC;
