/* Chord suggestions: common words you type often that have no chord yet,
 * each with keys to chord it.
 *
 * Only words from the built-in list of common words are ever counted
 * (vt_corpus_builtin): the tracker follows the letters of the word being
 * typed in a small buffer that is cleared at every word end, and a word
 * that is not on the list is dropped without a trace. */
#ifndef VIBETYPE_SUGGEST_H
#define VIBETYPE_SUGGEST_H

#include <stddef.h>
#include <stdint.h>

#include "vibetype/conflict.h"
#include "vibetype/dict.h"
#include "vibetype/stats.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct vt_wordtrack {
  uint8_t keys[VT_CORPUS_MAX_LEN]; /* letters of the word so far (HID codes) */
  int n;
  int junk;         /* this word cannot be a listed one (digits, edits, too long) */
  int mods;         /* Ctrl/Alt/Meta held */
} vt_wordtrack;

void vt_wordtrack_reset(vt_wordtrack *t);

/* A key that was really typed (let through, or replayed by the engine).
 * Returns the corpus index of a listed word that just ended, or -1. */
int vt_wordtrack_key(vt_wordtrack *t, const vt_corpus *c, uint8_t key, int down);

/* Corpus index of the word with these letter keys, or -1. */
int vt_corpus_find(const vt_corpus *c, const uint8_t *keys, int n);

#define VT_SUGGEST_MAX_KEYS 4

typedef struct vt_suggestion {
  char word[VT_STATS_WORD_MAX];
  uint64_t count;   /* times typed */
  uint64_t saved;   /* key presses a chord would have saved on those */
  uint8_t keys[VT_SUGGEST_MAX_KEYS];
  int n_keys;
  int risk;         /* vt_conflict_level of the keys: 0 none .. 3 high */
  char spec[32];    /* the keys as the chord file writes them, e.g. "f+n+c" */
} vt_suggestion;

/* Up to `cap` suggestions, most key presses saved first: listed words
 * typed at least `min_count` times, at least three letters long, that no
 * text chord in `d` types yet. Each gets keys from its own letters that no
 * chord in `d` (or an earlier suggestion) uses, with the lowest risk of
 * firing by accident while typing. */
size_t vt_suggest(const vt_corpus *c, const vt_stats *s, const vt_dict *d, uint64_t min_count,
                  vt_suggestion *out, size_t cap);

#ifdef __cplusplus
}
#endif

#endif
