/* Tray icon on Linux: a StatusNotifierItem with a com.canonical.dbusmenu
 * menu, the D-Bus protocol that KDE, XFCE, LXQt, Cinnamon, MATE, sway
 * bars and GNOME (with the AppIndicator extension) all show.
 *
 * libdbus is loaded at run time. Everything runs on a thread of its own
 * with a private connection, so the input thread never waits on D-Bus; the
 * callbacks are called from that thread. */
#define _GNU_SOURCE

#include <dlfcn.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "tray.h"

#include "sys.h"
#include "vibetype/version.h"

#define SNI_PATH "/StatusNotifierItem"
#define MENU_PATH "/MenuBar"
#define SNI_IFACE "org.kde.StatusNotifierItem"
#define MENU_IFACE "com.canonical.dbusmenu"
#define PROPS_IFACE "org.freedesktop.DBus.Properties"
#define WATCHER "org.kde.StatusNotifierWatcher"

enum { ID_ROOT = 0, ID_OPEN = 1, ID_SEP = 3, ID_QUIT = 4, ID_STATE = 5, ID_SOUND = 6 };

/* ---- the parts of libdbus we use ----------------------------------------- */

typedef struct vt_dbus_error {
  const char *name;
  const char *message;
  unsigned int dummy1 : 1, dummy2 : 1, dummy3 : 1, dummy4 : 1, dummy5 : 1;
  void *padding1;
} vt_dbus_error;

typedef struct vt_dbus_iter {
  void *space[24]; /* larger than DBusMessageIter */
} vt_dbus_iter;

typedef struct DBusConnection DBusConnection;
typedef struct DBusMessage DBusMessage;

static struct {
  unsigned (*threads_init_default)(void);
  void (*error_init)(vt_dbus_error *);
  void (*error_free)(vt_dbus_error *);
  unsigned (*error_is_set)(const vt_dbus_error *);
  DBusConnection *(*bus_get_private)(int type, vt_dbus_error *);
  void (*set_exit_on_disconnect)(DBusConnection *, unsigned);
  int (*request_name)(DBusConnection *, const char *, unsigned flags, vt_dbus_error *);
  void (*add_match)(DBusConnection *, const char *rule, vt_dbus_error *);
  unsigned (*read_write)(DBusConnection *, int timeout_ms);
  DBusMessage *(*pop_message)(DBusConnection *);
  unsigned (*send)(DBusConnection *, DBusMessage *, uint32_t *serial);
  void (*flush)(DBusConnection *);
  void (*close)(DBusConnection *);
  void (*conn_unref)(DBusConnection *);
  int (*msg_type)(DBusMessage *);
  unsigned (*is_method_call)(DBusMessage *, const char *iface, const char *method);
  unsigned (*is_signal)(DBusMessage *, const char *iface, const char *name);
  const char *(*get_path)(DBusMessage *);
  DBusMessage *(*new_method_return)(DBusMessage *);
  DBusMessage *(*new_error)(DBusMessage *, const char *name, const char *text);
  DBusMessage *(*new_signal)(const char *path, const char *iface, const char *name);
  DBusMessage *(*new_method_call)(const char *, const char *, const char *, const char *);
  void (*msg_unref)(DBusMessage *);
  void (*iter_init_append)(DBusMessage *, vt_dbus_iter *);
  unsigned (*append_basic)(vt_dbus_iter *, int type, const void *value);
  unsigned (*open_container)(vt_dbus_iter *, int type, const char *sig, vt_dbus_iter *sub);
  unsigned (*close_container)(vt_dbus_iter *, vt_dbus_iter *sub);
  unsigned (*append_fixed_array)(vt_dbus_iter *, int type, const void *value, int n);
  unsigned (*iter_init)(DBusMessage *, vt_dbus_iter *);
  int (*arg_type)(vt_dbus_iter *);
  void (*get_basic)(vt_dbus_iter *, void *value);
  unsigned (*iter_next)(vt_dbus_iter *);
} D;

#define SYM(field, name) *(void **)(&D.field) = dlsym(lib, name)

static int load_dbus(void) {
  void *lib = dlopen("libdbus-1.so.3", RTLD_NOW | RTLD_LOCAL);
  void **f;
  size_t i;
  if (!lib) return -1;
  SYM(threads_init_default, "dbus_threads_init_default");
  SYM(error_init, "dbus_error_init");
  SYM(error_free, "dbus_error_free");
  SYM(error_is_set, "dbus_error_is_set");
  SYM(bus_get_private, "dbus_bus_get_private");
  SYM(set_exit_on_disconnect, "dbus_connection_set_exit_on_disconnect");
  SYM(request_name, "dbus_bus_request_name");
  SYM(add_match, "dbus_bus_add_match");
  SYM(read_write, "dbus_connection_read_write");
  SYM(pop_message, "dbus_connection_pop_message");
  SYM(send, "dbus_connection_send");
  SYM(flush, "dbus_connection_flush");
  SYM(close, "dbus_connection_close");
  SYM(conn_unref, "dbus_connection_unref");
  SYM(msg_type, "dbus_message_get_type");
  SYM(is_method_call, "dbus_message_is_method_call");
  SYM(is_signal, "dbus_message_is_signal");
  SYM(get_path, "dbus_message_get_path");
  SYM(new_method_return, "dbus_message_new_method_return");
  SYM(new_error, "dbus_message_new_error");
  SYM(new_signal, "dbus_message_new_signal");
  SYM(new_method_call, "dbus_message_new_method_call");
  SYM(msg_unref, "dbus_message_unref");
  SYM(iter_init_append, "dbus_message_iter_init_append");
  SYM(append_basic, "dbus_message_iter_append_basic");
  SYM(open_container, "dbus_message_iter_open_container");
  SYM(close_container, "dbus_message_iter_close_container");
  SYM(append_fixed_array, "dbus_message_iter_append_fixed_array");
  SYM(iter_init, "dbus_message_iter_init");
  SYM(arg_type, "dbus_message_iter_get_arg_type");
  SYM(get_basic, "dbus_message_iter_get_basic");
  SYM(iter_next, "dbus_message_iter_next");
  f = (void **)&D;
  for (i = 0; i < sizeof(D) / sizeof(void *); i++)
    if (!f[i]) return -1;
  return 0;
}

/* ---- state ------------------------------------------------------------------ */

static vt_tray_callbacks g_cb;
static pthread_t g_thread;
static pthread_mutex_t g_mu = PTHREAD_MUTEX_INITIALIZER;
static int g_state = 0, g_shown_state = -1, g_quit, g_running, g_sound;
static DBusConnection *g_conn;
static char g_name[96];
static uint32_t g_revision = 1;

static int current_state(void) {
  int s;
  pthread_mutex_lock(&g_mu);
  s = g_state;
  pthread_mutex_unlock(&g_mu);
  return s;
}

static int current_sound(void) {
  int s;
  pthread_mutex_lock(&g_mu);
  s = g_sound;
  pthread_mutex_unlock(&g_mu);
  return s;
}

static const char *state_text(int s) {
  return s == 2 ? "Waiting for keyboard access" : s == 1 ? "Chords off here" : "Running";
}

/* ---- writing values ---------------------------------------------------------- */

static void put_str(vt_dbus_iter *it, const char *s) { D.append_basic(it, 's', &s); }

static void put_variant_str(vt_dbus_iter *it, const char *s) {
  vt_dbus_iter v;
  D.open_container(it, 'v', "s", &v);
  put_str(&v, s);
  D.close_container(it, &v);
}

static void put_variant_bool(vt_dbus_iter *it, int b) {
  vt_dbus_iter v;
  uint32_t x = b ? 1u : 0u;
  D.open_container(it, 'v', "b", &v);
  D.append_basic(&v, 'b', &x);
  D.close_container(it, &v);
}

static void dict_str(vt_dbus_iter *dict, const char *k, const char *v) {
  vt_dbus_iter e;
  D.open_container(dict, 'e', NULL, &e);
  put_str(&e, k);
  put_variant_str(&e, v);
  D.close_container(dict, &e);
}

static void dict_bool(vt_dbus_iter *dict, const char *k, int b) {
  vt_dbus_iter e;
  D.open_container(dict, 'e', NULL, &e);
  put_str(&e, k);
  put_variant_bool(&e, b);
  D.close_container(dict, &e);
}

/* dbusmenu "toggle-state" is an int32 (1 = ticked). */
static void dict_int(vt_dbus_iter *dict, const char *k, int i) {
  vt_dbus_iter e, v;
  int32_t x = i;
  D.open_container(dict, 'e', NULL, &e);
  put_str(&e, k);
  D.open_container(&e, 'v', "i", &v);
  D.append_basic(&v, 'i', &x);
  D.close_container(&e, &v);
  D.close_container(dict, &e);
}

/* The VibeType mark (the same as on Windows): a rounded square in the
 * accent colour with a white V, as big-endian ARGB. */
static void put_pixmap(vt_dbus_iter *it, int state) {
  static const int sizes[] = {22, 44};
  uint8_t px[44 * 44 * 4];
  uint8_t r = 124, g = 108, b = 255;
  vt_dbus_iter arr, st;
  size_t k;
  if (state == 1) {
    r = g = 110;
    b = 120;
  } else if (state == 2) {
    r = 245;
    g = 170;
    b = 40;
  }
  D.open_container(it, 'a', "(iiay)", &arr);
  for (k = 0; k < 2; k++) {
    int S = sizes[k], x, y;
    int32_t w = S, h = S;
    const uint8_t *pp = px;
    vt_dbus_iter bytes;
    for (y = 0; y < S; y++) {
      for (x = 0; x < S; x++) {
        /* in a 32x32 design space */
        float fx = ((float)x + 0.5f) * 32.0f / (float)S, fy = ((float)y + 0.5f) * 32.0f / (float)S;
        float dx = fx < 8 ? 8 - fx : (fx > 24 ? fx - 24 : 0);
        float dy = fy < 8 ? 8 - fy : (fy > 24 ? fy - 24 : 0);
        int inside = dx * dx + dy * dy <= 36.0f && fx >= 2 && fy >= 2 && fx < 30 && fy < 30;
        float a1 = (fx - 16) * 2 - (fy - 24), a2 = (fx - 16) * 2 + (fy - 24);
        int v = fy >= 9 && fy <= 24 && ((a1 < 0 ? -a1 : a1) <= 2.2f || (a2 < 0 ? -a2 : a2) <= 2.2f);
        uint8_t *o = px + (size_t)4 * (size_t)(y * S + x);
        if (!inside) {
          o[0] = o[1] = o[2] = o[3] = 0;
        } else {
          o[0] = 255;
          o[1] = (uint8_t)(v ? 255 : r);
          o[2] = (uint8_t)(v ? 255 : g);
          o[3] = (uint8_t)(v ? 255 : b);
        }
      }
    }
    D.open_container(&arr, 'r', NULL, &st);
    D.append_basic(&st, 'i', &w);
    D.append_basic(&st, 'i', &h);
    D.open_container(&st, 'a', "y", &bytes);
    D.append_fixed_array(&bytes, 'y', &pp, S * S * 4);
    D.close_container(&st, &bytes);
    D.close_container(&arr, &st);
  }
  D.close_container(it, &arr);
}

/* One StatusNotifierItem property as a variant. Returns 0 if known. */
static int put_sni_prop(vt_dbus_iter *it, const char *name, int state) {
  vt_dbus_iter v;
  if (!strcmp(name, "Category")) put_variant_str(it, "ApplicationStatus");
  else if (!strcmp(name, "Id")) put_variant_str(it, "vibetype");
  else if (!strcmp(name, "Title")) put_variant_str(it, "VibeType");
  else if (!strcmp(name, "Status")) put_variant_str(it, "Active");
  else if (!strcmp(name, "IconName")) put_variant_str(it, "");
  else if (!strcmp(name, "OverlayIconName")) put_variant_str(it, "");
  else if (!strcmp(name, "AttentionIconName")) put_variant_str(it, "");
  else if (!strcmp(name, "IconThemePath")) put_variant_str(it, "");
  else if (!strcmp(name, "ItemIsMenu")) put_variant_bool(it, 0);
  else if (!strcmp(name, "WindowId")) {
    int32_t z = 0;
    D.open_container(it, 'v', "i", &v);
    D.append_basic(&v, 'i', &z);
    D.close_container(it, &v);
  } else if (!strcmp(name, "Menu")) {
    const char *p = MENU_PATH;
    D.open_container(it, 'v', "o", &v);
    D.append_basic(&v, 'o', &p);
    D.close_container(it, &v);
  } else if (!strcmp(name, "IconPixmap")) {
    D.open_container(it, 'v', "a(iiay)", &v);
    put_pixmap(&v, state);
    D.close_container(it, &v);
  } else if (!strcmp(name, "ToolTip")) {
    vt_dbus_iter st, arr;
    char text[128];
    (void)snprintf(text, sizeof(text), "%s \xc2\xb7 %s", state_text(state), VT_VENDOR);
    D.open_container(it, 'v', "(sa(iiay)ss)", &v);
    D.open_container(&v, 'r', NULL, &st);
    put_str(&st, "");
    D.open_container(&st, 'a', "(iiay)", &arr);
    D.close_container(&st, &arr);
    put_str(&st, "VibeType");
    put_str(&st, text);
    D.close_container(&v, &st);
    D.close_container(it, &v);
  } else {
    return -1;
  }
  return 0;
}

static const char *const k_sni_props[] = {
    "Category", "Id", "Title", "Status", "WindowId", "IconName", "IconPixmap", "OverlayIconName",
    "AttentionIconName", "ToolTip", "ItemIsMenu", "Menu", "IconThemePath", NULL};

/* ---- the menu ------------------------------------------------------------------ */

static void menu_item_props(vt_dbus_iter *dict, int id, int state) {
  switch (id) {
    case ID_ROOT: dict_str(dict, "children-display", "submenu"); break;
    case ID_STATE: {
      char t[96];
      (void)snprintf(t, sizeof(t), "VibeType %s \xe2\x80\x94 %s", vt_version_string(), state_text(state));
      dict_str(dict, "label", t);
      dict_bool(dict, "enabled", 0);
      break;
    }
    case ID_OPEN: dict_str(dict, "label", "Open VibeType"); break;
    case ID_SOUND:
      dict_str(dict, "label", "Key sounds");
      dict_str(dict, "toggle-type", "checkmark");
      dict_int(dict, "toggle-state", current_sound());
      break;
    case ID_SEP: dict_str(dict, "type", "separator"); break;
    case ID_QUIT: dict_str(dict, "label", "Quit VibeType"); break;
    default: break;
  }
}

static const int k_children[] = {ID_STATE, ID_OPEN, ID_SOUND, ID_SEP, ID_QUIT};

/* (ia{sv}av) for one item and, for the root, its children. */
static void put_item(vt_dbus_iter *it, int id, int depth, int state) {
  vt_dbus_iter st, dict, kids;
  int32_t i32 = id;
  D.open_container(it, 'r', NULL, &st);
  D.append_basic(&st, 'i', &i32);
  D.open_container(&st, 'a', "{sv}", &dict);
  menu_item_props(&dict, id, state);
  D.close_container(&st, &dict);
  D.open_container(&st, 'a', "v", &kids);
  if (id == ID_ROOT && depth != 0) {
    size_t k;
    for (k = 0; k < sizeof(k_children) / sizeof(k_children[0]); k++) {
      vt_dbus_iter var;
      D.open_container(&kids, 'v', "(ia{sv}av)", &var);
      put_item(&var, k_children[k], 0, state);
      D.close_container(&kids, &var);
    }
  }
  D.close_container(&st, &kids);
  D.close_container(it, &st);
}

/* ---- handling calls ---------------------------------------------------------------- */

static const char k_sni_xml[] =
    "<node><interface name=\"org.kde.StatusNotifierItem\">"
    "<method name=\"Activate\"><arg type=\"i\" direction=\"in\"/><arg type=\"i\" direction=\"in\"/></method>"
    "<method name=\"SecondaryActivate\"><arg type=\"i\" direction=\"in\"/><arg type=\"i\" direction=\"in\"/></method>"
    "<method name=\"ContextMenu\"><arg type=\"i\" direction=\"in\"/><arg type=\"i\" direction=\"in\"/></method>"
    "<method name=\"Scroll\"><arg type=\"i\" direction=\"in\"/><arg type=\"s\" direction=\"in\"/></method>"
    "<signal name=\"NewIcon\"/><signal name=\"NewToolTip\"/><signal name=\"NewStatus\"><arg type=\"s\"/></signal>"
    "<property name=\"Category\" type=\"s\" access=\"read\"/><property name=\"Id\" type=\"s\" access=\"read\"/>"
    "<property name=\"Title\" type=\"s\" access=\"read\"/><property name=\"Status\" type=\"s\" access=\"read\"/>"
    "<property name=\"WindowId\" type=\"i\" access=\"read\"/><property name=\"IconName\" type=\"s\" access=\"read\"/>"
    "<property name=\"IconPixmap\" type=\"a(iiay)\" access=\"read\"/>"
    "<property name=\"OverlayIconName\" type=\"s\" access=\"read\"/>"
    "<property name=\"AttentionIconName\" type=\"s\" access=\"read\"/>"
    "<property name=\"ToolTip\" type=\"(sa(iiay)ss)\" access=\"read\"/>"
    "<property name=\"ItemIsMenu\" type=\"b\" access=\"read\"/>"
    "<property name=\"Menu\" type=\"o\" access=\"read\"/>"
    "<property name=\"IconThemePath\" type=\"s\" access=\"read\"/>"
    "</interface></node>";

static const char k_menu_xml[] =
    "<node><interface name=\"com.canonical.dbusmenu\">"
    "<method name=\"GetLayout\"><arg type=\"i\" direction=\"in\"/><arg type=\"i\" direction=\"in\"/>"
    "<arg type=\"as\" direction=\"in\"/><arg type=\"u\" direction=\"out\"/>"
    "<arg type=\"(ia{sv}av)\" direction=\"out\"/></method>"
    "<method name=\"GetGroupProperties\"><arg type=\"ai\" direction=\"in\"/><arg type=\"as\" direction=\"in\"/>"
    "<arg type=\"a(ia{sv})\" direction=\"out\"/></method>"
    "<method name=\"GetProperty\"><arg type=\"i\" direction=\"in\"/><arg type=\"s\" direction=\"in\"/>"
    "<arg type=\"v\" direction=\"out\"/></method>"
    "<method name=\"Event\"><arg type=\"i\" direction=\"in\"/><arg type=\"s\" direction=\"in\"/>"
    "<arg type=\"v\" direction=\"in\"/><arg type=\"u\" direction=\"in\"/></method>"
    "<method name=\"EventGroup\"><arg type=\"a(isvu)\" direction=\"in\"/><arg type=\"ai\" direction=\"out\"/></method>"
    "<method name=\"AboutToShow\"><arg type=\"i\" direction=\"in\"/><arg type=\"b\" direction=\"out\"/></method>"
    "<method name=\"AboutToShowGroup\"><arg type=\"ai\" direction=\"in\"/><arg type=\"ai\" direction=\"out\"/>"
    "<arg type=\"ai\" direction=\"out\"/></method>"
    "<signal name=\"ItemsPropertiesUpdated\"><arg type=\"a(ia{sv})\"/><arg type=\"a(ias)\"/></signal>"
    "<signal name=\"LayoutUpdated\"><arg type=\"u\"/><arg type=\"i\"/></signal>"
    "<property name=\"Version\" type=\"u\" access=\"read\"/>"
    "<property name=\"TextDirection\" type=\"s\" access=\"read\"/>"
    "<property name=\"Status\" type=\"s\" access=\"read\"/>"
    "<property name=\"IconThemePath\" type=\"as\" access=\"read\"/>"
    "</interface></node>";

static void put_menu_prop(vt_dbus_iter *it, const char *name) {
  vt_dbus_iter v, a;
  if (!strcmp(name, "Version")) {
    uint32_t ver = 3;
    D.open_container(it, 'v', "u", &v);
    D.append_basic(&v, 'u', &ver);
    D.close_container(it, &v);
  } else if (!strcmp(name, "TextDirection")) {
    put_variant_str(it, "ltr");
  } else if (!strcmp(name, "Status")) {
    put_variant_str(it, "normal");
  } else {
    D.open_container(it, 'v', "as", &v);
    D.open_container(&v, 'a', "s", &a);
    D.close_container(&v, &a);
    D.close_container(it, &v);
  }
}

static void reply_and_free(DBusMessage *r) {
  if (!r) return;
  D.send(g_conn, r, NULL);
  D.msg_unref(r);
}

static int arg_int(vt_dbus_iter *it, int32_t *out) {
  if (D.arg_type(it) != 'i') return -1;
  D.get_basic(it, out);
  return 0;
}

static int arg_str(vt_dbus_iter *it, const char **out) {
  if (D.arg_type(it) != 's') return -1;
  D.get_basic(it, out);
  return 0;
}

static void handle_call(DBusMessage *m) {
  const char *path = D.get_path(m);
  int state = current_state();
  int is_sni = path && !strcmp(path, SNI_PATH), is_menu = path && !strcmp(path, MENU_PATH);
  vt_dbus_iter in, out;
  DBusMessage *r = NULL;

  if (D.is_method_call(m, "org.freedesktop.DBus.Peer", "Ping")) {
    r = D.new_method_return(m);
  } else if (D.is_method_call(m, "org.freedesktop.DBus.Introspectable", "Introspect")) {
    const char *xml = is_sni ? k_sni_xml : is_menu ? k_menu_xml : "<node/>";
    r = D.new_method_return(m);
    D.iter_init_append(r, &out);
    put_str(&out, xml);
  } else if (is_sni && D.is_method_call(m, PROPS_IFACE, "Get")) {
    const char *iface = "", *name = "";
    if (D.iter_init(m, &in)) {
      arg_str(&in, &iface);
      if (D.iter_next(&in)) arg_str(&in, &name);
    }
    r = D.new_method_return(m);
    D.iter_init_append(r, &out);
    if (put_sni_prop(&out, name, state) != 0) {
      D.msg_unref(r);
      r = D.new_error(m, "org.freedesktop.DBus.Error.UnknownProperty", name);
    }
  } else if (is_sni && D.is_method_call(m, PROPS_IFACE, "GetAll")) {
    vt_dbus_iter dict;
    size_t k;
    r = D.new_method_return(m);
    D.iter_init_append(r, &out);
    D.open_container(&out, 'a', "{sv}", &dict);
    for (k = 0; k_sni_props[k]; k++) {
      vt_dbus_iter e;
      D.open_container(&dict, 'e', NULL, &e);
      put_str(&e, k_sni_props[k]);
      put_sni_prop(&e, k_sni_props[k], state);
      D.close_container(&dict, &e);
    }
    D.close_container(&out, &dict);
  } else if (is_sni && D.is_method_call(m, SNI_IFACE, "Activate")) {
    r = D.new_method_return(m);
    if (g_cb.open_ui) g_cb.open_ui(g_cb.ud);
  } else if (is_sni && (D.is_method_call(m, SNI_IFACE, "SecondaryActivate") ||
                        D.is_method_call(m, SNI_IFACE, "ContextMenu") ||
                        D.is_method_call(m, SNI_IFACE, "Scroll"))) {
    r = D.new_method_return(m);
  } else if (is_menu && D.is_method_call(m, PROPS_IFACE, "Get")) {
    const char *iface = "", *name = "";
    if (D.iter_init(m, &in)) {
      arg_str(&in, &iface);
      if (D.iter_next(&in)) arg_str(&in, &name);
    }
    r = D.new_method_return(m);
    D.iter_init_append(r, &out);
    put_menu_prop(&out, name);
  } else if (is_menu && D.is_method_call(m, PROPS_IFACE, "GetAll")) {
    static const char *const names[] = {"Version", "TextDirection", "Status", "IconThemePath"};
    vt_dbus_iter dict;
    size_t k;
    r = D.new_method_return(m);
    D.iter_init_append(r, &out);
    D.open_container(&out, 'a', "{sv}", &dict);
    for (k = 0; k < 4; k++) {
      vt_dbus_iter e;
      D.open_container(&dict, 'e', NULL, &e);
      put_str(&e, names[k]);
      put_menu_prop(&e, names[k]);
      D.close_container(&dict, &e);
    }
    D.close_container(&out, &dict);
  } else if (is_menu && D.is_method_call(m, MENU_IFACE, "GetLayout")) {
    int32_t parent = 0, depth = -1;
    if (D.iter_init(m, &in)) {
      arg_int(&in, &parent);
      if (D.iter_next(&in)) arg_int(&in, &depth);
    }
    r = D.new_method_return(m);
    D.iter_init_append(r, &out);
    D.append_basic(&out, 'u', &g_revision);
    put_item(&out, parent == ID_ROOT ? ID_ROOT : parent, depth, state);
  } else if (is_menu && D.is_method_call(m, MENU_IFACE, "GetGroupProperties")) {
    /* every item: hosts only ask for the ones they show */
    vt_dbus_iter arr;
    int id;
    r = D.new_method_return(m);
    D.iter_init_append(r, &out);
    D.open_container(&out, 'a', "(ia{sv})", &arr);
    for (id = ID_ROOT; id <= ID_SOUND; id++) {
      vt_dbus_iter st, dict;
      int32_t i32 = id;
      D.open_container(&arr, 'r', NULL, &st);
      D.append_basic(&st, 'i', &i32);
      D.open_container(&st, 'a', "{sv}", &dict);
      menu_item_props(&dict, id, state);
      D.close_container(&st, &dict);
      D.close_container(&arr, &st);
    }
    D.close_container(&out, &arr);
  } else if (is_menu && D.is_method_call(m, MENU_IFACE, "GetProperty")) {
    int32_t id = 0;
    const char *name = "";
    if (D.iter_init(m, &in)) {
      arg_int(&in, &id);
      if (D.iter_next(&in)) arg_str(&in, &name);
    }
    if (!strcmp(name, "label") && (id == ID_OPEN || id == ID_QUIT)) {
      r = D.new_method_return(m);
      D.iter_init_append(r, &out);
      put_variant_str(&out, id == ID_OPEN ? "Open VibeType" : "Quit VibeType");
    } else {
      r = D.new_error(m, "org.freedesktop.DBus.Error.InvalidArgs", "no such property");
    }
  } else if (is_menu && D.is_method_call(m, MENU_IFACE, "Event")) {
    int32_t id = 0;
    const char *ev = "";
    if (D.iter_init(m, &in)) {
      arg_int(&in, &id);
      if (D.iter_next(&in)) arg_str(&in, &ev);
    }
    r = D.new_method_return(m);
    reply_and_free(r); /* answer first: the action may take a moment */
    r = NULL;
    if (!strcmp(ev, "clicked")) {
      if (id == ID_OPEN && g_cb.open_ui) g_cb.open_ui(g_cb.ud);
      else if (id == ID_QUIT && g_cb.quit) g_cb.quit(g_cb.ud);
      else if (id == ID_SOUND && g_cb.toggle_sound) g_cb.toggle_sound(g_cb.ud);
    }
  } else if (is_menu && D.is_method_call(m, MENU_IFACE, "EventGroup")) {
    vt_dbus_iter arr;
    r = D.new_method_return(m);
    D.iter_init_append(r, &out);
    D.open_container(&out, 'a', "i", &arr);
    D.close_container(&out, &arr);
  } else if (is_menu && D.is_method_call(m, MENU_IFACE, "AboutToShow")) {
    uint32_t no = 0;
    r = D.new_method_return(m);
    D.iter_init_append(r, &out);
    D.append_basic(&out, 'b', &no);
  } else if (is_menu && D.is_method_call(m, MENU_IFACE, "AboutToShowGroup")) {
    vt_dbus_iter a1, a2;
    r = D.new_method_return(m);
    D.iter_init_append(r, &out);
    D.open_container(&out, 'a', "i", &a1);
    D.close_container(&out, &a1);
    D.open_container(&out, 'a', "i", &a2);
    D.close_container(&out, &a2);
  } else {
    r = D.new_error(m, "org.freedesktop.DBus.Error.UnknownMethod", "unknown method");
  }
  reply_and_free(r);
}

static void register_with_watcher(void) {
  DBusMessage *m = D.new_method_call(WATCHER, "/StatusNotifierWatcher", WATCHER,
                                     "RegisterStatusNotifierItem");
  vt_dbus_iter it;
  if (!m) return;
  D.iter_init_append(m, &it);
  put_str(&it, g_name);
  D.send(g_conn, m, NULL);
  D.msg_unref(m);
  D.flush(g_conn);
}

static void emit(const char *path, const char *iface, const char *name) {
  DBusMessage *s = D.new_signal(path, iface, name);
  if (!s) return;
  if (!strcmp(name, "NewStatus")) {
    vt_dbus_iter it;
    D.iter_init_append(s, &it);
    put_str(&it, "Active");
  } else if (!strcmp(name, "LayoutUpdated")) {
    vt_dbus_iter it;
    int32_t root = 0;
    D.iter_init_append(s, &it);
    D.append_basic(&it, 'u', &g_revision);
    D.append_basic(&it, 'i', &root);
  }
  D.send(g_conn, s, NULL);
  D.msg_unref(s);
}

static void *tray_main(void *arg) {
  (void)arg;
  register_with_watcher();
  for (;;) {
    DBusMessage *m;
    int st, quit;
    if (!D.read_write(g_conn, 200)) break; /* the session bus went away */
    while ((m = D.pop_message(g_conn)) != NULL) {
      if (D.msg_type(m) == 1 /* method call */) {
        handle_call(m);
      } else if (D.is_signal(m, "org.freedesktop.DBus", "NameOwnerChanged")) {
        /* a (new) tray host appeared: tell it about us */
        vt_dbus_iter in;
        const char *name = "", *old_owner = "", *new_owner = "";
        if (D.iter_init(m, &in)) {
          arg_str(&in, &name);
          if (D.iter_next(&in)) arg_str(&in, &old_owner);
          if (D.iter_next(&in)) arg_str(&in, &new_owner);
        }
        if (!strcmp(name, WATCHER) && new_owner[0]) register_with_watcher();
      }
      D.msg_unref(m);
    }
    pthread_mutex_lock(&g_mu);
    st = g_state | (g_sound << 4); /* a change to either refreshes the menu */
    quit = g_quit;
    pthread_mutex_unlock(&g_mu);
    if (quit) break;
    if (st != g_shown_state) {
      if (g_shown_state >= 0) {
        g_revision++;
        emit(SNI_PATH, SNI_IFACE, "NewIcon");
        emit(SNI_PATH, SNI_IFACE, "NewToolTip");
        emit(MENU_PATH, MENU_IFACE, "LayoutUpdated");
        D.flush(g_conn);
      }
      g_shown_state = st;
    }
  }
  return NULL;
}

/* A service started by systemd may lack DBUS_SESSION_BUS_ADDRESS; without
 * it libdbus would try to autolaunch a bus. Use the standard socket. */
static int have_session_bus(void) {
  const char *addr = getenv("DBUS_SESSION_BUS_ADDRESS"), *rt = getenv("XDG_RUNTIME_DIR");
  char path[512], value[600];
  if (addr && addr[0]) return 1;
  if (!rt || !rt[0]) return 0;
  (void)snprintf(path, sizeof(path), "%s/bus", rt);
  if (access(path, F_OK) != 0) return 0;
  (void)snprintf(value, sizeof(value), "unix:path=%s", path);
  setenv("DBUS_SESSION_BUS_ADDRESS", value, 0);
  return 1;
}

int vt_tray_create(const vt_tray_callbacks *cb) {
  vt_dbus_error err;
  if (g_running) return 0;
  if (!have_session_bus() || load_dbus() != 0) return -1;
  D.threads_init_default();
  D.error_init(&err);
  g_conn = D.bus_get_private(0 /* session */, &err);
  if (D.error_is_set(&err)) D.error_free(&err);
  if (!g_conn) return -1;
  D.set_exit_on_disconnect(g_conn, 0);
  (void)snprintf(g_name, sizeof(g_name), "org.kde.StatusNotifierItem-%ld-1", (long)getpid());
  D.error_init(&err);
  if (D.request_name(g_conn, g_name, 4 /* do not queue */, &err) != 1 /* primary owner */) {
    if (D.error_is_set(&err)) D.error_free(&err);
    D.close(g_conn);
    D.conn_unref(g_conn);
    g_conn = NULL;
    return -1;
  }
  D.add_match(g_conn,
              "type='signal',sender='org.freedesktop.DBus',interface='org.freedesktop.DBus',"
              "member='NameOwnerChanged',arg0='" WATCHER "'",
              &err);
  if (D.error_is_set(&err)) D.error_free(&err);
  g_cb = *cb;
  g_quit = 0;
  g_shown_state = -1;
  if (pthread_create(&g_thread, NULL, tray_main, NULL) != 0) {
    D.close(g_conn);
    D.conn_unref(g_conn);
    g_conn = NULL;
    return -1;
  }
  g_running = 1;
  return 0;
}

void vt_tray_update(int state) {
  pthread_mutex_lock(&g_mu);
  g_state = state;
  pthread_mutex_unlock(&g_mu);
}

void vt_tray_set_sound(int on) {
  pthread_mutex_lock(&g_mu);
  g_sound = on != 0;
  pthread_mutex_unlock(&g_mu);
}

void vt_tray_destroy(void) {
  if (!g_running) return;
  pthread_mutex_lock(&g_mu);
  g_quit = 1;
  pthread_mutex_unlock(&g_mu);
  pthread_join(g_thread, NULL);
  D.close(g_conn);
  D.conn_unref(g_conn);
  g_conn = NULL;
  g_running = 0;
}

void vt_tray_pump(unsigned ms) { vt_sleep_ms(ms); }
