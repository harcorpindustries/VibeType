/* 256-bit key set: one bit per key code. Small, copyable, SIMD friendly. */
#ifndef VIBETYPE_KEYSET_H
#define VIBETYPE_KEYSET_H

#include <stdint.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct vt_keyset {
  uint64_t w[4];
} vt_keyset;

static inline void vt_keyset_clear(vt_keyset *s) { memset(s, 0, sizeof(*s)); }

static inline void vt_keyset_add(vt_keyset *s, uint8_t k) {
  s->w[k >> 6] |= (uint64_t)1 << (k & 63u);
}

static inline void vt_keyset_remove(vt_keyset *s, uint8_t k) {
  s->w[k >> 6] &= ~((uint64_t)1 << (k & 63u));
}

static inline int vt_keyset_has(const vt_keyset *s, uint8_t k) {
  return (int)((s->w[k >> 6] >> (k & 63u)) & 1u);
}

static inline int vt_keyset_is_empty(const vt_keyset *s) {
  return (s->w[0] | s->w[1] | s->w[2] | s->w[3]) == 0;
}

static inline int vt_keyset_eq(const vt_keyset *a, const vt_keyset *b) {
  return ((a->w[0] ^ b->w[0]) | (a->w[1] ^ b->w[1]) | (a->w[2] ^ b->w[2]) |
          (a->w[3] ^ b->w[3])) == 0;
}

/* Nonzero when every key of a is also in b. */
static inline int vt_keyset_subset(const vt_keyset *a, const vt_keyset *b) {
  return ((a->w[0] & ~b->w[0]) | (a->w[1] & ~b->w[1]) |
          (a->w[2] & ~b->w[2]) | (a->w[3] & ~b->w[3])) == 0;
}

static inline void vt_keyset_union(vt_keyset *dst, const vt_keyset *src) {
  dst->w[0] |= src->w[0];
  dst->w[1] |= src->w[1];
  dst->w[2] |= src->w[2];
  dst->w[3] |= src->w[3];
}

static inline void vt_keyset_intersect(vt_keyset *dst, const vt_keyset *src) {
  dst->w[0] &= src->w[0];
  dst->w[1] &= src->w[1];
  dst->w[2] &= src->w[2];
  dst->w[3] &= src->w[3];
}

static inline unsigned vt_popcount64(uint64_t x) {
  x = x - ((x >> 1) & 0x5555555555555555ull);
  x = (x & 0x3333333333333333ull) + ((x >> 2) & 0x3333333333333333ull);
  x = (x + (x >> 4)) & 0x0F0F0F0F0F0F0F0Full;
  return (unsigned)((x * 0x0101010101010101ull) >> 56);
}

static inline unsigned vt_keyset_count(const vt_keyset *s) {
  return vt_popcount64(s->w[0]) + vt_popcount64(s->w[1]) +
         vt_popcount64(s->w[2]) + vt_popcount64(s->w[3]);
}

#ifdef __cplusplus
}
#endif

#endif /* VIBETYPE_KEYSET_H */
