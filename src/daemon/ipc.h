/* Local control channel: one request line in, a text response out.
 * Unix domain socket on Linux/macOS, named pipe on Windows. */
#ifndef VT_IPC_H
#define VT_IPC_H

#include <stddef.h>

#define VT_IPC_MAX_RESPONSE ((size_t)256 * 1024)

/* Fills resp (NUL-terminated, at most cap bytes) for one command line. */
typedef void (*vt_ipc_handler)(void *ud, const char *cmd, char *resp, size_t cap);

typedef struct vt_ipc_server vt_ipc_server;

/* Fails if another server already owns the path. */
int vt_ipc_server_start(vt_ipc_server **out, const char *path, vt_ipc_handler h,
                        void *ud, char *err, size_t errlen);
void vt_ipc_server_stop(vt_ipc_server *s);

/* Sends cmd, returns the malloc'd response, or NULL if nobody answers. */
char *vt_ipc_request(const char *path, const char *cmd, int timeout_ms);

#endif
