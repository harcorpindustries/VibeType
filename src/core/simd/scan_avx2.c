/* AVX2: one 256-bit key set per register. Built with -mavx2 / /arch:AVX2. */
#include <immintrin.h>

#include "scan_impl.h"

void vt_scan_avx2(const vt_chord_index *ix, const vt_keyset *q,
                  vt_scan_result *out) {
  const __m256i qv = _mm256_loadu_si256((const __m256i *)(const void *)q->w);
  const vt_keyset *sets = ix->sets;
  size_t n = ix->n, i = 0;

  vt_scan_reset(out);
  /* testc(s, q) == 1  <=>  (~s & q) == 0  <=>  q is a subset of s. */
  for (; i + 4 <= n; i += 4) {
    const __m256i s0 = _mm256_loadu_si256((const __m256i *)(const void *)sets[i + 0].w);
    const __m256i s1 = _mm256_loadu_si256((const __m256i *)(const void *)sets[i + 1].w);
    const __m256i s2 = _mm256_loadu_si256((const __m256i *)(const void *)sets[i + 2].w);
    const __m256i s3 = _mm256_loadu_si256((const __m256i *)(const void *)sets[i + 3].w);
    const int m = _mm256_testc_si256(s0, qv) | (_mm256_testc_si256(s1, qv) << 1) |
                  (_mm256_testc_si256(s2, qv) << 2) | (_mm256_testc_si256(s3, qv) << 3);
    if (m == 0) continue;
    if (m & 1) vt_scan_hit(ix, i + 0, _mm256_testc_si256(qv, s0), out);
    if (m & 2) vt_scan_hit(ix, i + 1, _mm256_testc_si256(qv, s1), out);
    if (m & 4) vt_scan_hit(ix, i + 2, _mm256_testc_si256(qv, s2), out);
    if (m & 8) vt_scan_hit(ix, i + 3, _mm256_testc_si256(qv, s3), out);
  }
  for (; i < n; i++) {
    const __m256i s = _mm256_loadu_si256((const __m256i *)(const void *)sets[i].w);
    if (_mm256_testc_si256(s, qv))
      vt_scan_hit(ix, i, _mm256_testc_si256(qv, s), out);
  }
}
