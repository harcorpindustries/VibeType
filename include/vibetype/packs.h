/* Built-in chord packs (the TOML files in dicts/, compiled into the binary). Enable them
 * with `packs = ["english-core", "python"]` in [settings]. */
#ifndef VIBETYPE_PACKS_H
#define VIBETYPE_PACKS_H

#include <stddef.h>

#include "vibetype/dict.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct vt_pack {
  const char *name;
  const char *text; /* TOML, NUL-terminated */
  size_t len;
} vt_pack;

extern const vt_pack vt_builtin_packs[]; /* ends with a zeroed entry */

const vt_pack *vt_pack_find(const char *name);
/* First comment line of the pack, without "# " (static buffer). */
const char *vt_pack_description(const vt_pack *p, char *buf, size_t cap);

/* Adds the entries of every pack listed in d->settings.packs. Keys the
 * dictionary already has (the user's own chords, or an earlier pack) are
 * kept and the pack's version is skipped. Returns 0, or -1 with err set
 * (unknown pack name). */
int vt_dict_apply_packs(vt_dict *d, char *err, size_t errlen);

#ifdef __cplusplus
}
#endif

#endif
