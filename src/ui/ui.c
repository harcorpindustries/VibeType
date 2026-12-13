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
  t->border = HARC_COLOR_SURFACE_2; /* Harc draws no borders: space separates (removed in step 5) */
  t->text = HARC_COLOR_LABEL;
  t->text_dim = HARC_COLOR_LABEL_2;
  t->accent = HARC_COLOR_TINT;
  t->accent_text = HARC_COLOR_ON_TINT;
  t->good = HARC_COLOR_GREEN;
  t->bad = HARC_COLOR_RED;
  t->warn = HARC_COLOR_ORANGE;
  t->key = HARC_COLOR_SURFACE_2;
  t->key_text = HARC_COLOR_LABEL_2;
  t->key_target = HARC_COLOR_TINT;
  t->key_down = HARC_COLOR_BLUE;
  t->glass = HARC_MATERIAL_LENS_FILL;
  t->glass_hi = HARC_MATERIAL_LENS_FILL_STRONG;
  t->vivid_a = VT_RGBA(34, 211, 238, 255); /* cyan-400 */
  t->vivid_b = VT_RGBA(167, 139, 250, 255); /* violet-400 */
}

void ui_begin(vt_ui *u, vt_canvas *cv, const vt_ui_input *in) {
  double dt = u->frame ? in->time - u->last_time : 1.0 / 60.0;
  u->cv = cv;
  u->in = *in;
  u->hot = 0;
  u->cursor = UI_CURSOR_ARROW;
  u->want_tab = (in->keys & UI_KEY_TAB) != 0;
  if (in->mouse_pressed) u->focus = 0; /* clicking elsewhere drops focus */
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

int ui_button(vt_ui *u, uint32_t id, float x, float y, float w, float h, const char *label,
              int primary) {
  int hover = ui_hover(u, x, y, w, h), clicked = 0;
  float hv, pr, in;
  uint32_t fg;
  if (hover) {
    u->hot = id;
    u->cursor = UI_CURSOR_HAND;
  }
  if (hover && u->in.mouse_pressed) u->active = id;
  if (u->active == id && u->in.mouse_released && hover) clicked = 1;
  hv = ui_hover_anim(u, id, hover);
  pr = press_anim(u, id);
  if (primary) {
    /* White: a soft halo and a thin ring come up on hover; pressing
     * shrinks it a little and dims it. */
    float sx = w * 0.015f * pr, sy = h * 0.03f * pr;
    if (hv > 0.0f) {
      cv_glow(u->cv, x + w * 0.5f, y + h * 0.5f, w * 0.62f, VT_RGBA(255, 255, 255, (int)(30.0f * hv)));
      cv_frame(u->cv, x - 3.0f, y - 3.0f, w + 6.0f, h + 6.0f, VT_R, 1.0f,
               VT_RGBA(255, 255, 255, (int)(110.0f * hv)));
    }
    cv_rect(u->cv, x + sx, y + sy, w - 2.0f * sx, h - 2.0f * sy, VT_R_SM,
            ui_mix(u->th.accent, VT_RGBA(212, 212, 216, 255) /* zinc-300 */, 0.6f * pr));
    cv_text_center(u->cv, VT_FONT_BODY, x, y, w, h, label, u->th.accent_text);
    return clicked;
  }
  /* Secondary buttons float: glass that clears and brightens on hover
   * and presses in while held. */
  in = 2.0f * pr;
  fg = ui_mix(u->th.text_dim, u->th.text, 0.5f + 0.5f * hv);
  cv_layer(u->cv, 1);
  /* lifted off the page: a soft shadow that tightens as it presses in */
  cv_shadow(u->cv, x + in, y + in + 3.0f - 2.0f * pr, w - 2.0f * in, h - 2.0f * in, VT_R_SM,
            7.0f - 3.0f * pr + 2.0f * hv, VT_RGBA(0, 0, 0, (int)(90.0f + 40.0f * hv)));
  cv_glass_ex(u->cv, x + in, y + in, w - 2.0f * in, h - 2.0f * in, VT_R_SM,
              ui_mix(u->th.glass, u->th.glass_hi, hv), 0.35f - 0.2f * hv);
  if (hv > 0.0f)
    cv_frame(u->cv, x + in, y + in, w - 2.0f * in, h - 2.0f * in, VT_R_SM, 1.0f,
             VT_RGBA(255, 255, 255, (int)(70.0f * hv)));
  cv_text_center(u->cv, VT_FONT_BODY, x, y, w, h, label, fg);
  cv_layer(u->cv, 0);
  return clicked;
}

int ui_icon_button(vt_ui *u, uint32_t id, float x, float y, float w, float h, const char *label,
                   float reveal, int danger) {
  int hover = ui_hover(u, x, y, w, h), clicked = 0;
  float hv, pr, show, in;
  uint32_t fg, ring;
  if (hover) {
    u->hot = id;
    u->cursor = UI_CURSOR_HAND;
  }
  if (hover && u->in.mouse_pressed) u->active = id;
  if (u->active == id && u->in.mouse_released && hover) clicked = 1;
  hv = ui_hover_anim(u, id, hover);
  pr = press_anim(u, id);
  show = 0.4f + 0.6f * (reveal > hv ? reveal : hv);
  in = 2.0f * pr;
  fg = danger ? ui_mix(u->th.text, u->th.bad, hv) : ui_mix(u->th.text_dim, u->th.text, hv);
  ring = danger ? ui_fade(u->th.bad, 0.85f * hv) : VT_RGBA(255, 255, 255, (int)(70.0f * hv));
  cv_layer(u->cv, 1);
  cv_shadow(u->cv, x + in, y + in + 2.0f, w - 2.0f * in, h - 2.0f * in, VT_R_SM, 5.0f,
            VT_RGBA(0, 0, 0, (int)(70.0f * show)));
  cv_glass_ex(u->cv, x + in, y + in, w - 2.0f * in, h - 2.0f * in, VT_R_SM,
              ui_fade(ui_mix(u->th.glass, u->th.glass_hi, hv), show), 0.35f - 0.2f * hv);
  cv_frame(u->cv, x + in, y + in, w - 2.0f * in, h - 2.0f * in, VT_R_SM, 1.0f,
           hv > 0.0f ? ring : VT_RGBA(255, 255, 255, (int)(24.0f * show)));
  cv_text_center(u->cv, VT_FONT_BODY, x, y, w, h, label, ui_fade(fg, show));
  cv_layer(u->cv, 0);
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
  if (hover && u->in.mouse_pressed) {
    u->focus = id;
    u->caret = len;
  }
  if (u->focus_next == id) { /* reached by Tab */
    u->focus = id;
    u->caret = len;
    u->focus_next = 0;
  }
  if (u->focus == id) {
    int i;
    if (u->caret > len) u->caret = len;
    for (i = 0; i < u->in.ntext; i++) {
      char enc[4];
      size_t n = encode_utf8(u->in.text[i], enc);
      if (u->in.text[i] < 0x20 || len + n + 1 > cap) continue;
      memmove(buf + u->caret + n, buf + u->caret, len - u->caret + 1);
      memcpy(buf + u->caret, enc, n);
      u->caret += n;
      len += n;
    }
    if ((u->in.keys & UI_KEY_BACKSPACE) && u->caret > 0) {
      size_t p = prev_cp(buf, u->caret);
      memmove(buf + p, buf + u->caret, len - u->caret + 1);
      u->caret = p;
    }
    if ((u->in.keys & UI_KEY_DELETE) && u->caret < len) {
      size_t nx = next_cp(buf, u->caret);
      memmove(buf + u->caret, buf + nx, len - nx + 1);
    }
    if (u->in.keys & UI_KEY_LEFT) u->caret = prev_cp(buf, u->caret);
    if (u->in.keys & UI_KEY_RIGHT) u->caret = next_cp(buf, u->caret);
    if (u->in.keys & UI_KEY_HOME) u->caret = 0;
    if (u->in.keys & UI_KEY_END) u->caret = strlen(buf);
    if (u->in.keys & UI_KEY_ENTER) entered = 1;
    if (u->want_tab) {
      u->want_tab = 0;
      u->focus = 0;
      u->focus_next = 1; /* the next field drawn takes focus */
    }
  } else if (u->focus_next == 1) {
    u->focus = id;
    u->caret = strlen(buf);
    u->focus_next = 0;
  }
  if (hover) u->cursor = UI_CURSOR_TEXT;
  {
    /* Border: zinc-700, zinc-500 on hover, white with a soft outer ring
     * while focused; each change eases. */
    float hv = ui_hover_anim(u, id, hover);
    float fo = ui_anim(u, id, 2, u->focus == id ? 1.0f : 0.0f,
                       u->focus == id ? UI_RATE_IN : UI_RATE_OUT);
    uint32_t edge = ui_mix(u->th.border, VT_RGBA(113, 113, 122, 255) /* zinc-500 */, hv);
    cv_rect(u->cv, x, y, w, h, VT_R_SM, VT_RGBA(0, 0, 0, 90));
    ui_focus_ring(u, x, y, w, h, VT_R_SM, fo);
    cv_frame(u->cv, x, y, w, h, VT_R_SM, 1.0f + 0.5f * fo, ui_mix(edge, u->th.accent, fo));
  }
  ty = y + (h - (f->ascent + f->descent)) * 0.5f;
  cv_clip_push(u->cv, x + 6.0f, y, w - 12.0f, h);
  if (buf[0]) cv_text(u->cv, font, x + 10.0f, ty, buf, u->th.text);
  else if (placeholder && u->focus != id)
    cv_text(u->cv, font, x + 10.0f, ty, placeholder, u->th.text_dim);
  if (u->focus == id && ((int)(u->in.time * 2.0) % 2 == 0)) {
    caret_x = x + 10.0f + vt_text_width_n(u->cv->fonts, font, buf, u->caret);
    cv_rect(u->cv, caret_x, ty, 1.5f, f->ascent + f->descent, 0.0f, u->th.text);
  }
  cv_clip_pop(u->cv);
  return entered;
}

int ui_toggle(vt_ui *u, uint32_t id, float x, float y, int *value, const char *label) {
  float w = 38.0f, h = 22.0f, k, hv;
  float lw = vt_text_width(u->cv->fonts, VT_FONT_BODY, label);
  int hover = ui_hover(u, x, y, w + 12.0f + lw, h), changed = 0;
  if (hover) u->cursor = UI_CURSOR_HAND;
  if (hover && u->in.mouse_pressed) u->active = id;
  if (u->active == id && u->in.mouse_released && hover) {
    *value = !*value;
    changed = 1;
  }
  /* Glass: the track is a strip of glass that fills with white when on;
   * the knob is a floating drop of glass that bends the track beneath it,
   * slides across, and stretches a little while pressed. */
  k = ui_anim(u, id, 3, *value ? 1.0f : 0.0f, 26.0f);
  hv = ui_hover_anim(u, id, hover);
  {
    int prev = u->cv->layer;
    float pr = press_anim(u, id), kw = 16.0f + 6.0f * pr, kx;
    kx = x + 3.0f + (w - 6.0f - kw) * k;
    cv_glass_ex(u->cv, x, y, w, h, VT_R_SM,
                ui_mix(ui_mix(VT_RGBA(63, 63, 70, 170), VT_RGBA(82, 82, 91, 190), hv),
                       VT_RGBA(255, 255, 255, 215), k),
                0.3f);
    cv_layer(u->cv, 1);
    cv_shadow(u->cv, kx, y + 4.5f, kw, 16.0f, VT_R_SM, 3.0f, VT_RGBA(0, 0, 0, 110));
    cv_glass_ex(u->cv, kx, y + 3.0f, kw, 16.0f, VT_R_SM,
                ui_mix(VT_RGBA(244, 244, 245, 150), VT_RGBA(24, 24, 27, 175), k), 0.1f);
    cv_layer(u->cv, prev);
  }
  cv_text(u->cv, VT_FONT_BODY, x + w + 12.0f, y + 2.0f, label,
          ui_mix(u->th.text, VT_RGBA(255, 255, 255, 255), hv));
  return changed;
}

int ui_slider(vt_ui *u, uint32_t id, float x, float y, float w, float *value, float min,
              float max) {
  float t = (*value - min) / (max - min), h = 22.0f;
  int hover = ui_hover(u, x, y, w, h), changed = 0;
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
  if (t < 0.0f) t = 0.0f;
  if (t > 1.0f) t = 1.0f;
  {
    /* The thumb grows a little while hovered or dragged. */
    float hv = ui_hover_anim(u, id, hover || u->active == id), r = 9.0f + 1.5f * hv;
    if (hover || u->active == id) u->cursor = UI_CURSOR_HAND;
    cv_rect(u->cv, x, y + 9.0f, w, 4.0f, VT_R_NONE,
            ui_mix(u->th.border, VT_RGBA(82, 82, 91, 255), hv));
    cv_rect(u->cv, x, y + 9.0f, w * t, 4.0f, VT_R_NONE, u->th.accent);
    if (hv > 0.0f)
      cv_glow(u->cv, x + w * t, y + 11.0f, 22.0f, VT_RGBA(255, 255, 255, (int)(40.0f * hv)));
    cv_rect(u->cv, x + w * t - r, y + 11.0f - r, 2.0f * r, 2.0f * r, VT_R_SM,
            ui_mix(u->th.text, VT_RGBA(255, 255, 255, 255), hv));
  }
  return changed;
}

int ui_segmented(vt_ui *u, uint32_t id, float x, float y, float w, float h,
                 const char *const *labels, int n, int *selected) {
  float sw = w / (float)n, pos, hv_best = 0.0f, bx = 0.0f;
  int k, hover_k = -1, changed = 0;
  if (n <= 0) return 0;
  /* the track: one long piece of page glass */
  cv_shadow(u->cv, x, y + 2.0f, w, h, VT_R, 6.0f, VT_RGBA(0, 0, 0, 70));
  cv_glass(u->cv, x, y, w, h, VT_R, u->th.glass);
  for (k = 0; k < n; k++) {
    uint32_t kid = id ^ (uint32_t)(k * 0x9E3779B1u);
    int hover = ui_hover(u, x + sw * (float)k, y, sw, h);
    float hv;
    if (hover) {
      u->cursor = UI_CURSOR_HAND;
      if (u->in.mouse_pressed) u->active = kid;
      if (u->active == kid && u->in.mouse_released && *selected != k) {
        *selected = k;
        changed = 1;
      }
    }
    hv = ui_hover_anim(u, kid, hover && k != *selected);
    if (hv > hv_best) {
      hv_best = hv;
      hover_k = k;
    }
  }
  /* The selection is a drop of glass that glides to the chosen segment,
   * and reaches out towards the one under the pointer, flowing into it. */
  pos = ui_anim(u, id, 5, (float)*selected, 16.0f);
  cv_layer(u->cv, 1);
  {
    float ax = x + sw * pos + 3.0f, ay = y + 3.0f, aw = sw - 6.0f, ah = h - 6.0f;
    float bw = 0.0f, bh = 0.0f, by = 0.0f, k_melt = 0.0f;
    if (hover_k >= 0) {
      float g = 0.35f + 0.45f * hv_best; /* the reaching drop grows as hover fades in */
      bw = aw * g;
      bh = ah * g;
      bx = x + sw * (float)hover_k + (sw - bw) * 0.5f;
      by = y + (h - bh) * 0.5f;
      k_melt = 26.0f * hv_best;
    }
    cv_shadow_merge(u->cv, ax, ay + 2.0f, aw, ah, bx, by + 2.0f, hover_k >= 0 ? bw : 0.0f, bh,
                    VT_R_SM, 6.0f, k_melt, VT_RGBA(0, 0, 0, 110));
    cv_glass_merge(u->cv, ax, ay, aw, ah, bx, by, hover_k >= 0 ? bw : 0.0f, bh, VT_R_SM,
                   u->th.glass_hi, 0.2f, k_melt);
  }
  for (k = 0; k < n; k++) {
    float prox = 1.0f - fabsf(pos - (float)k);
    if (prox < 0.0f) prox = 0.0f;
    cv_text_center(u->cv, VT_FONT_BODY, x + sw * (float)k, y, sw, h, labels[k],
                   ui_mix(u->th.text_dim, u->th.text, prox));
  }
  cv_layer(u->cv, 0);
  return changed;
}

int ui_tab(vt_ui *u, uint32_t id, float x, float y, float w, float h, const char *label,
           int selected, float label_alpha) {
  int hover = ui_hover(u, x, y, w, h), clicked = 0;
  float hv;
  if (hover && !selected) u->cursor = UI_CURSOR_HAND;
  if (hover && u->in.mouse_pressed) u->active = id;
  if (u->active == id && u->in.mouse_released && hover) clicked = 1;
  /* The selected tab's glass is drawn by the caller (it slides between
   * tabs); here the hover wash and the label fade in. */
  hv = ui_hover_anim(u, id, hover && !selected);
  if (hv > 0.0f) cv_rect(u->cv, x, y, w, h, VT_R_SM, VT_RGBA(255, 255, 255, (int)(16.0f * hv)));
  if (label_alpha > 0.01f) {
    cv_clip_push(u->cv, x, y, w, h);
    cv_text(u->cv, VT_FONT_BODY, x + 44.0f,
            y + (h - u->cv->fonts->f[VT_FONT_BODY].ascent -
                 u->cv->fonts->f[VT_FONT_BODY].descent) * 0.5f,
            label,
            ui_fade(selected ? u->th.text : ui_mix(u->th.text_dim, u->th.text, hv), label_alpha));
    cv_clip_pop(u->cv);
  }
  return clicked;
}

void ui_badge(vt_ui *u, float x, float y, const char *label, uint32_t bg, uint32_t fg) {
  float w = vt_text_width(u->cv->fonts, VT_FONT_SMALL, label) + 16.0f;
  cv_rect(u->cv, x, y, w, 22.0f, VT_R_SM, bg);
  cv_text_center(u->cv, VT_FONT_SMALL, x, y, w, 22.0f, label, fg);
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
      /* The keys to press float: raised keycaps of glass in their colour,
       * bending the keyboard beneath them, with a soft shadow. */
      glassy = t && !d && !heat;
      if (glassy) {
        prev_layer = u->cv->layer;
        cv_layer(u->cv, 1);
        cv_shadow(u->cv, px + gap, py + gap + unit * 0.06f, w - 2.0f * gap, unit - 2.0f * gap,
                  kr, unit * 0.12f, VT_RGBA(0, 0, 0, 150));
        cv_glass_ex(u->cv, px + gap, py + gap - unit * 0.03f, w - 2.0f * gap, unit - 2.0f * gap,
                    kr, (bg & 0x00FFFFFFu) | (205u << 24), 0.15f);
      } else {
        cv_rect(u->cv, px + gap, py + gap, w - 2.0f * gap, unit - 2.0f * gap, kr, bg);
      }
      if (fingers && t && fingers[k->key] != VT_FINGER_NONE && unit >= 34.0f) {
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
        /* a chord just fired: the key flashes and a ring spreads out */
        float age = (float)(u->in.time - u->burst_t) / 0.6f, fade = 1.0f - age;
        float kcx = px + w * 0.5f, kcy = py + unit * 0.5f, rr = unit * (0.45f + 0.9f * age);
        uint32_t c = (fingers && fingers[k->key] != VT_FINGER_NONE) ? ui_finger_color(fingers[k->key])
                                                                     : u->th.good;
        int pl = u->cv->layer;
        cv_layer(u->cv, 1);
        cv_glow(u->cv, kcx, kcy, unit * 1.3f, ui_fade(c, 0.55f * fade));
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
        uint32_t c = bad ? u->th.bad : VT_RGBA(255, 255, 255, 255);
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
