/* Finds the system's interface fonts (Harc Design's font.family tokens:
 * system-ui and ui-monospace), the way each system names them.
 *   macOS: CoreText's system UI font (San Francisco) and SF Mono, or the
 *          user's fixed-pitch font.
 *   Windows: Segoe UI Variable (Windows 11) or Segoe UI, and Cascadia Mono
 *          or Consolas, from the Windows font folder.
 *   Linux: the desktop's chosen fonts (GNOME's or KDE's setting), matched
 *          to files by fontconfig, which is loaded at run time; without it
 *          the built-in Noto fonts are used. */
#if !defined(_WIN32) && !defined(__APPLE__)
#define _GNU_SOURCE /* popen, for the gsettings query */
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "font.h"

#if defined(__APPLE__)
#include <CoreText/CoreText.h>

static int ct_path(CTFontRef f, char *path, size_t cap) {
  CFURLRef url;
  int ok;
  if (!f) return -1;
  url = (CFURLRef)CTFontCopyAttribute(f, kCTFontURLAttribute);
  ok = url && CFURLGetFileSystemRepresentation(url, 1, (UInt8 *)path, (CFIndex)cap);
  if (url) CFRelease(url);
  return ok ? 0 : -1;
}

/* SF Mono, if this system lets apps use it by name. */
static CTFontRef sf_mono(void) {
  CTFontRef f = CTFontCreateWithName(CFSTR("SFMono-Regular"), 13.0, NULL);
  CFStringRef ps;
  int match = 0;
  if (!f) return NULL;
  ps = CTFontCopyPostScriptName(f);
  if (ps) {
    match = CFStringCompare(ps, CFSTR("SFMono-Regular"), 0) == kCFCompareEqualTo;
    CFRelease(ps);
  }
  if (!match) { /* CoreText substituted another font */
    CFRelease(f);
    return NULL;
  }
  return f;
}

int vt_sysfont_find(int which, char *path, size_t cap, int *index) {
  CTFontRef f;
  int rc;
  *index = 0;
  if (which == 2) {
    f = sf_mono();
    if (!f) f = CTFontCreateUIFontForLanguage(kCTFontUIFontUserFixedPitch, 13.0, NULL);
  } else {
    /* San Francisco is one variable font: the weight is set from it. */
    f = CTFontCreateUIFontForLanguage(kCTFontUIFontSystem, 13.0, NULL);
  }
  rc = ct_path(f, path, cap);
  if (f) CFRelease(f);
  return rc;
}

#elif defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

int vt_sysfont_find(int which, char *path, size_t cap, int *index) {
  static const char *const k_files[3][2] = {
      {"SegUIVar.ttf", "segoeui.ttf"},
      {"SegUIVar.ttf", "seguisb.ttf"},
      {"CascadiaMono.ttf", "consola.ttf"},
  };
  char dir[MAX_PATH];
  UINT n = GetWindowsDirectoryA(dir, (UINT)sizeof(dir));
  int i;
  *index = 0;
  if (which < 0 || which > 2 || n == 0 || n >= sizeof(dir)) return -1;
  for (i = 0; i < 2; i++) {
    DWORD attr;
    int len = snprintf(path, cap, "%s\\Fonts\\%s", dir, k_files[which][i]);
    if (len < 0 || (size_t)len >= cap) return -1;
    attr = GetFileAttributesA(path);
    if (attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY)) return 0;
  }
  return -1;
}

#else
#include <dlfcn.h>

/* The few fontconfig calls used, loaded at run time. */
typedef struct fc_api {
  void *lib;
  void *(*init)(void);
  void *(*pattern_create)(void);
  int (*add_string)(void *, const char *, const unsigned char *);
  int (*add_integer)(void *, const char *, int);
  int (*substitute)(void *, void *, int);
  void (*default_substitute)(void *);
  void *(*match)(void *, void *, int *);
  int (*get_string)(void *, const char *, int, unsigned char **);
  int (*get_integer)(void *, const char *, int, int *);
  void (*pattern_destroy)(void *);
} fc_api;

static int fc_load(fc_api *fc) {
  memset(fc, 0, sizeof(*fc));
  fc->lib = dlopen("libfontconfig.so.1", RTLD_NOW | RTLD_LOCAL);
  if (!fc->lib) return -1;
#define FC_SYM(field, name) *(void **)(&fc->field) = dlsym(fc->lib, name)
  FC_SYM(init, "FcInitLoadConfigAndFonts");
  FC_SYM(pattern_create, "FcPatternCreate");
  FC_SYM(add_string, "FcPatternAddString");
  FC_SYM(add_integer, "FcPatternAddInteger");
  FC_SYM(substitute, "FcConfigSubstitute");
  FC_SYM(default_substitute, "FcDefaultSubstitute");
  FC_SYM(match, "FcFontMatch");
  FC_SYM(get_string, "FcPatternGetString");
  FC_SYM(get_integer, "FcPatternGetInteger");
  FC_SYM(pattern_destroy, "FcPatternDestroy");
#undef FC_SYM
  if (!fc->init || !fc->pattern_create || !fc->add_string || !fc->add_integer ||
      !fc->substitute || !fc->default_substitute || !fc->match || !fc->get_string ||
      !fc->get_integer || !fc->pattern_destroy) {
    (void)dlclose(fc->lib);
    fc->lib = NULL;
    return -1;
  }
  return 0;
}

/* A family name from a font setting: "'Cantarell 11'" (GNOME) or
 * "Noto Sans,10,-1,5,..." (KDE). Returns 0 if one was found. */
static int family_of(const char *setting, char *out, size_t cap) {
  size_t n = 0;
  const char *s = setting;
  while (*s == ' ' || *s == '\'' || *s == '"') s++;
  while (s[n] && s[n] != ',' && s[n] != '\'' && s[n] != '"' && s[n] != '\n' && n + 1 < cap) {
    out[n] = s[n];
    n++;
  }
  out[n] = '\0';
  /* GNOME ends the name with the size: drop a trailing number. */
  if (strchr(setting, ',') == NULL) {
    while (n > 0 && ((out[n - 1] >= '0' && out[n - 1] <= '9') || out[n - 1] == '.')) out[--n] = '\0';
  }
  while (n > 0 && out[n - 1] == ' ') out[--n] = '\0';
  return n > 0 ? 0 : -1;
}

static int gnome_font(int mono, char *out, size_t cap) {
  char buf[256];
  size_t n;
  FILE *p;
  /* NOLINTNEXTLINE(cert-env33-c): a fixed gsettings query */
  p = popen(mono ? "gsettings get org.gnome.desktop.interface monospace-font-name 2>/dev/null"
                 : "gsettings get org.gnome.desktop.interface font-name 2>/dev/null",
            "r");
  if (!p) return -1;
  n = fread(buf, 1, sizeof(buf) - 1, p);
  (void)pclose(p);
  buf[n] = '\0';
  if (n == 0 || buf[0] != '\'') return -1;
  return family_of(buf, out, cap);
}

static int kde_font(int mono, char *out, size_t cap) {
  char path[1024], line[512];
  const char *home = getenv("HOME"), *xdg = getenv("XDG_CONFIG_HOME");
  const char *key = mono ? "fixed=" : "font=";
  size_t klen = strlen(key);
  int in_general = 0, rc = -1;
  FILE *f;
  if (xdg && xdg[0]) (void)snprintf(path, sizeof(path), "%s/kdeglobals", xdg);
  else if (home && home[0]) (void)snprintf(path, sizeof(path), "%s/.config/kdeglobals", home);
  else return -1;
  f = fopen(path, "r");
  if (!f) return -1;
  while (fgets(line, sizeof(line), f)) {
    if (line[0] == '[') in_general = strncmp(line, "[General]", 9) == 0;
    else if (in_general && strncmp(line, key, klen) == 0) rc = family_of(line + klen, out, cap);
  }
  (void)fclose(f);
  return rc;
}

int vt_sysfont_find(int which, char *path, size_t cap, int *index) {
  static const int k_weight[3] = {80, 180, 80}; /* FC_WEIGHT_REGULAR, _SEMIBOLD */
  char family[128];
  fc_api fc;
  void *config, *pat, *found;
  unsigned char *file = NULL;
  int result = 0, rc = -1;
  *index = 0;
  if (which < 0 || which > 2) return -1;
  if (kde_font(which == 2, family, sizeof(family)) != 0 &&
      gnome_font(which == 2, family, sizeof(family)) != 0)
    (void)snprintf(family, sizeof(family), "%s", which == 2 ? "monospace" : "sans-serif");
  if (fc_load(&fc) != 0) return -1;
  /* fontconfig's configuration is loaded once and kept for the process,
   * as fontconfig itself keeps its caches. */
  {
    static void *s_config;
    if (!s_config) s_config = fc.init();
    config = s_config;
  }
  pat = config ? fc.pattern_create() : NULL;
  if (pat) {
    (void)fc.add_string(pat, "family", (const unsigned char *)family);
    (void)fc.add_integer(pat, "weight", k_weight[which]);
    (void)fc.substitute(config, pat, 0 /* FcMatchPattern */);
    fc.default_substitute(pat);
    found = fc.match(config, pat, &result);
    if (found) {
      if (fc.get_string(found, "file", 0, &file) == 0 && file &&
          (size_t)snprintf(path, cap, "%s", (const char *)file) < cap) {
        int idx = 0;
        if (fc.get_integer(found, "index", 0, &idx) == 0) *index = idx;
        rc = 0;
      }
      fc.pattern_destroy(found);
    }
    fc.pattern_destroy(pat);
  }
  /* fontconfig stays loaded: unloading a library that keeps process-wide
   * state is not safe. */
  return rc;
}
#endif
