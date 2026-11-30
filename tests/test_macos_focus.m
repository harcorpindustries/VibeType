/* macOS: the service sees which app is in front, and follows a switch.
 * Opens TextEdit, then Finder, and asks after each, spinning the run loop
 * as the service does. */
#import <AppKit/AppKit.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "vibetype/platform.h"

static int wait_for(const char *want) {
  char app[128] = "";
  int i;
  for (i = 0; i < 100; i++) {
    CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.1, false);
    if (vt_platform_focused_app(app, sizeof(app)) == 0 && strstr(app, want)) {
      printf("ok   front app: %s\n", app);
      return 0;
    }
  }
  printf("FAIL front app is '%s', expected %s\n", app, want);
  return 1;
}

int main(void) {
  int failures = 0, rc;
  @autoreleasepool {
    [NSApplication sharedApplication];
    [NSApp setActivationPolicy:NSApplicationActivationPolicyAccessory];
    [NSApp finishLaunching];
    rc = system("open -a TextEdit");
    (void)rc;
    failures += wait_for("textedit");
    rc = system("open -a Finder");
    failures += wait_for("finder");
    rc = system("osascript -e 'quit app \"TextEdit\"' >/dev/null 2>&1");
  }
  printf("%d failure(s)\n", failures);
  return failures ? 1 : 0;
}
