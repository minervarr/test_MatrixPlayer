# test_MatrixPlayer: the assert-based tests of Matrix Player (plain assert(), no framework), the
# synthetic-library generator and the optional vk_compute benchmark.
#
# The program lives in a SIBLING repository (src_MatrixPlayer, with its submodules checked out:
# git submodule update --init --recursive); the documentation in another sibling (doc_MatrixPlayer).
# The shared engines are bundled submodules of src_MatrixPlayer; only the optional src_VkCompute is a sibling.
# Nothing is nested; override any path with the cache variables:
#
#   cmake -S test_MatrixPlayer -B build -G Ninja && cmake --build build && ctest --test-dir build
#   (-DMP_SRC_DIR=... -DMP_DOC_DIR=... -DVK_CANVAS_DIR=... -DFONT_ENGINE_DIR=... -DVKC_DIR=...)
#
# Needs a Linux desktop toolchain (Vulkan headers, Wayland, slangc) because the program is built too.
# The Android app is NOT built or tested from here. Windows is out of scope.
# test_MatrixPlayer: tests, developer tools and benchmarks of Matrix Player, and the top-level build that
# compiles src_MatrixPlayer. Plain assert() tests (no framework), the synthetic-library generator, the
# decoder probe, the headless UI capture, theme_pack, icon_preview and the optional vk_compute benchmark.
#
# Siblings (nothing is nested; override any path with the cache variables):
#   src_MatrixPlayer        the essential code (libraries matrix_core, matrix_gui), with its submodules checked out
#   src_linux_MatrixPlayer  the Linux application (optional): when present on Linux the real program is built
#                           too, and the tests of the Linux glue and ui_capture become available
#   (the canvas and font engines are submodules inside src_MatrixPlayer: third_party/src_VkCanvasLbLaw)
#   src_VkCompute (optional benchmark)
#
#   cmake -S test_MatrixPlayer -B build -G Ninja && cmake --build build && ctest --test-dir build
#   (-DMP_SRC_DIR=... -DMP_LINUX_DIR=... -DMP_DOC_DIR=... -DVK_CANVAS_DIR=... -DFONT_ENGINE_DIR=... -DVKC_DIR=...)
#
# Needs a Linux desktop toolchain (Vulkan headers, Wayland, slangc). The Android app is NOT built here and
# Windows is out of scope (its leftovers wait in windows_pending/).
cmake_minimum_required(VERSION 3.22)
project(matrix_player_tests LANGUAGES C CXX)

set(MP_SRC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../src_MatrixPlayer" CACHE PATH
    "Path of the essential repository (src_MatrixPlayer)")
set(MP_LINUX_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../src_linux_MatrixPlayer" CACHE PATH
    "Path of the Linux application repository (src_linux_MatrixPlayer), optional")
set(MP_DOC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../doc_MatrixPlayer" CACHE PATH
    "Path of the documentation repository (doc_MatrixPlayer)")
set(VKC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../src_VkCompute" CACHE PATH
    "src_VkCompute checkout (optional: only for the matrix_vkc_bench benchmark)")

get_filename_component(MP_SRC_DIR "${MP_SRC_DIR}" ABSOLUTE BASE_DIR "${CMAKE_BINARY_DIR}")
get_filename_component(MP_LINUX_DIR "${MP_LINUX_DIR}" ABSOLUTE BASE_DIR "${CMAKE_BINARY_DIR}")
get_filename_component(MP_DOC_DIR "${MP_DOC_DIR}" ABSOLUTE BASE_DIR "${CMAKE_BINARY_DIR}")
if(NOT EXISTS "${MP_SRC_DIR}/CMakeLists.txt" OR NOT EXISTS "${MP_SRC_DIR}/src/variants.cpp")
  message(FATAL_ERROR
    "test_MatrixPlayer: the essential code (src_MatrixPlayer) was not found at '${MP_SRC_DIR}'.\n"
    "Clone/place src_MatrixPlayer next to test_MatrixPlayer, or pass -DMP_SRC_DIR=/path/to/src_MatrixPlayer.")
endif()
set(MP_HAVE_LINUX OFF)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND EXISTS "${MP_LINUX_DIR}/CMakeLists.txt")
  set(MP_HAVE_LINUX ON)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# The tests were Debug-only in the monolith; here Debug is simply the default for this repository.
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type" FORCE)
endif()

# The program as a subproject: the Linux application (which pulls in src_MatrixPlayer) when available,
# else the essential libraries alone. Either hands its global compiler flags (-fno-math-errno,
# -ffp-contract=off) back to this scope.
if(MP_HAVE_LINUX)
  set(MATRIX_SRC_DIR "${MP_SRC_DIR}" CACHE PATH "src_MatrixPlayer checkout" FORCE)
  add_subdirectory("${MP_LINUX_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/program")
  set(LINUX "${MP_LINUX_DIR}")
else()
  add_subdirectory("${MP_SRC_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/program")
endif()

# Developer tools: opens a file with the player's own Decoder (used by the Music Audio Creator release
# checks) and the standalone Windows-only audio A/B comparison tool (its Windows leftovers wait in windows_pending).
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
                     "Windows-only: ignored on this platform.")
endif()
set(SRC "${MP_SRC_DIR}")

enable_testing()

# ---------------------------------------------------------------------------
# Same target names and test names as the monolith. Each test links the REAL sources it exercises and
# NOTHING else, which is the property worth protecting more than the assertions themselves.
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

# ---- core: pure logic (src_MatrixPlayer/src, include) ------------------------
set(CORE ${SRC})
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

# ---- gui: pure logic (src_MatrixPlayer/gui/src) -----------------------------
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
mp_add_test(a2dp_vendor_test SOURCES tests/gui/a2dp_vendor_test.cc INCLUDES ${GUI})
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
mp_add_test(ui_text_test SOURCES tests/gui/ui_text_test.cc
            INCLUDES ${GUI} ${VK_CANVAS_DIR}/app_shell)

# ---- Linux glue (src_linux_MatrixPlayer/glue/os): the headers and sources live in the platform repository ----
if(MP_HAVE_LINUX)
  set(GLUE ${LINUX}/glue)
  mp_add_test(speaker_volume_test SOURCES tests/gui/speaker_volume_test.cc INCLUDES ${GUI} ${GLUE})
  mp_add_test(pipewire_codec_test SOURCES tests/gui/pipewire_codec_test.cc INCLUDES ${GUI} ${GLUE})
  mp_add_test(bt_claim_test SOURCES tests/gui/bt_claim_test.cc ${GLUE}/os/bt_claim.cc
              INCLUDES ${GUI} ${GLUE})
endif()

# ---- Developer tools that compile the application's own sources (Linux, Debug) -----------------------
if(MP_HAVE_LINUX AND CMAKE_BUILD_TYPE STREQUAL "Debug")
  # theme_pack: import and export a folder of theme files.
  add_executable(theme_pack tools/theme_pack/main.cc ${GUI}/theme_catalog.cc)
  target_include_directories(theme_pack PRIVATE ${GUI} ${VK_CANVAS_DIR}/app_shell)
  target_compile_options(theme_pack PRIVATE -Wall)
  target_link_libraries(theme_pack PRIVATE vce_color)

  # icon_preview: standalone window showing ONLY the icons, at a ladder of sizes plus the sizes the app
  # really draws them at. It drives WaylandDisplay/WaylandWindow directly rather than going through Host.
  add_executable(icon_preview tools/icon_preview/main.cc ${GUI}/ui_icons.cc ${GUI}/ui_icons_draw.cc)
  target_include_directories(icon_preview PRIVATE ${GUI} ${VK_CANVAS_DIR}/app_shell
      ${CMAKE_BINARY_DIR}/generated ${LINUX}/glue/wayland)
  target_compile_options(icon_preview PRIVATE -Wall)
  add_dependencies(icon_preview compile_shared_shaders compile_shared_compute_shaders
      compile_vk_canvas_shaders generate_ui_min_text_size)
  target_link_libraries(icon_preview PRIVATE app_shell vk_canvas_engine vk_canvas_text vk_canvas_ui
      vk_canvas_wayland vce_color)

  # matrix_ui_capture: headless PNG screenshots of the REAL UI (no window, no compositor, no DAC):
  # VK_EXT_headless_surface plus a Host that answers "there is no window". It compiles the app's own
  # sources a second time with MATRIX_UI_CAPTURE defined (which exposes PlayerWindow::captureGoTo/
  # captureFrame): the object list of matrix_gui, minus gui_main.cc (the tool has its own main).
  get_target_property(_gdir matrix_gui SOURCE_DIR)
  get_target_property(_gsrc matrix_gui SOURCES)
  set(_capture_sources tools/ui_capture/main.cc)
  foreach(_s ${_gsrc})
    if(NOT _s MATCHES "gui_main\\.cc$")
      if(IS_ABSOLUTE "${_s}")
        list(APPEND _capture_sources "${_s}")
      else()
        list(APPEND _capture_sources "${_gdir}/${_s}")
      endif()
    endif()
  endforeach()
  find_package(Threads REQUIRED)
  add_executable(matrix_ui_capture ${_capture_sources} ${MATRIX_LINUX_SOURCES})
  target_compile_definitions(matrix_ui_capture PRIVATE MATRIX_UI_CAPTURE ${MATRIX_LINUX_DEFS})
  target_include_directories(matrix_ui_capture PRIVATE ${GUI} ${SRC}/third_party ${CMAKE_BINARY_DIR}/generated
      ${LINUX}/glue ${LINUX}/glue/wayland ${VK_CANVAS_DIR}/gpu ${VK_CANVAS_DIR}/app_shell
      ${SRC}/framework/src_AudioEngine ${VK_CANVAS_DIR}/first_party/img_decode_kit)
  target_compile_options(matrix_ui_capture PRIVATE -Wall)
  add_dependencies(matrix_ui_capture compile_shared_shaders compile_shared_compute_shaders
      compile_vk_canvas_shaders generate_ui_min_text_size)
  target_link_libraries(matrix_ui_capture PRIVATE app_shell matrix_core ae_usb ${MATRIX_LINUX_LIBS}
      sqlite3 soxr turbojpeg-static vk_canvas_engine vk_canvas_text vk_canvas_ui Threads::Threads)
endif()

# ---- matrix_vkc_bench (P4.5: vk_compute vs the CPU path; OPTIONAL, Linux-only; a benchmark, not a test) ----
# vk_compute is a sibling checkout found through VKC_DIR (default ../src_VkCompute). When it is absent,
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
