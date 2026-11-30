/* Measures chord index scan cost per SIMD level. */
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#include "vibetype/chord_index.h"
#include "vibetype/simd.h"

static uint64_t g_rng = 88172645463325252ull;
static uint32_t rnd(uint32_t n) {
  g_rng ^= g_rng << 13;
  g_rng ^= g_rng >> 7;
  g_rng ^= g_rng << 17;
  return (uint32_t)(g_rng % n);
}

static double now_s(void) {
  struct timespec ts;
  timespec_get(&ts, TIME_UTC);
  return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

int main(int argc, char **argv) {
  size_t n_chords = argc > 1 ? (size_t)strtoul(argv[1], NULL, 10) : 3000;
  const int n_queries = 1024, reps = 200;
  vt_chord_index ix;
  vt_keyset *queries;
  size_t i;
  int lvl;
  volatile long sink = 0;

  if (vt_chord_index_init(&ix, n_chords)) return 1;
  for (i = 0; i < n_chords; i++) {
    vt_keyset s;
    uint32_t k, c = 2 + rnd(4);
    vt_keyset_clear(&s);
    for (k = 0; k < c; k++) vt_keyset_add(&s, (uint8_t)(0x04 + rnd(0x34)));
    vt_chord_index_push(&ix, &s, (uint32_t)i, 50000);
  }
  queries = (vt_keyset *)malloc((size_t)n_queries * sizeof(*queries));
  if (!queries) return 1;
  for (i = 0; i < (size_t)n_queries; i++) {
    vt_keyset_clear(&queries[i]);
    vt_keyset_add(&queries[i], (uint8_t)(0x04 + rnd(0x34)));
    vt_keyset_add(&queries[i], (uint8_t)(0x04 + rnd(0x34)));
  }

  printf("chords=%zu queries=%d reps=%d\n", n_chords, n_queries, reps);
  for (lvl = 0; lvl < VT_SIMD_COUNT; lvl++) {
    double t0, dt;
    int r, q;
    if (!vt_simd_available((vt_simd_level)lvl)) continue;
    t0 = now_s();
    for (r = 0; r < reps; r++) {
      for (q = 0; q < n_queries; q++) {
        vt_scan_result res;
        vt_chord_index_scan_level((vt_simd_level)lvl, &ix, &queries[q], &res);
        sink += res.exact + res.any;
      }
    }
    dt = now_s() - t0;
    printf("%-7s %9.1f ns/scan  %6.2f ns/chord\n", vt_simd_name((vt_simd_level)lvl),
           dt * 1e9 / (reps * n_queries),
           dt * 1e9 / ((double)reps * n_queries * (double)n_chords));
  }
  (void)sink;
  free(queries);
  vt_chord_index_free(&ix);
  return 0;
}
