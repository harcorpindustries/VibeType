/* Screen readers: the window's controls, told to the operating system
 * through AccessKit (UI Automation on Windows, NSAccessibility on macOS,
 * AT-SPI on Linux). Without AccessKit (VT_HAVE_ACCESSKIT unset) every call
 * does nothing. */
#ifndef VT_UI_A11Y_H
#define VT_UI_A11Y_H

#include "ui.h"

typedef struct vt_a11y vt_a11y;

/* window: the NSWindow (macOS) or HWND (Windows); unused on Linux. wake:
 * called (from any thread) when a screen reader asks for something, to
 * end the event wait; may be NULL. Returns NULL when screen readers
 * cannot be served. */
vt_a11y *vt_a11y_new(void *window, void (*wake)(void));
void vt_a11y_free(vt_a11y *a);

/* Hands over this frame's nodes (copied) and tells a listening screen
 * reader what changed. scale: physical pixels per logical pixel; w, h: the
 * window's size in logical pixels. */
void vt_a11y_update(vt_a11y *a, const ui_node *nodes, int n, uint32_t focus, const char *title,
                    float scale, float w, float h);
/* The window gained or lost focus. */
void vt_a11y_window_focus(vt_a11y *a, int focused);
/* Linux: where the window is on screen (physical pixels), outer frame and
 * content. */
void vt_a11y_window_bounds(vt_a11y *a, double ox, double oy, double ow, double oh, double ix,
                           double iy, double iw, double ih);
/* The next thing a screen reader asked for; 0 when none is waiting. */
int vt_a11y_poll(vt_a11y *a, ui_at_request *out);

/* For tests: the tree a screen reader would get for these nodes, as
 * AccessKit's own description; NULL without AccessKit. Free it with
 * vt_a11y_string_free. */
char *vt_a11y_describe(const ui_node *nodes, int n, uint32_t focus, const char *title);
void vt_a11y_string_free(char *s);
/* For tests: turns a request a screen reader sends (an AccessKit action
 * on a node) into the window's own request. Returns 0 for one it ignores. */
int vt_a11y_translate(int accesskit_action, uint64_t target, double value, ui_at_request *out);
/* AccessKit's node id for a control's ui id. */
uint64_t vt_a11y_node_id(uint32_t ui_id);

#endif
