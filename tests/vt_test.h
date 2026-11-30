/* Minimal single-header test harness (no external dependencies). */
#ifndef VT_TEST_H
#define VT_TEST_H

#include <stdio.h>
#include <string.h>

static int vt_test_failures = 0;
static int vt_test_checks = 0;

#define VT_CHECK(cond)                                                        \
  do {                                                                        \
    vt_test_checks++;                                                         \
    if (!(cond)) {                                                            \
      vt_test_failures++;                                                     \
      fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
    }                                                                         \
  } while (0)

#define VT_CHECK_EQ_INT(a, b)                                                 \
  do {                                                                        \
    long long vt_a_ = (long long)(a), vt_b_ = (long long)(b);                 \
    vt_test_checks++;                                                         \
    if (vt_a_ != vt_b_) {                                                     \
      vt_test_failures++;                                                     \
      fprintf(stderr, "%s:%d: %s == %s failed (%lld vs %lld)\n", __FILE__,    \
              __LINE__, #a, #b, vt_a_, vt_b_);                                \
    }                                                                         \
  } while (0)

#define VT_CHECK_EQ_STR(a, b)                                                 \
  do {                                                                        \
    const char *vt_a_ = (a), *vt_b_ = (b);                                    \
    vt_test_checks++;                                                         \
    if (!vt_a_ || !vt_b_ || strcmp(vt_a_, vt_b_) != 0) {                      \
      vt_test_failures++;                                                     \
      fprintf(stderr, "%s:%d: %s == %s failed (\"%s\" vs \"%s\")\n", __FILE__, \
              __LINE__, #a, #b, vt_a_ ? vt_a_ : "(null)",                     \
              vt_b_ ? vt_b_ : "(null)");                                      \
    }                                                                         \
  } while (0)

#define VT_TEST_MAIN_END()                                                    \
  do {                                                                        \
    printf("%d checks, %d failures\n", vt_test_checks, vt_test_failures);     \
    return vt_test_failures == 0 ? 0 : 1;                                     \
  } while (0)

#endif /* VT_TEST_H */
