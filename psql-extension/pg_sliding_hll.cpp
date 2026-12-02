#include "SlidingHyperLogLog.hpp"

extern "C" {
#include <postgres.h>
#include <fmgr.h>
#include <utils/builtins.h>
#include <utils/memutils.h>
}

#include <cmath>
#include <cstdint>
#include <new>

extern "C" {

PG_MODULE_MAGIC;

PG_FUNCTION_INFO_V1(sliding_hll_accum);
PG_FUNCTION_INFO_V1(sliding_hll_final);

}

// В pg_sliding_hll.cpp — плоское размещение в palloc без std::vector и деструкторов:
extern "C" Datum sliding_hll_accum(PG_FUNCTION_ARGS)
{
    if (PG_ARGISNULL(1)) 
    {
        PG_RETURN_POINTER(PG_ARGISNULL(0) ? nullptr : PG_GETARG_POINTER(0));
    }

    UltraLogLog *state = nullptr;

    if (PG_ARGISNULL(0)) [[unlikely]]
    {
        MemoryContext aggcontext;
        if (!AggCheckCallContext(fcinfo, &aggcontext)) 
        {
            elog(ERROR, "ultra_log_log: not in aggregate context");
        }

        MemoryContext oldcontext = MemoryContextSwitchTo(aggcontext);

        constexpr uint8_t P = 12;
        constexpr size_t M = 1ULL << P;
        // Выделяем одним плоским блоком: [объект UltraLogLog] + [64 байта запас для выравнивания] + [4096 байт регистров]
        char *raw = static_cast<char *>(palloc0(sizeof(UltraLogLog) + 64 + M));
        uintptr_t addr = reinterpret_cast<uintptr_t>(raw + sizeof(UltraLogLog));
        uint8_t *aligned_regs = reinterpret_cast<uint8_t *>((addr + 63) & ~uintptr_t(63));

        state = new (raw) UltraLogLog(P, std::span<uint8_t>(aligned_regs, M), false);

        MemoryContextSwitchTo(oldcontext);
    } 
    else 
    {
        state = reinterpret_cast<UltraLogLog *>(PG_GETARG_POINTER(0));
    }

    state->add(static_cast<uint64_t>(PG_GETARG_INT64(1)));
    PG_RETURN_POINTER(state);
}

extern "C" Datum sliding_hll_final(PG_FUNCTION_ARGS)
{
    if (PG_ARGISNULL(0)) 
    {
        PG_RETURN_INT64(0);
    }

    UltraLogLog *state = reinterpret_cast<UltraLogLog *>(PG_GETARG_POINTER(0));

    // Используем эталонный оценщик MLE из статьи Эртля
    const auto [cardinality, err] = state->cardinality(UltraLogLog::Estimator::MLE);

    PG_RETURN_INT64(static_cast<int64>(std::round(cardinality)));
}
