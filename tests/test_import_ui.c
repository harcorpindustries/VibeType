/* Import, export and Undo in the window, without a GPU: exports never
 * overwrite, an import adds only what is new, and Undo (button or
 * Cmd/Ctrl+Z) puts the chord file back after an import or a delete, but
 * not over a change made since. */
#include <stdlib.h>
#include <time.h>

#include "app.h"
#include "canvas.h"
#include "font.h"
#include "sys.h"
#include "vt_test.h"

static vt_fonts g_fonts;
static vt_canvas g_cv;

#define W 1120.0f
#define H 740.0f

static void frame_in(vt_app *a, const vt_ui_input *in) {
  cv_begin(&g_cv, W, H, 1.0f);
  vt_app_frame(a, &g_cv, in, W, H);
}

static void frame_with(vt_app *a, double t, unsigned keys, const char *text) {
  vt_ui_input in;
  memset(&in, 0, sizeof(in));
  in.mx = in.my = -100.0f;
  in.time = t;
  in.keys = keys;
  for (; text && *text && in.ntext < 32; text++) in.text[in.ntext++] = (uint32_t)(unsigned char)*text;
  frame_in(a, &in);
}

static void frame(vt_app *a, double t) { frame_with(a, t, 0, NULL); }

/* Types text into whatever has focus, a few letters a frame. */
static void type_text(vt_app *a, double t, const char *text) {
  char chunk[24];
  size_t n = strlen(text), i;
  for (i = 0; i < n; i += 20) {
    snprintf(chunk, sizeof(chunk), "%.20s", text + i);
    frame_with(a, t, 0, chunk);
  }
}

static void click(vt_app *a, double t, float x, float y) {
  vt_ui_input in;
  memset(&in, 0, sizeof(in));
  in.mx = x;
  in.my = y;
  in.time = t;
  frame_in(a, &in); /* hover */
  in.mouse_down = in.mouse_pressed = 1;
  frame_in(a, &in);
  in.mouse_pressed = 0;
  in.mouse_down = 0;
  in.mouse_released = 1;
  frame_in(a, &in);
}

/* The chord file read again (palette: Reload the chord file). */
static void reload(vt_app *a, double t) {
  frame_with(a, t, UI_KEY_PALETTE, NULL);
  frame_with(a, t, 0, "reload the chord");
  frame_with(a, t, UI_KEY_ENTER, NULL);
}

static int same_file(const char *path, const char *text) {
  char *now = vt_read_file(path, NULL);
  int same = now && !strcmp(now, text);
  free(now);
  return same;
}

int main(void) {
  char dir[600], path[1200], in_csv[1200], out[1200], out2[1200];
  static const char *cfg = "[settings]\nwindow_ms = 60\n\n"
                           "[[chord]]\nkeys = \"t+h+e\"\noutput = \"the\"\n\n"
                           "[[chord]]\nkeys = \"a+n+d\"\noutput = \"and\"\n\n"
                           "[[chord]]\nkeys = \"f+o+r\"\noutput = \"for\"\n";
  static const char *csv = "keys,output\nt+h+e,theirs\nw+e,we\nw+i+t+h,with\nq,bad\n";
  char *orig;
  vt_app *a = (vt_app *)calloc(1, sizeof(vt_app));
  double t = 1.0;
  FILE *f;

  VT_CHECK_EQ_INT(vt_fonts_build_from(&g_fonts, 1.0f, VT_FONTS_BUILTIN), 0);
  g_cv.fonts = &g_fonts;
#if defined(_WIN32)
  snprintf(dir, sizeof(dir), "%s\\vt-import-%u", getenv("TEMP") ? getenv("TEMP") : ".",
           (unsigned)time(NULL));
  snprintf(path, sizeof(path), "%s\\chords.toml", dir);
  snprintf(in_csv, sizeof(in_csv), "%s\\theirs.csv", dir);
#else
  snprintf(dir, sizeof(dir), "/tmp/vt-import-%u", (unsigned)time(NULL));
  snprintf(path, sizeof(path), "%s/chords.toml", dir);
  snprintf(in_csv, sizeof(in_csv), "%s/theirs.csv", dir);
#endif
  vt_mkdirs(dir);
  VT_CHECK_EQ_INT(vt_write_file(path, cfg, strlen(cfg)), 0);
  VT_CHECK_EQ_INT(vt_write_file(in_csv, csv, strlen(csv)), 0);
  vt_app_init(a, path, "/nonexistent/vibetype-test.sock");
  VT_CHECK(a->export_dir[0] != '\0');
  snprintf(a->export_dir, sizeof(a->export_dir), "%s", dir);
  a->screen = VT_SCREEN_CHORDS;
  frame(a, t);
  VT_CHECK_EQ_INT(a->dict.n_entries, 3);

  /* ---- Export: a new file each time, never over an earlier one */
  VT_CHECK_EQ_INT(vt_app_export(a, 1, out, sizeof(out)), 0);
  VT_CHECK(strstr(out, "vibetype-chords.csv") != NULL);
  VT_CHECK(strstr(a->flash, "Exported 3 chords") != NULL);
  VT_CHECK(vt_file_exists(out));
  VT_CHECK_EQ_INT(vt_app_export(a, 1, out2, sizeof(out2)), 0);
  VT_CHECK(strstr(out2, "vibetype-chords-2.csv") != NULL);
  remove(out2);
  VT_CHECK_EQ_INT(vt_app_export(a, 0, out2, sizeof(out2)), 0);
  VT_CHECK(strstr(out2, "vibetype-chords.toml") != NULL);
  {
    char *txt = vt_read_file(out2, NULL);
    VT_CHECK(txt && strstr(txt, "[[chord]]") && strstr(txt, "\"a+n+d\""));
    free(txt);
  }
  remove(out2);
  frame(a, t);

  /* ---- Import: only the new chords, and what was skipped */
  orig = vt_read_file(path, NULL);
  VT_CHECK(orig != NULL);
  VT_CHECK_EQ_INT(vt_app_import(a, in_csv), 2);
  VT_CHECK_EQ_INT(a->screen, VT_SCREEN_CHORDS);
  VT_CHECK_EQ_INT(a->dict.n_entries, 5);
  VT_CHECK(strstr(a->undo_msg, "Imported 2 chords from theirs.csv") != NULL);
  VT_CHECK(strstr(a->flash, "1 already yours") != NULL);
  VT_CHECK(strstr(a->flash, "1 could not be used") != NULL);
  frame(a, t); /* the undo bar */
  VT_CHECK(a->undo_before != NULL);
  VT_CHECK(vt_app_next_wakeup(a) <= a->undo_until);
  /* Cmd/Ctrl+Z: as it was */
  frame_with(a, t, UI_KEY_UNDO, NULL);
  VT_CHECK(same_file(path, orig));
  VT_CHECK_EQ_INT(a->dict.n_entries, 3);
  VT_CHECK(a->undo_before == NULL);
  VT_CHECK(strstr(a->flash, "Undone") != NULL);
  VT_CHECK_EQ_INT(vt_app_undo(a), -1); /* nothing more to undo */

  /* Nothing new: nothing to undo either */
  VT_CHECK_EQ_INT(vt_app_import(a, in_csv), 2);
  VT_CHECK_EQ_INT(vt_app_import(a, in_csv), 0);
  VT_CHECK(strstr(a->flash, "Nothing new") != NULL);
  VT_CHECK(a->undo_before != NULL); /* the first one's Undo is still there */
  VT_CHECK_EQ_INT(vt_app_undo(a), 0);
  VT_CHECK(same_file(path, orig));

  /* A change made since: not undone over it */
  VT_CHECK_EQ_INT(vt_app_import(a, in_csv), 2);
  f = fopen(path, "ab");
  VT_CHECK(f != NULL);
  if (f) {
    fputs("\n[[chord]]\nkeys = \"y+o+u\"\noutput = \"you\"\n", f);
    fclose(f);
  }
  VT_CHECK_EQ_INT(vt_app_undo(a), -1);
  VT_CHECK(strstr(a->flash, "changed since") != NULL);
  VT_CHECK_EQ_INT(vt_write_file(path, orig, strlen(orig)), 0);
  t += 1.0;
  reload(a, t);
  VT_CHECK_EQ_INT(a->dict.n_entries, 3);

  /* Undo lasts ten seconds */
  VT_CHECK_EQ_INT(vt_app_import(a, in_csv), 2);
  t += 11.0;
  frame(a, t);
  VT_CHECK(a->undo_before == NULL);
  VT_CHECK_EQ_INT(vt_app_undo(a), -1);
  VT_CHECK_EQ_INT(a->dict.n_entries, 5);
  VT_CHECK_EQ_INT(vt_write_file(path, orig, strlen(orig)), 0);
  t += 1.0;
  reload(a, t);
  VT_CHECK_EQ_INT(a->dict.n_entries, 3);

  /* Errors are told, and change nothing */
  VT_CHECK_EQ_INT(vt_app_import(a, "/nonexistent/chords.csv"), -1);
  VT_CHECK(strstr(a->flash, "Not imported") != NULL);
  VT_CHECK(same_file(path, orig));

  /* ---- Delete a chord (the x on its row), then Undo */
  t += 1.0;
  frame(a, t);
  t += 1.0;
  frame(a, t); /* the page has settled */
  /* first row: the list starts below the add form, which starts under
   * the top bar; the x is 17 px from the right edge of the content (the
   * page, which has no card, ends 28 px from the window's) */
  click(a, t, W - 28.0f - 17.0f, VT_UI_PAGE_TOP + VT_UI_FORM_H + 16.0f + 50.0f + 20.0f);
  VT_CHECK_EQ_INT(a->dict.n_entries, 2);
  VT_CHECK(strstr(a->undo_msg, "Removed t+h+e") != NULL);
  VT_CHECK(!same_file(path, orig));
  frame(a, t);
  frame_with(a, t, UI_KEY_UNDO, NULL);
  VT_CHECK(same_file(path, orig));
  VT_CHECK_EQ_INT(a->dict.n_entries, 3);

  /* ---- The Import panel: from the palette, a path typed in, Enter */
  frame_with(a, t, UI_KEY_PALETTE, NULL);
  VT_CHECK(a->palette_open);
  frame_with(a, t, 0, "import chords");
  frame_with(a, t, UI_KEY_ENTER, NULL);
  VT_CHECK(!a->palette_open);
  VT_CHECK(a->import_open);
  VT_CHECK(!vt_app_captures_keys(a));
  frame(a, t);
  {
    char quoted[1300];
    snprintf(quoted, sizeof(quoted), "\"%s\"", in_csv); /* as a file manager copies it */
    type_text(a, t, quoted);
  }
  VT_CHECK(strstr(a->f_import, "theirs.csv") != NULL);
  frame_with(a, t, UI_KEY_ENTER, NULL);
  VT_CHECK(!a->import_open);
  VT_CHECK_EQ_INT(a->dict.n_entries, 5);
  VT_CHECK_EQ_INT(a->f_import[0], '\0');
  VT_CHECK_EQ_INT(vt_app_undo(a), 0);
  VT_CHECK_EQ_INT(a->dict.n_entries, 3);
  /* a bad path keeps the panel open and says why */
  frame_with(a, t, UI_KEY_PALETTE, NULL);
  frame_with(a, t, 0, "import chords");
  frame_with(a, t, UI_KEY_ENTER, NULL);
  type_text(a, t, "/nonexistent/x.csv");
  frame_with(a, t, UI_KEY_ENTER, NULL);
  VT_CHECK(a->import_open);
  VT_CHECK(strstr(a->flash, "Not imported") != NULL);
  frame(a, t);
  frame_with(a, t, UI_KEY_ESCAPE, NULL);
  VT_CHECK(!a->import_open);

  /* ---- A file dropped on the window, from any page */
  a->screen = VT_SCREEN_STATS;
  frame(a, t);
  vt_app_drop(a, in_csv);
  VT_CHECK_EQ_INT(a->screen, VT_SCREEN_CHORDS);
  VT_CHECK_EQ_INT(a->dict.n_entries, 5);
  frame(a, t);
  VT_CHECK_EQ_INT(vt_app_undo(a), 0);
  VT_CHECK(same_file(path, orig));

  /* ---- A dropped file with chords that run things: those wait for a yes */
  {
    char risky[1200];
    static const char *rcsv = "keys,output,action\nj+k,echo dropped,shell\nw+e,we,text\n";
#if defined(_WIN32)
    snprintf(risky, sizeof(risky), "%s\\risky.csv", dir);
#else
    snprintf(risky, sizeof(risky), "%s/risky.csv", dir);
#endif
    VT_CHECK_EQ_INT(vt_write_file(risky, rcsv, strlen(rcsv)), 0);
    vt_app_drop(a, risky);
    VT_CHECK_EQ_INT(a->dict.n_entries, 4); /* only "we" */
    VT_CHECK(a->import_open && a->import_cmds != NULL);
    VT_CHECK_EQ_INT(a->n_import_cmds, 1);
    VT_CHECK(a->import_cmds && strstr(a->import_cmds, "echo dropped") != NULL);
    {
      char *txt = vt_read_file(path, NULL);
      VT_CHECK(txt && !strstr(txt, "echo dropped"));
      free(txt);
    }
    frame(a, t); /* the panel shows them */
    VT_CHECK(a->import_open);
    frame_with(a, t, UI_KEY_ESCAPE, NULL); /* leave them out */
    VT_CHECK(!a->import_open && a->import_cmds == NULL);
    VT_CHECK(a->undo_before != NULL); /* the import can still be undone */
    /* dropped again, and this time yes */
    vt_app_drop(a, risky);
    VT_CHECK(a->import_open && a->import_cmds != NULL);
    frame(a, t);
    VT_CHECK_EQ_INT(vt_app_import_commands(a), 1);
    VT_CHECK(!a->import_open && a->import_cmds == NULL);
    VT_CHECK_EQ_INT(a->dict.n_entries, 5);
    {
      char *txt = vt_read_file(path, NULL);
      VT_CHECK(txt && strstr(txt, "echo dropped"));
      free(txt);
    }
    /* opening the panel yourself never shows an old list */
    vt_app_drop(a, risky); /* nothing new now */
    VT_CHECK(a->import_cmds == NULL);
    /* a folder is not a chord list */
    vt_app_drop(a, dir);
    VT_CHECK(strstr(a->flash, "not a file") != NULL);
    VT_CHECK_EQ_INT(vt_write_file(path, orig, strlen(orig)), 0);
    reload(a, t);
    VT_CHECK_EQ_INT(a->dict.n_entries, 3);
    remove(risky);
  }

  /* ---- Export from the palette */
  remove(out);
  frame_with(a, t, UI_KEY_PALETTE, NULL);
  frame_with(a, t, 0, "export chords as csv");
  frame_with(a, t, UI_KEY_ENTER, NULL);
  VT_CHECK(vt_file_exists(out));
  remove(out);

  free(orig);
  vt_app_shutdown(a);
  free(a);
  cv_free(&g_cv);
  vt_fonts_free(&g_fonts);
  remove(in_csv);
  remove(path);
  VT_TEST_MAIN_END();
}
