/* Media and system keys on macOS are "system defined" events, which can
 * only be built through AppKit's NSEvent. */
#import <AppKit/AppKit.h>

int vt_mac_media_key(int nx_key);

int vt_mac_media_key(int nx_key) {
  @autoreleasepool {
    int down;
    for (down = 1; down >= 0; down--) {
      NSInteger flags = down ? 0xa00 : 0xb00;
      NSInteger data1 = ((NSInteger)nx_key << 16) | ((down ? 0xa : 0xb) << 8);
      NSEvent *ev = [NSEvent otherEventWithType:NSEventTypeSystemDefined
                                       location:NSZeroPoint
                                  modifierFlags:(NSEventModifierFlags)flags
                                      timestamp:0
                                   windowNumber:0
                                        context:nil
                                        subtype:8
                                          data1:data1
                                          data2:-1];
      if (!ev) return -1;
      CGEventPost(kCGHIDEventTap, [ev CGEvent]);
    }
  }
  return 0;
}

/* Opt out of App Nap and timer coalescing: chord timing needs timers that
 * fire on time even when VibeType is not the frontmost app. */
void vt_mac_latency_critical(void);

void vt_mac_latency_critical(void) {
  static id activity = nil;
  if (activity) return;
  activity = [[NSProcessInfo processInfo]
      beginActivityWithOptions:(NSActivityUserInitiated | NSActivityLatencyCritical)
                        reason:@"Keyboard chord timing"];
}
