/* The desktop portal's file chooser (org.freedesktop.portal.FileChooser):
 * GNOME, KDE and other desktops show it in their own style, and it works
 * inside sandboxes too. libdbus is loaded at run time, as the tray does;
 * without it, or without a portal, the window uses its own Import panel. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "dialog.h"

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

enum { BUS_SESSION = 0 };
#define T_STRING ((int)'s')
#define T_UINT32 ((int)'u')
#define T_BOOLEAN ((int)'b')
#define T_ARRAY ((int)'a')
#define T_VARIANT ((int)'v')
#define T_STRUCT ((int)'r')
#define T_DICT_ENTRY ((int)'e')
#define T_OBJECT_PATH ((int)'o')

static struct {
  void (*error_init)(vt_dbus_error *);
  void (*error_free)(vt_dbus_error *);
  unsigned (*error_is_set)(const vt_dbus_error *);
  DBusConnection *(*bus_get_private)(int type, vt_dbus_error *);
  void (*set_exit_on_disconnect)(DBusConnection *, unsigned);
  const char *(*unique_name)(DBusConnection *);
  void (*add_match)(DBusConnection *, const char *rule, vt_dbus_error *);
  unsigned (*read_write)(DBusConnection *, int timeout_ms);
  DBusMessage *(*pop_message)(DBusConnection *);
  DBusMessage *(*call_block)(DBusConnection *, DBusMessage *, int timeout_ms, vt_dbus_error *);
  void (*close)(DBusConnection *);
  void (*conn_unref)(DBusConnection *);
  unsigned (*is_signal)(DBusMessage *, const char *iface, const char *name);
  const char *(*get_path)(DBusMessage *);
  DBusMessage *(*new_method_call)(const char *, const char *, const char *, const char *);
  void (*msg_unref)(DBusMessage *);
  void (*iter_init_append)(DBusMessage *, vt_dbus_iter *);
  unsigned (*append_basic)(vt_dbus_iter *, int type, const void *value);
  unsigned (*open_container)(vt_dbus_iter *, int type, const char *sig, vt_dbus_iter *sub);
  unsigned (*close_container)(vt_dbus_iter *, vt_dbus_iter *sub);
  unsigned (*iter_init)(DBusMessage *, vt_dbus_iter *);
  int (*arg_type)(vt_dbus_iter *);
  void (*get_basic)(vt_dbus_iter *, void *value);
  unsigned (*iter_next)(vt_dbus_iter *);
  void (*recurse)(vt_dbus_iter *, vt_dbus_iter *sub);
} D;

#define SYM(field, name) *(void **)(&D.field) = dlsym(lib, name)

static int load_dbus(void) {
  static int state; /* 0 not tried, 1 loaded, -1 missing */
  void *lib;
  void **f;
  size_t i;
  if (state) return state > 0 ? 0 : -1;
  state = -1;
  lib = dlopen("libdbus-1.so.3", RTLD_NOW | RTLD_LOCAL);
  if (!lib) return -1;
  SYM(error_init, "dbus_error_init");
  SYM(error_free, "dbus_error_free");
  SYM(error_is_set, "dbus_error_is_set");
  SYM(bus_get_private, "dbus_bus_get_private");
  SYM(set_exit_on_disconnect, "dbus_connection_set_exit_on_disconnect");
  SYM(unique_name, "dbus_bus_get_unique_name");
  SYM(add_match, "dbus_bus_add_match");
  SYM(read_write, "dbus_connection_read_write");
  SYM(pop_message, "dbus_connection_pop_message");
  SYM(call_block, "dbus_connection_send_with_reply_and_block");
  SYM(close, "dbus_connection_close");
  SYM(conn_unref, "dbus_connection_unref");
  SYM(is_signal, "dbus_message_is_signal");
  SYM(get_path, "dbus_message_get_path");
  SYM(new_method_call, "dbus_message_new_method_call");
  SYM(msg_unref, "dbus_message_unref");
  SYM(iter_init_append, "dbus_message_iter_init_append");
  SYM(append_basic, "dbus_message_iter_append_basic");
  SYM(open_container, "dbus_message_iter_open_container");
  SYM(close_container, "dbus_message_iter_close_container");
  SYM(iter_init, "dbus_message_iter_init");
  SYM(arg_type, "dbus_message_iter_get_arg_type");
  SYM(get_basic, "dbus_message_iter_get_basic");
  SYM(iter_next, "dbus_message_iter_next");
  SYM(recurse, "dbus_message_iter_recurse");
  f = (void **)&D;
  for (i = 0; i < sizeof(D) / sizeof(void *); i++)
    if (!f[i]) return -1;
  state = 1;
  return 0;
}

/* ---- building the call ------------------------------------------------------ */

/* options entry {key: variant} with a string, boolean or the filters */
static void opt_string(vt_dbus_iter *dict, const char *key, const char *value) {
  vt_dbus_iter e, v;
  D.open_container(dict, T_DICT_ENTRY, NULL, &e);
  D.append_basic(&e, T_STRING, &key);
  D.open_container(&e, T_VARIANT, "s", &v);
  D.append_basic(&v, T_STRING, &value);
  D.close_container(&e, &v);
  D.close_container(dict, &e);
}

static void opt_bool(vt_dbus_iter *dict, const char *key, int value) {
  vt_dbus_iter e, v;
  uint32_t b = value ? 1u : 0u; /* dbus_bool_t */
  D.open_container(dict, T_DICT_ENTRY, NULL, &e);
  D.append_basic(&e, T_STRING, &key);
  D.open_container(&e, T_VARIANT, "b", &v);
  D.append_basic(&v, T_BOOLEAN, &b);
  D.close_container(&e, &v);
  D.close_container(dict, &e);
}

/* filters: a(sa(us)), one named filter of glob patterns */
static void opt_filter(vt_dbus_iter *dict, const char *name, const char *const *globs, int n) {
  vt_dbus_iter e, v, arr, st, pats, pat;
  const char *key = "filters";
  uint32_t glob_kind = 0; /* 0: a glob pattern, 1: a MIME type */
  int i;
  D.open_container(dict, T_DICT_ENTRY, NULL, &e);
  D.append_basic(&e, T_STRING, &key);
  D.open_container(&e, T_VARIANT, "a(sa(us))", &v);
  D.open_container(&v, T_ARRAY, "(sa(us))", &arr);
  D.open_container(&arr, T_STRUCT, NULL, &st);
  D.append_basic(&st, T_STRING, &name);
  D.open_container(&st, T_ARRAY, "(us)", &pats);
  for (i = 0; i < n; i++) {
    D.open_container(&pats, T_STRUCT, NULL, &pat);
    D.append_basic(&pat, T_UINT32, &glob_kind);
    D.append_basic(&pat, T_STRING, &globs[i]);
    D.close_container(&pats, &pat);
  }
  D.close_container(&st, &pats);
  D.close_container(&arr, &st);
  D.close_container(&v, &arr);
  D.close_container(&e, &v);
  D.close_container(dict, &e);
}

/* ---- reading the answer ----------------------------------------------------- */

static int hexval(int c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

/* file:///home/me/My%20chords.csv -> /home/me/My chords.csv */
static int uri_to_path(const char *uri, char *out, size_t cap) {
  size_t n = 0;
  if (strncmp(uri, "file://", 7) != 0) return -1; /* only local files */
  uri += 7;
  while (*uri && n + 1 < cap) {
    if (uri[0] == '%' && hexval(uri[1]) >= 0 && hexval(uri[2]) >= 0) {
      out[n++] = (char)(hexval(uri[1]) * 16 + hexval(uri[2]));
      uri += 3;
    } else {
      out[n++] = *uri++;
    }
  }
  out[n] = '\0';
  return *uri ? -1 : 0; /* too long: refuse rather than cut */
}

/* Response(u response, a{sv} results): 0 with the first of results["uris"] */
static int read_response(DBusMessage *m, char *out, size_t cap) {
  vt_dbus_iter it, arr, ent, var, uris;
  uint32_t code = 2;
  if (!D.iter_init(m, &it) || D.arg_type(&it) != T_UINT32) return -1;
  D.get_basic(&it, &code);
  if (code != 0) return code == 1 ? 0 : -1; /* 1: cancelled */
  if (!D.iter_next(&it) || D.arg_type(&it) != T_ARRAY) return -1;
  D.recurse(&it, &arr);
  while (D.arg_type(&arr) == T_DICT_ENTRY) {
    const char *key = NULL;
    D.recurse(&arr, &ent);
    if (D.arg_type(&ent) == T_STRING) D.get_basic(&ent, &key);
    if (key && !strcmp(key, "uris") && D.iter_next(&ent) && D.arg_type(&ent) == T_VARIANT) {
      D.recurse(&ent, &var);
      if (D.arg_type(&var) == T_ARRAY) {
        D.recurse(&var, &uris);
        if (D.arg_type(&uris) == T_STRING) {
          const char *uri = NULL;
          D.get_basic(&uris, &uri);
          if (uri && uri_to_path(uri, out, cap) == 0) return 1;
        }
      }
      return -1;
    }
    if (!D.iter_next(&arr)) break;
  }
  return -1;
}

int vt_dialog_file(void *window, const char *parent, int save, int csv, char *out, size_t cap,
                   void (*pump)(void)) {
  static unsigned serial;
  static const char *const open_globs[] = {"*.csv", "*.toml", "*.json"};
  static const char *const csv_globs[] = {"*.csv"};
  static const char *const toml_globs[] = {"*.toml"};
  vt_dbus_error err;
  DBusConnection *c;
  DBusMessage *call, *reply;
  vt_dbus_iter args, dict;
  char token[32], handle[256], rule[400], sender[128];
  const char *title = save ? (csv ? "Export as CSV" : "Export chord file") : "Import chords";
  const char *p, *tok = token, *par = parent ? parent : "";
  size_t n = 0;
  int result = -1;
  (void)window;
  if (load_dbus() != 0) return -1;
  D.error_init(&err);
  c = D.bus_get_private(BUS_SESSION, &err);
  if (!c) {
    D.error_free(&err);
    return -1;
  }
  D.set_exit_on_disconnect(c, 0);
  /* The answer comes as a signal on a request path made from our bus name
   * and a token; listen for it before asking, so it cannot be missed. */
  (void)snprintf(token, sizeof(token), "vibetype%u", ++serial);
  for (p = D.unique_name(c); p && *p && n + 1 < sizeof(sender); p++) {
    if (*p == ':') continue;
    sender[n++] = (char)(*p == '.' ? '_' : *p);
  }
  sender[n] = '\0';
  (void)snprintf(handle, sizeof(handle), "/org/freedesktop/portal/desktop/request/%s/%s", sender,
                 token);
  (void)snprintf(rule, sizeof(rule),
                 "type='signal',interface='org.freedesktop.portal.Request',member='Response',"
                 "path='%s'",
                 handle);
  D.add_match(c, rule, &err);
  if (D.error_is_set(&err)) goto done;

  call = D.new_method_call("org.freedesktop.portal.Desktop", "/org/freedesktop/portal/desktop",
                           "org.freedesktop.portal.FileChooser", save ? "SaveFile" : "OpenFile");
  if (!call) goto done;
  D.iter_init_append(call, &args);
  D.append_basic(&args, T_STRING, &par);
  D.append_basic(&args, T_STRING, &title);
  D.open_container(&args, T_ARRAY, "{sv}", &dict);
  opt_string(&dict, "handle_token", tok);
  opt_bool(&dict, "modal", 1);
  if (save) {
    opt_string(&dict, "current_name", csv ? "vibetype-chords.csv" : "vibetype-chords.toml");
    opt_string(&dict, "accept_label", "Export");
    opt_filter(&dict, csv ? "CSV" : "Chord file", csv ? csv_globs : toml_globs, 1);
  } else {
    opt_string(&dict, "accept_label", "Import");
    opt_filter(&dict, "Chord files", open_globs, 3);
  }
  D.close_container(&args, &dict);
  reply = D.call_block(c, call, 10000, &err);
  D.msg_unref(call);
  if (!reply) goto done; /* no portal on this desktop */
  D.msg_unref(reply);

  /* Wait for the answer, keeping the window responsive meanwhile. */
  for (;;) {
    DBusMessage *m;
    if (!D.read_write(c, 50)) break; /* the bus went away */
    while ((m = D.pop_message(c)) != NULL) {
      const char *path = D.get_path(m);
      if (D.is_signal(m, "org.freedesktop.portal.Request", "Response") && path &&
          !strcmp(path, handle)) {
        result = read_response(m, out, cap);
        D.msg_unref(m);
        goto done;
      }
      D.msg_unref(m);
    }
    if (pump) pump();
  }
done:
  if (D.error_is_set(&err)) D.error_free(&err);
  D.close(c);
  D.conn_unref(c);
  return result;
}
