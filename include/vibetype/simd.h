/* SIMD back-end selection for the chord index scan.
 *
 * The best implementation supported by the CPU is picked automatically at
 * first use. Set the environment variable VIBETYPE_SIMD to "scalar",
 * "sse4.1", "avx2" or "neon" to force one (ignored if unavailable). */
#ifndef VIBETYPE_SIMD_H
#define VIBETYPE_SIMD_H

#include "vibetype/chord_index.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum vt_simd_level {
  VT_SIMD_SCALAR = 0,
  VT_SIMD_SSE41,
  VT_SIMD_AVX2,
  VT_SIMD_NEON,
  VT_SIMD_COUNT
} vt_simd_level;

/* Compiled in and supported by this CPU. */
int vt_simd_available(vt_simd_level level);

/* Level used by vt_chord_index_scan(). */
vt_simd_level vt_simd_active(void);

/* Force a level. Returns 0, or -1 if it is not available. */
int vt_simd_select(vt_simd_level level);

const char *vt_simd_name(vt_simd_level level);

/* Run the scan with a specific level (must be available). */
void vt_chord_index_scan_level(vt_simd_level level, const vt_chord_index *ix,
                               const vt_keyset *query, vt_scan_result *out);

#ifdef __cplusplus
}
#endif

#endif /* VIBETYPE_SIMD_H */
