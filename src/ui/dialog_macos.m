/* NSOpenPanel and NSSavePanel. VibeType has one window and no documents,
 * so the panels run app-modal over it. */
#import <Cocoa/Cocoa.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

#include <stdio.h>

#include "dialog.h"

static NSArray<UTType *> *types(int save, int csv) {
  NSArray<NSString *> *ext = save ? (csv ? @[ @"csv" ] : @[ @"toml" ])
                                  : @[ @"csv", @"toml", @"json" ];
  NSMutableArray<UTType *> *out = [NSMutableArray array];
  for (NSString *e in ext) {
    UTType *t = [UTType typeWithFilenameExtension:e];
    if (t) [out addObject:t];
  }
  return out;
}

int vt_dialog_file(void *window, const char *parent, int save, int csv, char *out, size_t cap,
                   void (*pump)(void)) {
  NSWindow *win = (__bridge NSWindow *)window;
  NSSavePanel *panel;
  NSModalResponse result;
  (void)parent;
  (void)pump;
  @autoreleasepool {
    if (save) {
      panel = [NSSavePanel savePanel];
      panel.nameFieldStringValue = csv ? @"vibetype-chords.csv" : @"vibetype-chords.toml";
      panel.message = csv ? @"Export your chords as CSV" : @"Export your chord file";
    } else {
      NSOpenPanel *open = [NSOpenPanel openPanel];
      open.canChooseFiles = YES;
      open.canChooseDirectories = NO;
      open.allowsMultipleSelection = NO;
      open.message = @"Choose a CSV file, chord file or Plover dictionary";
      panel = open;
    }
    panel.allowedContentTypes = types(save, csv);
    panel.prompt = save ? @"Export" : @"Import";
    [win makeKeyAndOrderFront:nil];
    result = [panel runModal];
    if (result != NSModalResponseOK || !panel.URL.fileSystemRepresentation) return 0;
    (void)snprintf(out, cap, "%s", panel.URL.fileSystemRepresentation);
  }
  return 1;
}
