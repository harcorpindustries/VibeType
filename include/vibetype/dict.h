/* Chord dictionary: chords (simultaneous key combos) and sequences (ordered
 * leader-style key runs), each bound to an action. */
#ifndef VIBETYPE_DICT_H
#define VIBETYPE_DICT_H

#include <stddef.h>
#include <stdint.h>

#include "vibetype/keyset.h"

#ifdef __cplusplus
extern "C" {
#endif

#define VT_MAX_SEQ 16

typedef enum vt_entry_kind {
  VT_ENTRY_CHORD,    /* keys pressed together */
  VT_ENTRY_SEQUENCE  /* keys pressed one after another */
} vt_entry_kind;

typedef enum vt_action_kind {
  VT_ACTION_TEXT,   /* type payload text */
  VT_ACTION_LAUNCH, /* launch or focus an application */
  VT_ACTION_MEDIA,  /* media/system control (play, next, volup, ...) */
  VT_ACTION_SHELL,  /* run a shell command */
  VT_ACTION_KEYS,   /* emit a key combo / sequence ("ctrl+shift+t") */
  VT_ACTION_OPEN,   /* open a URL, file or folder */
  VT_ACTION_CONTROL /* control VibeType itself: "reload" (older chord files'
                       pause/resume/toggle chords are ignored) */
} vt_action_kind;

typedef struct vt_entry {
  vt_entry_kind kind;
  vt_keyset keys;            /* chord members (also filled for sequences) */
  uint8_t seq[VT_MAX_SEQ];   /* sequence order */
  uint8_t seq_len;
  vt_action_kind action;
  char *payload;             /* text, app, command, key spec or URL */
  char *app;                 /* optional: only active in this app */
  char *keys_spec;           /* the keys as written in the file (display) */
  char *pack;                /* built-in pack it came from, or NULL */
  uint32_t window_ms;        /* 0 = use settings.window_ms */
  int line;                  /* source line, for messages */
} vt_entry;

typedef struct vt_settings {
  uint32_t window_ms;          /* max spread between first and last press */
  uint32_t min_overlap_ms;     /* keys must all be held this long */
  uint32_t sequence_timeout_ms;/* max gap between sequence steps */
  uint32_t undo_window_ms;     /* backspace within this undoes a chord */
  int undo_enabled;
  int auto_space;              /* add a space after single-line text */
  int auto_capitalize;         /* capitalise when Shift is held */
  int stats_enabled;           /* keep usage counts (off by default) */
  int popup;                   /* show a pop-up when a chord fires */
  int finger_guide;            /* practice: show which finger presses each key */
  int see_through;             /* window: show the blurred desktop behind it */
  uint32_t transparency;       /* window: how much shows through, 0..100 (%) */
  int animate;                 /* window: let the background lights drift */
  int sound;                   /* mechanical key sounds (off by default) */
  uint32_t sound_volume;       /* 0..100 */
  int sound_profile;           /* VT_SOUND_* (keysound.h) */
  int sound_release;           /* also a sound when a key comes up */
  /* speed test: what the last test was, to start the next one the same */
  int speed_mode;              /* VT_TT_* (typing.h) */
  uint32_t speed_time;         /* seconds, time mode */
  uint32_t speed_count;        /* words, words and chords modes */
  int speed_quote;             /* 0 short, 1 medium, 2 long */
  int speed_list;              /* VT_TT_ENGLISH_200, ... */
  int speed_punctuation, speed_numbers;
  int speed_caret;             /* 0 line, 1 block, 2 underline */
  int speed_live;              /* live WPM while typing */
  int sidebar_collapsed;       /* window: the sidebar shows icons only */
  char keyboard_layout[64];    /* Linux: "" = follow the desktop, or "de" */
  char packs[8][32];           /* enabled built-in chord packs */
  char disabled_apps[16][64];  /* chords are off while these apps have focus */
  int n_disabled_apps;
  int n_packs;
} vt_settings;

typedef struct vt_dict {
  vt_settings settings;
  vt_entry *entries;
  size_t n_entries;
  size_t cap_entries;
} vt_dict;

void vt_settings_default(vt_settings *s);

void vt_dict_init(vt_dict *d);
void vt_dict_free(vt_dict *d);

/* Parse TOML text and append its entries/settings to d. Returns 0 on
 * success; on failure d is left unchanged and err holds a message. */
int vt_dict_load_string(vt_dict *d, const char *src, size_t len, char *err,
                        size_t errlen);
int vt_dict_load_file(vt_dict *d, const char *path, char *err, size_t errlen);

/* Parse "t+h+e" into a key set. Returns number of keys, or -1 on error. */
int vt_parse_chord_keys(const char *spec, vt_keyset *out);
/* Parse "space j k" into an ordered list. Returns length, or -1 on error. */
int vt_parse_sequence_keys(const char *spec, uint8_t *out, size_t cap);

/* Programmatic add (copies strings). Returns 0 or -1 (duplicate/invalid). */
int vt_dict_add(vt_dict *d, const vt_entry *e);

/* Index of an entry with exactly these chord keys, or -1. */
long vt_dict_find_chord(const vt_dict *d, const vt_keyset *keys);

const char *vt_action_name(vt_action_kind a);
int vt_action_from_name(const char *name, vt_action_kind *out);

#ifdef __cplusplus
}
#endif

#endif /* VIBETYPE_DICT_H */
