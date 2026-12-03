cmake_minimum_required(VERSION 3.15)

project(postgresql-ull-stand)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_subdirectory(postgresql-ull/)

add_executable(${PROJECT_NAME} 
    tests/ull_vs_hll_test.cpp)

target_link_libraries(${PROJECT_NAME} 
    PRIVATE postgresql-ull)

add_subdirectory(third_party)
target_link_libraries(postgresql-ull-stand PRIVATE postgresql-ull CitusHLL-Core)
