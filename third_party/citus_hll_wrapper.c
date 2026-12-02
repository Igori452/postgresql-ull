// Подключаем оригинальный hll.c от Citus Data без единого изменения!
#include "postgresql-hll/src/hll.c"
#include "citus_hll_wrapper.h"

struct CitusHllHandle {
    multiset_t* ms;
};

CitusHllHandle* citus_hll_create(int32_t log2m, int32_t regwidth, int64_t expthresh, int32_t sparseon) {
    CitusHllHandle* h = (CitusHllHandle*)malloc(sizeof(CitusHllHandle));
    h->ms = (multiset_t*)calloc(1, sizeof(multiset_t));

    h->ms->ms_type = MST_EMPTY;
    h->ms->ms_nbits = regwidth;
    h->ms->ms_nregs = 1 << log2m;
    h->ms->ms_log2nregs = log2m;
    h->ms->ms_expthresh = expthresh;
    h->ms->ms_sparseon = sparseon;
    return h;
}

void citus_hll_destroy(CitusHllHandle* h) {
    if (h) {
        if (h->ms) {
            free(h->ms);
        }
        free(h);
    }
}

void citus_hll_add_hash(CitusHllHandle* h, uint64_t hash) {
    multiset_add(h->ms, (int64)hash);
}

void citus_hll_union(CitusHllHandle* dst, const CitusHllHandle* src) {
    multiset_union(dst->ms, src->ms);
}

double citus_hll_cardinality(const CitusHllHandle* h) {
    if (h->ms->ms_type == MST_UNINIT || h->ms->ms_type == MST_EMPTY) {
        return 0.0;
    }
    return multiset_card(h->ms);
}

size_t citus_hll_size_bytes(const CitusHllHandle* h) {
    return multiset_packed_size(h->ms);
}
