cmake_minimum_required(VERSION 3.16)
project(ddd_c_engine C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

if(MSVC)
    add_compile_options(/O2 /W4)
else()
    add_compile_options(-O3 -Wall -Wextra)
endif()

set(DDD_CORE_SOURCES
    c_src/hash_table.c
    c_src/hashing.c
    c_src/bloom_filter.c
    c_src/heap.c
    c_src/sorting.c
    c_src/trie.c
    c_src/walker.c
    c_src/detector.c
    c_src/strbuf.c
    c_src/report.c
)

add_library(ddd SHARED ${DDD_CORE_SOURCES} c_src/c_api.c)
set_target_properties(ddd PROPERTIES PREFIX "lib" OUTPUT_NAME "ddd")
if(NOT WIN32)
    target_link_libraries(ddd m)
endif()

add_executable(ddd_cli ${DDD_CORE_SOURCES} c_src/main.c)
set_target_properties(ddd_cli PROPERTIES OUTPUT_NAME "ddd")
if(NOT WIN32)
    target_link_libraries(ddd_cli m)
endif()

enable_testing()
add_executable(test_c ${DDD_CORE_SOURCES} c_src/c_api.c c_src/test_c.c)
if(NOT WIN32)
    target_link_libraries(test_c m)
endif()
add_test(NAME c_engine_tests COMMAND test_c WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
