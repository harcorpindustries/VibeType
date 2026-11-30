/* Smoke tests for OS actions that have no visible side effects. */
#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif
#include <stdlib.h>
#include <time.h>

#include "vibetype/platform.h"
#include "vt_test.h"

#if defined(_WIN32)
#include <windows.h>
static void sleep_ms(unsigned ms) { Sleep(ms); }
#else
static void sleep_ms(unsigned ms) {
  struct timespec ts;
  ts.tv_sec = (time_t)(ms / 1000u);
  ts.tv_nsec = (long)(ms % 1000u) * 1000000L;
  nanosleep(&ts, NULL);
}
#endif

static int file_exists(const char *path) {
  FILE *f = fopen(path, "rb");
  if (!f) return 0;
  fclose(f);
  return 1;
}

int main(void) {
  char path[512], cmd[1024], app[256];
  const char *tmp;
  char *clip;
  int i;

  printf("backend: %s\n", vt_platform_name());
#if defined(_WIN32)
  tmp = getenv("TEMP");
  if (!tmp) tmp = ".";
  snprintf(path, sizeof(path), "%s\\vt_action_test_%u.txt", tmp, (unsigned)time(NULL));
  snprintf(cmd, sizeof(cmd), "echo ok> \"%s\"", path);
#else
  tmp = getenv("TMPDIR");
  if (!tmp) tmp = "/tmp";
  snprintf(path, sizeof(path), "%s/vt_action_test_%u.txt", tmp, (unsigned)time(NULL));
  snprintf(cmd, sizeof(cmd), "echo ok > '%s'", path);
#endif
  remove(path);

  if (vt_platform_name()[0] != 's') { /* not the stub backend */
    VT_CHECK_EQ_INT(vt_platform_shell(cmd), 0);
    for (i = 0; i < 100 && !file_exists(path); i++) sleep_ms(50);
    VT_CHECK(file_exists(path));
    remove(path);

    /* These depend on the desktop session; they must simply not crash. */
    if (vt_platform_focused_app(app, sizeof(app)) == 0)
      printf("focused app: %s\n", app);
    else
      printf("focused app: (unknown)\n");
    clip = vt_platform_clipboard_get();
    printf("clipboard: %s\n", clip ? "available" : "(none)");
    free(clip);
  }
  VT_TEST_MAIN_END();
}
