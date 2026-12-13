#include "conflict_gpu.h"

#include <stdlib.h>
#include <string.h>
#include <webgpu/wgpu.h>

static const char k_cs[] =
    "struct Params { n_words: u32, n_chords: u32, pad0: u32, pad1: u32 };\n"
    "@group(0) @binding(0) var<storage, read> words: array<vec4<u32>>;\n"
    "@group(0) @binding(1) var<storage, read> wmeta: array<vec2<u32>>;\n"
    "@group(0) @binding(2) var<storage, read> chords: array<vec4<u32>>;\n"
    "@group(0) @binding(3) var<storage, read_write> score: array<atomic<u32>>;\n"
    "@group(0) @binding(4) var<storage, read_write> example: array<atomic<u32>>;\n"
    "@group(0) @binding(5) var<uniform> params: Params;\n"
    "fn key_at(w: vec4<u32>, i: u32) -> u32 {\n"
    "  return (w[i / 4u] >> ((i % 4u) * 8u)) & 0xffu;\n"
    "}\n"
    "fn bit(k: u32) -> vec2<u32> {\n"
    "  if (k < 32u) { return vec2<u32>(1u << k, 0u); }\n"
    "  return vec2<u32>(0u, 1u << (k - 32u));\n"
    "}\n"
    "@compute @workgroup_size(64)\n"
    "fn main(@builtin(global_invocation_id) gid: vec3<u32>) {\n"
    "  let wi = gid.x;\n"
    "  let ci = gid.y;\n"
    "  if (wi >= params.n_words || ci >= params.n_chords) { return; }\n"
    "  let w = words[wi];\n"
    "  let len = wmeta[wi].x;\n"
    "  let c = chords[ci];\n"
    "  let k = c.z;\n"
    "  if (k == 0u || k > len) { return; }\n"
    "  var hit = false;\n"
    "  for (var span = k; span <= min(k + 1u, len); span = span + 1u) {\n"
    "    for (var s = 0u; s + span <= len; s = s + 1u) {\n"
    "      var acc = vec2<u32>(0u, 0u);\n"
    "      for (var j = 0u; j < span; j = j + 1u) { acc = acc | bit(key_at(w, s + j)); }\n"
    "      if (all(acc == c.xy)) { hit = true; }\n"
    "    }\n"
    "  }\n"
    "  if (hit) {\n"
    "    atomicAdd(&score[ci], wmeta[wi].y);\n"
    "    atomicMin(&example[ci], wi);\n"
    "  }\n"
    "}\n";

static WGPUStringView sv(const char *s) {
  WGPUStringView v;
  v.data = s;
  v.length = WGPU_STRLEN;
  return v;
}

static WGPUBuffer make_buffer(vt_gpu *g, uint64_t size, WGPUBufferUsage usage, const void *data) {
  WGPUBufferDescriptor bd = WGPU_BUFFER_DESCRIPTOR_INIT;
  WGPUBuffer b;
  bd.size = (size + 15u) & ~(uint64_t)15u;
  if (bd.size == 0) bd.size = 16;
  bd.usage = usage | WGPUBufferUsage_CopyDst;
  b = wgpuDeviceCreateBuffer(g->device, &bd);
  if (b && data && size) wgpuQueueWriteBuffer(g->queue, b, 0, data, (size_t)size);
  return b;
}

typedef struct {
  int done, ok;
} map_state;

static void on_mapped(WGPUMapAsyncStatus status, WGPUStringView message, void *u1, void *u2) {
  map_state *m = (map_state *)u1;
  (void)message;
  (void)u2;
  m->ok = status == WGPUMapAsyncStatus_Success;
  m->done = 1;
}

static unsigned popcount64(uint64_t x) {
  unsigned n = 0;
  while (x) {
    x &= x - 1;
    n++;
  }
  return n;
}

int vt_conflict_gpu(vt_gpu *g, const vt_corpus *c, const uint64_t *masks, uint32_t n_masks,
                    vt_conflict *out) {
  WGPUShaderSourceWGSL wgsl = WGPU_SHADER_SOURCE_WGSL_INIT;
  WGPUShaderModuleDescriptor smd = WGPU_SHADER_MODULE_DESCRIPTOR_INIT;
  WGPUComputePipelineDescriptor cpd = WGPU_COMPUTE_PIPELINE_DESCRIPTOR_INIT;
  WGPUBindGroupDescriptor bgd = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
  WGPUBindGroupEntry be[6];
  WGPUBufferMapCallbackInfo mci = WGPU_BUFFER_MAP_CALLBACK_INFO_INIT;
  WGPUShaderModule sm = NULL;
  WGPUComputePipeline pipe = NULL;
  WGPUBindGroupLayout bgl = NULL;
  WGPUBindGroup bg = NULL;
  WGPUBuffer bufs[6], readback = NULL;
  WGPUCommandEncoder enc = NULL;
  WGPUComputePassEncoder pass;
  WGPUCommandBuffer cb = NULL;
  uint32_t *words = NULL, *meta = NULL, *chords = NULL, *init_ex = NULL, params[4], i, j;
  uint64_t out_bytes = (uint64_t)n_masks * 4u;
  map_state ms = {0, 0};
  int rc = -1, k;

  memset(bufs, 0, sizeof(bufs));
  if (n_masks == 0) return 0;
  words = (uint32_t *)calloc((size_t)c->n * 4u, sizeof(uint32_t));
  meta = (uint32_t *)calloc((size_t)c->n * 2u, sizeof(uint32_t));
  chords = (uint32_t *)calloc((size_t)n_masks * 4u, sizeof(uint32_t));
  init_ex = (uint32_t *)malloc((size_t)n_masks * sizeof(uint32_t));
  if (!words || !meta || !chords || !init_ex) goto done;
  for (i = 0; i < c->n; i++) {
    for (j = 0; j < c->len[i]; j++) words[i * 4u + j / 4u] |= (uint32_t)c->keys[i][j] << ((j % 4u) * 8u);
    meta[(size_t)i * 2u] = c->len[i];
    meta[i * 2u + 1u] = c->weight[i];
  }
  for (i = 0; i < n_masks; i++) {
    chords[(size_t)i * 4u] = (uint32_t)(masks[i] & 0xFFFFFFFFu);
    chords[i * 4u + 1u] = (uint32_t)(masks[i] >> 32);
    chords[i * 4u + 2u] = popcount64(masks[i]);
    init_ex[i] = 0xFFFFFFFFu;
  }
  params[0] = c->n;
  params[1] = n_masks;
  params[2] = params[3] = 0;

  bufs[0] = make_buffer(g, (uint64_t)c->n * 16u, WGPUBufferUsage_Storage, words);
  bufs[1] = make_buffer(g, (uint64_t)c->n * 8u, WGPUBufferUsage_Storage, meta);
  bufs[2] = make_buffer(g, (uint64_t)n_masks * 16u, WGPUBufferUsage_Storage, chords);
  bufs[3] = make_buffer(g, out_bytes, WGPUBufferUsage_Storage | WGPUBufferUsage_CopySrc, NULL);
  bufs[4] = make_buffer(g, out_bytes, WGPUBufferUsage_Storage | WGPUBufferUsage_CopySrc, init_ex);
  bufs[5] = make_buffer(g, sizeof(params), WGPUBufferUsage_Uniform, params);
  readback = make_buffer(g, out_bytes * 2u, WGPUBufferUsage_MapRead, NULL);
  for (k = 0; k < 6; k++)
    if (!bufs[k]) goto done;
  if (!readback) goto done;
  {
    /* Scores start at zero (fresh buffers are zeroed, but be explicit). */
    uint32_t *zero = (uint32_t *)calloc(n_masks, sizeof(uint32_t));
    if (!zero) goto done;
    wgpuQueueWriteBuffer(g->queue, bufs[3], 0, zero, (size_t)out_bytes);
    free(zero);
  }

  wgsl.code = sv(k_cs);
  smd.nextInChain = &wgsl.chain;
  smd.label = sv("vibetype-conflicts");
  sm = wgpuDeviceCreateShaderModule(g->device, &smd);
  if (!sm) goto done;
  cpd.label = sv("vibetype-conflicts");
  cpd.compute.module = sm;
  cpd.compute.entryPoint = sv("main");
  pipe = wgpuDeviceCreateComputePipeline(g->device, &cpd);
  if (!pipe) goto done;
  bgl = wgpuComputePipelineGetBindGroupLayout(pipe, 0);
  for (k = 0; k < 6; k++) {
    WGPUBindGroupEntry z = WGPU_BIND_GROUP_ENTRY_INIT;
    be[k] = z;
    be[k].binding = (uint32_t)k;
    be[k].buffer = bufs[k];
    be[k].size = k == 5 ? sizeof(params)
                 : k == 0 ? (uint64_t)c->n * 16u
                 : k == 1 ? (uint64_t)c->n * 8u
                 : k == 2 ? (uint64_t)n_masks * 16u
                          : ((out_bytes + 15u) & ~(uint64_t)15u);
  }
  bgd.layout = bgl;
  bgd.entryCount = 6;
  bgd.entries = be;
  bg = wgpuDeviceCreateBindGroup(g->device, &bgd);
  if (!bg) goto done;

  enc = wgpuDeviceCreateCommandEncoder(g->device, NULL);
  pass = wgpuCommandEncoderBeginComputePass(enc, NULL);
  wgpuComputePassEncoderSetPipeline(pass, pipe);
  wgpuComputePassEncoderSetBindGroup(pass, 0, bg, 0, NULL);
  wgpuComputePassEncoderDispatchWorkgroups(pass, (c->n + 63u) / 64u, n_masks, 1);
  wgpuComputePassEncoderEnd(pass);
  wgpuComputePassEncoderRelease(pass);
  wgpuCommandEncoderCopyBufferToBuffer(enc, bufs[3], 0, readback, 0, out_bytes);
  wgpuCommandEncoderCopyBufferToBuffer(enc, bufs[4], 0, readback, out_bytes, out_bytes);
  cb = wgpuCommandEncoderFinish(enc, NULL);
  wgpuQueueSubmit(g->queue, 1, &cb);

  mci.mode = WGPUCallbackMode_AllowSpontaneous;
  mci.callback = on_mapped;
  mci.userdata1 = &ms;
  wgpuBufferMapAsync(readback, WGPUMapMode_Read, 0, (size_t)(out_bytes * 2u), mci);
  for (k = 0; k < 200000 && !ms.done; k++) {
    wgpuDevicePoll(g->device, 1, NULL);
    wgpuInstanceProcessEvents(g->instance);
  }
  if (ms.done && ms.ok) {
    const uint32_t *r =
        (const uint32_t *)wgpuBufferGetConstMappedRange(readback, 0, (size_t)(out_bytes * 2u));
    if (r) {
      for (i = 0; i < n_masks; i++) {
        out[i].score = r[i];
        out[i].example = r[n_masks + i] == 0xFFFFFFFFu ? -1 : (int32_t)r[n_masks + i];
      }
      rc = 0;
    }
    wgpuBufferUnmap(readback);
  }

done:
  if (cb) wgpuCommandBufferRelease(cb);
  if (enc) wgpuCommandEncoderRelease(enc);
  if (bg) wgpuBindGroupRelease(bg);
  if (bgl) wgpuBindGroupLayoutRelease(bgl);
  if (pipe) wgpuComputePipelineRelease(pipe);
  if (sm) wgpuShaderModuleRelease(sm);
  for (k = 0; k < 6; k++)
    if (bufs[k]) wgpuBufferRelease(bufs[k]);
  if (readback) wgpuBufferRelease(readback);
  free(words);
  free(meta);
  free(chords);
  free(init_ex);
  return rc;
}
