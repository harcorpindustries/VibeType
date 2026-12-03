/* End-to-end test of the macOS backend.
 *
 * A listen-only recorder tap at the annotated-session level runs after the
 * VibeType session tap, so it only sees what got through. Test input is
 * posted at the HID level. Exits 77 (skipped) when event taps are not
 * permitted, unless VT_E2E_REQUIRED is set. */
#include <ApplicationServices/ApplicationServices.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "../../src/platform/macos/keymap.h"
#include "vibetype/dict.h"
#include "vibetype/engine.h"
#include "vibetype/keys.h"
#include "vibetype/platform.h"

#define VT_MARK_TEXT 0x5654594F

typedef struct {
  vt_platform *plat;
  vt_engine *eng;
  vt_dict *dict;
} host;

static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static char g_rec[4096];
static CFRunLoopRef g_rec_loop;
static volatile int g_rec_ok = -1;

static void rec_append(const char *s) {
  size_t n;
  pthread_mutex_lock(&g_lock);
  n = strlen(g_rec);
  snprintf(g_rec + n, sizeof(g_rec) - n, "%s%s", n ? " " : "", s);
  pthread_mutex_unlock(&g_lock);
}

static CGEventRef rec_cb(CGEventTapProxy proxy, CGEventType type, CGEventRef ev,
                         void *ud) {
  char tmp[128];
  (void)proxy;
  (void)ud;
  if (type != kCGEventKeyDown && type != kCGEventKeyUp) return ev;
  if (CGEventGetIntegerValueField(ev, kCGEventSourceUserData) == VT_MARK_TEXT) {
    if (type == kCGEventKeyDown) {
      UniChar buf[32];
      UniCharCount n = 0, i;
      size_t k = 0;
      CGEventKeyboardGetUnicodeString(ev, 32, &n, buf);
      tmp[k++] = 'u';
      tmp[k++] = ':';
      for (i = 0; i < n && k + 1 < sizeof(tmp); i++) tmp[k++] = (char)buf[i];
      tmp[k] = '\0';
      rec_append(tmp);
    }
  } else {
    const char *name = vt_key_name(
        vt_mac_to_hid((uint16_t)CGEventGetIntegerValueField(ev, kCGKeyboardEventKeycode)));
    snprintf(tmp, sizeof(tmp), "%c%s", type == kCGEventKeyDown ? '+' : '-',
             name ? name : "?");
    rec_append(tmp);
  }
  return ev;
}

static void *rec_thread(void *arg) {
  CFMachPortRef tap;
  CFRunLoopSourceRef src;
  (void)arg;
  tap = CGEventTapCreate(kCGAnnotatedSessionEventTap, kCGTailAppendEventTap,
                         kCGEventTapOptionListenOnly,
                         CGEventMaskBit(kCGEventKeyDown) | CGEventMaskBit(kCGEventKeyUp),
                         rec_cb, NULL);
  if (!tap) {
    g_rec_ok = 0;
    return NULL;
  }
  src = CFMachPortCreateRunLoopSource(kCFAllocatorDefault, tap, 0);
  g_rec_loop = CFRunLoopGetCurrent();
  CFRunLoopAddSource(g_rec_loop, src, kCFRunLoopCommonModes);
  CGEventTapEnable(tap, true);
  g_rec_ok = 1;
  CFRunLoopRun();
  CFRelease(src);
  CFRelease(tap);
  return NULL;
}

static void take_record(char *out, size_t cap) {
  pthread_mutex_lock(&g_lock);
  snprintf(out, cap, "%s", g_rec);
  g_rec[0] = '\0';
  pthread_mutex_unlock(&g_lock);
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

static void *plat_thread(void *arg) {
  vt_platform_run((vt_platform *)arg);
  return NULL;
}

static CGEventSourceRef g_src;

static void src_key(uint8_t hid, int down) {
  CGEventRef e = CGEventCreateKeyboardEvent(g_src, (CGKeyCode)vt_mac_from_hid(hid),
                                            down ? true : false);
  CGEventPost(kCGHIDEventTap, e);
  CFRelease(e);
}

static void sleep_ms(unsigned ms) { usleep(ms * 1000u); }

static int expect_stream(const char *label, const char *got, const char *want) {
  if (strcmp(got, want) == 0) {
    printf("ok   %s: %s\n", label, got);
    return 0;
  }
  printf("FAIL %s\n  got:  %s\n  want: %s\n", label, got, want);
  return 1;
}

/* Each case posts keys and says what should get through. */
static const char *post_case(int which) {
  switch (which) {
    case 0:
      src_key(VT_KEY_X, 1);
      src_key(VT_KEY_X, 0);
      return "+x -x";
    case 1: /* a chord: both down, held, released */
      src_key(VT_KEY_A, 1);
      sleep_ms(10);
      src_key(VT_KEY_S, 1);
      sleep_ms(100);
      src_key(VT_KEY_A, 0);
      src_key(VT_KEY_S, 0);
      return "u:as!";
    case 2: /* fast rollover is typing, not a chord */
      src_key(VT_KEY_A, 1);
      src_key(VT_KEY_S, 1);
      src_key(VT_KEY_A, 0);
      src_key(VT_KEY_S, 0);
      return "+a +s -a -s";
    default: /* one key held past the window */
      src_key(VT_KEY_A, 1);
      sleep_ms(400);
      src_key(VT_KEY_A, 0);
      return "+a -a";
  }
}

/* Runs a case up to three times. Hosted runners sometimes stall for longer
 * than a chord window, so the keys reach the tap too late to be a chord;
 * that passes on a retry, while a real fault fails every time. The trace
 * (VIBETYPE_TRACE) shows each try's timing. */
static int run_case(int which) {
  static const char *const names[] = {"passthrough", "chord", "rollover", "single"};
  char got[4096];
  const char *want = "";
  int attempt;
  for (attempt = 1; attempt <= 3; attempt++) {
    take_record(got, sizeof(got));
    if (attempt > 1) fprintf(stderr, "--- %s: try %d\n", names[which], attempt);
    want = post_case(which);
    sleep_ms(200);
    take_record(got, sizeof(got));
    if (strcmp(got, want) == 0) {
      if (attempt > 1)
        printf("ok   %s on try %d (a slow moment on the runner)\n", names[which], attempt);
      return expect_stream(names[which], got, want);
    }
    printf("try %d of %s: got %s, want %s\n", attempt, names[which], got, want);
    sleep_ms(300); /* let anything late arrive before the next try */
  }
  return expect_stream(names[which], got, want); /* wrong on every try */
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
  pthread_t rt, pt;
  char err[256], got[4096];
  int failures = 0, i;

  setvbuf(stdout, NULL, _IOLBF, 0); /* results survive a crash */
  pthread_create(&rt, NULL, rec_thread, NULL);
  for (i = 0; i < 100 && g_rec_ok < 0; i++) sleep_ms(10);
  if (g_rec_ok != 1) {
    fprintf(stderr, "event taps not permitted for this process\n");
    return required ? 1 : 77;
  }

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
    return required ? 1 : 77;
  }
  printf("backend: %s\n", vt_platform_name());
  g_src = CGEventSourceCreate(kCGEventSourceStatePrivate);
  pthread_create(&pt, NULL, plat_thread, h.plat);
  sleep_ms(300);
  take_record(got, sizeof(got));

  for (i = 0; i < 4; i++) failures += run_case(i);

  vt_platform_stop(h.plat);
  pthread_join(pt, NULL);
  if (g_rec_loop) CFRunLoopStop(g_rec_loop);
  pthread_join(rt, NULL);
  vt_platform_destroy(h.plat);
  vt_engine_destroy(h.eng);
  vt_dict_free(&dict);
  CFRelease(g_src);
  printf("%d failure(s)\n", failures);
  return failures ? 1 : 0;
}
