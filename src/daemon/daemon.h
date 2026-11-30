#ifndef VT_DAEMON_H
#define VT_DAEMON_H

#include <stddef.h>

typedef struct vt_daemon_opts {
  const char *config_path;   /* NULL: default per-user location */
  const char *socket_path;   /* NULL: default per-user location */
  const char *device_filter; /* Linux: only grab matching devices */
  int no_input;              /* do not capture input (tests, headless) */
  int no_tray;               /* no notification-area / menu-bar icon */
} vt_daemon_opts;

/* Runs until "quit" (or a fatal error). Returns a process exit code. */
int vt_daemon_run(const vt_daemon_opts *opts);

int vt_default_config_path(char *buf, size_t cap);
/* Creates the config file with the default content if it is missing. */
int vt_ensure_config(const char *path);
const char *vt_default_config_text(void);

#endif
