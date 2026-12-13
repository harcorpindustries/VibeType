/* Renders every screen of the UI offscreen through wgpu, checks pixels and
 * writes PNG screenshots (VT_UI_SHOTS=dir). Exits 77 (skipped) when no
 * graphics adapter is available, unless VT_UI_REQUIRED is set. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "app.h"
#include "conflict_gpu.h"

static int gpu_conflicts(void *ctx, const vt_corpus *c, const uint64_t *m, uint32_t n,
                         vt_conflict *out) {
  return vt_conflict_gpu((vt_gpu *)ctx, c, m, n, out);
}
#include "canvas.h"
#include "font.h"
#include "gpu.h"
#include "sys.h"
#include "vt_test.h"

/* Every page is rendered at the smallest window, the default one and a
 * large one; images are allocated for the largest. */
static const uint32_t k_sizes[3][2] = {{VT_UI_MIN_WIDTH, VT_UI_MIN_HEIGHT},
                                       {VT_UI_DEFAULT_WIDTH, VT_UI_DEFAULT_HEIGHT},
                                       {1680, 1050}};
#define W_MAX 1680u
#define H_MAX 1050u
static uint32_t g_w; /* width of the image being checked */
static const char *const k_names_title[] = {"Home", "Chords", "Practice", "Speed test",
                                            "Stats", "Settings"};

#include "vt_png.h"
#include "vibetype/fingers.h"

/* ---- checks ---------------------------------------------------------- */
static uint32_t px(const uint8_t *img, uint32_t x, uint32_t y) {
  const uint8_t *p = img + ((size_t)y * g_w + x) * 4;
  return VT_RGBA(p[0], p[1], p[2], 255);
}
/* pixels within tol of a colour in every channel */
static size_t count_close(const uint8_t *img, uint32_t x0, uint32_t y0, uint32_t x1,
                          uint32_t y1, uint32_t color, int tol) {
  uint32_t x, y;
  size_t n = 0;
  for (y = y0; y < y1; y++)
    for (x = x0; x < x1; x++) {
      uint32_t p = px(img, x, y);
      int i, ok = 1;
      for (i = 0; i < 3; i++) {
        int a = (int)((p >> (8 * i)) & 0xFF), b = (int)((color >> (8 * i)) & 0xFF);
        if (a - b > tol || b - a > tol) ok = 0;
      }
      n += (size_t)ok;
    }
  return n;
}
static double mean_brightness(const uint8_t *img, uint32_t x0, uint32_t y0, uint32_t x1,
                              uint32_t y1) {
  uint32_t x, y;
  double sum = 0.0;
  for (y = y0; y < y1; y++)
    for (x = x0; x < x1; x++) sum += (double)(px(img, x, y) & 0xFF);
  return sum / ((double)(x1 - x0) * (double)(y1 - y0));
}
static size_t count_bright(const uint8_t *img, uint32_t x0, uint32_t y0, uint32_t x1,
                           uint32_t y1) {
  uint32_t x, y;
  size_t n = 0;
  for (y = y0; y < y1; y++)
    for (x = x0; x < x1; x++)
      if ((px(img, x, y) & 0xFF) > 150) n++;
  return n;
}

int main(void) {
  static const char *cfg =
      "[settings]\nwindow_ms = 60\n"
      "[[chord]]\nkeys = \"t+h+e\"\noutput = \"the\"\n"
      "[[chord]]\nkeys = \"a+n+d\"\noutput = \"and\"\n"
      "[[chord]]\nkeys = \"f+n+;\"\napp = \"code\"\noutput = '''\nfunction $1() {\n  $0\n}'''\n"
      "[[chord]]\nkeys = \"b+r+;\"\naction = \"launch\"\ntarget = \"firefox\"\n"
      "[[sequence]]\nkeys = \"space j k\"\naction = \"media\"\noutput = \"playpause\"\n";
  const char *req = getenv("VT_UI_REQUIRED"), *shots = getenv("VT_UI_SHOTS");
  vt_gpu gpu;
  vt_fonts fonts;
  vt_canvas cv;
  vt_app *app;
  vt_ui_input in;
  char err[512], dir[600], path[1200];
  uint8_t *img;
  vt_gpu_frame fr;
  int s, z;

  crc_init();
  memset(&fonts, 0, sizeof(fonts));
  memset(&cv, 0, sizeof(cv));
  if (vt_gpu_init(&gpu, NULL, 0, err, sizeof(err)) != 0) {
    fprintf(stderr, "skipping: %s\n", err);
    return (req && *req) ? 1 : 77;
  }
  printf("adapter: %s\n", gpu.adapter_name);
  VT_CHECK_EQ_INT(vt_fonts_build_from(&fonts, 1.0f, VT_FONTS_BUILTIN), 0);
  vt_gpu_use_fonts(&gpu, &fonts);
  cv.fonts = &fonts;

#if defined(_WIN32)
  snprintf(dir, sizeof(dir), "%s\\vt-ui-%u", getenv("TEMP") ? getenv("TEMP") : ".", (unsigned)time(NULL));
  snprintf(path, sizeof(path), "%s\\chords.toml", dir);
#else
  snprintf(dir, sizeof(dir), "/tmp/vt-ui-%u", (unsigned)time(NULL));
  snprintf(path, sizeof(path), "%s/chords.toml", dir);
#endif
  vt_mkdirs(dir);
  VT_CHECK_EQ_INT(vt_write_file(path, cfg, strlen(cfg)), 0);

  app = (vt_app *)calloc(1, sizeof(vt_app));
  img = (uint8_t *)malloc((size_t)W_MAX * H_MAX * 4);
  if (!app || !img) return 1;
  vt_app_init(app, path, "/nonexistent/vibetype-test.sock");
  VT_CHECK_EQ_INT((int)app->dict.n_entries, 5);
  VT_CHECK_EQ_INT(app->n_items, 3); /* text chords only */
  vt_app_set_conflict_engine(app, gpu_conflicts, &gpu, "GPU");
  VT_CHECK(app->conflicts != NULL);
  if (app->conflicts) {
    VT_CHECK_EQ_INT(vt_conflict_level(app->conflicts[0].score), 3); /* t+h+e vs "the" */
    VT_CHECK_EQ_STR(app->corpus.words[app->conflicts[0].example], "the");
    VT_CHECK_EQ_INT(app->conflicts[2].score, 0); /* f+n+; cannot be typed in a word */
  }
  VT_CHECK_EQ_STR(app->conflict_engine, "GPU");

  for (z = 0; z < 3; z++)
    for (s = 0; s < VT_SCREEN_COUNT; s++) {
      static const char *const names[] = {"home", "chords", "practice", "speed", "stats",
                                          "settings"};
      static const char *const sizes[] = {"min", "default", "large"};
      uint32_t W = k_sizes[z][0], H = k_sizes[z][1];
      uint32_t cx = W >= 1360 ? 36u : 28u; /* the page's left edge */
      g_w = W;
      memset(&in, 0, sizeof(in));
      in.mx = in.my = -100.0f;
      in.time = 10.0;
      app->screen = s;
      vt_app_settle(app);
      cv_begin(&cv, (float)W, (float)H, 1.0f);
      vt_app_frame(app, &cv, &in, (float)W, (float)H);
      VT_CHECK(cv.nv > 100);
      VT_CHECK(cv.backdrop_cmds > 0);
      memset(&fr, 0, sizeof(fr));
      fr.backdrop_cmds = cv.backdrop_cmds;
      fr.overlay_cmds = cv.overlay_cmds;
      fr.clear = app->ui.th.bg;
      /* the floating layer, when a page has one, comes after the page */
      VT_CHECK(cv.overlay_cmds == 0 || cv.overlay_cmds > cv.backdrop_cmds);
      VT_CHECK_EQ_INT(vt_gpu_render_offscreen(&gpu, W, H, cv.v, cv.nv, cv.cmds, cv.ncmd, &fr, img),
                      0);
      if (shots && *shots) {
        char file[1200];
        vt_mkdirs(shots);
        if (z == 1) /* the default size keeps the names the guide uses */
          snprintf(file, sizeof(file), "%s/%d-%s.png", shots, s + 1, names[s]);
        else
          snprintf(file, sizeof(file), "%s/%s-%d-%s.png", shots, sizes[z], s + 1, names[s]);
        write_png(file, img, W, H);
      }
      /* Dark backdrop at the window edge. */
      VT_CHECK((px(img, 3, H / 2) & 0xFF) < 60);
      /* Text tabs in the top bar: the chosen one is white with the 3 px
       * white underline below it; the others are dimmer and have none. */
      {
        int o = (s + 1) % VT_SCREEN_COUNT;
        uint32_t ux0 = (uint32_t)app->tab_box[s][0], ux1 = ux0 + (uint32_t)app->tab_box[s][1];
        uint32_t ox0 = (uint32_t)app->tab_box[o][0], ox1 = ox0 + (uint32_t)app->tab_box[o][1];
        uint32_t uy = (uint32_t)(VT_UI_BAR_H * 0.5f + 14.0f);
        size_t line = count_close(img, ux0, uy, ux1, uy + 3u, VT_RGBA(255, 255, 255, 255), 24);
        size_t none = count_close(img, ox0, uy, ox1, uy + 3u, VT_RGBA(255, 255, 255, 255), 24);
        size_t lit = count_close(img, ux0, 20, ux1, uy - 2u, VT_RGBA(255, 255, 255, 255), 40);
        size_t dim = count_close(img, ox0, 20, ox1, uy - 2u, VT_RGBA(255, 255, 255, 255), 40);
        VT_CHECK(app->tab_box[s][1] > 20.0f && app->tab_box[o][0] > 100.0f);
        VT_CHECK(line > (size_t)(app->tab_box[s][1] * 2.0f) && none < 4);
        VT_CHECK(lit > 10 && lit > dim + 8);
      }
      /* the page's name is in the window title; its content starts just
       * under the bar (no page header) */
      VT_CHECK(strstr(app->title, k_names_title[s]) != NULL);
      VT_CHECK(count_bright(img, cx, (uint32_t)VT_UI_PAGE_TOP, W - 30, (uint32_t)VT_UI_PAGE_TOP + 120u) > 60);
      if (s == VT_SCREEN_PRACTICE) {
        /* The finger guide (on by default) colours the target keys by finger
         * (raised glass keycaps tinted in that colour). */
        int f;
        size_t n = 0;
        for (f = VT_FINGER_L_PINKY; f <= VT_FINGER_L_THUMB; f++)
          n += count_close(img, cx, 120, W - 30, H - 60, ui_finger_color(f), 48);
        VT_CHECK(n > 2000);
      }
    }
  /* The tab underline springs to a newly chosen tab and settles. */
  {
    int k, settled = -1;
    float want;
    memset(&in, 0, sizeof(in));
    in.mx = in.my = -100.0f;
    in.time = 19.0;
    app->screen = VT_SCREEN_STATS;
    vt_app_settle(app);
    cv_begin(&cv, 1180.0f, 780.0f, 1.0f);
    vt_app_frame(app, &cv, &in, 1180.0f, 780.0f);
    want = app->tab_box[VT_SCREEN_STATS][0];
    app->screen = VT_SCREEN_CHORDS;
    vt_app_settle(app);
    in.time = 19.5;
    cv_begin(&cv, 1180.0f, 780.0f, 1.0f);
    vt_app_frame(app, &cv, &in, 1180.0f, 780.0f);
    VT_CHECK(app->tab_x < want - 50.0f);
    app->screen = VT_SCREEN_STATS;
    memset(&in, 0, sizeof(in));
    in.mx = in.my = -100.0f;
    for (k = 0; k < 240 && settled < 0; k++) {
      in.time = 20.0 + (double)k / 60.0;
      cv_begin(&cv, 1180.0f, 780.0f, 1.0f);
      vt_app_frame(app, &cv, &in, 1180.0f, 780.0f);
      if (k == 3) VT_CHECK(app->animating); /* moving, not jumping */
      if (k > 3 && !app->animating) settled = k;
    }
    printf("tab selection settled after %d frames\n", settled);
    VT_CHECK(settled > 0 && settled < 120);
    VT_CHECK(app->tab_x > want - 0.5f && app->tab_x < want + 0.5f);
  }
  /* Hover: the Practice tab's label brightens (eased) and the pointer
   * becomes a hand. */
  {
    double t0 = 40.0;
    double off, on;
    uint32_t tx0, tx1;
    int k, eased = 0, settled = 0;
    app->screen = VT_SCREEN_CHORDS;
    g_w = 1180;
    memset(&in, 0, sizeof(in));
    in.mx = in.my = -100.0f;
    in.time = t0;
    vt_app_settle(app);
    cv_begin(&cv, 1180.0f, 780.0f, 1.0f);
    vt_app_frame(app, &cv, &in, 1180.0f, 780.0f);
    memset(&fr, 0, sizeof(fr));
    fr.backdrop_cmds = cv.backdrop_cmds;
    fr.overlay_cmds = cv.overlay_cmds;
    fr.clear = app->ui.th.bg;
    VT_CHECK_EQ_INT(vt_gpu_render_offscreen(&gpu, 1180, 780, cv.v, cv.nv, cv.cmds, cv.ncmd, &fr, img), 0);
    /* the Practice tab's label */
    tx0 = (uint32_t)app->tab_box[VT_SCREEN_PRACTICE][0];
    tx1 = tx0 + (uint32_t)app->tab_box[VT_SCREEN_PRACTICE][1];
    off = mean_brightness(img, tx0, 20, tx1, 44);
    VT_CHECK_EQ_INT(app->ui.cursor, UI_CURSOR_ARROW);
    in.mx = ((float)tx0 + (float)tx1) * 0.5f;
    in.my = VT_UI_BAR_H * 0.5f;
    for (k = 1; k <= 60; k++) {
      in.time = t0 + (double)k / 60.0;
      cv_begin(&cv, 1180.0f, 780.0f, 1.0f);
      vt_app_frame(app, &cv, &in, 1180.0f, 780.0f);
      if (k == 1) eased = app->animating; /* fading in, not switched */
      if (!app->animating && !settled) settled = k;
    }
    VT_CHECK(eased);
    VT_CHECK(settled > 1 && settled < 40);
    VT_CHECK_EQ_INT(app->ui.cursor, UI_CURSOR_HAND);
    fr.backdrop_cmds = cv.backdrop_cmds;
    fr.overlay_cmds = cv.overlay_cmds;
    VT_CHECK_EQ_INT(vt_gpu_render_offscreen(&gpu, 1180, 780, cv.v, cv.nv, cv.cmds, cv.ncmd, &fr, img), 0);
    on = mean_brightness(img, tx0, 20, tx1, 44);
    printf("tab hover: brightness %.1f -> %.1f, settled after %d frames\n", off, on, settled);
    VT_CHECK(on > off + 2.0);
  }
  /* Transparency: the more see-through, the more the window and its glass
   * (the Chords page's form card) let through (lower alpha), while text
   * stays fully drawn. */
  {
    static const float levels[3] = {0.0f, 50.0f, 100.0f};
    int a_edge[3], a_glass[3], lv;
    app->see_through = 1;
    app->screen = VT_SCREEN_CHORDS;
    g_w = 1180;
    for (lv = 0; lv < 3; lv++) {
      memset(&in, 0, sizeof(in));
      in.mx = in.my = -100.0f;
      in.time = 50.0 + lv;
      app->transparency = levels[lv];
      vt_app_settle(app);
      cv_begin(&cv, 1180.0f, 780.0f, 1.0f);
      vt_app_frame(app, &cv, &in, 1180.0f, 780.0f);
      memset(&fr, 0, sizeof(fr));
      fr.backdrop_cmds = cv.backdrop_cmds;
      fr.overlay_cmds = cv.overlay_cmds;
      fr.transparent = 1;
      fr.glass_floor = vt_app_glass_floor(app);
      fr.clear = 0;
      VT_CHECK_EQ_INT(vt_gpu_render_offscreen(&gpu, 1180, 780, cv.v, cv.nv, cv.cmds, cv.ncmd, &fr, img), 0);
      a_edge[lv] = img[((size_t)390 * 1180 + 3) * 4 + 3];
      a_glass[lv] = img[((size_t)(VT_UI_PAGE_TOP + 100.0f) * 1180 + 34) * 4 + 3];
      VT_CHECK(count_bright(img, 100, 24, 700, 90) > 60);
      if (shots && *shots) {
        char file[1200];
        snprintf(file, sizeof(file), "%s/transparency-%d.png", shots, (int)levels[lv]);
        write_png(file, img, 1180, 780);
      }
    }
    printf("alpha at 0/50/100 %%: edge %d/%d/%d, card glass %d/%d/%d\n", a_edge[0], a_edge[1],
           a_edge[2], a_glass[0], a_glass[1], a_glass[2]);
    VT_CHECK(a_edge[0] >= 250 && a_glass[0] >= 250);
    VT_CHECK(a_edge[1] < a_edge[0] && a_edge[2] < a_edge[1]);
    VT_CHECK(a_glass[2] < a_glass[0] && a_glass[2] < 250);
    VT_CHECK(a_edge[2] > 90); /* never fully clear */
    app->see_through = 0;
  }
  /* Liquid glass: two boxes 12 px apart melt into one piece (the gap
   * between them turns to glass) only when asked to. Shadows darken what
   * is beneath and fade out with distance. */
  {
    const uint32_t W = 400, H = 200;
    const uint32_t bgc = VT_RGBA(110, 110, 110, 255);
    double gap[2] = {0.0, 0.0}, inside = 0.0, edge = 0.0, away = 0.0, centre = 0.0;
    int pass;
    g_w = W;
    for (pass = 0; pass < 3; pass++) {
      cv_begin(&cv, (float)W, (float)H, 1.0f);
      cv_rect(&cv, 0.0f, 0.0f, (float)W, (float)H, 0.0f, bgc);
      cv_backdrop_end(&cv);
      if (pass < 2)
        cv_glass_merge(&cv, 100.0f, 60.0f, 90.0f, 60.0f, 202.0f, 60.0f, 90.0f, 60.0f, 4.0f,
                       VT_RGBA(255, 255, 255, 140), 0.2f, pass ? 30.0f : 0.0f);
      else
        cv_shadow(&cv, 150.0f, 60.0f, 100.0f, 60.0f, 4.0f, 10.0f, VT_RGBA(0, 0, 0, 220));
      cv_finish(&cv);
      memset(&fr, 0, sizeof(fr));
      fr.backdrop_cmds = cv.backdrop_cmds;
      fr.overlay_cmds = cv.overlay_cmds;
      fr.clear = VT_RGBA(0, 0, 0, 255);
      VT_CHECK_EQ_INT(vt_gpu_render_offscreen(&gpu, W, H, cv.v, cv.nv, cv.cmds, cv.ncmd, &fr, img), 0);
      if (shots && *shots) {
        char file[1200];
        snprintf(file, sizeof(file), "%s/liquid-%d.png", shots, pass);
        write_png(file, img, W, H);
      }
      if (pass < 2) {
        gap[pass] = mean_brightness(img, 194, 80, 198, 100);
        inside = mean_brightness(img, 130, 80, 160, 100);
      } else {
        centre = mean_brightness(img, 190, 85, 210, 95);
        edge = mean_brightness(img, 190, 121, 210, 123);
        away = mean_brightness(img, 190, 170, 210, 180);
      }
    }
    printf("liquid: gap %.0f apart, %.0f melted (glass %.0f); shadow centre %.0f edge %.0f far %.0f\n",
           gap[0], gap[1], inside, centre, edge, away);
    VT_CHECK(gap[0] > 100.0 && gap[0] < 120.0); /* apart: the backdrop shows in the gap */
    VT_CHECK(gap[1] > gap[0] + 15.0);           /* melted: glass bridges it */
    VT_CHECK(inside > gap[0] + 15.0);
    VT_CHECK(centre < 40.0);
    VT_CHECK(edge > centre + 10.0 && edge < away - 10.0); /* soft, not a hard edge */
    VT_CHECK(away > 100.0 && away < 120.0);
  }
  if (gpu.error[0]) fprintf(stderr, "gpu reported: %s\n", gpu.error);
  VT_CHECK(gpu.error[0] == '\0');

  vt_app_shutdown(app);
  free(app);
  free(img);
  cv_free(&cv);
  vt_fonts_free(&fonts);
  vt_gpu_shutdown(&gpu);
  remove(path);
  VT_TEST_MAIN_END();
}
