/* Windows backend: a low-level keyboard hook sees every key system-wide and
 * can swallow it; SendInput injects keys and Unicode text. Events we inject
 * carry a marker in dwExtraInfo so the hook ignores them. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "keymap.h"
#include "vibetype/keys.h"
#include "vibetype/keyset.h"
#include "vibetype/platform.h"

#define VT_INJECT_MARK ((ULONG_PTR)0x5654594Eu)

struct vt_platform {
  vt_platform_callbacks cb;
  HHOOK hook;
  HANDLE stop_event;
  HANDLE wake_event;
  vt_keyset held; /* physical keys currently down */
  /* Our injected events still queued ahead of new input. While any are in
   * flight, keys that should pass are re-injected instead, so they cannot
   * overtake earlier output. */
  long in_flight;
  uint64_t last_inject_us;
};

/* The hook procedure has no user pointer; only one platform can run. */
static vt_platform *g_active = NULL;

uint64_t vt_platform_now_us(void) {
  static LARGE_INTEGER freq;
  LARGE_INTEGER c;
  if (freq.QuadPart == 0) QueryPerformanceFrequency(&freq);
  QueryPerformanceCounter(&c);
  return (uint64_t)(c.QuadPart / freq.QuadPart) * 1000000u +
         (uint64_t)(c.QuadPart % freq.QuadPart) * 1000000u /
             (uint64_t)freq.QuadPart;
}

const char *vt_platform_name(void) { return "win32-hook"; }

static UINT send_inputs(vt_platform *p, UINT n, INPUT *ins) {
  UINT sent = SendInput(n, ins, sizeof(INPUT));
  p->in_flight += (long)sent;
  p->last_inject_us = vt_platform_now_us();
  return sent;
}

/* Re-inject a physical event (marked as ours) to keep ordering. */
static int reinject(vt_platform *p, const KBDLLHOOKSTRUCT *k, int up) {
  INPUT in;
  memset(&in, 0, sizeof(in));
  in.type = INPUT_KEYBOARD;
  in.ki.dwExtraInfo = VT_INJECT_MARK;
  if (k->scanCode) {
    in.ki.wScan = (WORD)k->scanCode;
    in.ki.dwFlags = KEYEVENTF_SCANCODE;
  } else {
    in.ki.wVk = (WORD)k->vkCode;
  }
  if (k->flags & LLKHF_EXTENDED) in.ki.dwFlags |= KEYEVENTF_EXTENDEDKEY;
  if (up) in.ki.dwFlags |= KEYEVENTF_KEYUP;
  return send_inputs(p, 1, &in) == 1;
}

static LRESULT CALLBACK ll_proc(int code, WPARAM wp, LPARAM lp) {
  vt_platform *p = g_active;
  if (code == HC_ACTION && p) {
    const KBDLLHOOKSTRUCT *k = (const KBDLLHOOKSTRUCT *)lp;
    if (k->dwExtraInfo == VT_INJECT_MARK) {
      if (p->in_flight > 0) p->in_flight--;
    } else {
      uint8_t hid = vt_win_to_hid(k->scanCode, (k->flags & LLKHF_EXTENDED) != 0,
                                  k->vkCode);
      if (hid) {
        vt_key_event ev;
        int up = (wp == WM_KEYUP || wp == WM_SYSKEYUP);
        ev.t_us = vt_platform_now_us();
        {
          /* k->time is in (coarse) milliseconds. Only correct when the
           * event clearly waited in the queue. */
          DWORD age = GetTickCount() - k->time;
          if (age > 20 && age < 2000 && ev.t_us > (uint64_t)age * 1000u)
            ev.t_us -= (uint64_t)age * 1000u;
        }
        ev.key = hid;
        ev.dir = (uint8_t)(up ? VT_UP : VT_DOWN);
        if (up) vt_keyset_remove(&p->held, hid);
        else vt_keyset_add(&p->held, hid);
        if (p->cb.on_key(p->cb.ud, &ev) == VT_SUPPRESS) return 1;
        /* Injected events that never came back (blocked by UIPI, say)
         * must not keep us re-injecting forever. */
        if (p->in_flight > 0 && vt_platform_now_us() - p->last_inject_us > 500000u)
          p->in_flight = 0;
        if (p->in_flight > 0 && reinject(p, k, up)) return 1;
      }
    }
  }
  return CallNextHookEx(NULL, code, wp, lp);
}

int vt_platform_create(vt_platform **out, const vt_platform_callbacks *cb,
                       const vt_platform_options *opt, char *err,
                       size_t errlen) {
  vt_platform *p;
  (void)opt;
  *out = NULL;
  if (g_active) {
    snprintf(err, errlen, "another input hook is already active");
    return -1;
  }
  p = (vt_platform *)calloc(1, sizeof(*p));
  if (!p) {
    snprintf(err, errlen, "out of memory");
    return -1;
  }
  p->cb = *cb;
  p->stop_event = CreateEventW(NULL, TRUE, FALSE, NULL);
  p->wake_event = CreateEventW(NULL, FALSE, FALSE, NULL);
  if (!p->stop_event || !p->wake_event) {
    snprintf(err, errlen, "CreateEvent failed (%lu)", GetLastError());
    vt_platform_destroy(p);
    return -1;
  }
  *out = p;
  return 0;
}

void vt_platform_destroy(vt_platform *p) {
  if (!p) return;
  if (p->stop_event) CloseHandle(p->stop_event);
  if (p->wake_event) CloseHandle(p->wake_event);
  free(p);
}

void vt_platform_stop(vt_platform *p) { SetEvent(p->stop_event); }

void vt_platform_wake(vt_platform *p) { SetEvent(p->wake_event); }

static void run_timers(vt_platform *p) {
  int guard = 0;
  for (;;) {
    uint64_t dl = p->cb.next_deadline ? p->cb.next_deadline(p->cb.ud) : 0;
    uint64_t now = vt_platform_now_us();
    if (!dl || now < dl || guard++ > 16) return;
    p->cb.on_timer(p->cb.ud, now);
  }
}

int vt_platform_run(vt_platform *p) {
  int rc = 0;
  g_active = p;
  p->hook = SetWindowsHookExW(WH_KEYBOARD_LL, ll_proc, GetModuleHandleW(NULL), 0);
  if (!p->hook) {
    g_active = NULL;
    return -1;
  }
  timeBeginPeriod(1); /* 1 ms timer resolution for chord windows */
  for (;;) {
    DWORD timeout = INFINITE, r;
    uint64_t dl = p->cb.next_deadline ? p->cb.next_deadline(p->cb.ud) : 0;
    MSG msg;
    if (dl) {
      uint64_t now = vt_platform_now_us();
      timeout = dl <= now ? 0 : (DWORD)((dl - now + 999u) / 1000u);
    }
    {
      HANDLE hs[2];
      hs[0] = p->stop_event;
      hs[1] = p->wake_event;
      r = MsgWaitForMultipleObjectsEx(2, hs, timeout, QS_ALLINPUT,
                                      MWMO_INPUTAVAILABLE);
    }
    if (r == WAIT_OBJECT_0) break;
    if (r == WAIT_OBJECT_0 + 1 && p->cb.on_wake) p->cb.on_wake(p->cb.ud);
    if (r == WAIT_FAILED) {
      rc = -1;
      break;
    }
    while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
      if (msg.message == WM_QUIT) goto done;
      TranslateMessage(&msg);
      DispatchMessageW(&msg);
    }
    run_timers(p);
  }
done:
  timeEndPeriod(1);
  UnhookWindowsHookEx(p->hook);
  p->hook = NULL;
  g_active = NULL;
  return rc;
}

static void fill_key(INPUT *in, uint8_t hid, int down) {
  int ext = 0;
  unsigned vk = 0;
  unsigned sc = vt_win_from_hid(hid, &ext, &vk);
  memset(in, 0, sizeof(*in));
  in->type = INPUT_KEYBOARD;
  in->ki.dwExtraInfo = VT_INJECT_MARK;
  if (sc) {
    in->ki.wScan = (WORD)sc;
    in->ki.dwFlags = KEYEVENTF_SCANCODE;
    if (ext) in->ki.dwFlags |= KEYEVENTF_EXTENDEDKEY;
  } else {
    in->ki.wVk = (WORD)vk;
    if (vk == VK_MEDIA_PLAY_PAUSE || vk == VK_MEDIA_STOP ||
        vk == VK_MEDIA_PREV_TRACK || vk == VK_MEDIA_NEXT_TRACK ||
        vk == VK_VOLUME_MUTE || vk == VK_VOLUME_DOWN || vk == VK_VOLUME_UP)
      in->ki.dwFlags |= KEYEVENTF_EXTENDEDKEY;
  }
  if (!down) in->ki.dwFlags |= KEYEVENTF_KEYUP;
}

int vt_platform_send_key(vt_platform *p, uint8_t key, int down) {
  INPUT in;
  int ext;
  unsigned vk;
  if (!vt_win_from_hid(key, &ext, &vk) && !vk) return -1;
  fill_key(&in, key, down);
  return send_inputs(p, 1, &in) == 1 ? 0 : -1;
}

static void fill_unicode(INPUT *in, WCHAR ch, int down) {
  memset(in, 0, sizeof(*in));
  in->type = INPUT_KEYBOARD;
  in->ki.wScan = ch;
  in->ki.dwFlags = KEYEVENTF_UNICODE | (down ? 0u : (DWORD)KEYEVENTF_KEYUP);
  in->ki.dwExtraInfo = VT_INJECT_MARK;
}

int vt_platform_type_text(vt_platform *p, const char *utf8, size_t len) {
  static const uint8_t mods[] = {VT_KEY_LCTRL, VT_KEY_RCTRL, VT_KEY_LALT,
                                 VT_KEY_RALT,  VT_KEY_LMETA, VT_KEY_RMETA,
                                 VT_KEY_LSHIFT, VT_KEY_RSHIFT};
  WCHAR *w = NULL;
  INPUT *ins = NULL;
  int wn, i;
  size_t n = 0, cap, m;
  UINT sent;

  if (len == 0) return 0;
  if (len > 0x7FFFFFFF) return -1;
  wn = MultiByteToWideChar(CP_UTF8, 0, utf8, (int)len, NULL, 0);
  if (wn <= 0) return -1;
  w = (WCHAR *)malloc((size_t)wn * sizeof(WCHAR));
  cap = (size_t)wn * 2 + 2 * sizeof(mods);
  ins = (INPUT *)malloc(cap * sizeof(INPUT));
  if (!w || !ins) {
    free(w);
    free(ins);
    return -1;
  }
  MultiByteToWideChar(CP_UTF8, 0, utf8, (int)len, w, wn);

  /* Lift held modifiers so they do not turn text into shortcuts. */
  for (m = 0; m < sizeof(mods); m++)
    if (vt_keyset_has(&p->held, mods[m])) fill_key(&ins[n++], mods[m], 0);

  for (i = 0; i < wn; i++) {
    WCHAR c = w[i];
    if (c == L'\r') continue;
    if (c == L'\n' || c == L'\t') {
      uint8_t key = (uint8_t)((c == L'\n') ? VT_KEY_ENTER : VT_KEY_TAB);
      fill_key(&ins[n++], key, 1);
      fill_key(&ins[n++], key, 0);
      continue;
    }
    fill_unicode(&ins[n++], c, 1);
    fill_unicode(&ins[n++], c, 0);
  }
  for (m = 0; m < sizeof(mods); m++)
    if (vt_keyset_has(&p->held, mods[m])) fill_key(&ins[n++], mods[m], 1);

  /* One call: SendInput does not interleave other input with the batch. */
  sent = send_inputs(p, (UINT)n, ins);
  free(w);
  free(ins);
  return sent == (UINT)n ? 0 : -1;
}

void vt_platform_set_layout(vt_platform *p, const char *setting) {
  (void)p;
  (void)setting;
}

void vt_platform_check_layout(vt_platform *p) { (void)p; }

void vt_platform_layout_desc(vt_platform *p, char *buf, size_t cap) {
  (void)p;
  if (cap) snprintf(buf, cap, "system");
}
