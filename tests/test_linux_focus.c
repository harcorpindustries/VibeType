/* Focused-app detection on Wayland, against fake Hyprland and sway IPC
 * servers speaking the real wire formats. */
#define _GNU_SOURCE
#include <pthread.h>
#include <stdint.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

#include "vibetype/platform.h"
#include "vt_test.h"

typedef struct {
  int fd;
  int sway;
  const char *reply;
} server;

static void *serve_one(void *arg) {
  server *s = (server *)arg;
  int c = accept(s->fd, NULL, NULL);
  char req[256];
  ssize_t n;
  if (c < 0) return NULL;
  n = recv(c, req, sizeof(req), 0);
  (void)n;
  if (s->sway) {
    unsigned char hdr[14];
    uint32_t len = (uint32_t)strlen(s->reply), type = 4;
    memcpy(hdr, "i3-ipc", 6);
    memcpy(hdr + 6, &len, 4);
    memcpy(hdr + 10, &type, 4);
    n = send(c, hdr, sizeof(hdr), 0);
  }
  n = send(c, s->reply, strlen(s->reply), 0);
  close(c);
  return NULL;
}

static int listen_at(const char *path) {
  struct sockaddr_un a;
  int fd = socket(AF_UNIX, SOCK_STREAM, 0);
  memset(&a, 0, sizeof(a));
  a.sun_family = AF_UNIX;
  snprintf(a.sun_path, sizeof(a.sun_path), "%s", path);
  unlink(path);
  if (bind(fd, (struct sockaddr *)&a, sizeof(a)) != 0 || listen(fd, 1) != 0) return -1;
  return fd;
}

int main(void) {
  char dir[128], path[256], app[64];
  server s;
  pthread_t th;

  snprintf(dir, sizeof(dir), "/tmp/vt-focus-%d", (int)getpid());
  mkdir(dir, 0700);
  unsetenv("SWAYSOCK");
  unsetenv("I3SOCK");
  unsetenv("DISPLAY");

  /* Hyprland: $XDG_RUNTIME_DIR/hypr/<sig>/.socket.sock, JSON reply. */
  setenv("XDG_RUNTIME_DIR", dir, 1);
  setenv("HYPRLAND_INSTANCE_SIGNATURE", "abc", 1);
  snprintf(path, sizeof(path), "%s/hypr", dir);
  mkdir(path, 0700);
  snprintf(path, sizeof(path), "%s/hypr/abc", dir);
  mkdir(path, 0700);
  snprintf(path, sizeof(path), "%s/hypr/abc/.socket.sock", dir);
  s.fd = listen_at(path);
  s.sway = 0;
  s.reply = "{\"address\": \"0x55\", \"class\": \"Code\", \"title\": \"main.c\"}";
  VT_CHECK(s.fd >= 0);
  pthread_create(&th, NULL, serve_one, &s);
  VT_CHECK_EQ_INT(vt_platform_focused_app(app, sizeof(app)), 0);
  VT_CHECK_EQ_STR(app, "code");
  pthread_join(th, NULL);
  close(s.fd);
  unsetenv("HYPRLAND_INSTANCE_SIGNATURE");

  /* sway: i3-ipc framing, focused leaf inside the tree. */
  snprintf(path, sizeof(path), "%s/sway.sock", dir);
  setenv("SWAYSOCK", path, 1);
  s.fd = listen_at(path);
  s.sway = 1;
  s.reply =
      "{\"id\":1,\"type\":\"root\",\"focused\":false,\"nodes\":[{\"id\":4,\"type\":\"output\","
      "\"focused\":false,\"nodes\":[{\"id\":7,\"type\":\"con\",\"focused\":false,\"app_id\":"
      "\"kitty\",\"nodes\":[]},{\"id\":9,\"type\":\"con\",\"focused\": true,\"app_id\":"
      "\"Firefox\",\"rect\":{\"x\":0},\"nodes\":[]}]}]}";
  pthread_create(&th, NULL, serve_one, &s);
  VT_CHECK_EQ_INT(vt_platform_focused_app(app, sizeof(app)), 0);
  VT_CHECK_EQ_STR(app, "firefox");
  pthread_join(th, NULL);
  close(s.fd);
  unsetenv("SWAYSOCK");

  /* Nothing to ask: unknown. */
  VT_CHECK_EQ_INT(vt_platform_focused_app(app, sizeof(app)), -1);
  VT_TEST_MAIN_END();
}
