cmake_minimum_required(VERSION 3.16)
project(unracked CXX C)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

# The release version. CI sets it from the git tag (v1.2.3 -> 1.2.3);
# plugins report it to hosts through MB_VERSION_*.
set(UNRACKED_VERSION "1.0.5" CACHE STRING "Release version, MAJOR.MINOR.PATCH")
if(NOT UNRACKED_VERSION MATCHES "^([0-9]+)\\.([0-9]+)\\.([0-9]+)$")
  message(FATAL_ERROR "UNRACKED_VERSION must be MAJOR.MINOR.PATCH, got '${UNRACKED_VERSION}'")
endif()
add_compile_definitions(
  MB_VERSION_MAJOR=${CMAKE_MATCH_1}
  MB_VERSION_MINOR=${CMAKE_MATCH_2}
  MB_VERSION_PATCH=${CMAKE_MATCH_3})

# Plugin formats to build. "au" (macOS only, experimental) is built by its
# own CI job with -DUNRACKED_FORMATS=au; see docs/releasing.md.
set(UNRACKED_FORMATS "vst3;clap" CACHE STRING "Plugin formats: vst3, clap, au")

# Plugins carry their own C++ runtime, so they load on any distribution
# (and Windows version) whatever compiler the host was built with.
# Windows: everything static, so no MinGW DLLs (libwinpthread etc.) need
# to sit beside the plugin; only system DLLs and the UCRT remain.
if(WIN32)
  add_link_options(-static)
elseif(UNIX AND NOT APPLE)
  add_link_options(-static-libstdc++ -static-libgcc)
endif()

add_subdirectory(third_party/dpf)
add_subdirectory(third_party/eurorack)


# Shared code for all plugins.
add_library(mb_common STATIC src/mb_resample.cpp src/mb_audio_file.cpp)
target_include_directories(mb_common PUBLIC src)
# Audio file decoders (public domain / MIT-0), used only by mb_audio_file.
target_include_directories(mb_common PRIVATE third_party/dr_libs third_party/stb)
set_target_properties(mb_common PROPERTIES POSITION_INDEPENDENT_CODE ON)

enable_testing()
add_executable(test_resample tests/test_resample.cpp)
target_link_libraries(test_resample mb_common)
add_test(NAME resample COMMAND test_resample)
add_executable(test_audio_file tests/test_audio_file.cpp)
target_link_libraries(test_audio_file mb_common)
add_test(NAME audio_file COMMAND test_audio_file ${CMAKE_CURRENT_BINARY_DIR}/test_audio_file.wav)

add_subdirectory(plugins/granular1)
add_subdirectory(plugins/granular2)
add_subdirectory(plugins/macro1)
add_subdirectory(plugins/macro2)
add_subdirectory(plugins/physical)
add_subdirectory(plugins/resonator)
add_subdirectory(plugins/resonator_instrument)

# Offline CLAP host for tests (see tests/clap_render.cpp).
add_executable(clap_render tests/clap_render.cpp)
target_include_directories(clap_render PRIVATE third_party/dpf/distrho/src)
target_link_libraries(clap_render ${CMAKE_DL_LIBS})

# Opens a plugin's window for screenshots on Xvfb (see tests/shot.sh).
# Linux only: it drives the window through X11.
if(UNIX AND NOT APPLE)
  add_executable(clap_gui_shot tests/clap_gui_shot.cpp)
  target_include_directories(clap_gui_shot PRIVATE third_party/dpf/distrho/src)
  target_link_libraries(clap_gui_shot ${CMAKE_DL_LIBS} X11)
endif()
