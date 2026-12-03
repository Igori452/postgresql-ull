\timing on
\pset pager off

SET max_parallel_workers_per_gather = 0;
SET jit = off;

-- Прогрев таблиц в shared_buffers
SELECT pg_prewarm('users');
SELECT pg_prewarm('posts');
SELECT pg_prewarm('comments');
SELECT pg_prewarm('votes');


-- ЗАПРОС 1: Базовый Ad-hoc срез
\echo '=== QUERY 1: Single Ad-hoc Scan ==='

EXPLAIN (ANALYZE, BUFFERS)
SELECT ultra_log_log(userid::bigint) AS unique_voters
FROM votes
WHERE votetypeid IN (2, 3, 5)
  AND creationdate >= '2012-01-01';

EXPLAIN (ANALYZE, BUFFERS)
SELECT hll_cardinality(hll_add_agg(hll_hash_bigint(userid::bigint), 12)) AS unique_voters
FROM votes
WHERE votetypeid IN (2, 3, 5)
  AND creationdate >= '2012-01-01';


-- ЗАПРОС 2: Высокая кардинальность в условиях ограниченного work_mem
\echo '=== QUERY 2: High-Cardinality GROUP BY ==='
SET work_mem = '64MB';

EXPLAIN (ANALYZE, BUFFERS)
SELECT
    (postid % 30000) AS post_group,
    ultra_log_log(userid::bigint) AS unique_voters
FROM votes
GROUP BY post_group;

EXPLAIN (ANALYZE, BUFFERS)
SELECT
    (postid % 30000) AS post_group,
    hll_cardinality(hll_add_agg(hll_hash_bigint(userid::bigint), 12)) AS unique_voters
FROM votes
GROUP BY post_group;

RESET work_mem;


-- ЗАПРОС 3: Тяжелый аналитический Ad-hoc JOIN + многомерный GROUP BY
\echo '=== QUERY 3: Heavy JOIN + Multi-dimensional GROUP BY ==='
SET work_mem = '64MB';

EXPLAIN (ANALYZE, BUFFERS)
SELECT
    u.location,
    v.votetypeid,
    (u.reputation / 100) AS rep_tier,
    ultra_log_log(v.userid::bigint) AS unique_voters
FROM votes v
JOIN users u ON v.userid = u.id
GROUP BY u.location, v.votetypeid, rep_tier;

EXPLAIN (ANALYZE, BUFFERS)
SELECT
    u.location,
    v.votetypeid,
    (u.reputation / 100) AS rep_tier,
    hll_cardinality(hll_add_agg(hll_hash_bigint(v.userid::bigint), 12)) AS unique_voters
FROM votes v
JOIN users u ON v.userid = u.id
GROUP BY u.location, v.votetypeid, rep_tier;

RESET work_mem;


-- ЗАПРОС 4: Параллельное выполнение на 4 воркерах (Parallel HashAggregate + Combine)
\echo '=== QUERY 4: Parallel Multi-Worker Aggregation ==='
SET max_parallel_workers_per_gather = 4;
SET work_mem = '256MB';

EXPLAIN (ANALYZE, BUFFERS)
SELECT
    (postid % 10000) AS post_group,
    ultra_log_log(userid::bigint) AS unique_voters
FROM votes
GROUP BY post_group;

EXPLAIN (ANALYZE, BUFFERS)
SELECT
    (postid % 10000) AS post_group,
    hll_cardinality(hll_add_agg(hll_hash_bigint(userid::bigint), 12)) AS unique_voters
FROM votes
GROUP BY post_group;

RESET work_mem;
RESET max_parallel_workers_per_gather;