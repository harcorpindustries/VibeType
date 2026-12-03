/* macOS backend: a CGEventTap at the session level sees every key event and
 * can drop it; CGEventPost injects keys and Unicode text. Requires the
 * Accessibility (and on newer systems Input Monitoring) permission. */
#include <ApplicationServices/ApplicationServices.h>
#include <mach/mach_time.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <time.h>

#include "keymap.h"
#include "vibetype/keys.h"
#include "vibetype/keyset.h"
#include "vibetype/platform.h"

/* Marks on events we post, so the tap lets them through untouched. */
#define VT_MARK_KEY 0x5654594E
#define VT_MARK_TEXT 0x5654594F

/* Device-dependent modifier bits (IOKit NX_DEVICE*KEYMASK). */
static const struct {
  uint8_t hid;
  uint64_t bit;
} k_mod_bits[] = {
  {VT_KEY_LCTRL, 0x00000001}, {VT_KEY_LSHIFT, 0x00000002},
  {VT_KEY_RSHIFT, 0x00000004}, {VT_KEY_LMETA, 0x00000008},
  {VT_KEY_RMETA, 0x00000010}, {VT_KEY_LALT, 0x00000020},
  {VT_KEY_RALT, 0x00000040}, {VT_KEY_RCTRL, 0x00002000},
};

struct vt_platform {
  vt_platform_callbacks cb;
  CFMachPortRef tap;
  CFRunLoopSourceRef source;
  CFRunLoopRef runloop;
  CGEventSourceRef esrc;
  vt_keyset held;
  atomic_int stop;
  atomic_int wake;
  /* Posted events not yet seen back at our tap. While any are in flight,
   * events that should pass are re-posted instead so they cannot overtake
   * earlier output. */
  long in_flight;
  uint64_t last_post_us;
};

uint64_t vt_platform_now_us(void) {
  return clock_gettime_nsec_np(CLOCK_UPTIME_RAW) / 1000u;
}

/* CGEventTimestamp is in mach_absolute_time units on some systems and in
 * nanoseconds on others. On Apple Silicon the two differ ~41x, so comparing
 * a real event (which is at most seconds old) against both clocks decides
 * reliably. On Intel they are the same unit and either choice works. */
static mach_timebase_info_data_t g_tb;
static int g_ts_mach = -1;
static int g_trace = -1; /* VIBETYPE_TRACE=1 logs every event decision */

static int tracing(void) {
  if (g_trace < 0) {
    const char *t = getenv("VIBETYPE_TRACE");
    g_trace = (t && *t == '1') ? 1 : 0;
  }
  return g_trace;
}

static uint64_t event_time_us(CGEventRef ev) {
  uint64_t ts = CGEventGetTimestamp(ev), now = vt_platform_now_us(), us;
  if (ts == 0) return now;
  if (g_ts_mach < 0) {
    uint64_t mach = mach_absolute_time();
    uint64_t ns = clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
    mach_timebase_info(&g_tb);
    g_ts_mach = (ts > mach ? ts - mach : mach - ts) < (ts > ns ? ts - ns : ns - ts);
  }
  if (g_ts_mach) us = ts / 1000u * g_tb.numer / g_tb.denom;
  else us = ts / 1000u;
  return (us <= now && now - us < 2000000u) ? us : now;
}

const char *vt_platform_name(void) { return "macos-eventtap"; }

static int modifier_down(uint8_t hid, CGEventFlags flags) {
  size_t i;
  for (i = 0; i < sizeof(k_mod_bits) / sizeof(k_mod_bits[0]); i++)
    if (k_mod_bits[i].hid == hid) return ((uint64_t)flags & k_mod_bits[i].bit) != 0;
  return -1;
}

static void post(vt_platform *p, CGEventRef e, int64_t mark) {
  CGEventSetIntegerValueField(e, kCGEventSourceUserData, mark);
  CGEventPost(kCGHIDEventTap, e);
  CFRelease(e);
  p->in_flight++;
  p->last_post_us = vt_platform_now_us();
}

static CGEventRef tap_cb(CGEventTapProxy proxy, CGEventType type, CGEventRef ev,
                         void *ud) {
  vt_platform *p = (vt_platform *)ud;
  vt_key_event ke;
  int64_t mark;
  uint8_t hid;
  int down;
  (void)proxy;

  if (type == kCGEventTapDisabledByTimeout || type == kCGEventTapDisabledByUserInput) {
    CGEventTapEnable(p->tap, true);
    return ev;
  }
  if (type != kCGEventKeyDown && type != kCGEventKeyUp && type != kCGEventFlagsChanged)
    return ev;
  mark = CGEventGetIntegerValueField(ev, kCGEventSourceUserData);
  if (mark == VT_MARK_KEY || mark == VT_MARK_TEXT) {
    if (p->in_flight > 0) p->in_flight--;
    return ev;
  }

  hid = vt_mac_to_hid((uint16_t)CGEventGetIntegerValueField(ev, kCGKeyboardEventKeycode));
  if (!hid || hid == VT_KEY_CAPSLOCK) return ev; /* caps lock only toggles */

  if (type == kCGEventFlagsChanged) {
    down = modifier_down(hid, CGEventGetFlags(ev));
    if (down < 0) return ev;
  } else {
    down = (type == kCGEventKeyDown);
  }
  if (down) vt_keyset_add(&p->held, hid);
  else vt_keyset_remove(&p->held, hid);

  ke.t_us = event_time_us(ev);
  ke.key = hid;
  ke.dir = (uint8_t)(down ? VT_DOWN : VT_UP);
  if (p->cb.on_key(p->cb.ud, &ke) == VT_SUPPRESS) {
    if (tracing())
      fprintf(stderr, "trace key=%u %s raw=%llu t=%llu now=%llu mach=%d inflight=%ld -> suppress\n",
              hid, down ? "down" : "up", (unsigned long long)CGEventGetTimestamp(ev),
              (unsigned long long)ke.t_us, (unsigned long long)vt_platform_now_us(), g_ts_mach,
              p->in_flight);
    return NULL;
  }
  if (tracing())
    fprintf(stderr, "trace key=%u %s raw=%llu t=%llu now=%llu mach=%d inflight=%ld -> pass\n",
            hid, down ? "down" : "up", (unsigned long long)CGEventGetTimestamp(ev),
            (unsigned long long)ke.t_us, (unsigned long long)vt_platform_now_us(), g_ts_mach,
            p->in_flight);
  if (p->in_flight > 0 && vt_platform_now_us() - p->last_post_us > 500000u)
    p->in_flight = 0;
  if (p->in_flight > 0) {
    CGEventRef copy = CGEventCreateCopy(ev);
    if (copy) {
      post(p, copy, VT_MARK_KEY);
      return NULL;
    }
  }
  return ev;
}

void vt_mac_latency_critical(void); /* media.m */

int vt_platform_create(vt_platform **out, const vt_platform_callbacks *cb,
                       const vt_platform_options *opt, char *err,
                       size_t errlen) {
  vt_platform *p;
  CGEventMask mask = CGEventMaskBit(kCGEventKeyDown) | CGEventMaskBit(kCGEventKeyUp) |
                     CGEventMaskBit(kCGEventFlagsChanged);
  (void)opt;
  *out = NULL;
  p = (vt_platform *)calloc(1, sizeof(*p));
  if (!p) {
    snprintf(err, errlen, "out of memory");
    return -1;
  }
  p->cb = *cb;
  vt_mac_latency_critical();
  atomic_init(&p->stop, 0);
  atomic_init(&p->wake, 0);
  p->tap = CGEventTapCreate(kCGSessionEventTap, kCGHeadInsertEventTap,
                            kCGEventTapOptionDefault, mask, tap_cb, p);
  if (!p->tap) {
    snprintf(err, errlen,
             "cannot create event tap: allow VibeType under System Settings > "
             "Privacy & Security > Accessibility and Input Monitoring");
    free(p);
    return -1;
  }
  {
    /* Without Input Monitoring the tap still starts but sees only
     * shortcuts; asking puts VibeType in the list (once per process). */
    static int asked;
    /* only the service started at login asks (its parent is launchd), never
     * a copy run by hand or by tests */
    if (!asked && getppid() == 1 && !CGPreflightListenEventAccess()) {
      asked = 1;
      CGRequestListenEventAccess();
    }
  }
  p->source = CFMachPortCreateRunLoopSource(kCFAllocatorDefault, p->tap, 0);
  p->esrc = CGEventSourceCreate(kCGEventSourceStateHIDSystemState);
  if (!p->source || !p->esrc) {
    snprintf(err, errlen, "cannot create run loop or event source");
    vt_platform_destroy(p);
    return -1;
  }
  *out = p;
  return 0;
}

void vt_platform_destroy(vt_platform *p) {
  if (!p) return;
  if (p->tap) {
    CGEventTapEnable(p->tap, false);
    CFMachPortInvalidate(p->tap);
    CFRelease(p->tap);
  }
  if (p->source) CFRelease(p->source);
  if (p->esrc) CFRelease(p->esrc);
  if (p->runloop) CFRelease(p->runloop);
  free(p);
}

void vt_platform_stop(vt_platform *p) {
  atomic_store(&p->stop, 1);
  if (p->runloop) {
    CFRunLoopStop(p->runloop);
    CFRunLoopWakeUp(p->runloop);
  }
}

void vt_platform_wake(vt_platform *p) {
  atomic_store(&p->wake, 1);
  if (p->runloop) CFRunLoopStop(p->runloop);
}

static void run_timers(vt_platform *p) {
  int guard = 0;
  for (;;) {
    uint64_t dl = p->cb.next_deadline ? p->cb.next_deadline(p->cb.ud) : 0;
    uint64_t now = vt_platform_now_us();
    if (!dl || now < dl || guard++ > 16) return;
    if (tracing())
      fprintf(stderr, "trace timer dl=%llu now=%llu\n", (unsigned long long)dl,
              (unsigned long long)now);
    p->cb.on_timer(p->cb.ud, now);
  }
}

int vt_platform_run(vt_platform *p) {
  /* Kept (retained) until destroy: stop and wake come from other threads
   * and may arrive just as this thread finishes and its run loop goes away. */
  CFRunLoopRef cur = CFRunLoopGetCurrent();
  if (p->runloop != cur) {
    if (p->runloop) CFRelease(p->runloop);
    p->runloop = (CFRunLoopRef)CFRetain(cur);
  }
  CFRunLoopAddSource(p->runloop, p->source, kCFRunLoopCommonModes);
  CGEventTapEnable(p->tap, true);
  while (!atomic_load(&p->stop)) {
    double secs = 0.25;
    uint64_t dl = p->cb.next_deadline ? p->cb.next_deadline(p->cb.ud) : 0;
    if (dl) {
      uint64_t now = vt_platform_now_us();
      double until = dl <= now ? 0.0 : (double)(dl - now) / 1e6;
      if (until < secs) secs = until;
    }
    CFRunLoopRunInMode(kCFRunLoopDefaultMode, secs, true);
    if (atomic_exchange(&p->wake, 0) && p->cb.on_wake) p->cb.on_wake(p->cb.ud);
    run_timers(p);
  }
  CFRunLoopRemoveSource(p->runloop, p->source, kCFRunLoopCommonModes);
  return 0;
}



int vt_mac_media_key(int nx_key);    /* media.m */

/* NX_KEYTYPE_* codes for keys that macOS handles as system events. */
static int nx_key_for(uint8_t hid) {
  switch (hid) {
    case VT_KEY_VOLUMEUP: return 0;
    case VT_KEY_VOLUMEDOWN: return 1;
    case VT_KEY_BRIGHTNESS_UP: return 2;
    case VT_KEY_BRIGHTNESS_DOWN: return 3;
    case VT_KEY_MUTE: return 7;
    case VT_KEY_MEDIA_PLAYPAUSE: return 16;
    case VT_KEY_MEDIA_NEXT: return 17;
    case VT_KEY_MEDIA_PREV: return 18;
    default: return -1;
  }
}

int vt_platform_send_key(vt_platform *p, uint8_t key, int down) {
  int nx = nx_key_for(key);
  int vk;
  CGEventRef e;
  if (nx >= 0) return down ? vt_mac_media_key(nx) : 0; /* one event = press+release */
  vk = vt_mac_from_hid(key);
  if (vk < 0) return -1;
  e = CGEventCreateKeyboardEvent(p->esrc, (CGKeyCode)vk, down ? true : false);
  if (!e) return -1;
  post(p, e, VT_MARK_KEY);
  return 0;
}

static int post_unicode(vt_platform *p, const UniChar *s, size_t n) {
  int d;
  for (d = 1; d >= 0; d--) {
    CGEventRef e = CGEventCreateKeyboardEvent(p->esrc, 0, d ? true : false);
    if (!e) return -1;
    CGEventKeyboardSetUnicodeString(e, (UniCharCount)n, s);
    CGEventSetFlags(e, (CGEventFlags)0); /* ignore held modifiers */
    post(p, e, VT_MARK_TEXT);
  }
  return 0;
}

int vt_platform_type_text(vt_platform *p, const char *utf8, size_t len) {
  CFStringRef str;
  CFIndex n, i, run = 0;
  UniChar *buf;
  int rc = 0;
  if (len == 0) return 0;
  str = CFStringCreateWithBytes(kCFAllocatorDefault, (const UInt8 *)utf8,
                                (CFIndex)len, kCFStringEncodingUTF8, false);
  if (!str) return -1;
  n = CFStringGetLength(str);
  buf = (UniChar *)malloc((size_t)(n > 0 ? n : 1) * sizeof(UniChar));
  if (!buf) {
    CFRelease(str);
    return -1;
  }
  CFStringGetCharacters(str, CFRangeMake(0, n), buf);
  CFRelease(str);

  /* Batches of up to 16 UTF-16 units per event; newline and tab are sent as
   * real keys so editors handle them (auto-indent, focus, ...). */
  for (i = 0; i <= n; i++) {
    int special = (i < n) && (buf[i] == '\n' || buf[i] == '\t' || buf[i] == '\r');
    if (i == n || special || i - run == 16) {
      if (i > run && post_unicode(p, buf + run, (size_t)(i - run))) rc = -1;
      run = i;
    }
    if (special) {
      if (buf[i] != '\r') {
        uint8_t key = (uint8_t)(buf[i] == '\n' ? VT_KEY_ENTER : VT_KEY_TAB);
        vt_platform_send_key(p, key, 1);
        vt_platform_send_key(p, key, 0);
      }
      run = i + 1;
    }
  }
  free(buf);
  return rc;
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
