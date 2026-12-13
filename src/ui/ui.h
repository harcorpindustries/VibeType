/* Small immediate-mode widget layer on top of the canvas. */
#ifndef VT_UI_UI_H
#define VT_UI_UI_H

#include <stddef.h>
#include <stdint.h>

#include "canvas.h"
#include "harc_tokens.h"
#include "icons.h"

/* Spacing on Harc Design's 4 px grid (VT_SP(4) is 16 px, the token
 * space.4) and its corner radii (design/tokens.json). */
#define VT_SP(n) ((float)(n) * 4.0f)
#define VT_R_NONE 0.0f            /* square */
#define VT_R_SM HARC_RADIUS_BTN   /* controls: 10 */
#define VT_R HARC_RADIUS_LG       /* cards and panels: 12 */

/* Harc Design's colours (design/tokens.json). No borders: space and the
 * two surface levels separate things. */
typedef struct vt_theme {
  uint32_t bg, panel, panel2, text, text_dim, text_3, accent, accent_text, good, bad, bad_fill,
      warn, key, key_text, key_target, key_down;
  uint32_t glass, glass_hi, glass_press; /* lens fills: normal, hover/strong, pressed */
} vt_theme;

enum { UI_KEY_BACKSPACE = 1, UI_KEY_ENTER = 2, UI_KEY_TAB = 4, UI_KEY_ESCAPE = 8,
       UI_KEY_LEFT = 16, UI_KEY_RIGHT = 32, UI_KEY_DELETE = 64, UI_KEY_HOME = 128,
       UI_KEY_END = 256, UI_KEY_UP = 512, UI_KEY_DOWN = 1024,
       UI_KEY_PALETTE = 2048 /* Cmd+K / Ctrl+K */, UI_KEY_UNDO = 4096 /* Cmd+Z / Ctrl+Z */ };

typedef struct vt_ui_input {
  float mx, my;
  int mouse_down, mouse_pressed, mouse_released;
  float wheel;
  uint32_t text[32]; /* typed code points this frame */
  int ntext;
  unsigned keys;     /* UI_KEY_* pressed this frame */
  double time;       /* seconds */
} vt_ui_input;

/* Mouse cursor a widget asks for while hovered. */
enum { UI_CURSOR_ARROW, UI_CURSOR_HAND, UI_CURSOR_TEXT };

/* Eased per-widget values (hover, press, focus, ...), keyed by id. */
#define UI_ANIM_SLOTS 512
typedef struct ui_anim_slot {
  uint32_t key;
  uint32_t frame; /* last frame it was advanced */
  float v;        /* the value now */
  float from, to; /* the current change */
  float t;        /* seconds into it */
} ui_anim_slot;

typedef struct vt_ui {
  vt_canvas *cv;
  vt_ui_input in;
  vt_theme th;
  uint32_t hot, active, focus;
  uint32_t focus_next; /* tab order: the field after the focused one */
  int want_tab;
  size_t caret;        /* caret byte offset in the focused field */
  int cursor;          /* UI_CURSOR_* wanted this frame */
  /* animation */
  ui_anim_slot anim[UI_ANIM_SLOTS];
  uint32_t frame;
  double last_time;
  float dt;            /* seconds since the previous frame */
  int moving;          /* some eased value has not reached its target */
  int reduce_motion;   /* values jump to their targets (still visible) */
  int snap;            /* this frame only: jump to targets (screenshots) */
  /* keys that just fired a chord: they flash and ripple on the keyboard */
  uint64_t burst[4];
  double burst_t;
  /* a practice miss: keys that should not have been pressed (red) and keys
   * that were missing or came late (amber), shown for a moment from mark_t */
  uint64_t mark_bad[4], mark_late[4];
  double mark_t;
} vt_ui;

uint32_t ui_id(const char *s, int n);
void ui_theme_dark(vt_theme *t);
void ui_begin(vt_ui *u, vt_canvas *cv, const vt_ui_input *in);
void ui_end(vt_ui *u);

int ui_hover(const vt_ui *u, float x, float y, float w, float h);
/* Eases a value towards target (0..1 usually) at rate per second
 * (about 4.6/rate seconds to get there), the same at any frame rate. A
 * value seen for the first time starts at its target. channel tells apart
 * several values of one widget. */
float ui_anim(vt_ui *u, uint32_t id, int channel, float target, float rate);
/* Rates: hover in and out, press. */
/* How fast a value changes. Every change follows Harc's spring curve
 * (motion.ease.spring); the rate picks its length: UI_RATE_PRESS and up
 * take motion.duration.quick (120 ms), rates under UI_RATE_SLOW take twice
 * motion.duration.base, and the rest take motion.duration.base (280 ms). */
#define UI_RATE_IN 30.0f
#define UI_RATE_OUT 20.0f
#define UI_RATE_PRESS 60.0f
#define UI_RATE_SLOW 10.0f

/* Harc's spring easing, cubic-bezier(0.32, 0.72, 0, 1): 0 at 0, 1 at 1. */
float ui_ease_spring(float p);
float ui_hover_anim(vt_ui *u, uint32_t id, int hover);

/* Harc's focus ring around a box: 3 px of white at 70%, 2 px outside the
 * box, its corners following the box's (focus.* tokens). amount 0..1 fades
 * it in and out. */
void ui_focus_ring(vt_ui *u, float x, float y, float w, float h, float radius, float amount);

/* Harc's lens shadow under a box (material.shadow.lens: two layers). */
void ui_lens_shadow(vt_ui *u, float x, float y, float w, float h, float radius, float amount);
/* Harc's flat icon button (inside a container): transparent until hovered
 * or pressed. icon: a VT_ICON_* code point (icons.h). It shows fully only
 * while reveal (0..1, e.g. its row's hover) is up; danger turns it red
 * while hovered. */
int ui_icon_button(vt_ui *u, uint32_t id, float x, float y, float w, float h, uint32_t icon,
                   float reveal, int danger);
/* colour with its alpha scaled by f */
uint32_t ui_fade(uint32_t c, float f);
/* Harc's buttons. primary: the one filled button of a view (white, black
 * label). Otherwise a lens button: the material, stronger on hover and
 * press. Both shrink to 96% while pressed. */
int ui_button(vt_ui *u, uint32_t id, float x, float y, float w, float h, const char *label,
              int primary);
/* Single-line UTF-8 editor. Returns 1 when Enter was pressed. */
int ui_text_field(vt_ui *u, uint32_t id, float x, float y, float w, float h, char *buf,
                  size_t cap, const char *placeholder, int mono);
/* Harc's switch, 51 x 31, no border and no rim, with its label after it,
 * centred on a 22 px row starting at y. Returns 1 when *value changes. */
int ui_toggle(vt_ui *u, uint32_t id, float x, float y, int *value, const char *label);
/* Returns 1 while the value changes. */
int ui_slider(vt_ui *u, uint32_t id, float x, float y, float w, float *value, float min,
              float max);
/* A sidebar tab; its label starts 44 px in (room for an icon the caller
 * draws) and fades with label_alpha (0 when the sidebar is collapsed). */
int ui_tab(vt_ui *u, uint32_t id, float x, float y, float w, float h, const char *label,
           int selected, float label_alpha);
/* Harc's segmented control: n choices on a lens track; the selected one
 * sits on a stronger thumb that slides to it. Returns 1 when *selected
 * changes. */
int ui_segmented(vt_ui *u, uint32_t id, float x, float y, float w, float h,
                 const char *const *labels, int n, int *selected);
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
