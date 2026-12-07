/* Renders the demos: the real UI through wgpu, offscreen, driven like a
 * person would (a chord added, chords pressed in practice, a speed test).
 * Writes raw RGBA frames to stdout for ffmpeg:
 *   ui_demo WORKDIR        the README animation, 15 frames a second
 *   ui_demo WORKDIR video  the longer feature tour, 30 frames a second, with
 *                          its captions written to WORKDIR/captions.ass
 *   ui_demo ... | ffmpeg -f rawvideo -pix_fmt rgba -s 2360x1560 -r 15 -i - ... */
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

#define LW 1180.0f
#define LH 780.0f
#define SCALE 2.0f

static vt_gpu g_gpu;
static vt_fonts g_fonts;
static vt_canvas g_cv;
static uint8_t *g_img;
static double g_t = 100.0;
static int g_frames;
static float g_mx = -100.0f, g_my = -100.0f;
static int g_click;
static double g_fps = 15.0;

/* Captions for the video: each starts at a frame and lasts until the next. */
#define MAX_CAPTIONS 32
static struct {
  int frame;
  const char *text;
} g_caps[MAX_CAPTIONS];
static int g_ncaps;

static void caption(const char *text) {
  if (g_ncaps < MAX_CAPTIONS) {
    g_caps[g_ncaps].frame = g_frames;
    g_caps[g_ncaps++].text = text;
  }
}

static void ass_time(FILE *f, int frame) {
  long cs = (long)((double)frame * 100.0 / g_fps);
  fprintf(f, "%ld:%02ld:%02ld.%02ld", cs / 360000, cs / 6000 % 60, cs / 100 % 60, cs % 100);
}

/* An ASS subtitle file laid out for a 1920x1080 video, captions centred
 * under the window. */
static int write_captions(const char *path) {
  FILE *f = fopen(path, "w");
  int i;
  if (!f) return -1;
  fputs("[Script Info]\nScriptType: v4.00+\nPlayResX: 1920\nPlayResY: 1080\nWrapStyle: 0\n\n"
        "[V4+ Styles]\nFormat: Name, Fontname, Fontsize, PrimaryColour, SecondaryColour, "
        "OutlineColour, BackColour, Bold, Italic, Underline, StrikeOut, ScaleX, ScaleY, Spacing, "
        "Angle, BorderStyle, Outline, Shadow, Alignment, MarginL, MarginR, MarginV, Encoding\n"
        "Style: Default,Noto Sans SemiBold,44,&H00FFFFFF,&H00FFFFFF,&H00000000,&H00000000,"
        "0,0,0,0,100,100,0,0,1,0,0,2,90,90,56,1\n\n"
        "[Events]\nFormat: Layer, Start, End, Style, Name, MarginL, MarginR, MarginV, Effect, Text\n",
        f);
  for (i = 0; i < g_ncaps; i++) {
    int end = i + 1 < g_ncaps ? g_caps[i + 1].frame : g_frames;
    if (!g_caps[i].text || !g_caps[i].text[0] || end <= g_caps[i].frame) continue;
    fputs("Dialogue: 0,", f);
    ass_time(f, g_caps[i].frame);
    fputc(',', f);
    ass_time(f, end);
    fprintf(f, ",Default,,0,0,0,,{\\fad(180,180)}%s\n", g_caps[i].text);
  }
  return fclose(f);
}

static int gpu_conflicts(void *ctx, const vt_corpus *c, const uint64_t *m, uint32_t n,
                         vt_conflict *out) {
  return vt_conflict_gpu((vt_gpu *)ctx, c, m, n, out);
}

/* One frame at the current time, with any text typed since the last one. */
static void frame_text(vt_app *a, const char *text) {
  vt_ui_input in;
  uint32_t w = (uint32_t)(LW * SCALE), h = (uint32_t)(LH * SCALE);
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
  f.backdrop_cmds = g_cv.backdrop_cmds;
  f.overlay_cmds = g_cv.overlay_cmds;
  f.clear = a->ui.th.bg;
  if (vt_gpu_render_offscreen(&g_gpu, w, h, g_cv.v, g_cv.nv, g_cv.cmds, g_cv.ncmd, &f, g_img) != 0) {
    fprintf(stderr, "render failed at frame %d\n", g_frames);
    exit(1);
  }
  if (fwrite(g_img, 1, (size_t)w * h * 4u, stdout) != (size_t)w * h * 4u) {
    fprintf(stderr, "write failed\n");
    exit(1);
  }
  g_frames++;
  g_t += 1.0 / g_fps;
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

/* Presses the target chord's first two keys too far apart, so practice
 * explains the miss. */
static void press_apart(vt_app *a) {
  uint8_t keys[16];
  int nk = 0, k;
  const vt_keyset *ks;
  if (a->target < 0) return;
  ks = &a->dict.entries[a->items[a->target].entry].keys;
  for (k = 0; k < 256 && nk < 16; k++)
    if (vt_keyset_has(ks, (uint8_t)k)) keys[nk++] = (uint8_t)k;
  if (nk < 2) return;
  vt_app_key(a, keys[0], 1, g_t);
  hold(a, 0.16);
  for (k = 1; k < nk; k++) vt_app_key(a, keys[k], 1, g_t + 0.01 * k);
  hold(a, 0.12);
  for (k = 0; k < nk; k++) vt_app_key(a, keys[k], 0, g_t + 0.008 * k);
  g_t += 0.008 * nk;
}

static void fake_service(vt_app *a) {
  a->service_up = 1;
  snprintf(a->state, sizeof(a->state), "running");
  snprintf(a->backend, sizeof(a->backend), "%s", vt_platform_name());
  snprintf(a->simd, sizeof(a->simd), "avx2");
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
    day->chords = (uint64_t)(120 + (13 - d) * 22 + (d % 3) * 35);
    day->chars = day->chords * 5u;
    day->saved = day->chords * 3u;
    day->keys = 9000u + (uint64_t)d * 150u;
  }
  for (k = 0; k < 5; k++)
    for (j = 0; j < 400 - k * 70; j++)
      vt_stats_add_chord(&a->stats, top[k], outs[k], 0, 0, now - 60 * 86400);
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

/* The feature tour for the video: every page, with a caption for each. */
static void tour(vt_app *a) {
  int i;
  a->screen = VT_SCREEN_HOME;
  vt_app_settle(a);
  caption("VibeType: press a few keys at once, get a whole word");
  hold(a, 3.5);

  a->screen = VT_SCREEN_CHORDS;
  caption("Chords type words, phrases and code, launch apps, control media or run commands");
  hold(a, 4.0);
  caption("Add one in seconds: the keys, then what it does");
  type_into(a, a->f_keys, sizeof(a->f_keys), "c+l+;", 7.0);
  hold(a, 0.3);
  type_into(a, a->f_output, sizeof(a->f_output), "Can I call you back later?", 16.0);
  caption("Every chord gets a typing-risk check, so it won't fire while you type normally");
  hold(a, 2.6);
  g_mx = 1080.0f; /* the Add button */
  g_my = 94.0f;
  hold(a, 0.6);
  g_click = 1;
  frame_text(a, NULL);
  frame_text(a, NULL); /* released: the chord is added */
  fake_service(a);     /* the reload found no service; keep the demo status */
  hold(a, 1.8);
  g_mx = g_my = -100.0f;

  a->screen = VT_SCREEN_PRACTICE;
  a->unlocked = 10;
  vt_app_review(a);
  caption("Learn them in Practice: the keyboard shows which finger presses what");
  hold(a, 1.2);
  for (i = 0; i < 5; i++) press_target(a);
  caption("Misses are explained: wrong key, keys too far apart, or too slow");
  hold(a, 0.4);
  press_apart(a);
  hold(a, 2.6);
  press_target(a);
  a->lesson_picker = 1;
  caption("Lessons with stars, spaced review, and drills for the chords that trip you up");
  hold(a, 3.8);
  a->lesson_picker = 0;

  a->screen = VT_SCREEN_SPEED;
  a->ui.focus = 0;
  vt_app_speed_custom(a, "the quick brown fox jumps over the lazy dog while the band plays on");
  caption("A speed test, with or without chords: words, time, quotes or your own text");
  hold(a, 1.0);
  type_text(a, "the quick brown fox jumps over the lazy dog while the band plays on", 7.5);
  hold(a, 3.5);

  a->screen = VT_SCREEN_STATS;
  caption("Stats stay on your computer: chords a day, keystrokes saved, a key heatmap");
  hold(a, 3.5);
  caption("It even suggests chords for words you type a lot");
  hold(a, 3.0);

  a->screen = VT_SCREEN_HOME;
  hold(a, 0.6);
  a->palette_open = 1;
  a->palette_sel = 0;
  caption("Cmd/Ctrl+K finds any chord, page or action");
  hold(a, 0.5);
  type_into(a, a->palette_q, sizeof(a->palette_q), "th", 5.0);
  hold(a, 2.2);
  a->palette_open = 0;
  a->palette_q[0] = '\0';

  a->screen = VT_SCREEN_CHORDS;
  caption("Import CSV, TOML or Plover dictionaries, and export to share");
  hold(a, 0.4);
  a->import_open = 1;
  type_into(a, a->f_import, sizeof(a->f_import), "~/Downloads/team-chords.csv", 20.0);
  hold(a, 1.6);
  {
    static const char cmds[] = "j+k\tshell\t~/bin/deploy.sh --prod\n"
                               "t+m\tlaunch\tTerminal\n"
                               "d+o+c\topen\thttps://docs.example.com\n";
    a->import_cmds = (char *)malloc(sizeof(cmds));
    if (a->import_cmds) {
      memcpy(a->import_cmds, cmds, sizeof(cmds));
      a->n_import_cmds = 3;
      snprintf(a->import_cmds_path, sizeof(a->import_cmds_path), "team-chords.csv");
      caption("Chords from someone else that run things wait for your yes");
      hold(a, 3.5);
      free(a->import_cmds);
      a->import_cmds = NULL;
      a->n_import_cmds = 0;
    }
  }
  a->import_open = 0;
  a->f_import[0] = '\0';
  a->ui.focus = 0;

  a->screen = VT_SCREEN_SETTINGS;
  caption("Tune the timing, key sounds, transparency and apps where chords stay off");
  hold(a, 3.8);

  a->screen = VT_SCREEN_HOME;
  caption("Always on, starts at login. Linux, Windows and macOS. Free and open source.");
  hold(a, 3.5);
  caption("github.com/harcorpindustries/VibeType");
  hold(a, 3.5);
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
  int video = argc > 2 && strcmp(argv[2], "video") == 0;
  char path[1200], err[512];
  vt_app *a = (vt_app *)calloc(1, sizeof(vt_app));
  int i;

  if (video) g_fps = 30.0;
#ifdef _WIN32
  (void)_setmode(_fileno(stdout), _O_BINARY);
#endif
  if (!a || vt_gpu_init(&g_gpu, NULL, 0, err, sizeof(err)) != 0) {
    fprintf(stderr, "no GPU: %s\n", err);
    return 1;
  }
  g_img = (uint8_t *)malloc((size_t)(LW * SCALE) * (size_t)(LH * SCALE) * 4u);
  if (!g_img || vt_fonts_build(&g_fonts, SCALE) != 0) return 1;
  vt_gpu_set_atlas(&g_gpu, g_fonts.atlas, g_fonts.aw, g_fonts.ah);
  g_cv.fonts = &g_fonts;
  /* Work inside OUT, with the chord file at a folder literally named "~",
   * so the window shows the usual path and adding a chord saves for real. */
  vt_mkdirs(out);
  if (chdir(out) != 0) {
    fprintf(stderr, "cannot enter %s\n", out);
    return 1;
  }
  vt_mkdirs("~/.config/vibetype");
  snprintf(path, sizeof(path), "~/.config/vibetype/chords.toml");
  if (vt_write_file(path, demo, strlen(demo)) != 0) {
    fprintf(stderr, "cannot write %s\n", path);
    return 1;
  }

  vt_app_init(a, path, "/nonexistent/vibetype.sock");
  vt_app_set_conflict_engine(a, gpu_conflicts, &g_gpu, "GPU");
  fake_service(a);
  vt_app_focus(a, 1);
  a->now = g_t;
  demo_stats(a);
  a->dict.settings.stats_enabled = 1;

  if (video) {
    tour(a);
    if (write_captions("captions.ass") != 0) {
      fprintf(stderr, "cannot write captions\n");
      return 1;
    }
  } else {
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
    g_mx = 1080.0f; /* the Add button */
    g_my = 94.0f;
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

  }

  fprintf(stderr, "%d frames, %.1f s\n", g_frames, (double)g_frames / g_fps);
  vt_app_shutdown(a);
  free(a);
  free(g_img);
  cv_free(&g_cv);
  vt_fonts_free(&g_fonts);
  vt_gpu_shutdown(&g_gpu);
  return 0;
}
