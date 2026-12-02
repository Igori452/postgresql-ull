project(SlidingHLL-API)

add_library(${PROJECT_NAME} 
    STATIC src/SlidingHyperLogLog.cpp)

target_include_directories(${PROJECT_NAME} 
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)

target_compile_options(${PROJECT_NAME}
    PUBLIC -O3 -march=native)
