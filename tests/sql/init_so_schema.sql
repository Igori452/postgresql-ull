CREATE EXTENSION IF NOT EXISTS hll;
CREATE EXTENSION IF NOT EXISTS pg_prewarm;
CREATE EXTENSION IF NOT EXISTS ull;

-- 1. Таблица пользователей (2 000 000 записей)
CREATE UNLOGGED TABLE users (
    id INT PRIMARY KEY,
    reputation INT NOT NULL,
    creationdate TIMESTAMP NOT NULL,
    location TEXT
);

INSERT INTO users (id, reputation, creationdate, location)
SELECT
    g AS id,
    (floor(power(random(), 4) * 50000) + 1)::int AS reputation,
    TIMESTAMP '2010-01-01' + (random() * INTERVAL '1400 days') AS creationdate,
    (ARRAY['USA', 'UK', 'Germany', 'India', 'Russia', 'Canada', 'France', 'Brazil', 'Australia', 'Japan',
           'Netherlands', 'Sweden', 'Poland', 'Spain', 'Italy', 'China', 'Ukraine', 'Israel', 'Switzerland', 'Turkey'])
           [1 + floor(power(random(), 1.5) * 20)::int] AS location
FROM generate_series(1, 2000000) g;

-- 2. Таблица постов (10 000 000 записей с перекосом по авторам)
CREATE UNLOGGED TABLE posts (
    id INT PRIMARY KEY,
    posttypeid SMALLINT NOT NULL,
    owneruserid INT NOT NULL,
    creationdate TIMESTAMP NOT NULL,
    score INT NOT NULL
);

INSERT INTO posts (id, posttypeid, owneruserid, creationdate, score)
SELECT
    g AS id,
    CASE WHEN random() < 0.35 THEN 1 ELSE 2 END AS posttypeid,
    1 + floor(power(random(), 2.2) * 1999999)::int AS owneruserid,
    TIMESTAMP '2011-01-01' + (random() * INTERVAL '1000 days') AS creationdate,
    (floor(random() * 50) - 5)::int AS score
FROM generate_series(1, 10000000) g;

-- 3. Таблица комментариев (25 000 000 записей)
CREATE UNLOGGED TABLE comments (
    id INT PRIMARY KEY,
    postid INT NOT NULL,
    userid INT NOT NULL,
    creationdate TIMESTAMP NOT NULL,
    score SMALLINT NOT NULL
);

INSERT INTO comments (id, postid, userid, creationdate, score)
SELECT
    g AS id,
    1 + floor(power(random(), 1.8) * 9999999)::int AS postid,
    1 + floor(power(random(), 2.5) * 1999999)::int AS userid,
    TIMESTAMP '2011-01-01' + (random() * INTERVAL '1000 days') AS creationdate,
    floor(power(random(), 3) * 20)::smallint AS score
FROM generate_series(1, 25000000) g;

-- 4. Таблица голосов (40 000 000 записей)
CREATE UNLOGGED TABLE votes (
    id INT PRIMARY KEY,
    postid INT NOT NULL,
    userid INT NOT NULL,
    votetypeid SMALLINT NOT NULL,
    creationdate TIMESTAMP NOT NULL
);

INSERT INTO votes (id, postid, userid, votetypeid, creationdate)
SELECT
    g AS id,
    1 + floor(power(random(), 1.8) * 9999999)::int AS postid,
    1 + floor(power(random(), 2.3) * 1999999)::int AS userid,
    1 + floor(random() * 12)::smallint AS votetypeid,
    TIMESTAMP '2011-01-01' + (random() * INTERVAL '1000 days') AS creationdate
FROM generate_series(1, 40000000) g;

-- Индексы для быстрых JOIN-соединений
CREATE INDEX idx_posts_owner ON posts(owneruserid);
CREATE INDEX idx_comments_post ON comments(postid);
CREATE INDEX idx_votes_post ON votes(postid);

VACUUM ANALYZE;
