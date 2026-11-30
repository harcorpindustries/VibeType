#include "vibetype/keys.h"
#include "vibetype/platform.h"
#include "vt_test.h"

int main(void) {
  uint8_t key = 0;
  int shift = -1, c;

  VT_CHECK_EQ_INT(vt_ascii_to_key('a', &key, &shift), 0);
  VT_CHECK_EQ_INT(key, VT_KEY_A);
  VT_CHECK_EQ_INT(shift, 0);
  VT_CHECK_EQ_INT(vt_ascii_to_key('Q', &key, &shift), 0);
  VT_CHECK_EQ_INT(key, VT_KEY_Q);
  VT_CHECK_EQ_INT(shift, 1);
  VT_CHECK_EQ_INT(vt_ascii_to_key('!', &key, &shift), 0);
  VT_CHECK_EQ_INT(key, VT_KEY_1);
  VT_CHECK_EQ_INT(shift, 1);
  VT_CHECK_EQ_INT(vt_ascii_to_key('{', &key, &shift), 0);
  VT_CHECK_EQ_INT(key, VT_KEY_LBRACKET);
  VT_CHECK_EQ_INT(shift, 1);
  VT_CHECK_EQ_INT(vt_ascii_to_key('\n', &key, &shift), 0);
  VT_CHECK_EQ_INT(key, VT_KEY_ENTER);
  VT_CHECK_EQ_INT(vt_ascii_to_key('\x01', &key, &shift), -1);

  /* Every printable ASCII character is typeable. */
  for (c = 0x20; c < 0x7F; c++)
    VT_CHECK_EQ_INT(vt_ascii_to_key((char)c, &key, &shift), 0);
  VT_TEST_MAIN_END();
}
