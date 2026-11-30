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
  int i, wrong_target;

  VT_CHECK_EQ_INT(vt_fonts_build(&g_fonts, 1.0f), 0);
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
  vt_app_shutdown(a);

  free(a);
  cv_free(&g_cv);
  vt_fonts_free(&g_fonts);
  remove(path);
  remove(progress);
  VT_TEST_MAIN_END();
}
