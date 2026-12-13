/* Chords in and out: chord files, CSV and Plover dictionaries. */
#include "vibetype/interop.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "vibetype/keys.h"

/* ---- a growing string -------------------------------------------------- */

typedef struct sbuf {
  char *d;
  size_t n, cap;
  int fail;
} sbuf;

static void sb_put(sbuf *b, const char *s, size_t n) {
  if (b->fail) return;
  if (b->n + n + 1 > b->cap) {
    size_t nc = b->cap ? b->cap : 256;
    char *nd;
    while (b->n + n + 1 > nc) nc *= 2;
    nd = (char *)realloc(b->d, nc);
    if (!nd) {
      b->fail = 1;
      return;
    }
    b->d = nd;
    b->cap = nc;
  }
  memcpy(b->d + b->n, s, n);
  b->n += n;
  b->d[b->n] = '\0';
}

static void sb_str(sbuf *b, const char *s) { sb_put(b, s, strlen(s)); }
static void sb_ch(sbuf *b, char c) { sb_put(b, &c, 1); }

static char *sb_take(sbuf *b, size_t *len) {
  if (b->fail) {
    free(b->d);
    return NULL;
  }
  if (!b->d) {
    b->d = (char *)calloc(1, 1);
    if (!b->d) return NULL;
  }
  if (len) *len = b->n;
  return b->d;
}

/* ---- formats ------------------------------------------------------------ */

static int ieq(const char *a, const char *b) {
  for (; *a && *b; a++, b++) {
    char x = *a, y = *b;
    if (x >= 'A' && x <= 'Z') x = (char)(x + 32);
    if (y >= 'A' && y <= 'Z') y = (char)(y + 32);
    if (x != y) return 0;
  }
  return *a == *b;
}

int vt_format_parse(const char *name, vt_format *out) {
  if (!name) return -1;
  if (ieq(name, "toml") || ieq(name, "vibetype")) *out = VT_FORMAT_TOML;
  else if (ieq(name, "csv")) *out = VT_FORMAT_CSV;
  else if (ieq(name, "plover") || ieq(name, "json")) *out = VT_FORMAT_PLOVER;
  else return -1;
  return 0;
}

const char *vt_format_name(vt_format f) {
  switch (f) {
    case VT_FORMAT_TOML: return "chord file";
    case VT_FORMAT_CSV: return "CSV";
    case VT_FORMAT_PLOVER: return "Plover dictionary";
    default: return "auto";
  }
}

static int ends_with(const char *s, const char *ext) {
  size_t n = strlen(s), m = strlen(ext);
  return n >= m && ieq(s + n - m, ext);
}

vt_format vt_format_guess(const char *path, const char *text, size_t len) {
  size_t i = 0;
  if (path) {
    if (ends_with(path, ".toml")) return VT_FORMAT_TOML;
    if (ends_with(path, ".csv") || ends_with(path, ".tsv")) return VT_FORMAT_CSV;
    if (ends_with(path, ".json")) return VT_FORMAT_PLOVER;
  }
  if (len >= 3 && (unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB &&
      (unsigned char)text[2] == 0xBF)
    i = 3;
  /* the first thing that is not a blank or a comment line */
  while (i < len) {
    char c = text[i];
    if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
      i++;
      continue;
    }
    if (c == '#') {
      while (i < len && text[i] != '\n') i++;
      continue;
    }
    if (c == '{') return VT_FORMAT_PLOVER;
    if (c == '[') return VT_FORMAT_TOML;
    break;
  }
  return VT_FORMAT_CSV;
}

/* ---- writing ------------------------------------------------------------ */

/* A TOML basic string, with escapes. */
static void sb_quoted(sbuf *b, const char *s) {
  sb_ch(b, '"');
  for (; *s; s++) {
    unsigned char c = (unsigned char)*s;
    switch (c) {
      case '"': sb_str(b, "\\\""); break;
      case '\\': sb_str(b, "\\\\"); break;
      case '\n': sb_str(b, "\\n"); break;
      case '\t': sb_str(b, "\\t"); break;
      case '\r': sb_str(b, "\\r"); break;
      default:
        if (c < 0x20 || c == 0x7F) {
          char u[8];
          (void)snprintf(u, sizeof(u), "\\u%04x", c);
          sb_str(b, u);
        } else {
          sb_ch(b, (char)c);
        }
    }
  }
  sb_ch(b, '"');
}

/* The keys as the chord file writes them. */
static void sb_keys(sbuf *b, const vt_entry *e) {
  int k, first = 1;
  if (e->keys_spec && *e->keys_spec) {
    sb_str(b, e->keys_spec);
    return;
  }
  if (e->kind == VT_ENTRY_SEQUENCE) {
    for (k = 0; k < e->seq_len; k++) {
      const char *nm = vt_key_name(e->seq[k]);
      if (k) sb_ch(b, ' ');
      sb_str(b, nm ? nm : "?");
    }
    return;
  }
  for (k = 0; k < 256; k++)
    if (vt_keyset_has(&e->keys, (uint8_t)k)) {
      const char *nm = vt_key_name((uint8_t)k);
      if (!first) sb_ch(b, '+');
      sb_str(b, nm ? nm : "?");
      first = 0;
    }
}

static void entry_toml(sbuf *b, const vt_entry *e) {
  sbuf keys = {NULL, 0, 0, 0};
  sb_str(b, e->kind == VT_ENTRY_SEQUENCE ? "[[sequence]]\nkeys = " : "[[chord]]\nkeys = ");
  sb_keys(&keys, e);
  sb_quoted(b, keys.d ? keys.d : "");
  free(keys.d);
  sb_ch(b, '\n');
  if (e->action != VT_ACTION_TEXT) {
    sb_str(b, "action = ");
    sb_quoted(b, vt_action_name(e->action));
    sb_ch(b, '\n');
  }
  if (e->app && *e->app) {
    sb_str(b, "app = ");
    sb_quoted(b, e->app);
    sb_ch(b, '\n');
  }
  if (e->window_ms) {
    char w[40];
    (void)snprintf(w, sizeof(w), "window_ms = %u\n", (unsigned)e->window_ms);
    sb_str(b, w);
  }
  sb_str(b, "output = ");
  sb_quoted(b, e->payload ? e->payload : "");
  sb_ch(b, '\n');
}

char *vt_entry_toml(const vt_entry *e) {
  sbuf b = {NULL, 0, 0, 0};
  entry_toml(&b, e);
  return sb_take(&b, NULL);
}

/* A cell a spreadsheet would read as a formula (=, +, -, @, tab or CR
 * first), after any apostrophes. Export puts one more apostrophe in front,
 * which spreadsheets show as text; import takes it off again, so every
 * text comes back as it was. */
static int csv_formula_like(const char *s) {
  while (*s == '\'') s++;
  return *s == '=' || *s == '+' || *s == '-' || *s == '@' || *s == '\t' || *s == '\r';
}

/* A CSV field: quoted when it holds a comma, a quote or a line break. */
static void csv_field(sbuf *b, const char *s) {
  if (*s && csv_formula_like(s)) {
    size_t n = strlen(s);
    char *g = (char *)malloc(n + 2);
    if (!g) {
      b->fail = 1;
      return;
    }
    g[0] = '\'';
    memcpy(g + 1, s, n + 1);
    if (!strpbrk(g, ",\"\r\n") && g[n] != ' ') sb_str(b, g);
    else {
      const char *t;
      sb_ch(b, '"');
      for (t = g; *t; t++) {
        if (*t == '"') sb_ch(b, '"');
        sb_ch(b, *t);
      }
      sb_ch(b, '"');
    }
    free(g);
    return;
  }
  if (!strpbrk(s, ",\"\r\n") && s[0] != ' ' && (!*s || s[strlen(s) - 1] != ' ')) {
    sb_str(b, s);
    return;
  }
  sb_ch(b, '"');
  for (; *s; s++) {
    if (*s == '"') sb_ch(b, '"');
    sb_ch(b, *s);
  }
  sb_ch(b, '"');
}

char *vt_export_text(const vt_dict *d, vt_format f, size_t *len, size_t *count) {
  sbuf b = {NULL, 0, 0, 0};
  size_t i, n = 0;
  if (f != VT_FORMAT_TOML && f != VT_FORMAT_CSV) return NULL;
  for (i = 0; i < d->n_entries; i++)
    if (!d->entries[i].pack) n++;
  if (f == VT_FORMAT_TOML) {
    char head[160];
    (void)snprintf(head, sizeof(head),
             "# VibeType chords (%zu). Add them to yours with:  vibetype import FILE\n", n);
    sb_str(&b, head);
  } else {
    sb_str(&b, "keys,output,action,app,kind,window_ms\r\n");
  }
  for (i = 0; i < d->n_entries; i++) {
    const vt_entry *e = &d->entries[i];
    if (e->pack) continue;
    if (f == VT_FORMAT_TOML) {
      sb_ch(&b, '\n');
      entry_toml(&b, e);
    } else {
      sbuf keys = {NULL, 0, 0, 0};
      sb_keys(&keys, e);
      csv_field(&b, keys.d ? keys.d : "");
      free(keys.d);
      sb_ch(&b, ',');
      csv_field(&b, e->payload ? e->payload : "");
      sb_ch(&b, ',');
      sb_str(&b, vt_action_name(e->action));
      sb_ch(&b, ',');
      csv_field(&b, e->app ? e->app : "");
      sb_str(&b, e->kind == VT_ENTRY_SEQUENCE ? ",sequence," : ",chord,");
      if (e->window_ms) {
        char wbuf[16];
        (void)snprintf(wbuf, sizeof(wbuf), "%u", (unsigned)e->window_ms);
        sb_str(&b, wbuf);
      }
      sb_str(&b, "\r\n");
    }
  }
  if (count) *count = n;
  return sb_take(&b, len);
}

/* ---- reading ------------------------------------------------------------ */

/* Adds a parsed entry; one that cannot be a chord counts as bad. */
static void add_entry(vt_dict *out, vt_entry_kind kind, const char *keys, const char *payload,
                      const char *action, const char *app, const char *window, size_t *bad) {
  vt_entry e;
  char lower[64];
  int n;
  memset(&e, 0, sizeof(e));
  e.kind = kind;
  if (!keys || !*keys || !payload || !*payload) {
    (*bad)++;
    return;
  }
  if (kind == VT_ENTRY_CHORD) {
    n = vt_parse_chord_keys(keys, &e.keys);
    if (n < 2) {
      (*bad)++;
      return;
    }
  } else {
    int i;
    n = vt_parse_sequence_keys(keys, e.seq, VT_MAX_SEQ);
    if (n < 2) {
      (*bad)++;
      return;
    }
    e.seq_len = (uint8_t)n;
    vt_keyset_clear(&e.keys);
    for (i = 0; i < n; i++) vt_keyset_add(&e.keys, e.seq[i]);
  }
  e.action = VT_ACTION_TEXT;
  if (action && *action && vt_action_from_name(action, &e.action) != 0) {
    (*bad)++;
    return;
  }
  if (e.action == VT_ACTION_CONTROL) { /* not from someone else's file */
    (*bad)++;
    return;
  }
  if (app && *app) {
    size_t i;
    (void)snprintf(lower, sizeof(lower), "%s", app);
    for (i = 0; lower[i]; i++)
      if (lower[i] >= 'A' && lower[i] <= 'Z') lower[i] = (char)(lower[i] + 32);
    e.app = lower;
  }
  if (window && *window) {
    unsigned long ms = 0;
    const char *q;
    for (q = window; *q >= '0' && *q <= '9' && ms <= 60000; q++)
      ms = ms * 10 + (unsigned long)(*q - '0');
    if (*q || ms > 60000) {
      (*bad)++;
      return;
    }
    e.window_ms = (uint32_t)ms;
  }
  e.keys_spec = (char *)keys;
  e.payload = (char *)payload;
  if (vt_dict_add(out, &e) != 0) (*bad)++;
}

static int import_toml(vt_dict *out, const char *text, size_t len, size_t *bad, char *err,
                       size_t errlen) {
  vt_dict t;
  size_t i;
  vt_dict_init(&t);
  if (vt_dict_load_string(&t, text, len, err, errlen) != 0) {
    vt_dict_free(&t);
    return -1;
  }
  for (i = 0; i < t.n_entries; i++) {
    vt_entry *e = &t.entries[i];
    if (e->action == VT_ACTION_CONTROL || vt_dict_add(out, e) != 0) (*bad)++;
  }
  vt_dict_free(&t);
  return 0;
}

/* CSV: RFC 4180 fields; a header row names the columns, else they are
 * keys, output, action, app. Tabs separate the fields of a .tsv. */
#define CSV_MAX_COLS 8

/* A first row that names its columns. */
static int is_header(const char **v, int ncol) {
  int k;
  for (k = 0; k < ncol && k < CSV_MAX_COLS; k++)
    if (ieq(v[k], "keys") || ieq(v[k], "output") || ieq(v[k], "chord") || ieq(v[k], "kind"))
      return 1;
  return 0;
}

static int import_csv(vt_dict *out, const char *text, size_t len, size_t *bad) {
  sbuf cell[CSV_MAX_COLS];
  int col_keys = 0, col_out = 1, col_action = 2, col_app = 3, col_kind = -1, col_win = -1;
  int row = 0, ncol = 0, c;
  size_t i = 0;
  char sep = ',';
  {
    /* a tab before any comma on the first line: tab-separated */
    size_t j;
    for (j = 0; j < len && text[j] != '\n'; j++) {
      if (text[j] == ',') break;
      if (text[j] == '\t') {
        sep = '\t';
        break;
      }
    }
  }
  memset(cell, 0, sizeof(cell));
  if (len >= 3 && (unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB &&
      (unsigned char)text[2] == 0xBF)
    i = 3;
  while (i < len) {
    int end_row = 0;
    sbuf *f = ncol < CSV_MAX_COLS ? &cell[ncol] : NULL;
    if (f) {
      f->n = 0;
      if (f->d) f->d[0] = '\0';
    }
    if (text[i] == '"') {
      i++;
      while (i < len) {
        if (text[i] == '"') {
          if (i + 1 < len && text[i + 1] == '"') {
            if (f) sb_ch(f, '"');
            i += 2;
            continue;
          }
          i++;
          break;
        }
        if (f) sb_ch(f, text[i]);
        i++;
      }
      while (i < len && text[i] != sep && text[i] != '\n' && text[i] != '\r') i++;
    } else {
      while (i < len && text[i] != sep && text[i] != '\n' && text[i] != '\r') {
        if (f) sb_ch(f, text[i]);
        i++;
      }
    }
    ncol++;
    if (i >= len) end_row = 1;
    else if (text[i] == sep) i++;
    else {
      if (text[i] == '\r') i++;
      if (i < len && text[i] == '\n') i++;
      end_row = 1;
    }
    if (!end_row) continue;
    {
      const char *v[CSV_MAX_COLS];
      int k, blank = 1;
      for (k = 0; k < CSV_MAX_COLS; k++) {
        v[k] = k < ncol && cell[k].d ? cell[k].d : "";
        if (k < ncol && *v[k]) blank = 0;
      }
      if (blank) {
        ncol = 0;
        continue;
      }
      if (row == 0 && is_header(v, ncol)) {
        col_keys = col_out = col_action = col_app = col_kind = col_win = -1;
        for (k = 0; k < ncol && k < CSV_MAX_COLS; k++) {
          if (ieq(v[k], "keys") || ieq(v[k], "chord") || ieq(v[k], "input")) col_keys = k;
          else if (ieq(v[k], "output") || ieq(v[k], "text") || ieq(v[k], "expansion") ||
                   ieq(v[k], "target") || ieq(v[k], "command"))
            col_out = k;
          else if (ieq(v[k], "action")) col_action = k;
          else if (ieq(v[k], "app")) col_app = k;
          else if (ieq(v[k], "kind") || ieq(v[k], "type")) col_kind = k;
          else if (ieq(v[k], "window_ms")) col_win = k;
        }
        row++;
        ncol = 0;
        if (col_keys < 0 || col_out < 0) {
          for (c = 0; c < CSV_MAX_COLS; c++) free(cell[c].d);
          return -1;
        }
        continue;
      }
      if (v[0][0] == '#') { /* a comment line */
        ncol = 0;
        continue;
      }
      for (k = 0; k < CSV_MAX_COLS; k++) /* a cell export kept from formulas */
        if (v[k][0] == '\'' && csv_formula_like(v[k] + 1)) v[k]++;
      {
        const char *keys = v[col_keys];
        vt_entry_kind kind = VT_ENTRY_CHORD;
        if (col_kind >= 0 && ieq(v[col_kind], "sequence")) kind = VT_ENTRY_SEQUENCE;
        else if (col_kind < 0 && strchr(keys, ' ') && !strchr(keys, '+'))
          kind = VT_ENTRY_SEQUENCE;
        add_entry(out, kind, keys, v[col_out], col_action >= 0 ? v[col_action] : NULL,
                  col_app >= 0 ? v[col_app] : NULL, col_win >= 0 ? v[col_win] : NULL, bad);
      }
      row++;
      ncol = 0;
    }
  }
  for (c = 0; c < CSV_MAX_COLS; c++) free(cell[c].d);
  return 0;
}

/* Plover: steno keys to the QWERTY keys Plover's keyboard mode uses
 * (S- on A, T- W, K- S, P- E, W- D, H- R, R- F, A- C, O- V, * T, -E N,
 * -U M, -F U, -R J, -P I, -B K, -L O, -G L, -T P, -S ;, -D [, -Z '). */
int vt_plover_stroke_keys(const char *stroke, vt_keyset *out) {
  static const char left_k[] = "STKPWHR";
  static const uint8_t left_v[] = {VT_KEY_A, VT_KEY_W, VT_KEY_S, VT_KEY_E,
                                   VT_KEY_D, VT_KEY_R, VT_KEY_F};
  static const char right_k[] = "FRPBLGTSDZ";
  static const uint8_t right_v[] = {VT_KEY_U, VT_KEY_J, VT_KEY_I,         VT_KEY_K,        VT_KEY_O,
                                    VT_KEY_L, VT_KEY_P, VT_KEY_SEMICOLON, VT_KEY_LBRACKET, VT_KEY_QUOTE};
  const char *s;
  int right = 0, n = 0;
  vt_keyset_clear(out);
  if (!stroke || !*stroke) return -1;
  for (s = stroke; *s; s++) {
    char ch = *s;
    const char *p;
    uint8_t k = 0;
    if (ch == '-') {
      if (right) return -1;
      right = 1;
      continue;
    }
    if (ch == 'A') k = VT_KEY_C;
    else if (ch == 'O') k = VT_KEY_V;
    else if (ch == '*') k = VT_KEY_T;
    else if (ch == 'E') k = VT_KEY_N;
    else if (ch == 'U') k = VT_KEY_M;
    if (k) {
      right = 1; /* consonants after a vowel or * are right-hand ones */
    } else if (!right && (p = strchr(left_k, ch)) != NULL) {
      k = left_v[p - left_k];
    } else if ((p = strchr(right_k, ch)) != NULL) {
      right = 1;
      k = right_v[p - right_k];
    } else {
      return -1; /* a number stroke, '#', '/' or anything else */
    }
    if (!vt_keyset_has(out, k)) {
      vt_keyset_add(out, k);
      n++;
    }
  }
  return n;
}

/* A JSON string at text[*i] (just after its opening quote), as UTF-8. */
static int json_string(const char *text, size_t len, size_t *i, sbuf *b) {
  while (*i < len) {
    char c = text[(*i)++];
    if (c == '"') return 0;
    if (c != '\\') {
      sb_ch(b, c);
      continue;
    }
    if (*i >= len) return -1;
    c = text[(*i)++];
    switch (c) {
      case 'n': sb_ch(b, '\n'); break;
      case 't': sb_ch(b, '\t'); break;
      case 'r': sb_ch(b, '\r'); break;
      case 'b': sb_ch(b, '\b'); break;
      case 'f': sb_ch(b, '\f'); break;
      case 'u': {
        unsigned long cp = 0;
        int k;
        char u8[4];
        if (*i + 4 > len) return -1;
        for (k = 0; k < 4; k++) {
          char h = text[(*i)++];
          cp <<= 4;
          if (h >= '0' && h <= '9') cp |= (unsigned long)(h - '0');
          else if (h >= 'a' && h <= 'f') cp |= (unsigned long)(h - 'a' + 10);
          else if (h >= 'A' && h <= 'F') cp |= (unsigned long)(h - 'A' + 10);
          else return -1;
        }
        if (cp >= 0xD800 && cp <= 0xDBFF && *i + 6 <= len && text[*i] == '\\' &&
            text[*i + 1] == 'u') {
          unsigned long lo = 0;
          size_t j = *i + 2;
          for (k = 0; k < 4; k++) {
            char h = text[j++];
            lo <<= 4;
            if (h >= '0' && h <= '9') lo |= (unsigned long)(h - '0');
            else if (h >= 'a' && h <= 'f') lo |= (unsigned long)(h - 'a' + 10);
            else if (h >= 'A' && h <= 'F') lo |= (unsigned long)(h - 'A' + 10);
            else return -1;
          }
          if (lo >= 0xDC00 && lo <= 0xDFFF) {
            cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
            *i = j;
          }
        }
        if (cp >= 0xD800 && cp <= 0xDFFF) cp = 0xFFFD; /* half a pair: not a character */
        if (cp < 0x80) {
          sb_ch(b, (char)cp);
        } else if (cp < 0x800) {
          u8[0] = (char)(0xC0 | (cp >> 6));
          u8[1] = (char)(0x80 | (cp & 0x3F));
          sb_put(b, u8, 2);
        } else if (cp < 0x10000) {
          u8[0] = (char)(0xE0 | (cp >> 12));
          u8[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
          u8[2] = (char)(0x80 | (cp & 0x3F));
          sb_put(b, u8, 3);
        } else {
          u8[0] = (char)(0xF0 | (cp >> 18));
          u8[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
          u8[2] = (char)(0x80 | ((cp >> 6) & 0x3F));
          u8[3] = (char)(0x80 | (cp & 0x3F));
          sb_put(b, u8, 4);
        }
        break;
      }
      default: sb_ch(b, c); break; /* \" \\ \/ */
    }
  }
  return -1;
}

static void skip_ws(const char *text, size_t len, size_t *i) {
  while (*i < len && (text[*i] == ' ' || text[*i] == '\t' || text[*i] == '\r' || text[*i] == '\n'))
    (*i)++;
}

static int import_plover(vt_dict *out, const char *text, size_t len, size_t *bad, char *err,
                         size_t errlen) {
  sbuf key = {NULL, 0, 0, 0}, val = {NULL, 0, 0, 0};
  size_t i = 0;
  int rc = -1;
  if (len >= 3 && (unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB &&
      (unsigned char)text[2] == 0xBF)
    i = 3;
  skip_ws(text, len, &i);
  if (i >= len || text[i] != '{') {
    (void)snprintf(err, errlen, "not a Plover dictionary (it should start with '{')");
    return -1;
  }
  i++;
  skip_ws(text, len, &i);
  if (i < len && text[i] == '}') return 0;
  for (;;) {
    vt_keyset ks;
    skip_ws(text, len, &i);
    key.n = val.n = 0;
    if (key.d) key.d[0] = '\0';
    if (val.d) val.d[0] = '\0';
    if (i >= len || text[i] != '"') break;
    i++;
    if (json_string(text, len, &i, &key)) break;
    skip_ws(text, len, &i);
    if (i >= len || text[i] != ':') break;
    i++;
    skip_ws(text, len, &i);
    if (i >= len || text[i] != '"') break;
    i++;
    if (json_string(text, len, &i, &val)) break;
    if (key.fail || val.fail) break;
    /* One stroke, plain text: formatting ({^}, {#Return}, ...) is Plover's own */
    {
      const char *k = key.d ? key.d : "", *v = val.d ? val.d : "";
      if (strchr(v, '{') || strchr(v, '}') || !*v || vt_plover_stroke_keys(k, &ks) < 2) {
        (*bad)++;
      } else {
        vt_entry e;
        sbuf spec = {NULL, 0, 0, 0};
        int c, first = 1;
        for (c = 0; c < 256; c++)
          if (vt_keyset_has(&ks, (uint8_t)c)) {
            if (!first) sb_ch(&spec, '+');
            sb_str(&spec, vt_key_name((uint8_t)c));
            first = 0;
          }
        memset(&e, 0, sizeof(e));
        e.kind = VT_ENTRY_CHORD;
        e.keys = ks;
        e.action = VT_ACTION_TEXT;
        e.payload = (char *)v;
        e.keys_spec = spec.d;
        if (spec.fail || vt_dict_add(out, &e) != 0) (*bad)++;
        free(spec.d);
      }
    }
    skip_ws(text, len, &i);
    if (i < len && text[i] == ',') {
      i++;
      continue;
    }
    if (i < len && text[i] == '}') rc = 0;
    break;
  }
  free(key.d);
  free(val.d);
  if (rc) (void)snprintf(err, errlen, "the Plover dictionary could not be read near byte %zu", i);
  return rc;
}

int vt_import_parse(vt_dict *out, const char *text, size_t len, vt_format f, size_t *bad,
                    char *err, size_t errlen) {
  size_t dummy = 0;
  if (!bad) bad = &dummy;
  if (f == VT_FORMAT_AUTO) f = vt_format_guess(NULL, text, len);
  switch (f) {
    case VT_FORMAT_TOML: return import_toml(out, text, len, bad, err, errlen);
    case VT_FORMAT_PLOVER: return import_plover(out, text, len, bad, err, errlen);
    case VT_FORMAT_CSV:
    default:
      if (import_csv(out, text, len, bad) != 0) {
        (void)snprintf(err, errlen, "the CSV header needs a 'keys' and an 'output' column");
        return -1;
      }
      return 0;
  }
}
