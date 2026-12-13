#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif
#include "vibetype/expand.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
  char *d;
  size_t len, cap;
  int oom;
} buf;

static void put(buf *b, const char *s, size_t n) {
  if (b->oom || n == 0) return;
  if (b->len + n + 1 > b->cap) {
    size_t ncap = b->cap ? b->cap : 64;
    char *nd;
    while (ncap < b->len + n + 1) ncap *= 2;
    nd = (char *)realloc(b->d, ncap);
    if (!nd) {
      b->oom = 1;
      return;
    }
    b->d = nd;
    b->cap = ncap;
  }
  memcpy(b->d + b->len, s, n);
  b->len += n;
  b->d[b->len] = '\0';
}

static void puts_(buf *b, const char *s) {
  if (s) put(b, s, strlen(s));
}

size_t vt_utf8_count(const char *s, size_t len) {
  size_t i, n = 0;
  for (i = 0; i < len; i++)
    if (((unsigned char)s[i] & 0xC0) != 0x80) n++;
  return n;
}

static void put_time(buf *b, time_t now, const char *fmt) {
  char tmp[64];
  struct tm tmv;
#if defined(_WIN32)
  localtime_s(&tmv, &now);
#else
  localtime_r(&now, &tmv);
#endif
  if (strftime(tmp, sizeof(tmp), fmt, &tmv) > 0) puts_(b, tmp);
}

static int expand_var(buf *b, const char *name, size_t n,
                      const vt_expand_ctx *ctx, time_t now) {
#define IS(s) (n == sizeof(s) - 1 && memcmp(name, s, n) == 0)
  if (IS("date")) put_time(b, now, "%Y-%m-%d");
  else if (IS("time")) put_time(b, now, "%H:%M");
  else if (IS("datetime")) put_time(b, now, "%Y-%m-%d %H:%M");
  else if (IS("clipboard")) puts_(b, ctx->clipboard);
  else if (IS("selection")) puts_(b, ctx->selection);
  else if (IS("counter")) {
    char tmp[32];
    (void)snprintf(tmp, sizeof(tmp), "%lu", ctx->counter);
    puts_(b, tmp);
  } else if (n > 4 && memcmp(name, "env:", 4) == 0) {
    char key[128];
    if (n - 4 >= sizeof(key)) return -1;
    memcpy(key, name + 4, n - 4);
    key[n - 4] = '\0';
    puts_(b, getenv(key));
  } else {
    return -1;
  }
  return 0;
#undef IS
}

int vt_expand(const char *payload, const vt_expand_ctx *ctx_in,
              vt_expansion *out) {
  vt_expand_ctx defaults;
  const vt_expand_ctx *ctx = ctx_in;
  buf b = {NULL, 0, 0, 0};
  const char *p = payload;
  size_t cursor_at = (size_t)-1;
  time_t now;

  memset(out, 0, sizeof(*out));
  if (!ctx) {
    memset(&defaults, 0, sizeof(defaults));
    ctx = &defaults;
  }
  now = ctx->now ? ctx->now : time(NULL);

  while (*p) {
    if (p[0] == '$' && p[1] == '$') {
      put(&b, "$", 1);
      p += 2;
    } else if (p[0] == '$' && p[1] >= '0' && p[1] <= '9') {
      if (p[1] == '0' && cursor_at == (size_t)-1) cursor_at = b.len;
      p += 2;
    } else if (p[0] == '$' && p[1] == '{') {
      const char *end = strchr(p + 2, '}');
      if (!end || expand_var(&b, p + 2, (size_t)(end - (p + 2)), ctx, now)) {
        free(b.d);
        return -1;
      }
      p = end + 1;
    } else {
      put(&b, p, 1);
      p++;
    }
  }
  if (b.oom) {
    free(b.d);
    return -1;
  }
  if (!b.d) {
    b.d = (char *)calloc(1, 1);
    if (!b.d) return -1;
  }

  if (ctx->capitalize && b.len > 0 && b.d[0] >= 'a' && b.d[0] <= 'z')
    b.d[0] = (char)(b.d[0] - 'a' + 'A');
  if (ctx->auto_space && b.len > 0 && !memchr(b.d, '\n', b.len) &&
      cursor_at == (size_t)-1 && b.d[b.len - 1] != ' ') {
    put(&b, " ", 1);
    if (b.oom) {
      free(b.d);
      return -1;
    }
  }
  out->text = b.d;
  out->len = b.len;
  out->typed_chars = vt_utf8_count(b.d, b.len);
  if (cursor_at != (size_t)-1)
    out->cursor_back = vt_utf8_count(b.d + cursor_at, b.len - cursor_at);
  return 0;
}

void vt_expansion_free(vt_expansion *e) {
  free(e->text);
  e->text = NULL;
  e->len = 0;
}
