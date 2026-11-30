/* Text expansion: turns a dictionary payload into the exact text to type.
 *
 * Payload syntax:
 *   $0            final cursor position (the cursor is moved back here)
 *   $1 .. $9      tab stops; removed (only $0 positions the cursor)
 *   $$            a literal '$'
 *   ${date}       current date, YYYY-MM-DD
 *   ${time}       current time, HH:MM
 *   ${datetime}   YYYY-MM-DD HH:MM
 *   ${clipboard}  clipboard text (provided by the host)
 *   ${selection}  selected text (provided by the host)
 *   ${env:NAME}   environment variable
 *   ${counter}    number of times this entry has fired, starting at 1
 *
 * Options apply word-style niceties to single-line outputs. */
#ifndef VIBETYPE_EXPAND_H
#define VIBETYPE_EXPAND_H

#include <stddef.h>
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct vt_expand_ctx {
  const char *clipboard; /* may be NULL */
  const char *selection; /* may be NULL */
  time_t now;            /* 0 = current time */
  unsigned long counter;
  int capitalize;        /* upper-case the first letter (Shift held) */
  int auto_space;        /* append a space to single-line outputs */
} vt_expand_ctx;

typedef struct vt_expansion {
  char *text;           /* UTF-8, caller frees with vt_expansion_free */
  size_t len;
  size_t cursor_back;   /* characters to move left after typing ($0) */
  size_t typed_chars;   /* code points typed: Backspaces needed to undo */
} vt_expansion;

/* Returns 0 on success, -1 on error (allocation or malformed ${...}). */
int vt_expand(const char *payload, const vt_expand_ctx *ctx, vt_expansion *out);
void vt_expansion_free(vt_expansion *e);

/* Number of UTF-8 code points in s[0..len). */
size_t vt_utf8_count(const char *s, size_t len);

#ifdef __cplusplus
}
#endif

#endif /* VIBETYPE_EXPAND_H */
