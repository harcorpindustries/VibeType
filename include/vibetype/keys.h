/* Platform-neutral key codes (USB HID keyboard usage page 0x07). */
#ifndef VIBETYPE_KEYS_H
#define VIBETYPE_KEYS_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
  VT_KEY_NONE = 0x00,
  VT_KEY_A = 0x04,
  VT_KEY_B = 0x05,
  VT_KEY_C = 0x06,
  VT_KEY_D = 0x07,
  VT_KEY_E = 0x08,
  VT_KEY_F = 0x09,
  VT_KEY_G = 0x0A,
  VT_KEY_H = 0x0B,
  VT_KEY_I = 0x0C,
  VT_KEY_J = 0x0D,
  VT_KEY_K = 0x0E,
  VT_KEY_L = 0x0F,
  VT_KEY_M = 0x10,
  VT_KEY_N = 0x11,
  VT_KEY_O = 0x12,
  VT_KEY_P = 0x13,
  VT_KEY_Q = 0x14,
  VT_KEY_R = 0x15,
  VT_KEY_S = 0x16,
  VT_KEY_T = 0x17,
  VT_KEY_U = 0x18,
  VT_KEY_V = 0x19,
  VT_KEY_W = 0x1A,
  VT_KEY_X = 0x1B,
  VT_KEY_Y = 0x1C,
  VT_KEY_Z = 0x1D,
  VT_KEY_1 = 0x1E,
  VT_KEY_2 = 0x1F,
  VT_KEY_3 = 0x20,
  VT_KEY_4 = 0x21,
  VT_KEY_5 = 0x22,
  VT_KEY_6 = 0x23,
  VT_KEY_7 = 0x24,
  VT_KEY_8 = 0x25,
  VT_KEY_9 = 0x26,
  VT_KEY_0 = 0x27,
  VT_KEY_ENTER = 0x28,
  VT_KEY_ESCAPE = 0x29,
  VT_KEY_BACKSPACE = 0x2A,
  VT_KEY_TAB = 0x2B,
  VT_KEY_SPACE = 0x2C,
  VT_KEY_MINUS = 0x2D,
  VT_KEY_EQUAL = 0x2E,
  VT_KEY_LBRACKET = 0x2F,
  VT_KEY_RBRACKET = 0x30,
  VT_KEY_BACKSLASH = 0x31,
  VT_KEY_SEMICOLON = 0x33,
  VT_KEY_QUOTE = 0x34,
  VT_KEY_GRAVE = 0x35,
  VT_KEY_COMMA = 0x36,
  VT_KEY_PERIOD = 0x37,
  VT_KEY_SLASH = 0x38,
  VT_KEY_CAPSLOCK = 0x39,
  VT_KEY_F1 = 0x3A,
  VT_KEY_F2 = 0x3B,
  VT_KEY_F3 = 0x3C,
  VT_KEY_F4 = 0x3D,
  VT_KEY_F5 = 0x3E,
  VT_KEY_F6 = 0x3F,
  VT_KEY_F7 = 0x40,
  VT_KEY_F8 = 0x41,
  VT_KEY_F9 = 0x42,
  VT_KEY_F10 = 0x43,
  VT_KEY_F11 = 0x44,
  VT_KEY_F12 = 0x45,
  VT_KEY_PRINTSCREEN = 0x46,
  VT_KEY_SCROLLLOCK = 0x47,
  VT_KEY_PAUSE = 0x48,
  VT_KEY_INSERT = 0x49,
  VT_KEY_HOME = 0x4A,
  VT_KEY_PAGEUP = 0x4B,
  VT_KEY_DELETE = 0x4C,
  VT_KEY_END = 0x4D,
  VT_KEY_PAGEDOWN = 0x4E,
  VT_KEY_RIGHT = 0x4F,
  VT_KEY_LEFT = 0x50,
  VT_KEY_DOWN = 0x51,
  VT_KEY_UP = 0x52,
  VT_KEY_NUMLOCK = 0x53,
  VT_KEY_KP_SLASH = 0x54,
  VT_KEY_KP_ASTERISK = 0x55,
  VT_KEY_KP_MINUS = 0x56,
  VT_KEY_KP_PLUS = 0x57,
  VT_KEY_KP_ENTER = 0x58,
  VT_KEY_KP_1 = 0x59,
  VT_KEY_KP_2 = 0x5A,
  VT_KEY_KP_3 = 0x5B,
  VT_KEY_KP_4 = 0x5C,
  VT_KEY_KP_5 = 0x5D,
  VT_KEY_KP_6 = 0x5E,
  VT_KEY_KP_7 = 0x5F,
  VT_KEY_KP_8 = 0x60,
  VT_KEY_KP_9 = 0x61,
  VT_KEY_KP_0 = 0x62,
  VT_KEY_KP_PERIOD = 0x63,
  VT_KEY_NONUS_BACKSLASH = 0x64,
  VT_KEY_MENU = 0x65,
  VT_KEY_F13 = 0x68,
  VT_KEY_F14 = 0x69,
  VT_KEY_F15 = 0x6A,
  VT_KEY_F16 = 0x6B,
  VT_KEY_F17 = 0x6C,
  VT_KEY_F18 = 0x6D,
  VT_KEY_F19 = 0x6E,
  VT_KEY_F20 = 0x6F,
  VT_KEY_F21 = 0x70,
  VT_KEY_F22 = 0x71,
  VT_KEY_F23 = 0x72,
  VT_KEY_F24 = 0x73,
  VT_KEY_MUTE = 0x7F,
  VT_KEY_VOLUMEUP = 0x80,
  VT_KEY_VOLUMEDOWN = 0x81,
  VT_KEY_LCTRL = 0xE0,
  VT_KEY_LSHIFT = 0xE1,
  VT_KEY_LALT = 0xE2,
  VT_KEY_LMETA = 0xE3,
  VT_KEY_RCTRL = 0xE4,
  VT_KEY_RSHIFT = 0xE5,
  VT_KEY_RALT = 0xE6,
  VT_KEY_RMETA = 0xE7,
  /* 0xE8.. are reserved by HID; used here (as Linux does) for media keys. */
  VT_KEY_MEDIA_PLAYPAUSE = 0xE8,
  VT_KEY_MEDIA_STOP = 0xE9,
  VT_KEY_MEDIA_PREV = 0xEA,
  VT_KEY_MEDIA_NEXT = 0xEB,
  VT_KEY_SLEEP = 0xF8,
  VT_KEY_SCREENLOCK = 0xF9,
  VT_KEY_BRIGHTNESS_DOWN = 0xFC,
  VT_KEY_BRIGHTNESS_UP = 0xFD
};

/* Looks up a key by name ("a", "space", "lshift", ";", "f5" ...), ignoring
 * case. Returns VT_KEY_NONE when the name is unknown. */
uint8_t vt_key_from_name(const char *name, size_t len);

/* Canonical lowercase name of a key, or NULL for unnamed codes. */
const char *vt_key_name(uint8_t key);

/* Nonzero for Ctrl/Alt/Meta (either side). Shift is not included. */
int vt_key_is_shortcut_modifier(uint8_t key);

/* Nonzero for either Shift key. */
int vt_key_is_shift(uint8_t key);

#ifdef __cplusplus
}
#endif

#endif /* VIBETYPE_KEYS_H */
