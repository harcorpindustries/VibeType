/* Window-less entry point used by the Windows logon task: runs the service
 * with its log in %LOCALAPPDATA%\VibeType\vibetype.log. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>

#include "../daemon/cli.h"
#include "../daemon/sys.h"

int WINAPI WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR cmdline, int show) {
  char a0[] = "vibetype", a1[] = "daemon", a2[] = "--log", log[1024];
  char *argv[4];
  const char *base = getenv("LOCALAPPDATA");
  (void)inst;
  (void)prev;
  (void)cmdline;
  (void)show;
  snprintf(log, sizeof(log), "%s\\VibeType\\vibetype.log", base ? base : ".");
  argv[0] = a0;
  argv[1] = a1;
  argv[2] = a2;
  argv[3] = log;
  return vt_cli_main(4, argv);
}
