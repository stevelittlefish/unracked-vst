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

add_library(eurorack_clouds STATIC
  clouds/dsp/correlator.cc
  clouds/dsp/granular_processor.cc
  clouds/dsp/mu_law.cc
  clouds/dsp/pvoc/frame_transformation.cc
  clouds/dsp/pvoc/phase_vocoder.cc
  clouds/dsp/pvoc/stft.cc
  clouds/resources.cc)
target_link_libraries(eurorack_clouds PUBLIC eurorack_stmlib)
set_target_properties(eurorack_clouds PROPERTIES POSITION_INDEPENDENT_CODE ON)
# -fwrapv: Clouds relies on signed shifts wrapping, as they do on ARM
# (docs/upstream.md).
target_compile_options(eurorack_clouds PRIVATE -w -fwrapv)
target_compile_options(eurorack_clouds PUBLIC
  -include ${CMAKE_CURRENT_SOURCE_DIR}/mb_shim.h)
