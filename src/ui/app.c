#include "app.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cli.h"
#include "config_edit.h"
#include "daemon.h"
#include "ipc.h"
#include "sys.h"
#include "vibetype/expand.h"
#include "vibetype/fingers.h"
#include "vibetype/keys.h"
#include "vibetype/keysound.h"
#include "vibetype/packs.h"
#include "vibetype/platform.h"
#include "vibetype/version.h"

#if defined(_WIN32)
#define VT_PROGRESS_FILE "\\practice.tsv"
#define VT_STATS_FILE "\\stats.tsv"
#define VT_SPEED_FILE "\\speed.tsv"
#else
#define VT_PROGRESS_FILE "/practice.tsv"
#define VT_STATS_FILE "/stats.tsv"
#define VT_SPEED_FILE "/speed.tsv"
#endif

static const char *const k_screen_names[VT_SCREEN_COUNT] = {"Chords", "Practice",
                                                            "Speed test", "Stats", "Settings"};
static const vt_action_kind k_actions[] = {VT_ACTION_TEXT, VT_ACTION_LAUNCH, VT_ACTION_OPEN,
                                           VT_ACTION_SHELL, VT_ACTION_MEDIA, VT_ACTION_KEYS};
#define N_ACTIONS ((int)(sizeof(k_actions) / sizeof(k_actions[0])))

static const char *const k_words[] = {
    "the", "be", "to", "of", "and", "a", "in", "that", "have", "it", "for", "not", "on",
    "with", "he", "as", "you", "do", "at", "this", "but", "his", "by", "from", "they", "we",
    "say", "her", "she", "or", "an", "will", "my", "one", "all", "would", "there", "their",
    "what", "so", "up", "out", "if", "about", "who", "get", "which", "go", "me", "when",
    "make", "can", "like", "time", "no", "just", "him", "know", "take", "people", "into",
    "year", "your", "good", "some", "could", "them", "see", "other", "than", "then", "now",
    "look", "only", "come", "its", "over", "think", "also", "back", "after", "use", "two",
    "how", "our", "work", "first", "well", "way", "even", "new", "want", "because", "any",
    "these", "give", "day", "most", "us", "is", "are", "was", "code", "type", "fast"};
#define N_WORDS ((int)(sizeof(k_words) / sizeof(k_words[0])))

static unsigned rnd(vt_app *a, unsigned n) {
  a->rng = a->rng * 1103515245u + 12345u;
  return n ? (a->rng >> 8) % n : 0;
}

static void flash(vt_app *a, int ok, const char *msg) {
  snprintf(a->flash, sizeof(a->flash), "%.500s", msg);
  a->flash_ok = ok;
  a->flash_until = a->now + 4.0;
}

/* ---- service --------------------------------------------------------- */

static void parse_status(vt_app *a, const char *r) {
  const char *p = r;
  a->input_error[0] = '\0';
  a->sound_error[0] = '\0';
  while (p && *p) {
    const char *nl = strchr(p, '\n');
    size_t n = nl ? (size_t)(nl - p) : strlen(p);
    char line[512];
    if (n >= sizeof(line)) n = sizeof(line) - 1;
    memcpy(line, p, n);
    line[n] = '\0';
    if (!strncmp(line, "state ", 6)) snprintf(a->state, sizeof(a->state), "%.31s", line + 6);
    else if (!strncmp(line, "backend ", 8)) snprintf(a->backend, sizeof(a->backend), "%.63s", line + 8);
    else if (!strncmp(line, "simd ", 5)) snprintf(a->simd, sizeof(a->simd), "%.15s", line + 5);
    else if (!strncmp(line, "fired ", 6)) a->fired = strtoul(line + 6, NULL, 10);
    else if (!strncmp(line, "layout ", 7))
      snprintf(a->layout, sizeof(a->layout), "%.159s", line + 7);
    else if (!strncmp(line, "input ", 6))
      snprintf(a->input_error, sizeof(a->input_error), "%.255s", line + 6);
    else if (!strncmp(line, "sound error ", 12))
      snprintf(a->sound_error, sizeof(a->sound_error), "%.199s", line + 12);
    p = nl ? nl + 1 : NULL;
  }
}

static void poll_status(vt_app *a) {
  char *r;
  if (a->we_paused) { /* renew the practice pause */
    r = vt_ipc_request(a->socket_path, "pause-for 5", 300);
    free(r);
  }
  r = vt_ipc_request(a->socket_path, "status", 300);
  a->service_up = r != NULL;
  if (r) parse_status(a, r);
  else snprintf(a->state, sizeof(a->state), "offline");
  free(r);
  a->next_poll = a->now + 1.0;
}

static void service_cmd(vt_app *a, const char *cmd) {
  char *r = vt_ipc_request(a->socket_path, cmd, 1000);
  free(r);
  poll_status(a);
}

/* While you practise, the service holds chords off for a few seconds at a
 * time and the window keeps renewing that; if the window disappears, chords
 * come back on by themselves. */
static void want_pause(vt_app *a, int pause) {
  if (pause && !a->we_paused && a->service_up && !strcmp(a->state, "running")) {
    service_cmd(a, "pause-for 5");
    a->we_paused = 1;
  } else if (!pause && a->we_paused) {
    service_cmd(a, "resume-lease");
    a->we_paused = 0;
  }
}

/* The sidebar's fix button: start the service, or show how to give it
 * keyboard access. */
static void fix_service(vt_app *a, int waiting) {
  char exe[1024], line[1200];
  if (waiting) {
#if defined(__APPLE__)
    vt_platform_open("x-apple.systempreferences:com.apple.preference.security?Privacy_Accessibility");
#endif
    a->screen = VT_SCREEN_SETTINGS; /* the Service card says what is missing */
    return;
  }
  if (vt_self_exe(exe, sizeof(exe)) != 0) return;
  vt_path_dirname(exe);
#if defined(_WIN32)
  snprintf(line, sizeof(line), "\"%s\\vibetype.exe\" start", exe);
#else
  snprintf(line, sizeof(line), "'%s/vibetype' start", exe);
#endif
  vt_platform_shell(line);
  a->next_poll = a->now + 1.5;
}

/* ---- dictionary and practice items ----------------------------------- */

static void save_progress(vt_app *a) {
  char buf[65536];
  size_t n = 0;
  int i;
  n += (size_t)snprintf(buf, sizeof(buf), "#unlocked\t%d\n", a->unlocked);
  for (i = 0; i < a->n_items && n + 300 < sizeof(buf); i++) {
    const vt_entry *e = &a->dict.entries[a->items[i].entry];
    int w = snprintf(buf + n, sizeof(buf) - n, "%d\t%d\t%d\t%.200s\n", a->items[i].box,
                     a->items[i].attempts, a->items[i].correct, e->payload);
    if (w > 0) n += (size_t)w;
  }
  vt_write_file(a->progress_path, buf, n);
}

static void load_progress(vt_app *a) {
  char *text = vt_read_file(a->progress_path, NULL), *p;
  if (!text) return;
  for (p = text; p && *p;) {
    char *nl = strchr(p, '\n');
    int box = 0, att = 0, cor = 0, consumed = 0, i;
    if (nl) *nl = '\0';
    if (!strncmp(p, "#unlocked\t", 10)) {
      a->unlocked = atoi(p + 10);
    } else if (sscanf(p, "%d\t%d\t%d\t%n", &box, &att, &cor, &consumed) == 3) {
      const char *payload = p + consumed;
      for (i = 0; i < a->n_items; i++) {
        const vt_entry *e = &a->dict.entries[a->items[i].entry];
        if (!strncmp(e->payload, payload, 200)) {
          a->items[i].box = box < 0 ? 0 : (box > 4 ? 4 : box);
          a->items[i].attempts = att;
          a->items[i].correct = cor;
        }
      }
    }
    p = nl ? nl + 1 : NULL;
  }
  free(text);
}

static void on_engine_output(void *ud, const vt_output *o);

static void compute_conflicts(vt_app *a) {
  uint64_t *masks;
  size_t i, n = a->dict.n_entries;
  free(a->conflicts);
  a->conflicts = NULL;
  if (n == 0 || a->corpus.n == 0) return;
  masks = (uint64_t *)calloc(n, sizeof(uint64_t));
  a->conflicts = (vt_conflict *)calloc(n, sizeof(vt_conflict));
  if (!masks || !a->conflicts) {
    free(masks);
    return;
  }
  for (i = 0; i < n; i++) {
    const vt_entry *e = &a->dict.entries[i];
    masks[i] = e->kind == VT_ENTRY_CHORD ? vt_chord_mask64(&e->keys) : 0;
  }
  if (!a->conflict_fn ||
      a->conflict_fn(a->conflict_ctx, &a->corpus, masks, (uint32_t)n, a->conflicts) != 0) {
    vt_conflict_cpu(&a->corpus, masks, (uint32_t)n, a->conflicts);
    if (a->conflict_fn) snprintf(a->conflict_engine, sizeof(a->conflict_engine), "CPU (GPU failed)");
  }
  free(masks);
}

void vt_app_set_conflict_engine(vt_app *a,
                                int (*fn)(void *ctx, const vt_corpus *c, const uint64_t *masks,
                                          uint32_t n, vt_conflict *out),
                                void *ctx, const char *name) {
  a->conflict_fn = fn;
  a->conflict_ctx = ctx;
  snprintf(a->conflict_engine, sizeof(a->conflict_engine), "%s", name ? name : "CPU");
  compute_conflicts(a);
}

static void clamp_unlocked(vt_app *a) {
  if (a->unlocked < VT_LESSON_SIZE) a->unlocked = VT_LESSON_SIZE;
  if (a->unlocked > a->n_items) a->unlocked = a->n_items;
}

int vt_app_lesson_unlocked(const vt_app *a) { return a->unlocked; }

/* When every chord in play is familiar (box >= 2), bring in the next few. */
static void maybe_unlock(vt_app *a) {
  int i, first = a->unlocked;
  size_t n = 0;
  if (a->unlocked >= a->n_items) return;
  for (i = 0; i < a->unlocked; i++)
    if (a->items[i].box < 2) return;
  a->unlocked += VT_LESSON_SIZE;
  clamp_unlocked(a);
  n = (size_t)snprintf(a->unlocked_msg, sizeof(a->unlocked_msg), "New chords:");
  for (i = first; i < a->unlocked && n + 24 < sizeof(a->unlocked_msg); i++) {
    char w[64];
    snprintf(w, sizeof(w), " %.18s", a->dict.entries[a->items[i].entry].payload);
    n += (size_t)snprintf(a->unlocked_msg + n, sizeof(a->unlocked_msg) - n, "%s%s",
                          i > first ? "," : "", w);
  }
}

static void pick_target(vt_app *a) {
  int i, best = -1, ties = 0;
  clamp_unlocked(a);
  /* A chord never tried yet comes first, so new ones are introduced. */
  for (i = 0; best < 0 && i < a->unlocked; i++) {
    if (a->items[i].attempts == 0 && i != a->target) best = i;
  }
  for (i = 0; i < a->unlocked && (best < 0 || a->items[best].attempts > 0); i++) {
    const vt_practice_item *it = &a->items[i];
    if (i == a->target && a->unlocked > 1) continue;
    if (best < 0 || it->box < a->items[best].box ||
        (it->box == a->items[best].box && it->last_seen < a->items[best].last_seen)) {
      best = i;
      ties = 1;
    } else if (it->box == a->items[best].box && it->last_seen == a->items[best].last_seen) {
      ties++;
      if (rnd(a, (unsigned)ties) == 0) best = i;
    }
  }
  if (best < 0 && a->unlocked > 0) best = 0;
  a->target = best;
  a->target_shown = a->now;
  a->miss_reported = 0;
  if (best >= 0) a->items[best].last_seen = a->now;
}

static void load_dict(vt_app *a) {
  vt_dict nd;
  size_t i;
  vt_dict_init(&nd);
  a->dict_mtime = vt_file_mtime(a->config_path);
  if (vt_dict_load_file(&nd, a->config_path, a->dict_error, sizeof(a->dict_error)) != 0 ||
      vt_dict_apply_packs(&nd, a->dict_error, sizeof(a->dict_error)) != 0) {
    vt_dict_free(&nd);
    return;
  }
  a->dict_error[0] = '\0';
  if (a->eng) vt_engine_destroy(a->eng);
  a->eng = NULL;
  vt_dict_free(&a->dict);
  a->dict = nd;
  a->eng = vt_engine_create(&a->dict);
  a->n_items = 0;
  for (i = 0; i < a->dict.n_entries && a->n_items < VT_MAX_PRACTICE; i++) {
    const vt_entry *e = &a->dict.entries[i];
    if (e->kind != VT_ENTRY_CHORD || e->action != VT_ACTION_TEXT) continue;
    memset(&a->items[a->n_items], 0, sizeof(a->items[0]));
    a->items[a->n_items].entry = (uint32_t)i;
    a->n_items++;
  }
  a->unlocked = 0;
  load_progress(a);
  clamp_unlocked(a);
  compute_conflicts(a);
  a->target = -1;
  pick_target(a);
  a->set_window = (float)a->dict.settings.window_ms;
  a->set_overlap = (float)a->dict.settings.min_overlap_ms;
  a->set_auto_space = a->dict.settings.auto_space;
  a->set_auto_cap = a->dict.settings.auto_capitalize;
  a->set_undo = a->dict.settings.undo_enabled;
  a->set_popup = a->dict.settings.popup;
  a->finger_guide = a->dict.settings.finger_guide;
  a->transparency = a->dict.settings.see_through ? (float)a->dict.settings.transparency : 0.0f;
  a->transparency_dirty = 0;
  a->set_sound = a->dict.settings.sound;
  a->set_sound_release = a->dict.settings.sound_release;
  a->set_sound_profile = a->dict.settings.sound_profile;
  if (!a->sound_volume_dirty) a->set_sound_volume = (float)a->dict.settings.sound_volume;
  a->animate_bg = a->dict.settings.animate;
  snprintf(a->set_layout, sizeof(a->set_layout), "%s", a->dict.settings.keyboard_layout);
  memcpy(a->saved_layout, a->set_layout, sizeof(a->saved_layout));
  a->settings_dirty = 0;
  {
    int j;
    size_t n = 0;
    a->set_disabled[0] = '\0';
    for (j = 0; j < a->dict.settings.n_disabled_apps; j++)
      n += (size_t)snprintf(a->set_disabled + n, sizeof(a->set_disabled) - n, "%s%s",
                            j ? ", " : "", a->dict.settings.disabled_apps[j]);
    memcpy(a->saved_disabled, a->set_disabled, sizeof(a->saved_disabled));
  }
}

static void new_speed_test(vt_app *a) {
  size_t n = 0;
  int i;
  a->speed_target[0] = '\0';
  for (i = 0; i < 24; i++) {
    const char *w = k_words[rnd(a, (unsigned)N_WORDS)];
    size_t wl = strlen(w);
    if (n + wl + 2 >= sizeof(a->speed_target)) break;
    if (n) a->speed_target[n++] = ' ';
    memcpy(a->speed_target + n, w, wl);
    n += wl;
    a->speed_target[n] = '\0';
  }
  a->speed_typed[0] = '\0';
  a->speed_start = a->speed_end = 0.0;
  a->speed_chords = 0;
  a->n_chord_len = 0;
  a->speed_saved = 0;
  a->after_chord_space = 0;
}

void vt_app_init(vt_app *a, const char *config_path, const char *socket_path) {
  int c;
  memset(a, 0, sizeof(*a));
  ui_theme_dark(&a->ui.th);
  snprintf(a->config_path, sizeof(a->config_path), "%s", config_path);
  snprintf(a->socket_path, sizeof(a->socket_path), "%s", socket_path);
  snprintf(a->progress_path, sizeof(a->progress_path), "%s", config_path);
  vt_path_dirname(a->progress_path);
  {
    size_t n = strlen(a->progress_path);
    snprintf(a->progress_path + n, sizeof(a->progress_path) - n, "%s", VT_PROGRESS_FILE);
  }
  {
    size_t n;
    snprintf(a->stats_path, sizeof(a->stats_path), "%s", a->progress_path);
    vt_path_dirname(a->stats_path);
    snprintf(a->speed_path, sizeof(a->speed_path), "%s", a->stats_path);
    n = strlen(a->stats_path);
    snprintf(a->stats_path + n, sizeof(a->stats_path) - n, "%s", VT_STATS_FILE);
    n = strlen(a->speed_path);
    snprintf(a->speed_path + n, sizeof(a->speed_path) - n, "%s", VT_SPEED_FILE);
  }
  vt_stats_init(&a->stats);
  a->rng = 0x9E3779B9u;
  for (c = 32; c < 127; c++) {
    uint8_t key;
    int shift;
    if (vt_ascii_to_key((char)c, &key, &shift) == 0) a->char_of[key][shift] = (uint8_t)c;
  }
  vt_dict_init(&a->dict);
  vt_corpus_builtin(&a->corpus);
  snprintf(a->conflict_engine, sizeof(a->conflict_engine), "CPU");
  vt_ensure_config(a->config_path);
  load_dict(a);
  new_speed_test(a);
  a->focused = 1;
  a->last_frame_screen = -1;
  snprintf(a->state, sizeof(a->state), "offline");
}

void vt_app_shutdown(vt_app *a) {
  want_pause(a, 0);
  if (a->n_items) save_progress(a);
  if (a->eng) vt_engine_destroy(a->eng);
  vt_dict_free(&a->dict);
  vt_corpus_free(&a->corpus);
  vt_stats_free(&a->stats);
  free(a->conflicts);
}

int vt_app_captures_keys(const vt_app *a) {
  return a->screen == VT_SCREEN_PRACTICE || a->screen == VT_SCREEN_SPEED;
}

void vt_app_focus(vt_app *a, int focused) {
  if (focused && !a->focused) a->target_shown = a->now; /* back from elsewhere */
  a->focused = focused;
  want_pause(a, focused && vt_app_captures_keys(a));
}

/* ---- practice / speed engine output --------------------------------- */

static void speed_append(vt_app *a, const char *s) {
  size_t n = strlen(a->speed_typed), m = strlen(s);
  if (a->speed_end > 0.0) return;
  if (a->speed_start == 0.0) a->speed_start = a->now;
  if (n + m + 1 > sizeof(a->speed_typed)) m = sizeof(a->speed_typed) - n - 1;
  memcpy(a->speed_typed + n, s, m);
  a->speed_typed[n + m] = '\0';
  if (strlen(a->speed_typed) >= strlen(a->speed_target)) a->speed_end = a->now;
  if (a->speed_end > 0.0 && !a->speed_saved && a->dict.settings.stats_enabled) {
    size_t i, tl = strlen(a->speed_target), yl = strlen(a->speed_typed), ok = 0;
    double secs = a->speed_end - a->speed_start;
    vt_speed_result r;
    for (i = 0; i < tl && i < yl; i++)
      if (a->speed_typed[i] == a->speed_target[i]) ok++;
    r.when = time(NULL);
    r.wpm = secs > 0.0 ? ((double)ok / 5.0) / (secs / 60.0) : 0.0;
    r.accuracy = yl ? 100.0 * (double)ok / (double)(yl < tl ? yl : tl) : 0.0;
    r.chords = a->speed_chords;
    vt_speed_append(a->speed_path, &r);
    a->speed_saved = 1;
  }
}

static void speed_erase(vt_app *a, size_t bytes) {
  size_t n = strlen(a->speed_typed);
  if (a->speed_end > 0.0) return;
  if (bytes > n) bytes = n;
  a->speed_typed[n - bytes] = '\0';
}

static void practice_result(vt_app *a, uint32_t entry) {
  vt_practice_item *t;
  if (a->target < 0) return;
  t = &a->items[a->target];
  t->attempts++;
  a->total_attempts++;
  if (entry == t->entry) {
    /* From the word appearing to the chord's last key going down: holding
     * and releasing the keys does not count. */
    double ms = (a->last_down - a->target_shown) * 1000.0;
    if (ms < 0.0) ms = 0.0;
    t->correct++;
    if (t->box < 4) t->box++;
    a->streak++;
    if (a->streak > a->best_streak) a->best_streak = a->streak;
    a->total_correct++;
    a->total_ms += ms;
    snprintf(a->result, sizeof(a->result), "Correct  %.0f ms", ms);
    a->result_ok = 1;
    a->next_target_at = a->now + 0.45;
    maybe_unlock(a);
  } else {
    t->box = 0;
    a->streak = 0;
    snprintf(a->result, sizeof(a->result), "That chord types \"%.60s\"",
             a->dict.entries[entry].payload);
    a->result_ok = 0;
  }
  a->result_time = a->now;
  save_progress(a);
}

static void on_engine_output(void *ud, const vt_output *o) {
  vt_app *a = (vt_app *)ud;
  if (o->kind == VT_OUT_REPLAY) {
    if (o->ev.dir != VT_DOWN) return;
    if (a->screen == VT_SCREEN_SPEED) {
      if (o->ev.key == VT_KEY_BACKSPACE) {
        size_t n = strlen(a->speed_typed), cut = 1;
        while (n > cut && ((unsigned char)a->speed_typed[n - cut] & 0xC0) == 0x80) cut++;
        speed_erase(a, cut);
        a->n_chord_len = 0;
        a->after_chord_space = 0;
      } else {
        uint8_t ch = a->char_of[o->ev.key][a->shift ? 1 : 0];
        if (ch == ' ' && a->after_chord_space) {
          /* The chord already typed its space; pressing space after it out
           * of habit should not count as an extra character. */
          a->after_chord_space = 0;
        } else if (ch) {
          char s[2];
          s[0] = (char)ch;
          s[1] = '\0';
          speed_append(a, s);
          a->after_chord_space = 0;
        }
      }
    } else if (a->screen == VT_SCREEN_PRACTICE && a->target >= 0 && !a->miss_reported) {
      const vt_entry *t = &a->dict.entries[a->items[a->target].entry];
      if (vt_keyset_has(&t->keys, o->ev.key)) {
        snprintf(a->result, sizeof(a->result), "Not a chord: press the keys together");
        a->result_ok = 0;
        a->result_time = a->now;
        a->miss_reported = 1;
      }
    }
  } else if (o->kind == VT_OUT_FIRE) {
    const vt_entry *e = &a->dict.entries[o->entry];
    if (a->screen == VT_SCREEN_PRACTICE) {
      practice_result(a, o->entry);
    } else if (a->screen == VT_SCREEN_SPEED && e->action == VT_ACTION_TEXT) {
      vt_expand_ctx ctx;
      vt_expansion ex;
      memset(&ctx, 0, sizeof(ctx));
      ctx.capitalize = a->dict.settings.auto_capitalize && (o->flags & VT_FIRE_SHIFT);
      ctx.auto_space = 1;
      if (vt_expand(e->payload, &ctx, &ex) == 0) {
        size_t before = strlen(a->speed_typed);
        speed_append(a, ex.text);
        if (a->n_chord_len < 64) a->chord_len[a->n_chord_len++] = strlen(a->speed_typed) - before;
        a->speed_chords++;
        a->after_chord_space = ex.len > 0 && ex.text[ex.len - 1] == ' ';
        vt_expansion_free(&ex);
      }
    }
  } else if (o->kind == VT_OUT_UNDO && a->screen == VT_SCREEN_SPEED) {
    if (a->n_chord_len > 0) speed_erase(a, a->chord_len[--a->n_chord_len]);
  }
}

void vt_app_key(vt_app *a, uint8_t hid, int down, double t) {
  vt_key_event ev;
  if (!vt_app_captures_keys(a) || !a->eng || hid == 0) return;
  a->now = t;
  if (down) a->last_down = t;
  if (down) vt_keyset_add((vt_keyset *)(void *)a->held, hid);
  else vt_keyset_remove((vt_keyset *)(void *)a->held, hid);
  if (vt_key_is_shift(hid)) {
    a->shift = vt_keyset_has((vt_keyset *)(void *)a->held, VT_KEY_LSHIFT) ||
               vt_keyset_has((vt_keyset *)(void *)a->held, VT_KEY_RSHIFT);
  }
  ev.t_us = (uint64_t)(t * 1e6);
  ev.key = hid;
  ev.dir = (uint8_t)(down ? VT_DOWN : VT_UP);
  if (vt_engine_feed(a->eng, &ev, on_engine_output, a) == VT_PASS) {
    /* Keys that are not part of any chord (space, for one) pass straight
     * through without an output event; they are typed all the same. */
    vt_output o;
    memset(&o, 0, sizeof(o));
    o.kind = VT_OUT_REPLAY;
    o.ev = ev;
    on_engine_output(a, &o);
  }
}

void vt_app_settle(vt_app *a) {
  a->tab_y = 88.0f + (float)a->screen * 46.0f;
  a->tab_v = 0.0f;
  a->animating = 0;
  a->last_screen = a->screen;
  a->page_since = -1e9;
  a->ui.snap = 1;
}

float vt_app_transparency(const vt_app *a) {
  return a->see_through ? a->transparency / 100.0f : 0.0f;
}

float vt_app_glass_floor(const vt_app *a) {
  /* Glass on a solid window covers everything; the more transparent the
   * window, the more light from behind comes through the glass too. */
  return 0.55f - 0.45f * vt_app_transparency(a);
}

double vt_app_next_wakeup(const vt_app *a) {
  double w = a->next_poll;
  if (a->eng && vt_app_captures_keys(a)) {
    uint64_t dl = vt_engine_deadline(a->eng);
    if (dl) {
      double s = (double)dl / 1e6;
      if (s < w) w = s;
    }
  }
  if (a->next_target_at > 0.0 && a->next_target_at < w) w = a->next_target_at;
  if (a->flash_until > a->now && a->flash_until < w) w = a->flash_until;
  if (a->ui.focus && a->now + 0.5 < w) w = a->now + 0.5; /* caret blink */
  if (a->animating) w = a->now + 1.0 / 120.0;
  if (a->animate_bg && a->focused && a->now + 1.0 / 30.0 < w) w = a->now + 1.0 / 30.0;
  if (a->screen == VT_SCREEN_SPEED && a->speed_start > 0.0 && a->speed_end == 0.0 &&
      a->now + 0.25 < w)
    w = a->now + 0.25; /* live WPM */
  return w;
}

/* ---- drawing helpers -------------------------------------------------- */

static void card(vt_app *a, float x, float y, float w, float h) {
  /* glass panels sit a little above the backdrop */
  cv_shadow(a->ui.cv, x, y + 4.0f, w, h, VT_R, 12.0f, VT_RGBA(0, 0, 0, 80));
  cv_glass(a->ui.cv, x, y, w, h, VT_R, a->ui.th.glass);
}

static void label(vt_app *a, int font, float x, float y, const char *s, uint32_t c) {
  cv_text(a->ui.cv, font, x, y, s, c);
}

static void keys_text(const vt_entry *e, char *out, size_t cap) {
  int k, first = 1;
  size_t n = 0;
  out[0] = '\0';
  if (e->keys_spec) { /* as the user wrote it */
    snprintf(out, cap, "%s", e->keys_spec);
    return;
  }
  if (e->kind == VT_ENTRY_SEQUENCE) {
    for (k = 0; k < e->seq_len; k++) {
      const char *nm = vt_key_name(e->seq[k]);
      n += (size_t)snprintf(out + n, cap > n ? cap - n : 0, "%s%s", k ? " " : "", nm ? nm : "?");
      if (n >= cap) return;
    }
    return;
  }
  for (k = 0; k < 256; k++) {
    if (vt_keyset_has(&e->keys, (uint8_t)k)) {
      const char *nm = vt_key_name((uint8_t)k);
      n += (size_t)snprintf(out + n, cap > n ? cap - n : 0, "%s%s", first ? "" : " + ",
                            nm ? nm : "?");
      first = 0;
      if (n >= cap) return;
    }
  }
}

static void one_line(const char *s, char *out, size_t cap) {
  size_t k = 0;
  for (; *s && k + 4 < cap; s++) {
    if (*s == '\n') {
      out[k++] = ' ';
      out[k++] = '/';
      out[k++] = ' ';
    } else if (*s != '\r') {
      out[k++] = *s == '\t' ? ' ' : *s;
    }
  }
  out[k] = '\0';
}

/* Title of a scrolling page: a floating glass bar that stays at the top
 * while the page scrolls up under it. */
static void page_header(vt_app *a, float x, float w, const char *title, const char *sub) {
  vt_ui *u = &a->ui;
  float top = a->page_top;
  cv_layer(u->cv, 1);
  cv_shadow(u->cv, x - 16.0f, top - 8.0f, w + 32.0f, 84.0f, VT_R, 16.0f, VT_RGBA(0, 0, 0, 120));
  cv_glass(u->cv, x - 16.0f, top - 14.0f, w + 32.0f, 84.0f, VT_R, u->th.glass);
  label(a, VT_FONT_TITLE, x, top - 2.0f, title, u->th.text);
  cv_clip_push(u->cv, x, top, w, 70.0f);
  label(a, VT_FONT_SMALL, x, top + 38.0f, sub, u->th.text_dim);
  cv_clip_pop(u->cv);
  cv_layer(u->cv, 0);
}

/* ---- screens ------------------------------------------------------------ */

static void screen_chords(vt_app *a, float x, float y, float w, float h) {
  vt_ui *u = &a->ui;
  char sub[1200], tmp[256];
  float fy, ly, row = 40.0f, list_h, content_h;
  size_t i;
  int clicked_add;

  label(a, VT_FONT_TITLE, x, y, "Chords", u->th.text);
  snprintf(sub, sizeof(sub), "%zu entries  \xc2\xb7  typing risk checked on %s  \xc2\xb7  %s",
           a->dict.n_entries, a->conflict_engine, a->config_path);
  cv_clip_push(u->cv, x, y + 38.0f, w, 24.0f);
  label(a, VT_FONT_SMALL, x, y + 40.0f, sub, u->th.text_dim);
  cv_clip_pop(u->cv);
  if (a->dict_error[0]) {
    snprintf(sub, sizeof(sub), "Chord file error: %s", a->dict_error);
    label(a, VT_FONT_SMALL, x, y + 58.0f, sub, u->th.bad);
  }

  /* add form */
  fy = y + 84.0f;
  card(a, x, fy, w, 124.0f);
  label(a, VT_FONT_HEAD, x + 18.0f, fy + 14.0f, "Add a chord", u->th.text);
  {
    float fx = x + 18.0f, fw = w - 36.0f, kw = 170.0f, aw = 110.0f, appw = 120.0f;
    float ow = fw - kw - aw - appw - 110.0f - 40.0f;
    float row_y = fy + 54.0f;
    ui_text_field(u, ui_id("f_keys", 0), fx, row_y, kw, 38.0f, a->f_keys, sizeof(a->f_keys),
                  a->f_sequence ? "space j k" : "t+h+e", 1);
    ui_text_field(u, ui_id("f_out", 0), fx + kw + 10.0f, row_y, ow, 38.0f, a->f_output,
                  sizeof(a->f_output), "output text, app, URL or command", 0);
    if (ui_button(u, ui_id("f_action", 0), fx + kw + ow + 20.0f, row_y, aw, 38.0f,
                  vt_action_name(k_actions[a->f_action]), 0))
      a->f_action = (a->f_action + 1) % N_ACTIONS;
    ui_text_field(u, ui_id("f_app", 0), fx + kw + ow + aw + 30.0f, row_y, appw, 38.0f, a->f_app,
                  sizeof(a->f_app), "any app", 0);
    clicked_add = ui_button(u, ui_id("f_add", 0), fx + fw - 100.0f, row_y, 100.0f, 38.0f,
                            "Add", 1);
    ui_toggle(u, ui_id("f_seq", 0), fx, row_y + 46.0f - 4.0f + 0.0f, &a->f_sequence,
              "sequence (keys one after another)");
    if (clicked_add || (u->focus && (u->in.keys & UI_KEY_ENTER))) {
      char err[512];
      if (!a->f_keys[0] || !a->f_output[0]) {
        flash(a, 0, "Enter the keys and what the chord should do.");
      } else if (vt_cli_add_entry(a->config_path, a->f_sequence ? "sequence" : "chord",
                                  a->f_keys, k_actions[a->f_action] == VT_ACTION_TEXT
                                                 ? NULL
                                                 : vt_action_name(k_actions[a->f_action]),
                                  a->f_output, a->f_app, err, sizeof(err)) == 0) {
        snprintf(tmp, sizeof(tmp), "Added %.60s", a->f_keys);
        flash(a, 1, tmp);
        a->f_keys[0] = a->f_output[0] = a->f_app[0] = '\0';
        service_cmd(a, "reload");
        load_dict(a);
      } else {
        snprintf(tmp, sizeof(tmp), "Not added: %.200s", err);
        flash(a, 0, tmp);
      }
    }
  }
  if (a->flash[0] && a->now < a->flash_until)
    label(a, VT_FONT_SMALL, x + w - 18.0f - vt_text_width(u->cv->fonts, VT_FONT_SMALL, a->flash),
          fy + 20.0f, a->flash, a->flash_ok ? u->th.good : u->th.bad);

  /* list */
  ly = fy + 140.0f;
  list_h = h - (ly - y);
  card(a, x, ly, w, list_h);
  /* Text-heavy: a little darker the more the window shows through. */
  if (vt_app_transparency(a) > 0.0f)
    cv_rect(u->cv, x, ly, w, list_h, VT_R, ui_fade(VT_RGBA(0, 0, 0, 255), 0.08f * vt_app_transparency(a)));
  content_h = (float)a->dict.n_entries * row;
  if (ui_hover(u, x, ly, w, list_h)) a->scroll -= u->in.wheel * 40.0f;
  if (a->scroll > content_h - (list_h - 56.0f)) a->scroll = content_h - (list_h - 56.0f);
  if (a->scroll < 0.0f) a->scroll = 0.0f;
  /* Rows scroll up under the floating column header. */
  cv_clip_push(u->cv, x, ly + 6.0f, w, list_h - 12.0f);
  for (i = 0; i < a->dict.n_entries; i++) {
    const vt_entry *e = &a->dict.entries[i];
    float ry = ly + 50.0f + (float)i * row - a->scroll;
    char keys[160], out[300];
    float rh;
    if (ry + row < ly || ry > ly + list_h) continue;
    /* The row under the pointer lights up; its controls come forward. */
    rh = ui_hover_anim(u, ui_id("row", (int)i), ui_hover(u, x, ry, w, row) &&
                                                   ui_hover(u, x, ly + 46.0f, w, list_h - 52.0f));
    if (rh > 0.0f)
      cv_rect(u->cv, x + 6.0f, ry, w - 12.0f, row, VT_R_SM, ui_fade(u->th.panel2, rh));
    keys_text(e, keys, sizeof(keys));
    cv_clip_push(u->cv, x + 18.0f, ry, 225.0f, row);
    label(a, VT_FONT_BODY, x + 18.0f, ry + 10.0f, keys, u->th.text);
    cv_clip_pop(u->cv);
    ui_badge(u, x + 250.0f, ry + 9.0f, vt_action_name(e->action),
             e->action == VT_ACTION_TEXT ? u->th.border : VT_RGBA(82, 82, 91, 255) /* zinc-600 */, u->th.text);
    one_line(e->payload, out, sizeof(out));
    cv_clip_push(u->cv, x + 340.0f, ry, w - 340.0f - 340.0f, row);
    label(a, VT_FONT_BODY, x + 340.0f, ry + 10.0f, out, u->th.text);
    cv_clip_pop(u->cv);
    if (a->conflicts && e->kind == VT_ENTRY_CHORD) {
      const vt_conflict *cf = &a->conflicts[i];
      int lvl = vt_conflict_level(cf->score);
      uint32_t bg = lvl == 3 ? u->th.bad : lvl == 2 ? u->th.warn : lvl == 1 ? u->th.border
                                                                            : u->th.panel2;
      char risk[96];
      if (cf->example >= 0)
        snprintf(risk, sizeof(risk), "%s \xc2\xb7 \"%.20s\"", vt_conflict_level_name(lvl),
                 a->corpus.words[cf->example]);
      else
        snprintf(risk, sizeof(risk), "none");
      ui_badge(u, x + w - 330.0f, ry + 9.0f, risk, bg,
               lvl >= 2 ? VT_RGBA(20, 20, 20, 255) : u->th.text);
    }
    label(a, VT_FONT_BODY, x + w - 170.0f, ry + 10.0f, e->app ? e->app : "any", u->th.text_dim);
    if (e->pack) {
      ui_badge(u, x + w - 62.0f, ry + 9.0f, "pack", ui_fade(u->th.border, 0.4f + 0.6f * rh),
               ui_fade(u->th.text_dim, 0.4f + 0.6f * rh));
    } else if (ui_icon_button(u, ui_id("del", (int)i), x + w - 52.0f, ry + 6.0f, 30.0f, 28.0f,
                              "\xc3\x97", rh, 1)) {
      char err[512];
      if (vt_cfg_remove_entry(a->config_path, e->line, err, sizeof(err)) == 0) {
        flash(a, 1, "Removed");
        service_cmd(a, "reload");
        load_dict(a);
        break;
      }
      snprintf(tmp, sizeof(tmp), "Not removed: %.200s", err);
      flash(a, 0, tmp);
    }
  }
  if (a->dict.n_entries == 0)
    label(a, VT_FONT_BODY, x + 18.0f, ly + 60.0f, "No chords yet. Add your first one above.",
          u->th.text_dim);
  cv_clip_pop(u->cv);
  cv_layer(u->cv, 1);
  cv_shadow(u->cv, x + 8.0f, ly + 11.0f, w - 16.0f, 34.0f, VT_R_SM, 8.0f, VT_RGBA(0, 0, 0, 100));
  cv_glass(u->cv, x + 8.0f, ly + 8.0f, w - 16.0f, 34.0f, VT_R_SM, u->th.glass);
  label(a, VT_FONT_SMALL, x + 18.0f, ly + 17.0f, "KEYS", u->th.text_dim);
  label(a, VT_FONT_SMALL, x + 250.0f, ly + 17.0f, "ACTION", u->th.text_dim);
  label(a, VT_FONT_SMALL, x + 340.0f, ly + 17.0f, "OUTPUT", u->th.text_dim);
  label(a, VT_FONT_SMALL, x + w - 330.0f, ly + 17.0f, "TYPING RISK", u->th.text_dim);
  label(a, VT_FONT_SMALL, x + w - 170.0f, ly + 17.0f, "APP", u->th.text_dim);
  cv_layer(u->cv, 0);
}

static void screen_practice(vt_app *a, float x, float y, float w, float h) {
  vt_ui *u = &a->ui;
  char tmp[256];
  float cx = x + w * 0.5f, unit, kbw;
  int mastered = 0, i;

  label(a, VT_FONT_TITLE, x, y, "Practice", u->th.text);
  label(a, VT_FONT_SMALL, x, y + 40.0f,
        "Press the highlighted keys together. Your chords are off while you practise here.",
        u->th.text_dim);
  if (a->n_items == 0) {
    card(a, x, y + 84.0f, w, 170.0f);
    label(a, VT_FONT_HEAD, x + 24.0f, y + 110.0f, "Nothing to practice yet", u->th.text);
    label(a, VT_FONT_BODY, x + 24.0f, y + 144.0f,
          "Start with 100 common English words, introduced five at a time, or add your own "
          "chords on the Chords page.",
          u->th.text_dim);
    if (ui_button(u, ui_id("start_en", 0), x + 24.0f, y + 186.0f, 240.0f, 40.0f,
                  "Start with English basics", 1)) {
      char err[512], value[400];
      size_t len;
      int j;
      snprintf(value, sizeof(value), "[\"english-core\"");
      for (j = 0; j < a->dict.settings.n_packs; j++) {
        if (!strcmp(a->dict.settings.packs[j], "english-core")) continue;
        len = strlen(value);
        snprintf(value + len, sizeof(value) - len, ", \"%s\"", a->dict.settings.packs[j]);
      }
      strcat(value, "]");
      if (vt_cfg_set_setting(a->config_path, "packs", value, err, sizeof(err)) == 0) {
        service_cmd(a, "reload");
        load_dict(a);
      } else {
        snprintf(tmp, sizeof(tmp), "Could not enable the pack: %.200s", err);
        flash(a, 0, tmp);
      }
    }
    if (a->flash[0] && a->now < a->flash_until)
      label(a, VT_FONT_SMALL, x + 24.0f, y + 236.0f, a->flash, u->th.bad);
    return;
  }
  if (a->next_target_at > 0.0 && a->now >= a->next_target_at) {
    a->next_target_at = 0.0;
    pick_target(a);
  }
  card(a, x, y + 84.0f, w, h - 84.0f);
  if (a->target >= 0) {
    const vt_entry *e = &a->dict.entries[a->items[a->target].entry];
    char word[200], keys[160];
    float tw, py;
    /* The keyboard grows with the window: as wide as the card allows and
     * as tall as leaves room for the result, legend and progress below. */
    unit = (w - 80.0f) / 15.0f;
    if (unit > (h - 236.0f - 190.0f) / 5.0f) unit = (h - 236.0f - 190.0f) / 5.0f;
    if (unit > 66.0f) unit = 66.0f;
    if (unit < 28.0f) unit = 28.0f;
    kbw = ui_keyboard_width(unit);
    /* On tall windows the word and keyboard sit in the middle of the
     * room above the progress bar rather than at the top. */
    py = (h - 236.0f - unit * 5.0f - 190.0f) * 0.4f;
    if (py < 0.0f) py = 0.0f;
    py += y;
    one_line(e->payload, word, sizeof(word));
    keys_text(e, keys, sizeof(keys));
    tw = vt_text_width(u->cv->fonts, VT_FONT_HUGE, word);
    if (tw > w - 40.0f) tw = w - 40.0f;
    cv_clip_push(u->cv, x + 20.0f, py + 100.0f, w - 40.0f, 90.0f);
    label(a, VT_FONT_HUGE, cx - tw * 0.5f, py + 112.0f, word, u->th.text);
    cv_clip_pop(u->cv);
    cv_text_center(u->cv, VT_FONT_HEAD, x, py + 186.0f, w, 28.0f, keys, u->th.accent);
    if (a->items[a->target].attempts == 0)
      ui_badge(u, x + 20.0f, y + 100.0f, "New chord", u->th.accent, u->th.accent_text);

    if (a->finger_guide) {
      /* Which finger presses which key. Keys that share a finger in normal
       * typing are spread over free neighbours, since a chord holds them
       * all at once. */
      int8_t fingers[256];
      if (vt_finger_plan(e->keys.w, fingers) > 0)
        cv_text_center(u->cv, VT_FONT_SMALL, x, py + 214.0f, w, 20.0f,
                       "Some keys share a finger: try a different hand position, or a "
                       "different chord.",
                       u->th.warn);
      ui_keyboard_guide(u, cx - kbw * 0.5f, py + 236.0f, unit, e->keys.w, a->held, fingers);
      {
        /* Colour legend, where the page is tall enough for it. */
        float ly = py + 236.0f + unit * 5.0f + 42.0f, lw = 0.0f, lx;
        int f;
        if (ly + 16.0f <= y + h - 130.0f) {
          for (f = VT_FINGER_L_PINKY; f <= VT_FINGER_L_THUMB; f++)
            lw += 14.0f + vt_text_width(u->cv->fonts, VT_FONT_SMALL, vt_finger_short_name(f)) +
                  22.0f;
          lx = cx - (lw - 22.0f) * 0.5f;
          for (f = VT_FINGER_L_PINKY; f <= VT_FINGER_L_THUMB; f++) {
            const char *nm = vt_finger_short_name(f);
            cv_rect(u->cv, lx, ly + 4.0f, 10.0f, 10.0f, 1.0f, ui_finger_color(f));
            cv_text(u->cv, VT_FONT_SMALL, lx + 14.0f, ly, nm, u->th.text_dim);
            lx += 14.0f + vt_text_width(u->cv->fonts, VT_FONT_SMALL, nm) + 22.0f;
          }
        }
      }
    } else {
      ui_keyboard(u, cx - kbw * 0.5f, py + 236.0f, unit, e->keys.w, a->held);
    }

    if (a->result[0] && a->now - a->result_time < 3.0)
      cv_text_center(u->cv, VT_FONT_HEAD, x, py + 246.0f + unit * 5.0f, w, 30.0f, a->result,
                     a->result_ok ? u->th.good : u->th.bad);
  }
  for (i = 0; i < a->n_items; i++)
    if (a->items[i].box >= 4) mastered++;
  {
    /* Lesson progress bar. */
    int lesson = (a->unlocked + VT_LESSON_SIZE - 1) / VT_LESSON_SIZE;
    int lessons = (a->n_items + VT_LESSON_SIZE - 1) / VT_LESSON_SIZE, fam = 0, fam_all = 0;
    float bw = w - 48.0f, by = y + h - 104.0f;
    for (i = 0; i < a->n_items; i++) {
      if (a->items[i].box < 2) continue;
      fam_all++;
      if (i < a->unlocked) fam++;
    }
    snprintf(tmp, sizeof(tmp), "Lesson %d of %d   \xc2\xb7   %d of %d chords familiar", lesson,
             lessons, fam, a->unlocked);
    label(a, VT_FONT_SMALL, x + 24.0f, by - 22.0f, tmp, u->th.text_dim);
    cv_rect(u->cv, x + 24.0f, by, bw, 6.0f, VT_R_NONE, u->th.border);
    cv_rect(u->cv, x + 24.0f, by,
            bw * (a->n_items ? (float)fam_all / (float)a->n_items : 0.0f),
            6.0f, VT_R_NONE, u->th.accent);
    if (a->unlocked_msg[0] && a->now - a->result_time < 4.0)
      cv_text_center(u->cv, VT_FONT_BODY, x, by - 52.0f, w, 24.0f, a->unlocked_msg, u->th.good);
  }
  snprintf(tmp, sizeof(tmp),
           "Accuracy %d%%   \xc2\xb7   Average %.0f ms   \xc2\xb7   Streak %d (best %d)   \xc2\xb7   "
           "Learned %d / %d",
           a->total_attempts ? a->total_correct * 100 / a->total_attempts : 0,
           a->total_correct ? a->total_ms / a->total_correct : 0.0, a->streak, a->best_streak,
           mastered, a->n_items);
  cv_text_center(u->cv, VT_FONT_BODY, x, y + h - 64.0f, w, 24.0f, tmp, u->th.text_dim);
  if (ui_button(u, ui_id("skip", 0), x + w - 120.0f, y + 100.0f, 100.0f, 34.0f, "Skip", 0))
    pick_target(a);
  if (ui_toggle(u, ui_id("finger_guide", 0), x + w - 290.0f, y + 106.0f, &a->finger_guide,
                "Fingers")) {
    char err[512];
    a->dict.settings.finger_guide = a->finger_guide;
    if (vt_cfg_set_setting(a->config_path, "finger_guide", a->finger_guide ? "true" : "false",
                           err, sizeof(err)) != 0) {
      snprintf(tmp, sizeof(tmp), "Could not save: %.200s", err);
      flash(a, 0, tmp);
    }
  }
}

static void screen_speed(vt_app *a, float x, float y, float w, float h) {
  vt_ui *u = &a->ui;
  const vt_font *mf = &u->cv->fonts->f[VT_FONT_MONO];
  float adv = vt_font_glyph(mf, 'm')->advance, line_h = mf->ascent + mf->descent + 12.0f;
  float tx = x + 28.0f, ty = y + 120.0f, maxw = w - 56.0f;
  size_t tl = strlen(a->speed_target), yl = strlen(a->speed_typed), i, correct = 0;
  int cols = (int)(maxw / adv), col = 0, line = 0;
  double elapsed;
  char tmp[256];

  label(a, VT_FONT_TITLE, x, y, "Speed test", u->th.text);
  label(a, VT_FONT_SMALL, x, y + 40.0f,
        "Type the text below. Chords count too: see how much faster chording gets you.",
        u->th.text_dim);
  card(a, x, y + 84.0f, w, h - 84.0f);
  for (i = 0; i < tl; i++) {
    /* wrap at word boundaries */
    if (a->speed_target[i] == ' ' || i == 0) {
      size_t j = i + (a->speed_target[i] == ' ' ? 1 : 0), wl = 0;
      while (j + wl < tl && a->speed_target[j + wl] != ' ') wl++;
      if (col + (int)wl + 1 > cols && col > 0) {
        col = 0;
        line++;
        if (a->speed_target[i] == ' ') continue;
      }
    }
    {
      float cx = tx + (float)col * adv, cy = ty + (float)line * line_h;
      char ch[2];
      uint32_t color = u->th.text_dim;
      ch[0] = a->speed_target[i];
      ch[1] = '\0';
      if (i < yl) {
        if (a->speed_typed[i] == a->speed_target[i]) {
          color = u->th.text;
          correct++;
        } else {
          color = u->th.bad;
          cv_rect(u->cv, cx, cy, adv, mf->ascent + mf->descent, VT_R_SM, VT_RGBA(127, 29, 29, 255) /* red-900 */);
        }
      }
      if (i == yl && ((int)(a->now * 2.0) % 2 == 0 || a->speed_start == 0.0))
        cv_rect(u->cv, cx - 1.0f, cy, 2.0f, mf->ascent + mf->descent, 0.0f, u->th.accent);
      cv_text(u->cv, VT_FONT_MONO, cx, cy, ch, color);
      col++;
    }
  }
  elapsed = a->speed_start > 0.0 ? ((a->speed_end > 0.0 ? a->speed_end : a->now) - a->speed_start)
                                 : 0.0;
  if (elapsed > 0.5) {
    double wpm = ((double)correct / 5.0) / (elapsed / 60.0);
    snprintf(tmp, sizeof(tmp), "%.0f WPM   \xc2\xb7   accuracy %d%%   \xc2\xb7   %d chords   \xc2\xb7   %.1f s",
             wpm, yl ? (int)(correct * 100 / (yl < tl ? yl : tl)) : 100, a->speed_chords, elapsed);
  } else {
    snprintf(tmp, sizeof(tmp), "Start typing to begin");
  }
  cv_text_center(u->cv, a->speed_end > 0.0 ? VT_FONT_TITLE : VT_FONT_HEAD, x, y + h - 110.0f, w,
                 40.0f, tmp, a->speed_end > 0.0 ? u->th.good : u->th.text);
  if (ui_button(u, ui_id("speed_new", 0), x + w * 0.5f - 70.0f, y + h - 60.0f, 140.0f, 36.0f,
                "New text", a->speed_end > 0.0))
    new_speed_test(a);
}

static void set_bool_setting(vt_app *a, const char *key, int on) {
  char err[512], tmp[600];
  if (vt_cfg_set_setting(a->config_path, key, on ? "true" : "false", err, sizeof(err)) == 0) {
    service_cmd(a, "reload");
    load_dict(a);
  } else {
    snprintf(tmp, sizeof(tmp), "Not saved: %.200s", err);
    flash(a, 0, tmp);
  }
}

static void load_stats(vt_app *a) {
  char *r = vt_ipc_request(a->socket_path, "flush", 500);
  free(r);
  vt_stats_free(&a->stats);
  vt_stats_init(&a->stats);
  vt_stats_load(&a->stats, a->stats_path);
  vt_stats_sort_chords(&a->stats);
  a->n_speeds = vt_speed_load(a->speed_path, a->speeds, 30);
  a->next_stats_load = a->now + 5.0;
}

static void tile(vt_app *a, float x, float y, float w, const char *value, const char *what) {
  card(a, x, y, w, 84.0f);
  label(a, VT_FONT_TITLE, x + 18.0f, y + 12.0f, value, a->ui.th.text);
  label(a, VT_FONT_SMALL, x + 18.0f, y + 54.0f, what, a->ui.th.text_dim);
}

static float screen_stats(vt_app *a, float x, float y, float w, float h) {
  vt_ui *u = &a->ui;
  char tmp[256];
  float cy = y + 84.0f, tw = (w - 3.0f * 16.0f) / 4.0f;
  vt_stats_day *today;
  uint64_t best = 0, max_day = 1;
  int i;
  size_t k;

  page_header(a, x, w, "Stats",
              "Only counts are kept: never what you type or in which order. Stored in your "
              "config folder.");
  if (!a->dict.settings.stats_enabled) {
    card(a, x, cy, w, 170.0f);
    label(a, VT_FONT_HEAD, x + 24.0f, cy + 24.0f, "Statistics are off", u->th.text);
    label(a, VT_FONT_BODY, x + 24.0f, cy + 60.0f,
          "Turn them on to see keystrokes saved, chords per day, your speed over time and a "
          "key heatmap.",
          u->th.text_dim);
    if (ui_button(u, ui_id("stats_on", 0), x + 24.0f, cy + 104.0f, 200.0f, 40.0f,
                  "Turn on statistics", 1))
      set_bool_setting(a, "stats", 1);
    return cy + 170.0f;
  }
  if (a->now >= a->next_stats_load) load_stats(a);
  today = vt_stats_day_for(&a->stats, time(NULL));
  for (k = 0; k < a->n_speeds; k++)
    if (a->speeds[k].wpm > (double)best) best = (uint64_t)(a->speeds[k].wpm + 0.5);

  snprintf(tmp, sizeof(tmp), "%llu", (unsigned long long)(today ? today->saved : 0));
  tile(a, x, cy, tw, tmp, "keystrokes saved today");
  snprintf(tmp, sizeof(tmp), "%llu", (unsigned long long)(today ? today->chords : 0));
  tile(a, x + tw + 16.0f, cy, tw, tmp, "chords today");
  snprintf(tmp, sizeof(tmp), "%llu", (unsigned long long)vt_stats_total_saved(&a->stats));
  tile(a, x + 2.0f * (tw + 16.0f), cy, tw, tmp, "keystrokes saved in total");
  snprintf(tmp, sizeof(tmp), "%llu", (unsigned long long)best);
  tile(a, x + 3.0f * (tw + 16.0f), cy, tw, best ? tmp : "-", "best speed test (WPM)");
  cy += 100.0f;

  /* chords per day, last 14 days */
  {
    float cw = w * 0.56f, ch = h * 0.3f, bx = x + 20.0f, bw = (cw - 40.0f) / 14.0f;
    size_t first = a->stats.n_days > 14 ? a->stats.n_days - 14 : 0;
    if (ch < 190.0f) ch = 190.0f; /* taller on big windows */
    if (ch > 320.0f) ch = 320.0f;
    card(a, x, cy, cw, ch);
    label(a, VT_FONT_HEAD, x + 20.0f, cy + 14.0f, "Chords per day", u->th.text);
    for (k = first; k < a->stats.n_days; k++)
      if (a->stats.days[k].chords > max_day) max_day = a->stats.days[k].chords;
    for (k = first, i = 0; k < a->stats.n_days; k++, i++) {
      float bh = (ch - 80.0f) * (float)a->stats.days[k].chords / (float)max_day;
      float bxx = bx + (float)i * bw;
      cv_rect(u->cv, bxx + VT_R_NONE, cy + ch - 30.0f - bh, bw - 6.0f, bh < 2.0f ? 2.0f : bh, 3.0f,
              u->th.accent);
      if (k + 1 == a->stats.n_days || i % 3 == 0)
        cv_text_center(u->cv, VT_FONT_SMALL, bxx - 10.0f, cy + ch - 26.0f, bw + 20.0f, 20.0f,
                       a->stats.days[k].date + 5, u->th.text_dim);
    }
    if (a->stats.n_days == 0)
      label(a, VT_FONT_BODY, x + 20.0f, cy + 90.0f, "No chords yet today.", u->th.text_dim);

    /* most used chords */
    card(a, x + cw + 16.0f, cy, w - cw - 16.0f, ch);
    label(a, VT_FONT_HEAD, x + cw + 36.0f, cy + 14.0f, "Most used", u->th.text);
    for (k = 0; k < a->stats.n_chords && k < 5; k++) {
      float ry = cy + 52.0f + (float)k * 26.0f;
      char o[64];
      snprintf(tmp, sizeof(tmp), "%llu", (unsigned long long)a->stats.chords[k].count);
      label(a, VT_FONT_BODY, x + cw + 36.0f, ry, a->stats.chords[k].spec, u->th.accent);
      one_line(a->stats.chords[k].output, o, sizeof(o));
      cv_clip_push(u->cv, x + cw + 140.0f, ry, w - cw - 230.0f, 24.0f);
      label(a, VT_FONT_BODY, x + cw + 140.0f, ry, o, u->th.text);
      cv_clip_pop(u->cv);
      label(a, VT_FONT_BODY, x + w - 20.0f - vt_text_width(u->cv->fonts, VT_FONT_BODY, tmp), ry,
            tmp, u->th.text_dim);
    }
    cy += ch + 16.0f;
  }

  /* key heatmap and speed history */
  {
    float unit = (w * 0.6f - 40.0f) / 15.0f, kw, ch;
    if (unit > 46.0f) unit = 46.0f;
    if (unit < 24.0f) unit = 24.0f;
    kw = ui_keyboard_width(unit);
    ch = 5.0f * unit + 64.0f;
    float sx = x + kw + 56.0f, sw = w - kw - 56.0f;
    card(a, x, cy, kw + 40.0f, ch);
    label(a, VT_FONT_HEAD, x + 20.0f, cy + 14.0f, "Key heatmap", u->th.text);
    ui_keyboard_heat(u, x + 20.0f, cy + 48.0f, unit, a->stats.key_counts);
    card(a, sx, cy, sw, ch);
    label(a, VT_FONT_HEAD, sx + 20.0f, cy + 14.0f, "Speed tests", u->th.text);
    if (a->n_speeds == 0) {
      label(a, VT_FONT_BODY, sx + 20.0f, cy + 60.0f, "Finish a speed test to see it here.",
            u->th.text_dim);
    } else {
      double top = 1.0;
      float gx = sx + 20.0f, gw = sw - 40.0f, gy = cy + 52.0f, gh = ch - 90.0f;
      for (k = 0; k < a->n_speeds; k++)
        if (a->speeds[k].wpm > top) top = a->speeds[k].wpm;
      for (k = 0; k < a->n_speeds; k++) {
        float px = gx + (a->n_speeds > 1 ? gw * (float)k / (float)(a->n_speeds - 1) : gw * 0.5f);
        float py = gy + gh - gh * (float)(a->speeds[k].wpm / top);
        cv_rect(u->cv, px - 5.0f, py - 5.0f, 10.0f, 10.0f, 1.0f,
                a->speeds[k].chords > 0 ? u->th.accent : u->th.text_dim);
      }
      snprintf(tmp, sizeof(tmp), "last %.0f WPM   \xc2\xb7   white = used chords",
               a->speeds[a->n_speeds - 1].wpm);
      label(a, VT_FONT_SMALL, gx, cy + ch - 30.0f, tmp, u->th.text_dim);
    }
    cy += ch + 16.0f;
  }

  if (ui_button(u, ui_id("stats_off", 0), x, cy, 150.0f, 34.0f, "Turn off", 0))
    set_bool_setting(a, "stats", 0);
  if (ui_button(u, ui_id("stats_del", 0), x + 160.0f, cy, 180.0f, 34.0f, "Delete statistics",
                0)) {
    char *r = vt_ipc_request(a->socket_path, "stats-reset", 1000);
    if (!r) remove(a->stats_path);
    free(r);
    remove(a->speed_path);
    load_stats(a);
    flash(a, 1, "Statistics deleted");
  }
  if (a->flash[0] && a->now < a->flash_until)
    label(a, VT_FONT_BODY, x + 360.0f, cy + 8.0f, a->flash, a->flash_ok ? u->th.good : u->th.bad);
  return cy + 34.0f;
}

static float screen_settings(vt_app *a, float x, float y, float w, float h) {
  vt_ui *u = &a->ui;
  char tmp[512];
  float cy = y + 84.0f;
  uint32_t state_color;
  (void)h;

  page_header(a, x, w, "Settings",
              "Changes are saved to your chord file. Games and other apps listed below switch "
              "chords off while they are in front.");

  card(a, x, cy, w, 150.0f);
  label(a, VT_FONT_HEAD, x + 20.0f, cy + 16.0f, "Service", u->th.text);
  state_color = !strcmp(a->state, "running") ? u->th.good
                : !strcmp(a->state, "waiting") ? u->th.warn
                                                                             : u->th.bad;
  ui_badge(u, x + 110.0f, cy + 18.0f, a->state, state_color, VT_RGBA(20, 20, 20, 255));
  snprintf(tmp, sizeof(tmp), "input %s  \xc2\xb7  simd %s  \xc2\xb7  %lu chords fired%s%.150s",
           a->backend[0] ? a->backend : "-", a->simd[0] ? a->simd : "-", a->fired,
           a->layout[0] ? "  \xc2\xb7  layout " : "", a->layout);
  label(a, VT_FONT_BODY, x + 20.0f, cy + 54.0f, a->service_up ? tmp : "VibeType is not running",
        u->th.text_dim);
  if (a->input_error[0]) {
    cv_clip_push(u->cv, x + 20.0f, cy + 74.0f, w - 40.0f, 22.0f);
    label(a, VT_FONT_SMALL, x + 20.0f, cy + 78.0f, a->input_error, u->th.warn);
    cv_clip_pop(u->cv);
  }
  if (a->service_up &&
      ui_button(u, ui_id("svc_reload", 0), x + 20.0f, cy + 102.0f, 120.0f, 34.0f, "Reload", 0))
    service_cmd(a, "reload");
  if (ui_button(u, ui_id("open_cfg", 0), x + w - 180.0f, cy + 102.0f, 160.0f, 34.0f,
                "Open chord file", 0))
    vt_platform_open(a->config_path);

  cy += 170.0f;
  card(a, x, cy, w, 272.0f);
  label(a, VT_FONT_HEAD, x + 20.0f, cy + 16.0f, "Timing and typing", u->th.text);
  snprintf(tmp, sizeof(tmp), "Chord window: %.0f ms (all keys must go down within this)",
           (double)a->set_window);
  label(a, VT_FONT_BODY, x + 20.0f, cy + 50.0f, tmp, u->th.text);
  if (ui_slider(u, ui_id("s_win", 0), x + 20.0f, cy + 72.0f, w - 40.0f, &a->set_window, 20.0f,
                200.0f)) {
    a->set_window = floorf(a->set_window + 0.5f);
    a->settings_dirty = 1;
  }
  snprintf(tmp, sizeof(tmp), "Minimum hold: %.0f ms (shorter overlaps count as normal typing)",
           (double)a->set_overlap);
  label(a, VT_FONT_BODY, x + 20.0f, cy + 100.0f, tmp, u->th.text);
  if (ui_slider(u, ui_id("s_ovl", 0), x + 20.0f, cy + 122.0f, w - 40.0f, &a->set_overlap, 0.0f,
                120.0f)) {
    a->set_overlap = floorf(a->set_overlap + 0.5f);
    a->settings_dirty = 1;
  }
  if (ui_toggle(u, ui_id("s_space", 0), x + 20.0f, cy + 156.0f, &a->set_auto_space,
                "Add a space after words"))
    a->settings_dirty = 1;
  if (ui_toggle(u, ui_id("s_cap", 0), x + 20.0f + (w - 40.0f) / 3.0f, cy + 156.0f, &a->set_auto_cap,
                "Shift capitalises"))
    a->settings_dirty = 1;
  if (ui_toggle(u, ui_id("s_undo", 0), x + 20.0f + 2.0f * (w - 40.0f) / 3.0f, cy + 156.0f,
                &a->set_undo,
                "Backspace undoes a chord"))
    a->settings_dirty = 1;
  if (ui_toggle(u, ui_id("s_popup", 0), x + 20.0f, cy + 190.0f, &a->set_popup,
                "Pop-up when a chord fires"))
    a->settings_dirty = 1;
  /* Applies at once; it is a window preference, not a chord setting. */
  if (ui_toggle(u, ui_id("s_anim", 0), x + 20.0f + (w - 40.0f) / 3.0f, cy + 190.0f,
                &a->animate_bg, "Moving background")) {
    char err[512];
    vt_cfg_set_setting(a->config_path, "animate", a->animate_bg ? "true" : "false", err,
                       sizeof(err));
  }
  {
    /* Last row: (Linux) keyboard layout, the apps that switch chords off,
     * and Save. */
    float fx = x + 20.0f, fw = w - 190.0f;
#if defined(__linux__)
    /* Linux types through the keyboard layout, so it must be the right one. */
    ui_text_field(u, ui_id("s_layout", 0), fx, cy + 226.0f, (w - 40.0f) / 3.0f - 16.0f, 34.0f,
                  a->set_layout, sizeof(a->set_layout), "Layout: auto, de, fr, us(intl)", 0);
    if (strcmp(a->set_layout, a->saved_layout) != 0) a->settings_dirty = 1;
    fx += (w - 40.0f) / 3.0f;
    fw -= (w - 40.0f) / 3.0f;
#endif
    ui_text_field(u, ui_id("s_apps", 0), fx, cy + 226.0f, fw, 34.0f, a->set_disabled,
                  sizeof(a->set_disabled), "Turn chords off in these apps, e.g. steam, minecraft",
                  0);
  }
  if (strcmp(a->set_disabled, a->saved_disabled) != 0) a->settings_dirty = 1;
  if (a->settings_dirty &&
      ui_button(u, ui_id("s_save", 0), x + w - 140.0f, cy + 226.0f, 120.0f, 34.0f, "Save", 1)) {
    char err[512], v[32];
    int ok = 1;
    snprintf(v, sizeof(v), "%.0f", (double)a->set_window);
    ok &= vt_cfg_set_setting(a->config_path, "window_ms", v, err, sizeof(err)) == 0;
    snprintf(v, sizeof(v), "%.0f", (double)a->set_overlap);
    ok &= vt_cfg_set_setting(a->config_path, "min_overlap_ms", v, err, sizeof(err)) == 0;
    ok &= vt_cfg_set_setting(a->config_path, "auto_space", a->set_auto_space ? "true" : "false",
                             err, sizeof(err)) == 0;
    ok &= vt_cfg_set_setting(a->config_path, "auto_capitalize",
                             a->set_auto_cap ? "true" : "false", err, sizeof(err)) == 0;
    ok &= vt_cfg_set_setting(a->config_path, "undo", a->set_undo ? "true" : "false", err,
                             sizeof(err)) == 0;
    ok &= vt_cfg_set_setting(a->config_path, "popup", a->set_popup ? "true" : "false", err,
                             sizeof(err)) == 0;
    if (strcmp(a->set_layout, a->saved_layout) != 0) {
      /* keep only characters a layout name can have */
      char lv[80];
      size_t i, n = 0;
      lv[n++] = '"';
      for (i = 0; a->set_layout[i] && n + 2 < sizeof(lv); i++) {
        char c = a->set_layout[i];
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
            c == '_' || c == '-' || c == '(' || c == ')' || c == '+' || c == ':')
          lv[n++] = c;
      }
      lv[n++] = '"';
      lv[n] = '\0';
      ok &= vt_cfg_set_setting(a->config_path, "keyboard_layout", lv, err, sizeof(err)) == 0;
    }
    {
      /* "steam, Minecraft" -> ["steam", "minecraft"] */
      char list[700];
      const char *p = a->set_disabled;
      size_t n = 0;
      list[n++] = '[';
      while (*p && n + 70 < sizeof(list)) {
        const char *e;
        while (*p == ' ' || *p == ',') p++;
        e = p;
        while (*e && *e != ',') e++;
        {
          const char *t = e;
          while (t > p && t[-1] == ' ') t--;
          if (t > p) {
            size_t k;
            n += (size_t)snprintf(list + n, sizeof(list) - n, "%s\"", n > 1 ? ", " : "");
            for (k = 0; p + k < t && k < 60 && n + 4 < sizeof(list); k++) {
              char c = p[k];
              if (c == '"' || c == '\\') continue;
              list[n++] = (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
            }
            list[n++] = '"';
          }
        }
        p = e;
      }
      list[n++] = ']';
      list[n] = '\0';
      ok &= vt_cfg_set_setting(a->config_path, "disabled_apps", list, err, sizeof(err)) == 0;
    }
    if (ok) {
      service_cmd(a, "reload");
      load_dict(a);
      flash(a, 1, "Settings saved");
    } else {
      snprintf(tmp, sizeof(tmp), "Not saved: %.200s", err);
      flash(a, 0, tmp);
    }
  }
  if (a->flash[0] && a->now < a->flash_until)
    label(a, VT_FONT_BODY,
          x + w - 20.0f - vt_text_width(u->cv->fonts, VT_FONT_BODY, a->flash), cy + 20.0f,
          a->flash, a->flash_ok ? u->th.good : u->th.bad);

  cy += 288.0f;
  {
    /* Window transparency: applies while dragging, saved on release. */
    card(a, x, cy, w, 112.0f);
    label(a, VT_FONT_HEAD, x + 20.0f, cy + 16.0f, "Window", u->th.text);
    if (a->see_through) {
      snprintf(tmp, sizeof(tmp),
               "Transparency: %.0f %%  (light from behind the window shows through the glass)",
               (double)a->transparency);
      label(a, VT_FONT_BODY, x + 20.0f, cy + 50.0f, tmp, u->th.text);
      if (ui_slider(u, ui_id("s_transp", 0), x + 20.0f, cy + 74.0f, w - 40.0f, &a->transparency,
                    0.0f, 100.0f)) {
        a->transparency = floorf(a->transparency + 0.5f);
        a->transparency_dirty = 1;
      }
      if (a->transparency_dirty && !u->in.mouse_down) {
        char err[512], v[16];
        snprintf(v, sizeof(v), "%.0f", (double)a->transparency);
        vt_cfg_set_setting(a->config_path, "transparency", v, err, sizeof(err));
        vt_cfg_set_setting(a->config_path, "see_through", a->transparency > 0.0f ? "true" : "false",
                           err, sizeof(err));
        a->transparency_dirty = 0;
      }
    } else {
      label(a, VT_FONT_BODY, x + 20.0f, cy + 50.0f,
            "This system cannot show the desktop through the window, or "
            "\"Reduce transparency\" is on, so the window stays solid.",
            u->th.text_dim);
    }
  }

  cy += 132.0f;
  {
    /* Key sounds: each change is saved at once and the service reloads. */
    static const char *const names[VT_SOUND_PROFILE_COUNT] = {"Clicky", "Tactile", "Linear",
                                                              "Thocky"};
    char err[512], v[32];
    float bx = x + 20.0f, bw = 104.0f;
    card(a, x, cy, w, 196.0f);
    label(a, VT_FONT_HEAD, x + 20.0f, cy + 16.0f, "Sound", u->th.text);
    label(a, VT_FONT_SMALL, x + 110.0f, cy + 22.0f,
          "Mechanical keyboard sounds for every key you press, made on the fly. Also in the "
          "tray menu.",
          u->th.text_dim);
    if (ui_toggle(u, ui_id("s_sound", 0), x + 20.0f, cy + 54.0f, &a->set_sound, "Key sounds")) {
      vt_cfg_set_setting(a->config_path, "sound", a->set_sound ? "true" : "false", err,
                         sizeof(err));
      service_cmd(a, "reload");
      if (a->set_sound) service_cmd(a, "sound test");
    }
    if (ui_toggle(u, ui_id("s_sound_rel", 0), x + 20.0f + (w - 40.0f) / 3.0f, cy + 54.0f,
                  &a->set_sound_release, "Sound when a key comes up")) {
      vt_cfg_set_setting(a->config_path, "sound_release", a->set_sound_release ? "true" : "false",
                         err, sizeof(err));
      service_cmd(a, "reload");
    }
    if (a->sound_error[0]) {
      cv_clip_push(u->cv, x + 20.0f + 2.0f * (w - 40.0f) / 3.0f, cy + 50.0f, (w - 40.0f) / 3.0f, 30.0f);
      label(a, VT_FONT_SMALL, x + 20.0f + 2.0f * (w - 40.0f) / 3.0f, cy + 58.0f, a->sound_error,
            u->th.warn);
      cv_clip_pop(u->cv);
    }
    snprintf(tmp, sizeof(tmp), "Volume: %.0f %%", (double)a->set_sound_volume);
    label(a, VT_FONT_BODY, x + 20.0f, cy + 92.0f, tmp, u->th.text);
    if (ui_slider(u, ui_id("s_sound_vol", 0), x + 20.0f, cy + 116.0f, w - 40.0f,
                  &a->set_sound_volume, 0.0f, 100.0f)) {
      a->set_sound_volume = floorf(a->set_sound_volume + 0.5f);
      a->sound_volume_dirty = 1;
    }
    if (a->sound_volume_dirty && !u->in.mouse_down) {
      snprintf(v, sizeof(v), "%.0f", (double)a->set_sound_volume);
      vt_cfg_set_setting(a->config_path, "sound_volume", v, err, sizeof(err));
      a->sound_volume_dirty = 0;
      service_cmd(a, "reload");
      if (a->set_sound) service_cmd(a, "sound test");
    }
    /* the switch type, and a button to hear it */
    if (ui_segmented(u, ui_id("s_sound_prof", 0), bx, cy + 146.0f, 4.0f * bw, 34.0f, names,
                     VT_SOUND_PROFILE_COUNT, &a->set_sound_profile)) {
      snprintf(v, sizeof(v), "\"%s\"", vt_sound_profile_name(a->set_sound_profile));
      vt_cfg_set_setting(a->config_path, "sound_profile", v, err, sizeof(err));
      service_cmd(a, "reload");
      if (a->set_sound) service_cmd(a, "sound test");
    }
    if (a->set_sound &&
        ui_button(u, ui_id("s_sound_test", 0), x + w - 140.0f, cy + 146.0f, 120.0f, 34.0f,
                  "Test", 0))
      service_cmd(a, "sound test");
  }

  cy += 216.0f;
  {
    const vt_pack *p;
    int n = 0;
    float px;
    for (p = vt_builtin_packs; p->name; p++) n++;
    card(a, x, cy, w, 70.0f + 34.0f * (float)((n + 1) / 2));
    label(a, VT_FONT_HEAD, x + 20.0f, cy + 16.0f, "Chord packs", u->th.text);
    label(a, VT_FONT_SMALL, x + 160.0f, cy + 22.0f,
          "Built-in chords you can switch on. Your own chords always win.", u->th.text_dim);
    n = 0;
    for (p = vt_builtin_packs; p->name; p++, n++) {
      int on = 0, j;
      char desc[96];
      for (j = 0; j < a->dict.settings.n_packs; j++)
        if (!strcmp(a->dict.settings.packs[j], p->name)) on = 1;
      px = x + 20.0f + (float)(n % 2) * (w * 0.5f);
      snprintf(desc, sizeof(desc), "%s", p->name);
      if (ui_toggle(u, ui_id("pack", n), px, cy + 56.0f + 34.0f * (float)(n / 2), &on, desc)) {
        char value[400], err[512];
        size_t len;
        snprintf(value, sizeof(value), "[");
        for (j = 0; j < a->dict.settings.n_packs; j++) {
          if (!strcmp(a->dict.settings.packs[j], p->name)) continue;
          len = strlen(value);
          snprintf(value + len, sizeof(value) - len, "%s\"%s\"", len > 1 ? ", " : "",
                   a->dict.settings.packs[j]);
        }
        if (on) {
          len = strlen(value);
          snprintf(value + len, sizeof(value) - len, "%s\"%s\"", len > 1 ? ", " : "", p->name);
        }
        strcat(value, "]");
        if (vt_cfg_set_setting(a->config_path, "packs", value, err, sizeof(err)) == 0) {
          service_cmd(a, "reload");
          load_dict(a);
        } else {
          snprintf(tmp, sizeof(tmp), "Not saved: %.200s", err);
          flash(a, 0, tmp);
        }
      }
    }
    cy += 84.0f + 34.0f * (float)((n + 1) / 2);
  }
  snprintf(tmp, sizeof(tmp), "VibeType %s  \xc2\xb7  " VT_VENDOR, vt_version_string());
  label(a, VT_FONT_SMALL, x, cy, tmp, u->th.text_dim);
  return cy + 20.0f;
}

/* The backdrop glass panels show: near black, lit by soft lights that
 * drift slowly (about a minute per cycle) so the glass always has
 * something to bend. Motion stops while the window is in the background
 * or when turned off in Settings. */
static void backdrop(vt_app *a, float w, float h) {
  vt_canvas *cv = a->ui.cv;
  float m = w > h ? w : h, t = a->animate_bg ? (float)a->now : 0.0f;
  /* See-through window: the desktop, blurred by the system, shows through
   * a dark veil (solid zinc-950 at 0 %, 45 % opaque at 100 %). */
  cv_rect(cv, 0.0f, 0.0f, w, h, 0.0f,
          ui_fade(a->ui.th.bg, 1.0f - 0.55f * vt_app_transparency(a)));
  cv_glow(cv, w * (0.20f + 0.10f * sinf(t * 0.105f)), h * (0.16f + 0.10f * cosf(t * 0.083f)),
          m * 0.46f, VT_RGBA(255, 255, 255, 34));
  cv_glow(cv, w * (0.82f + 0.08f * cosf(t * 0.091f)), h * (0.30f + 0.14f * sinf(t * 0.067f)),
          m * 0.38f, VT_RGBA(224, 242, 254, 30)); /* sky-100 */
  cv_glow(cv, w * (0.55f + 0.16f * sinf(t * 0.059f + 1.3f)), h * (0.92f + 0.06f * cosf(t * 0.11f)),
          m * 0.48f, VT_RGBA(244, 244, 245, 26)); /* zinc-100 */
  cv_glow(cv, w * (0.06f + 0.05f * cosf(t * 0.12f + 0.7f)), h * (0.80f + 0.08f * sinf(t * 0.097f)),
          m * 0.26f, VT_RGBA(255, 255, 255, 22));
  cv_glow(cv, w * (0.45f + 0.22f * cosf(t * 0.047f + 2.1f)), h * (0.48f + 0.18f * sinf(t * 0.071f)),
          m * 0.20f, VT_RGBA(228, 228, 231, 18)); /* zinc-200 */
}

/* Pages taller than the window scroll; this keeps every page usable at
 * the minimum window size. */
static void scroll_page(vt_app *a, float x, float w, float h, float content_bottom) {
  vt_ui *u = &a->ui;
  int s = a->screen;
  float content = content_bottom + a->page_scroll[s], max = content + 32.0f - h;
  if (max < 0.0f) max = 0.0f;
  if (ui_hover(u, x, 0.0f, w, h) && u->in.wheel != 0.0f) {
    a->page_scroll[s] -= u->in.wheel * 40.0f;
  }
  if (a->page_scroll[s] > max) a->page_scroll[s] = max;
  if (a->page_scroll[s] < 0.0f) a->page_scroll[s] = 0.0f;
  if (max > 0.0f) {
    float track = h - 24.0f, bar = track * h / (content + 32.0f);
    float by = 12.0f + (track - bar) * (a->page_scroll[s] / max);
    cv_rect(u->cv, x + w - 7.0f, by, 4.0f, bar, VT_R_NONE, VT_RGBA(255, 255, 255, 60));
  }
}

void vt_app_frame(vt_app *a, vt_canvas *cv, const vt_ui_input *in, float w, float h) {
  vt_ui *u = &a->ui;
  /* Roomier on big windows; content stops growing past a readable width. */
  float side = w >= 1360.0f ? 240.0f : 216.0f, pad = w >= 1360.0f ? 36.0f : 28.0f;
  float cx, cw, ch;
  int i, prev = a->screen;

  a->now = in->time;
  /* The practice clock starts when the page is actually on screen. */
  if (a->screen == VT_SCREEN_PRACTICE && a->last_frame_screen != VT_SCREEN_PRACTICE)
    a->target_shown = a->now;
  if (a->now >= a->next_poll) {
    int64_t m = vt_file_mtime(a->config_path);
    poll_status(a);
    if (m != a->dict_mtime) load_dict(a);
  }
  if (a->eng && vt_app_captures_keys(a)) {
    uint64_t dl = vt_engine_deadline(a->eng);
    if (dl && (uint64_t)(a->now * 1e6) >= dl)
      vt_engine_tick(a->eng, (uint64_t)(a->now * 1e6), on_engine_output, a);
  }

  /* With less motion (system setting, or Moving background off) every
   * state still changes, but at once. */
  u->reduce_motion = a->os_reduce_motion || !a->animate_bg;
  ui_begin(u, cv, in);
  backdrop(a, w, h);
  cv_backdrop_end(cv);

  /* sidebar: a pane of glass floating over the backdrop */
  cv_shadow(cv, 10.0f, 14.0f, side - 10.0f, h - 20.0f, VT_R, 14.0f, VT_RGBA(0, 0, 0, 90));
  cv_glass(cv, 10.0f, 10.0f, side - 10.0f, h - 20.0f, VT_R, u->th.glass);
  cv_rect(cv, 28.0f, 30.0f, 28.0f, 28.0f, VT_R_SM, u->th.accent);
  cv_text_center(cv, VT_FONT_HEAD, 28.0f, 30.0f, 28.0f, 28.0f, "V", u->th.accent_text);
  cv_text(cv, VT_FONT_HEAD, 66.0f, 31.0f, "VibeType", u->th.text);
  for (i = 0; i < VT_SCREEN_COUNT; i++) {
    if (ui_tab(u, ui_id("tab", i), 20.0f, 88.0f + (float)i * 46.0f, side - 30.0f, 40.0f,
               k_screen_names[i], a->screen == i))
      a->screen = i;
  }
  {
    /* The selection is a drop of glass that slides to the chosen tab on a
     * spring, stretching with its speed and bending the labels it passes. */
    float target = 88.0f + (float)a->screen * 46.0f, dt = (float)(a->now - a->anim_time);
    float speed, grow, pw;
    const vt_font *bf = &u->cv->fonts->f[VT_FONT_BODY];
    if (dt <= 0.0f || dt > 0.05f) dt = 1.0f / 60.0f;
    a->anim_time = a->now;
    if (a->tab_y <= 0.0f) a->tab_y = target;
    a->tab_v += (420.0f * (target - a->tab_y) - 2.0f * 0.72f * sqrtf(420.0f) * a->tab_v) * dt;
    a->tab_y += a->tab_v * dt;
    a->animating = fabsf(target - a->tab_y) > 0.25f || fabsf(a->tab_v) > 2.0f;
    if (!a->animating || u->reduce_motion) {
      a->animating = 0;
      a->tab_y = target;
      a->tab_v = 0.0f;
    }
    speed = fabsf(a->tab_v);
    grow = speed * 0.035f > 24.0f ? 24.0f : speed * 0.035f;
    pw = side - 30.0f - grow * 0.35f;
    cv_layer(cv, 1);
    {
      /* Liquid: while it travels, a drop waits at the destination and
       * swells as the selection nears, the two flowing together before
       * they become one. */
      float gx = 20.0f + (side - 30.0f - pw) * 0.5f, gy = a->tab_y - grow * 0.5f;
      float dist = fabsf(target - a->tab_y), pull = 1.0f - dist / 140.0f, dw = 0.0f, dh = 0.0f;
      float k_melt = 0.0f;
      if (a->animating && pull > 0.0f && dist > 1.0f) {
        dw = (side - 30.0f) * (0.4f + 0.6f * pull);
        dh = 40.0f * (0.4f + 0.6f * pull);
        k_melt = 30.0f * pull;
      }
      cv_shadow_merge(cv, gx, gy + 3.0f, pw, 40.0f + grow, 20.0f + (side - 30.0f - dw) * 0.5f,
                      target + (40.0f - dh) * 0.5f + 3.0f, dw, dh, VT_R_SM, 8.0f, k_melt,
                      VT_RGBA(0, 0, 0, 110));
      cv_glass_merge(cv, gx, gy, pw, 40.0f + grow, 20.0f + (side - 30.0f - dw) * 0.5f,
                     target + (40.0f - dh) * 0.5f, dw, dh, VT_R_SM, VT_RGBA(63, 63, 70, 140),
                     0.35f, k_melt);
    }
    cv_rect(cv, 28.0f, a->tab_y + 12.0f, 3.0f, 16.0f, VT_R_NONE, u->th.accent);
    cv_text(cv, VT_FONT_BODY, 36.0f, target + (40.0f - bf->ascent - bf->descent) * 0.5f,
            k_screen_names[a->screen], u->th.text);
    cv_layer(cv, 0);
  }
  {
    uint32_t c = !strcmp(a->state, "running") ? u->th.good
                 : (!strcmp(a->state, "offline") ? u->th.bad : u->th.warn);
    cv_text(cv, VT_FONT_SMALL, 30.0f, h - 94.0f, "Powered by", u->th.text_dim);
    cv_text(cv, VT_FONT_BODY, 30.0f, h - 78.0f, VT_VENDOR, u->th.text);
    cv_rect(cv, 30.0f, h - 44.0f, side - 50.0f, 1.0f, 0.0f, u->th.border);
    cv_rect(cv, 30.0f, h - 30.0f, 8.0f, 8.0f, 1.0f, c);
    cv_text(cv, VT_FONT_SMALL, 48.0f, h - 33.0f,
            a->we_paused ? "chords off while practising" : a->state, u->th.text_dim);
  }

  /* When chords cannot work outside this window, say so on every page. */
  if (!strcmp(a->state, "waiting") || !strcmp(a->state, "offline")) {
    int waiting = !strcmp(a->state, "waiting");
    float by = 88.0f + (float)VT_SCREEN_COUNT * 46.0f + 16.0f, bw = side - 30.0f;
    cv_rect(cv, 20.0f, by, bw, 150.0f, VT_R, VT_RGBA(251, 191, 36, 18));
    cv_frame(cv, 20.0f, by, bw, 150.0f, VT_R, 1.0f, u->th.warn);
    cv_text(cv, VT_FONT_BODY, 34.0f, by + 14.0f, "Chords only work", u->th.warn);
    cv_text(cv, VT_FONT_BODY, 34.0f, by + 34.0f, "in this window", u->th.warn);
    cv_text(cv, VT_FONT_SMALL, 34.0f, by + 60.0f,
            waiting ? "VibeType needs access" : "VibeType is not", u->th.text_dim);
    cv_text(cv, VT_FONT_SMALL, 34.0f, by + 76.0f,
            waiting ? "to the keyboard." : "running.", u->th.text_dim);
    if (ui_button(u, ui_id("fix", 0), 34.0f, by + 102.0f, bw - 28.0f, 34.0f,
                  waiting ? "Fix it" : "Start VibeType", 1))
      fix_service(a, waiting);
  }

  cx = side + pad;
  cw = w - side - 2.0f * pad;
  ch = h - 2.0f * pad;
  if (cw > 1560.0f) { /* very wide windows: keep lines readable */
    cx += (cw - 1560.0f) * 0.5f;
    cw = 1560.0f;
  }
  {
    /* A newly chosen page fades in, rising a few pixels (ease-out). */
    float pt, top;
    if (a->screen != a->last_screen) {
      a->last_screen = a->screen;
      a->page_since = a->now;
    }
    pt = (float)((a->now - a->page_since) / 0.16);
    if (pt < 0.0f || pt > 1.0f || u->reduce_motion || u->snap) pt = 1.0f;
    pt = 1.0f - (1.0f - pt) * (1.0f - pt) * (1.0f - pt);
    if (pt < 1.0f) a->animating = 1;
    cv_set_alpha(cv, pt);
    top = pad + 6.0f * (1.0f - pt);
    a->page_top = top; /* where floating page headers sit */
  switch (a->screen) {
    case VT_SCREEN_CHORDS: screen_chords(a, cx, top, cw, ch); break;
    case VT_SCREEN_PRACTICE: screen_practice(a, cx, top, cw, ch); break;
    case VT_SCREEN_SPEED: screen_speed(a, cx, top, cw, ch); break;
    case VT_SCREEN_STATS:
    default: {
      float bottom;
      top -= a->page_scroll[a->screen];
      cv_clip_push(cv, side, 0.0f, w - side, h);
      bottom = a->screen == VT_SCREEN_STATS ? screen_stats(a, cx, top, cw, ch)
                                            : screen_settings(a, cx, top, cw, ch);
      cv_clip_pop(cv);
      scroll_page(a, side, w - side, h, bottom);
      break;
    }
  }
    cv_set_alpha(cv, 1.0f);
  }
  if (u->moving) a->animating = 1; /* hover and press easing */
  ui_end(u);
  cv_finish(cv);

  a->last_frame_screen = a->screen;
  if (a->screen != prev) {
    if (a->eng) vt_engine_flush(a->eng, NULL, NULL);
    memset(a->held, 0, sizeof(a->held));
    want_pause(a, a->focused && vt_app_captures_keys(a));
    if (a->screen == VT_SCREEN_PRACTICE && a->target < 0) pick_target(a);
  }
}
