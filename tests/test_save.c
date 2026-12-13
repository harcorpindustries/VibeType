/* Saving the chord file (VT-REQ-CFG and threat T-07 in docs/threat-model.md):
 * a save replaces the whole file at once, keeps its permissions, and a
 * symbolic link stays a link to the same file. */
#if !defined(_WIN32) && !defined(__APPLE__)
#define _POSIX_C_SOURCE 200809L /* mkdtemp, symlink, lstat (macOS has them by default) */
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sys.h"
#include "vt_test.h"

#if defined(_WIN32)
int main(void) {
  printf("skipped: POSIX only\n");
  return 77;
}
#else
#include <sys/stat.h>
#include <unistd.h>

int main(void) {
  char dir[] = "/tmp/vt-save-XXXXXX", real[256], link_path[256], tmp[300], *text;
  struct stat st;

  VT_CHECK(mkdtemp(dir) != NULL);
  snprintf(real, sizeof(real), "%s/real.toml", dir);
  snprintf(link_path, sizeof(link_path), "%s/link.toml", dir);
  snprintf(tmp, sizeof(tmp), "%s.tmp", real);

  /* a plain save */
  VT_CHECK_EQ_INT(vt_write_file(real, "old\n", 4), 0);
  VT_CHECK_EQ_INT(chmod(real, 0600), 0);
  VT_CHECK_EQ_INT(vt_write_file(real, "new\n", 4), 0);
  text = vt_read_file(real, NULL);
  VT_CHECK(text && strcmp(text, "new\n") == 0);
  free(text);
  VT_CHECK_EQ_INT(stat(real, &st), 0);
  VT_CHECK_EQ_INT((int)(st.st_mode & 0777), 0600); /* permissions kept */
  VT_CHECK(access(tmp, F_OK) != 0);                 /* no temporary file left */

  /* a save through a link */
  VT_CHECK_EQ_INT(symlink(real, link_path), 0);
  VT_CHECK_EQ_INT(vt_write_file(link_path, "linked\n", 7), 0);
  VT_CHECK_EQ_INT(lstat(link_path, &st), 0);
  VT_CHECK(S_ISLNK(st.st_mode)); /* still a link */
  text = vt_read_file(real, NULL);
  VT_CHECK(text && strcmp(text, "linked\n") == 0); /* its file changed */
  free(text);
  VT_CHECK_EQ_INT(stat(real, &st), 0);
  VT_CHECK_EQ_INT((int)(st.st_mode & 0777), 0600);

  unlink(link_path);
  unlink(real);
  rmdir(dir);
  VT_TEST_MAIN_END();
}
#endif
