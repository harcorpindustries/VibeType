/* Check setup without a GPU, window or service: what the service reports
 * (set here as if it had) turns into rows, the two live tests pass and
 * fail as they should, and passing them is remembered. */
#include <stdlib.h>
#include <time.h>

#include "app.h"
#include "canvas.h"
#include "font.h"
#include "sys.h"
#include "vibetype/platform.h"
#include "vt_test.h"

static vt_fonts g_fonts;
static vt_canvas g_cv;
static double g_t = 1.0;

static void frame_in(vt_app *a, const vt_ui_input *in) {
  cv_begin(&g_cv, 1120.0f, 740.0f, 1.0f);
  vt_app_frame(a, &g_cv, in, 1120.0f, 740.0f);
  g_t += 0.05;
}

/* A frame with special keys (UI_KEY_*) and typed text. */
static void frame_with(vt_app *a, unsigned keys, const char *text) {
  vt_ui_input in;
  memset(&in, 0, sizeof(in));
  in.mx = in.my = -100.0f;
  in.time = g_t;
  in.keys = keys;
  for (; text && *text && in.ntext < 32; text++) in.text[in.ntext++] = (uint32_t)(unsigned char)*text;
  frame_in(a, &in);
}

static void frame(vt_app *a) { frame_with(a, 0, NULL); }

static void click(vt_app *a, float x, float y) {
  vt_ui_input in;
  memset(&in, 0, sizeof(in));
  in.mx = x;
  in.my = y;
  in.time = g_t;
  in.mouse_down = in.mouse_pressed = 1;
  frame_in(a, &in);
  memset(&in, 0, sizeof(in));
  in.mx = x;
  in.my = y;
  in.time = g_t;
  in.mouse_released = 1;
  frame_in(a, &in);
}

/* What a running service would have reported. */
static void service(vt_app *a, const char *input_error) {
  a->service_up = 1;
  snprintf(a->state, sizeof(a->state), "running");
  snprintf(a->input_error, sizeof(a->input_error), "%s", input_error);
  a->keys_known = 1;
  a->next_poll = 1e12;   /* nothing real to ask */
  a->next_checks = 1e12;
}

int main(void) {
  static const char *cfg = "[settings]\nwindow_ms = 50\nmin_overlap_ms = 30\n"
                           "[[chord]]\nkeys = \"t+h+;\"\noutput = \"the\"\n";
  char dir[600], path[1200];
  vt_app *a = (vt_app *)calloc(1, sizeof(vt_app));
  int r;

  VT_CHECK_EQ_INT(vt_fonts_build_from(&g_fonts, 1.0f, VT_FONTS_BUILTIN), 0);
  g_cv.fonts = &g_fonts;
#if defined(_WIN32)
  snprintf(dir, sizeof(dir), "%s\\vt-setup-%u", getenv("TEMP") ? getenv("TEMP") : ".",
           (unsigned)time(NULL));
  snprintf(path, sizeof(path), "%s\\chords.toml", dir);
#else
  snprintf(dir, sizeof(dir), "/tmp/vt-setup-%u", (unsigned)time(NULL));
  snprintf(path, sizeof(path), "%s/chords.toml", dir);
#endif
  vt_mkdirs(dir);
  VT_CHECK_EQ_INT(vt_write_file(path, cfg, strlen(cfg)), 0);
  vt_app_init(a, path, "/nonexistent/vibetype-test.sock");
  a->screen = VT_SCREEN_HOME;
  frame(a);
  VT_CHECK(a->n_items > 0);
  VT_CHECK(!a->setup_verified);

  /* No service: only the first row can say anything, and it says no. */
  vt_app_setup(a, 1);
  frame(a);
  VT_CHECK(a->setup_open);
  VT_CHECK_EQ_INT(vt_app_setup_row(a, 0), VT_SETUP_FAIL);
  for (r = 1; r < VT_SETUP_ROWS; r++) VT_CHECK_EQ_INT(vt_app_setup_row(a, r), VT_SETUP_WAIT);
  frame_with(a, UI_KEY_ESCAPE, NULL); /* Escape closes it */
  VT_CHECK(!a->setup_open);

  /* The service runs and can read the keyboard; the live tests wait. */
  service(a, "");
  a->keys = 100;
  a->fired = 7; /* fired before the panel opened: does not count */
  vt_app_setup(a, 1);
  service(a, "");
  VT_CHECK(!vt_app_captures_keys(a)); /* typing goes to the panel's box */
  frame(a);
  VT_CHECK_EQ_INT(vt_app_setup_row(a, 0), VT_SETUP_OK);
  VT_CHECK_EQ_INT(vt_app_setup_row(a, 1), VT_SETUP_OK);
  VT_CHECK_EQ_INT(vt_app_setup_row(a, 2), VT_SETUP_OK);
  VT_CHECK_EQ_INT(vt_app_setup_row(a, 3), VT_SETUP_WAIT);
  VT_CHECK_EQ_INT(vt_app_setup_row(a, 4), VT_SETUP_WAIT);

  /* Typing that never reaches the service fails, once it has had time to say. */
  frame_with(a, 0, "hello");
  VT_CHECK_EQ_INT(a->setup_local, 5);
  VT_CHECK_EQ_STR(a->setup_typed, "hello");
  g_t += 2.0;
  frame(a);
  VT_CHECK_EQ_INT(vt_app_setup_row(a, 3), VT_SETUP_WAIT); /* too little typed to judge */
  frame_with(a, 0, "abc");
  VT_CHECK_EQ_INT(vt_app_setup_row(a, 3), VT_SETUP_WAIT); /* just typed: not reported yet */
  g_t += 2.0;
  frame(a);
  VT_CHECK_EQ_INT(vt_app_setup_row(a, 3), VT_SETUP_FAIL);

  /* Once the service sees the presses, it passes. */
  a->keys = 108;
  frame(a);
  VT_CHECK_EQ_INT(vt_app_setup_row(a, 3), VT_SETUP_OK);
  VT_CHECK(!a->setup_verified); /* the chord is still to come */

  /* A chord fires: everything works, and that is remembered. */
  a->fired = 8;
  frame(a);
  VT_CHECK_EQ_INT(vt_app_setup_row(a, 4), VT_SETUP_OK);
  VT_CHECK(a->setup_verified);

  /* Missing access is a failure; Secure Keyboard Entry is a warning of its own. */
  service(a, "Input Monitoring is off for the VibeType service");
  frame(a);
  VT_CHECK_EQ_INT(vt_app_setup_row(a, 1), VT_SETUP_FAIL);
  VT_CHECK_EQ_INT(vt_app_setup_row(a, 2), VT_SETUP_OK);
  service(a, "Secure Keyboard Entry is on in Terminal");
  frame(a);
  VT_CHECK_EQ_INT(vt_app_setup_row(a, 1), VT_SETUP_OK);
  VT_CHECK_EQ_INT(vt_app_setup_row(a, 2), VT_SETUP_WARN);
  /* the service's own checks count too */
  service(a, "");
  a->n_checks = 2;
  a->checks[0].level = VT_DOCTOR_OK;
  snprintf(a->checks[0].msg, sizeof(a->checks[0].msg), "fine");
  a->checks[1].level = VT_DOCTOR_WARN;
  snprintf(a->checks[1].msg, sizeof(a->checks[1].msg), "kanata is running");
  frame(a);
  VT_CHECK_EQ_INT(vt_app_setup_row(a, 1), VT_SETUP_WARN);
  a->checks[1].level = VT_DOCTOR_FAIL;
  frame(a);
  VT_CHECK_EQ_INT(vt_app_setup_row(a, 1), VT_SETUP_FAIL);
  a->n_checks = 0;
  frame_with(a, UI_KEY_ESCAPE, NULL);
  VT_CHECK(!a->setup_open);

  /* Opening it again starts the tests over. */
  vt_app_setup(a, 1);
  service(a, "");
  frame(a);
  VT_CHECK_EQ_INT(vt_app_setup_row(a, 3), VT_SETUP_WAIT);
  VT_CHECK_EQ_INT(vt_app_setup_row(a, 4), VT_SETUP_WAIT);
  VT_CHECK_EQ_INT(a->setup_local, 0);
  frame_with(a, UI_KEY_ESCAPE, NULL);

  /* The status light opens it, and so does the palette. */
  service(a, "");
  click(a, a->status_box[0] + a->status_box[2] * 0.5f, a->status_box[1] + a->status_box[3] * 0.5f);
  VT_CHECK(a->setup_open);
  frame_with(a, UI_KEY_ESCAPE, NULL);
  VT_CHECK(!a->setup_open);
  frame_with(a, UI_KEY_PALETTE, NULL);
  VT_CHECK(a->palette_open);
  frame_with(a, 0, "check setup");
  frame_with(a, UI_KEY_ENTER, NULL);
  VT_CHECK(!a->palette_open);
  VT_CHECK(a->setup_open);
  frame(a);
  frame_with(a, UI_KEY_ESCAPE, NULL);

  /* Passing is kept across restarts. */
  vt_app_shutdown(a);
  memset(a, 0, sizeof(*a));
  vt_app_init(a, path, "/nonexistent/vibetype-test.sock");
  frame(a);
  VT_CHECK(a->setup_verified);

  vt_app_shutdown(a);
  free(a);
  cv_free(&g_cv);
  vt_fonts_free(&g_fonts);
  remove(path);
  VT_TEST_MAIN_END();
}
