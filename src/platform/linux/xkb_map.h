/* Keyboard layouts on Linux. The virtual keyboard sends key codes, and the
 * desktop turns them into characters with the user's layout, so to type a
 * character we must know which key (and Shift / AltGr) gives it on that
 * layout. libxkbcommon is loaded at run time; without it, or without a
 * known layout, typing falls back to US key positions. */
#ifndef VT_LINUX_XKB_MAP_H
#define VT_LINUX_XKB_MAP_H

#include <stddef.h>
#include <stdint.h>

enum { VT_STROKE_SHIFT = 1, VT_STROKE_ALTGR = 2 };

typedef struct vt_stroke {
  uint8_t key;  /* VibeType (HID) key */
  uint8_t mods; /* VT_STROKE_* */
} vt_stroke;

typedef struct vt_xkb_map vt_xkb_map;

/* Builds the character table for an XKB layout ("de") and optional variant
 * ("nodeadkeys"). Returns 0, or -1 with a reason in err. */
int vt_xkb_map_load(vt_xkb_map **out, const char *layout, const char *variant, char *err,
                    size_t errlen);
void vt_xkb_map_free(vt_xkb_map *m);

/* Strokes that type the Unicode code point cp: one normally, two when a
 * dead key is needed (dead key, then the letter). Returns the number of
 * strokes written to out (at most 2), or 0 if the layout cannot type it. */
int vt_xkb_map_lookup(const vt_xkb_map *m, uint32_t cp, vt_stroke out[2]);
/* The key that acts as AltGr on this layout (usually right Alt), or 0. */
uint8_t vt_xkb_map_altgr(const vt_xkb_map *m);

/* Splits "fr(bepo)", "de+nodeadkeys" or "de:nodeadkeys" into layout and
 * variant; only the first of a comma-separated list is used. */
void vt_xkb_split(const char *spec, char *layout, size_t lcap, char *variant, size_t vcap);

/* Finds the desktop's keyboard layout. setting is the keyboard_layout
 * setting ("" or "auto" to detect). source names where it came from
 * ("setting", "KDE", "GNOME", "/etc/default/keyboard", ...). Returns 0 when
 * found, -1 when nothing says (layout is then "us"). */
int vt_linux_detect_layout(const char *setting, char *layout, size_t lcap, char *variant,
                           size_t vcap, char *source, size_t scap);

/* Changes whenever a file that holds the layout changes (cheap: stats a
 * few files), so callers can re-detect only when needed. */
uint64_t vt_linux_layout_stamp(void);

#endif
