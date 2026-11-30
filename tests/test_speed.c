/* The speed test with real key presses: plain typing (including keys that
 * belong to no chord, like space), chords, Backspace and the result. */
#include <stdlib.h>
#include <time.h>

#include "app.h"
#include "canvas.h"
#include "font.h"
#include "sys.h"
#include "vibetype/keys.h"
#include "vibetype/platform.h"
#include "vt_test.h"

static vt_fonts g_fonts;
static vt_canvas g_cv;
static double g_t = 1.0;

static void frame(vt_app *a) {
  vt_ui_input in;
  memset(&in, 0, sizeof(in));
  in.mx = in.my = -100.0f;
  in.time = g_t;
  cv_begin(&g_cv, 1120.0f, 740.0f, 1.0f);
  vt_app_frame(a, &g_cv, &in, 1120.0f, 740.0f);
}

/* Types text one key at a time, like a person (80 ms per key). */
static void type(vt_app *a, const char *s) {
  for (; *s; s++) {
    uint8_t key;
    int shift;
    if (vt_ascii_to_key(*s, &key, &shift) != 0) continue;
    vt_app_key(a, key, 1, g_t);
    vt_app_key(a, key, 0, g_t + 0.03);
    g_t += 0.08;
    frame(a); /* timers: held-back chord keys come out */
  }
  g_t += 0.2;
  frame(a);
}

static void chord(vt_app *a, const char *keys) {
  vt_keyset ks;
  int k;
  vt_parse_chord_keys(keys, &ks);
  for (k = 0; k < 256; k++)
    if (vt_keyset_has(&ks, (uint8_t)k)) vt_app_key(a, (uint8_t)k, 1, g_t);
  for (k = 0; k < 256; k++)
    if (vt_keyset_has(&ks, (uint8_t)k)) vt_app_key(a, (uint8_t)k, 0, g_t + 0.12);
  g_t += 0.3;
  frame(a);
}

int main(void) {
  static const char *cfg = "[settings]\nwindow_ms = 50\nmin_overlap_ms = 30\n"
                           "[[chord]]\nkeys = \"t+h+;\"\noutput = \"the\"\n";
  char dir[600], path[1200];
  vt_app *a = (vt_app *)calloc(1, sizeof(vt_app));

  VT_CHECK_EQ_INT(vt_fonts_build(&g_fonts, 1.0f), 0);
  g_cv.fonts = &g_fonts;
#if defined(_WIN32)
  snprintf(dir, sizeof(dir), "%s\\vt-speed-%u", getenv("TEMP") ? getenv("TEMP") : ".", (unsigned)time(NULL));
  snprintf(path, sizeof(path), "%s\\chords.toml", dir);
#else
  snprintf(dir, sizeof(dir), "/tmp/vt-speed-%u", (unsigned)time(NULL));
  snprintf(path, sizeof(path), "%s/chords.toml", dir);
#endif
  vt_mkdirs(dir);
  VT_CHECK_EQ_INT(vt_write_file(path, cfg, strlen(cfg)), 0);
  vt_app_init(a, path, "/nonexistent/vibetype-test.sock");
  a->screen = VT_SCREEN_SPEED;
  frame(a);

  /* Known target text. */
  snprintf(a->speed_target, sizeof(a->speed_target), "the cat sat");
  a->speed_typed[0] = '\0';

  /* 't' and 'h' belong to a chord and are held back briefly; 'c', 'a' and
   * space belong to none and must still be typed. */
  type(a, "the ca");
  VT_CHECK_EQ_STR(a->speed_typed, "the ca");
  VT_CHECK(a->speed_start > 0.0);

  type(a, "x");
  VT_CHECK_EQ_STR(a->speed_typed, "the cax");
  vt_app_key(a, VT_KEY_BACKSPACE, 1, g_t);
  vt_app_key(a, VT_KEY_BACKSPACE, 0, g_t + 0.03);
  g_t += 0.1;
  frame(a);
  VT_CHECK_EQ_STR(a->speed_typed, "the ca");

  type(a, "t sat");
  VT_CHECK_EQ_STR(a->speed_typed, "the cat sat");
  VT_CHECK(a->speed_end > 0.0); /* finished */

  /* A chord types its word (with a space) in one go. */
  snprintf(a->speed_target, sizeof(a->speed_target), "the end");
  a->speed_typed[0] = '\0';
  a->speed_start = a->speed_end = 0.0;
  a->speed_chords = 0;
  chord(a, "t+h+;");
  VT_CHECK_EQ_STR(a->speed_typed, "the ");
  VT_CHECK_EQ_INT(a->speed_chords, 1);
  type(a, " "); /* habit: space after the word; the chord already added it */
  VT_CHECK_EQ_STR(a->speed_typed, "the ");
  type(a, "end");
  VT_CHECK_EQ_STR(a->speed_typed, "the end");
  VT_CHECK(a->speed_end > 0.0);

  /* Practice timing: from the word appearing (when the page is shown, not
   * when the app started) to the last key of the chord going down. */
  g_t += 30.0; /* time spent on other pages */
  a->screen = VT_SCREEN_PRACTICE;
  frame(a);
  {
    vt_keyset ks;
    int k;
    vt_parse_chord_keys("t+h+;", &ks);
    for (k = 0; k < 256; k++)
      if (vt_keyset_has(&ks, (uint8_t)k)) vt_app_key(a, (uint8_t)k, 1, g_t + 0.25);
    /* held for a while before letting go: not part of the time */
    for (k = 0; k < 256; k++)
      if (vt_keyset_has(&ks, (uint8_t)k)) vt_app_key(a, (uint8_t)k, 0, g_t + 0.60);
  }
  VT_CHECK(a->result_ok);
  VT_CHECK_EQ_STR(a->result, "Correct  250 ms");

  vt_app_shutdown(a);
  free(a);
  cv_free(&g_cv);
  vt_fonts_free(&g_fonts);
  remove(path);
  VT_TEST_MAIN_END();
}
