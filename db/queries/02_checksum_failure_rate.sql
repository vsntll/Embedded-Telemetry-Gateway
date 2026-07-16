-- Checksum failure rate, overall and by frame type. In a real serial link
-- (not the simulated TCP path used here) this is the number that actually
-- matters — a nonzero rate on a wired UART points at a framing or timing
-- bug worth chasing, not just noise.

SELECT
    'ALL' AS frame_type,
    COUNT(*) AS total_frames,
    COUNT(*) FILTER (WHERE NOT checksum_valid) AS bad_checksums,
    ROUND(100.0 * COUNT(*) FILTER (WHERE NOT checksum_valid) / COUNT(*), 2) AS bad_checksum_pct
FROM frames

UNION ALL

SELECT
    pt.name,
    COUNT(*),
    COUNT(*) FILTER (WHERE NOT f.checksum_valid),
    ROUND(100.0 * COUNT(*) FILTER (WHERE NOT f.checksum_valid) / COUNT(*), 2)
FROM frames f
JOIN packet_types pt ON pt.code = f.type_code
GROUP BY pt.name
ORDER BY bad_checksum_pct DESC;
