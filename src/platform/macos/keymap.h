#ifndef VT_MACOS_KEYMAP_H
#define VT_MACOS_KEYMAP_H

#include <stdint.h>

/* VibeType (HID) key for a macOS virtual key code (kVK_*), or 0. */
uint8_t vt_mac_to_hid(uint16_t keycode);
/* macOS virtual key code for a HID key; returns -1 if there is none. */
int vt_mac_from_hid(uint8_t hid);

#endif
