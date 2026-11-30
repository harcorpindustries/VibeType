#include <stdlib.h>

#include "config_edit.h"
#include "vt_test.h"

static const char *k_cfg =
    "# my chords\n"
    "[settings]\n"
    "window_ms = 50   # keep\n"
    "undo = true\n"
    "\n"
    "# the word the\n"
    "[[chord]]\n"
    "keys = \"t+h+e\"\n"
    "output = \"the\"\n"
    "\n"
    "[[chord]]\n"
    "keys = \"a+s\"\n"
    "output = '''\n"
    "multi\n"
    "line'''\n"
    "\n"
    "# leader\n"
    "[[sequence]]\n"
    "keys = \"space j k\"\n"
    "output = \"x\"\n";

int main(void) {
  char *t;

  t = vt_cfg_set_setting_text(k_cfg, "window_ms", "70");
  VT_CHECK(t && strstr(t, "window_ms = 70  # keep\n") != NULL);
  VT_CHECK(t && strstr(t, "window_ms = 50") == NULL);
  free(t);

  t = vt_cfg_set_setting_text(k_cfg, "auto_space", "true");
  VT_CHECK(t && strstr(t, "[settings]\nauto_space = true\nwindow_ms = 50") != NULL);
  free(t);

  t = vt_cfg_set_setting_text("[[chord]]\nkeys=\"a+b\"\noutput=\"x\"\n", "undo", "false");
  VT_CHECK_EQ_STR(t, "[settings]\nundo = false\n\n[[chord]]\nkeys=\"a+b\"\noutput=\"x\"\n");
  free(t);

  /* Remove the first chord with its leading comment. */
  t = vt_cfg_remove_block_text(k_cfg, 7);
  VT_CHECK(t && strstr(t, "t+h+e") == NULL && strstr(t, "the word") == NULL);
  VT_CHECK(t && strstr(t, "a+s") != NULL && strstr(t, "# leader") != NULL);
  free(t);

  /* Remove a multi-line block; the next block's comment stays. */
  t = vt_cfg_remove_block_text(k_cfg, 11);
  VT_CHECK(t && strstr(t, "multi") == NULL && strstr(t, "a+s") == NULL);
  VT_CHECK(t && strstr(t, "# leader\n[[sequence]]") != NULL);
  VT_CHECK(t && strstr(t, "t+h+e") != NULL);
  free(t);

  t = vt_cfg_remove_block_text(k_cfg, 18);
  VT_CHECK(t && strstr(t, "space j k") == NULL && strstr(t, "# leader") == NULL);
  free(t);

  VT_CHECK(vt_cfg_remove_block_text(k_cfg, 2) == NULL);  /* [settings] */
  VT_CHECK(vt_cfg_remove_block_text(k_cfg, 8) == NULL);  /* not a header */
  VT_CHECK(vt_cfg_remove_block_text(k_cfg, 99) == NULL);
  VT_TEST_MAIN_END();
}
