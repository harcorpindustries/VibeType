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
#include "vibetype/num.h"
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

#if defined(__APPLE__)
#define VT_PALETTE_KEYS "Cmd+K"
#else
#define VT_PALETTE_KEYS "Ctrl+K"
#endif

static const char *const k_screen_names[VT_SCREEN_COUNT] = {"Home", "Chords", "Practice",
                                                            "Speed test", "Stats", "Settings"};
static const vt_action_kind k_actions[] = {VT_ACTION_TEXT, VT_ACTION_LAUNCH, VT_ACTION_OPEN,
                                           VT_ACTION_SHELL, VT_ACTION_MEDIA, VT_ACTION_KEYS};
#define N_ACTIONS ((int)(sizeof(k_actions) / sizeof(k_actions[0])))


static unsigned rnd(vt_app *a, unsigned n) {
  a->rng = a->rng * 1103515245u + 12345u;
  return n ? (a->rng >> 8) % n : 0;
}

static void flash(vt_app *a, int ok, const char *msg) {
  (void)snprintf(a->flash, sizeof(a->flash), "%.500s", msg);
  a->flash_ok = ok;
  a->flash_until = a->now + 4.0;
}

/* Export saves to Downloads (else the home folder). */
static void export_dir_default(char *buf, size_t cap) {
#if defined(_WIN32)
  const char *home = getenv("USERPROFILE");
  const char *sep = "\\";
#else
  const char *home = getenv("HOME");
  const char *sep = "/";
#endif
  if (!home || !*home) {
    (void)snprintf(buf, cap, ".");
    return;
  }
  (void)snprintf(buf, cap, "%s%sDownloads", home, sep);
  if (!vt_file_exists(buf)) (void)snprintf(buf, cap, "%s", home);
}

/* ---- service --------------------------------------------------------- */

static void save_progress(vt_app *a);
static void mark_verified(vt_app *a);

static void parse_status(vt_app *a, const char *r) {
  const char *p = r;
  a->input_error[0] = '\0';
  a->sound_error[0] = '\0';
  a->keys_known = 0;
  while (p && *p) {
    const char *nl = strchr(p, '\n');
    size_t n = nl ? (size_t)(nl - p) : strlen(p);
    char line[512];
    if (n >= sizeof(line)) n = sizeof(line) - 1;
    memcpy(line, p, n);
    line[n] = '\0';
    if (!strncmp(line, "state ", 6)) (void)snprintf(a->state, sizeof(a->state), "%.31s", line + 6);
    else if (!strncmp(line, "backend ", 8)) (void)snprintf(a->backend, sizeof(a->backend), "%.63s", line + 8);
    else if (!strncmp(line, "simd ", 5)) (void)snprintf(a->simd, sizeof(a->simd), "%.15s", line + 5);
    else if (!strncmp(line, "fired ", 6)) a->fired = strtoul(line + 6, NULL, 10);
    else if (!strncmp(line, "keys ", 5)) {
      a->keys = strtoul(line + 5, NULL, 10);
      a->keys_known = 1;
    }
    else if (!strncmp(line, "layout ", 7))
      (void)snprintf(a->layout, sizeof(a->layout), "%.159s", line + 7);
    else if (!strncmp(line, "input ", 6))
      (void)snprintf(a->input_error, sizeof(a->input_error), "%.255s", line + 6);
    else if (!strncmp(line, "warning ", 8)) /* running, but typing does not reach it */
      (void)snprintf(a->input_error, sizeof(a->input_error), "%.255s", line + 8);
    else if (!strncmp(line, "sound error ", 12))
      (void)snprintf(a->sound_error, sizeof(a->sound_error), "%.199s", line + 12);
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
  else (void)snprintf(a->state, sizeof(a->state), "offline");
  free(r);
  /* the Check setup panel follows its tests closely */
  a->next_poll = a->now + (a->setup_open ? 0.3 : 1.0);
  if (a->service_up && a->fired > 0 && !a->setup_open)
    mark_verified(a); /* a chord fired outside this window: setup works */
}

/* The service's own checks of its access (see "vibetype doctor"). */
static void load_checks(vt_app *a) {
  char *r = vt_ipc_request(a->socket_path, "checks", 2000);
  const char *p;
  a->n_checks = 0;
  a->next_checks = a->now + 3.0;
  if (!r) return;
  if (strncmp(r, "ok\n", 3) != 0) {
    free(r);
    return;
  }
  for (p = r + 3; *p && a->n_checks < (int)(sizeof(a->checks) / sizeof(a->checks[0]));) {
    const char *nl = strchr(p, '\n');
    size_t n = nl ? (size_t)(nl - p) : strlen(p), k;
    if (n > 8 && !strncmp(p, "check ", 6) && p[6] >= '0' && p[6] <= '2' && p[7] == ' ') {
      char *m = a->checks[a->n_checks].msg;
      size_t len = n - 8 < 255 ? n - 8 : 255;
      memcpy(m, p + 8, len);
      m[len] = '\0';
      for (k = 0; k < len; k++)
        if (m[k] == '\t') m[k] = ' ';
      a->checks[a->n_checks].level = p[6] - '0';
      a->n_checks++;
    }
    if (!nl) break;
    p = nl + 1;
  }
  free(r);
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

/* The top bar's fix button: start the service, or show how to give it
 * keyboard access. */
static void fix_service(vt_app *a, int waiting) {
  char exe[1024], line[1200];
  if (waiting) {
    vt_app_setup(a, 1); /* says what is missing, with a fix for each */
    return;
  }
  if (vt_self_exe(exe, sizeof(exe)) != 0) return;
  vt_path_dirname(exe);
#if defined(_WIN32)
  snprintf(line, sizeof(line), "\"%s\\vibetype.exe\" start", exe);
#else
  (void)snprintf(line, sizeof(line), "'%s/vibetype' start", exe);
#endif
  vt_platform_shell(line);
  a->next_poll = a->now + 1.5;
}

/* ---- dictionary and practice items ----------------------------------- */

static void save_progress(vt_app *a) {
  char buf[65536];
  size_t n = 0;
  int i;
  n += (size_t)snprintf(buf, sizeof(buf), "#unlocked\t%d\n#mode\t%d\t%d\n#setup\t%d\n",
                        a->unlocked, a->pmode, a->lesson, a->setup_verified);
  for (i = 0; i < VT_MAX_LESSONS && n + 100 < sizeof(buf); i++) {
    const vt_lesson_rec *r = &a->lessons[i];
    int w;
    if (!r->stars && !r->done) continue;
    w = snprintf(buf + n, sizeof(buf) - n, "#lesson\t%d\t%d\t%d\t%.0f\t%d\n", i, r->stars,
                 r->best_acc, (double)r->best_ms, r->done);
    if (w > 0) n += (size_t)w;
  }
  for (i = 0; i < a->n_items && n + 300 < sizeof(buf); i++) {
    const vt_entry *e = &a->dict.entries[a->items[i].entry];
    int w = snprintf(buf + n, sizeof(buf) - n, "%d\t%d\t%d\t%.200s\n", a->items[i].box,
                     a->items[i].attempts, a->items[i].correct, e->payload);
    if (w > 0) n += (size_t)w;
    if (a->items[i].trouble > 0 && n + 300 < sizeof(buf)) {
      w = snprintf(buf + n, sizeof(buf) - n, "#trouble\t%d\t%.200s\n", a->items[i].trouble,
                   e->payload);
      if (w > 0) n += (size_t)w;
    }
  }
  vt_write_file(a->progress_path, buf, n);
}

static void load_progress(vt_app *a) {
  char *text = vt_read_file(a->progress_path, NULL), *p;
  if (!text) return;
  for (p = text; p && *p;) {
    char *nl = strchr(p, '\n');
    int box = 0, att = 0, cor = 0, i;
    const char *q;
    if (nl) *nl = '\0';
    if (nl && nl > p && nl[-1] == '\r') nl[-1] = '\0'; /* written elsewhere with CRLF */
    if (!strncmp(p, "#unlocked\t", 10)) {
      int v = 0;
      q = p + 10;
      if (vt_read_int(&q, &v)) a->unlocked = v;
    } else if (!strncmp(p, "#trouble\t", 9)) {
      int tr = 0;
      q = p + 9;
      if (vt_read_int(&q, &tr) && *q) {
        const char *payload = q;
        for (i = 0; i < a->n_items; i++)
          if (!strncmp(a->dict.entries[a->items[i].entry].payload, payload, 200))
            a->items[i].trouble = tr < 0 ? 0 : (tr > 20 ? 20 : tr);
      }
    } else if (!strncmp(p, "#setup\t", 7)) {
      int v = 0;
      q = p + 7;
      if (vt_read_int(&q, &v)) a->setup_verified = v != 0;
    } else if (!strncmp(p, "#mode\t", 6)) {
      int m = 0, l = 0;
      q = p + 6;
      if (vt_read_int(&q, &m) && vt_read_int(&q, &l)) {
        a->pmode = m == VT_PRACTICE_LESSON ? m : VT_PRACTICE_REVIEW;
        a->lesson = l < 0 ? 0 : l;
      }
    } else if (!strncmp(p, "#lesson\t", 8)) {
      int l = -1, st = 0, acc = 0, done = 0;
      double ms = 0.0;
      q = p + 8;
      if (vt_read_int(&q, &l) && vt_read_int(&q, &st) && vt_read_int(&q, &acc) &&
          vt_read_double(&q, &ms) && vt_read_int(&q, &done) && l >= 0 && l < VT_MAX_LESSONS) {
        a->lessons[l].stars = st < 0 ? 0 : (st > 3 ? 3 : st);
        a->lessons[l].best_acc = acc;
        a->lessons[l].best_ms = (float)ms;
        a->lessons[l].done = done != 0;
      }
    } else if ((q = p, vt_read_int(&q, &box) && vt_read_int(&q, &att) &&
                           vt_read_int(&q, &cor) && *q)) {
      const char *payload = q;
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

/* Grid helpers for two-column lists (whole rows). */
static int rows_of_two(int n) { return (n + 1) / 2; }
static int row_in_twos(int i) { return i / 2; }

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
    if (a->conflict_fn) (void)snprintf(a->conflict_engine, sizeof(a->conflict_engine), "CPU (GPU failed)");
  }
  free(masks);
}

void vt_app_set_conflict_engine(vt_app *a,
                                int (*fn)(void *ctx, const vt_corpus *c, const uint64_t *masks,
                                          uint32_t n, vt_conflict *out),
                                void *ctx, const char *name) {
  a->conflict_fn = fn;
  a->conflict_ctx = ctx;
  (void)snprintf(a->conflict_engine, sizeof(a->conflict_engine), "%s", name ? name : "CPU");
  compute_conflicts(a);
}

static void clamp_unlocked(vt_app *a) {
  if (a->unlocked < VT_LESSON_SIZE) a->unlocked = VT_LESSON_SIZE;
  if (a->unlocked > a->n_items) a->unlocked = a->n_items;
}

int vt_app_lesson_unlocked(const vt_app *a) { return a->unlocked; }

/* When every chord in play is familiar (box >= 2), bring in the next few. */
static void maybe_unlock(vt_app *a) {
  int i, first = a->unlocked < 0 ? 0 : a->unlocked; /* a damaged progress file */
  size_t n = 0;
  if (a->unlocked >= a->n_items) return;
  for (i = 0; i < a->unlocked; i++)
    if (a->items[i].box < 2) return;
  a->unlocked += VT_LESSON_SIZE;
  clamp_unlocked(a);
  n = (size_t)snprintf(a->unlocked_msg, sizeof(a->unlocked_msg), "New chords:");
  for (i = first; i < a->unlocked && n + 24 < sizeof(a->unlocked_msg); i++) {
    char w[64];
    (void)snprintf(w, sizeof(w), " %.18s", a->dict.entries[a->items[i].entry].payload);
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
  a->miss_roll = 0;
  a->prompt_missed = 0;
  if (best >= 0) a->items[best].last_seen = a->now;
}

/* ---- lessons ------------------------------------------------------------ */

int vt_app_lesson_count(const vt_app *a) {
  return (a->n_items + VT_LESSON_SIZE - 1) / VT_LESSON_SIZE;
}

int vt_app_next_lesson(const vt_app *a) {
  int l, n = vt_app_lesson_count(a);
  for (l = 0; l < n; l++)
    if (!a->lessons[l].done) return l;
  return n > 0 ? n - 1 : 0;
}

/* The lesson's chords are items[first .. first+count). */
static int lesson_items(const vt_app *a, int l, int *first) {
  int f = l * VT_LESSON_SIZE, c = a->n_items - f;
  if (c > VT_LESSON_SIZE) c = VT_LESSON_SIZE;
  if (c < 0) c = 0;
  if (first) *first = f;
  return c;
}

/* Shows the round's current prompt. */
static void round_show(vt_app *a) {
  a->target = a->round[a->round_pos];
  a->target_shown = a->now;
  a->miss_reported = 0;
  a->miss_roll = 0;
  a->prompt_missed = 0;
  a->items[a->target].last_seen = a->now;
}

static int in_round(const vt_app *a) {
  return a->pmode == VT_PRACTICE_LESSON || a->pmode == VT_PRACTICE_DRILL;
}

/* Where an item is in the round's chords, or -1. */
static int round_slot(const vt_app *a, int item) {
  int i;
  for (i = 0; i < a->round_count; i++)
    if (a->round_items[i] == item) return i;
  return -1;
}

/* A round of these chords: each VT_ROUND_REPS times, shuffled, never twice
 * in a row (unless there is a single chord). */
static void start_round(vt_app *a, const int *items, int count) {
  int i, left[VT_LESSON_SIZE], total, prev = -1;
  if (count > VT_LESSON_SIZE) count = VT_LESSON_SIZE;
  if (count < 0) count = 0;
  for (i = 0; i < count; i++) {
    a->round_items[i] = items[i];
    left[i] = VT_ROUND_REPS;
  }
  a->round_count = count;
  total = count * VT_ROUND_REPS;
  a->round_n = 0;
  while (a->round_n < total) {
    int choices = 0, pick = -1, k, r = total - a->round_n;
    /* one chord with more prompts left than all the others together must
     * come now, or it would end up twice in a row */
    for (i = 0; i < count && pick < 0; i++)
      if (i != prev && left[i] * 2 > r) pick = i;
    for (i = 0; i < count && pick < 0; i++)
      if (left[i] > 0 && (i != prev || total - a->round_n == left[i])) choices++;
    k = (int)rnd(a, (unsigned)(choices > 0 ? choices : 1));
    for (i = 0; i < count && pick < 0 && choices > 0; i++)
      if (left[i] > 0 && (i != prev || total - a->round_n == left[i]) && k-- == 0) pick = i;
    if (pick < 0) break;
    left[pick]--;
    a->round[a->round_n++] = items[pick];
    prev = pick;
  }
  a->round_pos = a->round_att = a->round_ok = 0;
  a->round_ms = 0.0;
  for (i = 0; i < VT_LESSON_SIZE; i++) {
    a->round_item_ms[i] = 0.0;
    a->round_roll[i] = a->round_wrong[i] = 0;
  }
  a->round_done = a->round_stars = a->round_new_best = 0;
  a->next_target_at = 0.0;
  a->result[0] = a->unlocked_msg[0] = '\0';
  a->lesson_picker = 0;
  if (a->eng) vt_engine_flush(a->eng, NULL, NULL);
  memset(a->held, 0, sizeof(a->held));
  if (a->round_n > 0) round_show(a);
  save_progress(a);
}

void vt_app_lesson_start(vt_app *a, int l) {
  int first, count, i, items[VT_LESSON_SIZE];
  int n = vt_app_lesson_count(a);
  if (n == 0) return;
  if (l < 0) l = 0;
  if (l >= n) l = n - 1;
  count = lesson_items(a, l, &first);
  a->pmode = VT_PRACTICE_LESSON;
  a->lesson = l;
  /* Going ahead brings this lesson's chords into review as well. */
  if (a->unlocked < first + count) a->unlocked = first + count;
  clamp_unlocked(a);
  for (i = 0; i < count; i++) items[i] = first + i;
  start_round(a, items, count);
}

int vt_app_drill(vt_app *a, const int *items, int n) {
  int i, ok[VT_LESSON_SIZE], k = 0;
  for (i = 0; i < n && k < VT_LESSON_SIZE; i++)
    /* NOLINTNEXTLINE(clang-analyzer-security.ArrayBound): callers pass n <= their array size */
    if (items[i] >= 0 && items[i] < a->n_items) ok[k++] = items[i];
  if (k == 0) return 0;
  a->pmode = VT_PRACTICE_DRILL;
  start_round(a, ok, k);
  return k;
}

/* The chords you missed most lately, among those reached. */
int vt_app_drill_mistakes(vt_app *a) {
  int items[VT_LESSON_SIZE], n = 0, i, j;
  for (i = 0; i < a->unlocked && i < a->n_items; i++) {
    if (a->items[i].trouble <= 0) continue;
    /* keep the worst few, worst first */
    for (j = n; j > 0 && a->items[items[j - 1]].trouble < a->items[i].trouble; j--)
      if (j < VT_LESSON_SIZE) items[j] = items[j - 1];
    if (j < VT_LESSON_SIZE) items[j] = i;
    if (n < VT_LESSON_SIZE) n++;
  }
  return vt_app_drill(a, items, n);
}

/* Missed (keys apart or wrong) or slow: worst first. */
int vt_app_work_on(const vt_app *a, int *items) {
  int slots[VT_LESSON_SIZE], n = 0, i, j;
  double avg = a->round_ok ? a->round_ms / a->round_ok : 0.0;
  for (i = 0; i < a->round_count; i++) {
    int miss = a->round_roll[i] + a->round_wrong[i];
    int slow = a->round_item_ms[i] > 900.0 && a->round_item_ms[i] > avg * 1.5;
    if (!miss && !slow) continue;
    for (j = n; j > 0; j--) {
      int p = slots[j - 1], pm = a->round_roll[p] + a->round_wrong[p];
      if (pm > miss || (pm == miss && a->round_item_ms[p] >= a->round_item_ms[i])) break;
      slots[j] = slots[j - 1];
    }
    slots[j] = i;
    n++;
  }
  if (n > VT_WORK_ON_MAX) n = VT_WORK_ON_MAX;
  for (i = 0; i < n; i++) items[i] = a->round_items[slots[i]];
  return n;
}

void vt_app_review(vt_app *a) {
  a->pmode = VT_PRACTICE_REVIEW;
  a->round_done = 0;
  a->lesson_picker = 0;
  a->next_target_at = 0.0;
  a->result[0] = '\0';
  pick_target(a);
  save_progress(a);
}

/* The end of a round: stars, your best, and the next lesson opens when it
 * was passed (two stars: at least 90% right). */
static void round_finish(vt_app *a) {
  vt_lesson_rec *r = &a->lessons[a->lesson];
  int acc = a->round_att ? a->round_ok * 100 / a->round_att : 0;
  double avg = a->round_ok ? a->round_ms / a->round_ok : 0.0;
  int stars = 1;
  if (acc >= 90) stars = 2;
  if (acc >= 90 && avg < 800.0) stars = 3;
  a->round_stars = stars;
  if (a->pmode == VT_PRACTICE_DRILL) {
    /* a drill is not a lesson: nothing to record but the chords' own progress */
    a->round_new_best = 0;
    a->round_done = 1;
    a->target = -1;
    if (a->eng) vt_engine_flush(a->eng, NULL, NULL);
    memset(a->held, 0, sizeof(a->held));
    a->result[0] = '\0';
    save_progress(a);
    return;
  }
  /* better than before (a first result is not a "best" yet) */
  a->round_new_best = r->stars > 0 && (stars > r->stars || acc > r->best_acc ||
                                       (a->round_ok && avg < (double)r->best_ms));
  if (stars > r->stars) r->stars = stars;
  if (acc > r->best_acc) r->best_acc = acc;
  if (a->round_ok && (r->best_ms <= 0.0f || avg < (double)r->best_ms)) r->best_ms = (float)avg;
  if (stars >= 2) {
    int first, count = lesson_items(a, a->lesson + 1, &first);
    r->done = 1;
    if (count > 0 && a->unlocked < first + count) a->unlocked = first + count;
    clamp_unlocked(a);
  }
  a->round_done = 1;
  a->target = -1;
  if (a->eng) vt_engine_flush(a->eng, NULL, NULL);
  memset(a->held, 0, sizeof(a->held));
  a->result[0] = '\0';
  save_progress(a);
}

/* After a right answer: the next prompt (lesson) or the next chord due. */
static void next_prompt(vt_app *a) {
  if (!in_round(a)) {
    pick_target(a);
    return;
  }
  if (a->round_done) return;
  a->round_pos++;
  if (a->round_pos >= a->round_n) round_finish(a);
  else round_show(a);
}

static void build_chord_words(vt_app *a);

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
  a->pmode = VT_PRACTICE_REVIEW;
  a->lesson = 0;
  memset(a->lessons, 0, sizeof(a->lessons));
  load_progress(a);
  clamp_unlocked(a);
  compute_conflicts(a);
  a->target = -1;
  a->round_done = 0;
  pick_target(a);
  if (a->pmode == VT_PRACTICE_LESSON && a->n_items > 0) vt_app_lesson_start(a, a->lesson);
  else if (a->pmode == VT_PRACTICE_DRILL) a->pmode = VT_PRACTICE_REVIEW; /* its chords may be gone */
  vt_app_suggest(a); /* a word that has a chord now is no longer suggested */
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
  {
    const vt_settings *st = &a->dict.settings;
    a->tt_mode = st->speed_mode;
    a->tt_time = (int)st->speed_time;
    a->tt_count = (int)st->speed_count;
    a->tt_quote = st->speed_quote;
    a->tt_list = st->speed_list;
    a->tt_punct = st->speed_punctuation;
    a->tt_numbers = st->speed_numbers;
    a->tt_caret = st->speed_caret;
    a->tt_live = st->speed_live;
  }
  build_chord_words(a);
  (void)snprintf(a->set_layout, sizeof(a->set_layout), "%s", a->dict.settings.keyboard_layout);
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

/* Single words your text chords type: the chords mode practises these. */
static void build_chord_words(vt_app *a) {
  size_t i, need = 0, n = 0;
  char *p;
  free(a->chord_word_store);
  free((void *)a->chord_words);
  a->chord_word_store = NULL;
  a->chord_words = NULL;
  a->n_chord_words = 0;
  for (i = 0; i < a->dict.n_entries; i++) need += strlen(a->dict.entries[i].payload) + 1;
  a->chord_word_store = (char *)malloc(need + 1);
  a->chord_words = (const char **)malloc(sizeof(char *) * (a->dict.n_entries + 1));
  if (!a->chord_word_store || !a->chord_words) return;
  p = a->chord_word_store;
  for (i = 0; i < a->dict.n_entries; i++) {
    const vt_entry *e = &a->dict.entries[i];
    const char *w = e->payload;
    size_t k, l = strlen(w);
    int ok = e->kind == VT_ENTRY_CHORD && e->action == VT_ACTION_TEXT && l > 0 && l < 30;
    for (k = 0; ok && k < l; k++)
      if (!((w[k] >= 'a' && w[k] <= 'z') || (w[k] >= 'A' && w[k] <= 'Z') || w[k] == '\'')) ok = 0;
    if (!ok) continue;
    memcpy(p, w, l + 1);
    a->chord_words[n++] = p;
    p += l + 1;
  }
  a->n_chord_words = n;
  a->tt.opt.chord_words = a->chord_words;
  a->tt.opt.n_chord_words = n;
}

static int has_chord_word(const vt_app *a, const char *w) {
  size_t i;
  for (i = 0; i < a->n_chord_words; i++)
    if (!strcmp(a->chord_words[i], w)) return 1;
  return 0;
}

/* Starts the next speed test with the chosen options; same: the same text
 * again. */
static void tt_new(vt_app *a, int same) {
  vt_tt_options o;
  a->n_chord_len = 0;
  a->speed_saved = 0;
  a->tt_done_at = 0.0;
  if (same && a->tt.w && a->tt.n > 0) {
    vt_tt_restart(&a->tt);
    return;
  }
  memset(&o, 0, sizeof(o));
  o.mode = a->tt_mode;
  o.length = a->tt_mode == VT_TT_TIME ? a->tt_time : a->tt_mode == VT_TT_QUOTE ? a->tt_quote
                                                                                : a->tt_count;
  o.punctuation = a->tt_punct;
  o.numbers = a->tt_numbers;
  o.list = a->tt_list;
  o.seed = rnd(a, 0x7FFFFFFFu) + 1u;
  o.custom = a->tt_custom;
  o.chord_words = a->chord_words;
  o.n_chord_words = a->n_chord_words;
  if (vt_tt_start(&a->tt, &o) != 0) {
    flash(a, 0,
          a->tt_mode == VT_TT_CHORDS ? "No single-word chords yet: add some on the Chords page"
                                     : "Type or paste your text above first");
    o.mode = VT_TT_WORDS;
    o.length = 25;
    vt_tt_start(&a->tt, &o);
  }
}

int vt_app_speed_custom(vt_app *a, const char *text) {
  vt_tt_options o;
  memset(&o, 0, sizeof(o));
  o.mode = VT_TT_CUSTOM;
  o.custom = text;
  o.seed = 1;
  a->n_chord_len = 0;
  a->speed_saved = 0;
  a->tt_done_at = 0.0;
  return vt_tt_start(&a->tt, &o);
}

/* The words you got wrong, a few times over, as a test of their own. */
static void practise_mistakes(vt_app *a) {
  char m[1024], text[2048];
  size_t n = 0, ml = vt_tt_mistakes(&a->tt, m, sizeof(m));
  if (ml == 0) return;
  text[0] = '\0';
  while (n + ml + 2 < sizeof(text) && n < 300) {
    if (n) text[n++] = ' ';
    memcpy(text + n, m, ml + 1);
    n += ml;
  }
  vt_app_speed_custom(a, text);
}

/* Saves one speed test setting in the chord file. */
static void tt_setting(vt_app *a, const char *key, const char *value) {
  char err[512];
  vt_cfg_set_setting(a->config_path, key, value, err, sizeof(err));
}

void vt_app_init(vt_app *a, const char *config_path, const char *socket_path) {
  int c;
  memset(a, 0, sizeof(*a));
  ui_theme_dark(&a->ui.th);
  (void)snprintf(a->config_path, sizeof(a->config_path), "%s", config_path);
  (void)snprintf(a->socket_path, sizeof(a->socket_path), "%s", socket_path);
  (void)snprintf(a->progress_path, sizeof(a->progress_path), "%s", config_path);
  vt_path_dirname(a->progress_path);
  {
    size_t n = strlen(a->progress_path);
    (void)snprintf(a->progress_path + n, sizeof(a->progress_path) - n, "%s", VT_PROGRESS_FILE);
  }
  {
    size_t n;
    (void)snprintf(a->stats_path, sizeof(a->stats_path), "%s", a->progress_path);
    vt_path_dirname(a->stats_path);
    (void)snprintf(a->speed_path, sizeof(a->speed_path), "%s", a->stats_path);
    n = strlen(a->stats_path);
    (void)snprintf(a->stats_path + n, sizeof(a->stats_path) - n, "%s", VT_STATS_FILE);
    n = strlen(a->speed_path);
    (void)snprintf(a->speed_path + n, sizeof(a->speed_path) - n, "%s", VT_SPEED_FILE);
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
  (void)snprintf(a->conflict_engine, sizeof(a->conflict_engine), "CPU");
  vt_ensure_config(a->config_path);
  export_dir_default(a->export_dir, sizeof(a->export_dir));
  load_dict(a);
  tt_new(a, 0);
  a->focused = 1;
  a->last_frame_screen = -1;
  (void)snprintf(a->state, sizeof(a->state), "offline");
}

void vt_app_shutdown(vt_app *a) {
  want_pause(a, 0);
  if (a->n_items) save_progress(a);
  if (a->eng) vt_engine_destroy(a->eng);
  vt_dict_free(&a->dict);
  vt_corpus_free(&a->corpus);
  vt_stats_free(&a->stats);
  free(a->conflicts);
  vt_tt_free(&a->tt);
  free(a->chord_word_store);
  free((void *)a->chord_words);
  free(a->import_cmds);
  free(a->undo_before);
  free(a->undo_after);
  a->undo_before = a->undo_after = NULL;
}

/* A panel over the page: the page takes no input and is hidden. */
static int panel_up(const vt_app *a) {
  return a->palette_open || a->setup_open || a->import_open || a->menu_open ||
         a->shortcuts_open || a->about_open ||
         (a->screen == VT_SCREEN_PRACTICE && a->lesson_picker);
}

int vt_app_captures_keys(const vt_app *a) {
  /* recording a chord takes every key; the palette and text fields (the
   * speed test's custom text) take typing when they have it, and so does a
   * control the keyboard moved to (Shift+Tab; Esc goes back) */
  if (a->recording) return 1;
  if (a->ui.focus && a->ui.focus_visible) return 0;
  if (panel_up(a)) return 0;
  return a->screen == VT_SCREEN_PRACTICE || (a->screen == VT_SCREEN_SPEED && !a->ui.focus);
}

void vt_app_focus(vt_app *a, int focused) {
  if (focused && !a->focused) a->target_shown = a->now; /* back from elsewhere */
  a->focused = focused;
  want_pause(a, focused && vt_app_captures_keys(a));
}

/* ---- practice / speed engine output --------------------------------- */

/* When a test ends: remember when (the chart draws in) and save it. */
static void tt_check_done(vt_app *a) {
  if (!a->tt.done || a->tt_done_at > 0.0) return;
  a->tt_done_at = a->now;
  if (!a->speed_saved && a->dict.settings.stats_enabled) {
    vt_tt_result r = vt_tt_result_of(&a->tt, a->now);
    vt_speed_result sr;
    sr.when = time(NULL);
    sr.wpm = r.wpm;
    sr.accuracy = r.accuracy;
    sr.chords = r.chord_words;
    vt_speed_append(a->speed_path, &sr);
    a->speed_saved = 1;
  }
}

static int held_key(const vt_app *a, uint8_t k) {
  return vt_keyset_has((const vt_keyset *)(const void *)a->held, k);
}

/* A key in the speed test (after the chord engine let it through). */
static void speed_key(vt_app *a, uint8_t key) {
  int ctrl = held_key(a, VT_KEY_LCTRL) || held_key(a, VT_KEY_RCTRL);
  int alt = held_key(a, VT_KEY_LALT) || held_key(a, VT_KEY_RALT);
  uint8_t ch;
  if (key == VT_KEY_TAB) { /* a new test, any time */
    tt_new(a, 0);
    return;
  }
  if (key == VT_KEY_ESCAPE) { /* the same text again */
    tt_new(a, 1);
    return;
  }
  if (a->tt.done) {
    if (key == VT_KEY_ENTER) tt_new(a, 0);
    else if (key == (uint8_t)(VT_KEY_A + ('p' - 'a')) && ctrl && a->shift) practise_mistakes(a);
    return;
  }
  if (key == VT_KEY_ENTER) {
    if (a->tt.opt.mode == VT_TT_ZEN && a->shift) {
      vt_tt_finish(&a->tt, a->now);
      tt_check_done(a);
    }
    return;
  }
  if (key == VT_KEY_BACKSPACE) {
    vt_tt_backspace(&a->tt, ctrl || alt, a->now);
    a->n_chord_len = 0;
    return;
  }
  ch = a->char_of[key][a->shift ? 1 : 0];
  if (ch && !ctrl) {
    vt_tt_char(&a->tt, (char)ch, a->now, 0);
    a->n_chord_len = 0;
    tt_check_done(a);
  }
}

static void one_line(const char *s, char *out, size_t cap);

/* "T", ";" or "space": a key as the messages name it. */
static const char *key_label(uint8_t k, char buf[16]) {
  const char *n = vt_key_name(k);
  size_t i;
  if (!n) return "?";
  for (i = 0; n[i] && i < 15; i++) buf[i] = (n[i] >= 'a' && n[i] <= 'z' && !n[1]) ? (char)(n[i] - 32) : n[i];
  buf[i] = '\0';
  return buf;
}

/* "T, H and E" for the keys in s (at most a few). */
static void keys_list(const vt_keyset *s, char *out, size_t cap) {
  int k, n = 0, total = (int)vt_keyset_count(s);
  size_t len = 0;
  out[0] = '\0';
  for (k = 0; k < 256 && len + 20 < cap; k++) {
    char b[16];
    if (!vt_keyset_has(s, (uint8_t)k)) continue;
    n++;
    len += (size_t)snprintf(out + len, cap - len, "%s%s",
                            n == 1 ? "" : (n == total ? " and " : ", "), key_label((uint8_t)k, b));
  }
}

static void trouble_add(vt_practice_item *t, int d) {
  t->trouble += d;
  if (t->trouble < 0) t->trouble = 0;
  if (t->trouble > 20) t->trouble = 20;
}

/* The target's keys were pressed but not as a chord: say which came late,
 * by how much, against the chord's window. Updated as more keys come. */
static void roll_feedback(vt_app *a) {
  const vt_entry *e;
  vt_keyset late;
  double first = 0.0, last = 0.0;
  int k, n = 0, kf = -1, kl = -1;
  unsigned win;
  if (a->target < 0) return;
  e = &a->dict.entries[a->items[a->target].entry];
  win = e->window_ms ? e->window_ms : a->dict.settings.window_ms;
  vt_keyset_clear(&late);
  for (k = 0; k < 256; k++) {
    double t = a->down_t[k];
    if (!vt_keyset_has(&e->keys, (uint8_t)k)) continue;
    if (t <= 0.0 || t < a->target_shown || a->now - t > 1.5) {
      vt_keyset_add(&late, (uint8_t)k); /* not pressed (yet) */
      continue;
    }
    if (n == 0 || t < first) {
      first = t;
      kf = k;
    }
    if (n == 0 || t > last) {
      last = t;
      kl = k;
    }
    n++;
  }
  memset(a->ui.mark_bad, 0, sizeof(a->ui.mark_bad));
  if (n >= 2 && kl != kf && (last - first) * 1000.0 > (double)win) {
    char b1[16], b2[16];
    vt_keyset_add(&late, (uint8_t)kl);
    (void)snprintf(a->result, sizeof(a->result), "Too far apart: %s came %.0f ms after %s (needs under %u ms)",
             key_label((uint8_t)kl, b1), (last - first) * 1000.0, key_label((uint8_t)kf, b2), win);
  } else if (n >= 2 && vt_keyset_is_empty(&late)) {
    (void)snprintf(a->result, sizeof(a->result), "Hold the keys down together a moment longer");
  } else {
    (void)snprintf(a->result, sizeof(a->result), "Not a chord: press the keys together");
  }
  memcpy(a->ui.mark_late, late.w, sizeof(a->ui.mark_late));
  a->ui.mark_t = a->now;
  a->result_ok = 0;
  a->result_time = a->now;
}

static void practice_result(vt_app *a, uint32_t entry) {
  vt_practice_item *t;
  int slot;
  if (a->target < 0) return;
  t = &a->items[a->target];
  slot = in_round(a) ? round_slot(a, a->target) : -1;
  t->attempts++;
  a->total_attempts++;
  memset(a->ui.mark_bad, 0, sizeof(a->ui.mark_bad));
  memset(a->ui.mark_late, 0, sizeof(a->ui.mark_late));
  if (entry == t->entry) {
    /* From the word appearing to the chord's last key going down: holding
     * and releasing the keys does not count. */
    double ms = (a->last_down - a->target_shown) * 1000.0;
    double avg = a->total_correct >= 5 ? a->total_ms / a->total_correct : 0.0;
    if (ms < 0.0) ms = 0.0;
    t->correct++;
    if (t->box < 4) t->box++;
    a->streak++;
    if (a->streak > a->best_streak) a->best_streak = a->streak;
    a->total_correct++;
    a->total_ms += ms;
    if (avg > 0.0 && ms > 900.0 && ms > avg * 2.0) {
      (void)snprintf(a->result, sizeof(a->result), "Correct  %.0f ms: slow for you (average %.0f ms)",
               ms, avg);
      a->result_ok = 2;
      trouble_add(t, 1);
    } else {
      (void)snprintf(a->result, sizeof(a->result), "Correct  %.0f ms", ms);
      a->result_ok = 1;
      if (!a->prompt_missed) trouble_add(t, -1);
    }
    /* the keys flash and ripple */
    memcpy(a->ui.burst, a->dict.entries[entry].keys.w, sizeof(a->ui.burst));
    a->ui.burst_t = a->now;
    a->next_target_at = a->now + 0.45;
    if (in_round(a)) {
      a->round_att++;
      a->round_ok++;
      a->round_ms += ms;
      if (slot >= 0 && ms > a->round_item_ms[slot]) a->round_item_ms[slot] = ms;
    } else {
      maybe_unlock(a);
    }
  } else {
    /* another chord: which keys were extra and which were missing */
    const vt_keyset *want = &a->dict.entries[t->entry].keys, *got = &a->dict.entries[entry].keys;
    vt_keyset extra = *got, missing = *want;
    char ex[96], mi[96], word[64];
    int k;
    for (k = 0; k < 256; k++) {
      if (vt_keyset_has(want, (uint8_t)k)) vt_keyset_remove(&extra, (uint8_t)k);
      if (vt_keyset_has(got, (uint8_t)k)) vt_keyset_remove(&missing, (uint8_t)k);
    }
    keys_list(&extra, ex, sizeof(ex));
    keys_list(&missing, mi, sizeof(mi));
    one_line(a->dict.entries[entry].payload, word, sizeof(word));
    if (ex[0] && mi[0])
      (void)snprintf(a->result, sizeof(a->result), "That chord types \"%.40s\": you added %s, missed %s",
               word, ex, mi);
    else if (ex[0])
      (void)snprintf(a->result, sizeof(a->result), "That chord types \"%.40s\": you added %s", word, ex);
    else if (mi[0])
      (void)snprintf(a->result, sizeof(a->result), "That chord types \"%.40s\": you missed %s", word,
               mi);
    else
      (void)snprintf(a->result, sizeof(a->result), "That chord types \"%.60s\"", word);
    memcpy(a->ui.mark_bad, extra.w, sizeof(a->ui.mark_bad));
    memcpy(a->ui.mark_late, missing.w, sizeof(a->ui.mark_late));
    a->ui.mark_t = a->now;
    if (in_round(a)) {
      a->round_att++;
      if (slot >= 0) a->round_wrong[slot]++;
    }
    t->box = 0;
    trouble_add(t, 2);
    a->prompt_missed = 1;
    a->streak = 0;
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
      speed_key(a, o->ev.key);
    } else if (a->screen == VT_SCREEN_PRACTICE && a->target >= 0 && !a->miss_reported) {
      const vt_entry *t = &a->dict.entries[a->items[a->target].entry];
      if (vt_keyset_has(&t->keys, o->ev.key)) {
        int slot = in_round(a) ? round_slot(a, a->target) : -1;
        a->miss_reported = 1;
        a->miss_roll = 1;
        a->prompt_missed = 1;
        trouble_add(&a->items[a->target], 2);
        if (slot >= 0) a->round_roll[slot]++;
        roll_feedback(a);
      }
    }
  } else if (o->kind == VT_OUT_FIRE) {
    const vt_entry *e = &a->dict.entries[o->entry];
    if (a->screen == VT_SCREEN_PRACTICE) {
      practice_result(a, o->entry);
    } else if (a->screen == VT_SCREEN_SPEED && e->action == VT_ACTION_TEXT && !a->tt.done) {
      vt_expand_ctx ctx;
      vt_expansion ex;
      memset(&ctx, 0, sizeof(ctx));
      ctx.capitalize = a->dict.settings.auto_capitalize && (o->flags & VT_FIRE_SHIFT);
      ctx.auto_space = 1;
      if (vt_expand(e->payload, &ctx, &ex) == 0) {
        vt_tt_chord(&a->tt, ex.text, a->now);
        a->tt_burst_t = a->now; /* a glow where the word landed */
        if (a->n_chord_len < 64) a->chord_len[a->n_chord_len++] = ex.len;
        tt_check_done(a);
        vt_expansion_free(&ex);
      }
    }
  } else if (o->kind == VT_OUT_UNDO && a->screen == VT_SCREEN_SPEED) {
    if (a->n_chord_len > 0) vt_tt_unchord(&a->tt, a->chord_len[--a->n_chord_len]);
  }
}

/* ---- chord recorder ---------------------------------------------------- */

/* Typing risk of the keys in the Add a chord form, worked out again when
 * they change (one chord against the word list: instant on the CPU). */
static void form_risk(vt_app *a) {
  vt_keyset ks;
  if (!strcmp(a->f_risk_keys, a->f_keys)) return;
  (void)snprintf(a->f_risk_keys, sizeof(a->f_risk_keys), "%s", a->f_keys);
  a->f_risk = -1;
  a->f_risk_example = -1;
  if (a->f_sequence || !a->f_keys[0] || a->corpus.n == 0) return;
  if (vt_parse_chord_keys(a->f_keys, &ks) < 1) return; /* returns how many keys */
  {
    uint64_t m = vt_chord_mask64(&ks);
    vt_conflict cf;
    vt_conflict_cpu(&a->corpus, &m, 1, &cf);
    a->f_risk = vt_conflict_level(cf.score);
    a->f_risk_example = cf.example;
  }
}


/* A key as chords are written: its symbol where it has one (";"), else its
 * name ("space"). */
static const char *rec_key_name(const vt_app *a, uint8_t k, char buf[2]) {
  uint8_t ch = a->char_of[k][0];
  if (ch > ' ' && ch < 127 && ch != '+') {
    buf[0] = (char)ch;
    buf[1] = '\0';
    return buf;
  }
  return vt_key_name(k) ? vt_key_name(k) : "?";
}

static void rec_text(vt_app *a) {
  size_t n = 0;
  int i;
  a->f_keys[0] = '\0';
  for (i = 0; i < a->n_rec && n + 16 < sizeof(a->f_keys); i++) {
    char b[2];
    n += (size_t)snprintf(a->f_keys + n, sizeof(a->f_keys) - n, "%s%s",
                          i ? (a->f_sequence ? " " : "+") : "", rec_key_name(a, a->rec_order[i], b));
  }
}

void vt_app_record(vt_app *a) {
  a->recording = 1;
  memset(a->rec_held, 0, sizeof(a->rec_held));
  memset(a->rec_set, 0, sizeof(a->rec_set));
  a->n_rec = 0;
  a->f_keys[0] = '\0';
  a->ui.focus = 0;
  want_pause(a, 1); /* your chords must not fire while you press them here */
}

static void rec_finish(vt_app *a, int keep) {
  a->recording = 0;
  if (!keep) a->f_keys[0] = '\0';
  want_pause(a, a->focused && vt_app_captures_keys(a));
}

/* Keys while recording: a chord is done when every key is up again; a
 * sequence when Enter is pressed. Escape gives up. */
static void record_key(vt_app *a, uint8_t hid, int down) {
  vt_keyset *held = (vt_keyset *)(void *)a->rec_held, *set = (vt_keyset *)(void *)a->rec_set;
  if (down && hid == VT_KEY_ESCAPE) {
    rec_finish(a, 0);
    return;
  }
  if (a->f_sequence) {
    if (!down) return;
    if (hid == VT_KEY_ENTER) {
      rec_finish(a, a->n_rec > 1);
      return;
    }
    if (a->n_rec < 16) a->rec_order[a->n_rec++] = hid;
    vt_keyset_add(set, hid);
    rec_text(a);
    return;
  }
  if (down) {
    if (!vt_keyset_has(set, hid) && a->n_rec < 16) a->rec_order[a->n_rec++] = hid;
    vt_keyset_add(held, hid);
    vt_keyset_add(set, hid);
    rec_text(a);
  } else {
    vt_keyset_remove(held, hid);
    if (vt_keyset_is_empty(held) && a->n_rec > 0) rec_finish(a, 1);
  }
}

/* Results card actions. */
static void results_repeat(vt_app *a) {
  if (a->pmode == VT_PRACTICE_DRILL) {
    int items[VT_LESSON_SIZE], n = a->round_count, i;
    for (i = 0; i < n; i++) items[i] = a->round_items[i];
    vt_app_drill(a, items, n);
  } else {
    vt_app_lesson_start(a, a->lesson);
  }
}

static int results_drill(vt_app *a) {
  int items[VT_WORK_ON_MAX], n = vt_app_work_on(a, items);
  return n > 0 ? vt_app_drill(a, items, n) : 0;
}

void vt_app_key(vt_app *a, uint8_t hid, int down, double t) {
  vt_key_event ev;
  if (a->recording && hid != 0) {
    a->now = t;
    record_key(a, hid, down);
    return;
  }
  if (!vt_app_captures_keys(a) || !a->eng || hid == 0) return;
  a->now = t;
  if (a->screen == VT_SCREEN_PRACTICE && in_round(a) && a->round_done) {
    /* The results card: Tab repeats, D drills the misses, Enter goes on,
     * Escape back to review. */
    if (!down) return;
    if (hid == VT_KEY_TAB) results_repeat(a);
    else if (hid == VT_KEY_D) results_drill(a);
    else if (hid == VT_KEY_ENTER) {
      if (a->pmode == VT_PRACTICE_LESSON && a->lesson + 1 < vt_app_lesson_count(a))
        vt_app_lesson_start(a, a->lesson + 1);
      else vt_app_review(a);
    } else if (hid == VT_KEY_ESCAPE) vt_app_review(a);
    return;
  }
  if (down) {
    a->last_down = t;
    a->down_t[hid] = t;
  }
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
  /* keys pressed apart: the message follows the keys still coming */
  if (down && a->screen == VT_SCREEN_PRACTICE && a->miss_roll && a->target >= 0 &&
      t - a->result_time < 1.5)
    roll_feedback(a);
}

void vt_app_settle(vt_app *a) {
  a->animating = 0;
  a->last_screen = a->screen;
  a->page_since = -1e9;
  a->ui.snap = 1;
}

float vt_app_transparency(const vt_app *a) {
  return a->see_through ? a->transparency / 100.0f : 0.0f;
}

float vt_ui_zoom(float w, float h) {
  float z = w / VT_UI_ZOOM_REF_W;
  if (h / VT_UI_ZOOM_REF_H < z) z = h / VT_UI_ZOOM_REF_H;
  z = floorf(z / VT_UI_ZOOM_STEP + 1e-3f) * VT_UI_ZOOM_STEP;
  if (!(z >= VT_UI_ZOOM_MIN)) z = VT_UI_ZOOM_MIN; /* also catches NaN */
  if (z > VT_UI_ZOOM_MAX) z = VT_UI_ZOOM_MAX;
  return z;
}

float vt_app_glass_floor(const vt_app *a) {
  /* Glass on a solid window is drawn at full strength; the more
   * transparent the window, the more the desktop behind comes through the
   * glass too (a fifth of its strength at 100%). */
  return 1.0f - 0.8f * vt_app_transparency(a);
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
  if (a->undo_until > a->now && a->undo_until < w) w = a->undo_until;
  if (a->ui.focus && a->now + 0.5 < w) w = a->now + 0.5; /* caret blink */
  if (a->animating) w = a->now + 1.0 / 120.0;
  if (a->screen == VT_SCREEN_SPEED && a->tt.started && !a->tt.done && a->now + 1.0 / 30.0 < w)
    w = a->now + 1.0 / 30.0; /* the clock, live WPM, focus mode */
  return w;
}

/* ---- drawing helpers -------------------------------------------------- */

static void card(vt_app *a, float x, float y, float w, float h) {
  /* a Harc lens: its shadow, then the glass and its rim */
  ui_lens_shadow(&a->ui, x, y, w, h, VT_R, 1.0f);
  cv_glass(a->ui.cv, x, y, w, h, VT_R, a->ui.th.glass);
}

/* A section with no card: nothing is drawn, space and the heading set it
 * apart (Harc: space replaces borders and dividers). */
static void section(vt_app *a, float x, float y, float w, float h) {
  (void)a;
  (void)x;
  (void)y;
  (void)w;
  (void)h;
}

/* A Harc overlay (panel, sheet, toast): one lens over the page, with the
 * overlay tint and a near-solid fill so its text reads over anything. With
 * scrim the page behind is dimmed too (it takes no clicks). */
static void overlay(vt_app *a, float w, float h, float x, float y, float pw, float ph, int scrim) {
  vt_canvas *cv = a->ui.cv;
  if (scrim) cv_rect(cv, 0.0f, 0.0f, w, h, 0.0f, ui_fade(HARC_MATERIAL_LENS_OVERLAY_TINT, 0.7f));
  ui_lens_shadow(&a->ui, x, y, pw, ph, VT_R, 1.0f);
  cv_glass(cv, x, y, pw, ph, VT_R, HARC_MATERIAL_LENS_OVERLAY_TINT);
  cv_rect(cv, x, y, pw, ph, VT_R, ui_fade(a->ui.th.panel2, 0.95f));
  cv_rim(cv, x, y, pw, ph, VT_R, HARC_MATERIAL_RIM_EDGE);
  a->ui.flat = 1; /* what follows is on the panel (overlays come last in a frame) */
}

/* Where something beside a card heading starts: 16 px after the heading. */
static float after_heading(vt_app *a, float x, const char *heading) {
  return x + vt_text_width(a->ui.cv->fonts, VT_FONT_HEAD, heading) + 16.0f;
}

static void label(vt_app *a, int font, float x, float y, const char *s, uint32_t c) {
  cv_text(a->ui.cv, font, x, y, s, c);
  ui_text_node(&a->ui, font, x, y, s); /* screen readers read it too */
}

static void keys_text(const vt_entry *e, char *out, size_t cap) {
  int k, first = 1;
  size_t n = 0;
  out[0] = '\0';
  if (e->keys_spec) { /* as the user wrote it */
    (void)snprintf(out, cap, "%s", e->keys_spec);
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

/* ---- import, export and undo ------------------------------------------ */

static void undo_clear(vt_app *a) {
  free(a->undo_before);
  free(a->undo_after);
  a->undo_before = a->undo_after = NULL;
  a->undo_until = 0.0;
  a->undo_msg[0] = '\0';
}

/* After a change to the chord file: `before` (taken over) is what it was.
 * Undo puts it back while the file is still as the change left it. */
static void undo_arm(vt_app *a, char *before, const char *msg) {
  undo_clear(a);
  a->undo_after = vt_read_file(a->config_path, NULL);
  if (!a->undo_after) {
    free(before);
    return;
  }
  a->undo_before = before;
  (void)snprintf(a->undo_msg, sizeof(a->undo_msg), "%.150s", msg);
  a->undo_until = a->now + 10.0;
  a->flash[0] = '\0'; /* the undo bar says it */
}

int vt_app_undo(vt_app *a) {
  char *cur;
  if (!a->undo_before || a->now >= a->undo_until) return -1;
  cur = vt_read_file(a->config_path, NULL);
  if (!cur || strcmp(cur, a->undo_after) != 0) {
    free(cur);
    undo_clear(a);
    flash(a, 0, "Not undone: the chord file changed since");
    return -1;
  }
  free(cur);
  if (vt_write_file(a->config_path, a->undo_before, strlen(a->undo_before)) != 0) {
    undo_clear(a);
    flash(a, 0, "Not undone: cannot write the chord file");
    return -1;
  }
  undo_clear(a);
  service_cmd(a, "reload");
  load_dict(a);
  flash(a, 1, "Undone");
  return 0;
}

static const char *file_part(const char *p) {
  const char *b = p, *s;
  for (s = p; *s; s++)
    if (*s == '/' || *s == '\\') b = s + 1;
  return b;
}

static void import_cmds_clear(vt_app *a) {
  free(a->import_cmds);
  a->import_cmds = NULL;
  a->n_import_cmds = 0;
  a->import_cmds_path[0] = '\0';
}

static int import_file(vt_app *a, const char *path, int allow) {
  vt_import_result r;
  char err[600], msg[400], more[200], *before;
  size_t n = 0;
  vt_ensure_config(a->config_path);
  before = vt_read_file(a->config_path, NULL);
  a->screen = VT_SCREEN_CHORDS;
  if (!before || vt_cfg_import(a->config_path, path, VT_FORMAT_AUTO, VT_IMPORT_LIMIT,
                               allow ? VT_IMPORT_ALLOW_COMMANDS : 0u, &r, err, sizeof(err)) != 0) {
    if (!before) (void)snprintf(err, sizeof(err), "cannot read %.500s", a->config_path);
    free(before);
    (void)snprintf(msg, sizeof(msg), "Not imported: %.300s", err);
    flash(a, 0, msg);
    return -1;
  }
  import_cmds_clear(a);
  a->import_open = 0;
  a->ui.focus = 0;
  if (r.commands && r.command_list) {
    /* left out: shown in the import panel for you to decide */
    a->import_cmds = r.command_list;
    a->n_import_cmds = r.commands;
    r.command_list = NULL;
    (void)snprintf(a->import_cmds_path, sizeof(a->import_cmds_path), "%s", path);
    a->import_open = 1;
  }
  vt_import_result_free(&r);
  more[0] = '\0';
  if (r.existing)
    n += (size_t)snprintf(more + n, sizeof(more) - n, "%zu already yours", r.existing);
  if (r.bad && n < sizeof(more))
    n += (size_t)snprintf(more + n, sizeof(more) - n, "%s%zu could not be used", n ? ", " : "",
                          r.bad);
  if (r.over && n < sizeof(more))
    (void)snprintf(more + n, sizeof(more) - n, "%s%zu over the limit of %d", n ? ", " : "", r.over,
             VT_IMPORT_LIMIT);
  if (r.added == 0) {
    free(before);
    if (!a->import_cmds) {
      (void)snprintf(msg, sizeof(msg), "Nothing new in %.120s%s%s%s", file_part(path),
               more[0] ? " (" : "", more, more[0] ? ")" : "");
      flash(a, 0, msg);
    }
    return 0;
  }
  (void)snprintf(msg, sizeof(msg), "Imported %zu chord%s from %.60s", r.added, r.added == 1 ? "" : "s",
           file_part(path));
  undo_arm(a, before, msg);
  if (more[0]) {
    (void)snprintf(msg, sizeof(msg), "Skipped: %s", more);
    flash(a, 1, msg);
  }
  service_cmd(a, "reload");
  load_dict(a);
  return (int)r.added;
}

int vt_app_import(vt_app *a, const char *path) { return import_file(a, path, 0); }

int vt_app_import_commands(vt_app *a) {
  char path[1024];
  if (!a->import_cmds) return -1;
  (void)snprintf(path, sizeof(path), "%s", a->import_cmds_path);
  import_cmds_clear(a);
  return import_file(a, path, 1);
}

/* Closes the panel that shows chords that run things: they stay out. */
static void import_cmds_leave_out(vt_app *a) {
  import_cmds_clear(a);
  a->import_open = 0;
  a->ui.focus = 0;
  if (a->undo_before) a->undo_until = a->now + 10.0; /* Undo was hidden meanwhile */
}

void vt_app_drop(vt_app *a, const char *path) {
  a->palette_open = 0;
  vt_app_setup(a, 0);
  if (a->recording) rec_finish(a, 0);
  vt_app_import(a, path);
}

int vt_app_export(vt_app *a, int csv, char *out, size_t cap) {
  char path[1200], err[600], msg[1400];
  const char *ext = csv ? "csv" : "toml";
#if defined(_WIN32)
  const char *sep = "\\";
#else
  const char *sep = "/";
#endif
  size_t n = 0;
  int i;
  (void)snprintf(path, sizeof(path), "%s%svibetype-chords.%s", a->export_dir, sep, ext);
  for (i = 2; vt_file_exists(path) && i < 1000; i++) /* never over an earlier one */
    (void)snprintf(path, sizeof(path), "%s%svibetype-chords-%d.%s", a->export_dir, sep, i, ext);
  if (vt_cfg_export(a->config_path, path, csv ? VT_FORMAT_CSV : VT_FORMAT_TOML, &n, err,
                    sizeof(err)) != 0) {
    (void)snprintf(msg, sizeof(msg), "Not exported: %.300s", err);
    flash(a, 0, msg);
    return -1;
  }
  (void)snprintf(msg, sizeof(msg), "Exported %zu chord%s to %s", n, n == 1 ? "" : "s", path);
  flash(a, 1, msg);
  if (out) (void)snprintf(out, cap, "%s", path);
  return 0;
}

static void import_open(vt_app *a) {
  if (a->recording) rec_finish(a, 0);
  import_cmds_clear(a);
  a->import_open = 1;
  a->ui.focus = ui_id("import_path", 0);
}

/* A path as typed or pasted: no quotes around it, ~ for the home folder. */
static void clean_path(const char *in, char *out, size_t cap) {
  size_t n;
  const char *home;
  while (*in == ' ') in++;
  n = strlen(in);
  while (n && (in[n - 1] == ' ' || in[n - 1] == '\n' || in[n - 1] == '\r')) n--;
  if (n >= 2 && ((in[0] == '"' && in[n - 1] == '"') || (in[0] == '\'' && in[n - 1] == '\''))) {
    in++;
    n -= 2;
  }
#if defined(_WIN32)
  home = getenv("USERPROFILE");
#else
  home = getenv("HOME");
#endif
  if (n && in[0] == '~' && (n == 1 || in[1] == '/' || in[1] == '\\') && home)
    (void)snprintf(out, cap, "%s%.*s", home, (int)(n - 1), in + 1);
  else
    (void)snprintf(out, cap, "%.*s", (int)n, in);
}

/* After an import: the chords in it that run things, left out until you
 * say yes. A file from someone else must not run anything just because it
 * was dropped on the window. */
static void import_review(vt_app *a, float w, float h) {
  vt_ui *u = &a->ui;
  vt_canvas *cv = u->cv;
  enum { SHOW = 6 };
  float pw = w - 120.0f > 680.0f ? 680.0f : w - 120.0f, px = (w - pw) * 0.5f, py = 80.0f;
  size_t rows = a->n_import_cmds < SHOW ? a->n_import_cmds : SHOW, i;
  float ph = 150.0f + (float)rows * 28.0f + (a->n_import_cmds > SHOW ? 26.0f : 0.0f) + 60.0f;
  float fy;
  char line[300];
  const char *p = a->import_cmds;
  int yes = 0;
  if ((u->in.keys & UI_KEY_ESCAPE) ||
      (u->in.mouse_pressed && !ui_hover(u, px, py, pw, ph))) {
    import_cmds_leave_out(a);
    return;
  }
  u->focus = 0;
  cv_layer(cv, 1);
  overlay(a, w, h, px, py, pw, ph, 1);
  (void)snprintf(line, sizeof(line), "%zu chord%s that run%s things", a->n_import_cmds,
           a->n_import_cmds == 1 ? "" : "s", a->n_import_cmds == 1 ? "s" : "");
  label(a, VT_FONT_HEAD, px + 24.0f, py + 20.0f, line, u->th.text);
  (void)snprintf(line, sizeof(line),
           "%.120s also has chords that start programs, open things, run commands or press "
           "shortcuts.", file_part(a->import_cmds_path));
  cv_clip_push(cv, px + 24.0f, py + 46.0f, pw - 48.0f, 24.0f);
  label(a, VT_FONT_SMALL, px + 24.0f, py + 50.0f, line, u->th.text_dim);
  cv_clip_pop(cv);
  label(a, VT_FONT_SMALL, px + 24.0f, py + 72.0f,
        "They were left out. Bring them in only if you trust where the file came from.",
        u->th.bad);
  fy = py + 108.0f;
  for (i = 0; i < rows && p && *p; i++) {
    const char *t1 = strchr(p, '\t'), *t2 = t1 ? strchr(t1 + 1, '\t') : NULL;
    const char *nl = strchr(p, '\n');
    if (!t1 || !t2 || !nl) break;
    (void)snprintf(line, sizeof(line), "%.*s", (int)(t1 - p) > 120 ? 120 : (int)(t1 - p), p);
    cv_clip_push(cv, px + 24.0f, fy - 4.0f, 150.0f, 26.0f);
    label(a, VT_FONT_BODY, px + 24.0f, fy, line, u->th.text);
    cv_clip_pop(cv);
    (void)snprintf(line, sizeof(line), "%.*s", (int)(t2 - t1 - 1) > 20 ? 20 : (int)(t2 - t1 - 1),
             t1 + 1);
    label(a, VT_FONT_SMALL, px + 184.0f, fy + 2.0f, line, u->th.text_dim);
    (void)snprintf(line, sizeof(line), "%.*s", (int)(nl - t2 - 1) > 250 ? 250 : (int)(nl - t2 - 1),
             t2 + 1);
    cv_clip_push(cv, px + 254.0f, fy - 4.0f, pw - 278.0f, 26.0f);
    label(a, VT_FONT_SMALL, px + 254.0f, fy + 2.0f, line, u->th.text);
    cv_clip_pop(cv);
    fy += 28.0f;
    p = nl + 1;
  }
  if (a->n_import_cmds > SHOW) {
    (void)snprintf(line, sizeof(line), "and %zu more", a->n_import_cmds - SHOW);
    label(a, VT_FONT_SMALL, px + 24.0f, fy + 2.0f, line, u->th.text_dim);
  }
  fy = py + ph - 60.0f;
  if (ui_button(u, ui_id("import_leave", 0), px + pw - 24.0f - 300.0f, fy, 130.0f, 36.0f,
                "Leave them out", 0)) {
    import_cmds_leave_out(a);
    cv_layer(cv, 0);
    return;
  }
  cv_layer(cv, 1); /* a button leaves the layer at 0 */
  if (ui_button(u, ui_id("import_cmds", 0), px + pw - 24.0f - 160.0f, fy, 160.0f, 36.0f,
                "Import them too", 1))
    yes = 1;
  cv_layer(cv, 0);
  if (yes) vt_app_import_commands(a);
}

/* Import chords: a path (or a file dropped on the window) and what files work. */
static void import_panel(vt_app *a, float w, float h) {
  vt_ui *u = &a->ui;
  vt_canvas *cv = u->cv;
  static const char *const formats[3][2] = {
      {"CSV (.csv)", "Columns keys and output, then action and app if you like. Spreadsheets save it."},
      {"Chord file (.toml)", "One you exported, or a friend's: chords, sequences and actions."},
      {"Plover dictionary (.json)", "One-stroke words, on the keys Plover's keyboard mode uses."}};
  float pw = w - 120.0f > 640.0f ? 640.0f : w - 120.0f, px = (w - pw) * 0.5f, py = 80.0f;
  float ph = 290.0f, fy;
  uint32_t fid = ui_id("import_path", 0);
  int go, k;
  if (!a->import_open) return;
  if (a->import_cmds) {
    import_review(a, w, h);
    return;
  }
  if (u->in.keys & UI_KEY_ESCAPE) {
    a->import_open = 0;
    u->focus = 0;
    return;
  }
  if (ph > h - 2.0f * py) ph = h - 2.0f * py;
  if (u->in.mouse_pressed && !ui_hover(u, px, py, pw, ph)) {
    a->import_open = 0;
    u->focus = 0;
    return;
  }
  cv_layer(cv, 1);
  overlay(a, w, h, px, py, pw, ph, 1);
  label(a, VT_FONT_HEAD, px + 24.0f, py + 20.0f, "Import chords", u->th.text);
  label(a, VT_FONT_SMALL, px + 24.0f, py + 50.0f,
        "They are added to yours. Where you already use the keys, your chord stays.",
        u->th.text_dim);
  fy = py + 84.0f;
  for (k = 0; k < 3; k++) {
    label(a, VT_FONT_BODY, px + 24.0f, fy, formats[k][0], u->th.text);
    cv_clip_push(cv, px + 230.0f, fy - 4.0f, pw - 254.0f, 26.0f);
    label(a, VT_FONT_SMALL, px + 230.0f, fy + 2.0f, formats[k][1], u->th.text_dim);
    cv_clip_pop(cv);
    fy += 30.0f;
  }
  fy += 12.0f;
  if (!u->focus_visible || !u->focus) u->focus = fid; /* unless Tab took it elsewhere */
  go = ui_text_field(u, fid, px + 24.0f, fy, pw - 48.0f, 38.0f, a->f_import, sizeof(a->f_import),
                     "Path to the file, e.g. ~/Downloads/chords.csv", 1);
  fy += 50.0f;
  {
    /* why the last try failed, else where else a file can come from */
    int failed = a->flash[0] && a->now < a->flash_until && !a->flash_ok;
    cv_clip_push(cv, px + 24.0f, fy, pw - 48.0f - 230.0f, 36.0f);
    label(a, VT_FONT_SMALL, px + 24.0f, fy + 10.0f,
          failed ? a->flash : "Or drop the file on this window.",
          failed ? u->th.bad : u->th.text_dim);
    cv_clip_pop(cv);
  }
  if (ui_button(u, ui_id("import_cancel", 0), px + pw - 24.0f - 210.0f, fy, 96.0f, 36.0f,
                "Cancel", 0)) {
    a->import_open = 0;
    u->focus = 0;
  }
  cv_layer(cv, 1); /* a button leaves the layer at 0 */
  if (ui_button(u, ui_id("import_go", 0), px + pw - 24.0f - 104.0f, fy, 104.0f, 36.0f, "Import",
                1))
    go = 1;
  if (go && a->import_open) {
    char path[1024];
    clean_path(a->f_import, path, sizeof(path));
    if (!path[0]) flash(a, 0, "Enter the path to a file first");
    else if (vt_app_import(a, path) >= 0) a->f_import[0] = '\0';
  }
  cv_layer(cv, 0);
}

/* After a delete or an import: what changed, and Undo (also Cmd/Ctrl+Z). */
static void undo_bar(vt_app *a, float w, float h) {
  vt_ui *u = &a->ui;
  vt_canvas *cv = u->cv;
#if defined(__APPLE__)
  static const char *hint = "\xe2\x8c\x98Z";
#else
  static const char *hint = "Ctrl+Z";
#endif
  float tw, bw, bx, by = h - 76.0f, bh = 48.0f;
  if (!a->undo_before) return;
  if (a->now >= a->undo_until) {
    undo_clear(a);
    return;
  }
  if (a->palette_open || a->setup_open || a->import_open) return;
  if (u->in.keys & UI_KEY_UNDO) {
    vt_app_undo(a);
    return;
  }
  tw = vt_text_width(cv->fonts, VT_FONT_BODY, a->undo_msg);
  bw = tw + 24.0f + 16.0f + 84.0f + 12.0f + vt_text_width(cv->fonts, VT_FONT_SMALL, hint) + 20.0f;
  if (bw > w - 80.0f) bw = w - 80.0f;
  bx = (w - bw) * 0.5f;
  cv_layer(cv, 1);
  overlay(a, w, 0.0f, bx, by, bw, bh, 0);
  cv_clip_push(cv, bx + 20.0f, by, bw - 140.0f - vt_text_width(cv->fonts, VT_FONT_SMALL, hint), bh);
  label(a, VT_FONT_BODY, bx + 20.0f, by + 14.0f, a->undo_msg, u->th.text);
  cv_clip_pop(cv);
  label(a, VT_FONT_SMALL, bx + bw - 20.0f - vt_text_width(cv->fonts, VT_FONT_SMALL, hint),
        by + 17.0f, hint, u->th.text_dim);
  if (ui_button(u, ui_id("undo", 0),
                bx + bw - 20.0f - vt_text_width(cv->fonts, VT_FONT_SMALL, hint) - 12.0f - 84.0f,
                by + 8.0f, 84.0f, 32.0f, "Undo", 1))
    vt_app_undo(a);
  cv_layer(cv, 0);
}

/* ---- screens ------------------------------------------------------------ */

static void screen_chords(vt_app *a, float page_x, float y, float page_w, float h) {
  /* No cards on this page: sections sit on the page under their headings.
   * The layout keeps the old cards' 20 px inset, widened so it lines up
   * with the page's edge. */
  const float x = page_x - 20.0f, w = page_w + 40.0f;
  vt_ui *u = &a->ui;
  char sub[1200], tmp[256];
  float fy, ly, row = 40.0f, list_h, content_h, form_open, form_h;
  size_t i;
  int clicked_add;

  /* add form (its heading line also says how many chords, and where); it
   * opens a little to show a keyboard while you record or type keys */
  fy = y;
  form_risk(a);
  {
    vt_keyset ks;
    int show = a->recording ||
               (a->f_keys[0] && (a->f_sequence || vt_parse_chord_keys(a->f_keys, &ks) > 0));
    form_open = ui_anim(u, ui_id("form_kb", 0), 0, show ? 1.0f : 0.0f, 14.0f);
  }
  form_h = VT_UI_FORM_H + 136.0f * form_open; /* room for a 5-row keyboard of 22 px keys */
  section(a, x, fy, w, form_h);
  label(a, VT_FONT_HEAD, x + 20.0f, fy + 14.0f, "Add a chord", u->th.text);
  if (a->dict_error[0])
    (void)snprintf(sub, sizeof(sub), "Chord file error: %s", a->dict_error);
  else
    (void)snprintf(sub, sizeof(sub), "%zu entries  \xc2\xb7  typing risk checked on %s  \xc2\xb7  %s",
             a->dict.n_entries, a->conflict_engine, a->config_path);
  {
    /* right after the heading, on its baseline */
    float sx = x + 20.0f + vt_text_width(u->cv->fonts, VT_FONT_HEAD, "Add a chord") + 16.0f;
    cv_clip_push(u->cv, sx, fy + 10.0f, x + w - 20.0f - 200.0f - sx, 32.0f); /* room for descenders */
    label(a, VT_FONT_SMALL, sx, fy + 20.0f, sub, a->dict_error[0] ? u->th.bad : u->th.text_dim);
  }
  cv_clip_pop(u->cv);
  /* chords from a file, and yours to a file */
  if (ui_button(u, ui_id("f_import", 0), x + w - 20.0f - 190.0f, fy + 12.0f, 90.0f, 30.0f,
                "Import", 0))
    vt_app_command(a, VT_CMD_IMPORT);
  if (ui_button(u, ui_id("f_export", 0), x + w - 20.0f - 92.0f, fy + 12.0f, 92.0f, 30.0f,
                "Export", 0))
    vt_app_command(a, VT_CMD_EXPORT_CSV);
  {
    float fx = x + 20.0f, fw = w - 40.0f, kw = 170.0f, aw = 110.0f, appw = 120.0f;
    float row_y = fy + 56.0f, ow, ch = HARC_SIZE_TAP;
    /* Record: press the keys instead of typing their names */
    if (ui_button(u, ui_id("f_rec", 0), fx, row_y, ch, ch, "", 0)) {
      if (a->recording) rec_finish(a, a->n_rec > 0);
      else vt_app_record(a);
    }
    ui_describe(u, ui_id("f_rec", 0), a->recording ? "Stop recording" : "Record keys", NULL);
    {
      float pulse = a->recording ? 0.6f + 0.4f * sinf((float)a->now * 6.0f) : 1.0f;
      int pl = u->cv->layer;
      cv_layer(u->cv, 1);
      cv_rect(u->cv, fx + ch * 0.5f - 6.0f, row_y + ch * 0.5f - 6.0f, 12.0f, 12.0f, 6.0f,
              a->recording ? ui_fade(u->th.bad, pulse) : u->th.text);
      cv_layer(u->cv, pl);
      if (a->recording) a->animating = 1;
    }
    fx += ch + HARC_SIZE_TAP_GAP;
    fw -= ch + HARC_SIZE_TAP_GAP;
    ow = fw - kw - aw - appw - 110.0f - 40.0f;
    if (a->recording) {
      /* the field shows what you are pressing */
      cv_rect(u->cv, fx, row_y, kw, ch, HARC_RADIUS_BTN, ui_fade(u->th.bad, 0.22f));
      cv_clip_push(u->cv, fx + 6.0f, row_y, kw - 12.0f, ch);
      label(a, a->f_keys[0] ? VT_FONT_MONO : VT_FONT_BODY, fx + 12.0f, row_y + 10.0f,
            a->f_keys[0] ? a->f_keys
                         : (a->f_sequence ? "press keys, then Enter" : "press your chord"),
            a->f_keys[0] ? u->th.text : u->th.text_dim);
      cv_clip_pop(u->cv);
    } else {
      ui_text_field(u, ui_id("f_keys", 0), fx, row_y, kw, ch, a->f_keys, sizeof(a->f_keys),
                    a->f_sequence ? "space j k" : "t+h+e", 1);
    }
    ui_text_field(u, ui_id("f_out", 0), fx + kw + 10.0f, row_y, ow, ch, a->f_output,
                  sizeof(a->f_output), "output text, app, URL or command", 0);
    if (ui_button(u, ui_id("f_action", 0), fx + kw + ow + 20.0f, row_y, aw, ch,
                  vt_action_name(k_actions[a->f_action]), 0))
      a->f_action = (a->f_action + 1) % N_ACTIONS;
    ui_text_field(u, ui_id("f_app", 0), fx + kw + ow + aw + 30.0f, row_y, appw, ch, a->f_app,
                  sizeof(a->f_app), "any app", 0);
    clicked_add = ui_button(u, ui_id("f_add", 0), fx + fw - 100.0f, row_y, 100.0f, ch,
                            "Add", 1);
    ui_toggle(u, ui_id("f_seq", 0), x + 20.0f, row_y + ch + 16.0f, &a->f_sequence,
              "sequence (keys one after another)");
    if (a->f_risk >= 0) {
      /* how likely it is to fire while you type normally, as you edit */
      char risk[96];
      uint32_t bg = a->f_risk == 3 ? u->th.bad : a->f_risk == 2 ? u->th.warn : u->th.panel2;
      if (a->f_risk_example >= 0)
        (void)snprintf(risk, sizeof(risk), "typing risk: %s \xc2\xb7 \"%.20s\"",
                 vt_conflict_level_name(a->f_risk), a->corpus.words[a->f_risk_example]);
      else
        (void)snprintf(risk, sizeof(risk), "typing risk: %s", vt_conflict_level_name(a->f_risk));
      ui_badge(u, x + 20.0f + HARC_COMPONENT_SWITCH_WIDTH + 12.0f +
                      vt_text_width(u->cv->fonts, VT_FONT_BODY, "sequence (keys one after another)") +
                      16.0f,
               row_y + ch + 16.0f, risk, bg,
               a->f_risk >= 2 ? HARC_COLOR_ON_TINT : u->th.text);
    }
    if (form_open > 0.02f) {
      /* the keys, on a small keyboard */
      vt_keyset ks;
      float unit = 22.0f;
      memset(&ks, 0, sizeof(ks));
      if (a->recording) memcpy(&ks, a->rec_set, sizeof(ks));
      else if (a->f_sequence || vt_parse_chord_keys(a->f_keys, &ks) < 1) {
        memset(&ks, 0, sizeof(ks));
        /* a sequence: light each of its keys */
        const char *p = a->f_keys;
        while (*p) {
          const char *e2;
          uint8_t k;
          while (*p == ' ') p++;
          e2 = p;
          while (*e2 && *e2 != ' ') e2++;
          k = vt_key_from_name(p, (size_t)(e2 - p));
          if (k) vt_keyset_add(&ks, k);
          p = e2;
        }
      }
      float pa = u->cv->alpha;
      cv_set_alpha(u->cv, pa * form_open);
      ui_keyboard(u, x + (w - ui_keyboard_width(unit)) * 0.5f, row_y + ch + 54.0f, unit, ks.w,
                  a->recording ? a->rec_held : NULL);
      cv_set_alpha(u->cv, pa);
    }
    if (clicked_add || (u->focus && (u->in.keys & UI_KEY_ENTER))) {
      char err[512];
      if (!a->f_keys[0] || !a->f_output[0]) {
        flash(a, 0, "Enter the keys and what the chord should do.");
      } else if (vt_cli_add_entry(a->config_path, a->f_sequence ? "sequence" : "chord",
                                  a->f_keys, k_actions[a->f_action] == VT_ACTION_TEXT
                                                 ? NULL
                                                 : vt_action_name(k_actions[a->f_action]),
                                  a->f_output, a->f_app, err, sizeof(err)) == 0) {
        (void)snprintf(tmp, sizeof(tmp), "Added %.60s", a->f_keys);
        flash(a, 1, tmp);
        a->f_keys[0] = a->f_output[0] = a->f_app[0] = '\0';
        service_cmd(a, "reload");
        load_dict(a);
      } else {
        (void)snprintf(tmp, sizeof(tmp), "Not added: %.200s", err);
        flash(a, 0, tmp);
      }
    }
  }
  if (a->flash[0] && a->now < a->flash_until) {
    /* over the heading's line, left of Import and Export */
    float fw2 = vt_text_width(u->cv->fonts, VT_FONT_SMALL, a->flash);
    float fx2 = x + w - 20.0f - 200.0f - fw2 - 10.0f;
    if (fx2 < x + 20.0f) fx2 = x + 20.0f;
    cv_rect(u->cv, fx2 - 8.0f, fy + 12.0f, x + w - 20.0f - 200.0f - fx2 + 8.0f, 30.0f, VT_R_SM,
            ui_fade(u->th.panel2, 0.92f));
    cv_clip_push(u->cv, fx2, fy + 10.0f, x + w - 20.0f - 200.0f - fx2, 30.0f);
    label(a, VT_FONT_SMALL, fx2, fy + 20.0f, a->flash, a->flash_ok ? u->th.good : u->th.bad);
    cv_clip_pop(u->cv);
  }

  /* list */
  ly = fy + form_h + 16.0f;
  list_h = h - (ly - y);
  section(a, x, ly, w, list_h);
  /* Text-heavy: a little darker the more the window shows through. */
  if (vt_app_transparency(a) > 0.0f)
    cv_rect(u->cv, x, ly, w, list_h, VT_R, ui_fade(HARC_COLOR_ON_TINT, 0.08f * vt_app_transparency(a)));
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
    if ((int)i == a->hl_entry && a->now < a->hl_until) {
      /* the chord the palette jumped to */
      float f = (float)((a->hl_until - a->now) / 2.5);
      cv_rect(u->cv, x + 6.0f, ry, w - 12.0f, row, VT_R_SM, ui_fade(u->th.glass_press, f));
      a->animating = 1;
    }
    keys_text(e, keys, sizeof(keys));
    cv_clip_push(u->cv, x + 20.0f, ry, 225.0f, row);
    label(a, VT_FONT_BODY, x + 20.0f, ry + 10.0f, keys, u->th.text);
    cv_clip_pop(u->cv);
    ui_badge(u, x + 250.0f, ry + 9.0f, vt_action_name(e->action),
             e->action == VT_ACTION_TEXT ? u->th.glass : u->th.glass_press, u->th.text);
    one_line(e->payload, out, sizeof(out));
    cv_clip_push(u->cv, x + 340.0f, ry, w - 340.0f - 340.0f, row);
    label(a, VT_FONT_BODY, x + 340.0f, ry + 10.0f, out, u->th.text);
    cv_clip_pop(u->cv);
    if (a->conflicts && e->kind == VT_ENTRY_CHORD) {
      const vt_conflict *cf = &a->conflicts[i];
      int lvl = vt_conflict_level(cf->score);
      uint32_t bg = lvl == 3 ? u->th.bad : lvl == 2 ? u->th.warn : lvl == 1 ? u->th.glass_hi
                                                                            : u->th.panel2;
      char risk[96];
      if (cf->example >= 0)
        (void)snprintf(risk, sizeof(risk), "%s \xc2\xb7 \"%.20s\"", vt_conflict_level_name(lvl),
                 a->corpus.words[cf->example]);
      else
        (void)snprintf(risk, sizeof(risk), "none");
      ui_badge(u, x + w - 330.0f, ry + 9.0f, risk, bg,
               lvl >= 2 ? HARC_COLOR_ON_TINT : u->th.text);
    }
    label(a, VT_FONT_BODY, x + w - 170.0f, ry + 10.0f, e->app ? e->app : "any", u->th.text_dim);
    if (e->pack) {
      /* right-aligned with the page's edge, like the delete button */
      ui_badge(u, x + w - 20.0f - (vt_text_width(u->cv->fonts, VT_FONT_SMALL, "pack") + 16.0f),
               ry + 9.0f, "pack", ui_fade(u->th.glass, 0.4f + 0.6f * rh),
               ui_fade(u->th.text_dim, 0.4f + 0.6f * rh));
    } else if (ui_icon_button(u, ui_id("del", (int)i), x + w - 50.0f, ry + 6.0f, 30.0f, 28.0f,
                              VT_ICON_CLOSE, "Delete chord", rh, 1)) {
      char err[512], msg[200];
      char *before = vt_read_file(a->config_path, NULL);
      (void)snprintf(msg, sizeof(msg), "Removed %.150s", keys);
      if (before && vt_cfg_remove_entry(a->config_path, e->line, err, sizeof(err)) == 0) {
        undo_arm(a, before, msg); /* takes before */
        service_cmd(a, "reload");
        load_dict(a);
        break;
      }
      if (!before) (void)snprintf(err, sizeof(err), "cannot read %.400s", a->config_path);
      free(before);
      (void)snprintf(tmp, sizeof(tmp), "Not removed: %.200s", err);
      flash(a, 0, tmp);
    }
  }
  if (a->dict.n_entries == 0)
    label(a, VT_FONT_BODY, x + 20.0f, ly + 60.0f, "No chords yet. Add your first one above.",
          u->th.text_dim);
  cv_clip_pop(u->cv);
  cv_layer(u->cv, 1); /* the column names: type, not a box (no container in a container) */
  label(a, VT_FONT_SMALL, x + 20.0f, ly + 17.0f, "KEYS", u->th.text_dim);
  label(a, VT_FONT_SMALL, x + 250.0f, ly + 17.0f, "ACTION", u->th.text_dim);
  label(a, VT_FONT_SMALL, x + 340.0f, ly + 17.0f, "OUTPUT", u->th.text_dim);
  label(a, VT_FONT_SMALL, x + w - 330.0f, ly + 17.0f, "TYPING RISK", u->th.text_dim);
  label(a, VT_FONT_SMALL, x + w - 170.0f, ly + 17.0f, "APP", u->th.text_dim);
  cv_layer(u->cv, 0);
}

/* Switches on the english-core pack (100 common words, each a chord). */
static void enable_english(vt_app *a) {
  char err[512], value[400], tmp[300];
  size_t len;
  int j;
  (void)snprintf(value, sizeof(value), "[\"english-core\"");
  for (j = 0; j < a->dict.settings.n_packs; j++) {
    if (!strcmp(a->dict.settings.packs[j], "english-core")) continue;
    len = strlen(value);
    (void)snprintf(value + len, sizeof(value) - len, ", \"%s\"", a->dict.settings.packs[j]);
  }
  len = strlen(value);
  (void)snprintf(value + len, sizeof(value) - len, "]");
  if (vt_cfg_set_setting(a->config_path, "packs", value, err, sizeof(err)) == 0) {
    service_cmd(a, "reload");
    load_dict(a);
  } else {
    (void)snprintf(tmp, sizeof(tmp), "Could not enable the pack: %.200s", err);
    flash(a, 0, tmp);
  }
}

static void check_mark(vt_app *a, float x, float y, int done);

/* A star of five strokes, in the achievement colours when earned. */
static void draw_star(vt_app *a, float cx, float cy, float r, int on) {
  float px[5], py[5];
  int i;
  for (i = 0; i < 5; i++) {
    float ang = -1.5707963f + (float)i * 1.2566371f;
    px[i] = cx + r * cosf(ang);
    py[i] = cy + r * sinf(ang);
  }
  for (i = 0; i < 5; i++) {
    int j = (i + 2) % 5;
    uint32_t c = on ? a->ui.th.accent : a->ui.th.text_3;
    cv_line(a->ui.cv, px[i], py[i], px[j], py[j], r * 0.2f + 0.6f, c);
  }
}

/* "the, of, and, to, in": the words a lesson teaches. */
static void lesson_words(const vt_app *a, int l, char *out, size_t cap) {
  int first, count = lesson_items(a, l, &first), i;
  size_t n = 0;
  out[0] = '\0';
  for (i = 0; i < count && n + 4 < cap; i++) {
    char w[64];
    one_line(a->dict.entries[a->items[first + i].entry].payload, w, sizeof(w));
    n += (size_t)snprintf(out + n, cap - n, "%s%s", i ? ", " : "", w);
    if (n >= cap) n = cap - 1;
  }
}

/* A chevron on a button: dir -1 left, 1 right. */
static int chevron_button(vt_app *a, uint32_t id, float x, float y, int dir, int enabled) {
  vt_ui *u = &a->ui;
  int hit = ui_button(u, id, x, y, 34.0f, 34.0f, "", 0);
  ui_describe(u, id, dir < 0 ? "Previous" : "Next", NULL);
  uint32_t c = enabled ? u->th.text : u->th.text_3;
  cv_layer(u->cv, 1); /* over the button's lens */
  cv_icon(u->cv, dir < 0 ? VT_ICON_ARROW_BACK : VT_ICON_ARROW_FORWARD, 0, x + 17.0f, y + 17.0f, c);
  cv_layer(u->cv, 0);
  return hit && enabled;
}

/* The bar over the practice card: Review or a lesson, stepping between
 * lessons, and every lesson at a glance. */
static void practice_bar(vt_app *a, float x, float y, float w) {
  static const char *const modes[] = {"Review", "Lesson"};
  vt_ui *u = &a->ui;
  int m = a->pmode == VT_PRACTICE_LESSON ? 1 : 0, n = vt_app_lesson_count(a), i, trouble = 0;
  float bx = x + 24.0f, by = y + 16.0f, right = x + w - 304.0f;
  if (ui_segmented(u, ui_id("pmode", 0), bx, by, 168.0f, 34.0f, modes, 2, &m)) {
    if (m == 1) vt_app_lesson_start(a, a->lesson);
    else vt_app_review(a);
  }
  bx += 180.0f;
  if (a->pmode == VT_PRACTICE_DRILL) {
    /* a drill of missed chords: what is in it */
    char words[200];
    size_t len = (size_t)snprintf(words, sizeof(words), "Drill:");
    for (i = 0; i < a->round_count && len + 24 < sizeof(words); i++) {
      char wd[64];
      one_line(a->dict.entries[a->items[a->round_items[i]].entry].payload, wd, sizeof(wd));
      len += (size_t)snprintf(words + len, sizeof(words) - len, "%s %.18s", i ? "," : "", wd);
    }
    cv_clip_push(u->cv, bx, by, right - bx - 132.0f, 34.0f);
    label(a, VT_FONT_HEAD, bx, by + 6.0f, words, u->th.text);
    cv_clip_pop(u->cv);
    bx = right - 132.0f;
  }
  for (i = 0; i < a->unlocked && i < a->n_items; i++)
    if (a->items[i].trouble > 0) trouble = 1;
  if (a->pmode == VT_PRACTICE_REVIEW && trouble) {
    if (ui_button(u, ui_id("drill_mistakes", 0), bx, by, 150.0f, 34.0f, "Drill mistakes", 0)) {
      vt_app_drill_mistakes(a);
      return;
    }
    bx += 162.0f;
  }
  if (a->pmode == VT_PRACTICE_LESSON) {
    char head[48], words[200];
    float avail = right - bx - 42.0f - 42.0f - 132.0f, hw;
    if (chevron_button(a, ui_id("lesson_prev", 0), bx, by, -1, a->lesson > 0))
      vt_app_lesson_start(a, a->lesson - 1);
    bx += 42.0f;
    (void)snprintf(head, sizeof(head), "Lesson %d", a->lesson + 1);
    lesson_words(a, a->lesson, words, sizeof(words));
    if (avail < 80.0f) avail = 80.0f;
    hw = vt_text_width(u->cv->fonts, VT_FONT_HEAD, head);
    {
      /* the next arrow follows the text, up to the room there is */
      float full = hw + 10.0f + vt_text_width(u->cv->fonts, VT_FONT_SMALL, words);
      if (full < avail) avail = full;
    }
    cv_clip_push(u->cv, bx, by, avail, 34.0f);
    label(a, VT_FONT_HEAD, bx, by + 6.0f, head, u->th.text);
    label(a, VT_FONT_SMALL, bx + hw + 10.0f, by + 10.0f, words, u->th.text_dim);
    cv_clip_pop(u->cv);
    bx += avail + 12.0f;
    if (chevron_button(a, ui_id("lesson_next", 0), bx, by, 1, a->lesson + 1 < n))
      vt_app_lesson_start(a, a->lesson + 1);
    bx += 46.0f;
  }
  if (ui_button(u, ui_id("all_lessons", 0), bx, by, 120.0f, 34.0f, "All lessons", 0)) {
    a->lesson_picker = 1;
    a->picker_scroll = 0.0f;
  }
}

/* What went wrong with a round's chord, e.g. "pressed apart 2x, slow 1400 ms". */
static void work_on_text(const vt_app *a, int slot, char *out, size_t cap) {
  size_t n = 0;
  double avg = a->round_ok ? a->round_ms / a->round_ok : 0.0;
  out[0] = '\0';
  if (slot < 0 || slot >= VT_LESSON_SIZE) return;
  if (a->round_roll[slot])
    n += (size_t)snprintf(out + n, cap - n, "keys pressed apart %d\xc3\x97", a->round_roll[slot]);
  if (a->round_wrong[slot] && n < cap)
    n += (size_t)snprintf(out + n, cap - n, "%swrong keys %d\xc3\x97", n ? ",  " : "",
                          a->round_wrong[slot]);
  if (a->round_item_ms[slot] > 900.0 && a->round_item_ms[slot] > avg * 1.5 && n < cap)
    (void)snprintf(out + n, cap - n, "%sslow %.0f ms", n ? ",  " : "", a->round_item_ms[slot]);
}

/* The end of a round (a lesson or a drill). */
static void lesson_results(vt_app *a, float x, float y, float w, float h) {
  vt_ui *u = &a->ui;
  char tmp[256], word[64];
  int work[VT_WORK_ON_MAX], n_work = vt_app_work_on(a, work);
  float cw = 720.0f, chh = 300.0f + (n_work > 0 ? 40.0f + 30.0f * (float)n_work : 0.0f), cx0, cy0, bx;
  float bw_rep = 140.0f, bw_drill = n_work > 0 ? 160.0f : 0.0f, bw_next = 190.0f, bw_back = 120.0f, ry;
  int acc = a->round_att ? a->round_ok * 100 / a->round_att : 0, i, slow = -1;
  int drill = a->pmode == VT_PRACTICE_DRILL;
  int last = drill || a->lesson + 1 >= vt_app_lesson_count(a);
  double avg = a->round_ok ? a->round_ms / a->round_ok : 0.0;
  if (cw > w - 40.0f) cw = w - 40.0f;
  cx0 = x + (w - cw) * 0.5f;
  cy0 = y + (h - chh) * 0.4f;
  if (cy0 < y) cy0 = y;
  ui_lens_shadow(u, cx0, cy0, cw, chh, VT_R, 1.0f);
  cv_glass(u->cv, cx0, cy0, cw, chh, VT_R, u->th.glass_hi);
  if (drill) (void)snprintf(tmp, sizeof(tmp), "Drill finished");
  else
    (void)snprintf(tmp, sizeof(tmp), "Lesson %d %s", a->lesson + 1,
             a->round_stars >= 2 ? "passed" : "finished");
  cv_text_center(u->cv, VT_FONT_TITLE, cx0, cy0 + 22.0f, cw, 40.0f, tmp, u->th.text);
  for (i = 0; i < 3; i++)
    draw_star(a, cx0 + cw * 0.5f + (float)(i - 1) * 52.0f, cy0 + 96.0f, 18.0f,
              i < a->round_stars);
  if (a->round_new_best) {
    ui_badge(u, cx0 + cw * 0.5f + 90.0f, cy0 + 85.0f, "New best", u->th.accent, u->th.accent_text);
  }
  for (i = 0; i < a->round_count; i++)
    if (a->round_item_ms[i] > 0.0 && (slow < 0 || a->round_item_ms[i] > a->round_item_ms[slow]))
      slow = i;
  if (slow >= 0) {
    one_line(a->dict.entries[a->items[a->round_items[slow]].entry].payload, word, sizeof(word));
    (void)snprintf(tmp, sizeof(tmp),
             "Accuracy %d %%   \xc2\xb7   Average %.0f ms   \xc2\xb7   Slowest \"%.30s\" %.0f ms", acc,
             avg, word, a->round_item_ms[slow]);
  } else {
    (void)snprintf(tmp, sizeof(tmp), "Accuracy %d %%", acc);
  }
  cv_text_center(u->cv, VT_FONT_BODY, cx0, cy0 + 136.0f, cw, 24.0f, tmp, u->th.text_dim);
  if (drill)
    cv_text_center(u->cv, VT_FONT_SMALL, cx0, cy0 + 166.0f, cw, 20.0f,
                   n_work ? "Still some to work on: drill them again, or go back to review."
                          : "All clean. These chords are back in your review.",
                   n_work ? u->th.warn : u->th.good);
  else
    cv_text_center(u->cv, VT_FONT_SMALL, cx0, cy0 + 166.0f, cw, 20.0f,
                   a->round_stars >= 2
                       ? (a->round_stars == 3 ? "Fast and accurate."
                                              : "Passed. Under 800 ms on average earns the third star.")
                       : "Get 90% right to pass and open the next lesson.",
                   a->round_stars >= 2 ? u->th.good : u->th.warn);
  /* the chords to work on, and what went wrong with each */
  ry = cy0 + 206.0f;
  if (n_work) {
    label(a, VT_FONT_SMALL, cx0 + 40.0f, ry, "To work on", u->th.text_dim);
    ry += 28.0f;
    for (i = 0; i < n_work; i++, ry += 30.0f) {
      const vt_entry *e = &a->dict.entries[a->items[work[i]].entry];
      char keys[160], why[128];
      one_line(e->payload, word, sizeof(word));
      keys_text(e, keys, sizeof(keys));
      work_on_text(a, round_slot(a, work[i]), why, sizeof(why));
      cv_clip_push(u->cv, cx0 + 40.0f, ry, 150.0f, 26.0f);
      label(a, VT_FONT_BODY, cx0 + 40.0f, ry, word, u->th.text);
      cv_clip_pop(u->cv);
      label(a, VT_FONT_BODY, cx0 + 200.0f, ry, keys, u->th.accent);
      label(a, VT_FONT_BODY, cx0 + cw - 40.0f - vt_text_width(u->cv->fonts, VT_FONT_BODY, why), ry,
            why, u->th.warn);
    }
  }
  bx = cx0 + (cw - (bw_rep + 12.0f + (n_work > 0 ? bw_drill + 12.0f : 0.0f) + bw_next + 12.0f +
                    bw_back)) * 0.5f;
  if (ui_button(u, ui_id("round_repeat", 0), bx, cy0 + chh - 70.0f, bw_rep, 40.0f,
                drill ? "Again (Tab)" : "Repeat (Tab)", 0)) {
    results_repeat(a);
    return;
  }
  bx += bw_rep + 12.0f;
  if (n_work > 0) {
    if (ui_button(u, ui_id("round_drill", 0), bx, cy0 + chh - 70.0f, bw_drill, 40.0f,
                  "Drill these (D)", drill)) {
      results_drill(a);
      return;
    }
    bx += bw_drill + 12.0f;
  }
  if (ui_button(u, ui_id("round_next", 0), bx, cy0 + chh - 70.0f, bw_next, 40.0f,
                last ? "Review all (Enter)" : "Next lesson (Enter)", !drill)) {
    if (last) vt_app_review(a);
    else vt_app_lesson_start(a, a->lesson + 1);
    return;
  }
  bx += bw_next + 12.0f;
  if (ui_button(u, ui_id("round_review", 0), bx, cy0 + chh - 70.0f, bw_back, 40.0f, "Back (Esc)",
                0))
    vt_app_review(a);
}

/* Every lesson as a tile: done, next, your best, and any can be started. */
static void lesson_panel(vt_app *a, float w, float h) {
  vt_ui *u = &a->ui;
  vt_canvas *cv = u->cv;
  int n = vt_app_lesson_count(a), cols, rows, l, next = vt_app_next_lesson(a), pick = -1;
  float pw = w - 120.0f > 900.0f ? 900.0f : w - 120.0f, px = (w - pw) * 0.5f, py = 60.0f, ph;
  float tw, th = 100.0f, gy, gh, content, maxs;
  if (!a->lesson_picker) return;
  if (u->in.keys & UI_KEY_ESCAPE) {
    a->lesson_picker = 0;
    return;
  }
  cols = (int)((pw - 48.0f + 12.0f) / (200.0f + 12.0f));
  if (cols < 1) cols = 1;
  rows = (n + cols - 1) / cols;
  tw = (pw - 48.0f - 12.0f * (float)(cols - 1)) / (float)cols;
  content = (float)rows * (th + 12.0f) - 12.0f;
  ph = 84.0f + content + 24.0f;
  if (ph > h - 2.0f * py) ph = h - 2.0f * py;
  gy = py + 84.0f;
  gh = ph - 84.0f - 24.0f;
  maxs = content - gh > 0.0f ? content - gh : 0.0f;
  if (u->in.mouse_pressed && !ui_hover(u, px, py, pw, ph)) {
    a->lesson_picker = 0;
    return;
  }
  if (ui_hover(u, px, gy, pw, gh)) a->picker_scroll -= u->in.wheel * 40.0f;
  if (a->picker_scroll > maxs) a->picker_scroll = maxs;
  if (a->picker_scroll < 0.0f) a->picker_scroll = 0.0f;
  cv_layer(cv, 1);
  overlay(a, w, h, px, py, pw, ph, 1);
  label(a, VT_FONT_HEAD, px + 24.0f, py + 20.0f, "All lessons", u->th.text);
  label(a, VT_FONT_SMALL, px + 24.0f, py + 50.0f,
        "Pick any lesson to start it or go over it again. Two stars pass a lesson and open "
        "the next.",
        u->th.text_dim);
  cv_clip_push(cv, px, gy, pw, gh);
  for (l = 0; l < n; l++) {
    float tx = px + 24.0f + (float)(l % cols) * (tw + 12.0f);
    int row = l / cols; /* whole rows */
    float ty = gy + (float)row * (th + 12.0f) - a->picker_scroll;
    const vt_lesson_rec *r = &a->lessons[l];
    int reached = l * VT_LESSON_SIZE < a->unlocked, hov, k;
    uint32_t id = ui_id("lesson_tile", (uint32_t)l), tc = reached ? u->th.text : u->th.text_dim;
    float hv;
    char head[32], words[200], best[64];
    if (ty + th < gy || ty > gy + gh) continue;
    hov = ui_hover(u, tx, ty, tw, th) && ui_hover(u, px, gy, pw, gh);
    (void)snprintf(head, sizeof(head), "Lesson %d", l + 1);
    if (ui_control(u, id, UI_ROLE_LIST_ITEM, tx, ty, tw, th, head, VT_R_SM) &&
        (hov || ui_activated(u, id)))
      pick = l;
    hv = ui_hover_anim(u, id, hov);
    cv_rect(cv, tx, ty, tw, th, VT_R_SM,
            a->pmode == VT_PRACTICE_LESSON && l == a->lesson
                ? u->th.glass_press
                : ui_mix(u->th.glass, u->th.glass_hi, hv));
    if (l == next && !r->done)
      cv_rect(cv, tx + 12.0f, ty + th - 4.0f, tw - 24.0f, 3.0f, 1.5f, u->th.accent);
    label(a, VT_FONT_BODY, tx + 14.0f, ty + 12.0f, head, tc);
    if (r->done) check_mark(a, tx + tw - 34.0f, ty + 12.0f, 1);
    else if (l == next)
      label(a, VT_FONT_SMALL, tx + tw - 14.0f - vt_text_width(cv->fonts, VT_FONT_SMALL, "Next"),
            ty + 14.0f, "Next", u->th.accent);
    else if (!reached)
      label(a, VT_FONT_SMALL,
            tx + tw - 14.0f - vt_text_width(cv->fonts, VT_FONT_SMALL, "Not started"), ty + 14.0f,
            "Not started", u->th.text_dim);
    lesson_words(a, l, words, sizeof(words));
    cv_clip_push(cv, tx + 14.0f, ty + 36.0f, tw - 28.0f, 22.0f);
    label(a, VT_FONT_SMALL, tx + 14.0f, ty + 38.0f, words, u->th.text_dim);
    cv_clip_pop(cv);
    for (k = 0; k < 3; k++) draw_star(a, tx + 22.0f + (float)k * 20.0f, ty + 76.0f, 7.0f, k < r->stars);
    if (r->stars > 0) {
      (void)snprintf(best, sizeof(best), "%d %%  \xc2\xb7  %.0f ms", r->best_acc, (double)r->best_ms);
      label(a, VT_FONT_SMALL, tx + tw - 14.0f - vt_text_width(cv->fonts, VT_FONT_SMALL, best),
            ty + 68.0f, best, u->th.text_dim);
    }
  }
  cv_clip_pop(cv);
  cv_layer(cv, 0);
  if (pick >= 0) {
    a->screen = VT_SCREEN_PRACTICE;
    vt_app_lesson_start(a, pick);
  }
}

static void screen_practice(vt_app *a, float page_x, float y, float page_w, float h) {
  /* No card: the practice area keeps its 24 px inset, widened so it lines
   * up with the page's edge. */
  const float x = page_x - 24.0f, w = page_w + 48.0f;
  vt_ui *u = &a->ui;
  char tmp[256];
  float cx = x + w * 0.5f, unit, kbw, y0 = y;
  int mastered = 0, i;
  int results;

  if (a->n_items == 0) {
    section(a, x, y, w, 170.0f);
    label(a, VT_FONT_HEAD, x + 24.0f, y + 26.0f, "Nothing to practice yet", u->th.text);
    label(a, VT_FONT_BODY, x + 24.0f, y + 60.0f,
          "Start with 100 common English words, introduced five at a time, or add your own "
          "chords on the Chords page.",
          u->th.text_dim);
    if (ui_button(u, ui_id("start_en", 0), x + 24.0f, y + 102.0f, 240.0f, 40.0f,
                  "Start with English basics", 1))
      enable_english(a);
    if (a->flash[0] && a->now < a->flash_until)
      label(a, VT_FONT_SMALL, x + 24.0f, y + 152.0f, a->flash, u->th.bad);
    return;
  }
  if (a->next_target_at > 0.0 && a->now >= a->next_target_at) {
    a->next_target_at = 0.0;
    next_prompt(a);
  }
  section(a, x, y, w, h);
  label(a, VT_FONT_SMALL, x + 24.0f, y + h - 26.0f,
        "Press the highlighted keys together. Your chords are off while you practise here.",
        u->th.text_dim);
  practice_bar(a, x, y0, w);
  results = in_round(a) && a->round_done; /* the bar can change it */
  /* the layout below was made for a card that started 84 px down; the bar
   * over it takes 56 */
  y -= 28.0f;
  h += 28.0f;
  if (results) {
    lesson_results(a, x, y0 + 60.0f, w, h - 28.0f - 60.0f - 130.0f);
  } else if (a->target >= 0) {
    const vt_entry *e = &a->dict.entries[a->items[a->target].entry];
    char word[200], keys[160];
    float tw, py, c, top, below;
    /* The keyboard grows with the window: as wide as the card allows and
     * as tall as leaves room for the result, legend and progress below.
     * On short windows the word and the rows below draw closer together
     * (c, 0 to 1) so the keys stay big enough for their finger names. */
    c = (40.0f - (h - 236.0f - 190.0f) / 5.0f) * 5.0f / 55.0f;
    if (c < 0.0f) c = 0.0f;
    if (c > 1.0f) c = 1.0f;
    top = 236.0f - 30.0f * c;   /* from py to the keyboard */
    below = 190.0f - 25.0f * c; /* from the keyboard to the card's foot */
    unit = (w - 80.0f) / 15.0f;
    if (unit > (h - top - below) / 5.0f) unit = (h - top - below) / 5.0f;
    if (unit > 66.0f) unit = 66.0f;
    if (unit < 28.0f) unit = 28.0f;
    kbw = ui_keyboard_width(unit);
    /* On tall windows the word and keyboard sit in the middle of the
     * room above the progress bar rather than at the top. */
    py = (h - top - unit * 5.0f - below) * 0.4f;
    if (py < 0.0f) py = 0.0f;
    py += y;
    one_line(e->payload, word, sizeof(word));
    keys_text(e, keys, sizeof(keys));
    tw = vt_text_width(u->cv->fonts, VT_FONT_HUGE, word);
    if (tw > w - 40.0f) tw = w - 40.0f;
    cv_clip_push(u->cv, x + 20.0f, py + 100.0f - 12.0f * c, w - 40.0f, 90.0f - 14.0f * c);
    label(a, VT_FONT_HUGE, cx - tw * 0.5f, py + 112.0f - 12.0f * c, word, u->th.text);
    cv_clip_pop(u->cv);
    cv_text_center(u->cv, VT_FONT_HEAD, x, py + 186.0f - 26.0f * c, w, 28.0f, keys, u->th.accent);
    if (a->items[a->target].attempts == 0)
      ui_badge(u, cx - (vt_text_width(u->cv->fonts, VT_FONT_SMALL, "New chord") + 16.0f) * 0.5f,
               py + 82.0f - 8.0f * c, "New chord", u->th.accent, u->th.accent_text);

    if (a->finger_guide) {
      /* Which finger presses which key. Keys that share a finger in normal
       * typing are spread over free neighbours, since a chord holds them
       * all at once. */
      int8_t fingers[256];
      if (vt_finger_plan(e->keys.w, fingers) > 0)
        cv_text_center(u->cv, VT_FONT_SMALL, x, py + top - 22.0f + 2.0f * c, w, 20.0f,
                       "Some keys share a finger: try a different hand position, or a "
                       "different chord.",
                       u->th.warn);
      ui_keyboard_guide(u, cx - kbw * 0.5f, py + top, unit, e->keys.w, a->held, fingers);
      {
        /* Colour legend. Keys under 48 px have no room for finger names,
         * so then it must show (colour is never the only signal): on short
         * windows it moves up, and steps aside while a result shows. */
        float ly = py + top + unit * 5.0f + 42.0f - 26.0f * c, lw = 0.0f, lx;
        int f, result_up = a->result[0] && a->now - a->result_time < 3.0;
        if (ly + 16.0f <= y + h - 130.0f && !(c > 0.0f && result_up)) {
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
      ui_keyboard(u, cx - kbw * 0.5f, py + top, unit, e->keys.w, a->held);
    }

    if (a->result[0] && a->now - a->result_time < 3.0)
      cv_text_center(u->cv, VT_FONT_HEAD, x, py + top + 10.0f + unit * 5.0f, w, 30.0f, a->result,
                     a->result_ok == 1 ? u->th.good : (a->result_ok == 2 ? u->th.warn : u->th.bad));
  }
  for (i = 0; i < a->n_items; i++)
    if (a->items[i].box >= 4) mastered++;
  {
    int lesson = (a->unlocked + VT_LESSON_SIZE - 1) / VT_LESSON_SIZE;
    int lessons = vt_app_lesson_count(a), fam = 0, fam_all = 0;
    float bw = w - 48.0f, by = y + h - 104.0f, frac;
    for (i = 0; i < a->n_items; i++) {
      if (a->items[i].box < 2) continue;
      fam_all++;
      if (i < a->unlocked) fam++;
    }
    if (in_round(a)) {
      /* how far through this round */
      int at = results ? a->round_n : a->round_pos;
      if (a->pmode == VT_PRACTICE_DRILL)
        (void)snprintf(tmp, sizeof(tmp), "Drill   \xc2\xb7   %d of %d done", at, a->round_n);
      else
        (void)snprintf(tmp, sizeof(tmp), "Lesson %d of %d   \xc2\xb7   %d of %d done", a->lesson + 1,
                 lessons, at, a->round_n);
      frac = a->round_n ? (float)at / (float)a->round_n : 0.0f;
    } else {
      (void)snprintf(tmp, sizeof(tmp),
               "Review   \xc2\xb7   %d of %d lessons reached   \xc2\xb7   %d of %d chords familiar",
               lesson, lessons, fam, a->unlocked);
      frac = a->n_items ? (float)fam_all / (float)a->n_items : 0.0f;
    }
    label(a, VT_FONT_SMALL, x + 24.0f, by - 22.0f, tmp, u->th.text_dim);
    cv_rect(u->cv, x + 24.0f, by, bw, 6.0f, 3.0f, u->th.glass_hi);
    if (frac > 0.0f) cv_rect(u->cv, x + 24.0f, by, bw * frac, 6.0f, 3.0f, u->th.accent);
    if (a->pmode == VT_PRACTICE_REVIEW && a->unlocked_msg[0] && a->now - a->result_time < 4.0)
      cv_text_center(u->cv, VT_FONT_BODY, x, by - 52.0f, w, 24.0f, a->unlocked_msg, u->th.good);
  }
  (void)snprintf(tmp, sizeof(tmp),
           "Accuracy %d %%   \xc2\xb7   Average %.0f ms   \xc2\xb7   Streak %d (best %d)   \xc2\xb7   "
           "Learned %d / %d",
           a->total_attempts ? a->total_correct * 100 / a->total_attempts : 0,
           a->total_correct ? a->total_ms / a->total_correct : 0.0, a->streak, a->best_streak,
           mastered, a->n_items);
  cv_text_center(u->cv, VT_FONT_BODY, x, y + h - 64.0f, w, 24.0f, tmp, u->th.text_dim);
  if (!results &&
      ui_button(u, ui_id("skip", 0), x + w - 124.0f, y0 + 16.0f, 100.0f, 34.0f, "Skip", 0)) {
    if (in_round(a)) {
      a->round_att++; /* a skipped prompt counts as a miss */
      a->next_target_at = 0.0;
      next_prompt(a);
    } else {
      pick_target(a);
    }
  }
  if (ui_toggle(u, ui_id("finger_guide", 0), x + w - 294.0f, y0 + 22.0f, &a->finger_guide,
                "Fingers")) {
    char err[512];
    a->dict.settings.finger_guide = a->finger_guide;
    if (vt_cfg_set_setting(a->config_path, "finger_guide", a->finger_guide ? "true" : "false",
                           err, sizeof(err)) != 0) {
      (void)snprintf(tmp, sizeof(tmp), "Could not save: %.200s", err);
      flash(a, 0, tmp);
    }
  }
}

/* ---- command palette ------------------------------------------------------- */

static void draw_icon(vt_canvas *cv, int which, int filled, float cx, float cy, uint32_t c);
static int wrap2(vt_app *a, int font, const char *s, float w, char *l1, char *l2, size_t cap);

enum { PAL_GOTO, PAL_NEWTEST, PAL_RECORD, PAL_SOUND_ON, PAL_SOUND_OFF, PAL_RELOAD, PAL_OPENCFG,
       PAL_NEXTLESSON, PAL_REPEAT, PAL_REVIEW, PAL_LESSON, PAL_SETUP, PAL_DRILL, PAL_IMPORT,
       PAL_EXPORT_CSV, PAL_EXPORT_TOML, PAL_SHORTCUTS, PAL_HELP, PAL_ABOUT, PAL_CHORD };

typedef struct pal_item {
  int kind, arg;
  char label[96], hint[64];
} pal_item;

#define PAL_MAX 24

static int ci_has(const char *hay, const char *needle) {
  size_t n = strlen(needle), i, j;
  if (n == 0) return 1;
  for (i = 0; hay[i]; i++) {
    for (j = 0; j < n && hay[i + j]; j++) {
      char a1 = hay[i + j], b1 = needle[j];
      if (a1 >= 'A' && a1 <= 'Z') a1 = (char)(a1 + 32);
      if (b1 >= 'A' && b1 <= 'Z') b1 = (char)(b1 + 32);
      if (a1 != b1) break;
    }
    if (j == n) return 1;
  }
  return 0;
}

/* What matches the search: pages and actions, then your chords. */
static int palette_items(vt_app *a, pal_item *out) {
  static const struct {
    int kind, arg;
    const char *label, *hint;
  } cmds[] = {{PAL_GOTO, VT_SCREEN_HOME, "Home", "page"},
              {PAL_GOTO, VT_SCREEN_CHORDS, "Chords", "page"},
              {PAL_GOTO, VT_SCREEN_PRACTICE, "Practice", "page"},
              {PAL_GOTO, VT_SCREEN_SPEED, "Speed test", "page"},
              {PAL_GOTO, VT_SCREEN_STATS, "Stats", "page"},
              {PAL_GOTO, VT_SCREEN_SETTINGS, "Settings", "page"},
              {PAL_NEWTEST, 0, "New speed test", "action"},
              {PAL_RECORD, 0, "Record a new chord", "action"},
              {PAL_SETUP, 0, "Check setup", "action"},
              {PAL_NEXTLESSON, 0, "Next lesson", "practice"},
              {PAL_REPEAT, 0, "Repeat lesson", "practice"},
              {PAL_REVIEW, 0, "Review all", "practice"},
              {PAL_DRILL, 0, "Drill mistakes", "practice"},
              {PAL_SOUND_ON, 0, "Key sounds on", "action"},
              {PAL_SOUND_OFF, 0, "Key sounds off", "action"},
              {PAL_IMPORT, 0, "Import chords", "action"},
              {PAL_EXPORT_CSV, 0, "Export chords as CSV", "action"},
              {PAL_EXPORT_TOML, 0, "Export chords as a chord file", "action"},
              {PAL_RELOAD, 0, "Reload the chord file", "action"},
              {PAL_OPENCFG, 0, "Open the chord file", "action"},
              {PAL_SHORTCUTS, 0, "Keyboard shortcuts", "help"},
              {PAL_HELP, 0, "Help: the user guide", "help"},
              {PAL_ABOUT, 0, "About VibeType", "help"}};
  int n = 0;
  size_t i;
  for (i = 0; i < sizeof(cmds) / sizeof(cmds[0]) && n < PAL_MAX; i++) {
    if (!ci_has(cmds[i].label, a->palette_q)) continue;
    out[n].kind = cmds[i].kind;
    out[n].arg = cmds[i].arg;
    (void)snprintf(out[n].label, sizeof(out[n].label), "%s", cmds[i].label);
    (void)snprintf(out[n].hint, sizeof(out[n].hint), "%s", cmds[i].hint);
    n++;
  }
  if (a->palette_q[0]) {
    /* "Practice lesson 3": by its number or the words it teaches */
    int l, nl = vt_app_lesson_count(a);
    for (l = 0; l < nl && n < PAL_MAX; l++) {
      char lab[48], words[200];
      (void)snprintf(lab, sizeof(lab), "Practice lesson %d", l + 1);
      lesson_words(a, l, words, sizeof(words));
      if (!ci_has(lab, a->palette_q) && !ci_has(words, a->palette_q)) continue;
      out[n].kind = PAL_LESSON;
      out[n].arg = l;
      (void)snprintf(out[n].label, sizeof(out[n].label), "%s", lab);
      (void)snprintf(out[n].hint, sizeof(out[n].hint), "%.60s", words);
      n++;
    }
  }
  if (a->palette_q[0])
    for (i = 0; i < a->dict.n_entries && n < PAL_MAX; i++) {
      const vt_entry *e = &a->dict.entries[i];
      char keys[160];
      keys_text(e, keys, sizeof(keys));
      if (!ci_has(e->payload, a->palette_q) && !ci_has(keys, a->palette_q)) continue;
      out[n].kind = PAL_CHORD;
      out[n].arg = (int)i;
      one_line(e->payload, out[n].label, sizeof(out[n].label));
      (void)snprintf(out[n].hint, sizeof(out[n].hint), "%s", keys);
      n++;
    }
  return n;
}

static void palette_run(vt_app *a, const pal_item *it) {
  a->palette_open = 0;
  a->ui.focus = 0;
  switch (it->kind) {
    case PAL_GOTO: a->screen = it->arg; break;
    case PAL_NEWTEST:
      a->screen = VT_SCREEN_SPEED;
      tt_new(a, 0);
      break;
    case PAL_RECORD:
      a->screen = VT_SCREEN_CHORDS;
      vt_app_record(a);
      break;
    case PAL_SOUND_ON: service_cmd(a, "sound on"); break;
    case PAL_SOUND_OFF: service_cmd(a, "sound off"); break;
    case PAL_RELOAD:
      service_cmd(a, "reload");
      load_dict(a);
      break;
    case PAL_OPENCFG: vt_platform_open(a->config_path); break;
    case PAL_NEXTLESSON:
      a->screen = VT_SCREEN_PRACTICE;
      vt_app_lesson_start(a, a->pmode == VT_PRACTICE_LESSON && a->lessons[a->lesson].done
                                 ? a->lesson + 1
                                 : vt_app_next_lesson(a));
      break;
    case PAL_REPEAT:
      a->screen = VT_SCREEN_PRACTICE;
      vt_app_lesson_start(a, a->lesson);
      break;
    case PAL_REVIEW:
      a->screen = VT_SCREEN_PRACTICE;
      vt_app_review(a);
      break;
    case PAL_LESSON:
      a->screen = VT_SCREEN_PRACTICE;
      vt_app_lesson_start(a, it->arg);
      break;
    case PAL_SETUP: vt_app_setup(a, 1); break;
    case PAL_IMPORT: vt_app_command(a, VT_CMD_IMPORT); break;
    case PAL_SHORTCUTS: vt_app_command(a, VT_CMD_SHORTCUTS); break;
    case PAL_HELP: vt_app_command(a, VT_CMD_HELP); break;
    case PAL_ABOUT: vt_app_command(a, VT_CMD_ABOUT); break;
    case PAL_EXPORT_CSV:
    case PAL_EXPORT_TOML:
      vt_app_command(a, it->kind == PAL_EXPORT_CSV ? VT_CMD_EXPORT_CSV : VT_CMD_EXPORT_TOML);
      break;
    case PAL_DRILL:
      a->screen = VT_SCREEN_PRACTICE;
      if (!vt_app_drill_mistakes(a)) {
        vt_app_review(a);
        (void)snprintf(a->result, sizeof(a->result), "No mistakes to drill: well done");
        a->result_ok = 1;
        a->result_time = a->now;
      }
      break;
    default: /* a chord: show it in the list */
      a->screen = VT_SCREEN_CHORDS;
      a->hl_entry = it->arg;
      a->hl_until = a->now + 2.5;
      a->scroll = (float)it->arg * 40.0f - 80.0f;
      if (a->scroll < 0.0f) a->scroll = 0.0f;
      break;
  }
}

/* The palette over the whole window: a search field and what matches. */
static void palette(vt_app *a, float w, float h) {
  vt_ui *u = &a->ui;
  vt_canvas *cv = u->cv;
  static float lmx = -1.0f, lmy = -1.0f; /* the pointer selects only when it moves */
  pal_item items[PAL_MAX];
  uint32_t fid = ui_id("palette", 0);
  int n, i, run = -1;
  float pw = w - 120.0f > 600.0f ? 600.0f : w - 120.0f, px = (w - pw) * 0.5f, py = 80.0f, ph;
  if (!a->palette_open) return;
  if (u->in.keys & UI_KEY_ESCAPE) {
    a->palette_open = 0;
    u->focus = 0;
    return;
  }
  n = palette_items(a, items);
  if (n > (int)((h - py - 90.0f) / 40.0f)) n = (int)((h - py - 90.0f) / 40.0f);
  if (n < 0) n = 0;
  if (u->in.keys & UI_KEY_DOWN) a->palette_sel++;
  if (u->in.keys & UI_KEY_UP) a->palette_sel--;
  if (a->palette_sel >= n) a->palette_sel = n - 1;
  if (a->palette_sel < 0) a->palette_sel = 0;
  ph = 66.0f + 40.0f * (float)n + (n ? 8.0f : 0.0f);
  if (u->in.mouse_pressed && !ui_hover(u, px, py, pw, ph)) {
    a->palette_open = 0;
    u->focus = 0;
    return;
  }
  cv_layer(cv, 1);
  overlay(a, w, h, px, py, pw, ph, 1);
  if (!u->focus_visible || !u->focus) u->focus = fid; /* typing goes here */
  if (ui_text_field(u, fid, px + 14.0f, py + 14.0f, pw - 28.0f, 38.0f, a->palette_q,
                    sizeof(a->palette_q), "Search pages, actions and chords", 0) && n > 0)
    run = a->palette_sel;
  for (i = 0; i < n; i++) {
    float ry = py + 62.0f + 40.0f * (float)i;
    int hov = ui_hover(u, px + 8.0f, ry, pw - 16.0f, 38.0f);
    if (hov && (u->in.mx != lmx || u->in.my != lmy)) a->palette_sel = i;
    if (hov && u->in.mouse_released) run = i;
    {
      uint32_t rid = ui_id("pal_row", i);
      ui_node *nd = ui_node_add(u, rid, UI_ROLE_LIST_ITEM, px + 8.0f, ry, pw - 16.0f, 38.0f,
                                items[i].label);
      if (nd) {
        nd->flags &= (uint8_t)~UI_NODE_FOCUSABLE; /* Up and Down in the field choose */
        if (i == a->palette_sel) nd->flags |= UI_NODE_SELECTED;
      }
      if (u->at_click == rid) run = i;
    }
    if (i == a->palette_sel) cv_rect(cv, px + 8.0f, ry, pw - 16.0f, 38.0f, VT_R_SM, u->th.glass_hi);
    draw_icon(cv,
              items[i].kind == PAL_GOTO     ? items[i].arg
              : items[i].kind == PAL_CHORD  ? 1
              : items[i].kind >= PAL_NEXTLESSON ? 2
                                            : 8,
              0, px + 30.0f, ry + 19.0f, i == a->palette_sel ? u->th.text : u->th.text_dim);
    cv_clip_push(cv, px + 50.0f, ry, pw - 220.0f, 38.0f);
    label(a, VT_FONT_BODY, px + 50.0f, ry + 10.0f, items[i].label, u->th.text);
    cv_clip_pop(cv);
    label(a, VT_FONT_SMALL, px + pw - 24.0f - vt_text_width(cv->fonts, VT_FONT_SMALL, items[i].hint),
          ry + 12.0f, items[i].hint, u->th.text_dim);
  }
  lmx = u->in.mx;
  lmy = u->in.my;
  if (n == 0)
    label(a, VT_FONT_SMALL, px + 20.0f, py + 52.0f + 12.0f, "Nothing matches", u->th.text_dim);
  cv_layer(cv, 0);
  if (run >= 0 && run < n) palette_run(a, &items[run]);
}

/* ---- speed test ----------------------------------------------------------- */

/* A small text option in the options bar: white when chosen, brightens on
 * hover. Returns 1 when clicked; *x moves past it. */
static int tt_opt(vt_app *a, uint32_t id, float *x, float y, const char *text, int on) {
  vt_ui *u = &a->ui;
  float tw = vt_text_width(u->cv->fonts, VT_FONT_BODY, text), hv;
  int hover = ui_hover(u, *x - 6.0f, y - 4.0f, tw + 12.0f, 26.0f), clicked;
  clicked = ui_control(u, id, UI_ROLE_SEGMENT, *x - 6.0f, y - 4.0f, tw + 12.0f, 26.0f, text,
                       HARC_RADIUS_BTN_SM);
  {
    ui_node *n = ui_node_find(u, id);
    if (n && on) n->flags |= UI_NODE_SELECTED;
  }
  hv = ui_hover_anim(u, id, hover);
  cv_text(u->cv, VT_FONT_BODY, *x, y, text,
          on ? u->th.text : ui_mix(u->th.text_3, u->th.text_dim, hv));
  if (on) cv_rect(u->cv, *x, y + 21.0f, tw, 2.0f, VT_R_NONE, u->th.accent);
  *x += tw + 18.0f;
  return clicked;
}

static float tt_opt_width(vt_app *a, const char *const *labels, int n) {
  float wsum = 0.0f;
  int k;
  for (k = 0; k < n; k++) wsum += vt_text_width(a->ui.cv->fonts, VT_FONT_BODY, labels[k]) + 18.0f;
  return wsum;
}

/* The options: what kind of test, how long, which words. */
static void speed_options(vt_app *a, float x, float y, float w) {
  static const char *const modes[] = {"time", "words", "quote", "zen", "custom", "chords"};
  static const char *const times[] = {"15", "30", "60", "120"};
  static const int time_v[] = {15, 30, 60, 120};
  static const char *const counts[] = {"10", "25", "50", "100"};
  static const int count_v[] = {10, 25, 50, 100};
  static const char *const quotes[] = {"short", "medium", "long"};
  static const char *const lists[] = {"english 200", "english", "code"};
  static const char *const carets[] = {"line", "block", "underline"};
  static const char *const quote_names[] = {"short", "medium", "long"};
  static const char *const caret_names[] = {"line", "block", "underline"};
  vt_ui *u = &a->ui;
  float row1, row2, bx, ww;
  int k, m = a->tt_mode, changed = 0;
  char v[32];
  const char *const *len_labels = NULL;
  int n_len = 0;
  if (m == VT_TT_TIME) len_labels = times, n_len = 4;
  else if (m == VT_TT_WORDS || m == VT_TT_CHORDS) len_labels = counts, n_len = 4;
  else if (m == VT_TT_QUOTE) len_labels = quotes, n_len = 3;
  row1 = tt_opt_width(a, modes, 6) + (n_len ? 24.0f + tt_opt_width(a, len_labels, n_len) : 0.0f);
  row2 = tt_opt_width(a, carets, 3) + 24.0f + vt_text_width(u->cv->fonts, VT_FONT_BODY, "live wpm") + 18.0f;
  if (m == VT_TT_TIME || m == VT_TT_WORDS)
    row2 += tt_opt_width(a, lists, 3) + 24.0f +
            vt_text_width(u->cv->fonts, VT_FONT_BODY, "punctuation") +
            vt_text_width(u->cv->fonts, VT_FONT_BODY, "numbers") + 36.0f + 24.0f;
  ww = (row1 > row2 ? row1 : row2) + 32.0f;
  if (ww > w) ww = w;
  cv_layer(u->cv, 1);
  ui_lens_shadow(u, x + (w - ww) * 0.5f, y, ww, 76.0f, VT_R, 1.0f);
  cv_glass(u->cv, x + (w - ww) * 0.5f, y, ww, 76.0f, VT_R, u->th.glass);
  /* row 1: mode and length */
  bx = x + (w - row1) * 0.5f + 9.0f;
  for (k = 0; k < 6; k++)
    if (tt_opt(a, ui_id("tt_mode", k), &bx, y + 12.0f, modes[k], m == k) && m != k) {
      a->tt_mode = k;
      (void)snprintf(v, sizeof(v), "\"%s\"", vt_tt_mode_name(k));
      tt_setting(a, "speed_mode", v);
      changed = 1;
    }
  if (n_len) {
    bx += 14.0f;
    for (k = 0; k < n_len; k++) {
      int on = m == VT_TT_TIME    ? a->tt_time == time_v[k]
               : m == VT_TT_QUOTE ? a->tt_quote == k
                                  : a->tt_count == count_v[k];
      if (tt_opt(a, ui_id("tt_len", k), &bx, y + 12.0f, len_labels[k], on) && !on) {
        if (m == VT_TT_TIME) {
          a->tt_time = time_v[k];
          (void)snprintf(v, sizeof(v), "%d", time_v[k]);
          tt_setting(a, "speed_time", v);
        } else if (m == VT_TT_QUOTE) {
          a->tt_quote = k;
          (void)snprintf(v, sizeof(v), "\"%s\"", quote_names[k]);
          tt_setting(a, "speed_quote", v);
        } else {
          a->tt_count = count_v[k];
          (void)snprintf(v, sizeof(v), "%d", count_v[k]);
          tt_setting(a, "speed_count", v);
        }
        changed = 1;
      }
    }
  }
  /* row 2: words, extras, cursor */
  bx = x + (w - row2) * 0.5f + 9.0f;
  if (m == VT_TT_TIME || m == VT_TT_WORDS) {
    if (tt_opt(a, ui_id("tt_punct", 0), &bx, y + 44.0f, "punctuation", a->tt_punct)) {
      a->tt_punct = !a->tt_punct;
      tt_setting(a, "speed_punctuation", a->tt_punct ? "true" : "false");
      changed = 1;
    }
    if (tt_opt(a, ui_id("tt_num", 0), &bx, y + 44.0f, "numbers", a->tt_numbers)) {
      a->tt_numbers = !a->tt_numbers;
      tt_setting(a, "speed_numbers", a->tt_numbers ? "true" : "false");
      changed = 1;
    }
    bx += 14.0f;
    for (k = 0; k < 3; k++)
      if (tt_opt(a, ui_id("tt_list", k), &bx, y + 44.0f, lists[k], a->tt_list == k) &&
          a->tt_list != k) {
        a->tt_list = k;
        (void)snprintf(v, sizeof(v), "\"%s\"", vt_tt_list_name(k));
        tt_setting(a, "speed_list", v);
        changed = 1;
      }
    bx += 14.0f;
  }
  for (k = 0; k < 3; k++)
    if (tt_opt(a, ui_id("tt_caret", k), &bx, y + 44.0f, carets[k], a->tt_caret == k) &&
        a->tt_caret != k) {
      a->tt_caret = k;
      (void)snprintf(v, sizeof(v), "\"%s\"", caret_names[k]);
      tt_setting(a, "speed_caret", v);
    }
  bx += 14.0f;
  if (tt_opt(a, ui_id("tt_live", 0), &bx, y + 44.0f, "live wpm", a->tt_live)) {
    a->tt_live = !a->tt_live;
    tt_setting(a, "speed_live", a->tt_live ? "true" : "false");
  }
  cv_layer(u->cv, 0);
  if (changed) tt_new(a, 0);
}

/* The words: three lines at a time, scrolling as you go, with a cursor that
 * glides. */
static void speed_words(vt_app *a, float x, float y, float w) {
  static int line_of[VT_TT_MAX_WORDS];
  static float col_of[VT_TT_MAX_WORDS];
  vt_ui *u = &a->ui;
  vt_typing *t = &a->tt;
  const vt_font *f = &u->cv->fonts->f[VT_FONT_MONO_LG];
  float adv = vt_text_width(u->cv->fonts, VT_FONT_MONO_LG, "m"), lh = (f->ascent + f->descent) * 1.55f;
  float th = f->ascent + f->descent, scroll, cx = x, cy = y;
  int cols = (int)(w / adv), col = 0, line = 0, i, cur_line, first;
  uint32_t untyped = u->th.text_3; /* zinc-500 */
  if (cols < 10) cols = 10;
  for (i = 0; i < t->n; i++) {
    int len = (int)strlen(t->w[i].target), yl = (int)strlen(t->w[i].typed);
    if (yl > len) len = yl;
    if (col > 0 && col + len > cols) {
      col = 0;
      line++;
    }
    line_of[i] = line;
    col_of[i] = (float)col;
    col += len + 1;
  }
  cur_line = t->cur < t->n ? line_of[t->cur] : line;
  first = cur_line > 0 ? cur_line - 1 : 0;
  scroll = ui_anim(u, ui_id("tt_scroll", 0), 0, (float)first, 14.0f);
  cv_clip_push(u->cv, x - 8.0f, y - 6.0f, w + 16.0f, lh * 3.0f + 4.0f);
  for (i = 0; i < t->n; i++) {
    const vt_tt_word *wd = &t->w[i];
    int tl = (int)strlen(wd->target), yl = (int)strlen(wd->typed), m = tl > yl ? tl : yl, j;
    float wx = x + col_of[i] * adv, wy = y + ((float)line_of[i] - scroll) * lh;
    int passed = i < t->cur || (t->done && i == t->cur);
    if (wy < y - lh || wy > y + lh * 3.0f) continue;
    if (!passed && yl == 0 && i != t->cur && has_chord_word(a, wd->target))
      cv_rect(u->cv, wx, wy + th + 3.0f, (float)tl * adv, 2.0f, VT_R_NONE,
              u->th.glass_hi); /* you have a chord for this */
    for (j = 0; j < m; j++) {
      char ch[2];
      uint32_t c;
      if (j < yl && j < tl) {
        ch[0] = wd->target[j];
        c = wd->typed[j] == wd->target[j] ? u->th.text : u->th.bad;
      } else if (j < yl) {
        ch[0] = wd->typed[j];
        c = ui_mix(u->th.bad, u->th.bg, 0.45f); /* extra: a darker red */
      } else {
        ch[0] = wd->target[j];
        c = untyped;
      }
      ch[1] = '\0';
      cv_text(u->cv, VT_FONT_MONO_LG, wx + (float)j * adv, wy, ch, c);
    }
    if (passed && strcmp(wd->typed, wd->target) != 0 && a->tt.opt.mode != VT_TT_ZEN)
      cv_rect(u->cv, wx, wy + th + 2.0f, (float)m * adv, 2.0f, VT_R_NONE, u->th.bad);
    else if (wd->chorded && yl > 0)
      cv_rect(u->cv, wx, wy + th + 2.0f, (float)m * adv, 2.0f, VT_R_NONE, u->th.good);
    if (i == t->cur && !t->done) {
      cx = wx + (float)yl * adv;
      cy = wy;
    }
  }
  if (!t->done) {
    /* the cursor glides; it blinks only while you are not typing */
    float px = ui_anim(u, ui_id("tt_caret_x", 0), 0, cx, 32.0f);
    float py = ui_anim(u, ui_id("tt_caret_y", 0), 0, cy, 24.0f);
    int blink = !t->started || a->now - a->last_down > 1.0;
    if (a->tt_burst_t > 0.0 && a->now - a->tt_burst_t < 0.5) {
      /* a chord typed the word: a short burst of the achievement colour */
      float age = (float)(a->now - a->tt_burst_t) / 0.5f;
      cv_glow(u->cv, px, py + th * 0.5f, 40.0f + 50.0f * age, ui_fade(u->th.accent, 0.35f * (1.0f - age)));
      a->animating = 1;
    }
    if (!blink || (int)(a->now * 2.0) % 2 == 0) {
      if (a->tt_caret == 1)
        cv_rect(u->cv, px, py, adv, th, VT_R_SM, ui_fade(u->th.text, 0.27f));
      else if (a->tt_caret == 2)
        cv_rect(u->cv, px, py + th, adv, 2.5f, VT_R_NONE, u->th.accent);
      else
        cv_rect(u->cv, px - 1.0f, py, 2.5f, th, VT_R_NONE, u->th.accent);
    }
  }
  cv_clip_pop(u->cv);
}

/* WPM over the test: WPM (white), raw (grey), errors (red), with the
 * numbers of the second under the pointer. */
static void speed_chart(vt_app *a, float x, float y, float w, float h) {
  vt_ui *u = &a->ui;
  const vt_typing *t = &a->tt;
  float gx = x + 48.0f, gy = y + 20.0f, gw = w - 68.0f, gh = h - 48.0f, top = 20.0f, rv;
  int n = t->n_s, k, g;
  char tmp[96];
  card(a, x, y, w, h);
  if (n < 1) return;
  for (k = 0; k < n; k++) {
    if (t->s[k].wpm > top) top = t->s[k].wpm;
    if (t->s[k].raw > top) top = t->s[k].raw;
  }
  top = ceilf(top * 1.1f / 20.0f) * 20.0f;
  for (g = 0; g <= 4; g++) { /* grid and scale */
    float ly = gy + gh - gh * (float)g / 4.0f;
    cv_rect(u->cv, gx, ly, gw, 1.0f, VT_R_NONE, ui_fade(u->th.text, g ? 0.055f : 0.12f));
    (void)snprintf(tmp, sizeof(tmp), "%.0f", (double)(top * (float)g / 4.0f));
    label(a, VT_FONT_SMALL, gx - 10.0f - vt_text_width(u->cv->fonts, VT_FONT_SMALL, tmp),
          ly - 7.0f, tmp, u->th.text_dim);
  }
  (void)snprintf(tmp, sizeof(tmp), "%d s", n);
  label(a, VT_FONT_SMALL, gx + gw - vt_text_width(u->cv->fonts, VT_FONT_SMALL, tmp), gy + gh + 8.0f,
        tmp, u->th.text_dim);
  label(a, VT_FONT_SMALL, gx, gy + gh + 8.0f, "1s", u->th.text_dim);
  /* it draws in from the left */
  rv = (float)((a->now - a->tt_done_at) / 0.7);
  if (rv < 0.0f || rv > 1.0f || u->reduce_motion || u->snap) rv = 1.0f;
  if (rv < 1.0f) a->animating = 1;
  rv = 1.0f - (1.0f - rv) * (1.0f - rv);
#define PX(k) (gx + (n > 1 ? gw * (float)(k) / (float)(n - 1) : gw * 0.5f))
#define PY(v) (gy + gh - gh * ((v) / top))
  {
    float upto = rv * (float)(n - 1);
    int pass;
    for (pass = 0; pass < 2; pass++) {
      uint32_t c = pass ? u->th.accent : u->th.text_3;
      for (k = 0; k + 1 < n && (float)k < upto; k++) {
        float v0 = pass ? t->s[k].wpm : t->s[k].raw, v1 = pass ? t->s[k + 1].wpm : t->s[k + 1].raw;
        float fr = upto - (float)k > 1.0f ? 1.0f : upto - (float)k;
        cv_line(u->cv, PX(k), PY(v0), PX(k) + (PX(k + 1) - PX(k)) * fr,
                PY(v0) + (PY(v1) - PY(v0)) * fr, pass ? 3.0f : 2.0f, c);
      }
      if (n == 1) cv_rect(u->cv, PX(0) - 3.0f, PY(pass ? t->s[0].wpm : t->s[0].raw) - 3.0f,
                          6.0f, 6.0f, 3.0f, c);
    }
    for (k = 0; k < n && (float)k <= upto + 0.5f; k++)
      if (t->s[k].errors > 0) {
        float r = 2.5f + (float)(t->s[k].errors > 4 ? 4 : t->s[k].errors) * 0.8f;
        cv_rect(u->cv, PX(k) - r, gy + 6.0f - r, 2.0f * r, 2.0f * r, r, u->th.bad);
      }
  }
  if (ui_hover(u, gx - 10.0f, gy, gw + 20.0f, gh)) {
    int kk = n > 1 ? (int)((u->in.mx - gx) / gw * (float)(n - 1) + 0.5f) : 0;
    float tx;
    if (kk < 0) kk = 0;
    if (kk >= n) kk = n - 1;
    cv_rect(u->cv, PX(kk), gy, 1.0f, gh, VT_R_NONE, ui_fade(u->th.text, 0.24f));
    (void)snprintf(tmp, sizeof(tmp), "%d s   %.0f wpm   raw %.0f   %d error%s", kk + 1,
             (double)t->s[kk].wpm, (double)t->s[kk].raw, t->s[kk].errors,
             t->s[kk].errors == 1 ? "" : "s");
    tx = PX(kk) + 12.0f;
    if (tx + 260.0f > x + w) tx = PX(kk) - 272.0f;
    cv_layer(u->cv, 1);
    ui_lens_shadow(u, tx, gy + 4.0f, 260.0f, 30.0f, VT_R_SM, 1.0f);
    cv_glass(u->cv, tx, gy + 4.0f, 260.0f, 30.0f, VT_R_SM, u->th.glass_hi);
    label(a, VT_FONT_SMALL, tx + 10.0f, gy + 12.0f, tmp, u->th.text);
    cv_layer(u->cv, 0);
  }
#undef PX
#undef PY
}

static void stat_tile(vt_app *a, float x, float y, float w, const char *value, const char *what) {
  card(a, x, y, w, 64.0f);
  cv_clip_push(a->ui.cv, x, y, w, 64.0f);
  label(a, VT_FONT_HEAD, x + 14.0f, y + 10.0f, value, a->ui.th.text);
  label(a, VT_FONT_SMALL, x + 14.0f, y + 40.0f, what, a->ui.th.text_dim);
  cv_clip_pop(a->ui.cv);
}

static void speed_results(vt_app *a, float x, float y, float w, float h) {
  vt_ui *u = &a->ui;
  vt_tt_result r = vt_tt_result_of(&a->tt, a->now);
  char tmp[160], what[160], mist[256];
  float ch = h - 64.0f * 2.0f - 12.0f - 70.0f, tw;
  int per_row = w >= 980.0f ? 6 : 3, k;
  if (ch > 260.0f) ch = 260.0f;
  if (ch < 140.0f) ch = 140.0f;
  label(a, VT_FONT_BODY, x, y, "wpm", u->th.text_dim);
  (void)snprintf(tmp, sizeof(tmp), "%.0f", r.wpm);
  label(a, VT_FONT_HUGE, x, y + 18.0f, tmp, u->th.text);
  {
    /* better than every saved test: say so */
    size_t si;
    double best = 0.0;
    for (si = 0; si < a->n_speeds; si++)
      if (a->speeds[si].wpm > best) best = a->speeds[si].wpm;
    if (a->n_speeds > 0 && r.wpm > best + 0.5) {
      float bw2 = vt_text_width(u->cv->fonts, VT_FONT_SMALL, "new best") + 20.0f;
      float tw2 = vt_text_width(u->cv->fonts, VT_FONT_HUGE, tmp);
      cv_rect(u->cv, x + tw2 + 12.0f, y + 34.0f, bw2, 22.0f, 11.0f, u->th.accent);
      cv_text_center(u->cv, VT_FONT_SMALL, x + tw2 + 12.0f, y + 34.0f, bw2, 22.0f, "new best",
                     u->th.accent_text);
    }
  }
  label(a, VT_FONT_BODY, x, y + 82.0f, "acc", u->th.text_dim);
  (void)snprintf(tmp, sizeof(tmp), "%.0f %%", r.accuracy);
  label(a, VT_FONT_HUGE, x, y + 100.0f, tmp, u->th.text);
  speed_chart(a, x + 160.0f, y, w - 160.0f, ch);
  y += ch + 12.0f;
  tw = (w - 12.0f * (float)(per_row - 1)) / (float)per_row;
  for (k = 0; k < 6; k++) {
    int row = k / per_row; /* whole rows */
    float tx = x + (float)(k % per_row) * (tw + 12.0f), ty = y + (float)row * 76.0f;
    switch (k) {
      case 0: (void)snprintf(tmp, sizeof(tmp), "%.0f", r.raw); (void)snprintf(what, sizeof(what), "raw wpm"); break;
      case 1: (void)snprintf(tmp, sizeof(tmp), "%.0f %%", r.consistency); (void)snprintf(what, sizeof(what), "consistency"); break;
      case 2:
        (void)snprintf(tmp, sizeof(tmp), "%d/%d/%d/%d", r.correct, r.incorrect, r.extra, r.missed);
        (void)snprintf(what, sizeof(what), "correct / wrong / extra / missed");
        break;
      case 3: (void)snprintf(tmp, sizeof(tmp), "%.1f s", r.seconds); (void)snprintf(what, sizeof(what), "time"); break;
      case 4: {
        int m = a->tt.opt.mode;
        if (m == VT_TT_TIME) (void)snprintf(tmp, sizeof(tmp), "time %d", a->tt.opt.length);
        else if (m == VT_TT_QUOTE)
          (void)snprintf(tmp, sizeof(tmp), "quote %s", a->tt.opt.length == 0 ? "short" : a->tt.opt.length == 1 ? "medium" : "long");
        else if (m == VT_TT_WORDS || m == VT_TT_CHORDS)
          (void)snprintf(tmp, sizeof(tmp), "%s %d", vt_tt_mode_name(m), a->tt.n);
        else (void)snprintf(tmp, sizeof(tmp), "%s", vt_tt_mode_name(m));
        (void)snprintf(what, sizeof(what), "%s%s%s",
                 m == VT_TT_TIME || m == VT_TT_WORDS ? (a->tt.opt.list == VT_TT_CODE ? "code" : a->tt.opt.list == VT_TT_ENGLISH ? "english" : "english 200") : "test",
                 a->tt.opt.punctuation && (m == VT_TT_TIME || m == VT_TT_WORDS) ? " \xc2\xb7 punctuation" : "",
                 a->tt.opt.numbers && (m == VT_TT_TIME || m == VT_TT_WORDS) ? " \xc2\xb7 numbers" : "");
        break;
      }
      default:
        (void)snprintf(tmp, sizeof(tmp), "%d", r.chord_words);
        (void)snprintf(what, sizeof(what), "chorded words \xc2\xb7 %d characters", r.chord_chars);
        break;
    }
    stat_tile(a, tx, ty, tw, tmp, what);
  }
  y += (per_row == 6 ? 76.0f : 152.0f);
  {
    float bx = x;
    int has_mistakes = vt_tt_mistakes(&a->tt, mist, sizeof(mist)) > 0;
    if (ui_button(u, ui_id("tt_next", 0), bx, y, 140.0f, 36.0f, "Next test", 1)) tt_new(a, 0);
    bx += 152.0f;
    if (ui_button(u, ui_id("tt_again", 0), bx, y, 120.0f, 36.0f, "Repeat", 0)) tt_new(a, 1);
    bx += 132.0f;
    if (has_mistakes &&
        ui_button(u, ui_id("tt_mist", 0), bx, y, 170.0f, 36.0f, "Practise mistakes", 0))
      practise_mistakes(a);
    label(a, VT_FONT_SMALL, x + w - vt_text_width(u->cv->fonts, VT_FONT_SMALL,
                                                  "enter  next     esc  repeat     ctrl+shift+p  mistakes"),
          y + 11.0f, "enter  next     esc  repeat     ctrl+shift+p  mistakes", u->th.text_dim);
  }
}

static void screen_speed(vt_app *a, float x, float y, float w, float h) {
  vt_ui *u = &a->ui;
  vt_typing *t = &a->tt;
  float ww = w - 40.0f > 1100.0f ? 1100.0f : w - 40.0f, wx = x + (w - ww) * 0.5f;
  float hide = 1.0f - a->chrome; /* focus mode: the controls slide away */
  char tmp[200];
  cv_translate(u->cv, 0.0f, -110.0f * hide);
  speed_options(a, x, y + 4.0f, w);
  cv_translate(u->cv, 0.0f, 0.0f);
  if (t->opt.mode == VT_TT_CUSTOM && !t->started) {
    /* your own text: type or paste it, then Enter */
    if (ui_text_field(u, ui_id("tt_custom", 0), wx, y + 100.0f, ww - 132.0f, 34.0f, a->tt_custom,
                      sizeof(a->tt_custom), "Type or paste your own text, then press Enter", 0)) {
      tt_new(a, 0);
      u->focus = 0;
    }
    if (ui_button(u, ui_id("tt_custom_go", 0), wx + ww - 120.0f, y + 100.0f, 120.0f, 34.0f, "Use text", 1)) {
      tt_new(a, 0);
      u->focus = 0;
    }
  }
  if (t->done) {
    speed_results(a, x, y + 108.0f, w, h - 108.0f);
    return;
  }
  /* the live line: time left or words done, and live WPM */
  {
    double el = vt_tt_elapsed(t, a->now);
    vt_tt_result r = vt_tt_result_of(t, a->now);
    if (!t->started) {
      (void)snprintf(tmp, sizeof(tmp), "%s", t->opt.mode == VT_TT_ZEN ? "type anything  \xc2\xb7  shift+enter to finish" : "start typing");
    } else if (t->opt.mode == VT_TT_TIME) {
      double left = (double)t->opt.length - el;
      (void)snprintf(tmp, sizeof(tmp), "%.0f", left > 0.0 ? ceil(left) : 0.0);
    } else if (t->opt.mode == VT_TT_ZEN) {
      (void)snprintf(tmp, sizeof(tmp), "%.0f s", el);
    } else {
      (void)snprintf(tmp, sizeof(tmp), "%d/%d", t->cur, t->n);
    }
    label(a, VT_FONT_TITLE, wx, y + 172.0f, tmp, u->th.accent);
    if (t->started && a->tt_live && el > 1.0) {
      (void)snprintf(tmp, sizeof(tmp), "%.0f wpm   %.0f %%", r.wpm, r.accuracy);
      label(a, VT_FONT_HEAD, wx + ww - vt_text_width(u->cv->fonts, VT_FONT_HEAD, tmp), y + 178.0f,
            tmp, u->th.text_dim);
    }
  }
  speed_words(a, wx, y + 224.0f, ww);
  if (a->flash[0] && a->now < a->flash_until)
    label(a, VT_FONT_BODY, wx, y + 224.0f + 160.0f, a->flash, a->flash_ok ? u->th.good : u->th.warn);
  {
    float pa = u->cv->alpha;
    cv_set_alpha(u->cv, pa * a->chrome);
    cv_text_center(u->cv, VT_FONT_SMALL, x, y + h - 26.0f, w, 20.0f,
                   "tab  new test     esc  restart     ctrl+backspace  delete word", u->th.text_dim);
    cv_set_alpha(u->cv, pa);
  }
}

static void set_bool_setting(vt_app *a, const char *key, int on) {
  char err[512], tmp[600];
  if (vt_cfg_set_setting(a->config_path, key, on ? "true" : "false", err, sizeof(err)) == 0) {
    service_cmd(a, "reload");
    load_dict(a);
  } else {
    (void)snprintf(tmp, sizeof(tmp), "Not saved: %.200s", err);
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
  vt_app_suggest(a);
}

/* A word needs this many uses before a chord is suggested for it. */
#define SUGGEST_MIN_COUNT 5

void vt_app_suggest(vt_app *a) {
  a->n_sugg = vt_suggest(&a->corpus, &a->stats, &a->dict, SUGGEST_MIN_COUNT, a->sugg,
                         sizeof(a->sugg) / sizeof(a->sugg[0]));
}

void vt_app_use_suggestion(vt_app *a, int i) {
  const vt_suggestion *sg;
  if (i < 0 || (size_t)i >= a->n_sugg) return;
  sg = &a->sugg[i];
  if (a->recording) rec_finish(a, 0);
  (void)snprintf(a->f_keys, sizeof(a->f_keys), "%s", sg->spec);
  (void)snprintf(a->f_output, sizeof(a->f_output), "%s", sg->word);
  a->f_app[0] = '\0';
  a->f_action = 0; /* text */
  a->f_sequence = 0;
  a->screen = VT_SCREEN_CHORDS;
  a->page_scroll[VT_SCREEN_CHORDS] = 0.0f;
  flash(a, 1, "Suggested keys are filled in: change them if you like, then Add.");
}

/* One suggestion as a line: the word, how often, the keys, the saving. */
static void suggestion_row(vt_app *a, int i, float x, float y, float w) {
  vt_ui *u = &a->ui;
  const vt_suggestion *sg = &a->sugg[i];
  char tmp[160];
  float kx = x + 170.0f;
  label(a, VT_FONT_BODY, x, y + 8.0f, sg->word, u->th.text);
  (void)snprintf(tmp, sizeof(tmp), "%llu\xc3\x97", (unsigned long long)sg->count);
  label(a, VT_FONT_SMALL, x + 120.0f, y + 10.0f, tmp, u->th.text_dim);
  label(a, VT_FONT_BODY, kx, y + 8.0f, sg->spec, u->th.accent);
  (void)snprintf(tmp, sizeof(tmp), "%llu key presses saved%s", (unsigned long long)sg->saved,
           sg->risk >= 2 ? "  \xc2\xb7  may fire while typing" : "");
  label(a, VT_FONT_SMALL, kx + 110.0f, y + 10.0f, tmp,
        sg->risk >= 2 ? u->th.warn : u->th.text_dim);
  if (ui_button(u, ui_id("sugg_add", i), x + w - 90.0f, y, 90.0f, 34.0f, "Add", 0))
    vt_app_use_suggestion(a, i);
}

static void tile(vt_app *a, float x, float y, float w, const char *value, const char *what) {
  section(a, x, y, w, 84.0f); /* Stats has no cards */
  label(a, VT_FONT_TITLE, x + 20.0f, y + 12.0f, value, a->ui.th.text);
  label(a, VT_FONT_SMALL, x + 20.0f, y + 54.0f, what, a->ui.th.text_dim);
}

static float screen_stats(vt_app *a, float page_x, float y, float page_w, float h) {
  /* No cards on this page: sections sit on the page under their headings.
   * The layout keeps the old cards' 20 px inset, widened so it lines up
   * with the page's edge. */
  const float x = page_x - 20.0f, w = page_w + 40.0f;
  vt_ui *u = &a->ui;
  char tmp[256];
  float cy = y, tw = (w - 3.0f * 16.0f) / 4.0f;
  vt_stats_day *today;
  uint64_t best = 0, max_day = 1;
  int i;
  size_t k;

  if (!a->dict.settings.stats_enabled) {
    section(a, x, cy, w, 190.0f);
    label(a, VT_FONT_HEAD, x + 20.0f, cy + 24.0f, "Statistics are off", u->th.text);
    {
      char l1[256], l2[256];
      int n = wrap2(a, VT_FONT_BODY,
                    "Turn them on to see keystrokes saved, chords per day, your speed over time, a "
                    "key heatmap and chords suggested for words you type often.",
                    w - 40.0f, l1, l2, sizeof(l1));
      label(a, VT_FONT_BODY, x + 20.0f, cy + 60.0f, l1, u->th.text_dim);
      if (n > 1) label(a, VT_FONT_BODY, x + 20.0f, cy + 84.0f, l2, u->th.text_dim);
    }
    if (ui_button(u, ui_id("stats_on", 0), x + 20.0f, cy + 116.0f, 200.0f, HARC_SIZE_TAP,
                  "Turn on statistics", 1))
      set_bool_setting(a, "stats", 1);
    return cy + 190.0f;
  }
  if (a->now >= a->next_stats_load) load_stats(a);
  today = vt_stats_day_for(&a->stats, time(NULL));
  for (k = 0; k < a->n_speeds; k++)
    if (a->speeds[k].wpm > (double)best) best = (uint64_t)(a->speeds[k].wpm + 0.5);

  (void)snprintf(tmp, sizeof(tmp), "%llu", (unsigned long long)(today ? today->saved : 0));
  tile(a, x, cy, tw, tmp, "keystrokes saved today");
  (void)snprintf(tmp, sizeof(tmp), "%llu", (unsigned long long)(today ? today->chords : 0));
  tile(a, x + tw + 16.0f, cy, tw, tmp, "chords today");
  (void)snprintf(tmp, sizeof(tmp), "%llu", (unsigned long long)vt_stats_total_saved(&a->stats));
  tile(a, x + 2.0f * (tw + 16.0f), cy, tw, tmp, "keystrokes saved in total");
  (void)snprintf(tmp, sizeof(tmp), "%llu", (unsigned long long)best);
  tile(a, x + 3.0f * (tw + 16.0f), cy, tw, best ? tmp : "-", "best speed test (WPM)");
  cy += 100.0f;

  /* words you type often that have no chord yet */
  {
    float sh = 60.0f + (a->n_sugg ? 42.0f * (float)a->n_sugg : 34.0f);
    size_t si;
    section(a, x, cy, w, sh);
    label(a, VT_FONT_HEAD, x + 20.0f, cy + 14.0f, "Suggested chords", u->th.text);
    label(a, VT_FONT_SMALL, after_heading(a, x + 20.0f, "Suggested chords"), cy + 20.0f,
          "Common words you type often that have no chord yet.", u->th.text_dim);
    if (a->n_sugg == 0)
      label(a, VT_FONT_BODY, x + 20.0f, cy + 54.0f,
            "Nothing yet: keep typing, and words you use a lot show up here.", u->th.text_dim);
    for (si = 0; si < a->n_sugg; si++)
      suggestion_row(a, (int)si, x + 20.0f, cy + 50.0f + 42.0f * (float)si, w - 40.0f);
    cy += sh + 16.0f;
  }

  /* chords per day, last 14 days */
  {
    /* two columns, on the same lines as the tiles above */
    float cw = 2.0f * tw + 16.0f, ch = h * 0.3f, bx = x + 20.0f, bw = (cw - 40.0f) / 14.0f;
    size_t first = a->stats.n_days > 14 ? a->stats.n_days - 14 : 0;
    if (ch < 190.0f) ch = 190.0f; /* taller on big windows */
    if (ch > 320.0f) ch = 320.0f;
    section(a, x, cy, cw, ch);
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
    section(a, x + cw + 16.0f, cy, w - cw - 16.0f, ch);
    label(a, VT_FONT_HEAD, x + cw + 36.0f, cy + 14.0f, "Most used", u->th.text);
    for (k = 0; k < a->stats.n_chords && k < 5; k++) {
      float ry = cy + 52.0f + (float)k * 26.0f;
      char o[64];
      (void)snprintf(tmp, sizeof(tmp), "%llu", (unsigned long long)a->stats.chords[k].count);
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
    /* the same two columns as the row above */
    float lw = 2.0f * tw + 16.0f, unit = (lw - 40.0f) / 15.0f, kw, ch;
    float sx = x + lw + 16.0f, sw = w - lw - 16.0f;
    if (unit > 46.0f) unit = 46.0f;
    if (unit < 22.0f) unit = 22.0f;
    kw = ui_keyboard_width(unit);
    ch = 5.0f * unit + 64.0f;
    section(a, x, cy, lw, ch);
    label(a, VT_FONT_HEAD, x + 20.0f, cy + 14.0f, "Key heatmap", u->th.text);
    ui_keyboard_heat(u, x + (lw - kw) * 0.5f, cy + 48.0f, unit, a->stats.key_counts);
    section(a, sx, cy, sw, ch);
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
      (void)snprintf(tmp, sizeof(tmp), "last %.0f WPM   \xc2\xb7   white = used chords",
               a->speeds[a->n_speeds - 1].wpm);
      label(a, VT_FONT_SMALL, gx, cy + ch - 30.0f, tmp, u->th.text_dim);
    }
    cy += ch + 16.0f;
  }

  if (ui_button(u, ui_id("stats_off", 0), page_x, cy, 150.0f, 34.0f, "Turn off", 0))
    set_bool_setting(a, "stats", 0);
  if (ui_button(u, ui_id("stats_del", 0), page_x + 160.0f, cy, 180.0f, 34.0f, "Delete statistics",
                0)) {
    char *r = vt_ipc_request(a->socket_path, "stats-reset", 1000);
    if (!r) (void)remove(a->stats_path);
    free(r);
    (void)remove(a->speed_path);
    load_stats(a);
    flash(a, 1, "Statistics deleted");
  }
  if (a->flash[0] && a->now < a->flash_until)
    label(a, VT_FONT_BODY, page_x + 360.0f, cy + 8.0f, a->flash, a->flash_ok ? u->th.good : u->th.bad);
  label(a, VT_FONT_SMALL, page_x, cy + 50.0f,
        "Only counts are kept: never what you type or in which order, and words only from "
        "the built-in list of common ones. Stored in your config folder.",
        u->th.text_dim);
  return cy + 70.0f;
}

/* ---- Home ------------------------------------------------------------------- */

/* A day as the statistics file writes it: YYYY-MM-DD, local time. */
static void day_string(time_t t, char out[16]) {
  struct tm *tmv = localtime(&t); /* the window is single-threaded */
  if (!tmv || !strftime(out, 16, "%Y-%m-%d", tmv)) out[0] = '\0';
}

/* Days in a row (to today, or to yesterday if nothing yet today) with
 * at least one chord. */
static int chord_streak(const vt_app *a) {
  int d, streak = 0;
  time_t now = time(NULL);
  for (d = 0; d < 400; d++) {
    char date[16];
    time_t t = now - (time_t)d * 86400;
    size_t i;
    int found = 0;
    day_string(t, date);
    for (i = 0; i < a->stats.n_days; i++)
      if (!strcmp(a->stats.days[i].date, date) && a->stats.days[i].chords > 0) found = 1;
    if (found) streak++;
    else if (d > 0) break;
  }
  return streak;
}

static void check_mark(vt_app *a, float x, float y, int done) {
  vt_ui *u = &a->ui;
  if (done) {
    cv_rect(u->cv, x, y, 20.0f, 20.0f, 10.0f, u->th.accent);
    cv_line(u->cv, x + 5.5f, y + 10.5f, x + 8.5f, y + 13.5f, 2.0f, u->th.accent_text);
    cv_line(u->cv, x + 8.5f, y + 13.5f, x + 14.5f, y + 6.5f, 2.0f, u->th.accent_text);
  } else {
    cv_rect(u->cv, x, y, 20.0f, 20.0f, 10.0f, u->th.glass_hi);
  }
}

/* ---- Check setup ----------------------------------------------------- */

static void mark_verified(vt_app *a) {
  if (a->setup_verified) return;
  a->setup_verified = 1;
  if (a->n_items) save_progress(a); /* never with no chords loaded: that would drop progress */
}

void vt_app_setup(vt_app *a, int open) {
  a->setup_open = open;
  if (open) {
    a->palette_open = 0;
    a->lesson_picker = 0;
    if (a->recording) rec_finish(a, 0);
    a->setup_typed[0] = '\0';
    a->setup_local = 0;
    a->setup_keys0 = a->keys;
    a->setup_fired0 = a->fired;
    a->setup_last_type = 0.0;
    a->setup_keys_ok = a->setup_chord_ok = 0;
    a->next_checks = 0.0; /* now */
    a->next_poll = a->now;
    a->ui.focus = ui_id("setup_type", 0);
  } else {
    a->ui.focus = 0;
  }
  /* the practice hold ends: a chord must be able to fire for the test */
  want_pause(a, a->focused && vt_app_captures_keys(a));
}

/* Follows the two live tests against what the service last reported. */
static void setup_update(vt_app *a) {
  if (!a->setup_open || !a->service_up) return;
  if (a->keys_known && a->keys < a->setup_keys0) a->setup_keys0 = a->keys; /* restarted */
  if (a->fired < a->setup_fired0) a->setup_fired0 = a->fired;
  if (a->fired > a->setup_fired0) {
    a->setup_chord_ok = 1;
    a->setup_keys_ok = 1; /* a chord is keys arriving, too */
  }
  if (a->keys_known && a->setup_local >= 5 &&
      (a->keys - a->setup_keys0) * 2 >= (unsigned long)a->setup_local)
    a->setup_keys_ok = 1;
  if (a->setup_keys_ok && a->setup_chord_ok) mark_verified(a);
}

static int setup_access_level(const vt_app *a, const char **why) {
  int i, level = VT_SETUP_OK;
  *why = NULL;
  if (!strcmp(a->state, "waiting") ||
      (a->input_error[0] && !strstr(a->input_error, "Secure Keyboard Entry"))) {
    *why = a->input_error[0] ? a->input_error : "VibeType cannot read the keyboard.";
    return VT_SETUP_FAIL;
  }
  for (i = 0; i < a->n_checks; i++) {
    if (a->checks[i].level == VT_DOCTOR_FAIL) {
      *why = a->checks[i].msg;
      return VT_SETUP_FAIL;
    }
    if (a->checks[i].level == VT_DOCTOR_WARN && level == VT_SETUP_OK) {
      *why = a->checks[i].msg;
      level = VT_SETUP_WARN;
    }
  }
  return level;
}

int vt_app_setup_row(const vt_app *a, int row) {
  const char *why;
  if (row == 0) return a->service_up ? VT_SETUP_OK : VT_SETUP_FAIL;
  if (!a->service_up) return VT_SETUP_WAIT;
  switch (row) {
    case 1: return setup_access_level(a, &why);
    case 2: return strstr(a->input_error, "Secure Keyboard Entry") ? VT_SETUP_WARN : VT_SETUP_OK;
    case 3:
      if (a->setup_keys_ok) return VT_SETUP_OK;
      /* plenty typed, the service has had time to report, and saw almost nothing */
      if (a->keys_known && a->setup_local >= 8 && a->now - a->setup_last_type > 1.2 &&
          a->keys - a->setup_keys0 < 2)
        return VT_SETUP_FAIL;
      return VT_SETUP_WAIT;
    case 4: return a->setup_chord_ok ? VT_SETUP_OK : VT_SETUP_WAIT;
    default: return VT_SETUP_WAIT;
  }
}

/* The chord the panel asks you to try: the first one you practise. */
static int setup_chord(const vt_app *a) {
  size_t i;
  if (a->n_items > 0) return a->items[0].entry;
  for (i = 0; i < a->dict.n_entries; i++)
    if (a->dict.entries[i].kind == VT_ENTRY_CHORD) return (int)i;
  return -1;
}

static void setup_status_dot(vt_app *a, float x, float y, int st) {
  vt_ui *u = &a->ui;
  uint32_t c;
  if (st == VT_SETUP_OK) {
    check_mark(a, x, y, 1);
    return;
  }
  c = st == VT_SETUP_FAIL ? u->th.bad : st == VT_SETUP_WARN ? u->th.warn : u->th.text_dim;
  if (st == VT_SETUP_WAIT) {
    cv_rect(u->cv, x, y, 20.0f, 20.0f, 10.0f, ui_fade(c, 0.35f));
  } else {
    cv_rect(u->cv, x, y, 20.0f, 20.0f, 10.0f, c);
    cv_text_center(u->cv, VT_FONT_BODY, x, y, 20.0f, 20.0f, "!", u->th.accent_text);
  }
}

/* Wraps s into at most two lines that fit width w; returns the lines used. */
static int wrap2(vt_app *a, int font, const char *s, float w, char *l1, char *l2, size_t cap) {
  size_t n = strlen(s), cut = n, i;
  l1[0] = l2[0] = '\0';
  if (vt_text_width(a->ui.cv->fonts, font, s) <= w) {
    (void)snprintf(l1, cap, "%s", s);
    return 1;
  }
  for (i = 1; i < n && i < cap; i++) {
    char tmp[512];
    if (s[i] != ' ') continue;
    (void)snprintf(tmp, sizeof(tmp), "%.*s", (int)i, s);
    if (vt_text_width(a->ui.cv->fonts, font, tmp) > w) break;
    cut = i;
  }
  if (cut >= n) cut = n < cap - 1 ? n : cap - 1;
  (void)snprintf(l1, cap, "%.*s", (int)cut, s);
  (void)snprintf(l2, cap, "%s", s + cut + (s[cut] == ' '));
  return 2;
}

/* Check setup: one row per thing chords need, each with a live tick and a
 * way to fix it; two live tests show typing and a chord reaching VibeType. */
static void setup_panel(vt_app *a, float w, float h) {
  vt_ui *u = &a->ui;
  vt_canvas *cv = u->cv;
  static const char *const titles[VT_SETUP_ROWS] = {
      "VibeType is running", "Keyboard access", "No app is hiding typing",
      "Typing reaches VibeType", "A chord fires"};
  float pw = w - 120.0f > 760.0f ? 760.0f : w - 120.0f, px = (w - pw) * 0.5f, py = 48.0f;
  float ph = 0.0f, ry, bx = px + pw - 24.0f - 150.0f;
  float tw = pw - 24.0f - 56.0f - 170.0f; /* room for the words */
  uint32_t fid = ui_id("setup_type", 0);
  int r, all = 1, chord = setup_chord(a);
  char l1[256], l2[256], tmp[400];
  if (!a->setup_open) return;
  if (u->in.keys & UI_KEY_ESCAPE) {
    vt_app_setup(a, 0);
    return;
  }
  if (a->now >= a->next_checks && a->service_up) load_checks(a);
  if (u->in.ntext > 0) {
    a->setup_local += u->in.ntext;
    a->setup_last_type = a->now;
  }
  setup_update(a);
  ph = 96.0f + 5.0f * 70.0f + 48.0f + 64.0f;
  if (ph > h - 2.0f * py) ph = h - 2.0f * py;
  if (u->in.mouse_pressed && !ui_hover(u, px, py, pw, ph)) {
    vt_app_setup(a, 0);
    return;
  }
  cv_layer(cv, 1);
  overlay(a, w, h, px, py, pw, ph, 1);
  label(a, VT_FONT_HEAD, px + 24.0f, py + 20.0f, "Check setup", u->th.text);
  label(a, VT_FONT_SMALL, px + 24.0f, py + 50.0f,
        "These checks are made by the VibeType service itself, which has its own permissions.",
        u->th.text_dim);
  ry = py + 92.0f;
  for (r = 0; r < VT_SETUP_ROWS; r++) {
    int st = vt_app_setup_row(a, r), lines;
    const char *detail, *act = NULL;
    float rh = r == 3 ? 118.0f : 70.0f;
    if (st != VT_SETUP_OK) all = 0;
    switch (r) {
      case 0:
        detail = st == VT_SETUP_OK ? "It runs in the background and starts when you log in."
                                   : "It is not running, so chords only work in this window.";
        if (st != VT_SETUP_OK) act = "Start VibeType";
        break;
      case 1: {
        const char *why;
        if (st == VT_SETUP_WAIT) detail = "Needs the service.";
        else if (setup_access_level(a, &why) == VT_SETUP_OK)
          detail = "It can read the keyboard and type for you.";
        else detail = why;
#if defined(__APPLE__)
        if (st == VT_SETUP_FAIL) act = "Open settings";
#endif
        break;
      }
      case 2:
        detail = st == VT_SETUP_WARN ? a->input_error
                 : st == VT_SETUP_OK ? "Nothing has Secure Keyboard Entry or similar switched on."
                                     : "Needs the service.";
        break;
      case 3:
        if (st == VT_SETUP_OK) detail = "The service sees what you type.";
        else if (st == VT_SETUP_FAIL) {
          (void)snprintf(tmp, sizeof(tmp),
                   "You typed %d letters but the service saw almost none, so it has no "
                   "access to typing: fix Keyboard access above.",
                   a->setup_local);
          detail = tmp;
        } else if (!a->service_up) detail = "Needs the service.";
        else if (!a->keys_known) detail = "Restart VibeType to use this test.";
        else if (a->setup_local > 0) detail = "Keep typing a few more letters.";
        else detail = "Type a few letters in the box below.";
        break;
      default:
        if (st == VT_SETUP_OK) detail = "Chords work. You are all set.";
        else if (chord < 0) {
          detail = "You have no chords yet: switch on English basics.";
          act = "Switch on";
        } else {
          char keys[160], out[96];
          keys_text(&a->dict.entries[chord], keys, sizeof(keys));
          one_line(a->dict.entries[chord].payload, out, sizeof(out));
          (void)snprintf(tmp, sizeof(tmp), "Press %s together: it types \"%s\".", keys, out);
          detail = a->service_up ? tmp : "Needs the service.";
        }
        break;
    }
    setup_status_dot(a, px + 24.0f, ry + 4.0f, st);
    label(a, VT_FONT_BODY, px + 60.0f, ry + 4.0f, titles[r],
          st == VT_SETUP_OK ? u->th.text_dim : u->th.text);
    lines = wrap2(a, VT_FONT_SMALL, detail, tw, l1, l2, sizeof(l1));
    label(a, VT_FONT_SMALL, px + 60.0f, ry + 28.0f, l1,
          st == VT_SETUP_FAIL ? u->th.bad : st == VT_SETUP_WARN ? u->th.warn : u->th.text_dim);
    if (lines > 1) {
      cv_clip_push(cv, px + 60.0f, ry + 44.0f, tw, 20.0f);
      label(a, VT_FONT_SMALL, px + 60.0f, ry + 46.0f, l2,
            st == VT_SETUP_FAIL ? u->th.bad : st == VT_SETUP_WARN ? u->th.warn : u->th.text_dim);
      cv_clip_pop(cv);
    }
    if (act && ui_button(u, ui_id("setup_fix", (uint32_t)r), bx, ry, 150.0f, 34.0f, act, 1)) {
      if (r == 0) fix_service(a, 0);
      else if (r == 4) enable_english(a);
#if defined(__APPLE__)
      else if (strstr(detail, "Input Monitoring"))
        vt_platform_open(
            "x-apple.systempreferences:com.apple.preference.security?Privacy_ListenEvent");
      else
        vt_platform_open(
            "x-apple.systempreferences:com.apple.preference.security?Privacy_Accessibility");
#endif
    }
    if (r == 3) {
      if (strlen(a->setup_typed) > 40) memmove(a->setup_typed, a->setup_typed + 20,
                                               strlen(a->setup_typed + 20) + 1);
      if (!u->focus_visible || !u->focus) u->focus = fid; /* unless Tab took it elsewhere */
      ui_text_field(u, fid, px + 60.0f, ry + 66.0f, pw - 84.0f - 170.0f + 150.0f, 38.0f,
                    a->setup_typed, sizeof(a->setup_typed), "Type here", 0);
    }
    ry += rh;
  }
  if (all) label(a, VT_FONT_BODY, px + 24.0f, py + ph - 48.0f, "Everything works.", u->th.good);
  if (ui_button(u, ui_id("setup_close", 0), px + pw - 24.0f - 150.0f, py + ph - 56.0f, 150.0f,
                36.0f, "Close (Esc)", 0))
    vt_app_setup(a, 0);
  cv_layer(cv, 0);
}

/* The first page: what to do next and how you are doing, as tiles. */
static float screen_home(vt_app *a, float page_x, float y, float page_w, float h) {
  /* No cards on this page: sections sit on the page under their headings.
   * The layout keeps the old cards' 20 px inset, widened so it lines up
   * with the page's edge. */
  const float x = page_x - 20.0f, w = page_w + 40.0f;
  vt_ui *u = &a->ui;
  char tmp[256];
  float cy = y, half = (w - 16.0f) * 0.5f;
  int running = !strcmp(a->state, "running") && !a->input_error[0], have = a->n_items > 0;
  int practised = 0, i, primary_used = 0; /* Harc: one filled button per view */
  (void)h;
  if (a->now >= a->next_stats_load) load_stats(a);
  for (i = 0; i < a->n_items; i++)
    if (a->items[i].attempts > 0) practised = 1;

  /* Get started, until everything is set up */
  if (!(running && have && practised)) {
    static const char *const steps[3] = {"Check your setup: typing and a chord reach VibeType",
                                         "Get some chords: switch on English basics",
                                         "Do your first practice"};
    int done[3];
    done[0] = running && a->setup_verified;
    done[1] = have;
    done[2] = practised;
    section(a, x, cy, w, 60.0f + 3.0f * 46.0f);
    label(a, VT_FONT_HEAD, x + 20.0f, cy + 16.0f, "Get started", u->th.text);
    label(a, VT_FONT_SMALL, after_heading(a, x + 20.0f, "Get started"), cy + 22.0f,
          "Three steps, then you are chording.", u->th.text_dim);
    for (i = 0; i < 3; i++) {
      float ry = cy + 56.0f + 46.0f * (float)i;
      check_mark(a, x + 20.0f, ry + 8.0f, done[i]);
      label(a, VT_FONT_BODY, x + 54.0f, ry + 9.0f, steps[i], done[i] ? u->th.text_dim : u->th.text);
      if (!done[i]) {
        int is_primary = !primary_used, blocked = !strcmp(a->state, "waiting") || (a->service_up && a->input_error[0]);
        const char *act = i == 0 ? (a->service_up ? (blocked ? "Fix it" : "Check setup")
                                                  : "Start VibeType")
                          : i == 1 ? "Switch on"
                                   : "Practise";
        /* Harc: one filled button per view, for the first step to do */
        primary_used = 1;
        if (ui_button(u, ui_id("home_step", i), x + w - 160.0f, ry, 140.0f, 34.0f, act,
                      is_primary)) {
          if (i == 0) {
            if (a->service_up) vt_app_setup(a, 1);
            else fix_service(a, 0);
          }
          else if (i == 1) enable_english(a);
          else a->screen = VT_SCREEN_PRACTICE;
        }
      }
    }
    cy += 60.0f + 3.0f * 46.0f + 16.0f;
  }

  /* a chord worth making: the suggestion that would save the most */
  if (a->dict.settings.stats_enabled && a->n_sugg > 0 && a->sugg[0].saved >= 50) {
    const vt_suggestion *sg = &a->sugg[0];
    section(a, x, cy, w, 58.0f);
    (void)snprintf(tmp, sizeof(tmp), "You typed \"%s\" %llu times. Chorded as %s, that is %llu key presses saved.",
             sg->word, (unsigned long long)sg->count, sg->spec, (unsigned long long)sg->saved);
    cv_clip_push(u->cv, x + 20.0f, cy, w - 290.0f, 58.0f);
    label(a, VT_FONT_BODY, x + 20.0f, cy + 20.0f, tmp, u->th.text);
    cv_clip_pop(u->cv);
    if (ui_button(u, ui_id("home_sugg_all", 0), x + w - 260.0f, cy + 12.0f, 110.0f, 34.0f,
                  "All ideas", 0))
      a->screen = VT_SCREEN_STATS;
    if (ui_button(u, ui_id("home_sugg", 0), x + w - 140.0f, cy + 12.0f, 120.0f, 34.0f,
                  "Chord it", !primary_used))
      vt_app_use_suggestion(a, 0);
    primary_used = 1;
    cy += 58.0f + 16.0f;
  }

  /* Next lesson | today and streak */
  {
    float lh = 200.0f;
    section(a, x, cy, half, lh);
    label(a, VT_FONT_HEAD, x + 20.0f, cy + 16.0f, "Next lesson", u->th.text);
    if (a->n_items > 0) {
      int lesson = vt_app_next_lesson(a), lessons = vt_app_lesson_count(a), fam = 0, k;
      float bw = half - 40.0f;
      char btn[48];
      for (i = 0; i < a->n_items; i++)
        if (a->items[i].box >= 2) fam++;
      (void)snprintf(tmp, sizeof(tmp), "Lesson %d of %d", lesson + 1, lessons);
      for (k = 0; k < 3; k++)
        draw_star(a, x + half - 84.0f + (float)k * 22.0f, cy + 30.0f, 8.0f,
                  k < a->lessons[lesson].stars);
      label(a, VT_FONT_TITLE, x + 20.0f, cy + 50.0f, tmp, u->th.text);
      cv_rect(u->cv, x + 20.0f, cy + 96.0f, bw, 6.0f, 3.0f, u->th.glass_hi);
      if (fam > 0)
        cv_rect(u->cv, x + 20.0f, cy + 96.0f, bw * (float)fam / (float)a->n_items, 6.0f, 3.0f,
                u->th.accent);
      (void)snprintf(tmp, sizeof(tmp), "%d of %d chords familiar", fam, a->n_items);
      label(a, VT_FONT_SMALL, x + 20.0f, cy + 112.0f, tmp, u->th.text_dim);
      (void)snprintf(btn, sizeof(btn), "Continue lesson %d", lesson + 1);
      if (ui_button(u, ui_id("home_practise", 0), x + 20.0f, cy + lh - 54.0f, 200.0f, 36.0f, btn,
                    !primary_used)) {
        a->screen = VT_SCREEN_PRACTICE;
        vt_app_lesson_start(a, lesson);
      }
    } else {
      label(a, VT_FONT_BODY, x + 20.0f, cy + 54.0f,
            "No chords yet. Start with 100 common English words.", u->th.text_dim);
      if (ui_button(u, ui_id("home_en", 0), x + 20.0f, cy + lh - 54.0f, 240.0f, 36.0f,
                    "Start with English basics", !primary_used))
        enable_english(a);
    }
    {
      float rx = x + half + 16.0f, th2 = (lh - 16.0f) * 0.5f;
      section(a, rx, cy, half, th2);
      if (a->dict.settings.stats_enabled) {
        vt_stats_day *today = NULL;
        char date[16];
        time_t t = time(NULL);
        size_t k;
        day_string(t, date);
        for (k = 0; k < a->stats.n_days; k++)
          if (!strcmp(a->stats.days[k].date, date)) today = &a->stats.days[k];
        (void)snprintf(tmp, sizeof(tmp), "%llu", (unsigned long long)(today ? today->chords : 0));
        label(a, VT_FONT_TITLE, rx + 20.0f, cy + 16.0f, tmp, u->th.text);
        (void)snprintf(tmp, sizeof(tmp), "chords today  \xc2\xb7  %llu keystrokes saved",
                 (unsigned long long)(today ? today->saved : 0));
        label(a, VT_FONT_SMALL, rx + 20.0f, cy + 54.0f, tmp, u->th.text_dim);
      } else {
        label(a, VT_FONT_HEAD, rx + 20.0f, cy + 16.0f, "Today", u->th.text);
        label(a, VT_FONT_SMALL, rx + 20.0f, cy + 50.0f, "Turn on statistics to see your day here.",
              u->th.text_dim);
        if (ui_button(u, ui_id("home_stats", 0), rx + half - 120.0f, cy + 14.0f, 100.0f, 32.0f,
                      "Turn on", 0))
          set_bool_setting(a, "stats", 1);
      }
      section(a, rx, cy + th2 + 16.0f, half, th2);
      {
        int st = a->dict.settings.stats_enabled ? chord_streak(a) : 0, d;
        float sy = cy + th2 + 16.0f;
        (void)snprintf(tmp, sizeof(tmp), "%d", st);
        label(a, VT_FONT_TITLE, rx + 20.0f, sy + 16.0f, tmp, u->th.text);
        label(a, VT_FONT_SMALL, rx + 20.0f, sy + 54.0f,
              st == 1 ? "day in a row with chords" : "days in a row with chords", u->th.text_dim);
        /* the last two weeks, a dot a day */
        for (d = 0; d < 14; d++) {
          time_t t = time(NULL) - (time_t)(13 - d) * 86400;
          char date[16];
          size_t k;
          int on = 0;
          day_string(t, date);
          for (k = 0; k < a->stats.n_days; k++)
            if (!strcmp(a->stats.days[k].date, date) && a->stats.days[k].chords > 0) on = 1;
          cv_rect(u->cv, rx + half - 20.0f - (float)(14 - d) * 14.0f, sy + 26.0f, 10.0f, 10.0f, 3.0f,
                  on ? u->th.accent : u->th.glass_hi);
        }
      }
    }
    cy += lh + 16.0f;
  }

  /* Speed | top chords */
  {
    float sh = 190.0f, rx = x + half + 16.0f;
    size_t k;
    section(a, x, cy, half, sh);
    label(a, VT_FONT_HEAD, x + 20.0f, cy + 16.0f, "Speed", u->th.text);
    if (a->n_speeds > 0) {
      double best = 0.0, top = 1.0;
      float gx = x + 200.0f, gw = half - 220.0f, gy = cy + 52.0f, gh = sh - 110.0f;
      for (k = 0; k < a->n_speeds; k++) {
        if (a->speeds[k].wpm > best) best = a->speeds[k].wpm;
      }
      top = best * 1.1 + 1.0;
      (void)snprintf(tmp, sizeof(tmp), "%.0f", a->speeds[a->n_speeds - 1].wpm);
      label(a, VT_FONT_HUGE, x + 20.0f, cy + 48.0f, tmp, u->th.text);
      (void)snprintf(tmp, sizeof(tmp), "last wpm  \xc2\xb7  best %.0f", best);
      label(a, VT_FONT_SMALL, x + 20.0f, cy + 108.0f, tmp, u->th.text_dim);
      for (k = 0; k + 1 < a->n_speeds && gw > 40.0f; k++) {
        float f0 = (float)k / (float)(a->n_speeds - 1), f1 = (float)(k + 1) / (float)(a->n_speeds - 1);
        cv_line(u->cv, gx + gw * f0, gy + gh - gh * (float)(a->speeds[k].wpm / top),
                gx + gw * f1, gy + gh - gh * (float)(a->speeds[k + 1].wpm / top), 2.5f,
                u->th.accent);
      }
    } else {
      label(a, VT_FONT_BODY, x + 20.0f, cy + 54.0f, "How fast are you, with chords?",
            u->th.text_dim);
    }
    if (ui_button(u, ui_id("home_test", 0), x + 20.0f, cy + sh - 54.0f, 140.0f, 36.0f,
                  "Take a test", 0)) {
      a->screen = VT_SCREEN_SPEED;
      tt_new(a, 0);
    }
    section(a, rx, cy, half, sh);
    label(a, VT_FONT_HEAD, rx + 20.0f, cy + 16.0f,
          a->stats.n_chords ? "Most used" : "Your chords", u->th.text);
    {
      int shown = 0;
      float ry = cy + 54.0f;
      if (a->stats.n_chords) {
        for (k = 0; k < a->stats.n_chords && shown < 4; k++, shown++, ry += 28.0f) {
          label(a, VT_FONT_BODY, rx + 20.0f, ry, a->stats.chords[k].spec, u->th.text);
          cv_clip_push(u->cv, rx + 150.0f, ry - 4.0f, half - 240.0f, 24.0f);
          label(a, VT_FONT_BODY, rx + 150.0f, ry, a->stats.chords[k].output, u->th.text_dim);
          cv_clip_pop(u->cv);
          (void)snprintf(tmp, sizeof(tmp), "%llu", (unsigned long long)a->stats.chords[k].count);
          label(a, VT_FONT_BODY, rx + half - 20.0f - vt_text_width(u->cv->fonts, VT_FONT_BODY, tmp),
                ry, tmp, u->th.text_dim);
        }
      } else {
        for (k = 0; k < a->dict.n_entries && shown < 4; k++) {
          const vt_entry *e = &a->dict.entries[k];
          char keys[160], out[200];
          if (e->kind != VT_ENTRY_CHORD) continue;
          keys_text(e, keys, sizeof(keys));
          one_line(e->payload, out, sizeof(out));
          label(a, VT_FONT_BODY, rx + 20.0f, ry, keys, u->th.text);
          cv_clip_push(u->cv, rx + 150.0f, ry - 4.0f, half - 170.0f, 24.0f);
          label(a, VT_FONT_BODY, rx + 150.0f, ry, out, u->th.text_dim);
          cv_clip_pop(u->cv);
          shown++;
          ry += 28.0f;
        }
        if (shown == 0)
          label(a, VT_FONT_BODY, rx + 20.0f, ry, "None yet.", u->th.text_dim);
      }
    }
    cy += sh + 16.0f;
  }
  label(a, VT_FONT_SMALL, page_x, cy, "Search anything:  " VT_PALETTE_KEYS, u->th.text_dim);
  return cy + 24.0f;
}

static float screen_settings(vt_app *a, float x, float y, float w, float h) {
  vt_ui *u = &a->ui;
  char tmp[512];
  float cy = y;
  uint32_t state_color;
  (void)h;
  /* Settings sit on the page itself, one section under another with its
   * heading, not each in a card: the sections' 20 px inset lines up with
   * the page's edge. */
  x -= 20.0f;
  w += 40.0f;

  section(a, x, cy, w, 150.0f);
  label(a, VT_FONT_HEAD, x + 20.0f, cy + 16.0f, "Service", u->th.text);
  state_color = !strcmp(a->state, "running") ? u->th.good
                : !strcmp(a->state, "waiting") ? u->th.warn
                                                                             : u->th.bad;
  ui_badge(u, after_heading(a, x + 20.0f, "Service"), cy + 18.0f, a->state, state_color,
           HARC_COLOR_ON_TINT);
  (void)snprintf(tmp, sizeof(tmp), "input %s  \xc2\xb7  simd %s  \xc2\xb7  %lu chords fired%s%.150s",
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
  if (ui_button(u, ui_id("svc_setup", 0), x + (a->service_up ? 152.0f : 20.0f), cy + 102.0f,
                150.0f, 34.0f, "Check setup", 0))
    vt_app_setup(a, 1);
  if (ui_button(u, ui_id("open_cfg", 0), x + w - 180.0f, cy + 102.0f, 160.0f, 34.0f,
                "Open chord file", 0))
    vt_platform_open(a->config_path);

  cy += 170.0f;
  section(a, x, cy, w, 282.0f);
  label(a, VT_FONT_HEAD, x + 20.0f, cy + 16.0f, "Timing and typing", u->th.text);
  (void)snprintf(tmp, sizeof(tmp), "Chord window: %.0f ms (all keys must go down within this)",
           (double)a->set_window);
  label(a, VT_FONT_BODY, x + 20.0f, cy + 50.0f, tmp, u->th.text);
  if (ui_slider(u, ui_id("s_win", 0), x + 20.0f, cy + 72.0f, w - 40.0f, &a->set_window, 20.0f,
                200.0f, "Chord window, ms")) {
    a->set_window = floorf(a->set_window + 0.5f);
    a->settings_dirty = 1;
  }
  (void)snprintf(tmp, sizeof(tmp), "Minimum hold: %.0f ms (shorter overlaps count as normal typing)",
           (double)a->set_overlap);
  label(a, VT_FONT_BODY, x + 20.0f, cy + 100.0f, tmp, u->th.text);
  if (ui_slider(u, ui_id("s_ovl", 0), x + 20.0f, cy + 122.0f, w - 40.0f, &a->set_overlap, 0.0f,
                120.0f, "Minimum hold, ms")) {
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
  if (ui_toggle(u, ui_id("s_popup", 0), x + 20.0f, cy + 198.0f, &a->set_popup,
                "Pop-up when a chord fires"))
    a->settings_dirty = 1;
  {
    /* Last row: (Linux) keyboard layout, the apps that switch chords off,
     * and Save. */
    float fx = x + 20.0f, fw = w - 190.0f;
#if defined(__linux__)
    /* Linux types through the keyboard layout, so it must be the right one. */
    ui_text_field(u, ui_id("s_layout", 0), fx, cy + 236.0f, (w - 40.0f) / 3.0f - 16.0f, 34.0f,
                  a->set_layout, sizeof(a->set_layout), "Layout: auto, de, fr, us(intl)", 0);
    if (strcmp(a->set_layout, a->saved_layout) != 0) a->settings_dirty = 1;
    fx += (w - 40.0f) / 3.0f;
    fw -= (w - 40.0f) / 3.0f;
#endif
    ui_text_field(u, ui_id("s_apps", 0), fx, cy + 236.0f, fw, 34.0f, a->set_disabled,
                  sizeof(a->set_disabled), "Turn chords off in these apps, e.g. steam, minecraft",
                  0);
  }
  if (strcmp(a->set_disabled, a->saved_disabled) != 0) a->settings_dirty = 1;
  if (a->settings_dirty &&
      ui_button(u, ui_id("s_save", 0), x + w - 140.0f, cy + 236.0f, 120.0f, 34.0f, "Save", 1)) {
    char err[512], v[32];
    int ok = 1;
    (void)snprintf(v, sizeof(v), "%.0f", (double)a->set_window);
    ok &= vt_cfg_set_setting(a->config_path, "window_ms", v, err, sizeof(err)) == 0;
    (void)snprintf(v, sizeof(v), "%.0f", (double)a->set_overlap);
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
      (void)snprintf(tmp, sizeof(tmp), "Not saved: %.200s", err);
      flash(a, 0, tmp);
    }
  }
  if (a->flash[0] && a->now < a->flash_until)
    label(a, VT_FONT_BODY,
          x + w - 20.0f - vt_text_width(u->cv->fonts, VT_FONT_BODY, a->flash), cy + 20.0f,
          a->flash, a->flash_ok ? u->th.good : u->th.bad);

  cy += 298.0f;
  {
    /* Window transparency: applies while dragging, saved on release. */
    section(a, x, cy, w, 112.0f);
    label(a, VT_FONT_HEAD, x + 20.0f, cy + 16.0f, "Window", u->th.text);
    if (a->see_through) {
      (void)snprintf(tmp, sizeof(tmp),
               "Transparency: %.0f %%  (light from behind the window shows through the glass)",
               (double)a->transparency);
      label(a, VT_FONT_BODY, x + 20.0f, cy + 50.0f, tmp, u->th.text);
      if (ui_slider(u, ui_id("s_transp", 0), x + 20.0f, cy + 74.0f, w - 40.0f, &a->transparency,
                    0.0f, 100.0f, "Transparency, %")) {
        a->transparency = floorf(a->transparency + 0.5f);
        a->transparency_dirty = 1;
      }
      if (a->transparency_dirty && !u->in.mouse_down) {
        char err[512], v[16];
        (void)snprintf(v, sizeof(v), "%.0f", (double)a->transparency);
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
    section(a, x, cy, w, 196.0f);
    label(a, VT_FONT_HEAD, x + 20.0f, cy + 16.0f, "Sound", u->th.text);
    label(a, VT_FONT_SMALL, after_heading(a, x + 20.0f, "Sound"), cy + 22.0f,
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
    (void)snprintf(tmp, sizeof(tmp), "Volume: %.0f %%", (double)a->set_sound_volume);
    label(a, VT_FONT_BODY, x + 20.0f, cy + 92.0f, tmp, u->th.text);
    if (ui_slider(u, ui_id("s_sound_vol", 0), x + 20.0f, cy + 116.0f, w - 40.0f,
                  &a->set_sound_volume, 0.0f, 100.0f, "Volume, %")) {
      a->set_sound_volume = floorf(a->set_sound_volume + 0.5f);
      a->sound_volume_dirty = 1;
    }
    if (a->sound_volume_dirty && !u->in.mouse_down) {
      (void)snprintf(v, sizeof(v), "%.0f", (double)a->set_sound_volume);
      vt_cfg_set_setting(a->config_path, "sound_volume", v, err, sizeof(err));
      a->sound_volume_dirty = 0;
      service_cmd(a, "reload");
      if (a->set_sound) service_cmd(a, "sound test");
    }
    /* the switch type, and a button to hear it */
    if (ui_segmented(u, ui_id("s_sound_prof", 0), bx, cy + 146.0f, 4.0f * bw, 34.0f, names,
                     VT_SOUND_PROFILE_COUNT, &a->set_sound_profile)) {
      (void)snprintf(v, sizeof(v), "\"%s\"", vt_sound_profile_name(a->set_sound_profile));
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
    section(a, x, cy, w, 70.0f + 34.0f * (float)rows_of_two(n));
    label(a, VT_FONT_HEAD, x + 20.0f, cy + 16.0f, "Chord packs", u->th.text);
    label(a, VT_FONT_SMALL, after_heading(a, x + 20.0f, "Chord packs"), cy + 22.0f,
          "Built-in chords you can switch on. Your own chords always win.", u->th.text_dim);
    n = 0;
    for (p = vt_builtin_packs; p->name; p++, n++) {
      int on = 0, j;
      char desc[96];
      for (j = 0; j < a->dict.settings.n_packs; j++)
        if (!strcmp(a->dict.settings.packs[j], p->name)) on = 1;
      px = x + 20.0f + (float)(n % 2) * (w * 0.5f);
      (void)snprintf(desc, sizeof(desc), "%s", p->name);
      if (ui_toggle(u, ui_id("pack", n), px, cy + 56.0f + 34.0f * (float)row_in_twos(n), &on, desc)) {
        char value[400], err[512];
        size_t len;
        (void)snprintf(value, sizeof(value), "[");
        for (j = 0; j < a->dict.settings.n_packs; j++) {
          if (!strcmp(a->dict.settings.packs[j], p->name)) continue;
          len = strlen(value);
          (void)snprintf(value + len, sizeof(value) - len, "%s\"%s\"", len > 1 ? ", " : "",
                   a->dict.settings.packs[j]);
        }
        if (on) {
          len = strlen(value);
          (void)snprintf(value + len, sizeof(value) - len, "%s\"%s\"", len > 1 ? ", " : "", p->name);
        }
        len = strlen(value);
        (void)snprintf(value + len, sizeof(value) - len, "]");
        if (vt_cfg_set_setting(a->config_path, "packs", value, err, sizeof(err)) == 0) {
          service_cmd(a, "reload");
          load_dict(a);
        } else {
          (void)snprintf(tmp, sizeof(tmp), "Not saved: %.200s", err);
          flash(a, 0, tmp);
        }
      }
    }
    cy += 84.0f + 34.0f * (float)rows_of_two(n);
  }
  (void)snprintf(tmp, sizeof(tmp), "VibeType %s  \xc2\xb7  powered by " VT_VENDOR, vt_version_string());
  label(a, VT_FONT_SMALL, x, cy, tmp, u->th.text_dim);
  return cy + 20.0f;
}

/* Harc's icons (Material Symbols Rounded, icons.h): one per page in page
 * order, 7 attention, 8 search. Filled marks the active one. */
static void draw_icon(vt_canvas *cv, int which, int filled, float cx, float cy, uint32_t c) {
  static const uint32_t k_icons[] = {VT_ICON_HOME, VT_ICON_KEYBOARD, VT_ICON_TARGET,
                                     VT_ICON_BOLT, VT_ICON_BAR_CHART, VT_ICON_TUNE,
                                     VT_ICON_WARNING, VT_ICON_WARNING, VT_ICON_SEARCH};
  cv_icon(cv, which >= 0 && which < (int)(sizeof(k_icons) / sizeof(k_icons[0])) ? k_icons[which]
                                                                               : VT_ICON_WARNING,
          filled, cx, cy, c);
}

/* The backdrop: Harc's flat page colour, nothing drawn on it. A
 * see-through window is Harc's page lens: the desktop, blurred by the
 * system, under the page tint (solid at 0%, the page tint's 82% at 100%). */
static void backdrop(vt_app *a, float w, float h) {
  const float page_tint = (float)(HARC_MATERIAL_LENS_PAGE_TINT >> 24) / 255.0f;
  cv_rect(a->ui.cv, 0.0f, 0.0f, w, h, 0.0f,
          ui_fade(a->ui.th.bg, 1.0f - (1.0f - page_tint) * vt_app_transparency(a)));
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
  if (u->focus_visible && u->focus && max > 0.0f && !a->focus_in_bar && !panel_up(a)) {
    /* keep the control the keyboard is on in view */
    float fy = u->focus_box[1], fh = u->focus_box[3];
    if (fy < VT_UI_BAR_H + 8.0f) a->page_scroll[s] -= VT_UI_BAR_H + 8.0f - fy;
    else if (fy + fh > h - 8.0f) a->page_scroll[s] += fy + fh - (h - 8.0f);
  }
  if (a->page_scroll[s] > max) a->page_scroll[s] = max;
  if (a->page_scroll[s] < 0.0f) a->page_scroll[s] = 0.0f;
  if (max > 0.0f) {
    float track = h - 24.0f, bar = track * h / (content + 32.0f);
    float by = 12.0f + (track - bar) * (a->page_scroll[s] / max);
    cv_rect(u->cv, x + w - 7.0f, by, 4.0f, bar, 2.0f, ui_fade(u->th.text, 0.24f));
  }
}

/* The short state shown beside the status light. */
static const char *state_word(const vt_app *a) {
  if (!strcmp(a->state, "offline")) return "Not running";
  if (!strcmp(a->state, "waiting")) return "Needs access";
  if (a->input_error[0] && !strcmp(a->state, "running")) return "Problem";
  if (a->we_paused) return "Off while practising";
  if (!strcmp(a->state, "running")) return "Running";
  return a->state;
}

/* Harc's top bar: the name, the pages as text tabs (the chosen one in the
 * label colour over a 3 px tint underline that springs to it), then
 * search, the status light and, when chords cannot work outside the
 * window, the button that fixes it. In focus mode it slides away. */
static void top_bar(vt_app *a, float w, float pad) {
  vt_ui *u = &a->ui;
  vt_canvas *cv = u->cv;
  const vt_font *bf = &cv->fonts->f[VT_FONT_BODY];
  const float mid = VT_UI_BAR_H * 0.5f, tab_h = HARC_SIZE_TAP;
  float x, rx, tx[VT_SCREEN_COUNT], tw[VT_SCREEN_COUNT], ix, iw;
  int i, waiting = !strcmp(a->state, "waiting"), down = waiting || !strcmp(a->state, "offline");
  int first = u->nnodes, k;
  /* Whether to draw another frame is decided afresh from here on: anything
   * still moving (the underline, hovers, the page) sets it again. */
  a->animating = 0;
  cv_translate(cv, 0.0f, -VT_UI_BAR_H * (1.0f - a->chrome));
  /* the name: who makes VibeType shows on hover */
  cv_rect(cv, pad, mid - 14.0f, 28.0f, 28.0f, HARC_RADIUS_SM, u->th.accent);
  cv_text_center(cv, VT_FONT_BUTTON, pad, mid - 14.0f, 28.0f, 28.0f, "V", u->th.accent_text);
  x = pad + 28.0f + HARC_SPACE_3;
  cv_text(cv, VT_FONT_BUTTON, x, mid - (bf->ascent + bf->descent) * 0.5f, "VibeType", u->th.text);
  x += vt_text_width(cv->fonts, VT_FONT_BUTTON, "VibeType");
  if (ui_hover(u, pad, mid - 14.0f, x - pad, 28.0f)) {
    /* who makes it */
    static const char tip[] = "VibeType \xc2\xb7 powered by " VT_VENDOR;
    float tw0 = vt_text_width(cv->fonts, VT_FONT_SMALL, tip) + 2.0f * HARC_SPACE_3;
    cv_layer(cv, 1);
    ui_lens_shadow(u, pad, VT_UI_BAR_H - 6.0f, tw0, 30.0f, HARC_RADIUS_BTN_SM, 1.0f);
    cv_glass(cv, pad, VT_UI_BAR_H - 6.0f, tw0, 30.0f, HARC_RADIUS_BTN_SM, u->th.glass_hi);
    cv_text_center(cv, VT_FONT_SMALL, pad, VT_UI_BAR_H - 6.0f, tw0, 30.0f, tip, u->th.text);
    cv_layer(cv, 0);
  }
  x += HARC_SPACE_8;
  /* the tabs */
  for (i = 0; i < VT_SCREEN_COUNT; i++) {
    tw[i] = vt_text_width(cv->fonts, a->screen == i ? VT_FONT_BUTTON : VT_FONT_BODY, k_screen_names[i]);
    tx[i] = x;
    a->tab_box[i][0] = x;
    a->tab_box[i][1] = tw[i];
    if (ui_tab(u, ui_id("tab", i), x - HARC_COMPONENT_TABS_GAP * 0.5f, mid - tab_h * 0.5f,
               tw[i] + HARC_COMPONENT_TABS_GAP, tab_h, k_screen_names[i], a->screen == i))
      a->screen = i;
    x += tw[i] + HARC_COMPONENT_TABS_GAP;
  }
  ix = ui_anim(u, ui_id("tab_ind", 0), 0, tx[a->screen], UI_RATE_IN);
  iw = ui_anim(u, ui_id("tab_ind", 0), 1, tw[a->screen], UI_RATE_IN);
  a->tab_x = ix;
  cv_rect(cv, ix, mid + 14.0f, iw, HARC_COMPONENT_TABS_INDICATOR, HARC_COMPONENT_TABS_INDICATOR * 0.5f,
          u->th.accent);
  /* the right side, from the edge in: the window's menu (where the system
   * has no menu bar), search, the status light, fix it */
  rx = w - pad - HARC_SIZE_TAP;
  if (!a->has_menu_bar) {
    a->menu_box[0] = rx;
    a->menu_box[1] = mid - tab_h * 0.5f;
    if (ui_icon_button(u, ui_id("bar_menu", 0), rx, mid - tab_h * 0.5f, HARC_SIZE_TAP, tab_h,
                       VT_ICON_MENU, "Main menu", 1.0f, 0)) {
      a->menu_open = !a->menu_open;
      a->menu_by_key = u->focus_visible;
    }
    rx -= HARC_SPACE_1 + HARC_SIZE_TAP;
  }
  if (ui_icon_button(u, ui_id("bar_search", 0), rx, mid - tab_h * 0.5f, HARC_SIZE_TAP, tab_h,
                     VT_ICON_SEARCH, "Search (" VT_PALETTE_KEYS ")", 1.0f, 0)) {
    a->palette_open = 1;
    a->palette_q[0] = '\0';
    a->palette_sel = 0;
  }
  {
    const char *word = state_word(a);
    uint32_t c = !strcmp(a->state, "running") && !a->input_error[0] ? u->th.good
                 : (!strcmp(a->state, "offline") ? u->th.bad : u->th.warn);
    float sw = 10.0f + HARC_SPACE_2 + vt_text_width(cv->fonts, VT_FONT_SMALL, word) + 2.0f * HARC_SPACE_3;
    uint32_t lid = ui_id("status_light", 0);
    char name[96];
    int hov;
    float hv;
    rx -= HARC_SPACE_2 + sw;
    a->status_box[0] = rx;
    a->status_box[1] = mid - tab_h * 0.5f;
    a->status_box[2] = sw;
    a->status_box[3] = tab_h;
    hov = ui_hover(u, rx, mid - tab_h * 0.5f, sw, tab_h);
    hv = ui_hover_anim(u, lid, hov);
    (void)snprintf(name, sizeof(name), "%s, check setup", word);
    if (ui_control(u, lid, UI_ROLE_BUTTON, rx, mid - tab_h * 0.5f, sw, tab_h, name,
                   HARC_RADIUS_BTN_SM))
      vt_app_setup(a, 1);
    if (hv > 0.0f) cv_rect(cv, rx, mid - tab_h * 0.5f, sw, tab_h, HARC_RADIUS_BTN_SM, ui_fade(u->th.glass, hv));
    /* the light: colour plus the word, never colour alone */
    cv_rect(cv, rx + HARC_SPACE_3, mid - 5.0f, 10.0f, 10.0f, 5.0f, c);
    cv_text(cv, VT_FONT_SMALL, rx + HARC_SPACE_3 + 10.0f + HARC_SPACE_2,
            mid - (cv->fonts->f[VT_FONT_SMALL].ascent + cv->fonts->f[VT_FONT_SMALL].descent) * 0.5f,
            word, u->th.text_dim);
  }
  if (down) {
    /* the short label when the bar is narrow */
    const char *label = waiting ? "Fix it" : "Start VibeType";
    float bw = vt_text_width(cv->fonts, VT_FONT_BUTTON, label) + 2.0f * HARC_SPACE_4;
    if (rx - HARC_SPACE_2 - bw <= x) {
      label = waiting ? "Fix" : "Start";
      bw = vt_text_width(cv->fonts, VT_FONT_BUTTON, label) + 2.0f * HARC_SPACE_4;
    }
    rx -= HARC_SPACE_2 + bw;
    if (rx > x && ui_button(u, ui_id("fix", 0), rx, mid - HARC_SIZE_TAP_SM * 0.5f, bw,
                            HARC_SIZE_TAP_SM, label, 0))
      fix_service(a, waiting);
  }
  cv_translate(cv, 0.0f, 0.0f);
  /* is the keyboard up here? (then the page does not scroll to it) */
  a->focus_in_bar = 0;
  for (k = first; k < u->nnodes; k++)
    if (u->focus && u->nodes[k].id == u->focus) a->focus_in_bar = 1;
}

/* ---- commands: menus, shortcuts, dialogs ------------------------------ */

#if defined(__APPLE__)
#define VT_MOD "Cmd"
#else
#define VT_MOD "Ctrl"
#endif
#define VT_GUIDE_URL "https://github.com/harcorpindustries/VibeType/blob/main/docs/guide.md"
#define VT_SITE_URL "https://github.com/harcorpindustries/VibeType"
#define VT_NOTICES_URL                                                                        \
  "https://github.com/harcorpindustries/VibeType/blob/main/third_party/THIRD_PARTY_NOTICES.md"

static void close_popups(vt_app *a) {
  a->palette_open = 0;
  a->menu_open = 0;
  a->shortcuts_open = 0;
  a->about_open = 0;
}

void vt_app_command(vt_app *a, int cmd) {
  if (cmd >= VT_CMD_PAGE && cmd < VT_CMD_PAGE + VT_SCREEN_COUNT) {
    close_popups(a);
    if (a->setup_open) vt_app_setup(a, 0);
    if (a->import_open && !a->import_cmds) a->import_open = 0; /* a review waits for you */
    a->screen = cmd - VT_CMD_PAGE;
    a->ui.focus = 0;
    return;
  }
  switch (cmd) {
    case VT_CMD_PALETTE: a->cmd_keys |= UI_KEY_PALETTE; break;
    case VT_CMD_UNDO: a->cmd_keys |= UI_KEY_UNDO; break;
    case VT_CMD_CUT: a->cmd_keys |= UI_KEY_CUT; break;
    case VT_CMD_COPY: a->cmd_keys |= UI_KEY_COPY; break;
    case VT_CMD_PASTE: a->cmd_keys |= UI_KEY_PASTE; break;
    case VT_CMD_SELECT_ALL: a->cmd_keys |= UI_KEY_SELECT_ALL; break;
    case VT_CMD_IMPORT:
      close_popups(a);
      if (a->import_cmds) break; /* finish the review first */
      if (a->setup_open) vt_app_setup(a, 0);
      a->screen = VT_SCREEN_CHORDS;
      /* the system's Open dialog where there is one; else the panel */
      if (a->native_dialogs) a->dialog_req = VT_DIALOG_OPEN;
      else import_open(a);
      break;
    case VT_CMD_EXPORT_CSV:
    case VT_CMD_EXPORT_TOML:
      close_popups(a);
      a->screen = VT_SCREEN_CHORDS;
      if (a->native_dialogs)
        a->dialog_req = cmd == VT_CMD_EXPORT_CSV ? VT_DIALOG_SAVE_CSV : VT_DIALOG_SAVE_TOML;
      else
        (void)vt_app_export(a, cmd == VT_CMD_EXPORT_CSV, NULL, 0);
      break;
    case VT_CMD_HELP:
      close_popups(a);
      vt_platform_open(VT_GUIDE_URL);
      break;
    case VT_CMD_SHORTCUTS:
      close_popups(a);
      a->shortcuts_open = 1;
      break;
    case VT_CMD_ABOUT:
      close_popups(a);
      a->about_open = 1;
      break;
    case VT_CMD_MENU:
      if (!a->has_menu_bar) {
        int open = !a->menu_open;
        close_popups(a);
        a->menu_open = open;
        a->menu_by_key = 1;
      }
      break;
    default: break;
  }
}

int vt_app_take_dialog(vt_app *a) {
  int d = a->dialog_req;
  a->dialog_req = VT_DIALOG_NONE;
  return d;
}

void vt_app_dialog_done(vt_app *a, int kind, int result, const char *path) {
  if (result < 0) { /* no dialog on this system after all: the window's own way */
    a->native_dialogs = 0;
    if (kind == VT_DIALOG_OPEN) import_open(a);
    else (void)vt_app_export(a, kind == VT_DIALOG_SAVE_CSV, NULL, 0);
    return;
  }
  if (result == 0 || !path || !path[0]) return; /* cancelled */
  if (kind == VT_DIALOG_OPEN) vt_app_drop(a, path);
  else (void)vt_app_export_to(a, path, kind == VT_DIALOG_SAVE_CSV);
}

int vt_app_export_to(vt_app *a, const char *path, int csv) {
  char err[600], msg[1400];
  size_t n = 0;
  if (vt_cfg_export(a->config_path, path, csv ? VT_FORMAT_CSV : VT_FORMAT_TOML, &n, err,
                    sizeof(err)) != 0) {
    (void)snprintf(msg, sizeof(msg), "Not exported: %.300s", err);
    flash(a, 0, msg);
    return -1;
  }
  (void)snprintf(msg, sizeof(msg), "Exported %zu chord%s to %s", n, n == 1 ? "" : "s", path);
  flash(a, 1, msg);
  return 0;
}

/* The window's menu (Windows and Linux; macOS has the menu bar): under the
 * button at the right of the top bar. Up and Down move, Enter picks, Esc
 * closes. */
static void menu_panel(vt_app *a, float w, float h) {
  static const struct {
    const char *label, *keys;
    int cmd;
  } items[] = {
      {"Import chords\xe2\x80\xa6", VT_MOD "+O", VT_CMD_IMPORT},
      {"Export chord file\xe2\x80\xa6", VT_MOD "+E", VT_CMD_EXPORT_TOML},
      {"Export as CSV\xe2\x80\xa6", VT_MOD "+Shift+E", VT_CMD_EXPORT_CSV},
      {"Keyboard shortcuts", VT_MOD "+?", VT_CMD_SHORTCUTS},
      {"Help", "F1", VT_CMD_HELP},
      {"About VibeType", "", VT_CMD_ABOUT}};
  enum { N = (int)(sizeof(items) / sizeof(items[0])) };
  vt_ui *u = &a->ui;
  vt_canvas *cv = u->cv;
  const float pw = 300.0f, rh = HARC_SIZE_TAP, gap = 9.0f;
  float px = a->menu_box[0] + HARC_SIZE_TAP - pw, py = VT_UI_BAR_H - 6.0f;
  float ph = HARC_SPACE_2 * 2.0f + rh * (float)N + gap * 2.0f, ry;
  int i, pick = -1, at = -1;
  (void)h;
  if (!a->menu_open) return;
  if (px < HARC_SPACE_2) px = HARC_SPACE_2;
  if (px + pw > w - HARC_SPACE_2) px = w - HARC_SPACE_2 - pw;
  if (u->in.keys & UI_KEY_ESCAPE) {
    a->menu_open = 0;
    u->focus = ui_id("bar_menu", 0); /* back to the button */
    return;
  }
  if (u->in.mouse_pressed && !ui_hover(u, px, py, pw, ph)) { /* the menu button too */
    a->menu_open = 0;
    return;
  }
  for (i = 0; i < N; i++)
    if (u->focus == ui_id("menu_item", i)) at = i;
  if (at < 0 && a->menu_by_key) { /* opened from the keyboard: the first item */
    u->focus = ui_id("menu_item", 0);
    u->focus_visible = 1;
    at = 0;
  }
  a->menu_by_key = 0;
  if (at >= 0 && (u->in.keys & (UI_KEY_DOWN | UI_KEY_UP))) {
    at = (u->in.keys & UI_KEY_DOWN) ? (at + 1) % N : (at + N - 1) % N;
    u->focus = ui_id("menu_item", at);
    u->focus_visible = 1;
  }
  cv_layer(cv, 1);
  overlay(a, w, h, px, py, pw, ph, 0);
  ry = py + HARC_SPACE_2;
  for (i = 0; i < N; i++) {
    uint32_t id = ui_id("menu_item", i);
    float hv;
    if (i == 3 || i == 4) ry += gap; /* gaps between the file items, shortcuts and help */
    hv = ui_hover_anim(u, id, ui_hover(u, px + HARC_SPACE_2, ry, pw - 2.0f * HARC_SPACE_2, rh));
    if (ui_control(u, id, UI_ROLE_MENU_ITEM, px + HARC_SPACE_2, ry, pw - 2.0f * HARC_SPACE_2, rh,
                   items[i].label, HARC_RADIUS_BTN_SM))
      pick = i;
    cv_layer(cv, 1);
    if (hv > 0.0f || ui_keyboard_focus(u, id))
      cv_rect(cv, px + HARC_SPACE_2, ry, pw - 2.0f * HARC_SPACE_2, rh, HARC_RADIUS_BTN_SM,
              ui_fade(u->th.glass_hi, ui_keyboard_focus(u, id) ? 1.0f : hv));
    cv_text(cv, VT_FONT_BODY, px + HARC_SPACE_2 + HARC_SPACE_3,
            ry + (rh - (cv->fonts->f[VT_FONT_BODY].ascent + cv->fonts->f[VT_FONT_BODY].descent)) *
                     0.5f,
            items[i].label, u->th.text);
    if (items[i].keys[0]) {
      float kw = vt_text_width(cv->fonts, VT_FONT_SMALL, items[i].keys);
      cv_text(cv, VT_FONT_SMALL, px + pw - HARC_SPACE_2 - HARC_SPACE_3 - kw,
              ry + (rh - (cv->fonts->f[VT_FONT_SMALL].ascent +
                          cv->fonts->f[VT_FONT_SMALL].descent)) *
                       0.5f,
              items[i].keys, u->th.text_3);
      ui_describe(u, id, NULL, items[i].keys); /* the shortcut, for screen readers */
    }
    ry += rh;
  }
  cv_layer(cv, 0);
  if (pick >= 0) {
    a->menu_open = 0;
    vt_app_command(a, items[pick].cmd);
  }
}

/* A centred panel with a heading and a Close button; returns its content
 * area, or 0 when it closed this frame. */
static int dialog_frame(vt_app *a, float w, float h, float pw, float ph, const char *title,
                        int *open, const char *close_id, float *x, float *y) {
  vt_ui *u = &a->ui;
  float px = (w - pw) * 0.5f, py = (h - ph) * 0.5f;
  if (py < VT_UI_BAR_H) py = VT_UI_BAR_H;
  if (ph > h - py - HARC_SPACE_4) ph = h - py - HARC_SPACE_4;
  if ((u->in.keys & UI_KEY_ESCAPE) || (u->in.mouse_pressed && !ui_hover(u, px, py, pw, ph))) {
    *open = 0;
    return 0;
  }
  cv_layer(u->cv, 1);
  overlay(a, w, h, px, py, pw, ph, 1);
  label(a, VT_FONT_HEAD, px + 24.0f, py + 20.0f, title, u->th.text);
  if (ui_button(u, ui_id(close_id, 0), px + pw - 24.0f - 100.0f, py + ph - 24.0f - 36.0f, 100.0f,
                36.0f, "Close", 0)) {
    *open = 0;
    cv_layer(u->cv, 0);
    return 0;
  }
  cv_layer(u->cv, 1);
  *x = px + 24.0f;
  *y = py + 64.0f;
  return 1;
}

/* Every shortcut, as the system writes them (Cmd on macOS, else Ctrl). */
static void shortcuts_panel(vt_app *a, float w, float h) {
  static const char *const rows[][2] = {
      {VT_MOD "+1 to " VT_MOD "+6", "Go to Home, Chords, Practice, Speed test, Stats, Settings"},
      {VT_MOD "+,", "Settings"},
      {VT_PALETTE_KEYS, "Search pages, actions and chords"},
      {VT_MOD "+O", "Import chords"},
      {VT_MOD "+E  /  " VT_MOD "+Shift+E", "Export your chord file  /  as CSV"},
      {VT_MOD "+Z", "Undo a delete or an import"},
      {VT_MOD "+A, X, C, V", "Select all, cut, copy, paste (in a text field)"},
      {"Tab  /  Shift+Tab", "Next  /  previous control"},
      {"Enter, Space", "Press the control; arrows move a slider or choice"},
      {"Esc", "Close a panel; on Practice and the speed test, back to typing"},
#if defined(__APPLE__)
      {"Cmd+?", "Help"},
      {"Cmd+W, Cmd+Q", "Close the window"},
#else
      {"F1", "Help"},
#if !defined(_WIN32)
      {"Ctrl+W, Ctrl+Q", "Close the window"},
#endif
#endif
      {"Practice, speed test", "Your typing goes to the test. Shift+Tab: the controls"}};
  enum { N = (int)(sizeof(rows) / sizeof(rows[0])) };
  float x, y;
  int i;
  if (!a->shortcuts_open) return;
  if (!dialog_frame(a, w, h, w - 120.0f > 760.0f ? 760.0f : w - 120.0f,
                    64.0f + 30.0f * (float)N + 84.0f, "Keyboard shortcuts", &a->shortcuts_open,
                    "shortcuts_close", &x, &y))
    return;
  for (i = 0; i < N; i++) {
    label(a, VT_FONT_BODY, x, y + 30.0f * (float)i, rows[i][0], a->ui.th.text);
    label(a, VT_FONT_BODY, x + 230.0f, y + 30.0f * (float)i, rows[i][1], a->ui.th.text_dim);
  }
  cv_layer(a->ui.cv, 0);
}

/* About: name, version, maker, licence, and where to read more. */
static void about_panel(vt_app *a, float w, float h) {
  vt_ui *u = &a->ui;
  float x, y;
  if (!a->about_open) return;
  if (!dialog_frame(a, w, h, 640.0f, 300.0f, "VibeType", &a->about_open, "about_close", &x, &y))
    return;
  label(a, VT_FONT_BODY, x, y, "Version " VT_VERSION_STRING, u->th.text);
  label(a, VT_FONT_BODY, x, y + 30.0f, "Press a few keys at once. Get a whole word, a snippet, an app or a shortcut.", u->th.text_dim);
  label(a, VT_FONT_SMALL, x, y + 62.0f, "Powered by " VT_VENDOR ". MIT licence.", u->th.text_dim);
  if (ui_button(u, ui_id("about_site", 0), x, y + 104.0f, 120.0f, 36.0f, "Website", 0))
    vt_platform_open(VT_SITE_URL);
  cv_layer(u->cv, 1);
  if (ui_button(u, ui_id("about_notices", 0), x + 132.0f, y + 104.0f, 200.0f, 36.0f,
                "Third-party notices", 0))
    vt_platform_open(VT_NOTICES_URL);
  cv_layer(u->cv, 0);
}

void vt_app_frame(vt_app *a, vt_canvas *cv, const vt_ui_input *in, float w, float h) {
  vt_ui *u = &a->ui;
  vt_ui_input saved_in;
  /* Roomier on big windows; content stops growing past a readable width. */
  float pad = w >= 1360.0f ? HARC_SPACE_10 - HARC_SPACE_1 : HARC_SPACE_8 - HARC_SPACE_1;
  float cx, cw, ch;
  int prev = a->screen;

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

  /* With less motion (the system setting) every state still changes, but
   * at once. */
  u->reduce_motion = a->os_reduce_motion;
  {
    /* keys that menus and shortcuts asked for (vt_app_command) */
    vt_ui_input tin = *in;
    tin.keys |= a->cmd_keys;
    a->cmd_keys = 0;
    ui_begin(u, cv, &tin);
  }
  if (u->in.keys & UI_KEY_PALETTE) { /* Cmd+K / Ctrl+K opens and closes it */
    a->palette_open = !a->palette_open;
    if (a->setup_open) vt_app_setup(a, 0);
    a->palette_q[0] = '\0';
    a->palette_sel = 0;
    if (a->recording) rec_finish(a, 0);
    u->focus = 0;
  }
  {
    /* While the palette is open, the page behind it takes no clicks. */
    saved_in = u->in;
    if (panel_up(a)) {
      u->inert = 1; /* hidden from screen readers and out of the Tab order */
      u->in.mx = u->in.my = -10000.0f;
      u->in.mouse_pressed = u->in.mouse_released = 0;
      u->in.wheel = 0.0f;
      u->in.keys = 0;
      u->in.ntext = 0;
    }
  }
  backdrop(a, w, h);
  cv_backdrop_end(cv);
  if (a->screen == VT_SCREEN_SPEED) {
    vt_tt_tick(&a->tt, a->now);
    tt_check_done(a);
  }
  {
    /* Focus mode: while a speed test runs and the pointer rests, the
     * top bar and controls slide away; moving the pointer brings them back. */
    int focus;
    if (in->mx != a->last_mx || in->my != a->last_my) a->mouse_at = a->now;
    a->last_mx = in->mx;
    a->last_my = in->my;
    focus = a->screen == VT_SCREEN_SPEED && a->tt.started && !a->tt.done &&
            a->now - a->mouse_at > 0.6;
    a->chrome = ui_anim(u, ui_id("chrome", 0), 0, focus ? 0.0f : 1.0f, focus ? 5.0f : 12.0f);
  }
  top_bar(a, w, pad);
  cv_translate(cv, 0.0f, 0.0f);
  cx = pad;
  cw = w - 2.0f * pad;
  ch = h - VT_UI_PAGE_TOP - pad;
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
    top = VT_UI_PAGE_TOP + 6.0f * (1.0f - pt);
  switch (a->screen) {
    case VT_SCREEN_CHORDS: screen_chords(a, cx, top, cw, ch); break;
    case VT_SCREEN_PRACTICE: screen_practice(a, cx, top, cw, ch); break;
    case VT_SCREEN_SPEED: screen_speed(a, cx, top, cw, ch); break;
    case VT_SCREEN_STATS:
    default: {
      float bottom;
      top -= a->page_scroll[a->screen];
      cv_clip_push(cv, 0.0f, VT_UI_BAR_H, w, h - VT_UI_BAR_H);
      bottom = a->screen == VT_SCREEN_STATS      ? screen_stats(a, cx, top, cw, ch)
               : a->screen == VT_SCREEN_SETTINGS ? screen_settings(a, cx, top, cw, ch)
                                                 : screen_home(a, cx, top, cw, ch);
      cv_clip_pop(cv);
      scroll_page(a, 0.0f, w, h, bottom);
      break;
    }
  }
    cv_set_alpha(cv, 1.0f);
  }
  u->in = saved_in;
  u->inert = 0;
  if (a->screen == VT_SCREEN_PRACTICE && !a->palette_open) lesson_panel(a, w, h);
  setup_panel(a, w, h);
  import_panel(a, w, h);
  undo_bar(a, w, h);
  palette(a, w, h);
  menu_panel(a, w, h);
  shortcuts_panel(a, w, h);
  about_panel(a, w, h);
  if (u->moving) a->animating = 1; /* hover and press easing */
  ui_end(u);
  cv_finish(cv);

  /* the page's name goes in the window's title bar */
  (void)snprintf(a->title, sizeof(a->title), "VibeType \xe2\x80\x94 %s", k_screen_names[a->screen]);
  a->last_frame_screen = a->screen;
  if (a->screen != prev) {
    if (a->recording) rec_finish(a, 0); /* left the Chords page */
    if (a->eng) vt_engine_flush(a->eng, NULL, NULL);
    memset(a->held, 0, sizeof(a->held));
    want_pause(a, a->focused && vt_app_captures_keys(a));
    if (a->screen == VT_SCREEN_PRACTICE && a->target < 0 && !a->round_done) pick_target(a);
  }
}
