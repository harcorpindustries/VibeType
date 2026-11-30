/* Accidental-trigger risk: how often a chord's keys show up as a contiguous
 * run while typing ordinary words (so a fast roll-over could fire it).
 *
 * Scoring: for every word in a frequency-ranked corpus, if some contiguous
 * run of its letters uses exactly the chord's keys (repeats allowed, run
 * length k or k+1 for a k-key chord), the word's weight is added to the
 * chord's score. The most frequent such word is reported as an example.
 * The same algorithm runs on the CPU here and as a compute shader in the UI. */
#ifndef VIBETYPE_CONFLICT_H
#define VIBETYPE_CONFLICT_H

#include <stddef.h>
#include <stdint.h>

#include "vibetype/keyset.h"

#ifdef __cplusplus
extern "C" {
#endif

#define VT_CORPUS_MAX_LEN 16

typedef struct vt_corpus {
  uint32_t n;
  uint8_t (*keys)[VT_CORPUS_MAX_LEN]; /* HID codes per letter */
  uint8_t *len;
  uint32_t *weight;  /* fixed point, larger = more common */
  const char **words; /* points into static or owned storage */
} vt_corpus;

typedef struct vt_conflict {
  uint32_t score;   /* sum of weights of words that could trigger it */
  int32_t example;  /* index of the most common such word, or -1 */
} vt_conflict;

/* Built-in list of common English words, most frequent first. */
int vt_corpus_builtin(vt_corpus *c);
void vt_corpus_free(vt_corpus *c);

/* 64-bit mask of a chord's keys, or 0 when a key is outside the range that
 * words can produce (modifiers, F-keys...): such chords cannot conflict. */
uint64_t vt_chord_mask64(const vt_keyset *keys);

void vt_conflict_cpu(const vt_corpus *c, const uint64_t *masks, uint32_t n_masks,
                     vt_conflict *out);

/* 0 none, 1 low, 2 medium, 3 high. */
int vt_conflict_level(uint32_t score);
const char *vt_conflict_level_name(int level);

#ifdef __cplusplus
}
#endif

#endif
