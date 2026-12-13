/* Fuzz target: importing chords from someone else's file (a chord file,
 * CSV or a Plover dictionary). The first byte picks the format; the rest
 * is the file, passed with its length and no terminating NUL. */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "vibetype/dict.h"
#include "vibetype/interop.h"

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  static const vt_format k_formats[3] = {VT_FORMAT_TOML, VT_FORMAT_CSV, VT_FORMAT_PLOVER};
  char err[256];
  char *copy;
  size_t bad = 0, n;
  vt_dict d;
  if (size < 1) return 0;
  n = size - 1;
  copy = (char *)malloc(n ? n : 1);
  if (!copy) return 0;
  if (n) memcpy(copy, data + 1, n);
  vt_dict_init(&d);
  (void)vt_import_parse(&d, copy, n, k_formats[data[0] % 3], &bad, err, sizeof(err));
  vt_dict_free(&d);
  (void)vt_format_guess("chords.txt", copy, n);
  free(copy);
  return 0;
}
