/* Practice mistakes without a GPU or window: a miss says what went wrong
 * (wrong keys, keys pressed apart, slow), the results list the chords to
 * work on, a drill practises them, and what you miss is remembered. */
#include <stdlib.h>
#include <time.h>

#include "app.h"
#include "canvas.h"
#include "font.h"
#include "sys.h"
#include "vibetype/keys.h"
#include "vt_test.h"

static vt_fonts g_fonts;
static vt_canvas g_cv;

static void frame_with(vt_app *a, double t, unsigned keys, const char *text) {
  vt_ui_input in;
  memset(&in, 0, sizeof(in));
  in.mx = in.my = -100.0f;
  in.time = t;
  in.keys = keys;
  for (; text && *text && in.ntext < 32; text++) in.text[in.ntext++] = (uint32_t)(unsigned char)*text;
  cv_begin(&g_cv, 1120.0f, 740.0f, 1.0f);
  vt_app_frame(a, &g_cv, &in, 1120.0f, 740.0f);
}

static void frame(vt_app *a, double t) { frame_with(a, t, 0, NULL); }

static void tap(vt_app *a, uint8_t key, double t) {
  vt_app_key(a, key, 1, t);
  vt_app_key(a, key, 0, t + 0.03);
}

/* Press every key of the entry together, hold 120 ms, release. */
static void chord(vt_app *a, uint32_t entry, double t) {
  const vt_keyset *ks = &a->dict.entries[entry].keys;
  int k;
  for (k = 0; k < 256; k++)
    if (vt_keyset_has(ks, (uint8_t)k)) vt_app_key(a, (uint8_t)k, 1, t);
  for (k = 0; k < 256; k++)
    if (vt_keyset_has(ks, (uint8_t)k)) vt_app_key(a, (uint8_t)k, 0, t + 0.12);
}

static int has(const uint64_t s[4], uint8_t k) { return (int)((s[k >> 6] >> (k & 63u)) & 1u); }

int main(void) {
  static const char *pairs[10] = {"q+w", "e+r", "t+y", "u+i", "o+p",
                                  "a+s", "d+f", "g+h", "j+k", "z+x"};
  char dir[600], path[1200], cfg[4096];
  vt_app *a = (vt_app *)calloc(1, sizeof(vt_app));
  double t = 1.0;
  size_t n = 0;
  int i, tg, other, work[VT_WORK_ON_MAX], nw, k1 = -1, k2 = -1, k;
  vt_lesson_rec before;
  const vt_keyset *ks;

  VT_CHECK_EQ_INT(vt_fonts_build_from(&g_fonts, 1.0f, VT_FONTS_BUILTIN), 0);
  g_cv.fonts = &g_fonts;
#if defined(_WIN32)
  snprintf(dir, sizeof(dir), "%s\\vt-mistakes-%u", getenv("TEMP") ? getenv("TEMP") : ".",
           (unsigned)time(NULL));
  snprintf(path, sizeof(path), "%s\\chords.toml", dir);
#else
  snprintf(dir, sizeof(dir), "/tmp/vt-mistakes-%u", (unsigned)time(NULL));
  snprintf(path, sizeof(path), "%s/chords.toml", dir);
#endif
  vt_mkdirs(dir);
  n += (size_t)snprintf(cfg + n, sizeof(cfg) - n, "[settings]\nwindow_ms = 80\n");
  for (i = 0; i < 10; i++)
    n += (size_t)snprintf(cfg + n, sizeof(cfg) - n, "[[chord]]\nkeys = \"%s\"\noutput = \"w%d\"\n",
                          pairs[i], i);
  VT_CHECK_EQ_INT(vt_write_file(path, cfg, n), 0);
  vt_app_init(a, path, "/nonexistent/vibetype-test.sock");
  VT_CHECK_EQ_INT(a->n_items, 10);
  a->screen = VT_SCREEN_PRACTICE;
  frame(a, t);

  vt_app_lesson_start(a, 0);
  VT_CHECK_EQ_INT(a->pmode, VT_PRACTICE_LESSON);
  VT_CHECK_EQ_INT(a->round_count, 5);
  tg = a->target;
  VT_CHECK(tg >= 0 && tg < 5);
  other = (tg + 1) % 5;

  /* Another chord: which keys were extra and which were missing. */
  chord(a, a->items[other].entry, t);
  t += 0.3;
  frame(a, t);
  VT_CHECK_EQ_INT(a->result_ok, 0);
  VT_CHECK(strstr(a->result, "you added") != NULL);
  VT_CHECK(strstr(a->result, "missed") != NULL);
  for (k = 0; k < 256; k++) {
    if (vt_keyset_has(&a->dict.entries[a->items[other].entry].keys, (uint8_t)k))
      VT_CHECK(has(a->ui.mark_bad, (uint8_t)k));
    if (vt_keyset_has(&a->dict.entries[a->items[tg].entry].keys, (uint8_t)k))
      VT_CHECK(has(a->ui.mark_late, (uint8_t)k));
  }
  VT_CHECK_EQ_INT(a->round_wrong[tg], 1);
  VT_CHECK_EQ_INT(a->items[tg].trouble, 2);
  VT_CHECK_EQ_INT(a->target, tg); /* still on the same chord */

  /* The right keys, 200 ms apart: the late one, by how much, and the window. */
  ks = &a->dict.entries[a->items[tg].entry].keys;
  for (k = 0; k < 256; k++)
    if (vt_keyset_has(ks, (uint8_t)k)) {
      if (k1 < 0) k1 = k;
      else k2 = k;
    }
  VT_CHECK(k1 >= 0 && k2 >= 0);
  vt_app_key(a, (uint8_t)k1, 1, t);
  frame(a, t + 0.1); /* the engine gives up on a chord: the key is typed */
  VT_CHECK(strstr(a->result, "Not a chord") != NULL);
  vt_app_key(a, (uint8_t)k2, 1, t + 0.2);
  VT_CHECK(strstr(a->result, "Too far apart") != NULL);
  VT_CHECK(strstr(a->result, "200 ms") != NULL);
  VT_CHECK(strstr(a->result, "under 80 ms") != NULL);
  VT_CHECK(has(a->ui.mark_late, (uint8_t)k2));
  VT_CHECK(!has(a->ui.mark_late, (uint8_t)k1));
  vt_app_key(a, (uint8_t)k1, 0, t + 0.25);
  vt_app_key(a, (uint8_t)k2, 0, t + 0.25);
  t += 0.5;
  frame(a, t);
  VT_CHECK_EQ_INT(a->round_roll[tg], 1);
  VT_CHECK_EQ_INT(a->items[tg].trouble, 4);

  /* Finish the round. */
  for (i = 0; i < 30 && !a->round_done; i++) {
    chord(a, a->items[a->target].entry, t);
    t += 0.7;
    frame(a, t);
  }
  VT_CHECK(a->round_done);
  VT_CHECK(a->items[tg].trouble > 0); /* fewer now: two clean answers since */
  VT_CHECK(a->items[tg].trouble < 4);
  nw = vt_app_work_on(a, work);
  VT_CHECK_EQ_INT(nw, 1);
  VT_CHECK_EQ_INT(work[0], tg);
  frame(a, t); /* the results card, with the chord to work on */
  before = a->lessons[0];

  /* D drills it: its chord three times. */
  tap(a, VT_KEY_D, t);
  VT_CHECK_EQ_INT(a->pmode, VT_PRACTICE_DRILL);
  VT_CHECK_EQ_INT(a->round_count, 1);
  VT_CHECK_EQ_INT(a->round_n, VT_ROUND_REPS);
  for (i = 0; i < a->round_n; i++) VT_CHECK_EQ_INT(a->round[i], tg);
  frame(a, t);
  for (i = 0; i < 10 && !a->round_done; i++) {
    chord(a, a->items[a->target].entry, t);
    t += 0.7;
    frame(a, t);
  }
  VT_CHECK(a->round_done);
  VT_CHECK_EQ_INT(a->round_stars, 3);
  VT_CHECK_EQ_INT(vt_app_work_on(a, work), 0);
  VT_CHECK_EQ_INT(a->items[tg].trouble, 0); /* clean answers wear it down */
  /* a drill leaves the lesson's record alone */
  VT_CHECK_EQ_INT(a->lessons[0].stars, before.stars);
  VT_CHECK_EQ_INT(a->lessons[0].best_acc, before.best_acc);
  frame(a, t);
  /* Tab drills again; Escape goes back to review */
  tap(a, VT_KEY_TAB, t);
  VT_CHECK_EQ_INT(a->pmode, VT_PRACTICE_DRILL);
  VT_CHECK(!a->round_done);
  vt_app_review(a);
  VT_CHECK_EQ_INT(a->pmode, VT_PRACTICE_REVIEW);

  /* Right but slow, against your own average. */
  a->total_correct = 10;
  a->total_ms = 3000.0;
  frame(a, t);
  t += 2.0;
  chord(a, a->items[a->target].entry, t);
  VT_CHECK_EQ_INT(a->result_ok, 2);
  VT_CHECK(strstr(a->result, "slow for you") != NULL);
  VT_CHECK(a->items[a->target].trouble >= 1);
  t += 0.7;
  frame(a, t);

  /* Drill mistakes: the worst first. */
  for (i = 0; i < a->n_items; i++) a->items[i].trouble = 0;
  a->items[1].trouble = 5;
  a->items[3].trouble = 2;
  a->items[4].trouble = 7;
  VT_CHECK_EQ_INT(vt_app_drill_mistakes(a), 3);
  VT_CHECK_EQ_INT(a->round_items[0], 4);
  VT_CHECK_EQ_INT(a->round_items[1], 1);
  VT_CHECK_EQ_INT(a->round_items[2], 3);
  frame(a, t);

  /* ... and from the palette. */
  vt_app_review(a);
  frame_with(a, t, UI_KEY_PALETTE, NULL);
  VT_CHECK(a->palette_open);
  frame_with(a, t, 0, "drill mistakes");
  frame_with(a, t, UI_KEY_ENTER, NULL);
  VT_CHECK(!a->palette_open);
  VT_CHECK_EQ_INT(a->pmode, VT_PRACTICE_DRILL);
  VT_CHECK_EQ_INT(a->round_count, 3);

  /* What you miss survives a restart; a drill does not. */
  vt_app_shutdown(a);
  memset(a, 0, sizeof(*a));
  vt_app_init(a, path, "/nonexistent/vibetype-test.sock");
  VT_CHECK_EQ_INT(a->items[4].trouble, 7);
  VT_CHECK_EQ_INT(a->items[1].trouble, 5);
  VT_CHECK_EQ_INT(a->items[0].trouble, 0);
  VT_CHECK_EQ_INT(a->pmode, VT_PRACTICE_REVIEW);
  frame(a, t);

  /* Nothing missed: nothing to drill. */
  for (i = 0; i < a->n_items; i++) a->items[i].trouble = 0;
  VT_CHECK_EQ_INT(vt_app_drill_mistakes(a), 0);
  VT_CHECK_EQ_INT(a->pmode, VT_PRACTICE_REVIEW);

  vt_app_shutdown(a);
  free(a);
  cv_free(&g_cv);
  vt_fonts_free(&g_fonts);
  remove(path);
  VT_TEST_MAIN_END();
}
