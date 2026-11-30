/* Chord index: the hot lookup on every key press. Given the set of keys
 * pressed so far, find whether any chord could still match, whether one
 * matches exactly, and the widest timing window among the candidates. */
#ifndef VIBETYPE_CHORD_INDEX_H
#define VIBETYPE_CHORD_INDEX_H

#include <stddef.h>
#include <stdint.h>

#include "vibetype/keyset.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct vt_chord_index {
  vt_keyset *sets;   /* chord key sets */
  uint32_t *ids;     /* dict entry index per chord */
  uint64_t *win_us;  /* timing window per chord */
  size_t n;
  size_t cap;
} vt_chord_index;

typedef struct vt_scan_result {
  long exact;               /* entry id whose keys equal the query, or -1 */
  int any;                  /* some chord contains every queried key */
  int proper_superset;      /* some chord strictly contains the query */
  uint64_t max_window_us;   /* widest window among containing chords */
} vt_scan_result;

int vt_chord_index_init(vt_chord_index *ix, size_t cap);
void vt_chord_index_free(vt_chord_index *ix);
void vt_chord_index_push(vt_chord_index *ix, const vt_keyset *keys,
                         uint32_t id, uint64_t win_us);
void vt_chord_index_finalize(vt_chord_index *ix);

void vt_chord_index_scan(const vt_chord_index *ix, const vt_keyset *query,
                         vt_scan_result *out);

/* Portable reference implementation (always available, used for testing). */
void vt_chord_index_scan_scalar(const vt_chord_index *ix,
                                const vt_keyset *query, vt_scan_result *out);

#ifdef __cplusplus
}
#endif

#endif /* VIBETYPE_CHORD_INDEX_H */
