#if !defined(_WIN32)
#if defined(__linux__)
#define _GNU_SOURCE /* struct ucred */
#endif
#define _POSIX_C_SOURCE 200809L
#if defined(__APPLE__)
#define _DARWIN_C_SOURCE
#endif
#endif

#include "ipc.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sys.h"

#define VT_IPC_MAX_REQUEST 8192

struct vt_ipc_server {
  vt_ipc_handler handler;
  void *ud;
  char path[512];
  vt_thread *thread;
  volatile int stop;
  char *resp;
#if defined(_WIN32)
  void *first_pipe;
  void *sd; /* only this user may open the pipe */
#else
  int listen_fd;
  int stop_pipe[2];
#endif
};

#if defined(_WIN32)
/* ===================================================================== */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <sddl.h>
#include <wchar.h>

static WCHAR *wide(const char *s) {
  int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
  WCHAR *w;
  if (n <= 0) return NULL;
  w = (WCHAR *)malloc((size_t)n * sizeof(WCHAR));
  if (w) MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n);
  return w;
}

/* The user a process runs as (malloc'd), or NULL. */
static TOKEN_USER *token_user(HANDLE process) {
  HANDLE tok;
  DWORD n = 0;
  TOKEN_USER *u = NULL;
  if (!OpenProcessToken(process, TOKEN_QUERY, &tok)) return NULL;
  GetTokenInformation(tok, TokenUser, NULL, 0, &n);
  if (n) u = (TOKEN_USER *)malloc(n);
  if (u && !GetTokenInformation(tok, TokenUser, u, n, &n)) {
    free(u);
    u = NULL;
  }
  CloseHandle(tok);
  return u;
}

/* The process on the other end runs as you: another account on this PC
 * that took the pipe name first is never talked to. */
static int process_is_me(ULONG pid) {
  HANDLE p;
  TOKEN_USER *me, *them;
  int ok;
  if (pid == GetCurrentProcessId()) return 1;
  p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
  if (!p) return 0;
  them = token_user(p);
  CloseHandle(p);
  me = token_user(GetCurrentProcess());
  ok = me && them && EqualSid(me->User.Sid, them->User.Sid);
  free(me);
  free(them);
  return ok;
}

/* A security descriptor that lets only this user open the pipe. */
static PSECURITY_DESCRIPTOR owner_only_sd(void) {
  TOKEN_USER *me = token_user(GetCurrentProcess());
  LPWSTR sid = NULL;
  PSECURITY_DESCRIPTOR sd = NULL;
  WCHAR sddl[256];
  if (me && ConvertSidToStringSidW(me->User.Sid, &sid)) {
    if (swprintf(sddl, sizeof(sddl) / sizeof(sddl[0]), L"D:P(A;;GA;;;%ls)", sid) > 0 &&
        !ConvertStringSecurityDescriptorToSecurityDescriptorW(sddl, SDDL_REVISION_1, &sd, NULL))
      sd = NULL;
    LocalFree(sid);
  }
  free(me);
  return sd;
}

static HANDLE make_pipe(const WCHAR *name, int first, void *sd) {
  SECURITY_ATTRIBUTES sa;
  sa.nLength = sizeof(sa);
  sa.lpSecurityDescriptor = sd;
  sa.bInheritHandle = FALSE;
  return CreateNamedPipeW(
      name,
      PIPE_ACCESS_DUPLEX | (first ? FILE_FLAG_FIRST_PIPE_INSTANCE : 0u),
      PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS,
      PIPE_UNLIMITED_INSTANCES, 65536, 65536, 0, &sa);
}

/* Opens the pipe without lending the server your identity. */
static HANDLE open_pipe(const WCHAR *name) {
  return CreateFileW(name, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING,
                     SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION, NULL);
}

static void serve(void *arg) {
  vt_ipc_server *s = (vt_ipc_server *)arg;
  WCHAR *name = wide(s->path);
  HANDLE pipe = (HANDLE)s->first_pipe;
  while (!s->stop && name) {
    char req[VT_IPC_MAX_REQUEST];
    DWORD got = 0, n;
    BOOL connected;
    HANDLE next;
    if (pipe == INVALID_HANDLE_VALUE || !pipe) {
      pipe = make_pipe(name, 0, s->sd);
      if (pipe == INVALID_HANDLE_VALUE) {
        vt_sleep_ms(100);
        continue;
      }
    }
    connected = ConnectNamedPipe(pipe, NULL) ? TRUE : (GetLastError() == ERROR_PIPE_CONNECTED);
    /* Keep an instance listening at all times, so clients never find the
     * name missing and a second service cannot claim it. */
    next = make_pipe(name, 0, s->sd);
    if (connected && !s->stop) {
      ULONG pid = 0;
      if (!GetNamedPipeClientProcessId(pipe, &pid) || !process_is_me(pid)) connected = FALSE;
    }
    if (connected && !s->stop) {
      while (got + 1 < sizeof(req)) {
        if (!ReadFile(pipe, req + got, (DWORD)(sizeof(req) - 1 - got), &n, NULL) || n == 0)
          break;
        got += n;
        if (memchr(req, '\n', got)) break;
      }
      req[got] = '\0';
      {
        char *nl = strchr(req, '\n');
        if (nl) {
          *nl = '\0';
          if (nl > req && nl[-1] == '\r') nl[-1] = '\0';
          s->resp[0] = '\0';
          s->handler(s->ud, req, s->resp, VT_IPC_MAX_RESPONSE);
          WriteFile(pipe, s->resp, (DWORD)strlen(s->resp), &n, NULL);
          FlushFileBuffers(pipe);
        }
      }
    }
    DisconnectNamedPipe(pipe);
    CloseHandle(pipe);
    pipe = next;
  }
  if (pipe && pipe != INVALID_HANDLE_VALUE) CloseHandle(pipe);
  free(name);
}

int vt_ipc_server_start(vt_ipc_server **out, const char *path, vt_ipc_handler h,
                        void *ud, char *err, size_t errlen) {
  vt_ipc_server *s = (vt_ipc_server *)calloc(1, sizeof(*s));
  WCHAR *name;
  HANDLE first;
  *out = NULL;
  if (!s) return -1;
  s->handler = h;
  s->ud = ud;
  snprintf(s->path, sizeof(s->path), "%s", path);
  s->resp = (char *)malloc(VT_IPC_MAX_RESPONSE);
  s->sd = owner_only_sd();
  if (!s->sd) {
    snprintf(err, errlen, "cannot limit control pipe %s to this user", path);
    free(s->resp);
    free(s);
    return -1;
  }
  name = wide(path);
  first = name ? make_pipe(name, 1, s->sd) : INVALID_HANDLE_VALUE;
  free(name);
  if (!s->resp || first == INVALID_HANDLE_VALUE) {
    snprintf(err, errlen, "cannot create control pipe %s (already running, or another "
                          "account on this PC has taken the name)", path);
    LocalFree(s->sd);
    free(s->resp);
    free(s);
    return -1;
  }
  s->first_pipe = first;
  s->thread = vt_thread_start(serve, s);
  if (!s->thread) {
    CloseHandle(first);
    LocalFree(s->sd);
    free(s->resp);
    free(s);
    snprintf(err, errlen, "cannot start control thread");
    return -1;
  }
  *out = s;
  return 0;
}

void vt_ipc_server_stop(vt_ipc_server *s) {
  WCHAR *name;
  int i;
  if (!s) return;
  s->stop = 1;
  /* Unblock ConnectNamedPipe by connecting once. */
  name = wide(s->path);
  for (i = 0; name && i < 20; i++) {
    HANDLE c = open_pipe(name);
    if (c != INVALID_HANDLE_VALUE) {
      CloseHandle(c);
      break;
    }
    vt_sleep_ms(10);
  }
  free(name);
  vt_thread_join(s->thread);
  LocalFree(s->sd);
  free(s->resp);
  free(s);
}

char *vt_ipc_request(const char *path, const char *cmd, int timeout_ms) {
  WCHAR *name = wide(path);
  HANDLE h = INVALID_HANDLE_VALUE;
  char *resp = NULL;
  size_t len = 0, cap = 0;
  DWORD n;
  uint64_t start = vt_mono_ms();
  if (!name) return NULL;
  for (;;) {
    h = open_pipe(name);
    if (h != INVALID_HANDLE_VALUE) break;
    if (GetLastError() != ERROR_PIPE_BUSY ||
        vt_mono_ms() - start > (uint64_t)timeout_ms) {
      free(name);
      return NULL;
    }
    WaitNamedPipeW(name, 100);
  }
  free(name);
  {
    ULONG pid = 0;
    if (!GetNamedPipeServerProcessId(h, &pid) || !process_is_me(pid)) {
      CloseHandle(h);
      return NULL;
    }
  }
  {
    size_t cl = strlen(cmd);
    char *line = (char *)malloc(cl + 2);
    if (!line) {
      CloseHandle(h);
      return NULL;
    }
    memcpy(line, cmd, cl);
    line[cl] = '\n';
    WriteFile(h, line, (DWORD)(cl + 1), &n, NULL);
    free(line);
  }
  for (;;) {
    if (len + 4096 + 1 > cap) {
      char *nr;
      cap = cap ? cap * 2 : 8192;
      nr = (char *)realloc(resp, cap);
      if (!nr) break;
      resp = nr;
    }
    if (!ReadFile(h, resp + len, 4096, &n, NULL) || n == 0) break;
    len += n;
  }
  CloseHandle(h);
  if (resp) resp[len] = '\0';
  return resp;
}

#else
/* ===================================================================== */
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

/* A peer that hangs up must not kill us with SIGPIPE. */
static void no_sigpipe(int fd) {
#if defined(SO_NOSIGPIPE)
  int one = 1;
  setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof(one));
#else
  (void)fd;
#endif
}

#if defined(MSG_NOSIGNAL)
#define VT_SEND_FLAGS MSG_NOSIGNAL
#else
#define VT_SEND_FLAGS 0
#endif

/* The process on the other end runs as you (or is root): a socket someone
 * else put there is never talked to, and they cannot talk to yours. */
static int peer_is_me(int fd, int allow_root) {
  uid_t uid;
#if defined(__linux__)
  struct ucred cr;
  socklen_t n = sizeof(cr);
  if (getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &cr, &n) != 0) return 0;
  uid = cr.uid;
#elif defined(__APPLE__) || defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__NetBSD__)
  gid_t gid;
  if (getpeereid(fd, &uid, &gid) != 0) return 0;
#else
  (void)fd;
  uid = getuid();
#endif
  return uid == getuid() || (allow_root && uid == 0);
}

static int connect_unix(const char *path) {
  struct sockaddr_un a;
  int fd;
  if (strlen(path) >= sizeof(a.sun_path)) return -1;
  fd = socket(AF_UNIX, SOCK_STREAM, 0);
  if (fd < 0) return -1;
  no_sigpipe(fd);
  memset(&a, 0, sizeof(a));
  a.sun_family = AF_UNIX;
  memcpy(a.sun_path, path, strlen(path) + 1);
  if (connect(fd, (struct sockaddr *)&a, sizeof(a)) != 0 || !peer_is_me(fd, 0)) {
    close(fd);
    return -1;
  }
  return fd;
}

static int wait_fd(int fd, short events, int timeout_ms) {
  struct pollfd p;
  int r;
  p.fd = fd;
  p.events = events;
  p.revents = 0;
  do {
    r = poll(&p, 1, timeout_ms);
  } while (r < 0 && errno == EINTR);
  return r > 0;
}

static void handle_client(vt_ipc_server *s, int fd) {
  char req[VT_IPC_MAX_REQUEST];
  size_t got = 0, len, off = 0;
  while (got + 1 < sizeof(req)) {
    ssize_t n;
    if (!wait_fd(fd, POLLIN, 2000)) break;
    n = read(fd, req + got, sizeof(req) - 1 - got);
    if (n <= 0) break;
    got += (size_t)n;
    if (memchr(req, '\n', got)) break;
  }
  req[got] = '\0';
  {
    char *nl = strchr(req, '\n');
    if (!nl) return; /* hung up or incomplete: nothing to answer */
    *nl = '\0';
  }
  s->resp[0] = '\0';
  s->handler(s->ud, req, s->resp, VT_IPC_MAX_RESPONSE);
  len = strlen(s->resp);
  while (off < len) {
    ssize_t w;
    if (!wait_fd(fd, POLLOUT, 2000)) break;
    w = send(fd, s->resp + off, len - off, VT_SEND_FLAGS);
    if (w <= 0) break;
    off += (size_t)w;
  }
}

static void serve(void *arg) {
  vt_ipc_server *s = (vt_ipc_server *)arg;
  while (!s->stop) {
    struct pollfd p[2];
    p[0].fd = s->listen_fd;
    p[0].events = POLLIN;
    p[1].fd = s->stop_pipe[0];
    p[1].events = POLLIN;
    if (poll(p, 2, -1) < 0) {
      if (errno == EINTR) continue;
      break;
    }
    if (p[1].revents) break;
    if (p[0].revents & POLLIN) {
      int c = accept(s->listen_fd, NULL, NULL);
      if (c >= 0) {
        no_sigpipe(c);
        if (peer_is_me(c, 1)) handle_client(s, c);
        close(c);
      }
    }
  }
}

int vt_ipc_server_start(vt_ipc_server **out, const char *path, vt_ipc_handler h,
                        void *ud, char *err, size_t errlen) {
  struct sockaddr_un a;
  vt_ipc_server *s;
  int fd;
  *out = NULL;
  if (strlen(path) >= sizeof(a.sun_path)) {
    (void)snprintf(err, errlen, "socket path too long: %s", path);
    return -1;
  }
  fd = connect_unix(path);
  if (fd >= 0) {
    close(fd);
    (void)snprintf(err, errlen, "VibeType is already running (%s)", path);
    return -1;
  }
  unlink(path); /* stale socket from a crash */
  s = (vt_ipc_server *)calloc(1, sizeof(*s));
  if (!s) return -1;
  s->handler = h;
  s->ud = ud;
  (void)snprintf(s->path, sizeof(s->path), "%s", path);
  s->resp = (char *)malloc(VT_IPC_MAX_RESPONSE);
  s->listen_fd = socket(AF_UNIX, SOCK_STREAM, 0);
  if (!s->resp || s->listen_fd < 0 || pipe(s->stop_pipe) != 0) {
    (void)snprintf(err, errlen, "cannot create control socket: %s", strerror(errno));
    goto fail;
  }
  fcntl(s->listen_fd, F_SETFD, FD_CLOEXEC);
  fcntl(s->stop_pipe[0], F_SETFD, FD_CLOEXEC);
  fcntl(s->stop_pipe[1], F_SETFD, FD_CLOEXEC);
  memset(&a, 0, sizeof(a));
  a.sun_family = AF_UNIX;
  memcpy(a.sun_path, path, strlen(path) + 1);
  {
    mode_t old = umask(077); /* owner-only socket */
    int r = bind(s->listen_fd, (struct sockaddr *)&a, sizeof(a));
    umask(old);
    if (r != 0) {
      (void)snprintf(err, errlen, "cannot bind %s: %s%s", path, strerror(errno),
               errno == EADDRINUSE ? " (a file someone else owns is in the way)" : "");
      goto fail;
    }
  }
  if (listen(s->listen_fd, 8) != 0) {
    (void)snprintf(err, errlen, "listen: %s", strerror(errno));
    goto fail;
  }
  s->thread = vt_thread_start(serve, s);
  if (!s->thread) {
    (void)snprintf(err, errlen, "cannot start control thread");
    goto fail;
  }
  *out = s;
  return 0;
fail:
  if (s->listen_fd >= 0) close(s->listen_fd);
  free(s->resp);
  free(s);
  return -1;
}

void vt_ipc_server_stop(vt_ipc_server *s) {
  ssize_t w;
  if (!s) return;
  s->stop = 1;
  w = write(s->stop_pipe[1], "x", 1);
  (void)w;
  vt_thread_join(s->thread);
  close(s->listen_fd);
  close(s->stop_pipe[0]);
  close(s->stop_pipe[1]);
  unlink(s->path);
  free(s->resp);
  free(s);
}

char *vt_ipc_request(const char *path, const char *cmd, int timeout_ms) {
  int fd = connect_unix(path);
  char *resp = NULL;
  size_t len = 0, cap = 0, cl = strlen(cmd), off = 0;
  if (fd < 0) return NULL;
  while (off < cl + 1) {
    const char *src = off < cl ? cmd + off : "\n";
    size_t n = off < cl ? cl - off : 1;
    ssize_t w = send(fd, src, n, VT_SEND_FLAGS);
    if (w <= 0) {
      close(fd);
      return NULL;
    }
    off += (size_t)w;
  }
  for (;;) {
    ssize_t n;
    if (len + 4096 + 1 > cap) {
      char *nr;
      cap = cap ? cap * 2 : 8192;
      nr = (char *)realloc(resp, cap);
      if (!nr) break;
      resp = nr;
    }
    if (!wait_fd(fd, POLLIN, timeout_ms)) break;
    n = read(fd, resp + len, 4096);
    if (n <= 0) break;
    len += (size_t)n;
  }
  close(fd);
  /* NOLINTNEXTLINE(clang-analyzer-security.ArrayBound): the loop keeps len + 1 <= cap */
  if (resp) resp[len] = '\0';
  return resp;
}
#endif
