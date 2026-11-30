#include <ApplicationServices/ApplicationServices.h>
#include <stdio.h>
#include <stdlib.h>

#include "../posix/spawn.h"
#include "vibetype/platform.h"

void vt_platform_doctor(vt_doctor_report report, void *ud) {
  char *out;
  if (AXIsProcessTrusted()) {
    report(ud, VT_DOCTOR_OK, "Accessibility permission granted");
  } else {
    report(ud, VT_DOCTOR_FAIL,
           "Accessibility permission missing: System Settings > Privacy & "
           "Security > Accessibility > enable vibetype");
  }
  if (CGPreflightListenEventAccess()) {
    report(ud, VT_DOCTOR_OK, "Input Monitoring permission granted");
  } else {
    report(ud, VT_DOCTOR_FAIL,
           "Input Monitoring permission missing: System Settings > Privacy & "
           "Security > Input Monitoring > enable vibetype");
  }
  if (!CGPreflightPostEventAccess())
    report(ud, VT_DOCTOR_WARN, "posting keyboard events may be blocked");

  out = vt_capture_output("pgrep -x karabiner_grabber 2>/dev/null");
  if (out && out[0])
    report(ud, VT_DOCTOR_WARN,
           "Karabiner-Elements is running; it also remaps keys and may "
           "interfere with chord timing");
  free(out);
}
