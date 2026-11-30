/* Shared declarations for the per-ISA scan implementations. */
#ifndef VT_SCAN_IMPL_H
#define VT_SCAN_IMPL_H

#include "vibetype/chord_index.h"

typedef void (*vt_scan_fn)(const vt_chord_index *, const vt_keyset *,
                           vt_scan_result *);

#if defined(VT_HAVE_SSE41)
void vt_scan_sse41(const vt_chord_index *ix, const vt_keyset *q,
                   vt_scan_result *out);
#endif
#if defined(VT_HAVE_AVX2)
void vt_scan_avx2(const vt_chord_index *ix, const vt_keyset *q,
                  vt_scan_result *out);
#endif
#if defined(VT_HAVE_NEON)
void vt_scan_neon(const vt_chord_index *ix, const vt_keyset *q,
                  vt_scan_result *out);
#endif

/* Record a candidate (query is a subset of chord i). */
static inline void vt_scan_hit(const vt_chord_index *ix, size_t i, int equal,
                               vt_scan_result *out) {
  out->any = 1;
  if (ix->win_us[i] > out->max_window_us) out->max_window_us = ix->win_us[i];
  if (equal) out->exact = (long)ix->ids[i];
  else out->proper_superset = 1;
}

static inline void vt_scan_reset(vt_scan_result *out) {
  out->exact = -1;
  out->any = 0;
  out->proper_superset = 0;
  out->max_window_us = 0;
}

#endif /* VT_SCAN_IMPL_H */
