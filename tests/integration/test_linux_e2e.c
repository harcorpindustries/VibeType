/* End-to-end test of the Linux backend with a simulated keyboard.
 *
 * A uinput "source" keyboard plays the role of the physical keyboard. The
 * platform grabs it, runs the engine, and emits on its own virtual keyboard,
 * which this test reads back. Needs root (or uinput/input access); exits 77
 * (skipped) without it unless VT_E2E_REQUIRED is set. */
#define _GNU_SOURCE

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <linux/uinput.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

#include "../../src/platform/linux/keymap.h"
#include "vibetype/dict.h"
#include "vibetype/engine.h"
#include "vibetype/keys.h"
#include "vibetype/platform.h"

#define SOURCE_NAME "VibeType Test Source"

typedef struct {
  vt_platform *plat;
  vt_engine *eng;
  vt_dict *dict;
} host;

static void sleep_ms(long ms) {
  struct timespec ts;
  ts.tv_sec = ms / 1000;
  ts.tv_nsec = (ms % 1000) * 1000000L;
  while (nanosleep(&ts, &ts) < 0 && errno == EINTR) {
  }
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

static void *run_thread(void *arg) {
  vt_platform_run((vt_platform *)arg);
  return NULL;
}

static int make_source(void) {
  struct uinput_setup us;
  int fd = open("/dev/uinput", O_WRONLY | O_CLOEXEC), code;
  if (fd < 0) return -1;
  ioctl(fd, UI_SET_EVBIT, EV_KEY);
  ioctl(fd, UI_SET_EVBIT, EV_SYN);
  for (code = 1; code < 256; code++) ioctl(fd, UI_SET_KEYBIT, code);
  memset(&us, 0, sizeof(us));
  us.id.bustype = BUS_USB;
  us.id.vendor = 0x1209;
  us.id.product = 0x0001;
  snprintf(us.name, sizeof(us.name), "%s", SOURCE_NAME);
  if (ioctl(fd, UI_DEV_SETUP, &us) < 0 || ioctl(fd, UI_DEV_CREATE) < 0) {
    close(fd);
    return -1;
  }
  return fd;
}

static void src_key(int fd, uint8_t hid, int down) {
  struct input_event ev[2];
  ssize_t w;
  memset(ev, 0, sizeof(ev));
  ev[0].type = EV_KEY;
  ev[0].code = vt_linux_from_hid(hid);
  ev[0].value = down;
  ev[1].type = EV_SYN;
  ev[1].code = SYN_REPORT;
  w = write(fd, ev, sizeof(ev));
  (void)w;
}

static int open_by_name(const char *want) {
  DIR *d = opendir("/dev/input");
  struct dirent *de;
  int found = -1;
  if (!d) return -1;
  while (found < 0 && (de = readdir(d)) != NULL) {
    char path[300], name[256];
    int fd;
    if (strncmp(de->d_name, "event", 5) != 0) continue;
    snprintf(path, sizeof(path), "/dev/input/%s", de->d_name);
    fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) continue;
    memset(name, 0, sizeof(name));
    ioctl(fd, EVIOCGNAME(sizeof(name) - 1), name);
    if (strcmp(name, want) == 0) found = fd;
    else close(fd);
  }
  closedir(d);
  return found;
}

static void read_stream(int fd, char *out, size_t cap) {
  struct input_event ev;
  out[0] = '\0';
  while (read(fd, &ev, sizeof(ev)) == (ssize_t)sizeof(ev)) {
    const char *name;
    size_t n;
    if (ev.type != EV_KEY || ev.value == 2) continue;
    name = vt_key_name(vt_linux_to_hid(ev.code));
    n = strlen(out);
    snprintf(out + n, cap - n, "%s%c%s", n ? " " : "", ev.value ? '+' : '-',
             name ? name : "?");
  }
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
      "[[chord]]\nkeys = \"a+s\"\noutput = \"as!\"\n"
      "[[chord]]\nkeys = \"d+f\"\noutput = \"zy@\xc3\xa9\"\n";
  const char *req = getenv("VT_E2E_REQUIRED");
  int required = req && *req;
  vt_dict dict;
  host h;
  vt_platform_callbacks cb;
  vt_platform_options opt;
  pthread_t th;
  char err[256], got[1024];
  int src, outfd, failures = 0, i;

  src = make_source();
  if (src < 0) {
    fprintf(stderr, "cannot create uinput source: %s\n", strerror(errno));
    return required ? 1 : 77;
  }
  sleep_ms(300); /* let udev create the node */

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
  opt.device_filter = SOURCE_NAME;
  if (vt_platform_create(&h.plat, &cb, &opt, err, sizeof(err))) {
    fprintf(stderr, "platform: %s\n", err);
    return required ? 1 : 77;
  }
  printf("backend: %s\n", vt_platform_name());

  outfd = -1;
  for (i = 0; i < 40 && outfd < 0; i++) {
    outfd = open_by_name("VibeType Virtual Keyboard");
    if (outfd < 0) sleep_ms(50);
  }
  if (outfd < 0) {
    fprintf(stderr, "virtual keyboard not found\n");
    return 1;
  }
  pthread_create(&th, NULL, run_thread, h.plat);
  sleep_ms(200);

  /* 1. A key outside every chord passes straight through. */
  src_key(src, VT_KEY_X, 1);
  src_key(src, VT_KEY_X, 0);
  sleep_ms(150);
  read_stream(outfd, got, sizeof(got));
  failures += expect_stream("passthrough", got, "+x -x");

  /* 2. A held chord types its output (with shift for '!'). */
  src_key(src, VT_KEY_A, 1);
  sleep_ms(10);
  src_key(src, VT_KEY_S, 1);
  sleep_ms(90);
  src_key(src, VT_KEY_A, 0);
  src_key(src, VT_KEY_S, 0);
  sleep_ms(150);
  read_stream(outfd, got, sizeof(got));
  failures += expect_stream("chord", got, "+a -a +s -s +lshift +1 -1 -lshift");

  /* 3. A fast roll-over is ordinary typing, replayed in order. */
  src_key(src, VT_KEY_A, 1);
  sleep_ms(5);
  src_key(src, VT_KEY_S, 1);
  sleep_ms(5);
  src_key(src, VT_KEY_A, 0);
  sleep_ms(5);
  src_key(src, VT_KEY_S, 0);
  sleep_ms(150);
  read_stream(outfd, got, sizeof(got));
  failures += expect_stream("rollover", got, "+a +s -a -s");

  /* 4. A lone chord key comes out after the window. */
  src_key(src, VT_KEY_A, 1);
  sleep_ms(400);
  src_key(src, VT_KEY_A, 0);
  sleep_ms(100);
  read_stream(outfd, got, sizeof(got));
  failures += expect_stream("single", got, "+a -a");

  /* 5. On a German layout the same text needs other keys: z and y swap,
   * @ is AltGr+q and é is the dead acute key, then e. */
  vt_platform_stop(h.plat);
  pthread_join(th, NULL);
  vt_platform_set_layout(h.plat, "de");
  {
    char desc[160];
    vt_platform_layout_desc(h.plat, desc, sizeof(desc));
    printf("layout: %s\n", desc);
    if (strncmp(desc, "de ", 3) != 0) {
      printf("%s layout: German layout not available\n", required ? "FAIL" : "skip");
      if (required) failures++;
    } else {
      pthread_create(&th, NULL, run_thread, h.plat);
      sleep_ms(200);
      read_stream(outfd, got, sizeof(got));
      src_key(src, VT_KEY_D, 1);
      sleep_ms(10);
      src_key(src, VT_KEY_F, 1);
      sleep_ms(90);
      src_key(src, VT_KEY_D, 0);
      src_key(src, VT_KEY_F, 0);
      sleep_ms(150);
      read_stream(outfd, got, sizeof(got));
      failures += expect_stream("layout", got,
                                "+y -y +z -z +ralt +q -q -ralt +equal -equal +e -e");
      vt_platform_stop(h.plat);
      pthread_join(th, NULL);
    }
  }
  vt_platform_destroy(h.plat);
  vt_engine_destroy(h.eng);
  vt_dict_free(&dict);
  close(outfd);
  ioctl(src, UI_DEV_DESTROY);
  close(src);
  printf("%d failure(s)\n", failures);
  return failures ? 1 : 0;
}
