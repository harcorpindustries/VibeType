/* The system's own Open and Save dialogs, for importing and exporting
 * chords: NSOpenPanel and NSSavePanel on macOS, the common file dialog on
 * Windows, and the desktop portal's FileChooser on Linux (GNOME, KDE and
 * others draw it in their own style). */
#ifndef VT_UI_DIALOG_H
#define VT_UI_DIALOG_H

#include <stddef.h>

/* save=0: pick a chord file to open (CSV, chord file or Plover
 * dictionary). save=1: choose where to save, as CSV (csv=1) or a chord
 * file. window: the NSWindow (macOS) or HWND (Windows) the dialog belongs
 * to; parent: on Linux the portal's name for it ("x11:1a2b3c", or "").
 * pump: called while a Linux dialog is up, so the window keeps answering
 * the desktop; may be NULL.
 * Returns 1 with the chosen path in out, 0 if cancelled, -1 if this
 * system has no such dialog (the window then uses its own panel). */
int vt_dialog_file(void *window, const char *parent, int save, int csv, char *out, size_t cap,
                   void (*pump)(void));

#endif
