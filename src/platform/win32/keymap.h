#ifndef VT_WIN32_KEYMAP_H
#define VT_WIN32_KEYMAP_H

#include <stdint.h>

/* VibeType (HID) key for a set-1 scan code (+ extended flag) or, failing
 * that, a virtual-key code. Returns 0 if unknown. */
uint8_t vt_win_to_hid(unsigned scan, int extended, unsigned vk);

/* Scan code for a HID key. Returns 0 if the key has none; *vk then holds a
 * virtual-key code to use instead (or 0). */
unsigned vt_win_from_hid(uint8_t hid, int *extended, unsigned *vk);

#endif
