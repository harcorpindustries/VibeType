#include "vibetype/engine.h"

#include <stdlib.h>
#include <string.h>

#include "vibetype/keys.h"
#include "vibetype/chord_index.h"

#define VT_BUF_MAX 32

typedef enum { ST_IDLE, ST_COMBO, ST_SEQ } engine_state;

struct vt_engine {
  const vt_dict *dict;
  char *app;

  /* Active chord index (structure of arrays, scanned on every key). */
  vt_chord_index chords;
  vt_keyset members;
  /* Subset used while paused: only "control" chords. */
  vt_chord_index control;
  vt_keyset control_members;

  /* Active sequence index. */
  uint32_t *seq_ids;
  size_t n_seqs;
  vt_keyset leaders;

  vt_keyset modmask; /* Ctrl/Alt/Meta: holding one bypasses chording */
  uint64_t window_us, overlap_us, seq_timeout_us, undo_us;
  int undo_enabled;

  int paused;
  vt_keyset held;     /* physically held right now */
  vt_keyset consumed; /* held keys whose release must be swallowed */

  engine_state st;
  vt_keyset pending; /* keys whose presses are held back */
  uint64_t t_first, t_last;
  vt_key_event buf[VT_BUF_MAX];
  size_t nbuf;
  uint8_t seq[VT_MAX_SEQ];
  size_t seq_len;

  int undo_armed;
  uint32_t undo_entry;
  uint64_t undo_t;

  uint64_t clock; /* latest time seen; timestamps never go backwards */
};

typedef struct {
  vt_output_fn fn;
  void *ud;
  int emitted;
} sink;

static void emit(sink *s, const vt_output *o) {
  if (s->fn) s->fn(s->ud, o);
  s->emitted++;
}

static void emit_replay(sink *s, const vt_key_event *ev) {
  vt_output o;
  memset(&o, 0, sizeof(o));
  o.kind = VT_OUT_REPLAY;
  o.ev = *ev;
  emit(s, &o);
}

/* ---- index ----------------------------------------------------------- */

static int str_eq(const char *a, const char *b) {
  return a && b && strcmp(a, b) == 0;
}

static int entry_active(const vt_engine *e, const vt_entry *en) {
  return en->app == NULL || str_eq(en->app, e->app);
}

/* A global entry is shadowed by an active app entry with the same keys. */
static int entry_shadowed(const vt_engine *e, const vt_entry *en) {
  size_t i;
  if (en->app != NULL || e->app == NULL) return 0;
  for (i = 0; i < e->dict->n_entries; i++) {
    const vt_entry *o = &e->dict->entries[i];
    if (o == en || o->kind != en->kind || !str_eq(o->app, e->app)) continue;
    if (en->kind == VT_ENTRY_CHORD && vt_keyset_eq(&o->keys, &en->keys))
      return 1;
    if (en->kind == VT_ENTRY_SEQUENCE && o->seq_len == en->seq_len &&
        memcmp(o->seq, en->seq, en->seq_len) == 0)
      return 1;
  }
  return 0;
}

static void index_free(vt_engine *e) {
  vt_chord_index_free(&e->chords);
  vt_chord_index_free(&e->control);
  free(e->seq_ids);
  e->seq_ids = NULL;
  e->n_seqs = 0;
}

static int index_build(vt_engine *e) {
  const vt_dict *d = e->dict;
  size_t i, n = d->n_entries;
  const vt_settings *st = &d->settings;

  index_free(e);
  vt_keyset_clear(&e->members);
  vt_keyset_clear(&e->control_members);
  vt_keyset_clear(&e->leaders);
  e->window_us = (uint64_t)st->window_ms * 1000u;
  e->overlap_us = (uint64_t)st->min_overlap_ms * 1000u;
  e->seq_timeout_us = (uint64_t)st->sequence_timeout_ms * 1000u;
  e->undo_us = (uint64_t)st->undo_window_ms * 1000u;
  e->undo_enabled = st->undo_enabled;

  if (vt_chord_index_init(&e->chords, n) || vt_chord_index_init(&e->control, n))
    return -1;
  if (n > 0) {
    e->seq_ids = (uint32_t *)malloc(n * sizeof(uint32_t));
    if (!e->seq_ids) return -1;
  }
  for (i = 0; i < n; i++) {
    const vt_entry *en = &d->entries[i];
    if (!entry_active(e, en) || entry_shadowed(e, en)) continue;
    if (en->kind == VT_ENTRY_CHORD) {
      uint64_t win = en->window_ms ? (uint64_t)en->window_ms * 1000u : e->window_us;
      vt_chord_index_push(&e->chords, &en->keys, (uint32_t)i, win);
      vt_keyset_union(&e->members, &en->keys);
      if (en->action == VT_ACTION_CONTROL) {
        vt_chord_index_push(&e->control, &en->keys, (uint32_t)i, win);
        vt_keyset_union(&e->control_members, &en->keys);
      }
    } else {
      e->seq_ids[e->n_seqs++] = (uint32_t)i;
      vt_keyset_add(&e->leaders, en->seq[0]);
    }
  }
  vt_chord_index_finalize(&e->chords);
  vt_chord_index_finalize(&e->control);
  return 0;
}

/* ---- lifecycle ------------------------------------------------------- */

vt_engine *vt_engine_create(const vt_dict *dict) {
  vt_engine *e = (vt_engine *)calloc(1, sizeof(*e));
  if (!e) return NULL;
  e->dict = dict;
  vt_keyset_add(&e->modmask, VT_KEY_LCTRL);
  vt_keyset_add(&e->modmask, VT_KEY_RCTRL);
  vt_keyset_add(&e->modmask, VT_KEY_LALT);
  vt_keyset_add(&e->modmask, VT_KEY_RALT);
  vt_keyset_add(&e->modmask, VT_KEY_LMETA);
  vt_keyset_add(&e->modmask, VT_KEY_RMETA);
  if (index_build(e)) {
    vt_engine_destroy(e);
    return NULL;
  }
  return e;
}

void vt_engine_destroy(vt_engine *e) {
  if (!e) return;
  index_free(e);
  free(e->app);
  free(e);
}

/* ---- state helpers --------------------------------------------------- */

static void reset_pending(vt_engine *e) {
  e->st = ST_IDLE;
  e->nbuf = 0;
  e->seq_len = 0;
  vt_keyset_clear(&e->pending);
}

static void do_flush(vt_engine *e, sink *s) {
  size_t i;
  for (i = 0; i < e->nbuf; i++) emit_replay(s, &e->buf[i]);
  reset_pending(e);
}

static void do_fire(vt_engine *e, sink *s, uint32_t entry, uint64_t now) {
  vt_output o;
  vt_keyset still_held = e->pending;
  memset(&o, 0, sizeof(o));
  o.kind = VT_OUT_FIRE;
  o.entry = entry;
  if (vt_keyset_has(&e->held, VT_KEY_LSHIFT) ||
      vt_keyset_has(&e->held, VT_KEY_RSHIFT))
    o.flags |= VT_FIRE_SHIFT;
  emit(s, &o);

  /* Keys of the chord that are still down: swallow their releases. */
  vt_keyset_intersect(&still_held, &e->held);
  vt_keyset_union(&e->consumed, &still_held);

  e->undo_armed = e->undo_enabled;
  e->undo_entry = entry;
  e->undo_t = now;
  reset_pending(e);
}

static void push_buf(vt_engine *e, const vt_key_event *ev) {
  e->buf[e->nbuf++] = *ev;
}

static void seq_lookup(const vt_engine *e, const uint8_t *seq, size_t len,
                       long *exact, int *longer) {
  size_t i;
  *exact = -1;
  *longer = 0;
  for (i = 0; i < e->n_seqs; i++) {
    const vt_entry *en = &e->dict->entries[e->seq_ids[i]];
    if ((size_t)en->seq_len < len || memcmp(en->seq, seq, len) != 0) continue;
    if ((size_t)en->seq_len == len) *exact = (long)e->seq_ids[i];
    else *longer = 1;
  }
}

static const vt_chord_index *active_chords(const vt_engine *e) {
  return e->paused ? &e->control : &e->chords;
}

static uint64_t combo_deadline(const vt_engine *e, vt_scan_result *r) {
  vt_chord_index_scan(active_chords(e), &e->pending, r);
  {
    uint64_t win = r->max_window_us ? r->max_window_us : e->window_us;
    uint64_t by_window = e->t_first + win;
    uint64_t by_overlap = e->t_last + e->overlap_us;
    if (r->exact >= 0 && !r->proper_superset) return by_overlap;
    if (r->exact >= 0) return by_window > by_overlap ? by_window : by_overlap;
    return by_window;
  }
}

static void tick_internal(vt_engine *e, uint64_t now, sink *s) {
  if (e->st == ST_COMBO) {
    vt_scan_result r;
    uint64_t dl = combo_deadline(e, &r);
    if (now < dl) return;
    if (r.exact >= 0) do_fire(e, s, (uint32_t)r.exact, now);
    else do_flush(e, s);
  } else if (e->st == ST_SEQ) {
    long exact;
    int longer;
    if (now < e->t_last + e->seq_timeout_us) return;
    seq_lookup(e, e->seq, e->seq_len, &exact, &longer);
    if (exact >= 0) do_fire(e, s, (uint32_t)exact, now);
    else do_flush(e, s);
  }
}

/* Called for a fresh key press while idle. */
static vt_verdict start(vt_engine *e, const vt_key_event *ev) {
  vt_keyset mods = e->held;
  uint8_t k = ev->key;
  vt_keyset_intersect(&mods, &e->modmask);
  vt_keyset_remove(&mods, k);
  if (!vt_keyset_is_empty(&mods)) return VT_PASS; /* shortcut, not a chord */

  if (vt_keyset_has(e->paused ? &e->control_members : &e->members, k)) {
    e->st = ST_COMBO;
    vt_keyset_clear(&e->pending);
    vt_keyset_add(&e->pending, k);
    e->nbuf = 0;
    push_buf(e, ev);
    e->t_first = e->t_last = ev->t_us;
    return VT_SUPPRESS;
  }
  if (!e->paused && vt_keyset_has(&e->leaders, k)) {
    e->st = ST_SEQ;
    vt_keyset_clear(&e->pending);
    vt_keyset_add(&e->pending, k);
    e->nbuf = 0;
    push_buf(e, ev);
    e->seq[0] = k;
    e->seq_len = 1;
    e->t_first = e->t_last = ev->t_us;
    return VT_SUPPRESS;
  }
  return VT_PASS;
}

static vt_verdict on_down(vt_engine *e, const vt_key_event *ev, sink *s) {
  uint8_t k = ev->key;

  if (vt_keyset_has(&e->held, k)) { /* auto-repeat */
    if (vt_keyset_has(&e->consumed, k)) return VT_SUPPRESS;
    if (e->st != ST_IDLE && vt_keyset_has(&e->pending, k)) return VT_SUPPRESS;
    return VT_PASS;
  }
  vt_keyset_add(&e->held, k);

  if (e->undo_armed) {
    if (k == VT_KEY_BACKSPACE && e->st == ST_IDLE && !e->paused &&
        ev->t_us - e->undo_t <= e->undo_us) {
      vt_output o;
      memset(&o, 0, sizeof(o));
      o.kind = VT_OUT_UNDO;
      o.entry = e->undo_entry;
      e->undo_armed = 0;
      emit(s, &o);
      vt_keyset_add(&e->consumed, k);
      return VT_SUPPRESS;
    }
    if (!vt_key_is_shift(k)) e->undo_armed = 0;
  }

  switch (e->st) {
    case ST_IDLE:
      return start(e, ev);

    case ST_COMBO: {
      vt_keyset np = e->pending;
      vt_scan_result r;
      vt_keyset_add(&np, k);
      vt_chord_index_scan(active_chords(e), &np, &r);
      if (r.any && e->nbuf < VT_BUF_MAX) {
        e->pending = np;
        push_buf(e, ev);
        e->t_last = ev->t_us;
        return VT_SUPPRESS;
      }
      do_flush(e, s);
      return start(e, ev);
    }

    case ST_SEQ: {
      if (e->seq_len < VT_MAX_SEQ && e->nbuf < VT_BUF_MAX) {
        long exact;
        int longer;
        e->seq[e->seq_len] = k;
        seq_lookup(e, e->seq, e->seq_len + 1, &exact, &longer);
        if (exact >= 0 || longer) {
          e->seq_len++;
          vt_keyset_add(&e->pending, k);
          push_buf(e, ev);
          e->t_last = ev->t_us;
          if (exact >= 0 && !longer) do_fire(e, s, (uint32_t)exact, ev->t_us);
          return VT_SUPPRESS;
        }
      }
      do_flush(e, s);
      return start(e, ev);
    }
  }
  return VT_PASS;
}

static vt_verdict on_up(vt_engine *e, const vt_key_event *ev, sink *s) {
  uint8_t k = ev->key;
  vt_keyset_remove(&e->held, k);

  if (vt_keyset_has(&e->consumed, k)) {
    vt_keyset_remove(&e->consumed, k);
    return VT_SUPPRESS;
  }

  switch (e->st) {
    case ST_COMBO:
      if (vt_keyset_has(&e->pending, k)) {
        vt_scan_result r;
        vt_chord_index_scan(active_chords(e), &e->pending, &r);
        if (r.exact >= 0 && ev->t_us - e->t_last >= e->overlap_us) {
          do_fire(e, s, (uint32_t)r.exact, ev->t_us);
          return VT_SUPPRESS;
        }
        do_flush(e, s); /* typing roll-over: the release is replayed too */
      }
      return VT_PASS;

    case ST_SEQ:
      if (vt_keyset_has(&e->pending, k)) {
        if (e->nbuf < VT_BUF_MAX) {
          push_buf(e, ev);
          return VT_SUPPRESS;
        }
        do_flush(e, s);
      }
      return VT_PASS;

    case ST_IDLE:
    default:
      return VT_PASS;
  }
}

/* ---- public API ------------------------------------------------------ */

vt_verdict vt_engine_feed(vt_engine *e, const vt_key_event *ev_in,
                          vt_output_fn fn, void *ud) {
  sink s;
  vt_verdict v;
  vt_key_event evc = *ev_in;
  const vt_key_event *ev = &evc;
  if (evc.t_us < e->clock) evc.t_us = e->clock;
  e->clock = evc.t_us;
  s.fn = fn;
  s.ud = ud;
  s.emitted = 0;
  tick_internal(e, ev->t_us, &s);
  v = (ev->dir == VT_DOWN) ? on_down(e, ev, &s) : on_up(e, ev, &s);
  if (v == VT_PASS && s.emitted) {
    /* Keep order: the current event goes out after what was emitted. */
    emit_replay(&s, ev);
    v = VT_SUPPRESS;
  }
  return v;
}

void vt_engine_tick(vt_engine *e, uint64_t now_us, vt_output_fn fn, void *ud) {
  sink s;
  if (now_us < e->clock) now_us = e->clock;
  e->clock = now_us;
  s.fn = fn;
  s.ud = ud;
  s.emitted = 0;
  tick_internal(e, now_us, &s);
}

uint64_t vt_engine_deadline(const vt_engine *e) {
  if (e->st == ST_COMBO) {
    vt_scan_result r;
    return combo_deadline(e, &r);
  }
  if (e->st == ST_SEQ) return e->t_last + e->seq_timeout_us;
  return 0;
}

void vt_engine_flush(vt_engine *e, vt_output_fn fn, void *ud) {
  sink s;
  s.fn = fn;
  s.ud = ud;
  s.emitted = 0;
  do_flush(e, &s);
}

void vt_engine_set_paused(vt_engine *e, int paused, vt_output_fn fn, void *ud) {
  if (paused) vt_engine_flush(e, fn, ud);
  e->paused = paused ? 1 : 0;
  e->undo_armed = 0;
}

int vt_engine_paused(const vt_engine *e) { return e->paused; }

int vt_engine_rebuild(vt_engine *e, const vt_dict *dict, vt_output_fn fn,
                      void *ud) {
  vt_engine_flush(e, fn, ud);
  e->dict = dict;
  e->undo_armed = 0;
  return index_build(e);
}

void vt_engine_set_app(vt_engine *e, const char *app, vt_output_fn fn,
                       void *ud) {
  char *copy = NULL;
  if (str_eq(app, e->app) || (!app && !e->app)) return;
  if (app) {
    size_t n = strlen(app);
    copy = (char *)malloc(n + 1);
    if (!copy) return;
    memcpy(copy, app, n + 1);
  }
  vt_engine_flush(e, fn, ud);
  free(e->app);
  e->app = copy;
  index_build(e);
}
