#include "vibetype/dict.h"
#include "vibetype/keysound.h"
#include "vibetype/typing.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "vibetype/keys.h"
#include "vibetype/toml.h"

static char *dup_str(const char *s) {
  size_t n;
  char *r;
  if (!s) return NULL;
  n = strlen(s);
  r = (char *)malloc(n + 1);
  if (r) memcpy(r, s, n + 1);
  return r;
}

void vt_settings_default(vt_settings *s) {
  s->window_ms = 50;
  s->min_overlap_ms = 30;
  s->sequence_timeout_ms = 500;
  s->undo_window_ms = 1500;
  s->undo_enabled = 1;
  s->auto_space = 0;
  s->auto_capitalize = 1;
  s->finger_guide = 1;
  s->see_through = 1;
  s->transparency = 25;
  s->sound = 0;
  s->sound_volume = 50;
  s->sound_profile = VT_SOUND_TACTILE;
  s->sound_release = 1;
  s->speed_mode = VT_TT_TIME;
  s->speed_time = 30;
  s->speed_count = 25;
  s->speed_quote = 1;
  s->speed_list = VT_TT_ENGLISH_200;
  s->speed_punctuation = 0;
  s->speed_numbers = 0;
  s->speed_caret = 0;
  s->speed_live = 1;
  s->animate = 1;
}

void vt_dict_init(vt_dict *d) {
  memset(d, 0, sizeof(*d));
  vt_settings_default(&d->settings);
}

static void entry_free(vt_entry *e) {
  free(e->payload);
  free(e->app);
  free(e->keys_spec);
  free(e->pack);
  e->payload = NULL;
  e->app = NULL;
  e->keys_spec = NULL;
  e->pack = NULL;
}

void vt_dict_free(vt_dict *d) {
  size_t i;
  for (i = 0; i < d->n_entries; i++) entry_free(&d->entries[i]);
  free(d->entries);
  d->entries = NULL;
  d->n_entries = d->cap_entries = 0;
}

static const char *const k_action_names[] = {"text", "launch", "media", "shell",
                                              "keys", "open",   "control"};

const char *vt_action_name(vt_action_kind a) {
  if ((unsigned)a < sizeof(k_action_names) / sizeof(k_action_names[0]))
    return k_action_names[a];
  return "unknown";
}

int vt_action_from_name(const char *name, vt_action_kind *out) {
  size_t i;
  for (i = 0; i < sizeof(k_action_names) / sizeof(k_action_names[0]); i++) {
    if (strcmp(name, k_action_names[i]) == 0) {
      *out = (vt_action_kind)i;
      return 0;
    }
  }
  return -1;
}

static int is_space(char c) {
  return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

int vt_parse_chord_keys(const char *spec, vt_keyset *out) {
  const char *p = spec;
  int count = 0;
  vt_keyset_clear(out);
  for (;;) {
    const char *start, *end;
    uint8_t k;
    while (is_space(*p)) p++;
    start = p;
    /* A literal '+' cannot be a key name, so it always separates. */
    while (*p && *p != '+') p++;
    end = p;
    while (end > start && is_space(end[-1])) end--;
    if (end == start) return -1;
    k = vt_key_from_name(start, (size_t)(end - start));
    if (k == VT_KEY_NONE || vt_keyset_has(out, k)) return -1;
    vt_keyset_add(out, k);
    count++;
    if (*p == '\0') break;
    p++; /* skip '+' */
  }
  return count;
}

int vt_parse_sequence_keys(const char *spec, uint8_t *out, size_t cap) {
  const char *p = spec;
  size_t n = 0;
  for (;;) {
    const char *start;
    uint8_t k;
    while (is_space(*p) || *p == ',') p++;
    if (*p == '\0') break;
    start = p;
    while (*p && !is_space(*p) && *p != ',') p++;
    k = vt_key_from_name(start, (size_t)(p - start));
    if (k == VT_KEY_NONE || n >= cap) return -1;
    out[n++] = k;
  }
  return n == 0 ? -1 : (int)n;
}

long vt_dict_find_chord(const vt_dict *d, const vt_keyset *keys) {
  size_t i;
  for (i = 0; i < d->n_entries; i++) {
    if (d->entries[i].kind == VT_ENTRY_CHORD &&
        vt_keyset_eq(&d->entries[i].keys, keys))
      return (long)i;
  }
  return -1;
}

static int same_app(const char *a, const char *b) {
  if (!a || !b) return a == b;
  return strcmp(a, b) == 0;
}

static int find_duplicate(const vt_dict *d, const vt_entry *e, size_t limit) {
  size_t i;
  for (i = 0; i < limit; i++) {
    const vt_entry *o = &d->entries[i];
    if (o->kind != e->kind || !same_app(o->app, e->app)) continue;
    if (e->kind == VT_ENTRY_CHORD && vt_keyset_eq(&o->keys, &e->keys))
      return (int)i;
    if (e->kind == VT_ENTRY_SEQUENCE && o->seq_len == e->seq_len &&
        memcmp(o->seq, e->seq, e->seq_len) == 0)
      return (int)i;
  }
  return -1;
}

static vt_entry *push_entry(vt_dict *d) {
  vt_entry *e;
  if (d->n_entries == d->cap_entries) {
    size_t ncap = d->cap_entries ? d->cap_entries * 2 : 32;
    vt_entry *ne = (vt_entry *)realloc(d->entries, ncap * sizeof(*ne));
    if (!ne) return NULL;
    d->entries = ne;
    d->cap_entries = ncap;
  }
  e = &d->entries[d->n_entries++];
  memset(e, 0, sizeof(*e));
  return e;
}

static int validate_entry(const vt_entry *e) {
  if (!e->payload) return -1;
  if (e->kind == VT_ENTRY_CHORD) return vt_keyset_count(&e->keys) >= 2 ? 0 : -1;
  return e->seq_len >= 2 ? 0 : -1;
}

int vt_dict_add(vt_dict *d, const vt_entry *src) {
  vt_entry *e;
  if (validate_entry(src)) return -1;
  if (find_duplicate(d, src, d->n_entries) >= 0) return -1;
  e = push_entry(d);
  if (!e) return -1;
  *e = *src;
  e->payload = dup_str(src->payload);
  e->app = dup_str(src->app);
  e->keys_spec = dup_str(src->keys_spec);
  e->pack = dup_str(src->pack);
  if (!e->payload || (src->app && !e->app) || (src->keys_spec && !e->keys_spec) ||
      (src->pack && !e->pack)) {
    entry_free(e);
    d->n_entries--;
    return -1;
  }
  return 0;
}

/* ---- TOML loading ---------------------------------------------------- */

typedef enum { SEC_ROOT, SEC_SETTINGS, SEC_CHORD, SEC_SEQUENCE } section;

typedef struct {
  vt_dict *d;
  vt_settings settings;
  section sec;
  vt_entry *cur;
  int have_keys;
} load_ctx;

static int fail(char *err, size_t errlen, int line, const char *msg,
                const char *detail) {
  if (err && errlen)
    (void)snprintf(err, errlen, "line %d: %s%s%s", line, msg, detail ? " " : "",
             detail ? detail : "");
  return -1;
}

static int on_table(void *ud, const char *name, int is_array, int line,
                    char *err, size_t errlen) {
  load_ctx *c = (load_ctx *)ud;
  c->cur = NULL;
  if (!is_array && strcmp(name, "settings") == 0) {
    c->sec = SEC_SETTINGS;
    return 0;
  }
  if (is_array && (strcmp(name, "chord") == 0 || strcmp(name, "sequence") == 0)) {
    vt_entry *e = push_entry(c->d);
    if (!e) return fail(err, errlen, line, "out of memory", NULL);
    c->sec = (name[0] == 'c') ? SEC_CHORD : SEC_SEQUENCE;
    e->kind = (c->sec == SEC_CHORD) ? VT_ENTRY_CHORD : VT_ENTRY_SEQUENCE;
    e->action = VT_ACTION_TEXT;
    e->line = line;
    c->cur = e;
    return 0;
  }
  return fail(err, errlen, line, "unknown table", name);
}

static int want_uint(const vt_toml_value *v, uint32_t max, uint32_t *out) {
  if (v->type != VT_TOML_INT || v->i < 0 || v->i > (long long)max) return -1;
  *out = (uint32_t)v->i;
  return 0;
}

static int on_settings_value(load_ctx *c, const char *key,
                             const vt_toml_value *v, int line, char *err,
                             size_t errlen) {
  vt_settings *s = &c->settings;
  uint32_t *target = NULL;
  if (strcmp(key, "window_ms") == 0) target = &s->window_ms;
  else if (strcmp(key, "min_overlap_ms") == 0) target = &s->min_overlap_ms;
  else if (strcmp(key, "sequence_timeout_ms") == 0) target = &s->sequence_timeout_ms;
  else if (strcmp(key, "undo_window_ms") == 0) target = &s->undo_window_ms;
  else if (strcmp(key, "transparency") == 0) {
    if (want_uint(v, 100, &s->transparency) != 0)
      return fail(err, errlen, line, "expected a percentage from 0 to 100 for", key);
    return 0;
  } else if (strcmp(key, "speed_time") == 0 || strcmp(key, "speed_count") == 0) {
    uint32_t *out = key[6] == 't' ? &s->speed_time : &s->speed_count;
    if (want_uint(v, key[6] == 't' ? 600 : 500, out) != 0 || *out == 0)
      return fail(err, errlen, line, "expected a number from 1 for", key);
    return 0;
  } else if (strcmp(key, "speed_mode") == 0 || strcmp(key, "speed_list") == 0 ||
             strcmp(key, "speed_quote") == 0 || strcmp(key, "speed_caret") == 0) {
    static const char *const quotes[] = {"short", "medium", "long"};
    static const char *const carets[] = {"line", "block", "underline"};
    int val = -1, k;
    if (v->type == VT_TOML_STRING) {
      if (key[6] == 'm') val = vt_tt_mode_from_name(v->str);
      else if (key[6] == 'l') val = vt_tt_list_from_name(v->str);
      else
        for (k = 0; k < 3; k++)
          if (!strcmp(v->str, key[6] == 'q' ? quotes[k] : carets[k])) val = k;
    }
    if (val < 0) return fail(err, errlen, line, "unknown value for", key);
    if (key[6] == 'm') s->speed_mode = val;
    else if (key[6] == 'l') s->speed_list = val;
    else if (key[6] == 'q') s->speed_quote = val;
    else s->speed_caret = val;
    return 0;
  } else if (strcmp(key, "sidebar_collapsed") == 0) {
    if (v->type != VT_TOML_BOOL) return fail(err, errlen, line, "expected true/false for", key);
    s->sidebar_collapsed = v->b;
    return 0;
  } else if (strcmp(key, "speed_punctuation") == 0 || strcmp(key, "speed_numbers") == 0 ||
             strcmp(key, "speed_live") == 0) {
    if (v->type != VT_TOML_BOOL) return fail(err, errlen, line, "expected true/false for", key);
    if (key[6] == 'p') s->speed_punctuation = v->b;
    else if (key[6] == 'n') s->speed_numbers = v->b;
    else s->speed_live = v->b;
    return 0;
  } else if (strcmp(key, "sound_volume") == 0) {
    if (want_uint(v, 100, &s->sound_volume) != 0)
      return fail(err, errlen, line, "expected a volume from 0 to 100 for", key);
    return 0;
  } else if (strcmp(key, "sound_profile") == 0) {
    int pr = v->type == VT_TOML_STRING ? vt_sound_profile_from_name(v->str) : -1;
    if (pr < 0)
      return fail(err, errlen, line,
                  "expected \"clicky\", \"tactile\", \"linear\" or \"thocky\" for", key);
    s->sound_profile = pr;
    return 0;
  } else if (strcmp(key, "sound") == 0 || strcmp(key, "sound_release") == 0) {
    if (v->type != VT_TOML_BOOL) return fail(err, errlen, line, "expected true/false for", key);
    if (key[5] == '\0') s->sound = v->b;
    else s->sound_release = v->b;
    return 0;
  } else if (strcmp(key, "packs") == 0) {
    size_t i;
    if (v->type != VT_TOML_STRING_ARRAY || v->n_items > 8)
      return fail(err, errlen, line, "expected a list of up to 8 pack names for", key);
    s->n_packs = 0;
    for (i = 0; i < v->n_items; i++) {
      size_t n = strlen(v->items[i]);
      if (n == 0 || n >= sizeof(s->packs[0]))
        return fail(err, errlen, line, "invalid pack name", v->items[i]);
      memcpy(s->packs[s->n_packs++], v->items[i], n + 1);
    }
    return 0;
  } else if (strcmp(key, "disabled_apps") == 0) {
    size_t i;
    if (v->type != VT_TOML_STRING_ARRAY || v->n_items > 16)
      return fail(err, errlen, line, "expected a list of up to 16 app names for", key);
    s->n_disabled_apps = 0;
    for (i = 0; i < v->n_items; i++) {
      char *q;
      size_t n = strlen(v->items[i]);
      if (n == 0 || n >= sizeof(s->disabled_apps[0]))
        return fail(err, errlen, line, "invalid app name", v->items[i]);
      q = s->disabled_apps[s->n_disabled_apps++];
      memcpy(q, v->items[i], n + 1);
      for (; *q; q++)
        if (*q >= 'A' && *q <= 'Z') *q = (char)(*q - 'A' + 'a');
    }
    return 0;
  } else if (strcmp(key, "stats") == 0 || strcmp(key, "popup") == 0 ||
             strcmp(key, "finger_guide") == 0 || strcmp(key, "see_through") == 0 ||
             strcmp(key, "animate") == 0) {
    if (v->type != VT_TOML_BOOL)
      return fail(err, errlen, line, "expected true/false for", key);
    if (key[0] == 'a') s->animate = v->b;
    else if (key[0] == 's' && key[1] == 't') s->stats_enabled = v->b;
    else if (key[0] == 's') s->see_through = v->b;
    else if (key[0] == 'p') s->popup = v->b;
    else s->finger_guide = v->b;
    return 0;
  } else if (strcmp(key, "keyboard_layout") == 0) {
    size_t i;
    if (v->type != VT_TOML_STRING || v->str_len >= sizeof(s->keyboard_layout))
      return fail(err, errlen, line, "expected a layout name such as \"de\" for", key);
    for (i = 0; i < v->str_len; i++) {
      char ch = v->str[i];
      if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') ||
            ch == '_' || ch == '-' || ch == '(' || ch == ')' || ch == '+' || ch == ':'))
        return fail(err, errlen, line, "invalid keyboard layout", v->str);
    }
    memcpy(s->keyboard_layout, v->str, v->str_len + 1);
    return 0;
  } else if (strcmp(key, "undo") == 0 || strcmp(key, "auto_space") == 0 ||
           strcmp(key, "auto_capitalize") == 0) {
    if (v->type != VT_TOML_BOOL)
      return fail(err, errlen, line, "expected true/false for", key);
    if (key[0] == 'u') s->undo_enabled = v->b;
    else if (key[5] == 's') s->auto_space = v->b;
    else s->auto_capitalize = v->b;
    return 0;
  } else {
    return fail(err, errlen, line, "unknown setting", key);
  }
  if (want_uint(v, 60000, target))
    return fail(err, errlen, line, "expected a number 0..60000 for", key);
  return 0;
}

static int on_entry_value(load_ctx *c, const char *key, const vt_toml_value *v,
                          int line, char *err, size_t errlen) {
  vt_entry *e = c->cur;
  if (strcmp(key, "window_ms") == 0) {
    if (want_uint(v, 60000, &e->window_ms))
      return fail(err, errlen, line, "expected a number 0..60000 for", key);
    return 0;
  }
  if (v->type != VT_TOML_STRING)
    return fail(err, errlen, line, "expected a string for", key);

  if (strcmp(key, "keys") == 0) {
    free(e->keys_spec);
    e->keys_spec = dup_str(v->str);
    if (e->kind == VT_ENTRY_CHORD) {
      int n = vt_parse_chord_keys(v->str, &e->keys);
      if (n < 0) return fail(err, errlen, line, "invalid chord keys", v->str);
      if (n < 2) return fail(err, errlen, line, "a chord needs at least 2 keys:", v->str);
    } else {
      int n = vt_parse_sequence_keys(v->str, e->seq, VT_MAX_SEQ);
      int i;
      if (n < 0) return fail(err, errlen, line, "invalid sequence keys", v->str);
      if (n < 2) return fail(err, errlen, line, "a sequence needs at least 2 keys:", v->str);
      e->seq_len = (uint8_t)n;
      vt_keyset_clear(&e->keys);
      for (i = 0; i < n; i++) vt_keyset_add(&e->keys, e->seq[i]);
    }
    return 0;
  }
  if (strcmp(key, "action") == 0) {
    if (vt_action_from_name(v->str, &e->action))
      return fail(err, errlen, line, "unknown action", v->str);
    return 0;
  }
  if (strcmp(key, "app") == 0) {
    char *q;
    free(e->app);
    e->app = dup_str(v->str);
    if (!e->app) return fail(err, errlen, line, "out of memory", NULL);
    for (q = e->app; *q; q++)
      if (*q >= 'A' && *q <= 'Z') *q = (char)(*q - 'A' + 'a');
    return 0;
  }
  if (strcmp(key, "output") == 0 || strcmp(key, "target") == 0 ||
      strcmp(key, "command") == 0) {
    if (e->payload)
      return fail(err, errlen, line, "entry already has an output/target/command:", key);
    e->payload = dup_str(v->str);
    return e->payload ? 0 : fail(err, errlen, line, "out of memory", NULL);
  }
  return fail(err, errlen, line, "unknown field", key);
}

static int on_value(void *ud, const char *key, const vt_toml_value *v, int line,
                    char *err, size_t errlen) {
  load_ctx *c = (load_ctx *)ud;
  switch (c->sec) {
    case SEC_SETTINGS:
      return on_settings_value(c, key, v, line, err, errlen);
    case SEC_CHORD:
    case SEC_SEQUENCE:
      return on_entry_value(c, key, v, line, err, errlen);
    default:
      return fail(err, errlen, line, "value outside of a table:", key);
  }
}

int vt_dict_load_string(vt_dict *d, const char *src, size_t len, char *err,
                        size_t errlen) {
  load_ctx c;
  vt_toml_handler h;
  size_t first = d->n_entries, i;

  memset(&c, 0, sizeof(c));
  c.d = d;
  c.settings = d->settings;
  c.sec = SEC_ROOT;
  h.on_table = on_table;
  h.on_value = on_value;

  if (vt_toml_parse(src, len, &h, &c, err, errlen)) goto rollback;

  /* Pausing no longer exists: pause/resume/toggle chords from older chord
   * files are dropped, so their keys simply type again. */
  for (i = first; i < d->n_entries;) {
    vt_entry *e = &d->entries[i];
    if (e->action == VT_ACTION_CONTROL && e->payload &&
        (!strcmp(e->payload, "pause") || !strcmp(e->payload, "resume") ||
         !strcmp(e->payload, "toggle"))) {
      entry_free(e);
      memmove(e, e + 1, (d->n_entries - i - 1) * sizeof(*e));
      d->n_entries--;
      continue;
    }
    i++;
  }

  for (i = first; i < d->n_entries; i++) {
    vt_entry *e = &d->entries[i];
    int dup;
    if (e->kind == VT_ENTRY_CHORD ? vt_keyset_is_empty(&e->keys) : e->seq_len == 0) {
      fail(err, errlen, e->line, "entry is missing 'keys'", NULL);
      goto rollback;
    }
    if (!e->payload) {
      fail(err, errlen, e->line, "entry is missing 'output' (or target/command)", NULL);
      goto rollback;
    }
    dup = find_duplicate(d, e, i);
    if (dup >= 0) {
      char where[32];
      (void)snprintf(where, sizeof(where), "line %d", d->entries[dup].line);
      fail(err, errlen, e->line, "duplicate keys; first defined at", where);
      goto rollback;
    }
  }
  d->settings = c.settings;
  return 0;

rollback:
  for (i = first; i < d->n_entries; i++) entry_free(&d->entries[i]);
  d->n_entries = first;
  return -1;
}

int vt_dict_load_file(vt_dict *d, const char *path, char *err, size_t errlen) {
  FILE *f = fopen(path, "rb");
  char *buf;
  long sz;
  size_t got;
  int rc;
  if (!f) {
    if (err && errlen) (void)snprintf(err, errlen, "cannot open %s", path);
    return -1;
  }
  if (fseek(f, 0, SEEK_END) != 0 || (sz = ftell(f)) < 0 || sz > (16L << 20) ||
      fseek(f, 0, SEEK_SET) != 0) {
    (void)fclose(f);
    if (err && errlen) (void)snprintf(err, errlen, "cannot read %s", path);
    return -1;
  }
  buf = (char *)malloc((size_t)sz + 1);
  if (!buf) {
    (void)fclose(f);
    if (err && errlen) (void)snprintf(err, errlen, "out of memory");
    return -1;
  }
  got = fread(buf, 1, (size_t)sz, f);
  (void)fclose(f);
  if (got > (size_t)sz) got = (size_t)sz; /* fread never returns more */
  /* NOLINTNEXTLINE(clang-analyzer-security.ArrayBound): got <= sz, and buf holds sz + 1 */
  buf[got] = '\0';
  rc = vt_dict_load_string(d, buf, got, err, errlen);
  free(buf);
  return rc;
}
