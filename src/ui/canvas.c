#include "canvas.h"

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
  new_cmd(c);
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

static void quad(vt_canvas *c, float x0, float y0, float x1, float y1, float u0, float v0,
                 float u1, float v1, float radius, float kind, uint32_t color) {
  vt_vertex q[4];
  static const int order[6] = {0, 1, 2, 0, 2, 3};
  float s = c->scale, hw = (x1 - x0) * 0.5f * s, hh = (y1 - y0) * 0.5f * s;
  int i;
  if (grow_v(c, 6) != 0) return;
  if (c->alpha < 1.0f) {
    uint32_t a = (uint32_t)((float)(color >> 24) * c->alpha + 0.5f);
    color = (color & 0x00FFFFFFu) | (a << 24);
  }
  for (i = 0; i < 4; i++) {
    int right = (i == 1 || i == 2), bottom = (i >= 2);
    q[i].x = (right ? x1 : x0) * s;
    q[i].y = (bottom ? y1 : y0) * s;
    q[i].u = right ? u1 : u0;
    q[i].v = bottom ? v1 : v0;
    q[i].lx = right ? hw : -hw;
    q[i].ly = bottom ? hh : -hh;
    q[i].hw = hw;
    q[i].hh = hh;
    q[i].radius = radius * s;
    q[i].kind = kind;
    q[i].color = color;
  }
  for (i = 0; i < 6; i++) c->v[c->nv++] = q[order[i]];
  c->cmds[c->ncmd - 1].count += 6;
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

void cv_glass_ex(vt_canvas *c, float x, float y, float w, float h, float radius, uint32_t tint,
                 float frost) {
  if (w <= 0.0f || h <= 0.0f) return;
  quad(c, x, y, x + w, y + h, frost, 0.0f, frost, 0.0f, fit_radius(radius, w, h),
       c->layer ? VT_KIND_GLASS2 : VT_KIND_GLASS, tint);
}

void cv_glass(vt_canvas *c, float x, float y, float w, float h, float radius, uint32_t tint) {
  /* Panels on the page are well frosted; floating glass is clearer, so
   * what passes beneath stays visible. */
  cv_glass_ex(c, x, y, w, h, radius, tint, c->layer ? 0.35f : 0.85f);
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
  const char *end = s + n;
  float pen = x, base = y + f->ascent;
  while (s < end && *s) {
    uint32_t cp = vt_utf8_next(&s);
    const vt_glyph *g = vt_font_glyph(f, cp);
    if (cp != ' ' && g->x1 > g->x0)
      quad(c, pen + g->x0, base + g->y0, pen + g->x1, base + g->y1, g->u0, g->v0, g->u1, g->v1,
           0.0f, VT_KIND_GLYPH, color);
    pen += g->advance;
  }
  return pen - x;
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
