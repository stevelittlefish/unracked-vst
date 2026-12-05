# mb_embed(OUT_HEADER SYMBOL FILE): write a C header holding FILE's bytes
# as `static const unsigned char SYMBOL[]` and `SYMBOL_size`.
function(mb_embed OUT SYMBOL FILE)
  file(READ "${FILE}" hex HEX)
  string(LENGTH "${hex}" len)
  math(EXPR size "${len} / 2")
  string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," bytes "${hex}")
  string(REGEX REPLACE "(0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,)" "\\1\n" bytes "${bytes}")
  file(WRITE "${OUT}" "// Generated from ${FILE} by cmake/embed.cmake. Do not edit.\n#pragma once\nstatic const unsigned char ${SYMBOL}[] = {\n${bytes}\n};\nstatic const unsigned int ${SYMBOL}_size = ${size};\n")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${FILE}")
endfunction()
