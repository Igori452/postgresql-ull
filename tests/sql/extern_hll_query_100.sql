\timing on

SET max_parallel_workers_per_gather = 0;

SET enable_indexscan = off;
SET enable_bitmapscan = off;
SET enable_indexonlyscan = off;

/*
-- Построение таблицы суточной агрегации
DROP TABLE IF EXISTS daily_uniques;
CREATE TABLE daily_uniques AS
SELECT viewed_at::date AS day,
       hll_add_agg(hll_hash_bigint(user_id::bigint), 12) AS users_hll
FROM user_logs
GROUP BY 1;
SELECT pg_size_pretty(pg_total_relation_size('daily_uniques')) AS daily_uniques_size;


-- 30 дней — запрос к агрегации
EXPLAIN (ANALYZE, BUFFERS, TIMING)
SELECT hll_cardinality(hll_union_agg(users_hll))
FROM daily_uniques
WHERE day BETWEEN (NOW() - INTERVAL '30 days')::date AND NOW()::date;

SELECT hll_cardinality(hll_union_agg(users_hll))
FROM daily_uniques
WHERE day BETWEEN (NOW() - INTERVAL '30 days')::date AND NOW()::date;


-- 0.3 года — запрос к агрегации
EXPLAIN (ANALYZE, BUFFERS, TIMING)
SELECT hll_cardinality(hll_union_agg(users_hll))
FROM daily_uniques
WHERE day BETWEEN (NOW() - INTERVAL '90 days')::date AND NOW()::date;

SELECT hll_cardinality(hll_union_agg(users_hll))
FROM daily_uniques
WHERE day BETWEEN (NOW() - INTERVAL '90 days')::date AND NOW()::date;


-- 0.7 года — запрос к агрегации
EXPLAIN (ANALYZE, BUFFERS, TIMING)
SELECT hll_cardinality(hll_union_agg(users_hll))
FROM daily_uniques
WHERE day BETWEEN (NOW() - INTERVAL '200 days')::date AND NOW()::date;

SELECT hll_cardinality(hll_union_agg(users_hll))
FROM daily_uniques
WHERE day BETWEEN (NOW() - INTERVAL '200 days')::date AND NOW()::date;


-- последние пол года
EXPLAIN (ANALYZE, BUFFERS, TIMING)
SELECT hll_cardinality(hll_union_agg(users_hll))
FROM daily_uniques
WHERE day BETWEEN (NOW() - INTERVAL '180 days' - INTERVAL '190 days')::date
                AND (NOW() - INTERVAL '180 days')::date;

SELECT hll_cardinality(hll_union_agg(users_hll))
FROM daily_uniques
WHERE day BETWEEN (NOW() - INTERVAL '180 days' - INTERVAL '190 days')::date
                AND (NOW() - INTERVAL '180 days')::date;
*/


-- Опорная точка времени (при необходимости замените на дату окончания датасета, например '2026-10-31 23:59:59')
\set ref_time 'NOW()'

-- 180 дней — вычисление на лету
EXPLAIN (ANALYZE, BUFFERS, TIMING)
SELECT hll_cardinality(hll_add_agg(hll_hash_bigint(user_id::bigint), 12))
FROM user_logs
WHERE viewed_at >= (:ref_time - INTERVAL '180 days')::timestamp
  AND viewed_at <= (:ref_time)::timestamp;

SELECT hll_cardinality(hll_add_agg(hll_hash_bigint(user_id::bigint), 12))
FROM user_logs
WHERE viewed_at >= (:ref_time - INTERVAL '180 days')::timestamp
  AND viewed_at <= (:ref_time)::timestamp;


-- 365 дней — вычисление на лету
EXPLAIN (ANALYZE, BUFFERS, TIMING)
SELECT hll_cardinality(hll_add_agg(hll_hash_bigint(user_id::bigint), 12))
FROM user_logs
WHERE viewed_at >= (:ref_time - INTERVAL '365 days')::timestamp
  AND viewed_at <= (:ref_time)::timestamp;

SELECT hll_cardinality(hll_add_agg(hll_hash_bigint(user_id::bigint), 12))
FROM user_logs
WHERE viewed_at >= (:ref_time - INTERVAL '365 days')::timestamp
  AND viewed_at <= (:ref_time)::timestamp;


-- 730 дней — вычисление на лету
EXPLAIN (ANALYZE, BUFFERS, TIMING)
SELECT hll_cardinality(hll_add_agg(hll_hash_bigint(user_id::bigint), 12))
FROM user_logs
WHERE viewed_at >= (:ref_time - INTERVAL '730 days')::timestamp
  AND viewed_at <= (:ref_time)::timestamp;

SELECT hll_cardinality(hll_add_agg(hll_hash_bigint(user_id::bigint), 12))
FROM user_logs
WHERE viewed_at >= (:ref_time - INTERVAL '730 days')::timestamp
  AND viewed_at <= (:ref_time)::timestamp;


-- 730 дней, окончание 365 дней назад — вычисление на лету
EXPLAIN (ANALYZE, BUFFERS, TIMING)
SELECT hll_cardinality(hll_add_agg(hll_hash_bigint(user_id::bigint), 12))
FROM user_logs
WHERE viewed_at >= (:ref_time - INTERVAL '1095 days')::timestamp
  AND viewed_at <= (:ref_time - INTERVAL '365 days')::timestamp;

SELECT hll_cardinality(hll_add_agg(hll_hash_bigint(user_id::bigint), 12))
FROM user_logs
WHERE viewed_at >= (:ref_time - INTERVAL '1095 days')::timestamp
  AND viewed_at <= (:ref_time - INTERVAL '365 days')::timestamp;
