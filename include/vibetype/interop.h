/* Chords in and out: reads chord lists from other files (a VibeType chord
 * file, a CSV spreadsheet, a Plover JSON dictionary) and writes yours as a
 * chord file or CSV. */
#ifndef VIBETYPE_INTEROP_H
#define VIBETYPE_INTEROP_H

#include <stddef.h>

#include "vibetype/dict.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum vt_format {
  VT_FORMAT_AUTO = 0, /* from the file name, else from the text */
  VT_FORMAT_TOML,     /* a VibeType chord file */
  VT_FORMAT_CSV,      /* keys,output[,action,app] with an optional header */
  VT_FORMAT_PLOVER    /* a Plover JSON dictionary (steno strokes) */
} vt_format;

/* "toml", "csv", "plover" (or "json"). Returns 0, or -1 for an unknown name. */
int vt_format_parse(const char *name, vt_format *out);
const char *vt_format_name(vt_format f);
/* The format of a file from its name (.toml .csv .json), else its text. */
vt_format vt_format_guess(const char *path, const char *text, size_t len);

/* Reads the chords in `text` into `out` (initialised by the caller). What
 * cannot be a VibeType chord (one key, an unknown key or action, a Plover
 * entry with formatting or several strokes, a repeat) is counted in *bad.
 * Settings in a chord file are ignored. Returns 0, or -1 with err set when
 * the text cannot be read at all. */
int vt_import_parse(vt_dict *out, const char *text, size_t len, vt_format f, size_t *bad,
                    char *err, size_t errlen);

/* Plover stroke ("TP", "KAT", "-T") to chord keys on a QWERTY keyboard, as
 * Plover's keyboard mode places them. Returns the number of keys, or -1. */
int vt_plover_stroke_keys(const char *stroke, vt_keyset *out);

/* One entry as a chord file block ("[[chord]]\nkeys = ...\n...output = ...\n").
 * Returns a malloc'd string. */
char *vt_entry_toml(const vt_entry *e);

/* Your own chords (not those from packs) as a chord file or CSV. Returns a
 * malloc'd string (its length in *len, the chord count in *count), or NULL
 * for a format that cannot be written. */
char *vt_export_text(const vt_dict *d, vt_format f, size_t *len, size_t *count);

#ifdef __cplusplus
}
#endif

#endif
