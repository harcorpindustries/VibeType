/* Menu-bar item for the service. AppKit events are drained from a run-loop
 * observer so the input loop itself stays unchanged. */
#import <Cocoa/Cocoa.h>

#include "tray.h"

static vt_tray_callbacks g_cb;
static NSStatusItem *g_item;
static CFRunLoopObserverRef g_observer;
static int g_state = -1;
static NSMenuItem *g_sound_item;
static int g_sound = 0;

@interface VTTrayTarget : NSObject
- (void)openUI:(id)sender;
- (void)quit:(id)sender;
- (void)toggleSound:(id)sender;
@end

@implementation VTTrayTarget
- (void)openUI:(id)sender {
  (void)sender;
  if (g_cb.open_ui) g_cb.open_ui(g_cb.ud);
}
- (void)quit:(id)sender {
  (void)sender;
  if (g_cb.quit) g_cb.quit(g_cb.ud);
}
- (void)toggleSound:(id)sender {
  (void)sender;
  if (g_cb.toggle_sound) g_cb.toggle_sound(g_cb.ud);
}
@end

static VTTrayTarget *g_target;

static void drain_events(CFRunLoopObserverRef obs, CFRunLoopActivity act, void *info) {
  (void)obs;
  (void)act;
  (void)info;
  @autoreleasepool {
    for (;;) {
      NSEvent *ev = [NSApp nextEventMatchingMask:NSEventMaskAny
                                       untilDate:[NSDate distantPast]
                                          inMode:NSDefaultRunLoopMode
                                         dequeue:YES];
      if (!ev) break;
      [NSApp sendEvent:ev];
    }
  }
}

int vt_tray_create(const vt_tray_callbacks *cb) {
  @autoreleasepool {
    NSMenu *menu;
    g_cb = *cb;
    [NSApplication sharedApplication];
    [NSApp setActivationPolicy:NSApplicationActivationPolicyAccessory];
    [NSApp finishLaunching];
    g_target = [VTTrayTarget new];
    g_item = [[NSStatusBar systemStatusBar] statusItemWithLength:NSVariableStatusItemLength];
    if (!g_item) return -1;
    g_item.button.title = @"⌨";
    g_item.button.toolTip = @"VibeType by Harcorp Industries";
    menu = [NSMenu new];
    [[menu addItemWithTitle:@"Open VibeType" action:@selector(openUI:) keyEquivalent:@""]
        setTarget:g_target];
    g_sound_item = [menu addItemWithTitle:@"Key sounds"
                                   action:@selector(toggleSound:)
                            keyEquivalent:@""];
    [g_sound_item setTarget:g_target];
    g_sound_item.state = g_sound ? NSControlStateValueOn : NSControlStateValueOff;
    [menu addItem:[NSMenuItem separatorItem]];
    [[menu addItemWithTitle:@"Harcorp Industries" action:nil keyEquivalent:@""] setEnabled:NO];
    [[menu addItemWithTitle:@"Quit VibeType" action:@selector(quit:) keyEquivalent:@""]
        setTarget:g_target];
    g_item.menu = menu;
    g_observer = CFRunLoopObserverCreate(kCFAllocatorDefault, kCFRunLoopBeforeWaiting, true, 0,
                                         drain_events, NULL);
    CFRunLoopAddObserver(CFRunLoopGetMain(), g_observer, kCFRunLoopCommonModes);
    vt_tray_update(0);
  }
  return 0;
}

void vt_tray_update(int state) {
  if (!g_item || state == g_state) return;
  g_state = state;
  @autoreleasepool {
    g_item.button.appearsDisabled = state != 0;
    g_item.button.toolTip = state == 0   ? @"VibeType by Harcorp Industries — running"
                            : state == 1 ? @"VibeType — chords off here"
                                         : @"VibeType — waiting for permission";
  }
}

void vt_tray_set_sound(int on) {
  g_sound = on != 0;
  if (g_sound_item) g_sound_item.state = g_sound ? NSControlStateValueOn : NSControlStateValueOff;
}

void vt_tray_destroy(void) {
  if (g_observer) {
    CFRunLoopRemoveObserver(CFRunLoopGetMain(), g_observer, kCFRunLoopCommonModes);
    CFRelease(g_observer);
    g_observer = NULL;
  }
  if (g_item) {
    [[NSStatusBar systemStatusBar] removeStatusItem:g_item];
    g_item = nil;
  }
  g_sound_item = nil;
}

void vt_tray_pump(unsigned ms) {
  CFRunLoopRunInMode(kCFRunLoopDefaultMode, (double)ms / 1000.0, true);
}
