#include <stddef.h>

#include "vibetype/keys.h"

typedef struct {
  const char *name;
  uint8_t key;
} key_name;

/* The first entry for a code is its canonical name; later ones are aliases. */
static const key_name k_names[] = {
  {"a", VT_KEY_A}, {"b", VT_KEY_B}, {"c", VT_KEY_C}, {"d", VT_KEY_D},
  {"e", VT_KEY_E}, {"f", VT_KEY_F}, {"g", VT_KEY_G}, {"h", VT_KEY_H},
  {"i", VT_KEY_I}, {"j", VT_KEY_J}, {"k", VT_KEY_K}, {"l", VT_KEY_L},
  {"m", VT_KEY_M}, {"n", VT_KEY_N}, {"o", VT_KEY_O}, {"p", VT_KEY_P},
  {"q", VT_KEY_Q}, {"r", VT_KEY_R}, {"s", VT_KEY_S}, {"t", VT_KEY_T},
  {"u", VT_KEY_U}, {"v", VT_KEY_V}, {"w", VT_KEY_W}, {"x", VT_KEY_X},
  {"y", VT_KEY_Y}, {"z", VT_KEY_Z},
  {"1", VT_KEY_1}, {"2", VT_KEY_2}, {"3", VT_KEY_3}, {"4", VT_KEY_4},
  {"5", VT_KEY_5}, {"6", VT_KEY_6}, {"7", VT_KEY_7}, {"8", VT_KEY_8},
  {"9", VT_KEY_9}, {"0", VT_KEY_0},
  {"enter", VT_KEY_ENTER}, {"return", VT_KEY_ENTER},
  {"escape", VT_KEY_ESCAPE}, {"esc", VT_KEY_ESCAPE},
  {"backspace", VT_KEY_BACKSPACE}, {"bksp", VT_KEY_BACKSPACE},
  {"tab", VT_KEY_TAB},
  {"space", VT_KEY_SPACE}, {"spc", VT_KEY_SPACE},
  {"minus", VT_KEY_MINUS}, {"-", VT_KEY_MINUS},
  {"equal", VT_KEY_EQUAL}, {"=", VT_KEY_EQUAL},
  {"lbracket", VT_KEY_LBRACKET}, {"[", VT_KEY_LBRACKET},
  {"rbracket", VT_KEY_RBRACKET}, {"]", VT_KEY_RBRACKET},
  {"backslash", VT_KEY_BACKSLASH}, {"\\", VT_KEY_BACKSLASH},
  {"semicolon", VT_KEY_SEMICOLON}, {";", VT_KEY_SEMICOLON},
  {"quote", VT_KEY_QUOTE}, {"'", VT_KEY_QUOTE},
  {"grave", VT_KEY_GRAVE}, {"`", VT_KEY_GRAVE},
  {"comma", VT_KEY_COMMA}, {",", VT_KEY_COMMA},
  {"period", VT_KEY_PERIOD}, {"dot", VT_KEY_PERIOD}, {".", VT_KEY_PERIOD},
  {"slash", VT_KEY_SLASH}, {"/", VT_KEY_SLASH},
  {"capslock", VT_KEY_CAPSLOCK}, {"caps", VT_KEY_CAPSLOCK},
  {"f1", VT_KEY_F1}, {"f2", VT_KEY_F2}, {"f3", VT_KEY_F3}, {"f4", VT_KEY_F4},
  {"f5", VT_KEY_F5}, {"f6", VT_KEY_F6}, {"f7", VT_KEY_F7}, {"f8", VT_KEY_F8},
  {"f9", VT_KEY_F9}, {"f10", VT_KEY_F10}, {"f11", VT_KEY_F11},
  {"f12", VT_KEY_F12},
  {"printscreen", VT_KEY_PRINTSCREEN}, {"scrolllock", VT_KEY_SCROLLLOCK},
  {"pause", VT_KEY_PAUSE}, {"insert", VT_KEY_INSERT}, {"home", VT_KEY_HOME},
  {"pageup", VT_KEY_PAGEUP}, {"delete", VT_KEY_DELETE}, {"del", VT_KEY_DELETE},
  {"end", VT_KEY_END}, {"pagedown", VT_KEY_PAGEDOWN},
  {"right", VT_KEY_RIGHT}, {"left", VT_KEY_LEFT}, {"down", VT_KEY_DOWN},
  {"up", VT_KEY_UP}, {"numlock", VT_KEY_NUMLOCK},
  {"kp_slash", VT_KEY_KP_SLASH}, {"kp_asterisk", VT_KEY_KP_ASTERISK},
  {"kp_minus", VT_KEY_KP_MINUS}, {"kp_plus", VT_KEY_KP_PLUS},
  {"kp_enter", VT_KEY_KP_ENTER},
  {"kp_1", VT_KEY_KP_1}, {"kp_2", VT_KEY_KP_2}, {"kp_3", VT_KEY_KP_3},
  {"kp_4", VT_KEY_KP_4}, {"kp_5", VT_KEY_KP_5}, {"kp_6", VT_KEY_KP_6},
  {"kp_7", VT_KEY_KP_7}, {"kp_8", VT_KEY_KP_8}, {"kp_9", VT_KEY_KP_9},
  {"kp_0", VT_KEY_KP_0}, {"kp_period", VT_KEY_KP_PERIOD},
  {"nonus_backslash", VT_KEY_NONUS_BACKSLASH}, {"menu", VT_KEY_MENU},
  {"f13", VT_KEY_F13}, {"f14", VT_KEY_F14}, {"f15", VT_KEY_F15},
  {"f16", VT_KEY_F16}, {"f17", VT_KEY_F17}, {"f18", VT_KEY_F18},
  {"f19", VT_KEY_F19}, {"f20", VT_KEY_F20}, {"f21", VT_KEY_F21},
  {"f22", VT_KEY_F22}, {"f23", VT_KEY_F23}, {"f24", VT_KEY_F24},
  {"mute", VT_KEY_MUTE}, {"volumeup", VT_KEY_VOLUMEUP},
  {"volumedown", VT_KEY_VOLUMEDOWN},
  {"lctrl", VT_KEY_LCTRL}, {"ctrl", VT_KEY_LCTRL},
  {"lshift", VT_KEY_LSHIFT}, {"shift", VT_KEY_LSHIFT},
  {"lalt", VT_KEY_LALT}, {"alt", VT_KEY_LALT},
  {"lmeta", VT_KEY_LMETA}, {"meta", VT_KEY_LMETA}, {"super", VT_KEY_LMETA},
  {"cmd", VT_KEY_LMETA}, {"win", VT_KEY_LMETA},
  {"rctrl", VT_KEY_RCTRL}, {"rshift", VT_KEY_RSHIFT}, {"ralt", VT_KEY_RALT},
  {"rmeta", VT_KEY_RMETA},
  {"playpause", VT_KEY_MEDIA_PLAYPAUSE}, {"play", VT_KEY_MEDIA_PLAYPAUSE},
  {"stop", VT_KEY_MEDIA_STOP}, {"prev", VT_KEY_MEDIA_PREV},
  {"previous", VT_KEY_MEDIA_PREV}, {"next", VT_KEY_MEDIA_NEXT},
  {"sleep", VT_KEY_SLEEP}, {"lock", VT_KEY_SCREENLOCK},
  {"brightnessdown", VT_KEY_BRIGHTNESS_DOWN},
  {"brightnessup", VT_KEY_BRIGHTNESS_UP},
};

#define K_NAME_COUNT (sizeof(k_names) / sizeof(k_names[0]))

static char lower_ascii(char c) {
  return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
}

static int name_equals(const char *table_name, const char *s, size_t len) {
  size_t i;
  for (i = 0; i < len; i++) {
    if (table_name[i] == '\0' || table_name[i] != lower_ascii(s[i])) return 0;
  }
  return table_name[len] == '\0';
}

uint8_t vt_key_from_name(const char *name, size_t len) {
  size_t i;
  if (!name || len == 0) return VT_KEY_NONE;
  for (i = 0; i < K_NAME_COUNT; i++) {
    if (name_equals(k_names[i].name, name, len)) return k_names[i].key;
  }
  return VT_KEY_NONE;
}

const char *vt_key_name(uint8_t key) {
  size_t i;
  if (key == VT_KEY_NONE) return NULL;
  for (i = 0; i < K_NAME_COUNT; i++) {
    if (k_names[i].key == key) return k_names[i].name;
  }
  return NULL;
}

int vt_key_is_shortcut_modifier(uint8_t key) {
  return key == VT_KEY_LCTRL || key == VT_KEY_RCTRL || key == VT_KEY_LALT ||
         key == VT_KEY_RALT || key == VT_KEY_LMETA || key == VT_KEY_RMETA;
}

int vt_key_is_shift(uint8_t key) {
  return key == VT_KEY_LSHIFT || key == VT_KEY_RSHIFT;
}
