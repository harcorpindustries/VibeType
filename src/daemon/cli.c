#include "cli.h"

#if defined(__APPLE__)
#include <spawn.h>
#include <unistd.h>
extern char **environ;
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "daemon.h"
#include "ipc.h"
#include "sys.h"
#include "update.h"
#include "vibetype/conflict.h"
#include "vibetype/dict.h"
#include "vibetype/packs.h"
#include "config_edit.h"
#include "vibetype/platform.h"
#include "vibetype/simd.h"
#include "vibetype/version.h"

/* TOML basic string with escapes. */
static void toml_quote(const char *s, char *out, size_t cap) {
  size_t k = 0;
  if (cap < 3) return;
  out[k++] = '"';
  for (; *s && k + 8 < cap; s++) {
    unsigned char c = (unsigned char)*s;
    switch (c) {
      case '"': out[k++] = '\\'; out[k++] = '"'; break;
      case '\\': out[k++] = '\\'; out[k++] = '\\'; break;
      case '\n': out[k++] = '\\'; out[k++] = 'n'; break;
      case '\t': out[k++] = '\\'; out[k++] = 't'; break;
      case '\r': out[k++] = '\\'; out[k++] = 'r'; break;
      default:
        if (c < 0x20) {
          k += (size_t)snprintf(out + k, cap - k, "\\u%04x", c);
        } else {
          out[k++] = (char)c;
        }
    }
  }
  out[k++] = '"';
  out[k] = '\0';
}

int vt_cli_add_entry(const char *config_path, const char *kind,
                     const char *keys, const char *action,
                     const char *payload, const char *app, char *err,
                     size_t errlen) {
  char qkeys[512], qpayload[8192], qapp[256], qaction[64], block[10000];
  char *old = NULL, *combined;
  size_t old_len = 0, blen;
  vt_dict check;
  int rc;

  if (strcmp(kind, "chord") != 0 && strcmp(kind, "sequence") != 0) {
    (void)snprintf(err, errlen, "kind must be chord or sequence");
    return -1;
  }
  toml_quote(keys, qkeys, sizeof(qkeys));
  toml_quote(payload, qpayload, sizeof(qpayload));
  (void)snprintf(block, sizeof(block), "\n[[%s]]\nkeys = %s\n", kind, qkeys);
  if (action && *action) {
    toml_quote(action, qaction, sizeof(qaction));
    (void)snprintf(block + strlen(block), sizeof(block) - strlen(block), "action = %s\n", qaction);
  }
  if (app && *app) {
    toml_quote(app, qapp, sizeof(qapp));
    (void)snprintf(block + strlen(block), sizeof(block) - strlen(block), "app = %s\n", qapp);
  }
  (void)snprintf(block + strlen(block), sizeof(block) - strlen(block), "output = %s\n", qpayload);
  blen = strlen(block);

  if (vt_ensure_config(config_path) != 0) {
    (void)snprintf(err, errlen, "cannot create %s", config_path);
    return -1;
  }
  old = vt_read_file(config_path, &old_len);
  if (!old) {
    (void)snprintf(err, errlen, "cannot read %s", config_path);
    return -1;
  }
  /* Validate the whole file with the new entry before writing anything. */
  combined = (char *)malloc(old_len + blen + 1);
  if (!combined) {
    free(old);
    (void)snprintf(err, errlen, "out of memory");
    return -1;
  }
  memcpy(combined, old, old_len);
  memcpy(combined + old_len, block, blen + 1);
  vt_dict_init(&check);
  rc = vt_dict_load_string(&check, combined, old_len + blen, err, errlen);
  vt_dict_free(&check);
  if (rc == 0 && vt_write_file(config_path, combined, old_len + blen) != 0) {
    (void)snprintf(err, errlen, "cannot write %s", config_path);
    rc = -1;
  }
  free(old);
  free(combined);
  return rc;
}

/* ---- commands --------------------------------------------------------- */

static void usage(void) {
  printf(
      "VibeType %s - keyboard chording engine by " VT_VENDOR "\n"
      "\n"
      "usage: vibetype <command> [options]\n"
      "\n"
      "  status                 show whether VibeType is running\n"
      "  reload                 reload the chord file now\n"
      "  list                   list chords and how often they fired\n"
      "  add KEYS OUTPUT [--app NAME] [--action KIND] [--sequence]\n"
      "                         add a chord, e.g. vibetype add \"t+h+e\" \"the\"\n"
      "  ui                     open the VibeType window (chords, practice, settings)\n"
      "  check                  rate how likely each chord fires during normal typing\n"
      "  packs [enable|disable NAME]  built-in chord packs (english-core, python, ...)\n"
      "  import FILE [--format csv|toml|plover] [--limit N] [--dry-run]\n"
      "                         add chords from a CSV, a chord file or a Plover dictionary\n"
      "                         (chords that run things need --allow-commands)\n"
      "  export FILE [--format csv|toml]\n"
      "                         save your chords to share or back up (FILE - : print them)\n"
      "  sound [on|off|test]    mechanical key sounds (settings: sound_volume, sound_profile)\n"
      "  doctor                 check permissions and conflicts\n"
      "  config-path            print the chord file location\n"
      "  daemon [--config PATH] [--no-input]\n"
      "                         run the service in the foreground\n"
      "  start                  start the background service (after quit)\n"
      "  quit                   stop the background service until you start it again\n"
      "  update [--check]       install the newest release (--check: only tell me)\n"
      "  uninstall              stop VibeType and remove it (keeps your chords)\n"
      "  version\n",
      vt_version_string());
}

static const char *opt_value(int argc, char **argv, const char *name) {
  int i;
  for (i = 0; i + 1 < argc; i++)
    if (argv[i] && strcmp(argv[i], name) == 0) return argv[i + 1];
  return NULL;
}

static int has_flag(int argc, char **argv, const char *name) {
  int i;
  for (i = 0; i < argc; i++)
    if (argv[i] && strcmp(argv[i], name) == 0) return 1;
  return 0;
}

static int send_simple(const char *sock, const char *cmd, int quiet_ok) {
  char *resp = vt_ipc_request(sock, cmd, 5000);
  int ok;
  if (!resp) {
    (void)fprintf(stderr, "VibeType is not running. Start it with:  vibetype start\n");
    return 3;
  }
  ok = strncmp(resp, "ok", 2) == 0;
  if (!quiet_ok || !ok) (void)fputs(resp, ok ? stdout : stderr);
  free(resp);
  return ok ? 0 : 1;
}

static void print_list(const char *resp) {
  const char *p = strchr(resp, '\n');
  printf("%-9s %-18s %-8s %-6s %-6s %s\n", "KIND", "KEYS", "ACTION", "APP", "USED*", "OUTPUT");
  while (p && p[1]) {
    char kind[16], keys[256], action[16], payload[256], app[128], used_s[24];
    unsigned long used = 0;
    char *used_end = NULL;
    const char *end;
    char line[1024];
    size_t n;
    p++;
    end = strchr(p, '\n');
    n = end ? (size_t)(end - p) : strlen(p);
    if (n >= sizeof(line)) n = sizeof(line) - 1;
    memcpy(line, p, n);
    line[n] = '\0';
    if (sscanf(line, "%15[^\t]\t%255[^\t]\t%15[^\t]\t%255[^\t]\t%127[^\t]\t%23s", kind,
               keys, action, payload, app, used_s) == 6) {
      used = strtoul(used_s, &used_end, 10);
      if (used_end == used_s || *used_end) used = 0;
      printf("%-9s %-18s %-8s %-6s %-6lu %s\n", kind, keys, action, app, used, payload);
    }
    p = end;
  }
}

typedef struct {
  int fails, warns;
} doctor_tally;

static void doctor_line(void *ud, int level, const char *msg) {
  doctor_tally *t = (doctor_tally *)ud;
  static const char *const tags[] = {"  ok  ", " warn ", " FAIL "};
  if (level == VT_DOCTOR_FAIL) t->fails++;
  if (level == VT_DOCTOR_WARN) t->warns++;
  printf("[%s] %s\n", tags[level < 0 || level > 2 ? 2 : level], msg);
}

static int cmd_doctor(const char *config, const char *sock) {
  doctor_tally t = {0, 0};
  char msg[2048], err[512];
  char *resp;
  printf("VibeType %s, input backend %s, simd %s\n\n", vt_version_string(),
         vt_platform_name(), vt_simd_name(vt_simd_active()));
  if (vt_file_exists(config)) {
    vt_dict d;
    vt_dict_init(&d);
    if (vt_dict_load_file(&d, config, err, sizeof(err)) == 0) {
      (void)snprintf(msg, sizeof(msg), "chord file %s (%zu entries)", config, d.n_entries);
      doctor_line(&t, VT_DOCTOR_OK, msg);
    } else {
      (void)snprintf(msg, sizeof(msg), "chord file %s: %s", config, err);
      doctor_line(&t, VT_DOCTOR_FAIL, msg);
    }
    vt_dict_free(&d);
  } else {
    (void)snprintf(msg, sizeof(msg), "no chord file yet at %s (created on first start)", config);
    doctor_line(&t, VT_DOCTOR_WARN, msg);
  }
  /* What the service itself reports is what matters: it may have different
   * permissions from this terminal. */
  resp = vt_ipc_request(sock, "status", 2000);
  if (!resp) {
    doctor_line(&t, VT_DOCTOR_WARN, "service is not running (start it with: vibetype start)");
  } else {
    const char *st = strstr(resp, "state "), *in = strstr(resp, "\ninput ");
    const char *wn = strstr(resp, "\nwarning ");
    char state[32] = "", why[400] = "", warn[400] = "";
    int blind = 0;
    if (st) (void)sscanf(st + 6, "%31s", state);
    if (in) (void)sscanf(in + 7, "%399[^\n]", why);
    if (wn) (void)sscanf(wn + 9, "%399[^\n]", warn);
    if (!strcmp(state, "waiting")) {
      (void)snprintf(msg, sizeof(msg), "service is running but cannot read the keyboard: %s", why);
      doctor_line(&t, VT_DOCTOR_FAIL, msg);
      blind = 1;
    } else if (warn[0] && strstr(warn, "Secure Keyboard Entry")) {
      /* another app's doing, and usually for a moment */
      (void)snprintf(msg, sizeof(msg), "service is running, but %s", warn);
      doctor_line(&t, VT_DOCTOR_WARN, msg);
    } else if (warn[0]) {
      (void)snprintf(msg, sizeof(msg), "service is running but does not see typing: %s", warn);
      doctor_line(&t, VT_DOCTOR_FAIL, msg);
      blind = 1;
    } else {
      doctor_line(&t, VT_DOCTOR_OK, "service is running and reading the keyboard");
    }
#if defined(__APPLE__)
    if (blind) {
      char exe[1024];
      if (vt_self_exe(exe, sizeof(exe)) != 0) snprintf(exe, sizeof(exe), "vibetype");
      printf("\n  macOS keeps these permissions per program file, so after an update the old\n"
             "  entry can stay switched on without working. To fix it:\n"
             "    1. System Settings > Privacy & Security > Input Monitoring: select vibetype\n"
             "       and remove it with the - button.\n"
             "    2. Click +, press Cmd+Shift+G, enter  %s  and click Open.\n"
             "    3. Do the same under Accessibility.\n"
             "  VibeType notices within a few seconds; nothing needs restarting.\n\n",
             exe);
    }
#else
    (void)blind;
#endif
    free(resp);
  }
  /* Permissions belong to the program that holds them: ask the service for
   * its own, and only check this terminal when the service is not running. */
  resp = vt_ipc_request(sock, "checks", 5000);
  if (resp && !strncmp(resp, "ok\n", 3) && strstr(resp, "\ncheck ")) {
    const char *p = resp + 3;
    printf("\nChecked by the service:\n");
    while (*p) {
      const char *end = strchr(p, '\n');
      size_t n = end ? (size_t)(end - p) : strlen(p), k;
      int level;
      char line[2048];
      if (n >= sizeof(line)) n = sizeof(line) - 1;
      memcpy(line, p, n);
      line[n] = '\0';
      for (k = 0; k < n; k++)
        if (line[k] == '\t') line[k] = '\n';
      if (!strncmp(line, "check ", 6) && line[6] >= '0' && line[6] <= '2' && line[7] == ' ') {
        level = line[6] - '0';
        doctor_line(&t, level, line + 8);
      }
      if (!end) break;
      p = end + 1;
    }
  } else {
#if defined(__APPLE__)
    printf("\nPermissions of this terminal (the service has its own):\n");
#endif
    vt_platform_doctor(doctor_line, &t);
  }
  free(resp);
  printf("\n%d problem(s), %d warning(s)\n", t.fails, t.warns);
  return t.fails ? 1 : 0;
}

/* Typing-risk report for every chord (CPU reference implementation). */
static int cmd_check(const char *config) {
  vt_dict d;
  vt_corpus c;
  uint64_t *masks;
  vt_conflict *out;
  char err[512];
  size_t i;
  int risky = 0;
  vt_dict_init(&d);
  if (vt_dict_load_file(&d, config, err, sizeof(err)) != 0 ||
      vt_dict_apply_packs(&d, err, sizeof(err)) != 0) {
    (void)fprintf(stderr, "%s: %s\n", config, err);
    return 1;
  }
  if (vt_corpus_builtin(&c) != 0 || d.n_entries == 0) {
    vt_dict_free(&d);
    printf("no chords to check\n");
    return 0;
  }
  masks = (uint64_t *)calloc(d.n_entries, sizeof(uint64_t));
  out = (vt_conflict *)calloc(d.n_entries, sizeof(vt_conflict));
  if (!masks || !out) {
    free(masks);
    free(out);
    vt_corpus_free(&c);
    vt_dict_free(&d);
    return 1;
  }
  for (i = 0; i < d.n_entries; i++)
    masks[i] = d.entries[i].kind == VT_ENTRY_CHORD ? vt_chord_mask64(&d.entries[i].keys) : 0;
  vt_conflict_cpu(&c, masks, (uint32_t)d.n_entries, out);
  printf("%-18s %-8s %s\n", "KEYS", "RISK", "EXAMPLE WORD");
  for (i = 0; i < d.n_entries; i++) {
    int lvl;
    if (d.entries[i].kind != VT_ENTRY_CHORD) continue;
    lvl = vt_conflict_level(out[i].score);
    if (lvl >= 2) risky++;
    printf("%-18s %-8s %s\n", d.entries[i].keys_spec ? d.entries[i].keys_spec : "?",
           vt_conflict_level_name(lvl), out[i].example >= 0 ? c.words[out[i].example] : "");
  }
  if (risky)
    printf("\n%d chord(s) may fire while typing common words. Raise min_overlap_ms or\n"
           "pick keys that are rarely typed next to each other (add ; or , for example).\n",
           risky);
  free(masks);
  free(out);
  vt_corpus_free(&c);
  vt_dict_free(&d);
  return 0;
}

/* vibetype packs [enable|disable NAME] */
static int cmd_packs(const char *config, const char *sock, int argc, char **argv) {
  vt_dict d;
  char err[512], value[400], desc[160];
  const vt_pack *p;
  int i, j;
  vt_ensure_config(config);
  vt_dict_init(&d);
  if (vt_dict_load_file(&d, config, err, sizeof(err)) != 0) {
    (void)fprintf(stderr, "%s: %s\n", config, err);
    return 1;
  }
  if (argc >= 4 && (!strcmp(argv[2], "enable") || !strcmp(argv[2], "disable"))) {
    int enable = !strcmp(argv[2], "enable"), found = -1;
    char *resp;
    if (!vt_pack_find(argv[3])) {
      (void)fprintf(stderr, "unknown pack '%s' (see: vibetype packs)\n", argv[3]);
      vt_dict_free(&d);
      return 1;
    }
    for (i = 0; i < d.settings.n_packs; i++)
      if (!strcmp(d.settings.packs[i], argv[3])) found = i;
    if (enable && found < 0 && d.settings.n_packs < 8)
      (void)snprintf(d.settings.packs[d.settings.n_packs++], sizeof(d.settings.packs[0]), "%s", argv[3]);
    if (!enable && found >= 0) {
      for (j = found; j + 1 < d.settings.n_packs; j++)
        memcpy(d.settings.packs[j], d.settings.packs[j + 1], sizeof(d.settings.packs[0]));
      d.settings.n_packs--;
    }
    (void)snprintf(value, sizeof(value), "[");
    for (i = 0; i < d.settings.n_packs; i++) {
      size_t n = strlen(value);
      (void)snprintf(value + n, sizeof(value) - n, "%s\"%s\"", i ? ", " : "", d.settings.packs[i]);
    }
    {
      size_t n = strlen(value);
      (void)snprintf(value + n, sizeof(value) - n, "]");
    }
    vt_dict_free(&d);
    if (vt_cfg_set_setting(config, "packs", value, err, sizeof(err)) != 0) {
      (void)fprintf(stderr, "not changed: %s\n", err);
      return 1;
    }
    printf("%s %s\n", enable ? "enabled" : "disabled", argv[3]);
    resp = vt_ipc_request(sock, "reload", 3000);
    free(resp);
    return 0;
  }
  printf("%-14s %-8s %-7s %s\n", "PACK", "ENABLED", "CHORDS", "DESCRIPTION");
  for (p = vt_builtin_packs; p->name; p++) {
    vt_dict pd;
    int on = 0;
    for (i = 0; i < d.settings.n_packs; i++)
      if (!strcmp(d.settings.packs[i], p->name)) on = 1;
    vt_dict_init(&pd);
    vt_dict_load_string(&pd, p->text, p->len, err, sizeof(err));
    printf("%-14s %-8s %-7zu %s\n", p->name, on ? "yes" : "no", pd.n_entries,
           vt_pack_description(p, desc, sizeof(desc)));
    vt_dict_free(&pd);
  }
  printf("\nvibetype packs enable NAME   |   vibetype packs disable NAME\n");
  vt_dict_free(&d);
  return 0;
}

/* What each chord that runs something does, indented under a heading. */
static void print_commands(const vt_import_result *r) {
  const char *p = r->command_list;
  while (p && *p) {
    const char *nl = strchr(p, '\n');
    int n = nl ? (int)(nl - p) : (int)strlen(p);
    char line[512];
    int k;
    (void)snprintf(line, sizeof(line), "%.*s", n, p);
    for (k = 0; line[k]; k++)
      if (line[k] == '\t') line[k] = ' ';
    printf("    %s\n", line);
    p = nl ? nl + 1 : p + n;
  }
}

/* vibetype import FILE [--format F] [--limit N] [--dry-run] [--allow-commands] */
static int cmd_import(const char *config, const char *sock, int argc, char **argv) {
  vt_format fmt = VT_FORMAT_AUTO;
  vt_import_result r;
  const char *f = opt_value(argc, argv, "--format"), *lim = opt_value(argc, argv, "--limit");
  int dry = has_flag(argc, argv, "--dry-run");
  int allow = has_flag(argc, argv, "--allow-commands");
  size_t limit = VT_IMPORT_LIMIT;
  char err[600], backup[1100];
  if (argc < 3 || argv[2][0] == '-') {
    (void)fprintf(stderr, "usage: vibetype import FILE [--format csv|toml|plover] [--limit N] [--dry-run] "
                    "[--allow-commands]\n");
    return 1;
  }
  if (f && vt_format_parse(f, &fmt) != 0) {
    (void)fprintf(stderr, "unknown format '%s' (csv, toml or plover)\n", f);
    return 1;
  }
  if (lim) limit = (size_t)strtoul(lim, NULL, 10);
  /* a copy of the chord file as it was, to go back to */
  (void)snprintf(backup, sizeof(backup), "%s.before-import", config);
  if (!dry) {
    size_t n = 0;
    char *old;
    vt_ensure_config(config);
    old = vt_read_file(config, &n);
    if (!old || vt_write_file(backup, old, n) != 0) {
      free(old);
      (void)fprintf(stderr, "cannot save a copy of %s first\n", config);
      return 1;
    }
    free(old);
  }
  if (vt_cfg_import(config, argv[2], fmt, limit,
                    (dry ? VT_IMPORT_DRY_RUN : 0u) | (allow ? VT_IMPORT_ALLOW_COMMANDS : 0u), &r,
                    err, sizeof(err)) != 0) {
    (void)fprintf(stderr, "not imported: %s\n", err);
    return 1;
  }
  printf("%s %zu chord%s from %s (%s)\n", dry ? "would add" : "added", r.added,
         r.added == 1 ? "" : "s", argv[2], vt_format_name(r.format));
  if (r.existing) printf("  %zu skipped: you already use those keys\n", r.existing);
  if (r.bad) printf("  %zu skipped: not something a chord can do here\n", r.bad);
  if (r.over) printf("  %zu left out by the limit of %zu (use --limit N, 0 for all)\n", r.over, limit);
  if (r.commands) {
    printf("  %zu left out: they start programs, open things, run commands or press shortcuts.\n"
           "  Only if you trust where the file came from, import again with --allow-commands:\n",
           r.commands);
    print_commands(&r);
  } else if (r.n_command_list) {
    printf("  %s %zu that start%s programs, open things, run commands or press shortcuts:\n",
           dry ? "would include" : "including", r.n_command_list, r.n_command_list == 1 ? "s" : "");
    print_commands(&r);
  }
  if (!dry && r.added) {
    char *resp = vt_ipc_request(sock, "reload", 3000);
    free(resp);
    printf("Your chord file as it was before: %s\n", backup);
  }
  vt_import_result_free(&r);
  return 0;
}

/* vibetype export FILE [--format F] */
static int cmd_export(const char *config, int argc, char **argv) {
  vt_format fmt = VT_FORMAT_AUTO;
  const char *f = opt_value(argc, argv, "--format");
  size_t n = 0;
  char err[600];
  if (argc < 3 || (argv[2][0] == '-' && argv[2][1])) {
    (void)fprintf(stderr, "usage: vibetype export FILE [--format csv|toml]   (FILE - : print them)\n");
    return 1;
  }
  if (f && (vt_format_parse(f, &fmt) != 0 || fmt == VT_FORMAT_PLOVER)) {
    (void)fprintf(stderr, "unknown format '%s' (csv or toml)\n", f);
    return 1;
  }
  if (fmt == VT_FORMAT_AUTO && !strcmp(argv[2], "-")) fmt = VT_FORMAT_TOML;
  vt_ensure_config(config);
  if (vt_cfg_export(config, argv[2], fmt, &n, err, sizeof(err)) != 0) {
    (void)fprintf(stderr, "not exported: %s\n", err);
    return 1;
  }
  if (strcmp(argv[2], "-") != 0) printf("exported %zu chord%s to %s\n", n, n == 1 ? "" : "s", argv[2]);
  return 0;
}

/* Runs the uninstaller that the installer placed next to the binary. */
static int cmd_uninstall(void) {
  char exe[1024], script[1200], line[1400];
  if (vt_self_exe(exe, sizeof(exe)) != 0) {
    (void)fprintf(stderr, "cannot locate the vibetype executable\n");
    return 1;
  }
  switch (vt_install_kind(exe)) {
    case 1: printf("Installed with Homebrew: run  brew uninstall vibetype\n"); return 0;
    case 2: printf("Installed with winget: run  winget uninstall HarcorpIndustries.VibeType\n"); return 0;
    case 3: printf("Installed by your package manager: remove it from there\n"); return 0;
    default: break;
  }
  vt_path_dirname(exe);
#if defined(_WIN32)
  snprintf(script, sizeof(script), "%s\\install.ps1", exe);
  if (!vt_file_exists(script)) {
    fprintf(stderr, "uninstaller not found (%s); remove %s manually\n", script, exe);
    return 1;
  }
  /* Runs detached: this executable lives in the folder being removed. */
  snprintf(line, sizeof(line),
           "powershell -NoProfile -ExecutionPolicy Bypass -Command "
           "\"Start-Sleep 1; $env:VIBETYPE_UNINSTALL='1'; & '%s'\"", script);
  if (vt_platform_shell(line) != 0) {
    fprintf(stderr, "cannot start the uninstaller\n");
    return 1;
  }
  printf("Uninstalling VibeType in the background...\n");
  return 0;
#else
  vt_path_dirname(exe); /* <prefix>/bin -> <prefix> */
  (void)snprintf(script, sizeof(script), "%s/share/vibetype/install.sh", exe);
  if (!vt_file_exists(script)) {
    (void)fprintf(stderr, "uninstaller not found (%s)\n", script);
    return 1;
  }
  if (strchr(script, '\'')) {
    (void)fprintf(stderr, "cannot uninstall: the install folder name contains a quote\n");
    return 1;
  }
  (void)snprintf(line, sizeof(line), "sh '%s' --uninstall", script);
  (void)fflush(stdout);
  /* NOLINTNEXTLINE(cert-env33-c): VibeType's own uninstaller, at a path checked for quotes */
  return system(line) == 0 ? 0 : 1;
#endif
}

static int service_answers(const char *sock) {
  char *r = vt_ipc_request(sock, "ping", 500);
  int ok = r != NULL;
  free(r);
  return ok;
}

/* Starts the background service the way it was installed: the logon task
 * (Windows), the LaunchAgent (macOS), the systemd user unit (Linux) or
 * Homebrew's service; failing that, a detached `vibetype daemon`. */
static int cmd_start(const char *sock) {
  char exe[1024], line[1600];
  int i, kind;
  if (service_answers(sock)) {
    printf("VibeType is already running.\n");
    return 0;
  }
  if (vt_self_exe(exe, sizeof(exe)) != 0) {
    (void)fprintf(stderr, "cannot locate the vibetype executable\n");
    return 1;
  }
  kind = vt_install_kind(exe);
  (void)fflush(stdout);
#if defined(_WIN32)
  (void)kind;
  /* NOLINTNEXTLINE(cert-env33-c): a fixed command to the Task Scheduler */
  if (system("schtasks /Run /TN VibeType >NUL 2>&1") != 0) {
    vt_path_dirname(exe);
    snprintf(line, sizeof(line), "start \"\" \"%s\\vibetype-service.exe\"", exe);
    vt_platform_shell(line);
  }
#elif defined(__APPLE__)
  if (kind == 1) {
    /* NOLINTNEXTLINE(cert-env33-c): a fixed command to Homebrew's service manager */
    if (system("brew services start vibetype >/dev/null 2>&1") != 0) kind = 0;
  }
  if (kind != 1) {
    const char *home = getenv("HOME");
    char plist[700];
    snprintf(plist, sizeof(plist), "%s/Library/LaunchAgents/com.harcorpindustries.vibetype.plist",
             home ? home : "");
    if (vt_file_exists(plist) && !strchr(plist, '\'') && !strchr(exe, '\'')) {
      snprintf(line, sizeof(line),
               "launchctl kickstart gui/$(id -u)/com.harcorpindustries.vibetype >/dev/null 2>&1 || "
               "launchctl bootstrap gui/$(id -u) '%s' >/dev/null 2>&1",
               plist);
      /* NOLINTNEXTLINE(cert-env33-c): launchd, with paths checked for quotes */
      if (system(line) != 0) kind = -1;
    } else {
      kind = -1;
    }
    if (kind == -1) {
      snprintf(line, sizeof(line), "'%s' daemon >/dev/null 2>&1", exe);
      vt_platform_shell(line);
    }
  }
#else
  if (kind == 1) {
    /* NOLINTNEXTLINE(cert-env33-c): a fixed command to Homebrew's service manager */
    if (system("brew services start vibetype >/dev/null 2>&1") != 0) kind = 0;
  }
  /* NOLINTNEXTLINE(cert-env33-c): a fixed command to the system's service manager */
  if (kind != 1 && system("systemctl --user start vibetype.service >/dev/null 2>&1") != 0 &&
      !strchr(exe, '\'')) {
    (void)snprintf(line, sizeof(line), "'%s' daemon >/dev/null 2>&1", exe);
    vt_platform_shell(line);
  }
#endif
  for (i = 0; i < 50; i++) {
    if (service_answers(sock)) {
      char *r = vt_ipc_request(sock, "status", 1000);
      if (r && strstr(r, "state waiting"))
        printf("VibeType started, but it cannot read the keyboard yet. Run  vibetype doctor\n");
      else
        printf("VibeType is running.\n");
      free(r);
      return 0;
    }
    vt_sleep_ms(100);
  }
  (void)fprintf(stderr, "VibeType did not start. Run  vibetype doctor  to see why.\n");
  return 1;
}

/* Starts vibetype-ui from the same folder as this executable. */
static int cmd_ui(void) {
  char exe[1024], ui[1100], line[1200];
  if (vt_self_exe(exe, sizeof(exe)) != 0) return 1;
  vt_path_dirname(exe);
#if defined(_WIN32)
  snprintf(ui, sizeof(ui), "%s\\vibetype-ui.exe", exe);
  snprintf(line, sizeof(line), "start \"\" \"%s\"", ui);
#else
  (void)snprintf(ui, sizeof(ui), "%s/vibetype-ui", exe);
  (void)snprintf(line, sizeof(line), "'%s'", ui);
#endif
  if (!vt_file_exists(ui)) {
    (void)fprintf(stderr, "the VibeType window is not installed (%s)\n", ui);
    return 1;
  }
  return vt_platform_shell(line) == 0 ? 0 : 1;
}

int vt_cli_main(int argc, char **argv) {
  char config[1024], sock[512], err[600];
  const char *cmd = argc > 1 && argv[1] ? argv[1] : "help";
  const char *cfg_opt = opt_value(argc, argv, "--config");

  if (cfg_opt) (void)snprintf(config, sizeof(config), "%s", cfg_opt);
  else if (vt_default_config_path(config, sizeof(config))) {
    (void)fprintf(stderr, "cannot determine the configuration directory\n");
    return 1;
  }
  {
    const char *s = opt_value(argc, argv, "--socket");
    if (s) (void)snprintf(sock, sizeof(sock), "%s", s);
    else vt_default_socket_path(sock, sizeof(sock));
  }

  if (!strcmp(cmd, "help") || !strcmp(cmd, "--help") || !strcmp(cmd, "-h")) {
    usage();
    return 0;
  }
  if (!strcmp(cmd, "version") || !strcmp(cmd, "--version")) {
    printf("vibetype %s (" VT_VENDOR ")\n", vt_version_string());
    return 0;
  }
  if (!strcmp(cmd, "config-path")) {
    printf("%s\n", config);
    return 0;
  }
  if (!strcmp(cmd, "daemon") || !strcmp(cmd, "run")) {
    vt_daemon_opts o;
    const char *log = opt_value(argc, argv, "--log");
    if (log && vt_redirect_stderr(log) != 0)
      (void)fprintf(stderr, "cannot open log file %s\n", log);
    memset(&o, 0, sizeof(o));
    o.config_path = config;
    o.socket_path = sock;
    o.no_input = has_flag(argc, argv, "--no-input");
    o.no_tray = has_flag(argc, argv, "--no-tray");
    o.device_filter = opt_value(argc, argv, "--device");
    {
      int drc = vt_daemon_run(&o);
#if defined(__APPLE__)
      if (drc == VT_DAEMON_RESTART) {
        /* It must be a new process: one that replaces itself (exec) keeps
         * its process id, and macOS then never fully reconnects it (no app
         * in front, no menu-bar icon, no chords). As a service, exit with
         * an error and let launchd start a fresh copy (KeepAlive restarts
         * on unsuccessful exit, both for our LaunchAgent and Homebrew's). */
        const char *job = getenv("XPC_SERVICE_NAME");
        char exe[1024];
        pid_t child;
        fflush(NULL);
        if (getppid() == 1 && job && strstr(job, "vibetype")) return VT_DAEMON_RESTART;
        if (vt_self_exe(exe, sizeof(exe)) == 0 &&
            posix_spawn(&child, exe, NULL, NULL, argv, environ) == 0)
          return 0;
        fprintf(stderr, "cannot restart: run  vibetype start\n");
        return 1;
      }
#endif
      return drc == VT_DAEMON_RESTART ? 0 : drc;
    }
  }
  if (!strcmp(cmd, "pause") || !strcmp(cmd, "resume") || !strcmp(cmd, "toggle")) {
    printf("VibeType is always on, so there is nothing to pause.\n"
           "To turn chords off in an app (a game, for example), add it under\n"
           "'Turn chords off in these apps' in Settings, or to disabled_apps in your chord file.\n");
    return 0;
  }
  if (!strcmp(cmd, "quit")) {
    int rc = send_simple(sock, cmd, 1);
    if (rc == 0) printf("VibeType stopped. Start it again with:  vibetype start\n");
    return rc;
  }
  if (!strcmp(cmd, "start")) return cmd_start(sock);
  if (!strcmp(cmd, "status") || !strcmp(cmd, "reload") || !strcmp(cmd, "ping")) {
    return send_simple(sock, cmd, 0);
  }
  if (!strcmp(cmd, "list")) {
    char *resp = vt_ipc_request(sock, "list", 5000);
    if (!resp) {
      (void)fprintf(stderr, "VibeType is not running. Start it with:  vibetype start\n");
      return 3;
    }
    print_list(resp);
    printf("\n* times used since the service started (turn on statistics for totals)\n");
    free(resp);
    return 0;
  }
  if (!strcmp(cmd, "add")) {
    if (argc < 4) {
      (void)fprintf(stderr, "usage: vibetype add KEYS OUTPUT [--app NAME] [--action KIND] [--sequence]\n");
      return 1;
    }
    if (vt_cli_add_entry(config, has_flag(argc, argv, "--sequence") ? "sequence" : "chord",
                         argv[2], opt_value(argc, argv, "--action"), argv[3],
                         opt_value(argc, argv, "--app"), err, sizeof(err)) != 0) {
      (void)fprintf(stderr, "not added: %s\n", err);
      return 1;
    }
    printf("added %s -> %s\n", argv[2], argv[3]);
    {
      char *resp = vt_ipc_request(sock, "reload", 3000);
      free(resp); /* the service also picks up the change by itself */
    }
    return 0;
  }
  if (!strcmp(cmd, "sound")) {
    char line[32];
    const char *arg = argc > 2 && argv[2] ? argv[2] : "test";
    if (strcmp(arg, "on") != 0 && strcmp(arg, "off") != 0 && strcmp(arg, "test") != 0 &&
        strcmp(arg, "toggle") != 0) {
      (void)fprintf(stderr, "usage: vibetype sound [on|off|toggle|test]\n");
      return 1;
    }
    (void)snprintf(line, sizeof(line), "sound %s", arg);
    return send_simple(sock, line, 0);
  }
  if (!strcmp(cmd, "doctor")) return cmd_doctor(config, sock);
  if (!strcmp(cmd, "check")) return cmd_check(config);
  if (!strcmp(cmd, "packs")) return cmd_packs(config, sock, argc, argv);
  if (!strcmp(cmd, "import")) return cmd_import(config, sock, argc, argv);
  if (!strcmp(cmd, "export")) return cmd_export(config, argc, argv);
  if (!strcmp(cmd, "uninstall")) return cmd_uninstall();
  if (!strcmp(cmd, "update"))
    return vt_cmd_update(argc > 2 && argv[2] && !strcmp(argv[2], "--check"));
  if (!strcmp(cmd, "ui")) return cmd_ui();

  (void)fprintf(stderr, "unknown command '%s'\n\n", cmd);
  usage();
  return 1;
}
