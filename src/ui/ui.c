#include "ui.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "vibetype/fingers.h"
#include "vibetype/keys.h"

uint32_t ui_id(const char *s, int n) {
  uint32_t h = 2166136261u ^ (uint32_t)n;
  while (*s) {
    h ^= (unsigned char)*s++;
    h *= 16777619u;
  }
  return h ? h : 1;
}

void ui_theme_dark(vt_theme *t) {
  /* Harc Design (design/tokens.json): two surface levels on a near-black
   * page, white as the one accent, status colours for status only. The
   * contrast of every pair is checked by tools/gen_tokens.py. */
  t->bg = HARC_COLOR_BG;
  t->panel = HARC_COLOR_SURFACE;
  t->panel2 = HARC_COLOR_SURFACE_2;
  t->text = HARC_COLOR_LABEL;
  t->text_dim = HARC_COLOR_LABEL_2;
  t->text_3 = HARC_COLOR_LABEL_3;
  t->accent = HARC_COLOR_TINT;
  t->accent_text = HARC_COLOR_ON_TINT;
  t->good = HARC_COLOR_GREEN;
  t->bad = HARC_COLOR_RED;
  t->bad_fill = HARC_COLOR_RED_FILL;
  t->warn = HARC_COLOR_ORANGE;
  t->key = HARC_COLOR_SURFACE_2;
  t->key_text = HARC_COLOR_LABEL_2;
  t->key_target = HARC_COLOR_TINT;
  t->key_down = HARC_COLOR_BLUE;
  t->glass = HARC_MATERIAL_LENS_FILL;
  t->glass_hi = HARC_MATERIAL_LENS_FILL_STRONG;
  t->glass_press = HARC_MATERIAL_LENS_FILL_PRESS;
}

void ui_begin(vt_ui *u, vt_canvas *cv, const vt_ui_input *in) {
  double dt = u->frame ? in->time - u->last_time : 1.0 / 60.0;
  int i;
  u->cv = cv;
  u->in = *in;
  u->hot = 0;
  u->flat = 0;
  u->cursor = UI_CURSOR_ARROW;
  if (in->mouse_pressed) { /* clicking elsewhere drops focus; a click is not keyboard focus */
    u->focus = 0;
    u->focus_visible = 0;
  }
  /* Last frame's controls, in the order they were drawn, are the Tab
   * order; then this frame starts afresh. */
  u->norder = 0;
  for (i = 0; i < u->nnodes; i++)
    if ((u->nodes[i].flags & UI_NODE_FOCUSABLE) && !(u->nodes[i].flags & UI_NODE_HIDDEN))
      u->order[u->norder++] = u->nodes[i].id;
  u->nnodes = 0;
  u->dropped = 0;
  u->inert = 0;
  u->at_click = 0;
  /* a screen reader's request */
  if (u->at.kind == UI_AT_FOCUS || u->at.kind == UI_AT_CLICK) {
    u->focus = u->at.id;
    u->focus_visible = 1;
    if (u->at.kind == UI_AT_CLICK) u->at_click = u->at.id;
  }
  /* Tab and Shift+Tab: the next or previous control */
  if ((u->in.keys & (UI_KEY_TAB | UI_KEY_BACKTAB)) && u->norder > 0) {
    int at = -1, n = u->norder;
    for (i = 0; i < n; i++)
      if (u->order[i] == u->focus) at = i;
    if (u->in.keys & UI_KEY_BACKTAB) at = at < 0 ? n - 1 : (at + n - 1) % n;
    else at = at < 0 ? 0 : (at + 1) % n;
    u->focus = u->order[at];
    u->focus_visible = 1;
    u->in.keys &= ~(unsigned)(UI_KEY_TAB | UI_KEY_BACKTAB);
  }
  if ((u->in.keys & UI_KEY_ESCAPE) && u->focus && u->focus_visible) {
    u->focus = 0; /* back to the page (typing on Practice and the speed test) */
    u->focus_visible = 0;
    /* the key stays: an open panel closes on the same press */
  }
  /* Space presses the focused control (a text field types it instead) */
  if (u->focus && u->focus_visible && u->focus_role != UI_ROLE_TEXT_FIELD) {
    int k, j = 0;
    for (k = 0; k < u->in.ntext; k++) {
      if (u->in.text[k] == ' ') u->in.keys |= UI_KEY_SPACE;
      else u->in.text[j++] = u->in.text[k];
    }
    u->in.ntext = j;
  }
  /* A long pause (window in the background) does not jump animations
   * further than a tenth of a second. */
  if (dt < 0.0) dt = 0.0;
  if (dt > 0.1) dt = 0.1;
  u->dt = (float)dt;
  u->last_time = in->time;
  u->frame++;
  if (u->frame == 0) u->frame = 1;
  u->moving = 0;
}

void ui_end(vt_ui *u) {
  if (!u->in.mouse_down) u->active = 0;
  u->snap = 0;
  u->at.kind = UI_AT_NONE;
  /* a focused control that is gone (another page) gives focus back */
  if (u->focus && !ui_node_find(u, u->focus)) {
    u->focus = 0;
    u->focus_visible = 0;
  }
}

ui_node *ui_node_add(vt_ui *u, uint32_t id, int role, float x, float y, float w, float h,
                     const char *name) {
  ui_node *n;
  if (u->nnodes >= UI_NODES) {
    u->dropped++;
    return NULL;
  }
  n = &u->nodes[u->nnodes++];
  memset(n, 0, sizeof(*n));
  n->id = id;
  n->role = (uint8_t)role;
  n->x = x;
  n->y = y;
  n->w = w;
  n->h = h;
  if (name) (void)snprintf(n->name, sizeof(n->name), "%s", name);
  if (u->inert) {
    n->flags |= UI_NODE_HIDDEN;
    if (id && id == u->focus) { /* behind a panel now: the panel takes the keyboard */
      u->focus = 0;
      u->focus_visible = 0;
    }
  } else if (role >= UI_ROLE_BUTTON && id) {
    n->flags |= UI_NODE_FOCUSABLE;
  }
  if (id && id == u->focus) {
    u->focus_box[0] = x;
    u->focus_box[1] = y;
    u->focus_box[2] = w;
    u->focus_box[3] = h;
    u->focus_role = role;
  }
  return n;
}

void ui_text_node(vt_ui *u, int font, float x, float y, const char *text) {
  const vt_font *f;
  if (!text || !text[0] || font < 0 || font >= VT_FONT_COUNT) return;
  f = &u->cv->fonts->f[font];
  (void)ui_node_add(u, 0,
                    font == VT_FONT_HEAD || font == VT_FONT_TITLE ? UI_ROLE_HEADING : UI_ROLE_TEXT,
                    x, y, vt_text_width(u->cv->fonts, font, text), f->ascent + f->descent, text);
}

ui_node *ui_node_find(vt_ui *u, uint32_t id) {
  int i;
  if (!id) return NULL;
  for (i = u->nnodes - 1; i >= 0; i--)
    if (u->nodes[i].id == id) return &u->nodes[i];
  return NULL;
}

void ui_describe(vt_ui *u, uint32_t id, const char *name, const char *value) {
  ui_node *n = ui_node_find(u, id);
  if (!n) return;
  if (name) (void)snprintf(n->name, sizeof(n->name), "%s", name);
  if (value) (void)snprintf(n->value, sizeof(n->value), "%s", value);
}

int ui_keyboard_focus(const vt_ui *u, uint32_t id) {
  return id && u->focus == id && u->focus_visible && !u->inert;
}

int ui_activated(vt_ui *u, uint32_t id) {
  if (u->inert || !id) return 0;
  if (u->at_click == id) return 1;
  return ui_keyboard_focus(u, id) && (u->in.keys & (UI_KEY_ENTER | UI_KEY_SPACE)) != 0;
}

/* The keyboard's ring, on the one control it is on. Not animated: a
 * channel per control would crowd the animation table. */
static void control_ring(vt_ui *u, uint32_t id, float x, float y, float w, float h, float r) {
  if (ui_keyboard_focus(u, id)) {
    int pl = u->cv->layer;
    cv_layer(u->cv, 1); /* over everything around it */
    ui_focus_ring(u, x, y, w, h, r, 1.0f);
    cv_layer(u->cv, pl);
  }
}

int ui_control(vt_ui *u, uint32_t id, int role, float x, float y, float w, float h,
               const char *name, float radius) {
  int hover = ui_hover(u, x, y, w, h), clicked = 0;
  if (hover) {
    u->hot = id;
    u->cursor = UI_CURSOR_HAND;
  }
  if (hover && u->in.mouse_pressed) u->active = id;
  if (u->active == id && u->in.mouse_released && hover) clicked = 1;
  if (ui_activated(u, id)) clicked = 1;
  (void)ui_node_add(u, id, role, x, y, w, h, name);
  control_ring(u, id, x, y, w, h, radius);
  return clicked;
}

int ui_hover(const vt_ui *u, float x, float y, float w, float h) {
  return u->in.mx >= x && u->in.mx < x + w && u->in.my >= y && u->in.my < y + h;
}

float ui_anim(vt_ui *u, uint32_t id, int channel, float target, float rate) {
  uint32_t key = (id * 2654435761u) ^ ((uint32_t)channel * 0x9E3779B9u), i, n;
  ui_anim_slot *s = NULL;
  if (key == 0) key = 1;
  /* Open addressing; when the table is full it starts over (values then
   * simply begin at their targets again). */
  for (n = 0, i = key % UI_ANIM_SLOTS; n < UI_ANIM_SLOTS; n++, i = (i + 1) % UI_ANIM_SLOTS) {
    if (u->anim[i].key == key || u->anim[i].key == 0) {
      s = &u->anim[i];
      break;
    }
  }
  if (!s) {
    memset(u->anim, 0, sizeof(u->anim));
    s = &u->anim[key % UI_ANIM_SLOTS];
  }
  if (s->key != key) {
    s->key = key;
    s->frame = u->frame;
    s->v = s->from = s->to = target;
    s->t = 0.0f;
    return target;
  }
  if (s->frame == u->frame) return s->v; /* already advanced this frame */
  s->frame = u->frame;
  if (target != s->to) { /* a new change starts from where the value is now */
    s->from = s->v;
    s->to = target;
    s->t = 0.0f;
  }
  if (u->reduce_motion || u->snap || rate <= 0.0f) {
    s->v = s->from = target;
  } else {
    float dur = rate >= UI_RATE_PRESS ? HARC_MOTION_DURATION_QUICK_S
                : rate < UI_RATE_SLOW ? 2.0f * HARC_MOTION_DURATION_BASE_S
                                      : HARC_MOTION_DURATION_BASE_S;
    s->t += (float)u->dt;
    if (s->t >= dur) s->v = s->from = target;
    else s->v = s->from + (target - s->from) * ui_ease_spring(s->t / dur);
  }
  if (s->v != target) u->moving = 1;
  return s->v;
}

/* A cubic Bezier from (0,0) to (1,1) with control points (x1,y1) and
 * (x2,y2): find the curve parameter whose x is p, then return its y. */
static float bezier_axis(float a, float b, float t) {
  float mt = 1.0f - t;
  return 3.0f * mt * mt * t * a + 3.0f * mt * t * t * b + t * t * t;
}

float ui_ease_spring(float p) {
  const float x1 = HARC_MOTION_EASE_SPRING_X1, y1 = HARC_MOTION_EASE_SPRING_Y1;
  const float x2 = HARC_MOTION_EASE_SPRING_X2, y2 = HARC_MOTION_EASE_SPRING_Y2;
  float lo = 0.0f, hi = 1.0f, t = p;
  int i;
  if (p <= 0.0f) return 0.0f;
  if (p >= 1.0f) return 1.0f;
  for (i = 0; i < 24; i++) { /* x(t) only grows: bisection is exact enough */
    float x = bezier_axis(x1, x2, t);
    if (fabsf(x - p) < 1e-5f) break;
    if (x < p) lo = t;
    else hi = t;
    t = 0.5f * (lo + hi);
  }
  return bezier_axis(y1, y2, t);
}

void ui_focus_ring(vt_ui *u, float x, float y, float w, float h, float radius, float amount) {
  const float o = HARC_FOCUS_OFFSET + HARC_FOCUS_WIDTH;
  if (amount <= 0.0f) return;
  cv_frame(u->cv, x - o, y - o, w + 2.0f * o, h + 2.0f * o, radius + o, HARC_FOCUS_WIDTH,
           ui_fade(HARC_COLOR_FOCUS, amount));
}

/* One CSS box-shadow layer: offset, spread (grows or shrinks the box) and
 * blur. The blur is a Gaussian of half the CSS blur radius; the shader's
 * soft edge covers about the same width. */
static void shadow_layer(vt_ui *u, float x, float y, float w, float h, float radius, float ox,
                         float oy, float blur, float spread, uint32_t color) {
  float r = radius + spread;
  if (r < 0.0f) r = 0.0f;
  cv_shadow(u->cv, x + ox - spread, y + oy - spread, w + 2.0f * spread, h + 2.0f * spread, r,
            0.5f * blur, color);
}

void ui_lens_shadow(vt_ui *u, float x, float y, float w, float h, float radius, float amount) {
  if (amount <= 0.0f) return;
  shadow_layer(u, x, y, w, h, radius, HARC_MATERIAL_SHADOW_LENS_0_OFFSETX,
               HARC_MATERIAL_SHADOW_LENS_0_OFFSETY, HARC_MATERIAL_SHADOW_LENS_0_BLUR,
               HARC_MATERIAL_SHADOW_LENS_0_SPREAD,
               ui_fade(HARC_MATERIAL_SHADOW_LENS_0_COLOR, amount));
  shadow_layer(u, x, y, w, h, radius, HARC_MATERIAL_SHADOW_LENS_1_OFFSETX,
               HARC_MATERIAL_SHADOW_LENS_1_OFFSETY, HARC_MATERIAL_SHADOW_LENS_1_BLUR,
               HARC_MATERIAL_SHADOW_LENS_1_SPREAD,
               ui_fade(HARC_MATERIAL_SHADOW_LENS_1_COLOR, amount));
}

float ui_hover_anim(vt_ui *u, uint32_t id, int hover) {
  return ui_anim(u, id, 0, hover ? 1.0f : 0.0f, hover ? UI_RATE_IN : UI_RATE_OUT);
}

static float press_anim(vt_ui *u, uint32_t id) {
  int down = u->active == id && u->in.mouse_down;
  return ui_anim(u, id, 1, down ? 1.0f : 0.0f, down ? UI_RATE_PRESS : UI_RATE_OUT);
}

uint32_t ui_fade(uint32_t c, float f) {
  float a = (float)(c >> 24) * (f < 0.0f ? 0.0f : f > 1.0f ? 1.0f : f);
  return (c & 0x00FFFFFFu) | ((uint32_t)(a + 0.5f) << 24);
}

/* How far a pressed control has shrunk: 1 at rest, 0.96 held down. */
static float press_scale(float pr) { return 1.0f - (1.0f - HARC_COMPONENT_PRESS_SCALE) * pr; }

/* The shadow under a switch or slider thumb (material.shadow.thumb). */
static void thumb_shadow(vt_ui *u, float x, float y, float w, float h, float radius) {
  shadow_layer(u, x, y, w, h, radius, HARC_MATERIAL_SHADOW_THUMB_0_OFFSETX,
               HARC_MATERIAL_SHADOW_THUMB_0_OFFSETY, HARC_MATERIAL_SHADOW_THUMB_0_BLUR,
               HARC_MATERIAL_SHADOW_THUMB_0_SPREAD, HARC_MATERIAL_SHADOW_THUMB_0_COLOR);
  shadow_layer(u, x, y, w, h, radius, HARC_MATERIAL_SHADOW_THUMB_1_OFFSETX,
               HARC_MATERIAL_SHADOW_THUMB_1_OFFSETY, HARC_MATERIAL_SHADOW_THUMB_1_BLUR,
               HARC_MATERIAL_SHADOW_THUMB_1_SPREAD, HARC_MATERIAL_SHADOW_THUMB_1_COLOR);
}

int ui_button(vt_ui *u, uint32_t id, float x, float y, float w, float h, const char *label,
              int primary) {
  int hover = ui_hover(u, x, y, w, h), clicked = 0;
  float hv, pr, s, bw, bh, bx, by, r;
  if (hover) {
    u->hot = id;
    u->cursor = UI_CURSOR_HAND;
  }
  if (hover && u->in.mouse_pressed) u->active = id;
  if (u->active == id && u->in.mouse_released && hover) clicked = 1;
  if (ui_activated(u, id)) clicked = 1;
  hv = ui_hover_anim(u, id, hover);
  pr = press_anim(u, id);
  s = press_scale(pr);
  bw = w * s;
  bh = h * s;
  bx = x + (w - bw) * 0.5f;
  by = y + (h - bh) * 0.5f;
  r = h >= HARC_SIZE_TAP ? HARC_RADIUS_BTN : HARC_RADIUS_BTN_SM;
  (void)ui_node_add(u, id, UI_ROLE_BUTTON, x, y, w, h, label);
  control_ring(u, id, x, y, w, h, r);
  if (primary) {
    /* Filled: stays filled when hovered or pressed; it only dims. */
    cv_rect(u->cv, bx, by, bw, bh, r,
            ui_mix(u->th.accent, HARC_COLOR_ON_TINT, 0.08f * hv + 0.06f * pr));
    cv_text_center(u->cv, VT_FONT_BUTTON, x, y, w, h, label, u->th.accent_text);
    return clicked;
  }
  /* Lens: the material, stronger on hover, strongest while pressed. */
  cv_layer(u->cv, 1);
  ui_lens_shadow(u, bx, by, bw, bh, r, 1.0f);
  if (u->flat) {
    cv_rect(u->cv, bx, by, bw, bh, r,
            ui_mix(ui_mix(u->th.glass, u->th.glass_hi, hv), u->th.glass_press, pr));
    cv_rim(u->cv, bx, by, bw, bh, r, HARC_MATERIAL_RIM_EDGE);
  } else
    cv_glass(u->cv, bx, by, bw, bh, r,
             ui_mix(ui_mix(u->th.glass, u->th.glass_hi, hv), u->th.glass_press, pr));
  cv_text_center(u->cv, VT_FONT_BUTTON, x, y, w, h, label, u->th.text);
  cv_layer(u->cv, 0);
  return clicked;
}

int ui_icon_button(vt_ui *u, uint32_t id, float x, float y, float w, float h, uint32_t icon,
                   const char *name, float reveal, int danger) {
  int hover = ui_hover(u, x, y, w, h), clicked = 0;
  float hv, pr, show, s, bw, bh;
  uint32_t fg;
  if (hover) {
    u->hot = id;
    u->cursor = UI_CURSOR_HAND;
  }
  if (hover && u->in.mouse_pressed) u->active = id;
  if (u->active == id && u->in.mouse_released && hover) clicked = 1;
  if (ui_activated(u, id)) clicked = 1;
  (void)ui_node_add(u, id, UI_ROLE_BUTTON, x, y, w, h, name);
  control_ring(u, id, x, y, w, h, HARC_RADIUS_BTN_SM);
  if (ui_keyboard_focus(u, id)) reveal = 1.0f; /* shown in full while focused */
  hv = ui_hover_anim(u, id, hover);
  pr = press_anim(u, id);
  show = 0.4f + 0.6f * (reveal > hv ? reveal : hv);
  s = press_scale(pr);
  bw = w * s;
  bh = h * s;
  /* Flat: transparent until hovered (a faint fill) or pressed (stronger). */
  if (hv > 0.0f || pr > 0.0f)
    cv_rect(u->cv, x + (w - bw) * 0.5f, y + (h - bh) * 0.5f, bw, bh, HARC_RADIUS_BTN_SM,
            ui_fade(ui_mix(u->th.glass, u->th.glass_hi, pr), hv > pr ? hv : pr));
  fg = danger ? ui_mix(u->th.text_dim, u->th.bad, hv) : ui_mix(u->th.text_dim, u->th.text, hv);
  cv_icon(u->cv, icon, 0, x + w * 0.5f, y + h * 0.5f, ui_fade(fg, show));
  return clicked;
}

static size_t prev_cp(const char *s, size_t i) {
  if (i == 0) return 0;
  i--;
  while (i > 0 && ((unsigned char)s[i] & 0xC0) == 0x80) i--;
  return i;
}

static size_t next_cp(const char *s, size_t i) {
  size_t n = strlen(s);
  if (i >= n) return n;
  i++;
  while (i < n && ((unsigned char)s[i] & 0xC0) == 0x80) i++;
  return i;
}

static size_t encode_utf8(uint32_t cp, char *out) {
  if (cp < 0x80) { out[0] = (char)cp; return 1; }
  if (cp < 0x800) {
    out[0] = (char)(0xC0 | (cp >> 6));
    out[1] = (char)(0x80 | (cp & 0x3F));
    return 2;
  }
  if (cp < 0x10000) {
    out[0] = (char)(0xE0 | (cp >> 12));
    out[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
    out[2] = (char)(0x80 | (cp & 0x3F));
    return 3;
  }
  out[0] = (char)(0xF0 | (cp >> 18));
  out[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
  out[2] = (char)(0x80 | ((cp >> 6) & 0x3F));
  out[3] = (char)(0x80 | (cp & 0x3F));
  return 4;
}

int ui_text_field(vt_ui *u, uint32_t id, float x, float y, float w, float h, char *buf,
                  size_t cap, const char *placeholder, int mono) {
  int hover = ui_hover(u, x, y, w, h), entered = 0, font = mono ? VT_FONT_MONO : VT_FONT_BODY;
  const vt_font *f = &u->cv->fonts->f[font];
  float ty, caret_x;
  size_t len = strlen(buf);
  if (hover && u->in.mouse_pressed) u->focus = id;
  if (u->focus == id && u->caret_owner != id) { /* just reached: the caret goes to the end */
    u->caret_owner = id;
    u->caret = len;
    u->sel_all = 0;
  }
  if (u->focus != id && u->caret_owner == id) u->caret_owner = 0;
  if (u->focus == id) {
    int i;
    unsigned k = u->in.keys;
    if (u->caret > len) u->caret = len;
    /* Select all, cut and copy work on the whole text (the field has no
     * partial selection); typing, Backspace, Delete or a paste replace it. */
    if (k & UI_KEY_SELECT_ALL) u->sel_all = len > 0;
    if ((k & (UI_KEY_COPY | UI_KEY_CUT)) && u->sel_all) {
      (void)snprintf(u->clip_out, sizeof(u->clip_out), "%s", buf);
      u->clip_ready = 1;
      if (k & UI_KEY_CUT) {
        buf[0] = '\0';
        len = u->caret = 0;
        u->sel_all = 0;
      }
    }
    if (u->sel_all && (u->in.ntext > 0 || (k & (UI_KEY_BACKSPACE | UI_KEY_DELETE | UI_KEY_PASTE)))) {
      buf[0] = '\0';
      len = u->caret = 0;
      u->sel_all = 0;
      k &= ~(unsigned)(UI_KEY_BACKSPACE | UI_KEY_DELETE);
    }
    if ((k & UI_KEY_PASTE) && u->clip_in[0]) {
      /* one line: line breaks and tabs become spaces; cut to fit, never
       * inside a character */
      char clean[UI_CLIP];
      size_t n = 0, j;
      for (j = 0; u->clip_in[j] && n + 1 < sizeof(clean); j++) {
        unsigned char ch = (unsigned char)u->clip_in[j];
        if (ch == '\r') continue;
        clean[n++] = (char)(ch < 0x20 ? (unsigned char)' ' : ch);
      }
      clean[n] = '\0';
      if (len + n + 1 > cap) n = cap - len - 1;
      while (n > 0 && ((unsigned char)clean[n] & 0xC0u) == 0x80u) n--;
      memmove(buf + u->caret + n, buf + u->caret, len - u->caret + 1);
      memcpy(buf + u->caret, clean, n);
      u->caret += n;
      len += n;
    }
    if (u->sel_all && (k & (UI_KEY_LEFT | UI_KEY_RIGHT | UI_KEY_HOME | UI_KEY_END))) {
      /* an arrow ends the selection at its start or end */
      u->caret = (k & (UI_KEY_LEFT | UI_KEY_HOME)) ? 0 : len;
      u->sel_all = 0;
      k &= ~(unsigned)(UI_KEY_LEFT | UI_KEY_RIGHT | UI_KEY_HOME | UI_KEY_END);
    }
    for (i = 0; i < u->in.ntext; i++) {
      char enc[4];
      size_t n = encode_utf8(u->in.text[i], enc);
      if (u->in.text[i] < 0x20 || len + n + 1 > cap) continue;
      memmove(buf + u->caret + n, buf + u->caret, len - u->caret + 1);
      memcpy(buf + u->caret, enc, n);
      u->caret += n;
      len += n;
    }
    if ((k & UI_KEY_BACKSPACE) && u->caret > 0) {
      size_t p = prev_cp(buf, u->caret);
      memmove(buf + p, buf + u->caret, len - u->caret + 1);
      u->caret = p;
    }
    if ((k & UI_KEY_DELETE) && u->caret < len) {
      size_t nx = next_cp(buf, u->caret);
      memmove(buf + u->caret, buf + nx, len - nx + 1);
    }
    if (k & UI_KEY_LEFT) u->caret = prev_cp(buf, u->caret);
    if (k & UI_KEY_RIGHT) u->caret = next_cp(buf, u->caret);
    if (k & UI_KEY_HOME) u->caret = 0;
    if (k & UI_KEY_END) u->caret = strlen(buf);
    if (k & UI_KEY_ENTER) entered = 1;
  }
  {
    ui_node *n = ui_node_add(u, id, UI_ROLE_TEXT_FIELD, x, y, w, h, placeholder);
    if (n) (void)snprintf(n->value, sizeof(n->value), "%s", buf);
  }
  if (hover) u->cursor = UI_CURSOR_TEXT;
  {
    /* Harc's field: a lens fill, stronger while hovered or focused, with
     * its rim; no border and no ring. In use, the rim sharpens
     * (rim-edge-active) instead. The caret shows where typing goes. */
    float hv = ui_hover_anim(u, id, hover);
    float fo = ui_anim(u, id, 2, u->focus == id ? 1.0f : 0.0f,
                       u->focus == id ? UI_RATE_IN : UI_RATE_OUT);
    float k = hv > fo ? hv : fo;
    cv_rect(u->cv, x, y, w, h, HARC_RADIUS_BTN, ui_mix(u->th.glass, u->th.glass_hi, k));
    cv_rim(u->cv, x, y, w, h, HARC_RADIUS_BTN,
           ui_mix(HARC_MATERIAL_RIM_EDGE, HARC_MATERIAL_RIM_EDGE_ACTIVE, fo));
  }
  ty = y + (h - (f->ascent + f->descent)) * 0.5f;
  cv_clip_push(u->cv, x + 8.0f, y, w - 16.0f, h);
  if (u->focus == id && u->sel_all && buf[0]) /* the selection, behind the text */
    cv_rect(u->cv, x + 11.0f, ty - 1.0f, vt_text_width(u->cv->fonts, font, buf) + 2.0f,
            f->ascent + f->descent + 2.0f, HARC_RADIUS_FLOOR, ui_fade(u->th.accent, 0.3f));
  if (buf[0]) cv_text(u->cv, font, x + 12.0f, ty, buf, u->th.text);
  else if (placeholder && u->focus != id)
    cv_text(u->cv, font, x + 12.0f, ty, placeholder, u->th.text_3);
  if (u->focus == id && ((int)(u->in.time * 2.0) % 2 == 0)) {
    caret_x = x + 12.0f + vt_text_width_n(u->cv->fonts, font, buf, u->caret);
    cv_rect(u->cv, caret_x, ty, 1.5f, f->ascent + f->descent, 0.0f, u->th.text);
  }
  cv_clip_pop(u->cv);
  return entered;
}

int ui_toggle(vt_ui *u, uint32_t id, float x, float y, int *value, const char *label) {
  const float w = HARC_COMPONENT_SWITCH_WIDTH, h = HARC_COMPONENT_SWITCH_HEIGHT;
  const float inset = HARC_COMPONENT_SWITCH_INSET;
  const vt_font *lf = &u->cv->fonts->f[VT_FONT_BODY];
  float lw = vt_text_width(u->cv->fonts, VT_FONT_BODY, label), k, pr, tw, tx;
  int hover, changed = 0;
  /* Callers lay toggles out in 22 px rows; the switch is centred on one. */
  y += 11.0f - h * 0.5f;
  hover = ui_hover(u, x, y, w + 12.0f + lw, h);
  if (hover) u->cursor = UI_CURSOR_HAND;
  if (hover && u->in.mouse_pressed) u->active = id;
  if ((u->active == id && u->in.mouse_released && hover) || ui_activated(u, id)) {
    *value = !*value;
    changed = 1;
  }
  {
    ui_node *n = ui_node_add(u, id, UI_ROLE_SWITCH, x, y, w + 12.0f + lw, h, label);
    if (n && *value) n->flags |= UI_NODE_TOGGLED;
  }
  control_ring(u, id, x, y, w, h, h * 0.5f);
  /* Off: a lens track with a white knob. On: the track fills with the
   * tint and the knob turns to the contrasting colour. The knob widens
   * while pressed. No border (Harcorp's rule: not even Harc's rim edge). */
  k = ui_anim(u, id, 3, *value ? 1.0f : 0.0f, UI_RATE_IN);
  pr = press_anim(u, id);
  tw = HARC_COMPONENT_SWITCH_THUMB +
       (HARC_COMPONENT_SWITCH_THUMB_PRESSED - HARC_COMPONENT_SWITCH_THUMB) * pr;
  tx = x + inset + (w - 2.0f * inset - tw) * k;
  cv_rect(u->cv, x, y, w, h, h * 0.5f, ui_mix(u->th.glass_hi, u->th.accent, k));
  thumb_shadow(u, tx, y + inset, tw, HARC_COMPONENT_SWITCH_THUMB, HARC_COMPONENT_SWITCH_THUMB * 0.5f);
  cv_rect(u->cv, tx, y + inset, tw, HARC_COMPONENT_SWITCH_THUMB, HARC_COMPONENT_SWITCH_THUMB * 0.5f,
          ui_mix(HARC_COLOR_LABEL, u->th.accent_text, k));
  cv_text(u->cv, VT_FONT_BODY, x + w + 12.0f, y + (h - lf->ascent - lf->descent) * 0.5f, label,
          u->th.text);
  return changed;
}

int ui_slider(vt_ui *u, uint32_t id, float x, float y, float w, float *value, float min,
              float max, const char *name) {
  /* Harc's slider: a 6 px pill track, tint up to the value, a 28 px white
   * thumb with its shadow. Laid out in a 22 px row (the thumb overhangs). */
  const float track = 6.0f, thumb = 28.0f, cy = y + 11.0f;
  float t = (*value - min) / (max - min);
  int hover = ui_hover(u, x - thumb * 0.5f, cy - thumb * 0.5f, w + thumb, thumb), changed = 0;
  if (hover && u->in.mouse_pressed) u->active = id;
  if (u->active == id && u->in.mouse_down) {
    float nt = (u->in.mx - x) / w;
    float nv;
    if (nt < 0.0f) nt = 0.0f;
    if (nt > 1.0f) nt = 1.0f;
    nv = min + nt * (max - min);
    if (nv != *value) {
      *value = nv;
      changed = 1;
    }
    t = nt;
  }
  {
    /* the keyboard (arrows, Home, End) and screen readers: 2% a step */
    float step = (max - min) / 50.0f, nv = *value;
    if (ui_keyboard_focus(u, id)) {
      if (u->in.keys & (UI_KEY_LEFT | UI_KEY_DOWN)) nv -= step;
      if (u->in.keys & (UI_KEY_RIGHT | UI_KEY_UP)) nv += step;
      if (u->in.keys & UI_KEY_HOME) nv = min;
      if (u->in.keys & UI_KEY_END) nv = max;
    }
    if (u->at.id == id) {
      if (u->at.kind == UI_AT_INCREMENT) nv += step;
      if (u->at.kind == UI_AT_DECREMENT) nv -= step;
      if (u->at.kind == UI_AT_SET_VALUE) nv = u->at.value;
    }
    if (nv < min) nv = min;
    if (nv > max) nv = max;
    if (nv != *value) {
      *value = nv;
      changed = 1;
      t = (nv - min) / (max - min);
    }
    {
      ui_node *n = ui_node_add(u, id, UI_ROLE_SLIDER, x - thumb * 0.5f, cy - thumb * 0.5f,
                               w + thumb, thumb, name);
      if (n) {
        n->flags |= UI_NODE_NUMERIC;
        n->num = *value;
        n->min = min;
        n->max = max;
        n->step = step;
        (void)snprintf(n->value, sizeof(n->value), "%.0f", (double)*value);
      }
    }
    control_ring(u, id, x - 14.0f, y - 3.0f, w + 28.0f, 28.0f, 14.0f);
  }
  if (t < 0.0f) t = 0.0f;
  if (t > 1.0f) t = 1.0f;
  if (hover || u->active == id) u->cursor = UI_CURSOR_HAND;
  cv_rect(u->cv, x, cy - track * 0.5f, w, track, track * 0.5f, u->th.glass_hi);
  if (t > 0.0f) cv_rect(u->cv, x, cy - track * 0.5f, w * t, track, track * 0.5f, u->th.accent);
  cv_rim(u->cv, x, cy - track * 0.5f, w, track, track * 0.5f, HARC_MATERIAL_RIM_EDGE);
  thumb_shadow(u, x + w * t - thumb * 0.5f, cy - thumb * 0.5f, thumb, thumb, thumb * 0.5f);
  cv_rect(u->cv, x + w * t - thumb * 0.5f, cy - thumb * 0.5f, thumb, thumb, thumb * 0.5f,
          HARC_COLOR_LABEL);
  return changed;
}

int ui_segmented(vt_ui *u, uint32_t id, float x, float y, float w, float h,
                 const char *const *labels, int n, int *selected) {
  const float inset = HARC_COMPONENT_SEGMENTED_INSET, outer = HARC_RADIUS_LG;
  const float inner = outer - inset > HARC_RADIUS_FLOOR ? outer - inset : HARC_RADIUS_FLOOR;
  float sw = w / (float)n, pos, tx;
  int k, changed = 0;
  if (n <= 0) return 0;
  for (k = 0; k < n; k++) {
    uint32_t kid = id ^ (uint32_t)(k * 0x9E3779B1u);
    int pick = ui_activated(u, kid);
    ui_node *nd;
    if (ui_hover(u, x + sw * (float)k, y, sw, h)) {
      u->cursor = UI_CURSOR_HAND;
      if (u->in.mouse_pressed) u->active = kid;
      if (u->active == kid && u->in.mouse_released) pick = 1;
    }
    /* arrows move the choice, and focus with it */
    if (ui_keyboard_focus(u, kid) && k == *selected) {
      int to = k;
      if ((u->in.keys & UI_KEY_LEFT) && k > 0) to = k - 1;
      if ((u->in.keys & UI_KEY_RIGHT) && k + 1 < n) to = k + 1;
      if (to != k) {
        *selected = to;
        changed = 1;
        u->focus = id ^ (uint32_t)(to * 0x9E3779B1u);
      }
    }
    if (pick && *selected != k) {
      *selected = k;
      changed = 1;
    }
    nd = ui_node_add(u, kid, UI_ROLE_SEGMENT, x + sw * (float)k, y, sw, h, labels[k]);
    if (nd && k == *selected) nd->flags |= UI_NODE_SELECTED;
    control_ring(u, kid, x + sw * (float)k, y, sw, h, inner);
  }
  /* The track is the lens; the thumb, a stronger fill, slides under the
   * chosen segment. Radii are concentric: 12 outside, 9 inside. */
  cv_rect(u->cv, x, y, w, h, outer, u->th.glass);
  pos = ui_anim(u, id, 5, (float)*selected, UI_RATE_IN);
  tx = x + inset + (sw - 2.0f * inset / (float)n) * pos;
  shadow_layer(u, tx, y + inset, sw - 2.0f * inset / (float)n, h - 2.0f * inset, inner, 0.0f, 3.0f,
               8.0f, 0.0f, ui_fade(HARC_COLOR_ON_TINT, 0.1f));
  cv_rect(u->cv, tx, y + inset, sw - 2.0f * inset / (float)n, h - 2.0f * inset, inner,
          u->th.glass_hi);
  cv_rim(u->cv, tx, y + inset, sw - 2.0f * inset / (float)n, h - 2.0f * inset, inner,
         HARC_MATERIAL_RIM_EDGE);
  for (k = 0; k < n; k++)
    cv_text_center(u->cv, k == *selected ? VT_FONT_BUTTON : VT_FONT_BODY, x + sw * (float)k, y, sw,
                   h, labels[k], u->th.text);
  return changed;
}

int ui_tab(vt_ui *u, uint32_t id, float x, float y, float w, float h, const char *label,
           int selected) {
  int hover = ui_hover(u, x, y, w, h), clicked = 0;
  const int font = selected ? VT_FONT_BUTTON : VT_FONT_BODY;
  float hv;
  if (hover && !selected) u->cursor = UI_CURSOR_HAND;
  if (hover && u->in.mouse_pressed) u->active = id;
  if (u->active == id && u->in.mouse_released && hover) clicked = 1;
  if (ui_activated(u, id)) clicked = 1;
  {
    ui_node *n = ui_node_add(u, id, UI_ROLE_TAB, x, y, w, h, label);
    if (n && selected) n->flags |= UI_NODE_SELECTED;
  }
  control_ring(u, id, x, y + 4.0f, w, h - 8.0f, HARC_RADIUS_BTN_SM);
  /* Harc's text tab: the chosen one in the label colour and semibold, the
   * others tertiary, brightening to secondary under the pointer. */
  hv = ui_hover_anim(u, id, hover && !selected);
  cv_text_center(u->cv, font, x, y, w, h, label, selected ? u->th.text : ui_mix(u->th.text_3, u->th.text_dim, hv));
  return clicked;
}

void ui_badge(vt_ui *u, float x, float y, const char *label, uint32_t bg, uint32_t fg) {
  /* A pill: 22 px high, the caption size, 8 px either side. */
  float w = vt_text_width(u->cv->fonts, VT_FONT_SMALL, label) + 16.0f;
  cv_rect(u->cv, x, y, w, 22.0f, 11.0f, bg);
  cv_text_center(u->cv, VT_FONT_SMALL, x, y, w, 22.0f, label, fg);
  (void)ui_node_add(u, 0, UI_ROLE_TEXT, x, y, w, 22.0f, label);
}

/* ---- keyboard ------------------------------------------------------------ */

typedef struct {
  uint8_t key;
  const char *label;
  float width; /* in key units */
} kb_key;

static const kb_key k_row0[] = {{VT_KEY_GRAVE, "`", 1}, {VT_KEY_1, "1", 1}, {VT_KEY_2, "2", 1},
  {VT_KEY_3, "3", 1}, {VT_KEY_4, "4", 1}, {VT_KEY_5, "5", 1}, {VT_KEY_6, "6", 1},
  {VT_KEY_7, "7", 1}, {VT_KEY_8, "8", 1}, {VT_KEY_9, "9", 1}, {VT_KEY_0, "0", 1},
  {VT_KEY_MINUS, "-", 1}, {VT_KEY_EQUAL, "=", 1}, {VT_KEY_BACKSPACE, "bksp", 2}, {0, 0, 0}};
static const kb_key k_row1[] = {{VT_KEY_TAB, "tab", 1.5f}, {VT_KEY_Q, "Q", 1}, {VT_KEY_W, "W", 1},
  {VT_KEY_E, "E", 1}, {VT_KEY_R, "R", 1}, {VT_KEY_T, "T", 1}, {VT_KEY_Y, "Y", 1},
  {VT_KEY_U, "U", 1}, {VT_KEY_I, "I", 1}, {VT_KEY_O, "O", 1}, {VT_KEY_P, "P", 1},
  {VT_KEY_LBRACKET, "[", 1}, {VT_KEY_RBRACKET, "]", 1}, {VT_KEY_BACKSLASH, "\\", 1.5f}, {0, 0, 0}};
static const kb_key k_row2[] = {{VT_KEY_CAPSLOCK, "caps", 1.75f}, {VT_KEY_A, "A", 1},
  {VT_KEY_S, "S", 1}, {VT_KEY_D, "D", 1}, {VT_KEY_F, "F", 1}, {VT_KEY_G, "G", 1},
  {VT_KEY_H, "H", 1}, {VT_KEY_J, "J", 1}, {VT_KEY_K, "K", 1}, {VT_KEY_L, "L", 1},
  {VT_KEY_SEMICOLON, ";", 1}, {VT_KEY_QUOTE, "'", 1}, {VT_KEY_ENTER, "enter", 2.25f}, {0, 0, 0}};
static const kb_key k_row3[] = {{VT_KEY_LSHIFT, "shift", 2.25f}, {VT_KEY_Z, "Z", 1},
  {VT_KEY_X, "X", 1}, {VT_KEY_C, "C", 1}, {VT_KEY_V, "V", 1}, {VT_KEY_B, "B", 1},
  {VT_KEY_N, "N", 1}, {VT_KEY_M, "M", 1}, {VT_KEY_COMMA, ",", 1}, {VT_KEY_PERIOD, ".", 1},
  {VT_KEY_SLASH, "/", 1}, {VT_KEY_RSHIFT, "shift", 2.75f}, {0, 0, 0}};
static const kb_key k_row4[] = {{VT_KEY_LCTRL, "ctrl", 1.25f}, {VT_KEY_LMETA, "meta", 1.25f},
  {VT_KEY_LALT, "alt", 1.25f}, {VT_KEY_SPACE, "space", 6.25f}, {VT_KEY_RALT, "alt", 1.25f},
  {VT_KEY_RMETA, "meta", 1.25f}, {VT_KEY_MENU, "menu", 1.25f}, {VT_KEY_RCTRL, "ctrl", 1.25f},
  {0, 0, 0}};

static int bit(const uint64_t s[4], uint8_t k) {
  return s && ((s[k >> 6] >> (k & 63u)) & 1u);
}

float ui_keyboard_width(float unit) { return unit * 15.0f; }

uint32_t ui_mix(uint32_t a, uint32_t b, float t) {
  uint32_t out = 0;
  int i;
  if (t < 0.0f) t = 0.0f;
  if (t > 1.0f) t = 1.0f;
  for (i = 0; i < 4; i++) {
    float ca = (float)((a >> (8 * i)) & 0xFF), cb = (float)((b >> (8 * i)) & 0xFF);
    out |= (uint32_t)(ca + (cb - ca) * t + 0.5f) << (8 * i);
  }
  return out;
}

uint32_t ui_finger_color(int finger) {
  /* One colour per finger, the same on both hands: the Okabe-Ito set,
   * which stays distinct with colour-vision deficiencies. Text on them is
   * black (HARC_COLOR_ON_TINT), at least 4.5:1 on each. */
  static const uint32_t c[5] = {HARC_FINGER_PINKY, HARC_FINGER_RING, HARC_FINGER_MIDDLE,
                                HARC_FINGER_INDEX, HARC_FINGER_THUMB};
  if (finger < 0 || finger >= VT_FINGER_COUNT) return 0;
  return c[finger < 5 ? finger : 9 - finger];
}

static void kb_draw(vt_ui *u, float x, float y, float unit, const uint64_t target[4],
                    const uint64_t down[4], const uint64_t *heat, const int8_t *fingers) {
  static const kb_key *rows[5] = {k_row0, k_row1, k_row2, k_row3, k_row4};
  uint64_t max = 0;
  int r;
  float gap = unit * 0.08f;
  /* small keyboards (a preview): rounder corners would make circles, and
   * labels on every key would run together */
  float kr = unit < 30.0f ? unit * 0.18f : VT_R_SM;
  int small = unit < 26.0f;
  if (heat) {
    int k;
    for (k = 0; k < 256; k++)
      if (heat[k] > max) max = heat[k];
  }
  for (r = 0; r < 5; r++) {
    float px = x, py = y + (float)r * unit;
    const kb_key *k;
    for (k = rows[r]; k->label; k++) {
      float w = k->width * unit;
      int t = bit(target, k->key), d = bit(down, k->key), glassy, prev_layer = 0;
      uint32_t bg = d ? u->th.key_down : (t ? u->th.key_target : u->th.key);
      uint32_t fg = (t || d) ? u->th.accent_text : u->th.key_text;
      /* Keys light up at once when pressed and fade out after. */
      float lit = down ? ui_anim(u, ui_id("kb", k->key), 0, d ? 1.0f : 0.0f,
                                 d ? 0.0f : 14.0f)
                       : 0.0f;
      if (heat && max > 0 && heat[k->key] > 0) {
        /* square-root scale so rarely used keys still show */
        float v = sqrtf((float)heat[k->key] / (float)max);
        bg = ui_mix(u->th.key, u->th.accent, 0.15f + 0.85f * v);
        if (v > 0.5f) fg = u->th.accent_text;
      }
      if (fingers && t && !d && fingers[k->key] != VT_FINGER_NONE) {
        bg = ui_finger_color(fingers[k->key]);
        fg = HARC_COLOR_ON_TINT;
      }
      if (!d && lit > 0.0f) bg = ui_mix(bg, u->th.key_down, lit);
      /* The keys to press are lenses in their colour, lifted by the lens
       * shadow. */
      glassy = t && !d && !heat;
      if (glassy) {
        prev_layer = u->cv->layer;
        cv_layer(u->cv, 1);
        ui_lens_shadow(u, px + gap, py + gap, w - 2.0f * gap, unit - 2.0f * gap, kr, 1.0f);
        cv_glass_ex(u->cv, px + gap, py + gap - unit * 0.03f, w - 2.0f * gap, unit - 2.0f * gap,
                    kr, (bg & 0x00FFFFFFu) | (205u << 24), 0.15f);
      } else {
        cv_rect(u->cv, px + gap, py + gap, w - 2.0f * gap, unit - 2.0f * gap, kr, bg);
      }
      /* the finger's name under the letter, where two lines fit (the
       * page's legend names the colours on smaller keyboards) */
      if (fingers && t && fingers[k->key] != VT_FINGER_NONE && unit >= 48.0f) {
        /* The key, and below it the finger that presses it. */
        cv_text_center(u->cv,
                       k->width > 1.0f ? VT_FONT_SMALL
                       : unit >= 54.0f ? VT_FONT_HEAD
                                       : VT_FONT_BODY,
                       px, py, w, unit * 0.68f, k->label, fg);
        cv_text_center(u->cv, VT_FONT_SMALL, px, py + unit * 0.46f, w, unit * 0.46f,
                       vt_finger_short_name(fingers[k->key]), fg);
      } else {
        if (fingers && !t && !d) {
          /* Finger zones: a thin strip in the colour of the home finger. */
          int hf = vt_finger_home(k->key);
          if (hf != VT_FINGER_NONE)
            cv_rect(u->cv, px + gap + unit * 0.18f, py + unit - gap - unit * 0.1f,
                    w - 2.0f * gap - unit * 0.36f, unit * 0.05f, VT_R_NONE,
                    ui_mix(u->th.key, ui_finger_color(hf), 0.7f));
        }
        if (!small || t || d)
          cv_text_center(u->cv,
                         (k->width > 1.0f || unit < 34.0f) ? VT_FONT_SMALL
                         : unit >= 54.0f                   ? VT_FONT_HEAD
                                                           : VT_FONT_BODY,
                         px, py, w, unit, k->label, fg);
      }
      if (glassy) cv_layer(u->cv, prev_layer);
      if (bit(u->burst, k->key) && u->in.time - u->burst_t < 0.6) {
        /* a chord just fired: a ring spreads out from the key */
        float age = (float)(u->in.time - u->burst_t) / 0.6f, fade = 1.0f - age;
        float kcx = px + w * 0.5f, kcy = py + unit * 0.5f, rr = unit * (0.45f + 0.9f * age);
        uint32_t c = (fingers && fingers[k->key] != VT_FINGER_NONE) ? ui_finger_color(fingers[k->key])
                                                                     : u->th.good;
        int pl = u->cv->layer;
        cv_layer(u->cv, 1);
        cv_frame(u->cv, kcx - rr, kcy - rr, 2.0f * rr, 2.0f * rr, rr, 2.5f * fade + 0.5f,
                 ui_fade(c, 0.9f * fade));
        cv_layer(u->cv, pl);
        u->moving = 1;
      }
      if (!heat && (bit(u->mark_bad, k->key) || bit(u->mark_late, k->key)) &&
          u->in.time - u->mark_t < 2.0) {
        /* a miss: a red ring on a wrong key, a pulsing white one on a key
         * that was missing or came late (white shows on every finger colour) */
        float age = (float)(u->in.time - u->mark_t), fade = age < 1.5f ? 1.0f : (2.0f - age) * 2.0f;
        int bad = bit(u->mark_bad, k->key), pl = u->cv->layer;
        float pulse = bad ? 1.0f : 0.75f + 0.25f * cosf(age * 8.0f);
        uint32_t c = bad ? u->th.bad : HARC_COLOR_LABEL;
        cv_layer(u->cv, 1);
        cv_frame(u->cv, px + gap - 3.0f, py + gap - 3.0f, w - 2.0f * gap + 6.0f,
                 unit - 2.0f * gap + 6.0f, kr + 3.0f, 3.0f, ui_fade(c, fade * pulse));
        if (bad)
          cv_rect(u->cv, px + gap, py + gap, w - 2.0f * gap, unit - 2.0f * gap, kr,
                  ui_fade(c, 0.28f * fade));
        cv_layer(u->cv, pl);
        u->moving = 1;
      }
      px += w;
    }
  }
}

void ui_keyboard(vt_ui *u, float x, float y, float unit, const uint64_t target[4],
                 const uint64_t down[4]) {
  kb_draw(u, x, y, unit, target, down, NULL, NULL);
}

void ui_keyboard_guide(vt_ui *u, float x, float y, float unit, const uint64_t target[4],
                       const uint64_t down[4], const int8_t fingers[256]) {
  kb_draw(u, x, y, unit, target, down, NULL, fingers);
}

void ui_keyboard_heat(vt_ui *u, float x, float y, float unit, const uint64_t counts[256]) {
  kb_draw(u, x, y, unit, NULL, NULL, counts, NULL);
}
