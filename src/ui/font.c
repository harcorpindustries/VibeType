#include "font.h"

#include <stdlib.h>
#include <string.h>

#include "stb_truetype.h"

extern const unsigned char vt_font_sans[];
extern const size_t vt_font_sans_size;
extern const unsigned char vt_font_sans_semi[];
extern const size_t vt_font_sans_semi_size;
extern const unsigned char vt_font_mono[];
extern const size_t vt_font_mono_size;

/* Tailwind's type scale: text-xs, text-sm, text-lg, text-2xl, text-5xl and
 * text-lg for monospace; headings are semibold. */
static const float k_sizes[VT_FONT_COUNT] = {12.0f, 14.0f, 18.0f, 24.0f, 48.0f, 18.0f, 28.0f};
static const int k_extra_cp[VT_FONT_EXTRA] = {0x00B7, 0x00D7, 0x2026, 0x2192, 0x2022, 0x2190};

uint32_t vt_utf8_next(const char **ps) {
  const unsigned char *s = (const unsigned char *)*ps;
  uint32_t cp;
  int n, i;
  if (s[0] < 0x80) {
    cp = s[0];
    n = 1;
  } else if ((s[0] & 0xE0) == 0xC0) {
    cp = s[0] & 0x1Fu;
    n = 2;
  } else if ((s[0] & 0xF0) == 0xE0) {
    cp = s[0] & 0x0Fu;
    n = 3;
  } else if ((s[0] & 0xF8) == 0xF0) {
    cp = s[0] & 0x07u;
    n = 4;
  } else {
    *ps += 1;
    return '?';
  }
  for (i = 1; i < n; i++) {
    if ((s[i] & 0xC0) != 0x80) {
      *ps += i;
      return '?';
    }
    cp = (cp << 6) | (s[i] & 0x3Fu);
  }
  *ps += n;
  return cp;
}

const vt_glyph *vt_font_glyph(const vt_font *f, uint32_t cp) {
  int i;
  if (cp >= VT_FONT_FIRST && cp < VT_FONT_FIRST + VT_FONT_ASCII)
    return &f->glyphs[cp - VT_FONT_FIRST];
  for (i = 0; i < VT_FONT_EXTRA; i++)
    if ((uint32_t)k_extra_cp[i] == cp) return &f->glyphs[VT_FONT_ASCII + i];
  return &f->glyphs['?' - VT_FONT_FIRST];
}

float vt_text_width_n(const vt_fonts *fs, int font, const char *s, size_t n) {
  const char *end = s + n;
  float w = 0.0f;
  while (s < end && *s) w += vt_font_glyph(&fs->f[font], vt_utf8_next(&s))->advance;
  return w;
}

float vt_text_width(const vt_fonts *fs, int font, const char *s) {
  return vt_text_width_n(fs, font, s, strlen(s));
}

static int bake(vt_fonts *fs, stbtt_pack_context *pc, int idx) {
  const unsigned char *data = (idx == VT_FONT_MONO || idx == VT_FONT_MONO_LG) ? vt_font_mono
                              : (idx == VT_FONT_HEAD || idx == VT_FONT_TITLE || idx == VT_FONT_HUGE)
                                  ? vt_font_sans_semi
                                  : vt_font_sans;
  float px = k_sizes[idx] * fs->scale;
  stbtt_packedchar ascii[VT_FONT_ASCII], extra[VT_FONT_EXTRA];
  stbtt_pack_range ranges[2];
  stbtt_fontinfo info;
  int asc, desc, gap, i;
  float sc;
  vt_font *f = &fs->f[idx];

  memset(ranges, 0, sizeof(ranges));
  ranges[0].font_size = px;
  ranges[0].first_unicode_codepoint_in_range = VT_FONT_FIRST;
  ranges[0].num_chars = VT_FONT_ASCII;
  ranges[0].chardata_for_range = ascii;
  ranges[1].font_size = px;
  ranges[1].array_of_unicode_codepoints = (int *)(void *)k_extra_cp;
  ranges[1].num_chars = VT_FONT_EXTRA;
  ranges[1].chardata_for_range = extra;
  stbtt_PackSetOversampling(pc, px < 40.0f ? 2u : 1u, 1u);
  if (!stbtt_PackFontRanges(pc, data, 0, ranges, 2)) return -1;

  stbtt_InitFont(&info, data, stbtt_GetFontOffsetForIndex(data, 0));
  stbtt_GetFontVMetrics(&info, &asc, &desc, &gap);
  sc = stbtt_ScaleForPixelHeight(&info, px);
  f->size = k_sizes[idx];
  f->ascent = (float)asc * sc / fs->scale;
  f->descent = (float)-desc * sc / fs->scale;

  for (i = 0; i < VT_FONT_ASCII + VT_FONT_EXTRA; i++) {
    const stbtt_packedchar *pcg = i < VT_FONT_ASCII ? &ascii[i] : &extra[i - VT_FONT_ASCII];
    vt_glyph *g = &f->glyphs[i];
    g->x0 = pcg->xoff / fs->scale;
    g->y0 = pcg->yoff / fs->scale;
    g->x1 = pcg->xoff2 / fs->scale;
    g->y1 = pcg->yoff2 / fs->scale;
    g->u0 = (float)pcg->x0 / (float)fs->aw;
    g->v0 = (float)pcg->y0 / (float)fs->ah;
    g->u1 = (float)pcg->x1 / (float)fs->aw;
    g->v1 = (float)pcg->y1 / (float)fs->ah;
    g->advance = pcg->xadvance / fs->scale;
  }
  return 0;
}

int vt_fonts_build(vt_fonts *fs, float scale) {
  stbtt_pack_context pc;
  int i;
  vt_fonts_free(fs);
  fs->scale = scale < 1.0f ? 1.0f : scale;
  fs->aw = fs->scale > 1.5f ? 2048u : 1024u;
  fs->ah = fs->aw;
  fs->atlas = (uint8_t *)calloc((size_t)fs->aw * fs->ah, 1);
  if (!fs->atlas) return -1;
  if (!stbtt_PackBegin(&pc, fs->atlas, (int)fs->aw, (int)fs->ah, 0, 1, NULL)) return -1;
  for (i = 0; i < VT_FONT_COUNT; i++) {
    if (bake(fs, &pc, i) != 0) {
      stbtt_PackEnd(&pc);
      return -1;
    }
  }
  stbtt_PackEnd(&pc);
  return 0;
}

void vt_fonts_free(vt_fonts *fs) {
  free(fs->atlas);
  fs->atlas = NULL;
}
