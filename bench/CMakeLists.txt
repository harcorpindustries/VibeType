add_executable(bench_scan bench_scan.c)
target_link_libraries(bench_scan PRIVATE vt_core)
vt_set_warnings(bench_scan)
vt_optimize_for_speed(bench_scan)
