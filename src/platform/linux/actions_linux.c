#define _GNU_SOURCE

#include <ctype.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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

int vt_platform_focused_app(char *buf, size_t cap) {
  unsigned long win = 0, pid = 0;
  char path[64];
  FILE *f;
  size_t i;
  if (cap == 0 || !x11_init()) return -1;
  if (!x11_prop_ulong(g_x.root(g_x.dpy), g_x.net_active, &win) || !win) return -1;
  if (!x11_prop_ulong(win, g_x.net_pid, &pid) || !pid) return -1;
  snprintf(path, sizeof(path), "/proc/%lu/comm", pid);
  f = fopen(path, "r");
  if (!f) return -1;
  if (!fgets(buf, (int)cap, f)) {
    fclose(f);
    return -1;
  }
  fclose(f);
  for (i = 0; buf[i]; i++) {
    if (buf[i] == '\n') {
      buf[i] = '\0';
      break;
    }
    buf[i] = (char)tolower((unsigned char)buf[i]);
  }
  return 0;
}
