#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#include "vibetype/platform.h"

static WCHAR *to_wide(const char *s) {
  int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
  WCHAR *w;
  if (n <= 0) return NULL;
  w = (WCHAR *)malloc((size_t)n * sizeof(WCHAR));
  if (w) MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n);
  return w;
}

static char *to_utf8(const WCHAR *w) {
  int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, NULL, 0, NULL, NULL);
  char *s;
  if (n <= 0) return NULL;
  s = (char *)malloc((size_t)n);
  if (s) WideCharToMultiByte(CP_UTF8, 0, w, -1, s, n, NULL, NULL);
  return s;
}

static int shell_open(const char *target) {
  WCHAR *w = to_wide(target);
  HINSTANCE h;
  if (!w) return -1;
  h = ShellExecuteW(NULL, L"open", w, NULL, NULL, SW_SHOWNORMAL);
  free(w);
  return (INT_PTR)h > 32 ? 0 : -1;
}

int vt_platform_launch(const char *app) { return shell_open(app); }
int vt_platform_open(const char *target) { return shell_open(target); }

int vt_platform_shell(const char *command) {
  static const WCHAR prefix[] = L"cmd.exe /d /s /c \"";
  WCHAR *wc = to_wide(command), *line;
  size_t n;
  STARTUPINFOW si;
  PROCESS_INFORMATION pi;
  BOOL ok;
  if (!wc) return -1;
  n = wcslen(prefix) + wcslen(wc) + 2;
  line = (WCHAR *)malloc(n * sizeof(WCHAR));
  if (!line) {
    free(wc);
    return -1;
  }
  wcscpy(line, prefix);
  wcscat(line, wc);
  wcscat(line, L"\"");
  memset(&si, 0, sizeof(si));
  si.cb = sizeof(si);
  ok = CreateProcessW(NULL, line, NULL, NULL, FALSE,
                      CREATE_NO_WINDOW | DETACHED_PROCESS | CREATE_NEW_PROCESS_GROUP,
                      NULL, NULL, &si, &pi);
  free(line);
  free(wc);
  if (!ok) return -1;
  CloseHandle(pi.hThread);
  CloseHandle(pi.hProcess);
  return 0;
}

char *vt_platform_clipboard_get(void) {
  HANDLE h;
  char *out = NULL;
  if (!OpenClipboard(NULL)) return NULL;
  h = GetClipboardData(CF_UNICODETEXT);
  if (h) {
    const WCHAR *w = (const WCHAR *)GlobalLock(h);
    if (w) {
      out = to_utf8(w);
      GlobalUnlock(h);
    }
  }
  CloseClipboard();
  return out;
}

int vt_platform_focused_app(char *buf, size_t cap) {
  HWND hwnd = GetForegroundWindow();
  DWORD pid = 0, len = MAX_PATH;
  HANDLE proc;
  WCHAR path[MAX_PATH];
  const WCHAR *base;
  WCHAR *dot;
  char *utf8;
  size_t i;
  if (!hwnd || cap == 0) return -1;
  GetWindowThreadProcessId(hwnd, &pid);
  proc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
  if (!proc) return -1;
  if (!QueryFullProcessImageNameW(proc, 0, path, &len)) {
    CloseHandle(proc);
    return -1;
  }
  CloseHandle(proc);
  base = wcsrchr(path, L'\\');
  base = base ? base + 1 : path;
  dot = wcsrchr((WCHAR *)base, L'.');
  if (dot) *dot = 0;
  utf8 = to_utf8(base);
  if (!utf8) return -1;
  for (i = 0; utf8[i] && i + 1 < cap; i++)
    buf[i] = (char)((utf8[i] >= 'A' && utf8[i] <= 'Z') ? utf8[i] - 'A' + 'a' : utf8[i]);
  buf[i] = '\0';
  free(utf8);
  return 0;
}
