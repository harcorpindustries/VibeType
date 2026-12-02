/* See fingers.h. */
#include "vibetype/fingers.h"

#include <string.h>

#include "vibetype/keys.h"

typedef struct {
  uint8_t key;
  int8_t finger;
  float x; /* key centre, in key widths from the left edge of the board */
} key_pos;

/* A standard ANSI board: rows are offset by tab (1.5), caps (1.75) and
 * shift (2.25). */
static const key_pos k_keys[] = {
  {VT_KEY_GRAVE, VT_FINGER_L_PINKY, 0.5f}, {VT_KEY_1, VT_FINGER_L_PINKY, 1.5f},
  {VT_KEY_2, VT_FINGER_L_RING, 2.5f}, {VT_KEY_3, VT_FINGER_L_MIDDLE, 3.5f},
  {VT_KEY_4, VT_FINGER_L_INDEX, 4.5f}, {VT_KEY_5, VT_FINGER_L_INDEX, 5.5f},
  {VT_KEY_6, VT_FINGER_R_INDEX, 6.5f}, {VT_KEY_7, VT_FINGER_R_INDEX, 7.5f},
  {VT_KEY_8, VT_FINGER_R_MIDDLE, 8.5f}, {VT_KEY_9, VT_FINGER_R_RING, 9.5f},
  {VT_KEY_0, VT_FINGER_R_PINKY, 10.5f}, {VT_KEY_MINUS, VT_FINGER_R_PINKY, 11.5f},
  {VT_KEY_EQUAL, VT_FINGER_R_PINKY, 12.5f}, {VT_KEY_BACKSPACE, VT_FINGER_R_PINKY, 14.0f},

  {VT_KEY_TAB, VT_FINGER_L_PINKY, 0.75f}, {VT_KEY_Q, VT_FINGER_L_PINKY, 2.0f},
  {VT_KEY_W, VT_FINGER_L_RING, 3.0f}, {VT_KEY_E, VT_FINGER_L_MIDDLE, 4.0f},
  {VT_KEY_R, VT_FINGER_L_INDEX, 5.0f}, {VT_KEY_T, VT_FINGER_L_INDEX, 6.0f},
  {VT_KEY_Y, VT_FINGER_R_INDEX, 7.0f}, {VT_KEY_U, VT_FINGER_R_INDEX, 8.0f},
  {VT_KEY_I, VT_FINGER_R_MIDDLE, 9.0f}, {VT_KEY_O, VT_FINGER_R_RING, 10.0f},
  {VT_KEY_P, VT_FINGER_R_PINKY, 11.0f}, {VT_KEY_LBRACKET, VT_FINGER_R_PINKY, 12.0f},
  {VT_KEY_RBRACKET, VT_FINGER_R_PINKY, 13.0f}, {VT_KEY_BACKSLASH, VT_FINGER_R_PINKY, 14.25f},

  {VT_KEY_CAPSLOCK, VT_FINGER_L_PINKY, 0.875f}, {VT_KEY_A, VT_FINGER_L_PINKY, 2.25f},
  {VT_KEY_S, VT_FINGER_L_RING, 3.25f}, {VT_KEY_D, VT_FINGER_L_MIDDLE, 4.25f},
  {VT_KEY_F, VT_FINGER_L_INDEX, 5.25f}, {VT_KEY_G, VT_FINGER_L_INDEX, 6.25f},
  {VT_KEY_H, VT_FINGER_R_INDEX, 7.25f}, {VT_KEY_J, VT_FINGER_R_INDEX, 8.25f},
  {VT_KEY_K, VT_FINGER_R_MIDDLE, 9.25f}, {VT_KEY_L, VT_FINGER_R_RING, 10.25f},
  {VT_KEY_SEMICOLON, VT_FINGER_R_PINKY, 11.25f}, {VT_KEY_QUOTE, VT_FINGER_R_PINKY, 12.25f},
  {VT_KEY_ENTER, VT_FINGER_R_PINKY, 13.875f},

  {VT_KEY_LSHIFT, VT_FINGER_L_PINKY, 1.125f}, {VT_KEY_Z, VT_FINGER_L_PINKY, 2.75f},
  {VT_KEY_X, VT_FINGER_L_RING, 3.75f}, {VT_KEY_C, VT_FINGER_L_MIDDLE, 4.75f},
  {VT_KEY_V, VT_FINGER_L_INDEX, 5.75f}, {VT_KEY_B, VT_FINGER_L_INDEX, 6.75f},
  {VT_KEY_N, VT_FINGER_R_INDEX, 7.75f}, {VT_KEY_M, VT_FINGER_R_INDEX, 8.75f},
  {VT_KEY_COMMA, VT_FINGER_R_MIDDLE, 9.75f}, {VT_KEY_PERIOD, VT_FINGER_R_RING, 10.75f},
  {VT_KEY_SLASH, VT_FINGER_R_PINKY, 11.75f}, {VT_KEY_RSHIFT, VT_FINGER_R_PINKY, 13.625f},

  {VT_KEY_LCTRL, VT_FINGER_L_PINKY, 0.625f}, {VT_KEY_LMETA, VT_FINGER_L_THUMB, 1.875f},
  {VT_KEY_LALT, VT_FINGER_L_THUMB, 3.125f}, {VT_KEY_SPACE, VT_FINGER_R_THUMB, 6.875f},
  {VT_KEY_RALT, VT_FINGER_R_THUMB, 10.625f}, {VT_KEY_RMETA, VT_FINGER_R_THUMB, 11.875f},
  {VT_KEY_MENU, VT_FINGER_R_PINKY, 13.125f}, {VT_KEY_RCTRL, VT_FINGER_R_PINKY, 14.375f},
};
#define N_KEYS (sizeof(k_keys) / sizeof(k_keys[0]))

static const key_pos *find(uint8_t key) {
  size_t i;
  for (i = 0; i < N_KEYS; i++)
    if (k_keys[i].key == key) return &k_keys[i];
  return NULL;
}

int vt_finger_home(uint8_t key) {
  const key_pos *p = find(key);
  return p ? p->finger : VT_FINGER_NONE;
}

const char *vt_finger_short_name(int f) {
  static const char *const n[] = {"pinky", "ring", "middle", "index", "thumb"};
  if (f < 0 || f >= VT_FINGER_COUNT) return "";
  return n[f < 5 ? f : 9 - f];
}

const char *vt_finger_name(int f) {
  static const char *const n[] = {"left pinky",  "left ring",    "left middle", "left index",
                                  "left thumb",  "right thumb",  "right index", "right middle",
                                  "right ring",  "right pinky"};
  return (f >= 0 && f < VT_FINGER_COUNT) ? n[f] : "";
}

static int in_set(const uint64_t s[4], unsigned k) { return (int)((s[k >> 6] >> (k & 63u)) & 1u); }

/* Extra cost for moving a key onto a weaker finger it does not belong to. */
static int weak(int f) {
  return (f == VT_FINGER_L_PINKY || f == VT_FINGER_R_PINKY) ? 2
         : (f == VT_FINGER_L_RING || f == VT_FINGER_R_RING) ? 1
                                                            : 0;
}

/* The four fingers of one hand (left to right), for keys sorted by x. Picks
 * the increasing assignment with the smallest total distance from home. */
static void plan_hand(const key_pos **k, int n, const int fingers[4], int8_t out[256]) {
  int best = -1, best_cost = 1 << 30, mask;
  if (n == 0) return;
  if (n > 4) {
    int i;
    for (i = 0; i < n; i++) out[k[i]->key] = k[i]->finger;
    return;
  }
  for (mask = 0; mask < 16; mask++) {
    int bits = 0, i, j = 0, cost = 0;
    for (i = 0; i < 4; i++) bits += (mask >> i) & 1;
    if (bits != n) continue;
    for (i = 0; i < 4; i++) {
      int d;
      if (!((mask >> i) & 1)) continue;
      d = fingers[i] - k[j]->finger;
      if (d < 0) d = -d;
      cost += d * 10 + (d ? weak(fingers[i]) : 0);
      j++;
    }
    if (cost < best_cost) {
      best_cost = cost;
      best = mask;
    }
  }
  {
    int i, j = 0;
    for (i = 0; i < 4; i++)
      if ((best >> i) & 1) out[k[j++]->key] = (int8_t)fingers[i];
  }
}

static void sort_by_x(const key_pos **k, int n) {
  int i, j;
  for (i = 1; i < n; i++) {
    const key_pos *v = k[i];
    for (j = i; j > 0 && k[j - 1]->x > v->x; j--) k[j] = k[j - 1];
    k[j] = v;
  }
}

int vt_finger_plan(const uint64_t keys[4], int8_t out[256]) {
  static const int left[4] = {VT_FINGER_L_PINKY, VT_FINGER_L_RING, VT_FINGER_L_MIDDLE,
                              VT_FINGER_L_INDEX};
  static const int right[4] = {VT_FINGER_R_INDEX, VT_FINGER_R_MIDDLE, VT_FINGER_R_RING,
                               VT_FINGER_R_PINKY};
  const key_pos *lk[N_KEYS], *rk[N_KEYS];
  int nl = 0, nr = 0, k, space = 0, used[VT_FINGER_COUNT], shared = 0;

  memset(out, VT_FINGER_NONE, 256);
  for (k = 0; k < 256; k++) {
    const key_pos *p;
    if (!in_set(keys, (unsigned)k)) continue;
    p = find((uint8_t)k);
    if (!p) continue;
    if (k == VT_KEY_SPACE) space = 1;
    else if (p->finger == VT_FINGER_L_THUMB || p->finger == VT_FINGER_R_THUMB)
      out[k] = p->finger;
    else if (p->finger < VT_FINGER_L_THUMB) lk[nl++] = p;
    else rk[nr++] = p;
  }
  sort_by_x(lk, nl);
  sort_by_x(rk, nr);
  plan_hand(lk, nl, left, out);
  plan_hand(rk, nr, right, out);
  if (space) {
    /* The thumb of the hand with less to do, unless it is already busy. */
    int f = nr > nl ? VT_FINGER_L_THUMB : VT_FINGER_R_THUMB;
    int other = f == VT_FINGER_L_THUMB ? VT_FINGER_R_THUMB : VT_FINGER_L_THUMB;
    for (k = 0; k < 256; k++)
      if (out[k] == f) {
        f = other;
        break;
      }
    out[VT_KEY_SPACE] = (int8_t)f;
  }
  memset(used, 0, sizeof(used));
  for (k = 0; k < 256; k++)
    if (out[k] != VT_FINGER_NONE && used[out[k]]++) shared++;
  return shared;
}
