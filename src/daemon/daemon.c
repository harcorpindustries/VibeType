/* The VibeType service: owns the dictionary, the engine and the input
 * backend, executes actions, follows the focused app, reloads the config
 * when it changes, and answers control requests. */
#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif
#include "daemon.h"

#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "ipc.h"
#include "sys.h"
#include "config_edit.h"
#include "osd.h"
#include "sound.h"
#include "tray.h"
#include "vibetype/keysound.h"
#include "vibetype/dict.h"
#include "vibetype/engine.h"
#include "vibetype/expand.h"
#include "vibetype/keys.h"
#include "vibetype/macro.h"
#include "vibetype/packs.h"
#include "vibetype/stats.h"
#include "vibetype/suggest.h"
#include "vibetype/platform.h"
#include "vibetype/simd.h"
#include "vibetype/version.h"

#define HOUSEKEEP_FOCUS_US 300000u
#define HOUSEKEEP_CONFIG_US 1000000u
#define MAX_MACRO_WAIT_MS 500u

typedef struct svc {
  char config_path[1024];
  char socket_path[512];
  int no_input;
  int no_restart;
  /* input runs, but cannot see typing (permission, secure input) */
  char input_warning[400];
  int input_health;
  uint64_t next_health_us;
  int restart; /* quit, and start again in a fresh process */

  vt_dict dict;
  vt_engine *eng;
  vt_platform *plat;
  unsigned long *counters;

  int64_t config_mtime;
  uint64_t next_focus_us, next_config_us;
  char app[128];

  unsigned long fired;
  unsigned long keys; /* key presses seen: how many, never which */
  size_t last_typed, last_cursor_back;
  int last_was_text;
  char last_error[640];
  char input_error[640]; /* why input capture is not running (if so) */

  /* One pending control request, handed from the IPC thread. */
  vt_mutex *mu;
  char cmd[512];
  int cmd_pending;
  char *resp;
  int resp_ready;

  volatile int quit;
  int tray;
  /* A pause the window holds while you practise: it must be renewed, so a
   * window that crashes or is killed cannot leave chords switched off. */
  uint64_t lease_until_us;
  int app_off;      /* the focused app is in settings.disabled_apps */

  vt_stats stats;          /* only filled while settings.stats_enabled */
  vt_keyset stats_held;    /* to ignore auto-repeat */
  vt_corpus words;         /* the built-in common words: the only ones counted */
  vt_wordtrack wt;         /* the word being typed (cleared at every word end) */
  char stats_path[1100];
  uint64_t next_stats_save_us;
  char layout_desc[160]; /* keyboard layout used to type (Linux) */
  char layout_setting[64];
  vt_sound *snd;           /* mechanical key sounds */
  char sound_error[200];   /* why sounds cannot play (if so) */
} svc;

static void vt_log(const char *fmt, ...) {
  char ts[32];
  time_t t = time(NULL);
  struct tm tmv;
  va_list ap;
#if defined(_WIN32)
  localtime_s(&tmv, &t);
#else
  localtime_r(&t, &tmv);
#endif
  (void)strftime(ts, sizeof(ts), "%Y-%m-%d %H:%M:%S", &tmv);
  (void)fprintf(stderr, "[%s] ", ts);
  va_start(ap, fmt);
  (void)vfprintf(stderr, fmt, ap);
  va_end(ap);
  (void)fputc('\n', stderr);
  (void)fflush(stderr);
}

static uint64_t now_us(void) { return vt_platform_now_us(); }

/* The VibeType window's process, as the focused-app lookups name it. */
static int is_vibetype_window(const char *app) { return strncmp(app, "vibetype", 8) == 0; }

/* ---- config ---------------------------------------------------------- */

int vt_default_config_path(char *buf, size_t cap) {
  char dir[900];
  if (vt_config_dir(dir, sizeof(dir))) return -1;
#if defined(_WIN32)
  snprintf(buf, cap, "%s\\chords.toml", dir);
#else
  (void)snprintf(buf, cap, "%s/chords.toml", dir);
#endif
  return 0;
}

/* Copies chords.toml and practice progress from the folder older versions
 * used, when the new default file does not exist yet. */
static int migrate_legacy(const char *path, const char *dir) {
  static const char *const files[] = {"chords.toml", "practice.tsv"};
  char legacy[900], def[1024], from[1100], to[1100];
  size_t i;
  int copied = 0;
  if (vt_default_config_path(def, sizeof(def)) != 0 || strcmp(def, path) != 0) return 0;
  if (vt_legacy_config_dir(legacy, sizeof(legacy)) != 0) return 0;
  for (i = 0; i < sizeof(files) / sizeof(files[0]); i++) {
    char *data;
    size_t len = 0;
#if defined(_WIN32)
    snprintf(from, sizeof(from), "%s\\%s", legacy, files[i]);
    snprintf(to, sizeof(to), "%s\\%s", dir, files[i]);
#else
    (void)snprintf(from, sizeof(from), "%s/%s", legacy, files[i]);
    (void)snprintf(to, sizeof(to), "%s/%s", dir, files[i]);
#endif
    data = vt_read_file(from, &len);
    if (!data) continue;
    if (vt_write_file(to, data, len) == 0) copied++;
    free(data);
  }
  if (copied) vt_log("moved your chords from %s to %s", legacy, dir);
  return copied;
}

int vt_ensure_config(const char *path) {
  char dir[1024];
  const char *text;
  if (vt_file_exists(path)) return 0;
  (void)snprintf(dir, sizeof(dir), "%s", path);
  vt_path_dirname(dir);
  vt_mkdirs(dir);
  if (migrate_legacy(path, dir) && vt_file_exists(path)) return 0;
  text = vt_default_config_text();
  return vt_write_file(path, text, strlen(text));
}

static void on_output(void *ud, const vt_output *o);
static void stats_save(svc *d);
static void apply_pause(svc *d);
static void update_layout(svc *d, int force);
static void check_lease(svc *d, uint64_t now);

/* Loads the config into a fresh dictionary and swaps it in. On error the
 * running configuration stays as it was. */
static void tray_sound_tick(svc *d);

/* Opens or closes the sound device to match the settings. */
static void apply_sound(svc *d) {
  const vt_settings *st = &d->dict.settings;
  char err[200];
  if (!d->snd) return;
  if (vt_sound_configure(d->snd, st->sound && !d->no_input, st->sound_volume, st->sound_profile,
                         st->sound_release, err, sizeof(err)) != 0) {
    if (strcmp(err, d->sound_error) != 0) vt_log("key sounds: %s", err);
    (void)snprintf(d->sound_error, sizeof(d->sound_error), "%s", err);
  } else {
    d->sound_error[0] = '\0';
  }
  tray_sound_tick(d);
}

/* Turns key sounds on or off and saves it in the chord file. */
static void set_sound(svc *d, int on) {
  char err[512];
  if (vt_cfg_set_setting(d->config_path, "sound", on ? "true" : "false", err, sizeof(err)) == 0)
    d->config_mtime = vt_file_mtime(d->config_path); /* nothing else changed: no reload */
  else
    vt_log("cannot save the sound setting: %s", err);
  d->dict.settings.sound = on;
  apply_sound(d);
  vt_log("key sounds %s", on ? "on" : "off");
}

static int load_config(svc *d, char *err, size_t errlen) {
  vt_dict nd;
  unsigned long *nc;
  char *text;
  size_t len = 0;

  d->config_mtime = vt_file_mtime(d->config_path);
  text = vt_read_file(d->config_path, &len);
  if (!text) {
    (void)snprintf(err, errlen, "cannot read %.400s", d->config_path);
    return -1;
  }
  vt_dict_init(&nd);
  if (vt_dict_load_string(&nd, text, len, err, errlen) || vt_dict_apply_packs(&nd, err, errlen)) {
    free(text);
    vt_dict_free(&nd);
    return -1;
  }
  free(text);
  nc = (unsigned long *)calloc(nd.n_entries ? nd.n_entries : 1, sizeof(*nc));
  if (!nc) {
    vt_dict_free(&nd);
    (void)snprintf(err, errlen, "out of memory");
    return -1;
  }
  if (d->eng) {
    /* Flush held-back keys under the old dictionary first. */
    vt_engine_flush(d->eng, on_output, d);
  }
  vt_dict_free(&d->dict);
  d->dict = nd;
  free(d->counters);
  d->counters = nc;
  d->last_was_text = 0;
  if (d->eng) {
    if (vt_engine_rebuild(d->eng, &d->dict, on_output, d)) {
      (void)snprintf(err, errlen, "out of memory");
      return -1;
    }
  } else {
    d->eng = vt_engine_create(&d->dict);
    if (!d->eng) {
      (void)snprintf(err, errlen, "out of memory");
      return -1;
    }
  }
  vt_engine_set_app(d->eng, d->app[0] ? d->app : NULL, on_output, d);
  apply_sound(d);
  return 0;
}

static int reload(svc *d, char *msg, size_t cap) {
  char err[512];
  if (load_config(d, err, sizeof(err))) {
    (void)snprintf(d->last_error, sizeof(d->last_error), "%.600s", err);
    vt_log("config error, keeping previous chords: %s", err);
    (void)snprintf(msg, cap, "error: %.500s", err);
    return -1;
  }
  d->last_error[0] = '\0';
  vt_log("loaded %zu entries from %s", d->dict.n_entries, d->config_path);
  update_layout(d, 0);
  /* re-check the focused app against a possibly changed disabled_apps */
  d->app[0] = '\0';
  d->app_off = 0;
  apply_pause(d);
  d->next_focus_us = 0;
  (void)snprintf(msg, cap, "ok reloaded %zu entries", d->dict.n_entries);
  return 0;
}

/* Applies the keyboard_layout setting (Linux types through the layout) and
 * follows the desktop when it changes. */
static void update_layout(svc *d, int force) {
  char desc[160];
  if (!d->plat) return;
  if (force || strcmp(d->layout_setting, d->dict.settings.keyboard_layout) != 0) {
    memcpy(d->layout_setting, d->dict.settings.keyboard_layout, sizeof(d->layout_setting));
    vt_platform_set_layout(d->plat, d->layout_setting);
  } else {
    vt_platform_check_layout(d->plat);
  }
  vt_platform_layout_desc(d->plat, desc, sizeof(desc));
  if (strcmp(desc, d->layout_desc) != 0) {
    memcpy(d->layout_desc, desc, sizeof(desc));
    vt_log("keyboard layout: %s", desc);
  }
}

/* ---- actions --------------------------------------------------------- */

static void tap_key(svc *d, uint8_t key, unsigned times) {
  unsigned i;
  if (!d->plat) return;
  for (i = 0; i < times; i++) {
    vt_platform_send_key(d->plat, key, 1);
    vt_platform_send_key(d->plat, key, 0);
  }
}

typedef struct {
  vt_action_kind kind;
  char *payload;
} bg_job;

static void bg_run(void *arg) {
  bg_job *j = (bg_job *)arg;
  int rc = -1;
  switch (j->kind) {
    case VT_ACTION_LAUNCH: rc = vt_platform_launch(j->payload); break;
    case VT_ACTION_OPEN: rc = vt_platform_open(j->payload); break;
    case VT_ACTION_SHELL: rc = vt_platform_shell(j->payload); break;
    default: break;
  }
  if (rc) vt_log("%s failed: %s", vt_action_name(j->kind), j->payload);
  free(j->payload);
  free(j);
}

/* Process launches can be slow; never block the input thread on them. */
static void run_in_background(vt_action_kind kind, const char *payload) {
  bg_job *j = (bg_job *)malloc(sizeof(*j));
  size_t n = strlen(payload);
  if (!j) return;
  j->kind = kind;
  j->payload = (char *)malloc(n + 1);
  if (!j->payload) {
    free(j);
    return;
  }
  memcpy(j->payload, payload, n + 1);
  if (vt_thread_detached(bg_run, j) != 0) bg_run(j);
}

static void run_macro(svc *d, const char *spec) {
  vt_macro_step steps[32];
  int n = vt_parse_macro(spec, steps, 32), i, k;
  unsigned waited = 0;
  if (n < 0) {
    vt_log("invalid key macro: %s", spec);
    return;
  }
  if (!d->plat) return;
  for (i = 0; i < n; i++) {
    if (steps[i].n_keys == 0) {
      unsigned w = steps[i].wait_ms;
      if (waited + w > MAX_MACRO_WAIT_MS) w = MAX_MACRO_WAIT_MS - waited;
      vt_sleep_ms(w);
      waited += w;
      continue;
    }
    for (k = 0; k < steps[i].n_keys; k++) vt_platform_send_key(d->plat, steps[i].keys[k], 1);
    for (k = steps[i].n_keys - 1; k >= 0; k--) vt_platform_send_key(d->plat, steps[i].keys[k], 0);
  }
}

/* VibeType is always on. Chords are only off while the practice window
 * holds them off, or while an app from disabled_apps is in front. */
static void apply_pause(svc *d) {
  int want = d->lease_until_us != 0 || d->app_off;
  if (want != vt_engine_paused(d->eng)) vt_engine_set_paused(d->eng, want, on_output, d);
}

static void control(svc *d, const char *what) {
  char msg[256];
  if (strcmp(what, "reload") == 0) reload(d, msg, sizeof(msg));
  else vt_log("unknown control action: %s", what);
}

static void type_text_entry(svc *d, const vt_entry *en, uint32_t idx, uint32_t flags) {
  vt_expand_ctx ctx;
  vt_expansion ex;
  char *clip = NULL;
  memset(&ctx, 0, sizeof(ctx));
  if (strstr(en->payload, "${clipboard}")) clip = vt_platform_clipboard_get();
  ctx.clipboard = clip;
  ctx.counter = d->counters[idx];
  ctx.capitalize = d->dict.settings.auto_capitalize && (flags & VT_FIRE_SHIFT);
  ctx.auto_space = d->dict.settings.auto_space;
  if (vt_expand(en->payload, &ctx, &ex) != 0) {
    vt_log("cannot expand entry at line %d", en->line);
    free(clip);
    return;
  }
  free(clip);
  if (d->plat) {
    if (vt_platform_type_text(d->plat, ex.text, ex.len) != 0)
      vt_log("some characters could not be typed (line %d)", en->line);
    tap_key(d, VT_KEY_LEFT, (unsigned)ex.cursor_back);
  }
  d->last_typed = ex.typed_chars;
  d->last_cursor_back = ex.cursor_back;
  d->last_was_text = 1;
  if (d->dict.settings.stats_enabled)
    vt_stats_add_chord(&d->stats, en->keys_spec ? en->keys_spec : "?", en->payload, ex.typed_chars,
                   en->kind == VT_ENTRY_CHORD ? vt_keyset_count(&en->keys) : en->seq_len,
                   time(NULL));
  vt_expansion_free(&ex);
}

/* "t+h+e" and what it did, for the pop-up. */
static void show_popup(svc *d, const vt_entry *en) {
  char body[160];
  size_t i, n = 0;
  const char *src = en->payload ? en->payload : "";
  if (en->action != VT_ACTION_TEXT) {
    n = (size_t)snprintf(body, sizeof(body), "%s ", vt_action_name(en->action));
    if (n > sizeof(body) - 4) n = sizeof(body) - 4; /* room for "..." and the end */
  }
  for (i = 0; src[i] && n + 4 < sizeof(body); i++) {
    char c = src[i];
    if (c == '\n') break;
    body[n++] = (c == '\t') ? ' ' : c;
  }
  if (src[i] && src[i] != '\n') {
    /* too long: do not cut a UTF-8 sequence in half */
    while (n > 0 && ((unsigned char)body[n - 1] & 0xC0) == 0x80) n--;
    if (n > 0 && ((unsigned char)body[n - 1] & 0xC0) == 0xC0) n--;
  }
  if (src[i]) {
    memcpy(body + n, "\xe2\x80\xa6", 3); /* "..." */
    n += 3;
  }
  body[n] = '\0';
  vt_osd_show(en->keys_spec ? en->keys_spec : "chord", body);
  (void)d;
}

static void execute(svc *d, uint32_t idx, uint32_t flags) {
  const vt_entry *en = &d->dict.entries[idx];
  d->fired++;
  if (d->dict.settings.popup) show_popup(d, en);
  d->counters[idx]++;
  d->last_was_text = 0;
  switch (en->action) {
    case VT_ACTION_TEXT:
      type_text_entry(d, en, idx, flags);
      break;
    case VT_ACTION_LAUNCH:
    case VT_ACTION_OPEN:
    case VT_ACTION_SHELL:
      run_in_background(en->action, en->payload);
      break;
    case VT_ACTION_MEDIA: {
      uint8_t key = vt_key_from_name(en->payload, strlen(en->payload));
      if (key) tap_key(d, key, 1);
      else vt_log("unknown media key: %s", en->payload);
      break;
    }
    case VT_ACTION_KEYS:
      run_macro(d, en->payload);
      break;
    case VT_ACTION_CONTROL:
      control(d, en->payload);
      break;
  }
}

/* A key that was really typed: counts listed common words (statistics on,
 * outside the VibeType window, whose practice and tests are not your typing). */
static void track_word(svc *d, uint8_t key, int down) {
  int w;
  if (!d->dict.settings.stats_enabled || d->words.n == 0) return;
  if (vt_engine_paused(d->eng) || is_vibetype_window(d->app)) {
    vt_wordtrack_reset(&d->wt);
    return;
  }
  w = vt_wordtrack_key(&d->wt, &d->words, key, down);
  if (w >= 0) vt_stats_add_word(&d->stats, d->words.words[w]);
}

static void on_output(void *ud, const vt_output *o) {
  svc *d = (svc *)ud;
  switch (o->kind) {
    case VT_OUT_REPLAY:
      if (d->plat) vt_platform_send_key(d->plat, o->ev.key, o->ev.dir == VT_DOWN);
      track_word(d, o->ev.key, o->ev.dir == VT_DOWN);
      break;
    case VT_OUT_FIRE:
      vt_wordtrack_reset(&d->wt); /* chord text is not counted as typing */
      execute(d, o->entry, o->flags);
      break;
    case VT_OUT_UNDO:
      vt_wordtrack_reset(&d->wt);
      if (d->last_was_text) {
        /* Step back over text after the cursor, then delete it all. */
        tap_key(d, VT_KEY_RIGHT, (unsigned)d->last_cursor_back);
        tap_key(d, VT_KEY_BACKSPACE, (unsigned)d->last_typed);
        d->last_was_text = 0;
      } else {
        tap_key(d, VT_KEY_BACKSPACE, 1); /* nothing to undo: plain Backspace */
      }
      break;
  }
}

/* ---- control requests ------------------------------------------------ */

static void append(char *buf, size_t cap, const char *fmt, ...) {
  size_t n = strlen(buf);
  va_list ap;
  if (n + 1 >= cap) return;
  va_start(ap, fmt);
  (void)vsnprintf(buf + n, cap - n, fmt, ap);
  va_end(ap);
}

static void describe_keys(const vt_entry *en, char *out, size_t cap) {
  int k, first = 1;
  out[0] = '\0';
  if (en->keys_spec) {
    (void)snprintf(out, cap, "%s", en->keys_spec);
    return;
  }
  if (en->kind == VT_ENTRY_SEQUENCE) {
    for (k = 0; k < en->seq_len; k++) {
      const char *n = vt_key_name(en->seq[k]);
      append(out, cap, "%s%s", k ? " " : "", n ? n : "?");
    }
    return;
  }
  for (k = 0; k < 256; k++) {
    if (vt_keyset_has(&en->keys, (uint8_t)k)) {
      const char *n = vt_key_name((uint8_t)k);
      append(out, cap, "%s%s", first ? "" : "+", n ? n : "?");
      first = 0;
    }
  }
}

static void cmd_list(svc *d, char *resp, size_t cap) {
  size_t i;
  (void)snprintf(resp, cap, "ok %zu\n", d->dict.n_entries);
  for (i = 0; i < d->dict.n_entries; i++) {
    const vt_entry *en = &d->dict.entries[i];
    char keys[256], payload[200];
    size_t j, k = 0;
    describe_keys(en, keys, sizeof(keys));
    for (j = 0; en->payload[j] && k + 3 < sizeof(payload); j++) {
      char c = en->payload[j];
      if (c == '\n') {
        payload[k++] = '\\';
        payload[k++] = 'n';
      } else if (c == '\t') {
        payload[k++] = '\\';
        payload[k++] = 't';
      } else {
        payload[k++] = c;
      }
    }
    payload[k] = '\0';
    append(resp, cap, "%s\t%s\t%s\t%s\t%s\t%lu\n",
           en->kind == VT_ENTRY_CHORD ? "chord" : "sequence", keys,
           vt_action_name(en->action), payload, en->app ? en->app : "*",
           d->counters[i]);
  }
}

/* One line per check of this process's own permissions ("check <level>
 * <message>", line breaks in a message sent as tabs). */
typedef struct {
  char *buf;
  size_t cap;
} check_out;

static void check_line(void *ud, int level, const char *msg) {
  check_out *o = (check_out *)ud;
  size_t n = strlen(o->buf), k;
  append(o->buf, o->cap, "check %d %s\n", level, msg);
  for (k = n; o->buf[k]; k++)
    if (o->buf[k] == '\n' && o->buf[k + 1]) o->buf[k] = '\t';
}

static void execute_command(svc *d, const char *cmd, char *resp, size_t cap) {
  check_lease(d, now_us()); /* never report a hold that has run out */
  if (strcmp(cmd, "ping") == 0) {
    (void)snprintf(resp, cap, "ok pong\n");
  } else if (strcmp(cmd, "status") == 0) {
    size_t i, chords = 0, seqs = 0;
    for (i = 0; i < d->dict.n_entries; i++) {
      if (d->dict.entries[i].kind == VT_ENTRY_CHORD) chords++;
      else seqs++;
    }
    (void)snprintf(resp, cap,
             "ok\nstate %s\nversion %s\nbackend %s\nsimd %s\nchords %zu\n"
             "sequences %zu\nfired %lu\nkeys %lu\napp %s\nconfig %s\n",
             d->input_error[0] ? "waiting" : "running",
             vt_version_string(),
             d->no_input ? "none" : vt_platform_name(), vt_simd_name(vt_simd_active()),
             chords, seqs, d->fired, d->keys, d->app[0] ? d->app : "-", d->config_path);
    if (d->last_error[0]) append(resp, cap, "error %s\n", d->last_error);
    if (d->input_error[0]) append(resp, cap, "input %s\n", d->input_error);
    else if (d->input_warning[0]) append(resp, cap, "warning %s\n", d->input_warning);
    if (d->layout_desc[0]) append(resp, cap, "layout %s\n", d->layout_desc);
    if (d->sound_error[0]) append(resp, cap, "sound error %s\n", d->sound_error);
    else if (d->dict.settings.sound)
      append(resp, cap, "sound on %s %u%%\n", vt_sound_profile_name(d->dict.settings.sound_profile),
             (unsigned)d->dict.settings.sound_volume);
    else append(resp, cap, "sound off\n");
    if (vt_engine_paused(d->eng))
      append(resp, cap, "chords-off %s\n", d->lease_until_us ? "practice" : "app");
  } else if (strcmp(cmd, "checks") == 0) {
    /* run here, so they describe the service and not whoever asks */
    check_out o;
    (void)snprintf(resp, cap, "ok\n");
    o.buf = resp;
    o.cap = cap;
    vt_platform_doctor(check_line, &o);
  } else if (strncmp(cmd, "pause-for ", 10) == 0) {
    long secs = strtol(cmd + 10, NULL, 10);
    char front[128];
    if (secs < 1) secs = 1;
    if (secs > 30) secs = 30;
    /* Only the window in front may hold chords off: a window left behind
     * (or one that missed losing focus) can never switch them off in the
     * app you are actually typing in. */
    if (!d->no_input && vt_platform_focused_app(front, sizeof(front)) == 0 && front[0] &&
        !is_vibetype_window(front)) {
      if (d->lease_until_us) {
        d->lease_until_us = 0;
        apply_pause(d);
      }
      (void)snprintf(resp, cap, "ok ignored: %.100s is in front\n", front);
    } else {
      if (!d->lease_until_us) vt_log("chords off while practising");
      d->lease_until_us = now_us() + (uint64_t)secs * 1000000u;
      apply_pause(d);
      (void)snprintf(resp, cap, "ok paused\n");
    }
  } else if (strcmp(cmd, "resume-lease") == 0) {
    if (d->lease_until_us) {
      d->lease_until_us = 0;
      apply_pause(d);
      vt_log("practice over");
    }
    (void)snprintf(resp, cap, "ok %s\n", vt_engine_paused(d->eng) ? "off" : "running");
  } else if (strcmp(cmd, "pause") == 0 || strcmp(cmd, "resume") == 0 ||
             strcmp(cmd, "toggle") == 0) {
    (void)snprintf(resp, cap,
             "error: VibeType is always on. To turn chords off in an app, add it to "
             "'Turn chords off in these apps' in Settings (disabled_apps).\n");
  } else if (strncmp(cmd, "sound ", 6) == 0) {
    const char *a = cmd + 6;
    if (!strcmp(a, "on") || !strcmp(a, "off") || !strcmp(a, "toggle")) {
      set_sound(d, !strcmp(a, "toggle") ? !d->dict.settings.sound : !strcmp(a, "on"));
    } else if (!strcmp(a, "test")) {
      vt_sound_test(d->snd);
    } else {
      (void)snprintf(resp, cap, "error: expected sound on|off|toggle|test\n");
      return;
    }
    if (d->sound_error[0]) (void)snprintf(resp, cap, "error: %s\n", d->sound_error);
    else (void)snprintf(resp, cap, "ok sound %s\n", d->dict.settings.sound ? "on" : "off");
  } else if (strcmp(cmd, "reload") == 0) {
    reload(d, resp, cap);
    append(resp, cap, "\n");
  } else if (strcmp(cmd, "list") == 0) {
    cmd_list(d, resp, cap);
  } else if (strcmp(cmd, "flush") == 0) {
    stats_save(d);
    (void)snprintf(resp, cap, "ok\n");
  } else if (strcmp(cmd, "stats-reset") == 0) {
    vt_stats_free(&d->stats);
    vt_stats_init(&d->stats);
    vt_wordtrack_reset(&d->wt);
    (void)remove(d->stats_path);
    (void)snprintf(resp, cap, "ok statistics deleted\n");
  } else if (strcmp(cmd, "quit") == 0) {
    d->quit = 1;
    if (d->plat) vt_platform_stop(d->plat);
    (void)snprintf(resp, cap, "ok bye\n");
  } else {
    (void)snprintf(resp, cap, "error: unknown command '%s'\n", cmd);
  }
}

/* Runs on the input thread. */
static void process_pending(svc *d) {
  vt_mutex_lock(d->mu);
  if (d->cmd_pending) {
    d->resp[0] = '\0';
    execute_command(d, d->cmd, d->resp, VT_IPC_MAX_RESPONSE);
    d->cmd_pending = 0;
    d->resp_ready = 1;
  }
  vt_mutex_unlock(d->mu);
}

/* Runs on the IPC thread: hand the request over and wait for the answer. */
static void ipc_handler(void *ud, const char *cmd, char *resp, size_t cap) {
  svc *d = (svc *)ud;
  uint64_t start = vt_mono_ms();
  vt_mutex_lock(d->mu);
  (void)snprintf(d->cmd, sizeof(d->cmd), "%s", cmd);
  d->cmd_pending = 1;
  d->resp_ready = 0;
  vt_mutex_unlock(d->mu);
  if (d->plat) vt_platform_wake(d->plat);
  for (;;) {
    int ready;
    vt_mutex_lock(d->mu);
    ready = d->resp_ready;
    if (ready) {
      (void)snprintf(resp, cap, "%s", d->resp);
      d->resp_ready = 0;
    }
    vt_mutex_unlock(d->mu);
    if (ready) return;
    if (vt_mono_ms() - start > 5000) {
      vt_mutex_lock(d->mu);
      d->cmd_pending = 0;
      vt_mutex_unlock(d->mu);
      (void)snprintf(resp, cap, "error: timed out\n");
      return;
    }
    vt_sleep_ms(1);
  }
}

/* ---- tray ------------------------------------------------------------- */

#if !defined(_WIN32)
/* `s` in single quotes for /bin/sh, a quote in it written as '\''.
 * Returns 0, or -1 if it does not fit. */
static int sh_quote(char *out, size_t cap, const char *s) {
  size_t k = 0;
  if (cap < 3) return -1;
  out[k++] = '\'';
  for (; *s; s++) {
    if (*s == '\'') {
      if (k + 4 >= cap) return -1;
      memcpy(out + k, "'\\''", 4);
      k += 4;
    } else {
      if (k + 1 >= cap) return -1;
      out[k++] = *s;
    }
  }
  if (k + 2 > cap) return -1;
  out[k++] = '\'';
  out[k] = '\0';
  return 0;
}
#endif

static void tray_open_ui(void *ud) {
  char exe[1024], line[1200];
  (void)ud;
  if (vt_self_exe(exe, sizeof(exe)) != 0) return;
  vt_path_dirname(exe);
#if defined(_WIN32)
  snprintf(line, sizeof(line), "start \"\" \"%s\\vibetype-ui.exe\"", exe);
#else
  {
    char ui[1100];
    (void)snprintf(ui, sizeof(ui), "%s/vibetype-ui", exe);
    if (sh_quote(line, sizeof(line), ui) != 0) {
      vt_log("cannot open the VibeType window: its folder name is too long");
      return;
    }
  }
#endif
  if (vt_platform_shell(line) != 0) vt_log("cannot open the VibeType window");
}

#if defined(_WIN32) || defined(__APPLE__)
/* The tray runs on the input thread. */
static void tray_quit(void *ud) {
  svc *d = (svc *)ud;
  vt_log("quit from the menu");
  d->quit = 1;
  if (d->plat) vt_platform_stop(d->plat);
}
#else
/* The tray has a thread of its own: go through the control channel, which
 * hands the request to the input thread. */
static void tray_quit(void *ud) {
  svc *d = (svc *)ud;
  vt_log("quit from the menu");
  free(vt_ipc_request(d->socket_path, "quit", 2000));
}
#endif

#if defined(_WIN32) || defined(__APPLE__)
static void tray_toggle_sound(void *ud) {
  svc *d = (svc *)ud;
  set_sound(d, !d->dict.settings.sound);
}
#else
static void tray_toggle_sound(void *ud) {
  svc *d = (svc *)ud;
  free(vt_ipc_request(d->socket_path, "sound toggle", 2000));
}
#endif

static void tray_sound_tick(svc *d) {
  if (d->tray) vt_tray_set_sound(d->dict.settings.sound && !d->sound_error[0]);
}

static void tray_refresh(svc *d) {
  if (d->tray)
    vt_tray_update(d->input_error[0] || d->input_warning[0] ? 2
                                                            : (vt_engine_paused(d->eng) ? 1 : 0));
}

/* ---- platform callbacks ---------------------------------------------- */

static vt_verdict cb_key(void *ud, const vt_key_event *ev) {
  svc *d = (svc *)ud;
  /* every physical press clicks, chord keys included; text that chords
   * type is injected and never comes through here */
  vt_sound_key(d->snd, ev->key, ev->dir == VT_DOWN);
  if (ev->dir == VT_DOWN) d->keys++;
  if (d->dict.settings.stats_enabled) {
    if (ev->dir == VT_DOWN) {
      if (!vt_keyset_has(&d->stats_held, ev->key)) {
        vt_keyset_add(&d->stats_held, ev->key);
        vt_stats_add_key(&d->stats, ev->key, time(NULL));
      }
    } else {
      vt_keyset_remove(&d->stats_held, ev->key);
    }
  }
  {
    vt_verdict v = vt_engine_feed(d->eng, ev, on_output, d);
    if (v == VT_PASS) track_word(d, ev->key, ev->dir == VT_DOWN);
    return v;
  }
}

static void stats_save(svc *d) {
  if (d->stats.dirty && vt_stats_save(&d->stats, d->stats_path) != 0)
    vt_log("cannot save statistics to %s", d->stats_path);
}

static void check_lease(svc *d, uint64_t now) {
  if (d->lease_until_us && d->app[0] && !is_vibetype_window(d->app)) {
    /* you switched to another app: practice is over, whatever the window says */
    d->lease_until_us = 0;
    apply_pause(d);
    vt_log("chords back on in %s", d->app);
    return;
  }
  if (d->lease_until_us && now >= d->lease_until_us) {
    d->lease_until_us = 0;
    apply_pause(d);
    vt_log("the window stopped renewing its pause: chords are back on");
  }
}

/* Whether typing actually reaches us: a missing Input Monitoring
 * permission or another app's Secure Keyboard Entry leaves the tap running
 * but blind to everything except shortcuts. */
static void check_input_health(svc *d, uint64_t now) {
  char msg[400];
  int h;
  if (d->no_input || !d->plat || now < d->next_health_us) return;
  d->next_health_us = now + 2000000u;
  h = vt_platform_input_health(msg, sizeof(msg));
  if (h == d->input_health && !strcmp(msg, d->input_warning)) return;
  if (h != VT_INPUT_OK) vt_log("input: %s", msg);
  else vt_log("input: typing reaches VibeType again");
  if (d->input_health == VT_INPUT_NO_ACCESS && h != VT_INPUT_NO_ACCESS && !d->no_restart) {
    /* Access granted while running: start over in a fresh process so the
     * new permission applies to everything. */
    vt_log("input access granted: restarting to finish starting up");
    d->restart = 1;
    d->quit = 1;
    vt_platform_stop(d->plat);
  }
  d->input_health = h;
  (void)snprintf(d->input_warning, sizeof(d->input_warning), "%s", msg);
}

static void housekeeping(svc *d, uint64_t now) {
  check_input_health(d, now);
  if (now >= d->next_focus_us) {
    char app[128];
    d->next_focus_us = now + HOUSEKEEP_FOCUS_US;
    if (vt_platform_focused_app(app, sizeof(app)) != 0) app[0] = '\0';
    if (strcmp(app, d->app) != 0) {
      int i, off = 0;
      memcpy(d->app, app, sizeof(app));
      vt_engine_set_app(d->eng, app[0] ? app : NULL, on_output, d);
      for (i = 0; i < d->dict.settings.n_disabled_apps && app[0]; i++)
        if (!strcmp(d->dict.settings.disabled_apps[i], app)) off = 1;
      if (off != d->app_off) {
        d->app_off = off;
        if (off) vt_log("chords off in %s", app);
        else vt_log("chords back on");
        apply_pause(d);
      }
    }
  }
  check_lease(d, now);
  if (now >= d->next_stats_save_us) {
    d->next_stats_save_us = now + 60000000u;
    stats_save(d);
  }
  if (now >= d->next_config_us) {
    int64_t m = vt_file_mtime(d->config_path);
    d->next_config_us = now + HOUSEKEEP_CONFIG_US;
    if (m != d->config_mtime && m >= 0) {
      char msg[600];
      reload(d, msg, sizeof(msg));
    }
    update_layout(d, 0);
  }
}

static void cb_timer(void *ud, uint64_t now) {
  svc *d = (svc *)ud;
  uint64_t dl = vt_engine_deadline(d->eng);
  if (dl && now >= dl) vt_engine_tick(d->eng, now, on_output, d);
  housekeeping(d, now);
  tray_refresh(d);
}

static uint64_t cb_deadline(void *ud) {
  svc *d = (svc *)ud;
  uint64_t dl = vt_engine_deadline(d->eng);
  uint64_t hk = d->next_focus_us < d->next_config_us ? d->next_focus_us : d->next_config_us;
  if (d->lease_until_us && d->lease_until_us < hk) hk = d->lease_until_us;
  return (dl && dl < hk) ? dl : hk;
}

static void cb_wake(void *ud) { process_pending((svc *)ud); }

/* ---- main loop ------------------------------------------------------- */

int vt_daemon_run(const vt_daemon_opts *opts) {
  svc *d = (svc *)calloc(1, sizeof(*d));
  vt_ipc_server *srv = NULL;
  char err[600];
  int rc = 0;

  if (!d) return 1;
#if defined(SIGPIPE)
  (void)signal(SIGPIPE, SIG_IGN);
#endif
  d->no_input = opts->no_input;
  d->no_restart = opts->no_restart;
  vt_dict_init(&d->dict);
  if (opts->config_path) (void)snprintf(d->config_path, sizeof(d->config_path), "%s", opts->config_path);
  else if (vt_default_config_path(d->config_path, sizeof(d->config_path))) {
    vt_log("cannot determine the configuration directory");
    free(d);
    return 1;
  }
  if (opts->socket_path) (void)snprintf(d->socket_path, sizeof(d->socket_path), "%s", opts->socket_path);
  else vt_default_socket_path(d->socket_path, sizeof(d->socket_path));

  d->mu = vt_mutex_new();
  d->resp = (char *)malloc(VT_IPC_MAX_RESPONSE);
  if (!d->mu || !d->resp) {
    rc = 1;
    goto out;
  }

  d->snd = vt_sound_create();
  if (vt_ensure_config(d->config_path) != 0)
    vt_log("cannot create %s", d->config_path);
  if (load_config(d, err, sizeof(err))) {
    /* Start anyway with an empty dictionary so the user can fix it. */
    vt_log("config error: %s", err);
    (void)snprintf(d->last_error, sizeof(d->last_error), "%.600s", err);
    if (!d->eng) d->eng = vt_engine_create(&d->dict);
    if (!d->counters) d->counters = (unsigned long *)calloc(1, sizeof(unsigned long));
    if (!d->eng || !d->counters) {
      rc = 1;
      goto out;
    }
  } else {
    vt_log("loaded %zu entries from %s", d->dict.n_entries, d->config_path);
  }

  vt_stats_init(&d->stats);
  (void)snprintf(d->stats_path, sizeof(d->stats_path), "%s", d->config_path);
  vt_path_dirname(d->stats_path);
  {
    size_t n = strlen(d->stats_path);
#if defined(_WIN32)
    snprintf(d->stats_path + n, sizeof(d->stats_path) - n, "\\stats.tsv");
#else
    (void)snprintf(d->stats_path + n, sizeof(d->stats_path) - n, "/stats.tsv");
#endif
  }
  vt_stats_load(&d->stats, d->stats_path);
  if (vt_corpus_builtin(&d->words) != 0) memset(&d->words, 0, sizeof(d->words));
  vt_wordtrack_reset(&d->wt);
  d->next_stats_save_us = now_us() + 60000000u;

  if (vt_ipc_server_start(&srv, d->socket_path, ipc_handler, d, err, sizeof(err))) {
    vt_log("%s", err);
    rc = 2;
    goto out;
  }

  vt_log("VibeType %s by " VT_VENDOR ", simd %s, control %s", vt_version_string(),
         vt_simd_name(vt_simd_active()), d->socket_path);

  if (!d->no_input && !opts->no_tray) {
    vt_tray_callbacks tc;
    tc.open_ui = tray_open_ui;
    tc.quit = tray_quit;
    tc.toggle_sound = tray_toggle_sound;
    tc.ud = d;
    d->tray = vt_tray_create(&tc) == 0;
    tray_sound_tick(d);
  }

  d->next_config_us = now_us();
  d->next_focus_us = d->no_input ? (uint64_t)-1 : now_us();
  {
    uint64_t next_try = 0;
    while (!d->quit) {
      uint64_t t = now_us();
      if (!d->no_input && !d->plat && t >= next_try) {
        vt_platform_callbacks cb;
        vt_platform_options po;
        memset(&cb, 0, sizeof(cb));
        memset(&po, 0, sizeof(po));
        cb.on_key = cb_key;
        cb.on_timer = cb_timer;
        cb.next_deadline = cb_deadline;
        cb.on_wake = cb_wake;
        cb.ud = d;
        po.device_filter = opts->device_filter;
        if (vt_platform_create(&d->plat, &cb, &po, err, sizeof(err)) == 0) {
#if defined(__APPLE__)
          /* Access was granted while we waited. This process cannot fully
           * use it (it never learns which app is in front), so start over
           * in a fresh one: nobody has to restart VibeType by hand. */
          if (d->input_error[0] && !opts->no_restart) {
            vt_log("input access granted: restarting to finish starting up");
            vt_platform_destroy(d->plat);
            d->plat = NULL;
            rc = VT_DAEMON_RESTART;
            break;
          }
#endif
          vt_log("input backend: %s", vt_platform_name());
          d->input_error[0] = '\0';
          update_layout(d, 1);
        } else {
          /* Usually a missing permission: keep answering requests and try
           * again, so granting access starts VibeType without a restart. */
          if (strcmp(d->input_error, err) != 0) vt_log("input: %s (retrying)", err);
          (void)snprintf(d->input_error, sizeof(d->input_error), "%.600s", err);
          next_try = t + 3000000u;
        }
      }
      if (d->plat) {
        if (vt_platform_run(d->plat) != 0) {
          vt_log("input loop failed; restarting it");
          vt_platform_destroy(d->plat);
          d->plat = NULL;
          next_try = now_us() + 1000000u;
        }
        continue;
      }
      /* No input capture: serve control requests and watch the config. */
      process_pending(d);
      check_lease(d, t);
      if (t >= d->next_config_us) {
        int64_t m = vt_file_mtime(d->config_path);
        char msg[600];
        d->next_config_us = t + HOUSEKEEP_CONFIG_US / 4;
        if (m != d->config_mtime && m >= 0) reload(d, msg, sizeof(msg));
      }
      tray_refresh(d);
      if (d->tray) vt_tray_pump(2);
      else vt_sleep_ms(2);
    }
  }
  if (d->restart) rc = VT_DAEMON_RESTART;
  if (d->tray) vt_tray_destroy();
  vt_osd_shutdown();
  stats_save(d);
  vt_log("stopping");

out:
  if (srv) vt_ipc_server_stop(srv);
  if (d->plat) vt_platform_destroy(d->plat);
  vt_sound_destroy(d->snd);
  if (d->eng) vt_engine_destroy(d->eng);
  vt_dict_free(&d->dict);
  vt_stats_free(&d->stats);
  vt_corpus_free(&d->words);
  free(d->counters);
  free(d->resp);
  vt_mutex_free(d->mu);
  free(d);
  return rc;
}
