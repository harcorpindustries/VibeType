/* Linux backend: grab keyboards through evdev and re-emit what should pass
 * through a uinput virtual keyboard. Works on X11, Wayland and the console.
 * Needs read access to /dev/input/event* and write access to /dev/uinput. */
#define _GNU_SOURCE

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <linux/uinput.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/eventfd.h>
#include <sys/inotify.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

#include "keymap.h"
#include "xkb_map.h"
#include "vibetype/keys.h"
#include "vibetype/keyset.h"
#include "vibetype/platform.h"

#define VT_UINPUT_NAME "VibeType Virtual Keyboard"
#define VT_MAX_DEVS 32
#define VT_BITS_LONGS(n) (((n) + 8 * sizeof(long) - 1) / (8 * sizeof(long)))

typedef struct {
  int fd;
  char path[300];
} vt_dev;

struct vt_platform {
  vt_platform_callbacks cb;
  char filter[128];
  int ufd;
  int stop_fd;
  int wake_fd;
  int ino_fd;
  vt_dev devs[VT_MAX_DEVS];
  int ndev;
  vt_keyset out_down; /* keys held on the virtual keyboard */
  uint64_t rescan_at;
  int stopping;
  /* keyboard layout used to type text */
  vt_xkb_map *xkb;
  char layout_setting[64];
  char layout_desc[160];
  uint64_t layout_stamp;
};

uint64_t vt_platform_now_us(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (uint64_t)ts.tv_sec * 1000000u + (uint64_t)ts.tv_nsec / 1000u;
}

const char *vt_platform_name(void) { return "linux-evdev"; }

static int test_bit(const unsigned long *bits, unsigned bit) {
  return (int)((bits[bit / (8 * sizeof(long))] >> (bit % (8 * sizeof(long)))) & 1ul);
}

static int is_keyboard(int fd) {
  unsigned long bits[VT_BITS_LONGS(KEY_CNT)];
  memset(bits, 0, sizeof(bits));
  if (ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(bits)), bits) < 0) return 0;
  return test_bit(bits, KEY_A) && test_bit(bits, KEY_Z) &&
         test_bit(bits, KEY_SPACE) && test_bit(bits, KEY_ENTER);
}

static int any_key_held(int fd) {
  unsigned long bits[VT_BITS_LONGS(KEY_CNT)];
  size_t i;
  memset(bits, 0, sizeof(bits));
  if (ioctl(fd, EVIOCGKEY(sizeof(bits)), bits) < 0) return 0;
  for (i = 0; i < sizeof(bits) / sizeof(bits[0]); i++)
    if (bits[i]) return 1;
  return 0;
}

static void uemit(vt_platform *p, uint16_t type, uint16_t code, int32_t value) {
  struct input_event ev;
  ssize_t w;
  memset(&ev, 0, sizeof(ev));
  ev.type = type;
  ev.code = code;
  ev.value = value;
  do {
    w = write(p->ufd, &ev, sizeof(ev));
  } while (w < 0 && errno == EINTR);
}

static void uemit_key(vt_platform *p, uint16_t code, int32_t value) {
  uemit(p, EV_KEY, code, value);
  uemit(p, EV_SYN, SYN_REPORT, 0);
}

static int create_uinput(vt_platform *p, char *err, size_t errlen) {
  struct uinput_setup us;
  int code;
  p->ufd = open("/dev/uinput", O_WRONLY | O_NONBLOCK | O_CLOEXEC);
  if (p->ufd < 0) {
    (void)snprintf(err, errlen,
             "cannot open /dev/uinput: %s (see 'vibetype doctor' for the udev rule)",
             strerror(errno));
    return -1;
  }
  ioctl(p->ufd, UI_SET_EVBIT, EV_KEY);
  ioctl(p->ufd, UI_SET_EVBIT, EV_SYN);
  for (code = 1; code < KEY_MAX; code++) ioctl(p->ufd, UI_SET_KEYBIT, code);
  memset(&us, 0, sizeof(us));
  us.id.bustype = BUS_VIRTUAL;
  us.id.vendor = 0x1209;
  us.id.product = 0x5654;
  us.id.version = 1;
  (void)snprintf(us.name, sizeof(us.name), "%s", VT_UINPUT_NAME);
  if (ioctl(p->ufd, UI_DEV_SETUP, &us) < 0 || ioctl(p->ufd, UI_DEV_CREATE) < 0) {
    (void)snprintf(err, errlen, "cannot create uinput device: %s", strerror(errno));
    close(p->ufd);
    p->ufd = -1;
    return -1;
  }
  return 0;
}

static int dev_index(const vt_platform *p, const char *path) {
  int i;
  for (i = 0; i < p->ndev; i++)
    if (strcmp(p->devs[i].path, path) == 0) return i;
  return -1;
}

static void dev_remove(vt_platform *p, int i) {
  ioctl(p->devs[i].fd, EVIOCGRAB, 0);
  close(p->devs[i].fd);
  p->devs[i] = p->devs[--p->ndev];
}

/* Returns 1 if grabbed, 0 if skipped, -1 if permission denied. */
static int try_open_device(vt_platform *p, const char *path, uint64_t now) {
  char name[256];
  int fd;
  if (dev_index(p, path) >= 0 || p->ndev >= VT_MAX_DEVS) return 0;
  fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
  if (fd < 0) return errno == EACCES ? -1 : 0;
  memset(name, 0, sizeof(name));
  ioctl(fd, EVIOCGNAME(sizeof(name) - 1), name);
  if (strcmp(name, VT_UINPUT_NAME) == 0 || !is_keyboard(fd) ||
      (p->filter[0] && !strstr(name, p->filter))) {
    close(fd);
    return 0;
  }
  if (any_key_held(fd)) {
    /* Grabbing now would leave that key stuck down; try again shortly. */
    close(fd);
    if (!p->rescan_at || p->rescan_at > now + 200000u) p->rescan_at = now + 200000u;
    return 0;
  }
  if (ioctl(fd, EVIOCGRAB, 1) < 0) {
    close(fd);
    return 0;
  }
  {
    int clk = CLOCK_MONOTONIC; /* event times comparable to now_us */
    ioctl(fd, EVIOCSCLOCKID, &clk);
  }
  p->devs[p->ndev].fd = fd;
  (void)snprintf(p->devs[p->ndev].path, sizeof(p->devs[p->ndev].path), "%s", path);
  p->ndev++;
  return 1;
}

/* Returns number grabbed, or -1 if every candidate was permission denied. */
static int scan_devices(vt_platform *p) {
  DIR *d = opendir("/dev/input");
  struct dirent *de;
  int grabbed = 0, denied = 0;
  uint64_t now = vt_platform_now_us();
  if (!d) return 0;
  while ((de = readdir(d)) != NULL) {
    char path[300];
    int r;
    if (strncmp(de->d_name, "event", 5) != 0) continue;
    (void)snprintf(path, sizeof(path), "/dev/input/%s", de->d_name);
    r = try_open_device(p, path, now);
    if (r > 0) grabbed++;
    else if (r < 0) denied++;
  }
  closedir(d);
  return (grabbed == 0 && denied > 0 && p->ndev == 0) ? -1 : grabbed;
}

int vt_platform_create(vt_platform **out, const vt_platform_callbacks *cb,
                       const vt_platform_options *opt, char *err,
                       size_t errlen) {
  vt_platform *p;
  *out = NULL;
  p = (vt_platform *)calloc(1, sizeof(*p));
  if (!p) {
    (void)snprintf(err, errlen, "out of memory");
    return -1;
  }
  p->cb = *cb;
  p->ufd = p->stop_fd = p->wake_fd = p->ino_fd = -1;
  if (opt && opt->device_filter)
    (void)snprintf(p->filter, sizeof(p->filter), "%s", opt->device_filter);

  if (create_uinput(p, err, errlen)) goto fail;
  p->stop_fd = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
  if (p->stop_fd < 0) {
    (void)snprintf(err, errlen, "eventfd: %s", strerror(errno));
    goto fail;
  }
  p->wake_fd = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
  if (p->wake_fd < 0) {
    (void)snprintf(err, errlen, "eventfd: %s", strerror(errno));
    goto fail;
  }
  p->ino_fd = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
  if (p->ino_fd >= 0) inotify_add_watch(p->ino_fd, "/dev/input", IN_CREATE | IN_ATTRIB);
  if (scan_devices(p) < 0) {
    (void)snprintf(err, errlen,
             "no permission to read /dev/input/event* (add your user to the "
             "'input' group, then log out and back in)");
    goto fail;
  }
  *out = p;
  return 0;
fail:
  vt_platform_destroy(p);
  return -1;
}

void vt_platform_destroy(vt_platform *p) {
  int k;
  if (!p) return;
  while (p->ndev > 0) dev_remove(p, p->ndev - 1);
  if (p->ufd >= 0) {
    /* Release anything still held on the virtual keyboard. */
    for (k = 0; k < 256; k++) {
      if (vt_keyset_has(&p->out_down, (uint8_t)k)) {
        uint16_t code = vt_linux_from_hid((uint8_t)k);
        if (code) uemit_key(p, code, 0);
      }
    }
    ioctl(p->ufd, UI_DEV_DESTROY);
    close(p->ufd);
  }
  if (p->stop_fd >= 0) close(p->stop_fd);
  if (p->wake_fd >= 0) close(p->wake_fd);
  if (p->ino_fd >= 0) close(p->ino_fd);
  vt_xkb_map_free(p->xkb);
  free(p);
}

void vt_platform_stop(vt_platform *p) {
  uint64_t one = 1;
  ssize_t w = write(p->stop_fd, &one, sizeof(one));
  (void)w;
}

void vt_platform_wake(vt_platform *p) {
  uint64_t one = 1;
  ssize_t w = write(p->wake_fd, &one, sizeof(one));
  (void)w;
}

static void track_out(vt_platform *p, uint8_t hid, int down) {
  if (!hid) return;
  if (down) vt_keyset_add(&p->out_down, hid);
  else vt_keyset_remove(&p->out_down, hid);
}

int vt_platform_send_key(vt_platform *p, uint8_t key, int down) {
  uint16_t code = vt_linux_from_hid(key);
  if (!code) return -1;
  uemit_key(p, code, down ? 1 : 0);
  track_out(p, key, down);
  return 0;
}

static void load_layout(vt_platform *p) {
  char layout[64], variant[64], source[64], err[200];
  vt_xkb_map *m = NULL;
  p->layout_stamp = vt_linux_layout_stamp();
  vt_linux_detect_layout(p->layout_setting, layout, sizeof(layout), variant, sizeof(variant),
                         source, sizeof(source));
  if (vt_xkb_map_load(&m, layout, variant, err, sizeof(err)) != 0) {
    vt_xkb_map_free(p->xkb);
    p->xkb = NULL;
    (void)snprintf(p->layout_desc, sizeof(p->layout_desc), "us (built-in; %.100s)", err);
    return;
  }
  vt_xkb_map_free(p->xkb);
  p->xkb = m;
  (void)snprintf(p->layout_desc, sizeof(p->layout_desc), "%.40s%s%.40s%s (from %.40s)", layout,
           variant[0] ? "(" : "", variant, variant[0] ? ")" : "", source);
}

void vt_platform_set_layout(vt_platform *p, const char *setting) {
  (void)snprintf(p->layout_setting, sizeof(p->layout_setting), "%s", setting ? setting : "");
  load_layout(p);
}

void vt_platform_check_layout(vt_platform *p) {
  const char *s = p->layout_setting;
  if (s[0] && strcmp(s, "auto") != 0) return; /* fixed by the user */
  if (vt_linux_layout_stamp() != p->layout_stamp) load_layout(p);
}

void vt_platform_layout_desc(vt_platform *p, char *buf, size_t cap) {
  (void)snprintf(buf, cap, "%s", p->layout_desc[0] ? p->layout_desc : "us (built-in)");
}

/* Next code point of UTF-8 text, or 0xFFFD for a broken sequence. */
static uint32_t next_cp(const char *s, size_t len, size_t *i) {
  const unsigned char *u = (const unsigned char *)s;
  uint32_t c = u[*i];
  int extra, k;
  if (c < 0x80) {
    (*i)++;
    return c;
  }
  if ((c & 0xE0) == 0xC0) {
    extra = 1;
    c &= 0x1F;
  } else if ((c & 0xF0) == 0xE0) {
    extra = 2;
    c &= 0x0F;
  } else if ((c & 0xF8) == 0xF0) {
    extra = 3;
    c &= 0x07;
  } else {
    (*i)++;
    return 0xFFFD;
  }
  if (*i + (size_t)extra >= len) {
    *i = len;
    return 0xFFFD;
  }
  for (k = 1; k <= extra; k++) {
    if ((u[*i + (size_t)k] & 0xC0) != 0x80) {
      (*i)++;
      return 0xFFFD;
    }
    c = (c << 6) | (u[*i + (size_t)k] & 0x3Fu);
  }
  *i += (size_t)extra + 1;
  return c;
}

static void press_stroke(vt_platform *p, const vt_stroke *st) {
  uint8_t altgr = vt_xkb_map_altgr(p->xkb);
  if (st->mods & VT_STROKE_ALTGR) vt_platform_send_key(p, altgr, 1);
  if (st->mods & VT_STROKE_SHIFT) vt_platform_send_key(p, VT_KEY_LSHIFT, 1);
  vt_platform_send_key(p, st->key, 1);
  vt_platform_send_key(p, st->key, 0);
  if (st->mods & VT_STROKE_SHIFT) vt_platform_send_key(p, VT_KEY_LSHIFT, 0);
  if (st->mods & VT_STROKE_ALTGR) vt_platform_send_key(p, altgr, 0);
}

int vt_platform_type_text(vt_platform *p, const char *s, size_t len) {
  static const uint8_t mods[] = {VT_KEY_LSHIFT, VT_KEY_RSHIFT, VT_KEY_LCTRL,
                                 VT_KEY_RCTRL,  VT_KEY_LALT,   VT_KEY_RALT,
                                 VT_KEY_LMETA,  VT_KEY_RMETA};
  uint8_t released[sizeof(mods)];
  size_t nrel = 0, i;
  int rc = 0;

  /* Held modifiers would change what the keys produce: lift them. */
  for (i = 0; i < sizeof(mods); i++) {
    if (vt_keyset_has(&p->out_down, mods[i])) {
      vt_platform_send_key(p, mods[i], 0);
      released[nrel++] = mods[i];
    }
  }
  i = 0;
  while (i < len) {
    uint32_t cp = next_cp(s, len, &i);
    vt_stroke st[2];
    int n, k;
    if (cp == '\r') continue;
    if (cp == '\n' || cp == '\t') {
      /* the same key on every layout */
      st[0].key = (uint8_t)(cp == '\n' ? VT_KEY_ENTER : VT_KEY_TAB);
      st[0].mods = 0;
      n = 1;
    } else if (p->xkb) {
      n = vt_xkb_map_lookup(p->xkb, cp, st);
    } else {
      uint8_t key;
      int shift;
      n = 0;
      if (cp < 0x80 && vt_ascii_to_key((char)cp, &key, &shift) == 0) {
        st[0].key = key;
        st[0].mods = shift ? VT_STROKE_SHIFT : 0;
        n = 1;
      }
    }
    if (n == 0) {
      rc = -1; /* the layout has no key for it */
      continue;
    }
    for (k = 0; k < n; k++) press_stroke(p, &st[k]);
  }
  for (i = 0; i < nrel; i++) vt_platform_send_key(p, released[i], 1);
  return rc;
}

static void handle_key(vt_platform *p, const struct input_event *ie) {
  uint16_t code = ie->code;
  int32_t value = ie->value;
  vt_key_event ev;
  uint8_t hid = vt_linux_to_hid(code);
  uint64_t now = vt_platform_now_us(), t;
  if (!hid) { /* a key VibeType does not know: forward untouched */
    uemit_key(p, code, value);
    return;
  }
  /* Use the kernel's timestamp so a busy moment does not squeeze key
   * timings together; fall back to now if it looks wrong. */
  t = (uint64_t)ie->input_event_sec * 1000000u + (uint64_t)ie->input_event_usec;
  ev.t_us = (t <= now && now - t < 2000000u) ? t : now;
  ev.key = hid;
  ev.dir = (uint8_t)(value == 0 ? VT_UP : VT_DOWN);
  if (p->cb.on_key(p->cb.ud, &ev) == VT_PASS) {
    uemit_key(p, code, value);
    track_out(p, hid, value != 0);
  }
}

static void read_device(vt_platform *p, int i) {
  struct input_event evs[64];
  for (;;) {
    ssize_t n = read(p->devs[i].fd, evs, sizeof(evs));
    size_t k, cnt;
    if (n < 0) {
      if (errno == EINTR) continue;
      if (errno != EAGAIN) dev_remove(p, i); /* unplugged */
      return;
    }
    if (n == 0) return;
    cnt = (size_t)n / sizeof(evs[0]);
    for (k = 0; k < cnt; k++)
      if (evs[k].type == EV_KEY) handle_key(p, &evs[k]);
  }
}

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
  while (!p->stopping) {
    struct pollfd fds[VT_MAX_DEVS + 3];
    int nf = 0, i, timeout = -1, r;
    uint64_t now = vt_platform_now_us(), wake = 0;
    uint64_t dl = p->cb.next_deadline ? p->cb.next_deadline(p->cb.ud) : 0;
    int ndev_polled = p->ndev;

    if (dl) wake = dl;
    if (p->rescan_at && (!wake || p->rescan_at < wake)) wake = p->rescan_at;
    if (wake) timeout = wake <= now ? 0 : (int)((wake - now + 999u) / 1000u);

    fds[nf].fd = p->stop_fd;
    fds[nf++].events = POLLIN;
    fds[nf].fd = p->ino_fd;
    fds[nf++].events = POLLIN;
    fds[nf].fd = p->wake_fd;
    fds[nf++].events = POLLIN;
    for (i = 0; i < ndev_polled; i++) {
      fds[nf].fd = p->devs[i].fd;
      fds[nf++].events = POLLIN;
    }
    r = poll(fds, (nfds_t)nf, timeout);
    if (r < 0 && errno != EINTR) return -1;

    if (r > 0) {
      if (fds[0].revents & POLLIN) {
        uint64_t v;
        ssize_t rd = read(p->stop_fd, &v, sizeof(v)); /* so run() can be called again */
        (void)rd;
        break;
      }
      if (p->ino_fd >= 0 && (fds[1].revents & POLLIN)) {
        char buf[4096];
        while (read(p->ino_fd, buf, sizeof(buf)) > 0) {
        }
        /* New node: give udev a moment to apply permissions. */
        p->rescan_at = vt_platform_now_us() + 150000u;
      }
      /* Walk backwards so removals do not disturb unvisited entries. */
      for (i = ndev_polled - 1; i >= 0; i--) {
        if (i < p->ndev && (fds[3 + i].revents & (POLLIN | POLLERR | POLLHUP)))
          read_device(p, i);
      }
      if (fds[2].revents & POLLIN) {
        uint64_t v;
        ssize_t rd = read(p->wake_fd, &v, sizeof(v));
        (void)rd;
        if (p->cb.on_wake) p->cb.on_wake(p->cb.ud);
      }
    }
    run_timers(p);
    if (p->rescan_at && vt_platform_now_us() >= p->rescan_at) {
      p->rescan_at = 0;
      scan_devices(p);
    }
  }
  return 0;
}
