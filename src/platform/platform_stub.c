/* Placeholder backend for platforms whose input layer is not built yet. */
#include <stdio.h>
#include <time.h>

#include "vibetype/platform.h"

int vt_platform_create(vt_platform **out, const vt_platform_callbacks *cb,
                       const vt_platform_options *opt, char *err,
                       size_t errlen) {
  (void)cb;
  (void)opt;
  *out = NULL;
  snprintf(err, errlen, "input capture is not implemented on this platform yet");
  return -1;
}

void vt_platform_destroy(vt_platform *p) { (void)p; }
int vt_platform_run(vt_platform *p) { (void)p; return -1; }
void vt_platform_stop(vt_platform *p) { (void)p; }
void vt_platform_wake(vt_platform *p) { (void)p; }

int vt_platform_send_key(vt_platform *p, uint8_t key, int down) {
  (void)p; (void)key; (void)down;
  return -1;
}

int vt_platform_type_text(vt_platform *p, const char *utf8, size_t len) {
  (void)p; (void)utf8; (void)len;
  return -1;
}

uint64_t vt_platform_now_us(void) {
  struct timespec ts;
  timespec_get(&ts, TIME_UTC);
  return (uint64_t)ts.tv_sec * 1000000u + (uint64_t)ts.tv_nsec / 1000u;
}

const char *vt_platform_name(void) { return "stub"; }

int vt_platform_launch(const char *app) { (void)app; return -1; }
int vt_platform_open(const char *target) { (void)target; return -1; }
int vt_platform_shell(const char *command) { (void)command; return -1; }
int vt_platform_focused_app(char *buf, size_t cap) { (void)buf; (void)cap; return -1; }
char *vt_platform_clipboard_get(void) { return NULL; }

void vt_platform_doctor(vt_doctor_report report, void *ud) {
  report(ud, VT_DOCTOR_FAIL, "no input backend for this platform");
}

int vt_platform_input_health(char *msg, size_t cap) {
  if (cap) msg[0] = '\0';
  return VT_INPUT_OK;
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
