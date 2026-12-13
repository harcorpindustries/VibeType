#include "vibetype/suggest.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "vibetype/keys.h"
#include "vibetype/keyset.h"

void vt_wordtrack_reset(vt_wordtrack *t) { memset(t, 0, sizeof(*t)); }

static int is_letter(uint8_t k) { return k >= VT_KEY_A && k <= VT_KEY_Z; }

/* Keys that end a word: space, Enter, Tab and punctuation. */
static int ends_word(uint8_t k, int shift) {
  switch (k) {
    case VT_KEY_SPACE: case VT_KEY_ENTER: case VT_KEY_KP_ENTER: case VT_KEY_TAB:
    case VT_KEY_COMMA: case VT_KEY_PERIOD: case VT_KEY_SEMICOLON: case VT_KEY_QUOTE:
    case VT_KEY_SLASH: case VT_KEY_MINUS: case VT_KEY_LBRACKET: case VT_KEY_RBRACKET:
      return 1;
    default:
      /* Shift+1 and Shift+9/0: "!", "(" and ")" */
      return shift && (k == VT_KEY_1 || k == VT_KEY_9 || k == VT_KEY_0);
  }
}

int vt_wordtrack_key(vt_wordtrack *t, const vt_corpus *c, uint8_t key, int down) {
  int bit, found;
  if (key >= VT_KEY_LCTRL && key <= VT_KEY_RMETA) {
    bit = 1 << (key - VT_KEY_LCTRL);
    if (down) t->mods |= bit;
    else t->mods &= ~bit;
    return -1;
  }
  if (!down) return -1;
  if (t->mods & ~((1 << (VT_KEY_LSHIFT - VT_KEY_LCTRL)) | (1 << (VT_KEY_RSHIFT - VT_KEY_LCTRL)))) {
    /* a shortcut (Ctrl+A, Cmd+V ...): whatever the word was, it is not typed text */
    t->n = 0;
    t->junk = 1;
    return -1;
  }
  if (is_letter(key)) {
    if (t->junk) return -1;
    if (t->n >= VT_CORPUS_MAX_LEN) {
      t->junk = 1;
      t->n = 0;
      return -1;
    }
    t->keys[t->n++] = key;
    return -1;
  }
  if (key == VT_KEY_BACKSPACE) {
    if (t->n > 0 && !t->junk) t->n--;
    else t->junk = 1; /* editing what came before: not a fresh word */
    return -1;
  }
  if (ends_word(key, t->mods & ((1 << (VT_KEY_LSHIFT - VT_KEY_LCTRL)) |
                                (1 << (VT_KEY_RSHIFT - VT_KEY_LCTRL))))) {
    found = (!t->junk && t->n > 0) ? vt_corpus_find(c, t->keys, t->n) : -1;
    t->n = 0;
    t->junk = 0;
    memset(t->keys, 0, sizeof(t->keys));
    return found;
  }
  /* digits, arrows, Delete, Escape ...: the word is not plain typing */
  t->n = 0;
  t->junk = 1;
  memset(t->keys, 0, sizeof(t->keys));
  return -1;
}

int vt_corpus_find(const vt_corpus *c, const uint8_t *keys, int n) {
  uint32_t i;
  if (!c || n <= 0 || n > VT_CORPUS_MAX_LEN) return -1;
  for (i = 0; i < c->n; i++)
    if (c->len[i] == n && memcmp(c->keys[i], keys, (size_t)n) == 0) return (int)i;
  return -1;
}

/* ---- suggestions ------------------------------------------------------ */

static int same_word(const char *payload, const char *word) {
  size_t n = strlen(word), i;
  if (!payload) return 0;
  for (i = 0; i < n; i++) {
    char p = payload[i];
    if (p >= 'A' && p <= 'Z') p = (char)(p + 32);
    if (p != word[i]) return 0;
  }
  while (payload[n] == ' ') n++;
  return payload[n] == '\0';
}

static int has_chord_for(const vt_dict *d, const char *word) {
  size_t i;
  for (i = 0; i < d->n_entries; i++)
    if (d->entries[i].action == VT_ACTION_TEXT && same_word(d->entries[i].payload, word)) return 1;
  return 0;
}

static int keys_taken(const vt_dict *d, const vt_keyset *ks, const vt_suggestion *got,
                      size_t n_got) {
  size_t i;
  int k;
  for (i = 0; i < d->n_entries; i++)
    if (d->entries[i].kind == VT_ENTRY_CHORD && vt_keyset_eq(&d->entries[i].keys, ks)) return 1;
  for (i = 0; i < n_got; i++) {
    vt_keyset o;
    vt_keyset_clear(&o);
    for (k = 0; k < got[i].n_keys; k++) vt_keyset_add(&o, got[i].keys[k]);
    if (vt_keyset_eq(&o, ks)) return 1;
  }
  return 0;
}

typedef struct cand {
  uint8_t pos[VT_SUGGEST_MAX_KEYS]; /* indices into the distinct letters */
  int k;
} cand;

#define MAX_CANDS 1024

/* Keys for `word` (letters `lk`, `len` long). Returns 0 when none are free. */
static int pick_keys(const vt_corpus *c, const vt_dict *d, const uint8_t *lk, int len,
                     const vt_suggestion *got, size_t n_got, vt_suggestion *out) {
  uint8_t distinct[VT_CORPUS_MAX_LEN];
  int nd = 0, i, j, m, kmax, best = -1, best_level = 0, best_first = 0;
  uint32_t best_score = 0;
  cand *cands = (cand *)malloc(MAX_CANDS * sizeof(cand));
  uint64_t *masks = (uint64_t *)malloc(MAX_CANDS * sizeof(uint64_t));
  vt_conflict *res = (vt_conflict *)malloc(MAX_CANDS * sizeof(vt_conflict));
  uint32_t nc = 0, ci;
  if (!cands || !masks || !res) {
    free(cands);
    free(masks);
    free(res);
    return 0;
  }
  for (i = 0; i < len; i++) {
    for (j = 0; j < nd && distinct[j] != lk[i]; j++) {
    }
    if (j == nd) distinct[nd++] = lk[i];
  }
  kmax = nd < 3 ? nd : 3;
  /* pairs and triples of the word's letters, in word order */
  for (i = 0; i < nd; i++)
    for (j = i + 1; j < nd; j++) {
      if (nc < MAX_CANDS) {
        cands[nc].pos[0] = (uint8_t)i;
        cands[nc].pos[1] = (uint8_t)j;
        cands[nc++].k = 2;
      }
      for (m = j + 1; kmax >= 3 && m < nd; m++)
        if (nc < MAX_CANDS) {
          cands[nc].pos[0] = (uint8_t)i;
          cands[nc].pos[1] = (uint8_t)j;
          cands[nc].pos[2] = (uint8_t)m;
          cands[nc++].k = 3;
        }
    }
  for (ci = 0; ci < nc; ci++) {
    vt_keyset ks;
    vt_keyset_clear(&ks);
    for (i = 0; i < cands[ci].k; i++) vt_keyset_add(&ks, distinct[cands[ci].pos[i]]);
    masks[ci] = keys_taken(d, &ks, got, n_got) ? 0 : vt_chord_mask64(&ks);
  }
  vt_conflict_cpu(c, masks, nc, res);
  for (ci = 0; ci < nc; ci++) {
    int level, first;
    if (!masks[ci]) continue;
    level = vt_conflict_level(res[ci].score);
    first = cands[ci].pos[0] == 0; /* starts with the word's first letter */
    if (best < 0 || level < best_level ||
        (level == best_level && first > best_first) ||
        (level == best_level && first == best_first && cands[ci].k < cands[best].k) ||
        (level == best_level && first == best_first && cands[ci].k == cands[best].k &&
         res[ci].score < best_score)) {
      best = (int)ci;
      best_level = level;
      best_first = first;
      best_score = res[ci].score;
    }
  }
  if (best >= 0) {
    size_t n = 0;
    out->n_keys = cands[best].k;
    out->risk = best_level;
    out->spec[0] = '\0';
    for (i = 0; i < out->n_keys; i++) {
      const char *nm;
      out->keys[i] = distinct[cands[best].pos[i]];
      nm = vt_key_name(out->keys[i]);
      n += (size_t)snprintf(out->spec + n, sizeof(out->spec) - n, "%s%s", i ? "+" : "",
                            nm ? nm : "?");
      if (n >= sizeof(out->spec)) n = sizeof(out->spec) - 1;
    }
  }
  free(cands);
  free(masks);
  free(res);
  return best >= 0;
}

typedef struct ranked {
  size_t word; /* index into s->words */
  int corpus;
  uint64_t est;
} ranked;

static int by_est(const void *a, const void *b) {
  const ranked *x = (const ranked *)a, *y = (const ranked *)b;
  if (x->est != y->est) return x->est < y->est ? 1 : -1;
  return x->corpus - y->corpus;
}

static int by_saved(const void *a, const void *b) {
  const vt_suggestion *x = (const vt_suggestion *)a, *y = (const vt_suggestion *)b;
  if (x->saved != y->saved) return x->saved < y->saved ? 1 : -1;
  return strcmp(x->word, y->word);
}

size_t vt_suggest(const vt_corpus *c, const vt_stats *s, const vt_dict *d, uint64_t min_count,
                  vt_suggestion *out, size_t cap) {
  ranked *r;
  size_t i, nr = 0, n = 0;
  int space = d->settings.auto_space ? 1 : 0;
  if (!c || !s || !d || cap == 0 || s->n_words == 0) return 0;
  r = (ranked *)malloc(s->n_words * sizeof(ranked));
  if (!r) return 0;
  for (i = 0; i < s->n_words; i++) {
    const vt_stats_word *w = &s->words[i];
    uint32_t j;
    int found = -1;
    size_t len = strlen(w->word);
    if (w->count < min_count || len < 3) continue;
    for (j = 0; j < c->n && found < 0; j++)
      if (!strcmp(c->words[j], w->word)) found = (int)j;
    if (found < 0 || has_chord_for(d, w->word)) continue;
    r[nr].word = i;
    r[nr].corpus = found;
    r[nr].est = w->count * (uint64_t)(len + (size_t)space - 2);
    nr++;
  }
  qsort(r, nr, sizeof(*r), by_est);
  /* most promising first; words with no free keys are passed over */
  for (i = 0; i < nr && n < cap; i++) {
    const vt_stats_word *w = &s->words[r[i].word];
    vt_suggestion sg;
    int len = c->len[r[i].corpus], per;
    memset(&sg, 0, sizeof(sg));
    if (!pick_keys(c, d, c->keys[r[i].corpus], len, out, n, &sg)) continue;
    (void)snprintf(sg.word, sizeof(sg.word), "%s", w->word);
    sg.count = w->count;
    per = len + space - sg.n_keys;
    if (per <= 0) continue;
    sg.saved = w->count * (uint64_t)per;
    out[n++] = sg;
  }
  free(r);
  qsort(out, n, sizeof(*out), by_saved);
  return n;
}
