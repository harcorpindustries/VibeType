#ifndef VT_LINUX_KEYMAP_H
#define VT_LINUX_KEYMAP_H

#include <stdint.h>

/* Linux input event code for a VibeType (HID) key, or 0. */
uint16_t vt_linux_from_hid(uint8_t hid);
/* VibeType (HID) key for a Linux input event code, or 0. */
uint8_t vt_linux_to_hid(uint16_t code);

#endif
