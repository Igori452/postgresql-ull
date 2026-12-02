\timing on

SET max_parallel_workers_per_gather = 0;

SET enable_indexscan = off;
SET enable_bitmapscan = off;
SET enable_indexonlyscan = off;

-- Опорная точка времени (при необходимости замените на '2026-10-31 23:59:59+03' или оставьте NOW())
\set ref_time 'NOW()'

-- 30 дней
EXPLAIN (ANALYZE, BUFFERS, TIMING)
SELECT ultra_log_log(user_id::bigint) AS unique_users_30d
FROM user_logs
WHERE viewed_at >= (:ref_time - INTERVAL '30 days')::timestamptz
  AND viewed_at <= (:ref_time)::timestamptz;

SELECT ultra_log_log(user_id::bigint) AS unique_users_30d
FROM user_logs
WHERE viewed_at >= (:ref_time - INTERVAL '30 days')::timestamptz
  AND viewed_at <= (:ref_time)::timestamptz;

-- 0.3 года (90 дней)
EXPLAIN (ANALYZE, BUFFERS, TIMING)
SELECT ultra_log_log(user_id::bigint) AS unique_users_90d
FROM user_logs
WHERE viewed_at >= (:ref_time - INTERVAL '90 days')::timestamptz
  AND viewed_at <= (:ref_time)::timestamptz;

SELECT ultra_log_log(user_id::bigint) AS unique_users_90d
FROM user_logs
WHERE viewed_at >= (:ref_time - INTERVAL '90 days')::timestamptz
  AND viewed_at <= (:ref_time)::timestamptz;

-- 0.7 года (200 дней)
EXPLAIN (ANALYZE, BUFFERS, TIMING)
SELECT ultra_log_log(user_id::bigint) AS unique_users_200d
FROM user_logs
WHERE viewed_at >= (:ref_time - INTERVAL '200 days')::timestamptz
  AND viewed_at <= (:ref_time)::timestamptz;

SELECT ultra_log_log(user_id::bigint) AS unique_users_200d
FROM user_logs
WHERE viewed_at >= (:ref_time - INTERVAL '200 days')::timestamptz
  AND viewed_at <= (:ref_time)::timestamptz;

-- последние полгода (окно 190 дней, заканчивающееся 180 дней назад)
EXPLAIN (ANALYZE, BUFFERS, TIMING)
SELECT ultra_log_log(user_id::bigint) AS unique_users_180d_ending_180d_ago
FROM user_logs
WHERE viewed_at >= (:ref_time - INTERVAL '370 days')::timestamptz
  AND viewed_at <= (:ref_time - INTERVAL '180 days')::timestamptz;

SELECT ultra_log_log(user_id::bigint) AS unique_users_180d_ending_180d_ago
FROM user_logs
WHERE viewed_at >= (:ref_time - INTERVAL '370 days')::timestamptz
  AND viewed_at <= (:ref_time - INTERVAL '180 days')::timestamptz;