#include "config_edit.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "daemon.h"
#include "sys.h"
#include "vibetype/dict.h"

typedef struct {
  const char *start;
  size_t len; /* including the newline, if any */
} line_ref;

static size_t split_lines(const char *text, line_ref *out, size_t cap) {
  size_t n = 0;
  const char *p = text;
  while (*p && n < cap) {
    const char *nl = strchr(p, '\n');
    size_t len = nl ? (size_t)(nl - p) + 1 : strlen(p);
    out[n].start = p;
    out[n].len = len;
    n++;
    p += len;
  }
  return n;
}

static const char *skip_ws(const char *p, const char *end) {
  while (p < end && (*p == ' ' || *p == '\t')) p++;
  return p;
}

static int is_header(const line_ref *l) {
  const char *p = skip_ws(l->start, l->start + l->len);
  return p < l->start + l->len && *p == '[';
}

static int header_is(const line_ref *l, const char *name) {
  const char *p = skip_ws(l->start, l->start + l->len), *end = l->start + l->len;
  size_t n = strlen(name);
  return (size_t)(end - p) >= n && memcmp(p, name, n) == 0;
}

/* Does the line assign `key`? */
static int assigns(const line_ref *l, const char *key) {
  const char *p = skip_ws(l->start, l->start + l->len), *end = l->start + l->len;
  size_t n = strlen(key);
  if ((size_t)(end - p) < n || memcmp(p, key, n) != 0) return 0;
  p = skip_ws(p + n, end);
  return p < end && *p == '=';
}

typedef struct {
  char *d;
  size_t len, cap;
} sb;

static void sb_put(sb *b, const char *s, size_t n) {
  if (!b->d && b->cap == (size_t)-1) return;
  if (b->len + n + 1 > b->cap) {
    size_t cap = b->cap ? b->cap : 1024;
    char *nd;
    while (cap < b->len + n + 1) cap *= 2;
    nd = (char *)realloc(b->d, cap);
    if (!nd) {
      free(b->d);
      b->d = NULL;
      b->cap = (size_t)-1;
      return;
    }
    b->d = nd;
    b->cap = cap;
  }
  if (!b->d) return;
  memcpy(b->d + b->len, s, n);
  b->len += n;
  b->d[b->len] = '\0';
}

#define MAX_LINES 20000

char *vt_cfg_set_setting_text(const char *text, const char *key, const char *value) {
  line_ref *lines = (line_ref *)malloc(MAX_LINES * sizeof(line_ref));
  size_t n, i, settings = (size_t)-1, section_end = 0, hit = (size_t)-1;
  sb b = {NULL, 0, 0};
  char newline[256];
  if (!lines) return NULL;
  n = split_lines(text, lines, MAX_LINES);
  for (i = 0; i < n; i++) {
    if (is_header(&lines[i])) {
      if (settings != (size_t)-1 && section_end == 0) section_end = i;
      if (header_is(&lines[i], "[settings]")) {
        settings = i;
        section_end = 0;
      }
    } else if (settings != (size_t)-1 && section_end == 0 && assigns(&lines[i], key)) {
      hit = i;
    }
  }
  (void)snprintf(newline, sizeof(newline), "%s = %s\n", key, value);

  for (i = 0; i < n; i++) {
    if (i == hit) {
      /* Keep a trailing comment, if the line had one. */
      const char *hash = memchr(lines[i].start, '#', lines[i].len);
      if (hash) {
        size_t keep = lines[i].len - (size_t)(hash - lines[i].start);
        (void)snprintf(newline, sizeof(newline), "%s = %s  ", key, value);
        sb_put(&b, newline, strlen(newline));
        sb_put(&b, hash, keep);
        if (hash[keep - 1] != '\n') sb_put(&b, "\n", 1);
      } else {
        sb_put(&b, newline, strlen(newline));
      }
      continue;
    }
    sb_put(&b, lines[i].start, lines[i].len);
    if (hit == (size_t)-1 && settings != (size_t)-1 && i == settings) {
      if (lines[i].start[lines[i].len - 1] != '\n') sb_put(&b, "\n", 1);
      sb_put(&b, newline, strlen(newline));
    }
  }
  if (settings == (size_t)-1) {
    /* No [settings] table yet: put one at the top. */
    sb out = {NULL, 0, 0};
    sb_put(&out, "[settings]\n", 11);
    sb_put(&out, newline, strlen(newline));
    sb_put(&out, "\n", 1);
    if (b.d) sb_put(&out, b.d, b.len);
    free(b.d);
    b = out;
  }
  free(lines);
  if (!b.d) b.d = (char *)calloc(1, 1);
  return b.d;
}

char *vt_cfg_remove_block_text(const char *text, int line) {
  line_ref *lines = (line_ref *)malloc(MAX_LINES * sizeof(line_ref));
  size_t n, i, start, end;
  sb b = {NULL, 0, 0};
  if (!lines) return NULL;
  n = split_lines(text, lines, MAX_LINES);
  if (line < 1 || (size_t)line > n || !is_header(&lines[line - 1]) ||
      !(header_is(&lines[line - 1], "[[chord]]") || header_is(&lines[line - 1], "[[sequence]]"))) {
    free(lines);
    return NULL;
  }
  start = (size_t)line - 1;
  /* Take comment lines directly above the block with it. */
  while (start > 0) {
    const char *p = skip_ws(lines[start - 1].start, lines[start - 1].start + lines[start - 1].len);
    if (*p != '#') break;
    start--;
  }
  for (end = (size_t)line; end < n && !is_header(&lines[end]); end++) {
  }
  /* Leave the comments that belong to the next block where they are. */
  while (end > (size_t)line) {
    const char *p = skip_ws(lines[end - 1].start, lines[end - 1].start + lines[end - 1].len);
    if (*p != '#' && *p != '\n' && *p != '\r') break;
    end--;
  }
  for (i = 0; i < n; i++)
    if (i < start || i >= end) sb_put(&b, lines[i].start, lines[i].len);
  free(lines);
  if (!b.d) b.d = (char *)calloc(1, 1);
  return b.d;
}

static int validate_and_write(const char *path, char *text, char *err, size_t errlen) {
  vt_dict d;
  int rc;
  if (!text) {
    (void)snprintf(err, errlen, "edit failed");
    return -1;
  }
  vt_dict_init(&d);
  rc = vt_dict_load_string(&d, text, strlen(text), err, errlen);
  vt_dict_free(&d);
  if (rc == 0 && vt_write_file(path, text, strlen(text)) != 0) {
    (void)snprintf(err, errlen, "cannot write %s", path);
    rc = -1;
  }
  free(text);
  return rc;
}

int vt_cfg_set_setting(const char *path, const char *key, const char *value, char *err,
                       size_t errlen) {
  char *old = vt_read_file(path, NULL);
  char *nt;
  if (!old) {
    (void)snprintf(err, errlen, "cannot read %s", path);
    return -1;
  }
  nt = vt_cfg_set_setting_text(old, key, value);
  free(old);
  return validate_and_write(path, nt, err, errlen);
}

int vt_cfg_remove_entry(const char *path, int line, char *err, size_t errlen) {
  char *old = vt_read_file(path, NULL);
  char *nt;
  if (!old) {
    (void)snprintf(err, errlen, "cannot read %s", path);
    return -1;
  }
  nt = vt_cfg_remove_block_text(old, line);
  free(old);
  if (!nt) {
    (void)snprintf(err, errlen, "no chord starts on line %d", line);
    return -1;
  }
  return validate_and_write(path, nt, err, errlen);
}

/* ---- import and export ------------------------------------------------ */

static const char *base_name(const char *p) {
  const char *b = p, *s;
  for (s = p; *s; s++)
    if (*s == '/' || *s == '\\') b = s + 1;
  return b;
}

int vt_action_runs_things(int action) {
  return action == VT_ACTION_LAUNCH || action == VT_ACTION_OPEN || action == VT_ACTION_SHELL ||
         action == VT_ACTION_KEYS;
}

void vt_import_result_free(vt_import_result *r) {
  if (!r) return;
  free(r->command_list);
  r->command_list = NULL;
  r->n_command_list = 0;
}

/* One line of the list of chords that run things. */
static void note_command(vt_import_result *r, const vt_entry *e) {
  char line[400], keys[120];
  const char *ks = e->keys_spec ? e->keys_spec : "";
  size_t k = 0, have = r->command_list ? strlen(r->command_list) : 0, add;
  const char *p;
  char *nl;
  (void)snprintf(keys, sizeof(keys), "%s", ks);
  k = (size_t)snprintf(line, sizeof(line), "%s\t%s\t", keys, vt_action_name(e->action));
  for (p = e->payload ? e->payload : ""; *p && k + 5 < sizeof(line); p++) {
    unsigned char c = (unsigned char)*p;
    if (c == '\n' || c == '\t' || c == '\r') line[k++] = ' ';
    else if (c >= 0x20 && c != 0x7F) line[k++] = (char)c;
  }
  if (*p) {
    memcpy(line + k, "...", 3);
    k += 3;
  }
  line[k++] = '\n';
  line[k] = '\0';
  add = strlen(line);
  nl = (char *)realloc(r->command_list, have + add + 1);
  if (!nl) return;
  memcpy(nl + have, line, add + 1);
  r->command_list = nl;
  r->n_command_list++;
}

int vt_cfg_import_text(const char *path, const char *text, size_t len, vt_format fmt,
                       const char *name, size_t limit, unsigned flags, vt_import_result *r,
                       char *err, size_t errlen) {
  int dry_run = (flags & VT_IMPORT_DRY_RUN) != 0;
  int allow = (flags & VT_IMPORT_ALLOW_COMMANDS) != 0;
  vt_dict cur, in;
  char *old = NULL, *combined = NULL;
  size_t old_len = 0, i, add_len = 0;
  char **blocks = NULL;
  int rc = -1;

  memset(r, 0, sizeof(*r));
  if (fmt == VT_FORMAT_AUTO) fmt = vt_format_guess(name, text, len);
  r->format = fmt;
  if (vt_ensure_config(path) != 0 || !(old = vt_read_file(path, &old_len))) {
    (void)snprintf(err, errlen, "cannot read %s", path);
    return -1;
  }
  vt_dict_init(&cur);
  vt_dict_init(&in);
  if (vt_dict_load_string(&cur, old, old_len, err, errlen) != 0) {
    char why[400];
    (void)snprintf(why, sizeof(why), "%s", err);
    (void)snprintf(err, errlen, "fix your chord file first: %s", why);
    goto done;
  }
  if (vt_import_parse(&in, text, len, fmt, &r->bad, err, errlen) != 0) goto done;
  blocks = (char **)calloc(in.n_entries + 1, sizeof(char *));
  if (!blocks) {
    (void)snprintf(err, errlen, "out of memory");
    goto done;
  }
  for (i = 0; i < in.n_entries; i++) {
    const vt_entry *e = &in.entries[i];
    vt_entry probe = *e;
    if (limit && r->added >= limit) {
      r->over++;
      continue;
    }
    probe.pack = NULL;
    /* the same keys (for the same app) are yours already: keep yours */
    if (vt_dict_add(&cur, &probe) != 0) {
      r->existing++;
      continue;
    }
    if (vt_action_runs_things((int)e->action)) {
      note_command(r, e);
      if (!allow) {
        r->commands++;
        continue;
      }
    }
    blocks[r->added] = vt_entry_toml(e);
    if (!blocks[r->added]) {
      (void)snprintf(err, errlen, "out of memory");
      goto done;
    }
    add_len += strlen(blocks[r->added]) + 1;
    r->added++;
  }
  if (r->added == 0 || dry_run) {
    rc = 0;
    goto done;
  }
  {
    char head[400];
    size_t n;
    (void)snprintf(head, sizeof(head), "\n# Imported from %.200s (%s)\n", name ? base_name(name) : "a file",
             vt_format_name(fmt));
    combined = (char *)malloc(old_len + strlen(head) + add_len + 2);
    if (!combined) {
      (void)snprintf(err, errlen, "out of memory");
      goto done;
    }
    memcpy(combined, old, old_len);
    n = old_len;
    if (n && combined[n - 1] != '\n') combined[n++] = '\n';
    memcpy(combined + n, head, strlen(head));
    n += strlen(head);
    for (i = 0; i < r->added; i++) {
      size_t bl;
      /* NOLINTNEXTLINE(clang-analyzer-security.ArrayBound): added <= n_entries, and blocks holds n_entries + 1 */
      if (!blocks[i]) continue;
      bl = strlen(blocks[i]);
      if (i) combined[n++] = '\n';
      memcpy(combined + n, blocks[i], bl);
      n += bl;
    }
    combined[n] = '\0';
    rc = validate_and_write(path, combined, err, errlen); /* frees combined */
    combined = NULL;
  }
done:
  if (rc != 0) vt_import_result_free(r);
  if (blocks) {
    for (i = 0; i < in.n_entries; i++) free(blocks[i]);
    free(blocks);
  }
  free(combined);
  free(old);
  vt_dict_free(&cur);
  vt_dict_free(&in);
  return rc;
}

int vt_cfg_import(const char *path, const char *file, vt_format fmt, size_t limit, unsigned flags,
                  vt_import_result *r, char *err, size_t errlen) {
  size_t len = 0;
  char *text = NULL;
  int rc = vt_read_regular_file(file, VT_IMPORT_MAX_BYTES, &text, &len);
  memset(r, 0, sizeof(*r));
  if (rc != 0) {
    if (rc == VT_READ_NOT_FILE) (void)snprintf(err, errlen, "%s is not a file", file);
    else if (rc == VT_READ_TOO_BIG)
      (void)snprintf(err, errlen, "%s is too big for a chord list (over %zu MB)", file,
               VT_IMPORT_MAX_BYTES / ((size_t)1024 * 1024));
    else (void)snprintf(err, errlen, "cannot read %s", file);
    return -1;
  }
  rc = vt_cfg_import_text(path, text, len, fmt, file, limit, flags, r, err, errlen);
  free(text);
  return rc;
}

int vt_cfg_export(const char *path, const char *out, vt_format fmt, size_t *count, char *err,
                  size_t errlen) {
  vt_dict d;
  char *text;
  size_t len = 0, n = 0;
  int rc = 0;
  if (fmt == VT_FORMAT_AUTO) fmt = vt_format_guess(out, "", 0);
  if (fmt == VT_FORMAT_PLOVER) {
    (void)snprintf(err, errlen, "chords can be exported as a chord file (.toml) or CSV (.csv)");
    return -1;
  }
  vt_dict_init(&d);
  if (vt_dict_load_file(&d, path, err, errlen) != 0) {
    vt_dict_free(&d);
    return -1;
  }
  text = vt_export_text(&d, fmt, &len, &n);
  vt_dict_free(&d);
  if (!text) {
    (void)snprintf(err, errlen, "out of memory");
    return -1;
  }
  if (!strcmp(out, "-")) {
    (void)fwrite(text, 1, len, stdout);
  } else if (vt_write_file(out, text, len) != 0) {
    (void)snprintf(err, errlen, "cannot write %s", out);
    rc = -1;
  }
  free(text);
  if (count) *count = n;
  return rc;
}
