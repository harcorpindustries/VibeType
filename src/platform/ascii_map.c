#include "vibetype/keys.h"
#include "vibetype/platform.h"

int vt_ascii_to_key(char c, uint8_t *key, int *shift) {
  static const char unshifted[] = "`1234567890-=[]\\;',./";
  static const char shifted[] = "~!@#$%^&*()_+{}|:\"<>?";
  static const uint8_t keys[] = {
      VT_KEY_GRAVE, VT_KEY_1,         VT_KEY_2,         VT_KEY_3,
      VT_KEY_4,     VT_KEY_5,         VT_KEY_6,         VT_KEY_7,
      VT_KEY_8,     VT_KEY_9,         VT_KEY_0,         VT_KEY_MINUS,
      VT_KEY_EQUAL, VT_KEY_LBRACKET,  VT_KEY_RBRACKET,  VT_KEY_BACKSLASH,
      VT_KEY_SEMICOLON, VT_KEY_QUOTE, VT_KEY_COMMA,     VT_KEY_PERIOD,
      VT_KEY_SLASH};
  size_t i;
  *shift = 0;
  if (c >= 'a' && c <= 'z') {
    *key = (uint8_t)(VT_KEY_A + (c - 'a'));
    return 0;
  }
  if (c >= 'A' && c <= 'Z') {
    *key = (uint8_t)(VT_KEY_A + (c - 'A'));
    *shift = 1;
    return 0;
  }
  switch (c) {
    case ' ': *key = VT_KEY_SPACE; return 0;
    case '\n': *key = VT_KEY_ENTER; return 0;
    case '\t': *key = VT_KEY_TAB; return 0;
    default: break;
  }
  for (i = 0; unshifted[i]; i++) {
    if (unshifted[i] == c) {
      *key = keys[i];
      return 0;
    }
    if (shifted[i] == c) {
      *key = keys[i];
      *shift = 1;
      return 0;
    }
  }
  return -1;
}
