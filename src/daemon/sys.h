/* Small portability layer for the daemon and CLI. Paths are UTF-8. */
#ifndef VT_SYS_H
#define VT_SYS_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

typedef struct vt_mutex vt_mutex;
vt_mutex *vt_mutex_new(void);
void vt_mutex_free(vt_mutex *m);
void vt_mutex_lock(vt_mutex *m);
void vt_mutex_unlock(vt_mutex *m);

typedef struct vt_thread vt_thread;
typedef void (*vt_thread_fn)(void *arg);
vt_thread *vt_thread_start(vt_thread_fn fn, void *arg);
void vt_thread_join(vt_thread *t);
/* Fire-and-forget. Returns 0 if the thread started. */
int vt_thread_detached(vt_thread_fn fn, void *arg);

void vt_sleep_ms(unsigned ms);
uint64_t vt_mono_ms(void);

FILE *vt_fopen(const char *path, const char *mode);
/* Modification time (any monotonic-enough integer), or -1 if missing. */
int64_t vt_file_mtime(const char *path);
int vt_file_exists(const char *path);
int vt_mkdirs(const char *dir);
/* Whole file, NUL-terminated, malloc'd; NULL on error. */
char *vt_read_file(const char *path, size_t *len);
/* A regular file of at most `max` bytes, NUL-terminated, malloc'd into
 * *out. Returns 0, or VT_READ_MISSING (cannot open), VT_READ_NOT_FILE (a
 * folder, device or pipe) or VT_READ_TOO_BIG. */
enum { VT_READ_MISSING = -1, VT_READ_NOT_FILE = -2, VT_READ_TOO_BIG = -3 };
int vt_read_regular_file(const char *path, size_t max, char **out, size_t *len);
/* Atomically replace (write temp + rename). A link keeps pointing at the
 * file, which is replaced with the permissions it had. */
int vt_write_file(const char *path, const char *data, size_t len);
int vt_append_file(const char *path, const char *data, size_t len);

/* Per-user configuration directory: ~/.config/vibetype on every system
 * ($XDG_CONFIG_HOME/vibetype if set; VIBETYPE_CONFIG_DIR overrides). */
int vt_config_dir(char *buf, size_t cap);
/* The folder older versions used on this system (macOS, Windows), or -1. */
int vt_legacy_config_dir(char *buf, size_t cap);
/* Default control socket / pipe path for this user. */
int vt_default_socket_path(char *buf, size_t cap);
/* Directory part of a path (in place). */
void vt_path_dirname(char *path);

/* Send stderr to a log file (created with its directory). Keeps the log
 * from growing without bound by starting over past 4 MiB. */
int vt_redirect_stderr(const char *path);
/* Absolute path of the running executable. */
int vt_self_exe(char *buf, size_t cap);

#endif
