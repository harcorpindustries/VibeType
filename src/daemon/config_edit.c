#include "config_edit.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
  if (settings != (size_t)-1 && section_end == 0) section_end = n;
  snprintf(newline, sizeof(newline), "%s = %s\n", key, value);

  for (i = 0; i < n; i++) {
    if (i == hit) {
      /* Keep a trailing comment, if the line had one. */
      const char *hash = memchr(lines[i].start, '#', lines[i].len);
      if (hash) {
        size_t keep = lines[i].len - (size_t)(hash - lines[i].start);
        snprintf(newline, sizeof(newline), "%s = %s  ", key, value);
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
    snprintf(err, errlen, "edit failed");
    return -1;
  }
  vt_dict_init(&d);
  rc = vt_dict_load_string(&d, text, strlen(text), err, errlen);
  vt_dict_free(&d);
  if (rc == 0 && vt_write_file(path, text, strlen(text)) != 0) {
    snprintf(err, errlen, "cannot write %s", path);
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
    snprintf(err, errlen, "cannot read %s", path);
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
    snprintf(err, errlen, "cannot read %s", path);
    return -1;
  }
  nt = vt_cfg_remove_block_text(old, line);
  free(old);
  if (!nt) {
    snprintf(err, errlen, "no chord starts on line %d", line);
    return -1;
  }
  return validate_and_write(path, nt, err, errlen);
}
