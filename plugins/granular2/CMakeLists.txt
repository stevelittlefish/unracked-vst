dpf_add_plugin(granular2
  TARGETS vst3 clap
  FILES_DSP
    granular2.cpp)

target_include_directories(granular2 PUBLIC .)
