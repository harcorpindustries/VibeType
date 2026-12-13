/* Fuzz target: a chord file (TOML), as `vibetype` and the window read it.
 * The text is passed with its length and no terminating NUL, so reading
 * past the end is caught. */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "vibetype/dict.h"

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  char err[256];
  char *copy = (char *)malloc(size ? size : 1);
  vt_dict d;
  if (!copy) return 0;
  if (size) memcpy(copy, data, size);
  vt_dict_init(&d);
  (void)vt_dict_load_string(&d, copy, size, err, sizeof(err));
  vt_dict_free(&d);
  free(copy);
  return 0;
}
