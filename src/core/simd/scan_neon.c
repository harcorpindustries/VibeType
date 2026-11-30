/* NEON (AArch64): each key set is two 128-bit halves. */
#include <arm_neon.h>

#include "scan_impl.h"

/* Nonzero when a is a subset of b: no bits of a outside b. */
static inline int subset_neon(uint64x2_t a_lo, uint64x2_t a_hi, uint64x2_t b_lo,
                              uint64x2_t b_hi) {
  const uint64x2_t extra = vorrq_u64(vbicq_u64(a_lo, b_lo), vbicq_u64(a_hi, b_hi));
  return (vgetq_lane_u64(extra, 0) | vgetq_lane_u64(extra, 1)) == 0;
}

void vt_scan_neon(const vt_chord_index *ix, const vt_keyset *q,
                  vt_scan_result *out) {
  const uint64x2_t q_lo = vld1q_u64(&q->w[0]);
  const uint64x2_t q_hi = vld1q_u64(&q->w[2]);
  const vt_keyset *sets = ix->sets;
  size_t n = ix->n, i = 0;

  vt_scan_reset(out);
  for (; i + 2 <= n; i += 2) {
    const uint64x2_t a_lo = vld1q_u64(&sets[i].w[0]);
    const uint64x2_t a_hi = vld1q_u64(&sets[i].w[2]);
    const uint64x2_t b_lo = vld1q_u64(&sets[i + 1].w[0]);
    const uint64x2_t b_hi = vld1q_u64(&sets[i + 1].w[2]);
    /* q not in a | q not in b, per lane, combined into one test. */
    const uint64x2_t ea = vorrq_u64(vbicq_u64(q_lo, a_lo), vbicq_u64(q_hi, a_hi));
    const uint64x2_t eb = vorrq_u64(vbicq_u64(q_lo, b_lo), vbicq_u64(q_hi, b_hi));
    const int ma = (vgetq_lane_u64(ea, 0) | vgetq_lane_u64(ea, 1)) == 0;
    const int mb = (vgetq_lane_u64(eb, 0) | vgetq_lane_u64(eb, 1)) == 0;
    if ((ma | mb) == 0) continue;
    if (ma) vt_scan_hit(ix, i, subset_neon(a_lo, a_hi, q_lo, q_hi), out);
    if (mb) vt_scan_hit(ix, i + 1, subset_neon(b_lo, b_hi, q_lo, q_hi), out);
  }
  for (; i < n; i++) {
    const uint64x2_t s_lo = vld1q_u64(&sets[i].w[0]);
    const uint64x2_t s_hi = vld1q_u64(&sets[i].w[2]);
    if (subset_neon(q_lo, q_hi, s_lo, s_hi))
      vt_scan_hit(ix, i, subset_neon(s_lo, s_hi, q_lo, q_hi), out);
  }
}
