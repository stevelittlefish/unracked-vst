dpf_add_plugin(granular1
  TARGETS ${UNRACKED_FORMATS}
  USE_FILE_BROWSER
  FILES_DSP
    granular1.cpp
  FILES_UI
    granular1_ui.cpp)

target_include_directories(granular1 PUBLIC .)
target_link_libraries(granular1-dsp PRIVATE eurorack_clouds mb_common)

include(${PROJECT_SOURCE_DIR}/cmake/embed.cmake)
set(gen ${CMAKE_CURRENT_BINARY_DIR}/generated)
mb_embed(${gen}/fish_logo_png.h g1_fish_logo_png
         ${PROJECT_SOURCE_DIR}/assets/brand/fish_gradient_256.png)
mb_embed(${gen}/font_bold_ttf.h g1_font_bold_ttf
         ${PROJECT_SOURCE_DIR}/assets/fonts/DejaVuSansCondensed-Bold.ttf)
mb_embed(${gen}/font_regular_ttf.h g1_font_regular_ttf
         ${PROJECT_SOURCE_DIR}/assets/fonts/DejaVuSans.ttf)
target_include_directories(granular1-ui PRIVATE ${gen} ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(granular1-ui PRIVATE eurorack_clouds)
