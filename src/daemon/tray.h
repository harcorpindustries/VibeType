/* Notification-area / menu-bar icon for the service (Windows, macOS).
 * Must be created and used on the input thread. */
#ifndef VT_TRAY_H
#define VT_TRAY_H

typedef struct vt_tray_callbacks {
  void (*open_ui)(void *ud);
  void (*toggle_pause)(void *ud);
  void (*quit)(void *ud);
  void *ud;
} vt_tray_callbacks;

/* Returns 0 if a tray icon is shown (or -1 where unsupported). */
int vt_tray_create(const vt_tray_callbacks *cb);
/* state: 0 running, 1 paused, 2 waiting for input access. */
void vt_tray_update(int state);
void vt_tray_destroy(void);
/* Waits up to ms while keeping the tray responsive (used when no input
 * loop is running). */
void vt_tray_pump(unsigned ms);

#endif
