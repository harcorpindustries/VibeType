/* End-to-end test of the Windows backend.
 *
 * A recorder hook is installed first, so it runs after the VibeType hook and
 * only sees what got through (passed keys and our injected output). Test
 * input is injected with SendInput. Exits 77 (skipped) when input injection
 * is unavailable, unless VT_E2E_REQUIRED is set. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../src/platform/win32/keymap.h"
#include "vibetype/dict.h"
#include "vibetype/engine.h"
#include "vibetype/keys.h"
#include "vibetype/platform.h"

typedef struct {
  vt_platform *plat;
  vt_engine *eng;
  vt_dict *dict;
} host;

static CRITICAL_SECTION g_lock;
static char g_rec[4096];
static HANDLE g_rec_stop, g_rec_ready;

static void rec_append(const char *s) {
  size_t n;
  EnterCriticalSection(&g_lock);
  n = strlen(g_rec);
  snprintf(g_rec + n, sizeof(g_rec) - n, "%s%s", n ? " " : "", s);
  LeaveCriticalSection(&g_lock);
}

static LRESULT CALLBACK rec_proc(int code, WPARAM wp, LPARAM lp) {
  if (code == HC_ACTION) {
    const KBDLLHOOKSTRUCT *k = (const KBDLLHOOKSTRUCT *)lp;
    int up = (wp == WM_KEYUP || wp == WM_SYSKEYUP);
    char tmp[64];
    if (k->vkCode == VK_PACKET) {
      if (!up) {
        snprintf(tmp, sizeof(tmp), "u:%c", (char)k->scanCode);
        rec_append(tmp);
      }
    } else {
      uint8_t hid = vt_win_to_hid(k->scanCode, (k->flags & LLKHF_EXTENDED) != 0,
                                  k->vkCode);
      const char *name = vt_key_name(hid);
      snprintf(tmp, sizeof(tmp), "%c%s", up ? '-' : '+', name ? name : "?");
      rec_append(tmp);
    }
  }
  return CallNextHookEx(NULL, code, wp, lp);
}

static DWORD WINAPI rec_thread(LPVOID arg) {
  HHOOK hook = SetWindowsHookExW(WH_KEYBOARD_LL, rec_proc, GetModuleHandleW(NULL), 0);
  (void)arg;
  SetEvent(g_rec_ready);
  if (!hook) return 1;
  for (;;) {
    MSG msg;
    DWORD r = MsgWaitForMultipleObjects(1, &g_rec_stop, FALSE, INFINITE, QS_ALLINPUT);
    if (r == WAIT_OBJECT_0) break;
    while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageW(&msg);
  }
  UnhookWindowsHookEx(hook);
  return 0;
}

static void take_record(char *out, size_t cap) {
  EnterCriticalSection(&g_lock);
  snprintf(out, cap, "%s", g_rec);
  g_rec[0] = '\0';
  LeaveCriticalSection(&g_lock);
}

static void on_output(void *ud, const vt_output *o) {
  host *h = (host *)ud;
  if (o->kind == VT_OUT_REPLAY) {
    vt_platform_send_key(h->plat, o->ev.key, o->ev.dir == VT_DOWN);
  } else if (o->kind == VT_OUT_FIRE) {
    const char *text = h->dict->entries[o->entry].payload;
    vt_platform_type_text(h->plat, text, strlen(text));
  }
}

static vt_verdict cb_key(void *ud, const vt_key_event *ev) {
  host *h = (host *)ud;
  return vt_engine_feed(h->eng, ev, on_output, h);
}

static void cb_timer(void *ud, uint64_t now) {
  host *h = (host *)ud;
  vt_engine_tick(h->eng, now, on_output, h);
}

static uint64_t cb_deadline(void *ud) {
  host *h = (host *)ud;
  return vt_engine_deadline(h->eng);
}

static DWORD WINAPI plat_thread(LPVOID arg) {
  return vt_platform_run((vt_platform *)arg) == 0 ? 0u : 1u;
}

/* Inject a "physical" key (not marked as VibeType output). */
static int src_key(uint8_t hid, int down) {
  INPUT in;
  int ext = 0;
  unsigned vk = 0;
  unsigned sc = vt_win_from_hid(hid, &ext, &vk);
  memset(&in, 0, sizeof(in));
  in.type = INPUT_KEYBOARD;
  in.ki.wScan = (WORD)sc;
  in.ki.dwFlags = KEYEVENTF_SCANCODE | (ext ? (DWORD)KEYEVENTF_EXTENDEDKEY : 0u) |
                  (down ? 0u : (DWORD)KEYEVENTF_KEYUP);
  return SendInput(1, &in, sizeof(INPUT)) == 1 ? 0 : -1;
}

static int expect_stream(const char *label, const char *got, const char *want) {
  if (strcmp(got, want) == 0) {
    printf("ok   %s: %s\n", label, got);
    return 0;
  }
  printf("FAIL %s\n  got:  %s\n  want: %s\n", label, got, want);
  return 1;
}

int main(void) {
  static const char *dict_src =
      "[settings]\nwindow_ms = 150\nmin_overlap_ms = 30\n"
      "[[chord]]\nkeys = \"a+s\"\noutput = \"as!\"\n";
  const char *req = getenv("VT_E2E_REQUIRED");
  int required = req && *req;
  vt_dict dict;
  host h;
  vt_platform_callbacks cb;
  char err[256], got[4096];
  HANDLE rt, pt;
  int failures = 0;

  InitializeCriticalSection(&g_lock);
  g_rec_stop = CreateEventW(NULL, TRUE, FALSE, NULL);
  g_rec_ready = CreateEventW(NULL, TRUE, FALSE, NULL);
  rt = CreateThread(NULL, 0, rec_thread, NULL, 0, NULL);
  WaitForSingleObject(g_rec_ready, 5000);

  vt_dict_init(&dict);
  if (vt_dict_load_string(&dict, dict_src, strlen(dict_src), err, sizeof(err))) {
    fprintf(stderr, "dict: %s\n", err);
    return 1;
  }
  h.dict = &dict;
  h.eng = vt_engine_create(&dict);
  memset(&cb, 0, sizeof(cb));
  cb.on_key = cb_key;
  cb.on_timer = cb_timer;
  cb.next_deadline = cb_deadline;
  cb.ud = &h;
  if (vt_platform_create(&h.plat, &cb, NULL, err, sizeof(err))) {
    fprintf(stderr, "platform: %s\n", err);
    return 1;
  }
  printf("backend: %s\n", vt_platform_name());
  pt = CreateThread(NULL, 0, plat_thread, h.plat, 0, NULL);
  Sleep(300);
  take_record(got, sizeof(got));

  if (src_key(VT_KEY_X, 1) != 0) {
    fprintf(stderr, "SendInput failed (%lu): no interactive input here\n", GetLastError());
    return required ? 1 : 77;
  }
  src_key(VT_KEY_X, 0);
  Sleep(200);
  take_record(got, sizeof(got));
  failures += expect_stream("passthrough", got, "+x -x");

  src_key(VT_KEY_A, 1);
  Sleep(10);
  src_key(VT_KEY_S, 1);
  Sleep(100);
  src_key(VT_KEY_A, 0);
  src_key(VT_KEY_S, 0);
  Sleep(200);
  take_record(got, sizeof(got));
  failures += expect_stream("chord", got, "u:a u:s u:!");

  src_key(VT_KEY_A, 1);
  src_key(VT_KEY_S, 1);
  src_key(VT_KEY_A, 0);
  src_key(VT_KEY_S, 0);
  Sleep(200);
  take_record(got, sizeof(got));
  failures += expect_stream("rollover", got, "+a +s -a -s");

  src_key(VT_KEY_A, 1);
  Sleep(400);
  src_key(VT_KEY_A, 0);
  Sleep(200);
  take_record(got, sizeof(got));
  failures += expect_stream("single", got, "+a -a");

  vt_platform_stop(h.plat);
  WaitForSingleObject(pt, 5000);
  SetEvent(g_rec_stop);
  WaitForSingleObject(rt, 5000);
  vt_platform_destroy(h.plat);
  vt_engine_destroy(h.eng);
  vt_dict_free(&dict);
  printf("%d failure(s)\n", failures);
  return failures ? 1 : 0;
}
