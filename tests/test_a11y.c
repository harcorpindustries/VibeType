/* Keyboard and screen-reader access, without a GPU or window:
 *  - every control on every page has a role, a name and a target of at
 *    least 24 x 24 px (WCAG 2.2 2.5.8), and none is dropped;
 *  - Tab and Shift+Tab reach every control, in order, and come round;
 *  - Enter and Space press, arrows and Home/End move a slider;
 *  - a screen reader's requests (press, focus, set a value) work;
 *  - an open panel hides the page behind it from both;
 *  - on Practice, Shift+Tab leaves typing and Esc goes back. */
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "a11y.h"
#include "app.h"
#include "canvas.h"
#include "font.h"
#include "sys.h"
#include "vt_test.h"

#if defined(VT_HAVE_ACCESSKIT)
#include <accesskit.h>
#endif

static vt_fonts g_fonts;
static vt_canvas g_cv;
static double g_t = 1.0;

static void frame_with(vt_app *a, unsigned keys, const char *text) {
  vt_ui_input in;
  memset(&in, 0, sizeof(in));
  in.mx = in.my = -100.0f;
  in.time = g_t;
  in.keys = keys;
  for (; text && *text && in.ntext < 32; text++) in.text[in.ntext++] = (uint32_t)(unsigned char)*text;
  cv_begin(&g_cv, (float)VT_UI_DEFAULT_WIDTH, (float)VT_UI_DEFAULT_HEIGHT, 1.0f);
  vt_app_frame(a, &g_cv, &in, (float)VT_UI_DEFAULT_WIDTH, (float)VT_UI_DEFAULT_HEIGHT);
  g_t += 0.05;
}

static void frame(vt_app *a) { frame_with(a, 0, NULL); }

/* Lets a screen reader's request act in the next frame. */
static void at(vt_app *a, int kind, uint32_t id, float value) {
  a->ui.at.kind = kind;
  a->ui.at.id = id;
  a->ui.at.value = value;
  frame(a);
}

static const ui_node *find_role(const vt_app *a, int role, const char *name) {
  int i;
  for (i = 0; i < a->ui.nnodes; i++) {
    const ui_node *n = &a->ui.nodes[i];
    if (n->role == role && (!name || !strcmp(n->name, name))) return n;
  }
  return NULL;
}

static int focusable(const vt_app *a) {
  int i, k = 0;
  for (i = 0; i < a->ui.nnodes; i++)
    if ((a->ui.nodes[i].flags & UI_NODE_FOCUSABLE) && !(a->ui.nodes[i].flags & UI_NODE_HIDDEN)) k++;
  return k;
}

/* Every control: role, name, size; nothing dropped; ids unique. */
static void check_controls(const vt_app *a, int screen) {
  int i, j;
  VT_CHECK_EQ_INT(a->ui.dropped, 0);
  for (i = 0; i < a->ui.nnodes; i++) {
    const ui_node *n = &a->ui.nodes[i];
    if (!(n->flags & UI_NODE_FOCUSABLE)) continue;
    if (n->role < UI_ROLE_BUTTON || !n->name[0] || n->w < 24.0f || n->h < 24.0f)
      (void)fprintf(stderr, "screen %d: control %u role %d name \"%s\" %.0fx%.0f\n", screen,
                    (unsigned)n->id, n->role, n->name, (double)n->w, (double)n->h);
    VT_CHECK(n->role >= UI_ROLE_BUTTON);
    VT_CHECK(n->name[0] != '\0');
    VT_CHECK(n->w >= 24.0f && n->h >= 24.0f);
    for (j = i + 1; j < a->ui.nnodes; j++)
      if (a->ui.nodes[j].id == n->id) {
        (void)fprintf(stderr, "screen %d: id %u used twice (\"%s\", \"%s\")\n", screen,
                      (unsigned)n->id, n->name, a->ui.nodes[j].name);
        VT_CHECK(0);
      }
  }
}

/* Tab visits every control once and comes round; Shift+Tab goes back. */
static void check_tab_order(vt_app *a) {
  uint32_t seen[UI_NODES], first;
  int n = focusable(a), k, j;
  VT_CHECK(n > 0);
  if (n <= 0) return;
  for (k = 0; k < n; k++) {
    frame_with(a, UI_KEY_TAB, NULL);
    VT_CHECK(a->ui.focus != 0 && a->ui.focus_visible);
    seen[k] = a->ui.focus;
    for (j = 0; j < k; j++) VT_CHECK(seen[j] != seen[k]);
    VT_CHECK(ui_node_find(&a->ui, a->ui.focus) != NULL);
  }
  first = seen[0];
  frame_with(a, UI_KEY_TAB, NULL); /* round to the first again */
  VT_CHECK_EQ_INT((int)a->ui.focus, (int)first);
  frame_with(a, UI_KEY_BACKTAB, NULL);
  VT_CHECK_EQ_INT((int)a->ui.focus, (int)seen[n - 1]);
  frame_with(a, UI_KEY_ESCAPE, NULL); /* Esc leaves the controls */
  VT_CHECK_EQ_INT((int)a->ui.focus, 0);
  VT_CHECK(!a->ui.focus_visible);
}

int main(void) {
  static const char *cfg = "[settings]\nwindow_ms = 50\nmin_overlap_ms = 30\n"
                           "[[chord]]\nkeys = \"t+h+;\"\noutput = \"the\"\n"
                           "[[chord]]\nkeys = \"a+n+d\"\noutput = \"and\"\n";
  char dir[600], path[1200];
  vt_app *a = (vt_app *)calloc(1, sizeof(vt_app));
  const ui_node *n;
  int s;

  VT_CHECK_EQ_INT(vt_fonts_build_from(&g_fonts, 1.0f, VT_FONTS_BUILTIN), 0);
  g_cv.fonts = &g_fonts;
#if defined(_WIN32)
  snprintf(dir, sizeof(dir), "%s\\vt-a11y-%u", getenv("TEMP") ? getenv("TEMP") : ".",
           (unsigned)time(NULL));
  snprintf(path, sizeof(path), "%s\\chords.toml", dir);
#else
  snprintf(dir, sizeof(dir), "/tmp/vt-a11y-%u", (unsigned)time(NULL));
  snprintf(path, sizeof(path), "%s/chords.toml", dir);
#endif
  vt_mkdirs(dir);
  VT_CHECK_EQ_INT(vt_write_file(path, cfg, strlen(cfg)), 0);
  vt_app_init(a, path, "/nonexistent/vibetype-test.sock");
  a->next_poll = 1e12;
  a->next_checks = 1e12;

  /* every page: names, roles, sizes, and the Tab order */
  for (s = 0; s < VT_SCREEN_COUNT; s++) {
    a->screen = s;
    frame(a);
    frame(a);
    check_controls(a, s);
    /* the top bar's tabs are there, and the current one is selected */
    n = find_role(a, UI_ROLE_TAB, NULL);
    VT_CHECK(n != NULL);
    if (s == VT_SCREEN_PRACTICE || s == VT_SCREEN_SPEED) {
      /* typing first: Shift+Tab is the way in */
      VT_CHECK(vt_app_captures_keys(a));
      frame_with(a, UI_KEY_BACKTAB, NULL);
      VT_CHECK(a->ui.focus != 0 && a->ui.focus_visible);
      VT_CHECK(!vt_app_captures_keys(a));
      frame_with(a, UI_KEY_ESCAPE, NULL);
      VT_CHECK(vt_app_captures_keys(a));
      VT_CHECK_EQ_INT(a->screen, s); /* Esc only left the controls */
      continue;
    }
    check_tab_order(a);
  }

  /* a tab, pressed by a screen reader, opens its page */
  a->screen = VT_SCREEN_HOME;
  frame(a);
  n = find_role(a, UI_ROLE_TAB, "Chords");
  VT_CHECK(n != NULL);
  if (n) {
    at(a, UI_AT_CLICK, n->id, 0.0f);
    frame(a);
    VT_CHECK_EQ_INT(a->screen, VT_SCREEN_CHORDS);
    n = find_role(a, UI_ROLE_TAB, "Chords");
    VT_CHECK(n && (n->flags & UI_NODE_SELECTED));
  }

  /* Settings: a switch by Enter and Space, a slider by keys and requests */
  a->screen = VT_SCREEN_SETTINGS;
  frame(a);
  frame(a);
  n = find_role(a, UI_ROLE_SWITCH, NULL);
  VT_CHECK(n != NULL);
  if (n) {
    uint32_t id = n->id;
    int was = (n->flags & UI_NODE_TOGGLED) != 0;
    at(a, UI_AT_FOCUS, id, 0.0f);
    VT_CHECK_EQ_INT((int)a->ui.focus, (int)id);
    frame_with(a, UI_KEY_ENTER, NULL);
    frame(a);
    n = ui_node_find(&a->ui, id);
    VT_CHECK(n && ((n->flags & UI_NODE_TOGGLED) != 0) == !was);
    frame_with(a, 0, " ");
    frame(a);
    n = ui_node_find(&a->ui, id);
    VT_CHECK(n && ((n->flags & UI_NODE_TOGGLED) != 0) == was);
    at(a, UI_AT_CLICK, id, 0.0f);
    frame(a);
    n = ui_node_find(&a->ui, id);
    VT_CHECK(n && ((n->flags & UI_NODE_TOGGLED) != 0) == !was);
  }
  n = find_role(a, UI_ROLE_SLIDER, "Chord window, ms");
  VT_CHECK(n != NULL);
  if (n) {
    uint32_t id = n->id;
    VT_CHECK(n->flags & UI_NODE_NUMERIC);
    VT_CHECK(n->min == 20.0f && n->max == 200.0f);
    at(a, UI_AT_SET_VALUE, id, 120.0f);
    VT_CHECK(a->set_window > 119.0f && a->set_window < 121.0f);
    at(a, UI_AT_INCREMENT, id, 0.0f);
    VT_CHECK(a->set_window > 121.0f);
    at(a, UI_AT_FOCUS, id, 0.0f);
    frame_with(a, UI_KEY_HOME, NULL);
    VT_CHECK(a->set_window < 20.5f);
    frame_with(a, UI_KEY_END, NULL);
    VT_CHECK(a->set_window > 199.5f);
    frame_with(a, UI_KEY_LEFT, NULL);
    VT_CHECK(a->set_window < 199.5f);
    frame_with(a, UI_KEY_ESCAPE, NULL);
  }

  /* an open panel: the page behind is hidden and out of the Tab order */
  a->screen = VT_SCREEN_HOME;
  frame(a);
  frame_with(a, UI_KEY_PALETTE, NULL);
  frame(a);
  VT_CHECK(a->palette_open);
  n = find_role(a, UI_ROLE_TAB, "Chords");
  VT_CHECK(n && (n->flags & UI_NODE_HIDDEN) && !(n->flags & UI_NODE_FOCUSABLE));
  VT_CHECK(find_role(a, UI_ROLE_TEXT_FIELD, NULL) != NULL); /* the palette's box */
  VT_CHECK(focusable(a) >= 1);
  frame_with(a, UI_KEY_ESCAPE, NULL);
  frame(a);
  if (a->palette_open) frame_with(a, UI_KEY_ESCAPE, NULL);
  VT_CHECK(!a->palette_open);

  /* What a screen reader is told (with AccessKit). */
  {
    char *tree = vt_a11y_describe(a->ui.nodes, a->ui.nnodes, a->ui.focus, a->title);
    ui_at_request r;
#if defined(VT_HAVE_ACCESSKIT)
    VT_CHECK(tree != NULL);
    if (tree) {
      VT_CHECK(strstr(tree, "Chords") != NULL);
      VT_CHECK(strstr(tree, "Tab") != NULL);
    }
    VT_CHECK(vt_a11y_translate(ACCESSKIT_ACTION_CLICK, vt_a11y_node_id(42u), 0.0, &r));
    VT_CHECK_EQ_INT(r.kind, UI_AT_CLICK);
    VT_CHECK_EQ_INT((int)r.id, 42);
    VT_CHECK(vt_a11y_translate(ACCESSKIT_ACTION_SET_VALUE, vt_a11y_node_id(7u), 55.0, &r));
    VT_CHECK_EQ_INT(r.kind, UI_AT_SET_VALUE);
    VT_CHECK(r.value > 54.9f && r.value < 55.1f);
    VT_CHECK(!vt_a11y_translate(ACCESSKIT_ACTION_CLICK, 1u, 0.0, &r)); /* the window */
#else
    VT_CHECK(tree == NULL);
    VT_CHECK(!vt_a11y_translate(0, vt_a11y_node_id(42u), 0.0, &r));
#endif
    vt_a11y_string_free(tree);
  }

  vt_app_shutdown(a);
  free(a);
  cv_free(&g_cv);
  vt_fonts_free(&g_fonts);
  remove(path);
  VT_TEST_MAIN_END();
}
