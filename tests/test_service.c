/* Runs the service headless (no input capture) and drives it through the
 * real control channel: status, practice hold, list, add, reload, automatic
 * reload on file change, bad configs, single instance and quit. */
#include <stdlib.h>
#include <time.h>

#include "cli.h"
#include "daemon.h"
#include "ipc.h"
#include "sys.h"
#include "vt_test.h"

static char g_config[1024], g_sock[512];

static void run_daemon(void *arg) {
  vt_daemon_opts o;
  (void)arg;
  memset(&o, 0, sizeof(o));
  o.config_path = g_config;
  o.socket_path = g_sock;
  o.no_input = 1;
  vt_daemon_run(&o);
}

static char *req(const char *cmd) { return vt_ipc_request(g_sock, cmd, 3000); }

static int resp_has(const char *cmd, const char *needle) {
  char *r = req(cmd);
  int ok = r && strstr(r, needle) != NULL;
  if (!ok) fprintf(stderr, "'%s' response lacks '%s':\n%s\n", cmd, needle, r ? r : "(none)");
  free(r);
  return ok;
}

static int wait_for(const char *cmd, const char *needle, unsigned ms) {
  uint64_t start = vt_mono_ms();
  while (vt_mono_ms() - start < ms) {
    char *r = req(cmd);
    int ok = r && strstr(r, needle) != NULL;
    free(r);
    if (ok) return 1;
    vt_sleep_ms(50);
  }
  return resp_has(cmd, needle);
}

static void write_config(const char *text) {
  VT_CHECK_EQ_INT(vt_write_file(g_config, text, strlen(text)), 0);
}

int main(void) {
  char dir[900], err[512];
  vt_thread *th;
  vt_daemon_opts second;
  unsigned id = (unsigned)time(NULL) ^ (unsigned)clock() ^ (unsigned)(size_t)&id;
  char *r;

#if defined(_WIN32)
  snprintf(dir, sizeof(dir), "%s\\vt-test-%u", getenv("TEMP") ? getenv("TEMP") : ".", id);
  snprintf(g_config, sizeof(g_config), "%s\\chords.toml", dir);
  snprintf(g_sock, sizeof(g_sock), "\\\\.\\pipe\\vibetype-test-%u", id);
#else
  snprintf(dir, sizeof(dir), "/tmp/vt-test-%u", id);
  snprintf(g_config, sizeof(g_config), "%s/chords.toml", dir);
  snprintf(g_sock, sizeof(g_sock), "/tmp/vt-test-%u.sock", id);
#endif
  VT_CHECK_EQ_INT(vt_mkdirs(dir), 0);
  write_config("[[chord]]\nkeys = \"a+s\"\noutput = \"as\"\n");

  VT_CHECK(req("ping") == NULL); /* nothing running yet */
  th = vt_thread_start(run_daemon, NULL);
  VT_CHECK(wait_for("ping", "ok pong", 5000));

  VT_CHECK(resp_has("status", "state running"));
  VT_CHECK(resp_has("status", "chords 1"));
  VT_CHECK(resp_has("status", "backend none"));
  VT_CHECK(resp_has("status", "\nkeys 0\n")); /* a count of presses, nothing more */

  /* The service checks its own permissions: one line each, never broken
   * over several lines. */
  {
    char *r = req("checks");
    const char *p;
    VT_CHECK(r != NULL && strncmp(r, "ok\n", 3) == 0);
    VT_CHECK(r != NULL && strstr(r, "\ncheck ") != NULL);
    for (p = r ? r + 3 : ""; *p; p = strchr(p, '\n') + 1) {
      VT_CHECK(strncmp(p, "check ", 6) == 0 && p[6] >= '0' && p[6] <= '2' && p[7] == ' ');
      if (!strchr(p, '\n')) break;
    }
    free(r);
  }

  /* A second instance must refuse to start. */
  memset(&second, 0, sizeof(second));
  second.config_path = g_config;
  second.socket_path = g_sock;
  second.no_input = 1;
  VT_CHECK_EQ_INT(vt_daemon_run(&second), 2);
  VT_CHECK(resp_has("ping", "ok pong"));

  /* Always on: pause, resume and toggle no longer exist. */
  VT_CHECK(resp_has("pause", "error: VibeType is always on"));
  VT_CHECK(resp_has("toggle", "error: VibeType is always on"));
  VT_CHECK(resp_has("status", "state running"));
  VT_CHECK(!resp_has("status", "chords-off"));

  /* Practice: expires on its own if the window stops renewing it. */
  VT_CHECK(resp_has("pause-for 1", "ok paused"));
  VT_CHECK(resp_has("status", "chords-off practice"));
  vt_sleep_ms(1600);
  VT_CHECK(!resp_has("status", "chords-off"));
  /* ...and is ended early by the window. */
  VT_CHECK(resp_has("pause-for 30", "ok paused"));
  VT_CHECK(resp_has("resume-lease", "ok running"));
  VT_CHECK(!resp_has("status", "chords-off"));

  VT_CHECK(resp_has("list", "chord\ta+s\ttext\tas\t*\t0"));

  /* add: validated, appended, reloaded. */
  VT_CHECK_EQ_INT(vt_cli_add_entry(g_config, "chord", "q+w", NULL, "hello\n\"world\"",
                                   "Code", err, sizeof(err)), 0);
  VT_CHECK(resp_has("reload", "ok reloaded 2"));
  VT_CHECK(resp_has("list", "chord\tq+w\ttext\thello\\n\"world\"\tcode\t0"));
  VT_CHECK_EQ_INT(vt_cli_add_entry(g_config, "chord", "s+a", NULL, "dup", NULL, err,
                                   sizeof(err)), -1);
  VT_CHECK(strstr(err, "duplicate") != NULL);
  VT_CHECK_EQ_INT(vt_cli_add_entry(g_config, "sequence", "space j k", "media",
                                   "playpause", NULL, err, sizeof(err)), 0);
  VT_CHECK(resp_has("reload", "ok reloaded 3"));
  VT_CHECK(resp_has("list", "sequence\tspace j k\tmedia\tplaypause"));

  /* A broken file keeps the running chords and reports the error. */
  write_config("[[chord]]\nkeys = \"x\"\noutput = \"oops\"\n");
  r = req("reload");
  VT_CHECK(r && strncmp(r, "error: line 2", 13) == 0);
  free(r);
  VT_CHECK(resp_has("status", "chords 2"));
  VT_CHECK(resp_has("status", "error line 2"));

  /* Saving a fixed file is picked up without an explicit reload. */
  write_config("[[chord]]\nkeys = \"j+k\"\noutput = \"jk\"\n");
  VT_CHECK(wait_for("list", "chord\tj+k\ttext\tjk", 5000));
  VT_CHECK(resp_has("status", "chords 1"));

  VT_CHECK(resp_has("bogus", "error: unknown command"));

  /* Key sounds: off by default; on/off is saved in the chord file. */
  VT_CHECK(resp_has("status", "sound off"));
  VT_CHECK(resp_has("sound on", "ok sound on"));
  VT_CHECK(resp_has("status", "sound on tactile 50%"));
  {
    char *text = vt_read_file(g_config, NULL);
    VT_CHECK(text && strstr(text, "sound = true") != NULL);
    free(text);
  }
  VT_CHECK(resp_has("sound toggle", "ok sound off"));
  VT_CHECK(resp_has("sound test", "ok sound off"));
  VT_CHECK(resp_has("sound loud", "error: expected sound on|off|toggle|test"));
  VT_CHECK(resp_has("list", "chord\tj+k\ttext\tjk")); /* chords untouched */

  VT_CHECK(resp_has("quit", "ok bye"));
  vt_thread_join(th);
  VT_CHECK(req("ping") == NULL);

  remove(g_config);
  VT_TEST_MAIN_END();
}
