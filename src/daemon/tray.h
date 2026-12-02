/* Notification-area / menu-bar / system-tray icon for the service. Must be
 * created on the input thread. On Windows and macOS the callbacks run on
 * the input thread; on Linux they run on the tray's own thread. */
#ifndef VT_TRAY_H
#define VT_TRAY_H

typedef struct vt_tray_callbacks {
  void (*open_ui)(void *ud);
  void (*quit)(void *ud);
  void (*toggle_sound)(void *ud); /* the "Key sounds" item */
  void *ud;
} vt_tray_callbacks;

/* Returns 0 if a tray icon is shown (or -1 where unsupported). */
int vt_tray_create(const vt_tray_callbacks *cb);
/* state: 0 running, 1 chords off for now (practising, or an app from
 * disabled_apps is in front), 2 waiting for input access. */
void vt_tray_update(int state);
/* Shows whether key sounds are on (a tick by "Key sounds"). */
void vt_tray_set_sound(int on);
void vt_tray_destroy(void);
/* Waits up to ms while keeping the tray responsive (used when no input
 * loop is running). */
void vt_tray_pump(unsigned ms);

#endif
