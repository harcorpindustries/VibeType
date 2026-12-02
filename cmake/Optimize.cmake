# Release builds: as small as possible everywhere, as fast as possible where
# every keystroke goes through (the chord engine and the input layer).
#
#  - link-time optimisation across all of VibeType's own code;
#  - unused functions and data removed at link time (this also drops the
#    unused parts of the static wgpu-native library);
#  - symbol tables stripped;
#  - size-optimised code (-Os) by default, with vt_optimize_for_speed()
#    putting the hot paths back to -O3.
#
# Only Release is affected: Debug and sanitizer builds stay debuggable.
option(VT_OPTIMIZE "Release builds: LTO, dead-code removal and stripped binaries" ON)

set(_vt_rel "$<CONFIG:Release>")
if(VT_OPTIMIZE AND NOT VT_SANITIZE)
  include(CheckIPOSupported)
  check_ipo_supported(RESULT _vt_ipo OUTPUT _vt_ipo_msg LANGUAGES C)
  if(_vt_ipo)
    set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)
    message(STATUS "VibeType: link-time optimisation on (Release)")
  else()
    message(STATUS "VibeType: link-time optimisation not available: ${_vt_ipo_msg}")
  endif()

  if(MSVC)
    # /Gy + /Gw put every function and variable in its own section so the
    # linker can drop and fold them; no incremental linking in releases.
    add_compile_options($<${_vt_rel}:/Gy> $<${_vt_rel}:/Gw>)
    add_link_options($<${_vt_rel}:/OPT:REF> $<${_vt_rel}:/OPT:ICF> $<${_vt_rel}:/INCREMENTAL:NO>)
  else()
    set(CMAKE_C_FLAGS_RELEASE "-Os -DNDEBUG")
    set(CMAKE_OBJC_FLAGS_RELEASE "-Os -DNDEBUG")
    add_compile_options($<${_vt_rel}:-ffunction-sections> $<${_vt_rel}:-fdata-sections>)
    if(APPLE)
      # Mach-O: drop unreachable code, local symbols and debug notes. The
      # release is signed afterwards (install/package.sh).
      add_link_options($<${_vt_rel}:LINKER:-dead_strip> $<${_vt_rel}:LINKER:-x>
                       $<${_vt_rel}:LINKER:-S>)
    else()
      add_link_options($<${_vt_rel}:LINKER:--gc-sections> $<${_vt_rel}:LINKER:-O1>
                       $<${_vt_rel}:-s>)
    endif()
  endif()
endif()

# The hot paths: chord detection (SIMD scan, engine) and the input hooks.
function(vt_optimize_for_speed target)
  if(VT_OPTIMIZE AND NOT MSVC)
    target_compile_options(${target} PRIVATE $<${_vt_rel}:-O3>)
  endif()
endfunction()
