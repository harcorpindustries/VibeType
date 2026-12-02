/* The speed test: what to type (modes, word lists, punctuation, numbers,
 * quotes), what was typed word by word, and the results (WPM, raw WPM,
 * accuracy, consistency, characters, a sample per second for the chart,
 * chords). No windowing: the window feeds it characters and draws it. */
#ifndef VIBETYPE_TYPING_H
#define VIBETYPE_TYPING_H

#include <stddef.h>
#include <stdint.h>

typedef enum vt_tt_mode {
  VT_TT_TIME,   /* as many words as you can in N seconds */
  VT_TT_WORDS,  /* N words */
  VT_TT_QUOTE,  /* a passage: N = 0 short, 1 medium, 2 long */
  VT_TT_ZEN,    /* no target: type freely, finish when you like */
  VT_TT_CUSTOM, /* your own text */
  VT_TT_CHORDS, /* N words you have chords for */
  VT_TT_MODE_COUNT
} vt_tt_mode;

typedef enum vt_tt_list {
  VT_TT_ENGLISH_200, /* the 200 most common English words */
  VT_TT_ENGLISH,     /* about 550 common words */
  VT_TT_CODE,        /* words from programming */
  VT_TT_LIST_COUNT
} vt_tt_list;

#define VT_TT_WORD_MAX 40   /* target word, bytes */
#define VT_TT_EXTRA_MAX 12  /* letters typed past a word's end */
#define VT_TT_MAX_WORDS 600
#define VT_TT_MAX_SECONDS 600

typedef struct vt_tt_word {
  char target[VT_TT_WORD_MAX];
  char typed[VT_TT_WORD_MAX + VT_TT_EXTRA_MAX];
  uint8_t chorded;  /* finished by a chord */
} vt_tt_word;

typedef struct vt_tt_sample {
  float wpm;     /* so far, at the end of this second */
  float raw;     /* this second alone */
  int errors;    /* wrong letters typed this second */
} vt_tt_sample;

typedef struct vt_tt_options {
  int mode;          /* vt_tt_mode */
  int length;        /* seconds (time), words (words, chords), 0/1/2 (quote) */
  int punctuation;   /* capitals, commas, full stops, ... */
  int numbers;       /* some words are numbers */
  int list;          /* vt_tt_list */
  uint32_t seed;
  const char *custom;              /* custom mode: the text */
  const char *const *chord_words;  /* chords mode: words you have chords for */
  size_t n_chord_words;
} vt_tt_options;

typedef struct vt_typing {
  vt_tt_options opt;
  char custom[2048];
  vt_tt_word *w;
  int n, cur;              /* words, and the one being typed */
  double t0, t_end;        /* first key, and the end */
  int started, done;
  uint32_t rng;
  int sentence_start;      /* punctuation: next word gets a capital */
  /* keystrokes, for accuracy */
  int keys, key_errors;
  int chord_words, chord_chars;
  /* the chart */
  vt_tt_sample s[VT_TT_MAX_SECONDS];
  int n_s;
  int sec_keys, sec_errors;
} vt_typing;

typedef struct vt_tt_result {
  double wpm, raw, accuracy, consistency, seconds;
  int correct, incorrect, extra, missed; /* characters */
  int words, chord_words, chord_chars;
} vt_tt_result;

/* Starts a test (any previous one on t is discarded). Returns 0, or -1 out
 * of memory or nothing to type (empty custom text, no chord words). */
int vt_tt_start(vt_typing *t, const vt_tt_options *o);
/* The same text again. */
void vt_tt_restart(vt_typing *t);
void vt_tt_free(vt_typing *t);

/* A typed character (ASCII; ' ' moves to the next word). time in seconds.
 * chorded: it came from a chord. */
void vt_tt_char(vt_typing *t, char c, double time, int chorded);
/* Text a chord typed ("the " for example). */
void vt_tt_chord(vt_typing *t, const char *text, double time);
/* Backspace; whole_word: Ctrl/Option+Backspace. A finished word that was
 * wrong can be gone back into; a correct one cannot. */
void vt_tt_backspace(vt_typing *t, int whole_word, double time);
/* Takes back the last n characters a chord typed (Backspace right after
 * a chord undoes all of it, even past the word it finished). */
void vt_tt_unchord(vt_typing *t, size_t n);
/* Keeps the clock going: ends time tests and fills the chart. */
void vt_tt_tick(vt_typing *t, double time);
/* Ends the test now (zen, or giving up). */
void vt_tt_finish(vt_typing *t, double time);

/* Seconds left (time mode) or elapsed. */
double vt_tt_elapsed(const vt_typing *t, double time);
vt_tt_result vt_tt_result_of(const vt_typing *t, double time);
/* Words typed wrong, space separated (to practise them). */
size_t vt_tt_mistakes(const vt_typing *t, char *out, size_t cap);

/* Names for the UI. */
const char *vt_tt_mode_name(int mode);
const char *vt_tt_list_name(int list);
int vt_tt_mode_from_name(const char *name);
int vt_tt_list_from_name(const char *name);

#endif
