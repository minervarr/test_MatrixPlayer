# test-matrix-player: the assert-based tests of Matrix Player (plain assert(), no framework), the
# synthetic-library generator and the optional vk_compute benchmark.
#
# The program lives in a SIBLING repository (src-matrix-player, with its submodules checked out:
# git submodule update --init --recursive); the documentation in another sibling (doc-matrix-player).
# The shared engines are siblings too (src-vulkan-canvas-engine, src-vulkan-font-engine, optional src-vulkan-compute-engine).
# Nothing is nested; override any path with the cache variables:
#
#   cmake -S test-matrix-player -B build -G Ninja && cmake --build build && ctest --test-dir build
#   (-DMP_SRC_DIR=... -DMP_DOC_DIR=... -DVK_CANVAS_DIR=... -DFONT_ENGINE_DIR=... -DVKC_DIR=...)
#
# Needs a Linux desktop toolchain (Vulkan headers, Wayland, slangc) because the program is built too.
# The Android app is NOT built or tested from here. Windows is out of scope.
cmake_minimum_required(VERSION 3.22)
project(matrix_player_tests LANGUAGES C CXX)

set(MP_SRC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../src-matrix-player" CACHE PATH
    "Path of the Matrix Player repository (src-matrix-player)")
set(MP_DOC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../doc-matrix-player" CACHE PATH
    "Path of the Matrix Player documentation repository (doc-matrix-player)")
set(VKC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../src-vulkan-compute-engine" CACHE PATH
    "src-vulkan-compute-engine checkout (optional: only for the matrix_vkc_bench benchmark)")

get_filename_component(MP_SRC_DIR "${MP_SRC_DIR}" ABSOLUTE BASE_DIR "${CMAKE_BINARY_DIR}")
get_filename_component(MP_DOC_DIR "${MP_DOC_DIR}" ABSOLUTE BASE_DIR "${CMAKE_BINARY_DIR}")
if(NOT EXISTS "${MP_SRC_DIR}/CMakeLists.txt" OR NOT EXISTS "${MP_SRC_DIR}/core/src/variants.cpp")
  message(FATAL_ERROR
    "test-matrix-player: the program (src-matrix-player) was not found at '${MP_SRC_DIR}'.\n"
    "Clone/place src-matrix-player next to test-matrix-player, or pass -DMP_SRC_DIR=/path/to/src-matrix-player.")
endif()
if(NOT EXISTS "${MP_DOC_DIR}/README.md")
  message(STATUS "test-matrix-player: doc-matrix-player not found at '${MP_DOC_DIR}' (no test needs it).")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# The tests were Debug-only in the monolith; here Debug is simply the default for this repository.
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type" FORCE)
endif()

# The program (matrix_core, matrix_player, the engines it pulls in...) as a subproject. It also hands
# its global compiler flags (-fno-math-errno, -ffp-contract=off) back to this scope.
add_subdirectory("${MP_SRC_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/program")

# Developer tools (moved out of src-matrix-player): opens a file with the player's own Decoder (used by the
# Music Audio Creator release checks) and the standalone Windows-only audio A/B comparison tool.
add_executable(matrix_decoder_probe tools/decoder_probe.cpp)
target_link_libraries(matrix_decoder_probe PRIVATE matrix_core)
option(MATRIX_BUILD_AB_TEST "Build the standalone audio A/B comparison tool (tools/ab_test.cpp, Windows only)" OFF)
if(MATRIX_BUILD_AB_TEST AND WIN32)
    add_executable(matrix_ab_test tools/ab_test.cpp)
    set_target_properties(matrix_ab_test PROPERTIES WIN32_EXECUTABLE FALSE)
    if(MSVC)
        target_compile_options(matrix_ab_test PRIVATE /W3)
    else()
        target_compile_options(matrix_ab_test PRIVATE -Wall)
    endif()
    target_compile_definitions(matrix_ab_test PRIVATE NOMINMAX)
    target_link_libraries(matrix_ab_test PRIVATE ae_usb winusb setupapi avrt)
elseif(MATRIX_BUILD_AB_TEST)
    message(WARNING "MATRIX_BUILD_AB_TEST uses <windows.h> directly and is "
                     "Windows-only — ignored on this platform.")
endif()
set(SRC "${MP_SRC_DIR}")

enable_testing()

# ---------------------------------------------------------------------------
# Same target names and test names as the monolith (they were in core/CMakeLists.txt and
# gui/CMakeLists.txt, and were never registered with ctest: they were run by hand).
# Each test links the REAL sources it exercises and NOTHING else, which is the property worth
# protecting more than the assertions themselves.
# ---------------------------------------------------------------------------
function(mp_add_test name)
  cmake_parse_arguments(T "" "" "SOURCES;INCLUDES;LIBS;OPTIONS" ${ARGN})
  add_executable(${name} ${T_SOURCES})
  target_include_directories(${name} PRIVATE ${T_INCLUDES})
  if(T_LIBS)
    target_link_libraries(${name} PRIVATE ${T_LIBS})
  endif()
  if(MSVC)
    target_compile_options(${name} PRIVATE /W3 /utf-8)
  elseif(T_OPTIONS)
    target_compile_options(${name} PRIVATE ${T_OPTIONS})
  else()
    target_compile_options(${name} PRIVATE -Wall)
  endif()
  add_test(NAME ${name} COMMAND ${name})
endfunction()

# ---- core: pure logic (src/core) -------------------------------------------
set(CORE ${SRC}/core)
mp_add_test(variants_test SOURCES tests/core/variants_test.cc ${CORE}/src/variants.cpp
            INCLUDES ${CORE}/include)
mp_add_test(stats_test
            SOURCES tests/core/stats_test.cc ${CORE}/src/db.cpp ${CORE}/src/db_stats.cpp
                    ${CORE}/src/stats.cpp ${CORE}/src/variants.cpp
            INCLUDES ${CORE}/include ${CORE}/src ${SRC}/third_party
            LIBS sqlite3)
mp_add_test(facets_test SOURCES tests/core/facets_test.cc ${CORE}/src/facets.cpp
            INCLUDES ${CORE}/include)
mp_add_test(credits_test SOURCES tests/core/credits_test.cc ${CORE}/src/credits.cpp
            INCLUDES ${CORE}/include)
mp_add_test(streamer_db_test SOURCES tests/core/streamer_db_test.cc ${CORE}/src/streamer_db.cpp
            INCLUDES ${CORE}/include ${SRC}/third_party
            LIBS sqlite3 arc_fs)
mp_add_test(scan_source_test SOURCES tests/core/scan_source_test.cc
            INCLUDES ${CORE}/include ${SRC}/third_party
            LIBS matrix_core arc_fs)
mp_add_test(mp3_scan_test SOURCES tests/core/mp3_scan_test.cc
            INCLUDES ${CORE}/include ${SRC}/third_party
            LIBS matrix_core arc_fs)

# Writes a small, fixed synthetic music library (sine-tone WAVs) so the GUI's views and the grouping
# rules can be exercised without a real collection. A developer tool, not a test: no add_test.
add_executable(matrix_fixture_gen tools/fixture_gen.cpp ${CORE}/src/variants.cpp)
target_include_directories(matrix_fixture_gen PRIVATE ${CORE}/include ${SRC}/third_party)
if(MSVC)
  target_compile_options(matrix_fixture_gen PRIVATE /W3 /utf-8)
else()
  target_compile_options(matrix_fixture_gen PRIVATE -Wall)
endif()

# ---- gui: pure logic (src/gui/src) -----------------------------------------
set(GUI ${SRC}/gui/src)
mp_add_test(rail_layout_test
            SOURCES tests/gui/rail_layout_test.cc ${GUI}/rail_layout.cc
                    ${VK_CANVAS_DIR}/app_shell/ui_orientation.cc
            INCLUDES ${GUI} ${VK_CANVAS_DIR}/app_shell LIBS vce_color)
mp_add_test(ui_icons_test SOURCES tests/gui/ui_icons_test.cc ${GUI}/ui_icons.cc
            INCLUDES ${GUI} ${VK_CANVAS_DIR}/app_shell LIBS vce_color)
mp_add_test(scroll_test SOURCES tests/gui/scroll_test.cc ${GUI}/grid_layout.cc
            INCLUDES ${GUI} ${VK_CANVAS_DIR}/app_shell LIBS vce_color)
mp_add_test(wrap_cache_test SOURCES tests/gui/wrap_cache_test.cc INCLUDES ${GUI})
mp_add_test(speaker_volume_test SOURCES tests/gui/speaker_volume_test.cc INCLUDES ${GUI})
mp_add_test(a2dp_vendor_test SOURCES tests/gui/a2dp_vendor_test.cc INCLUDES ${GUI})
mp_add_test(pipewire_codec_test SOURCES tests/gui/pipewire_codec_test.cc INCLUDES ${GUI})
if(TARGET sonyCore)
  mp_add_test(headphone_state_test
              SOURCES tests/gui/headphone_state_test.cc ${GUI}/os/headphone_state.cc
              INCLUDES ${GUI} LIBS sonyCore)
endif()
mp_add_test(album_stage_test SOURCES tests/gui/album_stage_test.cc INCLUDES ${GUI}
            OPTIONS -Wall -Wextra)
mp_add_test(grid_layout_test SOURCES tests/gui/grid_layout_test.cc ${GUI}/grid_layout.cc
            INCLUDES ${GUI})
mp_add_test(terminus_glyph_test SOURCES tests/gui/terminus_glyph_test.cc ${GUI}/terminus_glyph.cc
            INCLUDES ${GUI} ${VK_CANVAS_DIR}/app_shell LIBS vce_color)
mp_add_test(pixel_marks_test SOURCES tests/gui/panels/pixel_marks_test.cc ${GUI}/terminus_glyph.cc
            INCLUDES ${GUI} ${VK_CANVAS_DIR}/app_shell LIBS vce_color)
mp_add_test(theme_test SOURCES tests/gui/theme_test.cc ${GUI}/theme_catalog.cc
            INCLUDES ${GUI} ${VK_CANVAS_DIR}/app_shell LIBS vce_color)
if(NOT WIN32)  # the module is Linux-only (BlueZ drop-in); the test never touches the machine
  mp_add_test(bt_claim_test SOURCES tests/gui/bt_claim_test.cc ${GUI}/os/bt_claim.cc
              INCLUDES ${GUI})
endif()
mp_add_test(ui_text_test SOURCES tests/gui/ui_text_test.cc
            INCLUDES ${GUI} ${VK_CANVAS_DIR}/app_shell)

# ---- matrix_vkc_bench (P4.5: vk_compute vs the CPU path; OPTIONAL, Linux-only; a benchmark, not a test) ----
# vk_compute is a sibling checkout found through VKC_DIR (default ../src-vulkan-compute-engine). When it is absent,
# or the Vulkan headers/glslc are missing, this block is skipped. Nothing in the player links it.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND EXISTS "${VKC_DIR}/cmake/vk_compute_optional.cmake")
  include("${VKC_DIR}/cmake/vk_compute_optional.cmake")
endif()
if(NOT COMMAND vkc_use_optional)
  function(vkc_use_optional out)
    set(${out} OFF PARENT_SCOPE)
  endfunction()
  function(vkc_link_optional)
  endfunction()
endif()
set(MATRIX_VKC_FOUND OFF)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  vkc_use_optional(MATRIX_VKC_FOUND)
endif()
find_program(MATRIX_GLSLC glslc)
if(MATRIX_VKC_FOUND AND MATRIX_GLSLC)
  set(_vb ${CMAKE_BINARY_DIR}/vkc_bench)
  file(MAKE_DIRECTORY ${_vb})
  foreach(_k resize_h resize_v)
    add_custom_command(OUTPUT ${_vb}/${_k}.inc
      COMMAND ${MATRIX_GLSLC} --target-env=vulkan1.2 -O -mfmt=c
              -o ${_vb}/${_k}.inc ${CMAKE_CURRENT_SOURCE_DIR}/tools/vkc_bench/${_k}.comp
      DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tools/vkc_bench/${_k}.comp VERBATIM)
  endforeach()
  add_executable(matrix_vkc_bench tools/vkc_bench_mp.cpp ${_vb}/resize_h.inc ${_vb}/resize_v.inc)
  target_include_directories(matrix_vkc_bench PRIVATE ${_vb})
  target_link_libraries(matrix_vkc_bench PRIVATE img_decode_kit turbojpeg-static)
  vkc_link_optional(matrix_vkc_bench)
  target_compile_options(matrix_vkc_bench PRIVATE -Wall)
  message(STATUS "matrix_vkc_bench: enabled (vk_compute at ${VKC_DIR})")
else()
  message(STATUS "matrix_vkc_bench: skipped (vk_compute or glslc not available, or not Linux)")
endif()
