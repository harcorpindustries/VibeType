#include "vibetype/version.h"
#include "vt_test.h"

int main(void) {
  VT_CHECK_EQ_STR(vt_version_string(), VT_VERSION_STRING);
  VT_CHECK(VT_VERSION_MAJOR >= 0);
  VT_TEST_MAIN_END();
}
