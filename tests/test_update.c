/* vibetype update: version order, release URL parsing, install kind. */
#include "update.h"
#include "vt_test.h"

static void tag(const char *url, const char *want) {
  char t[32];
  int rc = vt_release_tag_from_url(url, t, sizeof(t));
  if (want) {
    VT_CHECK_EQ_INT(rc, 0);
    if (rc == 0) VT_CHECK_EQ_STR(t, want);
  } else {
    VT_CHECK_EQ_INT(rc, -1);
  }
}

int main(void) {
  VT_CHECK(vt_version_compare("v0.3.0", "0.3.0") == 0);
  VT_CHECK(vt_version_compare("v0.3.1", "0.3.0") > 0);
  VT_CHECK(vt_version_compare("v0.10.0", "0.9.9") > 0);
  VT_CHECK(vt_version_compare("v1.0.0", "0.99.99") > 0);
  VT_CHECK(vt_version_compare("v0.2.2", "0.3.0") < 0);

  tag("https://github.com/harcorpindustries/VibeType/releases/tag/v0.3.0", "v0.3.0");
  tag("https://github.com/harcorpindustries/VibeType/releases/tag/v12.0.7\r\n", "v12.0.7");
  tag("https://github.com/harcorpindustries/VibeType/releases", NULL);
  tag("", NULL);
  /* anything that is not a plain version never reaches a command line */
  tag("https://github.com/o/r/releases/tag/v1.2.3;rm", NULL);
  tag("https://github.com/o/r/releases/tag/v1.2", NULL);
  tag("https://github.com/o/r/releases/tag/v1..2", NULL);
  tag("https://github.com/o/r/releases/tag/1.2.3", NULL);
  tag("https://github.com/o/r/releases/tag/v1.2.3'", NULL);

  VT_CHECK_EQ_INT(vt_install_kind("/home/me/.local/bin/vibetype"), 0);
  VT_CHECK_EQ_INT(vt_install_kind("/opt/homebrew/Cellar/vibetype/0.3.0/bin/vibetype"), 1);
  VT_CHECK_EQ_INT(vt_install_kind("/home/linuxbrew/.linuxbrew/bin/vibetype"), 1);
  VT_CHECK_EQ_INT(
      vt_install_kind("C:\\Users\\me\\AppData\\Local\\Microsoft\\WinGet\\Packages\\x\\vibetype.exe"),
      2);
  VT_CHECK_EQ_INT(vt_install_kind("C:\\Users\\me\\AppData\\Local\\Programs\\VibeType\\vibetype.exe"),
                  0);
  VT_CHECK_EQ_INT(vt_install_kind("/usr/bin/vibetype"), 3);
  VT_TEST_MAIN_END();
}
