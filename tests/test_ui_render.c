/* Renders every screen of the UI offscreen through wgpu, checks pixels and
 * writes PNG screenshots (VT_UI_SHOTS=dir). Exits 77 (skipped) when no
 * graphics adapter is available, unless VT_UI_REQUIRED is set. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "app.h"

static int gpu_conflicts(void *ctx, const vt_corpus *c, const uint64_t *m, uint32_t n,
                         vt_conflict *out) {
  return vt_conflict_gpu((vt_gpu *)ctx, c, m, n, out);
}
#include "canvas.h"
#include "conflict_gpu.h"
#include "font.h"
#include "gpu.h"
#include "sys.h"
#include "vt_test.h"

#define W 1120u
#define H 740u

/* ---- minimal PNG writer (stored deflate blocks) ---------------------- */
static uint32_t crc_table[256];
static void crc_init(void) {
  uint32_t n, c;
  int k;
  for (n = 0; n < 256; n++) {
    c = n;
    for (k = 0; k < 8; k++) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
    crc_table[n] = c;
  }
}
static uint32_t crc(const uint8_t *b, size_t n, uint32_t c) {
  size_t i;
  for (i = 0; i < n; i++) c = crc_table[(c ^ b[i]) & 0xFF] ^ (c >> 8);
  return c;
}
static void be32(uint8_t *p, uint32_t v) {
  p[0] = (uint8_t)(v >> 24);
  p[1] = (uint8_t)(v >> 16);
  p[2] = (uint8_t)(v >> 8);
  p[3] = (uint8_t)v;
}
static void chunk(FILE *f, const char *type, const uint8_t *data, uint32_t len) {
  uint8_t hdr[8], tail[4];
  uint32_t c;
  be32(hdr, len);
  memcpy(hdr + 4, type, 4);
  fwrite(hdr, 1, 8, f);
  if (len) fwrite(data, 1, len, f);
  c = crc(hdr + 4, 4, 0xFFFFFFFFu);
  c = crc(data, len, c) ^ 0xFFFFFFFFu;
  be32(tail, c);
  fwrite(tail, 1, 4, f);
}
static int write_png(const char *path, const uint8_t *rgba, uint32_t w, uint32_t h) {
  size_t raw_len = (size_t)(w * 4 + 1) * h, i, nblocks = (raw_len + 65534) / 65535;
  size_t z_len = 2 + raw_len + nblocks * 5 + 4, zp = 0;
  uint8_t *raw = (uint8_t *)malloc(raw_len), *z = (uint8_t *)malloc(z_len), ihdr[13];
  uint32_t a = 1, b = 0, y;
  FILE *f;
  if (!raw || !z) return -1;
  for (y = 0; y < h; y++) {
    raw[(size_t)y * (w * 4 + 1)] = 0;
    memcpy(raw + (size_t)y * (w * 4 + 1) + 1, rgba + (size_t)y * w * 4, (size_t)w * 4);
  }
  z[zp++] = 0x78;
  z[zp++] = 0x01;
  for (i = 0; i < raw_len; i += 65535) {
    size_t n = raw_len - i < 65535 ? raw_len - i : 65535;
    z[zp++] = (uint8_t)(i + n == raw_len ? 1 : 0);
    z[zp++] = (uint8_t)(n & 0xFF);
    z[zp++] = (uint8_t)(n >> 8);
    z[zp++] = (uint8_t)(~n & 0xFF);
    z[zp++] = (uint8_t)((~n >> 8) & 0xFF);
    memcpy(z + zp, raw + i, n);
    zp += n;
  }
  for (i = 0; i < raw_len; i++) {
    a = (a + raw[i]) % 65521u;
    b = (b + a) % 65521u;
  }
  be32(z + zp, (b << 16) | a);
  zp += 4;
  f = vt_fopen(path, "wb");
  if (!f) return -1;
  fwrite("\x89PNG\r\n\x1a\n", 1, 8, f);
  be32(ihdr, w);
  be32(ihdr + 4, h);
  ihdr[8] = 8;
  ihdr[9] = 6;
  ihdr[10] = ihdr[11] = ihdr[12] = 0;
  chunk(f, "IHDR", ihdr, 13);
  chunk(f, "IDAT", z, (uint32_t)zp);
  chunk(f, "IEND", NULL, 0);
  fclose(f);
  free(raw);
  free(z);
  return 0;
}

/* ---- checks ---------------------------------------------------------- */
static uint32_t px(const uint8_t *img, uint32_t x, uint32_t y) {
  const uint8_t *p = img + ((size_t)y * W + x) * 4;
  return VT_RGBA(p[0], p[1], p[2], 255);
}
static int near(uint32_t a, uint32_t b) {
  int i;
  for (i = 0; i < 3; i++) {
    int ca = (int)((a >> (8 * i)) & 0xFF), cb = (int)((b >> (8 * i)) & 0xFF);
    if (ca - cb > 6 || cb - ca > 6) return 0;
  }
  return 1;
}
static size_t count_color(const uint8_t *img, uint32_t x0, uint32_t y0, uint32_t x1,
                          uint32_t y1, uint32_t color) {
  uint32_t x, y;
  size_t n = 0;
  for (y = y0; y < y1; y++)
    for (x = x0; x < x1; x++)
      if (near(px(img, x, y), color)) n++;
  return n;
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
  int s;

  crc_init();
  memset(&fonts, 0, sizeof(fonts));
  memset(&cv, 0, sizeof(cv));
  if (vt_gpu_init(&gpu, NULL, err, sizeof(err)) != 0) {
    fprintf(stderr, "skipping: %s\n", err);
    return (req && *req) ? 1 : 77;
  }
  printf("adapter: %s\n", gpu.adapter_name);
  VT_CHECK_EQ_INT(vt_fonts_build(&fonts, 1.0f), 0);
  vt_gpu_set_atlas(&gpu, fonts.atlas, fonts.aw, fonts.ah);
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
  img = (uint8_t *)malloc((size_t)W * H * 4);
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

  for (s = 0; s < VT_SCREEN_COUNT; s++) {
    static const char *const names[] = {"chords", "practice", "speed", "settings"};
    memset(&in, 0, sizeof(in));
    in.mx = in.my = -100.0f;
    in.time = 10.0;
    app->screen = s;
    cv_begin(&cv, (float)W, (float)H, 1.0f);
    vt_app_frame(app, &cv, &in, (float)W, (float)H);
    VT_CHECK(cv.nv > 100);
    VT_CHECK_EQ_INT(vt_gpu_render_offscreen(&gpu, W, H, cv.v, cv.nv, cv.cmds, cv.ncmd,
                                            app->ui.th.bg, img), 0);
    if (shots && *shots) {
      char file[1200];
      vt_mkdirs(shots);
      snprintf(file, sizeof(file), "%s/%d-%s.png", shots, s + 1, names[s]);
      write_png(file, img, W, H);
    }
    /* Sidebar and page background have the theme colours. */
    VT_CHECK(near(px(img, 5, 400), app->ui.th.panel));
    VT_CHECK(near(px(img, W - 5, H - 5), app->ui.th.bg));
    /* The selected tab has its accent bar; the title is drawn. */
    VT_CHECK(count_color(img, 12, (uint32_t)(84 + s * 44), 16, (uint32_t)(84 + s * 44 + 38),
                         app->ui.th.accent) > 10);
    VT_CHECK(count_bright(img, 242, 32, 600, 70) > 150);
    if (s == VT_SCREEN_PRACTICE)
      VT_CHECK(count_color(img, 242, 260, W - 30, 520, app->ui.th.key_target) > 3000);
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
