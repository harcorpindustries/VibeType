/* Renders the screenshots used in the user documentation (docs/): the real UI through wgpu,
 * offscreen at 2x, with a realistic demo setup.
 *   ui_docs_shots OUTPUT_DIR */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "app.h"
#include "canvas.h"
#include "conflict_gpu.h"
#include "font.h"
#include "gpu.h"
#include "sys.h"
#include "vibetype/keys.h"
#include "vibetype/keys.h"
#include "vibetype/platform.h"
#include "vt_png.h"

/* The default window on a 2x display, at its desktop zoom (vt_ui_zoom):
 * LW x LH layout pixels, drawn at SCALE device pixels each. */
#define ZOOM vt_ui_zoom((float)VT_UI_DEFAULT_WIDTH, (float)VT_UI_DEFAULT_HEIGHT)
#define LW ((float)VT_UI_DEFAULT_WIDTH / ZOOM)
#define LH ((float)VT_UI_DEFAULT_HEIGHT / ZOOM)
#define SCALE (2.0f * ZOOM)

static vt_gpu g_gpu;
static vt_fonts g_fonts;
static vt_canvas g_cv;
static uint8_t *g_img;

static int gpu_conflicts(void *ctx, const vt_corpus *c, const uint64_t *m, uint32_t n,
                         vt_conflict *out) {
  return vt_conflict_gpu((vt_gpu *)ctx, c, m, n, out);
}

static void shot(vt_app *a, const char *dir, const char *name, float mx, float my) {
  vt_ui_input in;
  char path[1200];
  uint32_t w = (uint32_t)(LW * SCALE + 0.5f), h = (uint32_t)(LH * SCALE + 0.5f);
  memset(&in, 0, sizeof(in));
  in.mx = mx;
  in.my = my;
  in.time = a->now > 0.0 ? a->now : 100.0;
  vt_app_settle(a);
  cv_begin(&g_cv, LW, LH, SCALE);
  vt_app_frame(a, &g_cv, &in, LW, LH);
  vt_gpu_frame f;
  memset(&f, 0, sizeof(f));
  f.scale = SCALE;
  f.backdrop_cmds = g_cv.backdrop_cmds;
  f.overlay_cmds = g_cv.overlay_cmds;
  f.clear = a->ui.th.bg;
  if (vt_gpu_render_offscreen(&g_gpu, w, h, g_cv.v, g_cv.nv, g_cv.cmds, g_cv.ncmd, &f, g_img) != 0) {
    (void)fprintf(stderr, "render failed: %s\n", name);
    exit(1);
  }
  (void)snprintf(path, sizeof(path), "%s/%s.png", dir, name);
  write_png(path, g_img, w, h);
  printf("wrote %s\n", path);
}

static void fake_service(vt_app *a) {
  a->service_up = 1;
  (void)snprintf(a->state, sizeof(a->state), "running");
  (void)snprintf(a->backend, sizeof(a->backend), "%s", vt_platform_name());
  (void)snprintf(a->simd, sizeof(a->simd), "avx2");
  a->fired = 1432;
  a->input_error[0] = '\0';
  a->setup_verified = 1;
  a->next_poll = 1e12; /* no real service in CI: keep the demo status */
}

static void write_config(const char *path, const char *text) {
  if (vt_write_file(path, text, strlen(text)) != 0) {
    (void)fprintf(stderr, "cannot write %s\n", path);
    exit(1);
  }
}

int main(int argc, char **argv) {
  static const char *demo =
      "[settings]\n"
      "window_ms = 50\nmin_overlap_ms = 30\nauto_space = true\nauto_capitalize = true\n"
      "packs = [\"english-core\", \"python\"]\n\n"
      "[[chord]]\nkeys = \"t+h+e\"\noutput = \"the\"\n\n"
      "[[chord]]\nkeys = \"m+y+;\"\noutput = \"My name is Alex, nice to meet you!\"\n\n"
      "[[chord]]\nkeys = \"f+n+;\"\napp = \"code\"\noutput = '''\nfunction $1() {\n  $0\n}'''\n\n"
      "[[chord]]\nkeys = \"b+r+;\"\naction = \"launch\"\ntarget = \"firefox\"\n\n"
      "[[chord]]\nkeys = \"m+,\"\naction = \"media\"\ntarget = \"playpause\"\n\n"
      "[[chord]]\nkeys = \"d+t+;\"\noutput = \"${date}\"\n\n"
      "[[sequence]]\nkeys = \"; g c\"\naction = \"shell\"\ncommand = \"git commit\"\n";
  const char *out = argc > 1 ? argv[1] : "shots";
  char dir[600], path[1200], err[512];
  static vt_app app; /* zeroed, and lives as long as the program */
  vt_app *a = &app;
  int i;

  if (vt_gpu_init(&g_gpu, NULL, 0, err, sizeof(err)) != 0) {
    (void)fprintf(stderr, "no GPU: %s\n", err);
    return 1;
  }
  g_img = (uint8_t *)malloc((size_t)(LW * SCALE + 0.5f) * (size_t)(LH * SCALE + 0.5f) * 4u);
  if (!g_img || vt_fonts_build_from(&g_fonts, SCALE, VT_FONTS_BUILTIN) != 0) return 1;
  vt_gpu_use_fonts(&g_gpu, &g_fonts);
  g_cv.fonts = &g_fonts;
  crc_init();
  vt_mkdirs(out);

  (void)snprintf(dir, sizeof(dir), "%s/demo-config", out);
  vt_mkdirs(dir);
  (void)snprintf(path, sizeof(path), "%s/chords.toml", dir);

  /* 0. a brand-new install: nothing to practice yet */
  write_config(path, "[settings]\nwindow_ms = 50\n");
  vt_app_init(a, path, "/nonexistent/vibetype.sock");
  fake_service(a);
  a->screen = VT_SCREEN_PRACTICE;
  a->now = 100.0;
  shot(a, out, "practice-start", 228.0f, VT_UI_PAGE_TOP + 179.0f);
  vt_app_shutdown(a);

  /* demo setup */
  memset(a, 0, sizeof(*a));
  write_config(path, demo);
  vt_app_init(a, path, "/nonexistent/vibetype.sock");
  vt_app_set_conflict_engine(a, gpu_conflicts, &g_gpu, "GPU");
  fake_service(a);
  a->see_through = 1; /* as on a desktop that blurs behind windows: shows the slider */
  a->now = 100.0;
  /* Show the path a real install uses (the file is not reloaded while the
   * demo status is pinned). */
  (void)snprintf(a->config_path, sizeof(a->config_path), "~/.config/vibetype/chords.toml");

  /* 1. chords list */
  a->screen = VT_SCREEN_CHORDS;
  shot(a, out, "chords", -100.0f, -100.0f);

  /* 2. adding a chord */
  (void)snprintf(a->f_keys, sizeof(a->f_keys), "c+l+;");
  (void)snprintf(a->f_output, sizeof(a->f_output), "Can I call you back later?");
  shot(a, out, "add-chord", LW - 28.0f - 112.0f, VT_UI_PAGE_TOP + 161.0f);
  a->f_keys[0] = a->f_output[0] = '\0';

  /* 2b. importing chords from a file */
  a->import_open = 1;
  (void)snprintf(a->f_import, sizeof(a->f_import), "~/Downloads/team-chords.csv");
  shot(a, out, "import", -100.0f, -100.0f);
  a->import_open = 0;
  a->f_import[0] = '\0';
  /* chords in an import that run things, waiting for a yes */
  {
    static const char cmds[] = "j+k\tshell\t~/bin/deploy.sh --prod\n"
                               "t+m\tlaunch\tTerminal\n"
                               "d+o+c\topen\thttps://docs.example.com\n";
    a->import_cmds = (char *)malloc(sizeof(cmds));
    if (a->import_cmds) {
      memcpy(a->import_cmds, cmds, sizeof(cmds));
      a->n_import_cmds = 3;
      (void)snprintf(a->import_cmds_path, sizeof(a->import_cmds_path), "team-chords.csv");
      a->import_open = 1;
      shot(a, out, "import-commands", -100.0f, -100.0f);
      a->import_open = 0;
      free(a->import_cmds);
      a->import_cmds = NULL;
      a->n_import_cmds = 0;
    }
  }
  a->ui.focus = 0;

  /* 2c. Undo, after an import or a delete */
  a->undo_before = (char *)calloc(1, 1);
  a->undo_after = (char *)calloc(1, 1);
  (void)snprintf(a->undo_msg, sizeof(a->undo_msg), "Removed c+l+;");
  a->undo_until = a->now + 5.0;
  shot(a, out, "undo", -100.0f, -100.0f);
  free(a->undo_before);
  free(a->undo_after);
  a->undo_before = a->undo_after = NULL;
  a->undo_until = 0.0;

  /* 3. practice in progress */
  a->screen = VT_SCREEN_PRACTICE;
  a->unlocked = 10;
  for (i = 0; i < a->n_items && i < 10; i++) {
    a->items[i].box = i < 6 ? 2 + i % 3 : 0;
    a->items[i].attempts = i < 9 ? 4 : 0;
    a->items[i].correct = i < 9 ? 3 : 0;
  }
  a->target = 9;
  a->target_shown = a->now;
  a->total_attempts = 37;
  a->total_correct = 33;
  a->total_ms = 33.0 * 486.0;
  a->streak = 6;
  a->best_streak = 11;
  (void)snprintf(a->result, sizeof(a->result), "Correct  412 ms");
  a->result_ok = 1;
  a->result_time = a->now - 0.5;
  {
    const vt_keyset *ks = &a->dict.entries[a->items[9].entry].keys;
    int k;
    for (k = 0; k < 256; k++)
      if (vt_keyset_has(ks, (uint8_t)k)) {
        vt_keyset_add((vt_keyset *)(void *)a->held, (uint8_t)k);
        break; /* one key already down */
      }
  }
  shot(a, out, "practice", -100.0f, -100.0f);

  /* 3a. a miss explained: the keys came too far apart */
  memset(a->held, 0, sizeof(a->held));
  {
    const vt_keyset *ks = &a->dict.entries[a->items[9].entry].keys;
    char names[2][16];
    int k, nk = 0, last = -1;
    for (k = 0; k < 256 && nk < 2; k++)
      if (vt_keyset_has(ks, (uint8_t)k)) {
        const char *nm = vt_key_name((uint8_t)k);
        (void)snprintf(names[nk], sizeof(names[nk]), "%s", nm ? nm : "?");
        if (names[nk][0] >= 'a' && names[nk][0] <= 'z' && !names[nk][1])
          names[nk][0] = (char)(names[nk][0] - 32);
        nk++;
        last = k;
      }
    memset(a->ui.mark_late, 0, sizeof(a->ui.mark_late));
    memset(a->ui.mark_bad, 0, sizeof(a->ui.mark_bad));
    if (last >= 0) a->ui.mark_late[last >> 6] |= 1ull << (last & 63);
    a->ui.mark_t = a->now - 0.05;
    (void)snprintf(a->result, sizeof(a->result), "Too far apart: %s came 140 ms after %s (needs under 50 ms)",
             nk > 1 ? names[1] : "?", names[0]);
    a->result_ok = 0;
    a->result_time = a->now - 0.3;
  }
  shot(a, out, "practice-miss", -100.0f, -100.0f);
  memset(a->ui.mark_late, 0, sizeof(a->ui.mark_late));

  /* 3b. a lesson just finished, and every lesson at a glance */
  memset(a->held, 0, sizeof(a->held));
  {
    static const int stars[] = {3, 3, 2, 2, 1};
    static const int acc[] = {100, 96, 93, 90, 80};
    static const float ms[] = {412.0f, 486.0f, 655.0f, 702.0f, 910.0f};
    int l;
    for (l = 0; l < 5 && l < vt_app_lesson_count(a); l++) {
      a->lessons[l].stars = stars[l];
      a->lessons[l].best_acc = acc[l];
      a->lessons[l].best_ms = ms[l];
      a->lessons[l].done = stars[l] >= 2;
    }
  }
  vt_app_lesson_start(a, 3);
  a->round_pos = a->round_n;
  a->round_att = 16;
  a->round_ok = 15;
  a->round_ms = 15.0 * 588.0;
  for (i = 0; i < VT_LESSON_SIZE; i++) a->round_item_ms[i] = 520.0 + 61.0 * i;
  /* two chords to work on */
  a->round_roll[1] = 2;
  a->round_wrong[3] = 1;
  a->round_item_ms[3] = 1380.0;
  a->round_stars = 2;
  a->round_new_best = 1;
  a->round_done = 1;
  a->target = -1;
  shot(a, out, "lesson-results", -100.0f, -100.0f);
  a->round_done = 0;
  a->round_pos = 4;
  a->target = a->round[4];
  a->lesson_picker = 1;
  shot(a, out, "practice-lessons", -100.0f, -100.0f);
  a->lesson_picker = 0;
  vt_app_review(a);

  /* 4. speed test in progress, and its result */
  a->screen = VT_SCREEN_SPEED;
  memset(a->held, 0, sizeof(a->held));
  {
    double t = a->now - 7.5;
    int wi, k;
    a->tt_mode = VT_TT_TIME;
    a->tt_time = 30;
    vt_app_speed_custom(a, "the quick brown fox jumps over the lazy dog and then it runs far away "
                           "from the farm into the woods where nobody can find it again today");
    a->tt.opt.mode = VT_TT_WORDS; /* shown as a words test */
    for (wi = 0; wi < 9; wi++) {
      const char *w = a->tt.w[wi].target;
      for (k = 0; w[k]; k++) {
        vt_tt_char(&a->tt, (wi == 4 && k == 2) ? 'x' : w[k], t, 0); /* one typo */
        t += 0.16;
      }
      vt_tt_char(&a->tt, ' ', t, 0);
      t += 0.16;
    }
    a->last_down = a->now;
    a->mouse_at = a->now; /* the pointer just moved: controls shown */
  }
  shot(a, out, "speed-test", -100.0f, -100.0f);
  {
    double t = a->now + 1.0;
    while (!a->tt.done && a->tt.cur < a->tt.n) {
      const vt_tt_word *wd = &a->tt.w[a->tt.cur];
      size_t k = strlen(wd->typed);
      vt_tt_char(&a->tt, wd->target[k] ? wd->target[k] : ' ', t, 0);
      t += 0.11 + 0.05 * (double)((a->tt.cur * 7 + (int)k) % 5) / 5.0;
    }
    a->now = t + 2.0;
    a->tt_done_at = a->now - 5.0;
    a->mouse_at = a->now;
  }
  shot(a, out, "speed-results", -100.0f, -100.0f);

  /* 5. statistics */
  {
    static const char *const top[] = {"t+h+;", "y+u", "a+n+;", "w+h+;", "f+o+;"};
    static const char *const outs[] = {"the", "you", "and", "which", "for"};
    time_t now = time(NULL);
    int d, k;
    a->dict.settings.stats_enabled = 1;
    for (d = 13; d >= 0; d--) {
      vt_stats_day *day = vt_stats_day_for(&a->stats, now - (time_t)d * 86400);
      day->chords = 120u + (uint64_t)(13 - d) * 22u + (uint64_t)(d % 3) * 35u;
      day->chars = day->chords * 5u;
      day->saved = day->chords * 3u;
      day->keys = 9000u + (uint64_t)d * 150u;
    }
    for (k = 0; k < 5; k++) {
      int j;
      /* counted on an older day, so today's bar keeps its demo value */
      for (j = 0; j < 400 - k * 70; j++)
        vt_stats_add_chord(&a->stats, top[k], outs[k], 0, 0, now - (time_t)60 * 86400);
    }
    {
      static const char *const text = "the quick brown fox jumps over the lazy dog and then "
                                      "some more ordinary english words to type";
      const char *p;
      for (p = text; *p; p++) {
        uint8_t key = 0;
        int shift = 0;
        if (vt_ascii_to_key(*p, &key, &shift) == 0) a->stats.key_counts[key] += 37u;
      }
    }
    for (k = 0; k < 12; k++) {
      a->speeds[k].when = now - (time_t)(12 - k) * 3600;
      a->speeds[k].wpm = 48.0 + (double)k * 2.6 + (k % 3) * 3.0;
      a->speeds[k].accuracy = 96.0;
      a->speeds[k].chords = k > 3 ? 4 + k : 0;
    }
    a->n_speeds = 12;
    {
      /* common words typed without a chord: the suggestions */
      static const char *const words[] = {"function", "people", "number", "between", "language"};
      static const int times[] = {64, 41, 38, 27, 22};
      for (k = 0; k < 5; k++) {
        int j;
        for (j = 0; j < times[k]; j++) vt_stats_add_word(&a->stats, words[k]);
      }
      vt_app_suggest(a);
    }
    a->next_stats_load = 1e12;
    a->screen = VT_SCREEN_STATS;
    shot(a, out, "stats", -100.0f, -100.0f);
  }

  /* 6. settings */
  a->screen = VT_SCREEN_SETTINGS;
  shot(a, out, "settings", -100.0f, -100.0f);

  /* 7. home, and the command palette over it */
  a->screen = VT_SCREEN_HOME;
  shot(a, out, "home", -100.0f, -100.0f);
  a->palette_open = 1;
  (void)snprintf(a->palette_q, sizeof(a->palette_q), "th");
  a->palette_sel = 0;
  shot(a, out, "palette", -100.0f, -100.0f);
  a->palette_open = 0;

  /* 7b. the window's menu (Windows and Linux), opened with F10, and the
   * panels it leads to. The first frame places the menu, the second
   * shows it with the first item focused. */
  a->has_menu_bar = 0;
  vt_app_command(a, VT_CMD_MENU);
  shot(a, out, "menu", -100.0f, -100.0f);
  shot(a, out, "menu", -100.0f, -100.0f);
  vt_app_command(a, VT_CMD_MENU);
  a->ui.focus = 0;
  vt_app_command(a, VT_CMD_SHORTCUTS);
  shot(a, out, "shortcuts", -100.0f, -100.0f);
  a->shortcuts_open = 0;
  vt_app_command(a, VT_CMD_ABOUT);
  shot(a, out, "about", -100.0f, -100.0f);
  a->about_open = 0;

  /* 8. Check setup, partway: typing reached the service, a chord to try */
  a->keys_known = 1;
  a->keys = 500;
  vt_app_setup(a, 1);
  a->next_poll = 1e12;
  a->next_checks = 1e12;
  (void)snprintf(a->setup_typed, sizeof(a->setup_typed), "hello there");
  a->setup_local = 11;
  a->setup_last_type = a->now;
  a->keys = 512;
  shot(a, out, "setup", -100.0f, -100.0f);
  vt_app_setup(a, 0);

  vt_app_shutdown(a);
  /* a is static: nothing to free */
  free(g_img);
  cv_free(&g_cv);
  vt_fonts_free(&g_fonts);
  vt_gpu_shutdown(&g_gpu);
  return 0;
}
