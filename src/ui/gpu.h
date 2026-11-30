/* Thin wgpu-native layer for the UI: device setup, a single 2D pipeline
 * (rounded rectangles + glyphs), surface presentation and offscreen
 * rendering with read-back (used by tests). */
#ifndef VT_UI_GPU_H
#define VT_UI_GPU_H

#include <stddef.h>
#include <stdint.h>
#include <webgpu/webgpu.h>

typedef struct vt_vertex {
  float x, y;        /* framebuffer pixels */
  float u, v;        /* atlas coordinates (text) */
  float lx, ly;      /* position relative to the shape centre */
  float hw, hh;      /* half size of the shape */
  float radius;      /* corner radius */
  float kind;        /* 0 = shape, 1 = glyph */
  uint32_t color;    /* RGBA8, R in the lowest byte */
} vt_vertex;

typedef struct vt_draw_cmd {
  uint32_t first, count;            /* vertices */
  uint32_t sx, sy, sw, sh;          /* scissor (framebuffer pixels) */
} vt_draw_cmd;

typedef struct vt_gpu {
  WGPUInstance instance;
  WGPUSurface surface; /* NULL when headless */
  WGPUAdapter adapter;
  WGPUDevice device;
  WGPUQueue queue;
  WGPUTextureFormat format;
  WGPURenderPipeline pipeline;
  WGPUBindGroupLayout bgl;
  WGPUBindGroup bind_group;
  WGPUBuffer uniforms;
  WGPUBuffer vbuf;
  uint64_t vbuf_size;
  WGPUTexture atlas;
  WGPUTextureView atlas_view;
  WGPUSampler sampler;
  uint32_t width, height;
  char adapter_name[128];
  char error[256];
} vt_gpu;

/* surface_chain: platform surface source (see surface_*.c), or NULL for a
 * headless device. */
int vt_gpu_init(vt_gpu *g, const WGPUChainedStruct *surface_chain, char *err,
                size_t errlen);
void vt_gpu_shutdown(vt_gpu *g);

/* Uploads the 8-bit glyph atlas (creates the texture on first use). */
int vt_gpu_set_atlas(vt_gpu *g, const uint8_t *pixels, uint32_t w, uint32_t h);

void vt_gpu_resize(vt_gpu *g, uint32_t width, uint32_t height);

/* Draws one frame to the window surface. Returns 0, 1 if the surface
 * needs reconfiguring (skip this frame), -1 on error. */
int vt_gpu_present(vt_gpu *g, const vt_vertex *verts, uint32_t nverts,
                   const vt_draw_cmd *cmds, uint32_t ncmds, uint32_t clear_rgba);

/* Draws into an offscreen RGBA8 texture and copies the pixels to out
 * (width*height*4 bytes, rows top to bottom). */
int vt_gpu_render_offscreen(vt_gpu *g, uint32_t width, uint32_t height,
                            const vt_vertex *verts, uint32_t nverts,
                            const vt_draw_cmd *cmds, uint32_t ncmds,
                            uint32_t clear_rgba, uint8_t *out);

#endif
