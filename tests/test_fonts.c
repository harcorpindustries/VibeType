/* Text: shaping (kerning, combining marks), the shape and glyph caches,
 * the atlas filling up and starting over, the system's fonts, and Harc's
 * icons (outlined and filled). */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "font.h"
#include "harc_tokens.h"
#include "icons.h"
#include "vt_test.h"

static vt_fonts g_fs;

int main(void) {
  size_t n1 = 0, n2 = 0;
  float w1 = 0.0f, w2 = 0.0f;
  const vt_shaped *a, *b;

  VT_CHECK_EQ_INT(vt_fonts_build_from(&g_fs, 1.0f, VT_FONTS_BUILTIN), 0);
  VT_CHECK(g_fs.f[VT_FONT_BODY].ascent > 8.0f && g_fs.f[VT_FONT_BODY].descent > 1.0f);
  VT_CHECK(g_fs.f[VT_FONT_HUGE].ascent > g_fs.f[VT_FONT_BODY].ascent);
  /* Harc Design's type scale: 17 px body, 13 px footnote, 28 px title 1,
   * with its negative letter spacing on text (none on monospace). */
  VT_CHECK(g_fs.f[VT_FONT_BODY].size == HARC_TYPE_BODY_SIZE && HARC_TYPE_BODY_SIZE == 17.0f);
  VT_CHECK(g_fs.f[VT_FONT_SMALL].size == HARC_TYPE_FOOTNOTE_SIZE);
  VT_CHECK(g_fs.f[VT_FONT_TITLE].size == HARC_TYPE_TITLE1_SIZE);
  VT_CHECK(g_fs.f[VT_FONT_BUTTON].size == HARC_TYPE_HEADLINE_SIZE);
  VT_CHECK(g_fs.f[VT_FONT_BODY].track < 0 && g_fs.f[VT_FONT_MONO].track == 0);
  /* Text is set in Inter, with Noto behind it for missing characters; the
   * one variable font gives each style its weight (semibold sets wider). */
  VT_CHECK(strcmp(g_fs.family[0], "Inter") == 0 && strcmp(g_fs.family[1], "Inter") == 0);
  VT_CHECK_EQ_INT(g_fs.f[VT_FONT_BODY].nfaces, 2);
  VT_CHECK(vt_text_width(&g_fs, VT_FONT_BUTTON, "VibeType chords") >
           vt_text_width(&g_fs, VT_FONT_BODY, "VibeType chords"));

  /* Widths: nothing is 0; text is the sum of its parts, less kerning. */
  VT_CHECK(vt_text_width(&g_fs, VT_FONT_BODY, "") == 0.0f);
  VT_CHECK(vt_text_width(&g_fs, VT_FONT_BODY, "a") > 0.0f);
  VT_CHECK(vt_text_width(&g_fs, VT_FONT_BODY, "AV") <
           vt_text_width(&g_fs, VT_FONT_BODY, "A") + vt_text_width(&g_fs, VT_FONT_BODY, "V"));
  /* Only the first n bytes count, and a NUL ends the text. */
  VT_CHECK(fabsf(vt_text_width_n(&g_fs, VT_FONT_BODY, "abc", 1) -
                 vt_text_width(&g_fs, VT_FONT_BODY, "a")) < 0.01f);
  /* Monospace: every letter the same width. */
  VT_CHECK(fabsf(vt_text_width(&g_fs, VT_FONT_MONO, "i") - vt_text_width(&g_fs, VT_FONT_MONO, "m")) <
           0.01f);

  /* A combining accent sits on its letter (no advance of its own). */
  a = vt_text_shape(&g_fs, VT_FONT_TITLE, "e\xCC\x81", 3, &n1, &w1);
  VT_CHECK(a != NULL && n1 >= 1 && n1 <= 2);
  VT_CHECK(fabsf(w1 - vt_text_width(&g_fs, VT_FONT_TITLE, "e")) < 0.5f);

  /* The shape cache: the same text gives the same glyphs. */
  a = vt_text_shape(&g_fs, VT_FONT_BODY, "Practice", 8, &n1, &w1);
  b = vt_text_shape(&g_fs, VT_FONT_BODY, "Practice", 8, &n2, &w2);
  VT_CHECK(a == b && n1 == 8 && n2 == 8 && w1 == w2);
  /* Different sizes are different entries. */
  b = vt_text_shape(&g_fs, VT_FONT_TITLE, "Practice", 8, &n2, &w2);
  VT_CHECK(a != b && w2 > w1);
  /* Many different texts: the cache starts over without failing. */
  {
    char t[32];
    int i;
    for (i = 0; i < 4000; i++) {
      (void)snprintf(t, sizeof(t), "text %d", i);
      VT_CHECK(vt_text_width(&g_fs, VT_FONT_SMALL, t) > 0.0f);
    }
  }

  /* Glyphs: drawn into the atlas once, which then needs uploading. */
  vt_fonts_atlas_clean(&g_fs);
  a = vt_text_shape(&g_fs, VT_FONT_HUGE, "Ag", 2, &n1, &w1);
  VT_CHECK(n1 == 2);
  {
    const vt_glyph *g = vt_font_glyph(&g_fs, VT_FONT_HUGE, &a[0]);
    VT_CHECK(g != NULL && g->x1 > g->x0 && g->y1 > g->y0 && g->y0 < 0.0f);
    VT_CHECK(g->u1 > g->u0 && g->v1 > g->v0 && g->u1 <= 1.0f && g->v1 <= 1.0f);
    VT_CHECK(vt_fonts_atlas_changed(&g_fs));
    vt_fonts_atlas_clean(&g_fs);
    VT_CHECK(vt_font_glyph(&g_fs, VT_FONT_HUGE, &a[0]) == g); /* cached */
    VT_CHECK(!vt_fonts_atlas_changed(&g_fs));
    /* "g" goes below the baseline. */
    g = vt_font_glyph(&g_fs, VT_FONT_HUGE, &a[1]);
    VT_CHECK(g != NULL && g->y1 > 0.0f);
  }
  /* A space has nothing to draw. */
  a = vt_text_shape(&g_fs, VT_FONT_BODY, " ", 1, &n1, &w1);
  VT_CHECK(n1 == 1 && w1 > 0.0f && vt_font_glyph(&g_fs, VT_FONT_BODY, &a[0]) == NULL);

  /* Icons: one 24 px glyph per code point; filled and outlined differ
   * (FILL axis), and both ink more than nothing. */
  {
    static const char home[] = "\xEE\xA6\xB2"; /* U+E9B2, VT_ICON_HOME */
    const vt_glyph *go, *gf;
    vt_shaped so, sf;
    float area_o, area_f;
    VT_CHECK(VT_ICON_HOME == 0xE9B2u);
    a = vt_text_shape(&g_fs, VT_FONT_ICON, home, 3, &n1, &w1);
    VT_CHECK(a != NULL && n1 == 1 && fabsf(w1 - 24.0f) < 0.5f && a[0].gid != 0);
    so = a[0];
    a = vt_text_shape(&g_fs, VT_FONT_ICON_FILL, home, 3, &n2, &w2);
    VT_CHECK(a != NULL && n2 == 1 && a[0].gid == so.gid);
    sf = a[0];
    go = vt_font_glyph(&g_fs, VT_FONT_ICON, &so);
    VT_CHECK(go != NULL);
    area_o = go ? (go->x1 - go->x0) * (go->y1 - go->y0) : 0.0f;
    gf = vt_font_glyph(&g_fs, VT_FONT_ICON_FILL, &sf);
    VT_CHECK(gf != NULL && gf != go);
    area_f = gf ? (gf->x1 - gf->x0) * (gf->y1 - gf->y0) : 0.0f;
    VT_CHECK(area_o > 100.0f && area_f > 100.0f);
    {
      /* filled inks more of its box than outlined */
      size_t ink_o = 0, ink_f = 0;
      int x, y;
      if (go && gf) {
        for (y = (int)(go->v0 * (float)g_fs.ah); y < (int)(go->v1 * (float)g_fs.ah); y++)
          for (x = (int)(go->u0 * (float)g_fs.aw); x < (int)(go->u1 * (float)g_fs.aw); x++)
            ink_o += g_fs.atlas[(size_t)y * (size_t)g_fs.aw + (size_t)x];
        for (y = (int)(gf->v0 * (float)g_fs.ah); y < (int)(gf->v1 * (float)g_fs.ah); y++)
          for (x = (int)(gf->u0 * (float)g_fs.aw); x < (int)(gf->u1 * (float)g_fs.aw); x++)
            ink_f += g_fs.atlas[(size_t)y * (size_t)g_fs.aw + (size_t)x];
      }
      printf("icon ink: outline %zu, filled %zu\n", ink_o, ink_f);
      VT_CHECK(ink_f > ink_o + ink_o / 4);
    }
  }

  /* The atlas fills up: it starts over and still draws. */
  {
    vt_shaped s;
    uint32_t gid;
    int drawn = 0;
    memset(&s, 0, sizeof(s));
    g_fs.atlas_reset = 0;
    for (gid = 1; gid < 2500 && !g_fs.atlas_reset; gid++) {
      s.gid = gid;
      if (vt_font_glyph(&g_fs, VT_FONT_HUGE, &s)) drawn++;
    }
    VT_CHECK(g_fs.atlas_reset);
    VT_CHECK(drawn > 100);
    s.gid = gid;
    (void)vt_font_glyph(&g_fs, VT_FONT_HUGE, &s);
  }
  /* Bad input is refused, not read past. */
  {
    vt_shaped s;
    memset(&s, 0, sizeof(s));
    s.face = 7;
    VT_CHECK(vt_font_glyph(&g_fs, VT_FONT_BODY, &s) == NULL);
    VT_CHECK(vt_font_glyph(&g_fs, VT_FONT_COUNT, &s) == NULL);
    VT_CHECK(vt_text_shape(&g_fs, -1, "a", 1, &n1, &w1) == NULL && n1 == 0);
    VT_CHECK(vt_text_width(&g_fs, VT_FONT_BODY, "\xFF\xFE") >= 0.0f);
  }
  vt_fonts_free(&g_fs);

  /* The system's fonts: found and opened on macOS and Windows (always
   * there); on Linux when fontconfig is installed. */
  {
    char path[1024];
    int index = -1, which, found = 0;
    for (which = 0; which < 3; which++) {
      if (vt_sysfont_find(which, path, sizeof(path), &index) == 0) {
        FILE *f = fopen(path, "rb");
        VT_CHECK(f != NULL);
        if (f) (void)fclose(f);
        VT_CHECK(index >= 0);
        found++;
        printf("system font %d: %s (%d)\n", which, path, index);
      }
    }
#if defined(__APPLE__) || defined(_WIN32)
    VT_CHECK_EQ_INT(found, 3);
#endif
    VT_CHECK_EQ_INT(vt_fonts_build(&g_fs, 2.0f), 0);
    VT_CHECK(g_fs.f[VT_FONT_BODY].nfaces >= 1);
    if (found) VT_CHECK_EQ_INT(g_fs.f[VT_FONT_BODY].nfaces, 2); /* system + built-in */
    VT_CHECK(vt_text_width(&g_fs, VT_FONT_BODY, "VibeType") > 30.0f);
    /* A character the system font may lack still has a width. */
    VT_CHECK(vt_text_width(&g_fs, VT_FONT_BODY, "\xE2\x86\x92") > 0.0f);
    vt_fonts_free(&g_fs);
  }
  VT_TEST_MAIN_END();
}
