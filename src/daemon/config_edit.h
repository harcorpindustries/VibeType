/* In-place edits of the chord file that keep the user's comments and
 * formatting. Every edit is validated by parsing the result first. */
#ifndef VT_CONFIG_EDIT_H
#define VT_CONFIG_EDIT_H

#include <stddef.h>

/* Text-level helpers (return a malloc'd new text, or NULL). */
char *vt_cfg_set_setting_text(const char *text, const char *key, const char *value);
/* Removes the [[chord]]/[[sequence]] block that starts on `line` (1-based). */
char *vt_cfg_remove_block_text(const char *text, int line);

/* File versions: validate, then atomically replace. Return 0 or -1. */
int vt_cfg_set_setting(const char *path, const char *key, const char *value, char *err,
                       size_t errlen);
int vt_cfg_remove_entry(const char *path, int line, char *err, size_t errlen);

#endif
