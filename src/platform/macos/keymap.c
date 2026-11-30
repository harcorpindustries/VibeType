/* macOS virtual key codes (HIToolbox kVK_*) <-> HID usages. These codes
 * name physical key positions, independent of the active input source. */
#include "keymap.h"

#include <stddef.h>

#include "vibetype/keys.h"

static const struct {
  uint16_t vk;
  uint8_t hid;
} k_map[] = {
  {0x00, VT_KEY_A}, {0x01, VT_KEY_S}, {0x02, VT_KEY_D}, {0x03, VT_KEY_F},
  {0x04, VT_KEY_H}, {0x05, VT_KEY_G}, {0x06, VT_KEY_Z}, {0x07, VT_KEY_X},
  {0x08, VT_KEY_C}, {0x09, VT_KEY_V}, {0x0A, VT_KEY_NONUS_BACKSLASH},
  {0x0B, VT_KEY_B}, {0x0C, VT_KEY_Q}, {0x0D, VT_KEY_W}, {0x0E, VT_KEY_E},
  {0x0F, VT_KEY_R}, {0x10, VT_KEY_Y}, {0x11, VT_KEY_T}, {0x12, VT_KEY_1},
  {0x13, VT_KEY_2}, {0x14, VT_KEY_3}, {0x15, VT_KEY_4}, {0x16, VT_KEY_6},
  {0x17, VT_KEY_5}, {0x18, VT_KEY_EQUAL}, {0x19, VT_KEY_9}, {0x1A, VT_KEY_7},
  {0x1B, VT_KEY_MINUS}, {0x1C, VT_KEY_8}, {0x1D, VT_KEY_0},
  {0x1E, VT_KEY_RBRACKET}, {0x1F, VT_KEY_O}, {0x20, VT_KEY_U},
  {0x21, VT_KEY_LBRACKET}, {0x22, VT_KEY_I}, {0x23, VT_KEY_P},
  {0x24, VT_KEY_ENTER}, {0x25, VT_KEY_L}, {0x26, VT_KEY_J},
  {0x27, VT_KEY_QUOTE}, {0x28, VT_KEY_K}, {0x29, VT_KEY_SEMICOLON},
  {0x2A, VT_KEY_BACKSLASH}, {0x2B, VT_KEY_COMMA}, {0x2C, VT_KEY_SLASH},
  {0x2D, VT_KEY_N}, {0x2E, VT_KEY_M}, {0x2F, VT_KEY_PERIOD},
  {0x30, VT_KEY_TAB}, {0x31, VT_KEY_SPACE}, {0x32, VT_KEY_GRAVE},
  {0x33, VT_KEY_BACKSPACE}, {0x35, VT_KEY_ESCAPE}, {0x36, VT_KEY_RMETA},
  {0x37, VT_KEY_LMETA}, {0x38, VT_KEY_LSHIFT}, {0x39, VT_KEY_CAPSLOCK},
  {0x3A, VT_KEY_LALT}, {0x3B, VT_KEY_LCTRL}, {0x3C, VT_KEY_RSHIFT},
  {0x3D, VT_KEY_RALT}, {0x3E, VT_KEY_RCTRL}, {0x40, VT_KEY_F17},
  {0x41, VT_KEY_KP_PERIOD}, {0x43, VT_KEY_KP_ASTERISK},
  {0x45, VT_KEY_KP_PLUS}, {0x47, VT_KEY_NUMLOCK}, {0x48, VT_KEY_VOLUMEUP},
  {0x49, VT_KEY_VOLUMEDOWN}, {0x4A, VT_KEY_MUTE}, {0x4B, VT_KEY_KP_SLASH},
  {0x4C, VT_KEY_KP_ENTER}, {0x4E, VT_KEY_KP_MINUS}, {0x4F, VT_KEY_F18},
  {0x50, VT_KEY_F19}, {0x52, VT_KEY_KP_0}, {0x53, VT_KEY_KP_1},
  {0x54, VT_KEY_KP_2}, {0x55, VT_KEY_KP_3}, {0x56, VT_KEY_KP_4},
  {0x57, VT_KEY_KP_5}, {0x58, VT_KEY_KP_6}, {0x59, VT_KEY_KP_7},
  {0x5A, VT_KEY_F20}, {0x5B, VT_KEY_KP_8}, {0x5C, VT_KEY_KP_9},
  {0x60, VT_KEY_F5}, {0x61, VT_KEY_F6}, {0x62, VT_KEY_F7}, {0x63, VT_KEY_F3},
  {0x64, VT_KEY_F8}, {0x65, VT_KEY_F9}, {0x67, VT_KEY_F11},
  {0x69, VT_KEY_F13}, {0x6A, VT_KEY_F16}, {0x6B, VT_KEY_F14},
  {0x6D, VT_KEY_F10}, {0x6F, VT_KEY_F12}, {0x71, VT_KEY_F15},
  {0x72, VT_KEY_INSERT}, {0x73, VT_KEY_HOME}, {0x74, VT_KEY_PAGEUP},
  {0x75, VT_KEY_DELETE}, {0x76, VT_KEY_F4}, {0x77, VT_KEY_END},
  {0x78, VT_KEY_F2}, {0x79, VT_KEY_PAGEDOWN}, {0x7A, VT_KEY_F1},
  {0x7B, VT_KEY_LEFT}, {0x7C, VT_KEY_RIGHT}, {0x7D, VT_KEY_DOWN},
  {0x7E, VT_KEY_UP},
};

uint8_t vt_mac_to_hid(uint16_t keycode) {
  size_t i;
  for (i = 0; i < sizeof(k_map) / sizeof(k_map[0]); i++)
    if (k_map[i].vk == keycode) return k_map[i].hid;
  return 0;
}

int vt_mac_from_hid(uint8_t hid) {
  size_t i;
  for (i = 0; i < sizeof(k_map) / sizeof(k_map[0]); i++)
    if (k_map[i].hid == hid) return k_map[i].vk;
  return -1;
}
