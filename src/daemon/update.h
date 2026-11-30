/* vibetype update: find the newest release and install it with that
 * release's own installer (which verifies the download's checksum). */
#ifndef VT_UPDATE_H
#define VT_UPDATE_H

#include <stddef.h>

/* Compares "v1.2.3" / "1.2.3" style versions: <0, 0 or >0. */
int vt_version_compare(const char *a, const char *b);

/* "https://github.com/o/r/releases/tag/v1.2.3" -> "v1.2.3". Only accepts
 * plain vMAJOR.MINOR.PATCH tags (the tag ends up in a command line).
 * Returns 0, or -1 if the URL holds no such tag. */
int vt_release_tag_from_url(const char *url, char *tag, size_t cap);

/* How this copy was installed, from the path of the running program:
 * 0 = by the VibeType installer (can update itself), 1 = Homebrew,
 * 2 = winget, 3 = a system package (pacman, ...). */
int vt_install_kind(const char *exe_path);

/* The update command: vibetype update [--check]. Returns an exit code. */
int vt_cmd_update(int check_only);

#endif
