add_executable(bench_scan bench_scan.c)
target_link_libraries(bench_scan PRIVATE vt_core)
vt_set_warnings(bench_scan)
vt_optimize_for_speed(bench_scan)

add_executable(bench_engine bench_engine.c)
target_link_libraries(bench_engine PRIVATE vt_core)
vt_set_warnings(bench_engine)
vt_optimize_for_speed(bench_engine)
