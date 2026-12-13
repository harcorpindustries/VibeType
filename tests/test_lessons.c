/* Practice lessons without a GPU or window: real key presses go through
 * the practice engine; chords unlock five at a time and progress persists. */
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

static void frame(vt_app *a, double t) {
  vt_ui_input in;
  memset(&in, 0, sizeof(in));
  in.mx = in.my = -100.0f;
  in.time = t;
  cv_begin(&g_cv, 1120.0f, 740.0f, 1.0f);
  vt_app_frame(a, &g_cv, &in, 1120.0f, 740.0f);
}

/* A frame with special keys (UI_KEY_*) and typed text. */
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

int main(void) {
  static const char *pairs[12] = {"q+w", "e+r", "t+y", "u+i", "o+p", "a+s",
                                  "d+f", "g+h", "j+k", "z+x", "c+v", "b+n"};
  char dir[600], path[1200], cfg[4096], progress[1300];
  vt_app *a = (vt_app *)calloc(1, sizeof(vt_app));
  double t = 1.0;
  size_t n = 0;
  int i, j, wrong_target, seen[12];

  VT_CHECK_EQ_INT(vt_fonts_build_from(&g_fonts, 1.0f, VT_FONTS_BUILTIN), 0);
  g_cv.fonts = &g_fonts;
#if defined(_WIN32)
  snprintf(dir, sizeof(dir), "%s\\vt-lessons-%u", getenv("TEMP") ? getenv("TEMP") : ".", (unsigned)time(NULL));
  snprintf(path, sizeof(path), "%s\\chords.toml", dir);
  snprintf(progress, sizeof(progress), "%s\\practice.tsv", dir);
#else
  snprintf(dir, sizeof(dir), "/tmp/vt-lessons-%u", (unsigned)time(NULL));
  snprintf(path, sizeof(path), "%s/chords.toml", dir);
  snprintf(progress, sizeof(progress), "%s/practice.tsv", dir);
#endif
  vt_mkdirs(dir);
  remove(progress);
  n += (size_t)snprintf(cfg + n, sizeof(cfg) - n, "[settings]\nwindow_ms = 80\n");
  for (i = 0; i < 12; i++)
    n += (size_t)snprintf(cfg + n, sizeof(cfg) - n, "[[chord]]\nkeys = \"%s\"\noutput = \"w%d\"\n",
                          pairs[i], i);
  VT_CHECK_EQ_INT(vt_write_file(path, cfg, n), 0);

  vt_app_init(a, path, "/nonexistent/vibetype-test.sock");
  VT_CHECK_EQ_INT(a->n_items, 12);
  a->screen = VT_SCREEN_PRACTICE;
  frame(a, t);
  VT_CHECK_EQ_INT(vt_app_lesson_unlocked(a), 5);
  VT_CHECK(a->target >= 0 && a->target < 5);

  /* The first five targets introduce each new chord once. */
  for (i = 0; i < 5; i++) {
    VT_CHECK_EQ_INT(a->items[a->target].attempts, 0);
    chord(a, a->items[a->target].entry, t);
    t += 0.2;
    VT_CHECK(a->result_ok);
    t += 0.5;
    frame(a, t);
  }
  VT_CHECK_EQ_INT(vt_app_lesson_unlocked(a), 5); /* familiar needs two in a row */

  /* A wrong chord sends the target back to the start. */
  wrong_target = a->target;
  chord(a, a->items[(wrong_target + 1) % 5].entry, t);
  t += 0.7;
  frame(a, t);
  VT_CHECK(!a->result_ok);
  VT_CHECK_EQ_INT(a->items[wrong_target].box, 0);
  VT_CHECK_EQ_INT(a->target, wrong_target); /* still on the same chord */

  /* Keep answering correctly until the next lesson unlocks. */
  for (i = 0; i < 20 && vt_app_lesson_unlocked(a) == 5; i++) {
    VT_CHECK(a->target >= 0 && a->target < 5);
    chord(a, a->items[a->target].entry, t);
    t += 0.7;
    frame(a, t);
  }
  VT_CHECK_EQ_INT(vt_app_lesson_unlocked(a), 10);
  VT_CHECK(strstr(a->unlocked_msg, "New chords") != NULL);
  frame(a, t + 0.7);
  VT_CHECK(a->target >= 5 && a->target < 10); /* a new chord is introduced next */

  /* Progress survives a restart. */
  vt_app_shutdown(a);
  memset(a, 0, sizeof(*a));
  vt_app_init(a, path, "/nonexistent/vibetype-test.sock");
  VT_CHECK_EQ_INT(vt_app_lesson_unlocked(a), 10);
  VT_CHECK_EQ_INT(vt_app_lesson_count(a), 3); /* 5 + 5 + 2 */
  VT_CHECK_EQ_INT(vt_app_next_lesson(a), 0);  /* none passed yet */
  a->screen = VT_SCREEN_PRACTICE;
  frame(a, t);

  /* Lesson 2: each of its five chords three times, never twice in a row. */
  vt_app_lesson_start(a, 1);
  VT_CHECK_EQ_INT(a->pmode, VT_PRACTICE_LESSON);
  VT_CHECK_EQ_INT(a->round_n, 15);
  memset(seen, 0, sizeof(seen));
  for (i = 0; i < a->round_n; i++) {
    VT_CHECK(a->round[i] >= 5 && a->round[i] < 10);
    seen[a->round[i]]++;
    if (i > 0) VT_CHECK(a->round[i] != a->round[i - 1]);
  }
  for (j = 5; j < 10; j++) VT_CHECK_EQ_INT(seen[j], 3);

  /* All right, quickly: three stars, passed, and lesson 3 opens. */
  for (i = 0; i < 15; i++) {
    VT_CHECK(!a->round_done);
    VT_CHECK_EQ_INT(a->target, a->round[i]);
    chord(a, a->items[a->target].entry, t);
    t += 0.7;
    frame(a, t);
  }
  VT_CHECK(a->round_done);
  VT_CHECK_EQ_INT(a->round_att, 15);
  VT_CHECK_EQ_INT(a->round_stars, 3);
  VT_CHECK(a->lessons[1].done);
  VT_CHECK_EQ_INT(a->lessons[1].best_acc, 100);
  VT_CHECK_EQ_INT(vt_app_lesson_unlocked(a), 12);
  frame(a, t); /* the results card draws */

  /* Tab repeats the lesson. Three misses this time: one star, and the best
   * result stays. */
  tap(a, VT_KEY_TAB, t);
  VT_CHECK(!a->round_done && a->round_pos == 0 && a->lesson == 1);
  for (i = 0; i < 3; i++) {
    chord(a, a->items[a->target == 5 ? 6 : 5].entry, t);
    t += 0.3;
  }
  VT_CHECK_EQ_INT(a->round_pos, 0); /* a miss stays on the same prompt */
  for (i = 0; i < 15; i++) {
    chord(a, a->items[a->target].entry, t);
    t += 0.7;
    frame(a, t);
  }
  VT_CHECK(a->round_done);
  VT_CHECK_EQ_INT(a->round_att, 18);
  VT_CHECK_EQ_INT(a->round_stars, 1);
  VT_CHECK(!a->round_new_best);
  VT_CHECK_EQ_INT(a->lessons[1].stars, 3);
  VT_CHECK(a->lessons[1].done);

  /* Enter goes on to lesson 3 (two chords: six prompts). */
  tap(a, VT_KEY_ENTER, t);
  VT_CHECK_EQ_INT(a->lesson, 2);
  VT_CHECK_EQ_INT(a->round_n, 6);
  for (i = 0; i < 6; i++) {
    chord(a, a->items[a->target].entry, t);
    t += 0.7;
    frame(a, t);
  }
  VT_CHECK(a->round_done);
  /* Escape on the results goes back to reviewing everything. */
  tap(a, VT_KEY_ESCAPE, t);
  VT_CHECK_EQ_INT(a->pmode, VT_PRACTICE_REVIEW);
  VT_CHECK(a->target >= 0);
  VT_CHECK_EQ_INT(vt_app_next_lesson(a), 0); /* lesson 1 was never passed */

  /* Results and the lesson you were on survive a restart. */
  vt_app_lesson_start(a, 1);
  vt_app_shutdown(a);
  memset(a, 0, sizeof(*a));
  vt_app_init(a, path, "/nonexistent/vibetype-test.sock");
  VT_CHECK_EQ_INT(a->lessons[1].stars, 3);
  VT_CHECK(a->lessons[1].done && a->lessons[2].done && !a->lessons[0].done);
  VT_CHECK_EQ_INT(a->pmode, VT_PRACTICE_LESSON);
  VT_CHECK_EQ_INT(a->lesson, 1);
  VT_CHECK_EQ_INT(a->round_n, 15);

  /* All lessons: the panel takes the keyboard while open; Escape closes. */
  a->screen = VT_SCREEN_PRACTICE;
  frame_with(a, t, 0, NULL);
  a->lesson_picker = 1;
  frame_with(a, t, 0, NULL); /* the panel draws */
  VT_CHECK(!vt_app_captures_keys(a));
  frame_with(a, t, UI_KEY_ESCAPE, NULL);
  VT_CHECK(!a->lesson_picker);
  VT_CHECK(vt_app_captures_keys(a));

  /* The command palette opens a lesson by its number. */
  a->screen = VT_SCREEN_HOME;
  frame_with(a, t, 0, NULL);
  frame_with(a, t, UI_KEY_PALETTE, NULL);
  frame_with(a, t, 0, "lesson 3");
  frame_with(a, t, UI_KEY_ENTER, NULL);
  VT_CHECK(!a->palette_open);
  VT_CHECK_EQ_INT(a->screen, VT_SCREEN_PRACTICE);
  VT_CHECK_EQ_INT(a->pmode, VT_PRACTICE_LESSON);
  VT_CHECK_EQ_INT(a->lesson, 2);
  vt_app_shutdown(a);

  /* Going ahead: with no progress, lesson 3 can be started straight away and
   * brings its chords into review. */
  remove(progress);
  memset(a, 0, sizeof(*a));
  vt_app_init(a, path, "/nonexistent/vibetype-test.sock");
  VT_CHECK_EQ_INT(vt_app_lesson_unlocked(a), 5);
  vt_app_lesson_start(a, 2);
  VT_CHECK_EQ_INT(vt_app_lesson_unlocked(a), 12);
  VT_CHECK(a->target >= 10 && a->target < 12);
  vt_app_shutdown(a);

  free(a);
  cv_free(&g_cv);
  vt_fonts_free(&g_fonts);
  remove(path);
  remove(progress);
  VT_TEST_MAIN_END();
}
