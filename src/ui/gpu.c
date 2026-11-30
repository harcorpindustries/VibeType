#include "gpu.h"

#include <webgpu/wgpu.h> /* wgpuDevicePoll */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char k_shader[] =
    "struct U { size: vec2<f32>, pad: vec2<f32> };\n"
    "@group(0) @binding(0) var<uniform> u: U;\n"
    "@group(0) @binding(1) var atlas: texture_2d<f32>;\n"
    "@group(0) @binding(2) var samp: sampler;\n"
    "struct VIn {\n"
    "  @location(0) pos: vec2<f32>, @location(1) uv: vec2<f32>,\n"
    "  @location(2) local: vec2<f32>, @location(3) half_size: vec2<f32>,\n"
    "  @location(4) params: vec2<f32>, @location(5) color: vec4<f32> };\n"
    "struct VOut {\n"
    "  @builtin(position) pos: vec4<f32>, @location(0) uv: vec2<f32>,\n"
    "  @location(1) local: vec2<f32>, @location(2) half_size: vec2<f32>,\n"
    "  @location(3) params: vec2<f32>, @location(4) color: vec4<f32> };\n"
    "@vertex fn vs(i: VIn) -> VOut {\n"
    "  var o: VOut;\n"
    "  o.pos = vec4<f32>(i.pos.x / u.size.x * 2.0 - 1.0, 1.0 - i.pos.y / u.size.y * 2.0, 0.0, 1.0);\n"
    "  o.uv = i.uv; o.local = i.local; o.half_size = i.half_size;\n"
    "  o.params = i.params; o.color = i.color;\n"
    "  return o;\n"
    "}\n"
    "@fragment fn fs(i: VOut) -> @location(0) vec4<f32> {\n"
    "  let glyph = textureSample(atlas, samp, i.uv).r;\n"
    "  let r = i.params.x;\n"
    "  let q = abs(i.local) - i.half_size + vec2<f32>(r, r);\n"
    "  let d = length(max(q, vec2<f32>(0.0, 0.0))) + min(max(q.x, q.y), 0.0) - r;\n"
    "  let shape = clamp(0.5 - d, 0.0, 1.0);\n"
    "  let a = select(shape, glyph, i.params.y > 0.5);\n"
    "  return vec4<f32>(i.color.rgb, i.color.a * a);\n"
    "}\n";

static WGPUStringView sv(const char *s) {
  WGPUStringView v;
  v.data = s;
  v.length = WGPU_STRLEN;
  return v;
}

/* ---- device setup ---------------------------------------------------- */

typedef struct {
  int done;
  WGPUAdapter adapter;
  WGPUDevice device;
  char msg[200];
} req_state;

static void on_adapter(WGPURequestAdapterStatus status, WGPUAdapter adapter,
                       WGPUStringView message, void *u1, void *u2) {
  req_state *st = (req_state *)u1;
  (void)u2;
  if (status == WGPURequestAdapterStatus_Success) st->adapter = adapter;
  else if (message.data)
    snprintf(st->msg, sizeof(st->msg), "%.*s", (int)(message.length == WGPU_STRLEN ? strlen(message.data) : message.length), message.data);
  st->done = 1;
}

static void on_device(WGPURequestDeviceStatus status, WGPUDevice device,
                      WGPUStringView message, void *u1, void *u2) {
  req_state *st = (req_state *)u1;
  (void)u2;
  if (status == WGPURequestDeviceStatus_Success) st->device = device;
  else if (message.data)
    snprintf(st->msg, sizeof(st->msg), "%.*s", (int)(message.length == WGPU_STRLEN ? strlen(message.data) : message.length), message.data);
  st->done = 1;
}

static void on_error(WGPUDevice const *device, WGPUErrorType type,
                     WGPUStringView message, void *u1, void *u2) {
  vt_gpu *g = (vt_gpu *)u1;
  (void)device;
  (void)u2;
  if (message.data) {
    snprintf(g->error, sizeof(g->error), "gpu error %d: %.*s", (int)type,
             (int)(message.length == WGPU_STRLEN ? strlen(message.data) : message.length),
             message.data);
    fprintf(stderr, "%s\n", g->error);
  }
}

static int wait_done(vt_gpu *g, req_state *st) {
  int i;
  for (i = 0; i < 100000 && !st->done; i++) wgpuInstanceProcessEvents(g->instance);
  return st->done;
}

static int create_pipeline(vt_gpu *g, WGPUTextureFormat format) {
  WGPUShaderSourceWGSL wgsl = WGPU_SHADER_SOURCE_WGSL_INIT;
  WGPUShaderModuleDescriptor smd = WGPU_SHADER_MODULE_DESCRIPTOR_INIT;
  WGPUShaderModule sm;
  WGPUBindGroupLayoutEntry e[3];
  WGPUBindGroupLayoutDescriptor bgld = WGPU_BIND_GROUP_LAYOUT_DESCRIPTOR_INIT;
  WGPUPipelineLayoutDescriptor pld = WGPU_PIPELINE_LAYOUT_DESCRIPTOR_INIT;
  WGPUPipelineLayout pl;
  WGPUVertexAttribute attrs[6];
  WGPUVertexBufferLayout vbl = WGPU_VERTEX_BUFFER_LAYOUT_INIT;
  WGPUBlendState blend = WGPU_BLEND_STATE_INIT;
  WGPUColorTargetState target = WGPU_COLOR_TARGET_STATE_INIT;
  WGPUFragmentState fs = WGPU_FRAGMENT_STATE_INIT;
  WGPURenderPipelineDescriptor rpd = WGPU_RENDER_PIPELINE_DESCRIPTOR_INIT;
  int i;

  if (g->pipeline) wgpuRenderPipelineRelease(g->pipeline);
  g->pipeline = NULL;

  wgsl.code = sv(k_shader);
  smd.nextInChain = &wgsl.chain;
  smd.label = sv("vibetype-2d");
  sm = wgpuDeviceCreateShaderModule(g->device, &smd);
  if (!sm) return -1;

  if (!g->bgl) {
    for (i = 0; i < 3; i++) {
      WGPUBindGroupLayoutEntry z = WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT;
      e[i] = z;
      e[i].binding = (uint32_t)i;
      e[i].visibility = WGPUShaderStage_Vertex | WGPUShaderStage_Fragment;
    }
    e[0].buffer.type = WGPUBufferBindingType_Uniform;
    e[1].texture.sampleType = WGPUTextureSampleType_Float;
    e[1].texture.viewDimension = WGPUTextureViewDimension_2D;
    e[2].sampler.type = WGPUSamplerBindingType_Filtering;
    bgld.entryCount = 3;
    bgld.entries = e;
    g->bgl = wgpuDeviceCreateBindGroupLayout(g->device, &bgld);
  }
  pld.bindGroupLayoutCount = 1;
  pld.bindGroupLayouts = &g->bgl;
  pl = wgpuDeviceCreatePipelineLayout(g->device, &pld);

  for (i = 0; i < 6; i++) {
    WGPUVertexAttribute z = WGPU_VERTEX_ATTRIBUTE_INIT;
    attrs[i] = z;
    attrs[i].shaderLocation = (uint32_t)i;
  }
  attrs[0].format = WGPUVertexFormat_Float32x2;
  attrs[0].offset = offsetof(vt_vertex, x);
  attrs[1].format = WGPUVertexFormat_Float32x2;
  attrs[1].offset = offsetof(vt_vertex, u);
  attrs[2].format = WGPUVertexFormat_Float32x2;
  attrs[2].offset = offsetof(vt_vertex, lx);
  attrs[3].format = WGPUVertexFormat_Float32x2;
  attrs[3].offset = offsetof(vt_vertex, hw);
  attrs[4].format = WGPUVertexFormat_Float32x2;
  attrs[4].offset = offsetof(vt_vertex, radius);
  attrs[5].format = WGPUVertexFormat_Unorm8x4;
  attrs[5].offset = offsetof(vt_vertex, color);
  vbl.stepMode = WGPUVertexStepMode_Vertex;
  vbl.arrayStride = sizeof(vt_vertex);
  vbl.attributeCount = 6;
  vbl.attributes = attrs;

  blend.color.operation = WGPUBlendOperation_Add;
  blend.color.srcFactor = WGPUBlendFactor_SrcAlpha;
  blend.color.dstFactor = WGPUBlendFactor_OneMinusSrcAlpha;
  blend.alpha.operation = WGPUBlendOperation_Add;
  blend.alpha.srcFactor = WGPUBlendFactor_One;
  blend.alpha.dstFactor = WGPUBlendFactor_OneMinusSrcAlpha;
  target.format = format;
  target.blend = &blend;
  target.writeMask = WGPUColorWriteMask_All;
  fs.module = sm;
  fs.entryPoint = sv("fs");
  fs.targetCount = 1;
  fs.targets = &target;

  rpd.label = sv("vibetype-2d");
  rpd.layout = pl;
  rpd.vertex.module = sm;
  rpd.vertex.entryPoint = sv("vs");
  rpd.vertex.bufferCount = 1;
  rpd.vertex.buffers = &vbl;
  rpd.primitive.topology = WGPUPrimitiveTopology_TriangleList;
  rpd.primitive.cullMode = WGPUCullMode_None;
  rpd.multisample.count = 1;
  rpd.multisample.mask = 0xFFFFFFFFu;
  rpd.fragment = &fs;
  g->pipeline = wgpuDeviceCreateRenderPipeline(g->device, &rpd);
  wgpuPipelineLayoutRelease(pl);
  wgpuShaderModuleRelease(sm);
  g->format = format;
  return g->pipeline ? 0 : -1;
}

static void rebuild_bind_group(vt_gpu *g) {
  WGPUBindGroupEntry be[3];
  WGPUBindGroupDescriptor bgd = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
  int i;
  if (!g->atlas_view) return;
  if (g->bind_group) wgpuBindGroupRelease(g->bind_group);
  for (i = 0; i < 3; i++) {
    WGPUBindGroupEntry z = WGPU_BIND_GROUP_ENTRY_INIT;
    be[i] = z;
    be[i].binding = (uint32_t)i;
  }
  be[0].buffer = g->uniforms;
  be[0].size = 16;
  be[1].textureView = g->atlas_view;
  be[2].sampler = g->sampler;
  bgd.layout = g->bgl;
  bgd.entryCount = 3;
  bgd.entries = be;
  g->bind_group = wgpuDeviceCreateBindGroup(g->device, &bgd);
}

int vt_gpu_init(vt_gpu *g, const WGPUChainedStruct *surface_chain, char *err,
                size_t errlen) {
  WGPURequestAdapterOptions ao = WGPU_REQUEST_ADAPTER_OPTIONS_INIT;
  WGPURequestAdapterCallbackInfo aci = WGPU_REQUEST_ADAPTER_CALLBACK_INFO_INIT;
  WGPUDeviceDescriptor dd = WGPU_DEVICE_DESCRIPTOR_INIT;
  WGPURequestDeviceCallbackInfo dci = WGPU_REQUEST_DEVICE_CALLBACK_INFO_INIT;
  WGPUBufferDescriptor bd = WGPU_BUFFER_DESCRIPTOR_INIT;
  WGPUSamplerDescriptor sd = WGPU_SAMPLER_DESCRIPTOR_INIT;
  WGPUAdapterInfo info = WGPU_ADAPTER_INFO_INIT;
  WGPUTextureFormat format = WGPUTextureFormat_RGBA8Unorm;
  req_state st;

  memset(g, 0, sizeof(*g));
  g->instance = wgpuCreateInstance(NULL);
  if (!g->instance) {
    snprintf(err, errlen, "cannot create a WebGPU instance");
    return -1;
  }
  if (surface_chain) {
    WGPUSurfaceDescriptor sdesc = WGPU_SURFACE_DESCRIPTOR_INIT;
    sdesc.nextInChain = (WGPUChainedStruct *)surface_chain;
    g->surface = wgpuInstanceCreateSurface(g->instance, &sdesc);
    if (!g->surface) {
      snprintf(err, errlen, "cannot create a window surface");
      return -1;
    }
  }

  memset(&st, 0, sizeof(st));
  ao.compatibleSurface = g->surface;
  ao.powerPreference = WGPUPowerPreference_LowPower;
  aci.mode = WGPUCallbackMode_AllowSpontaneous;
  aci.callback = on_adapter;
  aci.userdata1 = &st;
  wgpuInstanceRequestAdapter(g->instance, &ao, aci);
  if (!wait_done(g, &st) || !st.adapter) {
    /* Software fallback (CI machines, VMs). */
    memset(&st, 0, sizeof(st));
    ao.forceFallbackAdapter = 1;
    wgpuInstanceRequestAdapter(g->instance, &ao, aci);
    wait_done(g, &st);
  }
  if (!st.adapter) {
    snprintf(err, errlen, "no graphics adapter available%s%s", st.msg[0] ? ": " : "", st.msg);
    return -1;
  }
  g->adapter = st.adapter;
  if (wgpuAdapterGetInfo(g->adapter, &info) == WGPUStatus_Success) {
    if (info.device.data)
      snprintf(g->adapter_name, sizeof(g->adapter_name), "%.*s",
               (int)(info.device.length == WGPU_STRLEN ? strlen(info.device.data) : info.device.length),
               info.device.data);
    wgpuAdapterInfoFreeMembers(info);
  }

  memset(&st, 0, sizeof(st));
  dd.label = sv("vibetype");
  dd.uncapturedErrorCallbackInfo.callback = on_error;
  dd.uncapturedErrorCallbackInfo.userdata1 = g;
  dci.mode = WGPUCallbackMode_AllowSpontaneous;
  dci.callback = on_device;
  dci.userdata1 = &st;
  wgpuAdapterRequestDevice(g->adapter, &dd, dci);
  if (!wait_done(g, &st) || !st.device) {
    snprintf(err, errlen, "cannot open the graphics device%s%s", st.msg[0] ? ": " : "", st.msg);
    return -1;
  }
  g->device = st.device;
  g->queue = wgpuDeviceGetQueue(g->device);

  if (g->surface) {
    WGPUSurfaceCapabilities caps = WGPU_SURFACE_CAPABILITIES_INIT;
    size_t i;
    if (wgpuSurfaceGetCapabilities(g->surface, g->adapter, &caps) == WGPUStatus_Success &&
        caps.formatCount > 0) {
      format = caps.formats[0];
      /* Prefer a non-sRGB format: the UI colours are already sRGB. */
      for (i = 0; i < caps.formatCount; i++) {
        if (caps.formats[i] == WGPUTextureFormat_BGRA8Unorm ||
            caps.formats[i] == WGPUTextureFormat_RGBA8Unorm) {
          format = caps.formats[i];
          break;
        }
      }
      wgpuSurfaceCapabilitiesFreeMembers(caps);
    }
  }

  bd.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
  bd.size = 16;
  g->uniforms = wgpuDeviceCreateBuffer(g->device, &bd);
  sd.magFilter = WGPUFilterMode_Linear;
  sd.minFilter = WGPUFilterMode_Linear;
  sd.addressModeU = WGPUAddressMode_ClampToEdge;
  sd.addressModeV = WGPUAddressMode_ClampToEdge;
  g->sampler = wgpuDeviceCreateSampler(g->device, &sd);
  if (create_pipeline(g, format) != 0) {
    snprintf(err, errlen, "cannot create the render pipeline: %s", g->error);
    return -1;
  }
  return 0;
}

void vt_gpu_shutdown(vt_gpu *g) {
  if (g->bind_group) wgpuBindGroupRelease(g->bind_group);
  if (g->bgl) wgpuBindGroupLayoutRelease(g->bgl);
  if (g->pipeline) wgpuRenderPipelineRelease(g->pipeline);
  if (g->vbuf) wgpuBufferRelease(g->vbuf);
  if (g->uniforms) wgpuBufferRelease(g->uniforms);
  if (g->atlas_view) wgpuTextureViewRelease(g->atlas_view);
  if (g->atlas) wgpuTextureRelease(g->atlas);
  if (g->sampler) wgpuSamplerRelease(g->sampler);
  if (g->queue) wgpuQueueRelease(g->queue);
  if (g->device) wgpuDeviceRelease(g->device);
  if (g->adapter) wgpuAdapterRelease(g->adapter);
  if (g->surface) wgpuSurfaceRelease(g->surface);
  if (g->instance) wgpuInstanceRelease(g->instance);
  memset(g, 0, sizeof(*g));
}

int vt_gpu_set_atlas(vt_gpu *g, const uint8_t *pixels, uint32_t w, uint32_t h) {
  WGPUTexelCopyTextureInfo dst = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;
  WGPUTexelCopyBufferLayout layout = WGPU_TEXEL_COPY_BUFFER_LAYOUT_INIT;
  WGPUExtent3D size = WGPU_EXTENT_3D_INIT;
  if (!g->atlas) {
    WGPUTextureDescriptor td = WGPU_TEXTURE_DESCRIPTOR_INIT;
    td.usage = WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopyDst;
    td.dimension = WGPUTextureDimension_2D;
    td.size.width = w;
    td.size.height = h;
    td.size.depthOrArrayLayers = 1;
    td.format = WGPUTextureFormat_R8Unorm;
    td.mipLevelCount = 1;
    td.sampleCount = 1;
    g->atlas = wgpuDeviceCreateTexture(g->device, &td);
    g->atlas_view = wgpuTextureCreateView(g->atlas, NULL);
    rebuild_bind_group(g);
  }
  dst.texture = g->atlas;
  layout.bytesPerRow = w;
  layout.rowsPerImage = h;
  size.width = w;
  size.height = h;
  size.depthOrArrayLayers = 1;
  wgpuQueueWriteTexture(g->queue, &dst, pixels, (size_t)w * h, &layout, &size);
  return 0;
}

void vt_gpu_resize(vt_gpu *g, uint32_t width, uint32_t height) {
  WGPUSurfaceConfiguration cfg = WGPU_SURFACE_CONFIGURATION_INIT;
  if (!g->surface || width == 0 || height == 0) return;
  g->width = width;
  g->height = height;
  cfg.device = g->device;
  cfg.format = g->format;
  cfg.usage = WGPUTextureUsage_RenderAttachment;
  cfg.width = width;
  cfg.height = height;
  cfg.alphaMode = WGPUCompositeAlphaMode_Auto;
  cfg.presentMode = WGPUPresentMode_Fifo;
  wgpuSurfaceConfigure(g->surface, &cfg);
}

static void upload(vt_gpu *g, const vt_vertex *verts, uint32_t nverts, uint32_t w,
                   uint32_t h) {
  float u[4];
  uint64_t need = (uint64_t)nverts * sizeof(vt_vertex);
  u[0] = (float)w;
  u[1] = (float)h;
  u[2] = u[3] = 0.0f;
  wgpuQueueWriteBuffer(g->queue, g->uniforms, 0, u, sizeof(u));
  if (need == 0) return;
  if (need > g->vbuf_size) {
    WGPUBufferDescriptor bd = WGPU_BUFFER_DESCRIPTOR_INIT;
    uint64_t size = g->vbuf_size ? g->vbuf_size : 65536;
    while (size < need) size *= 2;
    if (g->vbuf) wgpuBufferRelease(g->vbuf);
    bd.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
    bd.size = size;
    g->vbuf = wgpuDeviceCreateBuffer(g->device, &bd);
    g->vbuf_size = size;
  }
  wgpuQueueWriteBuffer(g->queue, g->vbuf, 0, verts, (size_t)need);
}

static void encode(vt_gpu *g, WGPUCommandEncoder enc, WGPUTextureView view,
                   uint32_t w, uint32_t h, uint32_t nverts, const vt_draw_cmd *cmds,
                   uint32_t ncmds, uint32_t clear) {
  WGPURenderPassColorAttachment ca = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
  WGPURenderPassDescriptor rp = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
  WGPURenderPassEncoder pass;
  uint32_t i;
  ca.view = view;
  ca.loadOp = WGPULoadOp_Clear;
  ca.storeOp = WGPUStoreOp_Store;
  ca.clearValue.r = (double)(clear & 0xFF) / 255.0;
  ca.clearValue.g = (double)((clear >> 8) & 0xFF) / 255.0;
  ca.clearValue.b = (double)((clear >> 16) & 0xFF) / 255.0;
  ca.clearValue.a = (double)((clear >> 24) & 0xFF) / 255.0;
  rp.colorAttachmentCount = 1;
  rp.colorAttachments = &ca;
  pass = wgpuCommandEncoderBeginRenderPass(enc, &rp);
  if (nverts > 0 && g->bind_group) {
    wgpuRenderPassEncoderSetPipeline(pass, g->pipeline);
    wgpuRenderPassEncoderSetBindGroup(pass, 0, g->bind_group, 0, NULL);
    wgpuRenderPassEncoderSetVertexBuffer(pass, 0, g->vbuf, 0,
                                         (uint64_t)nverts * sizeof(vt_vertex));
    for (i = 0; i < ncmds; i++) {
      const vt_draw_cmd *c = &cmds[i];
      uint32_t sx = c->sx < w ? c->sx : w, sy = c->sy < h ? c->sy : h;
      uint32_t sw = c->sw, sh = c->sh;
      if (sx + sw > w) sw = w - sx;
      if (sy + sh > h) sh = h - sy;
      if (c->count == 0 || sw == 0 || sh == 0) continue;
      wgpuRenderPassEncoderSetScissorRect(pass, sx, sy, sw, sh);
      wgpuRenderPassEncoderDraw(pass, c->count, 1, c->first, 0);
    }
  }
  wgpuRenderPassEncoderEnd(pass);
  wgpuRenderPassEncoderRelease(pass);
}

int vt_gpu_present(vt_gpu *g, const vt_vertex *verts, uint32_t nverts,
                   const vt_draw_cmd *cmds, uint32_t ncmds, uint32_t clear_rgba) {
  WGPUSurfaceTexture st = WGPU_SURFACE_TEXTURE_INIT;
  WGPUTextureView view;
  WGPUCommandEncoder enc;
  WGPUCommandBuffer cb;
  if (!g->surface || g->width == 0 || g->height == 0) return 1;
  wgpuSurfaceGetCurrentTexture(g->surface, &st);
  if (st.status != WGPUSurfaceGetCurrentTextureStatus_SuccessOptimal &&
      st.status != WGPUSurfaceGetCurrentTextureStatus_SuccessSuboptimal) {
    if (st.texture) wgpuTextureRelease(st.texture);
    if (st.status == WGPUSurfaceGetCurrentTextureStatus_Outdated ||
        st.status == WGPUSurfaceGetCurrentTextureStatus_Lost) {
      vt_gpu_resize(g, g->width, g->height);
      return 1;
    }
    return st.status == WGPUSurfaceGetCurrentTextureStatus_Timeout ? 1 : -1;
  }
  upload(g, verts, nverts, g->width, g->height);
  view = wgpuTextureCreateView(st.texture, NULL);
  enc = wgpuDeviceCreateCommandEncoder(g->device, NULL);
  encode(g, enc, view, g->width, g->height, nverts, cmds, ncmds, clear_rgba);
  cb = wgpuCommandEncoderFinish(enc, NULL);
  wgpuQueueSubmit(g->queue, 1, &cb);
  wgpuSurfacePresent(g->surface);
  wgpuCommandBufferRelease(cb);
  wgpuCommandEncoderRelease(enc);
  wgpuTextureViewRelease(view);
  wgpuTextureRelease(st.texture);
  return 0;
}

typedef struct {
  int done;
  int ok;
} map_state;

static void on_mapped(WGPUMapAsyncStatus status, WGPUStringView message, void *u1,
                      void *u2) {
  map_state *m = (map_state *)u1;
  (void)message;
  (void)u2;
  m->ok = status == WGPUMapAsyncStatus_Success;
  m->done = 1;
}

int vt_gpu_render_offscreen(vt_gpu *g, uint32_t width, uint32_t height,
                            const vt_vertex *verts, uint32_t nverts,
                            const vt_draw_cmd *cmds, uint32_t ncmds,
                            uint32_t clear_rgba, uint8_t *out) {
  WGPUTextureDescriptor td = WGPU_TEXTURE_DESCRIPTOR_INIT;
  WGPUBufferDescriptor bd = WGPU_BUFFER_DESCRIPTOR_INIT;
  WGPUTexelCopyTextureInfo src = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;
  WGPUTexelCopyBufferInfo dst = WGPU_TEXEL_COPY_BUFFER_INFO_INIT;
  WGPUExtent3D ext = WGPU_EXTENT_3D_INIT;
  WGPUBufferMapCallbackInfo mci = WGPU_BUFFER_MAP_CALLBACK_INFO_INIT;
  WGPUTexture tex;
  WGPUTextureView view;
  WGPUBuffer rb;
  WGPUCommandEncoder enc;
  WGPUCommandBuffer cb;
  map_state ms = {0, 0};
  uint32_t stride = (width * 4 + 255u) & ~255u, y;
  int i, rc = -1;

  if (g->format != WGPUTextureFormat_RGBA8Unorm) create_pipeline(g, WGPUTextureFormat_RGBA8Unorm);
  td.usage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_CopySrc;
  td.dimension = WGPUTextureDimension_2D;
  td.size.width = width;
  td.size.height = height;
  td.size.depthOrArrayLayers = 1;
  td.format = WGPUTextureFormat_RGBA8Unorm;
  td.mipLevelCount = 1;
  td.sampleCount = 1;
  tex = wgpuDeviceCreateTexture(g->device, &td);
  view = wgpuTextureCreateView(tex, NULL);
  bd.usage = WGPUBufferUsage_MapRead | WGPUBufferUsage_CopyDst;
  bd.size = (uint64_t)stride * height;
  rb = wgpuDeviceCreateBuffer(g->device, &bd);

  upload(g, verts, nverts, width, height);
  enc = wgpuDeviceCreateCommandEncoder(g->device, NULL);
  encode(g, enc, view, width, height, nverts, cmds, ncmds, clear_rgba);
  src.texture = tex;
  dst.buffer = rb;
  dst.layout.bytesPerRow = stride;
  dst.layout.rowsPerImage = height;
  ext.width = width;
  ext.height = height;
  ext.depthOrArrayLayers = 1;
  wgpuCommandEncoderCopyTextureToBuffer(enc, &src, &dst, &ext);
  cb = wgpuCommandEncoderFinish(enc, NULL);
  wgpuQueueSubmit(g->queue, 1, &cb);

  mci.mode = WGPUCallbackMode_AllowSpontaneous;
  mci.callback = on_mapped;
  mci.userdata1 = &ms;
  wgpuBufferMapAsync(rb, WGPUMapMode_Read, 0, (size_t)bd.size, mci);
  for (i = 0; i < 200000 && !ms.done; i++) {
    wgpuDevicePoll(g->device, 1, NULL);
    wgpuInstanceProcessEvents(g->instance);
  }
  if (ms.done && ms.ok) {
    const uint8_t *p = (const uint8_t *)wgpuBufferGetConstMappedRange(rb, 0, (size_t)bd.size);
    if (p) {
      for (y = 0; y < height; y++)
        memcpy(out + (size_t)y * width * 4, p + (size_t)y * stride, (size_t)width * 4);
      rc = 0;
    }
    wgpuBufferUnmap(rb);
  }
  wgpuCommandBufferRelease(cb);
  wgpuCommandEncoderRelease(enc);
  wgpuBufferRelease(rb);
  wgpuTextureViewRelease(view);
  wgpuTextureRelease(tex);
  return rc;
}
