/* Layout-aware typing on Linux: the key (and Shift / AltGr) that types each
 * character on real XKB layouts. Skipped when libxkbcommon is missing. */
#define _POSIX_C_SOURCE 200112L
#include <stdlib.h>
#include <string.h>

#include "vibetype/keys.h"
#include "vt_test.h"
#include "xkb_map.h"

static vt_xkb_map *load(const char *layout, const char *variant) {
  vt_xkb_map *m = NULL;
  char err[200];
  if (vt_xkb_map_load(&m, layout, variant, err, sizeof(err)) != 0) {
    fprintf(stderr, "%s: %s\n", layout, err);
    return NULL;
  }
  return m;
}

static void expect1(const vt_xkb_map *m, uint32_t cp, uint8_t key, uint8_t mods) {
  vt_stroke s[2];
  int n = vt_xkb_map_lookup(m, cp, s);
  VT_CHECK_EQ_INT(n, 1);
  if (n == 1) {
    if (s[0].key != key || s[0].mods != mods)
      fprintf(stderr, "U+%04X: got key 0x%02x mods %d\n", (unsigned)cp, s[0].key, s[0].mods);
    VT_CHECK_EQ_INT(s[0].key, key);
    VT_CHECK_EQ_INT(s[0].mods, mods);
  }
}

static void split(const char *spec, const char *layout, const char *variant) {
  char l[64], v[64];
  vt_xkb_split(spec, l, sizeof(l), v, sizeof(v));
  VT_CHECK_EQ_STR(l, layout);
  VT_CHECK_EQ_STR(v, variant);
}

int main(void) {
  vt_xkb_map *us, *de, *fr;
  char layout[64], variant[64], source[64];
  vt_stroke s[2];

  split("de", "de", "");
  split("fr(bepo)", "fr", "bepo");
  split("de+nodeadkeys", "de", "nodeadkeys");
  split("us,de", "us", "");
  split(" gb ", "gb", "");

  VT_CHECK_EQ_INT(vt_linux_detect_layout("fr(azerty)", layout, sizeof(layout), variant,
                                         sizeof(variant), source, sizeof(source)),
                  0);
  VT_CHECK_EQ_STR(layout, "fr");
  VT_CHECK_EQ_STR(variant, "azerty");
  VT_CHECK_EQ_STR(source, "setting");
  setenv("XKB_DEFAULT_LAYOUT", "de", 1);
  VT_CHECK_EQ_INT(vt_linux_detect_layout("auto", layout, sizeof(layout), variant,
                                         sizeof(variant), source, sizeof(source)),
                  0);
  VT_CHECK_EQ_STR(layout, "de");
  VT_CHECK_EQ_STR(source, "XKB_DEFAULT_LAYOUT");
  unsetenv("XKB_DEFAULT_LAYOUT");

  us = load("us", NULL);
  if (!us) {
    printf("libxkbcommon or its layout data is missing: skipped\n");
    return getenv("VT_XKB_REQUIRED") ? 1 : 77;
  }
  de = load("de", NULL);
  fr = load("fr", NULL);
  VT_CHECK(de != NULL);
  VT_CHECK(fr != NULL);

  /* US: the same as the built-in table. */
  expect1(us, 'a', VT_KEY_A, 0);
  expect1(us, 'A', VT_KEY_A, VT_STROKE_SHIFT);
  expect1(us, '!', VT_KEY_1, VT_STROKE_SHIFT);
  expect1(us, ' ', VT_KEY_SPACE, 0);
  expect1(us, '{', VT_KEY_LBRACKET, VT_STROKE_SHIFT);
  VT_CHECK_EQ_INT(vt_xkb_map_lookup(us, 0x00E9 /* é */, s), 0);

  if (de) {
    VT_CHECK_EQ_INT(vt_xkb_map_altgr(de), VT_KEY_RALT);
    expect1(de, 'z', VT_KEY_Y, 0); /* QWERTZ */
    expect1(de, 'y', VT_KEY_Z, 0);
    expect1(de, '@', VT_KEY_Q, VT_STROKE_ALTGR);
    expect1(de, 0x20AC /* € */, VT_KEY_E, VT_STROKE_ALTGR);
    expect1(de, 0x00E4 /* ä */, VT_KEY_QUOTE, 0);
    expect1(de, 0x00DF /* ß */, VT_KEY_MINUS, 0);
    expect1(de, '{', VT_KEY_7, VT_STROKE_ALTGR);
    expect1(de, '"', VT_KEY_2, VT_STROKE_SHIFT);
    /* é: dead acute, then e */
    VT_CHECK_EQ_INT(vt_xkb_map_lookup(de, 0x00E9, s), 2);
    VT_CHECK_EQ_INT(s[0].key, VT_KEY_EQUAL);
    VT_CHECK_EQ_INT(s[1].key, VT_KEY_E);
    VT_CHECK_EQ_INT(s[1].mods, 0);
    /* É: dead acute, then Shift+e */
    VT_CHECK_EQ_INT(vt_xkb_map_lookup(de, 0x00C9, s), 2);
    VT_CHECK_EQ_INT(s[1].mods, VT_STROKE_SHIFT);
    /* ^ is a dead key on German keyboards: dead key, then space */
    VT_CHECK_EQ_INT(vt_xkb_map_lookup(de, '^', s), 2);
    VT_CHECK_EQ_INT(s[0].key, VT_KEY_GRAVE);
    VT_CHECK_EQ_INT(s[1].key, VT_KEY_SPACE);
  }
  if (fr) {
    expect1(fr, 'a', VT_KEY_Q, 0); /* AZERTY */
    expect1(fr, 'q', VT_KEY_A, 0);
    expect1(fr, 'm', VT_KEY_SEMICOLON, 0);
    expect1(fr, '1', VT_KEY_1, VT_STROKE_SHIFT);
    expect1(fr, 0x00E9 /* é */, VT_KEY_2, 0);
    /* ê: dead circumflex, then e */
    VT_CHECK_EQ_INT(vt_xkb_map_lookup(fr, 0x00EA, s), 2);
    VT_CHECK_EQ_INT(s[0].key, VT_KEY_LBRACKET);
    VT_CHECK_EQ_INT(s[1].key, VT_KEY_E);
  }
  /* A name that is not a layout fails cleanly. */
  {
    vt_xkb_map *bad = NULL;
    char err[200];
    VT_CHECK_EQ_INT(vt_xkb_map_load(&bad, "no-such-layout", NULL, err, sizeof(err)), -1);
    VT_CHECK(bad == NULL);
  }
  vt_xkb_map_free(us);
  vt_xkb_map_free(de);
  vt_xkb_map_free(fr);
  VT_TEST_MAIN_END();
}
