#include "vibetype/num.h"

#include <errno.h>
#include <limits.h>
#include <math.h>
#include <stdlib.h>

/* The number must be followed by a tab (skipped) or the end. */
static int field_end(const char *start, char **end) {
  if (*end == start) return 0;
  if (**end == '\t') (*end)++;
  else if (**end != '\0') return 0;
  return 1;
}

int vt_read_i64(const char **s, long long *out) {
  char *end;
  long long v;
  errno = 0;
  v = strtoll(*s, &end, 10);
  if (errno == ERANGE || !field_end(*s, &end)) return 0;
  *out = v;
  *s = end;
  return 1;
}

int vt_read_int(const char **s, int *out) {
  const char *p = *s;
  long long v;
  if (!vt_read_i64(&p, &v) || v < INT_MIN || v > INT_MAX) return 0;
  *out = (int)v;
  *s = p;
  return 1;
}

int vt_read_double(const char **s, double *out) {
  char *end;
  double v;
  errno = 0;
  v = strtod(*s, &end);
  if (errno == ERANGE || !isfinite(v) || !field_end(*s, &end)) return 0;
  *out = v;
  *s = end;
  return 1;
}
