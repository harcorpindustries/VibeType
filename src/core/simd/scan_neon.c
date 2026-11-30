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
  /* Four chords per step. For each chord, the bits of q missing from it are
   * folded into one 64-bit lane; a zero lane means q is a subset. One
   * horizontal max then tells whether any of the four is a candidate. */
  for (; i + 4 <= n; i += 4) {
    const uint64x2_t ea = vorrq_u64(vbicq_u64(q_lo, vld1q_u64(&sets[i + 0].w[0])),
                                    vbicq_u64(q_hi, vld1q_u64(&sets[i + 0].w[2])));
    const uint64x2_t eb = vorrq_u64(vbicq_u64(q_lo, vld1q_u64(&sets[i + 1].w[0])),
                                    vbicq_u64(q_hi, vld1q_u64(&sets[i + 1].w[2])));
    const uint64x2_t ec = vorrq_u64(vbicq_u64(q_lo, vld1q_u64(&sets[i + 2].w[0])),
                                    vbicq_u64(q_hi, vld1q_u64(&sets[i + 2].w[2])));
    const uint64x2_t ed = vorrq_u64(vbicq_u64(q_lo, vld1q_u64(&sets[i + 3].w[0])),
                                    vbicq_u64(q_hi, vld1q_u64(&sets[i + 3].w[2])));
    const uint64x2_t ab = vorrq_u64(vzip1q_u64(ea, eb), vzip2q_u64(ea, eb));
    const uint64x2_t cd = vorrq_u64(vzip1q_u64(ec, ed), vzip2q_u64(ec, ed));
    const uint64x2_t zab = vceqzq_u64(ab);
    const uint64x2_t zcd = vceqzq_u64(cd);
    size_t j;
    if (vmaxvq_u32(vreinterpretq_u32_u64(vorrq_u64(zab, zcd))) == 0) continue;
    for (j = 0; j < 4; j++) {
      const uint64_t hit = (j < 2) ? (j == 0 ? vgetq_lane_u64(zab, 0) : vgetq_lane_u64(zab, 1))
                                   : (j == 2 ? vgetq_lane_u64(zcd, 0) : vgetq_lane_u64(zcd, 1));
      if (hit) {
        const uint64x2_t s_lo = vld1q_u64(&sets[i + j].w[0]);
        const uint64x2_t s_hi = vld1q_u64(&sets[i + j].w[2]);
        vt_scan_hit(ix, i + j, subset_neon(s_lo, s_hi, q_lo, q_hi), out);
      }
    }
  }
  for (; i < n; i++) {
    const uint64x2_t s_lo = vld1q_u64(&sets[i].w[0]);
    const uint64x2_t s_hi = vld1q_u64(&sets[i].w[2]);
    if (subset_neon(q_lo, q_hi, s_lo, s_hi))
      vt_scan_hit(ix, i, subset_neon(s_lo, s_hi, q_lo, q_hi), out);
  }
}
