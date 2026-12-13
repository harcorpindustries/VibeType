#include "vibetype/typing.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern const char *const vt_words_en[];
extern const size_t vt_words_en_count;

static const char *const k_code[] = {
    "function", "return", "value", "string", "file", "data", "type", "class", "import",
    "public", "private", "static", "const", "true", "false", "null", "else", "while",
    "include", "define", "struct", "int", "char", "void", "float", "double", "bool", "print",
    "self", "def", "lambda", "async", "await", "yield", "break", "continue", "switch", "case",
    "default", "try", "catch", "throw", "new", "delete", "this", "super", "extends",
    "interface", "enum", "module", "export", "from", "let", "var", "map", "filter", "reduce",
    "array", "list", "dict", "set", "tuple", "object", "method", "index", "length", "size",
    "count", "error", "result", "buffer", "pointer", "malloc", "free", "sizeof", "printf",
    "main", "args", "config", "server", "client", "request", "response", "query", "table",
    "column", "row", "key", "token", "parse", "compile", "build", "test", "debug", "commit",
    "branch", "merge", "push", "pull", "deploy"};

/* Public-domain passages, plain ASCII. */
static const char *const k_quotes[3][6] = {
    {"Well done is better than well said.",
     "Simplicity is the ultimate sophistication.",
     "It is never too late to be what you might have been.",
     "The secret of getting ahead is getting started.",
     "Whatever you are, be a good one.",
     "The only thing we have to fear is fear itself."},
    {"It is a truth universally acknowledged, that a single man in possession of a good "
     "fortune, must be in want of a wife.",
     "All happy families are alike; each unhappy family is unhappy in its own way.",
     "Two roads diverged in a wood, and I, I took the one less traveled by, and that has made "
     "all the difference.",
     "The woods are lovely, dark and deep, but I have promises to keep, and miles to go before "
     "I sleep.",
     "Four score and seven years ago our fathers brought forth on this continent, a new nation, "
     "conceived in Liberty, and dedicated to the proposition that all men are created equal.",
     "To be, or not to be, that is the question: whether 'tis nobler in the mind to suffer the "
     "slings and arrows of outrageous fortune, or to take arms against a sea of troubles."},
    {"It was the best of times, it was the worst of times, it was the age of wisdom, it was the "
     "age of foolishness, it was the epoch of belief, it was the epoch of incredulity, it was "
     "the season of Light, it was the season of Darkness, it was the spring of hope, it was the "
     "winter of despair.",
     "I went to the woods because I wished to live deliberately, to front only the essential "
     "facts of life, and see if I could not learn what it had to teach, and not, when I came to "
     "die, discover that I had not lived.",
     "Call me Ishmael. Some years ago, never mind how long precisely, having little or no money "
     "in my purse, and nothing particular to interest me on shore, I thought I would sail about "
     "a little and see the watery part of the world.",
     "Happy families are all alike; every unhappy family is unhappy in its own way. Everything "
     "was in confusion in the house of the Oblonskys. The wife had discovered that the husband "
     "was carrying on an intrigue with a French girl.",
     "There is nothing like looking, if you want to find something. You certainly usually find "
     "something, if you look, but it is not always quite the something you were after.",
     "Whatever you can do, or dream you can, begin it. Boldness has genius, power and magic in "
     "it. Begin it now, and the rest will follow when the mind is warmed up to the work."}};

static const char *const k_mode_names[VT_TT_MODE_COUNT] = {"time", "words", "quote",
                                                           "zen", "custom", "chords"};
static const char *const k_list_names[VT_TT_LIST_COUNT] = {"english200", "english", "code"};

const char *vt_tt_mode_name(int mode) {
  return mode >= 0 && mode < VT_TT_MODE_COUNT ? k_mode_names[mode] : "time";
}
const char *vt_tt_list_name(int list) {
  return list >= 0 && list < VT_TT_LIST_COUNT ? k_list_names[list] : "english200";
}
int vt_tt_mode_from_name(const char *name) {
  int i;
  for (i = 0; name && i < VT_TT_MODE_COUNT; i++)
    if (!strcmp(name, k_mode_names[i])) return i;
  return -1;
}
int vt_tt_list_from_name(const char *name) {
  int i;
  for (i = 0; name && i < VT_TT_LIST_COUNT; i++)
    if (!strcmp(name, k_list_names[i])) return i;
  return -1;
}

/* ---- making the text ------------------------------------------------------ */

static uint32_t rnd(vt_typing *t, uint32_t n) {
  t->rng = t->rng * 1103515245u + 12345u;
  return n ? ((t->rng >> 8) % n) : 0;
}

static int add_word(vt_typing *t, const char *s, size_t len) {
  vt_tt_word *x;
  if (t->n >= VT_TT_MAX_WORDS) return -1;
  x = &t->w[t->n++];
  memset(x, 0, sizeof(*x));
  if (len >= VT_TT_WORD_MAX) len = VT_TT_WORD_MAX - 1;
  memcpy(x->target, s, len);
  x->target[len] = '\0';
  return 0;
}

/* A random word from the list, with numbers and punctuation if asked. */
static void gen_word(vt_typing *t, const char *const *list, size_t count) {
  char buf[VT_TT_WORD_MAX];
  size_t len;
  if (t->opt.numbers && rnd(t, 10) == 0) {
    uint32_t digits = 1 + rnd(t, 4), i;
    for (i = 0; i < digits; i++) buf[i] = (char)('0' + (i == 0 && digits > 1 ? 1 + rnd(t, 9) : rnd(t, 10)));
    buf[digits] = '\0';
  } else {
    const char *wd;
    do {
      wd = list[rnd(t, (uint32_t)count)];
    } while (count > 1 && t->n > 0 && !strcmp(wd, t->w[t->n - 1].target));
    (void)snprintf(buf, sizeof(buf) - 2, "%s", wd);
  }
  len = strlen(buf);
  if (t->opt.punctuation) {
    uint32_t r = rnd(t, 100);
    if (t->sentence_start && buf[0] >= 'a' && buf[0] <= 'z') buf[0] = (char)(buf[0] - 32);
    t->sentence_start = 0;
    if (r < 8) {
      buf[len++] = '.';
      t->sentence_start = 1;
    } else if (r < 15) {
      buf[len++] = ',';
    } else if (r < 17) {
      buf[len++] = '?';
      t->sentence_start = 1;
    } else if (r < 18) {
      buf[len++] = '!';
      t->sentence_start = 1;
    }
    buf[len] = '\0';
  }
  add_word(t, buf, len);
}

static void word_source(const vt_typing *t, const char *const **list, size_t *count) {
  if (t->opt.mode == VT_TT_CHORDS) {
    *list = t->opt.chord_words;
    *count = t->opt.n_chord_words;
    return;
  }
  switch (t->opt.list) {
    case VT_TT_CODE:
      *list = k_code;
      *count = sizeof(k_code) / sizeof(k_code[0]);
      break;
    case VT_TT_ENGLISH:
      *list = vt_words_en;
      *count = vt_words_en_count;
      break;
    default:
      *list = vt_words_en;
      *count = vt_words_en_count < 200 ? vt_words_en_count : 200;
      break;
  }
}

static void more_words(vt_typing *t, int how_many) {
  const char *const *list;
  size_t count;
  int i;
  word_source(t, &list, &count);
  if (!list || count == 0) return;
  for (i = 0; i < how_many && t->n < VT_TT_MAX_WORDS; i++) gen_word(t, list, count);
}

static int split_text(vt_typing *t, const char *s) {
  while (*s) {
    const char *e;
    while (*s == ' ' || *s == '\t' || *s == '\n' || *s == '\r') s++;
    e = s;
    while (*e && *e != ' ' && *e != '\t' && *e != '\n' && *e != '\r') e++;
    if (e > s && add_word(t, s, (size_t)(e - s)) != 0) break;
    s = e;
  }
  return t->n > 0 ? 0 : -1;
}

static void reset_progress(vt_typing *t) {
  int i;
  for (i = 0; i < t->n; i++) {
    t->w[i].typed[0] = '\0';
    t->w[i].chorded = 0;
  }
  t->cur = 0;
  t->t0 = t->t_end = 0.0;
  t->started = t->done = 0;
  t->keys = t->key_errors = 0;
  t->chord_words = t->chord_chars = 0;
  t->n_s = 0;
  t->sec_keys = t->sec_errors = 0;
}

int vt_tt_start(vt_typing *t, const vt_tt_options *o) {
  vt_tt_word *keep = t->w;
  memset(t, 0, sizeof(*t));
  t->w = keep ? keep : (vt_tt_word *)malloc(sizeof(vt_tt_word) * VT_TT_MAX_WORDS);
  if (!t->w) return -1;
  t->opt = *o;
  t->rng = o->seed ? o->seed : 0x2545F491u;
  t->sentence_start = 1;
  if (o->custom) (void)snprintf(t->custom, sizeof(t->custom), "%s", o->custom);
  t->opt.custom = t->custom;
  switch (o->mode) {
    case VT_TT_TIME: more_words(t, 120); break;
    case VT_TT_WORDS:
    case VT_TT_CHORDS:
      more_words(t, o->length > 0 ? (o->length < VT_TT_MAX_WORDS ? o->length : VT_TT_MAX_WORDS) : 25);
      break;
    case VT_TT_QUOTE: {
      int len = o->length < 0 ? 0 : o->length > 2 ? 2 : o->length;
      split_text(t, k_quotes[len][rnd(t, 6)]);
      break;
    }
    case VT_TT_CUSTOM: split_text(t, t->custom); break;
    case VT_TT_ZEN: add_word(t, "", 0); break;
    default: return -1;
  }
  reset_progress(t);
  return t->n > 0 && (o->mode == VT_TT_ZEN || t->w[0].target[0]) ? 0 : -1;
}

void vt_tt_restart(vt_typing *t) {
  if (t->opt.mode == VT_TT_ZEN) {
    t->n = 0;
    add_word(t, "", 0);
  }
  reset_progress(t);
}

void vt_tt_free(vt_typing *t) {
  free(t->w);
  memset(t, 0, sizeof(*t));
}

/* ---- typing ---------------------------------------------------------------- */

static int word_ok(const vt_tt_word *x) { return strcmp(x->typed, x->target) == 0; }

/* Characters that count towards WPM: correct words and their spaces, and
 * the correct start of the word being typed. */
static int correct_chars(const vt_typing *t) {
  int i, c = 0;
  for (i = 0; i < t->cur && i < t->n; i++)
    if (word_ok(&t->w[i])) c += (int)strlen(t->w[i].target) + 1;
  if (t->cur < t->n) {
    const vt_tt_word *x = &t->w[t->cur];
    size_t yl = strlen(x->typed);
    if (strncmp(x->typed, x->target, yl) == 0 && yl <= strlen(x->target)) c += (int)yl;
  }
  return c;
}

/* Closes every whole second up to `time` (for the chart). */
static void advance(vt_typing *t, double time) {
  int sec;
  if (!t->started) return;
  sec = (int)floor(time - t->t0);
  while (t->n_s < sec && t->n_s < VT_TT_MAX_SECONDS) {
    vt_tt_sample *s = &t->s[t->n_s];
    s->raw = (float)t->sec_keys * 12.0f; /* (keys / 5) per 1/60 minute */
    s->errors = t->sec_errors;
    s->wpm = (float)correct_chars(t) / 5.0f / ((float)(t->n_s + 1) / 60.0f);
    t->sec_keys = t->sec_errors = 0;
    t->n_s++;
  }
}

static void finish_at(vt_typing *t, double time) {
  double frac;
  if (t->done) return;
  if (!t->started) {
    t->started = 1;
    t->t0 = time;
  }
  advance(t, time);
  frac = (time - t->t0) - (double)t->n_s;
  if (frac > 0.05 && t->n_s < VT_TT_MAX_SECONDS) { /* the last, partial second */
    vt_tt_sample *s = &t->s[t->n_s];
    s->raw = (float)((double)t->sec_keys * 12.0 / frac);
    s->errors = t->sec_errors;
    s->wpm = (float)((double)correct_chars(t) / 5.0 / ((time - t->t0) / 60.0));
    t->n_s++;
  }
  t->done = 1;
  t->t_end = time;
}

void vt_tt_finish(vt_typing *t, double time) {
  if (!t->started) return;
  finish_at(t, time);
}

static int fixed_length(const vt_typing *t) {
  return t->opt.mode != VT_TT_TIME && t->opt.mode != VT_TT_ZEN;
}

void vt_tt_char(vt_typing *t, char c, double time, int chorded) {
  vt_tt_word *x;
  size_t yl, tl;
  if (t->done || t->cur >= t->n) return;
  if ((unsigned char)c < 32 && c != ' ') return;
  if (!t->started) {
    t->started = 1;
    t->t0 = time;
  }
  vt_tt_tick(t, time);
  if (t->done) return;
  advance(t, time);
  x = &t->w[t->cur];
  yl = strlen(x->typed);
  tl = strlen(x->target);
  if (c == ' ') {
    if (yl == 0) return; /* a space before anything typed is ignored */
    t->keys++;
    t->sec_keys++;
    if (t->opt.mode != VT_TT_ZEN && !word_ok(x)) {
      t->key_errors++;
      t->sec_errors++;
    }
    if (chorded) x->chorded = 1;
    if (fixed_length(t) && t->cur == t->n - 1) { /* space after the last word */
      finish_at(t, time);
      return;
    }
    t->cur++;
    if (t->opt.mode == VT_TT_TIME && t->n - t->cur < 60) more_words(t, 60);
    if (t->opt.mode == VT_TT_ZEN) {
      if (add_word(t, "", 0) != 0) finish_at(t, time);
    }
    return;
  }
  if (yl + 1 >= sizeof(x->typed) || (t->opt.mode != VT_TT_ZEN && yl >= tl + VT_TT_EXTRA_MAX))
    return;
  x->typed[yl] = c;
  x->typed[yl + 1] = '\0';
  t->keys++;
  t->sec_keys++;
  if (chorded) x->chorded = 1;
  if (t->opt.mode == VT_TT_ZEN) {
    if (yl + 1 < VT_TT_WORD_MAX) memcpy(x->target, x->typed, yl + 2);
  } else if (yl >= tl || x->target[yl] != c) {
    t->key_errors++;
    t->sec_errors++;
  }
  /* the last word typed correctly ends a fixed-length test */
  if (fixed_length(t) && t->cur == t->n - 1 && word_ok(x)) finish_at(t, time);
}

void vt_tt_chord(vt_typing *t, const char *text, double time) {
  for (; *text; text++) {
    if (*text != ' ') t->chord_chars++;
    vt_tt_char(t, *text, time, 1);
  }
}

void vt_tt_backspace(vt_typing *t, int whole_word, double time) {
  vt_tt_word *x;
  size_t yl;
  if (t->done || t->cur >= t->n || !t->started) return;
  vt_tt_tick(t, time);
  x = &t->w[t->cur];
  yl = strlen(x->typed);
  if (yl == 0) {
    /* back into the previous word, only if it was wrong */
    if (t->cur == 0 || (t->opt.mode != VT_TT_ZEN && word_ok(&t->w[t->cur - 1]))) return;
    if (t->opt.mode == VT_TT_ZEN) t->n--; /* drop the empty word */
    t->cur--;
    x = &t->w[t->cur];
    yl = strlen(x->typed);
    if (!whole_word) return; /* stepping back over the space */
  }
  if (whole_word) x->typed[0] = '\0';
  else if (yl > 0) x->typed[yl - 1] = '\0';
  x->chorded = 0;
  if (t->opt.mode == VT_TT_ZEN) memcpy(x->target, x->typed, strlen(x->typed) + 1);
}

void vt_tt_unchord(vt_typing *t, size_t n) {
  if (t->done) return;
  while (n-- > 0 && t->cur < t->n) {
    vt_tt_word *x = &t->w[t->cur];
    size_t yl = strlen(x->typed);
    if (yl > 0) {
      x->typed[yl - 1] = '\0';
    } else if (t->cur > 0) { /* the chord's space: back into its word */
      if (t->opt.mode == VT_TT_ZEN) t->n--;
      t->cur--;
    } else {
      break;
    }
    x = &t->w[t->cur];
    x->chorded = 0;
    if (t->opt.mode == VT_TT_ZEN) memcpy(x->target, x->typed, strlen(x->typed) + 1);
  }
}

void vt_tt_tick(vt_typing *t, double time) {
  if (!t->started || t->done) return;
  if (t->opt.mode == VT_TT_TIME && t->opt.length > 0 && time - t->t0 >= (double)t->opt.length) {
    finish_at(t, t->t0 + (double)t->opt.length);
    return;
  }
  advance(t, time);
}

double vt_tt_elapsed(const vt_typing *t, double time) {
  if (!t->started) return 0.0;
  return (t->done ? t->t_end : time) - t->t0;
}

/* ---- results ---------------------------------------------------------------- */

vt_tt_result vt_tt_result_of(const vt_typing *t, double time) {
  vt_tt_result r;
  int i, last, raw_chars = 0;
  double mins;
  memset(&r, 0, sizeof(r));
  r.seconds = vt_tt_elapsed(t, time);
  if (r.seconds < 0.001) r.seconds = 0.001;
  mins = r.seconds / 60.0;
  last = t->cur < t->n ? t->cur : t->n - 1;
  for (i = 0; i <= last && i < t->n; i++) {
    const vt_tt_word *x = &t->w[i];
    size_t tl = strlen(x->target), yl = strlen(x->typed), j, m = tl > yl ? tl : yl;
    int passed = i < t->cur || t->done;
    if (yl == 0 && !passed) continue;
    raw_chars += (int)yl + (i < t->cur ? 1 : 0);
    for (j = 0; j < m; j++) {
      if (j < yl && j < tl) {
        if (x->typed[j] == x->target[j]) r.correct++;
        else r.incorrect++;
      } else if (j >= tl) {
        r.extra++;
      } else if (passed) {
        r.missed++;
      }
    }
    if (passed && yl > 0) r.words++;
    if (x->chorded && yl > 0) r.chord_words++;
  }
  r.wpm = (double)correct_chars(t) / 5.0 / mins;
  r.raw = (double)raw_chars / 5.0 / mins;
  r.accuracy = t->keys ? 100.0 * (double)(t->keys - t->key_errors) / (double)t->keys : 100.0;
  r.chord_chars = t->chord_chars;
  /* consistency: how even the speed was from second to second (100 =
   * perfectly even), from the spread of raw WPM */
  if (t->n_s >= 2) {
    double mean = 0.0, var = 0.0, cv;
    for (i = 0; i < t->n_s; i++) mean += t->s[i].raw;
    mean /= (double)t->n_s;
    for (i = 0; i < t->n_s; i++) var += (t->s[i].raw - mean) * (t->s[i].raw - mean);
    var /= (double)t->n_s;
    if (mean > 0.0) {
      cv = sqrt(var) / mean;
      r.consistency = 100.0 * (1.0 - tanh(cv + cv * cv * cv / 3.0 + pow(cv, 5.0) / 5.0));
    }
  } else if (t->n_s == 1) {
    r.consistency = 100.0;
  }
  if (r.consistency < 0.0) r.consistency = 0.0;
  return r;
}

size_t vt_tt_mistakes(const vt_typing *t, char *out, size_t cap) {
  size_t n = 0;
  int i, j;
  if (cap == 0) return 0;
  out[0] = '\0';
  for (i = 0; i < t->n && (i < t->cur || (t->done && i == t->cur)); i++) {
    const vt_tt_word *x = &t->w[i];
    int seen = 0;
    if (!x->typed[0] || word_ok(x)) continue;
    for (j = 0; j < i; j++)
      if (!strcmp(t->w[j].target, x->target) && t->w[j].typed[0] && !word_ok(&t->w[j])) seen = 1;
    if (seen) continue;
    if (n + strlen(x->target) + 2 > cap) break;
    if (n) out[n++] = ' ';
    memcpy(out + n, x->target, strlen(x->target) + 1);
    n += strlen(x->target);
  }
  return n;
}
