/* Pop-up on macOS: a borderless panel near the bottom-right of the screen
 * that never becomes key and ignores the mouse. It is created on the input
 * thread (the main thread), whose run loop also hides it again. */
#import <Cocoa/Cocoa.h>

#include "osd.h"

#define OSD_SHOW_SECONDS 1.5

@interface VTPopupHider : NSObject
- (void)hide;
@end

static NSPanel *g_panel;
static NSTextField *g_keys_label, *g_what_label;
static VTPopupHider *g_hider;

@implementation VTPopupHider
- (void)hide {
  [g_panel orderOut:nil];
}
@end

static NSTextField *make_label(NSFont *font, NSColor *color) {
  NSTextField *t = [NSTextField labelWithString:@""];
  t.font = font;
  t.textColor = color;
  t.lineBreakMode = NSLineBreakByTruncatingTail;
  return t;
}

static int ensure_panel(void) {
  NSView *content;
  if (g_panel) return 0;
  [NSApplication sharedApplication];
  if (NSApp.activationPolicy == NSApplicationActivationPolicyRegular)
    [NSApp setActivationPolicy:NSApplicationActivationPolicyAccessory];
  g_panel = [[NSPanel alloc]
      initWithContentRect:NSMakeRect(0, 0, 200, 40)
                styleMask:NSWindowStyleMaskBorderless | NSWindowStyleMaskNonactivatingPanel
                  backing:NSBackingStoreBuffered
                    defer:NO];
  if (!g_panel) return -1;
  g_panel.level = NSStatusWindowLevel;
  g_panel.opaque = NO;
  g_panel.backgroundColor = [NSColor clearColor];
  g_panel.ignoresMouseEvents = YES;
  g_panel.hasShadow = YES;
  g_panel.releasedWhenClosed = NO;
  g_panel.collectionBehavior = NSWindowCollectionBehaviorCanJoinAllSpaces |
                               NSWindowCollectionBehaviorStationary |
                               NSWindowCollectionBehaviorFullScreenAuxiliary;
  content = g_panel.contentView;
  content.wantsLayer = YES;
  content.layer.backgroundColor =
      [[NSColor colorWithSRGBRed:18 / 255.0 green:18 / 255.0 blue:24 / 255.0 alpha:0.94] CGColor];
  content.layer.cornerRadius = 10.0;
  g_keys_label = make_label([NSFont monospacedSystemFontOfSize:14 weight:NSFontWeightSemibold],
                            [NSColor colorWithSRGBRed:150 / 255.0
                                                green:138 / 255.0
                                                 blue:1.0
                                                alpha:1.0]);
  g_what_label = make_label([NSFont systemFontOfSize:14],
                            [NSColor colorWithSRGBRed:0.93 green:0.93 blue:0.94 alpha:1.0]);
  [content addSubview:g_keys_label];
  [content addSubview:g_what_label];
  g_hider = [VTPopupHider new];
  return 0;
}

static void show_now(NSString *keys, NSString *what) {
  @autoreleasepool {
    NSRect vis;
    NSSize ks, ws;
    CGFloat pad = 14, gap = 10, w, h;
    if (ensure_panel() != 0) return;
    g_keys_label.stringValue = keys;
    g_what_label.stringValue = what;
    [g_keys_label sizeToFit];
    [g_what_label sizeToFit];
    ks = g_keys_label.frame.size;
    ws = g_what_label.frame.size;
    w = pad + ks.width + gap + ws.width + pad;
    if (w > 640) w = 640;
    h = (ks.height > ws.height ? ks.height : ws.height) + 20;
    g_keys_label.frame = NSMakeRect(pad, (h - ks.height) / 2, ks.width, ks.height);
    g_what_label.frame = NSMakeRect(pad + ks.width + gap, (h - ws.height) / 2,
                                    w - (pad + ks.width + gap) - pad, ws.height);
    vis = [NSScreen mainScreen] ? [NSScreen mainScreen].visibleFrame : NSMakeRect(0, 0, 1280, 800);
    [g_panel setFrame:NSMakeRect(NSMaxX(vis) - w - 24, NSMinY(vis) + 24, w, h) display:YES];
    [g_panel orderFrontRegardless];
    [g_panel display];
    [NSObject cancelPreviousPerformRequestsWithTarget:g_hider];
    [g_hider performSelector:@selector(hide) withObject:nil afterDelay:OSD_SHOW_SECONDS];
  }
}

/* Called from the event tap: draw after the tap callback has returned, so
 * key handling never waits for AppKit. */
void vt_osd_show(const char *keys, const char *what) {
  NSString *k = [NSString stringWithUTF8String:keys] ?: @"";
  NSString *w = [NSString stringWithUTF8String:what] ?: @"";
  dispatch_async(dispatch_get_main_queue(), ^{
    show_now(k, w);
  });
}

void vt_osd_shutdown(void) {
  @autoreleasepool {
    if (g_hider) [NSObject cancelPreviousPerformRequestsWithTarget:g_hider];
    [g_panel orderOut:nil];
    g_panel = nil;
    g_keys_label = g_what_label = nil;
    g_hider = nil;
  }
}
