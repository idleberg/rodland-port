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

add_executable(rodland-extract tools/rodland-extract.c)
target_link_libraries(rodland-extract PRIVATE rodland_disk)

enable_testing()
add_executable(test_disk tests/test_disk.c)
target_link_libraries(test_disk PRIVATE rodland_disk)
add_test(NAME disk COMMAND test_disk WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
