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
    SRC/hash_table.c
    SRC/hash.c
    SRC/bloom.c
    SRC/heap.c
    SRC/sort.c
    SRC/trie.c
    SRC/walk.c
    SRC/detect.c
    SRC/buf.c
    SRC/report.c
)

add_library(engine SHARED ${DDD_CORE_SOURCES} SRC/api.c)
set_target_properties(engine PROPERTIES PREFIX "" OUTPUT_NAME "engine")
if(NOT WIN32)
    target_link_libraries(engine m)
endif()

add_executable(cli ${DDD_CORE_SOURCES} SRC/cli.c)
set_target_properties(cli PROPERTIES OUTPUT_NAME "cli")
if(NOT WIN32)
    target_link_libraries(cli m)
endif()

if(WIN32)
    add_executable(DDD WIN32 ${DDD_CORE_SOURCES} SRC/app.c SRC/app.rc)
    target_link_libraries(DDD comctl32 comdlg32 shell32 ole32 uuid gdi32 dwmapi m)

    add_executable(DDD_UI WIN32 ${DDD_CORE_SOURCES} SRC/api.c SRC/app_ui.c SRC/app_ui.rc)
    target_compile_definitions(DDD_UI PRIVATE DDD_STATIC)
    target_link_libraries(DDD_UI ws2_32 comdlg32 shell32 ole32 uuid bcrypt m)
endif()

enable_testing()
add_executable(tests ${DDD_CORE_SOURCES} SRC/api.c SRC/test.c)
target_compile_definitions(tests PRIVATE DDD_STATIC)
if(NOT WIN32)
    target_link_libraries(tests m)
endif()
add_test(NAME c_engine_tests COMMAND tests WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
