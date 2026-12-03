#include <ApplicationServices/ApplicationServices.h>
#include <stdio.h>
#include <stdlib.h>
#include <libproc.h>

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

/* Which process holds Secure Keyboard Entry (0 = none). While one does,
 * macOS gives keyboard taps only shortcuts such as Cmd+C, never typing. */
static int secure_input_pid(void) {
  CFDictionaryRef sess = CGSessionCopyCurrentDictionary();
  int pid = 0;
  if (sess) {
    CFNumberRef n = (CFNumberRef)CFDictionaryGetValue(sess, CFSTR("kCGSSessionSecureInputPID"));
    if (n && CFGetTypeID(n) == CFNumberGetTypeID()) CFNumberGetValue(n, kCFNumberIntType, &pid);
    CFRelease(sess);
  }
  return pid;
}

int vt_platform_input_health(char *msg, size_t cap) {
  int pid;
  if (cap) msg[0] = '\0';
  if (!CGPreflightListenEventAccess()) {
    snprintf(msg, cap,
             "Input Monitoring is off for the VibeType service, so only shortcuts such as "
             "Cmd+C reach it: System Settings > Privacy & Security > Input Monitoring, "
             "switch on vibetype (if it is on already, remove it with - and add it again; "
             "vibetype doctor shows which file)");
    return VT_INPUT_NO_ACCESS;
  }
  pid = secure_input_pid();
  if (pid > 0) {
    char name[256] = "";
    if (proc_name(pid, name, sizeof(name)) <= 0) snprintf(name, sizeof(name), "process %d", pid);
    snprintf(msg, cap,
             "Secure Keyboard Entry is on in %s, so macOS hides typing from VibeType until "
             "it is turned off (Terminal and iTerm2: in the app menu; password fields turn "
             "it off when you leave them)",
             name);
    return VT_INPUT_SECURE;
  }
  return VT_INPUT_OK;
}
