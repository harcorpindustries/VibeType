cmake_minimum_required(VERSION 3.20)
project(VibeType VERSION 0.1.0 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(VT_BUILD_TESTS "Build unit tests" ON)
option(VT_SANITIZE "Build with address/undefined sanitizers" OFF)
option(VT_WERROR "Treat warnings as errors" OFF)

include(cmake/Warnings.cmake)

configure_file(include/vibetype/version.h.in
               ${CMAKE_CURRENT_BINARY_DIR}/generated/vibetype/version.h @ONLY)

add_library(vt_core STATIC
  src/core/version.c
)
target_include_directories(vt_core PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/include
  ${CMAKE_CURRENT_BINARY_DIR}/generated
)
vt_set_warnings(vt_core)

if(VT_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()
