/* vibetype-ui: the settings, practice and speed-test window. */
#if !defined(_WIN32) && !defined(__APPLE__)
#define _GNU_SOURCE /* popen, for the gsettings query */
#endif
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#if defined(_WIN32)
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3native.h>
#elif !defined(__APPLE__)
#define GLFW_EXPOSE_NATIVE_X11
#define GLFW_EXPOSE_NATIVE_WAYLAND
#include <GLFW/glfw3native.h>
#endif

#if defined(__APPLE__)
#define GLFW_EXPOSE_NATIVE_COCOA
#include <GLFW/glfw3native.h>
#endif

#include "a11y.h"
#include "app.h"
#include "dialog.h"
#include "conflict_gpu.h"

static int gpu_conflicts(void *ctx, const vt_corpus *c, const uint64_t *m, uint32_t n,
                         vt_conflict *out) {
  return vt_conflict_gpu((vt_gpu *)ctx, c, m, n, out);
}
#include "canvas.h"
#include "daemon.h"
#include "font.h"
#include "gpu.h"
#include "sys.h"
#include "vibetype/keys.h"

#if defined(__APPLE__)
void *vt_macos_metal_layer(GLFWwindow *window);
void vt_macos_glass(GLFWwindow *window, int see_through);
int vt_macos_prefers(int which);
void vt_macos_app_prepare(void);
void vt_macos_menu_install(void (*run)(int cmd));
#endif
#if defined(_WIN32)
#include <windows.h>
#elif !defined(__APPLE__)
#include <dlfcn.h>
#endif

/* ---- see-through window ------------------------------------------------- */

/* Whether this desktop can blur what is behind a window: macOS always,
 * Windows 11 (Acrylic), and KDE Plasma on X11. Elsewhere a see-through
 * window would show the desktop unblurred, which is unreadable. */
static int can_see_through(void) {
#if defined(__APPLE__)
  return 1;
#elif defined(_WIN32)
  OSVERSIONINFOW v;
  typedef LONG(WINAPI * rtl_fn)(OSVERSIONINFOW *);
  rtl_fn rtl = (rtl_fn)(void (*)(void))GetProcAddress(GetModuleHandleW(L"ntdll.dll"),
                                                    "RtlGetVersion");
  memset(&v, 0, sizeof(v));
  v.dwOSVersionInfoSize = sizeof(v);
  return rtl && rtl(&v) == 0 && v.dwMajorVersion >= 10 && v.dwBuildNumber >= 22621;
#else
  const char *de = getenv("XDG_CURRENT_DESKTOP");
  return glfwGetPlatform() == GLFW_PLATFORM_X11 && de && strstr(de, "KDE") != NULL;
#endif
}

/* Accessibility: the system asks for solid windows / less motion. */
static int prefers_solid(void) {
#if defined(__APPLE__)
  return vt_macos_prefers(0);
#elif defined(_WIN32)
  /* Settings > Personalisation > Colours > Transparency effects. */
  typedef LONG(WINAPI * get_fn)(HKEY, LPCWSTR, LPCWSTR, DWORD, LPDWORD, PVOID, LPDWORD);
  HMODULE adv = LoadLibraryW(L"advapi32.dll");
  get_fn get = adv ? (get_fn)(void (*)(void))GetProcAddress(adv, "RegGetValueW") : NULL;
  DWORD v = 1, n = sizeof(v);
  if (get && get(HKEY_CURRENT_USER,
                 L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                 L"EnableTransparency", 0x00000010 /* RRF_RT_REG_DWORD */, NULL, &v, &n) == 0)
    return v == 0;
  return 0;
#else
  return 0;
#endif
}

#if !defined(__APPLE__) && !defined(_WIN32)
/* KDE Plasma: "Animation speed" set to instant writes
 * AnimationDurationFactor=0 under [KDE] in kdeglobals. */
static int kde_less_motion(void) {
  char path[1024], line[256];
  const char *home = getenv("HOME"), *xdg = getenv("XDG_CONFIG_HOME");
  int in_kde = 0, less = 0;
  FILE *f;
  if (xdg && xdg[0]) (void)snprintf(path, sizeof(path), "%s/kdeglobals", xdg);
  else if (home && home[0]) (void)snprintf(path, sizeof(path), "%s/.config/kdeglobals", home);
  else return 0;
  f = fopen(path, "r");
  if (!f) return 0;
  while (fgets(line, sizeof(line), f)) {
    if (line[0] == '[') in_kde = strncmp(line, "[KDE]", 5) == 0;
    else if (in_kde && strncmp(line, "AnimationDurationFactor=", 24) == 0)
      less = strtod(line + 24, NULL) <= 0.0;
  }
  (void)fclose(f);
  return less;
}

/* GNOME and other GTK desktops: Settings > Accessibility > Reduce
 * animation turns enable-animations off. */
static int gnome_less_motion(void) {
  char buf[64];
  size_t n;
  FILE *p;
  /* NOLINTNEXTLINE(cert-env33-c): a fixed gsettings query */
  p = popen("gsettings get org.gnome.desktop.interface enable-animations 2>/dev/null", "r");
  if (!p) return 0;
  n = fread(buf, 1, sizeof(buf) - 1, p);
  (void)pclose(p);
  buf[n] = '\0';
  return strncmp(buf, "false", 5) == 0;
}
#endif

/* The system's reduced-motion setting, read at start and whenever the
 * window comes back to the front (it may have changed meanwhile). */
static int prefers_less_motion(void) {
#if defined(__APPLE__)
  return vt_macos_prefers(1);
#elif defined(_WIN32)
  BOOL anim = TRUE;
  if (SystemParametersInfoW(0x1042 /* SPI_GETCLIENTAREAANIMATION */, 0, &anim, 0)) return !anim;
  return 0;
#else
  return kde_less_motion() || gnome_less_motion();
#endif
}

/* Asks the system to blur the desktop behind the window. */
static void system_blur(GLFWwindow *win, int see_through) {
#if defined(__APPLE__)
  vt_macos_glass(win, see_through);
#elif defined(_WIN32)
  /* Dark title bar always; Acrylic behind the window when see-through. */
  typedef HRESULT(WINAPI * set_attr_fn)(HWND, DWORD, LPCVOID, DWORD);
  typedef struct { int l, r, t, b; } margins;
  typedef HRESULT(WINAPI * extend_fn)(HWND, const margins *);
  HMODULE dwm = LoadLibraryW(L"dwmapi.dll");
  HWND hwnd = glfwGetWin32Window(win);
  if (!dwm) return;
  {
    set_attr_fn set_attr = (set_attr_fn)(void (*)(void))GetProcAddress(dwm, "DwmSetWindowAttribute");
    extend_fn extend = (extend_fn)(void (*)(void))GetProcAddress(dwm, "DwmExtendFrameIntoClientArea");
    BOOL dark = TRUE;
    if (set_attr) set_attr(hwnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof(dark));
    if (see_through && set_attr && extend) {
      DWORD acrylic = 3; /* DWMSBT_TRANSIENTWINDOW */
      margins m = {-1, -1, -1, -1};
      extend(hwnd, &m);
      set_attr(hwnd, 38 /* DWMWA_SYSTEMBACKDROP_TYPE */, &acrylic, sizeof(acrylic));
    }
  }
#else
  /* KDE Plasma (X11): an empty _KDE_NET_WM_BLUR_BEHIND_REGION blurs the
   * whole window. libX11 is loaded at run time, like GLFW does. */
  typedef unsigned long (*atom_fn)(void *, const char *, int);
  typedef int (*prop_fn)(void *, unsigned long, unsigned long, unsigned long, int, int,
                         const unsigned char *, int);
  typedef int (*flush_fn)(void *);
  void *x11;
  if (!see_through || glfwGetPlatform() != GLFW_PLATFORM_X11) return;
  x11 = dlopen("libX11.so.6", RTLD_LAZY | RTLD_LOCAL);
  if (!x11) return;
  {
    atom_fn atom = NULL;
    prop_fn prop = NULL;
    flush_fn flush = NULL;
    *(void **)(&atom) = dlsym(x11, "XInternAtom");
    *(void **)(&prop) = dlsym(x11, "XChangeProperty");
    *(void **)(&flush) = dlsym(x11, "XFlush");
    if (atom && prop && flush) {
      void *dpy = glfwGetX11Display();
      unsigned long a = atom(dpy, "_KDE_NET_WM_BLUR_BEHIND_REGION", 0);
      prop(dpy, (unsigned long)glfwGetX11Window(win), a, 6 /* XA_CARDINAL */, 32,
           0 /* PropModeReplace */, NULL, 0);
      flush(dpy);
    }
  }
#endif
}

static vt_app g_app;
static vt_ui_input g_in;
static int g_redraw = 1;
static float g_zoom = 1.0f; /* desktop zoom (vt_ui_zoom): points per logical pixel */
static GLFWwindow *g_win;
static int g_in_dialog; /* a file dialog is up: the window takes no input */

/* A command from a menu or a shortcut. A paste brings the clipboard in. */
static void run_command(int cmd) {
  if (cmd == VT_CMD_PASTE) {
    const char *s = g_win ? glfwGetClipboardString(g_win) : NULL;
    (void)snprintf(g_app.ui.clip_in, sizeof(g_app.ui.clip_in), "%s", s ? s : "");
  }
  vt_app_command(&g_app, cmd);
  g_redraw = 1;
}

/* Shortcuts, as each system writes them: Cmd on macOS (sent by the menu
 * bar's key equivalents), Ctrl on Windows and Linux (handled here; Ctrl
 * with Alt is AltGr on many layouts, so it is left for typing). Returns
 * 1 if the key was a shortcut. */
static int shortcut(int key, int mods, int typing) {
#if defined(__APPLE__)
  (void)key, (void)mods, (void)typing;
  return 0;
#else
  int ctrl = (mods & GLFW_MOD_CONTROL) && !(mods & GLFW_MOD_ALT);
  int shift = (mods & GLFW_MOD_SHIFT) != 0;
  if (key == GLFW_KEY_F1 && !mods) {
    run_command(VT_CMD_HELP);
    return 1;
  }
  if (key == GLFW_KEY_F10 && !mods) { /* the window's menu (Windows, GNOME) */
    run_command(VT_CMD_MENU);
    return 1;
  }
  if (!ctrl) return 0;
  if (key >= GLFW_KEY_1 && key < GLFW_KEY_1 + VT_SCREEN_COUNT && !shift) {
    run_command(VT_CMD_PAGE + (key - GLFW_KEY_1));
    return 1;
  }
  switch (key) {
    case GLFW_KEY_COMMA: run_command(VT_CMD_PAGE + VT_SCREEN_SETTINGS); return 1;
    case GLFW_KEY_K: run_command(VT_CMD_PALETTE); return 1;
    case GLFW_KEY_O: run_command(VT_CMD_IMPORT); return 1;
    case GLFW_KEY_E: run_command(shift ? VT_CMD_EXPORT_CSV : VT_CMD_EXPORT_TOML); return 1;
    case GLFW_KEY_SLASH: run_command(VT_CMD_SHORTCUTS); return 1; /* Ctrl+? (GNOME) */
    case GLFW_KEY_Z:
      if (shift) return 0;
      run_command(VT_CMD_UNDO);
      return 1;
#if !defined(_WIN32)
    case GLFW_KEY_Q: /* GNOME: Ctrl+Q quits, Ctrl+W closes the window */
    case GLFW_KEY_W: glfwSetWindowShouldClose(g_win, GLFW_TRUE); return 1;
#endif
    default: break;
  }
  if (typing) return 0; /* Practice and the speed test keep the rest */
  switch (key) {
    case GLFW_KEY_A: run_command(VT_CMD_SELECT_ALL); return 1;
    case GLFW_KEY_X: run_command(VT_CMD_CUT); return 1;
    case GLFW_KEY_C: run_command(VT_CMD_COPY); return 1;
    case GLFW_KEY_V: run_command(VT_CMD_PASTE); return 1;
    default: return 0;
  }
#endif
}

/* While a Linux file dialog is up: keep answering the desktop. */
static void pump_events(void) { glfwPollEvents(); }

static uint8_t glfw_to_hid(int key) {
  if (key >= GLFW_KEY_A && key <= GLFW_KEY_Z) return (uint8_t)(VT_KEY_A + (key - GLFW_KEY_A));
  if (key >= GLFW_KEY_1 && key <= GLFW_KEY_9) return (uint8_t)(VT_KEY_1 + (key - GLFW_KEY_1));
  if (key >= GLFW_KEY_F1 && key <= GLFW_KEY_F12) return (uint8_t)(VT_KEY_F1 + (key - GLFW_KEY_F1));
  switch (key) {
    case GLFW_KEY_0: return VT_KEY_0;
    case GLFW_KEY_SPACE: return VT_KEY_SPACE;
    case GLFW_KEY_APOSTROPHE: return VT_KEY_QUOTE;
    case GLFW_KEY_COMMA: return VT_KEY_COMMA;
    case GLFW_KEY_MINUS: return VT_KEY_MINUS;
    case GLFW_KEY_PERIOD: return VT_KEY_PERIOD;
    case GLFW_KEY_SLASH: return VT_KEY_SLASH;
    case GLFW_KEY_SEMICOLON: return VT_KEY_SEMICOLON;
    case GLFW_KEY_EQUAL: return VT_KEY_EQUAL;
    case GLFW_KEY_LEFT_BRACKET: return VT_KEY_LBRACKET;
    case GLFW_KEY_BACKSLASH: return VT_KEY_BACKSLASH;
    case GLFW_KEY_RIGHT_BRACKET: return VT_KEY_RBRACKET;
    case GLFW_KEY_GRAVE_ACCENT: return VT_KEY_GRAVE;
    case GLFW_KEY_ESCAPE: return VT_KEY_ESCAPE;
    case GLFW_KEY_ENTER: return VT_KEY_ENTER;
    case GLFW_KEY_TAB: return VT_KEY_TAB;
    case GLFW_KEY_BACKSPACE: return VT_KEY_BACKSPACE;
    case GLFW_KEY_INSERT: return VT_KEY_INSERT;
    case GLFW_KEY_DELETE: return VT_KEY_DELETE;
    case GLFW_KEY_RIGHT: return VT_KEY_RIGHT;
    case GLFW_KEY_LEFT: return VT_KEY_LEFT;
    case GLFW_KEY_DOWN: return VT_KEY_DOWN;
    case GLFW_KEY_UP: return VT_KEY_UP;
    case GLFW_KEY_PAGE_UP: return VT_KEY_PAGEUP;
    case GLFW_KEY_PAGE_DOWN: return VT_KEY_PAGEDOWN;
    case GLFW_KEY_HOME: return VT_KEY_HOME;
    case GLFW_KEY_END: return VT_KEY_END;
    case GLFW_KEY_CAPS_LOCK: return VT_KEY_CAPSLOCK;
    case GLFW_KEY_LEFT_SHIFT: return VT_KEY_LSHIFT;
    case GLFW_KEY_LEFT_CONTROL: return VT_KEY_LCTRL;
    case GLFW_KEY_LEFT_ALT: return VT_KEY_LALT;
    case GLFW_KEY_LEFT_SUPER: return VT_KEY_LMETA;
    case GLFW_KEY_RIGHT_SHIFT: return VT_KEY_RSHIFT;
    case GLFW_KEY_RIGHT_CONTROL: return VT_KEY_RCTRL;
    case GLFW_KEY_RIGHT_ALT: return VT_KEY_RALT;
    case GLFW_KEY_RIGHT_SUPER: return VT_KEY_RMETA;
    case GLFW_KEY_MENU: return VT_KEY_MENU;
    default: return 0;
  }
}

/* A file dropped on the window: its chords are imported. */
static void on_drop(GLFWwindow *w, int count, const char **paths) {
  (void)w;
  if (count > 0 && paths[0]) vt_app_drop(&g_app, paths[0]);
  g_redraw = 1;
}

static void on_key(GLFWwindow *w, int key, int scancode, int action, int mods) {
  (void)w;
  (void)scancode;
  g_redraw = 1;
  if (g_in_dialog) return;
  /* Shortcuts work on every page, even while Practice has the keyboard */
  if (action == GLFW_PRESS && shortcut(key, mods, vt_app_captures_keys(&g_app))) return;
  if (vt_app_captures_keys(&g_app)) {
    /* Practice and the speed test own the keyboard (Tab is theirs: a new
     * test, the round again). Shift+Tab moves to the window's controls
     * instead, and Esc there comes back, so the keyboard is never trapped. */
    if (key == GLFW_KEY_TAB && (mods & GLFW_MOD_SHIFT) && !g_app.recording) {
      if (action == GLFW_PRESS) g_in.keys |= UI_KEY_BACKTAB;
      return;
    }
    vt_app_key(&g_app, glfw_to_hid(key), action != GLFW_RELEASE, glfwGetTime());
    return;
  }
  if (action == GLFW_RELEASE) return;
  switch (key) {
    case GLFW_KEY_BACKSPACE: g_in.keys |= UI_KEY_BACKSPACE; break;
    case GLFW_KEY_ENTER:
    case GLFW_KEY_KP_ENTER: g_in.keys |= UI_KEY_ENTER; break;
    case GLFW_KEY_TAB: g_in.keys |= (mods & GLFW_MOD_SHIFT) ? UI_KEY_BACKTAB : UI_KEY_TAB; break;
    case GLFW_KEY_ESCAPE: g_in.keys |= UI_KEY_ESCAPE; break;
    case GLFW_KEY_LEFT: g_in.keys |= UI_KEY_LEFT; break;
    case GLFW_KEY_RIGHT: g_in.keys |= UI_KEY_RIGHT; break;
    case GLFW_KEY_DELETE: g_in.keys |= UI_KEY_DELETE; break;
    case GLFW_KEY_HOME: g_in.keys |= UI_KEY_HOME; break;
    case GLFW_KEY_END: g_in.keys |= UI_KEY_END; break;
    case GLFW_KEY_UP: g_in.keys |= UI_KEY_UP; break;
    case GLFW_KEY_DOWN: g_in.keys |= UI_KEY_DOWN; break;
    default: break;
  }
}

static void on_char(GLFWwindow *w, unsigned int cp) {
  (void)w;
  g_redraw = 1;
  if (g_in_dialog) return;
  if (vt_app_captures_keys(&g_app)) return;
  if (g_in.ntext < 32) g_in.text[g_in.ntext++] = cp;
}

static void on_mouse(GLFWwindow *w, int button, int action, int mods) {
  (void)w;
  (void)mods;
  g_redraw = 1;
  if (button != GLFW_MOUSE_BUTTON_LEFT || g_in_dialog) return;
  if (action == GLFW_PRESS) {
    g_in.mouse_down = 1;
    g_in.mouse_pressed = 1;
  } else {
    g_in.mouse_down = 0;
    g_in.mouse_released = 1;
  }
}

static void on_cursor(GLFWwindow *w, double x, double y) {
  (void)w;
  g_in.mx = (float)x / g_zoom; /* the pointer, in layout pixels */
  g_in.my = (float)y / g_zoom;
  g_redraw = 1;
}

static void on_scroll(GLFWwindow *w, double dx, double dy) {
  (void)w;
  (void)dx;
  g_in.wheel += (float)dy;
  g_redraw = 1;
}

static void on_focus(GLFWwindow *w, int focused) {
  (void)w;
  if (focused) g_app.os_reduce_motion = prefers_less_motion();
  vt_app_focus(&g_app, focused);
  g_redraw = 1;
}

static int make_surface(GLFWwindow *win, vt_gpu *gpu, int see, char *err, size_t errlen) {
#if defined(_WIN32)
  WGPUSurfaceSourceWindowsHWND src = WGPU_SURFACE_SOURCE_WINDOWS_HWND_INIT;
  src.hinstance = GetModuleHandleW(NULL);
  src.hwnd = glfwGetWin32Window(win);
  return vt_gpu_init(gpu, &src.chain, see, err, errlen);
#elif defined(__APPLE__)
  WGPUSurfaceSourceMetalLayer src = WGPU_SURFACE_SOURCE_METAL_LAYER_INIT;
  src.layer = vt_macos_metal_layer(win);
  return vt_gpu_init(gpu, &src.chain, see, err, errlen);
#else
  if (glfwGetPlatform() == GLFW_PLATFORM_WAYLAND) {
    WGPUSurfaceSourceWaylandSurface src = WGPU_SURFACE_SOURCE_WAYLAND_SURFACE_INIT;
    src.display = glfwGetWaylandDisplay();
    src.surface = glfwGetWaylandWindow(win);
    return vt_gpu_init(gpu, &src.chain, see, err, errlen);
  } else {
    WGPUSurfaceSourceXlibWindow src = WGPU_SURFACE_SOURCE_XLIB_WINDOW_INIT;
    src.display = glfwGetX11Display();
    src.window = (uint64_t)glfwGetX11Window(win);
    return vt_gpu_init(gpu, &src.chain, see, err, errlen);
  }
#endif
}

int main(int argc, char **argv) {
  GLFWwindow *win;
  vt_gpu gpu;
  vt_fonts fonts;
  vt_canvas cv;
  char err[512], config[1024], sock[512];
  float scale = 0.0f;
  int i, see, shown = UI_CURSOR_ARROW;
  char shown_title[64] = "VibeType";
  GLFWcursor *hand, *ibeam;
  vt_a11y *a11y = NULL;

  memset(&fonts, 0, sizeof(fonts));
  memset(&cv, 0, sizeof(cv));
  if (vt_default_config_path(config, sizeof(config)) != 0) {
    (void)fprintf(stderr, "cannot determine the configuration directory\n");
    return 1;
  }
  vt_default_socket_path(sock, sizeof(sock));
  for (i = 1; i + 1 < argc; i++) {
    if (!strcmp(argv[i], "--config")) (void)snprintf(config, sizeof(config), "%s", argv[i + 1]);
    if (!strcmp(argv[i], "--socket")) (void)snprintf(sock, sizeof(sock), "%s", argv[i + 1]);
  }

#if defined(__APPLE__)
  glfwInitHint(GLFW_COCOA_MENUBAR, GLFW_FALSE); /* VibeType builds its own (menu_macos.m) */
#endif
  if (!glfwInit()) {
    (void)fprintf(stderr, "cannot open a window (no display?)\n");
    return 1;
  }
#if defined(__APPLE__)
  vt_macos_app_prepare(); /* a regular app, so the window can come to the front */
#endif
  vt_app_init(&g_app, config, sock);
  /* The window is made see-through whenever the system can blur behind
   * it; how much shows (0 = solid) is a live setting. */
  see = can_see_through() && !prefers_solid();
  g_app.os_reduce_motion = prefers_less_motion();
  glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
  glfwWindowHint(GLFW_SCALE_TO_MONITOR, GLFW_TRUE);
  if (see) glfwWindowHint(GLFW_TRANSPARENT_FRAMEBUFFER, GLFW_TRUE);
#if defined(_WIN32)
  /* Hidden until the screen-reader adapter is attached: on Windows it must
   * subclass the window before it is first shown, or AccessKit aborts. */
  glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
#endif
  win = glfwCreateWindow(VT_UI_DEFAULT_WIDTH, VT_UI_DEFAULT_HEIGHT, "VibeType", NULL, NULL);
  if (!win) {
    (void)fprintf(stderr, "cannot create a window\n");
    glfwTerminate();
    return 1;
  }
  /* The smallest size every page is laid out for (taller pages scroll). */
  glfwSetWindowSizeLimits(win, VT_UI_MIN_WINDOW_W, VT_UI_MIN_WINDOW_H, GLFW_DONT_CARE, GLFW_DONT_CARE);
  if (make_surface(win, &gpu, see, err, sizeof(err)) != 0) {
    (void)fprintf(stderr, "graphics: %s\n", err);
    glfwDestroyWindow(win);
    glfwTerminate();
    return 1;
  }
  /* The surface decides: see-through only if it can blend with the desktop. */
  g_app.see_through = see && gpu.transparent;
  system_blur(win, g_app.see_through);
  glfwSetKeyCallback(win, on_key);
  glfwSetCharCallback(win, on_char);
  glfwSetMouseButtonCallback(win, on_mouse);
  glfwSetCursorPosCallback(win, on_cursor);
  glfwSetScrollCallback(win, on_scroll);
  glfwSetDropCallback(win, on_drop);
  glfwSetWindowFocusCallback(win, on_focus);
  g_win = win;
#if defined(__APPLE__)
  vt_macos_menu_install(run_command);
  g_app.has_menu_bar = 1;
#endif
  g_app.native_dialogs = 1; /* Import and Export use the system's file dialogs */
  /* Screen readers: the window tells the system's accessibility service
   * (UI Automation, NSAccessibility, AT-SPI) what is on it. */
#if defined(_WIN32)
  a11y = vt_a11y_new(glfwGetWin32Window(win), glfwPostEmptyEvent);
#elif defined(__APPLE__)
  a11y = vt_a11y_new((void *)glfwGetCocoaWindow(win), glfwPostEmptyEvent);
#else
  a11y = vt_a11y_new(NULL, glfwPostEmptyEvent);
#endif
#if defined(_WIN32)
  glfwShowWindow(win);
#endif

  {
    char name[200];
    (void)snprintf(name, sizeof(name), "GPU (%.120s)", gpu.adapter_name[0] ? gpu.adapter_name : "wgpu");
    vt_app_set_conflict_engine(&g_app, gpu_conflicts, &gpu, name);
  }
  cv.fonts = &fonts;

  /* Pointer shapes: a hand over what can be clicked, a text cursor over
   * text fields. */
  hand = glfwCreateStandardCursor(GLFW_POINTING_HAND_CURSOR);
  ibeam = glfwCreateStandardCursor(GLFW_IBEAM_CURSOR);
  while (!glfwWindowShouldClose(win)) {
    int fbw, fbh, ww, wh;
    float s, z, lw, lh;
    double now = glfwGetTime(), wake = vt_app_next_wakeup(&g_app);
    double timeout = wake - now;
    if (!g_redraw) {
      if (timeout > 1.0) timeout = 1.0;
      if (timeout > 0.0) glfwWaitEventsTimeout(timeout);
      else glfwPollEvents();
    } else {
      glfwPollEvents();
    }
    {
      /* Ask every frame rather than rely on focus events alone: if one is
       * missed, practice would keep chords off in the app you switched to. */
      int f = glfwGetWindowAttrib(win, GLFW_FOCUSED) && glfwGetWindowAttrib(win, GLFW_VISIBLE) &&
              !glfwGetWindowAttrib(win, GLFW_ICONIFIED);
      if (f != g_app.focused) vt_app_focus(&g_app, f);
    }
    glfwGetFramebufferSize(win, &fbw, &fbh);
    glfwGetWindowSize(win, &ww, &wh);
    if (fbw <= 0 || fbh <= 0 || ww <= 0 || wh <= 0) continue;
    /* desktop zoom: the layout is drawn smaller than Harc's touch sizes,
     * by how big the window is (vt_ui_zoom) */
    z = vt_ui_zoom((float)ww, (float)wh);
    if (z != g_zoom) {
      g_in.mx *= g_zoom / z; /* keep the pointer where it is */
      g_in.my *= g_zoom / z;
      g_zoom = z;
    }
    lw = (float)ww / z;
    lh = (float)wh / z;
    s = (float)fbw / (float)ww * z; /* device pixels per layout pixel */
    if (fabsf(s - scale) > 0.01f) {
      scale = s;
      if (vt_fonts_build(&fonts, scale) == 0) vt_gpu_use_fonts(&gpu, &fonts);
    }
    if ((uint32_t)fbw != gpu.width || (uint32_t)fbh != gpu.height)
      vt_gpu_resize(&gpu, (uint32_t)fbw, (uint32_t)fbh);

    /* a screen reader's request (press, focus, set a value) is acted on in
     * this frame, one at a time */
    if (g_app.ui.at.kind == UI_AT_NONE && vt_a11y_poll(a11y, &g_app.ui.at)) g_redraw = 1;

    g_in.time = glfwGetTime();
    cv_begin(&cv, lw, lh, scale);
    vt_app_frame(&g_app, &cv, &g_in, lw, lh);
    if (a11y) {
      int wx, wy;
#if defined(__APPLE__)
      const float at_scale = z; /* macOS works in points */
#else
      const float at_scale = s; /* UI Automation and AT-SPI work in pixels */
#endif
      glfwGetWindowPos(win, &wx, &wy);
      vt_a11y_window_bounds(a11y, wx, wy, fbw, fbh, wx, wy, fbw, fbh);
      vt_a11y_window_focus(a11y, g_app.focused);
      vt_a11y_update(a11y, g_app.ui.nodes, g_app.ui.nnodes, g_app.ui.focus, g_app.title,
                     at_scale, lw, lh);
    }
    {
      vt_gpu_frame f;
      memset(&f, 0, sizeof(f));
      f.backdrop_cmds = cv.backdrop_cmds;
      f.overlay_cmds = cv.overlay_cmds;
      f.transparent = g_app.see_through;
      f.glass_floor = vt_app_glass_floor(&g_app);
      f.scale = scale;
      f.clear = g_app.see_through ? 0u : g_app.ui.th.bg;
      vt_gpu_present(&gpu, cv.v, cv.nv, cv.cmds, cv.ncmd, &f);
    }
    if (g_app.ui.clip_ready) { /* a cut or copy in a text field */
      glfwSetClipboardString(win, g_app.ui.clip_out);
      g_app.ui.clip_ready = 0;
    }
    {
      /* a file dialog the window asked for, shown between frames */
      int d = vt_app_take_dialog(&g_app);
      if (d != VT_DIALOG_NONE) {
        char path[1024], parent[64] = "";
        void *native = NULL;
        int r;
#if defined(_WIN32)
        native = glfwGetWin32Window(win);
#elif defined(__APPLE__)
        native = (void *)glfwGetCocoaWindow(win);
#else
        if (glfwGetPlatform() == GLFW_PLATFORM_X11)
          (void)snprintf(parent, sizeof(parent), "x11:%lx", (unsigned long)glfwGetX11Window(win));
#endif
        path[0] = '\0';
        g_in_dialog = 1;
        r = vt_dialog_file(native, parent, d != VT_DIALOG_OPEN, d == VT_DIALOG_SAVE_CSV, path,
                           sizeof(path), pump_events);
        g_in_dialog = 0;
        g_in.mouse_down = 0; /* the button went up inside the dialog */
        vt_app_dialog_done(&g_app, d, r, path);
        g_redraw = 1;
      }
    }
    if (strcmp(g_app.title, shown_title) != 0) {
      (void)snprintf(shown_title, sizeof(shown_title), "%s", g_app.title);
      glfwSetWindowTitle(win, shown_title);
    }
    if (g_app.ui.cursor != shown) {
      shown = g_app.ui.cursor;
      glfwSetCursor(win, shown == UI_CURSOR_HAND ? hand : shown == UI_CURSOR_TEXT ? ibeam : NULL);
    }
    g_redraw = 0;
    if (fonts.atlas_reset) { /* the glyph atlas started over mid-frame */
      fonts.atlas_reset = 0;
      g_redraw = 1;
    }
    /* one-shot inputs are consumed by this frame */
    g_in.mouse_pressed = g_in.mouse_released = 0;
    g_in.ntext = 0;
    g_in.keys = 0;
    g_in.wheel = 0.0f;
  }
  glfwSetCursor(win, NULL);
  if (hand) glfwDestroyCursor(hand);
  if (ibeam) glfwDestroyCursor(ibeam);

  vt_a11y_free(a11y);
  vt_app_shutdown(&g_app);
  cv_free(&cv);
  vt_fonts_free(&fonts);
  vt_gpu_shutdown(&gpu);
  glfwDestroyWindow(win);
  glfwTerminate();
  return 0;
}
