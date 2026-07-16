-- uptime_ms should climb monotonically between STATUS frames -- Renode
-- doesn't sleep or clock-skip. A STATUS frame whose uptime is LOWER than
-- the one before it means the firmware actually reset (machine Reset,
-- a watchdog, a crash) between those two samples.
-- Concepts: window function LAG() to compare each row to the one before it.

WITH with_prior AS (
    SELECT
        received_at,
        uptime_ms,
        LAG(uptime_ms) OVER (ORDER BY received_at) AS prior_uptime_ms,
        LAG(received_at) OVER (ORDER BY received_at) AS prior_received_at
    FROM view_status_frames
)
SELECT *
FROM with_prior
WHERE uptime_ms < prior_uptime_ms
ORDER BY received_at;
