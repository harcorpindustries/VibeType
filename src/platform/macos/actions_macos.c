#include <ApplicationServices/ApplicationServices.h>
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#include "../posix/spawn.h"
#include "vibetype/platform.h"

int vt_platform_launch(const char *app) {
  /* An absolute path to a .app bundle or an application name. */
  const char *argv_path[] = {"open", app, NULL};
  const char *argv_name[] = {"open", "-a", app, NULL};
  return vt_spawn_detached(app[0] == '/' ? argv_path : argv_name);
}

int vt_platform_open(const char *target) {
  const char *argv[] = {"open", target, NULL};
  return vt_spawn_detached(argv);
}

int vt_platform_shell(const char *command) {
  const char *argv[] = {"/bin/sh", "-c", command, NULL};
  return vt_spawn_detached(argv);
}

char *vt_platform_clipboard_get(void) { return vt_capture_output("pbpaste"); }

/* The owner of the front-most normal (layer 0) on-screen window. Owner
 * names do not need the screen recording permission; titles would. */
int vt_mac_frontmost_app(char *buf, size_t cap); /* focus.m */

int vt_platform_focused_app(char *buf, size_t cap) {
  CFArrayRef list;
  CFIndex i, n;
  int rc = -1;
  if (cap == 0) return -1;
  if (vt_mac_frontmost_app(buf, cap) == 0) return 0;
  list = CGWindowListCopyWindowInfo(
      kCGWindowListOptionOnScreenOnly | kCGWindowListExcludeDesktopElements,
      kCGNullWindowID);
  if (!list) return -1;
  n = CFArrayGetCount(list);
  for (i = 0; i < n && rc != 0; i++) {
    CFDictionaryRef d = (CFDictionaryRef)CFArrayGetValueAtIndex(list, i);
    CFNumberRef layer = (CFNumberRef)CFDictionaryGetValue(d, kCGWindowLayer);
    CFStringRef owner = (CFStringRef)CFDictionaryGetValue(d, kCGWindowOwnerName);
    int l = -1;
    if (!layer || !owner || !CFNumberGetValue(layer, kCFNumberIntType, &l) || l != 0)
      continue;
    if (CFStringGetCString(owner, buf, (CFIndex)cap, kCFStringEncodingUTF8)) {
      size_t k;
      for (k = 0; buf[k]; k++) buf[k] = (char)tolower((unsigned char)buf[k]);
      rc = 0;
    }
  }
  CFRelease(list);
  return rc;
}
