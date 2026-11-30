/* The Linux tray as a tray host sees it: it registers with the
 * StatusNotifierWatcher, answers property and menu requests, follows the
 * state, and menu clicks reach the callbacks. Runs on a private session
 * bus (dbus-run-session). */
#include <dbus/dbus.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "tray.h"
#include "vt_test.h"

static volatile int g_opened, g_toggled, g_quit;
static void on_open(void *ud) { (void)ud; g_opened++; }
static void on_toggle(void *ud) { (void)ud; g_toggled++; }
static void on_quit(void *ud) { (void)ud; g_quit++; }

static void sleep_ms(long ms) {
  struct timespec ts;
  ts.tv_sec = ms / 1000;
  ts.tv_nsec = (ms % 1000) * 1000000L;
  nanosleep(&ts, NULL);
}

static DBusMessage *call(DBusConnection *c, const char *dest, const char *path, const char *iface,
                         const char *method, DBusMessage **out_msg) {
  DBusMessage *m = dbus_message_new_method_call(dest, path, iface, method);
  (void)c;
  *out_msg = m;
  return m;
}

static DBusMessage *send_wait(DBusConnection *c, DBusMessage *m) {
  DBusError err;
  DBusMessage *r;
  dbus_error_init(&err);
  r = dbus_connection_send_with_reply_and_block(c, m, 3000, &err);
  if (dbus_error_is_set(&err)) {
    fprintf(stderr, "call failed: %s\n", err.message);
    dbus_error_free(&err);
  }
  dbus_message_unref(m);
  return r;
}

/* Finds a string property in an a{sv} reply. */
static int find_str(DBusMessageIter *dict, const char *key, char *out, size_t cap) {
  DBusMessageIter e, v;
  while (dbus_message_iter_get_arg_type(dict) == DBUS_TYPE_DICT_ENTRY) {
    const char *k, *val;
    dbus_message_iter_recurse(dict, &e);
    dbus_message_iter_get_basic(&e, &k);
    dbus_message_iter_next(&e);
    dbus_message_iter_recurse(&e, &v);
    if (!strcmp(k, key)) {
      int t = dbus_message_iter_get_arg_type(&v);
      if (t != DBUS_TYPE_STRING && t != DBUS_TYPE_OBJECT_PATH) return -1;
      dbus_message_iter_get_basic(&v, &val);
      snprintf(out, cap, "%s", val);
      return 0;
    }
    dbus_message_iter_next(dict);
  }
  return -1;
}

/* Label of menu item `id` from a GetLayout reply. Returns the number of
 * children of the root. */
static int layout_label(DBusMessage *r, int id, char *label, size_t cap) {
  DBusMessageIter it, root, kids, var, item, props;
  int n = 0;
  label[0] = '\0';
  dbus_message_iter_init(r, &it);
  dbus_message_iter_next(&it); /* revision */
  dbus_message_iter_recurse(&it, &root);
  dbus_message_iter_next(&root); /* id */
  dbus_message_iter_next(&root); /* props */
  dbus_message_iter_recurse(&root, &kids);
  while (dbus_message_iter_get_arg_type(&kids) == DBUS_TYPE_VARIANT) {
    dbus_int32_t cid;
    dbus_message_iter_recurse(&kids, &var);
    dbus_message_iter_recurse(&var, &item);
    dbus_message_iter_get_basic(&item, &cid);
    dbus_message_iter_next(&item);
    dbus_message_iter_recurse(&item, &props);
    if (cid == id) find_str(&props, "label", label, cap);
    n++;
    dbus_message_iter_next(&kids);
  }
  return n;
}

static DBusMessage *get_layout(DBusConnection *c, const char *svc) {
  DBusMessage *m;
  dbus_int32_t parent = 0, depth = -1;
  DBusMessageIter it, arr;
  call(c, svc, "/MenuBar", "com.canonical.dbusmenu", "GetLayout", &m);
  dbus_message_iter_init_append(m, &it);
  dbus_message_iter_append_basic(&it, DBUS_TYPE_INT32, &parent);
  dbus_message_iter_append_basic(&it, DBUS_TYPE_INT32, &depth);
  dbus_message_iter_open_container(&it, DBUS_TYPE_ARRAY, "s", &arr);
  dbus_message_iter_close_container(&it, &arr);
  return send_wait(c, m);
}

static void click(DBusConnection *c, const char *svc, int id) {
  DBusMessage *m, *r;
  dbus_int32_t i = id, zero = 0;
  dbus_uint32_t ts = 0;
  const char *ev = "clicked";
  DBusMessageIter it, v;
  call(c, svc, "/MenuBar", "com.canonical.dbusmenu", "Event", &m);
  dbus_message_iter_init_append(m, &it);
  dbus_message_iter_append_basic(&it, DBUS_TYPE_INT32, &i);
  dbus_message_iter_append_basic(&it, DBUS_TYPE_STRING, &ev);
  dbus_message_iter_open_container(&it, DBUS_TYPE_VARIANT, "i", &v);
  dbus_message_iter_append_basic(&v, DBUS_TYPE_INT32, &zero);
  dbus_message_iter_close_container(&it, &v);
  dbus_message_iter_append_basic(&it, DBUS_TYPE_UINT32, &ts);
  r = send_wait(c, m);
  VT_CHECK(r != NULL);
  if (r) dbus_message_unref(r);
}

int main(void) {
  DBusError err;
  DBusConnection *c;
  vt_tray_callbacks cb;
  char svc[128] = "", buf[128];
  int i, n;
  DBusMessage *m, *r;

  dbus_error_init(&err);
  c = dbus_bus_get_private(DBUS_BUS_SESSION, &err);
  if (!c) {
    printf("no session bus: skipped (%s)\n", err.message ? err.message : "");
    return 77;
  }
  /* Play the tray host: own the watcher name. */
  VT_CHECK_EQ_INT(dbus_bus_request_name(c, "org.kde.StatusNotifierWatcher",
                                        DBUS_NAME_FLAG_DO_NOT_QUEUE, &err),
                  DBUS_REQUEST_NAME_REPLY_PRIMARY_OWNER);

  cb.open_ui = on_open;
  cb.toggle_pause = on_toggle;
  cb.quit = on_quit;
  cb.ud = NULL;
  VT_CHECK_EQ_INT(vt_tray_create(&cb), 0);

  /* 1. It registers with the watcher. */
  for (i = 0; i < 50 && !svc[0]; i++) {
    DBusMessage *msg;
    dbus_connection_read_write(c, 100);
    while ((msg = dbus_connection_pop_message(c)) != NULL) {
      if (dbus_message_is_method_call(msg, "org.kde.StatusNotifierWatcher",
                                      "RegisterStatusNotifierItem")) {
        const char *name = "";
        DBusMessage *rep = dbus_message_new_method_return(msg);
        dbus_message_get_args(msg, NULL, DBUS_TYPE_STRING, &name, DBUS_TYPE_INVALID);
        snprintf(svc, sizeof(svc), "%s", name);
        dbus_connection_send(c, rep, NULL);
        dbus_message_unref(rep);
      }
      dbus_message_unref(msg);
    }
  }
  printf("registered as %s\n", svc);
  VT_CHECK(!strncmp(svc, "org.kde.StatusNotifierItem-", 27));
  if (!svc[0]) VT_TEST_MAIN_END();

  /* 2. Properties a host reads. */
  {
    const char *iface = "org.kde.StatusNotifierItem";
    DBusMessageIter it, dict;
    call(c, svc, "/StatusNotifierItem", "org.freedesktop.DBus.Properties", "GetAll", &m);
    dbus_message_append_args(m, DBUS_TYPE_STRING, &iface, DBUS_TYPE_INVALID);
    r = send_wait(c, m);
    VT_CHECK(r != NULL);
    if (r) {
      dbus_message_iter_init(r, &it);
      dbus_message_iter_recurse(&it, &dict);
      VT_CHECK_EQ_INT(find_str(&dict, "Id", buf, sizeof(buf)), 0);
      VT_CHECK_EQ_STR(buf, "vibetype");
      dbus_message_iter_recurse(&it, &dict);
      VT_CHECK_EQ_INT(find_str(&dict, "Menu", buf, sizeof(buf)), 0);
      VT_CHECK_EQ_STR(buf, "/MenuBar");
      dbus_message_unref(r);
    }
  }

  /* 3. The menu, and its Pause item following the state. */
  r = get_layout(c, svc);
  VT_CHECK(r != NULL);
  if (r) {
    n = layout_label(r, 2, buf, sizeof(buf));
    VT_CHECK_EQ_INT(n, 5);
    VT_CHECK_EQ_STR(buf, "Pause");
    dbus_message_unref(r);
  }
  vt_tray_update(1);
  sleep_ms(500);
  r = get_layout(c, svc);
  if (r) {
    layout_label(r, 2, buf, sizeof(buf));
    VT_CHECK_EQ_STR(buf, "Resume");
    dbus_message_unref(r);
  }

  /* 4. Clicks reach the callbacks. */
  click(c, svc, 2);
  click(c, svc, 1);
  click(c, svc, 4);
  call(c, svc, "/StatusNotifierItem", "org.kde.StatusNotifierItem", "Activate", &m);
  {
    dbus_int32_t x = 0, y = 0;
    dbus_message_append_args(m, DBUS_TYPE_INT32, &x, DBUS_TYPE_INT32, &y, DBUS_TYPE_INVALID);
  }
  r = send_wait(c, m);
  if (r) dbus_message_unref(r);
  sleep_ms(200);
  VT_CHECK_EQ_INT(g_toggled, 1);
  VT_CHECK_EQ_INT(g_opened, 2);
  VT_CHECK_EQ_INT(g_quit, 1);

  /* 5. While waiting for keyboard access, Pause does nothing. */
  vt_tray_update(2);
  sleep_ms(500);
  click(c, svc, 2);
  sleep_ms(200);
  VT_CHECK_EQ_INT(g_toggled, 1);

  vt_tray_destroy();
  dbus_connection_close(c);
  dbus_connection_unref(c);
  VT_TEST_MAIN_END();
}
