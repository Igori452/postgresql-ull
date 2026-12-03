#include "UltraLogLog.hpp"

extern "C" {
#include <postgres.h>
#include <fmgr.h>
#include <varatt.h>
#include <utils/builtins.h>
#include <utils/memutils.h>
}


#include <cmath>
#include <cstdint>
#include <cstring>
#include <new>

extern "C" {

PG_MODULE_MAGIC;

PG_FUNCTION_INFO_V1(ull_accum);
PG_FUNCTION_INFO_V1(ull_combine);
PG_FUNCTION_INFO_V1(ull_serialize);
PG_FUNCTION_INFO_V1(ull_deserialize);
PG_FUNCTION_INFO_V1(ull_final);

}

namespace {

constexpr uint8_t DEFAULT_P = 12;
constexpr size_t DEFAULT_M  = 1ULL << DEFAULT_P;

// Выделение объекта UltraLogLog и выровненного по 64-байтной кэш-линии буфера регистров
// единым блоком памяти внутри Aggregate MemoryContext (Zero-Copy)
inline UltraLogLog *allocUltraLogLogInAggContext(FunctionCallInfo fcinfo)
{
    MemoryContext aggcontext;
    if (!AggCheckCallContext(fcinfo, &aggcontext))
    {
        elog(ERROR, "ultra_log_log: function called outside aggregate context");
    }

    MemoryContext oldcontext = MemoryContextSwitchTo(aggcontext);

    char *raw = static_cast<char *>(palloc0(sizeof(UltraLogLog) + 64 + DEFAULT_M));
    uintptr_t addr = reinterpret_cast<uintptr_t>(raw + sizeof(UltraLogLog));
    uint8_t *aligned_regs = reinterpret_cast<uint8_t *>((addr + 63) & ~uintptr_t(63));

    // palloc0 уже обнулил память, поэтому initializeZero = false
    UltraLogLog *state = new (raw) UltraLogLog(DEFAULT_P, std::span<uint8_t>(aligned_regs, DEFAULT_M), false);

    MemoryContextSwitchTo(oldcontext);
    return state;
}

} // namespace

extern "C" Datum ull_accum(PG_FUNCTION_ARGS)
{
    if (PG_ARGISNULL(1))
    {
        PG_RETURN_POINTER(PG_ARGISNULL(0) ? nullptr : PG_GETARG_POINTER(0));
    }

    UltraLogLog *state = PG_ARGISNULL(0)
        ? allocUltraLogLogInAggContext(fcinfo)
        : reinterpret_cast<UltraLogLog *>(PG_GETARG_POINTER(0));

    state->add(static_cast<uint64_t>(PG_GETARG_INT64(1)));
    PG_RETURN_POINTER(state);
}

extern "C" Datum ull_combine(PG_FUNCTION_ARGS)
{
    if (PG_ARGISNULL(0) && PG_ARGISNULL(1))
    {
        PG_RETURN_NULL();
    }

    UltraLogLog *state1 = allocUltraLogLogInAggContext(fcinfo);

    if (!PG_ARGISNULL(0))
    {
        UltraLogLog *src1 = reinterpret_cast<UltraLogLog *>(PG_GETARG_POINTER(0));
        state1->merge(*src1);
    }

    if (!PG_ARGISNULL(1))
    {
        UltraLogLog *src2 = reinterpret_cast<UltraLogLog *>(PG_GETARG_POINTER(1));
        state1->merge(*src2);
    }

    PG_RETURN_POINTER(state1);
}

extern "C" Datum ull_serialize(PG_FUNCTION_ARGS)
{
    UltraLogLog *state = reinterpret_cast<UltraLogLog *>(PG_GETARG_POINTER(0));
    auto regs = state->registers();

    bytea *out = static_cast<bytea *>(palloc(VARHDRSZ + regs.size()));
    SET_VARSIZE(out, VARHDRSZ + regs.size());
    std::memcpy(VARDATA(out), regs.data(), regs.size());

    PG_RETURN_BYTEA_P(out);
}

extern "C" Datum ull_deserialize(PG_FUNCTION_ARGS)
{
    bytea *in = PG_GETARG_BYTEA_PP(0);
    size_t len = VARSIZE_ANY_EXHDR(in);

    if (len != DEFAULT_M)
    {
        elog(ERROR, "ultra_log_log: invalid serialized state size %zu (expected %zu)", len, DEFAULT_M);
    }

    UltraLogLog *state = allocUltraLogLogInAggContext(fcinfo);
    auto dst = state->registers();
    std::memcpy(dst.data(), VARDATA_ANY(in), DEFAULT_M);

    PG_RETURN_POINTER(state);
}

extern "C" Datum ull_final(PG_FUNCTION_ARGS)
{
    if (PG_ARGISNULL(0))
    {
        PG_RETURN_INT64(0);
    }

    UltraLogLog *state = reinterpret_cast<UltraLogLog *>(PG_GETARG_POINTER(0));
    const auto [cardinality, err] = state->cardinality(UltraLogLog::Estimator::MLE);

    PG_RETURN_INT64(static_cast<int64>(std::round(cardinality)));
}