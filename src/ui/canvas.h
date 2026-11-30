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
} vt_canvas;

void cv_begin(vt_canvas *c, float width, float height, float scale);
void cv_rect(vt_canvas *c, float x, float y, float w, float h, float radius, uint32_t color);
/* Border drawn as a ring of the given thickness. */
void cv_frame(vt_canvas *c, float x, float y, float w, float h, float radius, float t,
              uint32_t color);
/* Draws text with its top-left at (x, y); returns the width. */
float cv_text(vt_canvas *c, int font, float x, float y, const char *s, uint32_t color);
float cv_text_n(vt_canvas *c, int font, float x, float y, const char *s, size_t n,
                uint32_t color);
/* Centred inside a box. */
void cv_text_center(vt_canvas *c, int font, float x, float y, float w, float h,
                    const char *s, uint32_t color);
void cv_clip_push(vt_canvas *c, float x, float y, float w, float h);
void cv_clip_pop(vt_canvas *c);
void cv_free(vt_canvas *c);

#endif
