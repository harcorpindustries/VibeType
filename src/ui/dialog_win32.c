/* The Windows file dialog. GetOpenFileNameW and GetSaveFileNameW, with no
 * hook or template, show the system's current (Common Item) dialog. */
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <commdlg.h>

#include <stdio.h>
#include <string.h>

#include "dialog.h"

int vt_dialog_file(void *window, const char *parent, int save, int csv, char *out, size_t cap,
                   void (*pump)(void)) {
  static const wchar_t open_filter[] =
      L"Chord files (*.csv, *.toml, *.json)\0*.csv;*.toml;*.json\0All files\0*.*\0";
  static const wchar_t csv_filter[] = L"CSV (*.csv)\0*.csv\0";
  static const wchar_t toml_filter[] = L"Chord file (*.toml)\0*.toml\0";
  wchar_t path[MAX_PATH * 4];
  OPENFILENAMEW ofn;
  BOOL ok;
  (void)parent;
  (void)pump;
  memset(&ofn, 0, sizeof(ofn));
  memset(path, 0, sizeof(path));
  if (save) { /* the suggested name */
    const wchar_t *name = csv ? L"vibetype-chords.csv" : L"vibetype-chords.toml";
    size_t i;
    for (i = 0; name[i]; i++) path[i] = name[i];
  }
  ofn.lStructSize = sizeof(ofn);
  ofn.hwndOwner = (HWND)window;
  ofn.lpstrFile = path;
  ofn.nMaxFile = (DWORD)(sizeof(path) / sizeof(path[0]));
  ofn.lpstrFilter = save ? (csv ? csv_filter : toml_filter) : open_filter;
  ofn.nFilterIndex = 1;
  ofn.lpstrDefExt = save ? (csv ? L"csv" : L"toml") : NULL;
  ofn.lpstrTitle = save ? (csv ? L"Export as CSV" : L"Export chord file") : L"Import chords";
  ofn.Flags = OFN_EXPLORER | OFN_NOCHANGEDIR |
              (save ? OFN_OVERWRITEPROMPT : (OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST));
  ok = save ? GetSaveFileNameW(&ofn) : GetOpenFileNameW(&ofn);
  if (!ok) return CommDlgExtendedError() == 0 ? 0 : -1; /* 0: cancelled */
  if (WideCharToMultiByte(CP_UTF8, 0, path, -1, out, (int)cap, NULL, NULL) <= 0) return -1;
  return 1;
}
