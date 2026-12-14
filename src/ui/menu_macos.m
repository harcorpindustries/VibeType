/* The macOS menu bar, laid out as the Apple Human Interface Guidelines
 * ask: the app menu, File, Edit, View, Window and Help, with the standard
 * key equivalents. VibeType's own items send a command (VT_CMD_*) to
 * the window; the rest are AppKit's standard actions. */
#import <Cocoa/Cocoa.h>

#include "commands.h"

void vt_macos_app_prepare(void);
void vt_macos_menu_install(void (*run)(int cmd));

/* Makes VibeType a regular app: a Dock icon, a menu bar and a window that
 * can come to the front. GLFW does this only when its own menu bar is on,
 * which VibeType turns off to build this one; without it an unbundled
 * program stays a background process whose window opens behind every
 * other app and cannot be brought forward. Call after glfwInit and before
 * the window is made, so GLFW can focus it when it is shown. */
void vt_macos_app_prepare(void) {
  [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
}

/* Brings VibeType and its window to the front. */
static void bring_to_front(void) {
  if (@available(macOS 14.0, *))
    [NSApp activate];
  else
    [NSApp activateIgnoringOtherApps:YES];
  [NSApp.windows.firstObject makeKeyAndOrderFront:nil];
}

static void (*g_run)(int cmd);

@interface VTMenuTarget : NSObject
- (void)run:(NSMenuItem *)item;
@end

@implementation VTMenuTarget
- (void)run:(NSMenuItem *)item {
  if (g_run) g_run((int)item.tag);
}
@end

static VTMenuTarget *g_target;

/* An item that sends a VibeType command. */
static void cmd(NSMenu *m, NSString *title, NSString *key, NSEventModifierFlags mods, int command) {
  NSMenuItem *it = [m addItemWithTitle:title action:@selector(run:) keyEquivalent:key];
  it.target = g_target;
  it.tag = command;
  if (key.length) it.keyEquivalentModifierMask = mods;
}

/* An item that sends one of AppKit's standard actions. */
static void sys(NSMenu *m, NSString *title, SEL action, NSString *key,
                NSEventModifierFlags mods) {
  NSMenuItem *it = [m addItemWithTitle:title action:action keyEquivalent:key];
  if (key.length) it.keyEquivalentModifierMask = mods;
}

static NSMenu *top(NSMenu *bar, NSString *title) {
  NSMenuItem *holder = [bar addItemWithTitle:title action:NULL keyEquivalent:@""];
  NSMenu *m = [[NSMenu alloc] initWithTitle:title];
  holder.submenu = m;
  return m;
}

void vt_macos_menu_install(void (*run)(int command)) {
  const NSEventModifierFlags C = NSEventModifierFlagCommand;
  NSMenu *bar = [[NSMenu alloc] init], *m, *services;
  static NSString *const pages[VT_SCREEN_COUNT] = {@"Home",        @"Chords", @"Practice",
                                                   @"Speed Test", @"Stats",  @"Settings"};
  int i;
  g_run = run;
  g_target = [[VTMenuTarget alloc] init];

  m = top(bar, @"VibeType"); /* the app menu (the system shows the app's name) */
  cmd(m, @"About VibeType", @"", 0, VT_CMD_ABOUT);
  [m addItem:[NSMenuItem separatorItem]];
  cmd(m, @"Settings…", @",", C, VT_CMD_PAGE + VT_SCREEN_SETTINGS);
  [m addItem:[NSMenuItem separatorItem]];
  services = [[NSMenu alloc] initWithTitle:@"Services"];
  [m addItemWithTitle:@"Services" action:NULL keyEquivalent:@""].submenu = services;
  NSApp.servicesMenu = services;
  [m addItem:[NSMenuItem separatorItem]];
  sys(m, @"Hide VibeType", @selector(hide:), @"h", C);
  sys(m, @"Hide Others", @selector(hideOtherApplications:), @"h", C | NSEventModifierFlagOption);
  sys(m, @"Show All", @selector(unhideAllApplications:), @"", 0);
  [m addItem:[NSMenuItem separatorItem]];
  sys(m, @"Quit VibeType", @selector(terminate:), @"q", C);

  m = top(bar, @"File");
  cmd(m, @"Import Chords…", @"o", C, VT_CMD_IMPORT);
  [m addItem:[NSMenuItem separatorItem]];
  cmd(m, @"Export Chord File…", @"e", C, VT_CMD_EXPORT_TOML);
  cmd(m, @"Export as CSV…", @"e", C | NSEventModifierFlagShift, VT_CMD_EXPORT_CSV);
  [m addItem:[NSMenuItem separatorItem]];
  sys(m, @"Close Window", @selector(performClose:), @"w", C);

  m = top(bar, @"Edit");
  cmd(m, @"Undo", @"z", C, VT_CMD_UNDO);
  [m addItem:[NSMenuItem separatorItem]];
  cmd(m, @"Cut", @"x", C, VT_CMD_CUT);
  cmd(m, @"Copy", @"c", C, VT_CMD_COPY);
  cmd(m, @"Paste", @"v", C, VT_CMD_PASTE);
  cmd(m, @"Select All", @"a", C, VT_CMD_SELECT_ALL);
  [m addItem:[NSMenuItem separatorItem]];
  cmd(m, @"Search…", @"k", C, VT_CMD_PALETTE);

  m = top(bar, @"View");
  for (i = 0; i < VT_SCREEN_COUNT; i++)
    cmd(m, pages[i], [NSString stringWithFormat:@"%d", i + 1], C, VT_CMD_PAGE + i);
  [m addItem:[NSMenuItem separatorItem]];
  sys(m, @"Enter Full Screen", @selector(toggleFullScreen:), @"f",
      C | NSEventModifierFlagControl);

  m = top(bar, @"Window");
  sys(m, @"Minimize", @selector(performMiniaturize:), @"m", C);
  sys(m, @"Zoom", @selector(performZoom:), @"", 0);
  [m addItem:[NSMenuItem separatorItem]];
  sys(m, @"Bring All to Front", @selector(arrangeInFront:), @"", 0);
  NSApp.windowsMenu = m;

  m = top(bar, @"Help");
  cmd(m, @"VibeType Help", @"?", C, VT_CMD_HELP);
  cmd(m, @"Keyboard Shortcuts", @"", 0, VT_CMD_SHORTCUTS);
  NSApp.helpMenu = m;

  NSApp.mainMenu = bar;
  bring_to_front();
}
