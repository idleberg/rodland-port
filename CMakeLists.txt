cmake_minimum_required(VERSION 3.24)
# before project(): else the binary needs the build machine's macOS. 11 is
# Apple Silicon's first; Info.plist's LSMinimumSystemVersion (mise bundle) matches.
# FORCE only over an empty one: older build dirs cached that; a -D one stays
if(NOT CMAKE_OSX_DEPLOYMENT_TARGET)
  set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "" FORCE)
endif()
project(rodland C)

# Release unless asked otherwise (ADR 0014): what `mise play` builds, and
# what the frame budget is measured on.
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

# SDL3, static, for the playable executable only: the tools and tests stay
# headless. Fetched before our C standard and warning flags: SDL's warnings aren't
# ours to fix.
include(FetchContent)
FetchContent_Declare(SDL3
  URL https://github.com/libsdl-org/SDL/archive/refs/tags/release-3.4.18.tar.gz
  URL_HASH SHA256=c4b08b950bd29d83caae0ab8d884298d27046a9d30700fb42841c50992665c90)
set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(SDL3)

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

FetchContent_Declare(minicoro
  URL https://raw.githubusercontent.com/edubart/minicoro/v0.1.3/minicoro.h
  URL_HASH SHA256=476c8f593a46eaa6d12fef397de738317a5c9a0566b3abcd9cbe5985822c4a11
  DOWNLOAD_NO_EXTRACT TRUE)
FetchContent_MakeAvailable(minicoro)

add_library(rodland_reflog STATIC src/reflog.c src/sha256.c)
target_include_directories(rodland_reflog PUBLIC src)

add_library(rodland_core STATIC src/core.c src/sched.c src/paula.c src/blit.c src/frame.c src/gfx.c src/hud.c
  src/music.c src/bank.c src/flow.c src/level.c src/object.c src/player.c src/enemy.c src/bonus.c)
target_include_directories(rodland_core PUBLIC src)
target_link_libraries(rodland_core PUBLIC rodland_disk rodland_reflog)
# SYSTEM: minicoro's own warnings aren't ours to fix
target_include_directories(rodland_core SYSTEM PRIVATE ${minicoro_SOURCE_DIR})

# The display model (ADR 0004): pure, no SDL, so tools and tests link it.
add_library(rodland_display STATIC src/display.c)
target_include_directories(rodland_display PUBLIC src)

# stb_image (PNG only), for FS-UAE's screenshots: only the render tool and
# its screenshot check link it. Upstream has no tags, so it's pinned to a
# commit (v2.30).
FetchContent_Declare(stb_image
  URL https://raw.githubusercontent.com/nothings/stb/013ac3beddff3dbffafd5177e7972067cd2b5083/stb_image.h
  URL_HASH SHA256=594c2fe35d49488b4382dbfaec8f98366defca819d916ac95becf3e75f4200b3
  DOWNLOAD_NO_EXTRACT TRUE)
FetchContent_MakeAvailable(stb_image)

add_executable(rodland-render tools/render.c)
target_link_libraries(rodland-render PRIVATE rodland_display rodland_reflog)
target_include_directories(rodland-render SYSTEM PRIVATE ${stb_image_SOURCE_DIR})
# stb_image calls pow(); glibc keeps it in libm
if(NOT MSVC)
  target_link_libraries(rodland-render PRIVATE m)
endif()

# Netplay's UDP lockstep (ADR 0017): no SDL, so its test links it alone.
add_library(rodland_net STATIC src/net.c)
target_include_directories(rodland_net PUBLIC src)
if(WIN32)
  target_link_libraries(rodland_net PUBLIC ws2_32)
endif()

# hiscores.sdf, the table between sessions: no SDL, so its test links it alone.
add_library(rodland_hiscores STATIC src/hiscores.c)
target_include_directories(rodland_hiscores PUBLIC src)

# options.txt, the launch screen's OPTIONS between sessions: no SDL, so its test links it alone.
add_library(rodland_options STATIC src/options.c)
target_include_directories(rodland_options PUBLIC src)

add_executable(rodland src/main.c src/launcher.c)
target_link_libraries(rodland PRIVATE rodland_core rodland_display rodland_net rodland_hiscores rodland_options
  SDL3::SDL3-static)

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

add_executable(test_display tests/test_display.c)
target_link_libraries(test_display PRIVATE rodland_display)
add_test(NAME display COMMAND test_display)

add_executable(test_blit tests/test_blit.c)
target_link_libraries(test_blit PRIVATE rodland_core)
add_test(NAME blit COMMAND test_blit)

add_executable(test_paula tests/test_paula.c)
target_link_libraries(test_paula PRIVATE rodland_core)
add_test(NAME paula COMMAND test_paula)

add_executable(test_net tests/test_net.c)
target_link_libraries(test_net PRIVATE rodland_net)
add_test(NAME net COMMAND test_net)

add_executable(test_hiscores tests/test_hiscores.c)
target_link_libraries(test_hiscores PRIVATE rodland_hiscores)
file(MAKE_DIRECTORY ${CMAKE_BINARY_DIR}/test_hiscores_run)
add_test(NAME hiscores COMMAND test_hiscores ${CMAKE_BINARY_DIR}/test_hiscores_run)

add_executable(test_options tests/test_options.c)
target_link_libraries(test_options PRIVATE rodland_options)
file(MAKE_DIRECTORY ${CMAKE_BINARY_DIR}/test_options_run)
add_test(NAME options COMMAND test_options ${CMAKE_BINARY_DIR}/test_options_run)

add_executable(test_reflog tests/test_reflog.c)
target_link_libraries(test_reflog PRIVATE rodland_reflog)
file(MAKE_DIRECTORY ${CMAKE_BINARY_DIR}/test_reflog_trace)
add_test(NAME reflog COMMAND test_reflog ${CMAKE_BINARY_DIR}/test_reflog_trace)

add_library(rodland_capture STATIC src/capture.c)
target_link_libraries(rodland_capture PUBLIC rodland_reflog)

add_executable(test_capture tests/test_capture.c)
target_link_libraries(test_capture PRIVATE rodland_capture)
file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/test_capture_home/Documents/FS-UAE/Save States/rodland")
add_test(NAME capture COMMAND test_capture ${CMAKE_BINARY_DIR}/test_capture_home)

# Drives FS-UAE through pipes, so POSIX only. Run it with `mise run capture`.
if(NOT WIN32)
  add_executable(rodland-capture tools/capture.c)
  target_link_libraries(rodland-capture PRIVATE rodland_capture)
endif()

add_library(rodland_parity STATIC src/parity.c)
target_link_libraries(rodland_parity PUBLIC rodland_reflog)

add_executable(test_parity tests/test_parity.c)
target_link_libraries(test_parity PRIVATE rodland_parity)
file(MAKE_DIRECTORY ${CMAKE_BINARY_DIR}/test_parity_trace)
add_test(NAME parity COMMAND test_parity ${CMAKE_BINARY_DIR}/test_parity_trace)

add_library(rodland_runner STATIC src/runner.c)
target_link_libraries(rodland_runner PUBLIC rodland_core rodland_parity)

add_executable(test_runner tests/test_runner.c)
target_link_libraries(test_runner PRIVATE rodland_runner)
file(MAKE_DIRECTORY ${CMAKE_BINARY_DIR}/test_runner_run)
add_test(NAME runner COMMAND test_runner ${CMAKE_BINARY_DIR}/test_runner_run)

add_executable(parity tools/parity.c)
target_link_libraries(parity PRIVATE rodland_runner rodland_display)
# The first master run (ticket 09), skipped without its data. The port
# covers all of it (port-routines ticket 04), so any difference, stop or
# harness error fails: parity's exit status.
add_test(NAME parity_master1 COMMAND parity tests/fixtures/master1.log work/ref/master1
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(parity_master1 PROPERTIES SKIP_REGULAR_EXPRESSION "can't open")
# The attract demos, no input (widen-parity ticket 02), skipped without its
# data. Its frame 0 caught FadeIn mid-step; frame 2 is the first settled one.
add_test(NAME parity_demo1 COMMAND parity --from 2 tests/fixtures/demo1.log work/ref/demo1
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(parity_demo1 PROPERTIES SKIP_REGULAR_EXPRESSION "can't open")
# Level 0 cleared, into level 1 (widen-parity ticket 03), skipped without its
# data.
add_test(NAME parity_master2 COMMAND parity tests/fixtures/master2.log work/ref/master2
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(parity_master2 PROPERTIES SKIP_REGULAR_EXPRESSION "can't open")
# Levels 0 and 1, game over, the name entry and the table saved, back to
# the attract mode (widen-parity ticket 04), skipped without its data.
add_test(NAME parity_master3 COMMAND parity tests/fixtures/master3.log work/ref/master3
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(parity_master3 PROPERTIES SKIP_REGULAR_EXPRESSION "can't open")
# Level 1 played into the hurry-up and cleared, to the start of level 2
# (playable-level-1 ticket 06), skipped without its data.
add_test(NAME parity_master4 COMMAND parity tests/fixtures/master4.log work/ref/master4
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(parity_master4 PROPERTIES SKIP_REGULAR_EXPRESSION "can't open")
# Level 1 cleared with all of EXTRA, the bonus, picture 2 and into level 2
# (playable-level-1 tickets 08 and 10), skipped without its data. Frame 0
# caught FadeIn mid-step, like demo1.
add_test(NAME parity_master5 COMMAND parity --from 2 tests/fixtures/master5.log work/ref/master5
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(parity_master5 PROPERTIES SKIP_REGULAR_EXPRESSION "can't open")
# master5's EXTRA bonus within a frame budget (extra-frame-cost ticket 02),
# skipped without its data. $1240..$1300 are its circling frames, where
# ticket 01's --cost report found them. 40 ms is two 50 Hz frames: the worst
# frame there measured 2.7 ms unoptimised and 0.6 ms in Release on Apple
# Silicon, so a much slower CI host still passes; it fails only a large
# regression (about 60x in Release), the kind a player sees.
add_test(NAME budget_extra COMMAND parity --budget 40 1240-1300 --from 2 tests/fixtures/master5.log work/ref/master5
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(budget_extra PROPERTIES SKIP_REGULAR_EXPRESSION "can't open")
# Levels 0..2, level 3 (scrolled in, bonuses 1 and 3, an enemy at the
# screen's edge) and into level 4 (untranslated-stops ticket 02), skipped
# without its data.
add_test(NAME parity_master6 COMMAND parity tests/fixtures/master6.log work/ref/master6
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(parity_master6 PROPERTIES SKIP_REGULAR_EXPRESSION "can't open")
# Levels 0..3, level 4 (the first lifts, the lift shot), level 5 (path-4
# enemies), level 6 and into level 7 (untranslated-stops ticket 03),
# skipped without its data.
add_test(NAME parity_master7 COMMAND parity --from 4 tests/fixtures/master7.log work/ref/master7
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(parity_master7 PROPERTIES SKIP_REGULAR_EXPRESSION "can't open")
# Levels 0..6, levels 7..9 (kind 2's shot), the first boss stage and into
# level 10 (untranslated-stops ticket 05), skipped without its data.
add_test(NAME parity_master8 COMMAND parity --from 3 tests/fixtures/master8.log work/ref/master8
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(parity_master8 PROPERTIES SKIP_REGULAR_EXPRESSION "can't open")
# A second run from boot into level 11, with the loading figure walking off
# before level 7 (ticket 05), skipped without its data.
add_test(NAME parity_master8-2 COMMAND parity --from 3 tests/fixtures/master8-2.log work/ref/master8-2
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(parity_master8-2 PROPERTIES SKIP_REGULAR_EXPRESSION "can't open")
# Levels 0..9, the first boss stage, levels 10..13 (kinds 6 and 7, path-5
# enemies), picture 3 and into level 14 (untranslated-stops ticket 06),
# skipped without its data.
add_test(NAME parity_master9 COMMAND parity tests/fixtures/master9.log work/ref/master9
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(parity_master9 PROPERTIES SKIP_REGULAR_EXPRESSION "can't open")
# Levels 0..13, levels 14 and 15 (kind 8's swoop, kind $A's shot) and into
# level 16 (untranslated-stops ticket 07), skipped without its data.
add_test(NAME parity_master10 COMMAND parity tests/fixtures/master10.log work/ref/master10
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(parity_master10 PROPERTIES SKIP_REGULAR_EXPRESSION "can't open")
# Levels 0..16, levels 17..19 (the first cell pairs), the second boss stage
# and into level 20 (untranslated-stops ticket 08), skipped without its data.
add_test(NAME parity_master11 COMMAND parity tests/fixtures/master11.log work/ref/master11
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(parity_master11 PROPERTIES SKIP_REGULAR_EXPRESSION "can't open")
# Levels 0..19 and both boss stages skipped with the pause cheat (Space),
# levels 20..24 (kinds $B and $E, cell pairs on 22) and into level 25
# (untranslated-stops ticket 09), skipped without its data.
add_test(NAME parity_master12 COMMAND parity --from 2 tests/fixtures/master12.log work/ref/master12
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(parity_master12 PROPERTIES SKIP_REGULAR_EXPRESSION "can't open")
# Levels 0..24 and the first two boss stages skipped with the pause cheat
# (Space), levels 25..29 (kinds $C and $D, the first bobbers), the third boss
# stage (TaskBoss18) played, and into level 30 (untranslated-stops ticket 10),
# skipped without its data.
add_test(NAME parity_master13 COMMAND parity --from 4 tests/fixtures/master13.log work/ref/master13
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(parity_master13 PROPERTIES SKIP_REGULAR_EXPRESSION "can't open")
# Levels 0..28 and the first two boss stages skipped with the pause cheat
# (Space), level 29, the third boss stage and levels 30..34 played, and into
# level 35 (untranslated-stops ticket 11), skipped without its data.
add_test(NAME parity_master14 COMMAND parity --from 3 tests/fixtures/master14.log work/ref/master14
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(parity_master14 PROPERTIES SKIP_REGULAR_EXPRESSION "can't open")
# Levels 0..34 and the first three boss stages skipped with the pause cheat
# (Space), levels 35..39, picture 4, the last boss stage (TaskBoss19), the
# ending (picture 5) and the high-score entry played (untranslated-stops
# ticket 12), skipped without its data.
add_test(NAME parity_master15 COMMAND parity tests/fixtures/master15.log work/ref/master15
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(parity_master15 PROPERTIES SKIP_REGULAR_EXPRESSION "can't open")
# Player 2 alone on port 0 from boot: levels 0..4, the EXTRA bonus, game
# over and the name entry (two-player ticket 04), skipped without its data.
add_test(NAME parity_master16 COMMAND parity tests/fixtures/master16.log work/ref/master16
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(parity_master16 PROPERTIES SKIP_REGULAR_EXPRESSION "can't open")
# Two players from boot, player 2 on the port-0 keys: kills between players,
# player 2 out while player 1 plays on, both game overs and name entries
# (two-player ticket 05), skipped without its data.
add_test(NAME parity_master17 COMMAND parity tests/fixtures/master17.log work/ref/master17
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(parity_master17 PROPERTIES SKIP_REGULAR_EXPRESSION "can't open")
# The boot path, from the bootblock to master1's frame 0 (widen-parity
# ticket 05), skipped without its data.
add_test(NAME parity_boot COMMAND parity --boot work/ref/master1 WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(parity_boot PROPERTIES SKIP_REGULAR_EXPRESSION "can't open")
# A session played live from boot and saved by rodland (playable-level-1
# ticket 05), extended as stretches close: now through the last boss and
# the ending (untranslated-stops ticket 12). Replayed twice, skipped without
# the ADF.
add_test(NAME session1 COMMAND parity --session tests/fixtures/session1.log WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(session1 PROPERTIES SKIP_REGULAR_EXPRESSION "can't open")
# A live two-player game from boot to the high-score table, player 2 on the
# port-0 keys (two-player ticket 05). Replayed twice, skipped without the ADF.
add_test(NAME session2 COMMAND parity --session tests/fixtures/session2.log WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(session2 PROPERTIES SKIP_REGULAR_EXPRESSION "can't open")
# The display model against FS-UAE screenshots (playable-level-1 ticket 02),
# skipped without the run's screenshots.
add_test(NAME screenshots_shots1 COMMAND rodland-render --check work/ref/shots1
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(screenshots_shots1 PROPERTIES SKIP_REGULAR_EXPRESSION "can't open")

# Musashi (ADR 0005), for the differential tests only; nothing that ships
# links it. Upstream has no tags, so it's pinned to a commit.
FetchContent_Declare(musashi
  URL https://github.com/kstenerud/Musashi/archive/313ebf1bd9f4d0d93341eb5ce21fd8a119e9dbdd.tar.gz
  URL_HASH SHA256=8bed9e28e7e5377256d41aff80a99c9e917a24e7392d9219e1c45c40ad4000e5)
FetchContent_MakeAvailable(musashi)
add_executable(m68kmake ${musashi_SOURCE_DIR}/m68kmake.c)
set(MUSASHI_GEN ${CMAKE_BINARY_DIR}/musashi)
file(MAKE_DIRECTORY ${MUSASHI_GEN})
add_custom_command(OUTPUT ${MUSASHI_GEN}/m68kops.c ${MUSASHI_GEN}/m68kops.h
  COMMAND m68kmake ${MUSASHI_GEN} ${musashi_SOURCE_DIR}/m68k_in.c
  DEPENDS m68kmake ${musashi_SOURCE_DIR}/m68k_in.c)
add_library(musashi STATIC ${musashi_SOURCE_DIR}/m68kcpu.c ${MUSASHI_GEN}/m68kops.c
  ${musashi_SOURCE_DIR}/m68kdasm.c ${musashi_SOURCE_DIR}/softfloat/softfloat.c)
target_include_directories(musashi SYSTEM PUBLIC ${musashi_SOURCE_DIR} ${MUSASHI_GEN})
# Musashi's own warnings aren't ours to fix
if(MSVC)
  target_compile_options(m68kmake PRIVATE /w)
  target_compile_options(musashi PRIVATE /w)
else()
  target_compile_options(m68kmake PRIVATE -w)
  target_compile_options(musashi PRIVATE -w)
  target_link_libraries(musashi PUBLIC m)
endif()

# RE tools on Musashi, never shipped: the original under the port's frame
# model (what it runs, and whether parity is reachable), and a disassembler.
add_executable(oracle tools/oracle.c)
target_link_libraries(oracle PRIVATE rodland_parity rodland_core musashi)
add_executable(dis68k tools/dis68k.c)
target_link_libraries(dis68k PRIVATE musashi)

add_library(rodland_diff STATIC tests/diff.c)
target_include_directories(rodland_diff PUBLIC tests)
target_link_libraries(rodland_diff PUBLIC rodland_core rodland_parity musashi)

add_executable(test_diff tests/test_diff.c)
target_link_libraries(test_diff PRIVATE rodland_diff)
add_test(NAME diff COMMAND test_diff WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(diff PROPERTIES SKIP_REGULAR_EXPRESSION "skip: ")

add_executable(test_routines tests/test_routines.c)
target_link_libraries(test_routines PRIVATE rodland_diff)
add_test(NAME routines COMMAND test_routines WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(routines PROPERTIES SKIP_REGULAR_EXPRESSION "skip: ")
