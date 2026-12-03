/* OS input layer: captures physical key events system-wide, lets the caller
 * decide per event whether to pass or swallow it, and injects keys/text.
 *
 *   Linux:   evdev (exclusive grab) + uinput virtual keyboard
 *   Windows: low-level keyboard hook + SendInput
 *   macOS:   CGEventTap + CGEventPost
 *
 * All callbacks run on the thread that called vt_platform_run(). The
 * injection functions must be called from that thread too (typically from
 * inside the callbacks). */
#ifndef VIBETYPE_PLATFORM_H
#define VIBETYPE_PLATFORM_H

#include <stddef.h>
#include <stdint.h>

#include "vibetype/engine.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct vt_platform vt_platform;

typedef struct vt_platform_callbacks {
  /* Every physical key event. Return VT_PASS to deliver it unchanged. */
  vt_verdict (*on_key)(void *ud, const vt_key_event *ev);
  /* Timer: called once now_us >= next_deadline(). */
  void (*on_timer)(void *ud, uint64_t now_us);
  /* Next timer deadline in vt_platform_now_us() time, or 0 for none. */
  uint64_t (*next_deadline)(void *ud);
  /* Called on the input thread after vt_platform_wake() (may be NULL). */
  void (*on_wake)(void *ud);
  void *ud;
} vt_platform_callbacks;

typedef struct vt_platform_options {
  /* Linux: only grab input devices whose name contains this (NULL = all
   * keyboards). Ignored elsewhere. */
  const char *device_filter;
} vt_platform_options;

/* Returns 0 on success; on failure err explains what is missing (for
 * example a permission) and *out is NULL. */
int vt_platform_create(vt_platform **out, const vt_platform_callbacks *cb,
                       const vt_platform_options *opt, char *err,
                       size_t errlen);
void vt_platform_destroy(vt_platform *p);

/* Blocks, dispatching input and timers, until vt_platform_stop(). */
int vt_platform_run(vt_platform *p);
/* Thread-safe: makes vt_platform_run() return soon. */
void vt_platform_stop(vt_platform *p);
/* Thread-safe: makes the input thread call on_wake() soon. */
void vt_platform_wake(vt_platform *p);

int vt_platform_send_key(vt_platform *p, uint8_t key, int down);
/* Types UTF-8 text. Returns 0, or -1 if some characters could not be typed. */
int vt_platform_type_text(vt_platform *p, const char *utf8, size_t len);

/* Keyboard layout used to type text. Only Linux needs one: there the
 * virtual keyboard sends key codes that the desktop turns into characters
 * with its own layout (Windows and macOS type Unicode directly). setting is
 * "" or "auto" to follow the desktop, or an XKB name such as "de",
 * "fr(bepo)" or "us(intl)". */
void vt_platform_set_layout(vt_platform *p, const char *setting);
/* Follows a layout change on the desktop (cheap; call every second or so). */
void vt_platform_check_layout(vt_platform *p);
/* The layout in use, e.g. "de (from GNOME)"; "system" where not needed. */
void vt_platform_layout_desc(vt_platform *p, char *buf, size_t cap);

/* Monotonic clock in microseconds (same base as key event timestamps). */
uint64_t vt_platform_now_us(void);

/* Short backend name: "linux-evdev", "win32-hook", "macos-eventtap". */
const char *vt_platform_name(void);

/* ---- Actions (any thread) --------------------------------------------
 * All return 0 on success, -1 on failure. Processes are fully detached. */

/* Launch an application: a command (Linux), an app name such as "Safari"
 * (macOS), or a program / registered app name such as "notepad" (Windows). */
int vt_platform_launch(const char *app);
/* Open a URL, file or folder with its default handler. */
int vt_platform_open(const char *target);
/* Run a command with the system shell (sh -c / cmd /c). */
int vt_platform_shell(const char *command);
/* Lower-case name of the focused application (process name), if known. */
int vt_platform_focused_app(char *buf, size_t cap);
/* Clipboard text (UTF-8, free() it), or NULL. */
char *vt_platform_clipboard_get(void);

/* ---- Diagnostics ------------------------------------------------------ */
enum { VT_DOCTOR_OK = 0, VT_DOCTOR_WARN = 1, VT_DOCTOR_FAIL = 2 };
typedef void (*vt_doctor_report)(void *ud, int level, const char *msg);
/* Checks permissions and known conflicts for this OS. */
void vt_platform_doctor(vt_doctor_report report, void *ud);
/* Whether this process can see what is typed right now. 0 = yes; otherwise
 * msg says why not: VT_INPUT_NO_ACCESS (a permission this process lacks, so
 * only some keys arrive) or VT_INPUT_SECURE (another app hides typing for
 * now, e.g. Secure Keyboard Entry on macOS). */
enum { VT_INPUT_OK = 0, VT_INPUT_NO_ACCESS = 1, VT_INPUT_SECURE = 2 };
int vt_platform_input_health(char *msg, size_t cap);

/* US-QWERTY: key and shift state that produce an ASCII character.
 * Returns 0, or -1 if the character is not typeable. */
int vt_ascii_to_key(char c, uint8_t *key, int *shift);

#ifdef __cplusplus
}
#endif

#endif /* VIBETYPE_PLATFORM_H */
