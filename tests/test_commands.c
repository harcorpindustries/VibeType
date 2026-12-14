/* Menus, shortcuts and dialogs, without a GPU or window:
 *  - each command goes where it says (pages, palette, shortcuts, About);
 *  - the window's menu (Windows, Linux) opens from the keyboard, moves with
 *    the arrows, runs an item with Enter and closes with Esc; with a menu
 *    bar (macOS) it is not drawn;
 *  - text fields select all, cut, copy and paste, one line at a time;
 *  - Import and Export ask for the system's dialog and act on its answer,
 *    and fall back to the window's own way where there is none;
 *  - the desktop zoom follows the window's size, in steps, within its limits. */
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "app.h"
#include "canvas.h"
#include "font.h"
#include "sys.h"
#include "vibetype/version.h"
#include "vt_test.h"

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

static const ui_node *node(const vt_app *a, int role, const char *name) {
  int i;
  for (i = 0; i < a->ui.nnodes; i++) {
    const ui_node *n = &a->ui.nodes[i];
    if ((role == 0 || n->role == role) && (!name || !strcmp(n->name, name)) &&
        !(n->flags & UI_NODE_HIDDEN))
      return n;
  }
  return NULL;
}

static int has_text(const vt_app *a, const char *s) {
  int i;
  for (i = 0; i < a->ui.nnodes; i++)
    if (strstr(a->ui.nodes[i].name, s)) return 1;
  return 0;
}

int main(void) {
  static const char *cfg = "[settings]\nwindow_ms = 50\nmin_overlap_ms = 30\n"
                           "[[chord]]\nkeys = \"t+h+e\"\noutput = \"the\"\n";
  static const char *more = "keys,output\na+n+d,and\nf+o+r,for\n";
  char dir[600], path[1200], csv[1200], out[1200], *text;
  vt_app *a = (vt_app *)calloc(1, sizeof(vt_app));
  const ui_node *n;
  size_t before, len;
  int s;

  /* desktop zoom: the default window draws at 0.8, small windows no
   * smaller than the minimum, big ones no bigger than the maximum, and the
   * smallest window still has room for the smallest layout */
  VT_CHECK(vt_ui_zoom((float)VT_UI_DEFAULT_WIDTH, (float)VT_UI_DEFAULT_HEIGHT) > 0.799f);
  VT_CHECK(vt_ui_zoom((float)VT_UI_DEFAULT_WIDTH, (float)VT_UI_DEFAULT_HEIGHT) < 0.801f);
  VT_CHECK(vt_ui_zoom(300.0f, 200.0f) == VT_UI_ZOOM_MIN);
  VT_CHECK(vt_ui_zoom(5120.0f, 2880.0f) == VT_UI_ZOOM_MAX);
  VT_CHECK(vt_ui_zoom(1440.0f, 2000.0f) > 0.899f - VT_UI_ZOOM_STEP); /* the narrow side decides */
  VT_CHECK(vt_ui_zoom(1440.0f, 2000.0f) < 0.901f);
  VT_CHECK((float)VT_UI_MIN_WINDOW_W / VT_UI_ZOOM_MIN >= (float)VT_UI_MIN_WIDTH - 0.5f);
  VT_CHECK((float)VT_UI_MIN_WINDOW_H / VT_UI_ZOOM_MIN >= (float)VT_UI_MIN_HEIGHT - 0.5f);
  VT_CHECK(VT_UI_ZOOM_MIN * (float)HARC_SIZE_TAP_SM >= 24.0f); /* WCAG 2.2 target size */

  VT_CHECK_EQ_INT(vt_fonts_build_from(&g_fonts, 1.0f, VT_FONTS_BUILTIN), 0);
  g_cv.fonts = &g_fonts;
#if defined(_WIN32)
  snprintf(dir, sizeof(dir), "%s\\vt-cmd-%u", getenv("TEMP") ? getenv("TEMP") : ".",
           (unsigned)time(NULL));
  snprintf(path, sizeof(path), "%s\\chords.toml", dir);
  snprintf(csv, sizeof(csv), "%s\\more.csv", dir);
  snprintf(out, sizeof(out), "%s\\out.csv", dir);
#else
  snprintf(dir, sizeof(dir), "/tmp/vt-cmd-%u", (unsigned)time(NULL));
  snprintf(path, sizeof(path), "%s/chords.toml", dir);
  snprintf(csv, sizeof(csv), "%s/more.csv", dir);
  snprintf(out, sizeof(out), "%s/out.csv", dir);
#endif
  vt_mkdirs(dir);
  VT_CHECK_EQ_INT(vt_write_file(path, cfg, strlen(cfg)), 0);
  VT_CHECK_EQ_INT(vt_write_file(csv, more, strlen(more)), 0);
  vt_app_init(a, path, "/nonexistent/vibetype-test.sock");
  a->next_poll = 1e12;
  a->next_checks = 1e12;
  frame(a);

  /* Pages: Cmd/Ctrl+1 to 6, and they close the palette on the way */
  for (s = 0; s < VT_SCREEN_COUNT; s++) {
    vt_app_command(a, VT_CMD_PALETTE);
    frame(a);
    VT_CHECK(a->palette_open);
    vt_app_command(a, VT_CMD_PAGE + s);
    frame(a);
    VT_CHECK_EQ_INT(a->screen, s);
    VT_CHECK(!a->palette_open);
  }

  /* Text fields: select all, copy, paste (one line), cut */
  a->screen = VT_SCREEN_HOME;
  vt_app_command(a, VT_CMD_PALETTE);
  frame(a);
  frame_with(a, 0, "abc");
  VT_CHECK_EQ_STR(a->palette_q, "abc");
  vt_app_command(a, VT_CMD_COPY); /* nothing selected: nothing copied */
  frame(a);
  VT_CHECK(!a->ui.clip_ready);
  vt_app_command(a, VT_CMD_SELECT_ALL);
  frame(a);
  vt_app_command(a, VT_CMD_COPY);
  frame(a);
  VT_CHECK(a->ui.clip_ready);
  VT_CHECK_EQ_STR(a->ui.clip_out, "abc");
  a->ui.clip_ready = 0;
  (void)snprintf(a->ui.clip_in, sizeof(a->ui.clip_in), "x\r\ny\tz");
  vt_app_command(a, VT_CMD_PASTE); /* replaces the selection */
  frame(a);
  VT_CHECK_EQ_STR(a->palette_q, "x y z");
  vt_app_command(a, VT_CMD_PASTE); /* at the caret */
  frame(a);
  VT_CHECK_EQ_STR(a->palette_q, "x y zx y z");
  vt_app_command(a, VT_CMD_SELECT_ALL);
  frame(a);
  vt_app_command(a, VT_CMD_CUT);
  frame(a);
  VT_CHECK_EQ_STR(a->palette_q, "");
  VT_CHECK_EQ_STR(a->ui.clip_out, "x y zx y z");
  frame_with(a, UI_KEY_ESCAPE, NULL);
  VT_CHECK(!a->palette_open);

  /* The window's menu, by keyboard (Windows and Linux: no menu bar) */
  a->has_menu_bar = 0;
  frame(a);
  VT_CHECK(node(a, UI_ROLE_BUTTON, "Main menu") != NULL);
  vt_app_command(a, VT_CMD_MENU); /* F10 */
  frame(a);
  frame(a);
  VT_CHECK(a->menu_open);
  n = node(a, UI_ROLE_MENU_ITEM, "Import chords\xe2\x80\xa6");
  VT_CHECK(n && n->id == a->ui.focus && a->ui.focus_visible);
  VT_CHECK(n && n->value[0] != '\0'); /* its shortcut, for screen readers */
  VT_CHECK(node(a, UI_ROLE_TAB, "Chords") == NULL); /* the page behind is hidden */
  frame_with(a, UI_KEY_DOWN, NULL);
  frame_with(a, UI_KEY_DOWN, NULL);
  frame_with(a, UI_KEY_DOWN, NULL);
  n = node(a, UI_ROLE_MENU_ITEM, "Keyboard shortcuts");
  VT_CHECK(n && n->id == a->ui.focus);
  frame_with(a, UI_KEY_ENTER, NULL);
  frame(a);
  VT_CHECK(!a->menu_open);
  VT_CHECK(a->shortcuts_open);
  VT_CHECK(has_text(a, "Tab"));
  VT_CHECK(node(a, UI_ROLE_BUTTON, "Close") != NULL);
  frame_with(a, UI_KEY_ESCAPE, NULL);
  VT_CHECK(!a->shortcuts_open);
  vt_app_command(a, VT_CMD_MENU); /* Esc closes the menu */
  frame(a);
  VT_CHECK(a->menu_open);
  frame_with(a, UI_KEY_ESCAPE, NULL);
  VT_CHECK(!a->menu_open);

  /* About */
  vt_app_command(a, VT_CMD_ABOUT);
  frame(a);
  VT_CHECK(a->about_open);
  VT_CHECK(has_text(a, "Version " VT_VERSION_STRING));
  VT_CHECK(has_text(a, VT_VENDOR));
  VT_CHECK(a->ui.flat); /* its buttons paint on the panel, not the page under it */
  frame_with(a, UI_KEY_ESCAPE, NULL);
  VT_CHECK(!a->about_open);
  frame(a);
  VT_CHECK(!a->ui.flat); /* no panel: lenses show the page again */

  /* macOS: the menu bar has it all, so no menu button */
  a->has_menu_bar = 1;
  frame(a);
  VT_CHECK(node(a, UI_ROLE_BUTTON, "Main menu") == NULL);
  vt_app_command(a, VT_CMD_MENU);
  VT_CHECK(!a->menu_open);

  /* Import with the system's dialog: chosen, cancelled, missing */
  a->native_dialogs = 1;
  before = a->dict.n_entries;
  vt_app_command(a, VT_CMD_IMPORT);
  VT_CHECK_EQ_INT(a->screen, VT_SCREEN_CHORDS);
  VT_CHECK_EQ_INT(vt_app_take_dialog(a), VT_DIALOG_OPEN);
  VT_CHECK_EQ_INT(vt_app_take_dialog(a), VT_DIALOG_NONE); /* asked once */
  vt_app_dialog_done(a, VT_DIALOG_OPEN, 0, ""); /* cancelled */
  frame(a);
  VT_CHECK_EQ_INT((int)a->dict.n_entries, (int)before);
  VT_CHECK(!a->import_open);
  vt_app_dialog_done(a, VT_DIALOG_OPEN, 1, csv);
  frame(a);
  VT_CHECK_EQ_INT((int)a->dict.n_entries, (int)before + 2);

  /* Export with the system's dialog, to the chosen path */
  vt_app_command(a, VT_CMD_EXPORT_CSV);
  VT_CHECK_EQ_INT(vt_app_take_dialog(a), VT_DIALOG_SAVE_CSV);
  vt_app_dialog_done(a, VT_DIALOG_SAVE_CSV, 1, out);
  text = vt_read_file(out, &len);
  VT_CHECK(text != NULL);
  if (text) {
    VT_CHECK(strstr(text, "a+n+d") != NULL);
    free(text);
  }

  /* No dialog on this system: the Import panel instead, from then on */
  vt_app_command(a, VT_CMD_IMPORT);
  VT_CHECK_EQ_INT(vt_app_take_dialog(a), VT_DIALOG_OPEN);
  vt_app_dialog_done(a, VT_DIALOG_OPEN, -1, NULL);
  VT_CHECK(a->import_open);
  VT_CHECK(!a->native_dialogs);
  frame_with(a, UI_KEY_ESCAPE, NULL);
  VT_CHECK(!a->import_open);
  vt_app_command(a, VT_CMD_IMPORT);
  VT_CHECK_EQ_INT(vt_app_take_dialog(a), VT_DIALOG_NONE);
  VT_CHECK(a->import_open);

  vt_app_shutdown(a);
  free(a);
  cv_free(&g_cv);
  vt_fonts_free(&g_fonts);
  remove(out);
  remove(csv);
  remove(path);
  VT_TEST_MAIN_END();
}
