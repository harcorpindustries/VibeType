/* SSE4.1: each key set is two 128-bit halves. Built with -msse4.1. */
#include <smmintrin.h>

#include "scan_impl.h"

static inline int subset128(__m128i q_lo, __m128i q_hi, __m128i s_lo,
                            __m128i s_hi) {
  /* testc(s, q) == 1  <=>  (~s & q) == 0 */
  return _mm_testc_si128(s_lo, q_lo) & _mm_testc_si128(s_hi, q_hi);
}

void vt_scan_sse41(const vt_chord_index *ix, const vt_keyset *q,
                   vt_scan_result *out) {
  const __m128i q_lo = _mm_loadu_si128((const __m128i *)(const void *)&q->w[0]);
  const __m128i q_hi = _mm_loadu_si128((const __m128i *)(const void *)&q->w[2]);
  const vt_keyset *sets = ix->sets;
  size_t n = ix->n, i = 0;

  vt_scan_reset(out);
  for (; i + 2 <= n; i += 2) {
    const __m128i a_lo = _mm_loadu_si128((const __m128i *)(const void *)&sets[i].w[0]);
    const __m128i a_hi = _mm_loadu_si128((const __m128i *)(const void *)&sets[i].w[2]);
    const __m128i b_lo = _mm_loadu_si128((const __m128i *)(const void *)&sets[i + 1].w[0]);
    const __m128i b_hi = _mm_loadu_si128((const __m128i *)(const void *)&sets[i + 1].w[2]);
    const int ma = subset128(q_lo, q_hi, a_lo, a_hi);
    const int mb = subset128(q_lo, q_hi, b_lo, b_hi);
    if ((ma | mb) == 0) continue;
    if (ma) vt_scan_hit(ix, i, subset128(a_lo, a_hi, q_lo, q_hi), out);
    if (mb) vt_scan_hit(ix, i + 1, subset128(b_lo, b_hi, q_lo, q_hi), out);
  }
  for (; i < n; i++) {
    const __m128i s_lo = _mm_loadu_si128((const __m128i *)(const void *)&sets[i].w[0]);
    const __m128i s_hi = _mm_loadu_si128((const __m128i *)(const void *)&sets[i].w[2]);
    if (subset128(q_lo, q_hi, s_lo, s_hi))
      vt_scan_hit(ix, i, subset128(s_lo, s_hi, q_lo, q_hi), out);
  }
}
