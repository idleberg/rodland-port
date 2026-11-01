cmake_minimum_required(VERSION 3.24)
project(rodland C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
if(MSVC)
  add_compile_options(/W4)
  add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
else()
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

add_library(rodland_disk STATIC src/disk.c)
target_include_directories(rodland_disk PUBLIC src)

include(FetchContent)
FetchContent_Declare(minicoro
  URL https://raw.githubusercontent.com/edubart/minicoro/v0.1.3/minicoro.h
  URL_HASH SHA256=476c8f593a46eaa6d12fef397de738317a5c9a0566b3abcd9cbe5985822c4a11
  DOWNLOAD_NO_EXTRACT TRUE)
FetchContent_MakeAvailable(minicoro)

add_library(rodland_reflog STATIC src/reflog.c src/sha256.c)
target_include_directories(rodland_reflog PUBLIC src)

add_library(rodland_core STATIC src/core.c src/sched.c src/paula.c src/frame.c)
target_include_directories(rodland_core PUBLIC src)
target_link_libraries(rodland_core PUBLIC rodland_disk rodland_reflog)
# SYSTEM: minicoro's own warnings aren't ours to fix
target_include_directories(rodland_core SYSTEM PRIVATE ${minicoro_SOURCE_DIR})

add_executable(rodland-extract tools/rodland-extract.c)
target_link_libraries(rodland-extract PRIVATE rodland_disk)

enable_testing()
add_executable(test_disk tests/test_disk.c)
target_link_libraries(test_disk PRIVATE rodland_disk)
add_test(NAME disk COMMAND test_disk WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})

add_executable(test_sched tests/test_sched.c)
target_link_libraries(test_sched PRIVATE rodland_core)
add_test(NAME sched COMMAND test_sched)

add_executable(test_frame tests/test_frame.c)
target_link_libraries(test_frame PRIVATE rodland_core)
add_test(NAME frame COMMAND test_frame WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})

add_executable(test_paula tests/test_paula.c)
target_link_libraries(test_paula PRIVATE rodland_core)
add_test(NAME paula COMMAND test_paula)

add_executable(test_reflog tests/test_reflog.c)
target_link_libraries(test_reflog PRIVATE rodland_reflog)
file(MAKE_DIRECTORY ${CMAKE_BINARY_DIR}/test_reflog_trace)
add_test(NAME reflog COMMAND test_reflog ${CMAKE_BINARY_DIR}/test_reflog_trace)

add_library(rodland_parity STATIC src/parity.c)
target_link_libraries(rodland_parity PUBLIC rodland_reflog)

add_executable(test_parity tests/test_parity.c)
target_link_libraries(test_parity PRIVATE rodland_parity)
file(MAKE_DIRECTORY ${CMAKE_BINARY_DIR}/test_parity_trace)
add_test(NAME parity COMMAND test_parity ${CMAKE_BINARY_DIR}/test_parity_trace)
