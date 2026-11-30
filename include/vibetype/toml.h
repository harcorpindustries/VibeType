/* Small streaming parser for the subset of TOML used by VibeType configs.
 *
 * Supported: comments, [table], [[array-of-tables]], bare and quoted keys,
 * basic/literal strings (single and multi-line), integers, floats, booleans
 * and single-line or multi-line arrays of strings. Dotted keys, inline tables
 * and dates are rejected with an error. */
#ifndef VIBETYPE_TOML_H
#define VIBETYPE_TOML_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum vt_toml_type {
  VT_TOML_STRING,
  VT_TOML_INT,
  VT_TOML_FLOAT,
  VT_TOML_BOOL,
  VT_TOML_STRING_ARRAY
} vt_toml_type;

typedef struct vt_toml_value {
  vt_toml_type type;
  const char *str;   /* VT_TOML_STRING: NUL-terminated, decoded */
  size_t str_len;
  long long i;       /* VT_TOML_INT */
  double f;          /* VT_TOML_FLOAT */
  int b;             /* VT_TOML_BOOL */
  const char *const *items; /* VT_TOML_STRING_ARRAY */
  size_t n_items;
} vt_toml_value;

/* Callbacks return 0 to continue or nonzero to abort; on abort they may
 * write a message into err (errlen bytes). Pointers are only valid during
 * the call. */
typedef struct vt_toml_handler {
  int (*on_table)(void *ud, const char *name, int is_array, int line,
                  char *err, size_t errlen);
  int (*on_value)(void *ud, const char *key, const vt_toml_value *v, int line,
                  char *err, size_t errlen);
} vt_toml_handler;

/* Returns 0 on success. On failure writes "line N: message" into err. */
int vt_toml_parse(const char *src, size_t len, const vt_toml_handler *h,
                  void *ud, char *err, size_t errlen);

#ifdef __cplusplus
}
#endif

#endif /* VIBETYPE_TOML_H */
