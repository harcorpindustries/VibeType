/* Home fingers and finger plans for chords. */
#include <string.h>

#include "vibetype/fingers.h"
#include "vibetype/keys.h"
#include "vt_test.h"

static void set(uint64_t s[4], const char *names) {
  const char *p = names;
  memset(s, 0, 4 * sizeof(uint64_t));
  while (*p) {
    size_t n = strcspn(p, " ");
    uint8_t k = vt_key_from_name(p, n);
    if (k) s[k >> 6] |= 1ull << (k & 63u);
    p += n;
    while (*p == ' ') p++;
  }
}

int main(void) {
  uint64_t s[4];
  int8_t f[256];
  int k, n;

  VT_CHECK_EQ_INT(vt_finger_home(VT_KEY_F), VT_FINGER_L_INDEX);
  VT_CHECK_EQ_INT(vt_finger_home(VT_KEY_J), VT_FINGER_R_INDEX);
  VT_CHECK_EQ_INT(vt_finger_home(VT_KEY_A), VT_FINGER_L_PINKY);
  VT_CHECK_EQ_INT(vt_finger_home(VT_KEY_SEMICOLON), VT_FINGER_R_PINKY);
  VT_CHECK_EQ_INT(vt_finger_home(VT_KEY_C), VT_FINGER_L_MIDDLE);
  VT_CHECK_EQ_INT(vt_finger_home(VT_KEY_SPACE), VT_FINGER_R_THUMB);
  VT_CHECK_EQ_INT(vt_finger_home(VT_KEY_F5), VT_FINGER_NONE);
  VT_CHECK_EQ_STR(vt_finger_short_name(VT_FINGER_R_INDEX), "index");
  VT_CHECK_EQ_STR(vt_finger_short_name(VT_FINGER_L_PINKY), "pinky");
  VT_CHECK_EQ_STR(vt_finger_name(VT_FINGER_R_MIDDLE), "right middle");
  VT_CHECK_EQ_STR(vt_finger_name(VT_FINGER_NONE), "");

  /* Every key of the main block has a finger. */
  for (k = VT_KEY_A; k <= VT_KEY_Z; k++) VT_CHECK(vt_finger_home((uint8_t)k) != VT_FINGER_NONE);

  /* Home row: everything stays home. */
  set(s, "a s d f");
  VT_CHECK_EQ_INT(vt_finger_plan(s, f), 0);
  VT_CHECK_EQ_INT(f[VT_KEY_A], VT_FINGER_L_PINKY);
  VT_CHECK_EQ_INT(f[VT_KEY_F], VT_FINGER_L_INDEX);
  VT_CHECK_EQ_INT(f[VT_KEY_J], VT_FINGER_NONE);

  /* E and D both belong to the middle finger: D moves to the index. */
  set(s, "e d");
  VT_CHECK_EQ_INT(vt_finger_plan(s, f), 0);
  VT_CHECK_EQ_INT(f[VT_KEY_E], VT_FINGER_L_MIDDLE);
  VT_CHECK_EQ_INT(f[VT_KEY_D], VT_FINGER_L_INDEX);

  /* R, F and T all belong to the index: spread over ring, middle, index. */
  set(s, "r t f");
  VT_CHECK_EQ_INT(vt_finger_plan(s, f), 0);
  VT_CHECK_EQ_INT(f[VT_KEY_R], VT_FINGER_L_RING);
  VT_CHECK_EQ_INT(f[VT_KEY_F], VT_FINGER_L_MIDDLE);
  VT_CHECK_EQ_INT(f[VT_KEY_T], VT_FINGER_L_INDEX);

  /* Right hand: U and J both belong to the index; J (further right on
   * the board) moves to the middle finger. */
  set(s, "u j");
  VT_CHECK_EQ_INT(vt_finger_plan(s, f), 0);
  VT_CHECK_EQ_INT(f[VT_KEY_U], VT_FINGER_R_INDEX);
  VT_CHECK_EQ_INT(f[VT_KEY_J], VT_FINGER_R_MIDDLE);

  /* Both hands: no finger is used twice. */
  set(s, "t h e");
  VT_CHECK_EQ_INT(vt_finger_plan(s, f), 0);
  VT_CHECK_EQ_INT(f[VT_KEY_T], VT_FINGER_L_INDEX);
  VT_CHECK_EQ_INT(f[VT_KEY_E], VT_FINGER_L_MIDDLE);
  VT_CHECK_EQ_INT(f[VT_KEY_H], VT_FINGER_R_INDEX);

  /* Space goes to the thumb of the hand with less to do. */
  set(s, "a s d space");
  vt_finger_plan(s, f);
  VT_CHECK_EQ_INT(f[VT_KEY_SPACE], VT_FINGER_R_THUMB);
  set(s, "j k space");
  vt_finger_plan(s, f);
  VT_CHECK_EQ_INT(f[VT_KEY_SPACE], VT_FINGER_L_THUMB);

  /* Five keys on one hand cannot all get their own finger. */
  set(s, "q w e r t");
  n = vt_finger_plan(s, f);
  VT_CHECK(n > 0);
  for (k = 0; k < 256; k++)
    if (k == VT_KEY_Q || k == VT_KEY_W || k == VT_KEY_E || k == VT_KEY_R || k == VT_KEY_T)
      VT_CHECK(f[k] != VT_FINGER_NONE);

  /* Keys off the main block get no finger. */
  set(s, "f5 a");
  VT_CHECK_EQ_INT(vt_finger_plan(s, f), 0);
  VT_CHECK_EQ_INT(f[VT_KEY_F5], VT_FINGER_NONE);
  VT_CHECK_EQ_INT(f[VT_KEY_A], VT_FINGER_L_PINKY);

  VT_TEST_MAIN_END();
}
