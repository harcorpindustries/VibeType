# Downloads and configures the UI dependencies, pinned by SHA-256.
include(FetchContent)

set(VT_WGPU_VERSION v29.0.1.1)
set(VT_WGPU_BASE https://github.com/gfx-rs/wgpu-native/releases/download/${VT_WGPU_VERSION})

string(TOLOWER "${CMAKE_SYSTEM_PROCESSOR}" _proc)
if(CMAKE_OSX_ARCHITECTURES)
  string(TOLOWER "${CMAKE_OSX_ARCHITECTURES}" _proc)
endif()
if(_proc MATCHES "^(x86_64|amd64|x64)$")
  set(_arch x86_64)
elseif(_proc MATCHES "^(aarch64|arm64)$")
  set(_arch aarch64)
else()
  message(FATAL_ERROR "No wgpu-native build for ${_proc}")
endif()

if(WIN32)
  set(_wgpu_asset wgpu-windows-${_arch}-msvc-release.zip)
elseif(APPLE)
  set(_wgpu_asset wgpu-macos-${_arch}-release.zip)
else()
  set(_wgpu_asset wgpu-linux-${_arch}-release.zip)
endif()

set(_wgpu_sha_wgpu-linux-x86_64-release.zip 95a4d90c071005a98d03eab348beaa6b07e16eb00d1dcdb9f8348f75eb97ec5a)
set(_wgpu_sha_wgpu-linux-aarch64-release.zip 015fcdf1dbae82e614a783cc38017e5399ae0927a889fe9b69c9b664bc61b47a)
set(_wgpu_sha_wgpu-macos-aarch64-release.zip a5797a37b1adf720bcd5dcffb291edbbd5b7b14be0a3874c28e6393a655a7a3e)
set(_wgpu_sha_wgpu-macos-x86_64-release.zip 8e2f7378548ddd0e2cf21e7d864dda46e953f0af724855a33778b85ead206d41)
set(_wgpu_sha_wgpu-windows-x86_64-msvc-release.zip 7e67d7445c42aeb85e30f88930fd8d7d83ee769e3390aeb1ada75ebf3cf78132)
if(NOT DEFINED _wgpu_sha_${_wgpu_asset})
  message(FATAL_ERROR "No pinned checksum for ${_wgpu_asset}")
endif()

FetchContent_Declare(wgpu_native
  URL ${VT_WGPU_BASE}/${_wgpu_asset}
  URL_HASH SHA256=${_wgpu_sha_${_wgpu_asset}}
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(wgpu_native)

add_library(vt_wgpu INTERFACE)
target_include_directories(vt_wgpu SYSTEM INTERFACE ${wgpu_native_SOURCE_DIR}/include)
if(WIN32)
  target_link_libraries(vt_wgpu INTERFACE
    ${wgpu_native_SOURCE_DIR}/lib/wgpu_native.lib
    d3dcompiler ws2_32 userenv bcrypt ntdll opengl32 propsys runtimeobject)
elseif(APPLE)
  target_link_libraries(vt_wgpu INTERFACE
    ${wgpu_native_SOURCE_DIR}/lib/libwgpu_native.a
    "-framework Metal" "-framework QuartzCore" "-framework Foundation"
    "-framework CoreGraphics" "-framework IOKit" "-framework IOSurface")
else()
  target_link_libraries(vt_wgpu INTERFACE
    ${wgpu_native_SOURCE_DIR}/lib/libwgpu_native.a ${CMAKE_DL_LIBS} m)
  find_package(Threads REQUIRED)
  target_link_libraries(vt_wgpu INTERFACE Threads::Threads)
endif()

# AccessKit: tells screen readers about the window's controls (UI
# Automation, NSAccessibility, AT-SPI). Its C release carries prebuilt static
# libraries; where it has none for this platform the window builds without
# it (src/ui/a11y.c then does nothing) and says so.
option(VT_ACCESSKIT "Tell screen readers about the window (AccessKit)" ON)
set(VT_ACCESSKIT_VERSION 0.24.0)
set(VT_HAVE_ACCESSKIT OFF)
if(VT_ACCESSKIT)
  FetchContent_Declare(accesskit_c
    URL https://github.com/AccessKit/accesskit-c/releases/download/${VT_ACCESSKIT_VERSION}/accesskit-c-${VT_ACCESSKIT_VERSION}.zip
    URL_HASH SHA256=648da01c966ad94aef91d15b3af3ffb1f988c137368608b441e3ca4e949cc186
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    SOURCE_SUBDIR _prebuilt_only) # its CMakeLists builds from Rust source; only the libraries are used
  FetchContent_MakeAvailable(accesskit_c)
  set(_ak_arch ${_arch})
  if(_ak_arch STREQUAL "aarch64")
    set(_ak_arch arm64)
  endif()
  if(WIN32)
    set(_ak_lib ${accesskit_c_SOURCE_DIR}/lib/windows/${_ak_arch}/msvc/static/accesskit.lib)
  elseif(APPLE)
    set(_ak_lib ${accesskit_c_SOURCE_DIR}/lib/macos/${_ak_arch}/static/libaccesskit.a)
  else()
    set(_ak_lib ${accesskit_c_SOURCE_DIR}/lib/linux/${_ak_arch}/static/libaccesskit.a)
  endif()
  if(EXISTS ${_ak_lib} AND NOT WIN32 AND NOT APPLE)
    # AccessKit and wgpu-native are both Rust static libraries, and each
    # carries Rust's unwinding personality routine (rust_eh_personality,
    # the one Rust runtime symbol without a hash in its name). Both copies
    # implement the same platform unwinding ABI. AccessKit's copy is made
    # weak so wgpu-native's is used; nothing else in either is touched
    # (docs/deviations.md, L-01).
    if(NOT CMAKE_OBJCOPY)
      message(FATAL_ERROR "objcopy is needed to link AccessKit next to wgpu-native")
    endif()
    set(_ak_weak ${CMAKE_BINARY_DIR}/accesskit/libaccesskit.a)
    file(MAKE_DIRECTORY ${CMAKE_BINARY_DIR}/accesskit)
    execute_process(COMMAND ${CMAKE_OBJCOPY} --weaken-symbol=rust_eh_personality ${_ak_lib}
                            ${_ak_weak}
                    RESULT_VARIABLE _ak_rc)
    if(NOT _ak_rc EQUAL 0)
      message(FATAL_ERROR "objcopy could not prepare ${_ak_lib}")
    endif()
    set(_ak_lib ${_ak_weak})
  endif()
  if(EXISTS ${_ak_lib})
    add_library(vt_accesskit INTERFACE)
    target_include_directories(vt_accesskit SYSTEM INTERFACE ${accesskit_c_SOURCE_DIR}/include)
    target_link_libraries(vt_accesskit INTERFACE ${_ak_lib})
    target_compile_definitions(vt_accesskit INTERFACE VT_HAVE_ACCESSKIT)
    if(WIN32)
      target_link_libraries(vt_accesskit INTERFACE bcrypt ntdll propsys runtimeobject
        uiautomationcore userenv ws2_32 oleaut32 ole32 user32)
      if(MSVC)
        # The MSVC linker cannot be told to prefer one of two copies of
        # rust_eh_personality (see above), so it is told to accept both and
        # keep the first, wgpu-native's. Only programs that link AccessKit
        # get this (docs/deviations.md, L-01).
        target_link_options(vt_accesskit INTERFACE /FORCE:MULTIPLE /IGNORE:4006,4088)
      endif()
    elseif(APPLE)
      target_link_libraries(vt_accesskit INTERFACE "-framework AppKit" "-framework Foundation"
        "-framework CoreFoundation" objc c++)
    else()
      find_package(Threads REQUIRED)
      target_link_libraries(vt_accesskit INTERFACE Threads::Threads ${CMAKE_DL_LIBS} m)
    endif()
    set(VT_HAVE_ACCESSKIT ON)
  else()
    message(WARNING "AccessKit ${VT_ACCESSKIT_VERSION} has no library for this platform "
      "(${_ak_lib}); screen readers will not see the window")
  endif()
endif()
message(STATUS "Screen readers (AccessKit): ${VT_HAVE_ACCESSKIT}")

# GLFW for windows and input.
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_Declare(glfw
  URL https://github.com/glfw/glfw/releases/download/3.4/glfw-3.4.zip
  URL_HASH SHA256=b5ec004b2712fd08e8861dc271428f048775200a2df719ccf575143ba749a3e9
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(glfw)
get_target_property(_glfw_inc glfw INTERFACE_INCLUDE_DIRECTORIES)
add_library(vt_glfw INTERFACE)
target_link_libraries(vt_glfw INTERFACE glfw)
target_include_directories(vt_glfw SYSTEM INTERFACE ${_glfw_inc})

# Text: FreeType draws glyphs, HarfBuzz shapes text. Both are built from
# pinned release sources, with no optional dependencies.
set(VT_FREETYPE_VERSION 2.15.0)
set(FT_DISABLE_ZLIB ON CACHE BOOL "" FORCE)
set(FT_DISABLE_BZIP2 ON CACHE BOOL "" FORCE)
set(FT_DISABLE_PNG ON CACHE BOOL "" FORCE)
set(FT_DISABLE_HARFBUZZ ON CACHE BOOL "" FORCE)
set(FT_DISABLE_BROTLI ON CACHE BOOL "" FORCE)
set(SKIP_INSTALL_ALL ON CACHE BOOL "" FORCE)
FetchContent_Declare(freetype
  URL https://github.com/freetype/freetype/archive/refs/tags/VER-2-15-0.tar.gz
  URL_HASH SHA256=87c7f1f8699b91e89f773f7dcfa505b044e1dae67f62a55d4e29c3afdcac4fb8
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(freetype)
# Third-party C: its own language mode, no link-time optimisation, no
# warnings from its headers in VibeType's builds.
set_target_properties(freetype PROPERTIES C_STANDARD 99 C_EXTENSIONS ON
  INTERPROCEDURAL_OPTIMIZATION OFF)
get_target_property(_ft_inc freetype INTERFACE_INCLUDE_DIRECTORIES)
add_library(vt_freetype INTERFACE)
target_link_libraries(vt_freetype INTERFACE freetype)
set_target_properties(vt_freetype PROPERTIES INTERFACE_SYSTEM_INCLUDE_DIRECTORIES "${_ft_inc}")

set(VT_HARFBUZZ_VERSION 15.2.0)
FetchContent_Declare(harfbuzz
  URL https://github.com/harfbuzz/harfbuzz/releases/download/15.2.0/harfbuzz-15.2.0.tar.xz
  URL_HASH SHA256=e2ec49090744383cdbe7df808c1cedaafba06a97be8dc4211fe546ba585f12cb
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE
  SOURCE_SUBDIR not-built-with-its-own-cmake)
FetchContent_MakeAvailable(harfbuzz)
enable_language(CXX)
# HarfBuzz's single-file build: its own OpenType code only (no FreeType,
# ICU or GLib glue), C++11 without exceptions or RTTI, as upstream builds it.
add_library(vt_harfbuzz STATIC ${harfbuzz_SOURCE_DIR}/src/harfbuzz.cc)
target_include_directories(vt_harfbuzz SYSTEM PUBLIC ${harfbuzz_SOURCE_DIR}/src)
set_target_properties(vt_harfbuzz PROPERTIES CXX_STANDARD 11 CXX_STANDARD_REQUIRED ON
  CXX_EXTENSIONS OFF INTERPROCEDURAL_OPTIMIZATION OFF)
if(MSVC)
  # As on the other systems: no C++ exceptions or RTTI (HarfBuzz uses
  # neither). With exceptions on, MSVC's default handler (FH4) makes the
  # window need VCRUNTIME140_1.dll, which only the Visual C++ 2019+
  # redistributable installs; without it the window cannot start.
  # /d2FH4- keeps any handler that is still needed in VCRUNTIME140.dll.
  # tools/check_pe_imports.py guards this.
  string(REGEX REPLACE "/EH[a-z]*" "" _hb_cxx_flags "${CMAKE_CXX_FLAGS}")
  set(CMAKE_CXX_FLAGS "${_hb_cxx_flags}")
  target_compile_options(vt_harfbuzz PRIVATE /W0 /bigobj /utf-8 /EHs-c- /GR- /d2FH4-)
  target_compile_definitions(vt_harfbuzz PRIVATE _HAS_EXCEPTIONS=0)
else()
  target_compile_options(vt_harfbuzz PRIVATE -w -fno-exceptions -fno-rtti
    -fno-threadsafe-statics -fvisibility-inlines-hidden)
endif()
if(UNIX)
  target_compile_definitions(vt_harfbuzz PRIVATE HAVE_PTHREAD HAVE_MMAP HAVE_UNISTD_H
    HAVE_SYS_MMAN_H)
  find_package(Threads REQUIRED)
  target_link_libraries(vt_harfbuzz PUBLIC Threads::Threads)
endif()

# The built-in fonts, embedded as C arrays. Inter is the window's text
# font; Noto fills in characters Inter lacks, and the monospace font where
# the system has none.
set(VT_UI_GEN ${CMAKE_BINARY_DIR}/ui_gen)
file(MAKE_DIRECTORY ${VT_UI_GEN})
set(_noto_commit 7a35fe3411ec512a8a0ed9f9e7ace74a24ea3444)
set(_noto_base https://raw.githubusercontent.com/notofonts/notofonts.github.io/${_noto_commit}/fonts)

function(vt_download url dest sha)
  if(NOT EXISTS ${dest})
    file(DOWNLOAD ${url} ${dest} EXPECTED_HASH SHA256=${sha} TLS_VERIFY ON STATUS st)
    list(GET st 0 code)
    if(NOT code EQUAL 0)
      file(REMOVE ${dest})
      message(FATAL_ERROR "download failed: ${url} (${st})")
    endif()
  endif()
endfunction()

# Inter 4.1 (variable: weight and optical size), at the v4.1 tag's commit;
# the same file as in the release's Inter-4.1.zip.
set(_inter_commit e3a3d4c57d5ecc01453a575621882a384c1995a3)
vt_download(https://raw.githubusercontent.com/rsms/inter/${_inter_commit}/docs/font-files/InterVariable.ttf
  ${VT_UI_GEN}/InterVariable.ttf 4989b125924991b90d05b2d16e0e388c48f7d5bb8b30539bbf9c755278d0ccaf)
vt_download(${_noto_base}/NotoSans/hinted/ttf/NotoSans-Regular.ttf
  ${VT_UI_GEN}/NotoSans-Regular.ttf 478c558ea716033cd60c03438f628dfa75694dcf6b5f6d505a2f05fd2b4f3823)
vt_download(${_noto_base}/NotoSans/hinted/ttf/NotoSans-SemiBold.ttf
  ${VT_UI_GEN}/NotoSans-SemiBold.ttf a4e91fd530ac2b4ef5367240144ff37d7d65d66cf76f2e9a2187b93c676f92d0)
vt_download(${_noto_base}/NotoSansMono/hinted/ttf/NotoSansMono-Regular.ttf
  ${VT_UI_GEN}/NotoSansMono-Regular.ttf 65b5e2b2c4a1fba9ae8be1f026cb35b03dcb8886d9b2a4147054fde12f7e767d)

# Turn a binary file into a C source defining `name` and `name_size`.
function(vt_embed_file input name output)
  if(NOT EXISTS ${output} OR ${input} IS_NEWER_THAN ${output})
    file(READ ${input} hex HEX)
    string(LENGTH "${hex}" n)
    math(EXPR size "${n} / 2")
    string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," bytes "${hex}")
    string(REGEX REPLACE "(0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,)" "\\1\n" bytes "${bytes}")
    file(WRITE ${output}
      "#include <stddef.h>\nconst unsigned char ${name}[] = {\n${bytes}0x00};\nconst size_t ${name}_size = ${size};\n")
  endif()
endfunction()
vt_embed_file(${VT_UI_GEN}/InterVariable.ttf vt_font_inter ${VT_UI_GEN}/font_inter.c)
vt_embed_file(${VT_UI_GEN}/NotoSans-Regular.ttf vt_font_sans ${VT_UI_GEN}/font_sans.c)
vt_embed_file(${VT_UI_GEN}/NotoSans-SemiBold.ttf vt_font_sans_semi ${VT_UI_GEN}/font_sans_semi.c)
vt_embed_file(${VT_UI_GEN}/NotoSansMono-Regular.ttf vt_font_mono ${VT_UI_GEN}/font_mono.c)
# Harc Design's icons: Material Symbols Rounded, cut down by tools/make_icons.py.
vt_embed_file(${PROJECT_SOURCE_DIR}/design/icons/MaterialSymbolsRounded-VibeType.ttf vt_font_icons
  ${VT_UI_GEN}/font_icons.c)
