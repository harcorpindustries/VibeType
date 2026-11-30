/* Chord detection engine.
 *
 * The host feeds every physical key event in order. For each event the engine
 * returns VT_PASS (let the OS deliver it untouched) or VT_SUPPRESS (swallow
 * it). Keys that might start a chord are held back; once the engine decides,
 * it emits outputs through the callback:
 *
 *   VT_OUT_REPLAY  re-inject a held-back event (it was ordinary typing)
 *   VT_OUT_FIRE    a chord/sequence matched: perform dict entry `entry`
 *   VT_OUT_UNDO    the user pressed Backspace right after `entry` fired
 *
 * Ordering guarantee: if a call emits any output, the current event is
 * included in that output stream where needed and the call returns
 * VT_SUPPRESS, so the host can inject outputs in order.
 *
 * The engine has timers. After each call, the host should call
 * vt_engine_tick() no later than vt_engine_deadline() (if nonzero).
 * All timestamps are monotonic microseconds. Not thread-safe. */
#ifndef VIBETYPE_ENGINE_H
#define VIBETYPE_ENGINE_H

#include <stddef.h>
#include <stdint.h>

#include "vibetype/dict.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum vt_key_dir { VT_DOWN = 0, VT_UP = 1 } vt_key_dir;

typedef struct vt_key_event {
  uint64_t t_us;
  uint8_t key;
  uint8_t dir; /* vt_key_dir */
} vt_key_event;

typedef enum vt_verdict { VT_PASS = 0, VT_SUPPRESS = 1 } vt_verdict;

typedef enum vt_output_kind {
  VT_OUT_REPLAY,
  VT_OUT_FIRE,
  VT_OUT_UNDO
} vt_output_kind;

#define VT_FIRE_SHIFT 0x1u /* a Shift key was held when the chord fired */

typedef struct vt_output {
  vt_output_kind kind;
  vt_key_event ev; /* REPLAY */
  uint32_t entry;  /* FIRE / UNDO: index into dict->entries */
  uint32_t flags;  /* FIRE: VT_FIRE_* */
} vt_output;

typedef void (*vt_output_fn)(void *ud, const vt_output *out);

typedef struct vt_engine vt_engine;

/* The dict must outlive the engine (or until vt_engine_rebuild). */
vt_engine *vt_engine_create(const vt_dict *dict);
void vt_engine_destroy(vt_engine *e);

/* Re-index after the dict changed (hot reload). Pending input is flushed. */
int vt_engine_rebuild(vt_engine *e, const vt_dict *dict, vt_output_fn fn,
                      void *ud);

vt_verdict vt_engine_feed(vt_engine *e, const vt_key_event *ev,
                          vt_output_fn fn, void *ud);
void vt_engine_tick(vt_engine *e, uint64_t now_us, vt_output_fn fn, void *ud);

/* Next time vt_engine_tick must run, or 0 when no timer is pending. */
uint64_t vt_engine_deadline(const vt_engine *e);

/* While paused every new key passes through untouched. */
void vt_engine_set_paused(vt_engine *e, int paused, vt_output_fn fn, void *ud);
int vt_engine_paused(const vt_engine *e);

/* Restrict app-specific entries to this app (NULL = only global entries).
 * Entries without `app` are always active; app-specific entries win over
 * global ones with the same keys. */
void vt_engine_set_app(vt_engine *e, const char *app, vt_output_fn fn,
                       void *ud);

/* Drop everything held back by replaying it now. */
void vt_engine_flush(vt_engine *e, vt_output_fn fn, void *ud);

#ifdef __cplusplus
}
#endif

#endif /* VIBETYPE_ENGINE_H */
