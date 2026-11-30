/* Pop-up on Windows: a small layered window in the bottom-right corner that
 * never takes focus and lets clicks through. It lives on the input thread,
 * whose message loop also runs its timer. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string.h>

#include "osd.h"

#define OSD_TIMER 1
#define WM_VT_SHOW (WM_APP + 7)
#define OSD_SHOW_MS 1500
#define PAD 14
#define GAP 10

static HWND g_hwnd;
static HFONT g_font_keys, g_font_text;
static WCHAR g_keys[96], g_what[200];

static void show_now(void);

static void measure(HDC dc, HFONT f, const WCHAR *s, SIZE *sz) {
  HGDIOBJ old = SelectObject(dc, f);
  if (!GetTextExtentPoint32W(dc, s, lstrlenW(s), sz)) sz->cx = sz->cy = 0;
  SelectObject(dc, old);
}

static LRESULT CALLBACK osd_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
  switch (msg) {
    case WM_PAINT: {
      PAINTSTRUCT ps;
      RECT rc;
      HDC dc = BeginPaint(h, &ps);
      HBRUSH bg = CreateSolidBrush(RGB(18, 18, 24));
      SIZE ks;
      GetClientRect(h, &rc);
      FillRect(dc, &rc, bg);
      DeleteObject(bg);
      SetBkMode(dc, TRANSPARENT);
      measure(dc, g_font_keys, g_keys, &ks);
      SelectObject(dc, g_font_keys);
      SetTextColor(dc, RGB(150, 138, 255));
      TextOutW(dc, PAD, (rc.bottom - ks.cy) / 2, g_keys, lstrlenW(g_keys));
      SelectObject(dc, g_font_text);
      SetTextColor(dc, RGB(236, 236, 240));
      {
        SIZE ts;
        measure(dc, g_font_text, g_what, &ts);
        TextOutW(dc, PAD + ks.cx + GAP, (rc.bottom - ts.cy) / 2, g_what, lstrlenW(g_what));
      }
      EndPaint(h, &ps);
      return 0;
    }
    case WM_TIMER:
      if (wp == OSD_TIMER) {
        KillTimer(h, OSD_TIMER);
        ShowWindow(h, SW_HIDE);
      }
      return 0;
    case WM_VT_SHOW:
      show_now();
      return 0;
    case WM_MOUSEACTIVATE:
      return MA_NOACTIVATE;
    case WM_NCHITTEST:
      return HTTRANSPARENT;
    default:
      return DefWindowProcW(h, msg, wp, lp);
  }
}

static int ensure_window(void) {
  WNDCLASSW wc;
  if (g_hwnd) return 0;
  memset(&wc, 0, sizeof(wc));
  wc.lpfnWndProc = osd_proc;
  wc.hInstance = GetModuleHandleW(NULL);
  wc.lpszClassName = L"VibeTypePopup";
  wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
  RegisterClassW(&wc); /* fails harmlessly if already registered */
  g_hwnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE |
                               WS_EX_TRANSPARENT | WS_EX_LAYERED,
                           L"VibeTypePopup", L"VibeType", WS_POPUP, 0, 0, 10, 10, NULL, NULL,
                           wc.hInstance, NULL);
  if (!g_hwnd) return -1;
  SetLayeredWindowAttributes(g_hwnd, 0, 235, LWA_ALPHA);
  g_font_keys = CreateFontW(-18, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                            OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                            DEFAULT_PITCH, L"Consolas");
  g_font_text = CreateFontW(-18, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                            OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                            DEFAULT_PITCH, L"Segoe UI");
  return 0;
}

static void widen(const char *in, WCHAR *out, int cap) {
  int n = MultiByteToWideChar(CP_UTF8, 0, in, -1, out, cap);
  if (n <= 0) out[0] = 0;
  out[cap - 1] = 0;
}

static void show_now(void) {
  HDC dc;
  SIZE ks, ts;
  RECT work;
  int w, h;
  HRGN rgn;
  dc = GetDC(g_hwnd);
  measure(dc, g_font_keys, g_keys, &ks);
  measure(dc, g_font_text, g_what, &ts);
  ReleaseDC(g_hwnd, dc);
  w = PAD + ks.cx + GAP + ts.cx + PAD;
  if (w > 640) w = 640;
  h = (ks.cy > ts.cy ? ks.cy : ts.cy) + 2 * 10;
  if (!SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0)) {
    work.left = work.top = 0;
    work.right = GetSystemMetrics(SM_CXSCREEN);
    work.bottom = GetSystemMetrics(SM_CYSCREEN);
  }
  SetWindowPos(g_hwnd, HWND_TOPMOST, work.right - w - 24, work.bottom - h - 24, w, h,
               SWP_NOACTIVATE | SWP_SHOWWINDOW);
  rgn = CreateRoundRectRgn(0, 0, w + 1, h + 1, 14, 14);
  if (rgn) SetWindowRgn(g_hwnd, rgn, TRUE); /* the window owns the region now */
  InvalidateRect(g_hwnd, NULL, TRUE);
  UpdateWindow(g_hwnd);
  SetTimer(g_hwnd, OSD_TIMER, OSD_SHOW_MS, NULL); /* restarts if already set */
}

/* Called from the keyboard hook: only store the text and post a message,
 * so the hook returns at once; the window is drawn by the message loop. */
void vt_osd_show(const char *keys, const char *what) {
  if (ensure_window() != 0) return;
  widen(keys, g_keys, (int)(sizeof(g_keys) / sizeof(g_keys[0])));
  widen(what, g_what, (int)(sizeof(g_what) / sizeof(g_what[0])));
  PostMessageW(g_hwnd, WM_VT_SHOW, 0, 0);
}

void vt_osd_shutdown(void) {
  if (g_hwnd) DestroyWindow(g_hwnd);
  g_hwnd = NULL;
  if (g_font_keys) DeleteObject(g_font_keys);
  if (g_font_text) DeleteObject(g_font_text);
  g_font_keys = g_font_text = NULL;
}
