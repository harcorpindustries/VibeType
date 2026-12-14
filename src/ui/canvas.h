/* Immediate 2D drawing in logical pixels, batched into GPU vertices. */
#ifndef VT_UI_CANVAS_H
#define VT_UI_CANVAS_H

#include <stdint.h>

#include "font.h"
#include "gpu.h"

#define VT_RGBA(r, g, b, a) \
  ((uint32_t)(r) | ((uint32_t)(g) << 8) | ((uint32_t)(b) << 16) | ((uint32_t)(a) << 24))

typedef struct vt_clip {
  float x, y, w, h;
} vt_clip;

/* One list of vertices and draw commands. */
typedef struct vt_stream {
  vt_vertex *v;
  uint32_t nv, capv;
  vt_draw_cmd *cmds;
  uint32_t ncmd, capcmd;
} vt_stream;

typedef struct vt_canvas {
  vt_fonts *fonts;
  float scale;
  float width, height; /* logical */
  vt_vertex *v;
  uint32_t nv, capv;
  vt_draw_cmd *cmds;
  uint32_t ncmd, capcmd;
  vt_clip clips[16];
  int nclip;
  /* Layers, in drawing order: the backdrop (commands [0, backdrop_cmds)),
   * the page (up to overlay_cmds) and the floating layer (the rest). Glass
   * on the page shows the backdrop; glass on the floating layer shows the
   * backdrop and the page. 0 = no such layer. */
  uint32_t backdrop_cmds, overlay_cmds;
  int layer;     /* 0 = page, 1 = floating (see cv_layer) */
  float alpha;   /* scales the opacity of what is drawn (fades); 1 by default */
  float tx, ty;  /* offset added to what is drawn next (sliding panels) */
  vt_stream ov;  /* the other layer's stream while it is not being drawn */
} vt_canvas;

void cv_begin(vt_canvas *c, float width, float height, float scale);
/* Opacity for what is drawn next (0..1), e.g. a page fading in. */
void cv_set_alpha(vt_canvas *c, float alpha);
/* Moves what is drawn next by (dx, dy) logical pixels (0, 0 to stop). */
void cv_translate(vt_canvas *c, float dx, float dy);
/* A rounded rectangle shading from left to right (colour a to b). */
void cv_rect_grad(vt_canvas *c, float x, float y, float w, float h, float radius, uint32_t a,
                  uint32_t b);
/* A straight line with round ends. */
void cv_line(vt_canvas *c, float x0, float y0, float x1, float y1, float width, uint32_t color);
void cv_rect(vt_canvas *c, float x, float y, float w, float h, float radius, uint32_t color);
/* Rounded border of thickness t. */
void cv_frame(vt_canvas *c, float x, float y, float w, float h, float radius, float t,
              uint32_t color);
/* Harc's rim: a soft light just inside the shape's edge (CSS inset 0 0 2px).
 * Every lens gets one; switches, segments, sliders, bars and fields too. */
void cv_rim(vt_canvas *c, float x, float y, float w, float h, float radius, uint32_t color);
/* Harc's lens: what lies beneath, blurred and darkened, bent at the edge
 * (page lenses only), with its rim. tint: the lens's fill, mixed in by its
 * alpha. On the page it shows the backdrop; on the floating layer, everything. */
void cv_glass(vt_canvas *c, float x, float y, float w, float h, float radius, uint32_t tint);
/* frost: 0 = clear glass, 1 = fully frosted (blurred). */
void cv_glass_ex(vt_canvas *c, float x, float y, float w, float h, float radius, uint32_t tint,
                 float frost);
/* Draw on the page (0) or the floating layer (1), which is drawn after the
 * whole page whatever the order of the calls. */
void cv_layer(vt_canvas *c, int layer);
/* Puts the floating layer after the page; call once the frame is drawn. */
void cv_finish(vt_canvas *c);
/* Soft round light, fading out from the centre (backdrop decoration). */
/* Liquid glass: two boxes melted into one piece where they come within
 * about k pixels of each other (bw = 0: just the first). */
void cv_glass_merge(vt_canvas *c, float ax, float ay, float aw, float ah, float bx, float by,
                    float bw, float bh, float radius, uint32_t tint, float frost, float k);
/* A soft shadow of a rounded box, blurred over about 2 x blur pixels. */
void cv_shadow(vt_canvas *c, float x, float y, float w, float h, float radius, float blur,
               uint32_t color);
void cv_shadow_merge(vt_canvas *c, float ax, float ay, float aw, float ah, float bx, float by,
                     float bw, float bh, float radius, float blur, float k, uint32_t color);
void cv_glow(vt_canvas *c, float cx, float cy, float radius, uint32_t color);
/* Ends the backdrop: everything drawn so far is what glass shows. */
void cv_backdrop_end(vt_canvas *c);
/* Draws text with its top-left at (x, y); returns the width. */
float cv_text(vt_canvas *c, int font, float x, float y, const char *s, uint32_t color);
float cv_text_n(vt_canvas *c, int font, float x, float y, const char *s, size_t n,
                uint32_t color);
/* Centred inside a box. */
void cv_text_center(vt_canvas *c, int font, float x, float y, float w, float h,
                    const char *s, uint32_t color);
/* A Harc icon (a VT_ICON_* code point from icons.h), 24 px, centred on
 * (cx, cy): outlined, or filled when the thing it marks is active. */
void cv_icon(vt_canvas *c, uint32_t icon, int filled, float cx, float cy, uint32_t color);
void cv_clip_push(vt_canvas *c, float x, float y, float w, float h);
void cv_clip_pop(vt_canvas *c);
void cv_free(vt_canvas *c);

#endif
