#include <stdlib.h>

#include "vibetype/expand.h"
#include "vibetype/keys.h"
#include "vibetype/macro.h"
#include "vt_test.h"

static vt_expand_ctx g_ctx;

static const char *ex(const char *payload, size_t *back, size_t *typed) {
  static char out[512];
  vt_expansion e;
  if (vt_expand(payload, &g_ctx, &e) != 0) return "(error)";
  snprintf(out, sizeof(out), "%s", e.text);
  if (back) *back = e.cursor_back;
  if (typed) *typed = e.typed_chars;
  vt_expansion_free(&e);
  return out;
}

int main(void) {
  size_t back = 99, typed = 0;
  vt_macro_step st[8];
  struct tm tmv;

  memset(&g_ctx, 0, sizeof(g_ctx));
  memset(&tmv, 0, sizeof(tmv));
  tmv.tm_year = 2026 - 1900;
  tmv.tm_mon = 10;
  tmv.tm_mday = 30;
  tmv.tm_hour = 9;
  tmv.tm_min = 5;
  tmv.tm_isdst = -1;
  g_ctx.now = mktime(&tmv);

  VT_CHECK_EQ_STR(ex("hello", &back, &typed), "hello");
  VT_CHECK_EQ_INT(back, 0);
  VT_CHECK_EQ_INT(typed, 5);
  VT_CHECK_EQ_STR(ex("cost: $$5", NULL, NULL), "cost: $5");
  VT_CHECK_EQ_STR(ex("f($0)", &back, NULL), "f()");
  VT_CHECK_EQ_INT(back, 1);
  VT_CHECK_EQ_STR(ex("function $1() {\n  $0\n}", &back, &typed),
                  "function () {\n  \n}");
  VT_CHECK_EQ_INT(back, 2);
  VT_CHECK_EQ_INT(typed, 18);
  VT_CHECK_EQ_STR(ex("${date}", NULL, NULL), "2026-11-30");
  VT_CHECK_EQ_STR(ex("${time}", NULL, NULL), "09:05");
  VT_CHECK_EQ_STR(ex("${datetime}", NULL, NULL), "2026-11-30 09:05");
  VT_CHECK_EQ_STR(ex("[${clipboard}]", NULL, NULL), "[]");
  g_ctx.clipboard = "clip";
  g_ctx.selection = "sel";
  g_ctx.counter = 7;
  VT_CHECK_EQ_STR(ex("${clipboard}/${selection}/#${counter}", NULL, NULL),
                  "clip/sel/#7");
  VT_CHECK_EQ_STR(ex("${nope}", NULL, NULL), "(error)");
  VT_CHECK_EQ_STR(ex("${date", NULL, NULL), "(error)");
  VT_CHECK_EQ_STR(ex("${env:VT_SURELY_UNSET_VAR}x", NULL, NULL), "x");
  VT_CHECK_EQ_STR(ex("", &back, &typed), "");
  VT_CHECK_EQ_INT(typed, 0);
  /* UTF-8 counts code points, not bytes. */
  VT_CHECK_EQ_STR(ex("caf\xc3\xa9$0!", &back, &typed), "caf\xc3\xa9!");
  VT_CHECK_EQ_INT(back, 1);
  VT_CHECK_EQ_INT(typed, 5);

  g_ctx.capitalize = 1;
  g_ctx.auto_space = 1;
  VT_CHECK_EQ_STR(ex("the", &back, &typed), "The ");
  VT_CHECK_EQ_INT(typed, 4);
  VT_CHECK_EQ_STR(ex("line\nbreak", NULL, NULL), "Line\nbreak");
  VT_CHECK_EQ_STR(ex("f($0)", NULL, NULL), "F()");
  VT_CHECK_EQ_STR(ex("ends ", NULL, NULL), "Ends ");
  VT_CHECK_EQ_STR(ex("9am", NULL, NULL), "9am ");

  VT_CHECK_EQ_INT(vt_parse_macro("ctrl+shift+t", st, 8), 1);
  VT_CHECK_EQ_INT(st[0].n_keys, 3);
  VT_CHECK_EQ_INT(st[0].keys[0], VT_KEY_LCTRL);
  VT_CHECK_EQ_INT(st[0].keys[2], VT_KEY_T);
  VT_CHECK_EQ_INT(vt_parse_macro("ctrl+a wait:50, delete", st, 8), 3);
  VT_CHECK_EQ_INT(st[1].n_keys, 0);
  VT_CHECK_EQ_INT(st[1].wait_ms, 50);
  VT_CHECK_EQ_INT(st[2].keys[0], VT_KEY_DELETE);
  VT_CHECK_EQ_INT(vt_parse_macro("playpause", st, 8), 1);
  VT_CHECK_EQ_INT(st[0].keys[0], VT_KEY_MEDIA_PLAYPAUSE);
  VT_CHECK_EQ_INT(vt_parse_macro("ctrl+", st, 8), -1);
  VT_CHECK_EQ_INT(vt_parse_macro("ctrl+ctrl", st, 8), -1);
  VT_CHECK_EQ_INT(vt_parse_macro("wait:x", st, 8), -1);
  VT_CHECK_EQ_INT(vt_parse_macro("wait:99999", st, 8), -1);
  VT_CHECK_EQ_INT(vt_parse_macro("bogus", st, 8), -1);
  VT_CHECK_EQ_INT(vt_parse_macro("   ", st, 8), -1);
  VT_CHECK_EQ_INT(vt_parse_macro("a b c", st, 2), -1);
  VT_TEST_MAIN_END();
}
