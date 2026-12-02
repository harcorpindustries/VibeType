/* Small immediate-mode widget layer on top of the canvas. */
#ifndef VT_UI_UI_H
#define VT_UI_UI_H

#include <stddef.h>
#include <stdint.h>

#include "canvas.h"

/* Design tokens, after Tailwind CSS: spacing in 4 px steps (VT_SP(4) is
 * 16 px, Tailwind's "4") and corner radii. VibeType's corners are sharp. */
#define VT_SP(n) ((float)(n) * 4.0f)
#define VT_R_NONE 0.0f /* rounded-none */
#define VT_R_SM 2.0f   /* rounded-sm */
#define VT_R 4.0f      /* rounded */

typedef struct vt_theme {
  uint32_t bg, panel, panel2, border, text, text_dim, accent, accent_text, good, bad,
      warn, key, key_text, key_target, key_down;
  uint32_t glass, glass_hi; /* glass tints (alpha = how much tint) */
} vt_theme;

enum { UI_KEY_BACKSPACE = 1, UI_KEY_ENTER = 2, UI_KEY_TAB = 4, UI_KEY_ESCAPE = 8,
       UI_KEY_LEFT = 16, UI_KEY_RIGHT = 32, UI_KEY_DELETE = 64, UI_KEY_HOME = 128,
       UI_KEY_END = 256 };

typedef struct vt_ui_input {
  float mx, my;
  int mouse_down, mouse_pressed, mouse_released;
  float wheel;
  uint32_t text[32]; /* typed code points this frame */
  int ntext;
  unsigned keys;     /* UI_KEY_* pressed this frame */
  double time;       /* seconds */
} vt_ui_input;

typedef struct vt_ui {
  vt_canvas *cv;
  vt_ui_input in;
  vt_theme th;
  uint32_t hot, active, focus;
  uint32_t focus_next; /* tab order: the field after the focused one */
  int want_tab;
  size_t caret;        /* caret byte offset in the focused field */
} vt_ui;

uint32_t ui_id(const char *s, int n);
void ui_theme_dark(vt_theme *t);
void ui_begin(vt_ui *u, vt_canvas *cv, const vt_ui_input *in);
void ui_end(vt_ui *u);

int ui_hover(const vt_ui *u, float x, float y, float w, float h);
int ui_button(vt_ui *u, uint32_t id, float x, float y, float w, float h, const char *label,
              int primary);
/* Single-line UTF-8 editor. Returns 1 when Enter was pressed. */
int ui_text_field(vt_ui *u, uint32_t id, float x, float y, float w, float h, char *buf,
                  size_t cap, const char *placeholder, int mono);
int ui_toggle(vt_ui *u, uint32_t id, float x, float y, int *value, const char *label);
/* Returns 1 while the value changes. */
int ui_slider(vt_ui *u, uint32_t id, float x, float y, float w, float *value, float min,
              float max);
int ui_tab(vt_ui *u, uint32_t id, float x, float y, float w, float h, const char *label,
           int selected);
void ui_badge(vt_ui *u, float x, float y, const char *label, uint32_t bg, uint32_t fg);

/* On-screen keyboard (US layout). target/down: 256-bit key sets. */
void ui_keyboard(vt_ui *u, float x, float y, float unit, const uint64_t target[4],
                 const uint64_t down[4]);
/* The practice keyboard with a finger guide: target keys in the colour of
 * the finger that presses them (fingers[key], from vt_finger_plan) with its
 * name, and a thin strip on every other key for its home finger. */
void ui_keyboard_guide(vt_ui *u, float x, float y, float unit, const uint64_t target[4],
                       const uint64_t down[4], const int8_t fingers[256]);
/* The colour for a finger (VT_FINGER_*); the same finger of both hands
 * shares it. */
uint32_t ui_finger_color(int finger);
float ui_keyboard_width(float unit);
/* Keyboard coloured by how often each key was pressed. */
void ui_keyboard_heat(vt_ui *u, float x, float y, float unit, const uint64_t counts[256]);
/* Linear blend of two RGBA colours. */
uint32_t ui_mix(uint32_t a, uint32_t b, float t);

#endif
