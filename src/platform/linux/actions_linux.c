#define _GNU_SOURCE

#include <ctype.h>
#include <dlfcn.h>
#include <stdio.h>
#include <errno.h>
#include <poll.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include "../posix/spawn.h"
#include "vibetype/platform.h"

int vt_platform_launch(const char *app) {
  size_t n = strlen(app);
  if (n > 8 && strcmp(app + n - 8, ".desktop") == 0) {
    const char *argv[] = {"gtk-launch", app, NULL};
    return vt_spawn_detached(argv);
  } else {
    const char *argv[] = {"/bin/sh", "-c", app, NULL};
    return vt_spawn_detached(argv);
  }
}

int vt_platform_open(const char *target) {
  const char *argv[] = {"xdg-open", target, NULL};
  return vt_spawn_detached(argv);
}

int vt_platform_shell(const char *command) {
  const char *argv[] = {"/bin/sh", "-c", command, NULL};
  return vt_spawn_detached(argv);
}

char *vt_platform_clipboard_get(void) {
  return vt_capture_output(
      "wl-paste --no-newline 2>/dev/null || "
      "xclip -selection clipboard -o 2>/dev/null || "
      "xsel --clipboard --output 2>/dev/null");
}

/* ---- focused application (X11 / XWayland via libX11, loaded lazily) ---- */

typedef struct _XDisplay Display;
typedef unsigned long XWindow;
typedef unsigned long XAtom;

static struct {
  int tried;
  Display *dpy;
  Display *(*open)(const char *);
  XAtom (*intern)(Display *, const char *, int);
  XWindow (*root)(Display *);
  int (*getprop)(Display *, XWindow, XAtom, long, long, int, XAtom, XAtom *,
                 int *, unsigned long *, unsigned long *, unsigned char **);
  int (*xfree)(void *);
  XAtom net_active, net_pid;
} g_x;

static int x11_init(void) {
  void *lib;
  if (g_x.tried) return g_x.dpy != NULL;
  g_x.tried = 1;
  if (!getenv("DISPLAY")) return 0;
  lib = dlopen("libX11.so.6", RTLD_LAZY | RTLD_LOCAL);
  if (!lib) return 0;
  *(void **)(&g_x.open) = dlsym(lib, "XOpenDisplay");
  *(void **)(&g_x.intern) = dlsym(lib, "XInternAtom");
  *(void **)(&g_x.root) = dlsym(lib, "XDefaultRootWindow");
  *(void **)(&g_x.getprop) = dlsym(lib, "XGetWindowProperty");
  *(void **)(&g_x.xfree) = dlsym(lib, "XFree");
  if (!g_x.open || !g_x.intern || !g_x.root || !g_x.getprop || !g_x.xfree) return 0;
  g_x.dpy = g_x.open(NULL);
  if (!g_x.dpy) return 0;
  g_x.net_active = g_x.intern(g_x.dpy, "_NET_ACTIVE_WINDOW", 0);
  g_x.net_pid = g_x.intern(g_x.dpy, "_NET_WM_PID", 0);
  return 1;
}

/* Reads the first 32-bit item of a window property. */
static int x11_prop_ulong(XWindow w, XAtom prop, unsigned long *out) {
  XAtom type;
  int format;
  unsigned long nitems = 0, after;
  unsigned char *data = NULL;
  int ok = 0;
  if (g_x.getprop(g_x.dpy, w, prop, 0, 1, 0, 0 /* AnyPropertyType */, &type,
                  &format, &nitems, &after, &data) == 0 &&
      data && nitems >= 1 && format == 32) {
    *out = *(unsigned long *)(void *)data;
    ok = 1;
  }
  if (data) g_x.xfree(data);
  return ok;
}

/* ---- focused application (Wayland compositors with an IPC socket) ---- */

static int unix_connect(const char *path) {
  struct sockaddr_un a;
  int fd;
  if (!path || strlen(path) >= sizeof(a.sun_path)) return -1;
  fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
  if (fd < 0) return -1;
  memset(&a, 0, sizeof(a));
  a.sun_family = AF_UNIX;
  memcpy(a.sun_path, path, strlen(path) + 1);
  if (connect(fd, (struct sockaddr *)&a, sizeof(a)) != 0) {
    close(fd);
    return -1;
  }
  return fd;
}

static int write_all(int fd, const void *p, size_t n) {
  const char *c = (const char *)p;
  while (n) {
    ssize_t w = send(fd, c, n, MSG_NOSIGNAL);
    if (w <= 0) return -1;
    c += w;
    n -= (size_t)w;
  }
  return 0;
}

/* Reads until EOF or `want` bytes (0 = until EOF); 100 ms per wait. */
static char *read_reply(int fd, size_t want) {
  size_t len = 0, cap = 0;
  char *buf = NULL;
  for (;;) {
    struct pollfd p;
    ssize_t n;
    if (want && len >= want) break;
    if (len + 4096 + 1 > cap) {
      char *nb;
      cap = cap ? cap * 2 : 16384;
      if (cap > (8u << 20)) break;
      nb = (char *)realloc(buf, cap);
      if (!nb) break;
      buf = nb;
    }
    p.fd = fd;
    p.events = POLLIN;
    if (poll(&p, 1, 100) <= 0) break;
    n = recv(fd, buf + len, want ? (want - len < 4096 ? want - len : 4096) : 4096, 0);
    if (n <= 0) break;
    len += (size_t)n;
  }
  /* NOLINTNEXTLINE(clang-analyzer-security.ArrayBound): the loop keeps len + 1 <= cap */
  if (buf) buf[len] = '\0';
  return buf;
}

/* Copies the JSON string value that follows `key` in s. */
static int json_string_after(const char *s, const char *key, char *out, size_t cap) {
  const char *p = strstr(s, key), *q;
  size_t n = 0;
  if (!p) return -1;
  p = strchr(p + strlen(key), ':');
  if (!p) return -1;
  while (*++p == ' ') {
  }
  if (*p != '"') return -1;
  for (q = p + 1; *q && *q != '"' && n + 1 < cap; q++) {
    if (*q == '\\' && q[1]) q++;
    out[n++] = *q;
  }
  out[n] = '\0';
  return n ? 0 : -1;
}

static int hyprland_focused(char *buf, size_t cap) {
  const char *sig = getenv("HYPRLAND_INSTANCE_SIGNATURE"), *run = getenv("XDG_RUNTIME_DIR");
  char path[512], *reply;
  int fd, rc = -1;
  if (!sig || !run) return -1;
  (void)snprintf(path, sizeof(path), "%s/hypr/%s/.socket.sock", run, sig);
  fd = unix_connect(path);
  if (fd < 0) return -1;
  if (write_all(fd, "j/activewindow", 14) == 0) {
    reply = read_reply(fd, 0);
    if (reply) rc = json_string_after(reply, "\"class\"", buf, cap);
    free(reply);
  }
  close(fd);
  return rc;
}

/* sway (and i3): GET_TREE, then the app_id (or class) of the focused node. */
static int sway_focused(char *buf, size_t cap) {
  const char *sock = getenv("SWAYSOCK");
  unsigned char hdr[14];
  uint32_t len = 0, type = 4; /* GET_TREE */
  char *reply = NULL, *f;
  int fd, rc = -1;
  if (!sock) sock = getenv("I3SOCK");
  fd = unix_connect(sock);
  if (fd < 0) return -1;
  memcpy(hdr, "i3-ipc", 6);
  memcpy(hdr + 6, &len, 4);
  memcpy(hdr + 10, &type, 4);
  if (write_all(fd, hdr, sizeof(hdr)) == 0) {
    char *h = read_reply(fd, 14);
    if (h && memcmp(h, "i3-ipc", 6) == 0) {
      memcpy(&len, h + 6, 4);
      reply = read_reply(fd, len);
    }
    free(h);
  }
  close(fd);
  if (!reply) return -1;
  /* The focused leaf is the node with "focused": true; its app_id is in the
   * same object, before the nested "nodes" of that node. */
  f = strstr(reply, "\"focused\": true");
  if (!f) f = strstr(reply, "\"focused\":true");
  if (f) {
    char *start = f;
    while (start > reply && *start != '{') start--;
    if (json_string_after(start, "\"app_id\"", buf, cap) == 0 ||
        json_string_after(start, "\"class\"", buf, cap) == 0)
      rc = 0;
  }
  free(reply);
  return rc;
}

static void to_lower(char *s) {
  for (; *s; s++) *s = (char)tolower((unsigned char)*s);
}

static int x11_focused(char *buf, size_t cap);

int vt_platform_focused_app(char *buf, size_t cap) {
  if (cap == 0) return -1;
  if (hyprland_focused(buf, cap) == 0 || sway_focused(buf, cap) == 0) {
    to_lower(buf);
    return 0;
  }
  return x11_focused(buf, cap);
}

static int x11_focused(char *buf, size_t cap) {
  unsigned long win = 0, pid = 0;
  char path[64];
  FILE *f;
  size_t i;
  if (cap == 0 || !x11_init()) return -1;
  if (!x11_prop_ulong(g_x.root(g_x.dpy), g_x.net_active, &win) || !win) return -1;
  if (!x11_prop_ulong(win, g_x.net_pid, &pid) || !pid) return -1;
  (void)snprintf(path, sizeof(path), "/proc/%lu/comm", pid);
  f = fopen(path, "r");
  if (!f) return -1;
  if (!fgets(buf, (int)cap, f)) {
    (void)fclose(f);
    return -1;
  }
  (void)fclose(f);
  for (i = 0; buf[i]; i++) {
    if (buf[i] == '\n') {
      buf[i] = '\0';
      break;
    }
    buf[i] = (char)tolower((unsigned char)buf[i]);
  }
  return 0;
}
