/* The pop-up that shows which chord fired and what it did (setting
 * "popup"). Windows and macOS draw a small window in the corner of the
 * screen that never takes focus or clicks; Linux asks the desktop for a
 * short notification, which works the same on X11 and Wayland.
 * Call from the input thread. */
#ifndef VT_OSD_H
#define VT_OSD_H

/* keys: "t+h+e"; what: "the" or "launch firefox". Returns at once. */
void vt_osd_show(const char *keys, const char *what);
void vt_osd_shutdown(void);

#endif
