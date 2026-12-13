/* The eased widget values: they follow Harc's spring curve, reach their
 * targets in the token durations, give the same result at any frame rate,
 * follow reduced motion, and stop asking for frames once settled. */
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "ui.h"
#include "vt_test.h"

static vt_ui *fresh(void) {
  vt_ui *u = (vt_ui *)calloc(1, sizeof(vt_ui));
  return u;
}

static void frame(vt_ui *u, double t) {
  vt_ui_input in;
  memset(&in, 0, sizeof(in));
  in.mx = in.my = -100.0f;
  in.time = t;
  ui_begin(u, NULL, &in);
}

/* Value after `seconds` of easing 0 -> 1 at fps frames per second. */
static float run(double fps, double seconds, int *moving_at_end) {
  vt_ui *u = fresh();
  double t = 1.0;
  int k, n = (int)(seconds * fps + 0.5);
  float v = 0.0f;
  frame(u, t);
  ui_anim(u, 7, 0, 0.0f, UI_RATE_IN); /* first sight: starts at its target */
  ui_end(u);
  for (k = 0; k < n; k++) {
    t += 1.0 / fps;
    frame(u, t);
    v = ui_anim(u, 7, 0, 1.0f, UI_RATE_IN);
    ui_end(u);
  }
  *moving_at_end = u->moving;
  free(u);
  return v;
}

int main(void) {
  int mv, i;
  float a30, a60, a144;
  /* The spring curve: cubic-bezier(0.32, 0.72, 0, 1), as CSS draws it. */
  VT_CHECK(ui_ease_spring(0.0f) == 0.0f && ui_ease_spring(1.0f) == 1.0f);
  VT_CHECK(ui_ease_spring(-1.0f) == 0.0f && ui_ease_spring(2.0f) == 1.0f);
  VT_CHECK(fabsf(ui_ease_spring(0.1f) - 0.2698f) < 0.002f);
  VT_CHECK(fabsf(ui_ease_spring(0.25f) - 0.7791f) < 0.002f);
  VT_CHECK(fabsf(ui_ease_spring(0.5f) - 0.9548f) < 0.002f);
  VT_CHECK(fabsf(ui_ease_spring(0.75f) - 0.9923f) < 0.002f);
  {
    float prev = 0.0f;
    for (i = 0; i <= 256; i++) { /* never goes back */
      float v = ui_ease_spring((float)i / 256.0f);
      VT_CHECK(v >= prev - 1e-5f);
      prev = v;
    }
  }
  /* Changes take the token durations: 280 ms, 120 ms when pressed. */
  VT_CHECK(run(60.0, HARC_MOTION_DURATION_BASE_S - 0.02, &mv) < 1.0f && mv);
  VT_CHECK(run(60.0, HARC_MOTION_DURATION_BASE_S + 0.02, &mv) == 1.0f && !mv);
  a30 = run(30.0, 1.0 / 6.0, &mv);
  a60 = run(60.0, 1.0 / 6.0, &mv);
  a144 = run(144.0, 1.0 / 6.0, &mv);
  VT_CHECK(a30 > 0.5f && a30 < 1.0f); /* eased, not jumped */
  VT_CHECK(fabsf(a30 - a60) < 0.01f);
  VT_CHECK(fabsf(a30 - a144) < 0.01f);
  VT_CHECK(mv); /* still moving after a sixth of a second */
  VT_CHECK(run(60.0, 0.5, &mv) == 1.0f);
  VT_CHECK(!mv); /* settled: no more frames needed */

  {
    vt_ui *u = fresh();
    /* A new value starts at its target. */
    frame(u, 1.0);
    VT_CHECK(ui_anim(u, 9, 0, 1.0f, UI_RATE_IN) == 1.0f);
    VT_CHECK(!u->moving);
    ui_end(u);
    /* Advanced once per frame however often it is asked. */
    frame(u, 1.0 + 1.0 / 60.0);
    {
      float x = ui_anim(u, 9, 0, 0.0f, UI_RATE_OUT), y = ui_anim(u, 9, 0, 0.0f, UI_RATE_OUT);
      VT_CHECK(x == y && x < 1.0f && x > 0.0f);
      /* Channels are separate values. */
      VT_CHECK(ui_anim(u, 9, 1, 0.25f, UI_RATE_OUT) == 0.25f);
    }
    ui_end(u);
    /* Less motion: values change at once. */
    u->reduce_motion = 1;
    frame(u, 1.0 + 2.0 / 60.0);
    VT_CHECK(ui_anim(u, 9, 0, 1.0f, UI_RATE_IN) == 1.0f);
    VT_CHECK(!u->moving);
    ui_end(u);
    u->reduce_motion = 0;
    /* Snap (screenshots) lasts one frame. */
    u->snap = 1;
    frame(u, 1.0 + 3.0 / 60.0);
    VT_CHECK(ui_anim(u, 9, 0, 0.0f, UI_RATE_OUT) == 0.0f);
    ui_end(u);
    frame(u, 1.0 + 4.0 / 60.0);
    VT_CHECK(ui_anim(u, 9, 0, 1.0f, UI_RATE_IN) < 1.0f);
    ui_end(u);
    /* A long pause does not jump an animation to its end. */
    frame(u, 100.0);
    VT_CHECK(ui_anim(u, 9, 0, 0.0f, UI_RATE_OUT) > 0.0f);
    ui_end(u);
    /* Many widgets: the table refills without failing. */
    {
      uint32_t id;
      frame(u, 101.0);
      for (id = 1; id < 3 * UI_ANIM_SLOTS; id++) ui_anim(u, id, 0, 1.0f, UI_RATE_IN);
      VT_CHECK(ui_anim(u, 5000, 0, 0.5f, UI_RATE_IN) == 0.5f);
      ui_end(u);
    }
    {
      uint32_t c = ui_fade(VT_RGBA(10, 20, 30, 200), 0.5f);
      VT_CHECK_EQ_INT((int)(c >> 24), 100);
      VT_CHECK_EQ_INT((int)(c & 0xFFFFFFu), (int)(VT_RGBA(10, 20, 30, 0)));
    }
    free(u);
  }
  VT_TEST_MAIN_END();
}
