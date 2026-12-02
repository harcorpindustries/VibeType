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
  /* Tailwind CSS colours: the zinc greys with white as the one accent
   * (Harcorp Industries); emerald, red and amber for status only. Body
   * text (zinc-100 on zinc-950) is about 18:1, secondary text (zinc-400)
   * over 7:1. */
  t->bg = VT_RGBA(9, 9, 11, 255);          /* zinc-950 */
  t->panel = VT_RGBA(24, 24, 27, 255);     /* zinc-900 */
  t->panel2 = VT_RGBA(39, 39, 42, 255);    /* zinc-800 */
  t->border = VT_RGBA(63, 63, 70, 255);    /* zinc-700 */
  t->text = VT_RGBA(244, 244, 245, 255);   /* zinc-100 */
  t->text_dim = VT_RGBA(161, 161, 170, 255); /* zinc-400 */
  t->accent = VT_RGBA(255, 255, 255, 255); /* white */
  t->accent_text = VT_RGBA(9, 9, 11, 255); /* zinc-950 */
  t->good = VT_RGBA(52, 211, 153, 255);    /* emerald-400 */
  t->bad = VT_RGBA(248, 113, 113, 255);    /* red-400 */
  t->warn = VT_RGBA(251, 191, 36, 255);    /* amber-400 */
  t->key = VT_RGBA(24, 24, 27, 255);       /* zinc-900 */
  t->key_text = VT_RGBA(212, 212, 216, 255); /* zinc-300 */
  t->key_target = VT_RGBA(255, 255, 255, 255);
  t->key_down = VT_RGBA(56, 189, 248, 255); /* sky-400 */
  t->glass = VT_RGBA(24, 24, 27, 140);     /* zinc-900 at 55% */
  t->glass_hi = VT_RGBA(63, 63, 70, 140);  /* zinc-700 at 55% */
}

void ui_begin(vt_ui *u, vt_canvas *cv, const vt_ui_input *in) {
  u->cv = cv;
  u->in = *in;
  u->hot = 0;
  u->want_tab = (in->keys & UI_KEY_TAB) != 0;
  if (in->mouse_pressed) u->focus = 0; /* clicking elsewhere drops focus */
}

void ui_end(vt_ui *u) {
  if (!u->in.mouse_down) u->active = 0;
}

int ui_hover(const vt_ui *u, float x, float y, float w, float h) {
  return u->in.mx >= x && u->in.mx < x + w && u->in.my >= y && u->in.my < y + h;
}

int ui_button(vt_ui *u, uint32_t id, float x, float y, float w, float h, const char *label,
              int primary) {
  int hover = ui_hover(u, x, y, w, h), clicked = 0;
  uint32_t bg, fg;
  if (hover) u->hot = id;
  if (hover && u->in.mouse_pressed) u->active = id;
  if (u->active == id && u->in.mouse_released && hover) clicked = 1;
  if (primary) {
    bg = hover ? ui_mix(u->th.accent, u->th.text_dim, 0.22f) : u->th.accent;
    fg = u->th.accent_text;
  } else {
    bg = hover ? u->th.border : u->th.panel2;
    fg = u->th.text;
  }
  if (u->active == id && u->in.mouse_down)
    bg = primary ? ui_mix(u->th.accent, u->th.text_dim, 0.4f) : u->th.border;
  if (primary) {
    cv_rect(u->cv, x, y, w, h, VT_R_SM, bg);
  } else {
    /* Secondary buttons float: glass that bends whatever lies beneath,
     * pressing in a little while held. */
    float in = (u->active == id && u->in.mouse_down) ? 2.0f : 0.0f;
    cv_layer(u->cv, 1);
    cv_glass(u->cv, x + in, y + in, w - 2.0f * in, h - 2.0f * in, VT_R_SM,
             hover ? u->th.glass_hi : u->th.glass);
    cv_text_center(u->cv, VT_FONT_BODY, x, y, w, h, label, fg);
    cv_layer(u->cv, 0);
    return clicked;
  }
  cv_text_center(u->cv, VT_FONT_BODY, x, y, w, h, label, fg);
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
  cv_rect(u->cv, x, y, w, h, VT_R_SM, VT_RGBA(0, 0, 0, 90));
  if (u->focus == id) cv_frame(u->cv, x, y, w, h, VT_R_SM, 1.5f, u->th.accent);
  else cv_frame(u->cv, x, y, w, h, VT_R_SM, 1.0f, hover ? u->th.text_dim : u->th.border);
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
  float w = 38.0f, h = 22.0f;
  float lw = vt_text_width(u->cv->fonts, VT_FONT_BODY, label);
  int hover = ui_hover(u, x, y, w + 12.0f + lw, h), changed = 0;
  if (hover && u->in.mouse_pressed) u->active = id;
  if (u->active == id && u->in.mouse_released && hover) {
    *value = !*value;
    changed = 1;
  }
  cv_rect(u->cv, x, y, w, h, VT_R_SM, *value ? u->th.accent : u->th.border);
  cv_rect(u->cv, *value ? x + w - 19.0f : x + 3.0f, y + 3.0f, 16.0f, 16.0f, 1.0f,
          *value ? u->th.accent_text : u->th.text_dim);
  cv_text(u->cv, VT_FONT_BODY, x + w + 12.0f, y + 2.0f, label, u->th.text);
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
  cv_rect(u->cv, x, y + 9.0f, w, 4.0f, VT_R_NONE, u->th.border);
  cv_rect(u->cv, x, y + 9.0f, w * t, 4.0f, VT_R_NONE, u->th.accent);
  cv_rect(u->cv, x + w * t - 9.0f, y + 2.0f, 18.0f, 18.0f, VT_R_SM,
          hover || u->active == id ? VT_RGBA(255, 255, 255, 255) : u->th.text);
  return changed;
}

int ui_tab(vt_ui *u, uint32_t id, float x, float y, float w, float h, const char *label,
           int selected) {
  int hover = ui_hover(u, x, y, w, h), clicked = 0;
  if (hover && u->in.mouse_pressed) u->active = id;
  if (u->active == id && u->in.mouse_released && hover) clicked = 1;
  /* The selected tab's glass is drawn by the caller (it slides between
   * tabs); here only the hover wash and the label. */
  if (!selected && hover) cv_rect(u->cv, x, y, w, h, VT_R_SM, VT_RGBA(255, 255, 255, 10));
  cv_text(u->cv, VT_FONT_BODY, x + 16.0f,
          y + (h - u->cv->fonts->f[VT_FONT_BODY].ascent -
               u->cv->fonts->f[VT_FONT_BODY].descent) * 0.5f,
          label, selected ? u->th.text : u->th.text_dim);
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
  /* One colour per finger, the same on both hands; all keep white text
   * readable. */
  static const uint32_t c[5] = {
      VT_RGBA(219, 39, 119, 255), /* pinky: pink-600 */
      VT_RGBA(217, 119, 6, 255),  /* ring: amber-600 */
      VT_RGBA(22, 163, 74, 255),  /* middle: green-600 */
      VT_RGBA(37, 99, 235, 255),  /* index: blue-600 */
      VT_RGBA(13, 148, 136, 255)  /* thumb: teal-600 */
  };
  if (finger < 0 || finger >= VT_FINGER_COUNT) return 0;
  return c[finger < 5 ? finger : 9 - finger];
}

static void kb_draw(vt_ui *u, float x, float y, float unit, const uint64_t target[4],
                    const uint64_t down[4], const uint64_t *heat, const int8_t *fingers) {
  static const kb_key *rows[5] = {k_row0, k_row1, k_row2, k_row3, k_row4};
  uint64_t max = 0;
  int r;
  float gap = unit * 0.08f;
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
      int t = bit(target, k->key), d = bit(down, k->key);
      uint32_t bg = d ? u->th.key_down : (t ? u->th.key_target : u->th.key);
      uint32_t fg = (t || d) ? u->th.accent_text : u->th.key_text;
      if (heat && max > 0 && heat[k->key] > 0) {
        /* square-root scale so rarely used keys still show */
        float v = sqrtf((float)heat[k->key] / (float)max);
        bg = ui_mix(u->th.key, u->th.accent, 0.15f + 0.85f * v);
        if (v > 0.5f) fg = u->th.accent_text;
      }
      if (fingers && t && !d && fingers[k->key] != VT_FINGER_NONE) {
        bg = ui_finger_color(fingers[k->key]);
        fg = VT_RGBA(255, 255, 255, 255);
      }
      cv_rect(u->cv, px + gap, py + gap, w - 2.0f * gap, unit - 2.0f * gap, VT_R_SM, bg);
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
        cv_text_center(u->cv,
                       (k->width > 1.0f || unit < 34.0f) ? VT_FONT_SMALL
                       : unit >= 54.0f                   ? VT_FONT_HEAD
                                                         : VT_FONT_BODY,
                       px, py, w, unit, k->label, fg);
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
