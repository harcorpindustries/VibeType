#include "vibetype/keys.h"
#include "vibetype/keyset.h"
#include "vt_test.h"

static uint8_t k(const char *s) { return vt_key_from_name(s, strlen(s)); }

int main(void) {
  vt_keyset a, b;
  int i;

  VT_CHECK_EQ_INT(k("a"), VT_KEY_A);
  VT_CHECK_EQ_INT(k("A"), VT_KEY_A);
  VT_CHECK_EQ_INT(k("z"), VT_KEY_Z);
  VT_CHECK_EQ_INT(k("0"), VT_KEY_0);
  VT_CHECK_EQ_INT(k("Space"), VT_KEY_SPACE);
  VT_CHECK_EQ_INT(k(";"), VT_KEY_SEMICOLON);
  VT_CHECK_EQ_INT(k("semicolon"), VT_KEY_SEMICOLON);
  VT_CHECK_EQ_INT(k("cmd"), VT_KEY_LMETA);
  VT_CHECK_EQ_INT(k("f12"), VT_KEY_F12);
  VT_CHECK_EQ_INT(k("nope"), VT_KEY_NONE);
  VT_CHECK_EQ_INT(vt_key_from_name("ab", 1), VT_KEY_A);
  VT_CHECK_EQ_STR(vt_key_name(VT_KEY_SPACE), "space");
  VT_CHECK_EQ_STR(vt_key_name(VT_KEY_LMETA), "lmeta");
  VT_CHECK(vt_key_name(0x03) == NULL);
  VT_CHECK(vt_key_is_shortcut_modifier(VT_KEY_RALT));
  VT_CHECK(!vt_key_is_shortcut_modifier(VT_KEY_LSHIFT));
  VT_CHECK(vt_key_is_shift(VT_KEY_RSHIFT));

  /* Every named key round-trips through its canonical name. */
  for (i = 1; i < 256; i++) {
    const char *n = vt_key_name((uint8_t)i);
    if (n) VT_CHECK_EQ_INT(k(n), i);
  }

  vt_keyset_clear(&a);
  vt_keyset_clear(&b);
  VT_CHECK(vt_keyset_is_empty(&a));
  vt_keyset_add(&a, VT_KEY_A);
  vt_keyset_add(&a, VT_KEY_RMETA); /* high word */
  VT_CHECK(vt_keyset_has(&a, VT_KEY_A));
  VT_CHECK(vt_keyset_has(&a, VT_KEY_RMETA));
  VT_CHECK(!vt_keyset_has(&a, VT_KEY_B));
  VT_CHECK_EQ_INT(vt_keyset_count(&a), 2);
  vt_keyset_add(&b, VT_KEY_A);
  VT_CHECK(vt_keyset_subset(&b, &a));
  VT_CHECK(!vt_keyset_subset(&a, &b));
  VT_CHECK(!vt_keyset_eq(&a, &b));
  vt_keyset_add(&b, VT_KEY_RMETA);
  VT_CHECK(vt_keyset_eq(&a, &b));
  vt_keyset_remove(&a, VT_KEY_RMETA);
  VT_CHECK_EQ_INT(vt_keyset_count(&a), 1);
  vt_keyset_intersect(&b, &a);
  VT_CHECK(vt_keyset_eq(&a, &b));
  VT_CHECK_EQ_INT(vt_popcount64(~(uint64_t)0), 64);
  VT_TEST_MAIN_END();
}
