#include "canvas.h"

#include "harc_tokens.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static int grow_v(vt_canvas *c, uint32_t n) {
  if (c->nv + n > c->capv) {
    uint32_t cap = c->capv ? c->capv : 4096;
    vt_vertex *nvp;
    while (cap < c->nv + n) cap *= 2;
    nvp = (vt_vertex *)realloc(c->v, (size_t)cap * sizeof(vt_vertex));
    if (!nvp) return -1;
    c->v = nvp;
    c->capv = cap;
  }
  return 0;
}

/* Starts a new draw command whenever the scissor changes. */
static void new_cmd(vt_canvas *c) {
  vt_clip cl;
  vt_draw_cmd *d;
  if (c->ncmd == c->capcmd) {
    uint32_t cap = c->capcmd ? c->capcmd * 2 : 64;
    vt_draw_cmd *nc = (vt_draw_cmd *)realloc(c->cmds, (size_t)cap * sizeof(*nc));
    if (!nc) return;
    c->cmds = nc;
    c->capcmd = cap;
  }
  if (c->nclip > 0) cl = c->clips[c->nclip - 1];
  else {
    cl.x = 0.0f;
    cl.y = 0.0f;
    cl.w = c->width;
    cl.h = c->height;
  }
  d = &c->cmds[c->ncmd++];
  d->first = c->nv;
  d->count = 0;
  d->sx = (uint32_t)(cl.x < 0.0f ? 0.0f : cl.x * c->scale);
  d->sy = (uint32_t)(cl.y < 0.0f ? 0.0f : cl.y * c->scale);
  d->sw = (uint32_t)((cl.w < 0.0f ? 0.0f : cl.w) * c->scale + 0.5f);
  d->sh = (uint32_t)((cl.h < 0.0f ? 0.0f : cl.h) * c->scale + 0.5f);
}

void cv_begin(vt_canvas *c, float width, float height, float scale) {
  if (c->layer) cv_layer(c, 0);
  c->width = width;
  c->height = height;
  c->scale = scale;
  c->nv = 0;
  c->ncmd = 0;
  c->ov.nv = 0;
  c->ov.ncmd = 0;
  c->nclip = 0;
  c->backdrop_cmds = 0;
  c->overlay_cmds = 0;
  c->alpha = 1.0f;
  c->tx = c->ty = 0.0f;
  new_cmd(c);
}

void cv_translate(vt_canvas *c, float dx, float dy) {
  c->tx = dx;
  c->ty = dy;
}

void cv_set_alpha(vt_canvas *c, float alpha) {
  c->alpha = alpha < 0.0f ? 0.0f : alpha > 1.0f ? 1.0f : alpha;
}

static void swap_stream(vt_canvas *c) {
  vt_stream t = c->ov;
  c->ov.v = c->v;
  c->ov.nv = c->nv;
  c->ov.capv = c->capv;
  c->ov.cmds = c->cmds;
  c->ov.ncmd = c->ncmd;
  c->ov.capcmd = c->capcmd;
  c->v = t.v;
  c->nv = t.nv;
  c->capv = t.capv;
  c->cmds = t.cmds;
  c->ncmd = t.ncmd;
  c->capcmd = t.capcmd;
}

/* The layer being drawn owns the canvas arrays; the other waits in ov. */
void cv_layer(vt_canvas *c, int layer) {
  layer = layer ? 1 : 0;
  if (layer == c->layer) return;
  swap_stream(c);
  c->layer = layer;
  new_cmd(c); /* with the current clip */
}

void cv_finish(vt_canvas *c) {
  uint32_t base, i;
  if (c->layer) cv_layer(c, 0);
  if (c->ov.nv == 0) return;
  if (grow_v(c, c->ov.nv) != 0) return;
  while (c->ncmd + c->ov.ncmd > c->capcmd) {
    uint32_t cap = c->capcmd ? c->capcmd * 2 : 64;
    vt_draw_cmd *nc = (vt_draw_cmd *)realloc(c->cmds, (size_t)cap * sizeof(*nc));
    if (!nc) return;
    c->cmds = nc;
    c->capcmd = cap;
  }
  base = c->nv;
  memcpy(c->v + c->nv, c->ov.v, (size_t)c->ov.nv * sizeof(vt_vertex));
  c->nv += c->ov.nv;
  c->overlay_cmds = c->ncmd;
  for (i = 0; i < c->ov.ncmd; i++) {
    vt_draw_cmd d = c->ov.cmds[i];
    d.first += base;
    c->cmds[c->ncmd++] = d;
  }
  c->ov.nv = 0;
  c->ov.ncmd = 0;
}

/* One quad covering [x0,y0]-[x1,y1] (logical pixels) for a shape centred
 * at (cx, cy) with half size (hw, hh); m: an optional second box (centre,
 * half size; mw = 0 for none) the shape melts into. */
static void emit(vt_canvas *c, float x0, float y0, float x1, float y1, float cx, float cy,
                 float hw, float hh, float radius, float kind, float u0, float v0, float u1,
                 float v1, const float *m, uint32_t color) {
  vt_vertex q[4];
  static const int order[6] = {0, 1, 2, 0, 2, 3};
  float s = c->scale;
  int i;
  if (grow_v(c, 6) != 0) return;
  if (c->alpha < 1.0f) {
    uint32_t a = (uint32_t)((float)(color >> 24) * c->alpha + 0.5f);
    color = (color & 0x00FFFFFFu) | (a << 24);
  }
  for (i = 0; i < 4; i++) {
    int right = (i == 1 || i == 2), bottom = (i >= 2);
    float px = right ? x1 : x0, py = bottom ? y1 : y0;
    q[i].x = (px + c->tx) * s;
    q[i].y = (py + c->ty) * s;
    q[i].u = right ? u1 : u0;
    q[i].v = bottom ? v1 : v0;
    q[i].lx = (px - cx) * s;
    q[i].ly = (py - cy) * s;
    q[i].hw = hw * s;
    q[i].hh = hh * s;
    q[i].radius = radius * s;
    q[i].kind = kind;
    if (m && m[2] > 0.0f && m[3] > 0.0f) {
      q[i].mx = (m[0] - cx) * s;
      q[i].my = (m[1] - cy) * s;
      q[i].mw = m[2] * s;
      q[i].mh = m[3] * s;
    } else {
      q[i].mx = q[i].my = q[i].mw = q[i].mh = 0.0f;
    }
    q[i].color = color;
  }
  for (i = 0; i < 6; i++) c->v[c->nv++] = q[order[i]];
  c->cmds[c->ncmd - 1].count += 6;
}

void cv_rect_grad(vt_canvas *c, float x, float y, float w, float h, float radius, uint32_t a,
                  uint32_t b) {
  uint32_t n0;
  if (w <= 0.0f || h <= 0.0f) return;
  n0 = c->nv;
  cv_rect(c, x, y, w, h, radius, a);
  if (c->nv == n0 + 6) {
    /* recolour the right-hand corners (the quad's vertices 1 and 2) */
    uint32_t i, bb = b;
    if (c->alpha < 1.0f)
      bb = (b & 0x00FFFFFFu) | ((uint32_t)((float)(b >> 24) * c->alpha + 0.5f) << 24);
    for (i = n0; i < n0 + 6; i++)
      if (c->v[i].lx > 0.0f) c->v[i].color = bb;
  }
}

static void quad(vt_canvas *c, float x0, float y0, float x1, float y1, float u0, float v0,
                 float u1, float v1, float radius, float kind, uint32_t color) {
  emit(c, x0, y0, x1, y1, (x0 + x1) * 0.5f, (y0 + y1) * 0.5f, (x1 - x0) * 0.5f,
       (y1 - y0) * 0.5f, radius, kind, u0, v0, u1, v1, NULL, color);
}

void cv_rect(vt_canvas *c, float x, float y, float w, float h, float radius, uint32_t color) {
  float r = radius;
  if (w <= 0.0f || h <= 0.0f) return;
  if (r * 2.0f > w) r = w * 0.5f;
  if (r * 2.0f > h) r = h * 0.5f;
  quad(c, x, y, x + w, y + h, 0.0f, 0.0f, 0.0f, 0.0f, r, VT_KIND_SHAPE, color);
}

static float fit_radius(float r, float w, float h) {
  if (r * 2.0f > w) r = w * 0.5f;
  if (r * 2.0f > h) r = h * 0.5f;
  return r;
}

void cv_frame(vt_canvas *c, float x, float y, float w, float h, float radius, float t,
              uint32_t color) {
  /* A rounded ring: the shader cuts out the inside (thickness in u). */
  if (w <= 0.0f || h <= 0.0f) return;
  quad(c, x, y, x + w, y + h, t * c->scale, 0.0f, t * c->scale, 0.0f, fit_radius(radius, w, h),
       VT_KIND_RING, color);
}

void cv_rim(vt_canvas *c, float x, float y, float w, float h, float radius, uint32_t color) {
  /* Harc's rim: box-shadow inset 0 0 2px, a 2 px blur inside the edge */
  if (w <= 0.0f || h <= 0.0f) return;
  quad(c, x, y, x + w, y + h, 2.0f * c->scale, 0.0f, 2.0f * c->scale, 0.0f,
       fit_radius(radius, w, h), VT_KIND_RIM, color);
}

void cv_glass_ex(vt_canvas *c, float x, float y, float w, float h, float radius, uint32_t tint,
                 float frost) {
  if (w <= 0.0f || h <= 0.0f) return;
  quad(c, x, y, x + w, y + h, frost, 0.0f, frost, 0.0f, fit_radius(radius, w, h),
       c->layer ? VT_KIND_GLASS2 : VT_KIND_GLASS, tint);
  cv_rim(c, x, y, w, h, radius, HARC_MATERIAL_RIM_EDGE); /* every lens has its rim */
}

void cv_glass(vt_canvas *c, float x, float y, float w, float h, float radius, uint32_t tint) {
  /* Panels on the page are well frosted; floating glass is clearer, so
   * what passes beneath stays visible. */
  cv_glass_ex(c, x, y, w, h, radius, tint, c->layer ? 0.35f : 0.85f);
}

/* Two boxes as one melted shape: the quad covers both (plus room for the
 * bridge and, for shadows, the blur), centred on the first. */
static void melted(vt_canvas *c, float ax, float ay, float aw, float ah, float bx, float by,
                   float bw, float bh, float radius, float kind, float u, float k, float pad,
                   uint32_t color) {
  float m[4], x0 = ax, y0 = ay, x1 = ax + aw, y1 = ay + ah, r = fit_radius(radius, aw, ah);
  int two = bw > 0.5f && bh > 0.5f;
  if (aw <= 0.0f || ah <= 0.0f) return;
  if (two) {
    float br = fit_radius(radius, bw, bh);
    if (br < r) r = br;
    if (bx < x0) x0 = bx;
    if (by < y0) y0 = by;
    if (bx + bw > x1) x1 = bx + bw;
    if (by + bh > y1) y1 = by + bh;
    m[0] = bx + bw * 0.5f;
    m[1] = by + bh * 0.5f;
    m[2] = bw * 0.5f;
    m[3] = bh * 0.5f;
  }
  emit(c, x0 - pad, y0 - pad, x1 + pad, y1 + pad, ax + aw * 0.5f, ay + ah * 0.5f, aw * 0.5f,
       ah * 0.5f, r, kind, u, k * c->scale, u, k * c->scale, two ? m : NULL, color);
}

void cv_glass_merge(vt_canvas *c, float ax, float ay, float aw, float ah, float bx, float by,
                    float bw, float bh, float radius, uint32_t tint, float frost, float k) {
  melted(c, ax, ay, aw, ah, bx, by, bw, bh, radius, c->layer ? VT_KIND_GLASS2 : VT_KIND_GLASS,
         frost, k, 1.0f, tint);
  melted(c, ax, ay, aw, ah, bx, by, bw, bh, radius, VT_KIND_RIM, 2.0f * c->scale, k, 1.0f,
         HARC_MATERIAL_RIM_EDGE);
}

void cv_shadow(vt_canvas *c, float x, float y, float w, float h, float radius, float blur,
               uint32_t color) {
  cv_shadow_merge(c, x, y, w, h, 0.0f, 0.0f, 0.0f, 0.0f, radius, blur, 0.0f, color);
}

void cv_shadow_merge(vt_canvas *c, float ax, float ay, float aw, float ah, float bx, float by,
                     float bw, float bh, float radius, float blur, float k, uint32_t color) {
  if (blur < 1.0f) blur = 1.0f;
  melted(c, ax, ay, aw, ah, bx, by, bw, bh, radius, VT_KIND_SHADOW, blur * c->scale, k,
         blur + 1.0f, color);
}

void cv_line(vt_canvas *c, float x0, float y0, float x1, float y1, float width, uint32_t color) {
  /* a rounded box along the line: corners rotated, local coordinates in
   * the line's own frame */
  vt_vertex q[4];
  static const int order[6] = {0, 1, 2, 0, 2, 3};
  float dx = x1 - x0, dy = y1 - y0, len = sqrtf(dx * dx + dy * dy), hw = width * 0.5f, hl, s = c->scale;
  float ux, uy, cx, cy;
  int i;
  if (len < 0.01f || width <= 0.0f || grow_v(c, 6) != 0) return;
  if (c->alpha < 1.0f) {
    uint32_t a = (uint32_t)((float)(color >> 24) * c->alpha + 0.5f);
    color = (color & 0x00FFFFFFu) | (a << 24);
  }
  ux = dx / len;
  uy = dy / len;
  hl = len * 0.5f + hw;
  cx = (x0 + x1) * 0.5f + c->tx;
  cy = (y0 + y1) * 0.5f + c->ty;
  for (i = 0; i < 4; i++) {
    float la = (i == 1 || i == 2) ? hl : -hl, lb = (i >= 2) ? hw : -hw;
    q[i].x = (cx + ux * la - uy * lb) * s;
    q[i].y = (cy + uy * la + ux * lb) * s;
    q[i].u = q[i].v = 0.0f;
    q[i].lx = la * s;
    q[i].ly = lb * s;
    q[i].hw = hl * s;
    q[i].hh = hw * s;
    q[i].radius = hw * s;
    q[i].kind = VT_KIND_SHAPE;
    q[i].mx = q[i].my = q[i].mw = q[i].mh = 0.0f;
    q[i].color = color;
  }
  for (i = 0; i < 6; i++) c->v[c->nv++] = q[order[i]];
  c->cmds[c->ncmd - 1].count += 6;
}

void cv_glow(vt_canvas *c, float cx, float cy, float radius, uint32_t color) {
  if (radius <= 0.0f) return;
  quad(c, cx - radius, cy - radius, cx + radius, cy + radius, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
       VT_KIND_GLOW, color);
}

void cv_backdrop_end(vt_canvas *c) {
  new_cmd(c);
  c->backdrop_cmds = c->ncmd - 1;
}

float cv_text_n(vt_canvas *c, int font, float x, float y, const char *s, size_t n,
                uint32_t color) {
  const vt_font *f = &c->fonts->f[font];
  size_t count = 0, i;
  float width = 0.0f, inv = 1.0f / (64.0f * c->fonts->scale);
  const vt_shaped *gs = vt_text_shape(c->fonts, font, s, n, &count, &width);
  /* The baseline sits on a whole device pixel, so glyphs stay sharp. */
  float sc = c->scale > 0.0f ? c->scale : 1.0f;
  float bx = roundf(x * sc) / sc, base = roundf((y + f->ascent) * sc) / sc;
  for (i = 0; i < count; i++) {
    const vt_glyph *g = vt_font_glyph(c->fonts, font, &gs[i]);
    float px, py;
    if (!g) continue;
    px = bx + roundf((float)gs[i].x * inv * sc) / sc;
    py = base + roundf((float)gs[i].y * inv * sc) / sc;
    quad(c, px + g->x0, py + g->y0, px + g->x1, py + g->y1, g->u0, g->v0, g->u1, g->v1, 0.0f,
         VT_KIND_GLYPH, color);
  }
  return width;
}

float cv_text(vt_canvas *c, int font, float x, float y, const char *s, uint32_t color) {
  return cv_text_n(c, font, x, y, s, strlen(s), color);
}

void cv_text_center(vt_canvas *c, int font, float x, float y, float w, float h,
                    const char *s, uint32_t color) {
  const vt_font *f = &c->fonts->f[font];
  float tw = vt_text_width(c->fonts, font, s);
  float th = f->ascent + f->descent;
  cv_text(c, font, x + (w - tw) * 0.5f, y + (h - th) * 0.5f, s, color);
}

void cv_icon(vt_canvas *c, uint32_t icon, int filled, float cx, float cy, uint32_t color) {
  /* The icons fill a square em from the baseline up (Material Symbols:
   * 960 units), so the em box is centred on (cx, cy). */
  int font = filled ? VT_FONT_ICON_FILL : VT_FONT_ICON;
  const vt_font *f = &c->fonts->f[font];
  char s[4];
  size_t n;
  if (icon < 0x800) return; /* icons live in the private-use area */
  if (icon < 0x10000) {
    s[0] = (char)(0xE0 | (icon >> 12));
    s[1] = (char)(0x80 | ((icon >> 6) & 0x3F));
    s[2] = (char)(0x80 | (icon & 0x3F));
    n = 3;
  } else {
    s[0] = (char)(0xF0 | (icon >> 18));
    s[1] = (char)(0x80 | ((icon >> 12) & 0x3F));
    s[2] = (char)(0x80 | ((icon >> 6) & 0x3F));
    s[3] = (char)(0x80 | (icon & 0x3F));
    n = 4;
  }
  (void)cv_text_n(c, font, cx - f->size * 0.5f, cy + f->size * 0.5f - f->ascent, s, n, color);
}

void cv_clip_push(vt_canvas *c, float x, float y, float w, float h) {
  vt_clip n;
  n.x = x;
  n.y = y;
  n.w = w;
  n.h = h;
  if (c->nclip > 0) { /* intersect with the current clip */
    vt_clip p = c->clips[c->nclip - 1];
    float x1 = n.x + n.w, y1 = n.y + n.h;
    if (n.x < p.x) n.x = p.x;
    if (n.y < p.y) n.y = p.y;
    if (x1 > p.x + p.w) x1 = p.x + p.w;
    if (y1 > p.y + p.h) y1 = p.y + p.h;
    n.w = x1 > n.x ? x1 - n.x : 0.0f;
    n.h = y1 > n.y ? y1 - n.y : 0.0f;
  }
  if (c->nclip < 16) c->clips[c->nclip++] = n;
  new_cmd(c);
}

void cv_clip_pop(vt_canvas *c) {
  if (c->nclip > 0) c->nclip--;
  new_cmd(c);
}

void cv_free(vt_canvas *c) {
  if (c->layer) cv_layer(c, 0);
  free(c->v);
  free(c->cmds);
  free(c->ov.v);
  free(c->ov.cmds);
  memset(c, 0, sizeof(*c));
}
