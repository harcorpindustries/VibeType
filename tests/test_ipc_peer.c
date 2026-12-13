/* VT-REQ-SEC-001: the control channel only talks to the same user.
 *
 * Needs root (CI runs it with sudo; otherwise it is skipped): a server runs
 * as one user and is reached by a process of another user, with the socket
 * opened up to everyone so that only VibeType's own peer checks stand in
 * the way. Both ends must refuse: the server drops the client, and the
 * client refuses the server. The same user still gets an answer. */
#if defined(__linux__)
#define _GNU_SOURCE
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
int main(void) {
  printf("skipped: POSIX only\n");
  return 77;
}
#else
#include <errno.h>
#include <grp.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>

#include "ipc.h"

#define SERVER_UID 65534 /* nobody */
#define OTHER_UID 1      /* daemon */

static void handler(void *ud, const char *cmd, char *resp, size_t cap) {
  (void)ud;
  snprintf(resp, cap, "answer %s\n", cmd);
}

static void become(uid_t uid) {
  gid_t g = (gid_t)uid;
  if (setgroups(1, &g) != 0 || setgid(g) != 0 || setuid(uid) != 0) {
    perror("drop privileges");
    _exit(3);
  }
}

/* Connects without VibeType's client-side check and reports whether the
 * server answered anything. */
static int raw_answer(const char *path) {
  struct sockaddr_un a;
  char buf[64];
  ssize_t n;
  int fd = socket(AF_UNIX, SOCK_STREAM, 0);
  if (fd < 0) return -1;
  memset(&a, 0, sizeof(a));
  a.sun_family = AF_UNIX;
  snprintf(a.sun_path, sizeof(a.sun_path), "%s", path);
  if (connect(fd, (struct sockaddr *)&a, sizeof(a)) != 0) {
    close(fd);
    return -1;
  }
  if (write(fd, "ping\n", 5) != 5) {
    close(fd);
    return 0;
  }
  n = read(fd, buf, sizeof(buf));
  close(fd);
  return n > 0;
}

/* A server with no checks at all, owned by SERVER_UID: it answers anyone,
 * so a refusal can only come from the client's own check. */
static pid_t start_plain_server(const char *path) {
  int ready[2];
  char c;
  pid_t p;
  if (pipe(ready) != 0) return -1;
  p = fork();
  if (p == 0) {
    struct sockaddr_un a;
    int fd;
    close(ready[0]);
    become(SERVER_UID);
    fd = socket(AF_UNIX, SOCK_STREAM, 0);
    memset(&a, 0, sizeof(a));
    a.sun_family = AF_UNIX;
    snprintf(a.sun_path, sizeof(a.sun_path), "%s", path);
    if (fd < 0 || bind(fd, (struct sockaddr *)&a, sizeof(a)) != 0 || chmod(path, 0777) != 0 ||
        listen(fd, 4) != 0)
      _exit(7);
    if (write(ready[1], "r", 1) != 1) _exit(8);
    for (;;) {
      char buf[64];
      int cfd = accept(fd, NULL, NULL);
      if (cfd < 0) continue;
      if (read(cfd, buf, sizeof(buf)) > 0 && write(cfd, "answer ping\n", 12) != 12) _exit(9);
      close(cfd);
    }
  }
  close(ready[1]);
  if (p < 0 || read(ready[0], &c, 1) != 1) p = -1;
  close(ready[0]);
  return p;
}

static int run_as(uid_t uid, int (*fn)(const char *), const char *path) {
  int st = 0;
  pid_t p = fork();
  if (p == 0) {
    become(uid);
    _exit(fn(path));
  }
  if (p < 0 || waitpid(p, &st, 0) < 0 || !WIFEXITED(st)) return -1;
  return WEXITSTATUS(st);
}

/* exit 0: refused as it should be */
static int other_user_raw(const char *path) { return raw_answer(path) == 0 ? 0 : 1; }
static int other_user_client(const char *path) {
  char *r = vt_ipc_request(path, "ping", 2000);
  int refused = r == NULL;
  free(r);
  return refused ? 0 : 1;
}
/* exit 0: answered as it should be */
static int same_user_client(const char *path) {
  char *r = vt_ipc_request(path, "ping", 2000);
  int ok = r && strstr(r, "answer ping") != NULL;
  free(r);
  return ok ? 0 : 1;
}

int main(void) {
  char dir[] = "/tmp/vt-peer-XXXXXX", path[128], plain[128];
  int ready[2], fails = 0;
  pid_t server, plain_server;
  char c;

  if (geteuid() != 0) {
    printf("skipped: needs root to run processes as two users\n");
    return 77;
  }
  if (!mkdtemp(dir) || chmod(dir, 0777) != 0 || pipe(ready) != 0) return 2;
  snprintf(path, sizeof(path), "%s/s.sock", dir);
  snprintf(plain, sizeof(plain), "%s/plain.sock", dir);

  server = fork();
  if (server == 0) {
    vt_ipc_server *s = NULL;
    char err[256];
    close(ready[0]);
    become(SERVER_UID);
    if (vt_ipc_server_start(&s, path, handler, NULL, err, sizeof(err)) != 0) {
      fprintf(stderr, "server: %s\n", err);
      _exit(4);
    }
    /* open the socket to everyone: only the peer checks remain */
    if (chmod(path, 0777) != 0) _exit(5);
    if (write(ready[1], "r", 1) != 1) _exit(6);
    pause();
    _exit(0);
  }
  close(ready[1]);
  if (server < 0 || read(ready[0], &c, 1) != 1) {
    fprintf(stderr, "server did not start\n");
    return 1;
  }

#define EXPECT(cond, what)                                                                         \
  do {                                                                                             \
    if (cond) printf("ok   %s\n", what);                                                           \
    else {                                                                                         \
      printf("FAIL %s\n", what);                                                                   \
      fails++;                                                                                     \
    }                                                                                              \
  } while (0)

  EXPECT(run_as(SERVER_UID, same_user_client, path) == 0, "the same user gets an answer");
  EXPECT(run_as(OTHER_UID, other_user_raw, path) == 0, "the server drops another user");
  EXPECT(run_as(OTHER_UID, other_user_client, path) == 0, "another user gets no answer");

  plain_server = start_plain_server(plain);
  EXPECT(plain_server > 0, "a server without checks starts");
  if (plain_server > 0) {
    EXPECT(run_as(SERVER_UID, same_user_client, plain) == 0, "its own user gets its answer");
    EXPECT(run_as(OTHER_UID, other_user_client, plain) == 0,
           "the client refuses a server run by another user");
    kill(plain_server, SIGTERM);
    waitpid(plain_server, NULL, 0);
  }

  kill(server, SIGTERM);
  waitpid(server, NULL, 0);
  unlink(path);
  unlink(plain);
  rmdir(dir);
  return fails ? 1 : 0;
}
#endif
