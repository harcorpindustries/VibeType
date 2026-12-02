#ifndef VT_UI_FONT_H
#define VT_UI_FONT_H

#include <stddef.h>
#include <stdint.h>

enum {
  VT_FONT_SMALL = 0, /* 12 px, text-xs */
  VT_FONT_BODY,      /* 14 px, text-sm */
  VT_FONT_HEAD,      /* 18 px, text-lg semibold */
  VT_FONT_TITLE,     /* 24 px, text-2xl semibold */
  VT_FONT_HUGE,      /* 48 px, text-5xl semibold */
  VT_FONT_MONO,      /* 18 px */
  VT_FONT_MONO_LG,   /* 28 px: the speed test's words */
  VT_FONT_COUNT
};

typedef struct vt_glyph {
  float x0, y0, x1, y1; /* quad relative to the pen (logical px) */
  float u0, v0, u1, v1;
  float advance;
} vt_glyph;

#define VT_FONT_FIRST 32
#define VT_FONT_ASCII 95
#define VT_FONT_EXTRA 6 /* · × … → • ✓-like fallbacks */

typedef struct vt_font {
  float size;    /* logical px */
  float ascent;  /* logical px above baseline */
  float descent; /* logical px below baseline (positive) */
  vt_glyph glyphs[VT_FONT_ASCII + VT_FONT_EXTRA];
} vt_font;

typedef struct vt_fonts {
  float scale;
  uint8_t *atlas;
  uint32_t aw, ah;
  vt_font f[VT_FONT_COUNT];
} vt_fonts;

/* Bakes every font at the given content scale (2.0 on Retina). */
int vt_fonts_build(vt_fonts *fs, float scale);
void vt_fonts_free(vt_fonts *fs);

/* Glyph for a code point (falls back to '?'). */
const vt_glyph *vt_font_glyph(const vt_font *f, uint32_t cp);
/* Decodes one UTF-8 code point and advances *s. */
uint32_t vt_utf8_next(const char **s);
float vt_text_width(const vt_fonts *fs, int font, const char *s);
float vt_text_width_n(const vt_fonts *fs, int font, const char *s, size_t n);

#endif
