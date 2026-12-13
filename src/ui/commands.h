/* The window's pages and the commands its menus, shortcuts and palette
 * send. Plain C, so the macOS menu (Objective-C) can use it alone. */
#ifndef VT_UI_COMMANDS_H
#define VT_UI_COMMANDS_H

enum { VT_SCREEN_HOME, VT_SCREEN_CHORDS, VT_SCREEN_PRACTICE, VT_SCREEN_SPEED,
       VT_SCREEN_STATS, VT_SCREEN_SETTINGS, VT_SCREEN_COUNT };

/* Commands: what the menus, shortcuts and the palette ask for. */
enum { VT_CMD_PAGE = 1 }; /* + a VT_SCREEN_*: go to that page */
enum {
  VT_CMD_PALETTE = VT_CMD_PAGE + VT_SCREEN_COUNT,
  VT_CMD_IMPORT,
  VT_CMD_EXPORT_CSV,
  VT_CMD_EXPORT_TOML,
  VT_CMD_UNDO,
  VT_CMD_CUT,
  VT_CMD_COPY,
  VT_CMD_PASTE,
  VT_CMD_SELECT_ALL,
  VT_CMD_HELP,
  VT_CMD_SHORTCUTS,
  VT_CMD_ABOUT,
  VT_CMD_MENU /* open or close the window's menu (no menu bar) */
};

#endif
