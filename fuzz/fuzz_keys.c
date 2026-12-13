/* Fuzz target: the small languages inside a chord file: chord keys
 * ("ctrl+shift+t"), sequences, key macros and Plover strokes. */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "vibetype/dict.h"
#include "vibetype/interop.h"
#include "vibetype/keyset.h"
#include "vibetype/macro.h"

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  char *s = (char *)malloc(size + 1);
  vt_keyset ks;
  uint8_t seq[64];
  vt_macro_step steps[64];
  if (!s) return 0;
  if (size) memcpy(s, data, size);
  s[size] = '\0';
  (void)vt_parse_chord_keys(s, &ks);
  (void)vt_parse_sequence_keys(s, seq, sizeof(seq));
  (void)vt_parse_macro(s, steps, sizeof(steps) / sizeof(steps[0]));
  (void)vt_plover_stroke_keys(s, &ks);
  free(s);
  return 0;
}
