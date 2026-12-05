dpf_add_plugin(granular2
  TARGETS vst3 clap
  FILES_DSP
    granular2.cpp)

target_link_libraries(granular2-dsp PRIVATE eurorack_beads mb_common)

target_include_directories(granular2 PUBLIC .)
