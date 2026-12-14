/* The VibeType window: Chords, Practice, Speed test and Settings. Free of
 * windowing code so it can be rendered headless in tests. */
#ifndef VT_UI_APP_H
#define VT_UI_APP_H

#include <stdint.h>

#include "ui.h"
#include "vibetype/conflict.h"
#include "vibetype/dict.h"
#include "vibetype/engine.h"
#include "vibetype/stats.h"
#include "vibetype/suggest.h"
#include "vibetype/typing.h"

#include "commands.h" /* the pages (VT_SCREEN_*) and commands (VT_CMD_*) */

/* Smallest layout the pages are drawn for, in logical pixels (Harc's
 * units: 17 px text, 44 px controls). */
#define VT_UI_MIN_WIDTH 980
#define VT_UI_MIN_HEIGHT 640
/* The default window, in the system's points. */
#define VT_UI_DEFAULT_WIDTH 1280
#define VT_UI_DEFAULT_HEIGHT 840

/* Desktop zoom. Harc's sizes are made for touch; on a desktop, every
 * element is drawn at a zoom that follows the window's size: a window of
 * VT_UI_ZOOM_REF_W x VT_UI_ZOOM_REF_H points (or larger) draws at
 * VT_UI_ZOOM_MAX, smaller windows draw smaller, down to VT_UI_ZOOM_MIN.
 * The default window draws at 0.8: 13.6 px body text and 35 px controls,
 * which is what desktop systems use (macOS 13 pt, Windows 14 px), and
 * still above WCAG 2.2's 24 px target minimum. The zoom moves in steps of
 * VT_UI_ZOOM_STEP so text is not rebuilt on every pixel of a resize. */
#define VT_UI_ZOOM_REF_W 1600.0f
#define VT_UI_ZOOM_REF_H 1050.0f
#define VT_UI_ZOOM_MIN 0.75f
#define VT_UI_ZOOM_MAX 0.9f
#define VT_UI_ZOOM_STEP 0.05f
/* The smallest window, in points: the smallest layout at the smallest zoom. */
#define VT_UI_MIN_WINDOW_W 735
#define VT_UI_MIN_WINDOW_H 480

/* The zoom for a window of w x h points. Layout is then w / zoom by
 * h / zoom logical pixels, drawn at the display scale times the zoom. */
float vt_ui_zoom(float w, float h);
/* Harc's top bar, and where the pages start below it. */
#define VT_UI_BAR_H 64.0f
#define VT_UI_PAGE_TOP (VT_UI_BAR_H + 8.0f)
/* The Chords page's add form, closed: 44 px controls, then the sequence row. */
#define VT_UI_FORM_H 164.0f

#define VT_MAX_PRACTICE 512

typedef struct vt_practice_item {
  uint32_t entry; /* dict index */
  int box;        /* Leitner box 0..4 */
  int attempts, correct;
  double last_seen;
  int trouble; /* recent misses: +2 a miss, +1 slow, -1 clean (kept in progress) */
} vt_practice_item;

/* Lessons: the practice chords in groups of VT_LESSON_SIZE, in file order. */
#define VT_LESSON_SIZE 5
#define VT_MAX_LESSONS ((VT_MAX_PRACTICE + VT_LESSON_SIZE - 1) / VT_LESSON_SIZE)
#define VT_ROUND_REPS 3 /* a lesson round shows each of its chords this often */
#define VT_ROUND_MAX (VT_LESSON_SIZE * VT_ROUND_REPS)

/* Your best result in a lesson. */
typedef struct vt_lesson_rec {
  int stars;     /* 0 = never finished, 1..3 */
  int best_acc;  /* % */
  float best_ms; /* average per chord, 0 = none */
  int done;      /* passed (two stars or more) */
} vt_lesson_rec;

/* Review: every chord reached, as they fall due. Lesson: a round of one
 * lesson. Drill: a round of chords you missed. */
enum { VT_PRACTICE_REVIEW, VT_PRACTICE_LESSON, VT_PRACTICE_DRILL };
#define VT_WORK_ON_MAX 3

typedef struct vt_app {
  vt_ui ui;
  int screen;
  char config_path[1024];
  char socket_path[512];
  char progress_path[1100];

  vt_dict dict;
  int64_t dict_mtime;
  char dict_error[512];

  /* service status */
  int service_up;
  char state[32], backend[64], simd[16], input_error[256], layout[160];
  unsigned long fired;
  unsigned long keys; /* key presses the service has seen */
  int keys_known;     /* the service reports them */
  double next_poll;
  int we_paused;

  /* chords screen */
  char f_keys[128], f_output[2048], f_app[64];
  int f_action;
  int f_sequence;
  char flash[512];
  int flash_ok;
  double flash_until;
  float scroll;
  float page_scroll[8]; /* per page, for pages taller than the window */
  char title[64];
  /* chord recorder (Add a chord): press the keys instead of typing them */
  int recording;
  uint64_t rec_held[4], rec_set[4];
  uint8_t rec_order[16];
  int n_rec;
  int f_risk, f_risk_example; /* typing risk of the keys in the form (-1: none) */
  char f_risk_keys[128];      /* the keys it was worked out for */
  /* command palette (Cmd+K / Ctrl+K) */
  int palette_open, palette_sel;
  char palette_q[128];
  int hl_entry;               /* a chord the palette jumped to (flashes) */
  double hl_until;
  double tt_burst_t;          /* speed test: a chord just typed a word */       /* for the window's title bar: "VibeType — Chords" */
  /* Animation: the sliding tab selection (position and speed). */
  float tab_x;          /* where the tab underline is (it springs to the chosen tab) */
  float tab_box[VT_SCREEN_COUNT][2]; /* each tab's label x and width in the top bar */
  float status_box[4];  /* the status light's x, y, w, h in the top bar (opens Check setup) */
  int focus_in_bar;     /* the keyboard is on a control in the top bar */
  /* menus, shortcuts and dialogs (step 8: platform conventions) */
  int has_menu_bar;     /* macOS: the system's menu bar has the commands */
  int native_dialogs;   /* Import and Export use the system's file dialogs */
  int dialog_req;       /* VT_DIALOG_* waiting for the program to show */
  unsigned cmd_keys;    /* UI_KEY_* that commands ask for, next frame */
  int menu_open, menu_by_key;
  float menu_box[2];    /* the menu button's x, y in the top bar */
  int shortcuts_open, about_open;
  double anim_time;
  int animating;
  int see_through; /* the window can show the desktop behind it */
  float transparency;  /* 0..100 (%): how much of the desktop shows through */
  int transparency_dirty; /* changed by the slider, not saved yet */
  double page_since;   /* when the shown page appeared (it fades in) */
  int last_screen;     /* to notice page changes */
  int os_reduce_motion; /* the system asks for less motion */
  /* key sounds (settings.sound*) */
  int set_sound, set_sound_release, set_sound_profile;
  float set_sound_volume;
  int sound_volume_dirty;
  char sound_error[200]; /* from the service's status */

  /* practice / speed: a private engine fed by the window's key events */
  vt_engine *eng;
  uint64_t held[4];
  int shift;
  vt_practice_item items[VT_MAX_PRACTICE];
  int n_items, target;
  int unlocked;      /* lesson progress: items[0..unlocked) are in play */
  char unlocked_msg[160];
  /* lessons */
  int pmode;  /* VT_PRACTICE_REVIEW or VT_PRACTICE_LESSON */
  int lesson; /* the lesson being (or last) practised, from 0 */
  vt_lesson_rec lessons[VT_MAX_LESSONS];
  int round[VT_ROUND_MAX]; /* item indices, in the order they are asked */
  int round_n, round_pos, round_att, round_ok;
  double round_ms;
  int round_items[VT_LESSON_SIZE]; /* the round's chords (item indices) */
  int round_count;
  double round_item_ms[VT_LESSON_SIZE]; /* slowest correct time per chord */
  int round_roll[VT_LESSON_SIZE];  /* keys pressed apart, per chord */
  int round_wrong[VT_LESSON_SIZE]; /* another chord fired, per chord */
  /* a miss being explained: keys pressed apart are timed as they come */
  double down_t[256];
  int miss_roll;
  int prompt_missed; /* this prompt was missed once: a right answer is not clean */
  int round_done;  /* the results card is shown */
  int round_stars, round_new_best;
  int lesson_picker; /* the All lessons panel is open */
  float picker_scroll;

  /* Check setup: what the service reports about its own access, and two
   * live tests (typing reaches the service; a chord fires). */
  int setup_open;
  /* Import chords panel (Chords page, palette, or a file dropped on the window) */
  int import_open;
  char f_import[1024];
  char export_dir[1024]; /* where Export saves (Downloads, else home) */
  /* Chords in the last import that run things: left out until you say so.
   * One per line, "KEYS<tab>ACTION<tab>WHAT IT RUNS". */
  char *import_cmds;
  size_t n_import_cmds;
  char import_cmds_path[1024];
  /* Undo the last change to the chord file (a delete or an import) */
  char *undo_before, *undo_after; /* the file before and right after it */
  char undo_msg[160];
  double undo_until;
  int setup_verified; /* both tests passed once (kept in the progress file) */
  int n_checks;
  struct {
    int level; /* VT_DOCTOR_OK / WARN / FAIL */
    char msg[256];
  } checks[12];
  double next_checks;
  char setup_typed[64];  /* what you typed in the panel (last part) */
  int setup_local;       /* characters typed there */
  unsigned long setup_keys0, setup_fired0;
  double setup_last_type;
  int setup_keys_ok, setup_chord_ok;
  double target_shown;
  double last_down;      /* time of the latest key press (chord timing) */
  int last_frame_screen;  /* to notice when Practice becomes visible */
  char result[160];
  int result_ok; /* 1 right, 0 a miss, 2 right but slow */
  double result_time;
  int streak, best_streak;
  double total_ms;
  int total_correct, total_attempts;

  /* speed test (the engine is in typing.h) */
  vt_typing tt;
  int tt_mode, tt_time, tt_count, tt_quote, tt_list, tt_punct, tt_numbers, tt_caret, tt_live;
  char tt_custom[2048];
  const char **chord_words; /* single words your chords type (chords mode) */
  size_t n_chord_words;
  char *chord_word_store;
  size_t chord_len[64]; /* lengths of recent chord outputs, for undo */
  int n_chord_len;
  double tt_done_at;    /* when the result appeared (the chart draws in) */
  double mouse_at;      /* last time the pointer moved (focus mode) */
  float last_mx, last_my;
  float chrome;         /* 1 = sidebar and controls shown, 0 = focus mode */

  /* statistics */
  vt_stats stats;
  vt_speed_result speeds[30];
  size_t n_speeds;
  int speed_saved;
  char stats_path[1100], speed_path[1100];
  double next_stats_load;

  /* chord suggestions (Stats, Home): common words you type without a chord */
  vt_suggestion sugg[5];
  size_t n_sugg;

  /* settings */
  float set_window, set_overlap;
  int set_auto_space, set_auto_cap, set_undo, set_popup;
  int finger_guide; /* practice: colour keys by finger (settings.finger_guide) */
  char set_layout[64], saved_layout[64]; /* keyboard_layout (Linux) */
  int settings_dirty;
  char set_disabled[512], saved_disabled[512]; /* comma-separated app names */

  /* accidental-trigger risk per dict entry */
  vt_corpus corpus;
  vt_conflict *conflicts;
  int (*conflict_fn)(void *ctx, const vt_corpus *c, const uint64_t *masks, uint32_t n,
                     vt_conflict *out);
  void *conflict_ctx;
  char conflict_engine[96];

  unsigned rng;
  double now;
  int focused;
  double next_target_at;
  uint8_t char_of[256][2]; /* HID key + shift -> ASCII (US layout) */
  int miss_reported;
} vt_app;

void vt_app_init(vt_app *a, const char *config_path, const char *socket_path);
void vt_app_shutdown(vt_app *a);
/* One frame. w/h in logical pixels. */
void vt_app_frame(vt_app *a, vt_canvas *cv, const vt_ui_input *in, float w, float h);
/* Raw key events while Practice or Speed test is shown. t in seconds. */
void vt_app_key(vt_app *a, uint8_t hid, int down, double t);
int vt_app_captures_keys(const vt_app *a);
/* Window focus changes: the service is only paused while we have focus. */
void vt_app_focus(vt_app *a, int focused);

/* How many practice items are unlocked (exposed for tests). */
int vt_app_lesson_unlocked(const vt_app *a);
/* Number of lessons, and starting one (a round of VT_ROUND_MAX prompts;
 * lesson from 0). Starting a lesson you had not reached brings its chords
 * into review. */
int vt_app_lesson_count(const vt_app *a);
void vt_app_lesson_start(vt_app *a, int lesson);
/* Back to reviewing every chord reached so far. */
void vt_app_review(vt_app *a);
/* After a round: up to VT_WORK_ON_MAX of its chords to work on (missed or
 * slow), worst first, as item indices. Returns how many. */
int vt_app_work_on(const vt_app *a, int *items);
/* A drill: a round of the given chords. vt_app_drill_mistakes drills the
 * chords missed most lately. Return how many chords (0: nothing to drill). */
int vt_app_drill(vt_app *a, const int *items, int n);
int vt_app_drill_mistakes(vt_app *a);
/* Works the chord suggestions out again from the statistics. */
void vt_app_suggest(vt_app *a);
/* A suggestion goes into the Add a chord form (Chords page). */
void vt_app_use_suggestion(vt_app *a, int i);
/* Opens (1) or closes (0) the Check setup panel; opening starts the tests over. */
void vt_app_setup(vt_app *a, int open);
/* Setup rows: 0 service, 1 keyboard access, 2 secure input, 3 keys reach
 * the service, 4 a chord fires. Each is VT_SETUP_*. */
enum { VT_SETUP_WAIT = 0, VT_SETUP_OK = 1, VT_SETUP_WARN = 2, VT_SETUP_FAIL = 3 };
#define VT_SETUP_ROWS 5
int vt_app_setup_row(const vt_app *a, int row);
/* The first lesson not passed yet (the last one when all are). */
int vt_app_next_lesson(const vt_app *a);
/* Next time the app needs a frame without input (0 = only on input). */
/* Ends running animations at their final state (for screenshots). */
void vt_app_settle(vt_app *a);
double vt_app_next_wakeup(const vt_app *a);
/* How see-through the window is now (0..1; 0 when it cannot be). */
float vt_app_transparency(const vt_app *a);
/* The least opacity glass adds over what shows through (for the GPU). */
float vt_app_glass_floor(const vt_app *a);
/* The chord recorder: start listening for the keys of a new chord. */
void vt_app_record(vt_app *a);
/* Starts a speed test of your own text (tests use it to know the words). */
int vt_app_speed_custom(vt_app *a, const char *text);
/* Adds the chords in a file (CSV, chord file or Plover dictionary) to
 * yours; Undo takes them out again. Chords that run things are left out
 * and shown for you to decide (import_cmds). Returns how many were added,
 * or -1. */
int vt_app_import(vt_app *a, const char *path);
/* Brings in the chords that run things which the last import left out
 * (after you have seen them). Returns how many were added, or -1. */
int vt_app_import_commands(vt_app *a);
/* A file dropped on the window: imported (chords that run things only
 * after you have seen them and said yes). */
void vt_app_drop(vt_app *a, const char *path);
/* Saves your chords in export_dir as CSV (csv=1) or a chord file. Returns 0
 * or -1; the path goes in out. */
int vt_app_export(vt_app *a, int csv, char *out, size_t cap);
void vt_app_command(vt_app *a, int cmd);
/* The system's Open and Save dialogs: the window asks for one (a command
 * set native_dialogs), the program shows it between frames, then reports
 * back. result: 1 chosen, 0 cancelled, -1 no dialog on this system. */
enum { VT_DIALOG_NONE, VT_DIALOG_OPEN, VT_DIALOG_SAVE_CSV, VT_DIALOG_SAVE_TOML };
int vt_app_take_dialog(vt_app *a);
void vt_app_dialog_done(vt_app *a, int kind, int result, const char *path);
/* Saves your chords at path, as CSV (csv=1) or a chord file. 0 or -1. */
int vt_app_export_to(vt_app *a, const char *path, int csv);
/* Undoes the last delete or import while its Undo is on screen. Returns 0,
 * or -1 (nothing to undo, or the chord file changed since). */
int vt_app_undo(vt_app *a);
/* Compute conflict risk with fn (e.g. the GPU); NULL = CPU reference. */
void vt_app_set_conflict_engine(vt_app *a,
                                int (*fn)(void *ctx, const vt_corpus *c, const uint64_t *masks,
                                          uint32_t n, vt_conflict *out),
                                void *ctx, const char *name);

#endif
