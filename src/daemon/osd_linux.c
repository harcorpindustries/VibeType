/* Pop-up on Linux: a desktop notification over D-Bus
 * (org.freedesktop.Notifications), sent from a worker thread so the input
 * thread never waits. libdbus is loaded at run time; without it, or without
 * a notification service, the pop-up is quietly skipped. */
#define _GNU_SOURCE

#include <dlfcn.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "osd.h"

/* ---- the parts of libdbus we use ------------------------------------- */

typedef struct vt_dbus_error {
  const char *name;
  const char *message;
  unsigned int dummy1 : 1, dummy2 : 1, dummy3 : 1, dummy4 : 1, dummy5 : 1;
  void *padding1;
} vt_dbus_error;

/* DBusMessageIter is opaque but lives on the stack: this is larger. */
typedef struct vt_dbus_iter {
  void *space[24];
} vt_dbus_iter;

struct DBusConnection;
struct DBusMessage;

static struct {
  void (*error_init)(vt_dbus_error *);
  void (*error_free)(vt_dbus_error *);
  unsigned (*error_is_set)(const vt_dbus_error *);
  struct DBusConnection *(*bus_get)(int type, vt_dbus_error *);
  void (*set_exit_on_disconnect)(struct DBusConnection *, unsigned);
  struct DBusMessage *(*new_method_call)(const char *, const char *, const char *, const char *);
  void (*message_unref)(struct DBusMessage *);
  void (*iter_init_append)(struct DBusMessage *, vt_dbus_iter *);
  unsigned (*iter_append_basic)(vt_dbus_iter *, int type, const void *value);
  unsigned (*iter_open_container)(vt_dbus_iter *, int type, const char *sig, vt_dbus_iter *sub);
  unsigned (*iter_close_container)(vt_dbus_iter *, vt_dbus_iter *sub);
  unsigned (*iter_init)(struct DBusMessage *, vt_dbus_iter *);
  int (*iter_get_arg_type)(vt_dbus_iter *);
  void (*iter_get_basic)(vt_dbus_iter *, void *value);
  struct DBusMessage *(*send_with_reply_and_block)(struct DBusConnection *, struct DBusMessage *,
                                                   int timeout_ms, vt_dbus_error *);
} D;

static int load_dbus(void) {
  void *lib = dlopen("libdbus-1.so.3", RTLD_NOW | RTLD_LOCAL);
  if (!lib) return -1;
  *(void **)(&D.error_init) = dlsym(lib, "dbus_error_init");
  *(void **)(&D.error_free) = dlsym(lib, "dbus_error_free");
  *(void **)(&D.error_is_set) = dlsym(lib, "dbus_error_is_set");
  *(void **)(&D.bus_get) = dlsym(lib, "dbus_bus_get");
  *(void **)(&D.set_exit_on_disconnect) = dlsym(lib, "dbus_connection_set_exit_on_disconnect");
  *(void **)(&D.new_method_call) = dlsym(lib, "dbus_message_new_method_call");
  *(void **)(&D.message_unref) = dlsym(lib, "dbus_message_unref");
  *(void **)(&D.iter_init_append) = dlsym(lib, "dbus_message_iter_init_append");
  *(void **)(&D.iter_append_basic) = dlsym(lib, "dbus_message_iter_append_basic");
  *(void **)(&D.iter_open_container) = dlsym(lib, "dbus_message_iter_open_container");
  *(void **)(&D.iter_close_container) = dlsym(lib, "dbus_message_iter_close_container");
  *(void **)(&D.iter_init) = dlsym(lib, "dbus_message_iter_init");
  *(void **)(&D.iter_get_arg_type) = dlsym(lib, "dbus_message_iter_get_arg_type");
  *(void **)(&D.iter_get_basic) = dlsym(lib, "dbus_message_iter_get_basic");
  *(void **)(&D.send_with_reply_and_block) =
      dlsym(lib, "dbus_connection_send_with_reply_and_block");
  if (!D.error_init || !D.error_free || !D.error_is_set || !D.bus_get ||
      !D.set_exit_on_disconnect || !D.new_method_call || !D.message_unref ||
      !D.iter_init_append || !D.iter_append_basic || !D.iter_open_container ||
      !D.iter_close_container || !D.iter_init || !D.iter_get_arg_type || !D.iter_get_basic ||
      !D.send_with_reply_and_block)
    return -1;
  return 0;
}

/* ---- worker ------------------------------------------------------------ */

static pthread_mutex_t g_mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_cv = PTHREAD_COND_INITIALIZER;
static pthread_t g_thread;
static int g_started, g_quit, g_pending, g_broken;
static char g_keys[96], g_what[200];

/* Notification bodies may be read as markup: escape it. */
static void escape(const char *in, char *out, size_t cap) {
  size_t n = 0;
  for (; *in && n + 6 < cap; in++) {
    const char *r = NULL;
    if (*in == '&') r = "&amp;";
    else if (*in == '<') r = "&lt;";
    else if (*in == '>') r = "&gt;";
    if (r) {
      size_t k = strlen(r);
      memcpy(out + n, r, k);
      n += k;
    } else {
      out[n++] = *in;
    }
  }
  out[n] = '\0';
}

static void add_bool_hint(vt_dbus_iter *dict, const char *name) {
  vt_dbus_iter entry, var;
  uint32_t yes = 1;
  D.iter_open_container(dict, 'e', NULL, &entry);
  D.iter_append_basic(&entry, 's', &name);
  D.iter_open_container(&entry, 'v', "b", &var);
  D.iter_append_basic(&var, 'b', &yes);
  D.iter_close_container(&entry, &var);
  D.iter_close_container(dict, &entry);
}

static void send_note(struct DBusConnection *conn, uint32_t *id, const char *keys,
                      const char *what) {
  struct DBusMessage *msg, *reply;
  vt_dbus_iter it, sub;
  vt_dbus_error err;
  char body[700];
  const char *app = "VibeType", *icon = "input-keyboard", *summary = keys, *b = body;
  int32_t timeout = 1500;

  escape(what, body, sizeof(body));
  msg = D.new_method_call("org.freedesktop.Notifications", "/org/freedesktop/Notifications",
                          "org.freedesktop.Notifications", "Notify");
  if (!msg) return;
  D.iter_init_append(msg, &it);
  D.iter_append_basic(&it, 's', &app);
  D.iter_append_basic(&it, 'u', id); /* replace the previous pop-up */
  D.iter_append_basic(&it, 's', &icon);
  D.iter_append_basic(&it, 's', &summary);
  D.iter_append_basic(&it, 's', &b);
  D.iter_open_container(&it, 'a', "s", &sub);
  D.iter_close_container(&it, &sub);
  D.iter_open_container(&it, 'a', "{sv}", &sub);
  add_bool_hint(&sub, "transient"); /* keep it out of the notification list */
  add_bool_hint(&sub, "suppress-sound");
  D.iter_close_container(&it, &sub);
  D.iter_append_basic(&it, 'i', &timeout);

  D.error_init(&err);
  reply = D.send_with_reply_and_block(conn, msg, 1000, &err);
  D.message_unref(msg);
  if (D.error_is_set(&err)) D.error_free(&err);
  if (reply) {
    if (D.iter_init(reply, &it) && D.iter_get_arg_type(&it) == 'u') D.iter_get_basic(&it, id);
    D.message_unref(reply);
  }
}

static void *worker(void *arg) {
  struct DBusConnection *conn = NULL;
  uint32_t id = 0;
  (void)arg;
  if (load_dbus() == 0) {
    vt_dbus_error err;
    D.error_init(&err);
    conn = D.bus_get(0 /* session bus */, &err);
    if (D.error_is_set(&err)) D.error_free(&err);
    /* by default libdbus ends the process when the bus goes away */
    if (conn) D.set_exit_on_disconnect(conn, 0);
  }
  pthread_mutex_lock(&g_mu);
  if (!conn) {
    g_broken = 1; /* no notification service: stop trying */
    pthread_mutex_unlock(&g_mu);
    return NULL;
  }
  for (;;) {
    char keys[sizeof(g_keys)], what[sizeof(g_what)];
    while (!g_pending && !g_quit) pthread_cond_wait(&g_cv, &g_mu);
    if (g_quit) break;
    memcpy(keys, g_keys, sizeof(keys));
    memcpy(what, g_what, sizeof(what));
    g_pending = 0;
    pthread_mutex_unlock(&g_mu);
    send_note(conn, &id, keys, what);
    pthread_mutex_lock(&g_mu);
  }
  pthread_mutex_unlock(&g_mu);
  return NULL;
}

void vt_osd_show(const char *keys, const char *what) {
  pthread_mutex_lock(&g_mu);
  if (!g_started) {
    g_started = 1;
    if (pthread_create(&g_thread, NULL, worker, NULL) != 0) {
      g_started = 0;
      g_broken = 1;
    }
  }
  if (!g_broken) {
    /* only the newest matters: a backlog would lag behind your typing */
    (void)snprintf(g_keys, sizeof(g_keys), "%s", keys);
    (void)snprintf(g_what, sizeof(g_what), "%s", what);
    g_pending = 1;
    pthread_cond_signal(&g_cv);
  }
  pthread_mutex_unlock(&g_mu);
}

void vt_osd_shutdown(void) {
  int started;
  pthread_mutex_lock(&g_mu);
  started = g_started;
  g_quit = 1;
  pthread_cond_signal(&g_cv);
  pthread_mutex_unlock(&g_mu);
  if (started) pthread_join(g_thread, NULL);
}
