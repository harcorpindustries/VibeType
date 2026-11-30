#include "vibetype/conflict.h"

#include <stdlib.h>
#include <string.h>

#include "vibetype/keys.h"

extern const char *const vt_words_en[];
extern const size_t vt_words_en_count;

static uint8_t letter_key(char ch) {
  if (ch >= 'a' && ch <= 'z') return (uint8_t)(VT_KEY_A + (ch - 'a'));
  if (ch >= 'A' && ch <= 'Z') return (uint8_t)(VT_KEY_A + (ch - 'A'));
  if (ch == '\'') return VT_KEY_QUOTE;
  if (ch == '-') return VT_KEY_MINUS;
  return 0;
}

int vt_corpus_builtin(vt_corpus *c) {
  uint32_t i, n = (uint32_t)vt_words_en_count, k = 0;
  memset(c, 0, sizeof(*c));
  c->keys = (uint8_t(*)[VT_CORPUS_MAX_LEN])calloc(n, VT_CORPUS_MAX_LEN);
  c->len = (uint8_t *)calloc(n, 1);
  c->weight = (uint32_t *)calloc(n, sizeof(uint32_t));
  c->words = (const char **)calloc(n, sizeof(char *));
  if (!c->keys || !c->len || !c->weight || !c->words) {
    vt_corpus_free(c);
    return -1;
  }
  for (i = 0; i < n; i++) {
    const char *w = vt_words_en[i];
    size_t j, wl = strlen(w);
    int ok = wl > 0 && wl <= VT_CORPUS_MAX_LEN;
    for (j = 0; ok && j < k; j++)
      if (strcmp(c->words[j], w) == 0) ok = 0; /* listed twice */
    for (j = 0; ok && j < wl; j++) {
      c->keys[k][j] = letter_key(w[j]);
      if (!c->keys[k][j]) ok = 0;
    }
    if (!ok) continue;
    c->len[k] = (uint8_t)wl;
    /* Zipf-like: weight falls off with rank. */
    c->weight[k] = 100000u / (i + 20u);
    c->words[k] = w;
    k++;
  }
  c->n = k;
  return 0;
}

void vt_corpus_free(vt_corpus *c) {
  free(c->keys);
  free(c->len);
  free(c->weight);
  free((void *)c->words);
  memset(c, 0, sizeof(*c));
}

uint64_t vt_chord_mask64(const vt_keyset *keys) {
  if (keys->w[1] | keys->w[2] | keys->w[3]) return 0;
  return keys->w[0];
}

static unsigned popcount64(uint64_t x) {
  unsigned n = 0;
  while (x) {
    x &= x - 1;
    n++;
  }
  return n;
}

void vt_conflict_cpu(const vt_corpus *c, const uint64_t *masks, uint32_t n_masks,
                     vt_conflict *out) {
  uint32_t ci, wi;
  for (ci = 0; ci < n_masks; ci++) {
    uint64_t target = masks[ci];
    unsigned k = popcount64(target);
    out[ci].score = 0;
    out[ci].example = -1;
    if (k == 0) continue;
    for (wi = 0; wi < c->n; wi++) {
      unsigned len = c->len[wi], span, s, j;
      int hit = 0;
      if (k > len) continue;
      for (span = k; span <= k + 1 && span <= len && !hit; span++) {
        for (s = 0; s + span <= len && !hit; s++) {
          uint64_t acc = 0;
          for (j = 0; j < span; j++) acc |= (uint64_t)1 << c->keys[wi][s + j];
          if (acc == target) hit = 1;
        }
      }
      if (hit) {
        out[ci].score += c->weight[wi];
        if (out[ci].example < 0) out[ci].example = (int32_t)wi;
      }
    }
  }
}

int vt_conflict_level(uint32_t score) {
  if (score == 0) return 0;
  if (score >= 3000) return 3;
  if (score >= 800) return 2;
  return 1;
}

const char *vt_conflict_level_name(int level) {
  static const char *const names[] = {"none", "low", "medium", "high"};
  return names[level < 0 || level > 3 ? 0 : level];
}
