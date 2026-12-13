#include "a11y.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Node ids: the window is 1, controls are 2^32 + their ui id, and text
 * (which has no ui id) is 2^33 + its place in the frame. */
#define ROOT_ID 1u
#define CONTROL_BASE (1ull << 32)
#define TEXT_BASE (1ull << 33)

uint64_t vt_a11y_node_id(uint32_t ui_id) { return CONTROL_BASE | (uint64_t)ui_id; }

#if defined(VT_HAVE_ACCESSKIT)

#include <accesskit.h>

#if defined(_WIN32)
#include <windows.h>
typedef CRITICAL_SECTION vt_mutex;
static void mutex_init(vt_mutex *m) { InitializeCriticalSection(m); }
static void mutex_free(vt_mutex *m) { DeleteCriticalSection(m); }
static void mutex_lock(vt_mutex *m) { EnterCriticalSection(m); }
static void mutex_unlock(vt_mutex *m) { LeaveCriticalSection(m); }
#else
#include <pthread.h>
typedef pthread_mutex_t vt_mutex;
static void mutex_init(vt_mutex *m) { (void)pthread_mutex_init(m, NULL); }
static void mutex_free(vt_mutex *m) { (void)pthread_mutex_destroy(m); }
static void mutex_lock(vt_mutex *m) { (void)pthread_mutex_lock(m); }
static void mutex_unlock(vt_mutex *m) { (void)pthread_mutex_unlock(m); }
#endif

#define QUEUE 16

/* What the screen reader is shown: a copy of the last frame's nodes. On
 * Linux, AccessKit asks for it and sends requests from its own thread, so
 * both sides go through the lock. */
typedef struct snapshot {
  ui_node nodes[UI_NODES];
  int n;
  uint32_t focus;
  char title[256];
  float scale, w, h;
} snapshot;

struct vt_a11y {
  vt_mutex lock;
  snapshot snap;
  uint64_t hash;
  ui_at_request queue[QUEUE];
  int qhead, qlen;
  int focused;
  void (*wake)(void);
#if defined(ACCESSKIT_MACOS)
  struct accesskit_macos_subclassing_adapter *mac;
#elif defined(_WIN32)
  struct accesskit_windows_subclassing_adapter *win;
#elif defined(__linux__)
  struct accesskit_unix_adapter *unix_;
#endif
};

static accesskit_role role_of(int role) {
  switch (role) {
    case UI_ROLE_HEADING: return ACCESSKIT_ROLE_HEADING;
    case UI_ROLE_STATUS: return ACCESSKIT_ROLE_STATUS;
    case UI_ROLE_BUTTON: return ACCESSKIT_ROLE_BUTTON;
    case UI_ROLE_SWITCH: return ACCESSKIT_ROLE_SWITCH;
    case UI_ROLE_SLIDER: return ACCESSKIT_ROLE_SLIDER;
    case UI_ROLE_TAB: return ACCESSKIT_ROLE_TAB;
    case UI_ROLE_SEGMENT: return ACCESSKIT_ROLE_RADIO_BUTTON;
    case UI_ROLE_TEXT_FIELD: return ACCESSKIT_ROLE_TEXT_INPUT;
    case UI_ROLE_LIST_ITEM: return ACCESSKIT_ROLE_LIST_ITEM;
    case UI_ROLE_MENU_ITEM: return ACCESSKIT_ROLE_MENU_ITEM;
    case UI_ROLE_TEXT:
    default: return ACCESSKIT_ROLE_LABEL;
  }
}

static uint64_t id_of(const ui_node *nd, int i) {
  return nd->id ? vt_a11y_node_id(nd->id) : TEXT_BASE + (uint64_t)i;
}

/* The tree for a snapshot: the window, and every node as its child in
 * drawing order (which is also reading order). */
static struct accesskit_tree_update *build(const snapshot *s) {
  struct accesskit_tree_update *up;
  struct accesskit_node *root = accesskit_node_new(ACCESSKIT_ROLE_WINDOW);
  struct accesskit_tree_info *tree = accesskit_tree_info_new(ROOT_ID);
  uint64_t focus = ROOT_ID;
  int i;
  for (i = 0; i < s->n; i++)
    if (s->nodes[i].id && s->nodes[i].id == s->focus && !(s->nodes[i].flags & UI_NODE_HIDDEN))
      focus = vt_a11y_node_id(s->focus);
  up = accesskit_tree_update_with_capacity_and_focus((size_t)s->n + 1u, focus);
  accesskit_tree_info_set_toolkit_name(tree, "VibeType");
  accesskit_tree_update_set_tree_info(up, tree);
  accesskit_node_set_label(root, s->title);
  {
    struct accesskit_rect r = {0.0, 0.0, (double)s->w, (double)s->h};
    accesskit_node_set_bounds(root, r);
  }
  accesskit_node_set_transform(root, accesskit_affine_scale((double)(s->scale > 0.0f ? s->scale : 1.0f)));
  for (i = 0; i < s->n; i++) {
    const ui_node *nd = &s->nodes[i];
    struct accesskit_node *an;
    struct accesskit_rect r;
    if (nd->flags & UI_NODE_HIDDEN) continue; /* behind an open panel */
    accesskit_node_push_child(root, id_of(nd, i));
    an = accesskit_node_new(role_of(nd->role));
    accesskit_node_set_label(an, nd->name);
    if (nd->role == UI_ROLE_HEADING) accesskit_node_set_level(an, 2);
    if (nd->value[0] && nd->role >= UI_ROLE_BUTTON) accesskit_node_set_value(an, nd->value);
    r.x0 = (double)nd->x;
    r.y0 = (double)nd->y;
    r.x1 = (double)(nd->x + nd->w);
    r.y1 = (double)(nd->y + nd->h);
    accesskit_node_set_bounds(an, r);
    if (nd->role == UI_ROLE_SWITCH)
      accesskit_node_set_toggled(an, (nd->flags & UI_NODE_TOGGLED) ? ACCESSKIT_TOGGLED_TRUE
                                                                   : ACCESSKIT_TOGGLED_FALSE);
    if (nd->role == UI_ROLE_TAB || nd->role == UI_ROLE_SEGMENT || nd->role == UI_ROLE_LIST_ITEM)
      accesskit_node_set_selected(an, (nd->flags & UI_NODE_SELECTED) != 0);
    if (nd->flags & UI_NODE_NUMERIC) {
      accesskit_node_set_numeric_value(an, (double)nd->num);
      accesskit_node_set_min_numeric_value(an, (double)nd->min);
      accesskit_node_set_max_numeric_value(an, (double)nd->max);
      accesskit_node_set_numeric_value_step(an, (double)nd->step);
      accesskit_node_add_action(an, ACCESSKIT_ACTION_INCREMENT);
      accesskit_node_add_action(an, ACCESSKIT_ACTION_DECREMENT);
      accesskit_node_add_action(an, ACCESSKIT_ACTION_SET_VALUE);
    }
    if (nd->flags & UI_NODE_FOCUSABLE) accesskit_node_add_action(an, ACCESSKIT_ACTION_FOCUS);
    if (nd->role >= UI_ROLE_BUTTON && nd->role != UI_ROLE_TEXT_FIELD &&
        nd->role != UI_ROLE_SLIDER)
      accesskit_node_add_action(an, ACCESSKIT_ACTION_CLICK);
    accesskit_tree_update_push_node(up, id_of(nd, i), an);
  }
  accesskit_tree_update_push_node(up, ROOT_ID, root);
  return up;
}

int vt_a11y_translate(int action, uint64_t target, double value, ui_at_request *out) {
  memset(out, 0, sizeof(*out));
  if ((target & ~0xFFFFFFFFull) != CONTROL_BASE) return 0; /* the window or text */
  out->id = (uint32_t)(target & 0xFFFFFFFFull);
  switch (action) {
    case ACCESSKIT_ACTION_CLICK: out->kind = UI_AT_CLICK; break;
    case ACCESSKIT_ACTION_FOCUS: out->kind = UI_AT_FOCUS; break;
    case ACCESSKIT_ACTION_INCREMENT: out->kind = UI_AT_INCREMENT; break;
    case ACCESSKIT_ACTION_DECREMENT: out->kind = UI_AT_DECREMENT; break;
    case ACCESSKIT_ACTION_SET_VALUE:
      out->kind = UI_AT_SET_VALUE;
      out->value = (float)value;
      break;
    default: return 0;
  }
  return 1;
}

/* ---- callbacks (Linux: on AccessKit's thread) ---------------------------- */

static struct accesskit_tree_update *on_activate(void *ud) {
  vt_a11y *a = (vt_a11y *)ud;
  struct accesskit_tree_update *up;
  mutex_lock(&a->lock);
  up = build(&a->snap);
  mutex_unlock(&a->lock);
  return up;
}

static struct accesskit_tree_update *on_update(void *ud) { return on_activate(ud); }

static void on_action(struct accesskit_action_request *req, void *ud) {
  vt_a11y *a = (vt_a11y *)ud;
  ui_at_request r;
  double v = 0.0;
  if (req->data.has_value && req->data.value.tag == ACCESSKIT_ACTION_DATA_NUMERIC_VALUE)
    v = req->data.value.numeric_value;
  if (vt_a11y_translate((int)req->action, req->target_node, v, &r)) {
    mutex_lock(&a->lock);
    if (a->qlen < QUEUE) {
      a->queue[(a->qhead + a->qlen) % QUEUE] = r;
      a->qlen++;
    }
    mutex_unlock(&a->lock);
    if (a->wake) a->wake();
  }
  accesskit_action_request_free(req);
}

#if defined(__linux__) && !defined(ACCESSKIT_MACOS)
static void on_deactivate(void *ud) { (void)ud; }
#endif

vt_a11y *vt_a11y_new(void *window, void (*wake)(void)) {
  vt_a11y *a = (vt_a11y *)calloc(1, sizeof(vt_a11y));
  if (!a) return NULL;
  mutex_init(&a->lock);
  a->wake = wake;
  a->snap.scale = 1.0f;
  (void)snprintf(a->snap.title, sizeof(a->snap.title), "VibeType");
#if defined(ACCESSKIT_MACOS)
  a->mac = window ? accesskit_macos_subclassing_adapter_for_window(window, on_activate, a,
                                                                    on_action, a)
                  : NULL;
#elif defined(_WIN32)
  a->win = window ? accesskit_windows_subclassing_adapter_new((HWND)window, on_activate, a,
                                                              on_action, a)
                  : NULL;
#elif defined(__linux__)
  (void)window;
  a->unix_ = accesskit_unix_adapter_new(on_activate, a, on_action, a, on_deactivate, a);
#else
  (void)window;
#endif
  return a;
}

void vt_a11y_free(vt_a11y *a) {
  if (!a) return;
#if defined(ACCESSKIT_MACOS)
  if (a->mac) accesskit_macos_subclassing_adapter_free(a->mac);
#elif defined(_WIN32)
  if (a->win) accesskit_windows_subclassing_adapter_free(a->win);
#elif defined(__linux__)
  if (a->unix_) accesskit_unix_adapter_free(a->unix_);
#endif
  mutex_free(&a->lock);
  free(a);
}

static uint64_t fnv(uint64_t h, const void *p, size_t n) {
  const unsigned char *b = (const unsigned char *)p;
  size_t i;
  for (i = 0; i < n; i++) {
    h ^= b[i];
    h *= 1099511628211ull;
  }
  return h;
}

void vt_a11y_update(vt_a11y *a, const ui_node *nodes, int n, uint32_t focus, const char *title,
                    float scale, float w, float h) {
  uint64_t hash = 1469598103934665603ull;
  if (!a) return;
  if (n > UI_NODES) n = UI_NODES;
  if (n < 0) n = 0;
  hash = fnv(hash, nodes, (size_t)n * sizeof(ui_node));
  hash = fnv(hash, &focus, sizeof(focus));
  hash = fnv(hash, title, strlen(title));
  hash = fnv(hash, &scale, sizeof(scale));
  hash = fnv(hash, &w, sizeof(w));
  hash = fnv(hash, &h, sizeof(h));
  if (hash == a->hash) return; /* nothing new to tell */
  a->hash = hash;
  mutex_lock(&a->lock);
  memcpy(a->snap.nodes, nodes, (size_t)n * sizeof(ui_node));
  a->snap.n = n;
  a->snap.focus = focus;
  (void)snprintf(a->snap.title, sizeof(a->snap.title), "%s", title);
  a->snap.scale = scale;
  a->snap.w = w;
  a->snap.h = h;
  mutex_unlock(&a->lock);
  /* the lock is free again: AccessKit calls on_update right here */
#if defined(ACCESSKIT_MACOS)
  if (a->mac) {
    struct accesskit_macos_queued_events *ev =
        accesskit_macos_subclassing_adapter_update_if_active(a->mac, on_update, a);
    if (ev) accesskit_macos_queued_events_raise(ev);
  }
#elif defined(_WIN32)
  if (a->win) {
    struct accesskit_windows_queued_events *ev =
        accesskit_windows_subclassing_adapter_update_if_active(a->win, on_update, a);
    if (ev) accesskit_windows_queued_events_raise(ev);
  }
#elif defined(__linux__)
  if (a->unix_) accesskit_unix_adapter_update_if_active(a->unix_, on_update, a);
#endif
}

void vt_a11y_window_focus(vt_a11y *a, int focused) {
  if (!a || a->focused == focused) return;
  a->focused = focused;
#if defined(ACCESSKIT_MACOS)
  /* the subclassing adapter follows the window itself */
#elif defined(__linux__)
  if (a->unix_) accesskit_unix_adapter_update_window_focus_state(a->unix_, focused != 0);
#endif
}

void vt_a11y_window_bounds(vt_a11y *a, double ox, double oy, double ow, double oh, double ix,
                           double iy, double iw, double ih) {
#if defined(__linux__) && !defined(ACCESSKIT_MACOS)
  if (a && a->unix_) {
    struct accesskit_rect outer = {ox, oy, ox + ow, oy + oh}, inner = {ix, iy, ix + iw, iy + ih};
    accesskit_unix_adapter_set_root_window_bounds(a->unix_, outer, inner);
  }
#else
  (void)a, (void)ox, (void)oy, (void)ow, (void)oh, (void)ix, (void)iy, (void)iw, (void)ih;
#endif
}

int vt_a11y_poll(vt_a11y *a, ui_at_request *out) {
  int got = 0;
  if (!a) return 0;
  mutex_lock(&a->lock);
  if (a->qlen > 0) {
    *out = a->queue[a->qhead];
    a->qhead = (a->qhead + 1) % QUEUE;
    a->qlen--;
    got = 1;
  }
  mutex_unlock(&a->lock);
  return got;
}

char *vt_a11y_describe(const ui_node *nodes, int n, uint32_t focus, const char *title) {
  snapshot *s = (snapshot *)calloc(1, sizeof(snapshot));
  struct accesskit_tree_update *up;
  char *out;
  if (!s) return NULL;
  if (n > UI_NODES) n = UI_NODES;
  memcpy(s->nodes, nodes, (size_t)(n > 0 ? n : 0) * sizeof(ui_node));
  s->n = n;
  s->focus = focus;
  s->scale = 1.0f;
  s->w = 1280.0f;
  s->h = 840.0f;
  (void)snprintf(s->title, sizeof(s->title), "%s", title);
  up = build(s);
  free(s);
  out = accesskit_tree_update_debug(up);
  accesskit_tree_update_free(up);
  return out;
}

void vt_a11y_string_free(char *s) {
  if (s) accesskit_string_free(s);
}

#else /* no AccessKit: nothing to tell */

vt_a11y *vt_a11y_new(void *window, void (*wake)(void)) {
  (void)window, (void)wake;
  return NULL;
}
void vt_a11y_free(vt_a11y *a) { (void)a; }
void vt_a11y_update(vt_a11y *a, const ui_node *nodes, int n, uint32_t focus, const char *title,
                    float scale, float w, float h) {
  (void)a, (void)nodes, (void)n, (void)focus, (void)title, (void)scale, (void)w, (void)h;
}
void vt_a11y_window_focus(vt_a11y *a, int focused) { (void)a, (void)focused; }
void vt_a11y_window_bounds(vt_a11y *a, double ox, double oy, double ow, double oh, double ix,
                           double iy, double iw, double ih) {
  (void)a, (void)ox, (void)oy, (void)ow, (void)oh, (void)ix, (void)iy, (void)iw, (void)ih;
}
int vt_a11y_poll(vt_a11y *a, ui_at_request *out) {
  (void)a, (void)out;
  return 0;
}
char *vt_a11y_describe(const ui_node *nodes, int n, uint32_t focus, const char *title) {
  (void)nodes, (void)n, (void)focus, (void)title;
  return NULL;
}
void vt_a11y_string_free(char *s) { (void)s; }
int vt_a11y_translate(int action, uint64_t target, double value, ui_at_request *out) {
  (void)action, (void)target, (void)value;
  memset(out, 0, sizeof(*out));
  return 0;
}

#endif
