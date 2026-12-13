/* Checked number reading for VibeType's own files (CERT ERR34-C). */
#include <string.h>

#include "vibetype/num.h"
#include "vt_test.h"

int main(void) {
  const char *s;
  int i = 7;
  long long ll = 0;
  double d = 0.0;

  s = "12\t-3\tword";
  VT_CHECK_EQ_INT(vt_read_int(&s, &i), 1);
  VT_CHECK_EQ_INT(i, 12);
  VT_CHECK_EQ_INT(vt_read_int(&s, &i), 1);
  VT_CHECK_EQ_INT(i, -3);
  VT_CHECK_EQ_STR(s, "word");
  VT_CHECK_EQ_INT(vt_read_int(&s, &i), 0); /* not a number */
  VT_CHECK_EQ_INT(i, -3);                  /* unchanged */
  VT_CHECK_EQ_STR(s, "word");

  s = "42";
  VT_CHECK_EQ_INT(vt_read_int(&s, &i), 1); /* the end of the line also ends it */
  VT_CHECK_EQ_INT(i, 42);
  VT_CHECK_EQ_STR(s, "");

  s = "5x\t";
  VT_CHECK_EQ_INT(vt_read_int(&s, &i), 0); /* junk after the number */
  s = "";
  VT_CHECK_EQ_INT(vt_read_int(&s, &i), 0);
  s = "99999999999";
  VT_CHECK_EQ_INT(vt_read_int(&s, &i), 0); /* does not fit an int */
  s = "99999999999999999999999";
  VT_CHECK_EQ_INT(vt_read_i64(&s, &ll), 0); /* does not fit at all */
  s = "1700000000\t";
  VT_CHECK_EQ_INT(vt_read_i64(&s, &ll), 1);
  VT_CHECK(ll == 1700000000LL);

  s = "61.5\t0.97";
  VT_CHECK_EQ_INT(vt_read_double(&s, &d), 1);
  VT_CHECK(d > 61.49 && d < 61.51);
  VT_CHECK_EQ_INT(vt_read_double(&s, &d), 1);
  VT_CHECK(d > 0.96 && d < 0.98);
  s = "nan";
  VT_CHECK_EQ_INT(vt_read_double(&s, &d), 0);
  s = "1e999";
  VT_CHECK_EQ_INT(vt_read_double(&s, &d), 0);
  VT_TEST_MAIN_END();
}
