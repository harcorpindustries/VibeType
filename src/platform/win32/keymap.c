/* Set-1 scan codes <-> HID usages. Scan codes identify the physical key,
 * so chords keep working whatever keyboard layout is active. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "keymap.h"
#include "vibetype/keys.h"

static const uint8_t k_normal[128] = {
  [0x01] = VT_KEY_ESCAPE,
  [0x02] = VT_KEY_1, [0x03] = VT_KEY_2, [0x04] = VT_KEY_3, [0x05] = VT_KEY_4,
  [0x06] = VT_KEY_5, [0x07] = VT_KEY_6, [0x08] = VT_KEY_7, [0x09] = VT_KEY_8,
  [0x0A] = VT_KEY_9, [0x0B] = VT_KEY_0, [0x0C] = VT_KEY_MINUS,
  [0x0D] = VT_KEY_EQUAL, [0x0E] = VT_KEY_BACKSPACE, [0x0F] = VT_KEY_TAB,
  [0x10] = VT_KEY_Q, [0x11] = VT_KEY_W, [0x12] = VT_KEY_E, [0x13] = VT_KEY_R,
  [0x14] = VT_KEY_T, [0x15] = VT_KEY_Y, [0x16] = VT_KEY_U, [0x17] = VT_KEY_I,
  [0x18] = VT_KEY_O, [0x19] = VT_KEY_P, [0x1A] = VT_KEY_LBRACKET,
  [0x1B] = VT_KEY_RBRACKET, [0x1C] = VT_KEY_ENTER, [0x1D] = VT_KEY_LCTRL,
  [0x1E] = VT_KEY_A, [0x1F] = VT_KEY_S, [0x20] = VT_KEY_D, [0x21] = VT_KEY_F,
  [0x22] = VT_KEY_G, [0x23] = VT_KEY_H, [0x24] = VT_KEY_J, [0x25] = VT_KEY_K,
  [0x26] = VT_KEY_L, [0x27] = VT_KEY_SEMICOLON, [0x28] = VT_KEY_QUOTE,
  [0x29] = VT_KEY_GRAVE, [0x2A] = VT_KEY_LSHIFT, [0x2B] = VT_KEY_BACKSLASH,
  [0x2C] = VT_KEY_Z, [0x2D] = VT_KEY_X, [0x2E] = VT_KEY_C, [0x2F] = VT_KEY_V,
  [0x30] = VT_KEY_B, [0x31] = VT_KEY_N, [0x32] = VT_KEY_M,
  [0x33] = VT_KEY_COMMA, [0x34] = VT_KEY_PERIOD, [0x35] = VT_KEY_SLASH,
  [0x36] = VT_KEY_RSHIFT, [0x37] = VT_KEY_KP_ASTERISK, [0x38] = VT_KEY_LALT,
  [0x39] = VT_KEY_SPACE, [0x3A] = VT_KEY_CAPSLOCK,
  [0x3B] = VT_KEY_F1, [0x3C] = VT_KEY_F2, [0x3D] = VT_KEY_F3,
  [0x3E] = VT_KEY_F4, [0x3F] = VT_KEY_F5, [0x40] = VT_KEY_F6,
  [0x41] = VT_KEY_F7, [0x42] = VT_KEY_F8, [0x43] = VT_KEY_F9,
  [0x44] = VT_KEY_F10, [0x46] = VT_KEY_SCROLLLOCK,
  [0x47] = VT_KEY_KP_7, [0x48] = VT_KEY_KP_8, [0x49] = VT_KEY_KP_9,
  [0x4A] = VT_KEY_KP_MINUS, [0x4B] = VT_KEY_KP_4, [0x4C] = VT_KEY_KP_5,
  [0x4D] = VT_KEY_KP_6, [0x4E] = VT_KEY_KP_PLUS, [0x4F] = VT_KEY_KP_1,
  [0x50] = VT_KEY_KP_2, [0x51] = VT_KEY_KP_3, [0x52] = VT_KEY_KP_0,
  [0x53] = VT_KEY_KP_PERIOD, [0x56] = VT_KEY_NONUS_BACKSLASH,
  [0x57] = VT_KEY_F11, [0x58] = VT_KEY_F12,
  [0x64] = VT_KEY_F13, [0x65] = VT_KEY_F14, [0x66] = VT_KEY_F15,
  [0x67] = VT_KEY_F16, [0x68] = VT_KEY_F17, [0x69] = VT_KEY_F18,
  [0x6A] = VT_KEY_F19, [0x6B] = VT_KEY_F20, [0x6C] = VT_KEY_F21,
  [0x6D] = VT_KEY_F22, [0x6E] = VT_KEY_F23, [0x76] = VT_KEY_F24,
};

static const uint8_t k_extended[128] = {
  [0x10] = VT_KEY_MEDIA_PREV, [0x19] = VT_KEY_MEDIA_NEXT,
  [0x1C] = VT_KEY_KP_ENTER, [0x1D] = VT_KEY_RCTRL, [0x20] = VT_KEY_MUTE,
  [0x22] = VT_KEY_MEDIA_PLAYPAUSE, [0x24] = VT_KEY_MEDIA_STOP,
  [0x2E] = VT_KEY_VOLUMEDOWN, [0x30] = VT_KEY_VOLUMEUP,
  [0x35] = VT_KEY_KP_SLASH, [0x37] = VT_KEY_PRINTSCREEN, [0x38] = VT_KEY_RALT,
  [0x47] = VT_KEY_HOME, [0x48] = VT_KEY_UP, [0x49] = VT_KEY_PAGEUP,
  [0x4B] = VT_KEY_LEFT, [0x4D] = VT_KEY_RIGHT, [0x4F] = VT_KEY_END,
  [0x50] = VT_KEY_DOWN, [0x51] = VT_KEY_PAGEDOWN, [0x52] = VT_KEY_INSERT,
  [0x53] = VT_KEY_DELETE, [0x5B] = VT_KEY_LMETA, [0x5C] = VT_KEY_RMETA,
  [0x5D] = VT_KEY_MENU, [0x5F] = VT_KEY_SLEEP,
};

static const struct {
  unsigned vk;
  uint8_t hid;
} k_vk[] = {
  {VK_MEDIA_PLAY_PAUSE, VT_KEY_MEDIA_PLAYPAUSE},
  {VK_MEDIA_STOP, VT_KEY_MEDIA_STOP},
  {VK_MEDIA_PREV_TRACK, VT_KEY_MEDIA_PREV},
  {VK_MEDIA_NEXT_TRACK, VT_KEY_MEDIA_NEXT},
  {VK_VOLUME_MUTE, VT_KEY_MUTE},
  {VK_VOLUME_DOWN, VT_KEY_VOLUMEDOWN},
  {VK_VOLUME_UP, VT_KEY_VOLUMEUP},
  {VK_SLEEP, VT_KEY_SLEEP},
  {VK_NUMLOCK, VT_KEY_NUMLOCK},
  {VK_PAUSE, VT_KEY_PAUSE},
  {VK_SNAPSHOT, VT_KEY_PRINTSCREEN},
};

uint8_t vt_win_to_hid(unsigned scan, int extended, unsigned vk) {
  size_t i;
  uint8_t hid = 0;
  /* NumLock and Pause share scan code 0x45; the VK tells them apart. */
  if (vk == VK_NUMLOCK) return VT_KEY_NUMLOCK;
  if (vk == VK_PAUSE) return VT_KEY_PAUSE;
  if (scan < 128) {
    if (extended) {
      /* Drivers send "fake" extended shifts around some keys: ignore. */
      if (scan == 0x2A || scan == 0x36) return 0;
      hid = k_extended[scan];
      if (!hid) hid = k_normal[scan];
    } else {
      hid = k_normal[scan];
    }
  }
  if (hid) return hid;
  for (i = 0; i < sizeof(k_vk) / sizeof(k_vk[0]); i++)
    if (k_vk[i].vk == vk) return k_vk[i].hid;
  return 0;
}

unsigned vt_win_from_hid(uint8_t hid, int *extended, unsigned *vk) {
  unsigned s;
  size_t i;
  *extended = 0;
  *vk = 0;
  if (hid == VT_KEY_NUMLOCK || hid == VT_KEY_PAUSE) {
    *vk = (hid == VT_KEY_NUMLOCK) ? VK_NUMLOCK : VK_PAUSE;
    return 0;
  }
  for (s = 1; s < 128; s++) {
    if (k_normal[s] == hid) return s;
  }
  for (s = 1; s < 128; s++) {
    if (k_extended[s] == hid) {
      *extended = 1;
      return s;
    }
  }
  for (i = 0; i < sizeof(k_vk) / sizeof(k_vk[0]); i++) {
    if (k_vk[i].hid == hid) {
      *vk = k_vk[i].vk;
      return 0;
    }
  }
  return 0;
}
