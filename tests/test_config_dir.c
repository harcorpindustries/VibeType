/* The chord file lives in ~/.config/vibetype on every system, and files
 * from the folder older versions used (macOS, Windows) are carried over. */
#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif
#include <stdlib.h>
#include <time.h>

#include "daemon.h"
#include "sys.h"
#include "vt_test.h"

static void set_env(const char *k, const char *v) {
#if defined(_WIN32)
  _putenv_s(k, v ? v : "");
#else
  if (v) setenv(k, v, 1);
  else unsetenv(k);
#endif
}

#if defined(_WIN32)
#define SEP "\\"
#define HOME_VAR "USERPROFILE"
#else
#define SEP "/"
#define HOME_VAR "HOME"
#endif

int main(void) {
  char home[600], want[900], got[1024], legacy[900], file[1100];
  char *text;
  const char *tmp = getenv("TEMP") ? getenv("TEMP") : "/tmp";

  snprintf(home, sizeof(home), "%s" SEP "vt-home-%u", tmp, (unsigned)time(NULL));
  vt_mkdirs(home);
  set_env("VIBETYPE_CONFIG_DIR", NULL);
  set_env("XDG_CONFIG_HOME", NULL);
  set_env(HOME_VAR, home);
#if defined(_WIN32)
  {
    char appdata[700];
    snprintf(appdata, sizeof(appdata), "%s\\AppData", home);
    set_env("APPDATA", appdata);
  }
#endif

  snprintf(want, sizeof(want), "%s" SEP ".config" SEP "vibetype", home);
  VT_CHECK_EQ_INT(vt_config_dir(got, sizeof(got)), 0);
  VT_CHECK_EQ_STR(got, want);

  snprintf(want, sizeof(want), "%s" SEP "xdg", home);
  set_env("XDG_CONFIG_HOME", want);
  snprintf(want, sizeof(want), "%s" SEP "xdg" SEP "vibetype", home);
  VT_CHECK_EQ_INT(vt_config_dir(got, sizeof(got)), 0);
  VT_CHECK_EQ_STR(got, want);
  set_env("XDG_CONFIG_HOME", NULL);

  set_env("VIBETYPE_CONFIG_DIR", "/custom/place");
  VT_CHECK_EQ_INT(vt_config_dir(got, sizeof(got)), 0);
  VT_CHECK_EQ_STR(got, "/custom/place");
  set_env("VIBETYPE_CONFIG_DIR", NULL);

  /* Old macOS / Windows location: chords are copied on first start. */
  if (vt_legacy_config_dir(legacy, sizeof(legacy)) == 0) {
    vt_mkdirs(legacy);
    snprintf(file, sizeof(file), "%s" SEP "chords.toml", legacy);
    VT_CHECK_EQ_INT(vt_write_file(file, "# old chords\n", 13), 0);
    VT_CHECK_EQ_INT(vt_default_config_path(got, sizeof(got)), 0);
    VT_CHECK_EQ_INT(vt_ensure_config(got), 0);
    text = vt_read_file(got, NULL);
    VT_CHECK(text && strcmp(text, "# old chords\n") == 0);
    free(text);
  } else {
    /* Linux: nothing to carry over; a fresh default file is created. */
    VT_CHECK_EQ_INT(vt_default_config_path(got, sizeof(got)), 0);
    VT_CHECK_EQ_INT(vt_ensure_config(got), 0);
    text = vt_read_file(got, NULL);
    VT_CHECK(text && strstr(text, "[settings]") != NULL);
    free(text);
  }
  VT_TEST_MAIN_END();
}
