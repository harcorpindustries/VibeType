/* Renders the README demo: the real UI through wgpu, offscreen, driven like a
 * person would (a chord added, chords pressed in practice, a speed test).
 * Writes raw RGBA frames to stdout for ffmpeg:
 *   ui_demo WORKDIR | ffmpeg -f rawvideo -pix_fmt rgba -s "$(ui_demo --size)" -r 15 -i - ...
 * --size prints the frame size (WIDTHxHEIGHT) and --fps the frame rate. */
#if !defined(_WIN32) && !defined(__APPLE__)
#define _POSIX_C_SOURCE 200809L /* chdir */
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#include <direct.h>
#include <fcntl.h>
#include <io.h>
#define chdir _chdir
#else
#include <unistd.h>
#endif

#include "app.h"
#include "canvas.h"
#include "conflict_gpu.h"
#include "font.h"
#include "gpu.h"
#include "sys.h"
#include "vibetype/keys.h"
#include "vibetype/platform.h"

/* The default window on a 2x display, at its desktop zoom (vt_ui_zoom):
 * LW x LH layout pixels, drawn at SCALE device pixels each. */
#define ZOOM vt_ui_zoom((float)VT_UI_DEFAULT_WIDTH, (float)VT_UI_DEFAULT_HEIGHT)
#define LW ((float)VT_UI_DEFAULT_WIDTH / ZOOM)
#define LH ((float)VT_UI_DEFAULT_HEIGHT / ZOOM)
#define SCALE (2.0f * ZOOM)
#define FPS 15.0

static vt_gpu g_gpu;
static vt_fonts g_fonts;
static vt_canvas g_cv;
static uint8_t *g_img;
static double g_t = 100.0;
static int g_frames;
static float g_mx = -100.0f, g_my = -100.0f;
static int g_click;

static int gpu_conflicts(void *ctx, const vt_corpus *c, const uint64_t *m, uint32_t n,
                         vt_conflict *out) {
  return vt_conflict_gpu((vt_gpu *)ctx, c, m, n, out);
}

/* One frame at the current time, with any text typed since the last one. */
static void frame_text(vt_app *a, const char *text) {
  vt_ui_input in;
  uint32_t w = (uint32_t)(LW * SCALE + 0.5f), h = (uint32_t)(LH * SCALE + 0.5f);
  vt_gpu_frame f;
  memset(&in, 0, sizeof(in));
  in.mx = g_mx;
  in.my = g_my;
  in.time = g_t;
  if (g_click == 1) {
    in.mouse_down = in.mouse_pressed = 1;
    g_click = 2;
  } else if (g_click == 2) {
    in.mouse_released = 1;
    g_click = 0;
  }
  while (text && *text && in.ntext < 32) in.text[in.ntext++] = (uint8_t)*text++;
  cv_begin(&g_cv, LW, LH, SCALE);
  vt_app_frame(a, &g_cv, &in, LW, LH);
  memset(&f, 0, sizeof(f));
  f.scale = SCALE;
  f.backdrop_cmds = g_cv.backdrop_cmds;
  f.overlay_cmds = g_cv.overlay_cmds;
  f.clear = a->ui.th.bg;
  if (vt_gpu_render_offscreen(&g_gpu, w, h, g_cv.v, g_cv.nv, g_cv.cmds, g_cv.ncmd, &f, g_img) != 0) {
    (void)fprintf(stderr, "render failed at frame %d\n", g_frames);
    exit(1);
  }
  if (fwrite(g_img, 1, (size_t)w * h * 4u, stdout) != (size_t)w * h * 4u) {
    (void)fprintf(stderr, "write failed\n");
    exit(1);
  }
  g_frames++;
  g_t += 1.0 / FPS;
}

static void hold(vt_app *a, double seconds) {
  double end = g_t + seconds;
  while (g_t < end) frame_text(a, NULL);
}

/* Fills a form field a few characters a frame, as if typed. */
static void type_into(vt_app *a, char *field, size_t cap, const char *s, double cps) {
  size_t n = strlen(s), done = 0;
  double start = g_t;
  while (done < n) {
    size_t want = (size_t)((g_t - start) * cps) + 1;
    if (want > n) want = n;
    if (want >= cap) want = cap - 1;
    memcpy(field, s, want);
    field[want] = '\0';
    done = want;
    frame_text(a, NULL);
  }
}

/* Types into the speed test like a person: each character's key goes down
 * and up, about cps a second, with a little unevenness. */
static void type_text(vt_app *a, const char *s, double cps) {
  typedef struct { double t; uint8_t key, down; } ev;
  ev evs[512];
  int n = 0, i = 0, j;
  double t = g_t + 0.05;
  unsigned jitter = 7;
  const char *p;
  for (p = s; *p && n + 4 <= (int)(sizeof(evs) / sizeof(evs[0])); p++) {
    uint8_t key = 0;
    int shift = 0;
    if (vt_ascii_to_key(*p, &key, &shift) != 0) continue;
    evs[n].t = t;
    evs[n].key = key;
    evs[n++].down = 1;
    evs[n].t = t + 0.035;
    evs[n].key = key;
    evs[n++].down = 0;
    jitter = jitter * 1103515245u + 12345u;
    t += (1.0 / cps) * (0.75 + 0.5 * (double)((jitter >> 16) % 100) / 100.0);
  }
  while (i < n) {
    for (j = i; j < n && evs[j].t <= g_t; j++) vt_app_key(a, evs[j].key, evs[j].down, evs[j].t);
    i = j;
    frame_text(a, NULL);
  }
}

/* Presses the chord practice is asking for: keys down a few ms apart,
 * held, then released. */
static void press_target(vt_app *a) {
  uint8_t keys[16];
  int nk = 0, k;
  const vt_keyset *ks;
  if (a->target < 0) {
    hold(a, 0.5);
    return;
  }
  ks = &a->dict.entries[a->items[a->target].entry].keys;
  for (k = 0; k < 256 && nk < 16; k++)
    if (vt_keyset_has(ks, (uint8_t)k)) keys[nk++] = (uint8_t)k;
  for (k = 0; k < nk; k++) vt_app_key(a, keys[k], 1, g_t + 0.012 * k);
  g_t += 0.012 * nk;
  hold(a, 0.14);
  for (k = 0; k < nk; k++) vt_app_key(a, keys[k], 0, g_t + 0.008 * k);
  g_t += 0.008 * nk;
  hold(a, 0.85);
}

static void fake_service(vt_app *a) {
  a->service_up = 1;
  (void)snprintf(a->state, sizeof(a->state), "running");
  (void)snprintf(a->backend, sizeof(a->backend), "%s", vt_platform_name());
  (void)snprintf(a->simd, sizeof(a->simd), "avx2");
  a->fired = 1432;
  a->input_error[0] = '\0';
  a->setup_verified = 1;
  a->next_poll = 1e12; /* no real service here: keep the demo status */
}

static void demo_stats(vt_app *a) {
  static const char *const top[] = {"t+h+;", "y+u", "a+n+;", "w+h+;", "f+o+;"};
  static const char *const outs[] = {"the", "you", "and", "which", "for"};
  static const char *const words[] = {"function", "people", "number", "between", "language"};
  static const int times[] = {64, 41, 38, 27, 22};
  static const char *const text = "the quick brown fox jumps over the lazy dog and then "
                                  "some more ordinary english words to type";
  time_t now = time(NULL);
  const char *p;
  int d, k, j;
  a->dict.settings.stats_enabled = 1;
  for (d = 13; d >= 0; d--) {
    vt_stats_day *day = vt_stats_day_for(&a->stats, now - (time_t)d * 86400);
    day->chords = 120u + (uint64_t)(13 - d) * 22u + (uint64_t)(d % 3) * 35u;
    day->chars = day->chords * 5u;
    day->saved = day->chords * 3u;
    day->keys = 9000u + (uint64_t)d * 150u;
  }
  for (k = 0; k < 5; k++)
    for (j = 0; j < 400 - k * 70; j++)
      vt_stats_add_chord(&a->stats, top[k], outs[k], 0, 0, now - (time_t)60 * 86400);
  for (p = text; *p; p++) {
    uint8_t key = 0;
    int shift = 0;
    if (vt_ascii_to_key(*p, &key, &shift) == 0) a->stats.key_counts[key] += 37u;
  }
  for (k = 0; k < 12; k++) {
    a->speeds[k].when = now - (time_t)(12 - k) * 3600;
    a->speeds[k].wpm = 48.0 + (double)k * 2.6 + (k % 3) * 3.0;
    a->speeds[k].accuracy = 96.0;
    a->speeds[k].chords = k > 3 ? 4 + k : 0;
  }
  a->n_speeds = 12;
  for (k = 0; k < 5; k++)
    for (j = 0; j < times[k]; j++) vt_stats_add_word(&a->stats, words[k]);
  vt_app_suggest(a);
  a->next_stats_load = 1e12;
}

int main(int argc, char **argv) {
  static const char *demo =
      "[settings]\n"
      "window_ms = 50\nmin_overlap_ms = 30\nauto_space = true\nauto_capitalize = true\nstats = true\n"
      "packs = [\"english-core\", \"python\"]\n\n"
      "[[chord]]\nkeys = \"t+h+e\"\noutput = \"the\"\n\n"
      "[[chord]]\nkeys = \"m+y+;\"\noutput = \"My name is Alex, nice to meet you!\"\n\n"
      "[[chord]]\nkeys = \"b+t+w\"\noutput = \"by the way\"\n\n"
      "[[chord]]\nkeys = \"b+r+;\"\naction = \"launch\"\ntarget = \"firefox\"\n\n"
      "[[chord]]\nkeys = \"m+,\"\naction = \"media\"\ntarget = \"playpause\"\n\n"
      "[[chord]]\nkeys = \"d+t+;\"\noutput = \"${date}\"\n\n"
      "[[sequence]]\nkeys = \"; g c\"\naction = \"shell\"\ncommand = \"git commit\"\n";
  const char *out = argc > 1 ? argv[1] : "demo-work";
  if (argc > 1 && !strcmp(argv[1], "--size")) {
    printf("%dx%d\n", (int)(LW * SCALE + 0.5f), (int)(LH * SCALE + 0.5f));
    return 0;
  }
  if (argc > 1 && !strcmp(argv[1], "--fps")) {
    printf("%d\n", (int)FPS);
    return 0;
  }
  char path[1200], err[512];
  static vt_app app; /* zeroed, and lives as long as the program */
  vt_app *a = &app;
  int i;

#ifdef _WIN32
  (void)_setmode(_fileno(stdout), _O_BINARY);
#endif
  if (vt_gpu_init(&g_gpu, NULL, 0, err, sizeof(err)) != 0) {
    (void)fprintf(stderr, "no GPU: %s\n", err);
    return 1;
  }
  g_img = (uint8_t *)malloc((size_t)(LW * SCALE + 0.5f) * (size_t)(LH * SCALE + 0.5f) * 4u);
  if (!g_img || vt_fonts_build_from(&g_fonts, SCALE, VT_FONTS_BUILTIN) != 0) return 1;
  vt_gpu_use_fonts(&g_gpu, &g_fonts);
  g_cv.fonts = &g_fonts;
  /* Work inside OUT, with the chord file at a folder literally named "~",
   * so the window shows the usual path and adding a chord saves for real. */
  vt_mkdirs(out);
  if (chdir(out) != 0) {
    (void)fprintf(stderr, "cannot enter %s\n", out);
    return 1;
  }
  vt_mkdirs("~/.config/vibetype");
  (void)snprintf(path, sizeof(path), "~/.config/vibetype/chords.toml");
  if (vt_write_file(path, demo, strlen(demo)) != 0) {
    (void)fprintf(stderr, "cannot write %s\n", path);
    return 1;
  }

  vt_app_init(a, path, "/nonexistent/vibetype.sock");
  vt_app_set_conflict_engine(a, gpu_conflicts, &g_gpu, "GPU");
  fake_service(a);
  vt_app_focus(a, 1);
  a->now = g_t;
  demo_stats(a);
  a->dict.settings.stats_enabled = 1;

  /* Home */
  a->screen = VT_SCREEN_HOME;
  vt_app_settle(a);
  hold(a, 1.6);

  /* Chords: add one */
  a->screen = VT_SCREEN_CHORDS;
  hold(a, 0.9);
  type_into(a, a->f_keys, sizeof(a->f_keys), "c+l+;", 9.0);
  hold(a, 0.2);
  type_into(a, a->f_output, sizeof(a->f_output), "Can I call you back later?", 22.0);
  g_mx = LW - 28.0f - 20.0f - 50.0f; /* the Add button: 100 px wide, ending 20 px inside the card */
  g_my = VT_UI_PAGE_TOP + 56.0f + 22.0f; /* the middle of the 44 px row */
  hold(a, 0.5);
  g_click = 1;
  frame_text(a, NULL);
  frame_text(a, NULL); /* released: the chord is added */
  fake_service(a);     /* the reload found no service; keep the demo status */
  hold(a, 1.3);
  g_mx = g_my = -100.0f;

  /* Practice: press the chords it asks for */
  a->screen = VT_SCREEN_PRACTICE;
  a->unlocked = 10;
  vt_app_review(a);
  hold(a, 0.9);
  for (i = 0; i < 5; i++) press_target(a);
  hold(a, 0.4);

  /* Speed test */
  a->screen = VT_SCREEN_SPEED;
  a->ui.focus = 0;
  vt_app_speed_custom(a, "the quick brown fox jumps over the lazy dog");
  hold(a, 0.8);
  type_text(a, "the quick brown fox jumps over the lazy dog", 7.0);
  hold(a, 3.0);

  /* Stats */
  a->screen = VT_SCREEN_STATS;
  hold(a, 2.8);

  /* back home, so the loop is seamless */
  a->screen = VT_SCREEN_HOME;
  hold(a, 0.6);

  (void)fprintf(stderr, "%d frames, %.1f s\n", g_frames, g_frames / FPS);
  vt_app_shutdown(a);
  /* a is static: nothing to free */
  free(g_img);
  cv_free(&g_cv);
  vt_fonts_free(&g_fonts);
  vt_gpu_shutdown(&g_gpu);
  return 0;
}
