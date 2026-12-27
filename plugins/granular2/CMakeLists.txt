dpf_add_plugin(granular2
  TARGETS ${UNRACKED_FORMATS}
  FILES_DSP
    granular2.cpp
  FILES_UI
    granular2_ui.cpp)

target_include_directories(granular2 PUBLIC .)
target_link_libraries(granular2-dsp PRIVATE eurorack_beads mb_common)

include(${PROJECT_SOURCE_DIR}/cmake/embed.cmake)
set(gen ${CMAKE_CURRENT_BINARY_DIR}/generated)
mb_embed(${gen}/fish_logo_png.h g2_fish_logo_png
         ${PROJECT_SOURCE_DIR}/assets/brand/fish_gradient_256.png)
mb_embed(${gen}/font_bold_ttf.h g2_font_bold_ttf
         ${PROJECT_SOURCE_DIR}/assets/fonts/DejaVuSansCondensed-Bold.ttf)
mb_embed(${gen}/font_regular_ttf.h g2_font_regular_ttf
         ${PROJECT_SOURCE_DIR}/assets/fonts/DejaVuSans.ttf)
target_include_directories(granular2-ui PRIVATE ${gen} ${PROJECT_SOURCE_DIR}/src)
# The panel draws the grain envelope with Beads' own header.
target_link_libraries(granular2-ui PRIVATE eurorack_beads)
