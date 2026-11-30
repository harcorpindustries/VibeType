#include "vibetype/chord_index.h"

#include <stdlib.h>
#include <string.h>

int vt_chord_index_init(vt_chord_index *ix, size_t cap) {
  memset(ix, 0, sizeof(*ix));
  if (cap == 0) return 0;
  ix->sets = (vt_keyset *)malloc(cap * sizeof(vt_keyset));
  ix->ids = (uint32_t *)malloc(cap * sizeof(uint32_t));
  ix->win_us = (uint64_t *)malloc(cap * sizeof(uint64_t));
  if (!ix->sets || !ix->ids || !ix->win_us) {
    vt_chord_index_free(ix);
    return -1;
  }
  ix->cap = cap;
  return 0;
}

void vt_chord_index_free(vt_chord_index *ix) {
  free(ix->sets);
  free(ix->ids);
  free(ix->win_us);
  memset(ix, 0, sizeof(*ix));
}

void vt_chord_index_push(vt_chord_index *ix, const vt_keyset *keys,
                         uint32_t id, uint64_t win_us) {
  if (ix->n >= ix->cap) return;
  ix->sets[ix->n] = *keys;
  ix->ids[ix->n] = id;
  ix->win_us[ix->n] = win_us;
  ix->n++;
}

void vt_chord_index_finalize(vt_chord_index *ix) { (void)ix; }

void vt_chord_index_scan_scalar(const vt_chord_index *ix,
                                const vt_keyset *query, vt_scan_result *out) {
  size_t i;
  out->exact = -1;
  out->any = 0;
  out->proper_superset = 0;
  out->max_window_us = 0;
  for (i = 0; i < ix->n; i++) {
    const vt_keyset *s = &ix->sets[i];
    if (!vt_keyset_subset(query, s)) continue;
    out->any = 1;
    if (ix->win_us[i] > out->max_window_us) out->max_window_us = ix->win_us[i];
    if (vt_keyset_eq(query, s)) out->exact = (long)ix->ids[i];
    else out->proper_superset = 1;
  }
}

void vt_chord_index_scan(const vt_chord_index *ix, const vt_keyset *query,
                         vt_scan_result *out) {
  vt_chord_index_scan_scalar(ix, query, out);
}
