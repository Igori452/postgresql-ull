// third_party/citus_hll_wrapper.h
#pragma once
#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct CitusHllHandle CitusHllHandle;

CitusHllHandle* citus_hll_create(int32_t log2m, int32_t regwidth, int64_t expthresh, int32_t sparseon);
void citus_hll_destroy(CitusHllHandle* h);
void citus_hll_add_hash(CitusHllHandle* h, uint64_t hash);
void citus_hll_union(CitusHllHandle* dst, const CitusHllHandle* src);
double citus_hll_cardinality(const CitusHllHandle* h);
size_t citus_hll_size_bytes(const CitusHllHandle* h);

#ifdef __cplusplus
}
#endif
