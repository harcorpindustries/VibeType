/* Layout-aware typing on Linux: see xkb_map.h. */
#define _GNU_SOURCE

#include "xkb_map.h"

#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "keymap.h"
#include "vibetype/keys.h"

/* ---- the parts of libxkbcommon we use ----------------------------------- */

struct xkb_context;
struct xkb_keymap;
struct vt_xkb_rule_names {
  const char *rules, *model, *layout, *variant, *options;
};

typedef struct xkb_context *(*fn_context_new)(int flags);
typedef void (*fn_context_unref)(struct xkb_context *);
typedef struct xkb_keymap *(*fn_keymap_new_from_names)(struct xkb_context *,
                                                       const struct vt_xkb_rule_names *, int);
typedef void (*fn_keymap_unref)(struct xkb_keymap *);
typedef uint32_t (*fn_num_levels_for_key)(struct xkb_keymap *, uint32_t key, uint32_t layout);
typedef int (*fn_key_get_syms_by_level)(struct xkb_keymap *, uint32_t key, uint32_t layout,
                                        uint32_t level, const uint32_t **syms);
typedef size_t (*fn_key_get_mods_for_level)(struct xkb_keymap *, uint32_t key, uint32_t layout,
                                            uint32_t level, uint32_t *masks, size_t n);
typedef uint32_t (*fn_mod_get_index)(struct xkb_keymap *, const char *name);
typedef uint32_t (*fn_keysym_to_utf32)(uint32_t sym);

#define XKB_MOD_INVALID 0xffffffffu
#define XKB_KEY_ISO_Level3_Shift 0xfe03u

/* ---- the table ------------------------------------------------------------ */

#define DIRECT 0x3000u /* code points below this live in a flat array */
#define EXTRA_MAX 128

enum { M_GRAVE, M_ACUTE, M_CIRC, M_TILDE, M_DIAER, M_RING, M_CARON, M_CEDILLA, M_COUNT };
static const uint32_t k_dead_sym[M_COUNT] = {0xfe50, 0xfe51, 0xfe52, 0xfe53,
                                             0xfe57, 0xfe58, 0xfe5a, 0xfe5b};

struct vt_xkb_map {
  vt_stroke direct[DIRECT];
  uint8_t rank[DIRECT]; /* 0 = none, lower is better (fewer modifiers) */
  struct {
    uint32_t cp;
    vt_stroke s;
    uint8_t rank;
  } extra[EXTRA_MAX];
  int n_extra;
  vt_stroke dead[M_COUNT];
  uint8_t dead_rank[M_COUNT];
  uint8_t altgr;
};

static void put(vt_xkb_map *m, uint32_t cp, vt_stroke s, uint8_t rank) {
  int i;
  if (cp < DIRECT) {
    if (!m->rank[cp] || rank < m->rank[cp]) {
      m->direct[cp] = s;
      m->rank[cp] = rank;
    }
    return;
  }
  for (i = 0; i < m->n_extra; i++) {
    if (m->extra[i].cp == cp) {
      if (rank < m->extra[i].rank) {
        m->extra[i].s = s;
        m->extra[i].rank = rank;
      }
      return;
    }
  }
  if (m->n_extra < EXTRA_MAX) {
    m->extra[m->n_extra].cp = cp;
    m->extra[m->n_extra].s = s;
    m->extra[m->n_extra].rank = rank;
    m->n_extra++;
  }
}

static int get(const vt_xkb_map *m, uint32_t cp, vt_stroke *s) {
  int i;
  if (cp < DIRECT) {
    if (!m->rank[cp]) return 0;
    *s = m->direct[cp];
    return 1;
  }
  for (i = 0; i < m->n_extra; i++) {
    if (m->extra[i].cp == cp) {
      *s = m->extra[i].s;
      return 1;
    }
  }
  return 0;
}

static int is_keypad(uint8_t hid) { return hid >= VT_KEY_NUMLOCK && hid <= VT_KEY_KP_PERIOD; }

static int popcount8(unsigned v) {
  int n = 0;
  for (; v; v &= v - 1) n++;
  return n;
}

int vt_xkb_map_load(vt_xkb_map **out, const char *layout, const char *variant, char *err,
                    size_t errlen) {
  static void *lib;
  fn_context_new context_new;
  fn_context_unref context_unref;
  fn_keymap_new_from_names keymap_new;
  fn_keymap_unref keymap_unref;
  fn_num_levels_for_key num_levels;
  fn_key_get_syms_by_level get_syms;
  fn_key_get_mods_for_level get_mods; /* libxkbcommon >= 1.0, optional */
  fn_mod_get_index mod_index;
  fn_keysym_to_utf32 to_utf32;
  struct xkb_context *ctx;
  struct xkb_keymap *km;
  struct vt_xkb_rule_names names;
  uint32_t shift_bit = 0, l3_bit = 0, idx;
  vt_xkb_map *m;
  uint16_t code;

  *out = NULL;
  if (!lib) lib = dlopen("libxkbcommon.so.0", RTLD_NOW | RTLD_LOCAL);
  if (!lib) {
    (void)snprintf(err, errlen, "libxkbcommon is not installed");
    return -1;
  }
  *(void **)(&context_new) = dlsym(lib, "xkb_context_new");
  *(void **)(&context_unref) = dlsym(lib, "xkb_context_unref");
  *(void **)(&keymap_new) = dlsym(lib, "xkb_keymap_new_from_names");
  *(void **)(&keymap_unref) = dlsym(lib, "xkb_keymap_unref");
  *(void **)(&num_levels) = dlsym(lib, "xkb_keymap_num_levels_for_key");
  *(void **)(&get_syms) = dlsym(lib, "xkb_keymap_key_get_syms_by_level");
  *(void **)(&get_mods) = dlsym(lib, "xkb_keymap_key_get_mods_for_level");
  *(void **)(&mod_index) = dlsym(lib, "xkb_keymap_mod_get_index");
  *(void **)(&to_utf32) = dlsym(lib, "xkb_keysym_to_utf32");
  if (!context_new || !context_unref || !keymap_new || !keymap_unref || !num_levels ||
      !get_syms || !mod_index || !to_utf32) {
    (void)snprintf(err, errlen, "libxkbcommon is too old");
    return -1;
  }
  ctx = context_new(0);
  if (!ctx) {
    (void)snprintf(err, errlen, "cannot start libxkbcommon");
    return -1;
  }
  memset(&names, 0, sizeof(names));
  names.rules = "evdev";
  names.layout = layout;
  names.variant = (variant && variant[0]) ? variant : NULL;
  km = keymap_new(ctx, &names, 0);
  if (!km) {
    context_unref(ctx);
    (void)snprintf(err, errlen, "unknown keyboard layout '%.60s%s%.60s%s'", layout,
             names.variant ? "(" : "", names.variant ? names.variant : "",
             names.variant ? ")" : "");
    return -1;
  }
  m = (vt_xkb_map *)calloc(1, sizeof(*m));
  if (!m) {
    keymap_unref(km);
    context_unref(ctx);
    (void)snprintf(err, errlen, "out of memory");
    return -1;
  }
  idx = mod_index(km, "Shift");
  if (idx != XKB_MOD_INVALID && idx < 32) shift_bit = 1u << idx;
  idx = mod_index(km, "Mod5"); /* where AltGr (Level3) lives */
  if (idx != XKB_MOD_INVALID && idx < 32) l3_bit |= 1u << idx;
  idx = mod_index(km, "LevelThree");
  if (idx != XKB_MOD_INVALID && idx < 32) l3_bit |= 1u << idx;

  /* Which key is AltGr: the one whose first symbol is ISO_Level3_Shift. */
  for (code = 1; code < 256; code++) {
    const uint32_t *syms = NULL;
    uint8_t hid = vt_linux_to_hid(code);
    if (!hid) continue;
    if (get_syms(km, code + 8u, 0, 0, &syms) >= 1 && syms[0] == XKB_KEY_ISO_Level3_Shift) {
      if (!m->altgr || code == 100 /* KEY_RIGHTALT */) m->altgr = hid;
    }
  }

  for (code = 1; code < 256; code++) {
    uint8_t hid = vt_linux_to_hid(code);
    uint32_t lv, nl;
    if (!hid || is_keypad(hid)) continue;
    nl = num_levels(km, code + 8u, 0);
    for (lv = 0; lv < nl && lv < 8; lv++) {
      const uint32_t *syms = NULL;
      uint8_t mods = 0;
      vt_stroke s;
      int k;
      if (get_syms(km, code + 8u, 0, lv, &syms) != 1) continue;
      if (lv > 0) {
        if (get_mods) {
          uint32_t masks[8];
          size_t n = get_mods(km, code + 8u, 0, lv, masks, 8), j;
          int best = -1;
          for (j = 0; j < n && j < 8; j++) {
            uint8_t mm = 0;
            if (masks[j] & ~(shift_bit | l3_bit)) continue; /* needs Ctrl, Lock... */
            if (masks[j] & shift_bit) mm |= VT_STROKE_SHIFT;
            if (masks[j] & l3_bit) mm |= VT_STROKE_ALTGR;
            if (best < 0 || popcount8(mm) < popcount8((unsigned)best)) best = mm;
          }
          if (best < 0) continue;
          mods = (uint8_t)best;
        } else {
          /* Usual convention: Shift, AltGr, Shift+AltGr. */
          if (lv == 1) mods = VT_STROKE_SHIFT;
          else if (lv == 2) mods = VT_STROKE_ALTGR;
          else if (lv == 3) mods = VT_STROKE_SHIFT | VT_STROKE_ALTGR;
          else continue;
        }
        if (mods == 0) continue;
      }
      if ((mods & VT_STROKE_ALTGR) && !m->altgr) continue;
      s.key = hid;
      s.mods = mods;
      for (k = 0; k < M_COUNT; k++) {
        if (syms[0] == k_dead_sym[k] &&
            (!m->dead_rank[k] || 1 + popcount8(mods) < m->dead_rank[k])) {
          m->dead[k] = s;
          m->dead_rank[k] = (uint8_t)(1 + popcount8(mods));
        }
      }
      {
        uint32_t cp = to_utf32(syms[0]);
        if (cp >= 0x20 && cp != 0x7f) put(m, cp, s, (uint8_t)(1 + popcount8(mods)));
      }
    }
  }
  keymap_unref(km);
  context_unref(ctx);
  if (!m->rank[' ']) {
    free(m);
    (void)snprintf(err, errlen, "layout '%.60s' has no keys we can type with", layout);
    return -1;
  }
  *out = m;
  return 0;
}

void vt_xkb_map_free(vt_xkb_map *m) { free(m); }

uint8_t vt_xkb_map_altgr(const vt_xkb_map *m) { return m ? m->altgr : 0; }

/* Latin-1 letters that a dead key can build: base letter and accent. */
static const char k_l1_base[] = "AAAAAA_CEEEEIIII_NOOOOO__UUUUY";
static const char k_l1_mark[] = "GACTDR_SGACDGACD_TGACTD__GACDA";
static const struct {
  uint16_t cp;
  char base;
} k_caron[] = {{0x160, 'S'}, {0x161, 's'}, {0x17D, 'Z'}, {0x17E, 'z'}, {0x10C, 'C'},
               {0x10D, 'c'}, {0x158, 'R'}, {0x159, 'r'}, {0x11A, 'E'}, {0x11B, 'e'}};

static int mark_index(char c) {
  switch (c) {
    case 'G': return M_GRAVE;
    case 'A': return M_ACUTE;
    case 'C': return M_CIRC;
    case 'T': return M_TILDE;
    case 'D': return M_DIAER;
    case 'R': return M_RING;
    case 'S': return M_CEDILLA;
    default: return -1;
  }
}

/* Splits an accented letter into base letter + accent, if we know it. */
static int decompose(uint32_t cp, uint32_t *base, int *mark) {
  size_t i;
  if (cp >= 0xC0 && cp <= 0xDD) {
    i = cp - 0xC0;
    if (k_l1_base[i] == '_') return 0;
    *base = (uint32_t)k_l1_base[i];
    *mark = mark_index(k_l1_mark[i]);
    return *mark >= 0;
  }
  if (cp >= 0xE0 && cp <= 0xFD) {
    i = cp - 0xE0;
    if (k_l1_base[i] == '_') return 0;
    *base = (uint32_t)k_l1_base[i] + 32u;
    *mark = mark_index(k_l1_mark[i]);
    return *mark >= 0;
  }
  if (cp == 0xFF) {
    *base = 'y';
    *mark = M_DIAER;
    return 1;
  }
  for (i = 0; i < sizeof(k_caron) / sizeof(k_caron[0]); i++) {
    if (k_caron[i].cp == cp) {
      *base = (uint32_t)k_caron[i].base;
      *mark = M_CARON;
      return 1;
    }
  }
  return 0;
}

/* Characters that, when not on a key of their own, are a dead key + space. */
static int spacing_mark(uint32_t cp) {
  switch (cp) {
    case '`': return M_GRAVE;
    case 0xB4: case '\'': return M_ACUTE;
    case '^': return M_CIRC;
    case '~': return M_TILDE;
    case 0xA8: case '"': return M_DIAER;
    case 0xB8: return M_CEDILLA;
    default: return -1;
  }
}

int vt_xkb_map_lookup(const vt_xkb_map *m, uint32_t cp, vt_stroke out[2]) {
  uint32_t base;
  int mark;
  if (!m) return 0;
  if (get(m, cp, &out[0])) return 1;
  if (decompose(cp, &base, &mark) && m->dead_rank[mark] && get(m, base, &out[1])) {
    out[0] = m->dead[mark];
    return 2;
  }
  mark = spacing_mark(cp);
  if (mark >= 0 && m->dead_rank[mark] && get(m, ' ', &out[1])) {
    out[0] = m->dead[mark];
    return 2;
  }
  return 0;
}

/* ---- finding the layout ----------------------------------------------- */

void vt_xkb_split(const char *spec, char *layout, size_t lcap, char *variant, size_t vcap) {
  size_t i = 0, j = 0;
  layout[0] = variant[0] = '\0';
  while (*spec == ' ') spec++;
  while (spec[i] && spec[i] != ',' && spec[i] != '(' && spec[i] != '+' && spec[i] != ':' &&
         spec[i] != ' ' && i + 1 < lcap) {
    layout[i] = spec[i];
    i++;
  }
  layout[i] = '\0';
  while (spec[i] && spec[i] != ',' && spec[i] != '(' && spec[i] != '+' && spec[i] != ':') i++;
  if (spec[i] == '(' || spec[i] == '+' || spec[i] == ':') {
    i++;
    while (spec[i] && spec[i] != ')' && spec[i] != ',' && spec[i] != ' ' && j + 1 < vcap)
      variant[j++] = spec[i++];
    variant[j] = '\0';
  }
}

static void trim(char *s) {
  size_t n = strlen(s);
  while (n && (s[n - 1] == '\n' || s[n - 1] == '\r' || s[n - 1] == ' ' || s[n - 1] == '"'))
    s[--n] = '\0';
}

/* KEY=value or KEY="value" from a shell-style file. */
static int shell_var(const char *path, const char *key, char *out, size_t cap) {
  FILE *f = fopen(path, "r");
  char line[512];
  size_t kl = strlen(key);
  int found = 0;
  if (!f) return 0;
  while (fgets(line, sizeof(line), f)) {
    char *v = line;
    while (*v == ' ' || *v == '\t') v++;
    if (strncmp(v, key, kl) == 0 && v[kl] == '=') {
      v += kl + 1;
      if (*v == '"' || *v == '\'') v++;
      (void)snprintf(out, cap, "%s", v);
      trim(out);
      if (out[0] && out[strlen(out) - 1] == '\'') out[strlen(out) - 1] = '\0';
      found = out[0] != '\0';
      break;
    }
  }
  (void)fclose(f);
  return found;
}

/* Option "XkbLayout" "de" from an X11 config file. */
static int xorg_option(const char *path, const char *opt, char *out, size_t cap) {
  FILE *f = fopen(path, "r");
  char line[512];
  int found = 0;
  if (!f) return 0;
  while (fgets(line, sizeof(line), f)) {
    char *p = strstr(line, opt), *hash = strchr(line, '#');
    if (!p || (hash && hash < p)) continue;
    p = strchr(p + strlen(opt), '"');
    if (!p) continue;
    p++;
    {
      char *e = strchr(p, '"');
      if (!e) continue;
      *e = '\0';
    }
    (void)snprintf(out, cap, "%s", p);
    found = out[0] != '\0';
    break;
  }
  (void)fclose(f);
  return found;
}

/* [Layout] LayoutList=de,us / VariantList=nodeadkeys, in KDE's kxkbrc. */
static int kde_layout(char *layout, size_t lcap, char *variant, size_t vcap) {
  char path[600], line[512], list[256] = "", vlist[256] = "";
  const char *home = getenv("HOME"), *xdg = getenv("XDG_CONFIG_HOME");
  FILE *f;
  int in_layout = 0, use = 1;
  if (xdg && xdg[0]) (void)snprintf(path, sizeof(path), "%s/kxkbrc", xdg);
  else if (home) (void)snprintf(path, sizeof(path), "%s/.config/kxkbrc", home);
  else return 0;
  f = fopen(path, "r");
  if (!f) return 0;
  while (fgets(line, sizeof(line), f)) {
    trim(line);
    if (line[0] == '[') {
      in_layout = strcmp(line, "[Layout]") == 0;
      continue;
    }
    if (!in_layout) continue;
    if (!strncmp(line, "LayoutList=", 11)) (void)snprintf(list, sizeof(list), "%.250s", line + 11);
    else if (!strncmp(line, "VariantList=", 12)) (void)snprintf(vlist, sizeof(vlist), "%.250s", line + 12);
    else if (!strcmp(line, "Use=false")) use = 0;
  }
  (void)fclose(f);
  if (!use || !list[0]) return 0;
  {
    char dummy[8];
    vt_xkb_split(list, layout, lcap, dummy, sizeof(dummy));
  }
  {
    size_t i = 0;
    while (vlist[i] && vlist[i] != ',' && i + 1 < vcap) {
      variant[i] = vlist[i];
      i++;
    }
    variant[i] = '\0';
  }
  return layout[0] != '\0';
}

/* GNOME keeps the input sources in dconf; the most recently used comes
 * first in mru-sources, e.g. [('xkb', 'de+nodeadkeys'), ('ibus', 'anthy')]. */
static int gnome_layout(char *layout, size_t lcap, char *variant, size_t vcap) {
  static const char *keys[] = {"mru-sources", "sources"};
  size_t k;
  for (k = 0; k < 2; k++) {
    char cmd[200], buf[1024];
    FILE *p;
    size_t n;
    char *q;
    (void)snprintf(cmd, sizeof(cmd),
             "gsettings get org.gnome.desktop.input-sources %s 2>/dev/null", keys[k]);
    /* NOLINTNEXTLINE(cert-env33-c): a fixed gsettings query */
    p = popen(cmd, "r");
    if (!p) return 0;
    n = fread(buf, 1, sizeof(buf) - 1, p);
    pclose(p);
    buf[n] = '\0';
    q = strstr(buf, "('xkb', '");
    if (!q) continue;
    q += 9;
    {
      char *e = strchr(q, '\'');
      if (!e) continue;
      *e = '\0';
    }
    vt_xkb_split(q, layout, lcap, variant, vcap);
    if (layout[0]) return 1;
  }
  return 0;
}

int vt_linux_detect_layout(const char *setting, char *layout, size_t lcap, char *variant,
                           size_t vcap, char *source, size_t scap) {
  char buf[256];
  const char *env;
  layout[0] = variant[0] = '\0';
  if (setting && setting[0] && strcmp(setting, "auto") != 0) {
    vt_xkb_split(setting, layout, lcap, variant, vcap);
    (void)snprintf(source, scap, "setting");
    if (layout[0]) return 0;
  }
  env = getenv("XKB_DEFAULT_LAYOUT");
  if (env && env[0]) {
    vt_xkb_split(env, layout, lcap, variant, vcap);
    env = getenv("XKB_DEFAULT_VARIANT");
    if (env && env[0] && !variant[0]) {
      char dummy[64];
      vt_xkb_split(env, variant, vcap, dummy, sizeof(dummy));
    }
    (void)snprintf(source, scap, "XKB_DEFAULT_LAYOUT");
    if (layout[0]) return 0;
  }
  if (kde_layout(layout, lcap, variant, vcap)) {
    (void)snprintf(source, scap, "KDE");
    return 0;
  }
  if (gnome_layout(layout, lcap, variant, vcap)) {
    (void)snprintf(source, scap, "GNOME");
    return 0;
  }
  if (shell_var("/etc/default/keyboard", "XKBLAYOUT", buf, sizeof(buf))) {
    char v[128] = "";
    vt_xkb_split(buf, layout, lcap, variant, vcap);
    if (shell_var("/etc/default/keyboard", "XKBVARIANT", v, sizeof(v))) {
      char dummy[64];
      vt_xkb_split(v, variant, vcap, dummy, sizeof(dummy));
    }
    (void)snprintf(source, scap, "/etc/default/keyboard");
    if (layout[0]) return 0;
  }
  if (shell_var("/etc/vconsole.conf", "XKBLAYOUT", buf, sizeof(buf))) {
    char v[128] = "";
    vt_xkb_split(buf, layout, lcap, variant, vcap);
    if (shell_var("/etc/vconsole.conf", "XKBVARIANT", v, sizeof(v))) {
      char dummy[64];
      vt_xkb_split(v, variant, vcap, dummy, sizeof(dummy));
    }
    (void)snprintf(source, scap, "/etc/vconsole.conf");
    if (layout[0]) return 0;
  }
  if (xorg_option("/etc/X11/xorg.conf.d/00-keyboard.conf", "XkbLayout", buf, sizeof(buf))) {
    char v[128] = "";
    vt_xkb_split(buf, layout, lcap, variant, vcap);
    if (xorg_option("/etc/X11/xorg.conf.d/00-keyboard.conf", "XkbVariant", v, sizeof(v))) {
      char dummy[64];
      vt_xkb_split(v, variant, vcap, dummy, sizeof(dummy));
    }
    (void)snprintf(source, scap, "X11 config");
    if (layout[0]) return 0;
  }
  (void)snprintf(layout, lcap, "us");
  variant[0] = '\0';
  (void)snprintf(source, scap, "default");
  return -1;
}

static uint64_t file_stamp(const char *path) {
  struct stat st;
  if (stat(path, &st) != 0) return 0;
  return (uint64_t)st.st_mtime * 1000003u + (uint64_t)st.st_size;
}

uint64_t vt_linux_layout_stamp(void) {
  char path[600];
  const char *home = getenv("HOME"), *xdg = getenv("XDG_CONFIG_HOME");
  uint64_t s = file_stamp("/etc/default/keyboard") * 3u + file_stamp("/etc/vconsole.conf") * 5u +
               file_stamp("/etc/X11/xorg.conf.d/00-keyboard.conf") * 7u;
  if (xdg && xdg[0]) (void)snprintf(path, sizeof(path), "%s", xdg);
  else if (home) (void)snprintf(path, sizeof(path), "%s/.config", home);
  else return s;
  {
    size_t n = strlen(path);
    (void)snprintf(path + n, sizeof(path) - n, "/kxkbrc");
    s += file_stamp(path) * 11u;
    (void)snprintf(path + n, sizeof(path) - n, "/dconf/user");
    s += file_stamp(path) * 13u; /* GNOME: changes when you switch layout */
  }
  return s;
}
