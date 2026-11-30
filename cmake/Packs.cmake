# Embeds every dicts/*.toml as a built-in chord pack.
function(vt_generate_packs out_c)
  file(GLOB _packs ${PROJECT_SOURCE_DIR}/dicts/*.toml)
  list(SORT _packs)
  set(_decl "")
  set(_table "")
  set(_body "")
  foreach(f ${_packs})
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${f})
    get_filename_component(name ${f} NAME_WE)
    string(MAKE_C_IDENTIFIER "vt_pack_${name}" sym)
    file(READ ${f} hex HEX)
    string(LENGTH "${hex}" n)
    math(EXPR size "${n} / 2")
    string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," bytes "${hex}")
    string(APPEND _body "static const unsigned char ${sym}[] = {${bytes}0x00};\n")
    string(APPEND _table "  {\"${name}\", (const char *)${sym}, ${size}},\n")
  endforeach()
  file(WRITE ${out_c}.tmp
    "/* Generated from the TOML files in dicts/ by cmake/Packs.cmake. */\n"
    "#include \"vibetype/packs.h\"\n\n${_body}\n"
    "const vt_pack vt_builtin_packs[] = {\n${_table}  {0, 0, 0}};\n")
  configure_file(${out_c}.tmp ${out_c} COPYONLY)
endfunction()
