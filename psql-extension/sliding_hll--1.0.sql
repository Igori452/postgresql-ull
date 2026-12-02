CREATE OR REPLACE FUNCTION sliding_hll_accum(internal, bigint)
RETURNS internal
AS 'MODULE_PATHNAME', 'sliding_hll_accum'
LANGUAGE C IMMUTABLE;

CREATE OR REPLACE FUNCTION sliding_hll_final(internal)
RETURNS bigint
AS 'MODULE_PATHNAME', 'sliding_hll_final'
LANGUAGE C IMMUTABLE;

DROP AGGREGATE IF EXISTS ultra_log_log(bigint);
CREATE AGGREGATE ultra_log_log(bigint) (
    SFUNC = sliding_hll_accum,
    STYPE = internal,
    FINALFUNC = sliding_hll_final
);
