#include <stdlib.h>

#include "vibetype/conflict.h"
#include "vibetype/dict.h"
#include "vt_test.h"

static uint64_t mask(const char *spec) {
  vt_keyset ks;
  vt_parse_chord_keys(spec, &ks);
  return vt_chord_mask64(&ks);
}

int main(void) {
  vt_corpus c;
  uint64_t m[7];
  vt_conflict out[7];
  vt_keyset mod;

  VT_CHECK_EQ_INT(vt_corpus_builtin(&c), 0);
  VT_CHECK(c.n > 400);
  VT_CHECK_EQ_STR(c.words[0], "the");
  VT_CHECK(c.weight[0] > c.weight[100]);

  m[0] = mask("t+h+e");   /* "the", "then", "other", ... */
  m[1] = mask("q+z");     /* never adjacent in English */
  m[2] = mask("e+h+t");   /* same keys, different order: same result */
  m[3] = mask("a+n+d");
  m[4] = mask("l+o");     /* "long", "follow" ("llo" span 3 = repeat) */
  m[5] = mask("w+x+j");
  vt_parse_chord_keys("lctrl+a", &mod);
  m[6] = vt_chord_mask64(&mod); /* modifiers: not typeable in words */
  vt_conflict_cpu(&c, m, 7, out);

  VT_CHECK(out[0].score > 0);
  VT_CHECK_EQ_STR(c.words[out[0].example], "the");
  VT_CHECK_EQ_INT(vt_conflict_level(out[0].score), 3);
  VT_CHECK_EQ_INT(out[1].score, 0);
  VT_CHECK_EQ_INT(out[1].example, -1);
  VT_CHECK_EQ_INT(out[2].score, out[0].score);
  VT_CHECK_EQ_STR(c.words[out[3].example], "and");
  VT_CHECK(out[4].score > 0);
  VT_CHECK_EQ_INT(out[5].score, 0);
  VT_CHECK_EQ_INT(m[6], 0);
  VT_CHECK_EQ_INT(out[6].score, 0);
  VT_CHECK_EQ_STR(vt_conflict_level_name(0), "none");

  vt_corpus_free(&c);
  VT_TEST_MAIN_END();
}
