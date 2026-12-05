# Mutable Instruments DSP, built for the desktop. TEST selects stmlib's
# portable code paths instead of ARM assembly.

add_library(eurorack_stmlib STATIC
  stmlib/dsp/atan.cc
  stmlib/dsp/units.cc
  stmlib/utils/random.cc)
target_include_directories(eurorack_stmlib PUBLIC .)
target_compile_definitions(eurorack_stmlib PUBLIC TEST)
set_target_properties(eurorack_stmlib PROPERTIES POSITION_INDEPENDENT_CODE ON)

add_library(eurorack_beads STATIC
  beads/dsp/delay_clock.cc
  beads/dsp/delay_controller.cc
  beads/dsp/mu_law.cc
  beads/dsp/processor.cc
  beads/dsp/synth.cc
  beads/dsp/trigger_generator.cc
  beads/resources.cc)
target_link_libraries(eurorack_beads PUBLIC eurorack_stmlib)
set_target_properties(eurorack_beads PROPERTIES POSITION_INDEPENDENT_CODE ON)
# Upstream code: don't drown our own warnings in its.
target_compile_options(eurorack_beads PRIVATE -w)
# Public: our own code includes the same headers.
target_compile_options(eurorack_beads PUBLIC
  -include ${CMAKE_CURRENT_SOURCE_DIR}/mb_shim.h)
target_compile_options(eurorack_stmlib PRIVATE -w)
