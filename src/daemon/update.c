/* See update.h. Nothing here runs unless you type vibetype update: VibeType
 * never contacts the network on its own. */
#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif

#include "update.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sys.h"
#include "vibetype/platform.h"
#include "vibetype/version.h"

#define VT_REPO "harcorpindustries/VibeType"

#if defined(_WIN32)
#define popen _popen
#define pclose _pclose
#endif

static const char *parse_num(const char *s, long *out) {
  long v = 0;
  int any = 0;
  while (*s >= '0' && *s <= '9') {
    if (v < 1000000) v = v * 10 + (*s - '0');
    s++;
    any = 1;
  }
  *out = any ? v : -1;
  return s;
}

int vt_version_compare(const char *a, const char *b) {
  int i;
  if (*a == 'v' || *a == 'V') a++;
  if (*b == 'v' || *b == 'V') b++;
  for (i = 0; i < 3; i++) {
    long x, y;
    a = parse_num(a, &x);
    b = parse_num(b, &y);
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x != y) return x < y ? -1 : 1;
    if (*a == '.') a++;
    if (*b == '.') b++;
  }
  return 0;
}

int vt_release_tag_from_url(const char *url, char *tag, size_t cap) {
  const char *p = strstr(url, "/releases/tag/");
  size_t n = 0;
  int dots = 0, digits = 0;
  if (!p || cap < 2) return -1;
  p += 14;
  if (*p != 'v') return -1;
  tag[n++] = *p++;
  while (*p && *p != '/' && *p != '?' && *p != '#' && *p != '\r' && *p != '\n' && *p != ' ') {
    if (*p == '.') {
      if (!digits) return -1;
      dots++;
      digits = 0;
    } else if (*p >= '0' && *p <= '9') {
      digits++;
    } else {
      return -1;
    }
    if (n + 1 >= cap) return -1;
    tag[n++] = *p++;
  }
  tag[n] = '\0';
  return (dots == 2 && digits) ? 0 : -1;
}

int vt_install_kind(const char *exe) {
  char low[1100];
  size_t i;
  for (i = 0; exe[i] && i + 1 < sizeof(low); i++) {
    char c = exe[i] == '\\' ? '/' : exe[i];
    low[i] = (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
  }
  low[i] = '\0';
  if (strstr(low, "/cellar/") || strstr(low, "/homebrew/") || strstr(low, "/linuxbrew/"))
    return 1;
  if (strstr(low, "/winget/")) return 2;
  if (!strncmp(low, "/usr/bin/", 9) || !strncmp(low, "/usr/local/bin/", 15) ||
      !strncmp(low, "/bin/", 5))
    return 3;
  return 0;
}

/* Asks GitHub where "latest release" points; the answer is a redirect to
 * .../releases/tag/vX.Y.Z. Uses curl, which every supported OS ships. */
static int latest_release(char *tag, size_t cap) {
  char out[1024];
  size_t n;
  FILE *p;
#if defined(_WIN32)
  /* NOLINTNEXTLINE(cert-env33-c): a fixed curl command, HTTPS only */
  p = popen("curl.exe -sS --proto =https -o NUL -w %{redirect_url} "
            "https://github.com/" VT_REPO "/releases/latest 2>NUL",
            "r");
#else
  /* NOLINTNEXTLINE(cert-env33-c): a fixed curl command, HTTPS only */
  p = popen("curl -sS --proto =https -o /dev/null -w '%{redirect_url}' "
            "https://github.com/" VT_REPO "/releases/latest 2>/dev/null",
            "r");
#endif
  if (!p) return -1;
  n = fread(out, 1, sizeof(out) - 1, p);
  pclose(p);
  out[n] = '\0';
  return vt_release_tag_from_url(out, tag, cap);
}

int vt_cmd_update(int check_only) {
  char tag[32], exe[1024], line[1600];
  int kind;
  const char *cur = vt_version_string();

  if (latest_release(tag, sizeof(tag)) != 0) {
    (void)fprintf(stderr, "could not reach GitHub to check for updates (is curl installed and are "
                    "you online?)\n");
    return 1;
  }
  if (vt_version_compare(tag, cur) <= 0) {
    printf("VibeType %s is the newest version.\n", cur);
    return 0;
  }
  printf("VibeType %s is available (you have %s).\n", tag + 1, cur);
  printf("What's new: https://github.com/" VT_REPO "/releases/tag/%s\n", tag);
  if (check_only) {
    printf("Run 'vibetype update' to install it.\n");
    return 0;
  }
  if (vt_self_exe(exe, sizeof(exe)) != 0) {
    (void)fprintf(stderr, "cannot locate the vibetype executable\n");
    return 1;
  }
  kind = vt_install_kind(exe);
  if (kind == 1) {
    printf("This copy was installed with Homebrew: run  brew upgrade vibetype\n");
    return 0;
  }
  if (kind == 2) {
    printf("This copy was installed with winget: run  winget upgrade HarcorpIndustries.VibeType\n");
    return 0;
  }
  if (kind == 3) {
    printf("This copy was installed by your package manager: update it from there "
           "(for example  yay -Syu vibetype-bin).\n");
    return 0;
  }
  (void)fflush(stdout);
#if defined(_WIN32)
  /* This program lives in the folder being replaced: hand over to a
   * detached installer and exit, so the files are free. */
  snprintf(line, sizeof(line),
           "powershell -NoProfile -ExecutionPolicy Bypass -Command \"Start-Sleep 1; "
           "$env:VIBETYPE_VERSION='%s'; "
           "irm https://raw.githubusercontent.com/" VT_REPO "/%s/install/install.ps1 | iex\"",
           tag, tag);
  if (vt_platform_shell(line) != 0) {
    fprintf(stderr, "cannot start the installer\n");
    return 1;
  }
  printf("Updating in the background; VibeType restarts by itself when it is done.\n");
  return 0;
#else
  vt_path_dirname(exe); /* <prefix>/bin */
  vt_path_dirname(exe); /* <prefix> */
  if (strchr(exe, '\'')) {
    (void)fprintf(stderr, "cannot update: the install folder name contains a quote\n");
    return 1;
  }
  (void)snprintf(line, sizeof(line),
           "curl -fsSL --proto '=https' "
           "https://raw.githubusercontent.com/" VT_REPO "/%s/install/install.sh | "
           "VIBETYPE_VERSION='%s' VIBETYPE_PREFIX='%s' sh",
           tag, tag, exe);
  /* VibeType's own installer; the tag was checked to be vN.N.N and the folder to
   * have no quotes. */
  /* NOLINTNEXTLINE(cert-env33-c) */
  if (system(line) != 0) {
    (void)fprintf(stderr, "the update did not finish (see the messages above)\n");
    return 1;
  }
  return 0;
#endif
}
