# miniaudio (public domain or MIT-0): one header for sound output on every
# platform, pinned by SHA-256. Only the playback device API is built.
set(VT_MINIAUDIO_VERSION 0.11.26)
set(_ma_dir ${CMAKE_BINARY_DIR}/_deps/miniaudio-${VT_MINIAUDIO_VERSION})
if(NOT EXISTS ${_ma_dir}/miniaudio.h)
  file(DOWNLOAD
    https://raw.githubusercontent.com/mackron/miniaudio/${VT_MINIAUDIO_VERSION}/miniaudio.h
    ${_ma_dir}/miniaudio.h
    EXPECTED_HASH SHA256=6b376c7fbb1352ba1e0e432ab66069b335ea9405e45cb6c30b97ef0f3c9c3e0e
    TLS_VERIFY ON)
endif()

add_library(vt_audio STATIC ${CMAKE_CURRENT_SOURCE_DIR}/src/daemon/miniaudio_impl.c)
target_include_directories(vt_audio SYSTEM PUBLIC ${_ma_dir})
target_compile_definitions(vt_audio PUBLIC
  MA_NO_DECODING MA_NO_ENCODING MA_NO_RESOURCE_MANAGER MA_NO_NODE_GRAPH MA_NO_ENGINE
  MA_NO_GENERATION MA_NO_JACK)
if(MSVC)
  target_compile_options(vt_audio PRIVATE /w)
else()
  target_compile_options(vt_audio PRIVATE -w)
endif()
if(APPLE)
  # Link the audio frameworks instead of loading them at run time.
  target_compile_definitions(vt_audio PUBLIC MA_NO_RUNTIME_LINKING)
  target_link_libraries(vt_audio PUBLIC
    "-framework CoreFoundation" "-framework CoreAudio" "-framework AudioToolbox")
elseif(UNIX)
  # PulseAudio / PipeWire / ALSA are loaded at run time when present.
  find_package(Threads REQUIRED)
  target_link_libraries(vt_audio PUBLIC ${CMAKE_DL_LIBS} Threads::Threads m)
endif()
