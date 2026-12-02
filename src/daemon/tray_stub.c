#include "tray.h"

#include "sys.h"

int vt_tray_create(const vt_tray_callbacks *cb) {
  (void)cb;
  return -1;
}
void vt_tray_update(int state) { (void)state; }
void vt_tray_set_sound(int on) { (void)on; }
void vt_tray_destroy(void) {}
void vt_tray_pump(unsigned ms) { vt_sleep_ms(ms); }
