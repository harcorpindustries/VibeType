#ifndef VT_UI_FONT_H
#define VT_UI_FONT_H

/* Text: Inter (built in, one variable font for every weight) and the
 * system's monospace font, shaped by HarfBuzz and drawn by FreeType into
 * a glyph atlas that fills as new glyphs are needed. Characters the main
 * font lacks come from the built-in Noto fonts. */

#include <stddef.h>
#include <stdint.h>

enum {
  /* Harc Design's type scale */
  VT_FONT_SMALL = 0, /* footnote: 13 px */
  VT_FONT_BODY,      /* body: 17 px */
  VT_FONT_HEAD,      /* title 3: 20 px semibold */
  VT_FONT_TITLE,     /* title 1: 28 px bold */
  VT_FONT_HUGE,      /* large title: 34 px bold (big numbers) */
  VT_FONT_MONO,      /* 17 px monospace */
  VT_FONT_MONO_LG,   /* 28 px monospace: the speed test's words */
  VT_FONT_BUTTON,    /* headline: 17 px semibold (button labels) */
  VT_FONT_ICON,      /* 24 px Material Symbols Rounded, outline (inactive) */
  VT_FONT_ICON_FILL, /* 24 px Material Symbols Rounded, filled (active) */
  VT_FONT_COUNT
};

/* Where fonts come from. */
enum {
  VT_FONTS_SYSTEM = 0, /* Inter and the system's monospace font, Noto where missing */
  VT_FONTS_BUILTIN     /* built-in fonts only: Inter and Noto (tests, reproducible images) */
};

#define VT_FONT_FACES 2 /* per size: the main face, then the built-in fallback */

typedef struct vt_face {
  void *ft;      /* FT_Face */
  void *hb;      /* hb_font_t */
  void *blob;    /* hb_blob_t holding the file */
  int id;        /* index in the glyph cache key */
} vt_face;

typedef struct vt_font {
  float size;    /* logical px */
  int32_t track; /* letter spacing added after each character, device 26.6 px */
  float ascent;  /* logical px above baseline */
  float descent; /* logical px below baseline (positive) */
  vt_face faces[VT_FONT_FACES];
  int nfaces;
} vt_font;

/* One glyph placed by shaping, relative to the start of the text on its
 * baseline, in device pixels (26.6 fixed point). */
typedef struct vt_shaped {
  uint32_t gid;
  int16_t face;  /* index into vt_font.faces */
  int32_t x, y;  /* pen position + offset, 26.6 */
} vt_shaped;

/* A glyph in the atlas. x0..y1: the bitmap's box relative to the pen on
 * the baseline, logical px. */
typedef struct vt_glyph {
  float x0, y0, x1, y1;
  float u0, v0, u1, v1;
} vt_glyph;

typedef struct vt_glyph_slot {
  uint32_t key_face; /* face id + 1 (0 = empty) */
  uint32_t gid;
  vt_glyph g;
} vt_glyph_slot;

typedef struct vt_shape_slot {
  uint64_t hash;
  uint32_t font;
  uint32_t len;      /* bytes of text */
  uint32_t text;     /* offset into the text arena */
  uint32_t first, n; /* range in the glyph arena */
  int32_t width;     /* advance of the whole text, 26.6 */
  int used;
} vt_shape_slot;

#define VT_GLYPH_SLOTS 4096
#define VT_SHAPE_SLOTS 2048
#define VT_SHAPE_GLYPHS 65536
#define VT_SHAPE_TEXT ((size_t)256 * 1024)

typedef struct vt_fonts {
  float scale;
  int source;         /* VT_FONTS_SYSTEM or VT_FONTS_BUILTIN */
  void *ft;           /* FT_Library */
  vt_font f[VT_FONT_COUNT];
  char family[3][96]; /* names of the main faces: sans, semibold, mono */

  uint8_t *atlas;     /* 8-bit coverage */
  uint32_t aw, ah;
  uint32_t shelf_x, shelf_y, shelf_h;
  int atlas_dirty;    /* changed since vt_fonts_atlas_clean */
  int atlas_reset;    /* filled up and started over this frame: draw again */

  vt_glyph_slot *glyphs;
  vt_shape_slot *shapes;
  vt_shaped *shaped;
  char *text;
  uint32_t nshaped, ntext, nshapes;
} vt_fonts;

/* Opens the fonts at the given content scale (2.0 on Retina). Calling it
 * again (the scale changed) starts over. 0 on success. */
int vt_fonts_build(vt_fonts *fs, float scale);
int vt_fonts_build_from(vt_fonts *fs, float scale, int source);
void vt_fonts_free(vt_fonts *fs);

/* Shapes text (cached). Returns the glyphs and their count; *width gets
 * the advance in logical px. The pointer stays valid until the next call. */
const vt_shaped *vt_text_shape(vt_fonts *fs, int font, const char *s, size_t n, size_t *count,
                               float *width);
/* The atlas entry for a shaped glyph, drawing it on first use. NULL for
 * glyphs with nothing to draw (spaces). */
const vt_glyph *vt_font_glyph(vt_fonts *fs, int font, const vt_shaped *sg);

/* The atlas changed: upload it, then mark it clean. */
static inline int vt_fonts_atlas_changed(const vt_fonts *fs) { return fs->atlas_dirty; }
void vt_fonts_atlas_clean(vt_fonts *fs);

/* Decodes one UTF-8 code point and advances *s. */
uint32_t vt_utf8_next(const char **s);
float vt_text_width(vt_fonts *fs, int font, const char *s);
float vt_text_width_n(vt_fonts *fs, int font, const char *s, size_t n);

/* System font files, found the way each system names them. Fills path
 * (and the face index in a collection) for 0 = sans, 1 = sans semibold,
 * 2 = monospace; 0 on success. In sysfont.c. */
int vt_sysfont_find(int which, char *path, size_t cap, int *index);

#endif
