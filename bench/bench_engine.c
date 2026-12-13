/* VT-REQ-ENG-009: the chord engine's cost for each key event.
 *
 * Feeds a long stream of realistic typing (letters, spaces, roll-overs)
 * through an engine holding a few hundred chords, timing every feed and
 * tick. Fails if the 99th percentile reaches 1 ms, or if a key that is in
 * no chord is ever held back.
 *   bench_engine [events] */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "vibetype/dict.h"
#include "vibetype/engine.h"
#include "vibetype/keys.h"

static uint64_t g_rng = 0x9e3779b97f4a7c15ull;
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

static void sink(void *ud, const vt_output *out) {
  (void)out;
  ++*(long *)ud;
}

static int cmp_double(const void *a, const void *b) {
  double x = *(const double *)a, y = *(const double *)b;
  return x < y ? -1 : x > y;
}

int main(int argc, char **argv) {
  size_t n_events = argc > 1 ? (size_t)strtoul(argv[1], NULL, 10) : 200000;
  size_t cap = 64 * 1024, len = 0, n = 0;
  char *src = (char *)malloc(cap), err[256];
  double *cost = (double *)malloc(n_events * sizeof(double));
  vt_dict dict;
  vt_engine *e;
  long outputs = 0;
  uint64_t t = 1000000;
  int held_digit = 0, c;

  if (!src || !cost) return 1;
  /* 300 different three-letter chords: every 8th of the 2600 possible */
  len += (size_t)snprintf(src + len, cap - len, "[settings]\nwindow_ms = 50\nmin_overlap_ms = 30\n");
  {
    int a, b, d, k = 0;
    c = 0;
    for (a = 0; a < 26; a++)
      for (b = a + 1; b < 26; b++)
        for (d = b + 1; d < 26; d++, k++)
          if (k % 8 == 0 && c < 300)
            len += (size_t)snprintf(src + len, cap - len,
                                    "[[chord]]\nkeys = \"%c+%c+%c\"\noutput = \"w%d\"\n",
                                    'a' + a, 'a' + b, 'a' + d, c++);
  }
  vt_dict_init(&dict);
  if (vt_dict_load_string(&dict, src, len, err, sizeof(err)) != 0) {
    fprintf(stderr, "dict: %s\n", err);
    return 1;
  }
  e = vt_engine_create(&dict);
  if (!e) return 1;

  while (n < n_events) {
    /* a key: mostly letters, some spaces, some digits (in no chord) */
    uint32_t r = rnd(100);
    uint8_t key = r < 80   ? (uint8_t)(VT_KEY_A + rnd(26))
                  : r < 95 ? (uint8_t)VT_KEY_SPACE
                           : (uint8_t)(VT_KEY_1 + rnd(9));
    uint64_t hold = 40000 + rnd(60000), gap = 60000 + rnd(120000);
    vt_key_event ev;
    double t0;
    vt_verdict v;

    ev.t_us = t;
    ev.key = key;
    ev.dir = VT_DOWN;
    t0 = now_s();
    v = vt_engine_feed(e, &ev, sink, &outputs);
    cost[n++] = now_s() - t0;
    if (key >= VT_KEY_1 && key <= VT_KEY_9 && v != VT_PASS) held_digit++;
    if (n >= n_events) break;

    t += hold;
    t0 = now_s();
    vt_engine_tick(e, t, sink, &outputs);
    ev.t_us = t;
    ev.dir = VT_UP;
    vt_engine_feed(e, &ev, sink, &outputs);
    cost[n++] = now_s() - t0;
    t += gap;
  }

  qsort(cost, n, sizeof(double), cmp_double);
  {
    double p50 = cost[n / 2] * 1e6, p99 = cost[(size_t)((double)n * 0.99)] * 1e6,
           max = cost[n - 1] * 1e6;
    printf("%zu events, %zu chords: p50 %.2f us, p99 %.2f us, max %.1f us, %ld outputs\n", n,
           dict.n_entries, p50, p99, max, outputs);
    printf("keys in no chord held back: %d\n", held_digit);
    vt_engine_destroy(e);
    vt_dict_free(&dict);
    free(src);
    free(cost);
    if (p99 >= 1000.0) {
      fprintf(stderr, "FAIL: p99 %.2f us is not under 1 ms\n", p99);
      return 1;
    }
    if (held_digit) {
      fprintf(stderr, "FAIL: a key that is in no chord was held back\n");
      return 1;
    }
  }
  return 0;
}
