#include "vibetype/macro.h"

#include <stdlib.h>
#include <string.h>

#include "vibetype/keys.h"

static int is_sep(char c) { return c == ' ' || c == '\t' || c == ',' || c == '\n'; }

int vt_parse_macro(const char *spec, vt_macro_step *steps, size_t cap) {
  const char *p = spec;
  size_t n = 0;
  for (;;) {
    const char *tok, *end;
    vt_macro_step st;
    while (*p && is_sep(*p)) p++;
    if (!*p) break;
    tok = p;
    while (*p && !is_sep(*p)) p++;
    end = p;
    if (n >= cap) return -1;
    memset(&st, 0, sizeof(st));
    if ((size_t)(end - tok) > 5 && memcmp(tok, "wait:", 5) == 0) {
      long ms = 0;
      const char *q;
      for (q = tok + 5; q < end; q++) {
        if (*q < '0' || *q > '9') return -1;
        ms = ms * 10 + (*q - '0');
        if (ms > 10000) return -1;
      }
      st.wait_ms = (uint16_t)ms;
    } else {
      const char *k = tok;
      while (k < end) {
        const char *plus = k;
        uint8_t key;
        size_t i;
        while (plus < end && *plus != '+') plus++;
        key = vt_key_from_name(k, (size_t)(plus - k));
        if (key == VT_KEY_NONE || st.n_keys >= VT_MACRO_MAX_KEYS) return -1;
        for (i = 0; i < st.n_keys; i++)
          if (st.keys[i] == key) return -1;
        st.keys[st.n_keys++] = key;
        if (plus == end) break;
        k = plus + 1;
        if (k == end) return -1; /* trailing '+' */
      }
    }
    steps[n++] = st;
  }
  return n == 0 ? -1 : (int)n;
}
