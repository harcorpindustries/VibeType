#include "font.h"
#include "harc_tokens.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_MULTIPLE_MASTERS_H
#include <hb.h>

extern const unsigned char vt_font_sans[];
extern const size_t vt_font_sans_size;
extern const unsigned char vt_font_sans_semi[];
extern const size_t vt_font_sans_semi_size;
extern const unsigned char vt_font_mono[];
extern const size_t vt_font_mono_size;
extern const unsigned char vt_font_inter[];
extern const size_t vt_font_inter_size;
extern const unsigned char vt_font_icons[];
extern const size_t vt_font_icons_size;

/* Harc Design's type scale (design/tokens.json): size in logical px,
 * weight, and letter spacing in px. Monospace and icons keep their own
 * spacing. */
static const float k_sizes[VT_FONT_COUNT] = {
    HARC_TYPE_FOOTNOTE_SIZE, HARC_TYPE_BODY_SIZE,   HARC_TYPE_TITLE3_SIZE,
    HARC_TYPE_TITLE1_SIZE,   HARC_TYPE_LARGE_TITLE_SIZE, HARC_TYPE_BODY_SIZE,
    HARC_TYPE_TITLE1_SIZE,   HARC_TYPE_HEADLINE_SIZE, 24.0f, 24.0f};
static const float k_weights[VT_FONT_COUNT] = {
    HARC_TYPE_FOOTNOTE_WEIGHT, HARC_TYPE_BODY_WEIGHT,   HARC_TYPE_TITLE3_WEIGHT,
    HARC_TYPE_TITLE1_WEIGHT,   HARC_TYPE_LARGE_TITLE_WEIGHT, HARC_TYPE_BODY_WEIGHT,
    HARC_TYPE_BODY_WEIGHT,     HARC_TYPE_HEADLINE_WEIGHT, 400, 400};
static const float k_tracking[VT_FONT_COUNT] = {
    HARC_TYPE_FOOTNOTE_TRACKING, HARC_TYPE_BODY_TRACKING,   HARC_TYPE_TITLE3_TRACKING,
    HARC_TYPE_TITLE1_TRACKING,   HARC_TYPE_LARGE_TITLE_TRACKING, 0.0f,
    0.0f,                        HARC_TYPE_HEADLINE_TRACKING, 0.0f, 0.0f};

/* 0 sans, 1 semibold, 2 mono, 3 icons (outline), 4 icons (filled) */
static int style_of(int idx) {
  if (idx == VT_FONT_ICON) return 3;
  if (idx == VT_FONT_ICON_FILL) return 4;
  if (idx == VT_FONT_MONO || idx == VT_FONT_MONO_LG) return 2;
  return k_weights[idx] >= 600.0f ? 1 : 0; /* the built-in fallback: semibold for 600 and up */
}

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
    return 0xFFFD;
  }
  for (i = 1; i < n; i++) {
    if ((s[i] & 0xC0) != 0x80) {
      *ps += i;
      return 0xFFFD;
    }
    cp = (cp << 6) | (s[i] & 0x3Fu);
  }
  *ps += n;
  return cp;
}

/* ---- faces ------------------------------------------------------------ */

/* Variable fonts: the weight for the style, and the optical size for the
 * pixel size (as CSS does with font-optical-sizing: auto). */
static void set_axes(FT_Library lib, vt_face *fc, int idx, float px) {
  int style = style_of(idx);
  FT_Face face = (FT_Face)fc->ft;
  FT_MM_Var *mm = NULL;
  hb_variation_t vars[3];
  unsigned nv = 0, i;
  if (!FT_HAS_MULTIPLE_MASTERS(face) || FT_Get_MM_Var(face, &mm) != 0) return;
  {
    FT_Fixed *co = (FT_Fixed *)calloc(mm->num_axis ? mm->num_axis : 1, sizeof(FT_Fixed));
    if (!co) {
      (void)FT_Done_MM_Var(lib, mm);
      return;
    }
    for (i = 0; i < mm->num_axis; i++) {
      const FT_Var_Axis *ax = &mm->axis[i];
      double want;
      hb_tag_t tag;
      co[i] = ax->def;
      if (ax->tag == FT_MAKE_TAG('w', 'g', 'h', 't')) {
        want = (double)k_weights[idx];
        tag = HB_TAG('w', 'g', 'h', 't');
      } else if (ax->tag == FT_MAKE_TAG('o', 'p', 's', 'z')) {
        want = px;
        tag = HB_TAG('o', 'p', 's', 'z');
      } else if (ax->tag == FT_MAKE_TAG('F', 'I', 'L', 'L')) { /* icons */
        want = style == 4 ? 1.0 : 0.0;
        tag = HB_TAG('F', 'I', 'L', 'L');
      } else {
        continue;
      }
      if (want < (double)ax->minimum / 65536.0) want = (double)ax->minimum / 65536.0;
      if (want > (double)ax->maximum / 65536.0) want = (double)ax->maximum / 65536.0;
      co[i] = (FT_Fixed)(want * 65536.0);
      if (nv < 3) {
        vars[nv].tag = tag;
        vars[nv].value = (float)want;
        nv++;
      }
    }
    (void)FT_Set_Var_Design_Coordinates(face, mm->num_axis, co);
    free(co);
  }
  (void)FT_Done_MM_Var(lib, mm);
  if (nv) hb_font_set_variations((hb_font_t *)fc->hb, vars, nv);
}

/* Opens a face from a blob at a pixel size (device px). */
static int open_face(vt_fonts *fs, vt_face *fc, hb_blob_t *blob, int index, int idx, float dev_px,
                     float logical_px) {
  unsigned int len = 0;
  const char *data = hb_blob_get_data(blob, &len);
  FT_Face face = NULL;
  hb_face_t *hf;
  hb_font_t *hb;
  /* fontconfig's named-instance bits (above 16) are not used: the weight
   * is set through the variation axes instead. */
  index &= 0xFFFF;
  if (!data || len == 0) return -1;
  if (FT_New_Memory_Face((FT_Library)fs->ft, (const FT_Byte *)data, (FT_Long)len, index, &face) != 0)
    return -1;
  if (!FT_IS_SCALABLE(face) ||
      FT_Set_Char_Size(face, 0, (FT_F26Dot6)lroundf(dev_px * 64.0f), 72, 72) != 0) {
    (void)FT_Done_Face(face);
    return -1;
  }
  hf = hb_face_create(blob, (unsigned)index);
  hb = hb_font_create(hf);
  hb_face_destroy(hf);
  hb_font_set_scale(hb, (int)lroundf(dev_px * 64.0f), (int)lroundf(dev_px * 64.0f));
  fc->ft = face;
  fc->hb = hb;
  fc->blob = hb_blob_reference(blob);
  set_axes((FT_Library)fs->ft, fc, idx, logical_px);
  return 0;
}

static void close_face(vt_face *fc) {
  if (fc->hb) hb_font_destroy((hb_font_t *)fc->hb);
  if (fc->ft) (void)FT_Done_Face((FT_Face)fc->ft);
  if (fc->blob) hb_blob_destroy((hb_blob_t *)fc->blob);
  memset(fc, 0, sizeof(*fc));
}

static hb_blob_t *builtin_blob(int style) {
  const unsigned char *d = vt_font_sans;
  size_t n = vt_font_sans_size;
  if (style >= 3) {
    d = vt_font_icons;
    n = vt_font_icons_size;
  } else if (style == 2) {
    d = vt_font_mono;
    n = vt_font_mono_size;
  } else if (style == 1) {
    d = vt_font_sans_semi;
    n = vt_font_sans_semi_size;
  }
  return hb_blob_create((const char *)d, (unsigned)n, HB_MEMORY_MODE_READONLY, NULL, NULL);
}

/* ---- atlas ------------------------------------------------------------ */

static void atlas_reset(vt_fonts *fs) {
  memset(fs->atlas, 0, (size_t)fs->aw * fs->ah);
  memset(fs->glyphs, 0, sizeof(vt_glyph_slot) * VT_GLYPH_SLOTS);
  fs->shelf_x = 1;
  fs->shelf_y = 1;
  fs->shelf_h = 0;
  fs->atlas_dirty = 1;
}

/* A free w x h spot (with a 1 px gap), or -1 when full. */
static int atlas_place(vt_fonts *fs, uint32_t w, uint32_t h, uint32_t *x, uint32_t *y) {
  if (w + 2 > fs->aw || h + 2 > fs->ah) return -1;
  if (fs->shelf_x + w + 1 > fs->aw) { /* next shelf */
    fs->shelf_y += fs->shelf_h + 1;
    fs->shelf_x = 1;
    fs->shelf_h = 0;
  }
  if (fs->shelf_y + h + 1 > fs->ah) return -1;
  *x = fs->shelf_x;
  *y = fs->shelf_y;
  fs->shelf_x += w + 1;
  if (h > fs->shelf_h) fs->shelf_h = h;
  return 0;
}

void vt_fonts_atlas_clean(vt_fonts *fs) { fs->atlas_dirty = 0; }

static uint32_t mix32(uint32_t a, uint32_t b) {
  uint32_t h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u + (a << 6) + (a >> 2));
  h ^= h >> 15;
  h *= 0x85EBCA77u;
  h ^= h >> 13;
  return h;
}

static vt_glyph_slot *glyph_slot(vt_fonts *fs, uint32_t face_id, uint32_t gid, int *found) {
  uint32_t i = mix32(face_id, gid) % VT_GLYPH_SLOTS, n;
  for (n = 0; n < VT_GLYPH_SLOTS; n++, i = (i + 1) % VT_GLYPH_SLOTS) {
    vt_glyph_slot *s = &fs->glyphs[i];
    if (s->key_face == face_id + 1 && s->gid == gid) {
      *found = 1;
      return s;
    }
    if (s->key_face == 0) {
      *found = 0;
      return s;
    }
  }
  return NULL;
}

static const vt_glyph k_empty = {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};

const vt_glyph *vt_font_glyph(vt_fonts *fs, int font, const vt_shaped *sg) {
  const vt_face *fc;
  FT_Face face;
  FT_Bitmap *bm;
  vt_glyph_slot *slot;
  uint32_t x = 0, y = 0, r, face_id;
  int found = 0, tries;
  if (font < 0 || font >= VT_FONT_COUNT || sg->face < 0 || sg->face >= fs->f[font].nfaces)
    return NULL;
  fc = &fs->f[font].faces[sg->face];
  face_id = (uint32_t)fc->id;
  slot = glyph_slot(fs, face_id, sg->gid, &found);
  if (!slot) { /* the table is full: start over */
    atlas_reset(fs);
    fs->atlas_reset = 1;
    slot = glyph_slot(fs, face_id, sg->gid, &found);
    if (!slot) return NULL;
  }
  if (found) return slot->g.x1 > slot->g.x0 ? &slot->g : NULL;
  face = (FT_Face)fc->ft;
  if (FT_Load_Glyph(face, sg->gid, FT_LOAD_TARGET_LIGHT) != 0 ||
      FT_Render_Glyph(face->glyph, FT_RENDER_MODE_LIGHT) != 0) {
    slot->key_face = face_id + 1;
    slot->gid = sg->gid;
    slot->g = k_empty;
    return NULL;
  }
  bm = &face->glyph->bitmap;
  slot->key_face = face_id + 1;
  slot->gid = sg->gid;
  slot->g = k_empty;
  if (bm->width == 0 || bm->rows == 0 || bm->pixel_mode != FT_PIXEL_MODE_GRAY) return NULL;
  for (tries = 0; tries < 2; tries++) {
    if (atlas_place(fs, bm->width, bm->rows, &x, &y) == 0) break;
    /* Full: start over. Glyphs already placed this frame point at the old
     * atlas, so the frame is drawn again. */
    atlas_reset(fs);
    fs->atlas_reset = 1;
    slot = glyph_slot(fs, face_id, sg->gid, &found);
    if (!slot) return NULL;
    slot->key_face = face_id + 1;
    slot->gid = sg->gid;
    slot->g = k_empty;
  }
  if (tries == 2) return NULL;
  for (r = 0; r < bm->rows; r++) {
    const unsigned char *src = bm->buffer + (ptrdiff_t)r * bm->pitch;
    memcpy(fs->atlas + (size_t)(y + r) * fs->aw + x, src, bm->width);
  }
  fs->atlas_dirty = 1;
  slot->g.x0 = (float)face->glyph->bitmap_left / fs->scale;
  slot->g.y0 = (float)-face->glyph->bitmap_top / fs->scale;
  slot->g.x1 = slot->g.x0 + (float)bm->width / fs->scale;
  slot->g.y1 = slot->g.y0 + (float)bm->rows / fs->scale;
  slot->g.u0 = (float)x / (float)fs->aw;
  slot->g.v0 = (float)y / (float)fs->ah;
  slot->g.u1 = (float)(x + bm->width) / (float)fs->aw;
  slot->g.v1 = (float)(y + bm->rows) / (float)fs->ah;
  return &slot->g;
}

/* ---- shaping ---------------------------------------------------------- */

static uint64_t fnv1a(const char *s, size_t n, uint32_t seed) {
  uint64_t h = 1469598103934665603ull ^ seed;
  size_t i;
  for (i = 0; i < n; i++) {
    h ^= (unsigned char)s[i];
    h *= 1099511628211ull;
  }
  return h;
}

static void shapes_clear(vt_fonts *fs) {
  memset(fs->shapes, 0, sizeof(vt_shape_slot) * VT_SHAPE_SLOTS);
  fs->nshaped = fs->ntext = fs->nshapes = 0;
}

/* Which face draws a code point: the first that has it. */
static int face_for(const vt_font *f, uint32_t cp) {
  int i;
  if (cp < 0x20 || cp == 0x200D || (cp >= 0xFE00 && cp <= 0xFE0F)) return -1; /* joins its run */
  for (i = 0; i < f->nfaces; i++)
    if (FT_Get_Char_Index((FT_Face)f->faces[i].ft, cp) != 0) return i;
  return 0;
}

/* Shapes one run (bytes s..s+n, all from one face) onto the arena. */
static int shape_run(vt_fonts *fs, const vt_font *f, int face, const char *s, size_t n,
                     hb_buffer_t *buf, int32_t *pen) {
  unsigned count = 0, i;
  hb_glyph_info_t *info;
  hb_glyph_position_t *pos;
  hb_buffer_clear_contents(buf);
  hb_buffer_add_utf8(buf, s, (int)n, 0, (int)n);
  hb_buffer_guess_segment_properties(buf);
  hb_shape((hb_font_t *)f->faces[face].hb, buf, NULL, 0);
  info = hb_buffer_get_glyph_infos(buf, &count);
  pos = hb_buffer_get_glyph_positions(buf, &count);
  if (fs->nshaped + count > VT_SHAPE_GLYPHS) return -1;
  for (i = 0; i < count; i++) {
    vt_shaped *g = &fs->shaped[fs->nshaped++];
    g->gid = info[i].codepoint;
    g->face = (int16_t)face;
    g->x = *pen + pos[i].x_offset;
    g->y = -pos[i].y_offset;
    *pen += pos[i].x_advance;
    if (i + 1 == count || info[i + 1].cluster != info[i].cluster) *pen += f->track; /* letter spacing */
  }
  return 0;
}

const vt_shaped *vt_text_shape(vt_fonts *fs, int font, const char *s, size_t n, size_t *count,
                               float *width) {
  const vt_font *f;
  uint64_t h;
  uint32_t i, start;
  vt_shape_slot *slot = NULL;
  hb_buffer_t *buf;
  int32_t pen = 0;
  size_t len = 0;
  *count = 0;
  if (width) *width = 0.0f;
  if (font < 0 || font >= VT_FONT_COUNT || !fs->shapes) return NULL;
  while (len < n && s[len]) len++; /* stop at a NUL */
  if (len == 0 || len > 16384) return NULL;
  f = &fs->f[font];
  h = fnv1a(s, len, (uint32_t)font);
  for (i = (uint32_t)(h % VT_SHAPE_SLOTS);; i = (i + 1) % VT_SHAPE_SLOTS) {
    vt_shape_slot *e = &fs->shapes[i];
    if (!e->used) {
      slot = e;
      break;
    }
    if (e->hash == h && e->font == (uint32_t)font && e->len == len &&
        memcmp(fs->text + e->text, s, len) == 0) {
      *count = e->n;
      if (width) *width = (float)e->width / 64.0f / fs->scale;
      return fs->shaped + e->first;
    }
  }
  /* Not shaped yet. Keep the tables at most three quarters full. */
  if (fs->nshapes + 1 > VT_SHAPE_SLOTS * 3 / 4 || fs->ntext + len > VT_SHAPE_TEXT ||
      fs->nshaped + len * 2 + 8 > VT_SHAPE_GLYPHS) {
    shapes_clear(fs);
    slot = &fs->shapes[h % VT_SHAPE_SLOTS];
  }
  buf = hb_buffer_create();
  start = fs->nshaped;
  {
    /* Split into runs by face (the main face, or the fallback where the
     * main one lacks a character). */
    const char *p = s, *end = s + len, *run = s;
    int cur = -2;
    while (p < end) {
      const char *q = p;
      int fc = face_for(f, vt_utf8_next(&q));
      if (fc < 0) fc = cur < 0 ? 0 : cur;
      if (cur != -2 && fc != cur) {
        if (shape_run(fs, f, cur, run, (size_t)(p - run), buf, &pen) != 0) break;
        run = p;
      }
      cur = fc;
      p = q > end ? end : q;
    }
    if (p >= end && run < end)
      (void)shape_run(fs, f, cur < 0 ? 0 : cur, run, (size_t)(end - run), buf, &pen);
  }
  hb_buffer_destroy(buf);
  memcpy(fs->text + fs->ntext, s, len);
  slot->hash = h;
  slot->font = (uint32_t)font;
  slot->len = (uint32_t)len;
  slot->text = fs->ntext;
  slot->first = start;
  slot->n = fs->nshaped - start;
  slot->width = pen;
  slot->used = 1;
  fs->ntext += (uint32_t)len;
  fs->nshapes++;
  *count = slot->n;
  if (width) *width = (float)pen / 64.0f / fs->scale;
  return fs->shaped + start;
}

float vt_text_width_n(vt_fonts *fs, int font, const char *s, size_t n) {
  size_t count;
  float w = 0.0f;
  (void)vt_text_shape(fs, font, s, n, &count, &w);
  return w;
}

float vt_text_width(vt_fonts *fs, int font, const char *s) {
  return vt_text_width_n(fs, font, s, strlen(s));
}

/* ---- setup ------------------------------------------------------------ */

static hb_blob_t *system_blob(int style, int *index, char *family, size_t fcap) {
  char path[1024];
  hb_blob_t *b;
  *index = 0;
  if (vt_sysfont_find(style, path, sizeof(path), index) != 0) return NULL;
  b = hb_blob_create_from_file_or_fail(path);
  if (b && family) {
    const char *slash = strrchr(path, '/'), *bs = strrchr(path, '\\');
    const char *name = slash && (!bs || slash > bs) ? slash + 1 : bs ? bs + 1 : path;
    (void)snprintf(family, fcap, "%s", name);
  }
  return b;
}

int vt_fonts_build(vt_fonts *fs, float scale) {
  return vt_fonts_build_from(fs, scale, VT_FONTS_SYSTEM);
}

int vt_fonts_build_from(vt_fonts *fs, float scale, int source) {
  /* The main face for each style (sans, semibold, mono), then the
   * built-in Noto fallbacks and the icons. */
  hb_blob_t *sys[3] = {NULL, NULL, NULL}, *builtin[5] = {NULL, NULL, NULL, NULL, NULL}, *inter;
  int sys_index[3] = {0, 0, 0}, i, id = 0, rc = 0;
  vt_fonts_free(fs);
  fs->scale = scale < 1.0f ? 1.0f : scale;
  fs->source = source;
  fs->aw = fs->scale > 1.5f ? 2048u : 1024u;
  fs->ah = fs->aw;
  fs->atlas = (uint8_t *)calloc((size_t)fs->aw * fs->ah, 1);
  fs->glyphs = (vt_glyph_slot *)calloc(VT_GLYPH_SLOTS, sizeof(vt_glyph_slot));
  fs->shapes = (vt_shape_slot *)calloc(VT_SHAPE_SLOTS, sizeof(vt_shape_slot));
  fs->shaped = (vt_shaped *)calloc(VT_SHAPE_GLYPHS, sizeof(vt_shaped));
  fs->text = (char *)malloc(VT_SHAPE_TEXT);
  if (!fs->atlas || !fs->glyphs || !fs->shapes || !fs->shaped || !fs->text) {
    vt_fonts_free(fs);
    return -1;
  }
  {
    FT_Library lib = NULL;
    if (FT_Init_FreeType(&lib) != 0) {
      vt_fonts_free(fs);
      return -1;
    }
    fs->ft = lib;
  }
  atlas_reset(fs);
  builtin[3] = builtin_blob(3);
  builtin[4] = hb_blob_reference(builtin[3]);
  /* Text is set in Inter, built in, at every weight (one variable font);
   * monospace is the system's, or Noto Sans Mono. */
  inter = hb_blob_create((const char *)vt_font_inter, (unsigned)vt_font_inter_size,
                         HB_MEMORY_MODE_READONLY, NULL, NULL);
  for (i = 0; i < 3; i++) {
    builtin[i] = builtin_blob(i);
    (void)snprintf(fs->family[i], sizeof(fs->family[i]), "%s",
                   i == 2 ? "Noto Sans Mono" : "Inter");
    if (i == 2 && source == VT_FONTS_SYSTEM)
      sys[i] = system_blob(i, &sys_index[i], fs->family[i], sizeof(fs->family[i]));
    else if (i < 2)
      sys[i] = hb_blob_reference(inter);
  }
  hb_blob_destroy(inter);
  for (i = 0; i < VT_FONT_COUNT && rc == 0; i++) {
    vt_font *f = &fs->f[i];
    int st = style_of(i);
    float dev = k_sizes[i] * fs->scale;
    hb_font_extents_t ext;
    f->size = k_sizes[i];
    f->track = (int32_t)lroundf(k_tracking[i] * fs->scale * 64.0f);
    f->nfaces = 0;
    if (st < 3 && sys[st] && open_face(fs, &f->faces[0], sys[st], sys_index[st], i, dev, k_sizes[i]) == 0)
      f->nfaces = 1;
    if (open_face(fs, &f->faces[f->nfaces], builtin[st], 0, i, dev, k_sizes[i]) == 0) f->nfaces++;
    if (f->nfaces == 0) {
      rc = -1;
      break;
    }
    {
      int k;
      for (k = 0; k < f->nfaces; k++) f->faces[k].id = id++;
    }
    memset(&ext, 0, sizeof(ext));
    hb_font_get_h_extents((hb_font_t *)f->faces[0].hb, &ext);
    f->ascent = (float)ext.ascender / 64.0f / fs->scale;
    f->descent = (float)-ext.descender / 64.0f / fs->scale;
  }
  for (i = 0; i < 3; i++)
    if (sys[i]) hb_blob_destroy(sys[i]);
  for (i = 0; i < 5; i++) hb_blob_destroy(builtin[i]);
  if (rc != 0) vt_fonts_free(fs);
  return rc;
}

void vt_fonts_free(vt_fonts *fs) {
  int i, k;
  for (i = 0; i < VT_FONT_COUNT; i++)
    for (k = 0; k < VT_FONT_FACES; k++) close_face(&fs->f[i].faces[k]);
  if (fs->ft) (void)FT_Done_FreeType((FT_Library)fs->ft);
  free(fs->atlas);
  free(fs->glyphs);
  free(fs->shapes);
  free(fs->shaped);
  free(fs->text);
  memset(fs, 0, sizeof(*fs));
}
