#ifndef VT_UI_CONFLICT_GPU_H
#define VT_UI_CONFLICT_GPU_H

#include "gpu.h"
#include "vibetype/conflict.h"

/* Same result as vt_conflict_cpu(), computed by a WGSL compute shader with
 * one invocation per (word, chord) pair. Returns 0, or -1 on GPU failure. */
int vt_conflict_gpu(vt_gpu *g, const vt_corpus *c, const uint64_t *masks, uint32_t n_masks,
                    vt_conflict *out);

#endif
