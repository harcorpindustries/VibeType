function(vt_add_test name)
  add_executable(${name} ${ARGN})
  target_link_libraries(${name} PRIVATE vt_core)
  vt_set_warnings(${name})
  add_test(NAME ${name} COMMAND ${name})
endfunction()

vt_add_test(test_version test_version.c)
