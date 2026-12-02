\timing on

SET max_parallel_workers_per_gather = 0;
SET enable_indexscan = off;
SET enable_bitmapscan = off;
SET enable_indexonlyscan = off;

\set ref_time 'NOW()'

-- Запросы для датасета в 200 млн за 3 года

-- 0.5 года (180 дней)
EXPLAIN (ANALYZE, BUFFERS, TIMING)
SELECT ultra_log_log(user_id::bigint) AS unique_users_180d
FROM user_logs
WHERE viewed_at >= (:ref_time - INTERVAL '180 days')::timestamptz
  AND viewed_at <= (:ref_time)::timestamptz;

SELECT ultra_log_log(user_id::bigint) AS unique_users_180d
FROM user_logs
WHERE viewed_at >= (:ref_time - INTERVAL '180 days')::timestamptz
  AND viewed_at <= (:ref_time)::timestamptz;

-- 1 год (365 дней)
EXPLAIN (ANALYZE, BUFFERS, TIMING)
SELECT ultra_log_log(user_id::bigint) AS unique_users_365d
FROM user_logs
WHERE viewed_at >= (:ref_time - INTERVAL '365 days')::timestamptz
  AND viewed_at <= (:ref_time)::timestamptz;

SELECT ultra_log_log(user_id::bigint) AS unique_users_365d
FROM user_logs
WHERE viewed_at >= (:ref_time - INTERVAL '365 days')::timestamptz
  AND viewed_at <= (:ref_time)::timestamptz;

-- 2 года (730 дней)
EXPLAIN (ANALYZE, BUFFERS, TIMING)
SELECT ultra_log_log(user_id::bigint) AS unique_users_730d
FROM user_logs
WHERE viewed_at >= (:ref_time - INTERVAL '730 days')::timestamptz
  AND viewed_at <= (:ref_time)::timestamptz;

SELECT ultra_log_log(user_id::bigint) AS unique_users_730d
FROM user_logs
WHERE viewed_at >= (:ref_time - INTERVAL '730 days')::timestamptz
  AND viewed_at <= (:ref_time)::timestamptz;

-- 2 года (730 дней), закончившихся 1 год назад
EXPLAIN (ANALYZE, BUFFERS, TIMING)
SELECT ultra_log_log(user_id::bigint) AS unique_users_730d_ending_1y_ago
FROM user_logs
WHERE viewed_at >= (:ref_time - INTERVAL '1095 days')::timestamptz
  AND viewed_at <= (:ref_time - INTERVAL '365 days')::timestamptz;

SELECT ultra_log_log(user_id::bigint) AS unique_users_730d_ending_1y_ago
FROM user_logs
WHERE viewed_at >= (:ref_time - INTERVAL '1095 days')::timestamptz
  AND viewed_at <= (:ref_time - INTERVAL '365 days')::timestamptz;
