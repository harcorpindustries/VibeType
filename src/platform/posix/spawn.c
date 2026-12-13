#define _POSIX_C_SOURCE 200809L

#include "spawn.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

int vt_spawn_detached(const char *const argv[]) {
  int pipefd[2], status = 0, child_err = 0;
  pid_t pid;
  ssize_t n;

  if (pipe(pipefd) < 0) return -1;
  fcntl(pipefd[0], F_SETFD, FD_CLOEXEC);
  fcntl(pipefd[1], F_SETFD, FD_CLOEXEC);

  pid = fork();
  if (pid < 0) {
    close(pipefd[0]);
    close(pipefd[1]);
    return -1;
  }
  if (pid == 0) {
    pid_t pid2;
    close(pipefd[0]);
    setsid();
    pid2 = fork();
    if (pid2 != 0) _exit(pid2 < 0 ? 1 : 0);
    {
      int devnull = open("/dev/null", O_RDWR);
      if (devnull >= 0) {
        dup2(devnull, 0);
        dup2(devnull, 1);
        dup2(devnull, 2);
        if (devnull > 2) close(devnull);
      }
    }
    execvp(argv[0], (char *const *)(void *)argv);
    child_err = errno;
    n = write(pipefd[1], &child_err, sizeof(child_err));
    (void)n;
    _exit(127);
  }
  close(pipefd[1]);
  while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {
  }
  /* The pipe closes on successful exec (CLOEXEC); otherwise errno arrives. */
  do {
    n = read(pipefd[0], &child_err, sizeof(child_err));
  } while (n < 0 && errno == EINTR);
  close(pipefd[0]);
  if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) return -1;
  return n == (ssize_t)sizeof(child_err) ? -1 : 0;
}

char *vt_capture_output(const char *command) {
  /* Runs a command from the user's own chord file, which is what a shell action
   * is for (imported ones need the user's consent). */
  /* NOLINTNEXTLINE(cert-env33-c) */
  FILE *f = popen(command, "r");
  char *buf = NULL;
  size_t len = 0, cap = 0;
  if (!f) return NULL;
  for (;;) {
    size_t got;
    if (len + 4096 + 1 > cap) {
      char *nb;
      cap = cap ? cap * 2 : 8192;
      if (cap > (1u << 20) + 8192) break;
      nb = (char *)realloc(buf, cap);
      if (!nb) break;
      buf = nb;
    }
    got = fread(buf + len, 1, 4096, f);
    len += got;
    if (got < 4096) break; /* the end of the output, or an error */
  }
  pclose(f);
  if (!buf) return NULL;
  /* NOLINTNEXTLINE(clang-analyzer-security.ArrayBound): the loop keeps len + 1 <= cap */
  buf[len] = '\0';
  return buf;
}
