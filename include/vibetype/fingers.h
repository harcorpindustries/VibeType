/* Which finger presses which key: the touch-typing home fingers, and a
 * plan for a whole chord, where every key is held at the same time and so
 * needs a finger of its own. */
#ifndef VIBETYPE_FINGERS_H
#define VIBETYPE_FINGERS_H

#include <stdint.h>

/* Ordered left to right across both hands. */
enum {
  VT_FINGER_NONE = -1,
  VT_FINGER_L_PINKY = 0,
  VT_FINGER_L_RING = 1,
  VT_FINGER_L_MIDDLE = 2,
  VT_FINGER_L_INDEX = 3,
  VT_FINGER_L_THUMB = 4,
  VT_FINGER_R_THUMB = 5,
  VT_FINGER_R_INDEX = 6,
  VT_FINGER_R_MIDDLE = 7,
  VT_FINGER_R_RING = 8,
  VT_FINGER_R_PINKY = 9,
  VT_FINGER_COUNT = 10
};

/* The finger that types `key` in touch typing, or VT_FINGER_NONE (keys off
 * the main block). Space belongs to the right thumb. */
int vt_finger_home(uint8_t key);

/* "pinky", "ring", "middle", "index", "thumb". */
const char *vt_finger_short_name(int finger);
/* "left index", "right thumb", ... */
const char *vt_finger_name(int finger);

/* Fingers for a chord (`keys` is a 256-bit key set): out[key] gets the
 * finger for each key in the set, VT_FINGER_NONE elsewhere. Keys that share
 * a home finger move to a free neighbouring finger of the same hand,
 * keeping left-to-right order and staying as close to home as possible;
 * space goes to the thumb of the less busy hand. Returns the number of keys
 * that still share a finger (0 when the chord can be played as planned). */
int vt_finger_plan(const uint64_t keys[4], int8_t out[256]);

#endif
