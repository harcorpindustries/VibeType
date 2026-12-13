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

/* What has been typed so far, words joined by spaces. */
static const char *typed(const vt_app *a) {
  static char buf[1024];
  size_t n = 0;
  int i;
  buf[0] = '\0';
  for (i = 0; i <= a->tt.cur && i < a->tt.n; i++) {
    n += (size_t)snprintf(buf + n, sizeof(buf) - n, "%s%s", a->tt.w[i].typed,
                          i < a->tt.cur ? " " : "");
  }
  return buf;
}

/* A frame with typed text and special keys (UI_KEY_*). */
static void frame_with(vt_app *a, unsigned keys, const char *text) {
  vt_ui_input in;
  memset(&in, 0, sizeof(in));
  in.mx = in.my = -100.0f;
  in.time = g_t;
  in.keys = keys;
  for (; text && *text && in.ntext < 32; text++) in.text[in.ntext++] = (uint32_t)(unsigned char)*text;
  cv_begin(&g_cv, 1120.0f, 740.0f, 1.0f);
  vt_app_frame(a, &g_cv, &in, 1120.0f, 740.0f);
  g_t += 0.05;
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

  VT_CHECK_EQ_INT(vt_fonts_build_from(&g_fonts, 1.0f, VT_FONTS_BUILTIN), 0);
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
  VT_CHECK_EQ_INT(vt_app_speed_custom(a, "the cat sat"), 0);

  /* 't' and 'h' belong to a chord and are held back briefly; 'c', 'a' and
   * space belong to none and must still be typed. */
  type(a, "the ca");
  VT_CHECK_EQ_STR(typed(a), "the ca");
  VT_CHECK(a->tt.started);

  type(a, "x");
  VT_CHECK_EQ_STR(typed(a), "the cax");
  vt_app_key(a, VT_KEY_BACKSPACE, 1, g_t);
  vt_app_key(a, VT_KEY_BACKSPACE, 0, g_t + 0.03);
  g_t += 0.1;
  frame(a);
  VT_CHECK_EQ_STR(typed(a), "the ca");

  type(a, "t sat");
  VT_CHECK_EQ_STR(typed(a), "the cat sat");
  VT_CHECK(a->tt.done); /* finished */
  frame(a); /* the results screen draws */

  /* A chord types its word (with a space) in one go. */
  VT_CHECK_EQ_INT(vt_app_speed_custom(a, "the end"), 0);
  chord(a, "t+h+;");
  VT_CHECK_EQ_STR(typed(a), "the ");
  VT_CHECK_EQ_INT(vt_tt_result_of(&a->tt, g_t).chord_words, 1);
  type(a, " "); /* habit: space after the word; the chord already added it */
  VT_CHECK_EQ_STR(typed(a), "the ");
  type(a, "end");
  VT_CHECK_EQ_STR(typed(a), "the end");
  VT_CHECK(a->tt.done);

  /* Tab starts a new test, of the saved kind (time 30 by default). */
  vt_app_key(a, VT_KEY_TAB, 1, g_t);
  vt_app_key(a, VT_KEY_TAB, 0, g_t + 0.03);
  g_t += 0.1;
  frame(a);
  VT_CHECK(!a->tt.started && a->tt.opt.mode == VT_TT_TIME && a->tt.n > 50);

  /* The chord recorder: the keys you press become the chord's keys, with
   * its typing risk worked out as you go; Escape gives up. */
  a->screen = VT_SCREEN_CHORDS;
  frame(a);
  vt_app_record(a);
  VT_CHECK(a->recording && vt_app_captures_keys(a));
  vt_app_key(a, VT_KEY_T, 1, g_t);
  vt_app_key(a, VT_KEY_H, 1, g_t + 0.01);
  vt_app_key(a, VT_KEY_SEMICOLON, 1, g_t + 0.02);
  VT_CHECK_EQ_STR(a->f_keys, "t+h+;");
  vt_app_key(a, VT_KEY_T, 0, g_t + 0.1);
  VT_CHECK(a->recording); /* still holding some */
  vt_app_key(a, VT_KEY_H, 0, g_t + 0.11);
  vt_app_key(a, VT_KEY_SEMICOLON, 0, g_t + 0.12);
  VT_CHECK(!a->recording);
  VT_CHECK_EQ_STR(a->f_keys, "t+h+;");
  frame(a);
  VT_CHECK(a->f_risk >= 0); /* worked out for the recorded keys */
  vt_app_record(a);
  vt_app_key(a, VT_KEY_ESCAPE, 1, g_t);
  VT_CHECK(!a->recording);
  VT_CHECK_EQ_STR(a->f_keys, "");

  /* The command palette: Cmd/Ctrl+K, type, Enter runs the first match. */
  a->screen = VT_SCREEN_HOME;
  frame(a); /* Home draws */
  frame_with(a, UI_KEY_PALETTE, NULL);
  VT_CHECK(a->palette_open);
  VT_CHECK(!vt_app_captures_keys(a)); /* typing goes to its field */
  frame_with(a, 0, "speed");
  VT_CHECK_EQ_STR(a->palette_q, "speed");
  frame_with(a, UI_KEY_ENTER, NULL);
  VT_CHECK(!a->palette_open);
  VT_CHECK_EQ_INT(a->screen, VT_SCREEN_SPEED);
  frame_with(a, UI_KEY_PALETTE, NULL);
  frame_with(a, 0, "zzzz-nothing");
  frame_with(a, UI_KEY_ESCAPE, NULL);
  VT_CHECK(!a->palette_open);
  /* Down picks the next match ("Speed test" page, then "New speed test");
   * none of these open other programs */
  a->screen = VT_SCREEN_HOME;
  frame_with(a, UI_KEY_PALETTE, NULL);
  frame_with(a, 0, "speed");
  frame_with(a, UI_KEY_DOWN, NULL);
  VT_CHECK_EQ_INT(a->palette_sel, 1);
  frame_with(a, UI_KEY_ENTER, NULL);
  VT_CHECK(!a->palette_open);
  VT_CHECK_EQ_INT(a->screen, VT_SCREEN_SPEED);
  VT_CHECK(!a->tt.started); /* a fresh test */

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
