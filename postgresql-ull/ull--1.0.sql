CREATE FUNCTION ull_accum(internal, bigint)
RETURNS internal
AS 'MODULE_PATHNAME', 'ull_accum'
LANGUAGE C IMMUTABLE PARALLEL SAFE;

CREATE FUNCTION ull_combine(internal, internal)
RETURNS internal
AS 'MODULE_PATHNAME', 'ull_combine'
LANGUAGE C IMMUTABLE PARALLEL SAFE;

CREATE FUNCTION ull_serialize(internal)
RETURNS bytea
AS 'MODULE_PATHNAME', 'ull_serialize'
LANGUAGE C STRICT IMMUTABLE PARALLEL SAFE;

CREATE FUNCTION ull_deserialize(bytea, internal)
RETURNS internal
AS 'MODULE_PATHNAME', 'ull_deserialize'
LANGUAGE C STRICT IMMUTABLE PARALLEL SAFE;

CREATE FUNCTION ull_final(internal)
RETURNS bigint
AS 'MODULE_PATHNAME', 'ull_final'
LANGUAGE C IMMUTABLE PARALLEL SAFE;

CREATE AGGREGATE ultra_log_log(bigint) (
    SFUNC = ull_accum,
    STYPE = internal,
    COMBINEFUNC = ull_combine,
    SERIALFUNC = ull_serialize,
    DESERIALFUNC = ull_deserialize,
    FINALFUNC = ull_final,
    PARALLEL = SAFE
);