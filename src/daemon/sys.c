#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#if defined(__APPLE__)
#define _DARWIN_C_SOURCE
#else
#define _XOPEN_SOURCE 700 /* realpath */
#endif
#endif

#include "sys.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shlobj.h>
#include <sys/stat.h>
#include <sys/types.h>
#else
#include <errno.h>
#include <pthread.h>
#if defined(__APPLE__)
#include <mach-o/dyld.h>
#endif
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>
#endif

/* ---- mutex / threads -------------------------------------------------- */

#if defined(_WIN32)
struct vt_mutex {
  SRWLOCK lock;
};
vt_mutex *vt_mutex_new(void) {
  vt_mutex *m = (vt_mutex *)calloc(1, sizeof(*m));
  if (m) InitializeSRWLock(&m->lock);
  return m;
}
void vt_mutex_free(vt_mutex *m) { free(m); }
void vt_mutex_lock(vt_mutex *m) { AcquireSRWLockExclusive(&m->lock); }
void vt_mutex_unlock(vt_mutex *m) { ReleaseSRWLockExclusive(&m->lock); }

struct vt_thread {
  HANDLE h;
  vt_thread_fn fn;
  void *arg;
};
static DWORD WINAPI thread_tramp(LPVOID p) {
  struct vt_thread *t = (struct vt_thread *)p;
  t->fn(t->arg);
  return 0;
}
vt_thread *vt_thread_start(vt_thread_fn fn, void *arg) {
  vt_thread *t = (vt_thread *)calloc(1, sizeof(*t));
  if (!t) return NULL;
  t->fn = fn;
  t->arg = arg;
  t->h = CreateThread(NULL, 0, thread_tramp, t, 0, NULL);
  if (!t->h) {
    free(t);
    return NULL;
  }
  return t;
}
void vt_thread_join(vt_thread *t) {
  if (!t) return;
  WaitForSingleObject(t->h, INFINITE);
  CloseHandle(t->h);
  free(t);
}
typedef struct {
  vt_thread_fn fn;
  void *arg;
} detached_job;
static DWORD WINAPI detached_tramp(LPVOID p) {
  detached_job j = *(detached_job *)p;
  free(p);
  j.fn(j.arg);
  return 0;
}
int vt_thread_detached(vt_thread_fn fn, void *arg) {
  detached_job *j = (detached_job *)malloc(sizeof(*j));
  HANDLE h;
  if (!j) return -1;
  j->fn = fn;
  j->arg = arg;
  h = CreateThread(NULL, 0, detached_tramp, j, 0, NULL);
  if (!h) {
    free(j);
    return -1;
  }
  CloseHandle(h);
  return 0;
}
void vt_sleep_ms(unsigned ms) { Sleep(ms); }
uint64_t vt_mono_ms(void) { return (uint64_t)GetTickCount64(); }
#else
struct vt_mutex {
  pthread_mutex_t m;
};
vt_mutex *vt_mutex_new(void) {
  vt_mutex *m = (vt_mutex *)calloc(1, sizeof(*m));
  if (m) pthread_mutex_init(&m->m, NULL);
  return m;
}
void vt_mutex_free(vt_mutex *m) {
  if (!m) return;
  pthread_mutex_destroy(&m->m);
  free(m);
}
void vt_mutex_lock(vt_mutex *m) { pthread_mutex_lock(&m->m); }
void vt_mutex_unlock(vt_mutex *m) { pthread_mutex_unlock(&m->m); }

struct vt_thread {
  pthread_t t;
  vt_thread_fn fn;
  void *arg;
};
static void *thread_tramp(void *p) {
  struct vt_thread *t = (struct vt_thread *)p;
  t->fn(t->arg);
  return NULL;
}
vt_thread *vt_thread_start(vt_thread_fn fn, void *arg) {
  vt_thread *t = (vt_thread *)calloc(1, sizeof(*t));
  if (!t) return NULL;
  t->fn = fn;
  t->arg = arg;
  if (pthread_create(&t->t, NULL, thread_tramp, t) != 0) {
    free(t);
    return NULL;
  }
  return t;
}
void vt_thread_join(vt_thread *t) {
  if (!t) return;
  pthread_join(t->t, NULL);
  free(t);
}
typedef struct {
  vt_thread_fn fn;
  void *arg;
} detached_job;
static void *detached_tramp(void *p) {
  detached_job j = *(detached_job *)p;
  free(p);
  j.fn(j.arg);
  return NULL;
}
int vt_thread_detached(vt_thread_fn fn, void *arg) {
  detached_job *j = (detached_job *)malloc(sizeof(*j));
  pthread_t t;
  if (!j) return -1;
  j->fn = fn;
  j->arg = arg;
  if (pthread_create(&t, NULL, detached_tramp, j) != 0) {
    free(j);
    return -1;
  }
  pthread_detach(t);
  return 0;
}
void vt_sleep_ms(unsigned ms) {
  struct timespec ts;
  ts.tv_sec = (time_t)(ms / 1000u);
  ts.tv_nsec = (long)(ms % 1000u) * 1000000L;
  while (nanosleep(&ts, &ts) < 0 && errno == EINTR) {
  }
}
uint64_t vt_mono_ms(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (uint64_t)ts.tv_sec * 1000u + (uint64_t)ts.tv_nsec / 1000000u;
}
#endif

/* ---- files ------------------------------------------------------------ */

#if defined(_WIN32)
static WCHAR *wide(const char *s) {
  int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
  WCHAR *w;
  if (n <= 0) return NULL;
  w = (WCHAR *)malloc((size_t)n * sizeof(WCHAR));
  if (w) MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n);
  return w;
}
#endif

FILE *vt_fopen(const char *path, const char *mode) {
#if defined(_WIN32)
  WCHAR *wp = wide(path), *wm = wide(mode);
  FILE *f = (wp && wm) ? _wfopen(wp, wm) : NULL;
  free(wp);
  free(wm);
  return f;
#else
  return fopen(path, mode);
#endif
}

int64_t vt_file_mtime(const char *path) {
#if defined(_WIN32)
  WIN32_FILE_ATTRIBUTE_DATA a;
  WCHAR *wp = wide(path);
  BOOL ok;
  memset(&a, 0, sizeof(a));
  ok = wp ? GetFileAttributesExW(wp, GetFileExInfoStandard, &a) : FALSE;
  free(wp);
  if (!ok) return -1;
  return (int64_t)(((uint64_t)a.ftLastWriteTime.dwHighDateTime << 32) |
                   a.ftLastWriteTime.dwLowDateTime) ^
         (int64_t)a.nFileSizeLow;
#else
  struct stat st;
  if (stat(path, &st) != 0) return -1;
#if defined(__APPLE__)
  return (int64_t)st.st_mtimespec.tv_sec * 1000000000 + st.st_mtimespec.tv_nsec +
         (int64_t)st.st_size;
#else
  return (int64_t)st.st_mtim.tv_sec * 1000000000 + st.st_mtim.tv_nsec +
         (int64_t)st.st_size;
#endif
#endif
}

int vt_file_exists(const char *path) { return vt_file_mtime(path) >= 0; }

int vt_mkdirs(const char *dir) {
  char tmp[1024];
  size_t i, n = strlen(dir);
  if (n == 0 || n >= sizeof(tmp)) return -1;
  memcpy(tmp, dir, n + 1);
  for (i = 1; i <= n; i++) {
    if (tmp[i] == '/' || tmp[i] == '\\' || tmp[i] == '\0') {
      char c = tmp[i];
      tmp[i] = '\0';
#if defined(_WIN32)
      if (!(i == 2 && tmp[1] == ':')) {
        WCHAR *w = wide(tmp);
        if (w) {
          CreateDirectoryW(w, NULL);
          free(w);
        }
      }
#else
      if (mkdir(tmp, 0700) != 0 && errno != EEXIST) return -1;
#endif
      tmp[i] = c;
    }
  }
  return 0;
}

char *vt_read_file(const char *path, size_t *len) {
  FILE *f = vt_fopen(path, "rb");
  char *buf = NULL;
  size_t n = 0, cap = 0;
  if (!f) return NULL;
  for (;;) {
    size_t got;
    if (n + 4096 + 1 > cap) {
      char *nb;
      cap = cap ? cap * 2 : 8192;
      nb = (char *)realloc(buf, cap);
      if (!nb) {
        free(buf);
        (void)fclose(f);
        return NULL;
      }
      buf = nb;
    }
    got = fread(buf + n, 1, 4096, f);
    n += got;
    if (got < 4096) break; /* the end of the file, or an error */
  }
  (void)fclose(f);
  /* NOLINTNEXTLINE(clang-analyzer-security.ArrayBound): the loop keeps n + 1 <= cap */
  buf[n] = '\0';
  if (len) *len = n;
  return buf;
}

int vt_read_regular_file(const char *path, size_t max, char **out, size_t *len) {
  FILE *f;
  char *buf;
  size_t n = 0;
  *out = NULL;
  if (len) *len = 0;
#if defined(_WIN32)
  {
    /* a folder cannot even be opened here: tell it apart from a missing file */
    WCHAR *wp = wide(path);
    DWORD at = wp ? GetFileAttributesW(wp) : INVALID_FILE_ATTRIBUTES;
    free(wp);
    if (at != INVALID_FILE_ATTRIBUTES && (at & FILE_ATTRIBUTE_DIRECTORY)) return VT_READ_NOT_FILE;
  }
#endif
  f = vt_fopen(path, "rb");
  if (!f) return VT_READ_MISSING;
  {
#if defined(_WIN32)
    struct _stat64 st;
    if (_fstat64(_fileno(f), &st) != 0 || (st.st_mode & _S_IFMT) != _S_IFREG) {
#else
    struct stat st;
    if (fstat(fileno(f), &st) != 0 || !S_ISREG(st.st_mode)) {
#endif
      (void)fclose(f);
      return VT_READ_NOT_FILE;
    }
    if ((uint64_t)st.st_size > (uint64_t)max) {
      (void)fclose(f);
      return VT_READ_TOO_BIG;
    }
  }
  buf = (char *)malloc(max + 2);
  if (!buf) {
    (void)fclose(f);
    return VT_READ_MISSING;
  }
  /* reads one byte past the limit: a file that grew since is refused too */
  for (;;) {
    size_t got = fread(buf + n, 1, max + 1 - n, f);
    n += got;
    if (got == 0 || n > max || feof(f) || ferror(f)) break;
  }
  (void)fclose(f);
  if (n > max) {
    free(buf);
    return VT_READ_TOO_BIG;
  }
  /* NOLINTNEXTLINE(clang-analyzer-security.ArrayBound): n <= max, and buf holds max + 2 */
  buf[n] = '\0';
  if (len) *len = n;
  *out = buf;
  return 0;
}

int vt_write_file(const char *path, const char *data, size_t len) {
  char tmp[1100];
  FILE *f;
  int ok;
#if defined(_WIN32)
  const char *target = path;
#else
  /* A chord file that is a link (into a dotfiles folder, say) stays one:
   * the file it points to is replaced, with the permissions it had. */
  char *real = realpath(path, NULL);
  const char *target = real ? real : path;
  struct stat st;
  int had = stat(target, &st) == 0;
#endif
  (void)snprintf(tmp, sizeof(tmp), "%s.tmp", target);
  f = vt_fopen(tmp, "wb");
  if (!f) {
#if !defined(_WIN32)
    free(real);
#endif
    return -1;
  }
#if !defined(_WIN32)
  if (had) (void)fchmod(fileno(f), (mode_t)(st.st_mode & 0777));
#endif
  ok = fwrite(data, 1, len, f) == len;
  ok = (fclose(f) == 0) && ok;
  if (!ok) {
    (void)remove(tmp);
#if !defined(_WIN32)
    free(real);
#endif
    return -1;
  }
#if defined(_WIN32)
  {
    WCHAR *a = wide(tmp), *b = wide(target);
    BOOL r = (a && b) ? MoveFileExW(a, b, MOVEFILE_REPLACE_EXISTING) : FALSE;
    free(a);
    free(b);
    return r ? 0 : -1;
  }
#else
  ok = rename(tmp, target) == 0;
  if (!ok) (void)remove(tmp);
  free(real);
  return ok ? 0 : -1;
#endif
}

int vt_append_file(const char *path, const char *data, size_t len) {
  FILE *f = vt_fopen(path, "ab");
  int ok;
  if (!f) return -1;
  ok = fwrite(data, 1, len, f) == len;
  ok = (fclose(f) == 0) && ok;
  return ok ? 0 : -1;
}

void vt_path_dirname(char *path) {
  char *a = strrchr(path, '/'), *b = strrchr(path, '\\');
  char *cut = a > b ? a : b;
  if (cut) *cut = '\0';
}

/* ---- per-user locations ----------------------------------------------- */

/* ~/.config/vibetype on every system ($XDG_CONFIG_HOME/vibetype if set), so
 * there is one place to look, back up or sync. */
int vt_config_dir(char *buf, size_t cap) {
  const char *override = getenv("VIBETYPE_CONFIG_DIR");
  const char *xdg = getenv("XDG_CONFIG_HOME");
#if defined(_WIN32)
  const char *home = getenv("USERPROFILE");
  const char *sep = "\\";
#else
  const char *home = getenv("HOME");
  const char *sep = "/";
#endif
  if (override && *override) {
    (void)snprintf(buf, cap, "%s", override);
    return 0;
  }
  if (xdg && *xdg) (void)snprintf(buf, cap, "%s%svibetype", xdg, sep);
  else if (home && *home) (void)snprintf(buf, cap, "%s%s.config%svibetype", home, sep, sep);
  else return -1;
  return 0;
}

/* Where VibeType 0.1.0 kept its files on macOS and Windows. */
int vt_legacy_config_dir(char *buf, size_t cap) {
#if defined(_WIN32)
  const char *appdata = getenv("APPDATA");
  if (!appdata) return -1;
  snprintf(buf, cap, "%s\\VibeType", appdata);
  return 0;
#elif defined(__APPLE__)
  const char *home = getenv("HOME");
  if (!home) return -1;
  snprintf(buf, cap, "%s/Library/Application Support/VibeType", home);
  return 0;
#else
  (void)buf;
  (void)cap;
  return -1;
#endif
}

int vt_default_socket_path(char *buf, size_t cap) {
  const char *override = getenv("VIBETYPE_SOCKET");
  if (cap) buf[0] = '\0';
  if (override && *override) {
    (void)snprintf(buf, cap, "%s", override);
    return 0;
  }
#if defined(_WIN32)
  {
    char user[128];
    DWORD n = sizeof(user);
    if (!GetUserNameA(user, &n)) snprintf(user, sizeof(user), "user");
    snprintf(buf, cap, "\\\\.\\pipe\\vibetype-%s", user);
  }
#elif defined(__APPLE__)
  {
    /* Per-user temp dir, the same for login agents and terminals. */
    char dir[512];
    size_t n = confstr(_CS_DARWIN_USER_TEMP_DIR, dir, sizeof(dir));
    if (n == 0 || n > sizeof(dir)) snprintf(dir, sizeof(dir), "/tmp/");
    n = strlen(dir);
    if (n > 1 && dir[n - 1] == '/') dir[n - 1] = '\0';
    snprintf(buf, cap, "%s/vibetype.sock", dir);
  }
#else
  {
    /* Never a name in a shared folder that someone else could take first:
     * the session's runtime folder, else a folder of your own. */
    const char *run = getenv("XDG_RUNTIME_DIR"), *home = getenv("HOME");
    char dir[512];
    if (run && *run && strlen(run) + 15 < 100) {
      (void)snprintf(buf, cap, "%s/vibetype.sock", run);
      return 0;
    }
    if (home && *home && strlen(home) + 30 < 100) {
      (void)snprintf(dir, sizeof(dir), "%s/.cache/vibetype", home);
    } else {
      struct stat st;
      (void)snprintf(dir, sizeof(dir), "/tmp/vibetype-%lu", (unsigned long)getuid());
      if (mkdir(dir, 0700) != 0 && errno != EEXIST) return -1;
      /* someone else's folder (or a link) there: do not use it */
      if (lstat(dir, &st) != 0 || !S_ISDIR(st.st_mode) || st.st_uid != getuid() ||
          (st.st_mode & 077))
        return -1;
    }
    vt_mkdirs(dir);
    (void)snprintf(buf, cap, "%s/vibetype.sock", dir);
  }
#endif
  return 0;
}

int vt_redirect_stderr(const char *path) {
  char dir[1024];
  int64_t size = 0;
  FILE *probe;
  (void)snprintf(dir, sizeof(dir), "%s", path);
  vt_path_dirname(dir);
  vt_mkdirs(dir);
  probe = vt_fopen(path, "rb");
  if (probe) {
    if (fseek(probe, 0, SEEK_END) == 0) size = (int64_t)ftell(probe);
    (void)fclose(probe);
  }
#if defined(_WIN32)
  {
    WCHAR *wp = wide(path);
    FILE *f;
    if (!wp) return -1;
    f = _wfreopen(wp, size > (4 << 20) ? L"w" : L"a", stderr);
    free(wp);
    return f ? 0 : -1;
  }
#else
  return freopen(path, size > (4 << 20) ? "w" : "a", stderr) ? 0 : -1;
#endif
}

int vt_self_exe(char *buf, size_t cap) {
#if defined(_WIN32)
  WCHAR w[MAX_PATH];
  DWORD n = GetModuleFileNameW(NULL, w, MAX_PATH);
  if (n == 0 || n >= MAX_PATH) return -1;
  return WideCharToMultiByte(CP_UTF8, 0, w, -1, buf, (int)cap, NULL, NULL) > 0 ? 0 : -1;
#elif defined(__APPLE__)
  uint32_t size = (uint32_t)cap;
  return _NSGetExecutablePath(buf, &size) == 0 ? 0 : -1;
#else
  ssize_t n = readlink("/proc/self/exe", buf, cap - 1);
  if (n <= 0 || (size_t)n >= cap) return -1;
  /* NOLINTNEXTLINE(clang-analyzer-security.ArrayBound): 0 < n < cap was just checked */
  buf[n] = '\0';
  return 0;
#endif
}
