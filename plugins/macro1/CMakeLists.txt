dpf_add_plugin(macro1
  TARGETS ${UNRACKED_FORMATS}
  FILES_DSP
    macro1.cpp
  FILES_UI
    macro1_ui.cpp)

target_include_directories(macro1 PUBLIC .)
target_link_libraries(macro1-dsp PRIVATE eurorack_braids mb_common)

include(${PROJECT_SOURCE_DIR}/cmake/embed.cmake)
set(gen ${CMAKE_CURRENT_BINARY_DIR}/generated)
mb_embed(${gen}/fish_logo_png.h m1_fish_logo_png
         ${PROJECT_SOURCE_DIR}/assets/brand/fish_gradient_256.png)
mb_embed(${gen}/font_bold_ttf.h m1_font_bold_ttf
         ${PROJECT_SOURCE_DIR}/assets/fonts/DejaVuSansCondensed-Bold.ttf)
mb_embed(${gen}/font_regular_ttf.h m1_font_regular_ttf
         ${PROJECT_SOURCE_DIR}/assets/fonts/DejaVuSans.ttf)
target_include_directories(macro1-ui PRIVATE ${gen} ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(macro1-ui PRIVATE eurorack_braids)
