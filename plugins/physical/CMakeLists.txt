dpf_add_plugin(physical
  TARGETS ${UNRACKED_FORMATS}
  FILES_DSP
    physical.cpp
  FILES_UI
    physical_ui.cpp)

target_include_directories(physical PUBLIC .)
target_link_libraries(physical-dsp PRIVATE eurorack_elements mb_common)
target_link_libraries(physical-ui PRIVATE eurorack_elements)

include(${PROJECT_SOURCE_DIR}/cmake/embed.cmake)
set(gen ${CMAKE_CURRENT_BINARY_DIR}/generated)
mb_embed(${gen}/fish_logo_png.h ps_fish_logo_png
         ${PROJECT_SOURCE_DIR}/assets/brand/fish_gradient_256.png)
mb_embed(${gen}/font_bold_ttf.h ps_font_bold_ttf
         ${PROJECT_SOURCE_DIR}/assets/fonts/DejaVuSansCondensed-Bold.ttf)
mb_embed(${gen}/font_regular_ttf.h ps_font_regular_ttf
         ${PROJECT_SOURCE_DIR}/assets/fonts/DejaVuSans.ttf)
target_include_directories(physical-ui PRIVATE ${gen} ${PROJECT_SOURCE_DIR}/src)
