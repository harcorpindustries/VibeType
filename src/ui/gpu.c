#include "gpu.h"

#include <webgpu/wgpu.h> /* wgpuDevicePoll */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The 2D shader. Every vertex says what it draws (VT_KIND_*): rounded
 * shapes and rings (signed distance), glyphs (atlas), soft glows, and two
 * levels of glass: page glass sees snapshot A (the backdrop), floating
 * glass sees snapshot B (backdrop and page). Each snapshot comes sharp and
 * blurred. */
static const char k_shader_head[] =
    "struct U { size: vec2<f32>, px: vec2<f32>, flags: vec4<f32> };\n"
    "@group(0) @binding(0) var<uniform> u: U;\n"
    "@group(0) @binding(1) var atlas: texture_2d<f32>;\n"
    "@group(0) @binding(2) var samp: sampler;\n"
    "@group(0) @binding(3) var snap_a: texture_2d<f32>;\n"
    "@group(0) @binding(4) var blur_a: texture_2d<f32>;\n"
    "@group(0) @binding(5) var snap_b: texture_2d<f32>;\n"
    "@group(0) @binding(6) var blur_b: texture_2d<f32>;\n"
    "struct VIn {\n"
    "  @location(0) pos: vec2<f32>, @location(1) uv: vec2<f32>,\n"
    "  @location(2) local: vec2<f32>, @location(3) half_size: vec2<f32>,\n"
    "  @location(4) params: vec2<f32>, @location(5) color: vec4<f32>,\n"
    "  @location(6) merge: vec4<f32> };\n"
    "struct VOut {\n"
    "  @builtin(position) pos: vec4<f32>, @location(0) uv: vec2<f32>,\n"
    "  @location(1) local: vec2<f32>, @location(2) half_size: vec2<f32>,\n"
    "  @location(3) params: vec2<f32>, @location(4) color: vec4<f32>,\n"
    "  @location(5) merge: vec4<f32> };\n"
    "@vertex fn vs(i: VIn) -> VOut {\n"
    "  var o: VOut;\n"
    "  o.pos = vec4<f32>(i.pos.x / u.size.x * 2.0 - 1.0, 1.0 - i.pos.y / u.size.y * 2.0, 0.0, 1.0);\n"
    "  o.uv = i.uv; o.local = i.local; o.half_size = i.half_size;\n"
    "  o.params = i.params; o.color = i.color; o.merge = i.merge;\n"
    "  return o;\n"
    "}\n"
    "fn box(p: vec2<f32>, b: vec2<f32>, r: f32) -> f32 {\n"
    "  let q = abs(p) - b + vec2<f32>(r, r);\n"
    "  return length(max(q, vec2<f32>(0.0, 0.0))) + min(max(q.x, q.y), 0.0) - r;\n"
    "}\n"
    /* Liquid: a second box (m: centre offset, half size) melts into the
     * first through a smooth minimum; k is how far they flow together.
     * Everything after (edges, bending, highlights) follows the shape. */
    "fn smin(a: f32, b: f32, k: f32) -> f32 {\n"
    "  let h = clamp(0.5 + 0.5 * (b - a) / k, 0.0, 1.0);\n"
    "  return mix(b, a, h) - k * h * (1.0 - h);\n"
    "}\n"
    "fn shape_d(p: vec2<f32>, b: vec2<f32>, r: f32, m: vec4<f32>, k: f32) -> f32 {\n"
    "  let d = box(p, b, r);\n"
    "  if (m.z <= 0.0) { return d; }\n"
    "  return smin(d, box(p - m.xy, m.zw, r), max(k, 0.5));\n"
    "}\n"
    /* Harc Design's lens (design/tokens.json, material.lens): what lies
     * beneath, bent at the rim, blurred (frost 0 = sharp, 1 = fully
     * blurred), darkened by the lens tint (60% black), then the lens's own
     * fill (the tint argument: 10% white, more on hover). The rim's edge
     * light is drawn over it (VT_KIND_RIM).
     *
     * The bending is Harc's rg-lens filter: a displacement map over the
     * lens's box that is flat in the middle and ramps over the outer 9% of
     * each side, moving what is seen by up to 17 px (scale 34) inwards at
     * the edge, so the background seems to curve round the glass. */
    "fn rim_bend(t: f32) -> f32 {\n"
    "  if (t < 0.09) { return mix(0.5, 0.0, t / 0.09); }\n"
    "  if (t > 0.91) { return mix(0.0, -0.5, (t - 0.91) / 0.09); }\n"
    "  return 0.0;\n"
    "}\n"
    "";
static const char k_shader_glass[] =
    "fn glass(snap: texture_2d<f32>, blur: texture_2d<f32>, pos: vec2<f32>, local: vec2<f32>,\n"
    "         b: vec2<f32>, r: f32, tint: vec4<f32>, frost: f32, d: f32, m: vec4<f32>,\n"
    "         mk: f32, bends: f32) -> vec4<f32> {\n"
    "  let lens_tint = 0.6;\n" /* material.lens.tint: #00000099 */
    "  let box01 = (local + b) / max(2.0 * b, vec2<f32>(1.0, 1.0));\n"
    "  let bend = vec2<f32>(rim_bend(box01.x), rim_bend(box01.y)) * 34.0 * u.px.x * bends;\n"
    "  let uv = (pos + bend) / u.size;\n"
    "  let sharp = textureSampleLevel(snap, samp, uv, 0.0);\n"
    "  let soft = textureSampleLevel(blur, samp, uv, 0.0);\n"
    "  let c = mix(sharp, soft, clamp(frost, 0.0, 1.0));\n"
    "  var rgb = c.rgb * (1.0 - lens_tint);\n"
    "  rgb = mix(rgb, tint.rgb, tint.a);\n"
    /* See-through windows: the lens is blended over what is already drawn
     * beneath it (which it also sampled), so its own opacity is just how
     * strongly it shows: flags.y, set by the transparency setting. */
    "  let a = select(1.0, clamp(u.flags.y, 0.0, 1.0), u.flags.x > 0.5);\n"
    "  return vec4<f32>(min(rgb, vec3<f32>(1.0, 1.0, 1.0)), a);\n"
    "}\n"
    "";
static const char k_shader_fs[] =
    "@fragment fn fs(i: VOut) -> @location(0) vec4<f32> {\n"
    "  let glyph = textureSample(atlas, samp, i.uv).r;\n"
    "  let k = i.params.y;\n"
    "  let d = shape_d(i.local, i.half_size, i.params.x, i.merge, i.uv.y);\n"
    "  let shape = clamp(0.5 - d, 0.0, 1.0);\n"
    "  var a = shape;\n"
    "  if (k > 0.5 && k < 1.5) {\n"
    "    a = glyph;\n"
    "  } else if (k > 1.5 && k < 2.5) {\n"
    "    let len = length(i.local) / max(i.half_size.x, 1.0);\n"
    "    a = pow(clamp(1.0 - len, 0.0, 1.0), 2.0);\n"
    "  } else if (k > 2.5 && k < 3.5) {\n"
    "    let g = glass(snap_a, blur_a, i.pos.xy, i.local, i.half_size, i.params.x, i.color, i.uv.x, d,\n"
    "                  i.merge, i.uv.y, 1.0);\n"
    "    return vec4<f32>(g.rgb, g.a * shape);\n"
    "  } else if (k > 3.5 && k < 4.5) {\n"
    "    a = shape * clamp(0.5 + d + i.uv.x, 0.0, 1.0);\n"
    "  } else if (k > 4.5 && k < 5.5) {\n"
    /* floating glass (menus, sheets, toasts): Harc's overlays blur
     * without bending */
    "    let g = glass(snap_b, blur_b, i.pos.xy, i.local, i.half_size, i.params.x, i.color, i.uv.x, d,\n"
    "                  i.merge, i.uv.y, 0.0);\n"
    "    return vec4<f32>(g.rgb, g.a * shape);\n"
    "  } else if (k > 5.5 && k < 6.5) {\n"
    /* shadow: the shape's edge, softened over u pixels each way */
    "    let s = max(i.uv.x, 1.0);\n"
    "    a = 1.0 - smoothstep(-s, s, d);\n"
    "  } else if (k > 6.5) {\n"
    /* rim glass: Harc's inset 0 0 2px edge (u: the blur), lit by a light
     * at the top left. The edge facing the light shines (up to 6x the
     * rim colour), the far edge catches a little of it back (2x), and the
     * sides keep the plain rim. */
    "    let s = max(i.uv.x, 1.0);\n"
    "    let q = abs(i.local) - i.half_size + vec2<f32>(i.params.x, i.params.x);\n"
    "    var nrm = sign(i.local) * max(q, vec2<f32>(0.0, 0.0));\n"
    "    if (max(q.x, q.y) <= 0.0) {\n"
    "      nrm = select(vec2<f32>(0.0, sign(i.local.y)), vec2<f32>(sign(i.local.x), 0.0), q.x > q.y);\n"
    "    }\n"
    "    let l = dot(normalize(nrm + vec2<f32>(0.00001, 0.00001)), vec2<f32>(-0.7071, -0.7071));\n"
    "    let lit = 1.0 + 5.0 * max(l, 0.0) + 1.0 * max(-l, 0.0);\n"
    "    return vec4<f32>(i.color.rgb, min(i.color.a * lit, 1.0) * shape * smoothstep(-s, s, d));\n"
    "  }\n"
    "  return vec4<f32>(i.color.rgb, i.color.a * a);\n"
    "}\n";

/* Separable Gaussian blur (9 taps through 5 linear samples), drawn as one
 * full-screen triangle. dir: step between taps, in texture coordinates. */
static const char k_blur_shader[] =
    "struct B { dir: vec2<f32>, pad: vec2<f32> };\n"
    "@group(0) @binding(0) var<uniform> bu: B;\n"
    "@group(0) @binding(1) var src: texture_2d<f32>;\n"
    "@group(0) @binding(2) var samp: sampler;\n"
    "struct VO { @builtin(position) pos: vec4<f32>, @location(0) uv: vec2<f32> };\n"
    "@vertex fn vs(@builtin(vertex_index) vi: u32) -> VO {\n"
    "  var p = array<vec2<f32>, 3>(vec2<f32>(-1.0, -1.0), vec2<f32>(3.0, -1.0), vec2<f32>(-1.0, 3.0));\n"
    "  var o: VO;\n"
    "  o.pos = vec4<f32>(p[vi], 0.0, 1.0);\n"
    "  o.uv = vec2<f32>((p[vi].x + 1.0) * 0.5, (1.0 - p[vi].y) * 0.5);\n"
    "  return o;\n"
    "}\n"
    "@fragment fn fs(i: VO) -> @location(0) vec4<f32> {\n"
    "  let o1 = bu.dir * 1.3846153846;\n"
    "  let o2 = bu.dir * 3.2307692308;\n"
    "  var c = textureSampleLevel(src, samp, i.uv, 0.0) * 0.2270270270;\n"
    "  c = c + textureSampleLevel(src, samp, i.uv + o1, 0.0) * 0.3162162162;\n"
    "  c = c + textureSampleLevel(src, samp, i.uv - o1, 0.0) * 0.3162162162;\n"
    "  c = c + textureSampleLevel(src, samp, i.uv + o2, 0.0) * 0.0702702703;\n"
    "  c = c + textureSampleLevel(src, samp, i.uv - o2, 0.0) * 0.0702702703;\n"
    "  return c;\n"
    "}\n";

static WGPUStringView sv(const char *s) {
  WGPUStringView v;
  v.data = s;
  v.length = WGPU_STRLEN;
  return v;
}

#define VT_UNIFORM_SIZE 32u
#define VT_TEX_BINDINGS 4 /* snap_a, blur_a, snap_b, blur_b */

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
    (void)snprintf(st->msg, sizeof(st->msg), "%.*s", (int)(message.length == WGPU_STRLEN ? strlen(message.data) : message.length), message.data);
  st->done = 1;
}

static void on_device(WGPURequestDeviceStatus status, WGPUDevice device,
                      WGPUStringView message, void *u1, void *u2) {
  req_state *st = (req_state *)u1;
  (void)u2;
  if (status == WGPURequestDeviceStatus_Success) st->device = device;
  else if (message.data)
    (void)snprintf(st->msg, sizeof(st->msg), "%.*s", (int)(message.length == WGPU_STRLEN ? strlen(message.data) : message.length), message.data);
  st->done = 1;
}

static void on_error(WGPUDevice const *device, WGPUErrorType type,
                     WGPUStringView message, void *u1, void *u2) {
  vt_gpu *g = (vt_gpu *)u1;
  (void)device;
  (void)u2;
  if (message.data) {
    (void)snprintf(g->error, sizeof(g->error), "gpu error %d: %.*s", (int)type,
             (int)(message.length == WGPU_STRLEN ? strlen(message.data) : message.length),
             message.data);
    (void)fprintf(stderr, "%s\n", g->error);
  }
}

static int wait_done(vt_gpu *g, req_state *st) {
  int i;
  for (i = 0; i < 100000 && !st->done; i++) wgpuInstanceProcessEvents(g->instance);
  return st->done;
}

static int create_blur_pipeline(vt_gpu *g, WGPUTextureFormat format) {
  WGPUShaderSourceWGSL wgsl = WGPU_SHADER_SOURCE_WGSL_INIT;
  WGPUShaderModuleDescriptor smd = WGPU_SHADER_MODULE_DESCRIPTOR_INIT;
  WGPUShaderModule sm;
  WGPUBindGroupLayoutEntry e[3];
  WGPUBindGroupLayoutDescriptor bgld = WGPU_BIND_GROUP_LAYOUT_DESCRIPTOR_INIT;
  WGPUPipelineLayoutDescriptor pld = WGPU_PIPELINE_LAYOUT_DESCRIPTOR_INIT;
  WGPUPipelineLayout pl;
  WGPUColorTargetState target = WGPU_COLOR_TARGET_STATE_INIT;
  WGPUFragmentState fs = WGPU_FRAGMENT_STATE_INIT;
  WGPURenderPipelineDescriptor rpd = WGPU_RENDER_PIPELINE_DESCRIPTOR_INIT;
  int i;

  if (g->blur_pipeline) wgpuRenderPipelineRelease(g->blur_pipeline);
  g->blur_pipeline = NULL;
  wgsl.code = sv(k_blur_shader);
  smd.nextInChain = &wgsl.chain;
  smd.label = sv("vibetype-blur");
  sm = wgpuDeviceCreateShaderModule(g->device, &smd);
  if (!sm) return -1;
  if (!g->blur_bgl) {
    for (i = 0; i < 3; i++) {
      WGPUBindGroupLayoutEntry z = WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT;
      e[i] = z;
      e[i].binding = (uint32_t)i;
      e[i].visibility = WGPUShaderStage_Fragment;
    }
    e[0].buffer.type = WGPUBufferBindingType_Uniform;
    e[1].texture.sampleType = WGPUTextureSampleType_Float;
    e[1].texture.viewDimension = WGPUTextureViewDimension_2D;
    e[2].sampler.type = WGPUSamplerBindingType_Filtering;
    bgld.entryCount = 3;
    bgld.entries = e;
    g->blur_bgl = wgpuDeviceCreateBindGroupLayout(g->device, &bgld);
  }
  pld.bindGroupLayoutCount = 1;
  pld.bindGroupLayouts = &g->blur_bgl;
  pl = wgpuDeviceCreatePipelineLayout(g->device, &pld);
  target.format = format;
  target.writeMask = WGPUColorWriteMask_All;
  fs.module = sm;
  fs.entryPoint = sv("fs");
  fs.targetCount = 1;
  fs.targets = &target;
  rpd.label = sv("vibetype-blur");
  rpd.layout = pl;
  rpd.vertex.module = sm;
  rpd.vertex.entryPoint = sv("vs");
  rpd.primitive.topology = WGPUPrimitiveTopology_TriangleList;
  rpd.primitive.cullMode = WGPUCullMode_None;
  rpd.multisample.count = 1;
  rpd.multisample.mask = 0xFFFFFFFFu;
  rpd.fragment = &fs;
  g->blur_pipeline = wgpuDeviceCreateRenderPipeline(g->device, &rpd);
  wgpuPipelineLayoutRelease(pl);
  wgpuShaderModuleRelease(sm);
  return g->blur_pipeline ? 0 : -1;
}

static int create_pipeline(vt_gpu *g, WGPUTextureFormat format) {
  WGPUShaderSourceWGSL wgsl = WGPU_SHADER_SOURCE_WGSL_INIT;
  WGPUShaderModuleDescriptor smd = WGPU_SHADER_MODULE_DESCRIPTOR_INIT;
  WGPUShaderModule sm;
  WGPUBindGroupLayoutEntry e[3 + VT_TEX_BINDINGS];
  WGPUBindGroupLayoutDescriptor bgld = WGPU_BIND_GROUP_LAYOUT_DESCRIPTOR_INIT;
  WGPUPipelineLayoutDescriptor pld = WGPU_PIPELINE_LAYOUT_DESCRIPTOR_INIT;
  WGPUPipelineLayout pl;
  WGPUVertexAttribute attrs[7];
  WGPUVertexBufferLayout vbl = WGPU_VERTEX_BUFFER_LAYOUT_INIT;
  WGPUBlendState blend = WGPU_BLEND_STATE_INIT;
  WGPUColorTargetState target = WGPU_COLOR_TARGET_STATE_INIT;
  WGPUFragmentState fs = WGPU_FRAGMENT_STATE_INIT;
  WGPURenderPipelineDescriptor rpd = WGPU_RENDER_PIPELINE_DESCRIPTOR_INIT;
  int i;

  if (g->pipeline) wgpuRenderPipelineRelease(g->pipeline);
  g->pipeline = NULL;

  /* The shader is kept in parts: C compilers need not accept string
   * literals longer than 4095 characters. */
  {
    static char src[sizeof(k_shader_head) + sizeof(k_shader_glass) + sizeof(k_shader_fs)];
    (void)snprintf(src, sizeof(src), "%s%s%s", k_shader_head, k_shader_glass, k_shader_fs);
    wgsl.code = sv(src);
  }
  smd.nextInChain = &wgsl.chain;
  smd.label = sv("vibetype-2d");
  sm = wgpuDeviceCreateShaderModule(g->device, &smd);
  if (!sm) return -1;

  if (!g->bgl) {
    for (i = 0; i < 3 + VT_TEX_BINDINGS; i++) {
      WGPUBindGroupLayoutEntry z = WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT;
      e[i] = z;
      e[i].binding = (uint32_t)i;
      e[i].visibility = WGPUShaderStage_Vertex | WGPUShaderStage_Fragment;
      if (i == 1 || i >= 3) {
        e[i].texture.sampleType = WGPUTextureSampleType_Float;
        e[i].texture.viewDimension = WGPUTextureViewDimension_2D;
      }
    }
    e[0].buffer.type = WGPUBufferBindingType_Uniform;
    e[2].sampler.type = WGPUSamplerBindingType_Filtering;
    bgld.entryCount = 3 + VT_TEX_BINDINGS;
    bgld.entries = e;
    g->bgl = wgpuDeviceCreateBindGroupLayout(g->device, &bgld);
  }
  pld.bindGroupLayoutCount = 1;
  pld.bindGroupLayouts = &g->bgl;
  pl = wgpuDeviceCreatePipelineLayout(g->device, &pld);

  for (i = 0; i < 7; i++) {
    /* webgpu.h's own initializer leaves the format unset; it is set below. */
    /* NOLINTNEXTLINE(clang-analyzer-optin.core.EnumCastOutOfRange) */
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
  attrs[6].format = WGPUVertexFormat_Float32x4;
  attrs[6].offset = offsetof(vt_vertex, mx);
  vbl.stepMode = WGPUVertexStepMode_Vertex;
  vbl.arrayStride = sizeof(vt_vertex);
  vbl.attributeCount = 7;
  vbl.attributes = attrs;

  /* Straight-alpha source over a premultiplied destination: the result is
   * premultiplied, which is what a see-through window hands the
   * compositor (and the same as plain blending on an opaque one). */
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
  if (!g->pipeline || create_blur_pipeline(g, format) != 0) return -1;
  return 0;
}

/* Three bind groups differ only in the snapshots they show: while
 * snapshot A is drawn nothing is visible through glass; while B is drawn,
 * A is; the final frame sees both. A texture is never bound while it is
 * being drawn into. */
static void rebuild_bind_groups(vt_gpu *g) {
  int k, i;
  if (!g->atlas_view || !g->dummy_view) return;
  for (k = 0; k < 3; k++) {
    WGPUBindGroupEntry be[3 + VT_TEX_BINDINGS];
    WGPUBindGroupDescriptor bgd = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
    WGPUTextureView tv[VT_TEX_BINDINGS];
    if (g->groups[k]) wgpuBindGroupRelease(g->groups[k]);
    for (i = 0; i < 3 + VT_TEX_BINDINGS; i++) {
      WGPUBindGroupEntry z = WGPU_BIND_GROUP_ENTRY_INIT;
      be[i] = z;
      be[i].binding = (uint32_t)i;
    }
    tv[0] = (k >= 1 && g->snap_view[0]) ? g->snap_view[0] : g->dummy_view;
    tv[1] = (k >= 1 && g->blur_view[0][1]) ? g->blur_view[0][1] : g->dummy_view;
    tv[2] = (k >= 2 && g->snap_view[1]) ? g->snap_view[1] : g->dummy_view;
    tv[3] = (k >= 2 && g->blur_view[1][1]) ? g->blur_view[1][1] : g->dummy_view;
    be[0].buffer = g->uniforms;
    be[0].size = VT_UNIFORM_SIZE;
    be[1].textureView = g->atlas_view;
    be[2].sampler = g->sampler;
    for (i = 0; i < VT_TEX_BINDINGS; i++) be[3 + i].textureView = tv[i];
    bgd.layout = g->bgl;
    bgd.entryCount = 3 + VT_TEX_BINDINGS;
    bgd.entries = be;
    g->groups[k] = wgpuDeviceCreateBindGroup(g->device, &bgd);
  }
}

static WGPUTexture make_texture(vt_gpu *g, uint32_t w, uint32_t h, WGPUTextureFormat format,
                                WGPUTextureUsage usage) {
  WGPUTextureDescriptor td = WGPU_TEXTURE_DESCRIPTOR_INIT;
  td.usage = usage;
  td.dimension = WGPUTextureDimension_2D;
  td.size.width = w ? w : 1;
  td.size.height = h ? h : 1;
  td.size.depthOrArrayLayers = 1;
  td.format = format;
  td.mipLevelCount = 1;
  td.sampleCount = 1;
  return wgpuDeviceCreateTexture(g->device, &td);
}

static void release_targets(vt_gpu *g) {
  int l, i;
  for (l = 0; l < 2; l++) {
    for (i = 0; i < 4; i++) {
      if (g->blur_groups[l][i]) wgpuBindGroupRelease(g->blur_groups[l][i]);
      g->blur_groups[l][i] = NULL;
    }
    for (i = 0; i < 2; i++) {
      if (g->blur_view[l][i]) wgpuTextureViewRelease(g->blur_view[l][i]);
      if (g->blur[l][i]) wgpuTextureRelease(g->blur[l][i]);
      g->blur_view[l][i] = NULL;
      g->blur[l][i] = NULL;
    }
    if (g->snap_view[l]) wgpuTextureViewRelease(g->snap_view[l]);
    if (g->snap[l]) wgpuTextureRelease(g->snap[l]);
    g->snap_view[l] = NULL;
    g->snap[l] = NULL;
  }
  g->bd_width = g->bd_height = 0;
}

/* Two snapshots for a w x h frame, each kept sharp (full size) and blurred
 * (half size, four passes: across, down, then again twice as wide). */
static int ensure_targets(vt_gpu *g, uint32_t w, uint32_t h) {
  static const int src_of[4] = {-1, 0, 1, 0};
  static const float spread[4] = {1.5f, 1.5f, 3.5f, 3.5f};
  WGPUTextureUsage usage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_TextureBinding;
  uint32_t hw = w / 2 ? w / 2 : 1, hh = h / 2 ? h / 2 : 1;
  int l, i, j;
  if (g->snap[0] && g->bd_width == w && g->bd_height == h && g->bd_format == g->format) return 0;
  release_targets(g);
  for (l = 0; l < 2; l++) {
    g->snap[l] = make_texture(g, w, h, g->format, usage);
    g->blur[l][0] = make_texture(g, hw, hh, g->format, usage);
    g->blur[l][1] = make_texture(g, hw, hh, g->format, usage);
    if (!g->snap[l] || !g->blur[l][0] || !g->blur[l][1]) return -1;
    g->snap_view[l] = wgpuTextureCreateView(g->snap[l], NULL);
    g->blur_view[l][0] = wgpuTextureCreateView(g->blur[l][0], NULL);
    g->blur_view[l][1] = wgpuTextureCreateView(g->blur[l][1], NULL);
  }
  for (i = 0; i < 4; i++) {
    float dir[4];
    if (!g->blur_uniforms[i]) {
      WGPUBufferDescriptor bd = WGPU_BUFFER_DESCRIPTOR_INIT;
      bd.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
      bd.size = 16;
      g->blur_uniforms[i] = wgpuDeviceCreateBuffer(g->device, &bd);
    }
    dir[0] = (i % 2 == 0) ? spread[i] / (float)hw : 0.0f;
    dir[1] = (i % 2 == 1) ? spread[i] / (float)hh : 0.0f;
    dir[2] = dir[3] = 0.0f;
    wgpuQueueWriteBuffer(g->queue, g->blur_uniforms[i], 0, dir, sizeof(dir));
  }
  for (l = 0; l < 2; l++)
    for (i = 0; i < 4; i++) {
      WGPUBindGroupEntry be[3];
      WGPUBindGroupDescriptor bgd = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
      for (j = 0; j < 3; j++) {
        WGPUBindGroupEntry z = WGPU_BIND_GROUP_ENTRY_INIT;
        be[j] = z;
        be[j].binding = (uint32_t)j;
      }
      be[0].buffer = g->blur_uniforms[i];
      be[0].size = 16;
      be[1].textureView = src_of[i] < 0 ? g->snap_view[l] : g->blur_view[l][src_of[i]];
      be[2].sampler = g->sampler;
      bgd.layout = g->blur_bgl;
      bgd.entryCount = 3;
      bgd.entries = be;
      g->blur_groups[l][i] = wgpuDeviceCreateBindGroup(g->device, &bgd);
    }
  g->bd_width = w;
  g->bd_height = h;
  g->bd_format = g->format;
  rebuild_bind_groups(g);
  return 0;
}

int vt_gpu_init(vt_gpu *g, const WGPUChainedStruct *surface_chain, int want_transparent,
                char *err, size_t errlen) {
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
  g->alpha_mode = WGPUCompositeAlphaMode_Opaque;
  g->instance = wgpuCreateInstance(NULL);
  if (!g->instance) {
    (void)snprintf(err, errlen, "cannot create a WebGPU instance");
    return -1;
  }
  if (surface_chain) {
    WGPUSurfaceDescriptor sdesc = WGPU_SURFACE_DESCRIPTOR_INIT;
    sdesc.nextInChain = (WGPUChainedStruct *)surface_chain;
    g->surface = wgpuInstanceCreateSurface(g->instance, &sdesc);
    if (!g->surface) {
      (void)snprintf(err, errlen, "cannot create a window surface");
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
    (void)snprintf(err, errlen, "no graphics adapter available%s%s", st.msg[0] ? ": " : "", st.msg);
    return -1;
  }
  g->adapter = st.adapter;
  if (wgpuAdapterGetInfo(g->adapter, &info) == WGPUStatus_Success) {
    if (info.device.data)
      (void)snprintf(g->adapter_name, sizeof(g->adapter_name), "%.*s",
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
    (void)snprintf(err, errlen, "cannot open the graphics device%s%s", st.msg[0] ? ": " : "", st.msg);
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
      /* A see-through window needs the compositor to blend our alpha. */
      g->alpha_mode = WGPUCompositeAlphaMode_Opaque;
      for (i = 0; want_transparent && i < caps.alphaModeCount; i++)
        if (caps.alphaModes[i] == WGPUCompositeAlphaMode_Premultiplied)
          g->alpha_mode = WGPUCompositeAlphaMode_Premultiplied;
      for (i = 0; want_transparent && g->alpha_mode == WGPUCompositeAlphaMode_Opaque &&
                  i < caps.alphaModeCount;
           i++)
        if (caps.alphaModes[i] == WGPUCompositeAlphaMode_Unpremultiplied)
          g->alpha_mode = WGPUCompositeAlphaMode_Unpremultiplied;
      g->transparent = g->alpha_mode != WGPUCompositeAlphaMode_Opaque;
      wgpuSurfaceCapabilitiesFreeMembers(caps);
    }
  }

  bd.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
  bd.size = VT_UNIFORM_SIZE;
  g->uniforms = wgpuDeviceCreateBuffer(g->device, &bd);
  sd.magFilter = WGPUFilterMode_Linear;
  sd.minFilter = WGPUFilterMode_Linear;
  sd.addressModeU = WGPUAddressMode_ClampToEdge;
  sd.addressModeV = WGPUAddressMode_ClampToEdge;
  g->sampler = wgpuDeviceCreateSampler(g->device, &sd);
  {
    /* Seen through glass until the first snapshot is drawn. */
    WGPUTexelCopyTextureInfo dst = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;
    WGPUTexelCopyBufferLayout layout = WGPU_TEXEL_COPY_BUFFER_LAYOUT_INIT;
    WGPUExtent3D one = WGPU_EXTENT_3D_INIT;
    static const uint8_t px[4] = {12, 12, 14, 255};
    g->dummy = make_texture(g, 1, 1, WGPUTextureFormat_RGBA8Unorm,
                            WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopyDst);
    g->dummy_view = wgpuTextureCreateView(g->dummy, NULL);
    dst.texture = g->dummy;
    layout.bytesPerRow = 4;
    layout.rowsPerImage = 1;
    one.width = one.height = one.depthOrArrayLayers = 1;
    wgpuQueueWriteTexture(g->queue, &dst, px, 4, &layout, &one);
  }
  if (create_pipeline(g, format) != 0) {
    (void)snprintf(err, errlen, "cannot create the render pipeline: %s", g->error);
    return -1;
  }
  return 0;
}

void vt_gpu_shutdown(vt_gpu *g) {
  int i;
  release_targets(g);
  for (i = 0; i < 4; i++)
    if (g->blur_uniforms[i]) wgpuBufferRelease(g->blur_uniforms[i]);
  for (i = 0; i < 3; i++)
    if (g->groups[i]) wgpuBindGroupRelease(g->groups[i]);
  if (g->blur_pipeline) wgpuRenderPipelineRelease(g->blur_pipeline);
  if (g->blur_bgl) wgpuBindGroupLayoutRelease(g->blur_bgl);
  if (g->dummy_view) wgpuTextureViewRelease(g->dummy_view);
  if (g->dummy) wgpuTextureRelease(g->dummy);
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
  if (g->atlas && (g->atlas_w != w || g->atlas_h != h)) {
    wgpuTextureViewRelease(g->atlas_view);
    wgpuTextureRelease(g->atlas);
    g->atlas = NULL;
    g->atlas_view = NULL;
  }
  if (!g->atlas) {
    g->atlas = make_texture(g, w, h, WGPUTextureFormat_R8Unorm,
                            WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopyDst);
    g->atlas_view = wgpuTextureCreateView(g->atlas, NULL);
    g->atlas_w = w;
    g->atlas_h = h;
    rebuild_bind_groups(g);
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

void vt_gpu_use_fonts(vt_gpu *g, vt_fonts *fs) {
  g->fonts = fs;
  if (fs && fs->atlas) {
    (void)vt_gpu_set_atlas(g, fs->atlas, fs->aw, fs->ah);
    vt_fonts_atlas_clean(fs);
  }
}

/* New glyphs were drawn into the atlas since the last frame: upload it. */
static void sync_atlas(vt_gpu *g) {
  if (g->fonts && g->fonts->atlas && vt_fonts_atlas_changed(g->fonts)) {
    (void)vt_gpu_set_atlas(g, g->fonts->atlas, g->fonts->aw, g->fonts->ah);
    vt_fonts_atlas_clean(g->fonts);
  }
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
  cfg.alphaMode = g->alpha_mode;
  cfg.presentMode = WGPUPresentMode_Fifo;
  wgpuSurfaceConfigure(g->surface, &cfg);
}

static void upload(vt_gpu *g, const vt_vertex *verts, uint32_t nverts, uint32_t w, uint32_t h,
                   const vt_gpu_frame *f) {
  float u[8];
  uint64_t need = (uint64_t)nverts * sizeof(vt_vertex);
  u[0] = (float)w;
  u[1] = (float)h;
  u[2] = f->scale > 0.0f ? f->scale : 1.0f;
  u[3] = 0.0f;
  u[4] = f->transparent ? 1.0f : 0.0f;
  u[5] = f->glass_floor;
  u[6] = u[7] = 0.0f;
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

static void draw_pass(vt_gpu *g, WGPUCommandEncoder enc, WGPUTextureView view, uint32_t w,
                      uint32_t h, uint32_t nverts, const vt_draw_cmd *cmds, uint32_t ncmds,
                      WGPUBindGroup group, uint32_t clear) {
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
  if (nverts > 0 && group) {
    wgpuRenderPassEncoderSetPipeline(pass, g->pipeline);
    wgpuRenderPassEncoderSetBindGroup(pass, 0, group, 0, NULL);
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

static void blur_pass(vt_gpu *g, WGPUCommandEncoder enc, int level, int i) {
  WGPURenderPassColorAttachment ca = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
  WGPURenderPassDescriptor rp = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
  WGPURenderPassEncoder pass;
  ca.view = g->blur_view[level][i % 2];
  ca.loadOp = WGPULoadOp_Clear;
  ca.storeOp = WGPUStoreOp_Store;
  rp.colorAttachmentCount = 1;
  rp.colorAttachments = &ca;
  pass = wgpuCommandEncoderBeginRenderPass(enc, &rp);
  wgpuRenderPassEncoderSetPipeline(pass, g->blur_pipeline);
  wgpuRenderPassEncoderSetBindGroup(pass, 0, g->blur_groups[level][i], 0, NULL);
  wgpuRenderPassEncoderDraw(pass, 3, 1, 0, 0);
  wgpuRenderPassEncoderEnd(pass);
  wgpuRenderPassEncoderRelease(pass);
}

/* Snapshot A (the backdrop) and B (backdrop and page), each blurred, then
 * the whole frame. */
static void encode(vt_gpu *g, WGPUCommandEncoder enc, WGPUTextureView view, uint32_t w,
                   uint32_t h, uint32_t nverts, const vt_draw_cmd *cmds, uint32_t ncmds,
                   const vt_gpu_frame *f) {
  uint32_t split[2];
  int l, i;
  split[0] = f->backdrop_cmds;
  split[1] = f->overlay_cmds;
  if (split[0] > 0 && split[0] <= ncmds && ensure_targets(g, w, h) == 0) {
    for (l = 0; l < 2; l++) {
      if (split[l] == 0 || split[l] > ncmds) continue;
      draw_pass(g, enc, g->snap_view[l], w, h, nverts, cmds, split[l], g->groups[l], f->clear);
      for (i = 0; i < 4; i++) blur_pass(g, enc, l, i);
    }
  }
  draw_pass(g, enc, view, w, h, nverts, cmds, ncmds, g->groups[2], f->clear);
}

int vt_gpu_present(vt_gpu *g, const vt_vertex *verts, uint32_t nverts, const vt_draw_cmd *cmds,
                   uint32_t ncmds, const vt_gpu_frame *f) {
  WGPUSurfaceTexture st = WGPU_SURFACE_TEXTURE_INIT;
  WGPUTextureView view;
  WGPUCommandEncoder enc;
  WGPUCommandBuffer cb;
  if (!g->surface || g->width == 0 || g->height == 0) return 1;
  sync_atlas(g);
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
  upload(g, verts, nverts, g->width, g->height, f);
  view = wgpuTextureCreateView(st.texture, NULL);
  enc = wgpuDeviceCreateCommandEncoder(g->device, NULL);
  encode(g, enc, view, g->width, g->height, nverts, cmds, ncmds, f);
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

int vt_gpu_render_offscreen(vt_gpu *g, uint32_t width, uint32_t height, const vt_vertex *verts,
                            uint32_t nverts, const vt_draw_cmd *cmds, uint32_t ncmds,
                            const vt_gpu_frame *f, uint8_t *out) {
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

  sync_atlas(g);
  if (g->format != WGPUTextureFormat_RGBA8Unorm) {
    create_pipeline(g, WGPUTextureFormat_RGBA8Unorm);
    rebuild_bind_groups(g);
  }
  tex = make_texture(g, width, height, WGPUTextureFormat_RGBA8Unorm,
                     WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_CopySrc);
  view = wgpuTextureCreateView(tex, NULL);
  bd.usage = WGPUBufferUsage_MapRead | WGPUBufferUsage_CopyDst;
  bd.size = (uint64_t)stride * height;
  rb = wgpuDeviceCreateBuffer(g->device, &bd);

  upload(g, verts, nverts, width, height, f);
  enc = wgpuDeviceCreateCommandEncoder(g->device, NULL);
  encode(g, enc, view, width, height, nverts, cmds, ncmds, f);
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
