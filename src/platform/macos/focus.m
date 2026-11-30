/* The app in front on macOS, from NSWorkspace. Its value is kept current
 * by workspace notifications on the main run loop, which the service and
 * the window both run, so asking is cheap and never waits on another app.
 * (Window lists need the Screen Recording permission on recent macOS.) */
#import <AppKit/AppKit.h>

int vt_mac_frontmost_app(char *buf, size_t cap);

int vt_mac_frontmost_app(char *buf, size_t cap) {
  @autoreleasepool {
    NSRunningApplication *app = [NSWorkspace sharedWorkspace].frontmostApplication;
    NSString *name;
    const char *s;
    if (!app || cap == 0) return -1;
    name = app.localizedName;
    if (!name.length) name = app.executableURL.lastPathComponent;
    if (!name.length) return -1;
    s = name.lowercaseString.UTF8String;
    if (!s) return -1;
    snprintf(buf, cap, "%s", s);
    return 0;
  }
}
