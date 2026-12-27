dpf_add_plugin(resonator
  TARGETS ${UNRACKED_FORMATS}
  FILES_DSP
    resonator.cpp
  FILES_UI
    resonator_ui.cpp)

target_include_directories(resonator PUBLIC .)
target_link_libraries(resonator-dsp PRIVATE eurorack_rings mb_common)

include(${PROJECT_SOURCE_DIR}/cmake/embed.cmake)
set(gen ${CMAKE_CURRENT_BINARY_DIR}/generated)
mb_embed(${gen}/fish_logo_png.h rs_fish_logo_png
         ${PROJECT_SOURCE_DIR}/assets/brand/fish_gradient_256.png)
mb_embed(${gen}/font_bold_ttf.h rs_font_bold_ttf
         ${PROJECT_SOURCE_DIR}/assets/fonts/DejaVuSansCondensed-Bold.ttf)
mb_embed(${gen}/font_regular_ttf.h rs_font_regular_ttf
         ${PROJECT_SOURCE_DIR}/assets/fonts/DejaVuSans.ttf)
target_include_directories(resonator-ui PRIVATE ${gen} ${PROJECT_SOURCE_DIR}/src)
