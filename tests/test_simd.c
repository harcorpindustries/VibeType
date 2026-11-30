/* Fuzz every available SIMD scan against the scalar reference. */
#include <stdlib.h>

#include "vibetype/chord_index.h"
#include "vibetype/simd.h"
#include "vt_test.h"

static uint64_t g_rng = 0x9E3779B97F4A7C15ull;

static uint32_t rnd(uint32_t n) {
  g_rng ^= g_rng << 13;
  g_rng ^= g_rng >> 7;
  g_rng ^= g_rng << 17;
  return (uint32_t)(g_rng % n);
}

/* Keys drawn from a small alphabet so chords overlap a lot, plus rare high
 * codes so every 64-bit word gets exercised. */
static uint8_t rnd_key(void) {
  static const uint8_t pool[] = {0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A,
                                 0x0B, 0x2C, 0x33, 0x36, 0x37, 0x50, 0x7F,
                                 0x80, 0xE1, 0xE7};
  return pool[rnd((uint32_t)sizeof(pool))];
}

static void random_chord(vt_keyset *s) {
  uint32_t n = 2 + rnd(4), i;
  vt_keyset_clear(s);
  for (i = 0; i < n; i++) vt_keyset_add(s, rnd_key());
}

static int same(const vt_scan_result *a, const vt_scan_result *b) {
  return a->any == b->any && a->proper_superset == b->proper_superset &&
         a->max_window_us == b->max_window_us &&
         (a->exact >= 0) == (b->exact >= 0);
}

int main(void) {
  int iter, lvl, levels = 0;

  for (lvl = 0; lvl < VT_SIMD_COUNT; lvl++) {
    if (vt_simd_available((vt_simd_level)lvl)) {
      printf("available: %s\n", vt_simd_name((vt_simd_level)lvl));
      levels++;
    }
  }
  printf("active: %s\n", vt_simd_name(vt_simd_active()));
  VT_CHECK(levels >= 1);
  VT_CHECK(vt_simd_available(VT_SIMD_SCALAR));
  VT_CHECK_EQ_INT(vt_simd_select(VT_SIMD_COUNT), -1);

  for (iter = 0; iter < 400; iter++) {
    vt_chord_index ix;
    size_t n = rnd(70), i;
    int qi;
    VT_CHECK_EQ_INT(vt_chord_index_init(&ix, n), 0);
    for (i = 0; i < n; i++) {
      vt_keyset s;
      random_chord(&s);
      vt_chord_index_push(&ix, &s, (uint32_t)i, (uint64_t)(10 + rnd(300)) * 1000u);
    }
    vt_chord_index_finalize(&ix);

    for (qi = 0; qi < 64; qi++) {
      vt_keyset q;
      vt_scan_result ref;
      uint32_t mode = rnd(4);
      vt_keyset_clear(&q);
      if (n > 0 && mode == 0) {
        q = ix.sets[rnd((uint32_t)n)]; /* exact chord */
      } else if (n > 0 && mode == 1) {
        /* random non-empty subset of a chord */
        const vt_keyset *src = &ix.sets[rnd((uint32_t)n)];
        int k;
        for (k = 0; k < 256; k++)
          if (vt_keyset_has(src, (uint8_t)k) && rnd(2)) vt_keyset_add(&q, (uint8_t)k);
        if (vt_keyset_is_empty(&q)) q = *src;
      } else {
        uint32_t c = 1 + rnd(3), j;
        for (j = 0; j < c; j++) vt_keyset_add(&q, rnd_key());
      }
      vt_chord_index_scan_scalar(&ix, &q, &ref);
      if (ref.exact >= 0) /* exact id must point at an equal set */
        VT_CHECK(vt_keyset_eq(&ix.sets[ref.exact], &q));

      for (lvl = 0; lvl < VT_SIMD_COUNT; lvl++) {
        vt_scan_result got;
        if (!vt_simd_available((vt_simd_level)lvl)) continue;
        vt_chord_index_scan_level((vt_simd_level)lvl, &ix, &q, &got);
        if (!same(&ref, &got)) {
          fprintf(stderr, "mismatch: level=%s iter=%d n=%zu\n",
                  vt_simd_name((vt_simd_level)lvl), iter, n);
          VT_CHECK(0);
        } else if (got.exact >= 0) {
          VT_CHECK(vt_keyset_eq(&ix.sets[got.exact], &q));
        }
      }
      {
        vt_scan_result active;
        vt_chord_index_scan(&ix, &q, &active);
        VT_CHECK(same(&ref, &active));
      }
    }
    vt_chord_index_free(&ix);
  }

  /* Forcing each level makes the default scan use it. */
  for (lvl = 0; lvl < VT_SIMD_COUNT; lvl++) {
    if (!vt_simd_available((vt_simd_level)lvl)) continue;
    VT_CHECK_EQ_INT(vt_simd_select((vt_simd_level)lvl), 0);
    VT_CHECK_EQ_INT(vt_simd_active(), lvl);
  }
  VT_TEST_MAIN_END();
}
