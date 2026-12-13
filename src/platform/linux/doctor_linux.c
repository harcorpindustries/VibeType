#define _GNU_SOURCE

#include <dirent.h>
#include <grp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "vibetype/platform.h"
#include "xkb_map.h"

static int in_group(const char *name) {
  struct group *g = getgrnam(name);
  gid_t groups[256];
  int n, i;
  if (!g) return 0;
  n = getgroups(256, groups);
  for (i = 0; i < n; i++)
    if (groups[i] == g->gr_gid) return 1;
  return getegid() == g->gr_gid;
}

static int any_event_readable(int *total) {
  DIR *d = opendir("/dev/input");
  struct dirent *de;
  int ok = 0;
  *total = 0;
  if (!d) return 0;
  while ((de = readdir(d)) != NULL) {
    char path[300];
    if (strncmp(de->d_name, "event", 5) != 0) continue;
    (*total)++;
    (void)snprintf(path, sizeof(path), "/dev/input/%s", de->d_name);
    if (access(path, R_OK) == 0) ok = 1;
  }
  closedir(d);
  return ok;
}

void vt_platform_doctor(vt_doctor_report report, void *ud) {
  static const char *const conflicts[] = {"kanata", "keyd", "kmonad", "xremap",
                                          "interception", "udevmon", NULL};
  char msg[512];
  const char *session = getenv("XDG_SESSION_TYPE");
  int total = 0, i;
  DIR *proc;

  (void)snprintf(msg, sizeof(msg), "session type: %s", session && *session ? session : "unknown");
  report(ud, VT_DOCTOR_OK, msg);
  {
    char layout[64], variant[64], source[64], err[200];
    vt_xkb_map *m = NULL;
    vt_linux_detect_layout(NULL, layout, sizeof(layout), variant, sizeof(variant), source,
                           sizeof(source));
    if (vt_xkb_map_load(&m, layout, variant, err, sizeof(err)) == 0) {
      (void)snprintf(msg, sizeof(msg),
               "keyboard layout %s%s%s%s (from %s): chord text is typed with it "
               "(set keyboard_layout in Settings if this is wrong)",
               layout, variant[0] ? "(" : "", variant, variant[0] ? ")" : "", source);
      report(ud, VT_DOCTOR_OK, msg);
      vt_xkb_map_free(m);
    } else {
      (void)snprintf(msg, sizeof(msg),
               "%.150s: chord text is typed as on a US keyboard, so on other layouts some "
               "characters can come out wrong (install libxkbcommon to fix this)",
               err);
      report(ud, VT_DOCTOR_WARN, msg);
    }
  }

  if (access("/dev/uinput", W_OK) == 0) {
    report(ud, VT_DOCTOR_OK, "/dev/uinput is writable");
  } else {
    report(ud, VT_DOCTOR_FAIL,
           "/dev/uinput is not writable. Install the udev rule:\n"
           "      echo 'KERNEL==\"uinput\", GROUP=\"input\", MODE=\"0660\", "
           "OPTIONS+=\"static_node=uinput\"' | sudo tee /etc/udev/rules.d/70-vibetype.rules\n"
           "      sudo udevadm control --reload && sudo udevadm trigger");
  }
  if (any_event_readable(&total)) {
    report(ud, VT_DOCTOR_OK, "keyboards under /dev/input are readable");
  } else {
    (void)snprintf(msg, sizeof(msg),
             "cannot read /dev/input/event* (%d devices). Run: sudo usermod -aG input %s"
             " (then log out and back in)",
             total, getenv("USER") ? getenv("USER") : "$USER");
    report(ud, VT_DOCTOR_FAIL, msg);
  }
  report(ud, in_group("input") ? VT_DOCTOR_OK : VT_DOCTOR_WARN,
         in_group("input") ? "user is in the 'input' group"
                           : "user is not in the 'input' group");
  if (getenv("HYPRLAND_INSTANCE_SIGNATURE"))
    report(ud, VT_DOCTOR_OK, "per-app chords: focused window from Hyprland");
  else if (getenv("SWAYSOCK") || getenv("I3SOCK"))
    report(ud, VT_DOCTOR_OK, "per-app chords: focused window from sway/i3");
  else if (session && !strcmp(session, "wayland"))
    report(ud, VT_DOCTOR_WARN,
           "per-app chords on this Wayland desktop only see X11 (XWayland) apps");
  else if (!getenv("DISPLAY"))
    report(ud, VT_DOCTOR_WARN,
           "DISPLAY is not set: per-app chords cannot see the focused window");

  proc = opendir("/proc");
  if (proc) {
    struct dirent *de;
    while ((de = readdir(proc)) != NULL) {
      char path[300], comm[64];
      FILE *f;
      if (de->d_name[0] < '0' || de->d_name[0] > '9') continue;
      (void)snprintf(path, sizeof(path), "/proc/%s/comm", de->d_name);
      f = fopen(path, "r");
      if (!f) continue;
      if (fgets(comm, sizeof(comm), f)) {
        char *eol = strchr(comm, '\n');
        if (eol) *eol = '\0';
        for (i = 0; conflicts[i]; i++) {
          if (strcmp(comm, conflicts[i]) == 0) {
            (void)snprintf(msg, sizeof(msg),
                     "%s is running and may also grab the keyboard", comm);
            report(ud, VT_DOCTOR_WARN, msg);
          }
        }
      }
      (void)fclose(f);
    }
    closedir(proc);
  }
}

int vt_platform_input_health(char *msg, size_t cap) {
  if (cap) msg[0] = '\0';
  return VT_INPUT_OK;
}
