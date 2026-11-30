#ifndef VT_POSIX_SPAWN_H
#define VT_POSIX_SPAWN_H

/* Start argv[0] (searched in PATH) fully detached from this process: own
 * session, stdio on /dev/null, no zombie left behind. Returns 0 once exec
 * succeeded, -1 if it could not be started. */
int vt_spawn_detached(const char *const argv[]);

/* Run a shell pipeline and capture its stdout (malloc'd, NUL-terminated),
 * or NULL. Output is capped at 1 MiB. */
char *vt_capture_output(const char *command);

#endif
