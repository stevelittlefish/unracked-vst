cmake_minimum_required(VERSION 3.16)
project(mutabubble CXX C)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

add_subdirectory(third_party/dpf)
add_subdirectory(third_party/eurorack)


# Shared code for all plugins.
add_library(mb_common STATIC src/mb_resample.cpp)
target_include_directories(mb_common PUBLIC src)
set_target_properties(mb_common PROPERTIES POSITION_INDEPENDENT_CODE ON)

enable_testing()
add_executable(test_resample tests/test_resample.cpp)
target_link_libraries(test_resample mb_common)
add_test(NAME resample COMMAND test_resample)

add_subdirectory(plugins/granular1)
add_subdirectory(plugins/granular2)
add_subdirectory(plugins/macro1)
add_subdirectory(plugins/macro2)

# Offline CLAP host for tests (see tests/clap_render.cpp).
add_executable(clap_render tests/clap_render.cpp)
target_include_directories(clap_render PRIVATE third_party/dpf/distrho/src)
target_link_libraries(clap_render ${CMAKE_DL_LIBS})

# Opens a plugin's window for screenshots on Xvfb (see tests/shot.sh).
add_executable(clap_gui_shot tests/clap_gui_shot.cpp)
target_include_directories(clap_gui_shot PRIVATE third_party/dpf/distrho/src)
target_link_libraries(clap_gui_shot ${CMAKE_DL_LIBS} X11)
