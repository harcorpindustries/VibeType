/* Thin wgpu-native layer for the UI: device setup, a single 2D pipeline
 * (rounded rectangles, glyphs, glows and liquid glass over a blurred
 * backdrop), surface presentation and offscreen
 * rendering with read-back (used by tests). */
#ifndef VT_UI_GPU_H
#define VT_UI_GPU_H

#include <stddef.h>
#include <stdint.h>
#include <webgpu/webgpu.h>

#include "font.h"

/* What a vertex draws. For rings, u holds the thickness (pixels); for
 * glass, how frosted it is (0..1). */
#define VT_KIND_SHAPE 0.0f
#define VT_KIND_GLYPH 1.0f
#define VT_KIND_GLOW 2.0f
#define VT_KIND_GLASS 3.0f
#define VT_KIND_RING 4.0f
#define VT_KIND_GLASS2 5.0f /* glass on the floating layer */
#define VT_KIND_SHADOW 6.0f /* soft shadow: u is the blur (pixels) */
#define VT_KIND_RIM 7.0f    /* Harc's rim: an inset edge glow, u is its blur (pixels) */

typedef struct vt_vertex {
  float x, y;        /* framebuffer pixels */
  float u, v;        /* atlas coordinates (text) */
  float lx, ly;      /* position relative to the shape centre */
  float hw, hh;      /* half size of the shape */
  float radius;      /* corner radius */
  float kind;        /* VT_KIND_* */
  /* A second rounded box the shape melts into (glass, shadows): its centre
   * relative to this shape's centre and its half size; mw = 0 for none.
   * v then holds how far the two flow together (pixels). */
  float mx, my, mw, mh;
  uint32_t color;    /* RGBA8, R in the lowest byte */
} vt_vertex;

typedef struct vt_draw_cmd {
  uint32_t first, count;            /* vertices */
  uint32_t sx, sy, sw, sh;          /* scissor (framebuffer pixels) */
} vt_draw_cmd;

/* One frame: where its layers start (see vt_canvas) and the clear colour. */
typedef struct vt_gpu_frame {
  uint32_t backdrop_cmds, overlay_cmds;
  uint32_t clear;         /* RGBA8 */
  int transparent;        /* the window is see-through */
  float glass_floor;      /* see-through: how strongly glass shows over the desktop (0..1) */
  float scale;            /* device pixels per layout pixel (0: 1) */
} vt_gpu_frame;

typedef struct vt_gpu {
  WGPUInstance instance;
  WGPUSurface surface; /* NULL when headless */
  WGPUAdapter adapter;
  WGPUDevice device;
  WGPUQueue queue;
  WGPUTextureFormat format;
  WGPUCompositeAlphaMode alpha_mode;
  int transparent; /* the surface blends with what is behind the window */
  WGPURenderPipeline pipeline;
  WGPUBindGroupLayout bgl;
  WGPUBindGroup groups[3]; /* while drawing snapshot A, snapshot B, the frame */
  WGPUBuffer uniforms;
  WGPUBuffer vbuf;
  uint64_t vbuf_size;
  WGPUTexture atlas;
  WGPUTextureView atlas_view;
  uint32_t atlas_w, atlas_h;
  vt_fonts *fonts; /* uploaded before each frame when its atlas changed */
  WGPUSampler sampler;
  /* Glass: snapshots A and B, sharp (full size) and blurred (half size,
   * ping-pong); dummy stands in before the first snapshot. */
  WGPURenderPipeline blur_pipeline;
  WGPUBindGroupLayout blur_bgl;
  WGPUBuffer blur_uniforms[4];
  WGPUBindGroup blur_groups[2][4];
  WGPUTexture snap[2], blur[2][2], dummy;
  WGPUTextureView snap_view[2], blur_view[2][2], dummy_view;
  uint32_t bd_width, bd_height;
  WGPUTextureFormat bd_format;
  uint32_t width, height;
  char adapter_name[128];
  char error[256];
} vt_gpu;

/* surface_chain: platform surface source (see surface_*.c), or NULL for a
 * headless device. want_transparent: ask for a surface that blends with
 * the desktop (g->transparent says whether it does). */
int vt_gpu_init(vt_gpu *g, const WGPUChainedStruct *surface_chain, int want_transparent,
                char *err, size_t errlen);
void vt_gpu_shutdown(vt_gpu *g);

/* Uploads the 8-bit glyph atlas (makes the texture on first use, or when
 * its size changes). */
int vt_gpu_set_atlas(vt_gpu *g, const uint8_t *pixels, uint32_t w, uint32_t h);
/* Draws text from these fonts: their atlas is uploaded before each frame
 * whenever glyphs were added to it. */
void vt_gpu_use_fonts(vt_gpu *g, vt_fonts *fs);

void vt_gpu_resize(vt_gpu *g, uint32_t width, uint32_t height);

/* Draws one frame to the window surface. Returns 0, 1 if the surface
 * needs reconfiguring (skip this frame), -1 on error. */
int vt_gpu_present(vt_gpu *g, const vt_vertex *verts, uint32_t nverts, const vt_draw_cmd *cmds,
                   uint32_t ncmds, const vt_gpu_frame *f);
/* Draws into an offscreen RGBA8 texture and copies the pixels to out
 * (width*height*4 bytes, rows top to bottom). */
int vt_gpu_render_offscreen(vt_gpu *g, uint32_t width, uint32_t height, const vt_vertex *verts,
                            uint32_t nverts, const vt_draw_cmd *cmds, uint32_t ncmds,
                            const vt_gpu_frame *f, uint8_t *out);

#endif
