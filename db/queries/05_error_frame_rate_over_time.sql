-- err_frames in a STATUS payload is a cumulative counter, not a per-sample
-- rate. This turns it into one: how many NEW errors happened between each
-- pair of consecutive STATUS samples. A reboot resets the counter to 0, so
-- a negative delta is excluded rather than reported as a (wrong) negative
-- error count -- see 04_reboot_detection.sql for finding those resets
-- directly.
-- Concepts: LAG() again, this time turning a running counter into a delta.

WITH with_prior AS (
    SELECT
        received_at,
        err_frames,
        LAG(err_frames) OVER (ORDER BY received_at) AS prior_err_frames
    FROM view_status_frames
)
SELECT
    received_at,
    err_frames,
    err_frames - prior_err_frames AS new_errors_since_last_sample
FROM with_prior
WHERE prior_err_frames IS NOT NULL
  AND err_frames >= prior_err_frames
ORDER BY received_at;
