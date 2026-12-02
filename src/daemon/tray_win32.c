#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <stdlib.h>
#include <string.h>

#include "tray.h"

#define WM_VT_TRAY (WM_APP + 1)
enum { ID_OPEN = 1, ID_QUIT, ID_SOUND };

static vt_tray_callbacks g_cb;
static HWND g_hwnd;
static NOTIFYICONDATAW g_nid;
static HICON g_icons[3];
static int g_state;
static int g_sound;

/* A small rounded square in the VibeType accent colour (dimmed when chords are off,
 * amber while waiting for access). */
static HICON make_icon(COLORREF color) {
  enum { S = 32 };
  BITMAPV5HEADER bi;
  void *bits = NULL;
  HDC dc = GetDC(NULL);
  HBITMAP color_bmp, mask;
  ICONINFO ii;
  HICON icon;
  int x, y;
  memset(&bi, 0, sizeof(bi));
  bi.bV5Size = sizeof(bi);
  bi.bV5Width = S;
  bi.bV5Height = -S;
  bi.bV5Planes = 1;
  bi.bV5BitCount = 32;
  bi.bV5Compression = BI_BITFIELDS;
  bi.bV5RedMask = 0x00FF0000;
  bi.bV5GreenMask = 0x0000FF00;
  bi.bV5BlueMask = 0x000000FF;
  bi.bV5AlphaMask = 0xFF000000;
  color_bmp = CreateDIBSection(dc, (BITMAPINFO *)&bi, DIB_RGB_COLORS, &bits, NULL, 0);
  ReleaseDC(NULL, dc);
  if (!color_bmp || !bits) return LoadIconW(NULL, (LPCWSTR)IDI_APPLICATION);
  for (y = 0; y < S; y++) {
    for (x = 0; x < S; x++) {
      /* rounded square with a light "V" stroke */
      int dx = x < 6 ? 6 - x : (x > S - 7 ? x - (S - 7) : 0);
      int dy = y < 6 ? 6 - y : (y > S - 7 ? y - (S - 7) : 0);
      int inside = dx * dx + dy * dy <= 36 && x >= 2 && y >= 2 && x < S - 2 && y < S - 2;
      int v = (y >= 9 && y <= 24) &&
              (abs((x - 16) * 2 - (y - 24) * 1) <= 2 || abs((x - 16) * 2 + (y - 24) * 1) <= 2);
      DWORD px = 0;
      if (inside)
        px = v ? 0xFFFFFFFFu
               : (0xFF000000u | ((DWORD)GetRValue(color) << 16) |
                  ((DWORD)GetGValue(color) << 8) | GetBValue(color));
      ((DWORD *)bits)[y * S + x] = px;
    }
  }
  mask = CreateBitmap(S, S, 1, 1, NULL);
  ii.fIcon = TRUE;
  ii.xHotspot = ii.yHotspot = 0;
  ii.hbmMask = mask;
  ii.hbmColor = color_bmp;
  icon = CreateIconIndirect(&ii);
  DeleteObject(mask);
  DeleteObject(color_bmp);
  return icon;
}

static void apply_state(void) {
  static const wchar_t *const tips[3] = {L"VibeType by Harcorp Industries \x2014 running", L"VibeType \x2014 chords off here",
                                         L"VibeType \x2014 waiting for keyboard access"};
  g_nid.uFlags = NIF_ICON | NIF_TIP;
  g_nid.hIcon = g_icons[g_state];
  wcsncpy(g_nid.szTip, tips[g_state], sizeof(g_nid.szTip) / sizeof(wchar_t) - 1);
  Shell_NotifyIconW(NIM_MODIFY, &g_nid);
}

static void show_menu(HWND hwnd) {
  HMENU m = CreatePopupMenu();
  POINT pt;
  UINT cmd;
  AppendMenuW(m, MF_STRING, ID_OPEN, L"Open VibeType");
  AppendMenuW(m, MF_STRING | (g_sound ? MF_CHECKED : MF_UNCHECKED), ID_SOUND, L"Key sounds");
  AppendMenuW(m, MF_SEPARATOR, 0, NULL);
  AppendMenuW(m, MF_STRING | MF_GRAYED, 0, L"Harcorp Industries");
  AppendMenuW(m, MF_STRING, ID_QUIT, L"Quit VibeType");
  SetMenuDefaultItem(m, ID_OPEN, FALSE);
  GetCursorPos(&pt);
  SetForegroundWindow(hwnd);
  cmd = (UINT)TrackPopupMenu(m, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON, pt.x, pt.y, 0,
                             hwnd, NULL);
  DestroyMenu(m);
  if (cmd == ID_OPEN && g_cb.open_ui) g_cb.open_ui(g_cb.ud);
  if (cmd == ID_QUIT && g_cb.quit) g_cb.quit(g_cb.ud);
  if (cmd == ID_SOUND && g_cb.toggle_sound) g_cb.toggle_sound(g_cb.ud);
}

static LRESULT CALLBACK tray_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  static UINT taskbar_created = 0;
  if (!taskbar_created) taskbar_created = RegisterWindowMessageW(L"TaskbarCreated");
  if (msg == WM_VT_TRAY) {
    UINT ev = LOWORD(lp);
    if (ev == WM_LBUTTONDBLCLK && g_cb.open_ui) g_cb.open_ui(g_cb.ud);
    else if (ev == WM_RBUTTONUP || ev == WM_CONTEXTMENU || ev == WM_LBUTTONUP) show_menu(hwnd);
    return 0;
  }
  if (msg == taskbar_created) { /* Explorer restarted: add the icon again */
    Shell_NotifyIconW(NIM_ADD, &g_nid);
    apply_state();
    return 0;
  }
  return DefWindowProcW(hwnd, msg, wp, lp);
}

int vt_tray_create(const vt_tray_callbacks *cb) {
  WNDCLASSW wc;
  g_cb = *cb;
  memset(&wc, 0, sizeof(wc));
  wc.lpfnWndProc = tray_proc;
  wc.hInstance = GetModuleHandleW(NULL);
  wc.lpszClassName = L"VibeTypeTray";
  RegisterClassW(&wc);
  /* A hidden top-level window (not message-only) so TaskbarCreated arrives. */
  g_hwnd = CreateWindowExW(0, L"VibeTypeTray", L"VibeType", 0, 0, 0, 0, 0, NULL, NULL,
                           wc.hInstance, NULL);
  if (!g_hwnd) return -1;
  g_icons[0] = make_icon(RGB(124, 108, 255));
  g_icons[1] = make_icon(RGB(110, 110, 120));
  g_icons[2] = make_icon(RGB(245, 170, 40));
  memset(&g_nid, 0, sizeof(g_nid));
  g_nid.cbSize = sizeof(g_nid);
  g_nid.hWnd = g_hwnd;
  g_nid.uID = 1;
  g_nid.uFlags = NIF_ICON | NIF_TIP | NIF_MESSAGE;
  g_nid.uCallbackMessage = WM_VT_TRAY;
  g_nid.hIcon = g_icons[0];
  wcsncpy(g_nid.szTip, L"VibeType by Harcorp Industries", 63);
  if (!Shell_NotifyIconW(NIM_ADD, &g_nid)) return -1;
  g_state = 0;
  return 0;
}

void vt_tray_update(int state) {
  if (!g_hwnd || state < 0 || state > 2 || state == g_state) return;
  g_state = state;
  apply_state();
}

void vt_tray_set_sound(int on) { g_sound = on != 0; }

void vt_tray_destroy(void) {
  int i;
  if (!g_hwnd) return;
  Shell_NotifyIconW(NIM_DELETE, &g_nid);
  DestroyWindow(g_hwnd);
  g_hwnd = NULL;
  for (i = 0; i < 3; i++)
    if (g_icons[i]) DestroyIcon(g_icons[i]);
}

void vt_tray_pump(unsigned ms) {
  MSG msg;
  MsgWaitForMultipleObjects(0, NULL, FALSE, ms, QS_ALLINPUT);
  while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }
}
