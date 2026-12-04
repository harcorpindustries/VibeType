/* In-place edits of the chord file that keep the user's comments and
 * formatting. Every edit is validated by parsing the result first. */
#ifndef VT_CONFIG_EDIT_H
#define VT_CONFIG_EDIT_H

#include <stddef.h>

#include "vibetype/interop.h"

/* Text-level helpers (return a malloc'd new text, or NULL). */
char *vt_cfg_set_setting_text(const char *text, const char *key, const char *value);
/* Removes the [[chord]]/[[sequence]] block that starts on `line` (1-based). */
char *vt_cfg_remove_block_text(const char *text, int line);

/* File versions: validate, then atomically replace. Return 0 or -1. */
int vt_cfg_set_setting(const char *path, const char *key, const char *value, char *err,
                       size_t errlen);
int vt_cfg_remove_entry(const char *path, int line, char *err, size_t errlen);

/* Import: adds the chords in `text` (read as `fmt`; `name` is the file it
 * came from, for the comment above them) to the chord file. Chords whose
 * keys you already use are kept as they are and skipped, and at most
 * `limit` are added (0: no limit). With dry_run nothing is written. */
/* How many chords one import adds at most, unless told otherwise. */
#define VT_IMPORT_LIMIT 2000

typedef struct vt_import_result {
  size_t added;    /* new chords */
  size_t existing; /* keys you already use */
  size_t bad;      /* could not be chords */
  size_t over;     /* left out by the limit */
  vt_format format;
} vt_import_result;

int vt_cfg_import_text(const char *path, const char *text, size_t len, vt_format fmt,
                       const char *name, size_t limit, int dry_run, vt_import_result *r,
                       char *err, size_t errlen);
/* The same for a file (fmt VT_FORMAT_AUTO: from its name and contents). */
int vt_cfg_import(const char *path, const char *file, vt_format fmt, size_t limit, int dry_run,
                  vt_import_result *r, char *err, size_t errlen);

/* Export: your chords (not those from packs) as a chord file or CSV, written
 * to `out` (fmt VT_FORMAT_AUTO: from its name). *count gets how many. */
int vt_cfg_export(const char *path, const char *out, vt_format fmt, size_t *count, char *err,
                  size_t errlen);

#endif
