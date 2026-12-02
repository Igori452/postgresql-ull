// third_party/pg_shim/postgres.h
#pragma once

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
#include <assert.h>
#include <inttypes.h>

// Базовые типы PostgreSQL
typedef int8_t   int8;
typedef int16_t  int16;
typedef int32_t  int32;
typedef int64_t  int64;
typedef uint8_t  uint8;
typedef uint16_t uint16;
typedef uint32_t uint32;
typedef uint64_t uint64;
typedef uintptr_t Datum;
typedef unsigned int Oid;
#define InvalidOid ((Oid)0)

#ifndef INT64_FORMAT
#define INT64_FORMAT "%" PRId64
#endif

#ifndef Assert
#define Assert(condition) assert(condition)
#endif

// Макросы памяти: подменяем palloc/pfree на стандартный malloc/calloc/realloc/free
#define palloc(sz)        malloc(sz)
#define palloc0(sz)       calloc(1, (sz))
#define repalloc(ptr, sz) realloc((ptr), (sz))
#define pfree(ptr)        free(ptr)

// Заглушки для varlena, bytea, text и ArrayType
typedef struct varlena {
    char vl_len_[4];
    char vl_dat[1];
} varlena;

typedef struct varlena bytea;
typedef struct varlena text;

typedef struct ArrayType {
    int32 vl_len_;
    int ndim;
    int32 dataoffset;
    Oid elemtype;
} ArrayType;

#define VARHDRSZ                ((int32) sizeof(int32))
#define VARDATA(PTR)            (((varlena *) (PTR))->vl_dat)
#define VARSIZE(PTR)            ((*(uint32 *) (PTR)) >> 2)
#define SET_VARSIZE(PTR, len)   (*(uint32 *) (PTR) = (((uint32) (len)) << 2))
#define VARDATA_ANY(PTR)        VARDATA(PTR)
#define VARSIZE_ANY_EXHDR(PTR)  (VARSIZE(PTR) - VARHDRSZ)
#define ARR_NDIM(a)             ((a)->ndim)
#define ARR_DIMS(a)             ((int *) (((char *) (a)) + sizeof(ArrayType)))
#define ARR_DATA_PTR(a)         (((char *) (a)) + sizeof(ArrayType))
#define ARR_HASNULL(a)          ((a)->dataoffset != 0)
#define ArrayGetNItems(ndim, dims) ((ndim) > 0 ? (dims)[0] : 0)

// Заглушки для обработки ошибок Postgres
#define ERROR 20
#define ERRCODE_DATA_EXCEPTION 0
#define ERRCODE_INVALID_PARAMETER_VALUE 0
#define ereport(elevel, rest) do { fprintf(stderr, "PG ERROR in hll.c\n"); abort(); } while (0)
#define elog(elevel, ...)     do { fprintf(stderr, __VA_ARGS__); abort(); } while (0)
#define errcode(x) 0
#define errmsg(...) 0
#define errdetail(...) 0
#define PG_DETOAST_DATUM(x) ((varlena *)(x))
#define PG_DETOAST_DATUM_COPY(x) ((varlena *)(x))

// Заглушки для FunctionCallInfo и DatumGet*/PG_GETARG_*/PG_RETURN_*
typedef struct FunctionCallInfoBaseData {
    void *flinfo;
    void *context;
    void *resultinfo;
    uint32 fncollation;
    bool isnull;
    short nargs;
    Datum args[8];
} FunctionCallInfoBaseData;

typedef FunctionCallInfoBaseData *FunctionCallInfo;
#define PG_FUNCTION_ARGS FunctionCallInfo fcinfo
#define PG_MODULE_MAGIC extern int pg_shim_magic_dummy
#define PG_FUNCTION_INFO_V1(funcname) extern int pg_shim_info_##funcname

#define DatumGetBool(X)        ((bool) ((X) != 0))
#define BoolGetDatum(X)        ((Datum) ((X) ? 1 : 0))
#define DatumGetInt16(X)       ((int16) (X))
#define Int16GetDatum(X)       ((Datum) (X))
#define DatumGetInt32(X)       ((int32) (X))
#define Int32GetDatum(X)       ((Datum) (X))
#define DatumGetInt64(X)       ((int64) (X))
#define Int64GetDatum(X)       ((Datum) (X))
#define DatumGetUInt64(X)      ((uint64) (X))
#define UInt64GetDatum(X)      ((Datum) (X))
#define DatumGetPointer(X)     ((void *) (X))
#define PointerGetDatum(X)     ((Datum) (X))
#define DatumGetCString(X)     ((char *) (X))
#define CStringGetDatum(X)     ((Datum) (X))
#define DatumGetByteaP(X)      ((bytea *) PG_DETOAST_DATUM(X))
#define DatumGetFloat8(X)      (*(double *) &(X))

static inline Datum Float8GetDatum(double X) {
    Datum d;
    memcpy(&d, &X, sizeof(double));
    return d;
}

#define PG_GETARG_DATUM(n)      (fcinfo->args[n])
#define PG_GETARG_BOOL(n)       DatumGetBool(fcinfo->args[n])
#define PG_GETARG_CHAR(n)       ((char) fcinfo->args[n])
#define PG_GETARG_INT16(n)      DatumGetInt16(fcinfo->args[n])
#define PG_GETARG_INT32(n)      DatumGetInt32(fcinfo->args[n])
#define PG_GETARG_INT64(n)      DatumGetInt64(fcinfo->args[n])
#define PG_GETARG_POINTER(n)    DatumGetPointer(fcinfo->args[n])
#define PG_GETARG_BYTEA_P(n)    ((bytea *) PG_DETOAST_DATUM(fcinfo->args[n]))
#define PG_GETARG_BYTEA_PP(n)   ((bytea *) PG_DETOAST_DATUM(fcinfo->args[n]))
#define PG_GETARG_VARLENA_PP(n) ((struct varlena *) PG_DETOAST_DATUM(fcinfo->args[n]))
#define PG_GETARG_ARRAYTYPE_P(n)((ArrayType *) PG_DETOAST_DATUM(fcinfo->args[n]))
#define PG_GETARG_CSTRING(n)    DatumGetCString(fcinfo->args[n])
#define PG_ARGISNULL(n)         (fcinfo->args[n] == 0)
#define PG_FREE_IF_COPY(ptr, n) do { (void)(ptr); (void)(n); } while (0)

#define PG_RETURN_BOOL(x)       return BoolGetDatum(x)
#define PG_RETURN_INT16(x)      return Int16GetDatum(x)
#define PG_RETURN_INT32(x)      return Int32GetDatum(x)
#define PG_RETURN_INT64(x)      return Int64GetDatum(x)
#define PG_RETURN_FLOAT8(x)     return Float8GetDatum(x)
#define PG_RETURN_POINTER(x)    return PointerGetDatum(x)
#define PG_RETURN_BYTEA_P(x)    return PointerGetDatum(x)
#define PG_RETURN_CSTRING(x)    return CStringGetDatum(x)
#define PG_RETURN_NULL()        do { fcinfo->isnull = true; return 0; } while (0)

// Контексты памяти и сетевые заглушки
typedef void* MemoryContext;
typedef struct StringInfoData {
    char *data;
    int len;
    int maxlen;
    int cursor;
} StringInfoData;
typedef StringInfoData* StringInfo;

#define ALLOCSET_DEFAULT_MINSIZE  0
#define ALLOCSET_DEFAULT_INITSIZE 0
#define ALLOCSET_DEFAULT_MAXSIZE  0
#define AllocSetContextCreate(parent, name, min, init, max) (parent)
#define MemoryContextSwitchTo(ctx) (ctx)

static inline bool AggCheckCallContext(FunctionCallInfo fcinfo, MemoryContext *aggcontext) {
    (void)fcinfo;
    if (aggcontext) *aggcontext = NULL;
    return true;
}

#define DirectFunctionCall1(func, a1)     ((Datum)(a1))
#define DirectFunctionCall2(func, a1, a2) ((Datum)0)
#define OidFunctionCall1(func, a1)        ((Datum)0)

static inline Datum bytearecv(PG_FUNCTION_ARGS) { (void)fcinfo; return 0; }
static inline text* cstring_to_text(const char *s) { (void)s; return NULL; }
static inline Oid get_fn_expr_argtype(void *flinfo, int argnum) { (void)flinfo; (void)argnum; return InvalidOid; }
static inline int16 get_typlen(Oid typid) { (void)typid; return 0; }
static inline void getTypeBinaryOutputInfo(Oid type, Oid *typSend, bool *typIsVarlena) {
    (void)type; if (typSend) *typSend = InvalidOid; if (typIsVarlena) *typIsVarlena = false;
}
static inline void pq_begintypsend(StringInfo buf) { memset(buf, 0, sizeof(*buf)); }
static inline void pq_sendbytes(StringInfo buf, const char *data, int datalen) { (void)buf; (void)data; (void)datalen; }
static inline bytea* pq_endtypsend(StringInfo buf) { (void)buf; return NULL; }

#define CSTRINGOID 2275
#define ARR_ELEMTYPE(a) ((a)->elemtype)
static inline bool array_contains_nulls(ArrayType *a) { (void)a; return false; }
static inline void deconstruct_array(ArrayType *array, Oid elmtype, int elmlen, bool elmbyval, char elmalign,
                                     Datum **elemsp, bool **nullsp, int *nelemsp) {
    (void)array; (void)elmtype; (void)elmlen; (void)elmbyval; (void)elmalign;
    if (elemsp) *elemsp = NULL;
    if (nullsp) *nullsp = NULL;
    if (nelemsp) *nelemsp = 0;
}

#define PG_RETURN_DATUM(x) return (x)
#define DirectFunctionCall3(func, a1, a2, a3)     ((Datum)0)
#define DirectFunctionCall4(func, a1, a2, a3, a4) ((Datum)0)

typedef void* TupleDesc;
typedef void* HeapTuple;
typedef void* AttInMetadata;
#define TYPEFUNC_COMPOSITE 1

static inline int get_call_result_type(FunctionCallInfo fcinfo, Oid *resultTypeId, TupleDesc *resultTupleDesc) {
    (void)fcinfo; if (resultTypeId) *resultTypeId = InvalidOid; if (resultTupleDesc) *resultTupleDesc = NULL;
    return TYPEFUNC_COMPOSITE;
}
static inline AttInMetadata TupleDescGetAttInMetadata(TupleDesc tupdesc) { (void)tupdesc; return NULL; }
static inline HeapTuple BuildTupleFromCStrings(AttInMetadata attinmeta, char **values) { (void)attinmeta; (void)values; return NULL; }
#define HeapTupleGetDatum(tuple) ((Datum)(tuple))
