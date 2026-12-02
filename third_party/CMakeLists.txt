add_library(CitusHLL-Core STATIC
    citus_hll_wrapper.c
    postgresql-hll/src/MurmurHash3.cpp
)

target_include_directories(CitusHLL-Core
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/pg_shim
            ${CMAKE_CURRENT_SOURCE_DIR}/postgresql-hll/include)

target_compile_options(CitusHLL-Core PRIVATE -O3 -march=native)
