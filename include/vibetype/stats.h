/* Usage statistics. Off unless `stats = true` in [settings]. Only counts are
 * kept (per key, per chord, per day): never text or key order. */
#ifndef VIBETYPE_STATS_H
#define VIBETYPE_STATS_H

#include <stddef.h>
#include <stdint.h>
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct vt_stats_day {
  char date[11];  /* YYYY-MM-DD, local time */
  uint64_t keys;  /* key presses */
  uint64_t chords;
  uint64_t chars; /* characters typed by chords */
  uint64_t saved; /* key presses saved by chords (chars - chord keys) */
} vt_stats_day;

typedef struct vt_stats_chord {
  char *spec; /* keys as written, e.g. "t+h+;" */
  char *output;
  uint64_t count;
} vt_stats_chord;

/* How often you typed a word from the built-in list of common words
 * (only those: anything else you type is never counted or kept). */
#define VT_STATS_WORD_MAX 17
typedef struct vt_stats_word {
  char word[VT_STATS_WORD_MAX];
  uint64_t count;
} vt_stats_word;

typedef struct vt_stats {
  uint64_t key_counts[256];
  vt_stats_day *days; /* oldest first */
  size_t n_days, cap_days;
  vt_stats_chord *chords;
  size_t n_chords, cap_chords;
  vt_stats_word *words;
  size_t n_words, cap_words;
  int dirty;
} vt_stats;

typedef struct vt_speed_result {
  time_t when;
  double wpm, accuracy;
  int chords;
} vt_speed_result;

void vt_stats_init(vt_stats *s);
void vt_stats_free(vt_stats *s);
int vt_stats_load(vt_stats *s, const char *path);  /* missing file is fine */
int vt_stats_save(vt_stats *s, const char *path);

void vt_stats_add_key(vt_stats *s, uint8_t key, time_t now);
void vt_stats_add_chord(vt_stats *s, const char *spec, const char *output, size_t chars,
                    unsigned n_keys, time_t now);

/* One more of a listed common word (callers check it is one). */
void vt_stats_add_word(vt_stats *s, const char *word);

/* Day record for `now` (created if needed), or NULL. */
vt_stats_day *vt_stats_day_for(vt_stats *s, time_t now);
uint64_t vt_stats_total_saved(const vt_stats *s);
/* Chords sorted by count, most used first (in place). */
void vt_stats_sort_chords(vt_stats *s);

/* Speed-test history: one line per result. */
int vt_speed_append(const char *path, const vt_speed_result *r);
/* Loads up to `cap` most recent results, oldest first. Returns the count. */
size_t vt_speed_load(const char *path, vt_speed_result *out, size_t cap);

#ifdef __cplusplus
}
#endif

#endif
