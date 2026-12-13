#include "vibetype/toml.h"

#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define VT_TOML_MAX_KEY 128
#define VT_TOML_MAX_ITEMS 256

typedef struct {
  const char *p;
  const char *end;
  int line;
  char *err;
  size_t errlen;
} parser;

typedef struct {
  char *data;
  size_t len;
  size_t cap;
} sbuf;

static void set_err(parser *ps, const char *fmt, ...) {
  va_list ap;
  int n;
  if (!ps->err || ps->errlen == 0) return;
  n = snprintf(ps->err, ps->errlen, "line %d: ", ps->line);
  if (n < 0 || (size_t)n >= ps->errlen) return;
  va_start(ap, fmt);
  (void)vsnprintf(ps->err + n, ps->errlen - (size_t)n, fmt, ap);
  va_end(ap);
}

static int sb_push(sbuf *b, char c) {
  if (b->len + 1 >= b->cap) {
    size_t ncap = b->cap ? b->cap * 2 : 64;
    char *nd = (char *)realloc(b->data, ncap);
    if (!nd) return -1;
    b->data = nd;
    b->cap = ncap;
  }
  b->data[b->len++] = c;
  b->data[b->len] = '\0';
  return 0;
}

static int sb_push_utf8(sbuf *b, unsigned long cp) {
  if (cp < 0x80) return sb_push(b, (char)cp);
  if (cp < 0x800) {
    return sb_push(b, (char)(0xC0 | (cp >> 6))) ||
           sb_push(b, (char)(0x80 | (cp & 0x3F)));
  }
  if (cp < 0x10000) {
    return sb_push(b, (char)(0xE0 | (cp >> 12))) ||
           sb_push(b, (char)(0x80 | ((cp >> 6) & 0x3F))) ||
           sb_push(b, (char)(0x80 | (cp & 0x3F)));
  }
  return sb_push(b, (char)(0xF0 | (cp >> 18))) ||
         sb_push(b, (char)(0x80 | ((cp >> 12) & 0x3F))) ||
         sb_push(b, (char)(0x80 | ((cp >> 6) & 0x3F))) ||
         sb_push(b, (char)(0x80 | (cp & 0x3F)));
}

static int at_end(const parser *ps) { return ps->p >= ps->end; }

static int starts_with(const parser *ps, const char *s) {
  size_t n = strlen(s);
  return (size_t)(ps->end - ps->p) >= n && memcmp(ps->p, s, n) == 0;
}

static void skip_ws(parser *ps) {
  while (!at_end(ps) && (*ps->p == ' ' || *ps->p == '\t')) ps->p++;
}

static void skip_comment(parser *ps) {
  if (!at_end(ps) && *ps->p == '#') {
    while (!at_end(ps) && *ps->p != '\n') ps->p++;
  }
}

/* Skips whitespace, newlines and comments (used inside arrays). */
static void skip_ws_nl(parser *ps) {
  for (;;) {
    skip_ws(ps);
    skip_comment(ps);
    if (at_end(ps)) return;
    if (*ps->p == '\r' && ps->p + 1 < ps->end && ps->p[1] == '\n') ps->p++;
    if (*ps->p == '\n') {
      ps->line++;
      ps->p++;
      continue;
    }
    return;
  }
}

/* After a statement: optional whitespace/comment, then newline or EOF. */
static int expect_eol(parser *ps) {
  skip_ws(ps);
  skip_comment(ps);
  if (at_end(ps)) return 0;
  if (*ps->p == '\r' && ps->p + 1 < ps->end && ps->p[1] == '\n') ps->p++;
  if (*ps->p == '\n') {
    ps->p++;
    ps->line++;
    return 0;
  }
  set_err(ps, "unexpected '%c' after value", *ps->p);
  return -1;
}

static int hexval(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

static int parse_escape(parser *ps, sbuf *out) {
  char c;
  if (at_end(ps)) {
    set_err(ps, "unterminated escape");
    return -1;
  }
  c = *ps->p++;
  switch (c) {
    case 'b': return sb_push(out, '\b');
    case 't': return sb_push(out, '\t');
    case 'n': return sb_push(out, '\n');
    case 'f': return sb_push(out, '\f');
    case 'r': return sb_push(out, '\r');
    case 'e': return sb_push(out, '\x1b');
    case '"': return sb_push(out, '"');
    case '\\': return sb_push(out, '\\');
    case 'u':
    case 'U': {
      int digits = (c == 'u') ? 4 : 8;
      unsigned long cp = 0;
      int i;
      for (i = 0; i < digits; i++) {
        int h;
        if (at_end(ps) || (h = hexval(*ps->p)) < 0) {
          set_err(ps, "invalid unicode escape");
          return -1;
        }
        cp = (cp << 4) | (unsigned long)h;
        ps->p++;
      }
      if (cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) {
        set_err(ps, "invalid unicode code point");
        return -1;
      }
      return sb_push_utf8(out, cp);
    }
    default:
      set_err(ps, "invalid escape '\\%c'", c);
      return -1;
  }
}

/* Parses any string form at ps->p into out. */
static int parse_string(parser *ps, sbuf *out) {
  if (starts_with(ps, "\"\"\"")) {
    ps->p += 3;
    /* A newline right after the opening delimiter is trimmed. */
    if (starts_with(ps, "\r\n")) {
      ps->p += 2;
      ps->line++;
    } else if (starts_with(ps, "\n")) {
      ps->p++;
      ps->line++;
    }
    for (;;) {
      if (at_end(ps)) {
        set_err(ps, "unterminated multi-line string");
        return -1;
      }
      if (starts_with(ps, "\"\"\"")) {
        /* Up to two extra quotes may close the string ("""" or """""). */
        int extra = 0;
        while (extra < 2 && ps->p + 3 + extra < ps->end &&
               ps->p[3 + extra] == '"')
          extra++;
        while (extra-- > 0) {
          if (sb_push(out, '"')) return -1;
          ps->p++;
        }
        ps->p += 3;
        return 0;
      }
      if (*ps->p == '\\') {
        const char *q = ps->p + 1;
        /* Line-ending backslash: trim the newline and following whitespace. */
        while (q < ps->end && (*q == ' ' || *q == '\t')) q++;
        if (q < ps->end && (*q == '\n' || *q == '\r')) {
          ps->p = q;
          while (!at_end(ps) && (*ps->p == ' ' || *ps->p == '\t' ||
                                 *ps->p == '\n' || *ps->p == '\r')) {
            if (*ps->p == '\n') ps->line++;
            ps->p++;
          }
          continue;
        }
        ps->p++;
        if (parse_escape(ps, out)) return -1;
        continue;
      }
      if (*ps->p == '\n') ps->line++;
      if (*ps->p == '\r' && ps->p + 1 < ps->end && ps->p[1] == '\n') {
        ps->p++;
        continue; /* normalise CRLF to LF */
      }
      if (sb_push(out, *ps->p++)) return -1;
    }
  }
  if (starts_with(ps, "'''")) {
    ps->p += 3;
    if (starts_with(ps, "\r\n")) {
      ps->p += 2;
      ps->line++;
    } else if (starts_with(ps, "\n")) {
      ps->p++;
      ps->line++;
    }
    for (;;) {
      if (at_end(ps)) {
        set_err(ps, "unterminated multi-line literal string");
        return -1;
      }
      if (starts_with(ps, "'''")) {
        int extra = 0;
        while (extra < 2 && ps->p + 3 + extra < ps->end &&
               ps->p[3 + extra] == '\'')
          extra++;
        while (extra-- > 0) {
          if (sb_push(out, '\'')) return -1;
          ps->p++;
        }
        ps->p += 3;
        return 0;
      }
      if (*ps->p == '\n') ps->line++;
      if (*ps->p == '\r' && ps->p + 1 < ps->end && ps->p[1] == '\n') {
        ps->p++;
        continue;
      }
      if (sb_push(out, *ps->p++)) return -1;
    }
  }
  if (*ps->p == '"') {
    ps->p++;
    for (;;) {
      if (at_end(ps) || *ps->p == '\n') {
        set_err(ps, "unterminated string");
        return -1;
      }
      if (*ps->p == '"') {
        ps->p++;
        return 0;
      }
      if (*ps->p == '\\') {
        ps->p++;
        if (parse_escape(ps, out)) return -1;
        continue;
      }
      if (sb_push(out, *ps->p++)) return -1;
    }
  }
  if (*ps->p == '\'') {
    ps->p++;
    for (;;) {
      if (at_end(ps) || *ps->p == '\n') {
        set_err(ps, "unterminated literal string");
        return -1;
      }
      if (*ps->p == '\'') {
        ps->p++;
        return 0;
      }
      if (sb_push(out, *ps->p++)) return -1;
    }
  }
  set_err(ps, "expected string");
  return -1;
}

static int is_bare_key_char(char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
         (c >= '0' && c <= '9') || c == '_' || c == '-';
}

static int parse_key(parser *ps, char *key, size_t keycap) {
  skip_ws(ps);
  if (at_end(ps)) {
    set_err(ps, "expected key");
    return -1;
  }
  if (*ps->p == '"' || *ps->p == '\'') {
    sbuf b = {0, 0, 0};
    if (parse_string(ps, &b)) {
      free(b.data);
      return -1;
    }
    if (b.len == 0 || b.len >= keycap) {
      free(b.data);
      set_err(ps, "invalid key length");
      return -1;
    }
    memcpy(key, b.data, b.len + 1);
    free(b.data);
  } else {
    size_t n = 0;
    while (!at_end(ps) && is_bare_key_char(*ps->p)) {
      if (n + 1 >= keycap) {
        set_err(ps, "key too long");
        return -1;
      }
      key[n++] = *ps->p++;
    }
    if (n == 0) {
      set_err(ps, "expected key");
      return -1;
    }
    key[n] = '\0';
  }
  skip_ws(ps);
  if (!at_end(ps) && *ps->p == '.') {
    set_err(ps, "dotted keys are not supported");
    return -1;
  }
  return 0;
}

static int parse_number_or_bool(parser *ps, vt_toml_value *v) {
  char tmp[64];
  size_t n = 0, i, j = 0;
  int is_float = 0;
  char *endp;

  if (starts_with(ps, "true") &&
      (ps->p + 4 >= ps->end || !is_bare_key_char(ps->p[4]))) {
    ps->p += 4;
    v->type = VT_TOML_BOOL;
    v->b = 1;
    return 0;
  }
  if (starts_with(ps, "false") &&
      (ps->p + 5 >= ps->end || !is_bare_key_char(ps->p[5]))) {
    ps->p += 5;
    v->type = VT_TOML_BOOL;
    v->b = 0;
    return 0;
  }
  while (ps->p + n < ps->end) {
    char c = ps->p[n];
    if ((c >= '0' && c <= '9') || c == '+' || c == '-' || c == '_' ||
        c == '.' || c == 'e' || c == 'E') {
      if (c == '.' || c == 'e' || c == 'E') is_float = 1;
      n++;
    } else {
      break;
    }
  }
  if (n == 0 || n >= sizeof(tmp)) {
    set_err(ps, "invalid value");
    return -1;
  }
  for (i = 0; i < n; i++) {
    if (ps->p[i] == '_') continue;
    tmp[j++] = ps->p[i];
  }
  tmp[j] = '\0';
  errno = 0;
  if (is_float) {
    v->type = VT_TOML_FLOAT;
    v->f = strtod(tmp, &endp);
  } else {
    v->type = VT_TOML_INT;
    v->i = strtoll(tmp, &endp, 10);
  }
  if (*endp != '\0' || errno == ERANGE) {
    set_err(ps, "invalid number '%s'", tmp);
    return -1;
  }
  ps->p += n;
  return 0;
}

static int parse_array(parser *ps, char ***items_out, size_t *n_out) {
  char **items = NULL;
  size_t n = 0;
  ps->p++; /* '[' */
  for (;;) {
    sbuf b = {0, 0, 0};
    skip_ws_nl(ps);
    if (at_end(ps)) {
      set_err(ps, "unterminated array");
      goto fail;
    }
    if (*ps->p == ']') {
      ps->p++;
      break;
    }
    if (*ps->p != '"' && *ps->p != '\'') {
      set_err(ps, "only arrays of strings are supported");
      goto fail;
    }
    if (n >= VT_TOML_MAX_ITEMS) {
      set_err(ps, "array too long");
      goto fail;
    }
    if (parse_string(ps, &b)) {
      free(b.data);
      goto fail;
    }
    if (!b.data) {
      b.data = (char *)malloc(1);
      if (!b.data) goto fail;
      b.data[0] = '\0';
    }
    {
      char **ni = (char **)realloc(items, (n + 1) * sizeof(*items));
      if (!ni) {
        free(b.data);
        goto fail;
      }
      items = ni;
      items[n++] = b.data;
    }
    skip_ws_nl(ps);
    if (!at_end(ps) && *ps->p == ',') {
      ps->p++;
      continue;
    }
    skip_ws_nl(ps);
    if (!at_end(ps) && *ps->p == ']') {
      ps->p++;
      break;
    }
    set_err(ps, "expected ',' or ']' in array");
    goto fail;
  }
  *items_out = items;
  *n_out = n;
  return 0;
fail:
  while (n > 0) free(items[--n]);
  free(items);
  return -1;
}

static int parse_table_header(parser *ps, const vt_toml_handler *h, void *ud) {
  char name[VT_TOML_MAX_KEY];
  int is_array = 0;
  int line = ps->line;
  ps->p++; /* '[' */
  if (!at_end(ps) && *ps->p == '[') {
    is_array = 1;
    ps->p++;
  }
  if (parse_key(ps, name, sizeof(name))) return -1;
  if (at_end(ps) || *ps->p != ']') {
    set_err(ps, "expected ']'");
    return -1;
  }
  ps->p++;
  if (is_array) {
    if (at_end(ps) || *ps->p != ']') {
      set_err(ps, "expected ']]'");
      return -1;
    }
    ps->p++;
  }
  if (expect_eol(ps)) return -1;
  if (h->on_table && h->on_table(ud, name, is_array, line, ps->err, ps->errlen))
    return -1;
  return 0;
}

static int parse_keyval(parser *ps, const vt_toml_handler *h, void *ud) {
  char key[VT_TOML_MAX_KEY];
  vt_toml_value v;
  sbuf b = {0, 0, 0};
  char **items = NULL;
  size_t n_items = 0, i;
  int line = ps->line;
  int rc = -1;

  memset(&v, 0, sizeof(v));
  if (parse_key(ps, key, sizeof(key))) return -1;
  if (at_end(ps) || *ps->p != '=') {
    set_err(ps, "expected '=' after key '%s'", key);
    return -1;
  }
  ps->p++;
  skip_ws(ps);
  if (at_end(ps) || *ps->p == '\n' || *ps->p == '\r') {
    set_err(ps, "missing value for key '%s'", key);
    return -1;
  }
  if (*ps->p == '"' || *ps->p == '\'') {
    if (parse_string(ps, &b)) goto done;
    v.type = VT_TOML_STRING;
    v.str = b.data ? b.data : "";
    v.str_len = b.len;
  } else if (*ps->p == '[') {
    if (parse_array(ps, &items, &n_items)) goto done;
    v.type = VT_TOML_STRING_ARRAY;
    v.items = (const char *const *)items;
    v.n_items = n_items;
  } else if (*ps->p == '{') {
    set_err(ps, "inline tables are not supported");
    goto done;
  } else {
    if (parse_number_or_bool(ps, &v)) goto done;
  }
  if (expect_eol(ps)) goto done;
  if (h->on_value && h->on_value(ud, key, &v, line, ps->err, ps->errlen))
    goto done;
  rc = 0;
done:
  free(b.data);
  for (i = 0; i < n_items; i++) free(items[i]);
  free(items);
  return rc;
}

int vt_toml_parse(const char *src, size_t len, const vt_toml_handler *h,
                  void *ud, char *err, size_t errlen) {
  parser ps;
  ps.p = src;
  ps.end = src + len;
  ps.line = 1;
  ps.err = err;
  ps.errlen = errlen;
  if (err && errlen) err[0] = '\0';

  /* Skip a UTF-8 byte order mark. */
  if (len >= 3 && (unsigned char)src[0] == 0xEF &&
      (unsigned char)src[1] == 0xBB && (unsigned char)src[2] == 0xBF)
    ps.p += 3;

  while (!at_end(&ps)) {
    skip_ws(&ps);
    if (at_end(&ps)) break;
    if (*ps.p == '#' || *ps.p == '\n' || *ps.p == '\r') {
      if (expect_eol(&ps)) return -1;
      continue;
    }
    if (*ps.p == '[') {
      if (parse_table_header(&ps, h, ud)) return -1;
    } else {
      if (parse_keyval(&ps, h, ud)) return -1;
    }
  }
  return 0;
}
