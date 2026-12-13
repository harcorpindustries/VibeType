#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif
#include "vibetype/stats.h"

#include "vibetype/num.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char *dup_str(const char *s) {
  size_t n = strlen(s);
  char *r = (char *)malloc(n + 1);
  if (r) memcpy(r, s, n + 1);
  return r;
}

static void date_of(time_t t, char out[11]) {
  struct tm tmv;
#if defined(_WIN32)
  localtime_s(&tmv, &t);
#else
  localtime_r(&t, &tmv);
#endif
  if (strftime(out, 11, "%Y-%m-%d", &tmv) == 0) out[0] = '\0';
}

void vt_stats_init(vt_stats *s) { memset(s, 0, sizeof(*s)); }

void vt_stats_free(vt_stats *s) {
  size_t i;
  for (i = 0; i < s->n_chords; i++) {
    free(s->chords[i].spec);
    free(s->chords[i].output);
  }
  free(s->chords);
  free(s->days);
  free(s->words);
  memset(s, 0, sizeof(*s));
}

static vt_stats_day *day_named(vt_stats *s, const char *date) {
  size_t i;
  vt_stats_day *d;
  for (i = s->n_days; i > 0; i--)
    if (strcmp(s->days[i - 1].date, date) == 0) return &s->days[i - 1];
  if (s->n_days == s->cap_days) {
    size_t cap = s->cap_days ? s->cap_days * 2 : 64;
    vt_stats_day *nd = (vt_stats_day *)realloc(s->days, cap * sizeof(*nd));
    if (!nd) return NULL;
    s->days = nd;
    s->cap_days = cap;
  }
  /* keep the list sorted by date (ISO dates sort as strings) */
  for (i = s->n_days; i > 0 && strcmp(s->days[i - 1].date, date) > 0; i--) {
  }
  memmove(&s->days[i + 1], &s->days[i], (s->n_days - i) * sizeof(*d));
  d = &s->days[i];
  memset(d, 0, sizeof(*d));
  (void)snprintf(d->date, sizeof(d->date), "%.10s", date);
  s->n_days++;
  return d;
}

vt_stats_day *vt_stats_day_for(vt_stats *s, time_t now) {
  char date[11];
  date_of(now, date);
  return day_named(s, date);
}

static vt_stats_chord *chord_named(vt_stats *s, const char *spec, const char *output) {
  size_t i;
  vt_stats_chord *c;
  for (i = 0; i < s->n_chords; i++)
    if (strcmp(s->chords[i].spec, spec) == 0) return &s->chords[i];
  if (s->n_chords == s->cap_chords) {
    size_t cap = s->cap_chords ? s->cap_chords * 2 : 64;
    vt_stats_chord *nc = (vt_stats_chord *)realloc(s->chords, cap * sizeof(*nc));
    if (!nc) return NULL;
    s->chords = nc;
    s->cap_chords = cap;
  }
  c = &s->chords[s->n_chords];
  c->spec = dup_str(spec);
  c->output = dup_str(output ? output : "");
  c->count = 0;
  if (!c->spec || !c->output) {
    free(c->spec);
    free(c->output);
    return NULL;
  }
  s->n_chords++;
  return c;
}

void vt_stats_add_key(vt_stats *s, uint8_t key, time_t now) {
  vt_stats_day *d = vt_stats_day_for(s, now);
  s->key_counts[key]++;
  if (d) d->keys++;
  s->dirty = 1;
}

void vt_stats_add_chord(vt_stats *s, const char *spec, const char *output, size_t chars,
                    unsigned n_keys, time_t now) {
  vt_stats_day *d = vt_stats_day_for(s, now);
  vt_stats_chord *c = chord_named(s, spec, output);
  if (c) c->count++;
  if (d) {
    d->chords++;
    d->chars += chars;
    if (chars > n_keys) d->saved += chars - n_keys;
  }
  s->dirty = 1;
}

static vt_stats_word *word_named(vt_stats *s, const char *word) {
  size_t i;
  vt_stats_word *w;
  if (!word[0] || strlen(word) >= VT_STATS_WORD_MAX) return NULL;
  for (i = 0; i < s->n_words; i++)
    if (strcmp(s->words[i].word, word) == 0) return &s->words[i];
  if (s->n_words == s->cap_words) {
    size_t cap = s->cap_words ? s->cap_words * 2 : 64;
    vt_stats_word *nw = (vt_stats_word *)realloc(s->words, cap * sizeof(*nw));
    if (!nw) return NULL;
    s->words = nw;
    s->cap_words = cap;
  }
  w = &s->words[s->n_words++];
  memset(w, 0, sizeof(*w));
  (void)snprintf(w->word, sizeof(w->word), "%s", word);
  return w;
}

void vt_stats_add_word(vt_stats *s, const char *word) {
  vt_stats_word *w = word_named(s, word);
  if (!w) return;
  w->count++;
  s->dirty = 1;
}

uint64_t vt_stats_total_saved(const vt_stats *s) {
  uint64_t t = 0;
  size_t i;
  for (i = 0; i < s->n_days; i++) t += s->days[i].saved;
  return t;
}

static int by_count(const void *a, const void *b) {
  const vt_stats_chord *x = (const vt_stats_chord *)a, *y = (const vt_stats_chord *)b;
  if (x->count != y->count) return x->count < y->count ? 1 : -1;
  return strcmp(x->spec, y->spec);
}

void vt_stats_sort_chords(vt_stats *s) {
  if (s->n_chords > 1) qsort(s->chords, s->n_chords, sizeof(s->chords[0]), by_count);
}

/* Tabs and newlines would break the line format; outputs are display only. */
static void clean(const char *in, char *out, size_t cap) {
  size_t k = 0;
  for (; *in && k + 1 < cap; in++) out[k++] = (*in == '\t' || *in == '\n' || *in == '\r') ? ' ' : *in;
  out[k] = '\0';
}

int vt_stats_save(vt_stats *s, const char *path) {
  char tmp[1100];
  FILE *f;
  size_t i;
  int ok;
  (void)snprintf(tmp, sizeof(tmp), "%s.tmp", path);
  f = fopen(tmp, "wb");
  if (!f) return -1;
  (void)fprintf(f, "# VibeType statistics: counts only (no text, no key order; words only\n"
            "# from the built-in list of common words).\n");
  for (i = 0; i < s->n_days; i++) {
    const vt_stats_day *d = &s->days[i];
    (void)fprintf(f, "day\t%s\t%llu\t%llu\t%llu\t%llu\n", d->date, (unsigned long long)d->keys,
            (unsigned long long)d->chords, (unsigned long long)d->chars,
            (unsigned long long)d->saved);
  }
  for (i = 0; i < 256; i++)
    if (s->key_counts[i])
      (void)fprintf(f, "key\t%u\t%llu\n", (unsigned)i, (unsigned long long)s->key_counts[i]);
  for (i = 0; i < s->n_chords; i++) {
    char spec[128], out[128];
    clean(s->chords[i].spec, spec, sizeof(spec));
    clean(s->chords[i].output, out, sizeof(out));
    (void)fprintf(f, "chord\t%s\t%llu\t%s\n", spec, (unsigned long long)s->chords[i].count, out);
  }
  for (i = 0; i < s->n_words; i++)
    if (s->words[i].count)
      (void)fprintf(f, "word\t%s\t%llu\n", s->words[i].word, (unsigned long long)s->words[i].count);
  ok = !ferror(f); /* any failed write above */
  ok = (fclose(f) == 0) && ok;
  if (!ok) {
    (void)remove(tmp);
    return -1;
  }
  (void)remove(path);
  if (rename(tmp, path) != 0) return -1;
  s->dirty = 0;
  return 0;
}

int vt_stats_load(vt_stats *s, const char *path) {
  FILE *f = fopen(path, "rb");
  char line[1024];
  if (!f) return 0;
  while (fgets(line, sizeof(line), f)) {
    char *fields[6], *p = line;
    int n = 0;
    char *eol = strpbrk(line, "\r\n");
    if (eol) *eol = '\0';
    while (n < 6) {
      fields[n++] = p;
      p = strchr(p, '\t');
      if (!p) break;
      *p++ = '\0';
    }
    if (n == 6 && !strcmp(fields[0], "day")) {
      vt_stats_day *d = day_named(s, fields[1]);
      if (d) {
        d->keys = strtoull(fields[2], NULL, 10);
        d->chords = strtoull(fields[3], NULL, 10);
        d->chars = strtoull(fields[4], NULL, 10);
        d->saved = strtoull(fields[5], NULL, 10);
      }
    } else if (n >= 3 && !strcmp(fields[0], "key")) {
      unsigned k = (unsigned)strtoul(fields[1], NULL, 10);
      if (k < 256) s->key_counts[k] = strtoull(fields[2], NULL, 10);
    } else if (n >= 4 && !strcmp(fields[0], "chord")) {
      vt_stats_chord *c = chord_named(s, fields[1], fields[3]);
      if (c) c->count = strtoull(fields[2], NULL, 10);
    } else if (n >= 3 && !strcmp(fields[0], "word")) {
      vt_stats_word *w = word_named(s, fields[1]);
      if (w) w->count = strtoull(fields[2], NULL, 10);
    }
  }
  (void)fclose(f);
  s->dirty = 0;
  return 0;
}

int vt_speed_append(const char *path, const vt_speed_result *r) {
  FILE *f = fopen(path, "ab");
  int ok;
  if (!f) return -1;
  ok = fprintf(f, "%lld\t%.1f\t%.1f\t%d\n", (long long)r->when, r->wpm, r->accuracy, r->chords) > 0;
  ok = (fclose(f) == 0) && ok;
  return ok ? 0 : -1;
}

size_t vt_speed_load(const char *path, vt_speed_result *out, size_t cap) {
  FILE *f = fopen(path, "rb");
  char line[256];
  size_t n = 0;
  if (!f || cap == 0) {
    if (f) (void)fclose(f);
    return 0;
  }
  while (fgets(line, sizeof(line), f)) {
    vt_speed_result r;
    long long when;
    const char *q = line;
    char *eol = strpbrk(line, "\r\n");
    if (eol) *eol = '\0';
    if (!vt_read_i64(&q, &when) || !vt_read_double(&q, &r.wpm) ||
        !vt_read_double(&q, &r.accuracy) || !vt_read_int(&q, &r.chords))
      continue;
    r.when = (time_t)when;
    if (n == cap) { /* keep the most recent: drop the oldest */
      memmove(out, out + 1, (cap - 1) * sizeof(*out));
      n--;
    }
    out[n++] = r;
  }
  (void)fclose(f);
  return n;
}
