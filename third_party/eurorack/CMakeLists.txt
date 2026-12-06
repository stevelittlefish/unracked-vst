# Mutable Instruments DSP, built for the desktop. TEST selects stmlib's
# portable code paths instead of ARM assembly.

add_library(eurorack_stmlib STATIC
  stmlib/dsp/atan.cc
  stmlib/dsp/units.cc
  stmlib/utils/random.cc)
target_include_directories(eurorack_stmlib PUBLIC .)
target_compile_definitions(eurorack_stmlib PUBLIC TEST)
# MinGW lays out bit-fields as MSVC does unless told otherwise, which
# makes Beads' packed 12-bit delay-line items 4 bytes instead of 3 and
# overruns its buffers. Public: every file including the DSP headers
# must agree on the layout.
if(MINGW)
  target_compile_options(eurorack_stmlib PUBLIC -mno-ms-bitfields)
endif()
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

add_library(eurorack_plaits STATIC
  plaits/dsp/chords/chord_bank.cc
  plaits/dsp/engine2/chiptune_engine.cc
  plaits/dsp/engine2/phase_distortion_engine.cc
  plaits/dsp/engine2/six_op_engine.cc
  plaits/dsp/engine2/string_machine_engine.cc
  plaits/dsp/engine2/virtual_analog_vcf_engine.cc
  plaits/dsp/engine2/wave_terrain_engine.cc
  plaits/dsp/engine/additive_engine.cc
  plaits/dsp/engine/bass_drum_engine.cc
  plaits/dsp/engine/chord_engine.cc
  plaits/dsp/engine/fm_engine.cc
  plaits/dsp/engine/grain_engine.cc
  plaits/dsp/engine/hi_hat_engine.cc
  plaits/dsp/engine/modal_engine.cc
  plaits/dsp/engine/noise_engine.cc
  plaits/dsp/engine/particle_engine.cc
  plaits/dsp/engine/snare_drum_engine.cc
  plaits/dsp/engine/speech_engine.cc
  plaits/dsp/engine/string_engine.cc
  plaits/dsp/engine/swarm_engine.cc
  plaits/dsp/engine/virtual_analog_engine.cc
  plaits/dsp/engine/waveshaping_engine.cc
  plaits/dsp/engine/wavetable_engine.cc
  plaits/dsp/fm/algorithms.cc
  plaits/dsp/fm/dx_units.cc
  plaits/dsp/physical_modelling/modal_voice.cc
  plaits/dsp/physical_modelling/resonator.cc
  plaits/dsp/physical_modelling/string.cc
  plaits/dsp/physical_modelling/string_voice.cc
  plaits/dsp/speech/lpc_speech_synth.cc
  plaits/dsp/speech/lpc_speech_synth_controller.cc
  plaits/dsp/speech/lpc_speech_synth_phonemes.cc
  plaits/dsp/speech/lpc_speech_synth_words.cc
  plaits/dsp/speech/naive_speech_synth.cc
  plaits/dsp/speech/sam_speech_synth.cc
  plaits/dsp/voice.cc
  plaits/resources.cc
)
target_link_libraries(eurorack_plaits PUBLIC eurorack_stmlib)
set_target_properties(eurorack_plaits PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_options(eurorack_plaits PRIVATE -w)
target_compile_options(eurorack_plaits PUBLIC
  -include ${CMAKE_CURRENT_SOURCE_DIR}/mb_shim.h)

add_library(eurorack_braids STATIC
  braids/analog_oscillator.cc
  braids/digital_oscillator.cc
  braids/macro_oscillator.cc
  braids/quantizer.cc
  braids/resources.cc)
target_link_libraries(eurorack_braids PUBLIC eurorack_stmlib)
set_target_properties(eurorack_braids PROPERTIES POSITION_INDEPENDENT_CODE ON)
# -fwrapv: Braids is fixed-point code written for ARM, where signed
# overflow wraps.
target_compile_options(eurorack_braids PRIVATE -w -fwrapv)
target_compile_options(eurorack_braids PUBLIC
  -include ${CMAKE_CURRENT_SOURCE_DIR}/mb_shim.h)

add_library(eurorack_elements STATIC
  elements/dsp/exciter.cc
  elements/dsp/multistage_envelope.cc
  elements/dsp/ominous_voice.cc
  elements/dsp/part.cc
  elements/dsp/resonator.cc
  elements/dsp/string.cc
  elements/dsp/tube.cc
  elements/dsp/voice.cc
  elements/resources.cc)
target_link_libraries(eurorack_elements PUBLIC eurorack_stmlib)
set_target_properties(eurorack_elements PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_options(eurorack_elements PRIVATE -w)
target_compile_options(eurorack_elements PUBLIC
  -include ${CMAKE_CURRENT_SOURCE_DIR}/mb_shim.h)

add_library(eurorack_rings STATIC
  rings/dsp/fm_voice.cc
  rings/dsp/part.cc
  rings/dsp/resonator.cc
  rings/dsp/string.cc
  rings/dsp/string_synth_part.cc
  rings/resources.cc)
target_link_libraries(eurorack_rings PUBLIC eurorack_stmlib)
set_target_properties(eurorack_rings PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_options(eurorack_rings PRIVATE -w)
target_compile_options(eurorack_rings PUBLIC
  -include ${CMAKE_CURRENT_SOURCE_DIR}/mb_shim.h)
