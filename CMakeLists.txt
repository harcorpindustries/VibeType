cmake_minimum_required(VERSION 3.20)
project(VibeType VERSION 0.20.2 LANGUAGES C)
if(APPLE)
  enable_language(OBJC)
endif()

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(VT_BUILD_TESTS "Build unit tests" ON)
option(VT_SANITIZE "Build with address/undefined sanitizers" OFF)
option(VT_WERROR "Treat warnings as errors" OFF)

include(cmake/Warnings.cmake)
include(cmake/Optimize.cmake)
include(cmake/Packs.cmake)
vt_generate_packs(${CMAKE_CURRENT_BINARY_DIR}/generated/packs_gen.c)

configure_file(include/vibetype/version.h.in
               ${CMAKE_CURRENT_BINARY_DIR}/generated/vibetype/version.h @ONLY)

add_library(vt_core STATIC
  src/core/version.c
  src/core/keys.c
  src/core/toml.c
  src/core/dict.c
  src/core/chord_index.c
  src/core/engine.c
  src/core/expand.c
  src/core/macro.c
  src/core/conflict.c
  src/core/words_en.c
  src/core/fingers.c
  src/core/packs.c
  src/core/num.c
  src/core/stats.c
  src/core/suggest.c
  src/core/interop.c
  src/core/keysound.c
  src/core/typing.c
  ${CMAKE_CURRENT_BINARY_DIR}/generated/packs_gen.c
  src/core/simd/dispatch.c
)
if(MSVC)
  target_compile_definitions(vt_core PUBLIC _CRT_SECURE_NO_WARNINGS)
endif()
include(cmake/Simd.cmake)
vt_add_simd_sources(vt_core)
target_include_directories(vt_core PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/include
  ${CMAKE_CURRENT_BINARY_DIR}/generated
)
if(UNIX AND NOT APPLE)
  target_link_libraries(vt_core PUBLIC m)
endif()
vt_set_warnings(vt_core)
vt_optimize_for_speed(vt_core)

# ---- OS input layer ------------------------------------------------------
add_library(vt_platform STATIC src/platform/ascii_map.c)
target_link_libraries(vt_platform PUBLIC vt_core)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  target_sources(vt_platform PRIVATE
    src/platform/linux/platform_linux.c
    src/platform/linux/keymap.c
    src/platform/linux/xkb_map.c
    src/platform/linux/actions_linux.c
    src/platform/linux/doctor_linux.c
    src/platform/posix/spawn.c)
  target_link_libraries(vt_platform PUBLIC ${CMAKE_DL_LIBS})
  set(VT_PLATFORM_BACKEND linux)
elseif(WIN32)
  target_sources(vt_platform PRIVATE
    src/platform/win32/platform_win32.c
    src/platform/win32/keymap.c
    src/platform/win32/actions_win32.c
    src/platform/win32/doctor_win32.c)
  target_link_libraries(vt_platform PUBLIC user32 winmm shell32 advapi32)
  set(VT_PLATFORM_BACKEND win32)
elseif(APPLE)
  target_sources(vt_platform PRIVATE
    src/platform/macos/platform_macos.c
    src/platform/macos/keymap.c
    src/platform/macos/actions_macos.c
    src/platform/macos/doctor_macos.c
    src/platform/macos/media.m
    src/platform/macos/focus.m
    src/platform/posix/spawn.c)
  set_source_files_properties(src/platform/macos/focus.m PROPERTIES
    COMPILE_OPTIONS "-fobjc-arc;-Wno-pedantic;-Wno-conversion")
  set_source_files_properties(src/platform/macos/media.m PROPERTIES
    COMPILE_OPTIONS "-Wno-pedantic;-Wno-conversion")
  target_link_libraries(vt_platform PUBLIC
    "-framework ApplicationServices" "-framework CoreFoundation"
    "-framework AppKit")
  set(VT_PLATFORM_BACKEND macos)
else()
  target_sources(vt_platform PRIVATE src/platform/platform_stub.c)
  set(VT_PLATFORM_BACKEND stub)
endif()
vt_set_warnings(vt_platform)
vt_optimize_for_speed(vt_platform)
message(STATUS "VibeType input backend: ${VT_PLATFORM_BACKEND}")

# ---- Service, control channel and CLI --------------------------------------
include(cmake/Audio.cmake)
add_library(vt_service STATIC
  src/daemon/sound.c
  src/daemon/sys.c
  src/daemon/ipc.c
  src/daemon/daemon.c
  src/daemon/default_config.c
  src/daemon/cli.c
  src/daemon/config_edit.c
  src/daemon/update.c)
target_link_libraries(vt_service PUBLIC vt_platform vt_audio)
target_include_directories(vt_service PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src/daemon)
if(WIN32)
  target_sources(vt_service PRIVATE src/daemon/tray_win32.c src/daemon/osd_win32.c)
  target_link_libraries(vt_service PUBLIC gdi32)
elseif(APPLE)
  target_sources(vt_service PRIVATE src/daemon/tray_macos.m src/daemon/osd_macos.m)
  set_source_files_properties(src/daemon/tray_macos.m src/daemon/osd_macos.m PROPERTIES
    COMPILE_OPTIONS "-fobjc-arc;-Wno-pedantic;-Wno-conversion")
  target_link_libraries(vt_service PUBLIC "-framework Cocoa")
else()
  target_sources(vt_service PRIVATE src/daemon/tray_linux.c src/daemon/osd_linux.c)
  target_link_libraries(vt_service PUBLIC ${CMAKE_DL_LIBS})
endif()
if(NOT WIN32)
  find_package(Threads REQUIRED)
  target_link_libraries(vt_service PUBLIC Threads::Threads)
endif()
vt_set_warnings(vt_service)

add_executable(vibetype src/cli/main.c)
target_link_libraries(vibetype PRIVATE vt_service)
vt_set_warnings(vibetype)
if(NOT WIN32)
  install(TARGETS vibetype RUNTIME DESTINATION bin)
endif()

if(WIN32)
  # Window-less build of the service for the logon task.
  add_executable(vibetype-service WIN32 src/cli/service_win.c)
  target_link_libraries(vibetype-service PRIVATE vt_service)
  vt_set_warnings(vibetype-service)
  install(TARGETS vibetype-service RUNTIME DESTINATION .)
  install(TARGETS vibetype RUNTIME DESTINATION .)
  install(FILES install/install.ps1 LICENSE README.md DESTINATION .)
else()
  install(FILES install/install.sh install/vibetype.service
                install/com.harcorpindustries.vibetype.plist LICENSE README.md
          DESTINATION share/vibetype)
endif()

# ---- Graphical interface (wgpu-native + GLFW) --------------------------------
option(VT_BUILD_UI "Build the graphical interface (downloads wgpu-native, GLFW, FreeType, HarfBuzz and fonts)" ON)
if(VT_BUILD_UI)
  include(cmake/UiDeps.cmake)

  add_library(vt_ui_core STATIC
    src/ui/gpu.c src/ui/font.c src/ui/sysfont.c src/ui/canvas.c src/ui/ui.c src/ui/app.c
    src/ui/a11y.c
    src/ui/conflict_gpu.c
    ${VT_UI_GEN}/font_inter.c ${VT_UI_GEN}/font_sans.c ${VT_UI_GEN}/font_sans_semi.c
    ${VT_UI_GEN}/font_mono.c ${VT_UI_GEN}/font_icons.c)
  target_include_directories(vt_ui_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src/ui)
  target_link_libraries(vt_ui_core PUBLIC vt_service vt_wgpu vt_freetype vt_harfbuzz)
  if(VT_HAVE_ACCESSKIT)
    target_link_libraries(vt_ui_core PUBLIC vt_accesskit)
  endif()
  if(APPLE)
    target_link_libraries(vt_ui_core PUBLIC "-framework CoreText" "-framework CoreFoundation")
    # Apple's framework headers use C23 enum syntax that -Wpedantic flags.
    set_source_files_properties(src/ui/sysfont.c PROPERTIES COMPILE_OPTIONS "-Wno-pedantic")
  elseif(UNIX)
    target_link_libraries(vt_ui_core PUBLIC ${CMAKE_DL_LIBS} m)
  endif()
  vt_set_warnings(vt_ui_core)
  # Generated font arrays are data, not code worth warning about.
  set_source_files_properties(${VT_UI_GEN}/font_inter.c ${VT_UI_GEN}/font_sans.c ${VT_UI_GEN}/font_sans_semi.c
    ${VT_UI_GEN}/font_mono.c ${VT_UI_GEN}/font_icons.c
    PROPERTIES COMPILE_OPTIONS "$<IF:$<C_COMPILER_ID:MSVC>,/W0,-w>")

  set(_ui_src src/ui/main.c)
  # The system's menu bar (macOS) and file dialogs (all three)
  if(APPLE)
    list(APPEND _ui_src src/ui/surface_macos.m src/ui/menu_macos.m src/ui/dialog_macos.m)
    set_source_files_properties(src/ui/surface_macos.m src/ui/menu_macos.m src/ui/dialog_macos.m
      PROPERTIES COMPILE_OPTIONS "-fobjc-arc;-Wno-pedantic;-Wno-conversion")
  elseif(WIN32)
    list(APPEND _ui_src src/ui/dialog_win32.c)
  else()
    list(APPEND _ui_src src/ui/dialog_linux.c)
  endif()
  add_executable(vibetype-ui WIN32 ${_ui_src})
  target_link_libraries(vibetype-ui PRIVATE vt_ui_core vt_glfw)
  vt_set_warnings(vibetype-ui)
  if(MSVC)
    target_link_options(vibetype-ui PRIVATE /ENTRY:mainCRTStartup)
  endif()
  if(APPLE)
    target_link_libraries(vibetype-ui PRIVATE "-framework Cocoa" "-framework QuartzCore"
      "-framework UniformTypeIdentifiers")
  elseif(WIN32)
    target_link_libraries(vibetype-ui PRIVATE comdlg32)
  else()
    target_link_libraries(vibetype-ui PRIVATE ${CMAKE_DL_LIBS})
  endif()
  if(WIN32)
    install(TARGETS vibetype-ui RUNTIME DESTINATION .)
  else()
    install(TARGETS vibetype-ui RUNTIME DESTINATION bin)
  endif()
  install(FILES third_party/THIRD_PARTY_NOTICES.md DESTINATION $<IF:$<BOOL:${WIN32}>,.,share/vibetype>)
  install(DIRECTORY third_party/licenses DESTINATION $<IF:$<BOOL:${WIN32}>,.,share/vibetype>)
endif()

option(VT_BUILD_BENCH "Build micro-benchmarks" ON)

if(VT_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()

if(VT_BUILD_BENCH)
  add_subdirectory(bench)
endif()

# ---- Fuzzing (libFuzzer; see fuzz/ and .clusterfuzzlite/) --------------------
option(VT_BUILD_FUZZ "Build the libFuzzer targets in fuzz/ (clang)" OFF)
if(VT_BUILD_FUZZ)
  # ClusterFuzzLite sets LIB_FUZZING_ENGINE; elsewhere, plain libFuzzer.
  if(DEFINED ENV{LIB_FUZZING_ENGINE})
    set(VT_FUZZ_ENGINE $ENV{LIB_FUZZING_ENGINE})
  else()
    set(VT_FUZZ_ENGINE -fsanitize=fuzzer)
  endif()
  foreach(t fuzz_chord_file fuzz_import fuzz_keys)
    add_executable(${t} fuzz/${t}.c)
    target_link_libraries(${t} PRIVATE vt_core)
    target_link_options(${t} PRIVATE ${VT_FUZZ_ENGINE})
    vt_set_warnings(${t})
  endforeach()
endif()
