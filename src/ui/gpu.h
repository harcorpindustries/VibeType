/* Thin wgpu-native layer for the UI: device setup, a single 2D pipeline
 * (rounded rectangles, glyphs, glows and liquid glass over a blurred
 * backdrop), surface presentation and offscreen
 * rendering with read-back (used by tests). */
#ifndef VT_UI_GPU_H
#define VT_UI_GPU_H

#include <stddef.h>
#include <stdint.h>
#include <webgpu/webgpu.h>

/* What a vertex draws. For rings, u holds the thickness (pixels). */
#define VT_KIND_SHAPE 0.0f
#define VT_KIND_GLYPH 1.0f
#define VT_KIND_GLOW 2.0f
#define VT_KIND_GLASS 3.0f
#define VT_KIND_RING 4.0f

typedef struct vt_vertex {
  float x, y;        /* framebuffer pixels */
  float u, v;        /* atlas coordinates (text) */
  float lx, ly;      /* position relative to the shape centre */
  float hw, hh;      /* half size of the shape */
  float radius;      /* corner radius */
  float kind;        /* VT_KIND_* */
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
  /* Glass: the backdrop (full size) and two half-size blur targets; glass
   * samples blur[1]. dummy stands in before the first backdrop. */
  WGPURenderPipeline blur_pipeline;
  WGPUBindGroupLayout blur_bgl;
  WGPUBuffer blur_uniforms[4];
  WGPUBindGroup blur_groups[4];
  WGPUTexture backdrop, blur[2], dummy;
  WGPUTextureView backdrop_view, blur_view[2], dummy_view;
  uint32_t bd_width, bd_height;
  WGPUTextureFormat bd_format;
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

/* Draws one frame to the window surface. Commands [0, backdrop_cmds) are
 * drawn first and blurred for glass (0: no glass this frame). Returns 0, 1
 * if the surface needs reconfiguring (skip this frame), -1 on error. */
int vt_gpu_present(vt_gpu *g, const vt_vertex *verts, uint32_t nverts,
                   const vt_draw_cmd *cmds, uint32_t ncmds, uint32_t backdrop_cmds,
                   uint32_t clear_rgba);

/* Draws into an offscreen RGBA8 texture and copies the pixels to out
 * (width*height*4 bytes, rows top to bottom). */
int vt_gpu_render_offscreen(vt_gpu *g, uint32_t width, uint32_t height,
                            const vt_vertex *verts, uint32_t nverts,
                            const vt_draw_cmd *cmds, uint32_t ncmds, uint32_t backdrop_cmds,
                            uint32_t clear_rgba, uint8_t *out);

#endif
