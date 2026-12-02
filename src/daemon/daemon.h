#ifndef VT_DAEMON_H
#define VT_DAEMON_H

#include <stddef.h>

typedef struct vt_daemon_opts {
  const char *config_path;   /* NULL: default per-user location */
  const char *socket_path;   /* NULL: default per-user location */
  const char *device_filter; /* Linux: only grab matching devices */
  int no_input;              /* do not capture input (tests, headless) */
  int no_tray;               /* no notification-area / menu-bar icon */
  int no_restart;            /* never return VT_DAEMON_RESTART */
} vt_daemon_opts;

/* vt_daemon_run's answer when the service must start over in a fresh
 * process: on macOS, once input access is granted to a service that was
 * waiting for it (that process never fully gets the new access). The caller
 * starts a new process (a new process id: replacing itself with exec is not
 * enough) or, as a launchd service, exits so launchd starts one. */
#define VT_DAEMON_RESTART 75

/* Runs until "quit" (or a fatal error). Returns a process exit code, or
 * VT_DAEMON_RESTART. */
int vt_daemon_run(const vt_daemon_opts *opts);

int vt_default_config_path(char *buf, size_t cap);
/* Creates the config file with the default content if it is missing. */
int vt_ensure_config(const char *path);
const char *vt_default_config_text(void);

#endif
