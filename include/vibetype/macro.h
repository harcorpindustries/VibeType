/* Key macros for the "keys" action.
 *
 *   "ctrl+shift+t"          one combo: press in order, release in reverse
 *   "ctrl+c ctrl+v"         several combos, one after another
 *   "ctrl+a wait:50 delete" "wait:N" pauses N milliseconds */
#ifndef VIBETYPE_MACRO_H
#define VIBETYPE_MACRO_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define VT_MACRO_MAX_KEYS 8

typedef struct vt_macro_step {
  uint8_t keys[VT_MACRO_MAX_KEYS]; /* pressed in this order */
  uint8_t n_keys;                  /* 0 for a pure wait */
  uint16_t wait_ms;
} vt_macro_step;

/* Returns the number of steps, or -1 on a syntax error / overflow. */
int vt_parse_macro(const char *spec, vt_macro_step *steps, size_t cap);

#ifdef __cplusplus
}
#endif

#endif /* VIBETYPE_MACRO_H */
